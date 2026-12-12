#include <filesystem>
#include <fstream>
#include <vector>

extern "C" {
#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <cmocka.h>
}

#include <obs-data.h>
#include <obs.h>

#include <utility/vertical/VerticalModel.hpp>

using namespace OBS::Vertical;

static void config_defaults_when_missing(void **)
{
	obs_data_t *empty = obs_data_create();

	VerticalConfig cfg = VerticalConfig::FromData(empty);

	assert_int_equal(cfg.width, 1080);
	assert_int_equal(cfg.height, 1920);
	assert_true(cfg.record);
	assert_false(cfg.stream);
	assert_true(cfg.canvasUuid.empty());

	obs_data_release(empty);
}

static void config_defaults_for_null_data(void **)
{
	VerticalConfig cfg = VerticalConfig::FromData(nullptr);

	assert_int_equal(cfg.width, 1080);
	assert_int_equal(cfg.height, 1920);
}

static void config_round_trip(void **)
{
	VerticalConfig in;
	in.width = 720;
	in.height = 1280;
	in.record = false;
	in.stream = true;
	in.canvasUuid = "5fa3b629-a2a9-4336-bcfa-38575bc5cfaa";

	obs_data_t *data = in.ToData();
	VerticalConfig out = VerticalConfig::FromData(data);
	obs_data_release(data);

	assert_int_equal(out.width, 720);
	assert_int_equal(out.height, 1280);
	assert_false(out.record);
	assert_true(out.stream);
	assert_string_equal(out.canvasUuid.c_str(), "5fa3b629-a2a9-4336-bcfa-38575bc5cfaa");
}

static void config_writes_version(void **)
{
	VerticalConfig in;
	obs_data_t *data = in.ToData();

	assert_int_equal(obs_data_get_int(data, "version"), VerticalConfig::kVersion);

	obs_data_release(data);
}

static void config_rejects_zero_size(void **)
{
	obs_data_t *data = obs_data_create();
	obs_data_set_int(data, "width", 0);
	obs_data_set_int(data, "height", 1280);

	VerticalConfig cfg = VerticalConfig::FromData(data);

	assert_int_equal(cfg.width, 1080);
	assert_int_equal(cfg.height, 1920);

	obs_data_release(data);
}

static void config_rejects_oversized(void **)
{
	obs_data_t *data = obs_data_create();
	obs_data_set_int(data, "width", 1080);
	obs_data_set_int(data, "height", 100000);

	VerticalConfig cfg = VerticalConfig::FromData(data);

	assert_int_equal(cfg.width, 1080);
	assert_int_equal(cfg.height, 1920);

	obs_data_release(data);
}

static void resolve_uses_configured_canvas(void **)
{
	VerticalConfig cfg;
	cfg.canvasUuid = "mine";
	std::vector<CanvasRef> canvases = {{"Aitum Vertical", "aitum"}, {"Vertical", "mine"}};

	CanvasResolution res = ResolveCanvas(cfg, canvases);

	assert_int_equal(static_cast<int>(res.action), static_cast<int>(CanvasAction::UseExisting));
	assert_string_equal(res.uuid.c_str(), "mine");
}

static void resolve_adopts_aitum_canvas_without_config(void **)
{
	VerticalConfig cfg;
	std::vector<CanvasRef> canvases = {{"Aitum Vertical", "aitum"}};

	CanvasResolution res = ResolveCanvas(cfg, canvases);

	assert_int_equal(static_cast<int>(res.action), static_cast<int>(CanvasAction::AdoptAitum));
	assert_string_equal(res.uuid.c_str(), "aitum");
}

static void resolve_adopts_aitum_when_configured_canvas_is_gone(void **)
{
	VerticalConfig cfg;
	cfg.canvasUuid = "deleted";
	std::vector<CanvasRef> canvases = {{"Aitum Vertical", "aitum"}};

	CanvasResolution res = ResolveCanvas(cfg, canvases);

	assert_int_equal(static_cast<int>(res.action), static_cast<int>(CanvasAction::AdoptAitum));
}

