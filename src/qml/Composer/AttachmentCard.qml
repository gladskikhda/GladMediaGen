pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import GladMediaGen

import "../Common"

Rectangle {
    id: cardRoot

    property string tag: ""
    property string assetId: ""
    property string kind: "image"
    property string role: "reference"
    property string originalName: ""
    property string formattedSize: ""
    property string formattedDuration: ""
    property string tooltipText: ""
    property string thumbnailUrl: ""
    property bool missing: false

    signal tagClicked(string tag)
    signal removeClicked(string tag)
    signal roleChangeRequested(string tag, string role)

    width: 94
    height: 76
    radius: Theme.radius
    color: cardHover.hovered ? Theme.selected : Theme.surfaceSunken
    border.width: cardRoot.missing ? 1 : 0
    border.color: Theme.error

    HoverHandler {
        id: cardHover
    }

    ToolTip.visible: cardHover.hovered && cardRoot.tooltipText.length > 0
    ToolTip.text: cardRoot.tooltipText
    ToolTip.delay: 350

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.spacingTiny
        spacing: 2

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            Image {
                anchors.fill: parent
                visible: !cardRoot.missing && cardRoot.thumbnailUrl.length > 0
                source: cardRoot.thumbnailUrl
                fillMode: Image.PreserveAspectCrop
                asynchronous: true
                cache: true
            }

            Icon {
                anchors.centerIn: parent
                visible: cardRoot.missing || cardRoot.thumbnailUrl.length === 0
                name: cardRoot.kind === "video" ? "play"
                      : (cardRoot.kind === "audio" ? "zap" : "image")
                size: Theme.iconSizeLarge
                color: cardRoot.missing ? Theme.error : Theme.textSecondary
            }

            // Remove button
            ToolButton {
                id: removeBtn
                anchors.top: parent.top
                anchors.right: parent.right
                anchors.margins: 1
                width: 18
                height: 18
                padding: 0
                hoverEnabled: true
                activeFocusOnTab: true
                Accessible.name: qsTr("Убрать вложение %1").arg(cardRoot.tag)
                onClicked: cardRoot.removeClicked(cardRoot.tag)
                background: Rectangle {
                    radius: 9
                    color: removeBtn.hovered ? Theme.error : Theme.cardSurface
                    opacity: 0.9
                }
                contentItem: Icon {
                    anchors.centerIn: parent
                    name: "x"
                    size: 10
                    color: removeBtn.hovered ? Theme.cardSurface : Theme.textPrimary
                }
            }

            // Explicit First / Last frame role chip for images (R05)
            ToolButton {
                id: roleBtn
                visible: cardRoot.kind === "image" && !cardRoot.missing
                anchors.bottom: parent.bottom
                anchors.left: parent.left
                anchors.margins: 1
                height: 16
                leftPadding: 4
                rightPadding: 4
                topPadding: 0
                bottomPadding: 0
                hoverEnabled: true
                activeFocusOnTab: true
                ToolTip.visible: hovered
                ToolTip.text: qsTr("Явная роль кадра: Обычный / Первый / Последний")
                Accessible.name: qsTr("Роль вложения %1: %2").arg(cardRoot.tag).arg(text)
                text: cardRoot.role === "first_frame" ? qsTr("1-й")
                      : (cardRoot.role === "last_frame" ? qsTr("Посл.") : qsTr("Ref"))
                font: Theme.caption
                onClicked: {
                    const nextRole = cardRoot.role === "reference" ? "first_frame"
                                     : (cardRoot.role === "first_frame" ? "last_frame" : "reference")
                    cardRoot.roleChangeRequested(cardRoot.tag, nextRole)
                }
                background: Rectangle {
                    radius: Theme.controlRadius
                    color: cardRoot.role === "reference" ? Theme.cardSurface : Theme.cardAccentBg
                    opacity: 0.92
                }
                contentItem: Text {
                    text: roleBtn.text
                    font: roleBtn.font
                    color: cardRoot.role === "reference" ? Theme.textSecondary : Theme.cardAccent
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
            }
        }

        ToolButton {
            id: tagBtn
            Layout.fillWidth: true
            implicitHeight: 18
            padding: 0
            hoverEnabled: true
            activeFocusOnTab: true
            Accessible.name: qsTr("Вставить тег %1").arg(cardRoot.tag)
            text: cardRoot.tag
            font: Theme.monoSmall
            onClicked: cardRoot.tagClicked(cardRoot.tag)
            background: Rectangle {
                radius: Theme.controlRadius
                color: tagBtn.hovered ? Theme.cardAccentBg : "transparent"
            }
            contentItem: Text {
                text: tagBtn.text
                font: tagBtn.font
                color: cardRoot.missing ? Theme.error : Theme.cardAccent
                elide: Text.ElideRight
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
        }
    }
}
