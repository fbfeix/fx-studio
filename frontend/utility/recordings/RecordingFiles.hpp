#pragma once

#include <string>

namespace OBS::Recordings {

enum class DeleteResult { Deleted, Missing, Refused, Failed };

/* Local files of one take. Empty paths are skipped. Every set path must be an
 * absolute file in the same folder, with no ".." segment. */
struct TakeFiles {
	std::string normalPath;
	std::string verticalPath;
	std::string audioPath;
};

DeleteResult DeleteRecordingFiles(const TakeFiles &files);

} // namespace OBS::Recordings
