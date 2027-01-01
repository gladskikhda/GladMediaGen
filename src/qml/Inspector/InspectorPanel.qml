pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import GladMediaGen

import GladUI
import "../Common"

Item {
    id: root

    signal openSettingsRequested()

    readonly property bool hasDraftActivity: Composer.prompt.trim().length > 0
                                             || Composer.imageAttachments.length > 0
                                             || Composer.videoAttachments.length > 0
                                             || Composer.audioAttachments.length > 0
                                             || Studio.lastError.length > 0

    function labelsFrom(items) {
        const res = []
        for (let i = 0; i < items.length; ++i)
            res.push(items[i].label)
        return res
    }

    function indexOfId(items, id) {
        for (let i = 0; i < items.length; ++i) {
            if (items[i].id === id)
                return i
        }
        return -1
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Unified 36px section header strip
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: Theme.panelMenuHeight
            color: Theme.surface

            GladLabel {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                anchors.leftMargin: Theme.spacingMedium
                anchors.rightMargin: Theme.spacingMedium
                text: qsTr("Генерация")
                font: Theme.captionUpper
                color: Theme.textSecondary
                wrapMode: Text.NoWrap
                elide: Text.ElideRight
                Accessible.name: text
            }

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 1
                color: Theme.divider
            }
        }

        // Empty state when no enabled profiles exist yet
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: Inspector.availableProviders.length === 0

            ColumnLayout {
                anchors.centerIn: parent
                width: parent.width - Theme.spacingLarge * 2
                spacing: Theme.spacing

                GladLabel {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    text: qsTr("Нет включённых моделей. Добавьте провайдера и профиль модели в настройках.")
                    font: Theme.bodySmall
                    color: Theme.textMuted
                    wrapMode: Text.WordWrap
                }

                GladButton {
                    Layout.fillWidth: true
                    implicitHeight: Theme.controlHeight
                    emphasis: true
                    text: qsTr("Открыть настройки…")
                    activeFocusOnTab: true
                    Accessible.name: text
                    onClicked: root.openSettingsRequested()
                }
            }
        }

        ScrollView {
            id: formScroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: Inspector.availableProviders.length > 0
            clip: true
            leftPadding: Theme.spacingMedium
            rightPadding: Theme.spacingMedium
            topPadding: Theme.spacingMedium
            bottomPadding: Theme.spacingMedium
            contentWidth: availableWidth
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

            ColumnLayout {
                width: formScroll.availableWidth
                spacing: Theme.spacingMedium

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Theme.spacingSmall

                    GladLabel {
                        text: qsTr("Провайдер")
                        font: Theme.bodySmall
                        color: Theme.textSecondary
                    }
                    GladComboBox {
                        Layout.fillWidth: true
                        model: root.labelsFrom(Inspector.availableProviders)
                        currentIndex: root.indexOfId(Inspector.availableProviders, Inspector.selectedProviderId)
                        activeFocusOnTab: true
                        Accessible.name: qsTr("Выбор провайдера")
                        onActivated: (idx) => {
                            if (idx >= 0 && idx < Inspector.availableProviders.length)
                                Inspector.selectProvider(Inspector.availableProviders[idx].id)
                        }
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Theme.spacingSmall

                    GladLabel {
                        text: qsTr("Модель")
                        font: Theme.bodySmall
                        color: Theme.textSecondary
                    }
                    GladComboBox {
                        Layout.fillWidth: true
                        model: root.labelsFrom(Inspector.availableModels)
                        currentIndex: root.indexOfId(Inspector.availableModels, Inspector.selectedModelId)
                        activeFocusOnTab: true
                        Accessible.name: qsTr("Выбор модели")
                        onActivated: (idx) => {
                            if (idx >= 0 && idx < Inspector.availableModels.length)
                                Inspector.selectModel(Inspector.availableModels[idx].id)
                        }
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    visible: Inspector.availableModes.length > 0
                    spacing: Theme.spacingSmall

                    GladLabel {
                        text: qsTr("Режим")
                        font: Theme.bodySmall
                        color: Theme.textSecondary
                    }
                    GladComboBox {
                        Layout.fillWidth: true
                        model: root.labelsFrom(Inspector.availableModes)
                        currentIndex: root.indexOfId(Inspector.availableModes, Inspector.selectedMode)
                        activeFocusOnTab: true
                        Accessible.name: qsTr("Выбор режима")
                        onActivated: (idx) => {
                            if (idx >= 0 && idx < Inspector.availableModes.length)
                                Inspector.selectMode(Inspector.availableModes[idx].id)
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    visible: Inspector.visibleFields.length > 0
                    color: Theme.divider
                }

                // Dynamic conditional fields (R06, R07)
                Repeater {
                    model: Inspector.visibleFields

                    delegate: ColumnLayout {
                        id: fieldCol
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: Theme.spacingSmall

                        readonly property bool isAspectField: fieldCol.modelData.type === "enum"
                                                              && (fieldCol.modelData.key === "aspect_ratio"
                                                                  || fieldCol.modelData.key === "ratio")
                        readonly property bool isDurationField: fieldCol.modelData.type === "int"
                                                                && (fieldCol.modelData.key === "duration"
                                                                    || fieldCol.modelData.key === "seconds")

                        GladLabel {
                            visible: fieldCol.modelData.type !== "bool" && !fieldCol.isDurationField
                            text: fieldCol.modelData.label
                                  + (fieldCol.modelData.required ? " *" : "")
                            font: Theme.bodySmall
                            color: Theme.textSecondary
                        }

                        // enum (aspect ratio preview combo)
                        AspectRatioComboBox {
                            Layout.fillWidth: true
                            visible: fieldCol.isAspectField
                            model: fieldCol.modelData.options !== undefined ? fieldCol.modelData.options : []
                            currentIndex: {
                                const opts = fieldCol.modelData.options !== undefined ? fieldCol.modelData.options : []
                                for (let i = 0; i < opts.length; ++i) {
                                    if (String(opts[i]) === String(fieldCol.modelData.value))
                                        return i
                                }
                                return -1
                            }
                            activeFocusOnTab: true
                            Accessible.name: fieldCol.modelData.label
                            onActivated: (idx) => {
                                const opts = fieldCol.modelData.options !== undefined ? fieldCol.modelData.options : []
                                if (idx >= 0 && idx < opts.length)
                                    Inspector.setFieldValue(fieldCol.modelData.key, opts[idx])
                            }
                        }

                        // enum (generic)
                        GladComboBox {
                            Layout.fillWidth: true
                            visible: fieldCol.modelData.type === "enum" && !fieldCol.isAspectField
                            model: fieldCol.modelData.options !== undefined ? fieldCol.modelData.options : []
                            currentIndex: {
                                const opts = fieldCol.modelData.options !== undefined ? fieldCol.modelData.options : []
                                for (let i = 0; i < opts.length; ++i) {
                                    if (String(opts[i]) === String(fieldCol.modelData.value))
                                        return i
                                }
                                return -1
                            }
                            activeFocusOnTab: true
                            Accessible.name: fieldCol.modelData.label
                            onActivated: (idx) => {
                                const opts = fieldCol.modelData.options !== undefined ? fieldCol.modelData.options : []
                                if (idx >= 0 && idx < opts.length)
                                    Inspector.setFieldValue(fieldCol.modelData.key, opts[idx])
                            }
                        }

                        // int (duration slider + manual input)
                        SliderNumberField {
                            Layout.fillWidth: true
                            visible: fieldCol.isDurationField
                            label: fieldCol.modelData.label
                            required: fieldCol.modelData.required === true
                            from: fieldCol.modelData.hasMin ? Math.round(fieldCol.modelData.min) : 0
                            to: fieldCol.modelData.hasMax ? Math.round(fieldCol.modelData.max) : 60
                            stepSize: Math.max(1, Math.round(fieldCol.modelData.step))
                            value: fieldCol.modelData.value !== undefined ? Number(fieldCol.modelData.value) : from
                            onValueModified: (newVal) => Inspector.setFieldValue(fieldCol.modelData.key, newVal)
                        }

                        // int (generic)
                        GladSpinBox {
                            Layout.fillWidth: true
                            visible: fieldCol.modelData.type === "int" && !fieldCol.isDurationField
                            from: fieldCol.modelData.hasMin ? Math.round(fieldCol.modelData.min) : 0
                            to: fieldCol.modelData.hasMax ? Math.round(fieldCol.modelData.max) : 9999
                            stepSize: Math.max(1, Math.round(fieldCol.modelData.step))
                            value: fieldCol.modelData.value !== undefined ? Number(fieldCol.modelData.value) : from
                            activeFocusOnTab: true
                            Accessible.name: fieldCol.modelData.label
                            onValueModified: Inspector.setFieldValue(fieldCol.modelData.key, value)
                        }

                        // bool
                        GladCheckBox {
                            visible: fieldCol.modelData.type === "bool"
                            text: fieldCol.modelData.label
                            checked: fieldCol.modelData.value === true
                            activeFocusOnTab: true
                            Accessible.name: fieldCol.modelData.label
                            onToggled: Inspector.setFieldValue(fieldCol.modelData.key, checked)
                        }

                        // string / number
                        TextField {
                            Layout.fillWidth: true
                            implicitHeight: Theme.controlHeight
                            leftPadding: Theme.spacing
                            rightPadding: Theme.spacing
                            visible: fieldCol.modelData.type === "string" || fieldCol.modelData.type === "number"
                            text: fieldCol.modelData.value !== undefined ? String(fieldCol.modelData.value) : ""
                            font: Theme.bodySmall
                            color: Theme.textPrimary
                            activeFocusOnTab: true
                            Accessible.name: fieldCol.modelData.label
                            background: Rectangle {
                                radius: Theme.controlRadius
                                color: Theme.surfaceAlt
                                border.color: parent.activeFocus ? Theme.cardAccent : Theme.border
                                border.width: 1
                            }
                            onEditingFinished: {
                                if (fieldCol.modelData.type === "number") {
                                    const num = Number(text)
                                    Inspector.setFieldValue(fieldCol.modelData.key, isNaN(num) ? text : num)
                                } else {
                                    Inspector.setFieldValue(fieldCol.modelData.key, text)
                                }
                            }
                        }

                        // Inline field error
                        GladLabel {
                            Layout.fillWidth: true
                            visible: fieldCol.modelData.error !== undefined && fieldCol.modelData.error.length > 0
                            text: fieldCol.modelData.error !== undefined ? fieldCol.modelData.error : ""
                            font: Theme.caption
                            color: Theme.error
                            wrapMode: Text.WordWrap
                        }
                    }
                }

                // Mode input warnings / calm requirement hints on empty draft
                Repeater {
                    model: Inspector.inputWarnings

                    delegate: Rectangle {
                        id: warnBox
                        required property var modelData
                        readonly property bool calmHint: warnBox.modelData.isRequirementHint === true
                                                         && !root.hasDraftActivity
                        Layout.fillWidth: true
                        color: warnBox.calmHint ? "transparent" : Theme.warningBg
                        radius: Theme.radius
                        implicitHeight: warnLabel.implicitHeight + (warnBox.calmHint ? Theme.spacingTiny : Theme.spacingSmall * 2)

                        GladLabel {
                            id: warnLabel
                            anchors.fill: parent
                            anchors.margins: warnBox.calmHint ? 0 : Theme.spacingSmall
                            text: warnBox.modelData.message
                            font: Theme.caption
                            color: warnBox.calmHint ? Theme.textMuted
                                                    : (warnBox.modelData.blocking ? Theme.error : Theme.textPrimary)
                            wrapMode: Text.WordWrap
                        }
                    }
                }
            }
        }

        // Bottom quick-action footer strip (mirrors WorkspacePanel footer)
        Rectangle {
            Layout.fillWidth: true
            visible: Inspector.availableProviders.length > 0
            implicitHeight: Theme.controlHeight + Theme.spacing * 2
            color: Theme.surface

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                height: 1
                color: Theme.divider
            }

            GladButton {
                anchors.fill: parent
                anchors.margins: Theme.spacing
                implicitHeight: Theme.controlHeight
                enabled: Inspector.hasSelectedProfile
                text: qsTr("Сбросить параметры")
                activeFocusOnTab: true
                Accessible.name: qsTr("Сбросить параметры текущего режима")
                onClicked: Inspector.resetCurrentMode()
            }
        }
    }
}
