pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import GladMediaGen

import "../Common"

Item {
    id: root

    property int selectedIndex: -1
    property string formError: ""

    function loadProvider(index) {
        selectedIndex = index
        formError = ""
        if (index < 0 || index >= Catalog.providers.length) {
            idField.text = ""
            originField.text = "https://"
            authCombo.currentIndex = 0
            headerField.text = ""
            timeoutField.value = 300
            enabledCheck.checked = true
            keyField.keySet = false
            keyField.load()
            return
        }
        const p = Catalog.providers[index]
        idField.text = p.id
        originField.text = p.origin
        authCombo.currentIndex = p.auth === "bearer" ? 1 : (p.auth === "apiKeyHeader" ? 2 : 0)
        headerField.text = p.headerName !== undefined ? p.headerName : ""
        timeoutField.value = p.timeoutSec
        enabledCheck.checked = p.enabled === true
        keyField.keySet = p.hasApiKey === true
        keyField.load()
    }

    function currentAuthString() {
        if (authCombo.currentIndex === 1)
            return "bearer"
        if (authCombo.currentIndex === 2)
            return "apiKeyHeader"
        return "none"
    }

    function saveCurrent() {
        formError = ""
        timeoutField.commitText()
        const form = {
            id: idField.text.trim(),
            origin: originField.text.trim(),
            auth: currentAuthString(),
            headerName: headerField.text.trim(),
            timeoutSec: timeoutField.value,
            enabled: enabledCheck.checked
        }
        const res = Catalog.saveProvider(form)
        if (!res.ok) {
            formError = res.error !== undefined ? res.error : qsTr("Ошибка сохранения")
            return
        }
        if (keyField.edited) {
            Catalog.setProviderApiKey(form.id, keyField.plainText(keyField.text))
            keyField.edited = false
        }
        for (let i = 0; i < Catalog.providers.length; ++i) {
            if (Catalog.providers[i].id === form.id) {
                loadProvider(i)
                break
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: Theme.spacing

        // Secret store backend status / warning
        Rectangle {
            Layout.fillWidth: true
            visible: Catalog.secretStoreWarning.length > 0
            color: Theme.warningBg
            radius: Theme.radius
            implicitHeight: ssWarn.implicitHeight + Theme.spacingSmall * 2

            LLOLabel {
                id: ssWarn
                anchors.fill: parent
                anchors.margins: Theme.spacingSmall
                text: Catalog.secretStoreWarning
                font: Theme.caption
                color: Theme.error
                wrapMode: Text.WordWrap
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: Theme.spacingMedium

            // Provider list
            ColumnLayout {
                Layout.preferredWidth: 175
                Layout.minimumWidth: 155
                Layout.maximumWidth: 190
                Layout.fillWidth: false
                Layout.fillHeight: true
                spacing: Theme.spacingSmall

                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    color: Theme.surfaceAlt
                    border.color: Theme.border
                    border.width: 1
                    radius: Theme.dialogRadius
                    clip: true

                    ListView {
                        id: providerList
                        anchors.fill: parent
                        anchors.margins: Theme.spacingSmall
                        clip: true
                        model: Catalog.providers
                        spacing: Theme.spacingTiny
                        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
                        delegate: ItemDelegate {
                            id: pRow
                            required property int index
                            required property var modelData
                            width: providerList.width
                            height: 34
                            highlighted: pRow.index === root.selectedIndex
                            onClicked: root.loadProvider(pRow.index)
                            background: Rectangle {
                                radius: Theme.radius
                                color: pRow.highlighted ? Theme.selected
                                                        : (pRow.hovered ? Theme.surfaceSunken : "transparent")
                            }
                            contentItem: RowLayout {
                                spacing: Theme.spacingTiny
                                LLOLabel {
                                    Layout.fillWidth: true
                                    text: pRow.modelData.id
                                    font: Theme.bodySmall
                                    color: pRow.modelData.enabled ? Theme.textPrimary : Theme.textMuted
                                    elide: Text.ElideRight
                                }
                                LLOLabel {
                                    visible: pRow.modelData.requiresTrust === true
                                    text: "!"
                                    font: Theme.caption
                                    color: Theme.warning
                                }
                            }
                        }
                    }

                    LLOLabel {
                        anchors.centerIn: parent
                        visible: Catalog.providers.length === 0
                        text: qsTr("Нет провайдеров")
                        font: Theme.bodySmall
                        color: Theme.textMuted
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.spacingSmall
                    LLOButton {
                        Layout.fillWidth: true
                        subtle: true
                        text: qsTr("+ Добавить")
                        activeFocusOnTab: true
                        Accessible.name: qsTr("Добавить провайдера")
                        onClicked: root.loadProvider(-1)
                    }
                    LLOButton {
                        subtle: true
                        enabled: root.selectedIndex >= 0
                        text: qsTr("Копия")
                        activeFocusOnTab: true
                        Accessible.name: qsTr("Дублировать провайдера без ключа")
                        onClicked: {
                            const src = Catalog.providers[root.selectedIndex]
                            const res = Catalog.duplicateProvider(src.id, src.id + "-copy")
                            if (!res.ok)
                                root.formError = res.error
                        }
                    }
                }
            }

            // Provider form
            ScrollView {
                id: formScroll
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                contentWidth: availableWidth
                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

                ColumnLayout {
                    width: Math.max(0, formScroll.availableWidth - Theme.spacingSmall)
                    spacing: Theme.spacingSmall

                    LLOLabel { text: qsTr("ID провайдера"); font: Theme.bodySmall; color: Theme.textSecondary }
                    TextField {
                        id: idField
                        Layout.fillWidth: true
                        implicitHeight: Theme.controlHeight
                        placeholderText: qsTr("например: demo или kodikrouter")
                        activeFocusOnTab: true
                        Accessible.name: qsTr("Идентификатор провайдера")
                        background: Rectangle {
                            radius: Theme.controlRadius
                            color: Theme.surfaceAlt
                            border.color: idField.activeFocus ? Theme.cardAccent : Theme.border
                            border.width: 1
                        }
                    }

                    LLOLabel { text: qsTr("Origin (только HTTPS)"); font: Theme.bodySmall; color: Theme.textSecondary }
                    TextField {
                        id: originField
                        Layout.fillWidth: true
                        implicitHeight: Theme.controlHeight
                        placeholderText: qsTr("https://api.example.com")
                        activeFocusOnTab: true
                        Accessible.name: qsTr("HTTPS адрес провайдера")
                        background: Rectangle {
                            radius: Theme.controlRadius
                            color: Theme.surfaceAlt
                            border.color: originField.activeFocus ? Theme.cardAccent : Theme.border
                            border.width: 1
                        }
                    }

                    // Origin trust confirmation banner
                    Rectangle {
                        Layout.fillWidth: true
                        visible: root.selectedIndex >= 0 && root.selectedIndex < Catalog.providers.length
                                 && Catalog.providers[root.selectedIndex].requiresTrust === true
                        color: Theme.warningBg
                        radius: Theme.radius
                        implicitHeight: trustRow.implicitHeight + Theme.spacingSmall * 2

                        RowLayout {
                            id: trustRow
                            anchors.fill: parent
                            anchors.margins: Theme.spacingSmall
                            spacing: Theme.spacingSmall
                            LLOLabel {
                                Layout.fillWidth: true
                                text: qsTr("Адрес не подтверждён (новый или изменённый origin).")
                                font: Theme.caption
                                color: Theme.textPrimary
                                wrapMode: Text.WordWrap
                            }
                            LLOButton {
                                text: qsTr("Доверять")
                                activeFocusOnTab: true
                                Accessible.name: qsTr("Подтвердить доверие к origin")
                                onClicked: {
                                    const p = Catalog.providers[root.selectedIndex]
                                    Catalog.confirmOriginTrust(p.id)
                                }
                            }
                        }
                    }

                    LLOLabel { text: qsTr("Аутентификация"); font: Theme.bodySmall; color: Theme.textSecondary }
                    LLOComboBox {
                        id: authCombo
                        Layout.fillWidth: true
                        model: ["none", "bearer", "apiKeyHeader"]
                        activeFocusOnTab: true
                        Accessible.name: qsTr("Тип аутентификации")
                    }

                    LLOLabel {
                        visible: authCombo.currentIndex === 2
                        text: qsTr("Имя заголовка API-ключа")
                        font: Theme.bodySmall
                        color: Theme.textSecondary
                    }
                    TextField {
                        id: headerField
                        Layout.fillWidth: true
                        implicitHeight: Theme.controlHeight
                        visible: authCombo.currentIndex === 2
                        placeholderText: "X-API-Key"
                        activeFocusOnTab: true
                        Accessible.name: qsTr("Имя заголовка API-ключа")
                        background: Rectangle {
                            radius: Theme.controlRadius
                            color: Theme.surfaceAlt
                            border.color: headerField.activeFocus ? Theme.cardAccent : Theme.border
                            border.width: 1
                        }
                    }

                    LLOLabel { text: qsTr("API-ключ (только в системном хранилище)"); font: Theme.bodySmall; color: Theme.textSecondary }
                    SecretKeyField {
                        id: keyField
                        Layout.fillWidth: true
                        emptyHint: qsTr("Введите API-ключ (не сохраняется в JSON)")
                    }

                    SliderNumberField {
                        id: timeoutField
                        Layout.fillWidth: true
                        Layout.topMargin: Theme.spacingTiny
                        label: qsTr("Таймаут (с)")
                        from: 5
                        to: 600
                        stepSize: 5
                        value: 300
                    }

                    LLOCheckBox {
                        id: enabledCheck
                        text: qsTr("Включён")
                        checked: true
                        activeFocusOnTab: true
                        Accessible.name: text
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
                            text: qsTr("Сохранить")
                            activeFocusOnTab: true
                            Accessible.name: qsTr("Сохранить провайдера")
                            onClicked: root.saveCurrent()
                        }

                        LLOButton {
                            subtle: true
                            enabled: root.selectedIndex >= 0
                            text: qsTr("Удалить")
                            activeFocusOnTab: true
                            Accessible.name: qsTr("Удалить провайдера")
                            onClicked: {
                                const p = Catalog.providers[root.selectedIndex]
                                const res = Catalog.deleteProvider(p.id)
                                if (!res.ok)
                                    root.formError = res.error
                                else
                                    root.loadProvider(-1)
                            }
                        }
                    }
                }
            }
        }
    }
}
