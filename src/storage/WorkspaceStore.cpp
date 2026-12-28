#include "storage/WorkspaceStore.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QSet>

#include "domain/DomainRules.h"
#include "domain/workspace/PathSafety.h"
#include "domain/workspace/WorkspaceOrdering.h"
#include "storage/StorageMigration.h"

namespace gladmediagen::storage {

namespace {

constexpr const char *kProjectManifestName = "project.json";
constexpr const char *kChatManifestName = "chat.json";
constexpr const char *kDraftFileName = "draft.json";
constexpr const char *kLockFileName = ".gladmediagen.lock";

bool isActiveJobState(domain::JobState state)
{
    return state == domain::JobState::Queued
           || state == domain::JobState::Submitting
           || state == domain::JobState::Polling
           || state == domain::JobState::Downloading
           || state == domain::JobState::Saving;
}

QList<domain::OrderItem> projectsToOrder(const QList<domain::Project> &projects)
{
    QList<domain::OrderItem> items;
    items.reserve(projects.size());
    for (const auto &p : projects)
        items.append({p.id, p.pinned, p.rank});
    return items;
}

QList<domain::OrderItem> chatsToOrder(const QList<domain::Chat> &chats)
{
    QList<domain::OrderItem> items;
    items.reserve(chats.size());
    for (const auto &c : chats)
        items.append({c.id, c.pinned, c.rank});
    return items;
}

}  // namespace

WorkspaceStore::WorkspaceStore(
    QString appDataDir,
    domain::IClock &clock,
    domain::IIdGenerator &ids,
    ITrashBackend *trashBackend,
    const IWritePolicy *writePolicy)
    : appDataDir_(QDir::cleanPath(appDataDir))
    , clock_(clock)
    , ids_(ids)
    , trashBackend_(trashBackend ? trashBackend : &defaultTrash_)
    , writePolicy_(writePolicy)
{
    QDir().mkpath(appDataDir_);
    loadWorkspaceIndex();
}

WorkspaceStore::~WorkspaceStore() = default;

QString WorkspaceStore::workspaceJsonPath() const
{
    return QDir(appDataDir_).filePath(QStringLiteral("workspace.json"));
}

QString WorkspaceStore::workspaceLockPath() const
{
    return QDir(appDataDir_).filePath(QStringLiteral("workspace.lock"));
}

QString WorkspaceStore::findUniqueDir(const QString &parentDir, const QString &baseName) const
{
    QString candidate = QDir(parentDir).filePath(baseName);
    if (!QFileInfo::exists(candidate))
        return candidate;
    for (int i = 2; i < 1000; ++i) {
        candidate = QDir(parentDir).filePath(QStringLiteral("%1-%2").arg(baseName).arg(i));
        if (!QFileInfo::exists(candidate))
            return candidate;
    }
    return {};
}

domain::Status WorkspaceStore::loadWorkspaceIndex()
{
    indexLoaded_ = true;
    projects_.clear();
    workspaceRevision_ = 0;

    if (!QFileInfo::exists(workspaceJsonPath()))
        return domain::Status::success();

    const auto migRes = loadAndMigrateJson(workspaceJsonPath(), DocumentKind::Workspace, false, writePolicy_);
    if (!migRes.ok())
        return domain::Status::failure(migRes.error());

    const QJsonObject root = migRes.value().object;
    workspaceRevision_ = root.value(QStringLiteral("revision")).toInteger(0);
    const QJsonArray arr = root.value(QStringLiteral("projects")).toArray();

    for (const QJsonValue &val : arr) {
        if (!val.isObject())
            continue;
        const QJsonObject obj = val.toObject();
        const QString id = obj.value(QStringLiteral("id")).toString();
        const QString path = obj.value(QStringLiteral("path")).toString();
        if (id.isEmpty() || path.isEmpty())
            continue;

        ProjectRecord rec;
        rec.project.id = id;
        rec.project.rootPath = QDir::cleanPath(path);
        rec.project.pinned = obj.value(QStringLiteral("pinned")).toBool(false);
        rec.project.rank = obj.value(QStringLiteral("rank")).toInt(0);
        rec.project.title = QFileInfo(path).fileName();

        const QString manifestPath = QDir(rec.project.rootPath).filePath(QString::fromLatin1(kProjectManifestName));
        if (QFileInfo::exists(manifestPath)) {
            const auto projRes = loadAndMigrateJson(manifestPath, DocumentKind::Project, true);
            if (projRes.ok()) {
                const QJsonObject pObj = projRes.value().object;
                rec.project.title = pObj.value(QStringLiteral("title")).toString(rec.project.title);
                const QString lockPath = QDir(rec.project.rootPath).filePath(QString::fromLatin1(kLockFileName));
                rec.lock = std::make_unique<ProjectLock>(lockPath);
                if (rec.lock->tryLock(0)) {
                    rec.project.readOnly = false;
                } else {
                    rec.project.readOnly = true;
                    rec.lock.reset();
                }
                loadProjectChats(rec, rec.project.readOnly);
            } else {
                rec.project.readOnly = true;
            }
        } else {
            rec.project.readOnly = true;
        }

        projects_.push_back(std::move(rec));
    }

    QList<domain::OrderItem> order;
    for (const auto &r : projects_)
        order.append({r.project.id, r.project.pinned, r.project.rank});
    const auto normalized = domain::normalizeOrder(order);
    QHash<QString, domain::OrderItem> byId;
    for (const auto &item : normalized)
        byId.insert(item.id, item);
    for (auto &r : projects_) {
        r.project.pinned = byId[r.project.id].pinned;
        r.project.rank = byId[r.project.id].rank;
    }

    return domain::Status::success();
}

domain::Status WorkspaceStore::saveWorkspaceIndexLocked()
{
    ProjectLock indexLock(workspaceLockPath());
    if (!indexLock.tryLock(2000)) {
        return domain::Status::failure(domain::Error{
            domain::ErrorCode::Conflict,
            std::nullopt,
            QStringLiteral("Workspace index is currently locked by another instance"),
            domain::RetryKind::UserDecision,
        });
    }

    if (QFileInfo::exists(workspaceJsonPath())) {
        const auto cur = readJsonObject(workspaceJsonPath());
        if (cur.ok()) {
            const qint64 diskRev = cur.value().value(QStringLiteral("revision")).toInteger(0);
            if (diskRev != workspaceRevision_) {
                return domain::Status::failure(domain::Error{
                    domain::ErrorCode::Conflict,
                    QStringLiteral("revision"),
                    QStringLiteral("Workspace index revision conflict; reload required"),
                    domain::RetryKind::UserDecision,
                });
            }
        }
    }

    QJsonArray arr;
    for (const auto &rec : projects_) {
        QJsonObject obj;
        obj.insert(QStringLiteral("id"), rec.project.id);
        obj.insert(QStringLiteral("path"), rec.project.rootPath);
        obj.insert(QStringLiteral("pinned"), rec.project.pinned);
        obj.insert(QStringLiteral("rank"), rec.project.rank);
        arr.append(obj);
    }

    const qint64 nextRev = workspaceRevision_ + 1;
    QJsonObject root;
    root.insert(QStringLiteral("schemaVersion"), kCurrentSchemaVersion);
    root.insert(QStringLiteral("revision"), nextRev);
    root.insert(QStringLiteral("projects"), arr);

    const auto status = writeJsonAtomic(workspaceJsonPath(), root, writePolicy_);
    if (status.ok())
        workspaceRevision_ = nextRev;
    return status;
}

domain::Status WorkspaceStore::saveProjectManifest(const ProjectRecord &rec)
{
    if (rec.project.readOnly) {
        return domain::Status::failure(domain::Error{
            domain::ErrorCode::Conflict,
            std::nullopt,
            QStringLiteral("Project is opened read-only"),
            domain::RetryKind::Never,
        });
    }

    QJsonArray chatsArr;
    for (const auto &chat : rec.chats) {
        QJsonObject cObj;
        cObj.insert(QStringLiteral("id"), chat.id);
        cObj.insert(QStringLiteral("dir"), chat.dirName);
        cObj.insert(QStringLiteral("pinned"), chat.pinned);
        cObj.insert(QStringLiteral("rank"), chat.rank);
        chatsArr.append(cObj);
    }

    QJsonObject obj;
    obj.insert(QStringLiteral("schemaVersion"), kCurrentSchemaVersion);
    obj.insert(QStringLiteral("id"), rec.project.id);
    obj.insert(QStringLiteral("title"), rec.project.title);
    obj.insert(QStringLiteral("chats"), chatsArr);

    const QString manifestPath = QDir(rec.project.rootPath).filePath(QString::fromLatin1(kProjectManifestName));
    return writeJsonAtomic(manifestPath, obj, writePolicy_);
}

domain::Status WorkspaceStore::loadProjectChats(ProjectRecord &rec, bool readOnly)
{
    rec.chats.clear();
    const QString manifestPath = QDir(rec.project.rootPath).filePath(QString::fromLatin1(kProjectManifestName));
    const auto migRes = loadAndMigrateJson(manifestPath, DocumentKind::Project, readOnly, writePolicy_);
    if (!migRes.ok())
        return domain::Status::failure(migRes.error());

    const QJsonObject pObj = migRes.value().object;
    const QJsonArray chatsArr = pObj.value(QStringLiteral("chats")).toArray();

    for (const QJsonValue &val : chatsArr) {
        if (!val.isObject())
            continue;
        const QJsonObject cObj = val.toObject();
        const QString chatId = cObj.value(QStringLiteral("id")).toString();
        const QString dirName = cObj.value(QStringLiteral("dir")).toString();
        if (chatId.isEmpty() || !domain::isSafePathSegment(dirName))
            continue;

        domain::Chat chat;
        chat.id = chatId;
        chat.projectId = rec.project.id;
        chat.dirName = dirName;
        chat.pinned = cObj.value(QStringLiteral("pinned")).toBool(false);
        chat.rank = cObj.value(QStringLiteral("rank")).toInt(0);
        chat.title = dirName;

        const QString chatPath = QDir(rec.project.rootPath).filePath(dirName);
        if (domain::isPathWithinRoot(rec.project.rootPath, chatPath)) {
            const QString chatManifest = QDir(chatPath).filePath(QString::fromLatin1(kChatManifestName));
            if (QFileInfo::exists(chatManifest)) {
                const auto chatMig = loadAndMigrateJson(chatManifest, DocumentKind::Chat, readOnly, writePolicy_);
                if (chatMig.ok())
                    chat.title = chatMig.value().object.value(QStringLiteral("title")).toString(chat.title);
            }
        }
        rec.chats.append(std::move(chat));
    }

    const auto normalized = domain::normalizeOrder(chatsToOrder(rec.chats));
    QHash<QString, domain::OrderItem> byId;
    for (const auto &item : normalized)
        byId.insert(item.id, item);
    for (auto &c : rec.chats) {
        c.pinned = byId[c.id].pinned;
        c.rank = byId[c.id].rank;
    }

    return domain::Status::success();
}

domain::Result<domain::Project> WorkspaceStore::createProject(const QString &parentDir, const QString &title)
{
    if (parentDir.isEmpty() || title.trimmed().isEmpty()) {
        return domain::Result<domain::Project>::failure(domain::Error{
            domain::ErrorCode::ValidationFailed,
            QStringLiteral("title"),
            QStringLiteral("Project path and title are required"),
            domain::RetryKind::Never,
        });
    }

    if (!QDir().mkpath(parentDir)) {
        return domain::Result<domain::Project>::failure(domain::Error{
            domain::ErrorCode::PermissionDenied,
            std::nullopt,
            QStringLiteral("Unable to access parent directory for new project"),
            domain::RetryKind::Never,
        });
    }

    const domain::ProjectId projectId = ids_.nextId();
    const QString dirName = domain::makeSafeDirName(title, projectId);
    const QString projectPath = findUniqueDir(parentDir, dirName);
    if (projectPath.isEmpty() || !QDir().mkdir(projectPath)) {
        return domain::Result<domain::Project>::failure(domain::Error{
            domain::ErrorCode::PermissionDenied,
            std::nullopt,
            QStringLiteral("Unable to create new project directory without overwriting"),
            domain::RetryKind::Never,
        });
    }

    const QString canonicalPath = QFileInfo(projectPath).canonicalFilePath();
    ProjectRecord rec;
    rec.project.id = projectId;
    rec.project.title = title.trimmed();
    rec.project.rootPath = canonicalPath.isEmpty() ? QDir::cleanPath(projectPath) : canonicalPath;
    rec.project.pinned = false;

    int maxRank = -1;
    for (const auto &p : projects_) {
        if (!p.project.pinned && p.project.rank > maxRank)
            maxRank = p.project.rank;
    }
    rec.project.rank = maxRank + 1;
    rec.project.readOnly = false;

    const QString lockPath = QDir(rec.project.rootPath).filePath(QString::fromLatin1(kLockFileName));
    rec.lock = std::make_unique<ProjectLock>(lockPath);
    if (!rec.lock->tryLock(0)) {
        return domain::Result<domain::Project>::failure(domain::Error{
            domain::ErrorCode::Conflict,
            std::nullopt,
            QStringLiteral("Unable to acquire project writer lock"),
            domain::RetryKind::Never,
        });
    }

    const auto manifestStatus = saveProjectManifest(rec);
    if (!manifestStatus.ok())
        return domain::Result<domain::Project>::failure(manifestStatus.error());

    const domain::Project created = rec.project;
    projects_.push_back(std::move(rec));

    const auto idxStatus = saveWorkspaceIndexLocked();
    if (!idxStatus.ok()) {
        projects_.pop_back();
        return domain::Result<domain::Project>::failure(idxStatus.error());
    }

    return domain::Result<domain::Project>::success(created);
}

domain::Result<domain::Project> WorkspaceStore::open(const QString &projectDir)
{
    const QFileInfo dirInfo(projectDir);
    if (!dirInfo.exists() || !dirInfo.isDir()) {
        return domain::Result<domain::Project>::failure(domain::Error{
            domain::ErrorCode::MissingAsset,
            std::nullopt,
            QStringLiteral("Project directory does not exist"),
            domain::RetryKind::Never,
        });
    }

    const QString canonicalPath = dirInfo.canonicalFilePath();
    const QString manifestPath = QDir(canonicalPath).filePath(QString::fromLatin1(kProjectManifestName));
    if (!QFileInfo::exists(manifestPath)) {
        return domain::Result<domain::Project>::failure(domain::Error{
            domain::ErrorCode::MissingAsset,
            QStringLiteral("project.json"),
            QStringLiteral("Selected folder is not a GladMediaGen project (missing project.json)"),
            domain::RetryKind::Never,
        });
    }

    const auto lockPath = QDir(canonicalPath).filePath(QString::fromLatin1(kLockFileName));
    auto candidateLock = std::make_unique<ProjectLock>(lockPath);
    bool readOnly = false;
    if (!candidateLock->tryLock(0)) {
        readOnly = true;
        candidateLock.reset();
    }

    const auto migRes = loadAndMigrateJson(manifestPath, DocumentKind::Project, readOnly, writePolicy_);
    if (!migRes.ok())
        return domain::Result<domain::Project>::failure(migRes.error());

    const QJsonObject pObj = migRes.value().object;
    const QString id = pObj.value(QStringLiteral("id")).toString();
    const QString title = pObj.value(QStringLiteral("title")).toString(QFileInfo(canonicalPath).fileName());
    if (id.isEmpty()) {
        return domain::Result<domain::Project>::failure(domain::Error{
            domain::ErrorCode::InvalidProfile,
            QStringLiteral("id"),
            QStringLiteral("Project manifest is missing id"),
            domain::RetryKind::Never,
        });
    }

    int existingIdx = -1;
    for (int i = 0; i < static_cast<int>(projects_.size()); ++i) {
        if (projects_[i].project.id == id) {
            existingIdx = i;
            break;
        }
    }

    if (existingIdx >= 0) {
        auto &existing = projects_[existingIdx];
        const QString existingCanonical = QFileInfo(existing.project.rootPath).canonicalFilePath();
        const bool samePath = (!existingCanonical.isEmpty() && existingCanonical == canonicalPath)
                              || existing.project.rootPath == canonicalPath;
        if (!samePath && QFileInfo::exists(existing.project.rootPath)) {
            return domain::Result<domain::Project>::failure(domain::Error{
                domain::ErrorCode::Conflict,
                QStringLiteral("id"),
                QStringLiteral("Another existing project already uses the same UUID; refusing automatic merge"),
                domain::RetryKind::UserDecision,
            });
        }
        // Rebind moved project path by UUID (or refresh already open project).
        if (samePath && existing.lock && existing.lock->isLocked()) {
            // Keep our own lock when reopening same project in this instance.
            readOnly = false;
        } else {
            existing.lock = std::move(candidateLock);
        }
        existing.project.rootPath = canonicalPath;
        existing.project.title = title;
        existing.project.readOnly = readOnly;
        loadProjectChats(existing, readOnly);
        if (!samePath) {
            const auto idxStatus = saveWorkspaceIndexLocked();
            if (!idxStatus.ok())
                return domain::Result<domain::Project>::failure(idxStatus.error());
        }
        return domain::Result<domain::Project>::success(existing.project);
    }

    ProjectRecord rec;
    rec.project.id = id;
    rec.project.title = title;
    rec.project.rootPath = canonicalPath;
    rec.project.pinned = false;
    int maxRank = -1;
    for (const auto &p : projects_) {
        if (!p.project.pinned && p.project.rank > maxRank)
            maxRank = p.project.rank;
    }
    rec.project.rank = maxRank + 1;
    rec.project.readOnly = readOnly;
    rec.lock = std::move(candidateLock);

    loadProjectChats(rec, readOnly);
    const domain::Project opened = rec.project;
    projects_.push_back(std::move(rec));

    const auto idxStatus = saveWorkspaceIndexLocked();
    if (!idxStatus.ok()) {
        projects_.pop_back();
        return domain::Result<domain::Project>::failure(idxStatus.error());
    }

    return domain::Result<domain::Project>::success(opened);
}

domain::Result<domain::Chat> WorkspaceStore::createChat(
    const domain::ProjectId &projectId,
    const QString &title)
{
    if (title.trimmed().isEmpty()) {
        return domain::Result<domain::Chat>::failure(domain::Error{
            domain::ErrorCode::ValidationFailed,
            QStringLiteral("title"),
            QStringLiteral("Chat title is required"),
            domain::RetryKind::Never,
        });
    }

    for (auto &rec : projects_) {
        if (rec.project.id != projectId)
            continue;

        if (rec.project.readOnly) {
            return domain::Result<domain::Chat>::failure(domain::Error{
                domain::ErrorCode::Conflict,
                std::nullopt,
                QStringLiteral("Cannot create chat in read-only project"),
                domain::RetryKind::Never,
            });
        }

        const domain::ChatId chatId = ids_.nextId();
        const QString dirNameBase = domain::makeSafeDirName(title, chatId);
        const QString chatPath = findUniqueDir(rec.project.rootPath, dirNameBase);
        if (chatPath.isEmpty() || !domain::isPathWithinRoot(rec.project.rootPath, chatPath)) {
            return domain::Result<domain::Chat>::failure(domain::Error{
                domain::ErrorCode::PermissionDenied,
                std::nullopt,
                QStringLiteral("Unsafe or unavailable chat directory path"),
                domain::RetryKind::Never,
            });
        }

        // Crash-safe ordering (docs/ARCH.md §6): directory + chat.json + draft.json BEFORE project.json.
        if (!QDir().mkpath(QDir(chatPath).filePath(QStringLiteral("assets")))
            || !QDir().mkpath(QDir(chatPath).filePath(QStringLiteral("entries")))) {
            return domain::Result<domain::Chat>::failure(domain::Error{
                domain::ErrorCode::PermissionDenied,
                std::nullopt,
                QStringLiteral("Unable to create chat subdirectories"),
                domain::RetryKind::Never,
            });
        }

        QJsonObject chatObj;
        chatObj.insert(QStringLiteral("schemaVersion"), kCurrentSchemaVersion);
        chatObj.insert(QStringLiteral("id"), chatId);
        chatObj.insert(QStringLiteral("title"), title.trimmed());
        chatObj.insert(QStringLiteral("projectId"), projectId);

        const auto chatStatus = writeJsonAtomic(
            QDir(chatPath).filePath(QString::fromLatin1(kChatManifestName)),
            chatObj,
            writePolicy_);
        if (!chatStatus.ok())
            return domain::Result<domain::Chat>::failure(chatStatus.error());

        QJsonObject draftObj;
        draftObj.insert(QStringLiteral("schemaVersion"), kCurrentSchemaVersion);
        draftObj.insert(QStringLiteral("revision"), 0);
        draftObj.insert(QStringLiteral("prompt"), QString());
        draftObj.insert(QStringLiteral("bindings"), QJsonArray{});
        draftObj.insert(QStringLiteral("nextTags"), QJsonObject{});
        draftObj.insert(QStringLiteral("values"), QJsonObject{});

        const auto draftStatus = writeJsonAtomic(
            QDir(chatPath).filePath(QString::fromLatin1(kDraftFileName)),
            draftObj,
            writePolicy_);
        if (!draftStatus.ok())
            return domain::Result<domain::Chat>::failure(draftStatus.error());

        domain::Chat chat;
        chat.id = chatId;
        chat.projectId = projectId;
        chat.title = title.trimmed();
        chat.dirName = QFileInfo(chatPath).fileName();
        chat.pinned = false;

        int maxRank = -1;
        for (const auto &existing : rec.chats) {
            if (!existing.pinned && existing.rank > maxRank)
                maxRank = existing.rank;
        }
        chat.rank = maxRank + 1;

        rec.chats.append(chat);
        const auto manifestStatus = saveProjectManifest(rec);
        if (!manifestStatus.ok()) {
            rec.chats.removeLast();
            return domain::Result<domain::Chat>::failure(manifestStatus.error());
        }

        return domain::Result<domain::Chat>::success(chat);
    }

    return domain::Result<domain::Chat>::failure(domain::Error{
        domain::ErrorCode::MissingAsset,
        QStringLiteral("projectId"),
        QStringLiteral("Project not found"),
        domain::RetryKind::Never,
    });
}

domain::Status WorkspaceStore::reorder(
    const QString &parentId,
    const QString &id,
    const QString &beforeId)
{
    if (parentId.isEmpty()) {
        // Reorder projects.
        const auto updated = domain::applyReorder(
            [this]() {
                QList<domain::Project> list;
                for (const auto &r : projects_)
                    list.append(r.project);
                return projectsToOrder(list);
            }(),
            id,
            beforeId);

        QHash<QString, domain::OrderItem> byId;
        for (const auto &item : updated)
            byId.insert(item.id, item);
        if (!byId.contains(id)) {
            return domain::Status::failure(domain::Error{
                domain::ErrorCode::MissingAsset,
                QStringLiteral("id"),
                QStringLiteral("Project not found"),
                domain::RetryKind::Never,
            });
        }
        for (auto &r : projects_) {
            r.project.pinned = byId[r.project.id].pinned;
            r.project.rank = byId[r.project.id].rank;
        }
        return saveWorkspaceIndexLocked();
    }

    // Reorder chats within the same project only (R02).
    for (auto &rec : projects_) {
        if (rec.project.id != parentId)
            continue;
        if (rec.project.readOnly) {
            return domain::Status::failure(domain::Error{
                domain::ErrorCode::Conflict,
                std::nullopt,
                QStringLiteral("Project is opened read-only"),
                domain::RetryKind::Never,
            });
        }
        bool found = false;
        for (const auto &c : rec.chats) {
            if (c.id == id) {
                found = true;
                break;
            }
        }
        if (!found) {
            return domain::Status::failure(domain::Error{
                domain::ErrorCode::Conflict,
                QStringLiteral("parentId"),
                QStringLiteral("Chat does not belong to specified project; moving chats across projects is forbidden"),
                domain::RetryKind::Never,
            });
        }
        const auto updated = domain::applyReorder(chatsToOrder(rec.chats), id, beforeId);
        QHash<QString, domain::OrderItem> byId;
        for (const auto &item : updated)
            byId.insert(item.id, item);
        for (auto &c : rec.chats) {
            c.pinned = byId[c.id].pinned;
            c.rank = byId[c.id].rank;
        }
        return saveProjectManifest(rec);
    }

    return domain::Status::failure(domain::Error{
        domain::ErrorCode::MissingAsset,
        QStringLiteral("parentId"),
        QStringLiteral("Project not found"),
        domain::RetryKind::Never,
    });
}

domain::Status WorkspaceStore::setPinned(const QString &id, bool pinned)
{
    for (const auto &r : projects_) {
        if (r.project.id == id) {
            QList<domain::Project> list;
            for (const auto &rec : projects_)
                list.append(rec.project);
            const auto updated = domain::applySetPinned(projectsToOrder(list), id, pinned);
            QHash<QString, domain::OrderItem> byId;
            for (const auto &item : updated)
                byId.insert(item.id, item);
            for (auto &rec : projects_) {
                rec.project.pinned = byId[rec.project.id].pinned;
                rec.project.rank = byId[rec.project.id].rank;
            }
            return saveWorkspaceIndexLocked();
        }
    }

    for (auto &rec : projects_) {
        for (const auto &c : rec.chats) {
            if (c.id == id) {
                if (rec.project.readOnly) {
                    return domain::Status::failure(domain::Error{
                        domain::ErrorCode::Conflict,
                        std::nullopt,
                        QStringLiteral("Project is opened read-only"),
                        domain::RetryKind::Never,
                    });
                }
                const auto updated = domain::applySetPinned(chatsToOrder(rec.chats), id, pinned);
                QHash<QString, domain::OrderItem> byId;
                for (const auto &item : updated)
                    byId.insert(item.id, item);
                for (auto &chat : rec.chats) {
                    chat.pinned = byId[chat.id].pinned;
                    chat.rank = byId[chat.id].rank;
                }
                return saveProjectManifest(rec);
            }
        }
    }

    return domain::Status::failure(domain::Error{
        domain::ErrorCode::MissingAsset,
        QStringLiteral("id"),
        QStringLiteral("Project or chat not found"),
        domain::RetryKind::Never,
    });
}

domain::Status WorkspaceStore::renameProject(const domain::ProjectId &projectId, const QString &newTitle)
{
    if (newTitle.trimmed().isEmpty()) {
        return domain::Status::failure(domain::Error{
            domain::ErrorCode::ValidationFailed,
            QStringLiteral("title"),
            QStringLiteral("Title cannot be empty"),
            domain::RetryKind::Never,
        });
    }
    for (auto &rec : projects_) {
        if (rec.project.id != projectId)
            continue;
        if (rec.project.readOnly) {
            return domain::Status::failure(domain::Error{
                domain::ErrorCode::Conflict,
                std::nullopt,
                QStringLiteral("Project is opened read-only"),
                domain::RetryKind::Never,
            });
        }
        const QString oldTitle = rec.project.title;
        rec.project.title = newTitle.trimmed();
        const auto status = saveProjectManifest(rec);
        if (!status.ok())
            rec.project.title = oldTitle;
        return status;
    }
    return domain::Status::failure(domain::Error{
        domain::ErrorCode::MissingAsset,
        QStringLiteral("projectId"),
        QStringLiteral("Project not found"),
        domain::RetryKind::Never,
    });
}

domain::Status WorkspaceStore::renameChat(const domain::ChatId &chatId, const QString &newTitle)
{
    if (newTitle.trimmed().isEmpty()) {
        return domain::Status::failure(domain::Error{
            domain::ErrorCode::ValidationFailed,
            QStringLiteral("title"),
            QStringLiteral("Title cannot be empty"),
            domain::RetryKind::Never,
        });
    }
    for (auto &rec : projects_) {
        for (auto &chat : rec.chats) {
            if (chat.id != chatId)
                continue;
            if (rec.project.readOnly) {
                return domain::Status::failure(domain::Error{
                    domain::ErrorCode::Conflict,
                    std::nullopt,
                    QStringLiteral("Project is opened read-only"),
                    domain::RetryKind::Never,
                });
            }
            const QString chatManifestPath = QDir(QDir(rec.project.rootPath).filePath(chat.dirName))
                                                 .filePath(QString::fromLatin1(kChatManifestName));
            QJsonObject obj;
            obj.insert(QStringLiteral("schemaVersion"), kCurrentSchemaVersion);
            obj.insert(QStringLiteral("id"), chat.id);
            obj.insert(QStringLiteral("title"), newTitle.trimmed());
            obj.insert(QStringLiteral("projectId"), rec.project.id);
            const auto status = writeJsonAtomic(chatManifestPath, obj, writePolicy_);
            if (status.ok())
                chat.title = newTitle.trimmed();
            return status;
        }
    }
    return domain::Status::failure(domain::Error{
        domain::ErrorCode::MissingAsset,
        QStringLiteral("chatId"),
        QStringLiteral("Chat not found"),
        domain::RetryKind::Never,
    });
}

domain::Status WorkspaceStore::detachProject(const domain::ProjectId &projectId)
{
    for (int i = 0; i < static_cast<int>(projects_.size()); ++i) {
        if (projects_[i].project.id == projectId) {
            ProjectRecord removed = std::move(projects_[i]);
            projects_.erase(projects_.begin() + i);
            const auto status = saveWorkspaceIndexLocked();
            if (!status.ok())
                projects_.insert(projects_.begin() + i, std::move(removed));
            return status;
        }
    }
    return domain::Status::failure(domain::Error{
        domain::ErrorCode::MissingAsset,
        QStringLiteral("projectId"),
        QStringLiteral("Project not found"),
        domain::RetryKind::Never,
    });
}

bool WorkspaceStore::isChatActive(const QString &chatDirPath) const
{
    const QDir entriesDir(QDir(chatDirPath).filePath(QStringLiteral("entries")));
    if (!entriesDir.exists())
        return false;
    const QFileInfoList entries = entriesDir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QFileInfo &entry : entries) {
        if (entry.fileName().startsWith(QStringLiteral(".staging-")))
            continue;
        const QString jobPath = QDir(entry.filePath()).filePath(QStringLiteral("job.json"));
        const auto res = readJsonObject(jobPath);
        if (!res.ok())
            continue;
        const auto state = domain::jobStateFromString(
            res.value().value(QStringLiteral("state")).toString());
        if (state.has_value() && isActiveJobState(*state))
            return true;
    }
    return false;
}

