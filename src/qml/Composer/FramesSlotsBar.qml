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

    implicitHeight: 74

    RowLayout {
        id: rowLayout
        anchors.fill: parent
        spacing: Theme.spacingSmall

        FrameSlotCard {
            slotTitle: qsTr("Первый кадр")
            slotShortTitle: qsTr("Первый")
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
            slotTitle: qsTr("Последний кадр")
            slotShortTitle: qsTr("Последний")
            roleName: "last_frame"
            attachment: Composer.lastFrameAttachment
            onBrowseRequested: (r) => {
                barRoot._pendingRole = r
                slotFileDialog.open()
            }
            onFileDropped: (r, url) => Composer.attachFileToFrameSlot(r, url)
            onClearRequested: (r) => Composer.clearFrameSlot(r)
        }

        Item {
            Layout.fillWidth: true
        }
    }

    component FrameSlotCard: Rectangle {
        id: slotRoot

        property string slotTitle: ""
        property string slotShortTitle: ""
        property string roleName: "first_frame"
        property var attachment: ({})

        readonly property bool filled: slotRoot.attachment !== undefined
                                       && slotRoot.attachment !== null
                                       && slotRoot.attachment.assetId !== undefined
                                       && String(slotRoot.attachment.assetId).length > 0

        signal browseRequested(string role)
        signal fileDropped(string role, string url)
        signal clearRequested(string role)

        Layout.preferredWidth: 88
        Layout.minimumWidth: 88
        Layout.maximumWidth: 88
        Layout.preferredHeight: 74
        Layout.minimumHeight: 74
        Layout.maximumHeight: 74
        radius: Theme.radius
        color: slotDrop.containsDrag ? Theme.cardAccentBg
               : (slotHover.hovered ? Theme.selected : Theme.surfaceSunken)
        border.width: slotDrop.containsDrag ? 1 : (slotRoot.filled ? 0 : 1)
        border.color: slotDrop.containsDrag ? Theme.cardAccent : Theme.divider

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

        ToolTip.visible: slotHover.hovered
        ToolTip.text: slotRoot.filled
                      ? (slotRoot.attachment.tooltipText !== undefined && String(slotRoot.attachment.tooltipText).length > 0
                         ? String(slotRoot.attachment.tooltipText)
                         : slotRoot.slotTitle)
                      : qsTr("%1 — нажмите или перетащите изображение").arg(slotRoot.slotTitle)
        ToolTip.delay: 350

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: Theme.spacingTiny
            spacing: 2

            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true

                Image {
                    anchors.fill: parent
                    visible: slotRoot.filled && slotRoot.attachment.thumbnailUrl !== undefined
                             && String(slotRoot.attachment.thumbnailUrl).length > 0
                    source: slotRoot.filled && slotRoot.attachment.thumbnailUrl !== undefined
                            ? String(slotRoot.attachment.thumbnailUrl) : ""
                    sourceSize.width: 160
                    sourceSize.height: 120
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                }

                Icon {
                    anchors.centerIn: parent
                    visible: !slotRoot.filled
                    name: "plus"
                    size: Theme.iconSizeLarge
                    color: Theme.textSecondary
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
                    anchors.margins: 1
                    width: 18
                    height: 18
                    padding: 0
                    hoverEnabled: true
                    activeFocusOnTab: true
                    Accessible.name: qsTr("Убрать %1").arg(slotRoot.slotTitle)
                    onClicked: slotRoot.clearRequested(slotRoot.roleName)
                    background: Rectangle {
                        radius: 9
                        color: clearBtn.hovered ? Theme.error : Theme.cardSurface
                        opacity: 0.9
                    }
                    contentItem: Icon {
                        anchors.centerIn: parent
                        name: "x"
                        size: 10
                        color: clearBtn.hovered ? Theme.cardSurface : Theme.textPrimary
                    }
                }
            }

            Text {
                Layout.fillWidth: true
                Layout.preferredHeight: 18
                text: slotRoot.slotShortTitle
                font: Theme.caption
                color: Theme.textSecondary
                elide: Text.ElideRight
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
                wrapMode: Text.NoWrap
                maximumLineCount: 1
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
