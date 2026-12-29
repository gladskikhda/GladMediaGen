pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

import GladMediaGen

import "../Common"

Item {
    id: root

    property int selectedIndex: -1
    property string formError: ""
    property string editingProviderId: ""
    property string editingModelId: ""
    property string editingKind: "image"
    property bool editingEnabled: false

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
        // Serialize through C++ save check preview by building JSON template.
        if (kind === "video") {
            jsonEditor.text = '{\n  "schemaVersion": 1,\n  "revision": 1,\n  "enabled": false,\n  "provider": { "id": "demo", "origin": "https://demo.invalid", "auth": "none", "timeoutSec": 30 },\n  "model": {\n    "id": "demo/video",\n    "kind": "video",\n    "modes": [\n      {\n        "id": "reference",\n        "fields": [\n          { "key": "ratio", "label": "Соотношение сторон", "type": "enum", "options": ["1:1", "16:9"], "default": "16:9", "required": true },\n          { "key": "duration", "label": "Длительность (с)", "type": "int", "min": 2, "max": 8, "step": 2, "default": 4, "required": true },\n          { "key": "audio", "label": "Нативное аудио", "type": "bool", "default": false, "required": false }\n        ],\n        "inputs": [{ "kind": "image", "role": "reference", "min": 1, "max": 2, "maxBytes": 5000000 }]\n      }\n    ]\n  },\n  "protocol": {\n    "type": "async",\n    "submit": "/demo/video",\n    "body": { "model": "$model", "prompt": "$prompt", "ratio": "$fields.ratio", "seconds": "$fields.duration", "sound": "$fields.audio", "references": "$references" },\n    "codec": "typedDataUri",\n    "poll": "/demo/jobs/{id}",\n    "download": "/demo/jobs/{id}/file",\n    "idPath": "id",\n    "statusPath": "status",\n    "states": { "pending": ["waiting", "running"], "ready": ["done"], "failed": ["error"] },\n    "result": "binary"\n  }\n}'
        } else {
            jsonEditor.text = '{\n  "schemaVersion": 1,\n  "revision": 1,\n  "enabled": false,\n  "provider": { "id": "demo", "origin": "https://demo.invalid", "auth": "none", "timeoutSec": 30 },\n  "model": {\n    "id": "demo/image",\n    "kind": "image",\n    "modes": [\n      {\n        "id": "text",\n        "fields": [\n          { "key": "ratio", "label": "Соотношение сторон", "type": "enum", "options": ["1:1", "16:9"], "default": "16:9", "required": true },\n          { "key": "format", "label": "Формат файла", "type": "enum", "options": ["png", "jpeg"], "default": "png", "required": true }\n        ],\n        "inputs": []\n      }\n    ]\n  },\n  "protocol": {\n    "type": "sync",\n    "submit": "/demo/image",\n    "body": { "model": "$model", "prompt": "$prompt", "ratio": "$fields.ratio", "format": "$fields.format" },\n    "result": "base64",\n    "resultPath": "data[].b64_json"\n  }\n}'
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

    ColumnLayout {
        anchors.fill: parent
        spacing: Theme.spacing

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingSmall

            LLOButton {
                subtle: true
                text: qsTr("+ Изображение")
                activeFocusOnTab: true
                Accessible.name: qsTr("Создать шаблон модели изображений")
                onClicked: root.loadTemplate("image")
            }
            LLOButton {
                subtle: true
                text: qsTr("+ Видео")
                activeFocusOnTab: true
                Accessible.name: qsTr("Создать шаблон видеомодели")
                onClicked: root.loadTemplate("video")
            }
            Item { Layout.fillWidth: true }
            LLOButton {
                subtle: true
                text: qsTr("Импорт…")
                activeFocusOnTab: true
                Accessible.name: qsTr("Импортировать профиль JSON без секретов")
                onClicked: importDialog.open()
            }
            LLOButton {
                subtle: true
                enabled: root.selectedIndex >= 0
                text: qsTr("Экспорт…")
                activeFocusOnTab: true
                Accessible.name: qsTr("Экспортировать профиль JSON без секретов")
                onClicked: exportDialog.open()
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: Theme.spacingMedium

            ListView {
                id: modelList
                Layout.preferredWidth: 210
                Layout.fillHeight: true
                clip: true
                spacing: Theme.spacingTiny
                model: Catalog.profiles

                delegate: ItemDelegate {
                    id: mRow
                    required property int index
                    required property var modelData
                    width: modelList.width
                    height: 44
                    highlighted: mRow.index === root.selectedIndex
                    onClicked: root.selectProfile(mRow.index)
                    background: Rectangle {
                        radius: Theme.radius
                        color: mRow.highlighted ? Theme.selected
                                                : (mRow.hovered ? Theme.surfaceSunken : "transparent")
                    }
                    contentItem: ColumnLayout {
                        spacing: 1
                        LLOLabel {
                            Layout.fillWidth: true
                            text: mRow.modelData.modelId
                            font: Theme.bodySmall
                            color: mRow.modelData.enabled ? Theme.textPrimary : Theme.textMuted
                            elide: Text.ElideRight
                        }
                        LLOLabel {
                            Layout.fillWidth: true
                            text: qsTr("%1 · r%2 · %3")
                                  .arg(mRow.modelData.providerId)
                                  .arg(mRow.modelData.revision)
                                  .arg(mRow.modelData.enabled ? qsTr("вкл") : qsTr("выкл"))
                            font: Theme.caption
                            color: Theme.textMuted
                            elide: Text.ElideRight
                        }
                    }
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: Theme.spacingSmall

                LLOLabel {
                    text: qsTr("Декларативный профиль модели (JSON v1, без ключей)")
                    font: Theme.bodySmall
                    color: Theme.textSecondary
                }

                ScrollView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true

                    TextArea {
                        id: jsonEditor
                        font: Theme.monoSmall
                        color: Theme.textPrimary
                        wrapMode: TextArea.NoWrap
                        activeFocusOnTab: true
                        Accessible.name: qsTr("Редактор JSON профиля модели")
                        placeholderText: qsTr("Выберите профиль слева или нажмите «+ Изображение» / «+ Видео»")
                        background: Rectangle {
                            radius: Theme.controlRadius
                            color: Theme.surfaceAlt
                            border.color: jsonEditor.activeFocus ? Theme.cardAccent : Theme.border
                            border.width: 1
                        }
                    }
                }

                LLOLabel {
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

                    LLOButton {
                        emphasis: true
                        text: qsTr("Сохранить ревизию")
                        activeFocusOnTab: true
                        Accessible.name: qsTr("Валидировать и сохранить новую ревизию профиля")
                        onClicked: root.saveJson()
                    }

                    LLOButton {
                        subtle: true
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

                    LLOButton {
                        subtle: true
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

                    LLOButton {
                        subtle: true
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
