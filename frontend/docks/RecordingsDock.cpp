#include "RecordingsDock.hpp"

#include <OBSApp.hpp>
#include <utility/vertical/VerticalModel.hpp>

#include <QDesktopServices>
#include <QShowEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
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
	QObject::connect(button, &QToolButton::clicked, button, [path]() {
		QDesktopServices::openUrl(QUrl::fromLocalFile(path));
	});
	return button;
}
} // namespace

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
	list->clear();

	if (directory.isEmpty()) {
		summary->setText(QTStr("Basic.Recordings.NoDirectory"));
		return;
	}

	const auto takes = OBS::Vertical::ListRecordingTakes(directory.toUtf8().constData());
	summary->setText(QTStr("Basic.Recordings.Directory").arg(directory).arg(static_cast<int>(takes.size())));

	for (const auto &take : takes) {
		auto *item = new QListWidgetItem(list);
		item->setSizeHint(QSize(0, 36));
		auto *row = new QWidget(list);
		auto *rowLayout = new QHBoxLayout(row);
		rowLayout->setContentsMargins(4, 0, 4, 0);

		auto *name = new QLabel(QString::fromStdString(take.name), row);
		name->setMinimumWidth(140);
		rowLayout->addWidget(name);
		rowLayout->addStretch();
		rowLayout->addWidget(MakeOpenButton(QTStr("Basic.Recordings.Normal"),
						     QString::fromStdString(take.normalPath), take.normalBytes, row));
		rowLayout->addWidget(MakeOpenButton(QTStr("Basic.Recordings.Vertical"),
						     QString::fromStdString(take.verticalPath), take.verticalBytes,
						     row));
		list->setItemWidget(item, row);
	}
}
