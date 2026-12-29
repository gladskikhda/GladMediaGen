pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import GladMediaGen

import "../Common"

// Zoom/pan logic adapted from GladOCR@d3c9d4fdba4748b512d29a958222168f8eacbb95 (src/qml/MainWindow/ImagePreview.qml).
Dialog {
    id: viewerRoot

    modal: true
    standardButtons: Dialog.NoButton
    closePolicy: Popup.CloseOnEscape
    width: Overlay.overlay ? Math.min(960, Overlay.overlay.width - 48) : 820
    height: Overlay.overlay ? Math.min(720, Overlay.overlay.height - 48) : 620
    x: Overlay.overlay ? (Overlay.overlay.width - width) / 2 : 0
    y: Overlay.overlay ? (Overlay.overlay.height - height) / 2 : 0
    padding: 0

    property string imageUrl: ""
    property string absPath: ""
    property string outputId: ""
    property string titleText: qsTr("Просмотр изображения")
    property real zoom: 1.0
    readonly property real minZoom: 0.25
    readonly property real maxZoom: 8.0
    property real panX: 0.0
    property real panY: 0.0

    signal exportRequested(string outputId)
    signal revealRequested(string absPath)

    function openOutput(outputObj) {
        outputId = outputObj.id !== undefined ? outputObj.id : ""
        absPath = outputObj.absPath !== undefined ? outputObj.absPath : ""
        imageUrl = outputObj.fileUrl !== undefined ? outputObj.fileUrl : ""
        titleText = outputObj.relPath !== undefined ? outputObj.relPath : qsTr("Просмотр изображения")
        resetView()
        open()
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

    background: Rectangle {
        color: Theme.cardSurface
        border.color: Theme.border
        border.width: 1
        radius: Theme.dialogRadius
    }

    header: RowLayout {
        spacing: Theme.spacingSmall
        implicitHeight: 40

        LLOLabel {
            Layout.fillWidth: true
            Layout.leftMargin: Theme.spacingMedium
            text: viewerRoot.titleText
            font: Theme.bodySmall
            color: Theme.textPrimary
            elide: Text.ElideMiddle
        }

        LLOButton {
            subtle: true
            text: "−"
            activeFocusOnTab: true
            Accessible.name: qsTr("Уменьшить масштаб")
            onClicked: viewerRoot.adjustZoom(0.8)
        }
        LLOLabel {
            text: Math.round(viewerRoot.zoom * 100) + "%"
            font: Theme.caption
            color: Theme.textSecondary
        }
        LLOButton {
            subtle: true
            text: "+"
            activeFocusOnTab: true
            Accessible.name: qsTr("Увеличить масштаб")
            onClicked: viewerRoot.adjustZoom(1.25)
        }
        LLOButton {
            subtle: true
            text: qsTr("Вписать")
            activeFocusOnTab: true
            Accessible.name: qsTr("Вписать изображение в окно")
            onClicked: viewerRoot.resetView()
        }
        IconToolButton {
            Layout.rightMargin: Theme.spacingSmall
            iconName: "x"
            ToolTip.visible: hovered
            ToolTip.text: qsTr("Закрыть")
            activeFocusOnTab: true
            Accessible.name: ToolTip.text
            onClicked: viewerRoot.close()
        }
    }

    contentItem: Item {
        id: viewport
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

    footer: RowLayout {
        spacing: Theme.spacingSmall
        implicitHeight: 44

        LLOButton {
            Layout.leftMargin: Theme.spacingMedium
            subtle: true
            text: qsTr("Показать в папке")
            activeFocusOnTab: true
            Accessible.name: text
            onClicked: viewerRoot.revealRequested(viewerRoot.absPath)
        }
        LLOButton {
            subtle: true
            text: qsTr("Сохранить как…")
            activeFocusOnTab: true
            Accessible.name: text
            onClicked: viewerRoot.exportRequested(viewerRoot.outputId)
        }
        Item { Layout.fillWidth: true }
        LLOButton {
            Layout.rightMargin: Theme.spacingMedium
            text: qsTr("Закрыть")
            activeFocusOnTab: true
            Accessible.name: text
            onClicked: viewerRoot.close()
        }
    }
}
