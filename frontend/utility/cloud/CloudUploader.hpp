#pragma once

#include <utility/cloud/CloudStore.hpp>

#include <condition_variable>
#include <deque>
#include <filesystem>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

struct config_data;
typedef struct config_data config_t;

namespace OBS::Cloud {

struct UploadJob {
	Config config;
	std::string indexPath;
	std::string mediaPath;
	ObjectRole role = ObjectRole::Normal;
};

struct DownloadJob {
	Config config;
	std::string indexPath;
	std::string key;
	std::string destinationPath;
};

/* One transfer at a time, off the UI thread. */
class UploadScheduler {
public:
	explicit UploadScheduler(std::function<void()> onChanged);
	~UploadScheduler();

	void EnqueueUpload(UploadJob job);
	void EnqueueDownload(DownloadJob job);
	[[nodiscard]] bool IsPending(const std::string &pathOrKey) const;
	void Shutdown();

private:
	struct Item {
		enum class Kind { Upload, Download } kind = Kind::Upload;
		UploadJob upload;
		DownloadJob download;
		std::string pendingKey;
	};

	void Loop();
	void RunUpload(const UploadJob &job);
	void RunDownload(const DownloadJob &job);
	void Finish(const std::string &pendingKey);
	void Notify();

	std::function<void()> onChanged;
	mutable std::mutex mutex;
	std::condition_variable condition;
	std::deque<Item> queue;
	std::vector<std::string> pending;
	bool stopping = false;
	std::thread thread;
};

[[nodiscard]] Config ConfigFromUser(config_t *config);
[[nodiscard]] std::string IndexPathForConfigDir(const std::filesystem::path &configDir);

} // namespace OBS::Cloud
