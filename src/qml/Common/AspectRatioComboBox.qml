pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import GladMediaGen

import GladUI
// Aspect-ratio selector with proportional rectangle preview and description (gvg10).
ComboBox {
    id: control

    implicitHeight: Theme.controlHeight
    font.pixelSize: Theme.bodySize
    padding: 0
    leftPadding: Theme.spacing
    rightPadding: Theme.spacing + 14

    function ratioDescription(val) {
        const key = String(val).toLowerCase()
        if (key === "16:9") return qsTr("Широкоэкранный")
        if (key === "9:16") return qsTr("Вертикальный")
        if (key === "1:1") return qsTr("Квадрат")
        if (key === "4:3") return qsTr("Классический")
        if (key === "3:4") return qsTr("Портретный")
        if (key === "21:9") return qsTr("Ультраширокий")
        if (key === "3:2") return qsTr("Фото")
        if (key === "2:3") return qsTr("Вертикальное фото")
        if (key === "adaptive" || key === "auto") return qsTr("Адаптивный")
        return ""
    }

    function ratioDisplayText(val) {
        const key = String(val).toLowerCase()
        if (key === "adaptive" || key === "auto")
            return qsTr("Адаптивный")
        return String(val)
    }

    function previewSize(val, maxDim) {
        const parts = String(val).split(":")
        if (parts.length !== 2)
            return Qt.size(0, 0)
        const w = Number(parts[0])
        const h = Number(parts[1])
        if (!(w > 0 && h > 0))
            return Qt.size(0, 0)
        if (w >= h)
            return Qt.size(maxDim, Math.max(7, Math.round(maxDim * (h / w))))
        return Qt.size(Math.max(7, Math.round(maxDim * (w / h))), maxDim)
    }

    background: Rectangle {
        implicitWidth: 140
        radius: Theme.controlRadius
        color: control.down ? Theme.selected
                            : (control.hovered ? Theme.surfaceSunken : Theme.surfaceAlt)
        border.color: control.visualFocus ? Theme.cardAccent : Theme.border
        border.width: 1
    }

    contentItem: RowLayout {
        spacing: Theme.spacingSmall

        Item {
            readonly property size boxSize: control.previewSize(control.displayText, 18)
            visible: boxSize.width > 0
            Layout.preferredWidth: 20
            Layout.preferredHeight: 18

            Rectangle {
                anchors.centerIn: parent
                width: parent.boxSize.width
                height: parent.boxSize.height
                radius: 2
                color: "transparent"
                border.width: 1.5
                border.color: control.enabled ? Theme.textSecondary : Theme.textMuted
            }
        }

        Text {
            Layout.fillWidth: true
            text: control.ratioDisplayText(control.displayText)
            font: control.font
            color: control.enabled ? Theme.textPrimary : Theme.textMuted
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
        }
    }

    indicator: Icon {
        x: control.width - width - Theme.spacing
        y: (control.height - height) / 2
        name: "chevron-down"
        size: Theme.iconSizeSmall
        color: control.enabled ? Theme.textSecondary : Theme.textMuted
    }

    delegate: ItemDelegate {
        id: entry

        required property int index
        readonly property string optionVal: control.textAt(index)
        readonly property size boxSize: control.previewSize(optionVal, 18)

        width: ListView.view ? ListView.view.width : control.width
        implicitHeight: 32
        padding: 0
        leftPadding: Theme.spacing
        rightPadding: Theme.spacing
        highlighted: control.highlightedIndex === index
        hoverEnabled: control.hoverEnabled

        background: Rectangle {
            radius: Theme.controlRadius
            color: entry.highlighted ? Theme.selected
                                     : (entry.hovered ? Theme.surfaceSunken : "transparent")
        }

        contentItem: RowLayout {
            spacing: Theme.spacingSmall

            Item {
                visible: entry.boxSize.width > 0
                Layout.preferredWidth: 20
                Layout.preferredHeight: 18

                Rectangle {
                    anchors.centerIn: parent
                    width: entry.boxSize.width
                    height: entry.boxSize.height
                    radius: 2
                    color: "transparent"
                    border.width: 1.5
                    border.color: entry.index === control.currentIndex
                                  ? Theme.cardAccent : Theme.textSecondary
                }
            }

            Text {
                text: control.ratioDisplayText(entry.optionVal)
                font: Theme.bodySmall
                color: entry.index === control.currentIndex ? Theme.cardAccent : Theme.textPrimary
                verticalAlignment: Text.AlignVCenter
            }

            Item { Layout.fillWidth: true }

            Text {
                text: control.ratioDescription(entry.optionVal)
                font: Theme.caption
                color: Theme.textSecondary
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
            }
        }
    }

    popup: Popup {
        y: control.height + 2
        width: Math.max(control.width, 220)
        height: Math.min(contentItem.implicitHeight + padding * 2,
                         Overlay.overlay ? Overlay.overlay.height - topMargin - bottomMargin : 320)
        topMargin: 6
        bottomMargin: 6
        padding: 4
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent

        contentItem: ListView {
            clip: true
            implicitHeight: contentHeight
            model: control.delegateModel
            currentIndex: control.highlightedIndex
            highlightMoveDuration: 0

            ScrollIndicator.vertical: ScrollIndicator {}
        }

        background: Rectangle {
            radius: Theme.controlRadius
            color: Theme.surfaceAlt
            border.color: Theme.border
            border.width: 1
        }
    }
}
