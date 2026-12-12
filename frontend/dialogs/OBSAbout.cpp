#include "OBSAbout.hpp"

#include <OBSApp.hpp>
#include <qt-wrappers.hpp>
#include <util/platform.h>
#include <util/util.hpp>
#include <utility/platform.hpp>

#include "moc_OBSAbout.cpp"

#ifndef OBS_VERSION_TAG
#define OBS_VERSION_TAG ""
#endif

OBSAbout::OBSAbout(QWidget *parent) : QDialog(parent), ui(new Ui::OBSAbout)
{
	setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);

	ui->setupUi(this);

	QString bitness;

	if (sizeof(void *) == 4) {
		bitness = " (32 bit)";
	} else if (sizeof(void *) == 8) {
		bitness = " (64 bit)";
	}

	QString ver = obs_get_version_string();
	if constexpr (OBS_VERSION_TAG[0] != '\0') {
		ver = QString::fromUtf8(OBS_VERSION_TAG);
	}

	ui->version->setText(ver + bitness);

	ui->contribute->hide();
	ui->donate->hide();
	ui->getInvolved->hide();

	ui->about->setText("<a href='#'>" + QTStr("About") + "</a>");
	ui->authors->setText("<a href='#'>" + QTStr("About.Authors") + "</a>");
	ui->license->setText("<a href='#'>" + QTStr("About.License") + "</a>");

	ui->name->setProperty("class", "text-heading");
	ui->version->setProperty("class", "text-large");
	ui->about->setProperty("class", "bg-base");
	ui->authors->setProperty("class", "bg-base");
	ui->license->setProperty("class", "bg-base");
	ui->info->setProperty("class", "");

	connect(ui->about, &ClickableLabel::clicked, this, &OBSAbout::ShowAbout);
	connect(ui->authors, &ClickableLabel::clicked, this, &OBSAbout::ShowAuthors);
	connect(ui->license, &ClickableLabel::clicked, this, &OBSAbout::ShowLicense);

	QIcon mark = QIcon::fromTheme(QStringLiteral("fx-studio"));
	if (mark.isNull()) {
		mark = QIcon(QStringLiteral(":/res/images/fx-studio.svg"));
	}
	ui->icon->setPixmap(mark.pixmap(256, 256));

	ShowAbout();
}

void OBSAbout::ShowAbout()
{
	ui->textBrowser->hide();
}

void OBSAbout::ShowAuthors()
{
	ui->textBrowser->show();

	std::string path;
	QString error = QTStr("About.Error").arg("https://github.com/obsproject/obs-studio/blob/master/AUTHORS");

#ifdef __APPLE__
	if (!GetDataFilePath("AUTHORS", path)) {
#else
	if (!GetDataFilePath("authors/AUTHORS", path)) {
#endif
		ui->textBrowser->setPlainText(error);
		return;
	}

	ui->textBrowser->setPlainText(QString::fromStdString(path));

	BPtr<char> text = os_quick_read_utf8_file(path.c_str());

	if (!text || !*text) {
		ui->textBrowser->setPlainText(error);
		return;
	}

	ui->textBrowser->setPlainText(QT_UTF8(text));
}

void OBSAbout::ShowLicense()
{
	ui->textBrowser->show();

	std::string path;
	QString error = QTStr("About.Error").arg("https://github.com/obsproject/obs-studio/blob/master/COPYING");

	if (!GetDataFilePath("license/gplv2.txt", path)) {
		ui->textBrowser->setPlainText(error);
		return;
	}

	BPtr<char> text = os_quick_read_utf8_file(path.c_str());

	if (!text || !*text) {
		ui->textBrowser->setPlainText(error);
		return;
	}

	ui->textBrowser->setPlainText(QT_UTF8(text));
}
