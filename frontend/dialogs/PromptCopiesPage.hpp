#pragma once

#include <QWidget>

#include <functional>
#include <vector>

#include <utility/prompts/PromptCopy.hpp>

class QLineEdit;
class QListWidget;
class QPlainTextEdit;
struct config_data;
typedef struct config_data config_t;

/* Named clipboard texts for one recording. The recordings dock copies the
 * chosen text; this page is where the names and the wording are edited. */
class PromptCopiesPage : public QWidget {
public:
	explicit PromptCopiesPage(QWidget *parent = nullptr);

	void Load(config_t *config);
	void Save(config_t *config);
	void SetOnEdited(std::function<void()> callback) { onEdited = std::move(callback); }

private:
	void Notify();
	void ShowPreset(int index);

	std::function<void()> onEdited;
	std::vector<OBS::Prompts::Preset> presets;
	int current = -1;
	bool filling = false;
	QListWidget *list = nullptr;
	QLineEdit *name = nullptr;
	QPlainTextEdit *body = nullptr;
};
