#include "LinuxUpdate.hpp"

#include <iostream>
#include <string>

namespace {

int fails = 0;

void expect(bool cond, const char *message)
{
	if (!cond) {
		std::cerr << message << '\n';
		++fails;
	}
}

const char *kTag = "v1.2.3";

const char *kManifest = R"({
  "commit": "0123456789abcdef0123456789abcdef01234567",
  "ubuntu-26.04": {
    "sha256": "BBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBB",
    "url": "https://github.com/fbfeix/fx-studio/releases/download/v1.2.3/OBS-Studio-Ubuntu-26.04-x86_64.deb"
  },
  "ubuntu-24.04": {
    "url": "https://github.com/fbfeix/fx-studio/releases/download/v1.2.3/OBS-Studio-Ubuntu-24.04-x86_64.deb",
    "sha256": "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"
  }
}
)";

} // namespace

int main()
{
	expect(std::string(kLinuxUpdateLatestUrl).find("obsproject.com") == std::string::npos,
	       "latest release must not point at official OBS");
	expect(std::string(kLinuxUpdateLatestUrl) == "https://api.github.com/repos/fbfeix/fx-studio/releases/latest",
	       "latest release url");
	expect(LinuxUpdateManifestUrl(kTag) ==
		       "https://github.com/fbfeix/fx-studio/releases/download/v1.2.3/fx-studio-update.json",
	       "manifest url");
	expect(LinuxUpdateManifestUrl("installer").empty(), "installer tag has no manifest url");
	expect(LinuxUpdateManifestUrl("v1.2").empty(), "short tag has no manifest url");
	expect(LinuxUpdateManifestUrl("v1.2.3-rc.1").empty(), "prerelease tag has no manifest url");
	expect(LinuxUpdateManifestUrl("../v1.2.3").empty(), "traversal tag has no manifest url");
	expect(LinuxUpdatePackageUrl(kTag, "24.04") ==
		       "https://github.com/fbfeix/fx-studio/releases/download/v1.2.3/OBS-Studio-Ubuntu-24.04-x86_64.deb",
	       "24.04 package url");
	expect(LinuxUpdatePackageUrl("installer", "24.04").empty(), "installer tag has no package url");
	expect(LinuxUpdatePackageUrl("v1a2b3", "26.04").empty(), "dotted tag pattern is exact");

	const std::string latest = std::string("{\"author\":{\"login\":\"fbfeix\"},\"tag_name\":\"") + kTag +
				   "\",\"assets\":[{\"browser_download_url\":"
				   "\"https://github.com/fbfeix/fx-studio/releases/download/installer/"
				   "OBS-Studio-Ubuntu-24.04-x86_64.deb\"}]}";
	auto found = LinuxUpdateTagFromLatestRelease(latest);
	expect(found.has_value() && *found == kTag, "tag comes from tag_name only");
	expect(!LinuxUpdateTagFromLatestRelease("{\"tag_name\":\"installer\"}").has_value(), "installer tag rejected");
	expect(!LinuxUpdateTagFromLatestRelease("{\"tag_name\":\"v1.2\"}").has_value(), "short tag rejected");
	expect(!LinuxUpdateTagFromLatestRelease("{\"tag_name\":\"v1.2.3-rc.1\"}").has_value(), "rc tag rejected");
	expect(!LinuxUpdateTagFromLatestRelease("{\"tag_name\":\"../v1.2.3\"}").has_value(), "traversal tag rejected");
	expect(!LinuxUpdateTagFromLatestRelease("{\"tag_name\":\"V1.2.3\"}").has_value(), "uppercase tag rejected");
	expect(!LinuxUpdateTagFromLatestRelease("{\"assets\":[{\"tag_name\":\"v1.2.3\"}]}").has_value(),
	       "nested tag_name is ignored");
	expect(!LinuxUpdateTagFromLatestRelease("{\"tag_name\":\"v1.2.3\",\"tag_name\":\"v9.9.9\"}").has_value(),
	       "duplicate tag_name rejected");
	expect(!LinuxUpdateTagFromLatestRelease("{\"body\":\"\\\"tag_name\\\": \\\"v1.2.3\\\"\"}").has_value(),
	       "tag inside a string is ignored");
	found = LinuxUpdateTagFromLatestRelease("{\"body\":\"line\\nnext\",\"tag_name\":\"v1.2.3\",\"draft\":false}");
	expect(found.has_value() && *found == kTag, "escaped release notes still yield the tag");
	expect(!LinuxUpdateTagFromLatestRelease("{\"message\":\"Not Found\"}").has_value(), "missing tag_name");

	auto manifest = ParseLinuxUpdateManifest(kManifest);
	expect(manifest.has_value(), "parse manifest");
	if (!manifest) {
		return 1;
	}

	LinuxPackage offer;
	auto status = DecideLinuxUpdate(*manifest, "ffffffffffffffffffffffffffffffffffffffff", "24.04", kTag, &offer);
	expect(status == LinuxUpdateStatus::Available, "different commit is an update");
	expect(offer.url == LinuxUpdatePackageUrl(kTag, "24.04"), "24.04 package");
	expect(offer.sha256 == "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", "sha is lowercase");

	status = DecideLinuxUpdate(*manifest, "0123456789abcdef0123456789abcdef01234567", "24.04", kTag, &offer);
	expect(status == LinuxUpdateStatus::UpToDate, "same commit is current");

	status = DecideLinuxUpdate(*manifest, "0123456789ABCDEF0123456789ABCDEF01234567", "26.04", kTag, &offer);
	expect(status == LinuxUpdateStatus::UpToDate, "commit compare ignores case");
	status = DecideLinuxUpdate(*manifest, "ffffffffffffffffffffffffffffffffffffffff", "26.04", kTag, &offer);
	expect(status == LinuxUpdateStatus::Available, "26.04 package");
	expect(offer.url == LinuxUpdatePackageUrl(kTag, "26.04"), "26.04 url");

	status = DecideLinuxUpdate(*manifest, "ffffffffffffffffffffffffffffffffffffffff", "22.04", kTag, &offer);
	expect(status == LinuxUpdateStatus::Invalid, "unknown ubuntu");
	status = DecideLinuxUpdate(*manifest, "abc", "24.04", kTag, &offer);
	expect(status == LinuxUpdateStatus::Invalid, "short local commit");
	status = DecideLinuxUpdate(*manifest, "", "24.04", kTag, &offer);
	expect(status == LinuxUpdateStatus::Invalid, "missing local commit");
	status = DecideLinuxUpdate(*manifest, "ffffffffffffffffffffffffffffffffffffffff", "24.04", "v9.9.9", &offer);
	expect(status == LinuxUpdateStatus::Invalid, "other tag is rejected");
	status = DecideLinuxUpdate(*manifest, "ffffffffffffffffffffffffffffffffffffffff", "24.04", "installer", &offer);
	expect(status == LinuxUpdateStatus::Invalid, "installer tag is rejected");

	auto poisoned = *manifest;
	poisoned.ubuntu2404.url =
		"https://github.com/fbfeix/fx-studio/releases/download/installer/OBS-Studio-Ubuntu-24.04-x86_64.deb";
	status = DecideLinuxUpdate(poisoned, "ffffffffffffffffffffffffffffffffffffffff", "24.04", kTag, &offer);
	expect(status == LinuxUpdateStatus::Invalid, "installer url is rejected");

	poisoned = *manifest;
	poisoned.ubuntu2404.url = "https://obsproject.com/update_studio/obs.deb";
	status = DecideLinuxUpdate(poisoned, "ffffffffffffffffffffffffffffffffffffffff", "24.04", kTag, &offer);
	expect(status == LinuxUpdateStatus::Invalid, "official OBS url is rejected");

	poisoned = *manifest;
	poisoned.ubuntu2404.url += "?evil=1";
	status = DecideLinuxUpdate(poisoned, "ffffffffffffffffffffffffffffffffffffffff", "24.04", kTag, &offer);
	expect(status == LinuxUpdateStatus::Invalid, "query string is rejected");

	expect(!ParseLinuxUpdateManifest("{\"commit\": \"0123456789abcdef0123456789abcdef01234567\"} trailing")
			.has_value(),
	       "trailing junk");
	expect(!ParseLinuxUpdateManifest("").has_value(), "empty body");

	expect(UbuntuVersionFromOsRelease("NAME=\"Ubuntu\"\nVERSION_ID=\"24.04\"\n") == "24.04", "quoted version");
	expect(UbuntuVersionFromOsRelease("VERSION_ID=26.04\n") == "26.04", "bare version");
	expect(UbuntuVersionFromOsRelease("VERSION_ID=\"22.04\"\n").empty(), "other ubuntu");

	const std::string cache = "/home/felix/.cache/fx-studio";
	auto argv = LinuxUpdateInstallArgv(cache, cache + "/fx-studio-update.deb");
	expect(argv.has_value(), "install argv");
	if (argv) {
		expect(argv->size() == 6, "install argc");
		expect((*argv)[0] == "pkexec" && (*argv)[1] == "apt-get" && (*argv)[2] == "install" &&
			       (*argv)[3] == "--reinstall" && (*argv)[4] == "-y",
		       "install command");
		expect((*argv)[5] == cache + "/fx-studio-update.deb", "deb path");
	}
	expect(!LinuxUpdateInstallArgv(cache, cache + "/other.deb").has_value(), "wrong filename");
	expect(!LinuxUpdateInstallArgv("/tmp/../home/felix/.cache/fx-studio",
				       "/tmp/../home/felix/.cache/fx-studio/fx-studio-update.deb")
			.has_value(),
	       "parent segment");
	expect(!LinuxUpdateInstallArgv("cache", "cache/fx-studio-update.deb").has_value(), "relative cache");

	if (fails) {
		std::cerr << fails << " failed\n";
		return 1;
	}
	std::cout << "linux update ok\n";
	return 0;
}
