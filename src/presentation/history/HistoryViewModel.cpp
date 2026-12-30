#include "presentation/history/HistoryViewModel.h"

#include <QClipboard>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QMimeData>
#include <QSet>
#include <QUrl>
#include <QVariantMap>

#include "domain/DomainRules.h"
#include "domain/workspace/PathSafety.h"
#include "media/MediaStore.h"
#include "storage/ChatStore.h"
#include "storage/WorkspaceStore.h"

namespace gladmediagen::presentation {

namespace {

bool isActiveState(domain::JobState state)
{
    return state == domain::JobState::Queued
           || state == domain::JobState::Submitting
           || state == domain::JobState::Polling
           || state == domain::JobState::Downloading
           || state == domain::JobState::Saving;
}

QString assetKindToString(domain::AssetKind kind)
{
    switch (kind) {
    case domain::AssetKind::Video:
        return QStringLiteral("video");
    case domain::AssetKind::Audio:
        return QStringLiteral("audio");
    case domain::AssetKind::Image:
        return QStringLiteral("image");
    }
    return QStringLiteral("image");
}

qint64 directoryByteSize(const QString &rootPath)
{
    qint64 total = 0;
    QDirIterator it(rootPath, QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        total += it.fileInfo().size();
    }
    return total;
}

}  // namespace

HistoryViewModel::HistoryViewModel(
    storage::WorkspaceStore &workspace,
    storage::ChatStore &chatStore,
    media::MediaStore &mediaStore,
    QObject *parent)
    : QObject(parent)
    , workspace_(workspace)
    , chatStore_(chatStore)
    , mediaStore_(mediaStore)
{
}

void HistoryViewModel::setPageSize(int pageSize)
{
    pageSize_ = qMax(1, pageSize);
}

void HistoryViewModel::setError(const QString &msg)
{
    lastError_ = msg;
    if (!msg.isEmpty())
        lastNotice_.clear();
    emit messageChanged();
}

void HistoryViewModel::setNotice(const QString &msg)
{
    lastNotice_ = msg;
    if (!msg.isEmpty())
        lastError_.clear();
    emit messageChanged();
}

void HistoryViewModel::clearMessages()
{
    lastError_.clear();
    lastNotice_.clear();
    emit messageChanged();
}

QString HistoryViewModel::normalizeLocalPath(const QString &pathOrUrl)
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

QString HistoryViewModel::formatByteSize(qint64 bytes)
{
    if (bytes < 0)
        bytes = 0;
    if (bytes < 1024)
        return tr("%1 Б").arg(bytes);
    const double kb = static_cast<double>(bytes) / 1024.0;
    if (kb < 1024.0)
        return tr("%1 КБ").arg(QString::number(kb, 'f', 1));
    const double mb = kb / 1024.0;
    return tr("%1 МБ").arg(QString::number(mb, 'f', 1));
}

QString HistoryViewModel::formatParamsSummary(const QVariantMap &values)
{
    QStringList parts;
    for (auto it = values.constBegin(); it != values.constEnd(); ++it) {
        if (!it.value().isValid() || it.value().isNull())
            continue;
        if (it.value().typeId() == QMetaType::Bool) {
            parts.append(QStringLiteral("%1=%2").arg(it.key(), it.value().toBool() ? tr("да") : tr("нет")));
        } else {
            parts.append(QStringLiteral("%1=%2").arg(it.key(), it.value().toString()));
        }
    }
    return parts.join(QStringLiteral(" · "));
}

QString HistoryViewModel::stateLabelFor(domain::JobState state)
{
    switch (state) {
    case domain::JobState::Queued:
        return tr("В очереди");
    case domain::JobState::Submitting:
        return tr("Отправка");
    case domain::JobState::Unknown:
        return tr("Исход неизвестен");
    case domain::JobState::Polling:
        return tr("Ожидание облака");
    case domain::JobState::Downloading:
        return tr("Скачивание");
    case domain::JobState::Saving:
        return tr("Сохранение");
    case domain::JobState::Paused:
        return tr("Пауза");
    case domain::JobState::Partial:
        return tr("Частично готово");
    case domain::JobState::Succeeded:
        return tr("Готово");
    case domain::JobState::Failed:
        return tr("Ошибка");
    }
    return tr("Неизвестно");
}

QString HistoryViewModel::outputKindFromMime(const QString &mime, const QString &relPath)
{
    if (mime.startsWith(QLatin1String("video/"), Qt::CaseInsensitive))
        return QStringLiteral("video");
    if (mime.startsWith(QLatin1String("audio/"), Qt::CaseInsensitive))
        return QStringLiteral("audio");
    if (mime.startsWith(QLatin1String("image/"), Qt::CaseInsensitive))
        return QStringLiteral("image");
    const QString lower = relPath.toLower();
    if (lower.endsWith(QLatin1String(".mp4")) || lower.endsWith(QLatin1String(".webm"))
        || lower.endsWith(QLatin1String(".mov"))) {
        return QStringLiteral("video");
    }
    if (lower.endsWith(QLatin1String(".wav")) || lower.endsWith(QLatin1String(".mp3"))
        || lower.endsWith(QLatin1String(".ogg")) || lower.endsWith(QLatin1String(".m4a"))) {
        return QStringLiteral("audio");
    }
    return QStringLiteral("image");
}

HistoryListModel::EntryItem HistoryViewModel::buildEntryItem(const domain::HistoryEntry &entry)
{
    HistoryListModel::EntryItem item;
    item.requestId = entry.request.requestId;
    item.chatId = entry.request.chatId;
    item.createdLocalText = entry.request.createdUtc.toLocalTime().toString(QStringLiteral("dd.MM.yyyy HH:mm"));
    item.prompt = entry.request.prompt;
    item.providerId = entry.request.providerId;
    item.modelId = entry.request.modelId;
    const int slashPos = entry.request.modelId.lastIndexOf(QLatin1Char('/'));
    item.modelShortName = slashPos >= 0 ? entry.request.modelId.mid(slashPos + 1) : entry.request.modelId;
    item.mode = entry.request.mode;
    item.paramsSummary = formatParamsSummary(entry.request.values);
    item.aspectRatio = entry.request.values.value(QStringLiteral("aspect_ratio")).toString();
    if (item.aspectRatio.isEmpty())
        item.aspectRatio = entry.request.values.value(QStringLiteral("ratio")).toString();
    item.resolution = entry.request.values.value(QStringLiteral("resolution")).toString();
    if (item.resolution.isEmpty())
        item.resolution = entry.request.values.value(QStringLiteral("size")).toString();
    const QVariant durVar = entry.request.values.contains(QStringLiteral("duration"))
                                ? entry.request.values.value(QStringLiteral("duration"))
                                : entry.request.values.value(QStringLiteral("seconds"));
    if (durVar.isValid() && !durVar.isNull() && !durVar.toString().isEmpty())
        item.durationText = tr("%1с").arg(durVar.toString());

    const QString chatPath = workspace_.chatDir(entry.request.chatId);
    QHash<QString, domain::Asset> assetsById;
    for (const auto &a : entry.request.assets)
        assetsById.insert(a.id, a);

    for (const auto &b : entry.request.bindings) {
        const domain::Asset a = assetsById.value(b.assetId);
        const QString absAsset = (!chatPath.isEmpty() && !a.relPath.isEmpty())
                                     ? QDir(chatPath).filePath(a.relPath)
                                     : QString();
        const bool missing = absAsset.isEmpty() || !QFileInfo::exists(absAsset);
        item.attachments.append(QVariantMap{
            {QStringLiteral("tag"), b.tag},
            {QStringLiteral("originalName"), a.originalName.isEmpty() ? b.assetId : a.originalName},
            {QStringLiteral("kind"), assetKindToString(a.kind)},
            {QStringLiteral("missing"), missing},
        });
    }

    item.state = domain::jobStateToString(entry.job.state);
    item.stateLabel = stateLabelFor(entry.job.state);
    item.safeError = entry.job.safeError.has_value() ? entry.job.safeError->safeMessage : QString();
    item.isActive = isActiveState(entry.job.state);
    item.isUnknown = (entry.job.state == domain::JobState::Unknown);
    item.isPartial = (entry.job.state == domain::JobState::Partial);
    item.isPaused = (entry.job.state == domain::JobState::Paused);

    const QString entryDir = chatPath.isEmpty()
                                 ? QString()
                                 : QDir(chatPath).filePath(QStringLiteral("entries/%1").arg(entry.request.requestId));

    for (const auto &o : entry.job.outputs) {
        mediaStore_.registerOutput(entry.request.chatId, entry.request.requestId, o);
        const QString absPath = entryDir.isEmpty() ? QString() : QDir(entryDir).filePath(o.relPath);
        const bool safe = !entryDir.isEmpty() && domain::isPathWithinRoot(entryDir, absPath);
        const bool missing = !safe || !QFileInfo::exists(absPath);
        const QString kind = outputKindFromMime(o.mime, o.relPath);

        QString thumbUrlStr;
        if (!missing && kind == QLatin1String("video")) {
            const QUrl cached = mediaStore_.cachedVideoThumbnail(o.sha256, 480);
            if (!cached.isEmpty()) {
                thumbUrlStr = cached.toString();
            } else {
                const quint64 epoch = chatEpoch_;
                const QString reqId = entry.request.requestId;
                const QString outId = o.id;
                mediaStore_.requestVideoThumbnail(
                    absPath,
                    o.sha256,
                    480,
                    [this, epoch, reqId, outId](const QUrl &url) {
                        if (epoch != chatEpoch_ || url.isEmpty())
                            return;
                        model_.updateOutputThumbnail(reqId, outId, url);
                    });
            }
        }

        item.outputs.append(QVariantMap{
            {QStringLiteral("id"), o.id},
            {QStringLiteral("relPath"), o.relPath},
            {QStringLiteral("absPath"), absPath},
            {QStringLiteral("fileUrl"), missing ? QString() : QUrl::fromLocalFile(absPath).toString()},
            {QStringLiteral("thumbnailUrl"), thumbUrlStr},
            {QStringLiteral("mime"), o.mime},
            {QStringLiteral("kind"), kind},
            {QStringLiteral("bytes"), o.bytes},
            {QStringLiteral("formattedSize"), formatByteSize(o.bytes)},
            {QStringLiteral("sha256"), o.sha256},
            {QStringLiteral("missing"), missing},
        });
    }

    return item;
}

void HistoryViewModel::setActiveChat(const QString &chatId)
{
    if (activeChatId_ == chatId)
        return;

    activeChatId_ = chatId;
    ++chatEpoch_;
    hasMoreOlder_ = false;
    oldestLoadedRequestId_.clear();
    clearMessages();

    if (activeChatId_.isEmpty()) {
        model_.resetEntries({});
        emit chatChanged();
        emit historyChanged();
        return;
    }

    const auto pageRes = chatStore_.page(activeChatId_, std::nullopt, pageSize_ + 1);
    if (!pageRes.ok()) {
        model_.resetEntries({});
        setError(pageRes.error().safeMessage);
        emit chatChanged();
        emit historyChanged();
        return;
    }

    QList<domain::HistoryEntry> newestFirst = pageRes.value();
    if (newestFirst.size() > pageSize_) {
        hasMoreOlder_ = true;
        newestFirst.resize(pageSize_);
    }

    QList<HistoryListModel::EntryItem> chronological;
    chronological.reserve(newestFirst.size());
    for (int i = newestFirst.size() - 1; i >= 0; --i)
        chronological.append(buildEntryItem(newestFirst.at(i)));

    if (!chronological.isEmpty())
        oldestLoadedRequestId_ = chronological.first().requestId;

    model_.resetEntries(std::move(chronological));
    emit chatChanged();
    emit historyChanged();
}

bool HistoryViewModel::loadOlder()
{
    if (activeChatId_.isEmpty() || !hasMoreOlder_ || oldestLoadedRequestId_.isEmpty())
        return false;

    const auto pageRes = chatStore_.page(activeChatId_, oldestLoadedRequestId_, pageSize_ + 1);
    if (!pageRes.ok()) {
        setError(pageRes.error().safeMessage);
        return false;
    }

    QList<domain::HistoryEntry> newestFirst = pageRes.value();
    hasMoreOlder_ = (newestFirst.size() > pageSize_);
    if (hasMoreOlder_)
        newestFirst.resize(pageSize_);

    if (newestFirst.isEmpty()) {
        emit historyChanged();
        return false;
    }

    QSet<QString> existing;
    for (const auto &item : model_.items())
        existing.insert(item.requestId);

    QList<HistoryListModel::EntryItem> olderChronological;
    for (int i = newestFirst.size() - 1; i >= 0; --i) {
        if (!existing.contains(newestFirst.at(i).request.requestId))
            olderChronological.append(buildEntryItem(newestFirst.at(i)));
    }

    if (!olderChronological.isEmpty()) {
        oldestLoadedRequestId_ = olderChronological.first().requestId;
        model_.prependOlderEntries(std::move(olderChronological));
    }
    emit historyChanged();
    return true;
}

void HistoryViewModel::refreshLatest()
{
    if (activeChatId_.isEmpty())
        return;

    const auto pageRes = chatStore_.page(activeChatId_, std::nullopt, pageSize_);
    if (!pageRes.ok())
        return;

    const QList<domain::HistoryEntry> newestFirst = pageRes.value();
    bool anyInserted = false;
    for (int i = newestFirst.size() - 1; i >= 0; --i) {
        const HistoryListModel::EntryItem item = buildEntryItem(newestFirst.at(i));
        if (model_.upsertEntry(item)) {
            anyInserted = true;
            emit newEntryArrived(item.requestId);
        }
    }
    if (oldestLoadedRequestId_.isEmpty() && model_.rowCount() > 0)
        oldestLoadedRequestId_ = model_.items().first().requestId;
    if (anyInserted)
        emit historyChanged();
}

void HistoryViewModel::refreshEntry(const QString &requestId)
{
    if (activeChatId_.isEmpty() || requestId.isEmpty())
        return;

    const auto pageRes = chatStore_.page(activeChatId_, std::nullopt, 500);
    if (!pageRes.ok())
        return;

    for (const auto &entry : pageRes.value()) {
        if (entry.request.requestId == requestId) {
            const HistoryListModel::EntryItem item = buildEntryItem(entry);
            const bool inserted = model_.upsertEntry(item);
            if (oldestLoadedRequestId_.isEmpty() && model_.rowCount() > 0)
                oldestLoadedRequestId_ = model_.items().first().requestId;
            if (inserted) {
                emit newEntryArrived(requestId);
                emit historyChanged();
            }
            return;
        }
    }
}

bool HistoryViewModel::exportOutputAs(
    const QString &outputId,
    const QString &targetPathOrUrl,
    bool allowOverwrite)
{
    clearMessages();
    const QString target = normalizeLocalPath(targetPathOrUrl);
    if (target.isEmpty()) {
        setError(tr("Не указан путь для сохранения файла."));
        return false;
    }

    const auto status = mediaStore_.exportCopyWithOptions(outputId, target, allowOverwrite);
    if (!status.ok()) {
        setError(status.error().safeMessage);
        return false;
    }
    return true;
}

bool HistoryViewModel::revealOutputInFolder(const QString &absPath)
{
    clearMessages();
    const auto status = mediaStore_.revealInFolder(absPath);
    if (!status.ok()) {
        setError(status.error().safeMessage);
        return false;
    }
    return true;
}

bool HistoryViewModel::openOutputExternally(const QString &absPath)
{
    clearMessages();
    const auto status = mediaStore_.openExternally(absPath);
    if (!status.ok()) {
        setError(status.error().safeMessage);
        return false;
    }
    return true;
}

bool HistoryViewModel::copyOutputFileToClipboard(const QString &absPath)
{
    clearMessages();
    const QFileInfo fi(absPath);
    if (!fi.exists() || !fi.isFile()) {
        setError(tr("Файл недоступен на диске."));
        return false;
    }
    QClipboard *cb = QGuiApplication::clipboard();
    if (!cb)
        return false;

    auto *mime = new QMimeData();
    mime->setUrls({QUrl::fromLocalFile(fi.absoluteFilePath())});
    const QString lower = fi.suffix().toLower();
    if (lower == QLatin1String("png") || lower == QLatin1String("jpg")
        || lower == QLatin1String("jpeg") || lower == QLatin1String("webp")
        || lower == QLatin1String("bmp") || lower == QLatin1String("gif")) {
        const QImage img(fi.absoluteFilePath());
        if (!img.isNull())
            mime->setImageData(img);
    }
    cb->setMimeData(mime);
    return true;
}

void HistoryViewModel::copyTextToClipboard(const QString &text)
{
    if (QClipboard *cb = QGuiApplication::clipboard())
        cb->setText(text);
}

bool HistoryViewModel::recoverMissingOutput(
    const QString &requestId,
    const QString &outputId,
    const QString &candidatePathOrUrl)
{
    clearMessages();
    const int idx = model_.indexOfRequest(requestId);
    if (idx < 0) {
        setError(tr("Запись истории не найдена."));
        return false;
    }

    const auto &outputs = model_.items().at(idx).outputs;
    QString expectedSha;
    QString destPath;
    for (const auto &v : outputs) {
        const QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() == outputId) {
            expectedSha = m.value(QStringLiteral("sha256")).toString();
            destPath = m.value(QStringLiteral("absPath")).toString();
            break;
        }
    }
    if (expectedSha.isEmpty() || destPath.isEmpty()) {
        setError(tr("Не удалось определить ожидаемый хеш или путь файла."));
        return false;
    }