QStringList WorkspaceStore::unknownFilesInChatDir(const QString &chatDirPath) const
{
    QStringList unknown;
    const QDir dir(chatDirPath);
    if (!dir.exists())
        return unknown;

    const QSet<QString> allowedNames = {
        QStringLiteral("chat.json"),
        QStringLiteral("chat.json.bak"),
        QStringLiteral("draft.json"),
        QStringLiteral("draft.json.bak"),
        QStringLiteral("assets"),
        QStringLiteral("entries"),
    };
    for (const QFileInfo &info : dir.entryInfoList(
             QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System)) {
        if (!allowedNames.contains(info.fileName()))
            unknown.append(info.filePath());
    }
    return unknown;
}

QStringList WorkspaceStore::unknownFilesInProjectDir(const ProjectRecord &rec) const
{
    QStringList unknown;
    const QDir dir(rec.project.rootPath);
    if (!dir.exists())
        return unknown;

    QSet<QString> knownDirs;
    for (const auto &c : rec.chats)
        knownDirs.insert(c.dirName);

    const QSet<QString> allowedRootFiles = {
        QStringLiteral("project.json"),
        QStringLiteral("project.json.bak"),
        QStringLiteral(".gladmediagen.lock"),
    };

    for (const QFileInfo &info : dir.entryInfoList(
             QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System)) {
        const QString name = info.fileName();
        if (allowedRootFiles.contains(name))
            continue;
        if (info.isDir() && knownDirs.contains(name)) {
            unknown.append(unknownFilesInChatDir(info.filePath()));
            continue;
        }
        unknown.append(info.filePath());
    }
    return unknown;
}

