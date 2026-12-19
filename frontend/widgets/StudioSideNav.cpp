#include "StudioSideNav.hpp"

#include "OBSApp.hpp"

#include <qt-wrappers.hpp>

#include <QButtonGroup>
#include <QHBoxLayout>
#include <QLabel>
#include <QToolButton>
#include <QVBoxLayout>

namespace {

const int kExpandedWidth = 208;
const int kCollapsedWidth = 64;

} // namespace

StudioSideNav::StudioSideNav(QWidget *parent) : QWidget(parent)
{
	setObjectName(QStringLiteral("studioSideNav"));
	setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);

	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(8, 12, 8, 12);
	layout->setSpacing(4);

	navGroup = new QLabel(QTStr("Basic.SideNav.Group"), this);
	navGroup->setObjectName(QStringLiteral("navGroup"));
	layout->addWidget(navGroup);

	auto *group = new QButtonGroup(this);
	group->setExclusive(true);
	AddSection(group, QStringLiteral("scenes"), QTStr("Basic.Main.Scenes"), "icon-nav-scenes");
	AddSection(group, QStringLiteral("sources"), QTStr("Basic.Main.Sources"), "icon-nav-sources");
	AddSection(group, QStringLiteral("audio"), QTStr("Basic.SideNav.Audio"), "icon-nav-audio");
	AddSection(group, QStringLiteral("transitions"), QTStr("Basic.SceneTransitions"), "icon-nav-transitions");
	AddSection(group, QStringLiteral("recordings"), QTStr("Basic.Recordings.Title"), "icon-nav-recordings");
	AddSection(group, QStringLiteral("streams"), QTStr("Basic.SideNav.Streams"), "icon-nav-streams");
	AddSection(group, QStringLiteral("virtualcam"), QTStr("Basic.VCam.VirtualCamera"), "icon-nav-virtualcam");
	layout->addStretch(1);

	collapseButton = new QToolButton(this);
	collapseButton->setObjectName(QStringLiteral("navCollapse"));
	collapseButton->setProperty("class", "icon-nav-collapse");
	collapseButton->setIconSize(QSize(16, 16));
	collapseButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	collapseButton->setText(QTStr("Basic.SideNav.Collapse"));
	collapseButton->setToolTip(QTStr("Basic.SideNav.Collapse"));
	collapseButton->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	collapseButton->setMinimumHeight(36);
	connect(collapseButton, &QToolButton::clicked, this, [this]() { SetCollapsed(!collapsed); });
	layout->addWidget(collapseButton);

	navStatusCard = new QWidget(this);
	navStatusCard->setObjectName(QStringLiteral("navStatusCard"));
	auto *cardLayout = new QVBoxLayout(navStatusCard);
	cardLayout->setContentsMargins(12, 10, 12, 10);
	cardLayout->setSpacing(4);

	auto *statusRow = new QHBoxLayout();
	statusRow->setContentsMargins(0, 0, 0, 0);
	statusRow->setSpacing(8);
	auto *dot = new QLabel(navStatusCard);
	dot->setObjectName(QStringLiteral("navStatusDot"));
	dot->setFixedSize(8, 8);
	navStatus = new QLabel(QTStr("Basic.SideNav.Ready"), navStatusCard);
	navStatus->setObjectName(QStringLiteral("navStatus"));
	statusRow->addWidget(dot, 0, Qt::AlignVCenter);
	statusRow->addWidget(navStatus, 1);
	cardLayout->addLayout(statusRow);

	navCpu = new QLabel(navStatusCard);
	navCpu->setObjectName(QStringLiteral("navCpu"));
	navFps = new QLabel(navStatusCard);
	navFps->setObjectName(QStringLiteral("navFps"));
	auto *metricsRow = new QHBoxLayout();
	metricsRow->setContentsMargins(16, 0, 0, 0);
	metricsRow->setSpacing(16);
	metricsRow->addWidget(navCpu);
	metricsRow->addWidget(navFps);
	metricsRow->addStretch(1);
	cardLayout->addLayout(metricsRow);
	layout->addWidget(navStatusCard);

	SetSection(section);
	ApplyCollapsed();
}

void StudioSideNav::AddSection(QButtonGroup *group, const QString &id, const QString &label, const char *iconClass)
{
	auto *button = new QToolButton(this);
	button->setObjectName(QStringLiteral("nav-") + id);
	button->setProperty("class", iconClass);
	button->setIconSize(QSize(16, 16));
	button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	button->setText(label);
	button->setToolTip(label);
	button->setAccessibleName(label);
	button->setCheckable(true);
	button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	button->setMinimumHeight(36);
	group->addButton(button);
	sections.insert(id, button);
	connect(button, &QToolButton::clicked, this, [this, id]() {
		section = id;
		emit SectionSelected(id);
	});
	static_cast<QVBoxLayout *>(layout())->addWidget(button);
}

void StudioSideNav::SetCollapsed(bool next)
{
	if (collapsed == next) {
		ApplyCollapsed();
		return;
	}
	collapsed = next;
	ApplyCollapsed();
	emit CollapseToggled(collapsed);
}

bool StudioSideNav::IsCollapsed() const
{
	return collapsed;
}

void StudioSideNav::SetSection(const QString &next)
{
	section = next;
	if (QToolButton *button = sections.value(next)) {
		QSignalBlocker blocker(button);
		button->setChecked(true);
	}
}

QString StudioSideNav::Section() const
{
	return section;
}

void StudioSideNav::SetStatusText(const QString &text)
{
	navStatus->setText(text);
}

void StudioSideNav::SetCpuText(const QString &text)
{
	navCpu->setText(text);
}

void StudioSideNav::SetFpsText(const QString &text)
{
	navFps->setText(text);
}

void StudioSideNav::ApplyCollapsed()
{
	setFixedWidth(collapsed ? kCollapsedWidth : kExpandedWidth);
	navGroup->setVisible(!collapsed);
	navStatusCard->setVisible(!collapsed);
	navStatus->setVisible(!collapsed);
	navCpu->setVisible(!collapsed);
	navFps->setVisible(!collapsed);
	const auto style = collapsed ? Qt::ToolButtonIconOnly : Qt::ToolButtonTextBesideIcon;
	for (QToolButton *button : sections) {
		button->setToolButtonStyle(style);
	}
	collapseButton->setToolButtonStyle(style);
	collapseButton->setText(collapsed ? QString() : QTStr("Basic.SideNav.Collapse"));
	collapseButton->setToolTip(QTStr(collapsed ? "Basic.SideNav.Expand" : "Basic.SideNav.Collapse"));
}
