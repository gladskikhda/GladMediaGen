pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import GladMediaGen

import GladUI
import "Common"
import "Composer"
import "History"
import "Inspector"
import "MainWindow"
import "Settings"
import "Workspace"

ApplicationWindow {
    id: root

    width: UiController.windowWidth
    height: UiController.windowHeight
    minimumWidth: 880
    minimumHeight: 520
    visible: true
    title: AppShell.applicationTitle
    color: Theme.background

    Binding {
        target: Theme
        property: "dark"
        value: UiController.dark
    }
    Binding {
        target: Theme
        property: "language"
        value: UiController.language
    }

    property bool _restoringGeometry: true
    property bool _allowCloseWithActiveJobs: false

    // R09: collapse inspector first in narrow windows, then project tree.
    readonly property bool showRightPane: UiController.rightPanelVisible && root.width >= 960
    readonly property bool showLeftPane: UiController.leftPanelVisible && root.width >= 720

    Component.onCompleted: {
        const rect = UiController.hasSavedWindowGeometry
                     ? WindowPlacement.restore(root, UiController.windowX, UiController.windowY,
                                               UiController.windowWidth, UiController.windowHeight)
                     : WindowPlacement.firstStart(root, UiController.kDefaultWindowWidth !== undefined
                                                  ? UiController.kDefaultWindowWidth : 1200, 760)
        if (rect.width > 0 && rect.height > 0) {
            root.x = rect.x
            root.y = rect.y
            root.width = rect.width
            root.height = rect.height
        }
        _restoringGeometry = false
    }

    onClosing: (close) => {
        // R11: warn before closing when background/cloud jobs are active.
        if (Studio.hasActiveJobs && !root._allowCloseWithActiveJobs) {
            close.accepted = false
            closeActiveJobsDialog.open()
            return
        }
        Composer.flushDraft()
        UiController.saveWindowGeometry(root.x, root.y, root.width, root.height)
    }

    Dialog {
        id: closeActiveJobsDialog
        parent: Overlay.overlay
        title: qsTr("Выполняются активные задачи")
        modal: true
        standardButtons: Dialog.NoButton
        closePolicy: Popup.CloseOnEscape
        width: Math.min(460, parent ? parent.width - 40 : 460)
        x: parent ? Math.round((parent.width - width) / 2) : 0
        y: parent ? Math.round((parent.height - height) / 2) : 0
        padding: 0

        onOpened: returnToWorkBtn.forceActiveFocus()

        background: Rectangle {
            color: Theme.cardSurface
            border.color: Theme.border
            border.width: 1
            radius: Theme.dialogRadius
        }

        header: Item {
            implicitHeight: closeHdrLabel.implicitHeight + Theme.spacingLarge * 1.5
            GladLabel {
                id: closeHdrLabel
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                anchors.leftMargin: Theme.spacingLarge
                anchors.rightMargin: Theme.spacingLarge
                text: closeActiveJobsDialog.title
                font: Theme.body
                color: Theme.textPrimary
            }
        }

        contentItem: GladLabel {
            leftPadding: Theme.spacingLarge
            rightPadding: Theme.spacingLarge
            wrapMode: Text.WordWrap
            font: Theme.bodySmall
            color: Theme.textSecondary
            text: qsTr("Активных задач: %1. Облачная задача может продолжить работу. При следующем запуске можно проверить её статус без повторной отправки.").arg(Studio.activeJobCount)
        }

        footer: Item {
            implicitHeight: closeBtnRow.implicitHeight + Theme.spacingLarge
            Row {
                id: closeBtnRow
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.rightMargin: Theme.spacingLarge
                anchors.bottomMargin: Theme.spacing
                spacing: Theme.spacing

                GladButton {
                    id: returnToWorkBtn
                    text: qsTr("Вернуться")
                    activeFocusOnTab: true
                    Accessible.name: text
                    onClicked: closeActiveJobsDialog.close()
                }
                GladButton {
                    emphasis: true
                    text: qsTr("Сохранить и выйти")
                    activeFocusOnTab: true
                    Accessible.name: text
                    onClicked: {
                        Composer.flushDraft()
                        closeActiveJobsDialog.close()
                        root._allowCloseWithActiveJobs = true
                        root.close()
                    }
                }
            }
        }
    }

    SettingsWindow {
        id: settingsWindow
    }

    RerunConfirmDialog {
        id: rerunConfirmDialog
        onConfirmRequested: Composer.applyPendingRerun()
        onRejected: Composer.cancelPendingRerun()
    }

    Connections {
        target: Composer
        function onRerunConfirmationRequested() {
            rerunConfirmDialog.open()
        }
    }

    menuBar: MenuBar {
        Menu {
            title: qsTr("Файл")
            Action {
                text: qsTr("Создать проект…")
                onTriggered: workspacePanel.openCreateProjectDialog()
            }
            Action {
                text: qsTr("Открыть папку проекта…")
                onTriggered: workspacePanel.openExistingProjectDialog()
            }
            MenuSeparator {}
            Action {
                text: qsTr("Выход")
                onTriggered: root.close()
            }
        }
        Menu {
            title: qsTr("Правка")
            Action { text: qsTr("Повторить запрос…"); onTriggered: rerunConfirmDialog.open() }
        }
        Menu {
            title: qsTr("Вид")
            Action {
                text: qsTr("Панель проектов")
                checkable: true
                checked: UiController.leftPanelVisible
                onTriggered: UiController.leftPanelVisible = !UiController.leftPanelVisible
            }
            Action {
                text: qsTr("Панель генерации")
                checkable: true
                checked: UiController.rightPanelVisible
                onTriggered: UiController.rightPanelVisible = !UiController.rightPanelVisible
            }
            MenuSeparator {}
            Action {
                text: qsTr("Светлая тема")
                checkable: true
                checked: UiController.mode === UiController.Light
                onTriggered: UiController.mode = UiController.Light
            }
            Action {
                text: qsTr("Тёмная тема")
                checkable: true
                checked: UiController.mode === UiController.Dark
                onTriggered: UiController.mode = UiController.Dark
            }
            Action {
                text: qsTr("Системная тема")
                checkable: true
                checked: UiController.mode === UiController.System
                onTriggered: UiController.mode = UiController.System
            }
            MenuSeparator {}
            Action {
                text: qsTr("Сбросить расположение панелей")
                onTriggered: UiController.resetLayout()
            }
        }
        Menu {
            title: qsTr("Инструменты")
            Action {
                text: qsTr("Настройки…")
                onTriggered: settingsWindow.showAndRaise()
            }
            MenuSeparator {}
            Action {
                text: qsTr("Загрузить демо-профили (офлайн)")
                onTriggered: Studio.loadDemoProfiles()
            }
        }
        Menu {
            title: qsTr("Справка")
            Action { text: qsTr("О программе") }
        }
    }

    header: Header {
        contextLabel: Workspace.contextBreadcrumb
        demoBadge: Studio.demoMode ? Studio.demoBadgeText : ""
        onOpenSettingsRequested: settingsWindow.showAndRaise()
    }

    footer: Footer {
        chatPath: Workspace.activeChatPath.length > 0 ? Workspace.activeChatPath : AppShell.statusText
        activeJobCount: Studio.activeJobCount
        draftState: Composer.draftStateText
    }

    SplitView {
        id: mainSplit
        anchors.fill: parent
        orientation: Qt.Horizontal

        handle: Rectangle {
            implicitWidth: 1
            color: Theme.divider
        }

        // --- Left pane: Projects & chats tree (G07) ---
        Rectangle {
            id: leftPane
            visible: root.showLeftPane
            SplitView.preferredWidth: UiController.leftPanelWidth
            SplitView.minimumWidth: 180
            SplitView.maximumWidth: 480
            color: Theme.surface

            onWidthChanged: {
                if (!root._restoringGeometry && root.showLeftPane && width >= 180)
                    UiController.leftPanelWidth = Math.round(width)
            }

            WorkspacePanel {
                id: workspacePanel
                anchors.fill: parent
            }
        }

        // --- Center pane: History (G11) + Composer & attachments (G08) ---
        SplitView {
            id: centerSplit
            SplitView.fillWidth: true
            SplitView.minimumWidth: 320
            orientation: Qt.Vertical

            handle: Rectangle {
                id: vHandle
                implicitHeight: 9
                color: Theme.background

                HoverHandler {
                    cursorShape: Qt.SplitVCursor
                }

                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    height: 1
                    color: Theme.divider
                }

                Rectangle {
                    anchors.centerIn: parent
                    anchors.verticalCenterOffset: 1
                    width: 36
                    height: 3
                    radius: 1.5
                    color: (vHandle.SplitHandle.hovered || vHandle.SplitHandle.pressed)
                           ? Theme.textMuted : Theme.border
                }
            }

            Rectangle {
                id: historyPane
                SplitView.fillHeight: true
                SplitView.minimumHeight: 200
                color: Theme.background

                HistoryPanel {
                    anchors.fill: parent
                    onCreateChatRequested: workspacePanel.openCreateChatDialog(Workspace.selectedProjectId)
                }
            }

            Rectangle {
                id: composerPane
                SplitView.preferredHeight: UiController.composerHeight
                SplitView.minimumHeight: 120
                SplitView.maximumHeight: Math.max(240, centerSplit.height * 0.65)
                color: Theme.background

                onHeightChanged: {
                    if (!root._restoringGeometry && height >= 120)
                        UiController.composerHeight = Math.round(height)
                }

                ComposerPanel {
                    id: composerPanel
                    anchors.fill: parent
                }
            }
        }

        // --- Right pane: Dynamic model & generation inspector (G09) ---
        Rectangle {
            id: rightPane
            visible: root.showRightPane
            SplitView.preferredWidth: UiController.rightPanelWidth
            SplitView.minimumWidth: 220
            SplitView.maximumWidth: 520
            color: Theme.surface

            onWidthChanged: {
                if (!root._restoringGeometry && root.showRightPane && width >= 220)
                    UiController.rightPanelWidth = Math.round(width)
            }

            InspectorPanel {
                anchors.fill: parent
                onOpenSettingsRequested: settingsWindow.showAndRaise()
            }
        }
    }
}
