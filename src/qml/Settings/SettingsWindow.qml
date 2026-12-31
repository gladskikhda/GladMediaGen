pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import GladMediaGen

import "../Common"

Window {
    id: settingsWin

    title: qsTr("Настройки — GladMediaGen")
    width: 880
    height: 640
    minimumWidth: 740
    minimumHeight: 520
    color: Theme.surface
    visible: false

    readonly property var sectionList: [
        { id: "providers", title: qsTr("Провайдеры"), icon: "server" },
        { id: "models", title: qsTr("Модели"), icon: "box" },
        { id: "interface", title: qsTr("Интерфейс"), icon: "monitor" }
    ]

    function showAndRaise() {
        show()
        raise()
        requestActivate()
    }

    Shortcut {
        sequences: [StandardKey.Cancel]
        enabled: settingsWin.visible
        onActivated: settingsWin.close()
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            SettingsSurface {
                Layout.preferredWidth: 192
                Layout.fillHeight: true

                SettingsSectionNav {
                    id: sectionNav
                    anchors.fill: parent
                    anchors.margins: Theme.spacingMedium
                    sections: settingsWin.sectionList
                }
            }

            Rectangle {
                Layout.preferredWidth: 1
                Layout.fillHeight: true
                color: Theme.divider
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.margins: Theme.spacingLarge
                spacing: Theme.spacingMedium

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Theme.spacing

                    LLOLabel {
                        Layout.fillWidth: true
                        text: sectionNav.currentSectionTitle
                        font.pixelSize: Theme.subheadingSize
                        font.bold: true
                        color: Theme.textPrimary
                        wrapMode: Text.NoWrap
                        elide: Text.ElideRight
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 1
                        color: Theme.divider
                    }
                }

                // Catalog status strip
                Rectangle {
                    Layout.fillWidth: true
                    visible: Catalog.lastError.length > 0 || Catalog.lastNotice.length > 0
                    color: Catalog.lastError.length > 0 ? Theme.warningBg : Theme.surfaceSunken
                    radius: Theme.radius
                    implicitHeight: statusRow.implicitHeight + Theme.spacingSmall * 2

                    RowLayout {
                        id: statusRow
                        anchors.fill: parent
                        anchors.margins: Theme.spacingSmall
                        spacing: Theme.spacingSmall

                        LLOLabel {
                            Layout.fillWidth: true
                            text: Catalog.lastError.length > 0 ? Catalog.lastError : Catalog.lastNotice
                            font: Theme.caption
                            color: Catalog.lastError.length > 0 ? Theme.error : Theme.textSecondary
                            wrapMode: Text.WordWrap
                        }
                        IconToolButton {
                            iconName: "x"
                            iconSize: Theme.iconSizeSmall
                            implicitHeight: 20
                            ToolTip.visible: hovered
                            ToolTip.text: qsTr("Скрыть сообщение")
                            Accessible.name: ToolTip.text
                            onClicked: Catalog.clearMessages()
                        }
                    }
                }

                StackLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    currentIndex: sectionNav.currentIndex

                    ProvidersSection {}
                    ModelsSection {}
                    InterfaceSection {}
                }
            }
        }

        SettingsFooter {
            Layout.fillWidth: true

            Item { Layout.fillWidth: true }

            LLOButton {
                implicitHeight: Theme.controlHeight
                leftPadding: Theme.spacingLarge
                rightPadding: Theme.spacingLarge
                text: qsTr("Закрыть")
                activeFocusOnTab: true
                Accessible.name: qsTr("Закрыть окно настроек")
                onClicked: settingsWin.close()
            }
        }
    }
}
