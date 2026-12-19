#pragma once

#include <QHash>
#include <QString>
#include <QWidget>

class QButtonGroup;
class QLabel;
class QToolButton;

class StudioSideNav : public QWidget {
	Q_OBJECT

public:
	explicit StudioSideNav(QWidget *parent = nullptr);

	void SetCollapsed(bool collapsed);
	bool IsCollapsed() const;
	void SetSection(const QString &section);
	QString Section() const;
	void SetStatusText(const QString &text);
	void SetCpuText(const QString &text);
	void SetFpsText(const QString &text);

signals:
	void SectionSelected(const QString &section);
	void CollapseToggled(bool collapsed);

private:
	void AddSection(QButtonGroup *group, const QString &id, const QString &label, const char *iconClass);
	void ApplyCollapsed();

	bool collapsed = false;
	QString section = QStringLiteral("scenes");
	QLabel *navGroup = nullptr;
	QWidget *navStatusCard = nullptr;
	QLabel *navStatus = nullptr;
	QLabel *navCpu = nullptr;
	QLabel *navFps = nullptr;
	QToolButton *collapseButton = nullptr;
	QHash<QString, QToolButton *> sections;
};
