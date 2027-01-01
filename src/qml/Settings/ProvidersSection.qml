pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import GladMediaGen

import GladUI

Item {
    id: root

    property int selectedIndex: -1
    property string formError: ""

    onVisibleChanged: {
        if (visible && root.selectedIndex < 0 && idField.text.length === 0 && Catalog.providers.length > 0) {
            Qt.callLater(function() {
                if (root.selectedIndex < 0 && Catalog.providers.length > 0)
                    root.loadProvider(0)
            })
        }
    }

    function loadProvider(index) {
        selectedIndex = index
        formError = ""
        revealKeyCheck.checked = false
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

        // Secret store backend warning
        Rectangle {
            Layout.fillWidth: true
            visible: Catalog.secretStoreWarning.length > 0
            color: Theme.warningBg
            radius: Theme.radius
            implicitHeight: ssWarn.implicitHeight + Theme.spacingSmall * 2

            GladLabel {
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

            // Left column: Provider list + aligned bottom buttons
            ColumnLayout {
                Layout.preferredWidth: 190
                Layout.minimumWidth: 165
                Layout.maximumWidth: 215
                Layout.fillWidth: false
                Layout.fillHeight: true
                spacing: Theme.spacingSmall

                GladLabel {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 20
                    verticalAlignment: Text.AlignVCenter
                    text: qsTr("Список провайдеров")
                    font: Theme.bodySmall
                    color: Theme.textSecondary
                    wrapMode: Text.NoWrap
                    elide: Text.ElideRight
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
                            height: 44
                            leftPadding: Theme.spacing
                            rightPadding: Theme.spacing
                            topPadding: 4
                            bottomPadding: 4
                            highlighted: pRow.index === root.selectedIndex
                            onClicked: root.loadProvider(pRow.index)
                            background: Rectangle {
                                radius: Theme.radius
                                color: pRow.highlighted ? Theme.selected
                                                        : (pRow.hovered ? Theme.surfaceSunken : "transparent")
                            }
                            contentItem: ColumnLayout {
                                spacing: 1

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: Theme.spacingTiny

                                    GladLabel {
                                        Layout.fillWidth: true
                                        text: pRow.modelData.id
                                        font: Theme.bodySmall
                                        color: pRow.modelData.enabled ? Theme.textPrimary : Theme.textMuted
                                        wrapMode: Text.NoWrap
                                        elide: Text.ElideRight
                                    }

                                    GladLabel {
                                        visible: pRow.modelData.requiresTrust === true
                                        text: "!"
                                        font: Theme.caption
                                        color: Theme.warning
                                    }
                                }

                                GladLabel {
                                    Layout.fillWidth: true
                                    text: qsTr("%1 · %2")
                                          .arg(pRow.modelData.auth)
                                          .arg(pRow.modelData.enabled ? qsTr("вкл") : qsTr("выкл"))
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
                        visible: Catalog.providers.length === 0
                        text: qsTr("Нет провайдеров")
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
                        text: qsTr("+ Добавить")
                        activeFocusOnTab: true
                        Accessible.name: qsTr("Добавить провайдера")
                        onClicked: root.loadProvider(-1)
                    }

                    GladButton {
                        implicitHeight: Theme.controlHeight
                        leftPadding: Theme.spacingMedium
                        rightPadding: Theme.spacingMedium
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

            // Right column: Framed provider form + aligned bottom action bar
            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: Theme.spacingSmall

                GladLabel {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 20
                    verticalAlignment: Text.AlignVCenter
                    text: root.selectedIndex >= 0 ? qsTr("Параметры подключения") : qsTr("Новый провайдер")
                    font: Theme.bodySmall
                    color: Theme.textSecondary
                    wrapMode: Text.NoWrap
                    elide: Text.ElideRight
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    color: Theme.surfaceAlt
                    border.color: Theme.border
                    border.width: 1
                    radius: Theme.dialogRadius
                    clip: true

                    ScrollView {
                        id: formScroll
                        anchors.fill: parent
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
                                    text: qsTr("ID провайдера")
                                    font: Theme.bodySmall
                                    color: Theme.textSecondary
                                }
                                TextField {
                                    id: idField
                                    Layout.fillWidth: true
                                    implicitHeight: Theme.controlHeight
                                    leftPadding: Theme.spacing
                                    rightPadding: Theme.spacing
                                    font: Theme.body
                                    color: Theme.textPrimary
                                    placeholderTextColor: Theme.textMuted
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
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: Theme.spacingSmall

                                GladLabel {
                                    text: qsTr("Origin (только HTTPS)")
                                    font: Theme.bodySmall
                                    color: Theme.textSecondary
                                }
                                TextField {
                                    id: originField
                                    Layout.fillWidth: true
                                    implicitHeight: Theme.controlHeight
                                    leftPadding: Theme.spacing
                                    rightPadding: Theme.spacing
                                    font: Theme.body
                                    color: Theme.textPrimary
                                    placeholderTextColor: Theme.textMuted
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
                                        GladLabel {
                                            Layout.fillWidth: true
                                            text: qsTr("Адрес не подтверждён (новый или изменённый origin).")
                                            font: Theme.caption
                                            color: Theme.textPrimary
                                            wrapMode: Text.WordWrap
                                        }
                                        GladButton {
                                            implicitHeight: Theme.controlHeight
                                            leftPadding: Theme.spacingMedium
                                            rightPadding: Theme.spacingMedium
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
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: Theme.spacingSmall

                                GladLabel {
                                    text: qsTr("Аутентификация")
                                    font: Theme.bodySmall
                                    color: Theme.textSecondary
                                }
                                GladComboBox {
                                    id: authCombo
                                    Layout.fillWidth: true
                                    model: ["none", "bearer", "apiKeyHeader"]
                                    activeFocusOnTab: true
                                    Accessible.name: qsTr("Тип аутентификации")
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                visible: authCombo.currentIndex === 2
                                spacing: Theme.spacingSmall

                                GladLabel {
                                    text: qsTr("Имя заголовка API-ключа")
                                    font: Theme.bodySmall
                                    color: Theme.textSecondary
                                }
                                TextField {
                                    id: headerField
                                    Layout.fillWidth: true
                                    implicitHeight: Theme.controlHeight
                                    leftPadding: Theme.spacing
                                    rightPadding: Theme.spacing
                                    font: Theme.body
                                    color: Theme.textPrimary
                                    placeholderTextColor: Theme.textMuted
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
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: Theme.spacingSmall

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: Theme.spacing

                                    GladLabel {
                                        Layout.fillWidth: true
                                        text: qsTr("API-ключ (только в системном хранилище)")
                                        font: Theme.bodySmall
                                        color: Theme.textSecondary
                                        wrapMode: Text.NoWrap
                                        elide: Text.ElideRight
                                    }

                                    GladCheckBox {
                                        id: revealKeyCheck
                                        text: qsTr("Показать")
                                        font: Theme.caption
                                        activeFocusOnTab: true
                                        Accessible.name: qsTr("Показать введённый API-ключ")
                                    }
                                }

                                SecretKeyField {
                                    id: keyField
                                    Layout.fillWidth: true
                                    revealed: revealKeyCheck.checked
                                    emptyHint: qsTr("Введите API-ключ (не сохраняется в JSON)")
                                }
                            }

                            SliderNumberField {
                                id: timeoutField
                                Layout.fillWidth: true
                                label: qsTr("Таймаут (с)")
                                from: 5
                                to: 600
                                stepSize: 5
                                value: 300
                            }

                            GladCheckBox {
                                id: enabledCheck
                                text: qsTr("Включён")
                                checked: true
                                activeFocusOnTab: true
                                Accessible.name: text
                            }

                            GladLabel {
                                Layout.fillWidth: true
                                visible: root.formError.length > 0
                                text: root.formError
                                font: Theme.caption
                                color: Theme.error
                                wrapMode: Text.WordWrap
                            }
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.spacingSmall

                    GladButton {
                        implicitHeight: Theme.controlHeight
                        leftPadding: Theme.spacingLarge
                        rightPadding: Theme.spacingLarge
                        emphasis: true
                        text: qsTr("Сохранить")
                        activeFocusOnTab: true
                        Accessible.name: qsTr("Сохранить провайдера")
                        onClicked: root.saveCurrent()
                    }

                    Item { Layout.fillWidth: true }

                    GladButton {
                        implicitHeight: Theme.controlHeight
                        leftPadding: Theme.spacingMedium
                        rightPadding: Theme.spacingMedium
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
