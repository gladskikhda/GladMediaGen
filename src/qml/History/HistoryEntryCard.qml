pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import GladMediaGen

import GladUI

Rectangle {
    id: cardRoot

    required property string requestId
    required property string createdLocalText
    required property string prompt
    required property string providerId
    required property string modelId
    required property string modelShortName
    required property string mode
    required property string paramsSummary
    required property string aspectRatio
    required property string resolution
    required property string durationText
    required property var attachments
    required property string state
    required property string stateLabel
    required property string safeError
    required property bool isActive
    required property bool isUnknown
    required property bool isPartial
    required property bool isPaused
    required property var outputs

    property real listContentY: 0
    property real listHeight: 600
    property string activeVideoKey: ""
    property bool promptExpanded: false

    readonly property bool hasLongPrompt: cardRoot.prompt.length > 220
    readonly property bool inViewport: (cardRoot.y + cardRoot.height) > cardRoot.listContentY
                                       && cardRoot.y < (cardRoot.listContentY + cardRoot.listHeight)
    readonly property string modelTooltip: cardRoot.providerId + " / " + cardRoot.modelId
                                           + (cardRoot.mode.length > 0 ? " · " + cardRoot.mode : "")

    signal previewImageRequested(var outputObj)
    signal exportOutputRequested(string outputId)
    signal revealOutputRequested(string absPath)
    signal recoverOutputRequested(string requestId, string outputId)
    signal deleteEntryRequested(string requestId)
    signal videoActivated(string playerKey)

    radius: Theme.cardRadius
    color: Theme.cardSurface
    border.color: Theme.cardBorder
    border.width: 1
    implicitHeight: contentCol.implicitHeight + Theme.spacingMedium * 2

    ColumnLayout {
        id: contentCol
        anchors.fill: parent
        anchors.margins: Theme.spacingMedium
        spacing: Theme.spacingSmall

        // Prompt header with optional non-succeeded status badge
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingSmall
            visible: cardRoot.prompt.length > 0 || cardRoot.state !== "succeeded"

            Item {
                Layout.fillWidth: true
                visible: cardRoot.prompt.length > 0
                implicitHeight: promptText.implicitHeight

                GladLabel {
                    id: promptText
                    width: parent.width
                    text: cardRoot.prompt
                    font: Theme.body
                    color: Theme.textPrimary
                    wrapMode: Text.WordWrap
                    maximumLineCount: cardRoot.promptExpanded ? -1 : 4
                    elide: Text.ElideRight
                    Accessible.name: text
                }

                // Subtle bottom fade when long prompt is collapsed (gvg08)
                Rectangle {
                    visible: cardRoot.hasLongPrompt && !cardRoot.promptExpanded
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    height: 22
                    gradient: Gradient {
                        GradientStop {
                            position: 0.0
                            color: Qt.rgba(Theme.cardSurface.r, Theme.cardSurface.g, Theme.cardSurface.b, 0.0)
                        }
                        GradientStop {
                            position: 1.0
                            color: Theme.cardSurface
                        }
                    }
                }
            }

            Item {
                Layout.fillWidth: true
                visible: cardRoot.prompt.length === 0
            }

            Rectangle {
                visible: cardRoot.state !== "succeeded"
                Layout.alignment: Qt.AlignTop
                radius: Theme.controlRadius
                color: cardRoot.state === "failed" ? Theme.diffRemovedBg
                       : (cardRoot.isUnknown || cardRoot.isPartial || cardRoot.isPaused
                          ? Theme.warningBg : Theme.surfaceSunken)
                implicitHeight: statusLabel.implicitHeight + 4
                implicitWidth: statusLabel.implicitWidth + 10

                GladLabel {
                    id: statusLabel
                    anchors.centerIn: parent
                    text: cardRoot.stateLabel
                    font: Theme.caption
                    color: cardRoot.state === "failed" ? Theme.diffRemovedText : Theme.textPrimary
                }
            }
        }

        // Collapse / expand toggle + copy prompt icon for prompt block
        RowLayout {
            Layout.fillWidth: true
            visible: cardRoot.hasLongPrompt || (cardRoot.attachments !== undefined && cardRoot.attachments.length > 0)
            spacing: Theme.spacingSmall

            ToolButton {
                id: expandBtn
                visible: cardRoot.hasLongPrompt
                leftPadding: 0
                rightPadding: 6
                topPadding: 0
                bottomPadding: 0
                implicitHeight: 20
                hoverEnabled: true
                activeFocusOnTab: true
                text: cardRoot.promptExpanded ? qsTr("Свернуть") : qsTr("Показать больше")
                font: Theme.caption
                Accessible.name: text
                onClicked: cardRoot.promptExpanded = !cardRoot.promptExpanded
                background: Item {}
                contentItem: Text {
                    text: expandBtn.text
                    font: expandBtn.font
                    color: expandBtn.hovered ? Theme.cardAccent : Theme.textSecondary
                }
            }

            Flow {
                Layout.fillWidth: true
                visible: cardRoot.attachments !== undefined && cardRoot.attachments.length > 0
                spacing: Theme.spacingTiny

                Repeater {
                    model: cardRoot.attachments
                    delegate: Rectangle {
                        id: attChip
                        required property var modelData
                        radius: Theme.controlRadius
                        color: attChip.modelData.missing ? Theme.warningBg : Theme.surfaceSunken
                        implicitHeight: attText.implicitHeight + 3
                        implicitWidth: attText.implicitWidth + 8

                        GladLabel {
                            id: attText
                            anchors.centerIn: parent
                            text: attChip.modelData.tag + (attChip.modelData.missing ? " !" : "")
                            font: Theme.monoSmall
                            color: attChip.modelData.missing ? Theme.error : Theme.textSecondary
                        }
                    }
                }
            }

            IconToolButton {
                visible: cardRoot.prompt.length > 0
                iconName: "clipboard-copy"
                iconSize: Theme.iconSizeSmall
                implicitHeight: 20
                ToolTip.visible: hovered
                ToolTip.text: qsTr("Копировать текст запроса")
                activeFocusOnTab: true
                Accessible.name: ToolTip.text
                onClicked: History.copyTextToClipboard(cardRoot.prompt)
            }
        }

        // Safe error banner
        Rectangle {
            Layout.fillWidth: true
            visible: cardRoot.safeError.length > 0
            color: Theme.warningBg
            radius: Theme.radius
            implicitHeight: errText.implicitHeight + Theme.spacingSmall * 2

            GladLabel {
                id: errText
                anchors.fill: parent
                anchors.margins: Theme.spacingSmall
                text: cardRoot.safeError
                font: Theme.caption
                color: Theme.error
                wrapMode: Text.WordWrap
            }
        }

        // Outputs (each with laconic icon toolbar + right-side meta pills)
        Repeater {
            model: cardRoot.outputs

            delegate: ColumnLayout {
                id: outCol
                required property int index
                required property var modelData
                Layout.fillWidth: true
                spacing: Theme.spacingSmall

                // Missing output file state (R03)
                Rectangle {
                    Layout.fillWidth: true
                    visible: outCol.modelData.missing === true
                    color: Theme.warningBg
                    radius: Theme.radius
                    implicitHeight: missingRow.implicitHeight + Theme.spacingSmall * 2

                    RowLayout {
                        id: missingRow
                        anchors.fill: parent
                        anchors.margins: Theme.spacingSmall
                        spacing: Theme.spacingSmall

                        GladLabel {
                            Layout.fillWidth: true
                            text: qsTr("Файл недоступен: %1").arg(outCol.modelData.absPath)
                            font: Theme.monoSmall
                            color: Theme.error
                            wrapMode: Text.WrapAnywhere
                        }

                        GladButton {
                            text: qsTr("Найти файл…")
                            activeFocusOnTab: true
                            Accessible.name: qsTr("Найти и проверить файл по хешу")
                            onClicked: cardRoot.recoverOutputRequested(cardRoot.requestId, outCol.modelData.id)
                        }
                    }
                }

                // Image output preview (sized from natural aspect ratio without paintedHeight feedback loop)
                Rectangle {
                    id: imgFrame
                    visible: outCol.modelData.missing !== true && outCol.modelData.kind === "image"
                    readonly property real maxPreviewW: Math.max(160, Math.min(outCol.width, 480))
                    readonly property real maxPreviewH: 270
                    readonly property real naturalRatio: (imgPreview.implicitWidth > 0 && imgPreview.implicitHeight > 0)
                                                         ? (imgPreview.implicitWidth / imgPreview.implicitHeight)
                                                         : (16.0 / 9.0)
                    readonly property int fittedWidth: Math.max(96, Math.round(Math.min(maxPreviewW, maxPreviewH * naturalRatio)))
                    readonly property int fittedHeight: Math.max(72, Math.round(fittedWidth / naturalRatio))

                    Layout.preferredWidth: fittedWidth
                    Layout.preferredHeight: fittedHeight
                    radius: Theme.dialogRadius
                    color: Theme.surfaceSunken
                    border.color: Theme.divider
                    border.width: 1
                    clip: true

                    Image {
                        id: imgPreview
                        anchors.fill: parent
                        anchors.margins: 1
                        fillMode: Image.PreserveAspectFit
                        horizontalAlignment: Image.AlignLeft
                        verticalAlignment: Image.AlignTop
                        source: (outCol.modelData.missing !== true && outCol.modelData.kind === "image")
                                ? outCol.modelData.fileUrl
                                : ""
                        sourceSize.width: 960
                        asynchronous: true
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        Accessible.role: Accessible.Button
                        Accessible.name: qsTr("Открыть изображение крупно")
                        onClicked: cardRoot.previewImageRequested(outCol.modelData)
                    }
                }

                // Inline video / audio lazy player (single-active & viewport stop)
                VideoAudioPlayer {
                    Layout.fillWidth: true
                    Layout.maximumWidth: 480
                    visible: outCol.modelData.missing !== true
                             && (outCol.modelData.kind === "video" || outCol.modelData.kind === "audio")
                    fileUrl: outCol.modelData.fileUrl
                    absPath: outCol.modelData.absPath
                    mime: outCol.modelData.mime
                    kind: outCol.modelData.kind
                    formattedSize: outCol.modelData.formattedSize
                    thumbnailUrl: outCol.modelData.thumbnailUrl !== undefined ? String(outCol.modelData.thumbnailUrl) : ""
                    playerKey: cardRoot.requestId + ":" + outCol.modelData.id
                    activePlayerKey: cardRoot.activeVideoKey
                    inViewport: cardRoot.inViewport
                    onActivationRequested: (k) => cardRoot.videoActivated(k)
                }

                // Laconic action bar (left: icon buttons with tooltips; right: compact info pills)
                RowLayout {
                    Layout.fillWidth: true
                    visible: outCol.modelData.missing !== true || outCol.index === cardRoot.outputs.length - 1
                    spacing: Theme.spacingTiny

                    IconToolButton {
                        visible: outCol.modelData.missing !== true
                        iconName: "clipboard-copy"
                        iconSize: Theme.iconSizeSmall
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("Копировать файл")
                        activeFocusOnTab: true
                        Accessible.name: ToolTip.text
                        onClicked: History.copyOutputFileToClipboard(outCol.modelData.absPath)
                    }

                    IconToolButton {
                        visible: outCol.modelData.missing !== true
                        iconName: "download"
                        iconSize: Theme.iconSizeSmall
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("Сохранить как…")
                        activeFocusOnTab: true
                        Accessible.name: ToolTip.text
                        onClicked: cardRoot.exportOutputRequested(outCol.modelData.id)
                    }

                    IconToolButton {
                        visible: outCol.modelData.missing !== true
                        iconName: "folder"
                        iconSize: Theme.iconSizeSmall
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("Показать в папке")
                        activeFocusOnTab: true
                        Accessible.name: ToolTip.text
                        onClicked: cardRoot.revealOutputRequested(outCol.modelData.absPath)
                    }

                    IconToolButton {
                        iconName: "rotate-ccw"
                        iconSize: Theme.iconSizeSmall
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("Повторить запрос")
                        activeFocusOnTab: true
                        Accessible.name: qsTr("Восстановить запрос в редактор без отправки")
                        onClicked: History.requestRerun(cardRoot.requestId)
                    }

                    IconToolButton {
                        visible: outCol.index === cardRoot.outputs.length - 1
                                 && !cardRoot.isActive
                                 && !Workspace.selectedProjectReadOnly
                        iconName: "trash-2"
                        iconSize: Theme.iconSizeSmall
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("Удалить запись из истории")
                        activeFocusOnTab: true
                        Accessible.name: ToolTip.text
                        onClicked: cardRoot.deleteEntryRequested(cardRoot.requestId)
                    }

                    Item { Layout.fillWidth: true }

                    MetaPill {
                        visible: cardRoot.modelShortName.length > 0
                        text: cardRoot.modelShortName
                        tooltip: cardRoot.modelTooltip
                    }

                    MetaPill {
                        visible: cardRoot.aspectRatio.length > 0
                        text: cardRoot.aspectRatio
                    }

                    MetaPill {
                        visible: cardRoot.resolution.length > 0
                        text: cardRoot.resolution
                    }

                    MetaPill {
                        visible: cardRoot.durationText.length > 0
                        text: cardRoot.durationText
                    }

                    GladLabel {
                        Layout.leftMargin: Theme.spacingTiny
                        text: cardRoot.createdLocalText
                        font: Theme.caption
                        color: Theme.textMuted
                    }
                }
            }
        }

        // Card-level footer for entries without outputs (queued / failed / paused / unknown)
        RowLayout {
            Layout.fillWidth: true
            visible: cardRoot.outputs === undefined || cardRoot.outputs.length === 0
            spacing: Theme.spacingSmall

            IconToolButton {
                iconName: "rotate-ccw"
                iconSize: Theme.iconSizeSmall
                ToolTip.visible: hovered
                ToolTip.text: qsTr("Повторить запрос")
                activeFocusOnTab: true
                Accessible.name: qsTr("Восстановить запрос в редактор без отправки")
                onClicked: History.requestRerun(cardRoot.requestId)
            }

            IconToolButton {
                visible: !cardRoot.isActive && !Workspace.selectedProjectReadOnly
                iconName: "trash-2"
                iconSize: Theme.iconSizeSmall
                ToolTip.visible: hovered
                ToolTip.text: qsTr("Удалить запись из истории")
                activeFocusOnTab: true
                Accessible.name: ToolTip.text
                onClicked: cardRoot.deleteEntryRequested(cardRoot.requestId)
            }

            GladButton {
                implicitHeight: Theme.controlHeight
                leftPadding: Theme.spacingMedium
                rightPadding: Theme.spacingMedium
                visible: cardRoot.isActive
                text: qsTr("Остановить наблюдение")
                activeFocusOnTab: true
                onClicked: History.requestStopTracking(cardRoot.requestId)
            }

            GladButton {
                implicitHeight: Theme.controlHeight
                leftPadding: Theme.spacingMedium
                rightPadding: Theme.spacingMedium
                visible: cardRoot.isUnknown || cardRoot.isPaused
                text: qsTr("Проверить статус")
                activeFocusOnTab: true
                onClicked: History.requestResumeJob(cardRoot.requestId)
            }

            Item { Layout.fillWidth: true }

            MetaPill {
                visible: cardRoot.modelShortName.length > 0
                text: cardRoot.modelShortName
                tooltip: cardRoot.modelTooltip
            }

            MetaPill {
                visible: cardRoot.aspectRatio.length > 0
                text: cardRoot.aspectRatio
            }

            MetaPill {
                visible: cardRoot.resolution.length > 0
                text: cardRoot.resolution
            }

            MetaPill {
                visible: cardRoot.durationText.length > 0
                text: cardRoot.durationText
            }

            GladLabel {
                Layout.leftMargin: Theme.spacingTiny
                text: cardRoot.createdLocalText
                font: Theme.caption
                color: Theme.textMuted
            }
        }
    }

    component MetaPill: Rectangle {
        id: pillRoot
        property string text: ""
        property string tooltip: ""

        radius: Theme.controlRadius
        color: Theme.surfaceSunken
        implicitHeight: pillLabel.implicitHeight + 4
        implicitWidth: pillLabel.implicitWidth + 10

        HoverHandler { id: pillHover }
        ToolTip.visible: pillHover.hovered && pillRoot.tooltip.length > 0
        ToolTip.text: pillRoot.tooltip
        ToolTip.delay: 300

        GladLabel {
            id: pillLabel
            anchors.centerIn: parent
            text: pillRoot.text
            font: Theme.caption
            color: Theme.textSecondary
        }
    }
}
