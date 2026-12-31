pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import GladMediaGen

import "../Common"

ToolBar {
    id: headerRoot

    property string contextLabel: qsTr("Проект / Чат")
    property string demoBadge: ""
    signal openSettingsRequested()

    leftPadding: Theme.spacingMedium
    rightPadding: Theme.spacingMedium
    topPadding: Theme.spacingSmall
    bottomPadding: Theme.spacingSmall
    implicitHeight: Theme.panelMenuHeight + Theme.spacingSmall

    background: Rectangle {
        color: Theme.panelHeaderBg
        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 1
            color: Theme.divider
        }
    }

    RowLayout {
        anchors.fill: parent
        spacing: Theme.spacingSmall

        IconToolButton {
            iconName: "layout-template"
            ToolTip.visible: hovered
            ToolTip.text: qsTr("Показать или скрыть панель проектов")
            activeFocusOnTab: true
            checked: UiController.leftPanelVisible
            checkable: true
            Accessible.name: ToolTip.text
            onClicked: UiController.leftPanelVisible = !UiController.leftPanelVisible
        }

        Rectangle {
            Layout.preferredWidth: 1
            Layout.preferredHeight: 16
            Layout.leftMargin: Theme.spacingTiny
            Layout.rightMargin: Theme.spacingTiny
            color: Theme.divider
        }

        LLOLabel {
            Layout.fillWidth: true
            text: headerRoot.contextLabel
            font: Theme.body
            color: Theme.textPrimary
            wrapMode: Text.NoWrap
            elide: Text.ElideRight
            Accessible.name: text
        }

        Rectangle {
            visible: headerRoot.demoBadge.length > 0
            radius: Theme.controlRadius
            color: Theme.surfaceSunken
            border.color: Theme.divider
            border.width: 1
            implicitHeight: demoBadgeLabel.implicitHeight + 4
            implicitWidth: demoBadgeLabel.implicitWidth + 10

            LLOLabel {
                id: demoBadgeLabel
                anchors.centerIn: parent
                text: headerRoot.demoBadge
                font: Theme.captionUpper
                color: Theme.textSecondary
                Accessible.name: text
            }
        }

        IconToolButton {
            iconName: "layout-grid"
            ToolTip.visible: hovered
            ToolTip.text: qsTr("Показать или скрыть панель генерации")
            activeFocusOnTab: true
            checked: UiController.rightPanelVisible
            checkable: true
            Accessible.name: ToolTip.text
            onClicked: UiController.rightPanelVisible = !UiController.rightPanelVisible
        }

        Rectangle {
            Layout.preferredWidth: 1
            Layout.preferredHeight: 16
            Layout.leftMargin: Theme.spacingTiny
            Layout.rightMargin: Theme.spacingTiny
            color: Theme.divider
        }

        IconToolButton {
            iconName: Theme.dark ? "sun" : "moon"
            ToolTip.visible: hovered
            ToolTip.text: Theme.dark ? qsTr("Светлая тема") : qsTr("Тёмная тема")
            activeFocusOnTab: true
            Accessible.name: ToolTip.text
            onClicked: UiController.toggleDarkLight()
        }

        IconToolButton {
            iconName: "settings"
            ToolTip.visible: hovered
            ToolTip.text: qsTr("Настройки…")
            activeFocusOnTab: true
            Accessible.name: ToolTip.text
            onClicked: headerRoot.openSettingsRequested()
        }
    }
}
