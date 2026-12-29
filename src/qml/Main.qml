pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import GladMediaGen

import "Common"
import "MainWindow"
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

    property bool _restoringGeometry: true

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

    onClosing: {
        UiController.saveWindowGeometry(root.x, root.y, root.width, root.height)
    }

    RerunConfirmDialog {
        id: rerunConfirmDialog
        onConfirmRequested: {
            draftEditor.text = qsTr("Пример восстановленного запроса")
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
            Action { text: qsTr("Настройки…") }
        }
        Menu {
            title: qsTr("Справка")
            Action { text: qsTr("О программе") }
        }
    }

    header: Header {
        contextLabel: Workspace.contextBreadcrumb
    }

    footer: Footer {
        chatPath: Workspace.activeChatPath.length > 0 ? Workspace.activeChatPath : AppShell.statusText
        activeJobCount: 0
        draftState: qsTr("Черновик сохранён")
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

            handle: Item {
                id: vHandle
                implicitHeight: 6

                Rectangle {
                    anchors.centerIn: parent
                    width: 36
                    height: 2
                    radius: 1
                    color: (vHandle.SplitHandle.hovered || vHandle.SplitHandle.pressed)
                           ? Theme.textMuted : "transparent"
                }
            }

            Rectangle {
                id: historyPane
                SplitView.fillHeight: true
                SplitView.minimumHeight: 200
                color: Theme.background

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: Theme.spacingMedium
                    spacing: Theme.spacing

                    LLOLabel {
                        text: qsTr("История чата")
                        font: Theme.captionUpper
                        color: Theme.textSecondary
                        Accessible.name: text
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        visible: Workspace.selectedProjectReadOnly
                        color: Theme.warningBg
                        radius: Theme.radius
                        implicitHeight: roLabel.implicitHeight + Theme.spacing * 2

                        LLOLabel {
                            id: roLabel
                            anchors.fill: parent
                            anchors.margins: Theme.spacing
                            text: Workspace.readOnlyBannerText
                            font: Theme.caption
                            color: Theme.textPrimary
                            wrapMode: Text.WrapAnywhere
                            Accessible.name: text
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        visible: Workspace.hasProjects && Workspace.selectedProjectId.length > 0 && !Workspace.hasActiveChat
                        spacing: Theme.spacing

                        LLOLabel {
                            Layout.fillWidth: true
                            text: qsTr("В выбранном проекте нет активного чата. Создайте чат, чтобы начать работу.")
                            color: Theme.textSecondary
                            wrapMode: Text.WordWrap
                            Accessible.name: text
                        }

                        LLOButton {
                            emphasis: true
                            text: qsTr("Создать чат")
                            enabled: !Workspace.selectedProjectReadOnly
                            activeFocusOnTab: true
                            Accessible.name: text
                            onClicked: workspacePanel.openCreateChatDialog(Workspace.selectedProjectId)
                        }
                    }

                    LLOLabel {
                        Layout.fillWidth: true
                        visible: Workspace.hasActiveChat
                        text: qsTr("Запросы и результаты появятся здесь (офлайн-каркас G03/G07)")
                        color: Theme.textSecondary
                        wrapMode: Text.WordWrap
                        Accessible.name: text
                    }

                    RowLayout {
                        visible: Workspace.hasActiveChat
                        spacing: Theme.spacingSmall

                        LLOButton {
                            subtle: true
                            text: qsTr("Показать в папке")
                            activeFocusOnTab: true
                            Accessible.name: text
                        }
                        LLOButton {
                            subtle: true
                            text: qsTr("Сохранить как…")
                            activeFocusOnTab: true
                            Accessible.name: text
                        }
                        LLOButton {
                            subtle: true
                            text: qsTr("Повторить")
                            activeFocusOnTab: true
                            Accessible.name: text
                            onClicked: rerunConfirmDialog.open()
                        }
                    }

                    Item { Layout.fillHeight: true }
                }
            }

            Rectangle {
                id: composerPane
                SplitView.preferredHeight: 200
                SplitView.minimumHeight: 140
                color: Theme.background

                Rectangle {
                    anchors.fill: parent
                    anchors.leftMargin: Theme.spacingMedium
                    anchors.rightMargin: Theme.spacingMedium
                    anchors.bottomMargin: Theme.spacingMedium
                    anchors.topMargin: Theme.spacingSmall
                    color: Theme.cardSurface
                    radius: Theme.cardRadius
                    border.width: 1
                    border.color: draftEditor.activeFocus ? Theme.cardAccent : Theme.cardBorder
                    enabled: Workspace.hasActiveChat && !Workspace.selectedProjectReadOnly
                    opacity: enabled ? 1.0 : 0.6

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: Theme.spacingMedium
                        spacing: Theme.spacingSmall

                        LLOLabel {
                            Layout.fillWidth: true
                            text: qsTr("Вложения: перетащите файлы или нажмите «Прикрепить…»")
                            font: Theme.caption
                            color: Theme.textMuted
                            Accessible.name: text
                        }

                        ScrollView {
                            Layout.fillWidth: true
                            Layout.fillHeight: true

                            TextArea {
                                id: draftEditor
                                placeholderText: qsTr("Введите запрос… Используйте @image1, @video1, @audio1")
                                wrapMode: TextArea.Wrap
                                activeFocusOnTab: true
                                color: Theme.textPrimary
                                font: Theme.body
                                padding: 0
                                topPadding: Theme.spacingTiny
                                bottomPadding: Theme.spacingTiny
                                Accessible.name: qsTr("Поле ввода запроса")
                                background: Item {}
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.spacing

                            LLOButton {
                                subtle: true
                                text: qsTr("Прикрепить…")
                                activeFocusOnTab: true
                                Accessible.name: text
                            }

                            Item { Layout.fillWidth: true }

                            LLOButton {
                                text: qsTr("Генерировать")
                                emphasis: true
                                activeFocusOnTab: true
                                Accessible.name: text
                            }
                        }
                    }
                }
            }
        }

        // --- Right pane: Model & generation inspector placeholder (G09) ---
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

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: Theme.spacingMedium
                spacing: Theme.spacing

                LLOLabel {
                    text: qsTr("Генерация")
                    font: Theme.captionUpper
                    color: Theme.textSecondary
                    Accessible.name: text
                }

                LLOLabel {
                    text: qsTr("Провайдер")
                    font: Theme.bodySmall
                    color: Theme.textSecondary
                }
                LLOComboBox {
                    Layout.fillWidth: true
                    model: [qsTr("Не выбрано")]
                    activeFocusOnTab: true
                    Accessible.name: qsTr("Выбор провайдера")
                }

                LLOLabel {
                    text: qsTr("Модель")
                    font: Theme.bodySmall
                    color: Theme.textSecondary
                }
                LLOComboBox {
                    Layout.fillWidth: true
                    model: [qsTr("Не выбрано")]
                    activeFocusOnTab: true
                    Accessible.name: qsTr("Выбор модели")
                }

                LLOLabel {
                    text: qsTr("Режим")
                    font: Theme.bodySmall
                    color: Theme.textSecondary
                }
                LLOComboBox {
                    Layout.fillWidth: true
                    model: [qsTr("Text to Image")]
                    activeFocusOnTab: true
                    Accessible.name: qsTr("Выбор режима")
                }

                LLOLabel {
                    text: qsTr("Длительность (с)")
                    font: Theme.bodySmall
                    color: Theme.textSecondary
                }
                LLOSpinBox {
                    Layout.fillWidth: true
                    from: 1
                    to: 10
                    value: 4
                    activeFocusOnTab: true
                    Accessible.name: qsTr("Длительность (заглушка)")
                }

                LLOCheckBox {
                    text: qsTr("Нативное аудио")
                    activeFocusOnTab: true
                    Accessible.name: text
                }

                Item { Layout.fillHeight: true }

                LLOButton {
                    Layout.fillWidth: true
                    subtle: true
                    text: qsTr("Сбросить параметры")
                    activeFocusOnTab: true
                    Accessible.name: text
                }

                LLOButton {
                    Layout.fillWidth: true
                    subtle: true
                    text: qsTr("Настройки…")
                    activeFocusOnTab: true
                    Accessible.name: text
                }
            }
        }
    }
}
