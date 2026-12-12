#include "CloudStore.hpp"

#include <curl/curl.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>

namespace OBS::Cloud {

namespace {

constexpr const char *kVerticalSuffix = "-vertical";
constexpr const char *kProtectedRoot = "/home/felix/Videos";

std::string ToLower(std::string value)
{
	for (char &character : value) {
		character = static_cast<char>(std::tolower(static_cast<unsigned char>(character)));
	}
	return value;
}

std::string ToUpper(std::string value)
{
	for (char &character : value) {
		character = static_cast<char>(std::toupper(static_cast<unsigned char>(character)));
	}
	return value;
}

bool EndsWith(const std::string &value, const char *suffix)
{
	const size_t length = std::strlen(suffix);
	return value.size() > length && value.compare(value.size() - length, length, suffix) == 0;
}

uint32_t RotateRight(uint32_t value, uint32_t bits)
{
	return (value >> bits) | (value << (32 - bits));
}

void Sha256Transform(uint32_t state[8], const uint8_t block[64])
{
	static const uint32_t k[64] = {
		0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
		0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
		0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
		0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
		0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
		0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
		0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
		0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};

	uint32_t words[64];
	for (int index = 0; index < 16; index++) {
		words[index] = (uint32_t)block[index * 4] << 24 | (uint32_t)block[index * 4 + 1] << 16 |
			       (uint32_t)block[index * 4 + 2] << 8 | (uint32_t)block[index * 4 + 3];
	}
	for (int index = 16; index < 64; index++) {
		const uint32_t small = RotateRight(words[index - 15], 7) ^ RotateRight(words[index - 15], 18) ^
				       (words[index - 15] >> 3);
		const uint32_t large = RotateRight(words[index - 2], 17) ^ RotateRight(words[index - 2], 19) ^
				       (words[index - 2] >> 10);
		words[index] = words[index - 16] + small + words[index - 7] + large;
	}

	uint32_t a = state[0];
	uint32_t b = state[1];
	uint32_t c = state[2];
	uint32_t d = state[3];
	uint32_t e = state[4];
	uint32_t f = state[5];
	uint32_t g = state[6];
	uint32_t h = state[7];
	for (int index = 0; index < 64; index++) {
		const uint32_t sum1 = RotateRight(e, 6) ^ RotateRight(e, 11) ^ RotateRight(e, 25);
		const uint32_t choose = (e & f) ^ (~e & g);
		const uint32_t temp1 = h + sum1 + choose + k[index] + words[index];
		const uint32_t sum0 = RotateRight(a, 2) ^ RotateRight(a, 13) ^ RotateRight(a, 22);
		const uint32_t majority = (a & b) ^ (a & c) ^ (b & c);
		const uint32_t temp2 = sum0 + majority;
		h = g;
		g = f;
		f = e;
		e = d + temp1;
		d = c;
		c = b;
		b = a;
		a = temp1 + temp2;
	}
	state[0] += a;
	state[1] += b;
	state[2] += c;
	state[3] += d;
	state[4] += e;
	state[5] += f;
	state[6] += g;
	state[7] += h;
}

class Sha256 {
public:
	Sha256() { Reset(); }

	void Reset()
	{
		bitLength = 0;
		bufferLength = 0;
		state[0] = 0x6a09e667;
		state[1] = 0xbb67ae85;
		state[2] = 0x3c6ef372;
		state[3] = 0xa54ff53a;
		state[4] = 0x510e527f;
		state[5] = 0x9b05688c;
		state[6] = 0x1f83d9ab;
		state[7] = 0x5be0cd19;
	}

	void Update(const uint8_t *data, size_t length)
	{
		for (size_t index = 0; index < length; index++) {
			buffer[bufferLength++] = data[index];
			if (bufferLength == 64) {
				Sha256Transform(state, buffer);
				bitLength += 512;
				bufferLength = 0;
			}
		}
	}

