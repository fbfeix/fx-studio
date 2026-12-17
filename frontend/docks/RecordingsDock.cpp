#include "RecordingsDock.hpp"

#include <OBSApp.hpp>
#include <utility/cloud/CloudStore.hpp>
#include <utility/prompts/PromptCopy.hpp>
#include <utility/recordings/RecordingFiles.hpp>
#include <utility/vertical/VerticalModel.hpp>

#include <QClipboard>
#include <QCryptographicHash>
#include <QDesktopServices>
#include <QDialog>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QList>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPixmap>
#include <QPointer>
#include <QProcess>
#include <QPushButton>
#include <QShowEvent>
#include <QSizePolicy>
#include <QStringList>
#include <QStandardPaths>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

#include <util/config-file.h>

namespace {
QString FormatBytes(uint64_t bytes)
{
	if (bytes < 1024) {
		return QString::number(bytes) + QStringLiteral(" B");
	}
	double value = static_cast<double>(bytes);
	const char *units[] = {"KB", "MB", "GB"};
	int unit = -1;
	do {
		value /= 1024.0;
		unit++;
	} while (value >= 1024.0 && unit < 2);
	return QString::number(value, 'f', value >= 10.0 ? 0 : 1) + QStringLiteral(" ") + units[unit];
}

void OpenRecording(const QString &path)
{
	if (!path.isEmpty()) {
		QDesktopServices::openUrl(QUrl::fromLocalFile(path));
	}
}

QToolButton *IconButton(QWidget *parent, const char *objectName, const char *iconClass, const QString &label)
{
	auto *button = new QToolButton(parent);
	button->setObjectName(QString::fromUtf8(objectName));
	button->setProperty("class", iconClass);
	button->setToolButtonStyle(Qt::ToolButtonIconOnly);
	button->setToolTip(label);
	button->setAccessibleName(label);
	button->setIconSize(QSize(16, 16));
	button->setFixedSize(28, 28);
	button->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
	return button;
}

QString LocalAudio(const QString &directory, const QString &takeName)
{
	if (directory.isEmpty() || takeName.isEmpty()) {
		return {};
	}
	QDir dir(directory);
	const QStringList filters = {QStringLiteral("*.wav"), QStringLiteral("*.aac"), QStringLiteral("*.m4a"),
				     QStringLiteral("*.flac"), QStringLiteral("*.mp3")};
	for (const QString &name : dir.entryList(filters, QDir::Files)) {
		if (QFileInfo(name).completeBaseName().compare(takeName, Qt::CaseInsensitive) == 0) {
			return dir.filePath(name);
		}
	}
	return {};
}

void RequestRename(RecordingsDock *dock, const OBS::Vertical::RecordingTake &take)
{
	bool accepted = false;
	const QString name = QInputDialog::getText(dock, QTStr("Basic.Recordings.RenameTitle"),
						   QTStr("Basic.Recordings.RenamePrompt"), QLineEdit::Normal,
						   QString::fromStdString(take.name), &accepted);
	if (!accepted) {
		return;
	}

	using OBS::Vertical::RenameRecordingTake;
	using OBS::Vertical::RenameResult;
	const RenameResult result = RenameRecordingTake(take, name.toUtf8().constData());
	if (result == RenameResult::Unchanged) {
		return;
	}
	if (result == RenameResult::Renamed) {
		const std::string indexPath = dock->CloudIndexPath();
		if (!indexPath.empty()) {
			OBS::Cloud::UploadIndex index(indexPath);
			if (index.Load()) {
				index.RetargetTake(take.name, name.toUtf8().constData());
				index.Save();
			}
		}
		dock->Refresh();
		return;
	}

	QString message = QTStr("Basic.Recordings.RenameInvalid");
	if (result == RenameResult::Conflict) {
		message = QTStr("Basic.Recordings.RenameConflict");
	} else if (result == RenameResult::Failed || result == RenameResult::Missing) {
		message = QTStr("Basic.Recordings.RenameFailed");
	}
	QMessageBox::warning(dock, QTStr("Basic.Recordings.RenameTitle"), message);
}

void RequestDelete(RecordingsDock *dock, const QString &name, const OBS::Recordings::TakeFiles &files, bool busy)
{
	if (busy) {
		QMessageBox::warning(dock, QTStr("Basic.Recordings.DeleteTitle"), QTStr("Basic.Recordings.DeleteBusy"));
		return;
	}

	QMessageBox box(dock);
	box.setIcon(QMessageBox::Question);
	box.setWindowTitle(QTStr("Basic.Recordings.DeleteTitle"));
	box.setText(QTStr("Basic.Recordings.DeletePrompt").arg(name));
	box.setStandardButtons(QMessageBox::Yes | QMessageBox::Cancel);
	box.setDefaultButton(QMessageBox::Cancel);
	if (box.exec() != QMessageBox::Yes) {
		return;
	}

	if (DeleteRecordingFiles(files) != OBS::Recordings::DeleteResult::Deleted) {
		QMessageBox::warning(dock, QTStr("Basic.Recordings.DeleteTitle"),
				     QTStr("Basic.Recordings.DeleteFailed"));
		return;
	}
	dock->Refresh();
}

OBS::Prompts::Fields FieldsFor(const std::string &name, const std::string &normalPath, const std::string &verticalPath,
			       const std::string &audioPath)
{
	OBS::Prompts::Fields fields;
	fields.name = name;
	fields.path = !normalPath.empty() ? normalPath : verticalPath;
	fields.vertical = verticalPath;
	fields.audio = audioPath;
	const size_t slash = fields.path.find_last_of("/\\");
	if (!fields.path.empty()) {
		fields.filename = slash == std::string::npos ? fields.path : fields.path.substr(slash + 1);
		fields.directory = slash == std::string::npos ? std::string() : fields.path.substr(0, slash);
	}
	return fields;
}

void FillPromptMenu(QMenu *menu, QWidget *parent, const OBS::Prompts::Fields &fields,
		    const std::function<void()> &setup, const std::function<void()> &remove)
{
	const char *document = nullptr;
	if (config_t *config = App()->GetUserConfig()) {
		document = config_get_string(config, "PromptCopies", "Document");
	}
	const std::vector<OBS::Prompts::Preset> presets = OBS::Prompts::Parse(document ? document : "");
	for (const OBS::Prompts::Preset &preset : presets) {
		const QString text = QString::fromStdString(OBS::Prompts::Render(preset.body, fields));
		menu->addAction(QString::fromStdString(preset.name), parent, [text]() {
			if (QClipboard *clipboard = QGuiApplication::clipboard()) {
				clipboard->setText(text);
			}
		});
	}
	if (!presets.empty()) {
		menu->addSeparator();
	}
	menu->addAction(QTStr("Basic.Recordings.CopySetup"), parent, [setup]() {
		if (setup) {
			setup();
		}
	});
	if (remove) {
		menu->addSeparator();
		menu->addAction(QTStr("Basic.Recordings.Delete"), parent, remove);
	}
}
} // namespace

