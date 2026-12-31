pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import GladMediaGen

import "../Common"

Item {
    id: root

    property string targetProviderId: ""
    property string targetModelId: ""
    property string targetMode: ""
    property var targetValues: ({})

    property string previewText: ""
    property string previewError: ""

    readonly property bool _useExplicitTarget: root.targetProviderId.length > 0 && root.targetModelId.length > 0
    readonly property bool _explicitMatchesInspector: root._useExplicitTarget
                                                      && root.targetProviderId === Inspector.selectedProviderId
                                                      && root.targetModelId === Inspector.selectedModelId
    readonly property string effectiveProviderId: root._useExplicitTarget ? root.targetProviderId : Inspector.selectedProviderId
    readonly property string effectiveModelId: root._useExplicitTarget ? root.targetModelId : Inspector.selectedModelId
    readonly property string effectiveMode: (root._useExplicitTarget && !root._explicitMatchesInspector)
                                            ? root.targetMode
                                            : Inspector.selectedMode
    readonly property var effectiveValues: (root._useExplicitTarget && !root._explicitMatchesInspector)
                                           ? root.targetValues
                                           : Inspector.filteredVisibleValues()
    readonly property bool hasEffectiveTarget: root.effectiveProviderId.length > 0 && root.effectiveModelId.length > 0

    function generatePreview() {
        previewError = ""
        previewText = ""
        if (!root.hasEffectiveTarget) {
            previewError = qsTr("Выберите модель в списке слева или в инспекторе.")
            return
        }
        const res = Catalog.buildRequestPreview(
            root.effectiveProviderId,
            root.effectiveModelId,
            root.effectiveMode,
            root.effectiveValues,
            samplePromptField.text)
        if (!res.ok) {
            previewError = res.error !== undefined ? res.error : qsTr("Не удалось построить предпросмотр.")
            return
        }
        let headerLines = ""
        const hdrs = res.headers !== undefined ? res.headers : {}
        for (const key in hdrs)
            headerLines += key + ": " + hdrs[key] + "\n"
        previewText = res.method + " " + res.url + "\n"
                      + headerLines + "\n"
                      + res.bodyJson
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: Theme.spacing

        LLOLabel {
            text: qsTr("Офлайн-предпросмотр запроса (без сети, секреты замаскированы, скрытые поля исключены)")
            font: Theme.bodySmall
            color: Theme.textSecondary
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }

        LLOLabel {
            Layout.fillWidth: true
            text: root.hasEffectiveTarget
                  ? (root.effectiveMode.length > 0
                     ? qsTr("Активная модель: %1 / %2 (%3)")
                           .arg(root.effectiveProviderId)
                           .arg(root.effectiveModelId)
                           .arg(root.effectiveMode)
                     : qsTr("Активная модель: %1 / %2")
                           .arg(root.effectiveProviderId)
                           .arg(root.effectiveModelId))
                  : qsTr("Активная модель не выбрана")
            font: Theme.caption
            color: Theme.textMuted
            wrapMode: Text.NoWrap
            elide: Text.ElideRight
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingSmall

            TextField {
                id: samplePromptField
                Layout.fillWidth: true
                implicitHeight: Theme.controlHeight
                leftPadding: Theme.spacing
                rightPadding: Theme.spacing
                font: Theme.body
                color: Theme.textPrimary
                placeholderTextColor: Theme.textMuted
                placeholderText: qsTr("Тестовый промпт для предпросмотра")
                text: qsTr("Пример запроса")
                activeFocusOnTab: true
                Accessible.name: qsTr("Тестовый промпт для предпросмотра")
                background: Rectangle {
                    radius: Theme.controlRadius
                    color: Theme.surfaceAlt
                    border.color: samplePromptField.activeFocus ? Theme.cardAccent : Theme.border
                    border.width: 1
                }
            }

            LLOButton {
                implicitHeight: Theme.controlHeight
                leftPadding: Theme.spacingMedium
                rightPadding: Theme.spacingMedium
                emphasis: true
                text: qsTr("Построить предпросмотр")
                activeFocusOnTab: true
                Accessible.name: text
                onClicked: root.generatePreview()
            }
        }

        LLOLabel {
            Layout.fillWidth: true
            visible: root.previewError.length > 0
            text: root.previewError
            font: Theme.caption
            color: Theme.error
            wrapMode: Text.WordWrap
        }

        ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true

            TextArea {
                readOnly: true
                selectByMouse: true
                leftPadding: Theme.spacingMedium
                rightPadding: Theme.spacingMedium
                topPadding: Theme.spacing
                bottomPadding: Theme.spacing
                text: root.previewText
                font: Theme.monoSmall
                color: Theme.textPrimary
                wrapMode: TextArea.Wrap
                Accessible.name: qsTr("Предпросмотр HTTP запроса без секретов")
                background: Rectangle {
                    radius: Theme.dialogRadius
                    color: Theme.surfaceSunken
                    border.color: Theme.divider
                    border.width: 1
                }
            }
        }
    }
}
