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
    property bool _stickToBottom: true
    property bool _scrollingProgrammatically: false
    property bool _hasUnreadNew: false
    property string activeVideoKey: ""
    property string _pendingExportOutputId: ""
    property string _pendingRecoverRequestId: ""
    property string _pendingRecoverOutputId: ""

    function updateAtBottom() {
        if (panelRoot._scrollingProgrammatically)
            return
        const maxY = historyList.originY + historyList.contentHeight + historyList.bottomMargin - historyList.height
        const dist = maxY - historyList.contentY
        panelRoot._atBottom = (historyList.count === 0) || historyList.atYEnd || (dist <= 48)
        panelRoot._stickToBottom = panelRoot._atBottom
        if (panelRoot._atBottom)
            panelRoot._hasUnreadNew = false
    }

    function scrollToLatest() {
        panelRoot._scrollingProgrammatically = true
        if (historyList.count > 0) {
            historyList.positionViewAtIndex(historyList.count - 1, ListView.End)
            const targetY = historyList.originY + historyList.contentHeight + historyList.bottomMargin - historyList.height
            if (targetY > historyList.originY - historyList.topMargin)
                historyList.contentY = targetY
        }
        panelRoot._hasUnreadNew = false
        panelRoot._atBottom = true
        panelRoot._stickToBottom = true
        panelRoot._scrollingProgrammatically = false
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
            panelRoot._stickToBottom = true
            panelRoot.activeVideoKey = ""
            Qt.callLater(panelRoot.scrollToLatest)
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Unified 36px section header strip aligned with left & right panels
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: Theme.panelMenuHeight
            color: Theme.surface

            LLOLabel {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                anchors.leftMargin: Theme.spacingMedium
                anchors.rightMargin: Theme.spacingMedium
                text: qsTr("История чата")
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

        // Read-only project banner
        Rectangle {
            Layout.fillWidth: true
            Layout.leftMargin: Theme.spacingMedium
            Layout.rightMargin: Theme.spacingMedium
            Layout.topMargin: Theme.spacing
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

        // Error strip (only actual errors, no routine info notices)
        Rectangle {
            Layout.fillWidth: true
            Layout.leftMargin: Theme.spacingMedium
            Layout.rightMargin: Theme.spacingMedium
            Layout.topMargin: Theme.spacing
            visible: History.lastError.length > 0
            color: Theme.warningBg
            radius: Theme.radius
            implicitHeight: msgRow.implicitHeight + Theme.spacingSmall * 2

            RowLayout {
                id: msgRow
                anchors.fill: parent
                anchors.margins: Theme.spacingSmall
                spacing: Theme.spacingSmall

                LLOLabel {
                    Layout.fillWidth: true
                    text: History.lastError
                    font: Theme.caption
                    color: Theme.error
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

        // Paginated history feed (edge-to-edge viewport so cards clip cleanly at the divider)
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: Workspace.hasActiveChat && historyList.count > 0

            ListView {
                id: historyList
                anchors.fill: parent
                clip: true
                topMargin: Theme.spacingMedium
                bottomMargin: Theme.spacingMedium
                leftMargin: Theme.spacingMedium
                rightMargin: Theme.spacingMedium
                flickableDirection: Flickable.VerticalFlick
                spacing: Theme.spacingMedium
                model: History.entriesModel
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {
                    width: 8
                    policy: ScrollBar.AsNeeded
                    background: Item {}
                }

                onContentYChanged: panelRoot.updateAtBottom()
                onContentHeightChanged: {
                    if (panelRoot._stickToBottom && !historyList.moving && !historyList.dragging)
                        Qt.callLater(panelRoot.scrollToLatest)
                    else
                        panelRoot.updateAtBottom()
                }

                header: Item {
                    width: Math.max(200, historyList.width - Theme.spacingMedium * 2)
                    height: History.hasMoreOlder ? loadOlderBtn.implicitHeight + Theme.spacingMedium : 0
                    visible: History.hasMoreOlder

                    LLOButton {
                        id: loadOlderBtn
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.top: parent.top
                        implicitHeight: Theme.controlHeight
                        leftPadding: Theme.spacingMedium
                        rightPadding: Theme.spacingMedium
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
                    width: Math.max(200, historyList.width - Theme.spacingMedium * 2)
                    listContentY: historyList.contentY
                    listHeight: historyList.height
                    activeVideoKey: panelRoot.activeVideoKey
                    onVideoActivated: (k) => panelRoot.activeVideoKey = k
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
                    onDeleteEntryRequested: (requestId) => {
                        if (panelRoot.activeVideoKey.indexOf(requestId + ":") === 0)
                            panelRoot.activeVideoKey = ""
                        const info = History.prepareTrashEntry(requestId)
                        if (info.ok)
                            trashEntryDialog.openFor(info)
                    }
                }
            }

            // Floating jump-to-latest pill when scrolled up or new result arrived
            LLOButton {
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: parent.bottom
                anchors.bottomMargin: Theme.spacingMedium
                implicitHeight: Theme.controlHeight
                leftPadding: Theme.spacingMedium
                rightPadding: Theme.spacingMedium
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

    TrashEntryDialog {
        id: trashEntryDialog
        onConfirmed: (requestId) => History.trashEntry(requestId)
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
