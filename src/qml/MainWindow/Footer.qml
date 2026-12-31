pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import GladMediaGen

import "../Common"

Rectangle {
    id: footerRoot

    property string chatPath: qsTr("Нет выбранного чата")
    property int activeJobCount: 0
    property string draftState: qsTr("Черновик готов")

    implicitHeight: Theme.rowHeightCompact
    color: Theme.panelHeaderBg

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: 1
        color: Theme.divider
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: Theme.spacingMedium
        anchors.rightMargin: Theme.spacingMedium
        spacing: Theme.spacingMedium

        LLOLabel {
            Layout.fillWidth: true
            text: footerRoot.chatPath
            font: Theme.caption
            color: Theme.textSecondary
            wrapMode: Text.NoWrap
            elide: Text.ElideMiddle
            Accessible.name: text
        }

        LLOLabel {
            text: qsTr("Задачи: %1").arg(footerRoot.activeJobCount)
            font: Theme.caption
            color: Theme.textSecondary
            Accessible.name: text
        }

        LLOLabel {
            text: footerRoot.draftState
            font: Theme.caption
            color: Theme.textMuted
            Accessible.name: text
        }
    }
}
