#pragma once

#include <string>
#include <vector>

namespace OBS::Prompts {

struct Preset {
	std::string name;
	std::string body;
};

/* Values substituted into a prompt. Unknown {tokens} are left as written. */
struct Fields {
	std::string name;
	std::string path;
	std::string filename;
	std::string directory;
	std::string vertical;
	std::string audio;
};

std::string Render(const std::string &body, const Fields &fields);

/* One prompt per line. Newlines and tabs inside a prompt are escaped, so the
 * document can live in a single config value. A blank name is dropped. */
std::string Serialize(const std::vector<Preset> &presets);
std::vector<Preset> Parse(const std::string &document);

} // namespace OBS::Prompts
