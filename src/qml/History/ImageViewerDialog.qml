pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import GladMediaGen

import GladUI

// Independent preview window (gvg01); zoom/pan logic adapted from GladOCR@d3c9d4fdba4748b512d29a958222168f8eacbb95.
Window {
    id: viewerRoot

    visible: false
    title: viewerRoot.titleText
    width: 720
    height: 540
    minimumWidth: 360
    minimumHeight: 280
    color: Theme.cardSurface

    property string imageUrl: ""
    property string absPath: ""
    property string outputId: ""
    property string titleText: qsTr("Просмотр изображения")
    property real zoom: 1.0
    readonly property real minZoom: 0.25
    readonly property real maxZoom: 8.0
    property real panX: 0.0
    property real panY: 0.0
    property bool _placedOnce: false

    signal exportRequested(string outputId)
    signal revealRequested(string absPath)

    function openOutput(outputObj) {
        outputId = outputObj.id !== undefined ? outputObj.id : ""
        absPath = outputObj.absPath !== undefined ? outputObj.absPath : ""
        imageUrl = outputObj.fileUrl !== undefined ? outputObj.fileUrl : ""
        titleText = outputObj.relPath !== undefined ? outputObj.relPath : qsTr("Просмотр изображения")
        resetView()
        if (!viewerRoot._placedOnce) {
            const rect = WindowPlacement.firstStart(viewerRoot, 720, 540)
            if (rect.width > 0 && rect.height > 0) {
                viewerRoot.x = rect.x
                viewerRoot.y = rect.y
                viewerRoot.width = rect.width
                viewerRoot.height = rect.height
            }
            viewerRoot._placedOnce = true
        }
        viewerRoot.show()
        viewerRoot.raise()
        viewerRoot.requestActivate()
    }

    function resetView() {
        zoom = 1.0
        panX = 0.0
        panY = 0.0
    }

    function clampPan() {
        const w = viewport.width
        const h = viewport.height
        const pw = fullImage.paintedWidth * viewerRoot.zoom
        const ph = fullImage.paintedHeight * viewerRoot.zoom
        const baseLeft = (w - pw) / 2
        const baseTop = (h - ph) / 2
        const minX = Math.min(0, w - pw) - baseLeft
        const maxX = Math.max(0, w - pw) - baseLeft
        const minY = Math.min(0, h - ph) - baseTop
        const maxY = Math.max(0, h - ph) - baseTop
        viewerRoot.panX = Math.max(minX, Math.min(maxX, viewerRoot.panX))
        viewerRoot.panY = Math.max(minY, Math.min(maxY, viewerRoot.panY))
    }

    function adjustZoom(factor) {
        viewerRoot.zoom = Math.max(viewerRoot.minZoom, Math.min(viewerRoot.maxZoom, viewerRoot.zoom * factor))
        clampPan()
    }

    Shortcut {
        sequences: [StandardKey.Cancel]
        enabled: viewerRoot.visible
        onActivated: viewerRoot.close()
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Top toolbar
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: Theme.panelMenuHeight + Theme.spacingSmall
            color: Theme.panelHeaderBg

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: Theme.spacingMedium
                anchors.rightMargin: Theme.spacingMedium
                spacing: Theme.spacingSmall

                GladLabel {
                    Layout.fillWidth: true
                    text: viewerRoot.titleText
                    font: Theme.bodySmall
                    color: Theme.textPrimary
                    wrapMode: Text.NoWrap
                    elide: Text.ElideMiddle
                }

                GladButton {
                    implicitWidth: Theme.controlHeight
                    implicitHeight: Theme.controlHeight
                    text: "−"
                    activeFocusOnTab: true
                    Accessible.name: qsTr("Уменьшить масштаб")
                    onClicked: viewerRoot.adjustZoom(0.8)
                }
                GladLabel {
                    Layout.preferredWidth: 46
                    horizontalAlignment: Text.AlignHCenter
                    text: Math.round(viewerRoot.zoom * 100) + "%"
                    font: Theme.caption
                    color: Theme.textSecondary
                }
                GladButton {
                    implicitWidth: Theme.controlHeight
                    implicitHeight: Theme.controlHeight
                    text: "+"
                    activeFocusOnTab: true
                    Accessible.name: qsTr("Увеличить масштаб")
                    onClicked: viewerRoot.adjustZoom(1.25)
                }
                GladButton {
                    implicitHeight: Theme.controlHeight
                    leftPadding: Theme.spacingMedium
                    rightPadding: Theme.spacingMedium
                    text: qsTr("Вписать")
                    activeFocusOnTab: true
                    Accessible.name: qsTr("Вписать изображение в окно")
                    onClicked: viewerRoot.resetView()
                }
            }

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 1
                color: Theme.divider
            }
        }

        // Viewport
        Item {
            id: viewport
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true

            Rectangle {
                anchors.fill: parent
                color: Theme.surfaceSunken
            }

            Image {
                id: fullImage
                anchors.centerIn: parent
                width: viewport.width
                height: viewport.height
                fillMode: Image.PreserveAspectFit
                source: viewerRoot.imageUrl
                asynchronous: true
                scale: viewerRoot.zoom
                transform: Translate {
                    x: viewerRoot.panX
                    y: viewerRoot.panY
                }
            }

            MouseArea {
                anchors.fill: parent
                property real lastX: 0
                property real lastY: 0
                onPressed: (mouse) => {
                    lastX = mouse.x
                    lastY = mouse.y
                }
                onPositionChanged: (mouse) => {
                    if (!(pressedButtons & Qt.LeftButton))
                        return
                    viewerRoot.panX += mouse.x - lastX
                    viewerRoot.panY += mouse.y - lastY
                    lastX = mouse.x
                    lastY = mouse.y
                    viewerRoot.clampPan()
                }
                onWheel: (wheel) => {
                    const factor = wheel.angleDelta.y > 0 ? 1.15 : 0.87
                    viewerRoot.adjustZoom(factor)
                    wheel.accepted = true
                }
                onDoubleClicked: viewerRoot.resetView()
            }
        }

        // Footer
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 44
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
                spacing: Theme.spacing

                GladButton {
                    implicitHeight: Theme.controlHeight
                    leftPadding: Theme.spacingMedium
                    rightPadding: Theme.spacingMedium
                    text: qsTr("Показать в папке")
                    activeFocusOnTab: true
                    Accessible.name: text
                    onClicked: viewerRoot.revealRequested(viewerRoot.absPath)
                }
                GladButton {
                    implicitHeight: Theme.controlHeight
                    leftPadding: Theme.spacingMedium
                    rightPadding: Theme.spacingMedium
                    text: qsTr("Сохранить как…")
                    activeFocusOnTab: true
                    Accessible.name: text
                    onClicked: viewerRoot.exportRequested(viewerRoot.outputId)
                }
                Item { Layout.fillWidth: true }
                GladButton {
                    implicitHeight: Theme.controlHeight
                    leftPadding: Theme.spacingLarge
                    rightPadding: Theme.spacingLarge
                    emphasis: true
                    text: qsTr("Закрыть")
                    activeFocusOnTab: true
                    Accessible.name: text
                    onClicked: viewerRoot.close()
                }
            }
        }
    }
}
