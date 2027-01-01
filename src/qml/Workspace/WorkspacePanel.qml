pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

import GladMediaGen

import GladUI

Item {
    id: panelRoot

    property string _pendingParentProjectId: ""
    property string _renameTargetId: ""
    property bool _renameTargetIsProject: false

    // Context menu target snapshot.
    property string _menuItemId: ""
    property string _menuParentId: ""
    property string _menuTitle: ""
    property bool _menuIsProject: false
    property bool _menuPinned: false
    property bool _menuReadOnly: false
    property bool _menuCanMoveUp: false
    property bool _menuCanMoveDown: false
    property int _menuOrphanCount: 0
    property string _menuRootPath: ""
    property bool _menuMissing: false

    // Internal drag-and-drop state.
    property bool _dragging: false
    property int _dragStartIndex: -1
    property string _dragId: ""
    property string _dragParentId: ""
    property bool _dragIsProject: false
    property bool _dragPinned: false
    property int _dropTargetIndex: -1
    property string _dropTargetId: ""
    property string _dropTargetParentId: ""
    property bool _dropTargetIsProject: false
    property bool _dropAfter: false
    property bool _dropValid: false
    property bool _syncingIndex: false

    Connections {
        target: Workspace
        function onSelectionChanged() {
            panelRoot._syncingIndex = true
            treeList.currentIndex = Workspace.rowIndexForSelection()
            panelRoot._syncingIndex = false
        }
    }

    function openCreateProjectDialog() {
        createProjectDialog.openDialog()
    }

    function openExistingProjectDialog() {
        openProjectFolderDialog.open()
    }

    function openCreateChatDialog(projectId) {
        const pid = projectId && projectId.length > 0 ? projectId : Workspace.selectedProjectId
        if (pid.length === 0)
            return
        panelRoot._pendingParentProjectId = pid
        newChatDialog.openWith(
            qsTr("Новый чат"),
            qsTr("Например: Обложка"),
            qsTr("Создать"),
            qsTr("Новый чат"))
    }

    function _openContextMenu(rowItem, itemId, parentId, title, isProject, pinned, readOnly, canMoveUp, canMoveDown, orphanCount, rootPath, missing) {
        panelRoot._menuItemId = itemId
        panelRoot._menuParentId = parentId
        panelRoot._menuTitle = title
        panelRoot._menuIsProject = isProject
        panelRoot._menuPinned = pinned
        panelRoot._menuReadOnly = readOnly
        panelRoot._menuCanMoveUp = canMoveUp
        panelRoot._menuCanMoveDown = canMoveDown
        panelRoot._menuOrphanCount = orphanCount
        panelRoot._menuRootPath = rootPath
        panelRoot._menuMissing = missing
        rowContextMenu.popup(rowItem)
    }

    function _resetDragState() {
        panelRoot._dragging = false
        panelRoot._dragStartIndex = -1
        panelRoot._dragId = ""
        panelRoot._dragParentId = ""
        panelRoot._dropTargetIndex = -1
        panelRoot._dropTargetId = ""
        panelRoot._dropTargetParentId = ""
        panelRoot._dropTargetIsProject = false
        panelRoot._dropAfter = false
        panelRoot._dropValid = false
    }

    function _updateDropTarget(sceneY) {
        const local = treeList.mapFromItem(null, 0, sceneY)
        const idx = treeList.indexAt(treeList.width / 2, local.y + treeList.contentY)
        if (idx < 0 || idx >= treeList.count) {
            panelRoot._dropTargetIndex = -1
            panelRoot._dropTargetId = ""
            panelRoot._dropValid = false
            return
        }
        const info = Workspace.rowInfo(idx)
        if (!info || !info.itemId) {
            panelRoot._dropTargetIndex = -1
            panelRoot._dropTargetId = ""
            panelRoot._dropValid = false
            return
        }
        const item = treeList.itemAtIndex(idx)
        const itemTop = item ? (item.y - treeList.contentY) : 0
        const itemH = item ? item.height : Theme.rowHeightCompact
        const dropAfter = local.y >= (itemTop + itemH / 2)

        // When dragging a project over a chat belonging to another project, snap target to that parent project.
        if (panelRoot._dragIsProject && !info.isProject && info.parentId.length > 0) {
            const pIdx = Workspace.parentRowIndex(idx)
            const pInfo = pIdx >= 0 ? Workspace.rowInfo(pIdx) : null
            if (!pInfo || !pInfo.itemId || pInfo.itemId === panelRoot._dragId) {
                panelRoot._dropTargetIndex = -1
                panelRoot._dropTargetId = ""
                panelRoot._dropValid = false
                return
            }
            panelRoot._dropTargetIndex = idx
            panelRoot._dropTargetId = pInfo.itemId
            panelRoot._dropTargetParentId = ""
            panelRoot._dropTargetIsProject = true
            panelRoot._dropAfter = true
            panelRoot._dropValid = (pInfo.pinned === panelRoot._dragPinned) && !pInfo.readOnly
            return
        }

        panelRoot._dropTargetIndex = idx
        panelRoot._dropTargetId = info.itemId
        panelRoot._dropTargetParentId = info.parentId
        panelRoot._dropTargetIsProject = info.isProject
        panelRoot._dropAfter = dropAfter

        if (info.itemId === panelRoot._dragId) {
            panelRoot._dropValid = false
            return
        }
        const sameKind = info.isProject === panelRoot._dragIsProject
        const sameParent = panelRoot._dragIsProject || (info.parentId === panelRoot._dragParentId)
        const sameGroup = info.pinned === panelRoot._dragPinned
        panelRoot._dropValid = sameKind && sameParent && sameGroup && !info.readOnly
    }

    function _finishDrop() {
        const wasDragging = panelRoot._dragging
        const dropValid = panelRoot._dropValid
        const dragId = panelRoot._dragId
        const dragIsProject = panelRoot._dragIsProject
        const dragParentId = panelRoot._dragParentId
        const targetId = panelRoot._dropTargetId
        const targetIsProject = panelRoot._dropTargetIsProject
        const targetParentId = panelRoot._dropTargetParentId
        const dropAfter = panelRoot._dropAfter

        panelRoot._resetDragState()

        if (!wasDragging || !dropValid || targetId.length === 0 || targetId === dragId)
            return

        Workspace.reorderByDrop(
            dragId,
            dragIsProject,
            dragParentId,
            targetId,
            targetIsProject,
            targetParentId,
            dropAfter)
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Unified 36px section header strip
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: Theme.panelMenuHeight
            color: Theme.surface

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: Theme.spacingMedium
                anchors.rightMargin: Theme.spacingSmall
                spacing: Theme.spacingTiny

                GladLabel {
                    Layout.fillWidth: true
                    text: qsTr("Проекты")
                    font: Theme.captionUpper
                    color: Theme.textSecondary
                    wrapMode: Text.NoWrap
                    elide: Text.ElideRight
                    Accessible.name: text
                }

                IconToolButton {
                    iconName: "plus"
                    iconSize: Theme.iconSizeSmall
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Создать проект…")
                    activeFocusOnTab: true
                    Accessible.name: ToolTip.text
                    onClicked: panelRoot.openCreateProjectDialog()
                }

                IconToolButton {
                    iconName: "folder"
                    iconSize: Theme.iconSizeSmall
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Открыть папку проекта…")
                    activeFocusOnTab: true
                    Accessible.name: ToolTip.text
                    onClicked: panelRoot.openExistingProjectDialog()
                }
            }

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 1
                color: Theme.divider
            }
        }

        // Inline error/notice banner
        Rectangle {
            Layout.fillWidth: true
            Layout.margins: Theme.spacing
            Layout.bottomMargin: 0
            visible: Workspace.lastErrorMessage.length > 0 || Workspace.lastNoticeMessage.length > 0
            color: Workspace.lastErrorMessage.length > 0 ? Theme.warningBg : Theme.surfaceSunken
            radius: Theme.radius
            implicitHeight: bannerRow.implicitHeight + Theme.spacingSmall * 2

            RowLayout {
                id: bannerRow
                anchors.fill: parent
                anchors.margins: Theme.spacingSmall
                spacing: Theme.spacingSmall

                GladLabel {
                    Layout.fillWidth: true
                    text: Workspace.lastErrorMessage.length > 0
                          ? Workspace.lastErrorMessage
                          : Workspace.lastNoticeMessage
                    font: Theme.caption
                    color: Workspace.lastErrorMessage.length > 0 ? Theme.error : Theme.textSecondary
                    wrapMode: Text.WrapAnywhere
                    Accessible.name: text
                }

                IconToolButton {
                    iconName: "x"
                    iconSize: Theme.iconSizeSmall
                    implicitHeight: 20
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Скрыть сообщение")
                    Accessible.name: ToolTip.text
                    onClicked: Workspace.clearMessages()
                }
            }
        }

        // Empty state (no projects yet, no API key needed — R02)
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: !Workspace.hasProjects

            ColumnLayout {
                anchors.centerIn: parent
                width: parent.width - Theme.spacingLarge * 2
                spacing: Theme.spacing

                GladLabel {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    text: qsTr("Создайте новый проект или откройте существующую папку проекта")
                    color: Theme.textMuted
                    font: Theme.bodySmall
                    Accessible.name: text
                }

                GladButton {
                    Layout.fillWidth: true
                    implicitHeight: Theme.controlHeight
                    emphasis: true
                    text: qsTr("Создать проект…")
                    activeFocusOnTab: true
                    Accessible.name: text
                    onClicked: panelRoot.openCreateProjectDialog()
                }

                GladButton {
                    Layout.fillWidth: true
                    implicitHeight: Theme.controlHeight
                    text: qsTr("Открыть папку проекта…")
                    activeFocusOnTab: true
                    Accessible.name: text
                    onClicked: panelRoot.openExistingProjectDialog()
                }
            }
        }

        // Project & chat tree
        ListView {
            id: treeList
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: Workspace.hasProjects
            clip: true
            topMargin: Theme.spacingSmall
            bottomMargin: Theme.spacingSmall
            interactive: !panelRoot._dragging
            spacing: Theme.spacingTiny
            model: Workspace.treeModel
            activeFocusOnTab: true
            keyNavigationEnabled: true
            Accessible.role: Accessible.Tree
            Accessible.name: qsTr("Дерево проектов и чатов")

            ScrollIndicator.vertical: ScrollIndicator {}

            Keys.onLeftPressed: (event) => {
                const row = treeList.itemAtIndex(treeList.currentIndex) as WorkspaceTreeRow
                if (!row)
                    return
                if (row.isProject && row.expanded) {
                    Workspace.toggleExpanded(row.itemId)
                    event.accepted = true
                } else if (!row.isProject) {
                    const pIdx = Workspace.parentRowIndex(treeList.currentIndex)
                    if (pIdx >= 0) {
                        treeList.currentIndex = pIdx
                        const pRow = treeList.itemAtIndex(pIdx) as WorkspaceTreeRow
                        if (pRow)
                            Workspace.selectItem(pRow.itemId, true)
                    }
                    event.accepted = true
                }
            }

            Keys.onRightPressed: (event) => {
                const row = treeList.itemAtIndex(treeList.currentIndex) as WorkspaceTreeRow
                if (row && row.isProject && !row.expanded) {
                    Workspace.toggleExpanded(row.itemId)
                    event.accepted = true
                }
            }

            Keys.onReturnPressed: (event) => {
                const row = treeList.itemAtIndex(treeList.currentIndex) as WorkspaceTreeRow
                if (row) {
                    Workspace.selectItem(row.itemId, row.isProject)
                    event.accepted = true
                }
            }

            Keys.onEnterPressed: (event) => {
                const row = treeList.itemAtIndex(treeList.currentIndex) as WorkspaceTreeRow
                if (row) {
                    Workspace.selectItem(row.itemId, row.isProject)
                    event.accepted = true
                }
            }

            Keys.onSpacePressed: (event) => {
                const row = treeList.itemAtIndex(treeList.currentIndex) as WorkspaceTreeRow
                if (row) {
                    if (row.isProject)
                        Workspace.toggleExpanded(row.itemId)
                    Workspace.selectItem(row.itemId, row.isProject)
                    event.accepted = true
                }
            }

            Keys.onPressed: (event) => {
                const row = treeList.itemAtIndex(treeList.currentIndex) as WorkspaceTreeRow
                if (!row)
                    return
                if (event.key === Qt.Key_F2 && !row.readOnly) {
                    panelRoot._renameTargetId = row.itemId
                    panelRoot._renameTargetIsProject = row.isProject
                    renameDialog.openWith(
                        row.isProject ? qsTr("Переименовать проект") : qsTr("Переименовать чат"),
                        qsTr("Новое название"),
                        qsTr("Сохранить"),
                        row.title)
                    event.accepted = true
                } else if (event.key === Qt.Key_Menu) {
                    panelRoot._openContextMenu(
                        row, row.itemId, row.parentId, row.title,
                        row.isProject, row.pinned, row.readOnly,
                        row.canMoveUp, row.canMoveDown, row.orphanCount,
                        row.rootPath, row.missing)
                    event.accepted = true
                }
            }

            onCurrentIndexChanged: {
                if (panelRoot._syncingIndex)
                    return
                if (currentIndex >= 0 && activeFocus) {
                    const row = itemAtIndex(currentIndex) as WorkspaceTreeRow
                    if (row)
                        Workspace.selectItem(row.itemId, row.isProject)
                }
            }

            delegate: WorkspaceTreeRow {
                width: treeList.width
            }
        }

        // Bottom quick-action footer strip
        Rectangle {
            Layout.fillWidth: true
            visible: Workspace.hasProjects
            implicitHeight: Theme.controlHeight + Theme.spacing * 2
            color: Theme.surface

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                height: 1
                color: Theme.divider
            }

            GladButton {
                anchors.fill: parent
                anchors.margins: Theme.spacing
                implicitHeight: Theme.controlHeight
                text: qsTr("+ Чат")
                enabled: Workspace.selectedProjectId.length > 0 && !Workspace.selectedProjectReadOnly
                activeFocusOnTab: true
                Accessible.name: qsTr("Создать чат в выбранном проекте")
                onClicked: panelRoot.openCreateChatDialog(Workspace.selectedProjectId)
            }
        }
    }

    component WorkspaceTreeRow: Item {
        id: rowRoot

        required property int index
        required property string itemId
        required property string parentId
        required property string title
        required property bool isProject
        required property bool pinned
        required property bool readOnly
        required property bool expanded
        required property bool selected
        required property string rootPath
        required property int chatCount
        required property bool hasActiveJobs
        required property bool canMoveUp
        required property bool canMoveDown
        required property int orphanCount
        required property bool missing

        height: Theme.rowHeightCompact
        opacity: (panelRoot._dragging && panelRoot._dragId === rowRoot.itemId) ? 0.5 : 1.0

        readonly property bool isCurrentFocus: treeList.activeFocus && treeList.currentIndex === index
        readonly property bool showDropBefore: panelRoot._dragging && panelRoot._dropTargetIndex === index && !panelRoot._dropAfter
        readonly property bool showDropAfter: panelRoot._dragging && panelRoot._dropTargetIndex === index && panelRoot._dropAfter
        readonly property int projectLeftInset: Theme.spacing + Theme.spacingSmall
        readonly property int chatLeftInset: projectLeftInset + Theme.iconSizeMedium + Theme.spacingSmall

        Rectangle {
            id: bg
            anchors.fill: parent
            anchors.leftMargin: Theme.spacing
            anchors.rightMargin: Theme.spacing
            radius: Theme.radius
            color: rowRoot.selected
                   ? Theme.selected
                   : (rowMouse.containsMouse ? Theme.surfaceSunken : "transparent")
            border.width: rowRoot.isCurrentFocus ? 1 : 0
            border.color: Theme.cardAccent
        }

        // Drop indicator line (top / bottom)
        Rectangle {
            visible: rowRoot.showDropBefore || rowRoot.showDropAfter
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.leftMargin: rowRoot.isProject ? rowRoot.projectLeftInset : rowRoot.chatLeftInset
            anchors.rightMargin: Theme.spacing + Theme.spacingSmall
            y: rowRoot.showDropBefore ? 0 : parent.height - 2
            height: 2
            radius: 1
            color: panelRoot._dropValid ? Theme.cardAccent : Theme.error
        }

        MouseArea {
            id: rowMouse
            anchors.fill: parent
            hoverEnabled: true
            preventStealing: true
            acceptedButtons: Qt.LeftButton | Qt.RightButton

            property real pressY: 0
            property real pressX: 0

            onPressed: (mouse) => {
                if (mouse.button === Qt.RightButton) {
                    treeList.currentIndex = rowRoot.index
                    Workspace.selectItem(rowRoot.itemId, rowRoot.isProject)
                    panelRoot._openContextMenu(
                        rowRoot, rowRoot.itemId, rowRoot.parentId, rowRoot.title,
                        rowRoot.isProject, rowRoot.pinned, rowRoot.readOnly,
                        rowRoot.canMoveUp, rowRoot.canMoveDown, rowRoot.orphanCount,
                        rowRoot.rootPath, rowRoot.missing)
                    return
                }
                pressX = mouse.x
                pressY = mouse.y
            }

            onPositionChanged: (mouse) => {
                if (!(pressedButtons & Qt.LeftButton))
                    return
                if (!panelRoot._dragging) {
                    if (Math.abs(mouse.y - pressY) > 6 || Math.abs(mouse.x - pressX) > 6) {
                        panelRoot._dragging = true
                        panelRoot._dragStartIndex = rowRoot.index
                        panelRoot._dragId = rowRoot.itemId
                        panelRoot._dragParentId = rowRoot.parentId
                        panelRoot._dragIsProject = rowRoot.isProject
                        panelRoot._dragPinned = rowRoot.pinned
                    }
                }
                if (panelRoot._dragging) {
                    const pt = rowMouse.mapToItem(null, mouse.x, mouse.y)
                    panelRoot._updateDropTarget(pt.y)
                }
            }

            onReleased: (mouse) => {
                if (mouse.button !== Qt.LeftButton)
                    return
                if (panelRoot._dragging) {
                    panelRoot._finishDrop()
                } else {
                    panelRoot._syncingIndex = true
                    treeList.currentIndex = rowRoot.index
                    panelRoot._syncingIndex = false
                    Workspace.selectItem(rowRoot.itemId, rowRoot.isProject)
                }
            }

            onCanceled: {
                panelRoot._resetDragState()
            }
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: rowRoot.isProject ? rowRoot.projectLeftInset : rowRoot.chatLeftInset
            anchors.rightMargin: Theme.spacing + Theme.spacingSmall
            spacing: Theme.spacingSmall

            // Expand/collapse chevron for projects
            Item {
                visible: rowRoot.isProject
                Layout.preferredWidth: Theme.iconSizeMedium
                Layout.preferredHeight: Theme.iconSizeMedium

                Icon {
                    anchors.centerIn: parent
                    name: "chevron-down"
                    size: Theme.iconSizeSmall
                    color: Theme.textSecondary
                    rotation: rowRoot.expanded ? 0 : -90
                }

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: Workspace.toggleExpanded(rowRoot.itemId)
                }
            }

            Icon {
                name: rowRoot.isProject ? "folder" : "file-text"
                size: Theme.iconSizeSmall
                color: rowRoot.missing ? Theme.error
                                       : (rowRoot.readOnly && rowRoot.isProject ? Theme.warning
                                       : (rowRoot.isProject || rowRoot.selected ? Theme.textSecondary : Theme.textMuted))
            }

            GladLabel {
                Layout.fillWidth: true
                text: rowRoot.title
                font.pixelSize: Theme.bodySmallSize
                font.weight: rowRoot.isProject ? Font.Medium : Font.Normal
                color: rowRoot.missing ? Theme.error
                                       : (rowRoot.isProject || rowRoot.selected ? Theme.textPrimary : Theme.textSecondary)
                wrapMode: Text.NoWrap
                elide: Text.ElideRight
                Accessible.name: rowRoot.isProject
                                 ? qsTr("Проект %1%2").arg(rowRoot.title).arg(rowRoot.pinned ? qsTr(", закреплён") : "")
                                 : qsTr("Чат %1%2").arg(rowRoot.title).arg(rowRoot.pinned ? qsTr(", закреплён") : "")
            }

            GladLabel {
                visible: rowRoot.readOnly && rowRoot.isProject
                text: qsTr("чтение")
                font: Theme.caption
                color: Theme.warning
            }

            GladLabel {
                visible: rowRoot.missing
                text: qsTr("нет папки")
                font: Theme.caption
                color: Theme.error
            }

            GladLabel {
                visible: rowRoot.pinned
                text: "★"
                font: Theme.caption
                color: Theme.accentAttention
                Accessible.name: qsTr("Закреплено")
            }

            ToolButton {
                id: menuBtn
                visible: rowMouse.containsMouse || rowRoot.selected || rowRoot.isCurrentFocus
                implicitWidth: 22
                implicitHeight: 22
                hoverEnabled: true
                text: "⋯"
                font: Theme.bodySmall
                Accessible.name: qsTr("Действия для %1").arg(rowRoot.title)
                onClicked: panelRoot._openContextMenu(
                               rowRoot, rowRoot.itemId, rowRoot.parentId, rowRoot.title,
                               rowRoot.isProject, rowRoot.pinned, rowRoot.readOnly,
                               rowRoot.canMoveUp, rowRoot.canMoveDown, rowRoot.orphanCount,
                               rowRoot.rootPath, rowRoot.missing)
                background: Rectangle {
                    radius: Theme.controlRadius
                    color: menuBtn.down ? Theme.selected
                                        : (menuBtn.hovered ? Theme.surfaceSunken : "transparent")
                }
                contentItem: Text {
                    text: menuBtn.text
                    font: menuBtn.font
                    color: Theme.textSecondary
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
            }
        }
    }

    Menu {
        id: rowContextMenu

        Action {
            text: qsTr("Создать чат…")
            enabled: panelRoot._menuIsProject && !panelRoot._menuReadOnly
            onTriggered: panelRoot.openCreateChatDialog(panelRoot._menuItemId)
        }
        Action {
            text: panelRoot._menuIsProject ? qsTr("Открыть папку проекта") : qsTr("Открыть папку чата")
            enabled: panelRoot._menuRootPath.length > 0 && !panelRoot._menuMissing
            onTriggered: Workspace.openItemFolder(panelRoot._menuItemId, panelRoot._menuIsProject)
        }
        Action {
            text: qsTr("Переименовать…")
            enabled: !panelRoot._menuReadOnly
            onTriggered: {
                panelRoot._renameTargetId = panelRoot._menuItemId
                panelRoot._renameTargetIsProject = panelRoot._menuIsProject
                renameDialog.openWith(
                    panelRoot._menuIsProject ? qsTr("Переименовать проект") : qsTr("Переименовать чат"),
                    qsTr("Новое название"),
                    qsTr("Сохранить"),
                    panelRoot._menuTitle)
            }
        }
        MenuSeparator {}
        Action {
            text: panelRoot._menuPinned ? qsTr("Открепить") : qsTr("Закрепить")
            enabled: panelRoot._menuIsProject || !panelRoot._menuReadOnly
            onTriggered: Workspace.setPinned(panelRoot._menuItemId, !panelRoot._menuPinned)
        }
        Action {
            text: qsTr("Выше")
            enabled: panelRoot._menuCanMoveUp
            onTriggered: Workspace.moveUp(panelRoot._menuItemId, panelRoot._menuIsProject)
        }
        Action {
            text: qsTr("Ниже")
            enabled: panelRoot._menuCanMoveDown
            onTriggered: Workspace.moveDown(panelRoot._menuItemId, panelRoot._menuIsProject)
        }
        MenuSeparator {}
        Action {
            text: qsTr("Восстановить чаты (%1)").arg(panelRoot._menuOrphanCount)
            enabled: panelRoot._menuIsProject && panelRoot._menuOrphanCount > 0 && !panelRoot._menuReadOnly
            onTriggered: Workspace.recoverOrphanChats(panelRoot._menuItemId)
        }
        Action {
            text: qsTr("Убрать из списка")
            enabled: panelRoot._menuIsProject
            onTriggered: Workspace.detachProject(panelRoot._menuItemId)
        }
        Action {
            text: qsTr("Удалить с диска…")
            onTriggered: {
                const info = Workspace.inspectTrashTarget(panelRoot._menuItemId, panelRoot._menuIsProject)
                trashConfirmDialog.openFor(info)
            }
        }
    }

    FolderDialog {
        id: openProjectFolderDialog
        title: qsTr("Открыть папку проекта")
        onAccepted: Workspace.openProject(selectedFolder.toString())
    }

    CreateProjectDialog {
        id: createProjectDialog
    }

    NamePromptDialog {
        id: newChatDialog
        onSubmitted: (value) => {
            Workspace.createChat(panelRoot._pendingParentProjectId, value)
        }
    }

    NamePromptDialog {
        id: renameDialog
        onSubmitted: (value) => {
            Workspace.renameItem(panelRoot._renameTargetId, panelRoot._renameTargetIsProject, value)
        }
    }

    TrashConfirmDialog {
        id: trashConfirmDialog
        onConfirmed: (itemId) => {
            Workspace.confirmTrash(itemId)
        }
    }
}
