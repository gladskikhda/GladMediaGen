pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import GladMediaGen

import "../Common"

ColumnLayout {
    spacing: Theme.spacing

    LLOLabel {
        text: qsTr("Тема оформления")
        font: Theme.bodySmall
        color: Theme.textSecondary
    }

    LLORadioButton {
        text: qsTr("Системная")
        checked: UiController.mode === UiController.System
        activeFocusOnTab: true
        Accessible.name: text
        onClicked: UiController.mode = UiController.System
    }
    LLORadioButton {
        text: qsTr("Светлая")
        checked: UiController.mode === UiController.Light
        activeFocusOnTab: true
        Accessible.name: text
        onClicked: UiController.mode = UiController.Light
    }
    LLORadioButton {
        text: qsTr("Тёмная")
        checked: UiController.mode === UiController.Dark
        activeFocusOnTab: true
        Accessible.name: text
        onClicked: UiController.mode = UiController.Dark
    }

    LLOLabel {
        Layout.topMargin: Theme.spacingMedium
        text: qsTr("Панели рабочего места")
        font: Theme.bodySmall
        color: Theme.textSecondary
    }

    LLOCheckBox {
        text: qsTr("Показывать панель проектов")
        checked: UiController.leftPanelVisible
        activeFocusOnTab: true
        Accessible.name: text
        onToggled: UiController.leftPanelVisible = checked
    }
    LLOCheckBox {
        text: qsTr("Показывать панель генерации")
        checked: UiController.rightPanelVisible
        activeFocusOnTab: true
        Accessible.name: text
        onToggled: UiController.rightPanelVisible = checked
    }

    LLOButton {
        Layout.topMargin: Theme.spacingSmall
        subtle: true
        text: qsTr("Сбросить расположение панелей")
        activeFocusOnTab: true
        Accessible.name: text
        onClicked: UiController.resetLayout()
    }

    Item { Layout.fillHeight: true }
}
