#include "LinuxUpdateCheck.hpp"

#include "LinuxUpdate.hpp"
#include "widgets/OBSBasic.hpp"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QProcess>
#include <QProgressDialog>
#include <QPushButton>
#include <QStringList>
#include <QUrl>

#include <ctime>

#ifndef OBS_COMMIT
#define OBS_COMMIT ""
#endif

extern bool restart;

namespace {

constexpr qint64 kManifestLimit = 64 * 1024;
constexpr qint64 kPackageLimit = 512LL * 1024 * 1024;
constexpr int kTransferTimeoutMs = 30000;

enum class Stop { None, User, Overflow };

class LinuxUpdateCheck : public QObject {
	OBSBasic *main;
	bool manual;
	QNetworkAccessManager *network;
	QNetworkReply *reply = nullptr;
	QPointer<QProgressDialog> progress;
	QFile file;
	QCryptographicHash hash{QCryptographicHash::Sha256};
	LinuxPackage offer;
	std::string releaseTag;
	QString partialPath;
	QString finalPath;
	qint64 received = 0;
	Stop stop = Stop::None;
	bool failed = false;
	bool settled = false;
	bool stopped = false;

	void CloseProgress()
	{
		if (!progress) {
			return;
		}
		QProgressDialog *dialog = progress;
		progress = nullptr;
		dialog->disconnect(this);
		dialog->hide();
		dialog->deleteLater();
	}

	void DiscardPartial()
	{
		if (file.isOpen()) {
			file.close();
		}
		if (!partialPath.isEmpty()) {
			QFile::remove(partialPath);
		}
	}

	void ShowBusy(const QString &label, bool cancellable)
	{
		CloseProgress();
		progress = new QProgressDialog(label, cancellable ? QTStr("Cancel") : QString(), 0, 0, main);
		progress->setWindowTitle(QTStr("Update.Available.Title"));
		progress->setWindowModality(Qt::ApplicationModal);
		progress->setMinimumDuration(0);
		progress->setAutoClose(false);
		progress->setAutoReset(false);
		progress->setMinimumWidth(420);
		if (!cancellable) {
			progress->setCancelButton(nullptr);
		} else {
			connect(progress, &QProgressDialog::canceled, this, [this] {
				stopped = true;
				if (reply) {
					reply->abort();
				}
			});
		}
		progress->show();
	}