	std::array<uint8_t, 32> Final()
	{
		const uint64_t totalBits = bitLength + static_cast<uint64_t>(bufferLength) * 8;
		buffer[bufferLength++] = 0x80;
		if (bufferLength > 56) {
			while (bufferLength < 64) {
				buffer[bufferLength++] = 0;
			}
			Sha256Transform(state, buffer);
			bufferLength = 0;
		}
		while (bufferLength < 56) {
			buffer[bufferLength++] = 0;
		}
		for (int shift = 7; shift >= 0; shift--) {
			buffer[bufferLength++] = static_cast<uint8_t>((totalBits >> (shift * 8)) & 0xff);
		}
		Sha256Transform(state, buffer);

		std::array<uint8_t, 32> out{};
		for (int index = 0; index < 8; index++) {
			out[index * 4] = static_cast<uint8_t>(state[index] >> 24);
			out[index * 4 + 1] = static_cast<uint8_t>(state[index] >> 16);
			out[index * 4 + 2] = static_cast<uint8_t>(state[index] >> 8);
			out[index * 4 + 3] = static_cast<uint8_t>(state[index]);
		}
		return out;
	}

private:
	uint32_t state[8]{};
	uint64_t bitLength = 0;
	uint8_t buffer[64]{};
	size_t bufferLength = 0;
};

std::string HexEncode(const uint8_t *data, size_t length)
{
	static const char *digits = "0123456789abcdef";
	std::string out;
	out.resize(length * 2);
	for (size_t index = 0; index < length; index++) {
		out[index * 2] = digits[data[index] >> 4];
		out[index * 2 + 1] = digits[data[index] & 0x0f];
	}
	return out;
}

std::array<uint8_t, 32> HmacSha256(const uint8_t *key, size_t keyLength, const uint8_t *message, size_t messageLength)
{
	uint8_t padded[64] = {};
	if (keyLength > 64) {
		Sha256 hashed;
		hashed.Update(key, keyLength);
		const auto digest = hashed.Final();
		std::memcpy(padded, digest.data(), digest.size());
	} else if (key && keyLength > 0) {
		std::memcpy(padded, key, keyLength);
	}

	uint8_t innerPad[64];
	uint8_t outerPad[64];
	for (int index = 0; index < 64; index++) {
		innerPad[index] = static_cast<uint8_t>(padded[index] ^ 0x36);
		outerPad[index] = static_cast<uint8_t>(padded[index] ^ 0x5c);
	}

	Sha256 inner;
	inner.Update(innerPad, 64);
	if (message && messageLength > 0) {
		inner.Update(message, messageLength);
	}
	const auto innerDigest = inner.Final();

	Sha256 outer;
	outer.Update(outerPad, 64);
	outer.Update(innerDigest.data(), innerDigest.size());
	return outer.Final();
}

std::string AwsUriEncode(const std::string &value, bool encodeSlash)
{
	static const char *digits = "0123456789ABCDEF";
	std::string out;
	out.reserve(value.size());
	for (unsigned char character : value) {
		const bool unreserved = std::isalnum(character) || character == '-' || character == '_' ||
					character == '.' || character == '~';
		if (unreserved || (!encodeSlash && character == '/')) {
			out.push_back(static_cast<char>(character));
		} else {
			out.push_back('%');
			out.push_back(digits[character >> 4]);
			out.push_back(digits[character & 0x0f]);
		}
	}
	return out;
}

bool ParseEndpoint(const std::string &raw, std::string &scheme, std::string &host)
{
	std::string value = TrimCopy(raw);
	while (!value.empty() && (value.back() == '/' || value.back() == '\\')) {
		value.pop_back();
	}
	scheme = "https";
	std::string rest = value;
	const auto schemeEnd = value.find("://");
	if (schemeEnd != std::string::npos) {
		scheme = ToLower(value.substr(0, schemeEnd));
		rest = value.substr(schemeEnd + 3);
	}
	const auto slash = rest.find_first_of("/\\");
	if (slash != std::string::npos) {
		rest = rest.substr(0, slash);
	}
	if (rest.empty() || (scheme != "https" && scheme != "http")) {
		return false;
	}
	host = ToLower(rest);
	const auto colon = host.rfind(':');
	if (colon != std::string::npos) {
		const std::string port = host.substr(colon + 1);
		if ((scheme == "https" && port == "443") || (scheme == "http" && port == "80")) {
			host = host.substr(0, colon);
		}
	}
	return !host.empty();
}

std::optional<std::string> RelativeKey(const std::string &raw)
{
	const std::string value = TrimCopy(raw);
	if (value.empty() || value.front() == '/' || value.front() == '\\') {
		return std::nullopt;
	}
	std::string out;
	size_t index = 0;
	while (index < value.size()) {
		const size_t slash = value.find_first_of("/\\", index);
		const std::string segment =
			value.substr(index, slash == std::string::npos ? std::string::npos : slash - index);
		if (segment.empty() || segment == "." || segment == "..") {
			return std::nullopt;
		}
		if (!out.empty()) {
			out.push_back('/');
		}
		out += segment;
		if (slash == std::string::npos) {
			break;
		}
		index = slash + 1;
	}
	if (out.empty()) {
		return std::nullopt;
	}
	return out;
}

void ReplaceAll(std::string &text, const std::string &from, const std::string &to)
{
	if (from.empty()) {
		return;
	}
	size_t position = 0;
	while ((position = text.find(from, position)) != std::string::npos) {
		text.replace(position, from.size(), to);
		position += to.size();
	}
}

struct Json {
	enum class Type { Null, Bool, Number, String, Array, Object };
	Type type = Type::Null;
	bool boolean = false;
	uint64_t number = 0;
	std::string text;
	std::vector<Json> array;
	std::vector<std::pair<std::string, Json>> object;

	[[nodiscard]] const Json *Field(const std::string &key) const
	{
		if (type != Type::Object) {
			return nullptr;
		}
		for (const auto &item : object) {
			if (item.first == key) {
				return &item.second;
			}
		}
		return nullptr;
	}
};

class JsonParser {
public:
	explicit JsonParser(const std::string &text_) : text(text_) {}

	std::optional<Json> Parse()
	{
		auto value = ParseValue();
		Skip();
		if (!value || failed || index != text.size()) {
			return std::nullopt;
		}
		return value;
	}

private:
	const std::string &text;
	size_t index = 0;
	bool failed = false;

	void Fail() { failed = true; }

	void Skip()
	{
		while (index < text.size() && std::isspace(static_cast<unsigned char>(text[index]))) {
			index++;
		}
	}

	bool Consume(char expected)
	{
		Skip();
		if (index < text.size() && text[index] == expected) {
			index++;
			return true;
		}
		return false;
	}

	bool ConsumeLiteral(const char *literal)
	{
		Skip();
		const size_t length = std::strlen(literal);
		if (text.compare(index, length, literal) != 0) {
			return false;
		}
		index += length;
		return true;
	}