QStringList WorkspaceStore::detectUnknownFiles(const QString &id) const
{
    for (const auto &rec : projects_) {
        if (rec.project.id == id)
            return unknownFilesInProjectDir(rec);
        for (const auto &chat : rec.chats) {
            if (chat.id == id)
                return unknownFilesInChatDir(QDir(rec.project.rootPath).filePath(chat.dirName));
        }
    }
    return {};
}

bool WorkspaceStore::hasActiveJobs(const QString &id) const
{
    for (const auto &rec : projects_) {
        if (rec.project.id == id) {
            for (const auto &chat : rec.chats) {
                if (isChatActive(QDir(rec.project.rootPath).filePath(chat.dirName)))
                    return true;
            }
            return false;
        }
        for (const auto &chat : rec.chats) {
            if (chat.id == id)
                return isChatActive(QDir(rec.project.rootPath).filePath(chat.dirName));
        }
    }
    return false;
}

domain::Status WorkspaceStore::trash(const QString &id)
{
    // Project removal.
    for (int i = 0; i < static_cast<int>(projects_.size()); ++i) {
        if (projects_[i].project.id != id)
            continue;
        auto &rec = projects_[i];
        if (rec.project.readOnly) {
            return domain::Status::failure(domain::Error{
                domain::ErrorCode::Conflict,
                std::nullopt,
                QStringLiteral("Cannot trash read-only project"),
                domain::RetryKind::Never,
            });
        }
        if (domain::containsSymlinkEscape(rec.project.rootPath, rec.project.rootPath)) {
            return domain::Status::failure(domain::Error{
                domain::ErrorCode::PermissionDenied,
                std::nullopt,
                QStringLiteral("Project contains symbolic link escaping project root"),
                domain::RetryKind::Never,
            });
        }
        if (hasActiveJobs(id)) {
            return domain::Status::failure(domain::Error{
                domain::ErrorCode::Conflict,
                std::nullopt,
                QStringLiteral("Cannot remove project with active generation jobs"),
                domain::RetryKind::Never,
            });
        }
        if (!unknownFilesInProjectDir(rec).isEmpty()) {
            return domain::Status::failure(domain::Error{
                domain::ErrorCode::Conflict,
                std::nullopt,
                QStringLiteral("Cannot remove project containing unknown files"),
                domain::RetryKind::UserDecision,
            });
        }

        const QString rootPath = rec.project.rootPath;
        const QString lockPath = QDir(rootPath).filePath(QString::fromLatin1(kLockFileName));
        if (rec.lock)
            rec.lock->unlock();

        const auto trashStatus = trashBackend_->moveToTrash(rootPath);
        if (!trashStatus.ok()) {
            rec.lock = std::make_unique<ProjectLock>(lockPath);
            rec.lock->tryLock(0);
            return trashStatus;
        }

        ProjectRecord removed = std::move(projects_[i]);
        projects_.erase(projects_.begin() + i);
        const auto idxStatus = saveWorkspaceIndexLocked();
        if (!idxStatus.ok())
            return idxStatus;
        return domain::Status::success();
    }

    // Chat removal.
    for (auto &rec : projects_) {
        for (int cIdx = 0; cIdx < rec.chats.size(); ++cIdx) {
            if (rec.chats[cIdx].id != id)
                continue;
            if (rec.project.readOnly) {
                return domain::Status::failure(domain::Error{
                    domain::ErrorCode::Conflict,
                    std::nullopt,
                    QStringLiteral("Cannot trash chat in read-only project"),
                    domain::RetryKind::Never,
                });
            }
            const auto &chat = rec.chats[cIdx];
            if (!domain::isSafePathSegment(chat.dirName)) {
                return domain::Status::failure(domain::Error{
                    domain::ErrorCode::PermissionDenied,
                    std::nullopt,
                    QStringLiteral("Unsafe chat directory name"),
                    domain::RetryKind::Never,
                });
            }
            const QString targetDir = QDir(rec.project.rootPath).filePath(chat.dirName);
            if (!domain::isPathWithinRoot(rec.project.rootPath, targetDir)
                || domain::containsSymlinkEscape(rec.project.rootPath, targetDir)) {
                return domain::Status::failure(domain::Error{
                    domain::ErrorCode::PermissionDenied,
                    std::nullopt,
                    QStringLiteral("Chat directory escapes project root via traversal or symlink"),
                    domain::RetryKind::Never,
                });
            }
            if (isChatActive(targetDir)) {
                return domain::Status::failure(domain::Error{
                    domain::ErrorCode::Conflict,
                    std::nullopt,
                    QStringLiteral("Cannot remove chat with active generation jobs"),
                    domain::RetryKind::Never,
                });
            }
            if (!unknownFilesInChatDir(targetDir).isEmpty()) {
                return domain::Status::failure(domain::Error{
                    domain::ErrorCode::Conflict,
                    std::nullopt,
                    QStringLiteral("Cannot remove chat containing unknown files"),
                    domain::RetryKind::UserDecision,
                });
            }

            const auto trashStatus = trashBackend_->moveToTrash(targetDir);
            if (!trashStatus.ok())
                return trashStatus;

            rec.chats.removeAt(cIdx);
            return saveProjectManifest(rec);
        }
    }

    return domain::Status::failure(domain::Error{
        domain::ErrorCode::MissingAsset,
        QStringLiteral("id"),
        QStringLiteral("Project or chat not found"),
        domain::RetryKind::Never,
    });
}

