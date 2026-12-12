#include "CloudSyncDialog.hpp"

#include <OBSApp.hpp>

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

#include <util/config-file.h>

namespace {
QString Trimmed(const QLineEdit *field)
{
	return field->text().trimmed();
}
} // namespace

CloudSyncDialog::CloudSyncDialog(QWidget *parent) : QDialog(parent)
{
	setWindowTitle(QTStr("Basic.CloudSync.Title"));
	setModal(true);
	setMinimumWidth(460);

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

	auto *buttons = new QDialogButtonBox(this);
	auto *save = buttons->addButton(QTStr("Basic.CloudSync.Save"), QDialogButtonBox::AcceptRole);
	buttons->addButton(QTStr("Basic.CloudSync.Cancel"), QDialogButtonBox::RejectRole);
	connect(save, &QPushButton::clicked, this, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

	auto *layout = new QVBoxLayout(this);
	layout->addLayout(form);
	layout->addWidget(buttons);
}

void CloudSyncDialog::Execute(config_t *config)
{
	if (!config) {
		return;
	}
	Load(config);
	if (exec() == QDialog::Accepted) {
		Save(config);
	}
}

void CloudSyncDialog::Load(config_t *config)
{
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

void CloudSyncDialog::Save(config_t *config)
{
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
	config_save_safe(config, "tmp", nullptr);
}