	static int HexValue(char character)
	{
		if (character >= '0' && character <= '9') {
			return character - '0';
		}
		if (character >= 'a' && character <= 'f') {
			return character - 'a' + 10;
		}
		if (character >= 'A' && character <= 'F') {
			return character - 'A' + 10;
		}
		return -1;
	}

	static void AppendUtf8(std::string &out, uint32_t code)
	{
		if (code <= 0x7f) {
			out.push_back(static_cast<char>(code));
		} else if (code <= 0x7ff) {
			out.push_back(static_cast<char>(0xc0 | (code >> 6)));
			out.push_back(static_cast<char>(0x80 | (code & 0x3f)));
		} else {
			out.push_back(static_cast<char>(0xe0 | (code >> 12)));
			out.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3f)));
			out.push_back(static_cast<char>(0x80 | (code & 0x3f)));
		}
	}

	std::optional<std::string> ParseString()
	{
		if (!Consume('"')) {
			Fail();
			return std::nullopt;
		}
		std::string out;
		while (index < text.size()) {
			const char character = text[index++];
			if (character == '"') {
				return out;
			}
			if (character != '\\') {
				out.push_back(character);
				continue;
			}
			if (index >= text.size()) {
				Fail();
				return std::nullopt;
			}
			const char escaped = text[index++];
			switch (escaped) {
			case '"':
			case '\\':
			case '/':
				out.push_back(escaped);
				break;
			case 'b':
				out.push_back('\b');
				break;
			case 'f':
				out.push_back('\f');
				break;
			case 'n':
				out.push_back('\n');
				break;
			case 'r':
				out.push_back('\r');
				break;
			case 't':
				out.push_back('\t');
				break;
			case 'u': {
				if (index + 4 > text.size()) {
					Fail();
					return std::nullopt;
				}
				uint32_t code = 0;
				for (int nibble = 0; nibble < 4; nibble++) {
					const int value = HexValue(text[index++]);
					if (value < 0) {
						Fail();
						return std::nullopt;
					}
					code = (code << 4) | static_cast<uint32_t>(value);
				}
				AppendUtf8(out, code);
				break;
			}
			default:
				Fail();
				return std::nullopt;
			}
		}
		Fail();
		return std::nullopt;
	}

	std::optional<Json> ParseValue()
	{
		Skip();
		if (index >= text.size()) {
			Fail();
			return std::nullopt;
		}
		if (text[index] == '"') {
			auto parsed = ParseString();
			if (!parsed) {
				return std::nullopt;
			}
			Json value;
			value.type = Json::Type::String;
			value.text = std::move(*parsed);
			return value;
		}
		if (text[index] == '{') {
			return ParseObject();
		}
		if (text[index] == '[') {
			return ParseArray();
		}
		if (ConsumeLiteral("true")) {
			Json value;
			value.type = Json::Type::Bool;
			value.boolean = true;
			return value;
		}
		if (ConsumeLiteral("false")) {
			Json value;
			value.type = Json::Type::Bool;
			value.boolean = false;
			return value;
		}
		if (ConsumeLiteral("null")) {
			return Json();
		}
		return ParseNumber();
	}

	std::optional<Json> ParseNumber()
	{
		Skip();
		if (index >= text.size() || !std::isdigit(static_cast<unsigned char>(text[index]))) {
			Fail();
			return std::nullopt;
		}
		uint64_t number = 0;
		while (index < text.size() && std::isdigit(static_cast<unsigned char>(text[index]))) {
			number = number * 10 + static_cast<uint64_t>(text[index] - '0');
			index++;
		}
		Json value;
		value.type = Json::Type::Number;
		value.number = number;
		return value;
	}

	std::optional<Json> ParseArray()
	{
		if (!Consume('[')) {
			Fail();
			return std::nullopt;
		}
		Json value;
		value.type = Json::Type::Array;
		Skip();
		if (Consume(']')) {
			return value;
		}
		while (!failed) {
			auto item = ParseValue();
			if (!item) {
				Fail();
				return std::nullopt;
			}
			value.array.push_back(std::move(*item));
			if (Consume(']')) {
				return value;
			}
			if (!Consume(',')) {
				Fail();
				return std::nullopt;
			}
		}
		return std::nullopt;
	}

	std::optional<Json> ParseObject()
	{
		if (!Consume('{')) {
			Fail();
			return std::nullopt;
		}
		Json value;
		value.type = Json::Type::Object;
		Skip();
		if (Consume('}')) {
			return value;
		}
		while (!failed) {
			auto key = ParseString();
			if (!key || !Consume(':')) {
				Fail();
				return std::nullopt;
			}
			auto item = ParseValue();
			if (!item) {
				Fail();
				return std::nullopt;
			}
			value.object.emplace_back(std::move(*key), std::move(*item));
			if (Consume('}')) {
				return value;
			}
			if (!Consume(',')) {
				Fail();
				return std::nullopt;
			}
		}
		return std::nullopt;
	}
};

std::string JsonEscape(const std::string &value)
{
	std::string out;
	out.reserve(value.size());
	for (unsigned char character : value) {
		switch (character) {
		case '"':
			out += "\\\"";
			break;
		case '\\':
			out += "\\\\";
			break;
		case '\n':
			out += "\\n";
			break;
		case '\r':
			out += "\\r";
			break;
		case '\t':
			out += "\\t";
			break;
		default:
			if (character < 0x20) {
				char buffer[8];
				std::snprintf(buffer, sizeof(buffer), "\\u%04x", character);
				out += buffer;
			} else {
				out.push_back(static_cast<char>(character));
			}
			break;
		}
	}
	return out;
}

