#include "RecordingsDock.hpp"

#include <OBSApp.hpp>
#include <utility/vertical/VerticalModel.hpp>

#include <QCryptographicHash>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QList>
#include <QListWidget>
#include <QMessageBox>
#include <QPixmap>
#include <QPointer>
#include <QProcess>
#include <QPushButton>
#include <QShowEvent>
#include <QStandardPaths>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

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

QToolButton *MakeOpenButton(const QString &label, const QString &path, uint64_t bytes, QWidget *parent)
{
	auto *button = new QToolButton(parent);
	button->setAutoRaise(true);
	if (path.isEmpty()) {
		button->setText(label + QStringLiteral(" —"));
		button->setEnabled(false);
		return button;
	}
	button->setText(label + QStringLiteral(" · ") + FormatBytes(bytes));
	button->setToolTip(path);
	QObject::connect(button, &QToolButton::clicked, button,
			 [path]() { QDesktopServices::openUrl(QUrl::fromLocalFile(path)); });
	return button;
}

QString PreviewCacheFile(const QString &video)
{
	const QFileInfo info(video);
	const QString key = video + QStringLiteral("|") + QString::number(info.size()) + QStringLiteral("|") +
			    QString::number(info.lastModified().toSecsSinceEpoch());
	const QByteArray hash = QCryptographicHash::hash(key.toUtf8(), QCryptographicHash::Sha1).toHex();
	const QString directory =
		QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/recording-thumbs");
	QDir().mkpath(directory);
	return directory + QStringLiteral("/") + QString::fromLatin1(hash) + QStringLiteral(".jpg");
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
		const QString cache = PreviewCacheFile(video);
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
			     QStringLiteral("scale=96:54:force_original_aspect_ratio=decrease"), QStringLiteral("-y"),
			     job.cache});
	}

	QList<Job> queue;
	QProcess *process = nullptr;
	int generation = 0;
};

RecordingsDock::RecordingsDock(QWidget *parent) : QWidget(parent)
{
	summary = new QLabel(this);
	summary->setWordWrap(true);

	auto *refresh = new QPushButton(QTStr("Basic.Recordings.Refresh"), this);
	auto *openDir = new QPushButton(QTStr("Basic.Recordings.OpenDirectory"), this);
	connect(refresh, &QPushButton::clicked, this, &RecordingsDock::Refresh);
	connect(openDir, &QPushButton::clicked, this, [this]() {
		if (directorySource) {
			QDesktopServices::openUrl(QUrl::fromLocalFile(directorySource()));
		}
	});

	auto *buttons = new QHBoxLayout();
	buttons->addWidget(refresh);
	buttons->addWidget(openDir);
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
		return;
	}

	const auto takes = OBS::Vertical::ListRecordingTakes(directory.toUtf8().constData());
	summary->setText(QTStr("Basic.Recordings.Directory").arg(directory).arg(static_cast<int>(takes.size())));

	for (const auto &take : takes) {
		auto *item = new QListWidgetItem(list);
		item->setSizeHint(QSize(0, 72));
		auto *row = new QWidget(list);
		auto *rowLayout = new QHBoxLayout(row);
		rowLayout->setContentsMargins(4, 2, 4, 2);

		auto *preview = new QLabel(row);
		preview->setFixedSize(96, 54);
		preview->setAlignment(Qt::AlignCenter);
		const QString picturePath = take.normalPath.empty() ? QString::fromStdString(take.verticalPath)
								     : QString::fromStdString(take.normalPath);
		previews->Add(preview, picturePath);

		auto *name = new QLabel(QString::fromStdString(take.name), row);
		name->setMinimumWidth(120);
		auto *rename = new QPushButton(QTStr("Basic.Recordings.Rename"), row);
		connect(rename, &QPushButton::clicked, this, [this, take]() { RequestRename(this, take); });

		auto *actions = new QHBoxLayout();
		actions->setContentsMargins(0, 0, 0, 0);
		actions->addWidget(rename);
		actions->addWidget(MakeOpenButton(QTStr("Basic.Recordings.Normal"),
						  QString::fromStdString(take.normalPath), take.normalBytes, row));
		actions->addWidget(MakeOpenButton(QTStr("Basic.Recordings.Vertical"),
						  QString::fromStdString(take.verticalPath), take.verticalBytes, row));
		actions->addStretch();

		auto *textColumn = new QVBoxLayout();
		textColumn->setContentsMargins(0, 0, 0, 0);
		textColumn->addWidget(name);
		textColumn->addLayout(actions);

		rowLayout->addWidget(preview);
		rowLayout->addLayout(textColumn);
		list->setItemWidget(item, row);
	}
}
