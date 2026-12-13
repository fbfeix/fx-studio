#include "PromptCopy.hpp"

#include <cstring>

namespace OBS::Prompts {

namespace {

std::string Trim(const std::string &value)
{
	size_t begin = 0;
	size_t end = value.size();
	while (begin < end && (value[begin] == ' ' || value[begin] == '\t')) {
		begin++;
	}
	while (end > begin && (value[end - 1] == ' ' || value[end - 1] == '\t')) {
		end--;
	}
	return value.substr(begin, end - begin);
}

std::string Escape(const std::string &value)
{
	std::string out;
	out.reserve(value.size());
	for (const char c : value) {
		if (c == '\\') {
			out += "\\\\";
		} else if (c == '\n') {
			out += "\\n";
		} else if (c == '\r') {
			out += "\\r";
		} else if (c == '\t') {
			out += "\\t";
		} else {
			out += c;
		}
	}
	return out;
}

std::string Unescape(const std::string &value)
{
	std::string out;
	out.reserve(value.size());
	for (size_t i = 0; i < value.size(); i++) {
		if (value[i] != '\\' || i + 1 == value.size()) {
			out += value[i];
			continue;
		}
		const char next = value[++i];
		if (next == 'n') {
			out += '\n';
		} else if (next == 'r') {
			out += '\r';
		} else if (next == 't') {
			out += '\t';
		} else {
			out += next;
		}
	}
	return out;
}

} // namespace

std::string Render(const std::string &body, const Fields &fields)
{
	struct Token {
		const char *key;
		const std::string *value;
	};
	const Token tokens[] = {
		{"{filename}", &fields.filename}, {"{vertical}", &fields.vertical}, {"{audio}", &fields.audio},
		{"{path}", &fields.path},         {"{name}", &fields.name},         {"{dir}", &fields.directory},
	};

	std::string out;
	out.reserve(body.size());
	for (size_t i = 0; i < body.size();) {
		bool matched = false;
		if (body[i] == '{') {
			for (const Token &token : tokens) {
				const size_t length = std::strlen(token.key);
				if (body.compare(i, length, token.key) == 0) {
					out += *token.value;
					i += length;
					matched = true;
					break;
				}
			}
		}
		if (!matched) {
			out += body[i];
			i++;
		}
	}
	return out;
}

std::string Serialize(const std::vector<Preset> &presets)
{
	std::string out;
	for (const Preset &preset : presets) {
		const std::string name = Trim(preset.name);
		if (name.empty()) {
			continue;
		}
		if (!out.empty()) {
			out += '\n';
		}
		out += Escape(name);
		out += '\t';
		out += Escape(preset.body);
	}
	return out;
}

std::vector<Preset> Parse(const std::string &document)
{
	std::vector<Preset> presets;
	size_t start = 0;
	while (start <= document.size()) {
		size_t end = document.find('\n', start);
		if (end == std::string::npos) {
			end = document.size();
		}
		const std::string line = document.substr(start, end - start);
		const size_t tab = line.find('\t');
		if (tab != std::string::npos) {
			Preset preset;
			preset.name = Unescape(line.substr(0, tab));
			preset.body = Unescape(line.substr(tab + 1));
			if (!Trim(preset.name).empty()) {
				presets.push_back(std::move(preset));
			}
		}
		if (end == document.size()) {
			break;
		}
		start = end + 1;
	}
	return presets;
}

} // namespace OBS::Prompts