std::string StringField(const Json &object, const char *key)
{
	const Json *field = object.Field(key);
	if (!field || field->type != Json::Type::String) {
		return {};
	}
	return field->text;
}

bool BoolField(const Json &object, const char *key)
{
	const Json *field = object.Field(key);
	return field && field->type == Json::Type::Bool && field->boolean;
}

uint64_t NumberField(const Json &object, const char *key)
{
	const Json *field = object.Field(key);
	if (!field || field->type != Json::Type::Number) {
		return 0;
	}
	return field->number;
}

std::string EntriesToJson(const std::vector<IndexEntry> &entries)
{
	std::ostringstream out;
	out << "{\n  \"entries\": [";
	for (size_t index = 0; index < entries.size(); index++) {
		const IndexEntry &entry = entries[index];
		if (index) {
			out << ",";
		}
		out << "\n    {\"key\":\"" << JsonEscape(entry.key) << "\",\"size\":" << entry.size << ",\"etag\":\""
		    << JsonEscape(entry.etag) << "\",\"success\":" << (entry.success ? "true" : "false")
		    << ",\"localPath\":\"" << JsonEscape(entry.localPath) << "\",\"thumbnailPath\":\""
		    << JsonEscape(entry.thumbnailPath) << "\",\"takeName\":\"" << JsonEscape(entry.takeName)
		    << "\",\"role\":\"" << RoleToString(entry.role) << "\"}";
	}
	if (!entries.empty()) {
		out << "\n  ";
	}
	out << "]\n}\n";
	return out.str();
}

struct HeaderCapture {
	std::string etag;
	uint64_t contentLength = 0;
	bool hasLength = false;
};

size_t HeaderCallback(char *buffer, size_t size, size_t count, void *userdata)
{
	const size_t total = size * count;
	auto *captured = static_cast<HeaderCapture *>(userdata);
	std::string line(buffer, total);
	const auto colon = line.find(':');
	if (colon == std::string::npos) {
		return total;
	}
	const std::string name = ToLower(TrimCopy(line.substr(0, colon)));
	std::string value = TrimCopy(line.substr(colon + 1));
	if (name == "etag") {
		if (value.size() >= 2 && value.front() == '"' && value.back() == '"') {
			value = value.substr(1, value.size() - 2);
		}
		captured->etag = value;
	} else if (name == "content-length") {
		captured->contentLength = 0;
		captured->hasLength = true;
		for (char character : value) {
			if (character < '0' || character > '9') {
				break;
			}
			captured->contentLength = captured->contentLength * 10 + static_cast<uint64_t>(character - '0');
		}
	}
	return total;
}

size_t ReadCallback(char *buffer, size_t size, size_t count, void *userdata)
{
	auto *stream = static_cast<std::istream *>(userdata);
	stream->read(buffer, static_cast<std::streamsize>(size * count));
	return static_cast<size_t>(stream->gcount());
}

size_t WriteCallback(char *buffer, size_t size, size_t count, void *userdata)
{
	auto *output = static_cast<std::ostream *>(userdata);
	output->write(buffer, static_cast<std::streamsize>(size * count));
	return output->good() ? size * count : 0;
}

struct TransferResult {
	bool transported = false;
	long code = 0;
	std::string etag;
	uint64_t contentLength = 0;
	bool hasLength = false;
};

TransferResult Perform(const SignedRequest &request, std::istream *upload, uint64_t uploadSize, std::ostream *download)
{
	static std::once_flag curlOnce;
	std::call_once(curlOnce, [] { curl_global_init(CURL_GLOBAL_DEFAULT); });

	TransferResult result;
	CURL *curl = curl_easy_init();
	if (!curl) {
		return result;
	}
	curl_easy_setopt(curl, CURLOPT_URL, request.url.c_str());
	curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, request.method.c_str());
	curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 0L);
#if LIBCURL_VERSION_NUM >= 0x075500
	curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, "http,https");
#else
	curl_easy_setopt(curl, CURLOPT_PROTOCOLS, CURLPROTO_HTTP | CURLPROTO_HTTPS);
#endif
	curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 15L);
	curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, 1L);
	curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, 120L);
	curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
	curl_easy_setopt(curl, CURLOPT_USERAGENT, "fx-studio-cloud");

	struct curl_slist *headers = nullptr;
	for (const auto &header : request.headers) {
		const std::string line = header.name + ": " + header.value;
		headers = curl_slist_append(headers, line.c_str());
	}
	curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);

	HeaderCapture captured;
	curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, HeaderCallback);
	curl_easy_setopt(curl, CURLOPT_HEADERDATA, &captured);

	if (request.method == "PUT" && upload) {
		curl_easy_setopt(curl, CURLOPT_UPLOAD, 1L);
		curl_easy_setopt(curl, CURLOPT_READFUNCTION, ReadCallback);
		curl_easy_setopt(curl, CURLOPT_READDATA, upload);
		curl_easy_setopt(curl, CURLOPT_INFILESIZE_LARGE, static_cast<curl_off_t>(uploadSize));
	} else if (request.method == "GET" && download) {
		curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteCallback);
		curl_easy_setopt(curl, CURLOPT_WRITEDATA, download);
	} else if (request.method == "HEAD") {
		curl_easy_setopt(curl, CURLOPT_NOBODY, 1L);
	}

	const CURLcode code = curl_easy_perform(curl);
	long status = 0;
	curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
	curl_slist_free_all(headers);
	curl_easy_cleanup(curl);

	result.transported = code == CURLE_OK;
	result.code = status;
	result.etag = captured.etag;
	result.contentLength = captured.contentLength;
	result.hasLength = captured.hasLength;
	return result;
}

