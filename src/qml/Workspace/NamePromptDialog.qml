pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import GladMediaGen

import "../Common"

Dialog {
    id: dialogRoot

    parent: Overlay.overlay
    modal: true
    standardButtons: Dialog.NoButton
    closePolicy: Popup.CloseOnEscape
    width: Math.min(420, parent ? parent.width - 40 : 420)
    x: parent ? Math.round((parent.width - width) / 2) : 0
    y: parent ? Math.round((parent.height - height) / 2) : 0
    padding: 0

    property string dialogTitle: ""
    property string placeholderText: ""
    property string acceptLabel: qsTr("Сохранить")
    property string initialValue: ""

    signal submitted(string value)

    function openWith(titleText, placeholder, acceptText, initial) {
        dialogTitle = titleText
        placeholderText = placeholder
        acceptLabel = acceptText
        initialValue = initial
        nameField.text = initial
        open()
        nameField.forceActiveFocus()
        nameField.selectAll()
    }

    function submit() {
        const trimmed = nameField.text.trim()
        if (trimmed.length === 0)
            return
        dialogRoot.close()
        dialogRoot.submitted(trimmed)
    }

    background: Rectangle {
        color: Theme.cardSurface
        border.color: Theme.border
        border.width: 1
        radius: Theme.dialogRadius
    }

    header: Item {
        implicitHeight: headerLabel.implicitHeight + Theme.spacingLarge * 1.5
        LLOLabel {
            id: headerLabel
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.leftMargin: Theme.spacingLarge
            anchors.rightMargin: Theme.spacingLarge
            text: dialogRoot.dialogTitle
            font: Theme.body
            color: Theme.textPrimary
        }
    }

    contentItem: ColumnLayout {
        spacing: Theme.spacingSmall

        TextField {
            id: nameField
            Layout.fillWidth: true
            Layout.leftMargin: Theme.spacingLarge
            Layout.rightMargin: Theme.spacingLarge
            implicitHeight: Theme.controlHeight
            leftPadding: Theme.spacing
            rightPadding: Theme.spacing
            placeholderText: dialogRoot.placeholderText
            font: Theme.body
            color: Theme.textPrimary
            activeFocusOnTab: true
            Accessible.name: dialogRoot.dialogTitle
            Keys.onReturnPressed: dialogRoot.submit()
            Keys.onEnterPressed: dialogRoot.submit()
            background: Rectangle {
                radius: Theme.controlRadius
                color: Theme.surfaceAlt
                border.color: nameField.activeFocus ? Theme.cardAccent : Theme.border
                border.width: 1
            }
        }
    }

    footer: DialogButtons {
        cancelText: qsTr("Отмена")
        acceptText: dialogRoot.acceptLabel
        acceptEnabled: nameField.text.trim().length > 0
        onRejected: dialogRoot.close()
        onAccepted: dialogRoot.submit()
    }
}