class PreviewQueue : public QObject {
public:
	explicit PreviewQueue(QObject *parent) : QObject(parent) {}

	void Clear()
	{
		generation++;
		queue.clear();
		if (process) {
			process->kill();
			process = nullptr;
		}
	}

	void Add(QPointer<QLabel> label, const QString &video)
	{
		if (video.isEmpty() || label.isNull()) {
			return;
		}
		const QString cache = RecordingsDock::PreviewCacheFile(video);
		if (QFileInfo::exists(cache)) {
			Show(label, cache);
			return;
		}
		queue.append({label, video, cache});
		Start();
	}

private:
	struct Job {
		QPointer<QLabel> label;
		QString video;
		QString cache;
	};

	static void Show(const QPointer<QLabel> &label, const QString &cache)
	{
		if (label.isNull()) {
			return;
		}
		const QPixmap picture(cache);
		if (!picture.isNull()) {
			label->setPixmap(picture.scaled(label->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
		}
	}

	void Finish(QProcess *next, const Job &job, int ticket, bool success)
	{
		if (next->property("settled").toBool()) {
			return;
		}
		next->setProperty("settled", true);
		next->deleteLater();
		if (ticket != generation) {
			return;
		}
		if (process == next) {
			process = nullptr;
		}
		if (success) {
			Show(job.label, job.cache);
		}
		Start();
	}

	void Start()
	{
		if (process) {
			return;
		}
		while (!queue.isEmpty() && queue.first().label.isNull()) {
			queue.removeFirst();
		}
		if (queue.isEmpty()) {
			return;
		}

		const Job job = queue.takeFirst();
		const int ticket = generation;
		auto *next = new QProcess(this);
		next->setProperty("settled", false);
		process = next;
		connect(next, &QProcess::finished, this, [this, next, job, ticket](int code, QProcess::ExitStatus) {
			Finish(next, job, ticket, code == 0);
		});
		connect(next, &QProcess::errorOccurred, this, [this, next, job, ticket](QProcess::ProcessError error) {
			if (error == QProcess::FailedToStart) {
				Finish(next, job, ticket, false);
			}
		});
		next->start(QStringLiteral("ffmpeg"),
			    {QStringLiteral("-hide_banner"), QStringLiteral("-loglevel"), QStringLiteral("error"),
			     QStringLiteral("-ss"), QStringLiteral("0.5"), QStringLiteral("-i"), job.video,
			     QStringLiteral("-frames:v"), QStringLiteral("1"), QStringLiteral("-vf"),
			     QStringLiteral("scale=320:180:force_original_aspect_ratio=decrease"), QStringLiteral("-y"),
			     job.cache});
	}

	QList<Job> queue;
	QProcess *process = nullptr;
	int generation = 0;
};

QString RecordingsDock::PreviewCacheFile(const QString &video)
{
	if (video.isEmpty()) {
		return {};
	}
	const QFileInfo info(video);
	const QString key = video + QStringLiteral("|") + QString::number(info.size()) + QStringLiteral("|") +
			    QString::number(info.lastModified().toSecsSinceEpoch());
	const QByteArray hash = QCryptographicHash::hash(key.toUtf8(), QCryptographicHash::Sha1).toHex();
	const QString directory =
		QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/recording-thumbs");
	QDir().mkpath(directory);
	return directory + QStringLiteral("/") + QString::fromLatin1(hash) + QStringLiteral("-320.jpg");
}

RecordingsDock::RecordingsDock(QWidget *parent) : QWidget(parent)
{
	summary = new QLabel(this);
	summary->setWordWrap(true);

	auto *refresh = new QPushButton(QTStr("Basic.Recordings.Refresh"), this);
	auto *openDir = new QPushButton(QTStr("Basic.Recordings.OpenDirectory"), this);
	auto *cloud = new QPushButton(QTStr("Basic.CloudSync.Open"), this);
	cloud->setObjectName(QStringLiteral("cloudSyncOpen"));
	auto *details = new QToolButton(this);
	details->setObjectName(QStringLiteral("recordingDetailsButton"));
	details->setProperty("class", QStringLiteral("icon-popout"));
	details->setToolButtonStyle(Qt::ToolButtonIconOnly);
	details->setToolTip(QTStr("Basic.Recordings.Details"));
	details->setAccessibleName(QTStr("Basic.Recordings.Details"));
	details->setFixedSize(28, 28);
	details->setIconSize(QSize(16, 16));
	connect(refresh, &QPushButton::clicked, this, &RecordingsDock::Refresh);
	connect(openDir, &QPushButton::clicked, this, [this]() {
		if (directorySource) {
			QDesktopServices::openUrl(QUrl::fromLocalFile(directorySource()));
		}
	});
	connect(cloud, &QPushButton::clicked, this, [this]() {
		if (openCloudSettings) {
			openCloudSettings();
		}
	});
	connect(details, &QToolButton::clicked, this, &RecordingsDock::OpenDetails);

	auto *buttons = new QHBoxLayout();
	buttons->addWidget(refresh);
	buttons->addWidget(openDir);
	buttons->addWidget(cloud);
	buttons->addWidget(details);
	buttons->addStretch();

	list = new QListWidget(this);
	previews = new PreviewQueue(this);

	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(6, 6, 6, 6);
	layout->addWidget(summary);
	layout->addLayout(buttons);
	layout->addWidget(list);
}

void RecordingsDock::showEvent(QShowEvent *event)
{
	QWidget::showEvent(event);
	Refresh();
}

void RecordingsDock::Refresh()
{
	const QString directory = directorySource ? directorySource() : QString();
	previews->Clear();
	list->clear();

	if (directory.isEmpty()) {
		summary->setText(QTStr("Basic.Recordings.NoDirectory"));
		if (detailsList) {
			detailsList->clear();
		}
		return;
	}

	const auto takes = OBS::Vertical::ListRecordingTakes(directory.toUtf8().constData());
	std::vector<OBS::Cloud::DirectoryTake> listed;
	listed.reserve(takes.size());
	for (const auto &take : takes) {
		OBS::Cloud::DirectoryTake item;
		item.name = take.name;
		item.normalPath = take.normalPath;
		item.verticalPath = take.verticalPath;
		item.normalBytes = take.normalBytes;
		item.verticalBytes = take.verticalBytes;
		item.audioPath = LocalAudio(directory, QString::fromStdString(take.name)).toStdString();
		listed.push_back(std::move(item));
	}

	std::vector<OBS::Cloud::IndexEntry> uploaded;
	if (cloudIndexPath) {
		OBS::Cloud::UploadIndex index(cloudIndexPath());
		if (index.Load()) {
			uploaded = index.Entries();
		}
	}
	const auto views = OBS::Cloud::MergeTakes(listed, uploaded);
	summary->setText(QTStr("Basic.Recordings.Directory").arg(directory).arg(static_cast<int>(views.size())));

	for (const auto &view : views) {
		AddTakeRow(list, directory, view, false);
	}
	if (detailsList) {
		detailsList->clear();
		for (const auto &view : views) {
			AddTakeRow(detailsList, directory, view, true);
		}
	}
}

void RecordingsDock::OpenDetails()
{
	if (!detailsDialog) {
		auto *dialog = new QDialog(this);
		dialog->setObjectName(QStringLiteral("recordingDetails"));
		dialog->setAttribute(Qt::WA_DeleteOnClose);
		dialog->setWindowTitle(QTStr("Basic.Recordings.DetailsTitle"));
		dialog->resize(860, 560);
		detailsList = new QListWidget(dialog);
		auto *layout = new QVBoxLayout(dialog);
		auto *hint = new QLabel(QTStr("Basic.Recordings.DetailsHint"), dialog);
		hint->setWordWrap(true);
		layout->addWidget(hint);
		layout->addWidget(detailsList);
		detailsDialog = dialog;
		connect(dialog, &QObject::destroyed, this, [this]() { detailsList = nullptr; });
	}
	detailsDialog->show();
	detailsDialog->raise();
	detailsDialog->activateWindow();
	Refresh();
}

void RecordingsDock::AddTakeRow(QListWidget *target, const QString &directory, const OBS::Cloud::TakeView &view,
				bool detailed)
{
	auto *item = new QListWidgetItem(target);
	item->setSizeHint(QSize(0, detailed ? 300 : 152));
	auto *row = new QWidget(target);
	row->setObjectName(QStringLiteral("recordingCard"));
	auto *rowLayout = new QHBoxLayout(row);
	rowLayout->setContentsMargins(8, 8, 8, 8);

	auto *preview = new QLabel(row);
	preview->setFixedSize(detailed ? 160 : 112, detailed ? 90 : 63);
	preview->setAlignment(Qt::AlignCenter);
	if (!view.normalPath.empty()) {
		previews->Add(preview, QString::fromStdString(view.normalPath));
	} else if (!view.verticalPath.empty()) {
		previews->Add(preview, QString::fromStdString(view.verticalPath));
	} else {
		const std::string thumb = !view.normalThumbnail.empty() ? view.normalThumbnail : view.verticalThumbnail;
		const QPixmap picture(QString::fromStdString(thumb));
		if (!picture.isNull()) {
			preview->setPixmap(
				picture.scaled(preview->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
		}
	}

	const bool pending = cloudPending && ((!view.normalPath.empty() && cloudPending(view.normalPath)) ||
					      (!view.verticalPath.empty() && cloudPending(view.verticalPath)) ||
					      (!view.audioPath.empty() && cloudPending(view.audioPath)));
	const bool localMedia = !view.normalPath.empty() || !view.verticalPath.empty();
	const bool remoteMedia = view.normalInCloud || view.verticalInCloud;
	const QString status = pending                        ? QTStr("Basic.Recordings.StatusUploading")
			       : (!localMedia && remoteMedia) ? QTStr("Basic.Recordings.StatusCloud")
							      : QTStr("Basic.Recordings.StatusLocal");

	QString title = QString::fromStdString(view.name);
	if (!view.normalPath.empty()) {
		title = QFileInfo(QString::fromStdString(view.normalPath)).fileName();
	} else if (!view.verticalPath.empty()) {
		title = QFileInfo(QString::fromStdString(view.verticalPath)).fileName();
	}
	auto *name = new QLabel(title, row);
	name->setWordWrap(true);
	name->setToolTip(title);
	name->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
	QStringList facts;
	facts << status;
	if (!view.normalPath.empty()) {
		facts << QTStr("Basic.Recordings.Normal") + QStringLiteral(" ") + FormatBytes(view.normalBytes);
	}
	if (!view.verticalPath.empty()) {
		facts << QTStr("Basic.Recordings.Vertical") + QStringLiteral(" ") + FormatBytes(view.verticalBytes);
	}
	auto *state = new QLabel(facts.join(QStringLiteral(" · ")), row);
	state->setWordWrap(true);

	OBS::Vertical::RecordingTake localTake;
	localTake.name = view.name;
	localTake.normalPath = view.normalPath;
	localTake.verticalPath = view.verticalPath;
	localTake.normalBytes = view.normalBytes;
	localTake.verticalBytes = view.verticalBytes;

	const QString audioFile = LocalAudio(directory, QString::fromStdString(view.name));
	const OBS::Prompts::Fields fields =
		FieldsFor(view.name, view.normalPath, view.verticalPath, audioFile.toStdString());
	OBS::Recordings::TakeFiles takeFiles;
	takeFiles.normalPath = view.normalPath;
	takeFiles.verticalPath = view.verticalPath;
	takeFiles.audioPath = audioFile.toStdString();
	const QString takeName = QString::fromStdString(view.name);

	auto *copy = IconButton(row, "copyPromptButton", "icon-copy", QTStr("Basic.Recordings.Copy"));
	auto *copyArrow = IconButton(row, "copyPromptArrow", "icon-collapse", QTStr("Basic.Recordings.Copy"));
	auto *copyMenu = new QMenu(copy);
	connect(copyMenu, &QMenu::aboutToShow, this, [this, copyMenu, fields]() {
		copyMenu->clear();
		FillPromptMenu(
			copyMenu, this, fields,
			[this]() {
				if (openPromptSettings) {
					openPromptSettings();
				}
			},
			std::function<void()>{});
	});
	const auto popupCopyMenu = [copyArrow, copyMenu]() {
		copyMenu->popup(copyArrow->mapToGlobal(QPoint(0, copyArrow->height())));
	};
	connect(copy, &QToolButton::clicked, this, popupCopyMenu);
	connect(copyArrow, &QToolButton::clicked, this, popupCopyMenu);

	const QString primaryPath =
		QString::fromStdString(!view.normalPath.empty() ? view.normalPath : view.verticalPath);
	const QString otherPath = QString::fromStdString(
		!view.normalPath.empty() && !view.verticalPath.empty() ? view.verticalPath : std::string());
	auto *open = IconButton(row, "openRecordingButton", "icon-media-play", QTStr("Basic.Recordings.Open"));
	open->setEnabled(!primaryPath.isEmpty());
	if (!primaryPath.isEmpty()) {
		open->setToolTip(QTStr("Basic.Recordings.Open") + QStringLiteral("\n") + primaryPath);
		connect(open, &QToolButton::clicked, this, [primaryPath]() { OpenRecording(primaryPath); });
	}

	auto *remove = IconButton(row, "deleteRecordingButton", "icon-trash", QTStr("Basic.Recordings.Delete"));
	remove->setEnabled(localMedia);
	if (localMedia) {
		connect(remove, &QToolButton::clicked, this,
			[this, takeName, takeFiles, pending]() { RequestDelete(this, takeName, takeFiles, pending); });
	}

	auto *more = IconButton(row, "moreRecordingButton", "icon-dots", QTStr("Basic.Recordings.More"));
	auto *moreMenu = new QMenu(more);
	connect(moreMenu, &QMenu::aboutToShow, this, [this, moreMenu, localTake, localMedia, otherPath]() {
		moreMenu->clear();
		if (localMedia) {
			moreMenu->addAction(QTStr("Basic.Recordings.Rename"), this,
					    [this, localTake]() { RequestRename(this, localTake); });
		}
		if (!otherPath.isEmpty()) {
			moreMenu->addAction(QTStr("Basic.Recordings.Vertical"), this,
					    [otherPath]() { OpenRecording(otherPath); });
		}
	});
	connect(more, &QToolButton::clicked, this,
		[more, moreMenu]() { moreMenu->popup(more->mapToGlobal(QPoint(0, more->height()))); });

	auto showMenu = [this, fields, takeName, takeFiles, localMedia, pending](QWidget *widget, const QPoint &pos) {
		QMenu menu(widget);
		FillPromptMenu(
			&menu, this, fields,
			[this]() {
				if (openPromptSettings) {
					openPromptSettings();
				}
			},
			localMedia ? std::function<void()>([this, takeName, takeFiles, pending]() {
				RequestDelete(this, takeName, takeFiles, pending);
			})
				   : std::function<void()>{});
		menu.exec(widget->mapToGlobal(pos));
	};
	row->setContextMenuPolicy(Qt::CustomContextMenu);
	preview->setContextMenuPolicy(Qt::CustomContextMenu);
	name->setContextMenuPolicy(Qt::CustomContextMenu);
	connect(row, &QWidget::customContextMenuRequested, this,
		[showMenu, row](const QPoint &pos) { showMenu(row, pos); });
	connect(preview, &QWidget::customContextMenuRequested, this,
		[showMenu, preview](const QPoint &pos) { showMenu(preview, pos); });
	connect(name, &QWidget::customContextMenuRequested, this,
		[showMenu, name](const QPoint &pos) { showMenu(name, pos); });

	auto *actions = new QHBoxLayout();
	actions->setContentsMargins(0, 0, 0, 0);
	actions->setSpacing(6);
	actions->addWidget(open);
	if (primaryPath.isEmpty() && (view.normalInCloud || view.verticalInCloud)) {
		const std::string key = !view.normalKey.empty() ? view.normalKey : view.verticalKey;
		auto *download = new QToolButton(row);
		download->setText(QTStr("Basic.Recordings.Download"));
		download->setToolTip(QTStr("Basic.Recordings.Download"));
		download->setEnabled(!(key.empty() || (cloudPending && cloudPending(key))));
		connect(download, &QToolButton::clicked, this, [this, key, directory]() {
			if (!cloudDownload || key.empty()) {
				return;
			}
			std::string filename = key;
			const auto slash = filename.find_last_of('/');
			if (slash != std::string::npos) {
				filename = filename.substr(slash + 1);
			}
			cloudDownload(key, QDir(directory).filePath(QString::fromStdString(filename)).toStdString());
		});
		actions->addWidget(download);
	}
	auto *copyActions = new QHBoxLayout();
	copyActions->setContentsMargins(0, 0, 0, 0);
	copyActions->setSpacing(2);
	copyActions->addWidget(copy);
	copyActions->addWidget(copyArrow);
	actions->addLayout(copyActions);
	actions->addWidget(remove);
	actions->addWidget(more);
	actions->addStretch();

	auto *textColumn = new QVBoxLayout();
	textColumn->setContentsMargins(0, 0, 0, 0);
	textColumn->addWidget(name);
	textColumn->addWidget(state);
	if (detailed) {
		const auto describe = [](const QString &label, const std::string &path, uint64_t bytes, bool sized) {
			if (path.empty()) {
				return label + QStringLiteral(" —");
			}
			QString line = label;
			if (sized) {
				line += QStringLiteral(" · ") + FormatBytes(bytes);
			}
			return line + QStringLiteral("\n") + QString::fromStdString(path);
		};
		const QString paths =
			describe(QTStr("Basic.Recordings.Normal"), view.normalPath, view.normalBytes, true) +
			QStringLiteral("\n") +
			describe(QTStr("Basic.Recordings.Vertical"), view.verticalPath, view.verticalBytes, true) +
			QStringLiteral("\n") +
			describe(QTStr("Basic.Recordings.Audio"), audioFile.toStdString(), 0, false);
		auto *pathLabel = new QLabel(paths, row);
		pathLabel->setWordWrap(true);
		pathLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
		textColumn->addWidget(pathLabel);
	}
	textColumn->addLayout(actions);

	rowLayout->addWidget(preview);
	rowLayout->addLayout(textColumn, 1);
	target->setItemWidget(item, row);
}
