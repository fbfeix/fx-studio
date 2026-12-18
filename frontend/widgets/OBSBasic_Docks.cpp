/******************************************************************************
    Copyright (C) 2023 by Lain Bailey <lain@obsproject.com>
                          Zachary Lund <admin@computerquip.com>
                          Philippe Groarke <philippe.groarke@gmail.com>

    This program is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 2 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program.  If not, see <http://www.gnu.org/licenses/>.
******************************************************************************/

#include "OBSBasic.hpp"
#include "StudioSideNav.hpp"

#include <qt-wrappers.hpp>

void setupDockAction(QDockWidget *dock)
{
	QAction *action = dock->toggleViewAction();

	auto neverDisable = [action]() {
		QSignalBlocker block(action);
		action->setEnabled(true);
	};

	auto newToggleView = [dock](bool check) {
		QSignalBlocker block(dock);
		dock->setVisible(check);
	};

	// Replace the slot connected by default
	QObject::disconnect(action, &QAction::triggered, nullptr, 0);
	QObject::connect(action, &QAction::triggered, dock, newToggleView);

	// Make the action unable to be disabled
	QObject::connect(action, &QAction::enabledChanged, action, neverDisable);
}

void OBSBasic::StackTransitionsAboveControls()
{
	if (auto *layout = qobject_cast<QBoxLayout *>(ui->transitionsFrame->layout())) {
		layout->setAlignment(Qt::AlignTop);
		if (layout->count() > 0) {
			layout->setStretch(layout->count() - 1, 1);
		}
	}
	splitDockWidget(ui->transitionsDock, controlsDock, Qt::Vertical);
}

void OBSBasic::on_resetDocks_triggered(bool force)
{
#ifdef BROWSER_AVAILABLE
	if ((extraDocks.size() || extraCustomDocks.size() || extraBrowserDocks.size()) && !force)
#else
	if ((extraDocks.size() || extraCustomDocks.size()) && !force)
#endif
	{
		QMessageBox::StandardButton button =
			OBSMessageBox::question(this, QTStr("ResetUIWarning.Title"), QTStr("ResetUIWarning.Text"));

		if (button == QMessageBox::No) {
			return;
		}
	}

#define RESET_DOCKLIST(dockList)                                                                               \
	for (int i = dockList.size() - 1; i >= 0; i--) {                                                       \
		dockList[i]->setVisible(true);                                                                 \
		dockList[i]->setFloating(true);                                                                \
		dockList[i]->move(frameGeometry().topLeft() + rect().center() - dockList[i]->rect().center()); \
		dockList[i]->setVisible(false);                                                                \
	}

	RESET_DOCKLIST(extraDocks)
	RESET_DOCKLIST(extraCustomDocks)
#ifdef BROWSER_AVAILABLE
	RESET_DOCKLIST(extraBrowserDocks)
#endif
#undef RESET_DOCKLIST

	restoreState(startingDockLayout);
	ui->sideDocks->setChecked(true);

	int cx = width();
	int bottomDocksHeight = height() * 225 / 1000;

	ui->scenesDock->setVisible(true);
	ui->sourcesDock->setVisible(true);
	ui->mixerDock->setVisible(true);
	ui->transitionsDock->setVisible(true);
	controlsDock->setVisible(true);
	statsDock->setVisible(false);
	statsDock->setFloating(true);

	StackTransitionsAboveControls();
	resizeDocks({ui->mixerDock, ui->transitionsDock}, {cx * 45 / 100, cx * 30 / 100}, Qt::Horizontal);
	resizeDocks({ui->transitionsDock, controlsDock}, {bottomDocksHeight * 2 / 5, bottomDocksHeight * 3 / 5},
		    Qt::Vertical);

	int sideDockWidth = std::min(width() * 30 / 100, 280);
	resizeDocks({ui->scenesDock, ui->sourcesDock}, {sideDockWidth, sideDockWidth}, Qt::Horizontal);

	activateWindow();
	ApplyStudioSideNav();
}