static void resolve_creates_when_nothing_matches(void **)
{
	VerticalConfig cfg;
	std::vector<CanvasRef> canvases = {{"Something else", "x"}};

	CanvasResolution res = ResolveCanvas(cfg, canvases);

	assert_int_equal(static_cast<int>(res.action), static_cast<int>(CanvasAction::Create));
	assert_true(res.uuid.empty());
}

static void video_info_follows_main_but_uses_vertical_size(void **)
{
	obs_video_info main = {};
	main.fps_num = 60;
	main.fps_den = 1;
	main.base_width = 1920;
	main.base_height = 1080;
	main.output_width = 1280;
	main.output_height = 720;
	main.output_format = VIDEO_FORMAT_NV12;
	main.colorspace = VIDEO_CS_709;
	main.range = VIDEO_RANGE_PARTIAL;
	main.scale_type = OBS_SCALE_BICUBIC;

	VerticalConfig cfg;
	cfg.width = 1080;
	cfg.height = 1920;

	obs_video_info v = MakeVideoInfo(main, cfg);

	assert_int_equal(v.base_width, 1080);
	assert_int_equal(v.base_height, 1920);
	assert_int_equal(v.output_width, 1080);
	assert_int_equal(v.output_height, 1920);
	assert_int_equal(v.fps_num, 60);
	assert_int_equal(v.fps_den, 1);
	assert_int_equal(v.output_format, VIDEO_FORMAT_NV12);
	assert_int_equal(v.colorspace, VIDEO_CS_709);
	assert_int_equal(v.range, VIDEO_RANGE_PARTIAL);
	assert_int_equal(v.scale_type, OBS_SCALE_BICUBIC);
}

static void unique_name_returns_base_when_free(void **)
{
	std::vector<std::string> taken = {"Scene", "Other"};

	assert_string_equal(UniqueName("Vertical Scene", taken).c_str(), "Vertical Scene");
}

static void unique_name_appends_counter(void **)
{
	std::vector<std::string> taken = {"Vertical Scene", "Vertical Scene 2"};

	assert_string_equal(UniqueName("Vertical Scene", taken).c_str(), "Vertical Scene 3");
}

static void unique_name_fills_first_gap(void **)
{
	std::vector<std::string> taken = {"Vertical Scene", "Vertical Scene 3"};

	assert_string_equal(UniqueName("Vertical Scene", taken).c_str(), "Vertical Scene 2");
}

static void vertical_path_inserts_suffix_before_extension(void **)
{
	assert_string_equal(VerticalRecordingPath("/home/felix/2026-11-23 13-00-00.mkv").c_str(),
			    "/home/felix/2026-11-23 13-00-00-vertical.mkv");
}

static void vertical_path_ignores_dots_in_directories(void **)
{
	assert_string_equal(VerticalRecordingPath("/home/felix/my.videos/recording").c_str(),
			    "/home/felix/my.videos/recording-vertical");
}

static void vertical_path_keeps_hidden_file_name(void **)
{
	assert_string_equal(VerticalRecordingPath("/tmp/.hidden").c_str(), "/tmp/.hidden-vertical");
}

static void vertical_path_empty_stays_empty(void **)
{
	assert_true(VerticalRecordingPath("").empty());
}

static std::filesystem::path MakeTakeDir()
{
	auto dir = std::filesystem::temp_directory_path() / "obs-takes";
	std::filesystem::remove_all(dir);
	std::filesystem::create_directories(dir);
	return dir;
}

static void Touch(const std::filesystem::path &file)
{
	std::ofstream out(file);
	out << "x";
}

