#include "RecordingFiles.hpp"

#include <filesystem>
#include <vector>

namespace OBS::Recordings {

namespace fs = std::filesystem;

namespace {

bool HasParentSegment(const fs::path &path)
{
	for (const fs::path &part : path) {
		if (part == "..") {
			return true;
		}
	}
	return false;
}

enum class PathKind { Empty, File, Missing, Refused };

PathKind Classify(const std::string &path, fs::path &parent)
{
	if (path.empty()) {
		return PathKind::Empty;
	}
	const fs::path file(path);
	if (!file.is_absolute() || HasParentSegment(file)) {
		return PathKind::Refused;
	}
	std::error_code error;
	if (fs::is_directory(file, error)) {
		return PathKind::Refused;
	}
	if (!fs::is_regular_file(file, error)) {
		return PathKind::Missing;
	}
	const fs::path folder = file.parent_path();
	if (parent.empty()) {
		parent = folder;
	} else if (parent != folder) {
		return PathKind::Refused;
	}
	return PathKind::File;
}

} // namespace

DeleteResult DeleteRecordingFiles(const TakeFiles &files)
{
	const std::string paths[] = {files.normalPath, files.verticalPath, files.audioPath};
	fs::path parent;
	std::vector<fs::path> present;
	bool sawPath = false;
	for (const std::string &path : paths) {
		const PathKind kind = Classify(path, parent);
		if (kind == PathKind::Empty) {
			continue;
		}
		sawPath = true;
		if (kind == PathKind::Refused) {
			return DeleteResult::Refused;
		}
		if (kind == PathKind::File) {
			present.emplace_back(path);
		}
	}
	if (!sawPath || present.empty()) {
		return DeleteResult::Missing;
	}
	for (const fs::path &file : present) {
		std::error_code error;
		if (!fs::remove(file, error) || error) {
			return DeleteResult::Failed;
		}
	}
	return DeleteResult::Deleted;
}

} // namespace OBS::Recordings
