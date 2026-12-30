pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

import GladMediaGen

import "../Common"

Item {
    id: barRoot

    property string _pendingRole: "first_frame"

    implicitHeight: rowLayout.implicitHeight

    RowLayout {
        id: rowLayout
        anchors.fill: parent
        spacing: Theme.spacingSmall

        FrameSlotCard {
            Layout.fillWidth: true
            slotNumber: "1"
            slotTitle: qsTr("Первый кадр")
            roleName: "first_frame"
            attachment: Composer.firstFrameAttachment
            onBrowseRequested: (r) => {
                barRoot._pendingRole = r
                slotFileDialog.open()
            }
            onFileDropped: (r, url) => Composer.attachFileToFrameSlot(r, url)
            onClearRequested: (r) => Composer.clearFrameSlot(r)
        }

        IconToolButton {
            Layout.alignment: Qt.AlignVCenter
            Layout.topMargin: 18
            iconName: "arrow-left-right"
            iconSize: Theme.iconSizeMedium
            enabled: Composer.firstFrameAttachment.assetId !== undefined
                     || Composer.lastFrameAttachment.assetId !== undefined
            ToolTip.visible: hovered
            ToolTip.text: qsTr("Поменять кадры местами")
            activeFocusOnTab: true
            Accessible.name: ToolTip.text
            onClicked: Composer.swapFrameSlots()
        }

        FrameSlotCard {
            Layout.fillWidth: true
            slotNumber: "2"
            slotTitle: qsTr("Последний кадр")
            roleName: "last_frame"
            attachment: Composer.lastFrameAttachment
            onBrowseRequested: (r) => {
                barRoot._pendingRole = r
                slotFileDialog.open()
            }
            onFileDropped: (r, url) => Composer.attachFileToFrameSlot(r, url)
            onClearRequested: (r) => Composer.clearFrameSlot(r)
        }
    }

    component FrameSlotCard: ColumnLayout {
        id: slotRoot

        property string slotNumber: "1"
        property string slotTitle: ""
        property string roleName: "first_frame"
        property var attachment: ({})

        readonly property bool filled: slotRoot.attachment !== undefined
                                       && slotRoot.attachment !== null
                                       && slotRoot.attachment.assetId !== undefined
                                       && String(slotRoot.attachment.assetId).length > 0

        signal browseRequested(string role)
        signal fileDropped(string role, string url)
        signal clearRequested(string role)

        spacing: Theme.spacingTiny

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingSmall

            Rectangle {
                implicitWidth: 18
                implicitHeight: 18
                radius: Theme.controlRadius
                color: Theme.surfaceSunken

                LLOLabel {
                    anchors.centerIn: parent
                    text: slotRoot.slotNumber
                    font: Theme.caption
                    color: Theme.textSecondary
                }
            }

            LLOLabel {
                Layout.fillWidth: true
                text: slotRoot.slotTitle
                font: Theme.caption
                color: Theme.textPrimary
                elide: Text.ElideRight
            }
        }

        Rectangle {
            id: zone
            Layout.fillWidth: true
            Layout.preferredHeight: 84
            radius: Theme.radius
            color: slotDrop.containsDrag ? Theme.cardAccentBg
                   : (slotHover.hovered ? Theme.selected : Theme.surfaceSunken)
            border.width: slotDrop.containsDrag ? 1 : (slotRoot.filled ? 0 : 1)
            border.color: slotDrop.containsDrag ? Theme.cardAccent : Theme.divider
            clip: true

            HoverHandler {
                id: slotHover
            }

            DropArea {
                id: slotDrop
                anchors.fill: parent
                keys: ["text/uri-list"]
                onDropped: (drop) => {
                    if (drop.hasUrls && drop.urls.length > 0) {
                        slotRoot.fileDropped(slotRoot.roleName, drop.urls[0].toString())
                        drop.acceptProposedAction()
                    }
                }
            }

            // Filled image preview
            Image {
                anchors.fill: parent
                visible: slotRoot.filled && slotRoot.attachment.thumbnailUrl !== undefined
                         && String(slotRoot.attachment.thumbnailUrl).length > 0
                source: slotRoot.filled && slotRoot.attachment.thumbnailUrl !== undefined
                        ? String(slotRoot.attachment.thumbnailUrl) : ""
                sourceSize.width: 320
                sourceSize.height: 180
                fillMode: Image.PreserveAspectCrop
                asynchronous: true
            }

            // Empty placeholder
            ColumnLayout {
                anchors.centerIn: parent
                visible: !slotRoot.filled
                spacing: Theme.spacingTiny

                Icon {
                    Layout.alignment: Qt.AlignHCenter
                    name: "plus"
                    size: Theme.iconSizeLarge
                    color: Theme.textSecondary
                }

                LLOLabel {
                    Layout.alignment: Qt.AlignHCenter
                    text: qsTr("Добавьте изображение")
                    font: Theme.caption
                    color: Theme.textSecondary
                }
            }

            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Выбрать изображение: %1").arg(slotRoot.slotTitle)
                onClicked: slotRoot.browseRequested(slotRoot.roleName)
            }

            ToolButton {
                id: clearBtn
                visible: slotRoot.filled
                anchors.top: parent.top
                anchors.right: parent.right
                anchors.margins: Theme.spacingSmall
                width: 20
                height: 20
                padding: 0
                hoverEnabled: true
                activeFocusOnTab: true
                Accessible.name: qsTr("Убрать %1").arg(slotRoot.slotTitle)
                onClicked: slotRoot.clearRequested(slotRoot.roleName)
                background: Rectangle {
                    radius: 10
                    color: clearBtn.hovered ? Theme.error : Theme.cardSurface
                    opacity: 0.92
                }
                contentItem: Icon {
                    anchors.centerIn: parent
                    name: "x"
                    size: 11
                    color: clearBtn.hovered ? Theme.cardSurface : Theme.textPrimary
                }
            }
        }
    }

    FileDialog {
        id: slotFileDialog
        title: qsTr("Выберите изображение для кадра")
        fileMode: FileDialog.OpenFile
        nameFilters: [qsTr("Изображения (*.png *.jpg *.jpeg *.webp *.bmp *.gif)")]
        onAccepted: {
            barRoot.filePicked(barRoot._pendingRole, selectedFile.toString())
        }
    }

    function filePicked(role, url) {
        Composer.attachFileToFrameSlot(role, url)
    }
}