QList<domain::Project> WorkspaceStore::listProjects() const
{
    QList<domain::Project> result;
    result.reserve(projects_.size());
    for (const auto &r : projects_)
        result.append(r.project);

    const auto normalized = domain::normalizeOrder(projectsToOrder(result));
    QHash<QString, domain::Project> byId;
    for (const auto &p : result)
        byId.insert(p.id, p);

    QList<domain::Project> ordered;
    for (const auto &item : normalized) {
        auto p = byId.value(item.id);
        p.pinned = item.pinned;
        p.rank = item.rank;
        ordered.append(p);
    }
    return ordered;
}

QList<domain::Chat> WorkspaceStore::listChats(const domain::ProjectId &projectId) const
{
    for (const auto &r : projects_) {
        if (r.project.id != projectId)
            continue;
        const auto normalized = domain::normalizeOrder(chatsToOrder(r.chats));
        QHash<QString, domain::Chat> byId;
        for (const auto &c : r.chats)
            byId.insert(c.id, c);
        QList<domain::Chat> ordered;
        for (const auto &item : normalized) {
            auto c = byId.value(item.id);
            c.pinned = item.pinned;
            c.rank = item.rank;
            ordered.append(c);
        }
        return ordered;
    }
    return {};
}

QString WorkspaceStore::projectRoot(const domain::ProjectId &projectId) const
{
    for (const auto &r : projects_) {
        if (r.project.id == projectId)
            return r.project.rootPath;
    }
    return {};
}