static void list_pairs_file_from_vertical_recording_path(void **)
{
	auto dir = MakeTakeDir();
	auto main = dir / "2026-12-08 09-44-45.mov";
	Touch(main);
	Touch(VerticalRecordingPath(main.string()));

	auto takes = ListRecordingTakes(dir.string());

	assert_int_equal(takes.size(), 1);
	assert_string_equal(takes[0].name.c_str(), "2026-12-08 09-44-45");
	assert_string_equal(takes[0].normalPath.c_str(), main.string().c_str());
	assert_string_equal(takes[0].verticalPath.c_str(), VerticalRecordingPath(main.string()).c_str());
	assert_true(takes[0].normalBytes > 0);
	assert_true(takes[0].verticalBytes > 0);
	std::filesystem::remove_all(dir);
}

static void list_keeps_vertical_without_normal(void **)
{
	auto dir = MakeTakeDir();
	Touch(dir / "2026-12-03 16-10-03-vertical.mov");

	auto takes = ListRecordingTakes(dir.string());

	assert_int_equal(takes.size(), 1);
	assert_string_equal(takes[0].name.c_str(), "2026-12-03 16-10-03");
	assert_true(takes[0].normalPath.empty());
	assert_false(takes[0].verticalPath.empty());
	std::filesystem::remove_all(dir);
}

static void list_keeps_normal_without_vertical(void **)
{
	auto dir = MakeTakeDir();
	Touch(dir / "2026-12-08 10-23-30.mov");

	auto takes = ListRecordingTakes(dir.string());

	assert_int_equal(takes.size(), 1);
	assert_string_equal(takes[0].name.c_str(), "2026-12-08 10-23-30");
	assert_false(takes[0].normalPath.empty());
	assert_true(takes[0].verticalPath.empty());
	std::filesystem::remove_all(dir);
}

static void list_ignores_other_files_and_sorts_newest_name_first(void **)
{
	auto dir = MakeTakeDir();
	Touch(dir / "2026-12-04 20-58-57.mov");
	Touch(dir / "2026-12-08 09-44-45.mkv");
	Touch(dir / "2026-12-08 09-44-45-vertical.mkv");
	Touch(dir / "notes.txt");
	std::filesystem::create_directory(dir / "subdir");
	Touch(dir / "subdir" / "ignored.mov");

	auto takes = ListRecordingTakes(dir.string());

	assert_int_equal(takes.size(), 2);
	assert_string_equal(takes[0].name.c_str(), "2026-12-08 09-44-45");
	assert_false(takes[0].verticalPath.empty());
	assert_string_equal(takes[1].name.c_str(), "2026-12-04 20-58-57");
	assert_true(takes[1].verticalPath.empty());
	std::filesystem::remove_all(dir);
}

static void list_does_not_pair_different_extensions(void **)
{
	auto dir = MakeTakeDir();
	Touch(dir / "take.mov");
	Touch(dir / "take-vertical.mkv");

	auto takes = ListRecordingTakes(dir.string());

	assert_int_equal(takes.size(), 2);
	assert_true(takes[0].verticalPath.empty() || takes[0].normalPath.empty());
	assert_true(takes[1].verticalPath.empty() || takes[1].normalPath.empty());
	std::filesystem::remove_all(dir);
}

static void list_missing_directory_is_empty(void **)
{
	auto takes = ListRecordingTakes("/tmp/obs-takes-does-not-exist");
	assert_int_equal(takes.size(), 0);
}

static RecordingTake TakeIn(const std::filesystem::path &dir)
{
	auto takes = ListRecordingTakes(dir.string());
	assert_int_equal(takes.size(), 1);
	return takes[0];
}

static void rename_moves_both_files(void **)
{
	auto dir = MakeTakeDir();
	Touch(dir / "2026-12-11 17-29-20.mov");
	Touch(dir / "2026-12-11 17-29-20-vertical.mov");

	auto result = RenameRecordingTake(TakeIn(dir), "Interview");

	assert_true(result == RenameResult::Renamed);
	auto takes = ListRecordingTakes(dir.string());
	assert_int_equal(takes.size(), 1);
	assert_string_equal(takes[0].name.c_str(), "Interview");
	assert_false(takes[0].normalPath.empty());
	assert_false(takes[0].verticalPath.empty());
	assert_false(std::filesystem::exists(dir / "2026-12-11 17-29-20.mov"));
	std::filesystem::remove_all(dir);
}