std::string NowAmzDate()
{
	const std::time_t now = std::time(nullptr);
	std::tm utc{};
#if defined(_WIN32)
	gmtime_s(&utc, &now);
#else
	gmtime_r(&now, &utc);
#endif
	char buffer[32];
	if (std::strftime(buffer, sizeof(buffer), "%Y%m%dT%H%M%SZ", &utc) == 0) {
		return {};
	}
	return buffer;
}

bool HttpSuccess(long code)
{
	return code >= 200 && code < 300;
}

} // namespace

std::string TrimCopy(std::string_view value)
{
	size_t begin = 0;
	while (begin < value.size() && std::isspace(static_cast<unsigned char>(value[begin]))) {
		begin++;
	}
	size_t end = value.size();
	while (end > begin && std::isspace(static_cast<unsigned char>(value[end - 1]))) {
		end--;
	}
	return std::string(value.substr(begin, end - begin));
}

bool Config::HasCredentials() const
{
	return !TrimCopy(endpoint).empty() && !TrimCopy(region).empty() && !TrimCopy(bucket).empty() &&
	       !TrimCopy(accessKeyId).empty() && !TrimCopy(secret).empty();
}

bool Config::Usable() const
{
	return enabled && HasCredentials();
}

Retention RetentionFromString(std::string_view value)
{
	if (ToLower(TrimCopy(value)) == "preview") {
		return Retention::PreviewOnly;
	}
	return Retention::KeepLocal;
}

const char *RetentionToString(Retention retention) noexcept
{
	return retention == Retention::PreviewOnly ? "preview" : "keep";
}

const char *RoleToString(ObjectRole role) noexcept
{
	switch (role) {
	case ObjectRole::Vertical:
		return "vertical";
	case ObjectRole::Audio:
		return "audio";
	case ObjectRole::Normal:
		return "normal";
	}
	return "normal";
}

ObjectRole RoleFromString(std::string_view role) noexcept
{
	const std::string value = ToLower(TrimCopy(role));
	if (value == "vertical") {
		return ObjectRole::Vertical;
	}
	if (value == "audio") {
		return ObjectRole::Audio;
	}
	return ObjectRole::Normal;
}

std::optional<std::string> MakeObjectKey(const std::string &prefix, const std::string &relativeName)
{
	const auto relative = RelativeKey(relativeName);
	if (!relative) {
		return std::nullopt;
	}
	std::string trimmed = TrimCopy(prefix);
	while (!trimmed.empty() && (trimmed.front() == '/' || trimmed.front() == '\\')) {
		trimmed.erase(trimmed.begin());
	}
	while (!trimmed.empty() && (trimmed.back() == '/' || trimmed.back() == '\\')) {
		trimmed.pop_back();
	}
	if (trimmed.empty()) {
		return relative;
	}
	const auto prefixKey = RelativeKey(trimmed);
	if (!prefixKey) {
		return std::nullopt;
	}
	return *prefixKey + "/" + *relative;
}

bool IsAudioExtension(std::string_view extension)
{
	const std::string value = ToLower(std::string(extension));
	return value == ".wav" || value == ".aac" || value == ".m4a" || value == ".flac" || value == ".mp3";
}

std::string TakeNameOf(const std::string &filename)
{
	std::filesystem::path file(filename);
	std::string stem = file.stem().string();
	if (EndsWith(stem, kVerticalSuffix)) {
		stem.resize(stem.size() - std::strlen(kVerticalSuffix));
	}
	return stem;
}

std::vector<TakeFile> ObjectsForTake(const std::string &mediaFile, const std::vector<std::string> &filesPresent)
{
	if (mediaFile.empty() || mediaFile.find('/') != std::string::npos ||
	    mediaFile.find('\\') != std::string::npos) {
		return {};
	}
	const std::filesystem::path media(mediaFile);
	const std::string stem = media.stem().string();
	TakeFile self;
	self.relativeName = mediaFile;
	if (IsAudioExtension(media.extension().string())) {
		self.role = ObjectRole::Audio;
	} else if (EndsWith(stem, kVerticalSuffix)) {
		self.role = ObjectRole::Vertical;
	} else {
		self.role = ObjectRole::Normal;
	}

	std::vector<TakeFile> objects;
	objects.push_back(self);
	if (self.role == ObjectRole::Audio) {
		return objects;
	}
	for (const std::string &name : filesPresent) {
		if (name == mediaFile || name.find('/') != std::string::npos || name.find('\\') != std::string::npos ||
		    name.find("..") != std::string::npos) {
			continue;
		}
		const std::filesystem::path candidate(name);
		if (candidate.stem().string() != stem || !IsAudioExtension(candidate.extension().string())) {
			continue;
		}
		TakeFile audio;
		audio.relativeName = name;
		audio.role = ObjectRole::Audio;
		objects.push_back(audio);
	}
	return objects;
}

bool ShouldDeleteLocalMedia(const Config &config, bool uploadSucceeded, bool isThumbnail)
{
	return config.enabled && config.retention == Retention::PreviewOnly && uploadSucceeded && !isThumbnail;
}

