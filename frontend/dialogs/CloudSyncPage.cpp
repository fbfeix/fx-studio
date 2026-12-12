#include "CloudSyncPage.hpp"

#include <OBSApp.hpp>

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QLineEdit>
#include <QScrollArea>
#include <QVBoxLayout>

#include <util/config-file.h>

namespace {
QString Trimmed(const QLineEdit *field)
{
	return field->text().trimmed();
}

class SignalBlock {
	QWidget *widget;

public:
	explicit SignalBlock(QWidget *widget_) : widget(widget_) { widget->blockSignals(true); }
	~SignalBlock() { widget->blockSignals(false); }
};
} // namespace

CloudSyncPage::CloudSyncPage(QWidget *parent) : QWidget(parent)
{
	enabled = new QCheckBox(QTStr("Basic.CloudSync.Enabled"), this);
	enabled->setObjectName(QStringLiteral("cloudSyncEnabled"));

	endpoint = new QLineEdit(this);
	endpoint->setObjectName(QStringLiteral("cloudEndpoint"));
	endpoint->setPlaceholderText(QStringLiteral("https://fsn1.your-objectstorage.com"));

	region = new QLineEdit(this);
	region->setObjectName(QStringLiteral("cloudRegion"));
	region->setPlaceholderText(QStringLiteral("fsn1"));

	bucket = new QLineEdit(this);
	bucket->setObjectName(QStringLiteral("cloudBucket"));

	accessKey = new QLineEdit(this);
	accessKey->setObjectName(QStringLiteral("cloudAccessKey"));

	secret = new QLineEdit(this);
	secret->setObjectName(QStringLiteral("cloudSecret"));
	secret->setEchoMode(QLineEdit::Password);

	prefix = new QLineEdit(this);
	prefix->setObjectName(QStringLiteral("cloudPrefix"));

	pathStyle = new QCheckBox(QTStr("Basic.CloudSync.PathStyle"), this);
	pathStyle->setObjectName(QStringLiteral("cloudPathStyle"));

	retention = new QComboBox(this);
	retention->setObjectName(QStringLiteral("cloudRetention"));
	retention->addItem(QTStr("Basic.CloudSync.KeepLocal"), QStringLiteral("keep"));
	retention->addItem(QTStr("Basic.CloudSync.PreviewOnly"), QStringLiteral("preview"));

	auto *form = new QFormLayout();
	form->addRow(enabled);
	form->addRow(QTStr("Basic.CloudSync.Endpoint"), endpoint);
	form->addRow(QTStr("Basic.CloudSync.Region"), region);
	form->addRow(QTStr("Basic.CloudSync.Bucket"), bucket);
	form->addRow(QTStr("Basic.CloudSync.AccessKey"), accessKey);
	form->addRow(QTStr("Basic.CloudSync.Secret"), secret);
	form->addRow(QTStr("Basic.CloudSync.Prefix"), prefix);
	form->addRow(pathStyle);
	form->addRow(QTStr("Basic.CloudSync.Retention"), retention);

	auto *inner = new QWidget(this);
	auto *innerLayout = new QVBoxLayout(inner);
	innerLayout->addLayout(form);
	innerLayout->addStretch();

	auto *scroll = new QScrollArea(this);
	scroll->setWidgetResizable(true);
	scroll->setFrameShape(QFrame::NoFrame);
	scroll->setWidget(inner);

	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->addWidget(scroll);

	connect(enabled, &QCheckBox::toggled, this, [this](bool) { Notify(); });
	connect(pathStyle, &QCheckBox::toggled, this, [this](bool) { Notify(); });
	connect(endpoint, &QLineEdit::textEdited, this, [this](const QString &) { Notify(); });
	connect(region, &QLineEdit::textEdited, this, [this](const QString &) { Notify(); });
	connect(bucket, &QLineEdit::textEdited, this, [this](const QString &) { Notify(); });
	connect(accessKey, &QLineEdit::textEdited, this, [this](const QString &) { Notify(); });
	connect(secret, &QLineEdit::textEdited, this, [this](const QString &) { Notify(); });
	connect(prefix, &QLineEdit::textEdited, this, [this](const QString &) { Notify(); });
	connect(retention, &QComboBox::activated, this, [this](int) { Notify(); });
}

void CloudSyncPage::Notify()
{
	if (onEdited) {
		onEdited();
	}
}

void CloudSyncPage::Load(config_t *config)
{
	if (!config) {
		return;
	}
	SignalBlock blockEnabled(enabled);
	SignalBlock blockPath(pathStyle);
	SignalBlock blockRetention(retention);

	enabled->setChecked(config_get_bool(config, "CloudSync", "Enabled"));
	const char *endpointValue = config_get_string(config, "CloudSync", "Endpoint");
	const char *regionValue = config_get_string(config, "CloudSync", "Region");
	const char *bucketValue = config_get_string(config, "CloudSync", "Bucket");
	const char *accessValue = config_get_string(config, "CloudSync", "AccessKeyId");
	const char *secretValue = config_get_string(config, "CloudSync", "Secret");
	const char *prefixValue = config_get_string(config, "CloudSync", "Prefix");
	const char *retentionValue = config_get_string(config, "CloudSync", "Retention");
	endpoint->setText(QString::fromUtf8(endpointValue ? endpointValue : ""));
	region->setText(QString::fromUtf8(regionValue ? regionValue : ""));
	bucket->setText(QString::fromUtf8(bucketValue ? bucketValue : ""));
	accessKey->setText(QString::fromUtf8(accessValue ? accessValue : ""));
	secret->setText(QString::fromUtf8(secretValue ? secretValue : ""));
	prefix->setText(QString::fromUtf8(prefixValue ? prefixValue : ""));
	pathStyle->setChecked(config_get_bool(config, "CloudSync", "PathStyle"));
	const QString retentionId = QString::fromUtf8(retentionValue ? retentionValue : "keep");
	const int index = retention->findData(retentionId);
	retention->setCurrentIndex(index < 0 ? 0 : index);
}

void CloudSyncPage::Save(config_t *config)
{
	if (!config) {
		return;
	}
	config_set_bool(config, "CloudSync", "Enabled", enabled->isChecked());
	config_set_string(config, "CloudSync", "Endpoint", Trimmed(endpoint).toUtf8().constData());
	config_set_string(config, "CloudSync", "Region", Trimmed(region).toUtf8().constData());
	config_set_string(config, "CloudSync", "Bucket", Trimmed(bucket).toUtf8().constData());
	config_set_string(config, "CloudSync", "AccessKeyId", Trimmed(accessKey).toUtf8().constData());
	config_set_string(config, "CloudSync", "Secret", secret->text().toUtf8().constData());
	config_set_string(config, "CloudSync", "Prefix", Trimmed(prefix).toUtf8().constData());
	config_set_bool(config, "CloudSync", "PathStyle", pathStyle->isChecked());
	const QString retentionId = retention->currentData().toString();
	config_set_string(config, "CloudSync", "Retention", retentionId.toUtf8().constData());
}