static void rename_moves_a_single_file(void **)
{
	auto dir = MakeTakeDir();
	Touch(dir / "solo.mkv");

	assert_true(RenameRecordingTake(TakeIn(dir), "solo-cut") == RenameResult::Renamed);
	assert_true(std::filesystem::exists(dir / "solo-cut.mkv"));
	assert_false(std::filesystem::exists(dir / "solo.mkv"));
	std::filesystem::remove_all(dir);
}

static void rename_same_name_keeps_the_files(void **)
{
	auto dir = MakeTakeDir();
	Touch(dir / "keep.mov");

	assert_true(RenameRecordingTake(TakeIn(dir), " keep ") == RenameResult::Unchanged);
	assert_true(std::filesystem::exists(dir / "keep.mov"));
	std::filesystem::remove_all(dir);
}

static void rename_rejects_empty_and_unsafe_names(void **)
{
	auto dir = MakeTakeDir();
	Touch(dir / "keep.mov");
	auto take = TakeIn(dir);

	assert_true(RenameRecordingTake(take, "  ") == RenameResult::EmptyName);
	assert_true(RenameRecordingTake(take, "../keep") == RenameResult::InvalidName);
	assert_true(RenameRecordingTake(take, "keep-vertical") == RenameResult::InvalidName);
	assert_true(std::filesystem::exists(dir / "keep.mov"));
	std::filesystem::remove_all(dir);
}

static void rename_refuses_to_overwrite(void **)
{
	auto dir = MakeTakeDir();
	Touch(dir / "old.mov");
	Touch(dir / "new.mov");

	auto takes = ListRecordingTakes(dir.string());
	const RecordingTake *oldTake = takes[0].name == "old" ? &takes[0] : &takes[1];
	assert_true(RenameRecordingTake(*oldTake, "new") == RenameResult::Conflict);
	assert_true(std::filesystem::exists(dir / "old.mov"));
	assert_true(std::filesystem::exists(dir / "new.mov"));
	std::filesystem::remove_all(dir);
}

static void pairs_lookup_returns_vertical_scene(void **)
{
	ScenePairs pairs;
	pairs.Set("main-a", "vert-1");

	auto found = pairs.Lookup("main-a");

	assert_true(found.has_value());
	assert_string_equal(found->c_str(), "vert-1");
	assert_false(pairs.Lookup("main-b").has_value());
}

static void pairs_set_replaces_existing(void **)
{
	ScenePairs pairs;
	pairs.Set("main-a", "vert-1");
	pairs.Set("main-a", "vert-2");

	assert_string_equal(pairs.Lookup("main-a")->c_str(), "vert-2");
	assert_int_equal(pairs.Size(), 1);
}

static void pairs_allow_many_main_scenes_per_vertical(void **)
{
	ScenePairs pairs;
	pairs.Set("main-a", "vert-1");
	pairs.Set("main-b", "vert-1");

	assert_string_equal(pairs.Lookup("main-b")->c_str(), "vert-1");
	assert_int_equal(pairs.Size(), 2);
}

static void pairs_unset_removes_pair(void **)
{
	ScenePairs pairs;
	pairs.Set("main-a", "vert-1");
	pairs.Unset("main-a");

	assert_false(pairs.Lookup("main-a").has_value());
}

static void pairs_empty_uuid_unsets(void **)
{
	ScenePairs pairs;
	pairs.Set("main-a", "vert-1");
	pairs.Set("main-a", "");

	assert_false(pairs.Lookup("main-a").has_value());
}

static void pairs_remove_scene_drops_both_sides(void **)
{
	ScenePairs pairs;
	pairs.Set("main-a", "vert-1");
	pairs.Set("main-b", "vert-2");
	pairs.Set("main-c", "vert-1");

	pairs.RemoveScene("vert-1");
	pairs.RemoveScene("main-b");

	assert_int_equal(pairs.Size(), 0);
}