bool IsProtectedMediaPath(const std::string &path)
{
	if (path.empty()) {
		return false;
	}
	const std::string normal = std::filesystem::path(path).lexically_normal().generic_string();
	const std::string root = kProtectedRoot;
	if (normal == root) {
		return true;
	}
	return normal.size() > root.size() && normal.compare(0, root.size(), root) == 0 && normal[root.size()] == '/';
}

bool DeleteLocalMedia(const Config &config, bool uploadSucceeded, bool isThumbnail, const std::string &path)
{
	if (!ShouldDeleteLocalMedia(config, uploadSucceeded, isThumbnail) || path.empty() ||
	    IsProtectedMediaPath(path)) {
		return false;
	}
	std::error_code error;
	if (!std::filesystem::is_regular_file(path, error)) {
		return false;
	}
	return std::filesystem::remove(path, error) && !error;
}

std::string Sha256HexOfBytes(const void *data, size_t size)
{
	Sha256 hash;
	if (data && size > 0) {
		hash.Update(static_cast<const uint8_t *>(data), size);
	}
	const auto digest = hash.Final();
	return HexEncode(digest.data(), digest.size());
}

std::string Sha256HexOfFile(const std::string &path)
{
	std::ifstream input(std::filesystem::path(path), std::ios::binary);
	if (!input) {
		return {};
	}
	Sha256 hash;
	char buffer[65536];
	while (input) {
		input.read(buffer, sizeof(buffer));
		const auto count = input.gcount();
		if (count > 0) {
			hash.Update(reinterpret_cast<const uint8_t *>(buffer), static_cast<size_t>(count));
		}
	}
	if (input.bad()) {
		return {};
	}
	const auto digest = hash.Final();
	return HexEncode(digest.data(), digest.size());
}

std::string RedactForLog(std::string text, const std::string &secret, const std::string &signature)
{
	ReplaceAll(text, secret, "[redacted]");
	ReplaceAll(text, signature, "[redacted]");
	return text;
}

std::optional<SignedRequest> SignS3Request(const SignInput &input)
{
	const std::string method = ToUpper(TrimCopy(input.method));
	const std::string region = TrimCopy(input.region);
	const std::string bucket = TrimCopy(input.bucket);
	const std::string accessKey = TrimCopy(input.accessKeyId);
	const std::string secret = TrimCopy(input.secret);
	const std::string amzDate = TrimCopy(input.amzDate);
	std::string payloadHash = ToLower(TrimCopy(input.payloadHash));
	std::string key = TrimCopy(input.key);
	while (!key.empty() && key.front() == '/') {
		key.erase(key.begin());
	}
	if (method.empty() || region.empty() || bucket.empty() || accessKey.empty() || secret.empty() || key.empty() ||
	    amzDate.size() != 16 || payloadHash.size() != 64) {
		return std::nullopt;
	}

	std::string scheme;
	std::string endpointHost;
	if (!ParseEndpoint(input.endpoint, scheme, endpointHost)) {
		return std::nullopt;
	}

	std::string host = endpointHost;
	std::string canonicalUri = "/" + AwsUriEncode(key, false);
	if (input.pathStyle) {
		canonicalUri = "/" + AwsUriEncode(bucket, true) + "/" + AwsUriEncode(key, false);
	} else {
		if (bucket.find('/') != std::string::npos || bucket.find('\\') != std::string::npos) {
			return std::nullopt;
		}
		host = ToLower(bucket) + "." + endpointHost;
	}

	struct NamedHeader {
		std::string name;
		std::string value;
	};
	std::vector<NamedHeader> signedSet;
	auto addHeader = [&signedSet](std::string name, std::string value) {
		name = ToLower(std::move(name));
		value = TrimCopy(value);
		if (name.empty()) {
			return;
		}
		for (auto &existing : signedSet) {
			if (existing.name == name) {
				existing.value = std::move(value);
				return;
			}
		}
		signedSet.push_back({std::move(name), std::move(value)});
	};
	addHeader("host", host);
	addHeader("x-amz-date", amzDate);
	addHeader("x-amz-content-sha256", payloadHash);
	for (const auto &extra : input.extraHeaders) {
		addHeader(extra.name, extra.value);
	}
	std::sort(signedSet.begin(), signedSet.end(),
		  [](const NamedHeader &left, const NamedHeader &right) { return left.name < right.name; });

	std::string canonicalHeaders;
	std::string signedHeaders;
	for (const auto &header : signedSet) {
		if (!signedHeaders.empty()) {
			signedHeaders.push_back(';');
		}
		signedHeaders += header.name;
		canonicalHeaders += header.name;
		canonicalHeaders.push_back(':');
		canonicalHeaders += header.value;
		canonicalHeaders.push_back('\n');
	}

	const std::string canonicalRequest =
		method + "\n" + canonicalUri + "\n\n" + canonicalHeaders + "\n" + signedHeaders + "\n" + payloadHash;
	const std::string canonicalHash = Sha256HexOfBytes(canonicalRequest.data(), canonicalRequest.size());
	const std::string dateStamp = amzDate.substr(0, 8);
	const std::string scope = dateStamp + "/" + region + "/s3/aws4_request";
	const std::string stringToSign = "AWS4-HMAC-SHA256\n" + amzDate + "\n" + scope + "\n" + canonicalHash;

	const std::string secretKey = "AWS4" + secret;
	const auto dateKey = HmacSha256(reinterpret_cast<const uint8_t *>(secretKey.data()), secretKey.size(),
					reinterpret_cast<const uint8_t *>(dateStamp.data()), dateStamp.size());
	const auto regionKey = HmacSha256(dateKey.data(), dateKey.size(),
					  reinterpret_cast<const uint8_t *>(region.data()), region.size());
	const auto serviceKey =
		HmacSha256(regionKey.data(), regionKey.size(), reinterpret_cast<const uint8_t *>("s3"), 2);
	const auto signingKey =
		HmacSha256(serviceKey.data(), serviceKey.size(), reinterpret_cast<const uint8_t *>("aws4_request"), 12);
	const auto signatureBytes = HmacSha256(signingKey.data(), signingKey.size(),
					       reinterpret_cast<const uint8_t *>(stringToSign.data()),
					       stringToSign.size());
	const std::string signature = HexEncode(signatureBytes.data(), signatureBytes.size());
	const std::string authorization = "AWS4-HMAC-SHA256 Credential=" + accessKey + "/" + scope +
					  ",SignedHeaders=" + signedHeaders + ",Signature=" + signature;

	SignedRequest request;
	request.method = method;
	request.url = scheme + "://" + host + canonicalUri;
	request.host = host;
	request.authorization = authorization;
	request.amzDate = amzDate;
	request.payloadHash = payloadHash;
	request.signedHeaders = signedHeaders;
	for (const auto &header : signedSet) {
		request.headers.push_back({header.name, header.value});
	}
	request.headers.push_back({"Authorization", authorization});
	return request;
}

