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

const char *kManifest = R"({
  "commit": "0123456789abcdef0123456789abcdef01234567",
  "ubuntu-26.04": {
    "sha256": "BBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBB",
    "url": "https://github.com/fbfeix/fx-studio/releases/download/installer/OBS-Studio-Ubuntu-26.04-x86_64.deb"
  },
  "ubuntu-24.04": {
    "url": "https://github.com/fbfeix/fx-studio/releases/download/installer/OBS-Studio-Ubuntu-24.04-x86_64.deb",
    "sha256": "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"
  }
}
)";

} // namespace

int main()
{
	expect(std::string(kLinuxUpdateManifestUrl).find("obsproject.com") == std::string::npos,
	       "manifest must not point at official OBS");
	expect(std::string(kLinuxUpdateManifestUrl) ==
		       "https://github.com/fbfeix/fx-studio/releases/download/installer/fx-studio-update.json",
	       "manifest url");

	auto manifest = ParseLinuxUpdateManifest(kManifest);
	expect(manifest.has_value(), "parse manifest");
	if (!manifest) {
		return 1;
	}

	LinuxPackage offer;
	auto status = DecideLinuxUpdate(*manifest, "ffffffffffffffffffffffffffffffffffffffff", "24.04", &offer);
	expect(status == LinuxUpdateStatus::Available, "different commit is an update");
	expect(offer.url == kLinuxUpdateUbuntu2404Url, "24.04 package");
	expect(offer.sha256 == "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", "sha is lowercase");

	status = DecideLinuxUpdate(*manifest, "0123456789abcdef0123456789abcdef01234567", "24.04", &offer);
	expect(status == LinuxUpdateStatus::UpToDate, "same commit is current");

	status = DecideLinuxUpdate(*manifest, "0123456789ABCDEF0123456789ABCDEF01234567", "26.04", &offer);
	expect(status == LinuxUpdateStatus::UpToDate, "commit compare ignores case");
	status = DecideLinuxUpdate(*manifest, "ffffffffffffffffffffffffffffffffffffffff", "26.04", &offer);
	expect(status == LinuxUpdateStatus::Available, "26.04 package");
	expect(offer.url == kLinuxUpdateUbuntu2604Url, "26.04 url");

	status = DecideLinuxUpdate(*manifest, "ffffffffffffffffffffffffffffffffffffffff", "22.04", &offer);
	expect(status == LinuxUpdateStatus::Invalid, "unknown ubuntu");
	status = DecideLinuxUpdate(*manifest, "abc", "24.04", &offer);
	expect(status == LinuxUpdateStatus::Invalid, "short local commit");
	status = DecideLinuxUpdate(*manifest, "", "24.04", &offer);
	expect(status == LinuxUpdateStatus::Invalid, "missing local commit");

	auto poisoned = *manifest;
	poisoned.ubuntu2404.url = "https://obsproject.com/update_studio/obs.deb";
	status = DecideLinuxUpdate(poisoned, "ffffffffffffffffffffffffffffffffffffffff", "24.04", &offer);
	expect(status == LinuxUpdateStatus::Invalid, "official OBS url is rejected");

	poisoned = *manifest;
	poisoned.ubuntu2404.url += "?evil=1";
	status = DecideLinuxUpdate(poisoned, "ffffffffffffffffffffffffffffffffffffffff", "24.04", &offer);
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
