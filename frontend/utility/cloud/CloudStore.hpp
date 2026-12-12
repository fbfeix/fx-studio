#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace OBS::Cloud {

enum class Retention { KeepLocal, PreviewOnly };

enum class ObjectRole { Normal, Vertical, Audio };

struct Config {
	bool enabled = false;
	std::string endpoint;
	std::string region;
	std::string bucket;
	std::string accessKeyId;
	std::string secret;
	std::string objectPrefix;
	bool pathStyle = false;
	Retention retention = Retention::KeepLocal;

	/* Endpoint, region, bucket, and both credentials are set. */
	[[nodiscard]] bool HasCredentials() const;
	/* Disabled configs are never usable, so they never upload or delete. */
	[[nodiscard]] bool Usable() const;
};

[[nodiscard]] std::string TrimCopy(std::string_view value);
[[nodiscard]] Retention RetentionFromString(std::string_view value);
[[nodiscard]] const char *RetentionToString(Retention retention) noexcept;

/* Prefix plus relative name, with no leading slash. Empty when a segment is
 * empty, ".", or "..", or when the name is absolute. */
[[nodiscard]] std::optional<std::string> MakeObjectKey(const std::string &prefix, const std::string &relativeName);

struct TakeFile {
	std::string relativeName;
	ObjectRole role = ObjectRole::Normal;
};

/* The media file stays one object. A separate audio file is included only when
 * filesPresent has the same stem and an audio extension. */
[[nodiscard]] std::vector<TakeFile> ObjectsForTake(const std::string &mediaFile,
						   const std::vector<std::string> &filesPresent);

[[nodiscard]] bool IsAudioExtension(std::string_view extension);
[[nodiscard]] std::string TakeNameOf(const std::string &filename);

[[nodiscard]] bool ShouldDeleteLocalMedia(const Config &config, bool uploadSucceeded, bool isThumbnail);

/* True for /home/felix/Videos and anything under it. Lexical only: it does not
 * touch the filesystem. */
[[nodiscard]] bool IsProtectedMediaPath(const std::string &path);

/* Removes the file only when retention allows it and the path is not protected.
 * A missing file is not a successful delete. */
bool DeleteLocalMedia(const Config &config, bool uploadSucceeded, bool isThumbnail, const std::string &path);

struct SignedHeader {
	std::string name;
	std::string value;
};

struct SignedRequest {
	std::string method;
	std::string url;
	std::string host;
	std::string authorization;
	std::string amzDate;
	std::string payloadHash;
	std::string signedHeaders;
	std::vector<SignedHeader> headers;
};

struct SignInput {
	std::string method;
	std::string endpoint;
	std::string region;
	std::string bucket;
	std::string key;
	bool pathStyle = false;
	std::string accessKeyId;
	std::string secret;
	std::string amzDate;
	std::string payloadHash;
	std::vector<SignedHeader> extraHeaders;
};

[[nodiscard]] std::optional<SignedRequest> SignS3Request(const SignInput &input);
[[nodiscard]] std::string Sha256HexOfBytes(const void *data, size_t size);
[[nodiscard]] std::string Sha256HexOfFile(const std::string &path);
[[nodiscard]] std::string RedactForLog(std::string text, const std::string &secret, const std::string &signature);

inline constexpr const char *kEmptyPayloadHash = "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855";

struct PutResult {
	bool ok = false;
	std::string etag;
	uint64_t size = 0;
};

struct HeadResult {
	bool ok = false;
	bool exists = false;
	uint64_t size = 0;
	std::string etag;
};

class CloudStore {
public:
	virtual ~CloudStore() = default;
	virtual PutResult PutFile(const std::string &key, const std::string &localPath) = 0;
	virtual bool GetFile(const std::string &key, const std::string &localPath) = 0;
	virtual HeadResult Head(const std::string &key) = 0;
	virtual bool Delete(const std::string &key) = 0;
};

class MemoryStore final : public CloudStore {
public:
	PutResult PutFile(const std::string &key, const std::string &localPath) override;
	bool GetFile(const std::string &key, const std::string &localPath) override;
	HeadResult Head(const std::string &key) override;
	bool Delete(const std::string &key) override;

private:
	std::map<std::string, std::string> objects;
};

class S3Store final : public CloudStore {
public:
	explicit S3Store(Config config);

	PutResult PutFile(const std::string &key, const std::string &localPath) override;
	bool GetFile(const std::string &key, const std::string &localPath) override;
	HeadResult Head(const std::string &key) override;
	bool Delete(const std::string &key) override;

	/* Signed request only. Does not open a connection. */
	[[nodiscard]] std::optional<SignedRequest> Build(const std::string &method, const std::string &key,
							 const std::string &payloadHash,
							 const std::string &amzDate) const;

private:
	Config config;
};

struct IndexEntry {
	std::string key;
	uint64_t size = 0;
	std::string etag;
	bool success = false;
	std::string localPath;
	std::string thumbnailPath;
	std::string takeName;
	ObjectRole role = ObjectRole::Normal;
};

class UploadIndex {
public:
	explicit UploadIndex(std::string path);

	bool Load();
	bool Save() const;
	void Upsert(IndexEntry entry);
	/* Keeps the object key. A failed local rename must not delete the object. */
	void RetargetTake(const std::string &oldName, const std::string &newName);
	[[nodiscard]] const std::vector<IndexEntry> &Entries() const noexcept { return entries; }
	[[nodiscard]] const std::string &Path() const noexcept { return path; }

private:
	std::string path;
	std::vector<IndexEntry> entries;
};

struct DirectoryTake {
	std::string name;
	std::string normalPath;
	std::string verticalPath;
	std::string audioPath;
	uint64_t normalBytes = 0;
	uint64_t verticalBytes = 0;
};

struct TakeView {
	std::string name;
	std::string normalPath;
	std::string verticalPath;
	std::string audioPath;
	uint64_t normalBytes = 0;
	uint64_t verticalBytes = 0;
	std::string normalThumbnail;
	std::string verticalThumbnail;
	bool normalInCloud = false;
	bool verticalInCloud = false;
	bool audioInCloud = false;
	std::string normalKey;
	std::string verticalKey;
	std::string audioKey;
};

/* Local paths come only from the directory listing. A take that exists only in
 * the index stays, with an empty media path and the stored thumbnail. */
[[nodiscard]] std::vector<TakeView> MergeTakes(const std::vector<DirectoryTake> &local,
					       const std::vector<IndexEntry> &uploaded);

[[nodiscard]] const char *RoleToString(ObjectRole role) noexcept;
[[nodiscard]] ObjectRole RoleFromString(std::string_view role) noexcept;

} // namespace OBS::Cloud
