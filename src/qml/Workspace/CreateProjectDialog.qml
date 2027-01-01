pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

import GladMediaGen

import GladUI

Dialog {
    id: dialogRoot

    parent: Overlay.overlay
    title: qsTr("Создать проект")
    modal: true
    standardButtons: Dialog.NoButton
    closePolicy: Popup.CloseOnEscape
    width: Math.min(480, parent ? parent.width - 40 : 480)
    x: parent ? Math.round((parent.width - width) / 2) : 0
    y: parent ? Math.round((parent.height - height) / 2) : 0
    padding: 0

    property string parentFolder: Workspace.defaultProjectsDir

    function openDialog() {
        titleField.text = qsTr("Новый проект")
        if (parentFolder.length === 0)
            parentFolder = Workspace.defaultProjectsDir
        open()
        titleField.forceActiveFocus()
        titleField.selectAll()
    }

    function submit() {
        const trimmed = titleField.text.trim()
        if (trimmed.length === 0 || dialogRoot.parentFolder.length === 0)
            return
        if (Workspace.createProject(dialogRoot.parentFolder, trimmed))
            dialogRoot.close()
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
                text: qsTr("Название проекта")
                font: Theme.bodySmall
                color: Theme.textSecondary
            }

            TextField {
                id: titleField
                Layout.fillWidth: true
                implicitHeight: Theme.controlHeight
                leftPadding: Theme.spacing
                rightPadding: Theme.spacing
                placeholderText: qsTr("Например: Каталог")
                font: Theme.body
                color: Theme.textPrimary
                activeFocusOnTab: true
                Accessible.name: qsTr("Название проекта")
                Keys.onReturnPressed: dialogRoot.submit()
                Keys.onEnterPressed: dialogRoot.submit()
                background: Rectangle {
                    radius: Theme.controlRadius
                    color: Theme.surfaceAlt
                    border.color: titleField.activeFocus ? Theme.cardAccent : Theme.border
                    border.width: 1
                }
            }

            GladLabel {
                Layout.topMargin: Theme.spacingSmall
                text: qsTr("Родительский каталог")
                font: Theme.bodySmall
                color: Theme.textSecondary
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.spacingSmall

                TextField {
                    id: parentField
                    Layout.fillWidth: true
                    implicitHeight: Theme.controlHeight
                    leftPadding: Theme.spacing
                    rightPadding: Theme.spacing
                    text: dialogRoot.parentFolder
                    readOnly: true
                    font: Theme.monoSmall
                    color: Theme.textSecondary
                    Accessible.name: qsTr("Путь к родительскому каталогу")
                    background: Rectangle {
                        radius: Theme.controlRadius
                        color: Theme.surfaceSunken
                        border.color: Theme.divider
                        border.width: 1
                    }
                }

                GladButton {
                    text: qsTr("Обзор…")
                    activeFocusOnTab: true
                    Accessible.name: qsTr("Выбрать родительский каталог")
                    onClicked: folderDialog.open()
                }
            }

            GladLabel {
                Layout.fillWidth: true
                Layout.topMargin: Theme.spacingSmall
                text: qsTr("Будет создана новая папка:")
                font: Theme.caption
                color: Theme.textMuted
            }

            GladLabel {
                Layout.fillWidth: true
                text: Workspace.previewProjectPath(dialogRoot.parentFolder, titleField.text)
                font: Theme.monoSmall
                color: Theme.textSecondary
                wrapMode: Text.WrapAnywhere
                Accessible.name: text
            }
        }
    }

    footer: DialogButtons {
        cancelText: qsTr("Отмена")
        acceptText: qsTr("Создать")
        acceptEnabled: titleField.text.trim().length > 0 && dialogRoot.parentFolder.length > 0
        onRejected: dialogRoot.close()
        onAccepted: dialogRoot.submit()
    }

    FolderDialog {
        id: folderDialog
        title: qsTr("Выберите каталог для нового проекта")
        onAccepted: {
            const raw = selectedFolder.toString()
            if (raw.length > 0)
                dialogRoot.parentFolder = raw.startsWith("file://") ? raw : selectedFolder.toString()
        }
    }
}
