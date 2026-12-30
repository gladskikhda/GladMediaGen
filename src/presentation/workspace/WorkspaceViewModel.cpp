#include "presentation/workspace/WorkspaceViewModel.h"

#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>
#include <QStringList>
#include <QUrl>
#include <QVector>

#include "domain/workspace/PathSafety.h"
#include "domain/workspace/WorkspaceOrdering.h"
#include "storage/WorkspaceStore.h"

namespace gladmediagen::presentation {

namespace {

QList<domain::Project> sortedProjects(const storage::WorkspaceStore &store)
{
    QList<domain::Project> list = store.listProjects();
    QList<domain::OrderItem> order;
    order.reserve(list.size());
    for (const auto &p : list)
        order.append({p.id, p.pinned, p.rank});
    const QList<domain::OrderItem> normalized = domain::normalizeOrder(order);

    QHash<QString, domain::Project> byId;
    for (const auto &p : list)
        byId.insert(p.id, p);

    QList<domain::Project> result;
    result.reserve(normalized.size());
    for (const auto &item : normalized) {
        if (byId.contains(item.id)) {
            domain::Project p = byId.value(item.id);
            p.pinned = item.pinned;
            p.rank = item.rank;
            result.append(std::move(p));
        }
    }
    return result;
}

QList<domain::Chat> sortedChats(const storage::WorkspaceStore &store, const domain::ProjectId &projectId)
{
    QList<domain::Chat> list = store.listChats(projectId);
    QList<domain::OrderItem> order;
    order.reserve(list.size());
    for (const auto &c : list)
        order.append({c.id, c.pinned, c.rank});
    const QList<domain::OrderItem> normalized = domain::normalizeOrder(order);

    QHash<QString, domain::Chat> byId;
    for (const auto &c : list)
        byId.insert(c.id, c);

    QList<domain::Chat> result;
    result.reserve(normalized.size());
    for (const auto &item : normalized) {
        if (byId.contains(item.id)) {
            domain::Chat c = byId.value(item.id);
            c.pinned = item.pinned;
            c.rank = item.rank;
            result.append(std::move(c));
        }
    }
    return result;
}

QString localizeError(const domain::Error &err)
{
    switch (err.code) {
    case domain::ErrorCode::DiskFull:
        return WorkspaceViewModel::tr("Недостаточно места на диске. Освободите место и повторите попытку.");
    case domain::ErrorCode::MissingAsset:
        return err.safeMessage.isEmpty()
                   ? WorkspaceViewModel::tr("Выбранный объект не найден.")
                   : err.safeMessage;
    case domain::ErrorCode::Conflict:
        return err.safeMessage.isEmpty()
                   ? WorkspaceViewModel::tr("Операция невозможна из-за конфликта состояния или блокировки проекта.")
                   : err.safeMessage;
    case domain::ErrorCode::PermissionDenied:
        return err.safeMessage.isEmpty()
                   ? WorkspaceViewModel::tr("Недостаточно прав для выполнения операции в выбранной папке.")
                   : err.safeMessage;
    case domain::ErrorCode::ValidationFailed:
        return err.safeMessage.isEmpty()
                   ? WorkspaceViewModel::tr("Проверьте введённое название и путь.")
                   : err.safeMessage;
    default:
        return err.safeMessage.isEmpty()
                   ? WorkspaceViewModel::tr("Не удалось выполнить операцию.")
                   : err.safeMessage;
    }
}

}  // namespace

WorkspaceViewModel::WorkspaceViewModel(
    storage::WorkspaceStore &store,
    const QString &settingsFilePath,
    QObject *parent)
    : QObject(parent)
    , store_(store)
{
    if (!settingsFilePath.isEmpty())
        settings_ = std::make_unique<QSettings>(settingsFilePath, QSettings::IniFormat);
    else
        settings_ = std::make_unique<QSettings>();

    loadSettings();
    reconcileSelection();
    rebuildModel();
}

void WorkspaceViewModel::setFolderOpenerForTests(FolderOpener opener)
{
    folderOpener_ = std::move(opener);
}

QString WorkspaceViewModel::contextBreadcrumb() const
{
    if (!selectedProjectTitle_.isEmpty() && !selectedChatTitle_.isEmpty())
        return QStringLiteral("%1 / %2").arg(selectedProjectTitle_, selectedChatTitle_);
    if (!selectedProjectTitle_.isEmpty())
        return selectedProjectTitle_;
    return tr("Нет выбранного проекта");
}

QString WorkspaceViewModel::activeChatPath() const
{
    if (!selectedChatId_.isEmpty())
        return store_.chatDir(selectedChatId_);
    if (!selectedProjectId_.isEmpty())
        return store_.projectRoot(selectedProjectId_);
    return {};
}

QString WorkspaceViewModel::readOnlyBannerText() const
{
    if (!selectedProjectReadOnly_)
        return {};
    const QString rootPath = store_.projectRoot(selectedProjectId_);
    return tr("Проект открыт только для чтения (занят другим экземпляром или недоступен для записи): %1")
        .arg(rootPath);
}

QString WorkspaceViewModel::defaultProjectsDir() const
{
    const QString docs = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    return docs.isEmpty() ? QDir::homePath() : docs;
}

QString WorkspaceViewModel::normalizeLocalPath(const QString &pathOrUrl)
{
    const QString trimmed = pathOrUrl.trimmed();
    if (trimmed.isEmpty())
        return {};
    if (trimmed.startsWith(QLatin1String("file:"), Qt::CaseInsensitive)) {
        const QUrl url(trimmed);
        if (url.isLocalFile())
            return QDir::cleanPath(url.toLocalFile());
    }
    return QDir::cleanPath(trimmed);
}

qint64 WorkspaceViewModel::computeDirectorySizeSafe(const QString &dirPath)
{
    const QFileInfo rootInfo(dirPath);
    if (!rootInfo.exists() || !rootInfo.isDir() || rootInfo.isSymLink())
        return 0;

    constexpr int kMaxVisitedEntries = 50000;
    qint64 totalBytes = 0;
    int visited = 0;
    QStringList stack;
    stack.append(rootInfo.absoluteFilePath());

    while (!stack.isEmpty() && visited < kMaxVisitedEntries) {
        const QString current = stack.takeLast();
        const QDir dir(current);
        const QFileInfoList entries = dir.entryInfoList(
            QDir::Files | QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot);
        for (const QFileInfo &info : entries) {
            if (++visited > kMaxVisitedEntries)
                break;
            // Never follow symlinks or junctions outside the project root.
            if (info.isSymLink())
                continue;
            if (info.isDir())
                stack.append(info.absoluteFilePath());
            else
                totalBytes += info.size();
        }
    }
    return totalBytes;
}

QString WorkspaceViewModel::formatByteSize(qint64 bytes)
{
    if (bytes < 0)
        bytes = 0;
    if (bytes < 1024)
        return tr("%1 Б").arg(bytes);
    const double kb = static_cast<double>(bytes) / 1024.0;
    if (kb < 1024.0)
        return tr("%1 КБ").arg(QString::number(kb, 'f', 1));
    const double mb = kb / 1024.0;
    if (mb < 1024.0)
        return tr("%1 МБ").arg(QString::number(mb, 'f', 1));
    const double gb = mb / 1024.0;
    return tr("%1 ГБ").arg(QString::number(gb, 'f', 2));
}

void WorkspaceViewModel::loadSettings()
{
    settings_->beginGroup(QStringLiteral("workspace"));
    selectedProjectId_ = settings_->value(QStringLiteral("lastProjectId")).toString();
    selectedChatId_ = settings_->value(QStringLiteral("lastChatId")).toString();
    const QStringList expanded = settings_->value(QStringLiteral("expandedProjects")).toStringList();
    expandedProjectIds_.clear();
    for (const QString &id : expanded) {
        if (!id.isEmpty())
            expandedProjectIds_.insert(id);
    }
    settings_->endGroup();
}

void WorkspaceViewModel::saveSettings() const
{
    settings_->beginGroup(QStringLiteral("workspace"));
    settings_->setValue(QStringLiteral("lastProjectId"), selectedProjectId_);
    settings_->setValue(QStringLiteral("lastChatId"), selectedChatId_);
    QStringList expanded = expandedProjectIds_.values();
    expanded.sort();
    settings_->setValue(QStringLiteral("expandedProjects"), expanded);
    settings_->endGroup();
    settings_->sync();
}

void WorkspaceViewModel::reconcileSelection()
{
    const QList<domain::Project> projects = sortedProjects(store_);
    const bool prevHasProjects = hasProjects_;
    hasProjects_ = !projects.isEmpty();

    const QString prevProjId = emittedProjectId_;
    const QString prevChatId = emittedChatId_;
    const QString prevProjTitle = emittedProjectTitle_;
    const QString prevChatTitle = emittedChatTitle_;
    const bool prevReadOnly = emittedReadOnly_;

    QSet<QString> validProjectIds;
    for (const auto &p : projects)
        validProjectIds.insert(p.id);

    // Prune expanded IDs for projects that no longer exist.
    for (auto it = expandedProjectIds_.begin(); it != expandedProjectIds_.end();) {
        if (!validProjectIds.contains(*it))
            it = expandedProjectIds_.erase(it);
        else
            ++it;
    }

    bool projectFound = false;
    domain::Project selectedProject;
    for (const auto &p : projects) {
        if (p.id == selectedProjectId_) {
            selectedProject = p;
            projectFound = true;
            break;
        }
    }

    // If only chat ID is known or project moved, derive project from chat.
    if (!projectFound && !selectedChatId_.isEmpty()) {
        const domain::ProjectId derived = store_.projectIdForChat(selectedChatId_);
        if (!derived.isEmpty()) {
            for (const auto &p : projects) {
                if (p.id == derived) {
                    selectedProject = p;
                    selectedProjectId_ = p.id;
                    projectFound = true;
                    break;
                }
            }
        }
    }

    if (!projectFound) {
        if (!projects.isEmpty()) {
            selectedProject = projects.first();
            selectedProjectId_ = selectedProject.id;
            selectedChatId_.clear();
        } else {
            selectedProjectId_.clear();
            selectedChatId_.clear();
        }
    }

    selectedProjectTitle_.clear();
    selectedChatTitle_.clear();
    selectedProjectReadOnly_ = false;

    if (!selectedProjectId_.isEmpty()) {
        selectedProjectTitle_ = selectedProject.title;
        selectedProjectReadOnly_ = selectedProject.readOnly;
        if (!selectedChatId_.isEmpty()) {
            const QList<domain::Chat> chats = sortedChats(store_, selectedProjectId_);
            bool chatFound = false;
            for (const auto &c : chats) {
                if (c.id == selectedChatId_) {
                    selectedChatTitle_ = c.title;
                    chatFound = true;
                    expandedProjectIds_.insert(selectedProjectId_);
                    break;
                }
            }
            if (!chatFound)
                selectedChatId_.clear();
        }
    }

    if (prevHasProjects != hasProjects_)
        emit workspaceChanged();

    if (prevProjId != selectedProjectId_
        || prevChatId != selectedChatId_
        || prevProjTitle != selectedProjectTitle_
        || prevChatTitle != selectedChatTitle_
        || prevReadOnly != selectedProjectReadOnly_) {
        emittedProjectId_ = selectedProjectId_;
        emittedChatId_ = selectedChatId_;
        emittedProjectTitle_ = selectedProjectTitle_;
        emittedChatTitle_ = selectedChatTitle_;
        emittedReadOnly_ = selectedProjectReadOnly_;
        emit selectionChanged();
    }
}

void WorkspaceViewModel::rebuildModel()
{
    const QList<domain::Project> projects = sortedProjects(store_);
    const bool prevHasProjects = hasProjects_;
    hasProjects_ = !projects.isEmpty();

    QList<WorkspaceTreeModel::Row> rows;
    int pinnedProjCount = 0;
    for (const auto &p : projects) {
        if (p.pinned)
            ++pinnedProjCount;
    }
    const int unpinnedProjCount = projects.size() - pinnedProjCount;

    int pinnedProjIdx = 0;
    int unpinnedProjIdx = 0;

    for (const auto &p : projects) {
        const int groupIdx = p.pinned ? pinnedProjIdx++ : unpinnedProjIdx++;
        const int groupSize = p.pinned ? pinnedProjCount : unpinnedProjCount;
        const QList<domain::Chat> chats = sortedChats(store_, p.id);
        const bool expanded = expandedProjectIds_.contains(p.id);
        const bool missing = p.rootPath.isEmpty() || !QFileInfo::exists(p.rootPath);

        WorkspaceTreeModel::Row pRow;
        pRow.id = p.id;
        pRow.parentId.clear();
        pRow.title = p.title;
        pRow.isProject = true;
        pRow.pinned = p.pinned;
        pRow.readOnly = p.readOnly;
        pRow.expanded = expanded;
        pRow.selected = (selectedProjectId_ == p.id && selectedChatId_.isEmpty());
        pRow.rootPath = p.rootPath;
        pRow.chatCount = chats.size();
        pRow.hasActiveJobs = store_.hasActiveJobs(p.id);
        pRow.canMoveUp = (groupIdx > 0);
        pRow.canMoveDown = (groupIdx + 1 < groupSize);
        pRow.orphanCount = missing ? 0 : store_.orphanChatDirs(p.id).size();
        pRow.missing = missing;
        rows.append(std::move(pRow));

        if (!expanded)
            continue;

        int pinnedChatCount = 0;
        for (const auto &c : chats) {
            if (c.pinned)
                ++pinnedChatCount;
        }
        const int unpinnedChatCount = chats.size() - pinnedChatCount;
        int pinnedChatIdx = 0;
        int unpinnedChatIdx = 0;

        for (const auto &c : chats) {
            const int cGroupIdx = c.pinned ? pinnedChatIdx++ : unpinnedChatIdx++;
            const int cGroupSize = c.pinned ? pinnedChatCount : unpinnedChatCount;

            WorkspaceTreeModel::Row cRow;
            cRow.id = c.id;
            cRow.parentId = p.id;
            cRow.title = c.title;
            cRow.isProject = false;
            cRow.pinned = c.pinned;
            cRow.readOnly = p.readOnly;
            cRow.expanded = false;
            cRow.selected = (selectedChatId_ == c.id);
            cRow.rootPath = store_.chatDir(c.id);
            cRow.chatCount = 0;
            cRow.hasActiveJobs = store_.hasActiveJobs(c.id);
            cRow.canMoveUp = !p.readOnly && (cGroupIdx > 0);
            cRow.canMoveDown = !p.readOnly && (cGroupIdx + 1 < cGroupSize);
            cRow.orphanCount = 0;
            cRow.missing = cRow.rootPath.isEmpty() || !QFileInfo::exists(cRow.rootPath);
            rows.append(std::move(cRow));
        }
    }

    treeModel_.setRows(std::move(rows));
    if (prevHasProjects != hasProjects_)
        emit workspaceChanged();
    emit workspaceChanged();
}

void WorkspaceViewModel::setError(const QString &message)
{
    if (lastErrorMessage_ == message)
        return;
    lastErrorMessage_ = message;
    emit lastErrorChanged();
}

void WorkspaceViewModel::setNotice(const QString &message)
{
    if (lastNoticeMessage_ == message)
        return;
    lastNoticeMessage_ = message;
    emit lastNoticeChanged();
}

void WorkspaceViewModel::reload()
{
    reconcileSelection();
    rebuildModel();
}

void WorkspaceViewModel::selectItem(const QString &itemId, bool isProject)
{
    if (itemId.isEmpty())
        return;

    if (isProject) {
        selectedProjectId_ = itemId;
        selectedChatId_.clear();
    } else {
        const domain::ProjectId parentId = store_.projectIdForChat(itemId);
        if (parentId.isEmpty())
            return;
        selectedProjectId_ = parentId;
        selectedChatId_ = itemId;
        expandedProjectIds_.insert(parentId);
    }

    reconcileSelection();
    rebuildModel();
    saveSettings();
}

void WorkspaceViewModel::toggleExpanded(const QString &projectId)
{
    if (projectId.isEmpty())
        return;
    if (expandedProjectIds_.contains(projectId))
        expandedProjectIds_.remove(projectId);
    else
        expandedProjectIds_.insert(projectId);
    rebuildModel();
    saveSettings();
}

bool WorkspaceViewModel::createProject(const QString &parentDirOrUrl, const QString &title)
{
    clearMessages();
    const QString parentDir = normalizeLocalPath(parentDirOrUrl);
    const auto res = store_.createProject(parentDir, title.trimmed());
    if (!res.ok()) {
        setError(localizeError(res.error()));
        return false;
    }

    const domain::Project &created = res.value();
    expandedProjectIds_.insert(created.id);
    selectedProjectId_ = created.id;
    selectedChatId_.clear();
    reconcileSelection();
    rebuildModel();
    saveSettings();
    return true;
}

bool WorkspaceViewModel::openProject(const QString &projectDirOrUrl)
{
    clearMessages();
    const QString projectDir = normalizeLocalPath(projectDirOrUrl);
    const auto res = store_.open(projectDir);
    if (!res.ok()) {
        setError(localizeError(res.error()));
        return false;
    }

    const domain::Project &opened = res.value();
    expandedProjectIds_.insert(opened.id);
    selectedProjectId_ = opened.id;
    const QList<domain::Chat> chats = sortedChats(store_, opened.id);
    selectedChatId_ = chats.isEmpty() ? QString() : chats.first().id;
    reconcileSelection();
    rebuildModel();
    saveSettings();
    return true;
}

bool WorkspaceViewModel::createChat(const QString &projectId, const QString &title)
{
    clearMessages();
    const QString targetProject = projectId.isEmpty() ? selectedProjectId_ : projectId;
    if (targetProject.isEmpty()) {
        setError(tr("Сначала выберите проект."));
        return false;
    }
    if (store_.isProjectReadOnly(targetProject)) {
        setError(tr("Проект открыт только для чтения; создание чата заблокировано."));
        return false;
    }

    const QString finalTitle = title.trimmed().isEmpty() ? tr("Новый чат") : title.trimmed();
    const auto res = store_.createChat(targetProject, finalTitle);
    if (!res.ok()) {
        setError(localizeError(res.error()));
        return false;
    }

    expandedProjectIds_.insert(targetProject);
    selectedProjectId_ = targetProject;
    selectedChatId_ = res.value().id;
    reconcileSelection();
    rebuildModel();
    saveSettings();
    return true;
}

bool WorkspaceViewModel::renameItem(const QString &itemId, bool isProject, const QString &newTitle)
{
    clearMessages();
    const QString trimmed = newTitle.trimmed();
    if (trimmed.isEmpty()) {
        setError(tr("Название не может быть пустым."));
        return false;
    }

    const domain::Status status = isProject
                                      ? store_.renameProject(itemId, trimmed)
                                      : store_.renameChat(itemId, trimmed);
    if (!status.ok()) {
        setError(localizeError(status.error()));
        return false;
    }

    reconcileSelection();
    rebuildModel();
    return true;
}

bool WorkspaceViewModel::setPinned(const QString &itemId, bool pinned)
{
    clearMessages();
    const domain::Status status = store_.setPinned(itemId, pinned);
    if (!status.ok()) {
        setError(localizeError(status.error()));
        return false;
    }

    reconcileSelection();
    rebuildModel();
    return true;
}

bool WorkspaceViewModel::moveUp(const QString &itemId, bool isProject)
{
    clearMessages();
    if (isProject) {
        const QList<domain::Project> projects = sortedProjects(store_);
        bool targetPinned = false;
        bool found = false;
        for (const auto &p : projects) {
            if (p.id == itemId) {
                targetPinned = p.pinned;
                found = true;
                break;
            }
        }
        if (!found)
            return false;

        QStringList group;
        for (const auto &p : projects) {
            if (p.pinned == targetPinned)
                group.append(p.id);
        }
        const int pos = group.indexOf(itemId);
        if (pos <= 0)
            return false;
        const auto status = store_.reorder({}, itemId, group.at(pos - 1));
        if (!status.ok()) {
            setError(localizeError(status.error()));
            return false;
        }
        rebuildModel();
        return true;
    }

    const domain::ProjectId parentId = store_.projectIdForChat(itemId);
    if (parentId.isEmpty())
        return false;
    const QList<domain::Chat> chats = sortedChats(store_, parentId);
    bool targetPinned = false;
    bool found = false;
    for (const auto &c : chats) {
        if (c.id == itemId) {
            targetPinned = c.pinned;
            found = true;
            break;
        }
    }
    if (!found)
        return false;

    QStringList group;
    for (const auto &c : chats) {
        if (c.pinned == targetPinned)
            group.append(c.id);
    }
    const int pos = group.indexOf(itemId);
    if (pos <= 0)
        return false;
    const auto status = store_.reorder(parentId, itemId, group.at(pos - 1));
    if (!status.ok()) {
        setError(localizeError(status.error()));
        return false;
    }
    rebuildModel();
    return true;
}

bool WorkspaceViewModel::moveDown(const QString &itemId, bool isProject)
{
    clearMessages();
    if (isProject) {
        const QList<domain::Project> projects = sortedProjects(store_);
        bool targetPinned = false;
        bool found = false;
        for (const auto &p : projects) {
            if (p.id == itemId) {
                targetPinned = p.pinned;
                found = true;
                break;
            }
        }
        if (!found)
            return false;

        QStringList group;
        for (const auto &p : projects) {
            if (p.pinned == targetPinned)
                group.append(p.id);
        }
        const int pos = group.indexOf(itemId);
        if (pos < 0 || pos + 1 >= group.size())
            return false;
        const QString beforeId = (pos + 2 < group.size()) ? group.at(pos + 2) : QString();
        const auto status = store_.reorder({}, itemId, beforeId);
        if (!status.ok()) {
            setError(localizeError(status.error()));
            return false;
        }
        rebuildModel();
        return true;
    }

    const domain::ProjectId parentId = store_.projectIdForChat(itemId);
    if (parentId.isEmpty())
        return false;
    const QList<domain::Chat> chats = sortedChats(store_, parentId);
    bool targetPinned = false;
    bool found = false;
    for (const auto &c : chats) {
        if (c.id == itemId) {
            targetPinned = c.pinned;
            found = true;
            break;
        }
    }
    if (!found)
        return false;

    QStringList group;
    for (const auto &c : chats) {
        if (c.pinned == targetPinned)
            group.append(c.id);
    }
    const int pos = group.indexOf(itemId);
    if (pos < 0 || pos + 1 >= group.size())
        return false;
    const QString beforeId = (pos + 2 < group.size()) ? group.at(pos + 2) : QString();
    const auto status = store_.reorder(parentId, itemId, beforeId);
    if (!status.ok()) {
        setError(localizeError(status.error()));
        return false;
    }
    rebuildModel();
    return true;
}

bool WorkspaceViewModel::reorderByDrop(
    const QString &draggedId,
    bool draggedIsProject,
    const QString &draggedParentId,
    const QString &targetId,
    bool targetIsProject,
    const QString &targetParentId,
    bool dropAfter)
{
    clearMessages();
    if (draggedId.isEmpty() || targetId.isEmpty() || draggedId == targetId)
        return false;

    if (draggedIsProject != targetIsProject) {
        setError(tr("Нельзя переставлять проект и чат относительно друг друга."));
        return false;
    }

    if (!draggedIsProject && draggedParentId != targetParentId) {
        setError(tr("Чаты нельзя переносить между проектами."));
        return false;
    }

    QStringList group;
    QString reorderParentId;

    if (draggedIsProject) {
        const QList<domain::Project> projects = sortedProjects(store_);
        bool dragFound = false;
        bool targetFound = false;
        bool dragPinned = false;
        bool targetPinned = false;
        for (const auto &p : projects) {
            if (p.id == draggedId) {
                dragFound = true;
                dragPinned = p.pinned;
            }
            if (p.id == targetId) {
                targetFound = true;
                targetPinned = p.pinned;
            }
        }
        if (!dragFound || !targetFound)
            return false;
        if (dragPinned != targetPinned) {
            setError(tr("Перестановка возможна только внутри одной группы (закреплённые или обычные)."));
            return false;
        }
        for (const auto &p : projects) {
            if (p.pinned == dragPinned)
                group.append(p.id);
        }
    } else {
        reorderParentId = draggedParentId;
        if (store_.isProjectReadOnly(reorderParentId)) {
            setError(tr("Проект открыт только для чтения; изменение порядка заблокировано."));
            return false;
        }
        const QList<domain::Chat> chats = sortedChats(store_, reorderParentId);
        bool dragFound = false;
        bool targetFound = false;
        bool dragPinned = false;
        bool targetPinned = false;
        for (const auto &c : chats) {
            if (c.id == draggedId) {
                dragFound = true;
                dragPinned = c.pinned;
            }
            if (c.id == targetId) {
                targetFound = true;
                targetPinned = c.pinned;
            }
        }
        if (!dragFound || !targetFound) {
            setError(tr("Чаты нельзя переносить между проектами."));
            return false;
        }
        if (dragPinned != targetPinned) {
            setError(tr("Перестановка возможна только внутри одной группы (закреплённые или обычные)."));
            return false;
        }
        for (const auto &c : chats) {
            if (c.pinned == dragPinned)
                group.append(c.id);
        }
    }

    const int targetPos = group.indexOf(targetId);
    if (targetPos < 0)
        return false;

    QString beforeId;
    if (!dropAfter) {
        beforeId = targetId;
    } else if (targetPos + 1 < group.size()) {
        beforeId = group.at(targetPos + 1);
    }
    if (beforeId == draggedId)
        return false;

    const domain::Status status = store_.reorder(reorderParentId, draggedId, beforeId);
    if (!status.ok()) {
        setError(localizeError(status.error()));
        return false;
    }

    rebuildModel();
    return true;
}

bool WorkspaceViewModel::detachProject(const QString &projectId)
{
    clearMessages();
    const domain::Status status = store_.detachProject(projectId);
    if (!status.ok()) {
        setError(localizeError(status.error()));
        return false;
    }
    if (selectedProjectId_ == projectId) {
        selectedProjectId_.clear();
        selectedChatId_.clear();
    }
    expandedProjectIds_.remove(projectId);
    reconcileSelection();
    rebuildModel();
    saveSettings();
    return true;
}

QVariantMap WorkspaceViewModel::inspectTrashTarget(const QString &itemId, bool isProject) const
{
    QVariantMap info;
    info.insert(QStringLiteral("id"), itemId);
    info.insert(QStringLiteral("isProject"), isProject);

    QString title;
    QString path;
    int chatCount = 0;
    bool readOnly = false;
    bool found = false;

    if (isProject) {
        for (const auto &p : store_.listProjects()) {
            if (p.id == itemId) {
                title = p.title;
                path = p.rootPath;
                chatCount = store_.listChats(p.id).size();
                readOnly = p.readOnly;
                found = true;
                break;
            }
        }
    } else {
        const domain::ProjectId pid = store_.projectIdForChat(itemId);
        if (!pid.isEmpty()) {
            readOnly = store_.isProjectReadOnly(pid);
            for (const auto &c : store_.listChats(pid)) {
                if (c.id == itemId) {
                    title = c.title;
                    path = store_.chatDir(c.id);
                    chatCount = 1;
                    found = true;
                    break;
                }
            }
        }
    }

    const qint64 totalBytes = found ? computeDirectorySizeSafe(path) : 0;
    const bool hasActive = found ? store_.hasActiveJobs(itemId) : false;
    const QStringList unknownFiles = found ? store_.detectUnknownFiles(itemId) : QStringList{};
    const bool pathMissing = !found || path.isEmpty() || !QFileInfo::exists(path);

    QStringList reasons;
    if (!found)
        reasons.append(tr("Объект не найден."));
    if (readOnly)
        reasons.append(tr("Проект открыт только для чтения."));
    if (hasActive)
        reasons.append(tr("Есть активные задачи генерации. Дождитесь завершения или остановите наблюдение."));
    if (!unknownFiles.isEmpty())
        reasons.append(tr("Обнаружены неизвестные файлы (%1 шт.). Они не удаляются автоматически.").arg(unknownFiles.size()));
    if (found && pathMissing)
        reasons.append(tr("Каталог на диске отсутствует."));

    const bool blocked = !reasons.isEmpty();

    info.insert(QStringLiteral("title"), title);
    info.insert(QStringLiteral("path"), path);
    info.insert(QStringLiteral("chatCount"), chatCount);
    info.insert(QStringLiteral("totalBytes"), totalBytes);
    info.insert(QStringLiteral("formattedSize"), formatByteSize(totalBytes));
    info.insert(QStringLiteral("readOnly"), readOnly);
    info.insert(QStringLiteral("hasActiveJobs"), hasActive);
    info.insert(QStringLiteral("unknownFiles"), unknownFiles);
    info.insert(QStringLiteral("blocked"), blocked);
    info.insert(QStringLiteral("blockReason"), reasons.join(QLatin1Char('\n')));
    return info;
}

bool WorkspaceViewModel::confirmTrash(const QString &itemId)
{
    clearMessages();
    const domain::Status status = store_.trash(itemId);
    if (!status.ok()) {
        setError(localizeError(status.error()));
        return false;
    }

    if (selectedProjectId_ == itemId || selectedChatId_ == itemId) {
        if (selectedProjectId_ == itemId)
            selectedProjectId_.clear();
        selectedChatId_.clear();
    }
    expandedProjectIds_.remove(itemId);
    reconcileSelection();
    rebuildModel();
    saveSettings();
    return true;
}

bool WorkspaceViewModel::recoverOrphanChats(const QString &projectId)
{
    clearMessages();
    const QStringList orphans = store_.orphanChatDirs(projectId);
    if (orphans.isEmpty())
        return true;

    for (const QString &dirName : orphans) {
        const auto res = store_.recoverChat(projectId, dirName);
        if (!res.ok()) {
            setError(localizeError(res.error()));
            rebuildModel();
            return false;
        }
    }
    expandedProjectIds_.insert(projectId);
    reconcileSelection();
    rebuildModel();
    saveSettings();
    return true;
}

void WorkspaceViewModel::clearMessages()
{
    setError({});
    setNotice({});
}

int WorkspaceViewModel::rowIndexForSelection() const
{
    if (!selectedChatId_.isEmpty())
        return treeModel_.indexOfId(selectedChatId_, false);
    if (!selectedProjectId_.isEmpty())
        return treeModel_.indexOfId(selectedProjectId_, true);
    return -1;
}

int WorkspaceViewModel::parentRowIndex(int rowIndex) const
{
    const auto &rows = treeModel_.rows();
    if (rowIndex < 0 || rowIndex >= rows.size())
        return -1;
    const QString &pid = rows[rowIndex].parentId;
    if (pid.isEmpty())
        return -1;
    return treeModel_.indexOfId(pid, true);
}

QVariantMap WorkspaceViewModel::rowInfo(int rowIndex) const
{
    const auto &rows = treeModel_.rows();
    if (rowIndex < 0 || rowIndex >= rows.size())
        return {};
    const auto &r = rows.at(rowIndex);
    return {
        {QStringLiteral("itemId"), r.id},
        {QStringLiteral("parentId"), r.parentId},
        {QStringLiteral("isProject"), r.isProject},
        {QStringLiteral("pinned"), r.pinned},
        {QStringLiteral("readOnly"), r.readOnly},
        {QStringLiteral("rootPath"), r.rootPath},
        {QStringLiteral("missing"), r.missing},
    };
}

bool WorkspaceViewModel::openItemFolder(const QString &itemId, bool isProject)
{
    clearMessages();
    if (itemId.isEmpty())
        return false;
    const QString path = isProject ? store_.projectRoot(itemId) : store_.chatDir(itemId);
    if (path.isEmpty() || !QFileInfo::exists(path)) {
        setError(tr("Папка не найдена на диске."));
        return false;
    }
    const bool ok = folderOpener_
                        ? folderOpener_(path)
                        : QDesktopServices::openUrl(QUrl::fromLocalFile(path));
    if (!ok) {
        setError(tr("Не удалось открыть папку в системном файловом менеджере."));
        return false;
    }
    return true;
}

QString WorkspaceViewModel::previewProjectPath(const QString &parentDirOrUrl, const QString &title) const
{
    const QString parentDir = normalizeLocalPath(parentDirOrUrl);
    if (parentDir.isEmpty())
        return {};
    const QString safeName = domain::makeSafeDirName(title.trimmed().isEmpty() ? tr("project") : title.trimmed(), QStringLiteral("new"));
    return QDir(parentDir).filePath(safeName);
}

}  // namespace gladmediagen::presentation