QString WorkspaceStore::chatDir(const domain::ChatId &chatId) const
{
    for (const auto &r : projects_) {
        for (const auto &c : r.chats) {
            if (c.id == chatId)
                return QDir(r.project.rootPath).filePath(c.dirName);
        }
    }
    return {};
}

bool WorkspaceStore::isProjectReadOnly(const domain::ProjectId &projectId) const
{
    for (const auto &r : projects_) {
        if (r.project.id == projectId)
            return r.project.readOnly;
    }
    return true;
}

domain::ProjectId WorkspaceStore::projectIdForChat(const domain::ChatId &chatId) const
{
    for (const auto &r : projects_) {
        for (const auto &c : r.chats) {
            if (c.id == chatId)
                return r.project.id;
        }
    }
    return {};
}

QStringList WorkspaceStore::orphanChatDirs(const domain::ProjectId &projectId) const
{
    QStringList orphans;
    for (const auto &r : projects_) {
        if (r.project.id != projectId)
            continue;
        QSet<QString> indexed;
        for (const auto &c : r.chats)
            indexed.insert(c.dirName);

        const QDir root(r.project.rootPath);
        for (const QFileInfo &info : root.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            if (indexed.contains(info.fileName()))
                continue;
            if (!domain::isPathWithinRoot(r.project.rootPath, info.filePath()))
                continue;
            const QString chatManifest = QDir(info.filePath()).filePath(QString::fromLatin1(kChatManifestName));
            if (QFileInfo::exists(chatManifest))
                orphans.append(info.fileName());
        }
    }
    return orphans;
}