static void pairs_prune_drops_missing_scenes(void **)
{
	ScenePairs pairs;
	pairs.Set("main-a", "vert-1");
	pairs.Set("main-gone", "vert-1");
	pairs.Set("main-b", "vert-gone");

	pairs.Prune([](const std::string &uuid) { return uuid.find("gone") == std::string::npos; });

	assert_int_equal(pairs.Size(), 1);
	assert_true(pairs.Lookup("main-a").has_value());
}

static void pairs_round_trip(void **)
{
	ScenePairs in;
	in.Set("main-a", "vert-1");
	in.Set("main-b", "vert-2");

	obs_data_array_t *array = in.ToData();
	ScenePairs out = ScenePairs::FromData(array);
	obs_data_array_release(array);

	assert_int_equal(out.Size(), 2);
	assert_string_equal(out.Lookup("main-a")->c_str(), "vert-1");
	assert_string_equal(out.Lookup("main-b")->c_str(), "vert-2");
}

static void pairs_from_null_is_empty(void **)
{
	assert_int_equal(ScenePairs::FromData(nullptr).Size(), 0);
}

static void pairs_from_data_skips_incomplete_entries(void **)
{
	obs_data_array_t *array = obs_data_array_create();
	obs_data_t *complete = obs_data_create();
	obs_data_set_string(complete, "main", "main-a");
	obs_data_set_string(complete, "vertical", "vert-1");
	obs_data_t *incomplete = obs_data_create();
	obs_data_set_string(incomplete, "main", "main-b");
	obs_data_array_push_back(array, complete);
	obs_data_array_push_back(array, incomplete);
	obs_data_release(complete);
	obs_data_release(incomplete);

	ScenePairs pairs = ScenePairs::FromData(array);
	obs_data_array_release(array);

	assert_int_equal(pairs.Size(), 1);
}

static void stream_settings_defaults(void **)
{
	VerticalStreamSettings settings;

	assert_false(settings.enabled);
	assert_true(settings.server.empty());
	assert_true(settings.key.empty());
	assert_int_equal(settings.videoBitrate, 6000);
}

static void stream_settings_from_null_are_defaults(void **)
{
	VerticalStreamSettings settings = VerticalStreamSettings::FromData(nullptr);

	assert_false(settings.enabled);
	assert_int_equal(settings.videoBitrate, 6000);
}

static void stream_settings_round_trip(void **)
{
	VerticalStreamSettings in;
	in.enabled = true;
	in.server = "rtmps://live.example.com/app";
	in.key = "secret";
	in.videoBitrate = 4500;

	obs_data_t *data = in.ToData();
	VerticalStreamSettings out = VerticalStreamSettings::FromData(data);
	obs_data_release(data);

	assert_true(out.enabled);
	assert_string_equal(out.server.c_str(), "rtmps://live.example.com/app");
	assert_string_equal(out.key.c_str(), "secret");
	assert_int_equal(out.videoBitrate, 4500);
}

static void stream_settings_trim_pasted_whitespace(void **)
{
	obs_data_t *data = obs_data_create();
	obs_data_set_string(data, "server", "  rtmp://a.example/live\n");
	obs_data_set_string(data, "key", "\tabc-123 \r\n");

	VerticalStreamSettings settings = VerticalStreamSettings::FromData(data);
	obs_data_release(data);

	assert_string_equal(settings.server.c_str(), "rtmp://a.example/live");
	assert_string_equal(settings.key.c_str(), "abc-123");
}

static void stream_settings_reject_out_of_range_bitrate(void **)
{
	obs_data_t *data = obs_data_create();
	obs_data_set_int(data, "video_bitrate", 100);

	VerticalStreamSettings settings = VerticalStreamSettings::FromData(data);
	obs_data_release(data);

	assert_int_equal(settings.videoBitrate, 6000);
}

