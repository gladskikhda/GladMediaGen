pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import GladMediaGen

import "../Common"

Rectangle {
    id: cardRoot

    required property string requestId
    required property string createdLocalText
    required property string prompt
    required property string providerId
    required property string modelId
    required property string mode
    required property string paramsSummary
    required property var attachments
    required property string state
    required property string stateLabel
    required property string safeError
    required property bool isActive
    required property bool isUnknown
    required property bool isPartial
    required property bool isPaused
    required property var outputs

    property bool promptExpanded: false

    signal previewImageRequested(var outputObj)
    signal exportOutputRequested(string outputId)
    signal revealOutputRequested(string absPath)
    signal recoverOutputRequested(string requestId, string outputId)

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

        // Header: time, model snapshot, status badge
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingSmall

            LLOLabel {
                text: cardRoot.createdLocalText
                font: Theme.caption
                color: Theme.textMuted
            }

            LLOLabel {
                Layout.fillWidth: true
                text: cardRoot.providerId + " / " + cardRoot.modelId
                      + (cardRoot.mode.length > 0 ? " · " + cardRoot.mode : "")
                font: Theme.caption
                color: Theme.textSecondary
                elide: Text.ElideRight
            }

            Rectangle {
                radius: Theme.controlRadius
                color: cardRoot.state === "succeeded" ? Theme.diffAddedBg
                       : (cardRoot.state === "failed" ? Theme.diffRemovedBg
                       : (cardRoot.isUnknown || cardRoot.isPartial || cardRoot.isPaused
                          ? Theme.warningBg : Theme.surfaceSunken))
                implicitHeight: statusLabel.implicitHeight + 4
                implicitWidth: statusLabel.implicitWidth + 10

                LLOLabel {
                    id: statusLabel
                    anchors.centerIn: parent
                    text: cardRoot.stateLabel
                    font: Theme.caption
                    color: cardRoot.state === "succeeded" ? Theme.diffAddedText
                           : (cardRoot.state === "failed" ? Theme.diffRemovedText
                           : Theme.textPrimary)
                }
            }
        }

        // Prompt with expand/collapse
        LLOLabel {
            Layout.fillWidth: true
            visible: cardRoot.prompt.length > 0
            text: cardRoot.prompt
            font: Theme.body
            color: Theme.textPrimary
            wrapMode: Text.WordWrap
            maximumLineCount: cardRoot.promptExpanded ? -1 : 4
            elide: Text.ElideRight
            Accessible.name: text
        }

        LLOButton {
            visible: cardRoot.prompt.length > 220
            subtle: true
            text: cardRoot.promptExpanded ? qsTr("Свернуть текст") : qsTr("Показать полностью")
            activeFocusOnTab: true
            onClicked: cardRoot.promptExpanded = !cardRoot.promptExpanded
        }

        // Snapshot parameters (never live settings!)
        LLOLabel {
            Layout.fillWidth: true
            visible: cardRoot.paramsSummary.length > 0
            text: cardRoot.paramsSummary
            font: Theme.monoSmall
            color: Theme.textMuted
            wrapMode: Text.WordWrap
        }

        // Input attachment tags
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
                    implicitHeight: attText.implicitHeight + 4
                    implicitWidth: attText.implicitWidth + 8

                    LLOLabel {
                        id: attText
                        anchors.centerIn: parent
                        text: attChip.modelData.tag
                              + (attChip.modelData.missing ? " !" : "")
                        font: Theme.monoSmall
                        color: attChip.modelData.missing ? Theme.error : Theme.textSecondary
                    }
                }
            }
        }

        // Safe error banner
        Rectangle {
            Layout.fillWidth: true
            visible: cardRoot.safeError.length > 0
            color: Theme.warningBg
            radius: Theme.radius
            implicitHeight: errText.implicitHeight + Theme.spacingSmall * 2

            LLOLabel {
                id: errText
                anchors.fill: parent
                anchors.margins: Theme.spacingSmall
                text: cardRoot.safeError
                font: Theme.caption
                color: Theme.error
                wrapMode: Text.WordWrap
            }
        }

        // Outputs
        Repeater {
            model: cardRoot.outputs

            delegate: ColumnLayout {
                id: outCol
                required property var modelData
                Layout.fillWidth: true
                spacing: Theme.spacingTiny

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

                        LLOLabel {
                            Layout.fillWidth: true
                            text: qsTr("Файл недоступен: %1").arg(outCol.modelData.absPath)
                            font: Theme.monoSmall
                            color: Theme.error
                            wrapMode: Text.WrapAnywhere
                        }

                        LLOButton {
                            text: qsTr("Найти файл…")
                            activeFocusOnTab: true
                            Accessible.name: qsTr("Найти и проверить файл по хешу")
                            onClicked: cardRoot.recoverOutputRequested(cardRoot.requestId, outCol.modelData.id)
                        }
                    }
                }

                // Image output preview
                Item {
                    visible: outCol.modelData.missing !== true && outCol.modelData.kind === "image"
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.min(280, Math.max(120, imgPreview.paintedHeight))
                    implicitHeight: 200

                    Image {
                        id: imgPreview
                        anchors.left: parent.left
                        anchors.top: parent.top
                        anchors.bottom: parent.bottom
                        width: Math.min(parent.width, 460)
                        fillMode: Image.PreserveAspectFit
                        source: outCol.modelData.fileUrl
                        sourceSize.width: 480
                        asynchronous: true
                    }

                    MouseArea {
                        anchors.fill: imgPreview
                        cursorShape: Qt.PointingHandCursor
                        Accessible.role: Accessible.Button
                        Accessible.name: qsTr("Открыть изображение крупно")
                        onClicked: cardRoot.previewImageRequested(outCol.modelData)
                    }
                }

                // Video / audio lazy player
                VideoAudioPlayer {
                    Layout.fillWidth: true
                    visible: outCol.modelData.missing !== true
                             && (outCol.modelData.kind === "video" || outCol.modelData.kind === "audio")
                    fileUrl: outCol.modelData.fileUrl
                    absPath: outCol.modelData.absPath
                    mime: outCol.modelData.mime
                    kind: outCol.modelData.kind
                    formattedSize: outCol.modelData.formattedSize
                }

                // Output actions
                RowLayout {
                    visible: outCol.modelData.missing !== true
                    spacing: Theme.spacingSmall

                    LLOButton {
                        subtle: true
                        text: qsTr("Показать в папке")
                        activeFocusOnTab: true
                        Accessible.name: text
                        onClicked: cardRoot.revealOutputRequested(outCol.modelData.absPath)
                    }
                    LLOButton {
                        subtle: true
                        text: qsTr("Сохранить как…")
                        activeFocusOnTab: true
                        Accessible.name: text
                        onClicked: cardRoot.exportOutputRequested(outCol.modelData.id)
                    }
                    LLOLabel {
                        text: outCol.modelData.formattedSize
                        font: Theme.caption
                        color: Theme.textMuted
                    }
                }
            }
        }

        // Card-level actions
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingSmall

            LLOButton {
                subtle: true
                text: qsTr("Повторить")
                activeFocusOnTab: true
                Accessible.name: qsTr("Восстановить запрос в редактор без отправки")
                onClicked: History.requestRerun(cardRoot.requestId)
            }

            LLOButton {
                subtle: true
                visible: cardRoot.isActive
                text: qsTr("Остановить наблюдение")
                activeFocusOnTab: true
                onClicked: History.requestStopTracking(cardRoot.requestId)
            }

            LLOButton {
                subtle: true
                visible: cardRoot.isUnknown || cardRoot.isPaused
                text: qsTr("Проверить статус")
                activeFocusOnTab: true
                onClicked: History.requestResumeJob(cardRoot.requestId)
            }

            Item { Layout.fillWidth: true }
        }
    }
}
