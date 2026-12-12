#include "VerticalModel.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <map>

namespace OBS::Vertical {

namespace {
constexpr int64_t kMaxDimension = 16384;

bool IsValidDimension(int64_t value)
{
	return value > 0 && value <= kMaxDimension;
}

constexpr const char *kVerticalSuffix = "-vertical";

std::string Lower(std::string value)
{
	for (char &c : value) {
		c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	}
	return value;
}

bool IsVideoExtension(const std::string &extension)
{
	const std::string ext = Lower(extension);
	return ext == ".mov" || ext == ".mkv" || ext == ".mp4" || ext == ".m4v" || ext == ".flv" || ext == ".ts";
}

std::string TrimCopy(const std::string &value)
{
	size_t begin = 0;
	size_t end = value.size();
	while (begin < end && std::isspace(static_cast<unsigned char>(value[begin]))) {
		begin++;
	}
	while (end > begin && std::isspace(static_cast<unsigned char>(value[end - 1]))) {
		end--;
	}
	return value.substr(begin, end - begin);
}

bool IsSafeTakeName(const std::string &name)
{
	if (name.empty() || name == "." || name == "..") {
		return false;
	}
	const size_t suffix = std::strlen(kVerticalSuffix);
	if (name.size() >= suffix && name.compare(name.size() - suffix, suffix, kVerticalSuffix) == 0) {
		return false;
	}
	for (unsigned char character : name) {
		if (character < 32 || character == '/' || character == '\\') {
			return false;
		}
	}
	return true;
}

std::string PathWithStem(const std::string &path, const std::string &stem)
{
	namespace fs = std::filesystem;
	fs::path file(path);
	const std::string current = file.stem().string();
	const size_t suffix = std::strlen(kVerticalSuffix);
	const bool vertical = current.size() > suffix &&
			      current.compare(current.size() - suffix, suffix, kVerticalSuffix) == 0;
	const std::string next = vertical ? stem + kVerticalSuffix : stem;
	return (file.parent_path() / (next + file.extension().string())).string();
}

bool DestinationConflicts(const std::string &from, const std::string &to)
{
	if (from.empty() || from == to) {
		return false;
	}
	std::error_code error;
	return std::filesystem::exists(to, error);
}
} // namespace

VerticalConfig VerticalConfig::FromData(obs_data_t *data)
{
	VerticalConfig cfg;
	if (!data) {
		return cfg;
	}

	int64_t width = obs_data_get_int(data, "width");
	int64_t height = obs_data_get_int(data, "height");
	if (IsValidDimension(width) && IsValidDimension(height)) {
		cfg.width = static_cast<uint32_t>(width);
		cfg.height = static_cast<uint32_t>(height);
	}

	if (obs_data_has_user_value(data, "record")) {
		cfg.record = obs_data_get_bool(data, "record");
	}
	if (obs_data_has_user_value(data, "stream")) {
		cfg.stream = obs_data_get_bool(data, "stream");
	}
	cfg.canvasUuid = obs_data_get_string(data, "canvas_uuid");

	return cfg;
}

obs_data_t *VerticalConfig::ToData() const
{
	obs_data_t *data = obs_data_create();
	obs_data_set_int(data, "version", kVersion);
	obs_data_set_int(data, "width", width);
	obs_data_set_int(data, "height", height);
	obs_data_set_bool(data, "record", record);
	obs_data_set_bool(data, "stream", stream);
	obs_data_set_string(data, "canvas_uuid", canvasUuid.c_str());
	return data;
}

CanvasResolution ResolveCanvas(const VerticalConfig &cfg, const std::vector<CanvasRef> &canvases)
{
	if (!cfg.canvasUuid.empty()) {
		for (const auto &canvas : canvases) {
			if (canvas.uuid == cfg.canvasUuid) {
				return {CanvasAction::UseExisting, canvas.uuid};
			}
		}
	}

	for (const auto &canvas : canvases) {
		if (canvas.name == kAitumCanvasName) {
			return {CanvasAction::AdoptAitum, canvas.uuid};
		}
	}

	return {CanvasAction::Create, {}};
}

obs_video_info MakeVideoInfo(const obs_video_info &main, const VerticalConfig &cfg)
{
	obs_video_info ovi = main;
	ovi.base_width = cfg.width;
	ovi.base_height = cfg.height;
	ovi.output_width = cfg.width;
	ovi.output_height = cfg.height;
	return ovi;
}

std::string UniqueName(const std::string &base, const std::vector<std::string> &taken)
{
	auto isTaken = [&taken](const std::string &name) {
		return std::find(taken.begin(), taken.end(), name) != taken.end();
	};

	if (!isTaken(base)) {
		return base;
	}

	for (int i = 2;; i++) {
		std::string candidate = base + " " + std::to_string(i);
		if (!isTaken(candidate)) {
			return candidate;
		}
	}
}

std::vector<RecordingTake> ListRecordingTakes(const std::string &directory)
{
	namespace fs = std::filesystem;
	std::error_code error;
	if (directory.empty() || !fs::is_directory(directory, error)) {
		return {};
	}

	struct Key {
		std::string name;
		std::string extension;

		bool operator<(const Key &other) const
		{
			if (name != other.name) {
				return name < other.name;
			}
			return extension < other.extension;
		}
	};

	std::map<Key, RecordingTake> takes;
	for (const auto &entry : fs::directory_iterator(directory, error)) {
		if (error || !entry.is_regular_file(error)) {
			continue;
		}
		const fs::path file = entry.path();
		const std::string filename = file.filename().string();
		if (filename.empty() || filename[0] == '.') {
			continue;
		}
		const std::string extension = file.extension().string();
		if (!IsVideoExtension(extension)) {
			continue;
		}

		std::string stem = file.stem().string();
		const bool vertical = stem.size() > strlen(kVerticalSuffix) &&
				      stem.compare(stem.size() - strlen(kVerticalSuffix), strlen(kVerticalSuffix),
						   kVerticalSuffix) == 0;
		if (vertical) {
			stem.resize(stem.size() - strlen(kVerticalSuffix));
		}
		if (stem.empty()) {
			continue;
		}

		RecordingTake &take = takes[{stem, Lower(extension)}];
		take.name = stem;
		std::error_code sizeError;
		const auto bytes = entry.file_size(sizeError);
		if (vertical) {
			take.verticalPath = file.string();
			take.verticalBytes = sizeError ? 0 : static_cast<uint64_t>(bytes);
		} else {
			take.normalPath = file.string();
			take.normalBytes = sizeError ? 0 : static_cast<uint64_t>(bytes);
		}
	}

	std::vector<RecordingTake> result;
	result.reserve(takes.size());
	for (auto &item : takes) {
		result.push_back(std::move(item.second));
	}
	std::sort(result.begin(), result.end(), [](const RecordingTake &a, const RecordingTake &b) {
		if (a.name != b.name) {
			return a.name > b.name;
		}
		return a.normalPath + a.verticalPath > b.normalPath + b.verticalPath;
	});
	return result;
}

RenameResult RenameRecordingTake(const RecordingTake &take, const std::string &requestedName)
{
	namespace fs = std::filesystem;
	const std::string name = TrimCopy(requestedName);
	if (name.empty()) {
		return RenameResult::EmptyName;
	}
	if (!IsSafeTakeName(name)) {
		return RenameResult::InvalidName;
	}
	if (name == take.name) {
		return RenameResult::Unchanged;
	}
	if (take.normalPath.empty() && take.verticalPath.empty()) {
		return RenameResult::Missing;
	}

	std::error_code error;
	if (!take.normalPath.empty() && !fs::is_regular_file(take.normalPath, error)) {
		return RenameResult::Missing;
	}
	if (!take.verticalPath.empty() && !fs::is_regular_file(take.verticalPath, error)) {
		return RenameResult::Missing;
	}

	const std::string normalTarget = take.normalPath.empty() ? std::string() : PathWithStem(take.normalPath, name);
	const std::string verticalTarget = take.verticalPath.empty() ? std::string()
								     : PathWithStem(take.verticalPath, name);
	if (DestinationConflicts(take.normalPath, normalTarget) ||
	    DestinationConflicts(take.verticalPath, verticalTarget)) {
		return RenameResult::Conflict;
	}

	if (!take.normalPath.empty()) {
		fs::rename(take.normalPath, normalTarget, error);
		if (error) {
			return RenameResult::Failed;
		}
	}
	if (!take.verticalPath.empty()) {
		fs::rename(take.verticalPath, verticalTarget, error);
		if (error) {
			std::error_code rollback;
			if (!take.normalPath.empty()) {
				fs::rename(normalTarget, take.normalPath, rollback);
			}
			return RenameResult::Failed;
		}
	}
	return RenameResult::Renamed;
}

std::string VerticalRecordingPath(const std::string &mainPath)
{
	if (mainPath.empty()) {
		return {};
	}

	constexpr const char *kSuffix = "-vertical";
	size_t nameStart = mainPath.find_last_of("/\\");
	nameStart = nameStart == std::string::npos ? 0 : nameStart + 1;

	size_t dot = mainPath.find_last_of('.');
	bool hasExtension = dot != std::string::npos && dot > nameStart;
	if (!hasExtension) {
		return mainPath + kSuffix;
	}
	return mainPath.substr(0, dot) + kSuffix + mainPath.substr(dot);
}

void ScenePairs::Set(const std::string &mainUuid, const std::string &verticalUuid)
{
	if (mainUuid.empty()) {
		return;
	}
	if (verticalUuid.empty()) {
		Unset(mainUuid);
		return;
	}
	pairs[mainUuid] = verticalUuid;
}

void ScenePairs::Unset(const std::string &mainUuid)
{
	pairs.erase(mainUuid);
}

std::optional<std::string> ScenePairs::Lookup(const std::string &mainUuid) const
{
	auto it = pairs.find(mainUuid);
	if (it == pairs.end()) {
		return std::nullopt;
	}
	return it->second;
}

void ScenePairs::RemoveScene(const std::string &uuid)
{
	Prune([&uuid](const std::string &candidate) { return candidate != uuid; });
}

void ScenePairs::Prune(const std::function<bool(const std::string &)> &exists)
{
	for (auto it = pairs.begin(); it != pairs.end();) {
		if (!exists(it->first) || !exists(it->second)) {
			it = pairs.erase(it);
		} else {
			++it;
		}
	}
}

obs_data_array_t *ScenePairs::ToData() const
{
	obs_data_array_t *array = obs_data_array_create();
	for (const auto &[mainUuid, verticalUuid] : pairs) {
		obs_data_t *entry = obs_data_create();
		obs_data_set_string(entry, "main", mainUuid.c_str());
		obs_data_set_string(entry, "vertical", verticalUuid.c_str());
		obs_data_array_push_back(array, entry);
		obs_data_release(entry);
	}
	return array;
}

ScenePairs ScenePairs::FromData(obs_data_array_t *array)
{
	ScenePairs result;
	if (!array) {
		return result;
	}

	size_t count = obs_data_array_count(array);
	for (size_t i = 0; i < count; i++) {
		obs_data_t *entry = obs_data_array_item(array, i);
		result.Set(obs_data_get_string(entry, "main"), obs_data_get_string(entry, "vertical"));
		obs_data_release(entry);
	}
	return result;
}

namespace {
std::string Trimmed(const char *text)
{
	std::string value = text ? text : "";
	constexpr const char *kWhitespace = " \t\r\n";
	size_t first = value.find_first_not_of(kWhitespace);
	if (first == std::string::npos) {
		return {};
	}
	size_t last = value.find_last_not_of(kWhitespace);
	return value.substr(first, last - first + 1);
}

bool HasScheme(const std::string &url, const char *scheme)
{
	return url.rfind(scheme, 0) == 0;
}
} // namespace

VerticalStreamSettings VerticalStreamSettings::FromData(obs_data_t *data)
{
	VerticalStreamSettings settings;
	if (!data) {
		return settings;
	}

	settings.enabled = obs_data_get_bool(data, "enabled");
	settings.server = Trimmed(obs_data_get_string(data, "server"));
	settings.key = Trimmed(obs_data_get_string(data, "key"));

	if (obs_data_has_user_value(data, "video_bitrate")) {
		long long bitrate = obs_data_get_int(data, "video_bitrate");
		if (bitrate >= kMinBitrate && bitrate <= kMaxBitrate) {
			settings.videoBitrate = int(bitrate);
		}
	}
	return settings;
}

obs_data_t *VerticalStreamSettings::ToData() const
{
	obs_data_t *data = obs_data_create();
	obs_data_set_bool(data, "enabled", enabled);
	obs_data_set_string(data, "server", server.c_str());
	obs_data_set_string(data, "key", key.c_str());
	obs_data_set_int(data, "video_bitrate", videoBitrate);
	return data;
}

StreamSettingsError VerticalStreamSettings::Validate() const
{
	if (server.empty()) {
		return StreamSettingsError::MissingServer;
	}

	bool rtmp = HasScheme(server, "rtmp://") || HasScheme(server, "rtmps://");
	bool keyInUrl = HasScheme(server, "srt://") || HasScheme(server, "rist://");
	if (!rtmp && !keyInUrl) {
		return StreamSettingsError::UnsupportedProtocol;
	}
	if (rtmp && key.empty()) {
		return StreamSettingsError::MissingKey;
	}
	return StreamSettingsError::None;
}

bool StreamSession::OnMainStarted(bool enabled)
{
	if (Active() || !enabled) {
		return false;
	}
	origin = Origin::WithMain;
	return true;
}

bool StreamSession::OnMainStopped()
{
	if (origin != Origin::WithMain) {
		return false;
	}
	origin = Origin::None;
	return true;
}

bool StreamSession::OnManualToggle()
{
	if (Active()) {
		origin = Origin::None;
		return false;
	}
	origin = Origin::Manual;
	return true;
}

RecordingSession::Command RecordingSession::OnButton()
{
	if (state == State::Stopping) {
		return Command::None;
	}
	if (state == State::Active) {
		state = State::Stopping;
		return Command::Stop;
	}
	state = State::Active;
	return Command::Start;
}

void RecordingSession::OnEnded() noexcept
{
	state = State::Idle;
}

} // namespace OBS::Vertical