static void stream_validate_accepts_rtmp_with_key(void **)
{
	VerticalStreamSettings settings;
	settings.server = "rtmps://live.example.com/app";
	settings.key = "secret";

	assert_int_equal(settings.Validate(), StreamSettingsError::None);
}

static void stream_validate_requires_server(void **)
{
	VerticalStreamSettings settings;
	settings.key = "secret";

	assert_int_equal(settings.Validate(), StreamSettingsError::MissingServer);
}

static void stream_validate_rejects_unknown_scheme(void **)
{
	VerticalStreamSettings settings;
	settings.server = "https://example.com";
	settings.key = "secret";

	assert_int_equal(settings.Validate(), StreamSettingsError::UnsupportedProtocol);
}

static void stream_validate_requires_key_for_rtmp(void **)
{
	VerticalStreamSettings settings;
	settings.server = "rtmp://live.example.com/app";

	assert_int_equal(settings.Validate(), StreamSettingsError::MissingKey);
}

static void stream_validate_allows_srt_without_key(void **)
{
	VerticalStreamSettings settings;
	settings.server = "srt://live.example.com:9000?streamid=abc";

	assert_int_equal(settings.Validate(), StreamSettingsError::None);
}

static void session_main_start_starts_when_enabled(void **)
{
	StreamSession session;

	assert_true(session.OnMainStarted(true));
	assert_true(session.Active());
	assert_true(session.OnMainStopped());
	assert_false(session.Active());
}

static void session_main_start_ignored_when_disabled(void **)
{
	StreamSession session;

	assert_false(session.OnMainStarted(false));
	assert_false(session.OnMainStopped());
}

static void session_manual_start_survives_main_stop(void **)
{
	StreamSession session;

	assert_true(session.OnManualToggle());
	assert_false(session.OnMainStarted(true));
	assert_false(session.OnMainStopped());
	assert_true(session.Active());
}

static void session_manual_toggle_stops_auto_stream(void **)
{
	StreamSession session;
	session.OnMainStarted(true);

	assert_false(session.OnManualToggle());
	assert_false(session.Active());
	assert_false(session.OnMainStopped());
}

static void session_ended_stream_can_restart(void **)
{
	StreamSession session;
	session.OnManualToggle();

	session.OnEnded();

	assert_false(session.Active());
	assert_true(session.OnManualToggle());
}

static void recording_main_start_does_not_start_vertical(void **)
{
	RecordingSession session;

	assert_int_equal(int(session.OnMainStarted()), int(RecordingSession::Command::None));
	assert_false(session.Active());
}

static void recording_main_stop_leaves_manual_running(void **)
{
	RecordingSession session;

	assert_int_equal(int(session.OnButton()), int(RecordingSession::Command::Start));
	assert_int_equal(int(session.OnMainStarted()), int(RecordingSession::Command::None));
	assert_int_equal(int(session.OnMainStopped()), int(RecordingSession::Command::None));
	assert_true(session.Active());
}

static void recording_button_stops_and_ignores_while_stopping(void **)
{
	RecordingSession session;

	assert_int_equal(int(session.OnButton()), int(RecordingSession::Command::Start));
	assert_int_equal(int(session.OnButton()), int(RecordingSession::Command::Stop));
	assert_true(session.Active());
	assert_int_equal(int(session.OnButton()), int(RecordingSession::Command::None));
}

static void recording_main_stop_when_idle_does_nothing(void **)
{
	RecordingSession session;

	assert_int_equal(int(session.OnMainStopped()), int(RecordingSession::Command::None));
	assert_false(session.Active());
}

static void recording_ended_can_restart(void **)
{
	RecordingSession session;
	session.OnButton();
	session.OnEnded();

	assert_false(session.Active());
	assert_int_equal(int(session.OnButton()), int(RecordingSession::Command::Start));
}

