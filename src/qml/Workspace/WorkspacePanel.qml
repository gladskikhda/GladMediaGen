pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

import GladMediaGen

import "../Common"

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

    // Internal drag-and-drop state.
    property bool _dragging: false
    property int _dragStartIndex: -1
    property string _dragId: ""
    property string _dragParentId: ""
    property bool _dragIsProject: false
    property bool _dragPinned: false
    property int _dropTargetIndex: -1
    property bool _dropAfter: false
    property bool _dropValid: false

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

    function _openContextMenu(rowItem, itemId, parentId, title, isProject, pinned, readOnly, canMoveUp, canMoveDown, orphanCount) {
        panelRoot._menuItemId = itemId
        panelRoot._menuParentId = parentId
        panelRoot._menuTitle = title
        panelRoot._menuIsProject = isProject
        panelRoot._menuPinned = pinned
        panelRoot._menuReadOnly = readOnly
        panelRoot._menuCanMoveUp = canMoveUp
        panelRoot._menuCanMoveDown = canMoveDown
        panelRoot._menuOrphanCount = orphanCount
        rowContextMenu.popup(rowItem)
    }

    function _updateDropTarget(sceneY) {
        const local = treeList.mapFromItem(null, 0, sceneY)
        const idx = treeList.indexAt(treeList.width / 2, local.y + treeList.contentY)
        if (idx < 0 || idx >= treeList.count) {
            panelRoot._dropTargetIndex = -1
            panelRoot._dropValid = false
            return
        }
        const item = treeList.itemAtIndex(idx)
        if (!item) {
            panelRoot._dropTargetIndex = -1
            panelRoot._dropValid = false
            return
        }
        const itemTop = item.y - treeList.contentY
        const mid = itemTop + item.height / 2
        panelRoot._dropTargetIndex = idx
        panelRoot._dropAfter = local.y >= mid

        const targetDelegate = item as WorkspaceTreeRow
        if (!targetDelegate || targetDelegate.itemId === panelRoot._dragId) {
            panelRoot._dropValid = false
            return
        }
        const sameKind = targetDelegate.isProject === panelRoot._dragIsProject
        const sameParent = panelRoot._dragIsProject || (targetDelegate.parentId === panelRoot._dragParentId)
        const sameGroup = targetDelegate.pinned === panelRoot._dragPinned
        panelRoot._dropValid = sameKind && sameParent && sameGroup && !targetDelegate.readOnly
    }

    function _finishDrop() {
        const wasDragging = panelRoot._dragging
        const targetIdx = panelRoot._dropTargetIndex
        const dropAfter = panelRoot._dropAfter
        const dragId = panelRoot._dragId
        const dragIsProject = panelRoot._dragIsProject
        const dragParentId = panelRoot._dragParentId

        panelRoot._dragging = false
        panelRoot._dragStartIndex = -1
        panelRoot._dropTargetIndex = -1
        panelRoot._dropValid = false

        if (!wasDragging || targetIdx < 0)
            return
        const targetItem = treeList.itemAtIndex(targetIdx) as WorkspaceTreeRow
        if (!targetItem)
            return
        if (targetItem.itemId === dragId)
            return

        Workspace.reorderByDrop(
            dragId,
            dragIsProject,
            dragParentId,
            targetItem.itemId,
            targetItem.isProject,
            targetItem.parentId,
            dropAfter)
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.spacing
        spacing: Theme.spacingSmall

        // Header row
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingTiny

            LLOLabel {
                Layout.fillWidth: true
                text: qsTr("Проекты")
                font: Theme.captionUpper
                color: Theme.textSecondary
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

        // Inline error/notice banner
        Rectangle {
            Layout.fillWidth: true
            visible: Workspace.lastErrorMessage.length > 0 || Workspace.lastNoticeMessage.length > 0
            color: Workspace.lastErrorMessage.length > 0 ? Theme.warningBg : Theme.surfaceSunken
            radius: Theme.radius
            implicitHeight: bannerRow.implicitHeight + Theme.spacingSmall * 2

            RowLayout {
                id: bannerRow
                anchors.fill: parent
                anchors.margins: Theme.spacingSmall
                spacing: Theme.spacingSmall

                LLOLabel {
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
                width: parent.width - Theme.spacingMedium * 2
                spacing: Theme.spacing

                LLOLabel {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    text: qsTr("Создайте новый проект или откройте существующую папку проекта")
                    color: Theme.textMuted
                    font: Theme.bodySmall
                    Accessible.name: text
                }

                LLOButton {
                    Layout.fillWidth: true
                    emphasis: true
                    text: qsTr("Создать проект…")
                    activeFocusOnTab: true
                    Accessible.name: text
                    onClicked: panelRoot.openCreateProjectDialog()
                }

                LLOButton {
                    Layout.fillWidth: true
                    subtle: true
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
                        row.canMoveUp, row.canMoveDown, row.orphanCount)
                    event.accepted = true
                }
            }

            onCurrentIndexChanged: {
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

        // Bottom quick actions
        RowLayout {
            Layout.fillWidth: true
            visible: Workspace.hasProjects
            spacing: Theme.spacingSmall

            LLOButton {
                Layout.fillWidth: true
                subtle: true
                text: qsTr("+ Проект")
                activeFocusOnTab: true
                Accessible.name: qsTr("Создать проект")
                onClicked: panelRoot.openCreateProjectDialog()
            }

            LLOButton {
                Layout.fillWidth: true
                subtle: true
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

        readonly property bool isCurrentFocus: treeList.activeFocus && treeList.currentIndex === index
        readonly property bool showDropBefore: panelRoot._dragging && panelRoot._dropTargetIndex === index && !panelRoot._dropAfter
        readonly property bool showDropAfter: panelRoot._dragging && panelRoot._dropTargetIndex === index && panelRoot._dropAfter

        Rectangle {
            id: bg
            anchors.fill: parent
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
            anchors.leftMargin: rowRoot.isProject ? Theme.spacingSmall : Theme.spacingLarge
            y: rowRoot.showDropBefore ? 0 : parent.height - 2
            height: 2
            radius: 1
            color: panelRoot._dropValid ? Theme.cardAccent : Theme.error
        }

        MouseArea {
            id: rowMouse
            anchors.fill: parent
            hoverEnabled: true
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
                        rowRoot.canMoveUp, rowRoot.canMoveDown, rowRoot.orphanCount)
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
                    treeList.currentIndex = rowRoot.index
                    Workspace.selectItem(rowRoot.itemId, rowRoot.isProject)
                }
            }

            onCanceled: {
                panelRoot._dragging = false
                panelRoot._dropTargetIndex = -1
                panelRoot._dropValid = false
            }
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: rowRoot.isProject ? Theme.spacingSmall : Theme.spacingLarge + Theme.spacingSmall
            anchors.rightMargin: Theme.spacingTiny
            spacing: Theme.spacingTiny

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
                visible: rowRoot.isProject
                name: "folder"
                size: Theme.iconSizeSmall
                color: rowRoot.missing ? Theme.error
                                       : (rowRoot.readOnly ? Theme.warning : Theme.textSecondary)
            }

            LLOLabel {
                Layout.fillWidth: true
                text: rowRoot.title
                font: rowRoot.isProject ? Theme.bodySmall : Theme.bodySmall
                color: rowRoot.missing ? Theme.error
                                       : (rowRoot.selected ? Theme.textPrimary : Theme.textSecondary)
                elide: Text.ElideRight
                Accessible.name: rowRoot.isProject
                                 ? qsTr("Проект %1%2").arg(rowRoot.title).arg(rowRoot.pinned ? qsTr(", закреплён") : "")
                                 : qsTr("Чат %1%2").arg(rowRoot.title).arg(rowRoot.pinned ? qsTr(", закреплён") : "")
            }

            LLOLabel {
                visible: rowRoot.readOnly && rowRoot.isProject
                text: qsTr("чтение")
                font: Theme.caption
                color: Theme.warning
            }

            LLOLabel {
                visible: rowRoot.missing
                text: qsTr("нет папки")
                font: Theme.caption
                color: Theme.error
            }

            LLOLabel {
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
                               rowRoot.canMoveUp, rowRoot.canMoveDown, rowRoot.orphanCount)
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
