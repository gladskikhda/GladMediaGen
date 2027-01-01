pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import GladMediaGen

import GladUI

Dialog {
    id: dialogRoot

    parent: Overlay.overlay
    title: qsTr("Удалить запись из истории?")
    modal: true
    standardButtons: Dialog.NoButton
    closePolicy: Popup.CloseOnEscape
    width: Math.min(500, Overlay.overlay ? Overlay.overlay.width - 40 : 500)
    x: parent ? Math.round((parent.width - width) / 2) : 0
    y: parent ? Math.round((parent.height - height) / 2) : 0
    padding: 0

    property string targetRequestId: ""
    property string targetPromptPreview: ""
    property int targetOutputCount: 0
    property string targetPath: ""
    property string targetFormattedSize: ""
    property bool targetBlocked: false
    property string targetBlockReason: ""

    signal confirmed(string requestId)

    function openFor(info) {
        targetRequestId = info.requestId !== undefined ? info.requestId : ""
        targetPromptPreview = info.promptPreview !== undefined ? info.promptPreview : ""
        targetOutputCount = info.outputCount !== undefined ? info.outputCount : 0
        targetPath = info.path !== undefined ? info.path : ""
        targetFormattedSize = info.formattedSize !== undefined ? info.formattedSize : ""
        targetBlocked = info.blocked === true
        targetBlockReason = info.blockReason !== undefined ? info.blockReason : ""
        open()
    }

    onOpened: {
        // R10: Cancel is always focused by default.
        cancelButton.forceActiveFocus()
    }

    background: Rectangle {
        color: Theme.cardSurface
        border.color: Theme.border
        border.width: 1
        radius: Theme.dialogRadius
    }

    header: Item {
        implicitHeight: headerLabel.implicitHeight + Theme.spacingLarge * 1.5
        GladLabel {
            id: headerLabel
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.leftMargin: Theme.spacingLarge
            anchors.rightMargin: Theme.spacingLarge
            text: dialogRoot.title
            font: Theme.body
            color: Theme.textPrimary
        }
    }

    contentItem: ColumnLayout {
        spacing: Theme.spacing

        ColumnLayout {
            Layout.fillWidth: true
            Layout.leftMargin: Theme.spacingLarge
            Layout.rightMargin: Theme.spacingLarge
            spacing: Theme.spacingSmall

            GladLabel {
                Layout.fillWidth: true
                visible: dialogRoot.targetPromptPreview.length > 0
                text: dialogRoot.targetPromptPreview
                font: Theme.body
                color: Theme.textPrimary
                wrapMode: Text.Wrap
            }

            GladLabel {
                Layout.fillWidth: true
                text: qsTr("Путь: %1").arg(dialogRoot.targetPath)
                font: Theme.monoSmall
                color: Theme.textSecondary
                wrapMode: Text.WrapAnywhere
                Accessible.name: text
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.spacingLarge

                GladLabel {
                    text: qsTr("Результатов: %1").arg(dialogRoot.targetOutputCount)
                    font: Theme.bodySmall
                    color: Theme.textSecondary
                }

                GladLabel {
                    text: qsTr("Размер: %1").arg(dialogRoot.targetFormattedSize)
                    font: Theme.bodySmall
                    color: Theme.textSecondary
                }
            }

            GladLabel {
                Layout.fillWidth: true
                text: qsTr("Папка записи будет перемещена в системную корзину. При отказе корзины безвозвратное удаление не выполняется. Прикреплённые референсы чата не затрагиваются.")
                font: Theme.caption
                color: Theme.textMuted
                wrapMode: Text.WordWrap
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.topMargin: Theme.spacingSmall
                visible: dialogRoot.targetBlocked
                color: Theme.warningBg
                radius: Theme.radius
                implicitHeight: blockColumn.implicitHeight + Theme.spacing * 2

                ColumnLayout {
                    id: blockColumn
                    anchors.fill: parent
                    anchors.margins: Theme.spacing
                    spacing: Theme.spacingTiny

                    GladLabel {
                        Layout.fillWidth: true
                        text: qsTr("Удаление заблокировано")
                        font: Theme.bodySmall
                        color: Theme.error
                    }

                    GladLabel {
                        Layout.fillWidth: true
                        text: dialogRoot.targetBlockReason
                        font: Theme.caption
                        color: Theme.textPrimary
                        wrapMode: Text.WordWrap
                    }
                }
            }
        }
    }

    footer: Item {
        implicitHeight: footerRow.implicitHeight + Theme.spacingLarge

        RowLayout {
            id: footerRow
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.leftMargin: Theme.spacingLarge
            anchors.rightMargin: Theme.spacingLarge
            anchors.bottomMargin: Theme.spacing
            spacing: Theme.spacing

            Item { Layout.fillWidth: true }

            GladButton {
                id: cancelButton
                text: qsTr("Отмена")
                activeFocusOnTab: true
                Accessible.name: text
                onClicked: dialogRoot.close()
            }

            GladButton {
                text: qsTr("Переместить в корзину")
                enabled: !dialogRoot.targetBlocked
                activeFocusOnTab: true
                Accessible.name: text
                onClicked: {
                    const idToTrash = dialogRoot.targetRequestId
                    dialogRoot.close()
                    dialogRoot.confirmed(idToTrash)
                }
            }
        }
    }
}
