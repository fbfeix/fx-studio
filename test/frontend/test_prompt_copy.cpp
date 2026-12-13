#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

#include <utility/prompts/PromptCopy.hpp>
#include <utility/recordings/RecordingFiles.hpp>

namespace fs = std::filesystem;
using OBS::Prompts::Fields;
using OBS::Prompts::Parse;
using OBS::Prompts::Preset;
using OBS::Prompts::Render;
using OBS::Prompts::Serialize;
using OBS::Recordings::DeleteRecordingFiles;
using OBS::Recordings::DeleteResult;
using OBS::Recordings::TakeFiles;

static int failures = 0;

static void Expect(bool ok, const char *message)
{
	if (!ok) {
		std::cerr << message << '\n';
		failures++;
	}
}

static void ExpectEq(const std::string &actual, const std::string &expected, const char *message)
{
	if (actual != expected) {
		std::cerr << message << "\n  actual: " << actual << "\n  expected: " << expected << '\n';
		failures++;
	}
}

static std::string WriteFile(const fs::path &path, const std::string &text)
{
	fs::create_directories(path.parent_path());
	std::ofstream out(path);
	out << text;
	return path.string();
}

int main()
{
	Fields fields;
	fields.name = "2026-12-12 18-00-00";
	fields.path = "/videos/2026-12-12 18-00-00.mkv";
	fields.filename = "2026-12-12 18-00-00.mkv";
	fields.directory = "/videos";
	fields.vertical = "/videos/2026-12-12 18-00-00-vertical.mkv";
	fields.audio = "/videos/2026-12-12 18-00-00.wav";

	const std::string rendered =
		Render("Cut {name} at {path} ({filename}) in {dir}. Vertical {vertical}. Audio {audio}. Keep {style}.",
		       fields);
	ExpectEq(rendered,
		 "Cut 2026-12-12 18-00-00 at /videos/2026-12-12 18-00-00.mkv "
		 "(2026-12-12 18-00-00.mkv) in /videos. "
		 "Vertical /videos/2026-12-12 18-00-00-vertical.mkv. "
		 "Audio /videos/2026-12-12 18-00-00.wav. Keep {style}.",
		 "known tokens are replaced and unknown tokens stay");

	const std::string filenameFirst = Render("file {filename} name {name}", fields);
	ExpectEq(filenameFirst, "file 2026-12-12 18-00-00.mkv name 2026-12-12 18-00-00",
		 "{filename} is not cut down to {name}");

	std::vector<Preset> presets = {{"Chrome Extension", "Put {path} in the extension folder.\nStyle: short."},
				       {"fx-base.dev", "Page {filename}\tfolder {dir}"}};
	const std::string document = Serialize(presets);
	Expect(document.find('\n') != std::string::npos, "a newline in a prompt stays inside one stored line");
	const auto loaded = Parse(document);
	Expect(loaded.size() == 2, "two prompts round-trip");
	if (loaded.size() == 2) {
		ExpectEq(loaded[0].name, "Chrome Extension", "first prompt name");
		ExpectEq(loaded[0].body, "Put {path} in the extension folder.\nStyle: short.", "first prompt body");
		ExpectEq(loaded[1].name, "fx-base.dev", "second prompt name");
		ExpectEq(loaded[1].body, "Page {filename}\tfolder {dir}", "second prompt body");
	}
	Expect(Parse("").empty(), "an empty document has no prompts");
	Expect(Serialize({{"  ", "{path}"}}).empty(), "a blank name is not stored");

	const fs::path root = fs::temp_directory_path() / "fx-prompt-copy-test";
	fs::remove_all(root);
	const fs::path dir = root / "takes";
	const std::string normal = WriteFile(dir / "take.mkv", "video");
	const std::string vertical = WriteFile(dir / "take-vertical.mkv", "vertical");
	const std::string audio = WriteFile(dir / "take.wav", "audio");
	const std::string other = WriteFile(dir / "other.mkv", "keep");
	const fs::path elsewhere = root / "elsewhere";
	const std::string outside = WriteFile(elsewhere / "take.mkv", "outside");

	Expect(DeleteRecordingFiles(TakeFiles{normal, vertical, outside}) == DeleteResult::Refused,
	       "files in different folders are refused");
	Expect(fs::is_regular_file(normal) && fs::is_regular_file(outside), "a refused delete removes nothing");

	const fs::path nested = dir / "nested";
	fs::create_directories(nested);
	Expect(DeleteRecordingFiles(TakeFiles{nested.string(), {}, {}}) == DeleteResult::Refused,
	       "a directory is not deleted");
	Expect(fs::is_directory(nested), "the directory is still there");

	const std::string climb = (dir / ".." / "fx-prompt-copy-test" / "elsewhere" / "take.mkv").string();
	Expect(DeleteRecordingFiles(TakeFiles{climb, {}, {}}) == DeleteResult::Refused, "a .. path is refused");
	Expect(fs::is_regular_file(outside), "the file behind .. is still there");

	Expect(DeleteRecordingFiles(TakeFiles{}) == DeleteResult::Missing, "nothing to delete is missing");
	Expect(DeleteRecordingFiles(TakeFiles{normal, vertical, audio}) == DeleteResult::Deleted,
	       "the take files are deleted together");
	Expect(!fs::exists(normal) && !fs::exists(vertical) && !fs::exists(audio),
	       "normal, vertical, and audio are gone");
	Expect(fs::is_regular_file(other), "another recording in the folder stays");
	Expect(DeleteRecordingFiles(TakeFiles{normal, {}, {}}) == DeleteResult::Missing,
	       "a second delete finds nothing");

	fs::remove_all(root);
	if (failures != 0) {
		std::cerr << failures << " failed\n";
		return 1;
	}
	std::cout << "prompt copy ok\n";
	return 0;
}
