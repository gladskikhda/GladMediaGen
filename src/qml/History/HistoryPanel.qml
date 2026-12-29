pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

import GladMediaGen

import "../Common"

Item {
    id: panelRoot

    signal createChatRequested()

    property bool _atBottom: true
    property bool _hasUnreadNew: false
    property string _pendingExportOutputId: ""
    property string _pendingRecoverRequestId: ""
    property string _pendingRecoverOutputId: ""

    function updateAtBottom() {
        const dist = historyList.contentHeight - (historyList.contentY + historyList.height)
        panelRoot._atBottom = (historyList.count === 0) || (dist <= 48)
        if (panelRoot._atBottom)
            panelRoot._hasUnreadNew = false
    }

    function scrollToLatest() {
        historyList.positionViewAtEnd()
        panelRoot._hasUnreadNew = false
        panelRoot._atBottom = true
    }

    Connections {
        target: History
        function onNewEntryArrived() {
            // R03: never jump reading position if user scrolled up to read history.
            if (panelRoot._atBottom) {
                Qt.callLater(panelRoot.scrollToLatest)
            } else {
                panelRoot._hasUnreadNew = true
            }
        }
        function onChatChanged() {
            panelRoot._hasUnreadNew = false
            Qt.callLater(panelRoot.scrollToLatest)
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.spacingMedium
        spacing: Theme.spacing

        LLOLabel {
            text: qsTr("История чата")
            font: Theme.captionUpper
            color: Theme.textSecondary
            Accessible.name: text
        }

        // Read-only project banner
        Rectangle {
            Layout.fillWidth: true
            visible: Workspace.selectedProjectReadOnly
            color: Theme.warningBg
            radius: Theme.radius
            implicitHeight: roLabel.implicitHeight + Theme.spacing * 2

            LLOLabel {
                id: roLabel
                anchors.fill: parent
                anchors.margins: Theme.spacing
                text: Workspace.readOnlyBannerText
                font: Theme.caption
                color: Theme.textPrimary
                wrapMode: Text.WrapAnywhere
                Accessible.name: text
            }
        }

        // Notice / error strip
        Rectangle {
            Layout.fillWidth: true
            visible: History.lastError.length > 0 || History.lastNotice.length > 0
            color: History.lastError.length > 0 ? Theme.warningBg : Theme.surfaceSunken
            radius: Theme.radius
            implicitHeight: msgRow.implicitHeight + Theme.spacingSmall * 2

            RowLayout {
                id: msgRow
                anchors.fill: parent
                anchors.margins: Theme.spacingSmall
                spacing: Theme.spacingSmall

                LLOLabel {
                    Layout.fillWidth: true
                    text: History.lastError.length > 0 ? History.lastError : History.lastNotice
                    font: Theme.caption
                    color: History.lastError.length > 0 ? Theme.error : Theme.textSecondary
                    wrapMode: Text.WrapAnywhere
                }

                IconToolButton {
                    iconName: "x"
                    iconSize: Theme.iconSizeSmall
                    implicitHeight: 20
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Скрыть сообщение")
                    Accessible.name: ToolTip.text
                    onClicked: History.clearMessages()
                }
            }
        }

        // Empty chat CTA when project is selected without active chat
        ColumnLayout {
            Layout.fillWidth: true
            visible: Workspace.hasProjects && Workspace.selectedProjectId.length > 0 && !Workspace.hasActiveChat
            spacing: Theme.spacing

            LLOLabel {
                Layout.fillWidth: true
                text: qsTr("В выбранном проекте нет активного чата. Создайте чат, чтобы начать работу.")
                color: Theme.textSecondary
                wrapMode: Text.WordWrap
                Accessible.name: text
            }

            LLOButton {
                emphasis: true
                text: qsTr("Создать чат")
                enabled: !Workspace.selectedProjectReadOnly
                activeFocusOnTab: true
                Accessible.name: text
                onClicked: panelRoot.createChatRequested()
            }
        }

        // Empty history state
        LLOLabel {
            Layout.fillWidth: true
            visible: Workspace.hasActiveChat && historyList.count === 0
            text: qsTr("История пока пуста. Введите запрос в редакторе ниже и нажмите «Генерировать».")
            color: Theme.textMuted
            font: Theme.bodySmall
            wrapMode: Text.WordWrap
        }

        // Paginated history feed
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: Workspace.hasActiveChat && historyList.count > 0

            ListView {
                id: historyList
                anchors.fill: parent
                clip: true
                spacing: Theme.spacing
                model: History.entriesModel
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {}

                onContentYChanged: panelRoot.updateAtBottom()
                onContentHeightChanged: panelRoot.updateAtBottom()

                header: Item {
                    width: historyList.width
                    height: History.hasMoreOlder ? loadOlderBtn.implicitHeight + Theme.spacing : 0
                    visible: History.hasMoreOlder

                    LLOButton {
                        id: loadOlderBtn
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.top: parent.top
                        subtle: true
                        text: qsTr("Загрузить более старые записи")
                        activeFocusOnTab: true
                        Accessible.name: text
                        onClicked: {
                            const prevHeight = historyList.contentHeight
                            const prevY = historyList.contentY
                            if (History.loadOlder()) {
                                Qt.callLater(function() {
                                    historyList.contentY = prevY + (historyList.contentHeight - prevHeight)
                                })
                            }
                        }
                    }
                }

                delegate: HistoryEntryCard {
                    width: historyList.width - Theme.spacingSmall
                    onPreviewImageRequested: (outputObj) => imageViewer.openOutput(outputObj)
                    onExportOutputRequested: (outputId) => {
                        panelRoot._pendingExportOutputId = outputId
                        exportDialog.open()
                    }
                    onRevealOutputRequested: (absPath) => History.revealOutputInFolder(absPath)
                    onRecoverOutputRequested: (requestId, outputId) => {
                        panelRoot._pendingRecoverRequestId = requestId
                        panelRoot._pendingRecoverOutputId = outputId
                        recoverDialog.open()
                    }
                }
            }

            // Floating jump-to-latest pill when scrolled up or new result arrived
            LLOButton {
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: parent.bottom
                anchors.bottomMargin: Theme.spacingSmall
                visible: historyList.count > 0 && (!panelRoot._atBottom || panelRoot._hasUnreadNew)
                emphasis: panelRoot._hasUnreadNew
                text: panelRoot._hasUnreadNew ? qsTr("Новый результат ↓") : qsTr("К последнему ↓")
                activeFocusOnTab: true
                Accessible.name: text
                onClicked: panelRoot.scrollToLatest()
            }
        }

        Item {
            Layout.fillHeight: true
            visible: !(Workspace.hasActiveChat && historyList.count > 0)
        }
    }

    ImageViewerDialog {
        id: imageViewer
        onExportRequested: (outputId) => {
            panelRoot._pendingExportOutputId = outputId
            exportDialog.open()
        }
        onRevealRequested: (absPath) => History.revealOutputInFolder(absPath)
    }

    FileDialog {
        id: exportDialog
        title: qsTr("Сохранить результат как…")
        fileMode: FileDialog.SaveFile
        onAccepted: {
            if (panelRoot._pendingExportOutputId.length > 0)
                History.exportOutputAs(panelRoot._pendingExportOutputId, selectedFile.toString(), true)
        }
    }

    FileDialog {
        id: recoverDialog
        title: qsTr("Найти отсутствующий файл (будет проверен SHA-256)")
        fileMode: FileDialog.OpenFile
        onAccepted: {
            if (panelRoot._pendingRecoverRequestId.length > 0 && panelRoot._pendingRecoverOutputId.length > 0) {
                History.recoverMissingOutput(
                    panelRoot._pendingRecoverRequestId,
                    panelRoot._pendingRecoverOutputId,
                    selectedFile.toString())
            }
        }
    }
}
