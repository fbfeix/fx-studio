#pragma once

#include <QWidget>

#include <functional>

class QLabel;
class QListWidget;
class PreviewQueue;
class QShowEvent;

/* Lists finished recordings from the profile output directory. A landscape
 * file and its "-vertical" sibling are one row. */
class RecordingsDock : public QWidget {
	Q_OBJECT

public:
	explicit RecordingsDock(QWidget *parent = nullptr);

	void SetDirectorySource(std::function<QString()> source) { directorySource = std::move(source); }

public slots:
	void Refresh();

protected:
	void showEvent(QShowEvent *event) override;

private:
	std::function<QString()> directorySource;
	QLabel *summary = nullptr;
	QListWidget *list = nullptr;
	PreviewQueue *previews = nullptr;
};