int main()
{
	const struct CMUnitTest tests[] = {
		cmocka_unit_test(config_defaults_when_missing),
		cmocka_unit_test(config_defaults_for_null_data),
		cmocka_unit_test(config_round_trip),
		cmocka_unit_test(config_writes_version),
		cmocka_unit_test(config_rejects_zero_size),
		cmocka_unit_test(config_rejects_oversized),
		cmocka_unit_test(resolve_uses_configured_canvas),
		cmocka_unit_test(resolve_adopts_aitum_canvas_without_config),
		cmocka_unit_test(resolve_adopts_aitum_when_configured_canvas_is_gone),
		cmocka_unit_test(resolve_creates_when_nothing_matches),
		cmocka_unit_test(video_info_follows_main_but_uses_vertical_size),
		cmocka_unit_test(unique_name_returns_base_when_free),
		cmocka_unit_test(unique_name_appends_counter),
		cmocka_unit_test(unique_name_fills_first_gap),
		cmocka_unit_test(vertical_path_inserts_suffix_before_extension),
		cmocka_unit_test(vertical_path_ignores_dots_in_directories),
		cmocka_unit_test(vertical_path_keeps_hidden_file_name),
		cmocka_unit_test(vertical_path_empty_stays_empty),
		cmocka_unit_test(list_pairs_file_from_vertical_recording_path),
		cmocka_unit_test(list_keeps_vertical_without_normal),
		cmocka_unit_test(list_keeps_normal_without_vertical),
		cmocka_unit_test(list_ignores_other_files_and_sorts_newest_name_first),
		cmocka_unit_test(list_does_not_pair_different_extensions),
		cmocka_unit_test(list_missing_directory_is_empty),
		cmocka_unit_test(rename_moves_both_files),
		cmocka_unit_test(rename_moves_a_single_file),
		cmocka_unit_test(rename_same_name_keeps_the_files),
		cmocka_unit_test(rename_rejects_empty_and_unsafe_names),
		cmocka_unit_test(rename_refuses_to_overwrite),
		cmocka_unit_test(pairs_lookup_returns_vertical_scene),
		cmocka_unit_test(pairs_set_replaces_existing),
		cmocka_unit_test(pairs_allow_many_main_scenes_per_vertical),
		cmocka_unit_test(pairs_unset_removes_pair),
		cmocka_unit_test(pairs_empty_uuid_unsets),
		cmocka_unit_test(pairs_remove_scene_drops_both_sides),
		cmocka_unit_test(pairs_prune_drops_missing_scenes),
		cmocka_unit_test(pairs_round_trip),
		cmocka_unit_test(pairs_from_null_is_empty),
		cmocka_unit_test(pairs_from_data_skips_incomplete_entries),
		cmocka_unit_test(stream_settings_defaults),
		cmocka_unit_test(stream_settings_from_null_are_defaults),
		cmocka_unit_test(stream_settings_round_trip),
		cmocka_unit_test(stream_settings_trim_pasted_whitespace),
		cmocka_unit_test(stream_settings_reject_out_of_range_bitrate),
		cmocka_unit_test(stream_validate_accepts_rtmp_with_key),
		cmocka_unit_test(stream_validate_requires_server),
		cmocka_unit_test(stream_validate_rejects_unknown_scheme),
		cmocka_unit_test(stream_validate_requires_key_for_rtmp),
		cmocka_unit_test(stream_validate_allows_srt_without_key),
		cmocka_unit_test(session_main_start_starts_when_enabled),
		cmocka_unit_test(session_main_start_ignored_when_disabled),
		cmocka_unit_test(session_manual_start_survives_main_stop),
		cmocka_unit_test(session_manual_toggle_stops_auto_stream),
		cmocka_unit_test(session_ended_stream_can_restart),
		cmocka_unit_test(recording_main_start_does_not_start_vertical),
		cmocka_unit_test(recording_main_stop_leaves_manual_running),
		cmocka_unit_test(recording_button_stops_and_ignores_while_stopping),
		cmocka_unit_test(recording_main_stop_when_idle_does_nothing),
		cmocka_unit_test(recording_ended_can_restart),
	};

	return cmocka_run_group_tests(tests, NULL, NULL);
}