PutResult MemoryStore::PutFile(const std::string &key, const std::string &localPath)
{
	PutResult result;
	if (key.empty()) {
		return result;
	}
	std::ifstream input(std::filesystem::path(localPath), std::ios::binary);
	if (!input) {
		return result;
	}
	std::string bytes((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
	result.size = bytes.size();
	result.etag = Sha256HexOfBytes(bytes.data(), bytes.size());
	objects[key] = std::move(bytes);
	result.ok = true;
	return result;
}

bool MemoryStore::GetFile(const std::string &key, const std::string &localPath)
{
	const auto found = objects.find(key);
	if (key.empty() || found == objects.end()) {
		return false;
	}
	std::ofstream output(std::filesystem::path(localPath), std::ios::binary | std::ios::trunc);
	if (!output) {
		return false;
	}
	output.write(found->second.data(), static_cast<std::streamsize>(found->second.size()));
	return output.good();
}

HeadResult MemoryStore::Head(const std::string &key)
{
	HeadResult result;
	if (key.empty()) {
		return result;
	}
	result.ok = true;
	const auto found = objects.find(key);
	if (found == objects.end()) {
		return result;
	}
	result.exists = true;
	result.size = found->second.size();
	result.etag = Sha256HexOfBytes(found->second.data(), found->second.size());
	return result;
}

bool MemoryStore::Delete(const std::string &key)
{
	return objects.erase(key) > 0;
}

S3Store::S3Store(Config config_) : config(std::move(config_)) {}

std::optional<SignedRequest> S3Store::Build(const std::string &method, const std::string &key,
					    const std::string &payloadHash, const std::string &amzDate) const
{
	SignInput input;
	input.method = method;
	input.endpoint = config.endpoint;
	input.region = config.region;
	input.bucket = config.bucket;
	input.key = key;
	input.pathStyle = config.pathStyle;
	input.accessKeyId = config.accessKeyId;
	input.secret = config.secret;
	input.amzDate = amzDate;
	input.payloadHash = payloadHash;
	return SignS3Request(input);
}

PutResult S3Store::PutFile(const std::string &key, const std::string &localPath)
{
	PutResult result;
	std::error_code error;
	if (!std::filesystem::is_regular_file(localPath, error)) {
		return result;
	}
	const auto size = std::filesystem::file_size(localPath, error);
	if (error) {
		return result;
	}
	const std::string hash = Sha256HexOfFile(localPath);
	const auto request = Build("PUT", key, hash, NowAmzDate());
	if (hash.empty() || !request) {
		return result;
	}
	std::ifstream input(std::filesystem::path(localPath), std::ios::binary);
	if (!input) {
		return result;
	}
	const TransferResult transferred = Perform(*request, &input, size, nullptr);
	result.ok = transferred.transported && HttpSuccess(transferred.code);
	result.etag = transferred.etag;
	result.size = static_cast<uint64_t>(size);
	return result;
}

bool S3Store::GetFile(const std::string &key, const std::string &localPath)
{
	const auto request = Build("GET", key, kEmptyPayloadHash, NowAmzDate());
	if (!request || localPath.empty()) {
		return false;
	}
	const std::filesystem::path part(localPath + ".part");
	{
		std::ofstream output(part, std::ios::binary | std::ios::trunc);
		if (!output) {
			return false;
		}
		const TransferResult transferred = Perform(*request, nullptr, 0, &output);
		output.close();
		if (!transferred.transported || !HttpSuccess(transferred.code)) {
			std::error_code error;
			std::filesystem::remove(part, error);
			return false;
		}
	}
	std::error_code error;
	std::filesystem::rename(part, std::filesystem::path(localPath), error);
	return !error;
}

HeadResult S3Store::Head(const std::string &key)
{
	HeadResult result;
	const auto request = Build("HEAD", key, kEmptyPayloadHash, NowAmzDate());
	if (!request) {
		return result;
	}
	const TransferResult transferred = Perform(*request, nullptr, 0, nullptr);
	if (!transferred.transported) {
		return result;
	}
	result.ok = true;
	if (transferred.code == 404) {
		return result;
	}
	if (!HttpSuccess(transferred.code)) {
		result.ok = false;
		return result;
	}
	result.exists = true;
	result.etag = transferred.etag;
	result.size = transferred.contentLength;
	return result;
}

bool S3Store::Delete(const std::string &key)
{
	const auto request = Build("DELETE", key, kEmptyPayloadHash, NowAmzDate());
	if (!request) {
		return false;
	}
	const TransferResult transferred = Perform(*request, nullptr, 0, nullptr);
	return transferred.transported && (HttpSuccess(transferred.code) || transferred.code == 404);
}

UploadIndex::UploadIndex(std::string path_) : path(std::move(path_)) {}

bool UploadIndex::Load()
{
	entries.clear();
	if (path.empty() || IsProtectedMediaPath(path)) {
		return false;
	}
	std::error_code error;
	if (!std::filesystem::exists(path, error)) {
		return !error;
	}
	std::ifstream input(std::filesystem::path(path), std::ios::binary);
	if (!input) {
		return false;
	}
	const std::string text((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
	const auto parsed = JsonParser(text).Parse();
	if (!parsed) {
		return false;
	}
	const Json *list = parsed->Field("entries");
	if (!list || list->type != Json::Type::Array) {
		return false;
	}
	for (const Json &item : list->array) {
		if (item.type != Json::Type::Object) {
			continue;
		}
		IndexEntry entry;
		entry.key = StringField(item, "key");
		if (entry.key.empty()) {
			continue;
		}
		entry.size = NumberField(item, "size");
		entry.etag = StringField(item, "etag");
		entry.success = BoolField(item, "success");
		entry.localPath = StringField(item, "localPath");
		entry.thumbnailPath = StringField(item, "thumbnailPath");
		entry.takeName = StringField(item, "takeName");
		entry.role = RoleFromString(StringField(item, "role"));
		entries.push_back(std::move(entry));
	}
	return true;
}

bool UploadIndex::Save() const
{
	if (path.empty() || IsProtectedMediaPath(path)) {
		return false;
	}
	const std::filesystem::path target(path);
	std::error_code error;
	if (!target.parent_path().empty()) {
		std::filesystem::create_directories(target.parent_path(), error);
		if (error) {
			return false;
		}
	}
	const std::filesystem::path temporary = std::filesystem::path(path + ".tmp");
	if (IsProtectedMediaPath(temporary.string())) {
		return false;
	}
	{
		std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
		if (!output) {
			return false;
		}
		const std::string json = EntriesToJson(entries);
		output.write(json.data(), static_cast<std::streamsize>(json.size()));
		if (!output.good()) {
			return false;
		}
	}
	std::filesystem::rename(temporary, target, error);
	return !error;
}

void UploadIndex::Upsert(IndexEntry entry)
{
	for (auto &existing : entries) {
		if (existing.key == entry.key) {
			existing = std::move(entry);
			return;
		}
	}
	entries.push_back(std::move(entry));
}

void UploadIndex::RetargetTake(const std::string &oldName, const std::string &newName)
{
	if (oldName.empty() || newName.empty() || oldName == newName) {
		return;
	}
	for (auto &entry : entries) {
		if (entry.takeName != oldName || entry.localPath.empty()) {
			if (entry.takeName == oldName) {
				entry.takeName = newName;
			}
			continue;
		}
		entry.takeName = newName;
		std::filesystem::path file(entry.localPath);
		const std::string stem = file.stem().string();
		const std::string next = EndsWith(stem, kVerticalSuffix) ? newName + kVerticalSuffix : newName;
		file.replace_filename(next + file.extension().string());
		entry.localPath = file.string();
	}
}

std::vector<TakeView> MergeTakes(const std::vector<DirectoryTake> &local, const std::vector<IndexEntry> &uploaded)
{
	std::vector<TakeView> views;
	auto findView = [&views](const std::string &name) -> TakeView & {
		for (auto &view : views) {
			if (view.name == name) {
				return view;
			}
		}
		views.push_back(TakeView{});
		views.back().name = name;
		return views.back();
	};

	for (const DirectoryTake &take : local) {
		if (take.name.empty()) {
			continue;
		}
		TakeView &view = findView(take.name);
		view.normalPath = take.normalPath;
		view.verticalPath = take.verticalPath;
		view.audioPath = take.audioPath;
		view.normalBytes = take.normalBytes;
		view.verticalBytes = take.verticalBytes;
	}
	for (const IndexEntry &entry : uploaded) {
		if (!entry.success || entry.takeName.empty()) {
			continue;
		}
		TakeView &view = findView(entry.takeName);
		switch (entry.role) {
		case ObjectRole::Vertical:
			view.verticalInCloud = true;
			view.verticalKey = entry.key;
			if (!entry.thumbnailPath.empty()) {
				view.verticalThumbnail = entry.thumbnailPath;
			}
			break;
		case ObjectRole::Audio:
			view.audioInCloud = true;
			view.audioKey = entry.key;
			break;
		case ObjectRole::Normal:
			view.normalInCloud = true;
			view.normalKey = entry.key;
			if (!entry.thumbnailPath.empty()) {
				view.normalThumbnail = entry.thumbnailPath;
			}
			break;
		}
	}
	std::sort(views.begin(), views.end(), [](const TakeView &left, const TakeView &right) {
		if (left.name != right.name) {
			return left.name > right.name;
		}
		return left.normalPath + left.verticalPath > right.normalPath + right.verticalPath;
	});
	return views;
}

} // namespace OBS::Cloud