domain::Result<domain::Chat> WorkspaceStore::recoverChat(
    const domain::ProjectId &projectId,
    const QString &dirName)
{
    if (!domain::isSafePathSegment(dirName)) {
        return domain::Result<domain::Chat>::failure(domain::Error{
            domain::ErrorCode::PermissionDenied,
            QStringLiteral("dirName"),
            QStringLiteral("Unsafe chat directory name"),
            domain::RetryKind::Never,
        });
    }

    for (auto &rec : projects_) {
        if (rec.project.id != projectId)
            continue;
        if (rec.project.readOnly) {
            return domain::Result<domain::Chat>::failure(domain::Error{
                domain::ErrorCode::Conflict,
                std::nullopt,
                QStringLiteral("Project is opened read-only"),
                domain::RetryKind::Never,
            });
        }

        const QString fullPath = QDir(rec.project.rootPath).filePath(dirName);
        if (!domain::isPathWithinRoot(rec.project.rootPath, fullPath)) {
            return domain::Result<domain::Chat>::failure(domain::Error{
                domain::ErrorCode::PermissionDenied,
                std::nullopt,
                QStringLiteral("Chat directory escapes project root"),
                domain::RetryKind::Never,
            });
        }

        const QString chatManifest = QDir(fullPath).filePath(QString::fromLatin1(kChatManifestName));
        const auto migRes = loadAndMigrateJson(chatManifest, DocumentKind::Chat, false, writePolicy_);
        if (!migRes.ok())
            return domain::Result<domain::Chat>::failure(migRes.error());

        const QJsonObject obj = migRes.value().object;
        const QString chatId = obj.value(QStringLiteral("id")).toString();
        const QString title = obj.value(QStringLiteral("title")).toString(dirName);
        if (chatId.isEmpty()) {
            return domain::Result<domain::Chat>::failure(domain::Error{
                domain::ErrorCode::InvalidProfile,
                QStringLiteral("id"),
                QStringLiteral("chat.json is missing id"),
                domain::RetryKind::Never,
            });
        }

        for (const auto &existing : rec.chats) {
            if (existing.id == chatId)
                return domain::Result<domain::Chat>::success(existing);
        }

        domain::Chat chat;
        chat.id = chatId;
        chat.projectId = projectId;
        chat.title = title;
        chat.dirName = dirName;
        chat.pinned = false;
        int maxRank = -1;
        for (const auto &existing : rec.chats) {
            if (!existing.pinned && existing.rank > maxRank)
                maxRank = existing.rank;
        }
        chat.rank = maxRank + 1;

        rec.chats.append(chat);
        const auto saveStatus = saveProjectManifest(rec);
        if (!saveStatus.ok()) {
            rec.chats.removeLast();
            return domain::Result<domain::Chat>::failure(saveStatus.error());
        }
        return domain::Result<domain::Chat>::success(chat);
    }

    return domain::Result<domain::Chat>::failure(domain::Error{
        domain::ErrorCode::MissingAsset,
        QStringLiteral("projectId"),
        QStringLiteral("Project not found"),
        domain::RetryKind::Never,
    });
}

}  // namespace gladmediagen::storage
