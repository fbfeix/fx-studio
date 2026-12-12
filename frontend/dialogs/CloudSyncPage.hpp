#pragma once

#include <QWidget>

#include <functional>

class QCheckBox;
class QComboBox;
class QLineEdit;
struct config_data;
typedef struct config_data config_t;

/* Cloud fields shared with the rest of the settings window. The recordings
 * dock opens that page instead of keeping a second copy of the form. */
class CloudSyncPage : public QWidget {
public:
	explicit CloudSyncPage(QWidget *parent = nullptr);

	void Load(config_t *config);
	void Save(config_t *config);
	void SetOnEdited(std::function<void()> callback) { onEdited = std::move(callback); }

private:
	void Notify();

	std::function<void()> onEdited;
	QCheckBox *enabled = nullptr;
	QLineEdit *endpoint = nullptr;
	QLineEdit *region = nullptr;
	QLineEdit *bucket = nullptr;
	QLineEdit *accessKey = nullptr;
	QLineEdit *secret = nullptr;
	QLineEdit *prefix = nullptr;
	QCheckBox *pathStyle = nullptr;
	QComboBox *retention = nullptr;
};
