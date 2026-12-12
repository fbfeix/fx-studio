#pragma once

#include <QDialog>

class QCheckBox;
class QComboBox;
class QLineEdit;
struct config_data;
typedef struct config_data config_t;

class CloudSyncDialog : public QDialog {
public:
	explicit CloudSyncDialog(QWidget *parent = nullptr);

	void Execute(config_t *config);

private:
	void Load(config_t *config);
	void Save(config_t *config);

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
