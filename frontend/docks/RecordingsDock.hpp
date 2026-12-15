#pragma once

#include <QPointer>
#include <QWidget>

#include <functional>
#include <string>

#include <utility/cloud/CloudStore.hpp>

class QDialog;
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
	void SetOpenCloudSettings(std::function<void()> open) { openCloudSettings = std::move(open); }
	void SetOpenPromptSettings(std::function<void()> open) { openPromptSettings = std::move(open); }
	void SetCloudIndexPath(std::function<std::string()> path) { cloudIndexPath = std::move(path); }
	void SetCloudDownload(std::function<void(const std::string &key, const std::string &destination)> download)
	{
		cloudDownload = std::move(download);
	}
	void SetCloudPending(std::function<bool(const std::string &path)> pending)
	{
		cloudPending = std::move(pending);
	}

	static QString PreviewCacheFile(const QString &video);
	std::string CloudIndexPath() const { return cloudIndexPath ? cloudIndexPath() : std::string(); }

public slots:
	void Refresh();
	void OpenDetails();

protected:
	void showEvent(QShowEvent *event) override;

private:
	void AddTakeRow(QListWidget *target, const QString &directory, const OBS::Cloud::TakeView &view, bool detailed);
	std::function<QString()> directorySource;
	std::function<void()> openCloudSettings;
	std::function<void()> openPromptSettings;
	std::function<std::string()> cloudIndexPath;
	std::function<void(const std::string &, const std::string &)> cloudDownload;
	std::function<bool(const std::string &)> cloudPending;
	QLabel *summary = nullptr;
	QListWidget *list = nullptr;
	PreviewQueue *previews = nullptr;
	QPointer<QDialog> detailsDialog;
	QListWidget *detailsList = nullptr;
};
