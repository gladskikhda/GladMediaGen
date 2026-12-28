pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import GladMediaGen

ApplicationWindow {
    id: root

    width: 1200
    height: 760
    minimumWidth: 880
    minimumHeight: 520
    visible: true
    title: AppShell.applicationTitle

    ColumnLayout {
        anchors.centerIn: parent
        spacing: 12

        Label {
            Layout.alignment: Qt.AlignHCenter
            text: AppShell.applicationTitle
            Accessible.name: text
            font.pixelSize: 24
        }

        Label {
            Layout.alignment: Qt.AlignHCenter
            text: AppShell.statusText
            Accessible.name: text
        }
    }
}
