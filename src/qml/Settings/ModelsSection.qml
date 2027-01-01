pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

import GladMediaGen

import GladUI

Item {
    id: root

    property int selectedIndex: -1
    property string formError: ""
    property string editingProviderId: ""
    property string editingModelId: ""
    property string editingKind: "image"
    property bool editingEnabled: false

    onVisibleChanged: {
        if (visible && Catalog.profiles.length > 0) {
            const idx = (root.selectedIndex >= 0 && root.selectedIndex < Catalog.profiles.length)
                        ? root.selectedIndex : 0
            Qt.callLater(function() { root.selectProfile(idx) })
        }
    }

    function selectProfile(idx) {
        selectedIndex = idx
        formError = ""
        if (idx < 0 || idx >= Catalog.profiles.length)
            return
        const p = Catalog.profiles[idx]
        editingProviderId = p.providerId
        editingModelId = p.modelId
        editingKind = p.kind
        editingEnabled = p.enabled === true
        jsonEditor.text = p.rawJson
    }

    function loadTemplate(kind) {
        selectedIndex = -1
        formError = ""
        const form = Catalog.createDemoTemplateForm(kind)
        editingProviderId = form.providerId
        editingModelId = form.modelId
        editingKind = form.kind
        editingEnabled = false
        if (kind === "video") {
            jsonEditor.text = '{\n  "schemaVersion": 1,\n  "revision": 1,\n  "enabled": false,\n  "provider": { "id": "demo", "origin": "https://demo.invalid", "auth": "none", "timeoutSec": 300 },\n  "model": {\n    "id": "demo/video",\n    "kind": "video",\n    "modes": [\n      {\n        "id": "reference",\n        "fields": [\n          { "key": "ratio", "label": "Соотношение сторон", "type": "enum", "options": ["1:1", "16:9"], "default": "16:9", "required": true },\n          { "key": "duration", "label": "Длительность (с)", "type": "int", "min": 2, "max": 8, "step": 2, "default": 4, "required": true },\n          { "key": "audio", "label": "Нативное аудио", "type": "bool", "default": false, "required": false }\n        ],\n        "inputs": [{ "kind": "image", "role": "reference", "min": 1, "max": 2, "maxBytes": 5000000 }]\n      }\n    ]\n  },\n  "protocol": {\n    "type": "async",\n    "submit": "/demo/video",\n    "body": { "model": "$model", "prompt": "$prompt", "ratio": "$fields.ratio", "seconds": "$fields.duration", "sound": "$fields.audio", "references": "$references" },\n    "codec": "typedDataUri",\n    "poll": "/demo/jobs/{id}",\n    "download": "/demo/jobs/{id}/file",\n    "idPath": "id",\n    "statusPath": "status",\n    "states": { "pending": ["waiting", "running"], "ready": ["done"], "failed": ["error"] },\n    "result": "binary"\n  }\n}'
        } else {
            jsonEditor.text = '{\n  "schemaVersion": 1,\n  "revision": 1,\n  "enabled": false,\n  "provider": { "id": "demo", "origin": "https://demo.invalid", "auth": "none", "timeoutSec": 300 },\n  "model": {\n    "id": "demo/image",\n    "kind": "image",\n    "modes": [\n      {\n        "id": "text",\n        "fields": [\n          { "key": "ratio", "label": "Соотношение сторон", "type": "enum", "options": ["1:1", "16:9"], "default": "16:9", "required": true },\n          { "key": "format", "label": "Формат файла", "type": "enum", "options": ["png", "jpeg"], "default": "png", "required": true }\n        ],\n        "inputs": []\n      }\n    ]\n  },\n  "protocol": {\n    "type": "sync",\n    "submit": "/demo/image",\n    "body": { "model": "$model", "prompt": "$prompt", "ratio": "$fields.ratio", "format": "$fields.format" },\n    "result": "base64",\n    "resultPath": "data[].b64_json"\n  }\n}'
        }
    }

    function saveJson() {
        formError = ""
        const res = Catalog.saveProfileJson(jsonEditor.text, true)
        if (!res.ok) {
            formError = res.error !== undefined ? res.error : qsTr("Ошибка валидации профиля")
            return
        }
        for (let i = 0; i < Catalog.profiles.length; ++i) {
            const p = Catalog.profiles[i]
            if (p.providerId === res.providerId && p.modelId === res.modelId) {
                selectProfile(i)
                break
            }
        }
    }

    RowLayout {
        anchors.fill: parent
        spacing: Theme.spacingMedium

        // Left column: Catalog model list + aligned creation buttons
        ColumnLayout {
            Layout.preferredWidth: 210
            Layout.minimumWidth: 180
            Layout.maximumWidth: 245
            Layout.fillWidth: false
            Layout.fillHeight: true
            spacing: Theme.spacingSmall

            RowLayout {
                Layout.fillWidth: true
                Layout.preferredHeight: Theme.controlHeight
                spacing: Theme.spacingSmall

                GladLabel {
                    Layout.fillWidth: true
                    text: qsTr("Каталог моделей")
                    font: Theme.bodySmall
                    color: Theme.textSecondary
                    wrapMode: Text.NoWrap
                    elide: Text.ElideRight
                }

                GladButton {
                    implicitHeight: Theme.controlHeight
                    leftPadding: Theme.spacing
                    rightPadding: Theme.spacing
                    font: Theme.buttonSmall
                    text: qsTr("Импорт…")
                    activeFocusOnTab: true
                    Accessible.name: qsTr("Импортировать профиль JSON без секретов")
                    onClicked: importDialog.open()
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                color: Theme.surfaceAlt
                border.color: Theme.border
                border.width: 1
                radius: Theme.dialogRadius
                clip: true

                ListView {
                    id: modelList
                    anchors.fill: parent
                    anchors.margins: Theme.spacingSmall
                    clip: true
                    spacing: Theme.spacingTiny
                    model: Catalog.profiles
                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                    delegate: ItemDelegate {
                        id: mRow
                        required property int index
                        required property var modelData
                        width: modelList.width
                        height: 46
                        leftPadding: Theme.spacing
                        rightPadding: Theme.spacing
                        topPadding: 4
                        bottomPadding: 4
                        highlighted: mRow.index === root.selectedIndex
                        onClicked: root.selectProfile(mRow.index)
                        background: Rectangle {
                            radius: Theme.radius
                            color: mRow.highlighted ? Theme.selected
                                                    : (mRow.hovered ? Theme.surfaceSunken : "transparent")
                        }
                        contentItem: ColumnLayout {
                            spacing: 1
                            GladLabel {
                                Layout.fillWidth: true
                                text: mRow.modelData.modelId
                                font: Theme.bodySmall
                                color: mRow.modelData.enabled ? Theme.textPrimary : Theme.textMuted
                                wrapMode: Text.NoWrap
                                elide: Text.ElideRight
                            }
                            GladLabel {
                                Layout.fillWidth: true
                                text: qsTr("%1 · r%2 · %3")
                                      .arg(mRow.modelData.providerId)
                                      .arg(mRow.modelData.revision)
                                      .arg(mRow.modelData.enabled ? qsTr("вкл") : qsTr("выкл"))
                                font: Theme.caption
                                color: Theme.textMuted
                                wrapMode: Text.NoWrap
                                elide: Text.ElideRight
                            }
                        }
                    }
                }

                GladLabel {
                    anchors.centerIn: parent
                    visible: Catalog.profiles.length === 0
                    text: qsTr("Нет моделей")
                    font: Theme.bodySmall
                    color: Theme.textMuted
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.spacingSmall

                GladButton {
                    Layout.fillWidth: true
                    implicitHeight: Theme.controlHeight
                    leftPadding: Theme.spacingSmall
                    rightPadding: Theme.spacingSmall
                    font: Theme.buttonSmall
                    text: qsTr("+ Изображение")
                    activeFocusOnTab: true
                    Accessible.name: qsTr("Создать шаблон модели изображений")
                    onClicked: root.loadTemplate("image")
                }

                GladButton {
                    Layout.fillWidth: true
                    implicitHeight: Theme.controlHeight
                    leftPadding: Theme.spacingSmall
                    rightPadding: Theme.spacingSmall
                    font: Theme.buttonSmall
                    text: qsTr("+ Видео")
                    activeFocusOnTab: true
                    Accessible.name: qsTr("Создать шаблон видеомодели")
                    onClicked: root.loadTemplate("video")
                }
            }
        }

        // Right column: JSON profile editor + aligned top/bottom action bars
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: Theme.spacingSmall

            RowLayout {
                Layout.fillWidth: true
                Layout.preferredHeight: Theme.controlHeight
                spacing: Theme.spacingSmall

                GladLabel {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 40
                    text: qsTr("Профиль модели (JSON v1)")
                    font: Theme.bodySmall
                    color: Theme.textSecondary
                    wrapMode: Text.NoWrap
                    elide: Text.ElideRight
                }

                GladButton {
                    implicitHeight: Theme.controlHeight
                    leftPadding: Theme.spacing
                    rightPadding: Theme.spacing
                    font: Theme.buttonSmall
                    enabled: root.selectedIndex >= 0 || Inspector.hasSelectedProfile
                    text: qsTr("Предпросмотр…")
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Офлайн-предпросмотр HTTP-запроса без отправки в сеть")
                    activeFocusOnTab: true
                    Accessible.name: ToolTip.text
                    onClicked: requestPreviewDialog.open()
                }

                GladButton {
                    implicitHeight: Theme.controlHeight
                    leftPadding: Theme.spacing
                    rightPadding: Theme.spacing
                    font: Theme.buttonSmall
                    enabled: root.selectedIndex >= 0
                    text: qsTr("Экспорт…")
                    activeFocusOnTab: true
                    Accessible.name: qsTr("Экспортировать профиль JSON без секретов")
                    onClicked: exportDialog.open()
                }
            }

            ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true

                TextArea {
                    id: jsonEditor
                    leftPadding: Theme.spacingMedium
                    rightPadding: Theme.spacingMedium
                    topPadding: Theme.spacing
                    bottomPadding: Theme.spacing
                    selectByMouse: true
                    font: Theme.monoSmall
                    color: Theme.textPrimary
                    placeholderTextColor: Theme.textMuted
                    wrapMode: TextArea.NoWrap
                    activeFocusOnTab: true
                    Accessible.name: qsTr("Редактор JSON профиля модели")
                    placeholderText: qsTr("Выберите профиль слева или нажмите «+ Изображение» / «+ Видео»")
                    background: Rectangle {
                        radius: Theme.dialogRadius
                        color: Theme.surfaceAlt
                        border.color: jsonEditor.activeFocus ? Theme.cardAccent : Theme.border
                        border.width: 1
                    }
                }
            }

            GladLabel {
                Layout.fillWidth: true
                visible: root.formError.length > 0
                text: root.formError
                font: Theme.caption
                color: Theme.error
                wrapMode: Text.WordWrap
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.spacingSmall

                GladButton {
                    implicitHeight: Theme.controlHeight
                    leftPadding: Theme.spacingMedium
                    rightPadding: Theme.spacingMedium
                    font: Theme.buttonSmall
                    emphasis: true
                    text: qsTr("Сохранить ревизию")
                    activeFocusOnTab: true
                    Accessible.name: qsTr("Валидировать и сохранить новую ревизию профиля")
                    onClicked: root.saveJson()
                }

                GladButton {
                    implicitHeight: Theme.controlHeight
                    leftPadding: Theme.spacing
                    rightPadding: Theme.spacing
                    font: Theme.buttonSmall
                    enabled: root.selectedIndex >= 0
                    text: root.selectedIndex >= 0 && root.selectedIndex < Catalog.profiles.length && Catalog.profiles[root.selectedIndex].enabled
                          ? qsTr("Отключить") : qsTr("Включить")
                    activeFocusOnTab: true
                    onClicked: {
                        const p = Catalog.profiles[root.selectedIndex]
                        Catalog.setProfileEnabled(p.providerId, p.modelId, !p.enabled)
                        root.selectProfile(root.selectedIndex)
                    }
                }

                GladButton {
                    implicitHeight: Theme.controlHeight
                    leftPadding: Theme.spacing
                    rightPadding: Theme.spacing
                    font: Theme.buttonSmall
                    enabled: root.selectedIndex >= 0
                    text: qsTr("Копия")
                    activeFocusOnTab: true
                    onClicked: {
                        const p = Catalog.profiles[root.selectedIndex]
                        const res = Catalog.duplicateProfile(p.providerId, p.modelId, p.modelId + "-copy")
                        if (!res.ok)
                            root.formError = res.error
                    }
                }

                Item { Layout.fillWidth: true }

                GladButton {
                    implicitHeight: Theme.controlHeight
                    leftPadding: Theme.spacing
                    rightPadding: Theme.spacing
                    font: Theme.buttonSmall
                    enabled: root.selectedIndex >= 0
                    text: qsTr("Удалить")
                    activeFocusOnTab: true
                    onClicked: {
                        const p = Catalog.profiles[root.selectedIndex]
                        const res = Catalog.deleteProfile(p.providerId, p.modelId)
                        if (!res.ok)
                            root.formError = res.error
                        else {
                            root.selectedIndex = -1
                            jsonEditor.text = ""
                        }
                    }
                }
            }
        }
    }

    Dialog {
        id: requestPreviewDialog
        parent: Overlay.overlay
        title: qsTr("Предпросмотр запроса")
        modal: true
        standardButtons: Dialog.NoButton
        closePolicy: Popup.CloseOnEscape
        width: Math.min(640, parent ? parent.width - 48 : 640)
        height: Math.min(480, parent ? parent.height - 48 : 480)
        x: parent ? Math.round((parent.width - width) / 2) : 0
        y: parent ? Math.round((parent.height - height) / 2) : 0
        padding: 0

        onOpened: previewSection.generatePreview()

        background: Rectangle {
            color: Theme.cardSurface
            border.color: Theme.border
            border.width: 1
            radius: Theme.dialogRadius
        }

        header: Item {
            implicitHeight: previewHdrLabel.implicitHeight + Theme.spacingLarge * 1.5
            GladLabel {
                id: previewHdrLabel
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                anchors.leftMargin: Theme.spacingLarge
                anchors.rightMargin: Theme.spacingLarge
                text: requestPreviewDialog.title
                font: Theme.body
                color: Theme.textPrimary
            }
        }

        contentItem: RequestParamsSection {
            id: previewSection
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.leftMargin: Theme.spacingLarge
            anchors.rightMargin: Theme.spacingLarge
            targetProviderId: root.selectedIndex >= 0 ? root.editingProviderId : ""
            targetModelId: root.selectedIndex >= 0 ? root.editingModelId : ""
        }

        footer: Item {
            implicitHeight: previewCloseBtn.implicitHeight + Theme.spacingLarge * 1.5
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: Theme.spacingLarge
                anchors.rightMargin: Theme.spacingLarge
                Item { Layout.fillWidth: true }
                GladButton {
                    id: previewCloseBtn
                    implicitHeight: Theme.controlHeight
                    leftPadding: Theme.spacingLarge
                    rightPadding: Theme.spacingLarge
                    text: qsTr("Закрыть")
                    activeFocusOnTab: true
                    Accessible.name: qsTr("Закрыть окно предпросмотра")
                    onClicked: requestPreviewDialog.close()
                }
            }
        }
    }

    FileDialog {
        id: importDialog
        title: qsTr("Импортировать профиль модели (JSON)")
        nameFilters: [qsTr("JSON профили (*.json)")]
        onAccepted: {
            const res = Catalog.importProfileFromFile(selectedFile.toString())
            if (!res.ok) {
                root.formError = res.error
                return
            }
            root.formError = ""
            for (let i = 0; i < Catalog.profiles.length; ++i) {
                const p = Catalog.profiles[i]
                if (p.providerId === res.providerId && p.modelId === res.modelId) {
                    root.selectProfile(i)
                    break
                }
            }
        }
    }

    FileDialog {
        id: exportDialog
        title: qsTr("Экспортировать профиль модели без секретов")
        fileMode: FileDialog.SaveFile
        nameFilters: [qsTr("JSON профили (*.json)")]
        onAccepted: {
            if (root.selectedIndex >= 0) {
                const p = Catalog.profiles[root.selectedIndex]
                Catalog.exportProfileToFile(p.providerId, p.modelId, selectedFile.toString())
            }
        }
    }
}