	QNetworkRequest RequestFor(const QString &url) const
	{
		QNetworkRequest request{QUrl(url)};
		request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
				     QNetworkRequest::NoLessSafeRedirectPolicy);
		request.setTransferTimeout(kTransferTimeoutMs);
		request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("fx-studio"));
		return request;
	}

	void NoteChecked()
	{
		config_set_int(App()->GetAppConfig(), "General", "LastUpdateCheck", (long long)time(nullptr));
		config_save_safe(App()->GetAppConfig(), "tmp", nullptr);
	}

	/* Leave the reply owned by the manager. Deleting it inside its own
	 * finished signal, and then opening a dialog, frees the sender.
	 */
	void ReleaseReply(bool abortTransfer)
	{
		if (!reply) {
			return;
		}
		QNetworkReply *active = reply;
		reply = nullptr;
		active->disconnect(this);
		if (abortTransfer && active->isRunning()) {
			active->abort();
		}
	}

	void QuietFinish()
	{
		if (settled) {
			return;
		}
		settled = true;
		DiscardPartial();
		CloseProgress();
		ReleaseReply(true);
		main->SetCheckForUpdatesEnabled(true);
		deleteLater();
	}

	void Fail(const char *reason, bool install)
	{
		if (settled) {
			return;
		}
		settled = true;
		DiscardPartial();
		CloseProgress();
		ReleaseReply(true);
		blog(LOG_WARNING, "Linux update: %s", reason);
		if (!stopped && !main->isClosing() && (manual || install)) {
			const char *key = install ? "Update.InstallFailed.Text" : "Update.Failed.Text";
			OBSMessageBox::warning(main, QTStr("Update.Failed.Title"), QTStr(key));
		}
		main->SetCheckForUpdatesEnabled(true);
		deleteLater();
	}

	void AskRestart()
	{
		if (settled) {
			return;
		}
		settled = true;
		CloseProgress();
		if (!main->isClosing()) {
			QMessageBox box(QMessageBox::Question, QTStr("Update.Restart.Title"),
					QTStr("Update.Restart.Text"), QMessageBox::NoButton, main);
			QPushButton *yes = box.addButton(QTStr("Yes"), QMessageBox::AcceptRole);
			box.addButton(QTStr("No"), QMessageBox::RejectRole);
			box.setDefaultButton(yes);
			box.exec();
			if (box.clickedButton() == yes) {
				restart = true;
				main->close();
			}
		}
		main->SetCheckForUpdatesEnabled(true);
		deleteLater();
	}

	void Install()
	{
		const QString cacheDir = QDir::homePath() + QStringLiteral("/.cache/fx-studio");
		const auto argv = LinuxUpdateInstallArgv(cacheDir.toStdString(), finalPath.toStdString());
		if (!argv || argv->empty()) {
			Fail("install path rejected", true);
			return;
		}
		QStringList arguments;
		for (size_t i = 1; i < argv->size(); ++i) {
			arguments << QString::fromStdString((*argv)[i]);
		}
		ShowBusy(QTStr("Update.Installing"), false);
		QProcess *process = new QProcess(this);
		process->setProcessChannelMode(QProcess::MergedChannels);
		connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error) {
			if (settled || error != QProcess::FailedToStart) {
				return;
			}
			process->disconnect(this);
			Fail("pkexec failed to start", true);
		});
		connect(process, &QProcess::finished, this, [this, process](int code, QProcess::ExitStatus status) {
			if (settled) {
				return;
			}
			QByteArray output = process->readAll();
			if (output.size() > 2000) {
				output.resize(2000);
			}
			if (status != QProcess::NormalExit || code != 0) {
				blog(LOG_WARNING, "Linux update install exited %d: %s", code, output.constData());
				Fail("apt install failed", true);
				return;
			}
			blog(LOG_INFO, "Linux update installed");
			NoteChecked();
			AskRestart();
		});
		process->start(QString::fromStdString(argv->front()), arguments);
	}

	void DownloadReady()
	{
		if (settled || stopped || failed || !reply || !file.isOpen()) {
			return;
		}
		const QByteArray chunk = reply->readAll();
		if (chunk.isEmpty()) {
			return;
		}
		received += chunk.size();
		if (received > kPackageLimit || file.write(chunk) != chunk.size()) {
			failed = true;
			if (received > kPackageLimit) {
				stop = Stop::Overflow;
			}
			reply->abort();
			return;
		}
		hash.addData(chunk);
	}

	void DownloadFinished()
	{
		if (settled) {
			return;
		}
		if (!stopped) {
			DownloadReady();
		}
		if (settled) {
			return;
		}
		if (file.isOpen()) {
			file.close();
		}
		const auto error = reply ? reply->error() : QNetworkReply::OperationCanceledError;
		QByteArray errorText = reply ? reply->errorString().toUtf8() : QByteArray();
		ReleaseReply(false);
		if (stopped || main->isClosing()) {
			QuietFinish();
			return;
		}
		if (failed || stop == Stop::Overflow || error != QNetworkReply::NoError) {
			blog(LOG_WARNING, "Linux update download: %s", errorText.constData());
			Fail("download failed", true);
			return;
		}
		const QString digest = QString::fromLatin1(hash.result().toHex());
		if (digest.compare(QString::fromStdString(offer.sha256), Qt::CaseInsensitive) != 0) {
			Fail("sha256 mismatch", true);
			return;
		}
		QFile::remove(finalPath);
		if (!QFile::rename(partialPath, finalPath)) {
			Fail("could not store package", true);
			return;
		}
		partialPath.clear();
		Install();
	}

	void StartDownload()
	{
		const QString cacheDir = QDir::homePath() + QStringLiteral("/.cache/fx-studio");
		if (!QDir().mkpath(cacheDir)) {
			Fail("cache directory", true);
			return;
		}
		partialPath = cacheDir + QStringLiteral("/fx-studio-update.deb.partial");
		finalPath = cacheDir + QStringLiteral("/fx-studio-update.deb");
		QFile::remove(partialPath);
		file.setFileName(partialPath);
		if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
			Fail("cache file", true);
			return;
		}
		hash.reset();
		received = 0;
		failed = false;
		stop = Stop::None;
		ShowBusy(QTStr("Update.Downloading"), true);
		reply = network->get(RequestFor(QString::fromStdString(offer.url)));
		connect(reply, &QNetworkReply::readyRead, this, [this] { DownloadReady(); });
		connect(reply, &QNetworkReply::downloadProgress, this, [this](qint64 got, qint64 total) {
			if (!progress || total <= 0) {
				return;
			}
			if (total > kPackageLimit) {
				stop = Stop::Overflow;
				failed = true;
				reply->abort();
				return;
			}
			progress->setMaximum(1000);
			progress->setValue((int)(got * 1000 / total));
		});
		connect(reply, &QNetworkReply::finished, this, [this] { DownloadFinished(); });
	}

	void AskInstall()
	{
		if (main->isClosing()) {
			QuietFinish();
			return;
		}
		blog(LOG_INFO, "Linux update available");
		QMessageBox box(QMessageBox::Question, QTStr("Update.Available.Title"), QTStr("Update.Available.Text"),
				QMessageBox::NoButton, main);
		QPushButton *install = box.addButton(QTStr("Update.Install"), QMessageBox::AcceptRole);
		QPushButton *later = box.addButton(QTStr("Update.Later"), QMessageBox::RejectRole);
		box.setDefaultButton(later);
		box.exec();
		if (box.clickedButton() != install || main->isClosing()) {
			NoteChecked();
			QuietFinish();
			return;
		}
		StartDownload();
	}

	void GetCapped(const QString &url, void (LinuxUpdateCheck::*done)())
	{
		reply = network->get(RequestFor(url));
		connect(reply, &QNetworkReply::downloadProgress, this, [this](qint64 got, qint64) {
			if (got > kManifestLimit && reply) {
				reply->abort();
			}
		});
		connect(reply, &QNetworkReply::finished, this, [this, done] { (this->*done)(); });
	}

	/* releases/latest names the stable tag. The manifest URL is built from
	 * that tag. URLs in the API document are not followed.
	 */
	void LatestFinished()
	{
		if (settled) {
			return;
		}
		QByteArray body = reply ? reply->readAll() : QByteArray();
		const auto error = reply ? reply->error() : QNetworkReply::OperationCanceledError;
		QByteArray errorText = reply ? reply->errorString().toUtf8() : QByteArray();
		ReleaseReply(false);
		if (stopped || main->isClosing()) {
			QuietFinish();
			return;
		}
		if (error != QNetworkReply::NoError || body.size() > kManifestLimit) {
			blog(LOG_WARNING, "Linux update release: %s", errorText.constData());
			Fail("release lookup failed", false);
			return;
		}
		const auto tag = LinuxUpdateTagFromLatestRelease(std::string(body.constData(), (size_t)body.size()));
		if (!tag) {
			Fail("release tag rejected", false);
			return;
		}
		releaseTag = *tag;
		const std::string manifestUrl = LinuxUpdateManifestUrl(releaseTag);
		if (manifestUrl.empty()) {
			Fail("release tag rejected", false);
			return;
		}
		GetCapped(QString::fromStdString(manifestUrl), &LinuxUpdateCheck::ManifestFinished);
	}

	void ManifestFinished()
	{
		if (settled) {
			return;
		}
		QByteArray body = reply ? reply->readAll() : QByteArray();
		const auto error = reply ? reply->error() : QNetworkReply::OperationCanceledError;
		QByteArray errorText = reply ? reply->errorString().toUtf8() : QByteArray();
		ReleaseReply(false);
		CloseProgress();
		if (stopped || main->isClosing()) {
			QuietFinish();
			return;
		}
		if (error != QNetworkReply::NoError || body.size() > kManifestLimit) {
			blog(LOG_WARNING, "Linux update manifest: %s", errorText.constData());
			Fail("manifest fetch failed", false);
			return;
		}
		const auto parsed = ParseLinuxUpdateManifest(std::string(body.constData(), (size_t)body.size()));
		if (!parsed) {
			Fail("manifest rejected", false);
			return;
		}
		QFile releaseFile(QStringLiteral("/etc/os-release"));
		std::string releaseText;
		if (releaseFile.open(QIODevice::ReadOnly)) {
			releaseText = releaseFile.readAll().toStdString();
		}
		const std::string ubuntu = UbuntuVersionFromOsRelease(releaseText);
		const LinuxUpdateStatus status = DecideLinuxUpdate(*parsed, OBS_COMMIT, ubuntu, releaseTag, &offer);
		if (status == LinuxUpdateStatus::Invalid) {
			Fail("update offer rejected", false);
			return;
		}
		if (status == LinuxUpdateStatus::UpToDate) {
			NoteChecked();
			if (manual && !main->isClosing()) {
				OBSMessageBox::information(main, QTStr("Update.Current.Title"),
							   QTStr("Update.Current.Text"));
			}
			QuietFinish();
			return;
		}
		AskInstall();
	}

public:
	LinuxUpdateCheck(OBSBasic *main_, bool manual_) : QObject(main_), main(main_), manual(manual_)
	{
		network = new QNetworkAccessManager(this);
	}

	~LinuxUpdateCheck() override
	{
		stopped = true;
		settled = true;
		ReleaseReply(true);
		if (progress) {
			progress->disconnect(this);
		}
	}

	void Start()
	{
		if (manual) {
			ShowBusy(QTStr("Update.Checking"), true);
		}
		GetCapped(QString::fromUtf8(kLinuxUpdateLatestUrl), &LinuxUpdateCheck::LatestFinished);
	}
};

QPointer<LinuxUpdateCheck> current;

} // namespace

void RunLinuxUpdateCheck(OBSBasic *main, bool manual)
{
	if (!main || main->isClosing() || App()->IsUpdaterDisabled() || current) {
		return;
	}
	main->SetCheckForUpdatesEnabled(false);
	auto *check = new LinuxUpdateCheck(main, manual);
	current = check;
	check->Start();
}
