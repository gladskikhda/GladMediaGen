pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import GladMediaGen

// Slider + manually editable validated integer box (gvg09).
ColumnLayout {
    id: root

    property string label: ""
    property bool required: false
    property int from: 0
    property int to: 100
    property int stepSize: 1
    property int value: 0

    signal valueModified(int newValue)

    spacing: Theme.spacingTiny

    function clampAndSnap(raw) {
        let v = Math.round(raw)
        if (isNaN(v))
            v = root.value
        const step = Math.max(1, root.stepSize)
        v = root.from + Math.round((v - root.from) / step) * step
        return Math.max(root.from, Math.min(root.to, v))
    }

    function commitText() {
        const parsed = parseInt(numField.text, 10)
        const next = root.clampAndSnap(parsed)
        numField.text = String(next)
        if (next !== root.value) {
            root.value = next
            root.valueModified(next)
        }
    }

    onValueChanged: {
        if (!numField.activeFocus)
            numField.text = String(root.value)
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.spacingSmall

        LLOLabel {
            Layout.fillWidth: true
            text: root.label + (root.required ? " *" : "")
            font: Theme.bodySmall
            color: Theme.textSecondary
            elide: Text.ElideRight
        }

        TextField {
            id: numField
            Layout.preferredWidth: 56
            Layout.preferredHeight: 26
            text: String(root.value)
            horizontalAlignment: Text.AlignHCenter
            font: Theme.bodySmall
            color: Theme.textPrimary
            padding: 0
            leftPadding: 4
            rightPadding: 4
            inputMethodHints: Qt.ImhDigitsOnly
            validator: IntValidator {
                bottom: root.from
                top: root.to
            }
            activeFocusOnTab: true
            Accessible.name: root.label
            onEditingFinished: root.commitText()
            onActiveFocusChanged: {
                if (!activeFocus)
                    root.commitText()
            }
            background: Rectangle {
                radius: Theme.controlRadius
                color: Theme.surfaceAlt
                border.color: numField.activeFocus ? Theme.cardAccent : Theme.border
                border.width: 1
            }
        }
    }

    Slider {
        id: slider
        Layout.fillWidth: true
        from: root.from
        to: Math.max(root.from + 1, root.to)
        stepSize: Math.max(1, root.stepSize)
        snapMode: Slider.SnapAlways
        value: root.value
        activeFocusOnTab: true
        Accessible.name: root.label

        onMoved: {
            const next = root.clampAndSnap(slider.value)
            if (next !== root.value) {
                root.value = next
                numField.text = String(next)
                root.valueModified(next)
            }
        }

        background: Rectangle {
            x: slider.leftPadding
            y: slider.topPadding + slider.availableHeight / 2 - height / 2
            width: slider.availableWidth
            height: 4
            radius: 2
            color: Theme.surfaceSunken

            Rectangle {
                width: slider.visualPosition * parent.width
                height: parent.height
                radius: 2
                color: Theme.textPrimary
            }
        }

        handle: Rectangle {
            x: slider.leftPadding + slider.visualPosition * (slider.availableWidth - width)
            y: slider.topPadding + slider.availableHeight / 2 - height / 2
            width: 14
            height: 14
            radius: 7
            color: Theme.cardSurface
            border.width: 2
            border.color: slider.pressed || slider.visualFocus ? Theme.cardAccent : Theme.textPrimary
        }
    }
}
