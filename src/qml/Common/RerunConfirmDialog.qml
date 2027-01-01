pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls

import GladMediaGen

import GladUI
// Adapted from GladOCR@d3c9d4fdba4748b512d29a958222168f8eacbb95:
// src/qml/Common/RerunConfirmDialog.qml — adjusted to R04 semantics:
// Yes / No, default No, Esc = No.
Dialog {
    id: root

    property string prompt: qsTr("Заменить текущий черновик? Его текст и вложения будут удалены из редактора.")
    signal confirmRequested()

    parent: Overlay.overlay
    anchors.centerIn: parent
    modal: true
    width: 440
    closePolicy: Popup.CloseOnEscape
    standardButtons: Dialog.NoButton
    title: qsTr("Повторить запрос")

    onOpened: {
        noButton.forceActiveFocus()
    }

    background: Rectangle {
        color: Theme.surface
        border.color: Theme.border
        border.width: 1
        radius: Theme.dialogRadius
    }

    contentItem: GladLabel {
        text: root.prompt
        wrapMode: Text.WordWrap
        Accessible.name: text
    }

    footer: DialogButtonBox {
        background: Rectangle {
            color: "transparent"
        }

        GladButton {
            id: yesButton
            text: qsTr("Да")
            activeFocusOnTab: true
            Accessible.name: text
            onClicked: {
                root.close()
                root.confirmRequested()
            }
        }

        GladButton {
            id: noButton
            text: qsTr("Нет")
            emphasis: true
            activeFocusOnTab: true
            Accessible.name: text
            onClicked: root.reject()
        }
    }
}
