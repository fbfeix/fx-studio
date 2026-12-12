#include "CloudUploader.hpp"

#include <docks/RecordingsDock.hpp>

#include <QFileInfo>
#include <QProcess>

#include <util/base.h>
#include <util/config-file.h>

#include <filesystem>

namespace OBS::Cloud {

namespace {

std::string EnsurePreview(const std::string &video)
{
	const QString source = QString::fromStdString(video);
	const QString cache = RecordingsDock::PreviewCacheFile(source);
	if (cache.isEmpty()) {
		return {};
	}
	if (QFileInfo::exists(cache)) {
		return cache.toStdString();
	}
	/* One ffmpeg at a time: this worker does not start the next file until
	 * execute returns, and the dock has its own single preview process. */
	const int code = QProcess::execute(
		QStringLiteral("ffmpeg"),
		{QStringLiteral("-hide_banner"), QStringLiteral("-loglevel"), QStringLiteral("error"),
		 QStringLiteral("-ss"), QStringLiteral("0.5"), QStringLiteral("-i"), source,
		 QStringLiteral("-frames:v"), QStringLiteral("1"), QStringLiteral("-vf"),
		 QStringLiteral("scale=96:54:force_original_aspect_ratio=decrease"), QStringLiteral("-y"), cache});
	if (code != 0 || !QFileInfo::exists(cache)) {
		return {};
	}
	return cache.toStdString();
}

std::string ExistingPreview(const std::string &video)
{
	const QString cache = RecordingsDock::PreviewCacheFile(QString::fromStdString(video));
	if (cache.isEmpty() || !QFileInfo::exists(cache)) {
		return {};
	}
	return cache.toStdString();
}

} // namespace

Config ConfigFromUser(config_t *config)
{
	Config result;
	if (!config) {
		return result;
	}
	result.enabled = config_get_bool(config, "CloudSync", "Enabled");
	const char *endpoint = config_get_string(config, "CloudSync", "Endpoint");
	const char *region = config_get_string(config, "CloudSync", "Region");
	const char *bucket = config_get_string(config, "CloudSync", "Bucket");
	const char *accessKey = config_get_string(config, "CloudSync", "AccessKeyId");
	const char *secret = config_get_string(config, "CloudSync", "Secret");
	const char *prefix = config_get_string(config, "CloudSync", "Prefix");
	const char *retention = config_get_string(config, "CloudSync", "Retention");
	result.endpoint = endpoint ? endpoint : "";
	result.region = region ? region : "";
	result.bucket = bucket ? bucket : "";
	result.accessKeyId = accessKey ? accessKey : "";
	result.secret = secret ? secret : "";
	result.objectPrefix = prefix ? prefix : "";
	result.pathStyle = config_get_bool(config, "CloudSync", "PathStyle");
	result.retention = RetentionFromString(retention ? retention : "keep");
	return result;
}

std::string IndexPathForConfigDir(const std::filesystem::path &configDir)
{
	return (configDir / "obs-studio" / "cloud-recordings.json").generic_string();
}

UploadScheduler::UploadScheduler(std::function<void()> onChanged_) : onChanged(std::move(onChanged_))
{
	thread = std::thread([this] { Loop(); });
}

UploadScheduler::~UploadScheduler()
{
	Shutdown();
}

void UploadScheduler::Shutdown()
{
	{
		std::lock_guard<std::mutex> lock(mutex);
		stopping = true;
	}
	condition.notify_all();
	if (thread.joinable()) {
		thread.join();
	}
}

void UploadScheduler::EnqueueUpload(UploadJob job)
{
	if (!job.config.Usable() || job.mediaPath.empty() || job.indexPath.empty()) {
		return;
	}
	Item item;
	item.kind = Item::Kind::Upload;
	item.pendingKey = job.mediaPath;
	item.upload = std::move(job);
	{
		std::lock_guard<std::mutex> lock(mutex);
		if (stopping) {
			return;
		}
		pending.push_back(item.pendingKey);
		queue.push_back(std::move(item));
	}
	condition.notify_one();
	Notify();
}

void UploadScheduler::EnqueueDownload(DownloadJob job)
{
	if (!job.config.HasCredentials() || job.key.empty() || job.destinationPath.empty()) {
		return;
	}
	Item item;
	item.kind = Item::Kind::Download;
	item.pendingKey = job.key;
	item.download = std::move(job);
	{
		std::lock_guard<std::mutex> lock(mutex);
		if (stopping) {
			return;
		}
		pending.push_back(item.pendingKey);
		queue.push_back(std::move(item));
	}
	condition.notify_one();
	Notify();
}

bool UploadScheduler::IsPending(const std::string &pathOrKey) const
{
	std::lock_guard<std::mutex> lock(mutex);
	for (const std::string &key : pending) {
		if (key == pathOrKey) {
			return true;
		}
	}
	return false;
}

void UploadScheduler::Loop()
{
	for (;;) {
		Item item;
		{
			std::unique_lock<std::mutex> lock(mutex);
			condition.wait(lock, [this] { return stopping || !queue.empty(); });
			if (stopping) {
				return;
			}
			item = std::move(queue.front());
			queue.pop_front();
		}
		if (item.kind == Item::Kind::Upload) {
			RunUpload(item.upload);
		} else {
			RunDownload(item.download);
		}
		Finish(item.pendingKey);
	}
}

void UploadScheduler::Finish(const std::string &pendingKey)
{
	{
		std::lock_guard<std::mutex> lock(mutex);
		for (auto it = pending.begin(); it != pending.end(); ++it) {
			if (*it == pendingKey) {
				pending.erase(it);
				break;
			}
		}
	}
	Notify();
}

void UploadScheduler::Notify()
{
	if (onChanged) {
		onChanged();
	}
}

void UploadScheduler::RunUpload(const UploadJob &job)
{
	if (IsProtectedMediaPath(job.indexPath)) {
		blog(LOG_WARNING, "Cloud index path is not usable");
		return;
	}
	namespace fs = std::filesystem;
	std::error_code error;
	if (!fs::is_regular_file(job.mediaPath, error)) {
		return;
	}

	UploadIndex index(job.indexPath);
	if (!index.Load()) {
		blog(LOG_WARNING, "Cloud index could not be read");
		return;
	}

	const fs::path media(job.mediaPath);
	const std::string filename = media.filename().string();
	std::vector<std::string> present;
	for (fs::directory_iterator it(media.parent_path(), error), end; !error && it != end; it.increment(error)) {
		if (it->is_regular_file(error)) {
			present.push_back(it->path().filename().string());
		}
	}

	S3Store store(job.config);
	for (const TakeFile &object : ObjectsForTake(filename, present)) {
		const fs::path local = media.parent_path() / object.relativeName;
		const auto key = MakeObjectKey(job.config.objectPrefix, object.relativeName);
		if (!key) {
			continue;
		}
		ObjectRole role = object.role;
		if (object.relativeName == filename && role != ObjectRole::Audio && job.role == ObjectRole::Vertical) {
			role = ObjectRole::Vertical;
		}

		const PutResult put = store.PutFile(*key, local.string());
		if (!put.ok) {
			blog(LOG_WARNING, "Cloud upload failed for '%s'", key->c_str());
			continue;
		}
		blog(LOG_INFO, "Cloud upload finished: %s", key->c_str());

		IndexEntry entry;
		entry.key = *key;
		entry.size = put.size;
		entry.etag = put.etag;
		entry.success = true;
		entry.localPath = local.string();
		entry.takeName = TakeNameOf(object.relativeName);
		entry.role = role;

		const bool video = role != ObjectRole::Audio;
		if (video && job.config.retention == Retention::PreviewOnly) {
			entry.thumbnailPath = EnsurePreview(local.string());
		} else if (video) {
			entry.thumbnailPath = ExistingPreview(local.string());
		}

		index.Upsert(entry);
		if (!index.Save()) {
			blog(LOG_WARNING, "Cloud index could not be saved");
			return;
		}

		const bool thumbReady = !video || !entry.thumbnailPath.empty();
		if (!thumbReady || !ShouldDeleteLocalMedia(job.config, true, false)) {
			continue;
		}
		if (DeleteLocalMedia(job.config, true, false, local.string())) {
			entry.localPath.clear();
			index.Upsert(entry);
			index.Save();
		}
	}
}

void UploadScheduler::RunDownload(const DownloadJob &job)
{
	if (IsProtectedMediaPath(job.indexPath)) {
		return;
	}
	S3Store store(job.config);
	if (!store.GetFile(job.key, job.destinationPath)) {
		blog(LOG_WARNING, "Cloud download failed for '%s'", job.key.c_str());
		return;
	}
	blog(LOG_INFO, "Cloud download finished: %s", job.key.c_str());
	UploadIndex index(job.indexPath);
	if (!index.Load()) {
		return;
	}
	for (const IndexEntry &existing : index.Entries()) {
		if (existing.key != job.key) {
			continue;
		}
		IndexEntry updated = existing;
		updated.localPath = job.destinationPath;
		index.Upsert(std::move(updated));
	}
	index.Save();
}

} // namespace OBS::Cloud
