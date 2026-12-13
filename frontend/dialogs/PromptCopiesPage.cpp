#include "PromptCopiesPage.hpp"

#include <OBSApp.hpp>

#include <algorithm>

#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QHBoxLayout>
#include <QVBoxLayout>

#include <util/config-file.h>

PromptCopiesPage::PromptCopiesPage(QWidget *parent) : QWidget(parent)
{
	auto *intro = new QLabel(QTStr("Basic.PromptCopies.Intro"), this);
	intro->setWordWrap(true);

	list = new QListWidget(this);
	list->setObjectName(QStringLiteral("promptCopiesList"));
	list->setMinimumWidth(180);

	name = new QLineEdit(this);
	name->setObjectName(QStringLiteral("promptCopyName"));
	body = new QPlainTextEdit(this);
	body->setObjectName(QStringLiteral("promptCopyBody"));
	body->setMinimumHeight(160);

	auto *add = new QPushButton(QTStr("Basic.PromptCopies.Add"), this);
	add->setObjectName(QStringLiteral("promptCopyAdd"));
	auto *remove = new QPushButton(QTStr("Basic.PromptCopies.Remove"), this);
	remove->setObjectName(QStringLiteral("promptCopyRemove"));

	auto *nameLabel = new QLabel(QTStr("Basic.PromptCopies.Name"), this);
	auto *bodyLabel = new QLabel(QTStr("Basic.PromptCopies.Body"), this);
	auto *editor = new QVBoxLayout();
	editor->setContentsMargins(0, 0, 0, 0);
	editor->addWidget(nameLabel);
	editor->addWidget(name);
	editor->addWidget(bodyLabel);
	editor->addWidget(body, 1);

	auto *columns = new QHBoxLayout();
	columns->setContentsMargins(0, 0, 0, 0);
	columns->addWidget(list);
	columns->addLayout(editor, 1);

	auto *buttons = new QHBoxLayout();
	buttons->setContentsMargins(0, 0, 0, 0);
	buttons->addWidget(add);
	buttons->addWidget(remove);
	buttons->addStretch();

	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(12, 12, 12, 12);
	layout->addWidget(intro);
	layout->addLayout(columns, 1);
	layout->addLayout(buttons);

	connect(list, &QListWidget::currentRowChanged, this, [this](int row) { ShowPreset(row); });
	connect(name, &QLineEdit::textEdited, this, [this](const QString &text) {
		if (filling || current < 0 || current >= static_cast<int>(presets.size())) {
			return;
		}
		presets[static_cast<size_t>(current)].name = text.toStdString();
		if (QListWidgetItem *item = list->item(current)) {
			item->setText(text);
		}
		Notify();
	});
	connect(body, &QPlainTextEdit::textChanged, this, [this]() {
		if (filling || current < 0 || current >= static_cast<int>(presets.size())) {
			return;
		}
		presets[static_cast<size_t>(current)].body = body->toPlainText().toStdString();
		Notify();
	});
	connect(add, &QPushButton::clicked, this, [this]() {
		OBS::Prompts::Preset preset;
		preset.name = QTStr("Basic.PromptCopies.New").toStdString();
		preset.body = "{path}\n";
		presets.push_back(std::move(preset));
		list->addItem(QTStr("Basic.PromptCopies.New"));
		list->setCurrentRow(list->count() - 1);
		Notify();
	});
	connect(remove, &QPushButton::clicked, this, [this]() {
		if (current < 0 || current >= static_cast<int>(presets.size())) {
			return;
		}
		const int removed = current;
		presets.erase(presets.begin() + removed);
		delete list->takeItem(removed);
		if (presets.empty()) {
			ShowPreset(-1);
		} else {
			list->setCurrentRow(std::min(removed, static_cast<int>(presets.size()) - 1));
		}
		Notify();
	});

	ShowPreset(-1);
}

void PromptCopiesPage::Notify()
{
	if (!filling && onEdited) {
		onEdited();
	}
}

void PromptCopiesPage::ShowPreset(int index)
{
	filling = true;
	current = index;
	const bool present = index >= 0 && index < static_cast<int>(presets.size());
	name->setEnabled(present);
	body->setEnabled(present);
	if (!present) {
		name->clear();
		body->clear();
	} else {
		const OBS::Prompts::Preset &preset = presets[static_cast<size_t>(index)];
		name->setText(QString::fromStdString(preset.name));
		body->setPlainText(QString::fromStdString(preset.body));
	}
	filling = false;
}

void PromptCopiesPage::Load(config_t *config)
{
	const char *document = config ? config_get_string(config, "PromptCopies", "Document") : nullptr;
	presets = OBS::Prompts::Parse(document ? document : "");
	filling = true;
	list->clear();
	for (const OBS::Prompts::Preset &preset : presets) {
		list->addItem(QString::fromStdString(preset.name));
	}
	filling = false;
	if (presets.empty()) {
		ShowPreset(-1);
	} else {
		list->setCurrentRow(0);
	}
}

void PromptCopiesPage::Save(config_t *config)
{
	if (!config) {
		return;
	}
	const std::string document = OBS::Prompts::Serialize(presets);
	config_set_string(config, "PromptCopies", "Document", document.c_str());
}
