#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>

extern "C" {
#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <cmocka.h>
}

#include <utility/cloud/CloudStore.hpp>
#include <utility/cloud/fx_cloud.h>

using namespace OBS::Cloud;

static int tempSerial = 0;

static std::filesystem::path MakeTemp()
{
	auto dir = std::filesystem::temp_directory_path() / "fx-cloud-tests" / std::to_string(++tempSerial);
	std::filesystem::remove_all(dir);
	std::filesystem::create_directories(dir);
	return dir;
}

static void WriteFile(const std::filesystem::path &path, const std::string &bytes)
{
	std::ofstream out(path, std::ios::binary);
	out << bytes;
}

static std::string ReadFile(const std::filesystem::path &path)
{
	std::ifstream in(path, std::ios::binary);
	return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

static Config CompleteConfig()
{
	Config config;
	config.enabled = true;
	config.endpoint = "https://fsn1.your-objectstorage.com";
	config.region = "fsn1";
	config.bucket = "mybucket";
	config.accessKeyId = "AKIAIOSFODNN7EXAMPLE";
	config.secret = "wJalrXUtnFEMI/K7MDENG/bPxRfiCYEXAMPLEKEY";
	config.objectPrefix = "takes";
	return config;
}

static void sha256_empty_and_abc(void **)
{
	assert_string_equal(Sha256HexOfBytes("", 0).c_str(), kEmptyPayloadHash);
	const char *abc = "abc";
	assert_string_equal(Sha256HexOfBytes(abc, 3).c_str(),
			    "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
}

static void config_defaults_are_off(void **)
{
	Config config;

	assert_false(config.enabled);
	assert_false(config.pathStyle);
	assert_int_equal(static_cast<int>(config.retention), static_cast<int>(Retention::KeepLocal));
	assert_false(config.Usable());
	assert_false(config.HasCredentials());
}

static void config_rejects_incomplete_s3(void **)
{
	Config config = CompleteConfig();
	assert_true(config.Usable());

	config.enabled = false;
	assert_false(config.Usable());
	assert_true(config.HasCredentials());

	config = CompleteConfig();
	config.endpoint = "  ";
	assert_false(config.Usable());

	config = CompleteConfig();
	config.bucket = "";
	assert_false(config.Usable());

	config = CompleteConfig();
	config.accessKeyId = "";
	assert_false(config.Usable());

	config = CompleteConfig();
	config.secret = "";
	assert_false(config.Usable());

	config = CompleteConfig();
	config.region = "";
	assert_false(config.Usable());
}

static void object_key_joins_prefix_without_a_leading_slash(void **)
{
	auto key = MakeObjectKey("takes", "2026-12-12 10-00-00.mkv");
	assert_true(key.has_value());
	assert_string_equal(key->c_str(), "takes/2026-12-12 10-00-00.mkv");

	auto vertical = MakeObjectKey("/takes/", "2026-12-12 10-00-00-vertical.mkv");
	assert_true(vertical.has_value());
	assert_string_equal(vertical->c_str(), "takes/2026-12-12 10-00-00-vertical.mkv");
	assert_string_not_equal(key->c_str(), vertical->c_str());

	auto bare = MakeObjectKey("", "a.mkv");
	assert_true(bare.has_value());
	assert_string_equal(bare->c_str(), "a.mkv");
	assert_int_not_equal(bare->front(), '/');
}

static void object_key_refuses_dotdot(void **)
{
	assert_false(MakeObjectKey("takes", "../secret.mkv").has_value());
	assert_false(MakeObjectKey("takes", "..").has_value());
	assert_false(MakeObjectKey("../x", "a.mkv").has_value());
	assert_false(MakeObjectKey("takes", "/etc/passwd").has_value());
	assert_false(MakeObjectKey("takes", "foo/../../x.mkv").has_value());
	assert_false(MakeObjectKey("a/../b", "c.mkv").has_value());
}

static void take_keeps_container_and_separate_audio(void **)
{
	const std::vector<std::string> present = {"show.mkv", "show-vertical.mkv", "show.wav", "other.mp3",
						  "notes.txt"};

	auto only = ObjectsForTake("show.mkv", {"show.mkv"});
	assert_int_equal(only.size(), 1);
	assert_string_equal(only[0].relativeName.c_str(), "show.mkv");
	assert_int_equal(static_cast<int>(only[0].role), static_cast<int>(ObjectRole::Normal));

	auto normal = ObjectsForTake("show.mkv", present);
	assert_int_equal(normal.size(), 2);
	assert_string_equal(normal[0].relativeName.c_str(), "show.mkv");
	assert_string_equal(normal[1].relativeName.c_str(), "show.wav");
	assert_int_equal(static_cast<int>(normal[1].role), static_cast<int>(ObjectRole::Audio));

	auto vertical = ObjectsForTake("show-vertical.mkv", present);
	assert_int_equal(vertical.size(), 1);
	assert_string_equal(vertical[0].relativeName.c_str(), "show-vertical.mkv");
	assert_int_equal(static_cast<int>(vertical[0].role), static_cast<int>(ObjectRole::Vertical));

	const std::vector<std::string> withVerticalAudio = {"show-vertical.mkv", "show.wav", "show-vertical.WAV"};
	auto verticalAudio = ObjectsForTake("show-vertical.mkv", withVerticalAudio);
	assert_int_equal(verticalAudio.size(), 2);
	assert_string_equal(verticalAudio[1].relativeName.c_str(), "show-vertical.WAV");
}

static void retention_deletes_only_a_successful_preview(void **)
{
	Config config;
	config.enabled = true;
	config.retention = Retention::PreviewOnly;

	assert_true(ShouldDeleteLocalMedia(config, true, false));
	assert_false(ShouldDeleteLocalMedia(config, false, false));
	assert_false(ShouldDeleteLocalMedia(config, true, true));

	config.retention = Retention::KeepLocal;
	assert_false(ShouldDeleteLocalMedia(config, true, false));

	config.enabled = false;
	config.retention = Retention::PreviewOnly;
	assert_false(ShouldDeleteLocalMedia(config, true, false));
}

static void retention_never_deletes_protected_or_failed_files(void **)
{
	Config config;
	config.enabled = true;
	config.retention = Retention::PreviewOnly;

	assert_true(IsProtectedMediaPath("/home/felix/Videos/a.mkv"));
	assert_true(IsProtectedMediaPath("/home/felix/Videos"));
	assert_true(IsProtectedMediaPath("/tmp/../home/felix/Videos/a.mkv"));
	assert_false(IsProtectedMediaPath("/tmp/a.mkv"));
	assert_false(IsProtectedMediaPath("/home/felix/Videos-other/a.mkv"));
	assert_false(DeleteLocalMedia(config, true, false, "/home/felix/Videos/a.mkv"));

	auto dir = MakeTemp();
	auto file = dir / "clip.mkv";
	WriteFile(file, "video");
	assert_false(DeleteLocalMedia(config, false, false, file.string()));
	assert_true(std::filesystem::exists(file));
	assert_false(DeleteLocalMedia(config, true, true, file.string()));
	assert_true(std::filesystem::exists(file));

	config.retention = Retention::KeepLocal;
	assert_false(DeleteLocalMedia(config, true, false, file.string()));
	assert_true(std::filesystem::exists(file));

	config.retention = Retention::PreviewOnly;
	assert_true(DeleteLocalMedia(config, true, false, file.string()));
	assert_false(std::filesystem::exists(file));

	std::filesystem::remove_all(dir);
}

static void sigv4_matches_aws_get_object_vector(void **)
{
	SignInput input;
	input.method = "GET";
	input.endpoint = "https://s3.amazonaws.com";
	input.region = "us-east-1";
	input.bucket = "examplebucket";
	input.key = "test.txt";
	input.pathStyle = false;
	input.accessKeyId = "AKIAIOSFODNN7EXAMPLE";
	input.secret = "wJalrXUtnFEMI/K7MDENG/bPxRfiCYEXAMPLEKEY";
	input.amzDate = "20130524T000000Z";
	input.payloadHash = kEmptyPayloadHash;
	input.extraHeaders.push_back({"Range", "bytes=0-9"});

	auto signedRequest = SignS3Request(input);
	assert_true(signedRequest.has_value());
	assert_string_equal(signedRequest->method.c_str(), "GET");
	assert_string_equal(signedRequest->host.c_str(), "examplebucket.s3.amazonaws.com");
	assert_string_equal(signedRequest->url.c_str(), "https://examplebucket.s3.amazonaws.com/test.txt");
	assert_string_equal(signedRequest->signedHeaders.c_str(), "host;range;x-amz-content-sha256;x-amz-date");
	assert_string_equal(signedRequest->authorization.c_str(),
			    "AWS4-HMAC-SHA256 Credential=AKIAIOSFODNN7EXAMPLE/20130524/us-east-1/s3/aws4_request,"
			    "SignedHeaders=host;range;x-amz-content-sha256;x-amz-date,"
			    "Signature=f0e8bdb87c964420e857bd35b5d6ed310bd44f0170aba48dd91039c6036bdb41");
	assert_true(signedRequest->authorization.find(input.secret) == std::string::npos);
}

static void s3_request_builder_sets_method_url_host_and_signed_headers(void **)
{
	Config config = CompleteConfig();
	S3Store store(config);
	auto request = store.Build("PUT", "takes/show.mkv", kEmptyPayloadHash, "20130524T000000Z");

	assert_true(request.has_value());
	assert_string_equal(request->method.c_str(), "PUT");
	assert_string_equal(request->url.c_str(), "https://mybucket.fsn1.your-objectstorage.com/takes/show.mkv");
	assert_string_equal(request->host.c_str(), "mybucket.fsn1.your-objectstorage.com");
	assert_string_equal(request->signedHeaders.c_str(), "host;x-amz-content-sha256;x-amz-date");
	assert_string_equal(request->authorization.c_str(),
			    "AWS4-HMAC-SHA256 Credential=AKIAIOSFODNN7EXAMPLE/20130524/fsn1/s3/aws4_request,"
			    "SignedHeaders=host;x-amz-content-sha256;x-amz-date,"
			    "Signature=e4759ff4cfab2a9566b17d8d52fbe718c74efb97f17f8ceec400863f6e9464e1");
	assert_true(request->authorization.find(config.secret) == std::string::npos);

	config.pathStyle = true;
	S3Store pathStyle(config);
	auto pathRequest = pathStyle.Build("PUT", "takes/show.mkv", kEmptyPayloadHash, "20130524T000000Z");
	assert_true(pathRequest.has_value());
	assert_string_equal(pathRequest->method.c_str(), "PUT");
	assert_string_equal(pathRequest->url.c_str(), "https://fsn1.your-objectstorage.com/mybucket/takes/show.mkv");
	assert_string_equal(pathRequest->host.c_str(), "fsn1.your-objectstorage.com");
	assert_string_equal(pathRequest->signedHeaders.c_str(), "host;x-amz-content-sha256;x-amz-date");
	assert_string_equal(pathRequest->authorization.c_str(),
			    "AWS4-HMAC-SHA256 Credential=AKIAIOSFODNN7EXAMPLE/20130524/fsn1/s3/aws4_request,"
			    "SignedHeaders=host;x-amz-content-sha256;x-amz-date,"
			    "Signature=d2e312d2d84ae616d0f2b1ffe09e24136fcf6d63c064fb8d547e88258baf258a");
}

static void redact_removes_secret_and_signature(void **)
{
	const std::string secret = "wJalrXUtnFEMI/K7MDENG/bPxRfiCYEXAMPLEKEY";
	const std::string signature = "f0e8bdb87c964420e857bd35b5d6ed310bd44f0170aba48dd91039c6036bdb41";
	const std::string line = "PUT secret=" + secret + " Authorization: Signature=" + signature;
	const std::string redacted = RedactForLog(line, secret, signature);

	assert_true(redacted.find(secret) == std::string::npos);
	assert_true(redacted.find(signature) == std::string::npos);
	assert_true(redacted.find("[redacted]") != std::string::npos);
}

static void index_round_trip_and_retarget_keeps_the_key(void **)
{
	auto dir = MakeTemp();
	auto path = dir / "cloud-recordings.json";
	UploadIndex index(path.string());

	IndexEntry entry;
	entry.key = "takes/show.mkv";
	entry.size = 42;
	entry.etag = "abc\"etag";
	entry.success = true;
	entry.localPath = (dir / "show.mkv").string();
	entry.thumbnailPath = (dir / "show.jpg").string();
	entry.takeName = "show";
	entry.role = ObjectRole::Normal;
	index.Upsert(entry);

	IndexEntry vertical;
	vertical.key = "takes/show-vertical.mkv";
	vertical.size = 7;
	vertical.etag = "vert";
	vertical.success = true;
	vertical.localPath = (dir / "show-vertical.mkv").string();
	vertical.thumbnailPath = (dir / "show-vertical.jpg").string();
	vertical.takeName = "show";
	vertical.role = ObjectRole::Vertical;
	index.Upsert(vertical);

	assert_true(index.Save());

	UploadIndex loaded(path.string());
	assert_true(loaded.Load());
	assert_int_equal(loaded.Entries().size(), 2);
	assert_string_equal(loaded.Entries()[0].key.c_str(), "takes/show.mkv");
	assert_int_equal(loaded.Entries()[0].size, 42);
	assert_string_equal(loaded.Entries()[0].etag.c_str(), "abc\"etag");
	assert_true(loaded.Entries()[0].success);
	assert_string_equal(loaded.Entries()[0].localPath.c_str(), entry.localPath.c_str());
	assert_string_equal(loaded.Entries()[0].thumbnailPath.c_str(), entry.thumbnailPath.c_str());
	assert_string_equal(loaded.Entries()[0].takeName.c_str(), "show");
	assert_int_equal(static_cast<int>(loaded.Entries()[0].role), static_cast<int>(ObjectRole::Normal));
	assert_int_equal(static_cast<int>(loaded.Entries()[1].role), static_cast<int>(ObjectRole::Vertical));

	loaded.RetargetTake("show", "renamed");
	assert_string_equal(loaded.Entries()[0].key.c_str(), "takes/show.mkv");
	assert_string_equal(loaded.Entries()[1].key.c_str(), "takes/show-vertical.mkv");
	assert_string_equal(loaded.Entries()[0].takeName.c_str(), "renamed");
	assert_true(loaded.Entries()[0].localPath.find("renamed.mkv") != std::string::npos);
	assert_true(loaded.Entries()[1].localPath.find("renamed-vertical.mkv") != std::string::npos);

	std::filesystem::remove_all(dir);
}

static void merge_keeps_a_remote_take_with_its_thumbnail(void **)
{
	DirectoryTake local;
	local.name = "show";
	local.normalPath = "/tmp/show.mkv";
	local.normalBytes = 42;

	IndexEntry entry;
	entry.key = "takes/show.mkv";
	entry.success = true;
	entry.takeName = "show";
	entry.role = ObjectRole::Normal;
	entry.thumbnailPath = "/cache/show.jpg";
	entry.localPath = "/old/show.mkv";

	auto present = MergeTakes({local}, {entry});
	assert_int_equal(present.size(), 1);
	assert_string_equal(present[0].normalPath.c_str(), "/tmp/show.mkv");
	assert_true(present[0].normalInCloud);
	assert_string_equal(present[0].normalThumbnail.c_str(), "/cache/show.jpg");
	assert_string_equal(present[0].normalKey.c_str(), "takes/show.mkv");

	entry.success = false;
	auto failed = MergeTakes({local}, {entry});
	assert_false(failed[0].normalInCloud);

	entry.success = true;
	IndexEntry audio;
	audio.key = "takes/show.wav";
	audio.success = true;
	audio.takeName = "show";
	audio.role = ObjectRole::Audio;
	auto remote = MergeTakes({}, {entry, audio});
	assert_int_equal(remote.size(), 1);
	assert_string_equal(remote[0].name.c_str(), "show");
	assert_true(remote[0].normalPath.empty());
	assert_true(remote[0].verticalPath.empty());
	assert_true(remote[0].audioPath.empty());
	assert_string_equal(remote[0].normalThumbnail.c_str(), "/cache/show.jpg");
	assert_true(remote[0].normalInCloud);
	assert_true(remote[0].audioInCloud);

	IndexEntry older;
	older.key = "a.mkv";
	older.success = true;
	older.takeName = "a";
	older.role = ObjectRole::Normal;
	IndexEntry newer;
	newer.key = "b.mkv";
	newer.success = true;
	newer.takeName = "b";
	newer.role = ObjectRole::Normal;
	auto ordered = MergeTakes({}, {older, newer});
	assert_string_equal(ordered[0].name.c_str(), "b");
	assert_string_equal(ordered[1].name.c_str(), "a");
}

static void memory_store_put_get_head_delete(void **)
{
	auto dir = MakeTemp();
	auto source = dir / "a.mkv";
	WriteFile(source, "hello");

	MemoryStore store;
	PutResult put = store.PutFile("takes/a.mkv", source.string());
	assert_true(put.ok);
	assert_int_equal(put.size, 5);

	HeadResult head = store.Head("takes/a.mkv");
	assert_true(head.ok);
	assert_true(head.exists);
	assert_int_equal(head.size, 5);

	auto dest = dir / "out.mkv";
	assert_true(store.GetFile("takes/a.mkv", dest.string()));
	assert_string_equal(ReadFile(dest).c_str(), "hello");

	assert_true(store.Delete("takes/a.mkv"));
	HeadResult gone = store.Head("takes/a.mkv");
	assert_true(gone.ok);
	assert_false(gone.exists);

	std::filesystem::remove_all(dir);
}

static void c_api_memory_put_get_and_null_config(void **)
{
	assert_null(fx_cloud_open(nullptr));
	assert_int_equal(fx_cloud_config_usable(nullptr), 0);
	fx_cloud_config_set(nullptr, 1, "https://fsn1.your-objectstorage.com", "fsn1", "b", "k", "s", "", 0, 0);
	assert_int_equal(fx_cloud_put_file(nullptr, "k", "p"), 0);
	assert_int_equal(fx_cloud_get_file(nullptr, "k", "p"), 0);
	assert_int_equal(fx_cloud_head(nullptr, "k", nullptr), 0);
	assert_int_equal(fx_cloud_delete(nullptr, "k"), 0);
	fx_cloud_close(nullptr);
	fx_cloud_config_destroy(nullptr);

	fx_cloud_config *config = fx_cloud_config_create();
	assert_non_null(config);
	fx_cloud_config_set(config, 1, "", "fsn1", "bucket", "key", "secret", "", 0, 0);
	assert_int_equal(fx_cloud_config_usable(config), 0);
	assert_null(fx_cloud_open(config));

	fx_cloud_config_set(config, 0, "https://fsn1.your-objectstorage.com", "fsn1", "bucket", "key", "secret",
			    "takes", 0, 0);
	assert_int_equal(fx_cloud_config_usable(config), 0);
	assert_null(fx_cloud_open(config));
	fx_cloud_config_destroy(config);

	auto dir = MakeTemp();
	auto source = dir / "a.mkv";
	WriteFile(source, "hello");
	fx_cloud_store *store = fx_cloud_open_memory();
	assert_non_null(store);
	assert_int_equal(fx_cloud_put_file(store, "takes/a.mkv", source.c_str()), 1);
	auto dest = dir / "out.mkv";
	assert_int_equal(fx_cloud_get_file(store, "takes/a.mkv", dest.c_str()), 1);
	assert_string_equal(ReadFile(dest).c_str(), "hello");
	uint64_t size = 0;
	assert_int_equal(fx_cloud_head(store, "takes/a.mkv", &size), 1);
	assert_int_equal(size, 5);
	fx_cloud_close(store);
	std::filesystem::remove_all(dir);
}

int main()
{
	const struct CMUnitTest tests[] = {
		cmocka_unit_test(sha256_empty_and_abc),
		cmocka_unit_test(config_defaults_are_off),
		cmocka_unit_test(config_rejects_incomplete_s3),
		cmocka_unit_test(object_key_joins_prefix_without_a_leading_slash),
		cmocka_unit_test(object_key_refuses_dotdot),
		cmocka_unit_test(take_keeps_container_and_separate_audio),
		cmocka_unit_test(retention_deletes_only_a_successful_preview),
		cmocka_unit_test(retention_never_deletes_protected_or_failed_files),
		cmocka_unit_test(sigv4_matches_aws_get_object_vector),
		cmocka_unit_test(s3_request_builder_sets_method_url_host_and_signed_headers),
		cmocka_unit_test(redact_removes_secret_and_signature),
		cmocka_unit_test(index_round_trip_and_retarget_keeps_the_key),
		cmocka_unit_test(merge_keeps_a_remote_take_with_its_thumbnail),
		cmocka_unit_test(memory_store_put_get_head_delete),
		cmocka_unit_test(c_api_memory_put_get_and_null_config),
	};
	return cmocka_run_group_tests(tests, nullptr, nullptr);
}
