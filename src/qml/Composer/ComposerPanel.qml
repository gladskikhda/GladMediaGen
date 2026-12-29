pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

import GladMediaGen

import "../Common"

Item {
    id: panelRoot

    property bool _syncingPrompt: false
    property bool _acActive: false
    property int _acTriggerPos: -1
    property var _acSuggestions: []
    property int _acIndex: 0

    function insertTagAtCursor(tag) {
        if (!Composer.canEdit)
            return
        const pos = promptEditor.cursorPosition
        const before = promptEditor.text.slice(0, pos)
        const after = promptEditor.text.slice(pos)
        const leadSpace = (before.length > 0 && !/\s$/.test(before)) ? " " : ""
        const trailSpace = (after.length > 0 && !/^\s/.test(after)) ? " " : ""
        const inserted = leadSpace + tag + trailSpace
        promptEditor.text = before + inserted + after
        promptEditor.cursorPosition = pos + inserted.length
        promptEditor.forceActiveFocus()
    }

    function acceptAutocomplete(index) {
        if (!panelRoot._acActive || index < 0 || index >= panelRoot._acSuggestions.length)
            return
        const chosen = panelRoot._acSuggestions[index].tag
        const cur = promptEditor.cursorPosition
        const start = panelRoot._acTriggerPos
        if (start >= 0 && start <= cur) {
            const before = promptEditor.text.slice(0, start)
            const after = promptEditor.text.slice(cur)
            const space = (after.length > 0 && !/^\s/.test(after)) ? " " : ""
            promptEditor.text = before + chosen + space + after
            promptEditor.cursorPosition = start + chosen.length + space.length
        }
        panelRoot._acActive = false
        promptEditor.forceActiveFocus()
    }

    function refreshAutocomplete() {
        const res = Composer.autocompleteForCursor(promptEditor.text, promptEditor.cursorPosition)
        panelRoot._acActive = res.active === true
        panelRoot._acTriggerPos = res.triggerPos !== undefined ? res.triggerPos : -1
        panelRoot._acSuggestions = res.suggestions !== undefined ? res.suggestions : []
        panelRoot._acIndex = 0
    }

    function setEditorTextFromExternal(newText) {
        if (promptEditor.text === newText)
            return
        panelRoot._syncingPrompt = true
        const oldPos = promptEditor.cursorPosition
        promptEditor.text = newText
        promptEditor.cursorPosition = Math.min(oldPos, newText.length)
        panelRoot._syncingPrompt = false
    }

    Connections {
        target: Composer
        function onPromptChanged() {
            panelRoot.setEditorTextFromExternal(Composer.prompt)
        }
        function onChatChanged() {
            panelRoot.setEditorTextFromExternal(Composer.prompt)
            panelRoot._acActive = false
        }
    }

    Component.onCompleted: {
        panelRoot.setEditorTextFromExternal(Composer.prompt)
    }

    Rectangle {
        id: card
        anchors.fill: parent
        anchors.leftMargin: Theme.spacingMedium
        anchors.rightMargin: Theme.spacingMedium
        anchors.bottomMargin: Theme.spacingMedium
        anchors.topMargin: Theme.spacingSmall
        color: Theme.cardSurface
        radius: Theme.cardRadius
        border.width: 1
        border.color: (dropArea.containsDrag || promptEditor.activeFocus)
                      ? Theme.cardAccent : Theme.cardBorder
        enabled: Composer.canEdit
        opacity: Composer.canEdit ? 1.0 : 0.6

        DropArea {
            id: dropArea
            anchors.fill: parent
            keys: ["text/uri-list"]
            onDropped: (drop) => {
                if (drop.hasUrls && drop.urls.length > 0) {
                    const list = []
                    for (let i = 0; i < drop.urls.length; ++i)
                        list.push(drop.urls[i].toString())
                    Composer.attachFiles(list)
                    drop.acceptProposedAction()
                }
            }
        }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: Theme.spacingMedium
            spacing: Theme.spacingSmall

            // Conflict banner
            Rectangle {
                Layout.fillWidth: true
                visible: Composer.hasConflict
                color: Theme.warningBg
                radius: Theme.radius
                implicitHeight: conflictRow.implicitHeight + Theme.spacingSmall * 2

                RowLayout {
                    id: conflictRow
                    anchors.fill: parent
                    anchors.margins: Theme.spacingSmall
                    spacing: Theme.spacingSmall

                    LLOLabel {
                        Layout.fillWidth: true
                        text: Composer.conflictMessage
                        font: Theme.caption
                        color: Theme.error
                        wrapMode: Text.WordWrap
                    }

                    LLOButton {
                        subtle: true
                        text: qsTr("Загрузить с диска")
                        activeFocusOnTab: true
                        Accessible.name: text
                        onClicked: Composer.reloadFromDisk()
                    }
                }
            }

            // Missing model warning
            Rectangle {
                Layout.fillWidth: true
                visible: Composer.missingModelError.length > 0
                color: Theme.warningBg
                radius: Theme.radius
                implicitHeight: modelErrLabel.implicitHeight + Theme.spacingSmall * 2

                LLOLabel {
                    id: modelErrLabel
                    anchors.fill: parent
                    anchors.margins: Theme.spacingSmall
                    text: Composer.missingModelError
                    font: Theme.caption
                    color: Theme.error
                    wrapMode: Text.WordWrap
                }
            }

            // Submit / mode-input validation error banner
            Rectangle {
                id: submitErrBanner
                Layout.fillWidth: true
                readonly property string msg: Studio.lastError.length > 0
                                              ? Studio.lastError
                                              : (Inspector.blockingSummary.length > 0
                                                 && (promptEditor.text.length > 0
                                                     || Composer.imageAttachments.length > 0
                                                     || Composer.videoAttachments.length > 0
                                                     || Composer.audioAttachments.length > 0)
                                                 ? Inspector.blockingSummary : "")
                visible: msg.length > 0
                color: Theme.warningBg
                radius: Theme.radius
                implicitHeight: submitErrRow.implicitHeight + Theme.spacingSmall * 2

                RowLayout {
                    id: submitErrRow
                    anchors.fill: parent
                    anchors.margins: Theme.spacingSmall
                    spacing: Theme.spacingSmall

                    LLOLabel {
                        Layout.fillWidth: true
                        text: submitErrBanner.msg
                        font: Theme.caption
                        color: Theme.error
                        wrapMode: Text.WordWrap
                        Accessible.name: text
                    }

                    IconToolButton {
                        visible: Studio.lastError.length > 0
                        iconName: "x"
                        iconSize: Theme.iconSizeSmall
                        implicitHeight: 20
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("Скрыть ошибку")
                        Accessible.name: ToolTip.text
                        onClicked: Studio.clearError()
                    }
                }
            }

            // Broken / dangling tags banner (R05)
            Flow {
                Layout.fillWidth: true
                visible: Composer.brokenTags.length > 0
                spacing: Theme.spacingSmall

                Repeater {
                    model: Composer.brokenTags

                    delegate: Rectangle {
                        id: brokenChip
                        required property string modelData
                        radius: Theme.controlRadius
                        color: Theme.warningBg
                        implicitHeight: chipRow.implicitHeight + 4
                        implicitWidth: chipRow.implicitWidth + 8

                        readonly property string replacementTag: {
                            if (brokenChip.modelData.indexOf("@video") === 0)
                                return Composer.firstTagForKind("video")
                            if (brokenChip.modelData.indexOf("@audio") === 0)
                                return Composer.firstTagForKind("audio")
                            return Composer.firstTagForKind("image")
                        }

                        RowLayout {
                            id: chipRow
                            anchors.centerIn: parent
                            spacing: 4

                            LLOLabel {
                                text: qsTr("Нет файла %1").arg(brokenChip.modelData)
                                font: Theme.caption
                                color: Theme.error
                            }

                            ToolButton {
                                visible: brokenChip.replacementTag.length > 0
                                implicitHeight: 18
                                leftPadding: 4
                                rightPadding: 4
                                text: qsTr("→ %1").arg(brokenChip.replacementTag)
                                font: Theme.caption
                                Accessible.name: qsTr("Заменить %1 на %2").arg(brokenChip.modelData).arg(brokenChip.replacementTag)
                                onClicked: Composer.replaceBrokenTagInPrompt(brokenChip.modelData, brokenChip.replacementTag)
                                background: Rectangle {
                                    radius: Theme.controlRadius
                                    color: Theme.cardSurface
                                }
                            }

                            ToolButton {
                                implicitHeight: 18
                                leftPadding: 4
                                rightPadding: 4
                                text: qsTr("Удалить")
                                font: Theme.caption
                                Accessible.name: qsTr("Удалить ссылку %1").arg(brokenChip.modelData)
                                onClicked: Composer.removeBrokenTagFromPrompt(brokenChip.modelData)
                                background: Rectangle {
                                    radius: Theme.controlRadius
                                    color: Theme.cardSurface
                                }
                            }
                        }
                    }
                }
            }

            // Pending async imports with cancel
            Repeater {
                model: Composer.pendingImports

                delegate: RowLayout {
                    id: pendingRow
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: Theme.spacingSmall

                    Icon {
                        name: "loader-circle"
                        size: Theme.iconSizeSmall
                        color: Theme.textSecondary
                        RotationAnimation on rotation {
                            from: 0
                            to: 360
                            duration: 900
                            loops: Animation.Infinite
                            running: true
                        }
                    }

                    LLOLabel {
                        Layout.fillWidth: true
                        text: qsTr("Копирование: %1").arg(pendingRow.modelData.fileName)
                        font: Theme.caption
                        color: Theme.textSecondary
                        elide: Text.ElideMiddle
                    }

                    LLOButton {
                        subtle: true
                        text: qsTr("Отмена")
                        activeFocusOnTab: true
                        Accessible.name: qsTr("Отменить импорт %1").arg(pendingRow.modelData.fileName)
                        onClicked: Composer.cancelImport(pendingRow.modelData.id)
                    }
                }
            }

            // Per-file import errors
            Repeater {
                model: Composer.importErrors

                delegate: Rectangle {
                    id: errRowBg
                    required property var modelData
                    Layout.fillWidth: true
                    color: Theme.warningBg
                    radius: Theme.controlRadius
                    implicitHeight: errRow.implicitHeight + 6

                    RowLayout {
                        id: errRow
                        anchors.fill: parent
                        anchors.leftMargin: Theme.spacingSmall
                        anchors.rightMargin: Theme.spacingTiny
                        spacing: Theme.spacingSmall

                        LLOLabel {
                            Layout.fillWidth: true
                            text: qsTr("%1: %2").arg(errRowBg.modelData.fileName).arg(errRowBg.modelData.message)
                            font: Theme.caption
                            color: Theme.error
                            wrapMode: Text.WordWrap
                        }

                        IconToolButton {
                            iconName: "x"
                            iconSize: Theme.iconSizeSmall
                            implicitHeight: 20
                            ToolTip.visible: hovered
                            ToolTip.text: qsTr("Скрыть ошибку")
                            Accessible.name: ToolTip.text
                            onClicked: Composer.dismissImportError(errRowBg.modelData.id)
                        }
                    }
                }
            }

            // Attachment carousels strictly ordered: Images -> Video -> Audio (only non-empty)
            AttachmentGroupRow {
                Layout.fillWidth: true
                visible: Composer.imageAttachments.length > 0
                groupLabel: qsTr("Изображения")
                items: Composer.imageAttachments
            }

            AttachmentGroupRow {
                Layout.fillWidth: true
                visible: Composer.videoAttachments.length > 0
                groupLabel: qsTr("Видео")
                items: Composer.videoAttachments
            }

            AttachmentGroupRow {
                Layout.fillWidth: true
                visible: Composer.audioAttachments.length > 0
                groupLabel: qsTr("Аудио")
                items: Composer.audioAttachments
            }

            // Prompt input area
            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

                ScrollView {
                    anchors.fill: parent

                    TextArea {
                        id: promptEditor
                        placeholderText: qsTr("Введите запрос… Используйте @image1, @video1, @audio1 (Ctrl+Enter — отправить)")
                        wrapMode: TextArea.Wrap
                        activeFocusOnTab: true
                        color: Theme.textPrimary
                        font: Theme.body
                        padding: 0
                        topPadding: Theme.spacingTiny
                        bottomPadding: Theme.spacingTiny
                        Accessible.name: qsTr("Поле ввода запроса")
                        background: Item {}

                        onTextChanged: {
                            if (panelRoot._syncingPrompt)
                                return
                            Composer.prompt = text
                            panelRoot.refreshAutocomplete()
                        }

                        onCursorPositionChanged: {
                            if (!panelRoot._syncingPrompt && activeFocus)
                                panelRoot.refreshAutocomplete()
                        }

                        Keys.onPressed: (event) => {
                            if (panelRoot._acActive) {
                                if (event.key === Qt.Key_Down) {
                                    panelRoot._acIndex = Math.min(panelRoot._acIndex + 1, panelRoot._acSuggestions.length - 1)
                                    event.accepted = true
                                    return
                                }
                                if (event.key === Qt.Key_Up) {
                                    panelRoot._acIndex = Math.max(panelRoot._acIndex - 1, 0)
                                    event.accepted = true
                                    return
                                }
                                if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Tab) {
                                    panelRoot.acceptAutocomplete(panelRoot._acIndex)
                                    event.accepted = true
                                    return
                                }
                                if (event.key === Qt.Key_Escape) {
                                    panelRoot._acActive = false
                                    event.accepted = true
                                    return
                                }
                            }

                            const isSendModifier = (event.modifiers & Qt.ControlModifier) || (event.modifiers & Qt.MetaModifier)
                            if (isSendModifier && (event.key === Qt.Key_Return || event.key === Qt.Key_Enter)) {
                                if (!promptEditor.inputMethodComposing && Composer.canSubmit)
                                    Composer.requestSubmit()
                                event.accepted = true
                                return
                            }

                            if (event.matches(StandardKey.Paste) && Composer.clipboardHasImage()) {
                                Composer.pasteImageFromClipboard()
                                event.accepted = true
                            }
                        }
                    }
                }

                // Autocomplete popup for @tags
                Popup {
                    id: acPopup
                    visible: panelRoot._acActive && panelRoot._acSuggestions.length > 0 && promptEditor.activeFocus
                    x: 0
                    y: -height - Theme.spacingSmall
                    width: Math.min(300, card.width - Theme.spacingLarge)
                    height: Math.min(acList.contentHeight + padding * 2, 180)
                    padding: 4
                    closePolicy: Popup.NoAutoClose

                    background: Rectangle {
                        radius: Theme.radius
                        color: Theme.cardSurface
                        border.color: Theme.border
                        border.width: 1
                    }

                    contentItem: ListView {
                        id: acList
                        clip: true
                        model: panelRoot._acSuggestions
                        currentIndex: panelRoot._acIndex
                        delegate: ItemDelegate {
                            id: acItem
                            required property int index
                            required property var modelData
                            width: acList.width
                            implicitHeight: 28
                            highlighted: acItem.index === panelRoot._acIndex
                            onClicked: panelRoot.acceptAutocomplete(acItem.index)
                            background: Rectangle {
                                radius: Theme.controlRadius
                                color: acItem.highlighted ? Theme.selected : "transparent"
                            }
                            contentItem: RowLayout {
                                spacing: Theme.spacingSmall
                                LLOLabel {
                                    text: acItem.modelData.tag
                                    font: Theme.monoSmall
                                    color: Theme.cardAccent
                                }
                                LLOLabel {
                                    Layout.fillWidth: true
                                    text: acItem.modelData.name
                                    font: Theme.caption
                                    color: Theme.textSecondary
                                    elide: Text.ElideMiddle
                                }
                            }
                        }
                    }
                }
            }

            // Bottom inline toolbar
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.spacing

                LLOButton {
                    subtle: true
                    text: qsTr("Прикрепить…")
                    activeFocusOnTab: true
                    Accessible.name: qsTr("Прикрепить файлы")
                    onClicked: attachFileDialog.open()
                }

                LLOLabel {
                    Layout.fillWidth: true
                    visible: !Composer.canSubmit && (promptEditor.text.length > 0 || Composer.imageAttachments.length > 0 || Composer.videoAttachments.length > 0 || Composer.audioAttachments.length > 0 || Composer.missingModelError.length > 0)
                    text: Composer.submitBlockReason
                    font: Theme.caption
                    color: Theme.textMuted
                    elide: Text.ElideRight
                }

                Item {
                    Layout.fillWidth: true
                    visible: !(!Composer.canSubmit && (promptEditor.text.length > 0 || Composer.imageAttachments.length > 0 || Composer.videoAttachments.length > 0 || Composer.audioAttachments.length > 0 || Composer.missingModelError.length > 0))
                }

                LLOButton {
                    text: qsTr("Генерировать")
                    emphasis: true
                    enabled: Composer.canSubmit
                    activeFocusOnTab: true
                    Accessible.name: qsTr("Отправить запрос на генерацию")
                    onClicked: Composer.requestSubmit()
                }
            }
        }
    }

    component AttachmentGroupRow: RowLayout {
        id: groupRoot
        property string groupLabel: ""
        property var items: []
        spacing: Theme.spacingSmall

        LLOLabel {
            Layout.preferredWidth: 82
            text: groupRoot.groupLabel
            font: Theme.caption
            color: Theme.textMuted
            elide: Text.ElideRight
        }

        ListView {
            Layout.fillWidth: true
            Layout.preferredHeight: 76
            orientation: ListView.Horizontal
            spacing: Theme.spacingSmall
            clip: true
            model: groupRoot.items
            ScrollIndicator.horizontal: ScrollIndicator {}

            delegate: AttachmentCard {
                required property var modelData
                tag: modelData.tag
                assetId: modelData.assetId
                kind: modelData.kind
                role: modelData.role
                originalName: modelData.originalName
                formattedSize: modelData.formattedSize
                formattedDuration: modelData.formattedDuration
                tooltipText: modelData.tooltipText
                thumbnailUrl: modelData.thumbnailUrl
                missing: modelData.missing === true
                onTagClicked: (t) => panelRoot.insertTagAtCursor(t)
                onRemoveClicked: (t) => Composer.removeAttachment(t)
                onRoleChangeRequested: (t, r) => Composer.setAttachmentRole(t, r)
            }
        }
    }

    FileDialog {
        id: attachFileDialog
        title: qsTr("Выберите изображения, видео или аудио")
        fileMode: FileDialog.OpenFiles
        onAccepted: {
            const list = []
            for (let i = 0; i < selectedFiles.length; ++i)
                list.push(selectedFiles[i].toString())
            Composer.attachFiles(list)
        }
    }
}
