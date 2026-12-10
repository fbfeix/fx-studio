#pragma once

#include <optional>
#include <string>
#include <vector>

/* The upstream updater downloads official OBS. This feed is the fork's
 * installer release, and the package URL has to match it exactly.
 */
inline constexpr const char *kLinuxUpdateManifestUrl =
	"https://github.com/fbfeix/fx-studio/releases/download/installer/fx-studio-update.json";
inline constexpr const char *kLinuxUpdateUbuntu2404Url =
	"https://github.com/fbfeix/fx-studio/releases/download/installer/OBS-Studio-Ubuntu-24.04-x86_64.deb";
inline constexpr const char *kLinuxUpdateUbuntu2604Url =
	"https://github.com/fbfeix/fx-studio/releases/download/installer/OBS-Studio-Ubuntu-26.04-x86_64.deb";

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

/* ubuntuVersion is "24.04" or "26.04". A missing local commit is Invalid,
 * so an unknown build is not treated as a perpetual update.
 */
LinuxUpdateStatus DecideLinuxUpdate(const LinuxUpdateManifest &manifest, const std::string &localCommit,
				    const std::string &ubuntuVersion, LinuxPackage *offer);

std::string UbuntuVersionFromOsRelease(const std::string &text);

/* apt sees every fork build as 1:0.0.1, so the install has to reinstall.
 * The path is only the cache file, never a caller-supplied package name.
 */
std::optional<std::vector<std::string>> LinuxUpdateInstallArgv(const std::string &cacheDir, const std::string &debPath);