    const QString candidate = normalizeLocalPath(candidatePathOrUrl);
    const auto status = mediaStore_.recoverMissingFile(expectedSha, candidate, destPath);
    if (!status.ok()) {
        setError(status.error().safeMessage);
        return false;
    }

    refreshEntry(requestId);
    return true;
}

QVariantMap HistoryViewModel::prepareTrashEntry(const QString &requestId) const
{
    const int idx = model_.indexOfRequest(requestId);
    if (idx < 0 || activeChatId_.isEmpty())
        return {{QStringLiteral("ok"), false}};

    const HistoryListModel::EntryItem &item = model_.items().at(idx);
    const QString chatPath = workspace_.chatDir(activeChatId_);
    const QString entryPath = chatPath.isEmpty()
                                  ? QString()
                                  : QDir(chatPath).filePath(QStringLiteral("entries/%1").arg(requestId));
    const domain::ProjectId projectId = workspace_.projectIdForChat(activeChatId_);
    const bool readOnly = !projectId.isEmpty() && workspace_.isProjectReadOnly(projectId);

    QString preview = item.prompt.simplified();
    if (preview.size() > 140)
        preview = preview.left(137) + QStringLiteral("…");

    bool blocked = false;
    QString blockReason;
    if (readOnly) {
        blocked = true;
        blockReason = tr("Проект открыт только для чтения.");
    } else if (item.isActive) {
        blocked = true;
        blockReason = tr("Нельзя удалить активную задачу. Сначала остановите наблюдение.");
    }

    const qint64 bytes = entryPath.isEmpty() ? 0 : directoryByteSize(entryPath);

    return QVariantMap{
        {QStringLiteral("ok"), true},
        {QStringLiteral("requestId"), requestId},
        {QStringLiteral("promptPreview"), preview},
        {QStringLiteral("outputCount"), item.outputs.size()},
        {QStringLiteral("path"), entryPath},
        {QStringLiteral("formattedSize"), formatByteSize(bytes)},
        {QStringLiteral("blocked"), blocked},
        {QStringLiteral("blockReason"), blockReason},
    };
}

bool HistoryViewModel::trashEntry(const QString &requestId)
{
    clearMessages();
    if (activeChatId_.isEmpty() || requestId.isEmpty()) {
        setError(tr("Не выбрана запись истории."));
        return false;
    }

    const auto status = chatStore_.trashEntry(activeChatId_, requestId);
    if (!status.ok()) {
        setError(status.error().safeMessage);
        return false;
    }

    model_.removeEntry(requestId);
    oldestLoadedRequestId_ = model_.items().isEmpty() ? QString() : model_.items().first().requestId;
    emit historyChanged();
    return true;
}

void HistoryViewModel::requestRerun(const QString &requestId)
{
    emit rerunRequested(requestId);
}

void HistoryViewModel::requestStopTracking(const QString &requestId)
{
    emit stopTrackingRequested(requestId);
}

void HistoryViewModel::requestResumeJob(const QString &requestId)
{
    emit resumeJobRequested(requestId);
}

void HistoryViewModel::requestRetryDownload(const QString &requestId, const QString &outputId)
{
    emit retryDownloadRequested(requestId, outputId);
}

}  // namespace gladmediagen::presentation