void OBSBasic::ShowStudioSection(const QString &section)
{
	struct Section {
		const char *id;
		QDockWidget *dock;
	};
	const Section sections[] = {
		{"scenes", ui->scenesDock},
		{"sources", ui->sourcesDock},
		{"audio", ui->mixerDock},
		{"transitions", ui->transitionsDock},
		{"recordings", recordingsDock},
		{"streams", streamsSectionDock},
		{"virtualcam", virtualCamSectionDock},
	};

	QDockWidget *chosen = nullptr;
	for (const Section &item : sections) {
		if (item.dock && section == QLatin1String(item.id)) {
			chosen = item.dock;
		}
	}
	if (!chosen) {
		return;
	}
	for (const Section &item : sections) {
		if (item.dock && item.dock != chosen) {
			item.dock->setVisible(false);
		}
	}
	chosen->setFloating(false);
	if (dockWidgetArea(chosen) != Qt::LeftDockWidgetArea) {
		addDockWidget(Qt::LeftDockWidgetArea, chosen);
	}
	if (studioNavDock) {
		splitDockWidget(studioNavDock, chosen, Qt::Horizontal);
		resizeDocks({studioNavDock, chosen}, {studioNavDock->width(), 280}, Qt::Horizontal);
	}
	chosen->setVisible(true);
	chosen->raise();
	if (studioNav) {
		studioNav->SetSection(section);
	}
}

void OBSBasic::ApplyStudioSideNav()
{
	if (!studioNavDock || !studioNav) {
		return;
	}
	studioNavDock->setFeatures(QDockWidget::NoDockWidgetFeatures);
	studioNavDock->setAllowedAreas(Qt::LeftDockWidgetArea);
	studioNavDock->setFloating(false);
	studioNavDock->setVisible(true);
	if (dockWidgetArea(studioNavDock) != Qt::LeftDockWidgetArea) {
		addDockWidget(Qt::LeftDockWidgetArea, studioNavDock);
	}
	const bool collapsed = config_get_bool(App()->GetUserConfig(), "BasicWindow", "SideNavCollapsed");
	studioNav->SetCollapsed(collapsed);
	studioNavDock->setFixedWidth(collapsed ? 64 : 208);
	const char *saved = config_get_string(App()->GetUserConfig(), "BasicWindow", "SideNavSection");
	const QString section = (saved && *saved) ? QString::fromUtf8(saved) : QStringLiteral("scenes");
	ShowStudioSection(section);
	RefreshStudioNavStatus();
}

void OBSBasic::RefreshStudioNavStatus()
{
	if (!studioNav) {
		return;
	}
	QString status = QTStr("Basic.SideNav.Ready");
	if (StreamingActive()) {
		status = QTStr("Basic.Stats.Status.Live");
	} else if (RecordingActive()) {
		status = QTStr("Basic.Stats.Status.Recording");
	}
	studioNav->SetStatusText(status);
	studioNav->SetCpuText(QStringLiteral("CPU %1%").arg(GetCPUUsage(), 0, 'f', 1));
	struct obs_video_info info = {};
	if (obs_get_video_info(&info) && info.fps_den != 0) {
		const double fps = double(info.fps_num) / double(info.fps_den);
		studioNav->SetFpsText(QStringLiteral("FPS %1").arg(fps, 0, 'f', 2));
	}
}

void OBSBasic::on_lockDocks_toggled(bool lock)
{
	QDockWidget::DockWidgetFeatures features =
		lock ? QDockWidget::NoDockWidgetFeatures
		     : (QDockWidget::DockWidgetClosable | QDockWidget::DockWidgetMovable |
			QDockWidget::DockWidgetFloatable);

	QDockWidget::DockWidgetFeatures mainFeatures = features;
	mainFeatures &= ~QDockWidget::QDockWidget::DockWidgetClosable;

	ui->scenesDock->setFeatures(mainFeatures);
	ui->sourcesDock->setFeatures(mainFeatures);
	ui->mixerDock->setFeatures(mainFeatures);
	ui->transitionsDock->setFeatures(mainFeatures);
	controlsDock->setFeatures(mainFeatures);
	statsDock->setFeatures(features);

	for (int i = extraDocks.size() - 1; i >= 0; i--) {
		extraDocks[i]->setFeatures(features);
	}

	for (int i = extraCustomDocks.size() - 1; i >= 0; i--) {
		extraCustomDocks[i]->setFeatures(features);
	}

#ifdef BROWSER_AVAILABLE
	for (int i = extraBrowserDocks.size() - 1; i >= 0; i--) {
		extraBrowserDocks[i]->setFeatures(features);
	}
#endif

	if (studioNavDock) {
		studioNavDock->setFeatures(QDockWidget::NoDockWidgetFeatures);
	}
}

void OBSBasic::on_sideDocks_toggled(bool side)
{
	config_set_bool(App()->GetUserConfig(), "BasicWindow", "SideDocks", side);

	setDockCornersVertical(side);
}

