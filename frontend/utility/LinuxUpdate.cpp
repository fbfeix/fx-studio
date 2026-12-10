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

	bool SkipString()
	{
		Skip();
		if (index >= text.size() || text[index] != '"') {
			ok = false;
			return false;
		}
		++index;
		while (index < text.size() && text[index] != '"') {
			const unsigned char ch = static_cast<unsigned char>(text[index]);
			if (ch < 0x20) {
				ok = false;
				return false;
			}
			if (text[index] == '\\') {
				++index;
				if (index >= text.size()) {
					ok = false;
					return false;
				}
				if (text[index] == 'u') {
					++index;
					for (int hex = 0; hex < 4; ++hex) {
						if (index >= text.size() ||
						    !std::isxdigit(static_cast<unsigned char>(text[index]))) {
							ok = false;
							return false;
						}
						++index;
					}
					continue;
				}
				++index;
				continue;
			}
			++index;
		}
		if (index >= text.size() || text[index] != '"') {
			ok = false;
			return false;
		}
		++index;
		return true;
	}

	bool SkipNumber()
	{
		Skip();
		if (index < text.size() && text[index] == '-') {
			++index;
		}
		if (index >= text.size() || !std::isdigit(static_cast<unsigned char>(text[index]))) {
			ok = false;
			return false;
		}
		while (index < text.size() && std::isdigit(static_cast<unsigned char>(text[index]))) {
			++index;
		}
		if (index < text.size() && text[index] == '.') {
			++index;
			if (index >= text.size() || !std::isdigit(static_cast<unsigned char>(text[index]))) {
				ok = false;
				return false;
			}
			while (index < text.size() && std::isdigit(static_cast<unsigned char>(text[index]))) {
				++index;
			}
		}
		if (index < text.size() && (text[index] == 'e' || text[index] == 'E')) {
			++index;
			if (index < text.size() && (text[index] == '+' || text[index] == '-')) {
				++index;
			}
			if (index >= text.size() || !std::isdigit(static_cast<unsigned char>(text[index]))) {
				ok = false;
				return false;
			}
			while (index < text.size() && std::isdigit(static_cast<unsigned char>(text[index]))) {
				++index;
			}
		}
		return true;
	}

	bool AtWord(const char *word, size_t length) const
	{
		if (text.compare(index, length, word) != 0) {
			return false;
		}
		if (index + length < text.size() && std::isalnum(static_cast<unsigned char>(text[index + length]))) {
			return false;
		}
		return true;
	}

	bool SkipLiteral()
	{
		Skip();
		if (AtWord("true", 4)) {
			index += 4;
			return true;
		}
		if (AtWord("false", 5)) {
			index += 5;
			return true;
		}
		if (AtWord("null", 4)) {
			index += 4;
			return true;
		}
		ok = false;
		return false;
	}

	bool SkipValue(int depth);
	bool SkipContainer(char open, char close, int depth);
};

bool Cursor::SkipValue(int depth)
{
	if (depth > 8) {
		ok = false;
		return false;
	}
	Skip();
	if (index >= text.size()) {
		ok = false;
		return false;
	}
	const char ch = text[index];
	if (ch == '"') {
		return SkipString();
	}
	if (ch == '{') {
		return SkipContainer('{', '}', depth + 1);
	}
	if (ch == '[') {
		return SkipContainer('[', ']', depth + 1);
	}
	if (ch == 't' || ch == 'f' || ch == 'n') {
		return SkipLiteral();
	}
	if (ch == '-' || std::isdigit(static_cast<unsigned char>(ch))) {
		return SkipNumber();
	}
	ok = false;
	return false;
}

bool Cursor::SkipContainer(char open, char close, int depth)
{
	if (!Eat(open)) {
		return false;
	}
	Skip();
	if (index < text.size() && text[index] == close) {
		++index;
		return true;
	}
	while (ok) {
		if (open == '{') {
			std::string ignored;
			if (!ParseString(ignored) || !Eat(':')) {
				return false;
			}
		}
		if (!SkipValue(depth)) {
			return false;
		}
		Skip();
		if (index < text.size() && text[index] == ',') {
			++index;
			continue;
		}
		break;
	}
	return Eat(close);
}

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

bool TakeDigits(const std::string &tag, size_t &index)
{
	if (index >= tag.size() || !std::isdigit(static_cast<unsigned char>(tag[index]))) {
		return false;
	}
	while (index < tag.size() && std::isdigit(static_cast<unsigned char>(tag[index]))) {
		++index;
	}
	return true;
}

bool IsVersionTag(const std::string &tag)
{
	if (tag.size() < 6 || tag[0] != 'v') {
		return false;
	}
	size_t index = 1;
	if (!TakeDigits(tag, index) || index >= tag.size() || tag[index] != '.') {
		return false;
	}
	++index;
	if (!TakeDigits(tag, index) || index >= tag.size() || tag[index] != '.') {
		return false;
	}
	++index;
	return TakeDigits(tag, index) && index == tag.size();
}

} // namespace

std::string LinuxUpdateManifestUrl(const std::string &tag)
{
	if (!IsVersionTag(tag)) {
		return {};
	}
	return std::string("https://github.com/fbfeix/fx-studio/releases/download/") + tag + "/fx-studio-update.json";
}

std::string LinuxUpdatePackageUrl(const std::string &tag, const std::string &ubuntuVersion)
{
	if (!IsVersionTag(tag)) {
		return {};
	}
	const char *name = nullptr;
	if (ubuntuVersion == "24.04") {
		name = "OBS-Studio-Ubuntu-24.04-x86_64.deb";
	} else if (ubuntuVersion == "26.04") {
		name = "OBS-Studio-Ubuntu-26.04-x86_64.deb";
	} else {
		return {};
	}
	return std::string("https://github.com/fbfeix/fx-studio/releases/download/") + tag + "/" + name;
}

std::optional<std::string> LinuxUpdateTagFromLatestRelease(const std::string &text)
{
	Cursor cursor{text};
	if (!cursor.Eat('{')) {
		return std::nullopt;
	}
	bool seen = false;
	std::string tag;
	cursor.Skip();
	if (cursor.index < cursor.text.size() && cursor.text[cursor.index] == '}') {
		return std::nullopt;
	}
	while (cursor.ok) {
		std::string key;
		if (!cursor.ParseString(key) || !cursor.Eat(':')) {
			return std::nullopt;
		}
		if (key == "tag_name") {
			if (seen || !cursor.ParseString(tag)) {
				return std::nullopt;
			}
			seen = true;
		} else if (!cursor.SkipValue(0)) {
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
	cursor.Skip();
	if (!cursor.ok || cursor.index != cursor.text.size() || !seen || !IsVersionTag(tag)) {
		return std::nullopt;
	}
	return tag;
}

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
				    const std::string &ubuntuVersion, const std::string &releaseTag,
				    LinuxPackage *offer)
{
	if (!IsHex(manifest.commit, 40) || !IsHex(localCommit, 40) || offer == nullptr) {
		return LinuxUpdateStatus::Invalid;
	}
	const LinuxPackage *package = nullptr;
	if (ubuntuVersion == "24.04") {
		package = &manifest.ubuntu2404;
	} else if (ubuntuVersion == "26.04") {
		package = &manifest.ubuntu2604;
	} else {
		return LinuxUpdateStatus::Invalid;
	}
	const std::string expectedUrl = LinuxUpdatePackageUrl(releaseTag, ubuntuVersion);
	if (expectedUrl.empty() || package->url != expectedUrl || !IsHex(package->sha256, 64)) {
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
