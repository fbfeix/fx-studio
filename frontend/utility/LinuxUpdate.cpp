#include "LinuxUpdate.hpp"

#include <cctype>

namespace {

struct Cursor {
	const std::string &text;
	size_t index = 0;
	bool ok = true;

	void Skip()
	{
		while (index < text.size() && std::isspace(static_cast<unsigned char>(text[index]))) {
			++index;
		}
	}

	bool Eat(char expected)
	{
		Skip();
		if (index < text.size() && text[index] == expected) {
			++index;
			return true;
		}
		ok = false;
		return false;
	}

	bool ParseString(std::string &out)
	{
		Skip();
		if (index >= text.size() || text[index] != '"') {
			ok = false;
			return false;
		}
		++index;
		out.clear();
		while (index < text.size() && text[index] != '"') {
			const unsigned char ch = static_cast<unsigned char>(text[index]);
			if (ch < 0x20 || text[index] == '\\') {
				ok = false;
				return false;
			}
			out.push_back(text[index]);
			++index;
		}
		if (index >= text.size() || text[index] != '"') {
			ok = false;
			return false;
		}
		++index;
		return true;
	}
};

bool IsHex(const std::string &value, size_t length)
{
	if (value.size() != length) {
		return false;
	}
	for (char ch : value) {
		if (!std::isxdigit(static_cast<unsigned char>(ch))) {
			return false;
		}
	}
	return true;
}

std::string Lower(std::string value)
{
	for (char &ch : value) {
		ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
	}
	return value;
}

bool ParsePackage(Cursor &cursor, LinuxPackage &package)
{
	if (!cursor.Eat('{')) {
		return false;
	}
	bool urlSeen = false;
	bool shaSeen = false;
	cursor.Skip();
	if (cursor.index < cursor.text.size() && cursor.text[cursor.index] == '}') {
		return false;
	}
	while (cursor.ok) {
		std::string key;
		if (!cursor.ParseString(key) || !cursor.Eat(':')) {
			return false;
		}
		std::string value;
		if (!cursor.ParseString(value)) {
			return false;
		}
		if (key == "url") {
			if (urlSeen) {
				cursor.ok = false;
				return false;
			}
			urlSeen = true;
			package.url = value;
		} else if (key == "sha256") {
			if (shaSeen) {
				cursor.ok = false;
				return false;
			}
			shaSeen = true;
			package.sha256 = Lower(value);
		} else {
			cursor.ok = false;
			return false;
		}
		cursor.Skip();
		if (cursor.index < cursor.text.size() && cursor.text[cursor.index] == ',') {
			++cursor.index;
			continue;
		}
		break;
	}
	return cursor.Eat('}') && urlSeen && shaSeen;
}

bool PathSegmentsOk(const std::string &path)
{
	if (path.empty() || path[0] != '/') {
		return false;
	}
	size_t start = 0;
	while (start <= path.size()) {
		const size_t slash = path.find('/', start);
		const std::string segment =
			path.substr(start, slash == std::string::npos ? std::string::npos : slash - start);
		if (segment == "." || segment == "..") {
			return false;
		}
		if (slash == std::string::npos) {
			break;
		}
		start = slash + 1;
	}
	return true;
}

} // namespace

std::optional<LinuxUpdateManifest> ParseLinuxUpdateManifest(const std::string &text)
{
	Cursor cursor{text};
	if (!cursor.Eat('{')) {
		return std::nullopt;
	}
	LinuxUpdateManifest manifest;
	bool commitSeen = false;
	bool nobleSeen = false;
	bool nextSeen = false;
	cursor.Skip();
	if (cursor.index < cursor.text.size() && cursor.text[cursor.index] == '}') {
		++cursor.index;
	} else {
		while (cursor.ok) {
			std::string key;
			if (!cursor.ParseString(key) || !cursor.Eat(':')) {
				return std::nullopt;
			}
			if (key == "commit") {
				if (commitSeen || !cursor.ParseString(manifest.commit)) {
					return std::nullopt;
				}
				commitSeen = true;
				manifest.commit = Lower(manifest.commit);
			} else if (key == "ubuntu-24.04" || key == "ubuntu-26.04") {
				LinuxPackage package;
				if (!ParsePackage(cursor, package)) {
					return std::nullopt;
				}
				if (key == "ubuntu-24.04") {
					if (nobleSeen) {
						return std::nullopt;
					}
					nobleSeen = true;
					manifest.ubuntu2404 = package;
				} else {
					if (nextSeen) {
						return std::nullopt;
					}
					nextSeen = true;
					manifest.ubuntu2604 = package;
				}
			} else {
				return std::nullopt;
			}
			cursor.Skip();
			if (cursor.index < cursor.text.size() && cursor.text[cursor.index] == ',') {
				++cursor.index;
				continue;
			}
			break;
		}
		if (!cursor.Eat('}')) {
			return std::nullopt;
		}
	}
	cursor.Skip();
	if (!cursor.ok || cursor.index != cursor.text.size()) {
		return std::nullopt;
	}
	return manifest;
}

LinuxUpdateStatus DecideLinuxUpdate(const LinuxUpdateManifest &manifest, const std::string &localCommit,
				    const std::string &ubuntuVersion, LinuxPackage *offer)
{
	if (!IsHex(manifest.commit, 40) || !IsHex(localCommit, 40) || offer == nullptr) {
		return LinuxUpdateStatus::Invalid;
	}
	const LinuxPackage *package = nullptr;
	const char *expectedUrl = nullptr;
	if (ubuntuVersion == "24.04") {
		package = &manifest.ubuntu2404;
		expectedUrl = kLinuxUpdateUbuntu2404Url;
	} else if (ubuntuVersion == "26.04") {
		package = &manifest.ubuntu2604;
		expectedUrl = kLinuxUpdateUbuntu2604Url;
	} else {
		return LinuxUpdateStatus::Invalid;
	}
	if (package->url != expectedUrl || !IsHex(package->sha256, 64)) {
		return LinuxUpdateStatus::Invalid;
	}
	if (Lower(localCommit) == manifest.commit) {
		return LinuxUpdateStatus::UpToDate;
	}
	*offer = *package;
	return LinuxUpdateStatus::Available;
}

std::string UbuntuVersionFromOsRelease(const std::string &text)
{
	const std::string key = "VERSION_ID=";
	size_t at = 0;
	while (at < text.size()) {
		const size_t lineEnd = text.find('\n', at);
		std::string line = text.substr(at, lineEnd == std::string::npos ? std::string::npos : lineEnd - at);
		if (!line.empty() && line.back() == '\r') {
			line.pop_back();
		}
		if (line.compare(0, key.size(), key) == 0) {
			std::string value = line.substr(key.size());
			if (value.size() >= 2 && value.front() == '"' && value.back() == '"') {
				value = value.substr(1, value.size() - 2);
			}
			if (value == "24.04" || value == "26.04") {
				return value;
			}
			return {};
		}
		if (lineEnd == std::string::npos) {
			break;
		}
		at = lineEnd + 1;
	}
	return {};
}

std::optional<std::vector<std::string>> LinuxUpdateInstallArgv(const std::string &cacheDir, const std::string &debPath)
{
	if (!PathSegmentsOk(cacheDir) || cacheDir.back() == '/') {
		return std::nullopt;
	}
	const std::string expected = cacheDir + "/fx-studio-update.deb";
	if (debPath != expected || !PathSegmentsOk(debPath)) {
		return std::nullopt;
	}
	return std::vector<std::string>{"pkexec", "apt-get", "install", "--reinstall", "-y", debPath};
}