void OBSBasic::AddDockWidget(QDockWidget *dock, Qt::DockWidgetArea area, bool extraBrowser)
{
	if (dock->objectName().isEmpty()) {
		return;
	}

	bool lock = ui->lockDocks->isChecked();
	QDockWidget::DockWidgetFeatures features =
		lock ? QDockWidget::NoDockWidgetFeatures
		     : (QDockWidget::DockWidgetClosable | QDockWidget::DockWidgetMovable |
			QDockWidget::DockWidgetFloatable);

	setupDockAction(dock);
	dock->setFeatures(features);
	addDockWidget(area, dock);

#ifdef BROWSER_AVAILABLE
	if (extraBrowser && extraBrowserMenuDocksSeparator.isNull()) {
		extraBrowserMenuDocksSeparator = ui->menuDocks->addSeparator();
	}

	if (!extraBrowser && !extraBrowserMenuDocksSeparator.isNull()) {
		ui->menuDocks->insertAction(extraBrowserMenuDocksSeparator, dock->toggleViewAction());
	} else {
		ui->menuDocks->addAction(dock->toggleViewAction());
	}

	if (extraBrowser) {
		return;
	}
#else
	UNUSED_PARAMETER(extraBrowser);

	ui->menuDocks->addAction(dock->toggleViewAction());
#endif

	extraDockNames.push_back(dock->objectName());
	extraDocks.push_back(std::shared_ptr<QDockWidget>(dock));
}

void OBSBasic::RemoveDockWidget(const QString &name)
{
	if (extraDockNames.contains(name)) {
		int idx = extraDockNames.indexOf(name);
		extraDockNames.removeAt(idx);
		extraDocks[idx].reset();
		extraDocks.removeAt(idx);
	} else if (extraCustomDockNames.contains(name)) {
		int idx = extraCustomDockNames.indexOf(name);
		extraCustomDockNames.removeAt(idx);
		removeDockWidget(extraCustomDocks[idx]);
		extraCustomDocks.removeAt(idx);
	}
}

bool OBSBasic::IsDockObjectNameUsed(const QString &name)
{
	QStringList list;
	list << "scenesDock"
	     << "sourcesDock"
	     << "mixerDock"
	     << "transitionsDock"
	     << "controlsDock"
	     << "statsDock";
	list << extraDockNames;
	list << extraCustomDockNames;

	return list.contains(name);
}

void OBSBasic::AddCustomDockWidget(QDockWidget *dock)
{
	// Prevent the object name from being changed
	connect(dock, &QObject::objectNameChanged, this, &OBSBasic::RepairCustomExtraDockName);

	bool lock = ui->lockDocks->isChecked();
	QDockWidget::DockWidgetFeatures features =
		lock ? QDockWidget::NoDockWidgetFeatures
		     : (QDockWidget::DockWidgetClosable | QDockWidget::DockWidgetMovable |
			QDockWidget::DockWidgetFloatable);

	dock->setFeatures(features);
	addDockWidget(Qt::RightDockWidgetArea, dock);

	extraCustomDockNames.push_back(dock->objectName());
	extraCustomDocks.push_back(dock);
}

void OBSBasic::setDockCornersVertical(bool vertical)
{
	if (vertical) {
		setCorner(Qt::TopLeftCorner, Qt::LeftDockWidgetArea);
		setCorner(Qt::TopRightCorner, Qt::RightDockWidgetArea);
		setCorner(Qt::BottomLeftCorner, Qt::LeftDockWidgetArea);
		setCorner(Qt::BottomRightCorner, Qt::RightDockWidgetArea);
	} else {
		setCorner(Qt::TopLeftCorner, Qt::TopDockWidgetArea);
		setCorner(Qt::TopRightCorner, Qt::TopDockWidgetArea);
		setCorner(Qt::BottomLeftCorner, Qt::BottomDockWidgetArea);
		setCorner(Qt::BottomRightCorner, Qt::BottomDockWidgetArea);
	}
}

void OBSBasic::RepairCustomExtraDockName()
{
	// FIXME: https://github.com/obsproject/obs-studio/issues/13444
	// sender() is a brittle and outdated way to work with signals/slots.
	QDockWidget *dock = qobject_cast<QDockWidget *>(sender());
	if (!dock) {
		return;
	}
	int idx = extraCustomDocks.indexOf(dock);
	QSignalBlocker block(dock);

	if (idx == -1) {
		blog(LOG_WARNING, "A custom dock got its object name changed");
		return;
	}

	blog(LOG_WARNING, "The custom dock '%s' got its object name restored", QT_TO_UTF8(extraCustomDockNames[idx]));

	dock->setObjectName(extraCustomDockNames[idx]);
}
