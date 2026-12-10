#pragma once

#include <optional>
#include <string>
#include <vector>

/* The upstream updater downloads official OBS. A Linux update comes only
 * from a stable release tagged vMAJOR.MINOR.PATCH. The package URL is
 * built from that tag and has to match it exactly.
 */
inline constexpr const char *kLinuxUpdateLatestUrl = "https://api.github.com/repos/fbfeix/fx-studio/releases/latest";

/* Empty unless the tag is exactly vMAJOR.MINOR.PATCH. */
std::string LinuxUpdateManifestUrl(const std::string &tag);
std::string LinuxUpdatePackageUrl(const std::string &tag, const std::string &ubuntuVersion);

/* Only the top-level tag_name is read. Download URLs in the document are ignored. */
std::optional<std::string> LinuxUpdateTagFromLatestRelease(const std::string &text);

struct LinuxPackage {
	std::string url;
	std::string sha256;
};

struct LinuxUpdateManifest {
	std::string commit;
	LinuxPackage ubuntu2404;
	LinuxPackage ubuntu2604;
};

enum class LinuxUpdateStatus { UpToDate, Available, Invalid };

std::optional<LinuxUpdateManifest> ParseLinuxUpdateManifest(const std::string &text);

/* ubuntuVersion is "24.04" or "26.04". releaseTag is the stable tag the
 * manifest belongs to. A missing local commit is Invalid, so an unknown
 * build is not treated as a perpetual update.
 */
LinuxUpdateStatus DecideLinuxUpdate(const LinuxUpdateManifest &manifest, const std::string &localCommit,
				    const std::string &ubuntuVersion, const std::string &releaseTag,
				    LinuxPackage *offer);

std::string UbuntuVersionFromOsRelease(const std::string &text);

/* apt sees every fork build as 1:0.0.1, so the install has to reinstall.
 * The path is only the cache file, never a caller-supplied package name.
 */
std::optional<std::vector<std::string>> LinuxUpdateInstallArgv(const std::string &cacheDir, const std::string &debPath);
