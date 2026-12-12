#pragma once

#include <obs-data.h>
#include <obs.h>

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace OBS::Vertical {

struct VerticalConfig {
	static constexpr int64_t kVersion = 1;
	static constexpr uint32_t kDefaultWidth = 1080;
	static constexpr uint32_t kDefaultHeight = 1920;

	uint32_t width = kDefaultWidth;
	uint32_t height = kDefaultHeight;
	bool record = true;
	bool stream = false;
	std::string canvasUuid;

	static VerticalConfig FromData(obs_data_t *data);
	obs_data_t *ToData() const;
};

inline constexpr const char *kAitumCanvasName = "Aitum Vertical";

struct CanvasRef {
	std::string name;
	std::string uuid;
};

enum class CanvasAction { UseExisting, AdoptAitum, Create };

struct CanvasResolution {
	CanvasAction action;
	std::string uuid;
};

/* Decides which canvas backs the vertical view after a collection is loaded. */
CanvasResolution ResolveCanvas(const VerticalConfig &cfg, const std::vector<CanvasRef> &canvases);

/* Video settings for the vertical canvas: timing and color follow the main canvas,
 * resolution comes from the vertical config (no downscaling). */
obs_video_info MakeVideoInfo(const obs_video_info &main, const VerticalConfig &cfg);

/* Returns base, or "base N" with the smallest N >= 2 that is not taken. */
std::string UniqueName(const std::string &base, const std::vector<std::string> &taken);

/* File path of the vertical recording next to the main recording:
 * "/dir/name.mkv" -> "/dir/name-vertical.mkv". The directory stays the one
 * of the main recording. */
std::string VerticalRecordingPath(const std::string &mainPath);

/* One finished take in the recording directory. A take can have the landscape
 * file, the vertical file, or both. name is the shared stem ("2026-12-08 09-44-45"). */
struct RecordingTake {
	std::string name;
	std::string normalPath;
	std::string verticalPath;
	uint64_t normalBytes = 0;
	uint64_t verticalBytes = 0;
};

/* Video files in directory, newest name first. "name.ext" and
 * "name-vertical.ext" are one take. A missing directory yields an empty list. */
std::vector<RecordingTake> ListRecordingTakes(const std::string &directory);

/* Renames the landscape file and its vertical sibling together. The extension
 * stays. A name ending in "-vertical", or one that contains a slash, is refused
 * so the two files cannot be split into different takes. */
enum class RenameResult { Renamed, Unchanged, EmptyName, InvalidName, Missing, Conflict, Failed };

RenameResult RenameRecordingTake(const RecordingTake &take, const std::string &requestedName);

/* Links main canvas scenes to vertical scenes (by UUID), so switching the main
 * program scene can switch the vertical canvas too. Several main scenes may
 * share one vertical scene. */
class ScenePairs {
public:
	void Set(const std::string &mainUuid, const std::string &verticalUuid);
	void Unset(const std::string &mainUuid);
	[[nodiscard]] std::optional<std::string> Lookup(const std::string &mainUuid) const;

	/* Drop every pair that references the scene on either side. */
	void RemoveScene(const std::string &uuid);
	/* Drop pairs whose scenes no longer exist. */
	void Prune(const std::function<bool(const std::string &uuid)> &exists);

	[[nodiscard]] size_t Size() const noexcept { return pairs.size(); }

	[[nodiscard]] obs_data_array_t *ToData() const;
	static ScenePairs FromData(obs_data_array_t *array);

private:
	std::map<std::string, std::string> pairs;
};

enum class StreamSettingsError { None, MissingServer, UnsupportedProtocol, MissingKey };

/* Destination of the vertical stream. Stored per profile (it holds the stream
 * key), never in the scene collection. */
struct VerticalStreamSettings {
	static constexpr const char *kFileName = "vertical_service.json";
	static constexpr int kDefaultBitrate = 6000;
	static constexpr int kMinBitrate = 500;
	static constexpr int kMaxBitrate = 50000;

	bool enabled = false;
	std::string server;
	std::string key;
	int videoBitrate = kDefaultBitrate;

	static VerticalStreamSettings FromData(obs_data_t *data);
	[[nodiscard]] obs_data_t *ToData() const;
	[[nodiscard]] StreamSettingsError Validate() const;
};

/* Decides when the vertical stream starts and stops. A stream started with
 * the main stream ends with it; a manually started one runs independently. */
class StreamSession {
public:
	enum class Origin { None, WithMain, Manual };

	/* Returns true if the vertical stream should be started now. */
	bool OnMainStarted(bool enabled);
	/* Returns true if the vertical stream should be stopped now. */
	bool OnMainStopped();
	/* Returns true to start, false to stop the vertical stream. */
	bool OnManualToggle();
	/* The vertical stream ended on its own (error or stop). */
	void OnEnded() noexcept { origin = Origin::None; }

	[[nodiscard]] bool Active() const noexcept { return origin != Origin::None; }

private:
	Origin origin = Origin::None;
};

/* The vertical recording has its own button. Starting or stopping the main
 * recording never starts or stops the vertical file. */
class RecordingSession {
public:
	enum class Command { None, Start, Stop };

	[[nodiscard]] Command OnMainStarted() const noexcept { return Command::None; }
	[[nodiscard]] Command OnMainStopped() const noexcept { return Command::None; }
	Command OnButton();
	void OnEnded() noexcept;

	/* True from the click that starts it until the file has closed. */
	[[nodiscard]] bool Active() const noexcept { return state == State::Active || state == State::Stopping; }

private:
	enum class State { Idle, Active, Stopping };
	State state = State::Idle;
};

} // namespace OBS::Vertical
