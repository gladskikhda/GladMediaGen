pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

import GladMediaGen

import GladUI

ColumnLayout {
    spacing: Theme.spacingMedium

    // Theme appearance card (using Glad suite SegmentedControl)
    Rectangle {
        Layout.fillWidth: true
        implicitHeight: themeCardRow.implicitHeight + Theme.spacingLarge * 2
        color: Theme.surfaceAlt
        border.color: Theme.border
        border.width: 1
        radius: Theme.dialogRadius

        RowLayout {
            id: themeCardRow
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: Theme.spacingLarge
            spacing: Theme.spacingLarge

            ColumnLayout {
                Layout.fillWidth: true
                spacing: Theme.spacingTiny

                GladLabel {
                    Layout.fillWidth: true
                    text: qsTr("Тема оформления")
                    font: Theme.body
                    color: Theme.textPrimary
                }

                GladLabel {
                    Layout.fillWidth: true
                    text: qsTr("Автоматическое переключение за системой или фиксированная палитра")
                    font: Theme.caption
                    color: Theme.textMuted
                    wrapMode: Text.WordWrap
                }
            }

            SegmentedControl {
                options: [
                    { label: qsTr("Системная"), icon: "monitor" },
                    { label: qsTr("Светлая"), icon: "sun" },
                    { label: qsTr("Тёмная"), icon: "moon" }
                ]
                currentIndex: UiController.mode === UiController.Light
                              ? 1
                              : (UiController.mode === UiController.Dark ? 2 : 0)
                onActivated: (idx) => {
                    const modes = [UiController.System, UiController.Light, UiController.Dark]
                    if (idx >= 0 && idx < modes.length)
                        UiController.mode = modes[idx]
                }
            }
        }
    }

    // Workspace panels & layout reset card
    Rectangle {
        Layout.fillWidth: true
        implicitHeight: panelsCardCol.implicitHeight + Theme.spacingLarge * 2
        color: Theme.surfaceAlt
        border.color: Theme.border
        border.width: 1
        radius: Theme.dialogRadius

        ColumnLayout {
            id: panelsCardCol
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: Theme.spacingLarge
            spacing: Theme.spacingMedium

            ColumnLayout {
                Layout.fillWidth: true
                spacing: Theme.spacingTiny

                GladLabel {
                    Layout.fillWidth: true
                    text: qsTr("Панели рабочего места")
                    font: Theme.body
                    color: Theme.textPrimary
                }

                GladLabel {
                    Layout.fillWidth: true
                    text: qsTr("Видимость боковых колонок главного окна")
                    font: Theme.caption
                    color: Theme.textMuted
                    wrapMode: Text.WordWrap
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: Theme.spacingSmall

                GladCheckBox {
                    text: qsTr("Показывать панель проектов")
                    checked: UiController.leftPanelVisible
                    activeFocusOnTab: true
                    Accessible.name: text
                    onToggled: UiController.leftPanelVisible = checked
                }

                GladCheckBox {
                    text: qsTr("Показывать панель генерации")
                    checked: UiController.rightPanelVisible
                    activeFocusOnTab: true
                    Accessible.name: text
                    onToggled: UiController.rightPanelVisible = checked
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: Theme.divider
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.spacingMedium

                GladLabel {
                    Layout.fillWidth: true
                    text: qsTr("Вернуть стандартные ширины боковых панелей и высоту области ввода")
                    font: Theme.caption
                    color: Theme.textSecondary
                    wrapMode: Text.WordWrap
                }

                GladButton {
                    implicitHeight: Theme.controlHeight
                    leftPadding: Theme.spacingMedium
                    rightPadding: Theme.spacingMedium
                    text: qsTr("Сбросить расположение панелей")
                    activeFocusOnTab: true
                    Accessible.name: text
                    onClicked: UiController.resetLayout()
                }
            }
        }
    }

    Item { Layout.fillHeight: true }
}
