#include "media_archive.h"
#include "network/background_job.h"
#include "../platform/app_settings.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QPointer>

namespace Zalos::Core::Offline {

namespace {

constexpr int kSlimGapMs = 250;
constexpr int kSlimBusyMs = 5 * 1000;
constexpr int kSlimRetryMs = 10 * 60 * 1000;

}

void MediaArchive::setSlimVideos(bool enabled) {
    if (m_slimVideos == enabled) return;
    m_slimVideos = enabled;
    Platform::AppSettings::writeBool(QStringLiteral("mediaArchive/slimVideos"), enabled);
    emit settingsChanged();
    if (enabled) scheduleSlim(kSlimGapMs);
    else m_slimCancelled->store(true);
}

void MediaArchive::findVideoTools() {
    if (m_findingVideoTools) return;
    m_findingVideoTools = true;
    Network::runInBackground<Slim::VideoTools>(this, &Slim::findVideoTools, [this](const Slim::VideoTools& tools) {
        m_findingVideoTools = false;
        m_videoTools = tools;
        emit videoToolsChanged();
        scheduleSlim(kSlimGapMs);
    });
}

bool MediaArchive::isReencoded(const QString& url) const {
    if (!m_db.isOpen()) return false;
    Db::Query q(m_db);
    q.prepare(QStringLiteral("SELECT slim FROM media_items WHERE url_hash = :h;"));
    q.bindValue(QStringLiteral(":h"), urlHashOf(url));
    return q.exec() && q.next() && q.int64At(0) == Slim::Reencoded;
}

QString MediaArchive::slimDirectory() const {
    return QDir(m_accountDir).filePath(QStringLiteral("slim"));
}

void MediaArchive::scheduleSlim(int delayMs) {
    if (!isBound()) return;
    if (!m_slimTimer->isActive() || m_slimTimer->remainingTime() > delayMs) m_slimTimer->start(delayMs);
}

void MediaArchive::slimNext() {
    if (!isBound() || m_slimming) return;
    if (!m_inFlight.isEmpty() || !m_rescuing.isEmpty()) {
        scheduleSlim(kSlimBusyMs);
        return;
    }
    Slim::Job job;
    if (pickSlimJob(QStringLiteral("slim = 0 AND kind IN ('photos', 'videos', 'voice')"), &job)) {
        startSlim(job);
        return;
    }
    if (m_slimVideos && !m_videoTools) {
        findVideoTools();
        return;
    }
    bool waiting = !m_slimPostponed.isEmpty();
    if (m_slimVideos && m_videoTools->plays && !m_videoTools->encoder.isEmpty()) {
        if (Slim::runningOnBattery()) {
            waiting = true;
        } else if (pickSlimJob(QStringLiteral("slim = 1 AND kind = 'videos'"), &job)) {
            job.encoder = m_videoTools->encoder;
            job.nvenc = m_videoTools->nvenc;
            startSlim(job);
            return;
        }
    }
    m_slimPostponed.clear();
    if (waiting) scheduleSlim(kSlimRetryMs);
}

bool MediaArchive::pickSlimJob(const QString& where, Slim::Job* job) {
    Db::Query q(m_db);
    if (!q.exec(QStringLiteral("SELECT url_hash, kind, local_path, slim FROM media_items WHERE %1;").arg(where))) return false;
    while (q.next()) {
        const QString urlHash = q.textAt(0);
        const QString path = containedPath(q.textAt(2));
        if (m_slimPostponed.contains(urlHash)) continue;
        const bool reencodes = q.int64At(3) == Slim::Checked;
        if (path.isEmpty() || !QFileInfo::exists(path) || (reencodes && m_storedElsewhere && !m_storedElsewhere(urlHash))) {
            m_slimPostponed.insert(urlHash);
            continue;
        }
        job->urlHash = urlHash;
        job->kind = q.textAt(1);
        job->accountDir = m_accountDir;
        job->path = path;
        job->tempPath = QDir(slimDirectory()).filePath(urlHash);
        return true;
    }
    return false;
}

void MediaArchive::startSlim(const Slim::Job& job) {
    m_slimming = true;
    m_slimCancelled = std::make_shared<std::atomic_bool>(false);
    m_slimPool.start([self = QPointer<MediaArchive>(this), job, cancelled = m_slimCancelled]() {
        const Slim::Result result = Slim::shrink(job, cancelled);
        QCoreApplication* app = QCoreApplication::instance();
        if (!app) return;
        QMetaObject::invokeMethod(app, [self, job, result, cancelled]() {
            if (!self) return;
            self->m_slimming = false;
            if (!cancelled->load() && self->isBound() && self->m_accountDir == job.accountDir) self->finishSlim(job, result);
            QFile::remove(job.tempPath);
            self->scheduleSlim(kSlimGapMs);
        }, Qt::QueuedConnection);
    });
}

void MediaArchive::finishSlim(const Slim::Job& job, const Slim::Result& result) {
    Db::Query row(m_db);
    row.prepare(QStringLiteral("SELECT local_path, content_hash FROM media_items WHERE url_hash = :h;"));
    row.bindValue(QStringLiteral(":h"), job.urlHash);
    if (!row.exec() || !row.next() || containedPath(row.textAt(0)) != job.path) return;
    const QString contentHash = row.textAt(1);
    row.finish();

    const bool reencodes = !job.encoder.isEmpty();
    if (result.originalSize <= 0 || (!reencodes && shareWithTwin(job, result))) {
        if (result.originalSize <= 0) m_slimPostponed.insert(job.urlHash);
        return;
    }
    if (result.slimSize > 0 && !Slim::moveOver(job.tempPath, job.path)) {
        m_slimPostponed.insert(job.urlHash);
        return;
    }
    const qint64 size = result.slimSize > 0 ? result.slimSize : result.originalSize;
    if (reencodes) {
        updateSlim(job.urlHash, QStringLiteral("size_bytes = ?, slim = ?"),
                   {size, int(result.slimSize > 0 ? Slim::Reencoded : Slim::Kept)});
        if (result.slimSize > 0) {
            passToTwins(job, contentHash, size);
        } else if (!contentHash.isEmpty()) {
            Db::Query twins(m_db);
            twins.prepare(QStringLiteral("UPDATE media_items SET slim = :s WHERE content_hash = :c AND linked = 1 AND kind = :k;"));
            twins.bindValue(QStringLiteral(":s"), int(Slim::Kept));
            twins.bindValue(QStringLiteral(":c"), contentHash);
            twins.bindValue(QStringLiteral(":k"), job.kind);
            twins.exec();
        }
    } else {
        updateSlim(job.urlHash, QStringLiteral("size_bytes = ?, slim = ?, original_bytes = ?, content_hash = ?, linked = 0"),
                   {size, int(Slim::Checked), result.originalSize, result.contentHash});
    }
    if (result.slimSize > 0) scheduleStatsRefresh();
}

bool MediaArchive::shareWithTwin(const Slim::Job& job, const Slim::Result& result) {
    Db::Query twins(m_db);
    twins.prepare(QStringLiteral("SELECT url_hash, local_path, size_bytes, slim FROM media_items "
                                 "WHERE content_hash = :c AND content_hash <> '' AND kind = :k AND url_hash <> :h;"));
    twins.bindValue(QStringLiteral(":c"), result.contentHash);
    twins.bindValue(QStringLiteral(":k"), job.kind);
    twins.bindValue(QStringLiteral(":h"), job.urlHash);
    if (!twins.exec()) return false;
    while (twins.next()) {
        const QString twinHash = twins.textAt(0);
        const QString twinPath = containedPath(twins.textAt(1));
        const qint64 size = twins.int64At(2);
        const int state = static_cast<int>(twins.int64At(3));
        if (twinPath.isEmpty() || QFileInfo(twinPath).size() != size) continue;
        const QString link = job.tempPath + QStringLiteral(".link");
        QFile::remove(link);
        if (state == Slim::Reencoded && m_storedElsewhere && !m_storedElsewhere(job.urlHash)) {
            m_slimPostponed.insert(job.urlHash);
            return true;
        }
        if (!Slim::linkFile(twinPath, link)) return false;
        const bool moved = Slim::moveOver(link, job.path);
        QFile::remove(link);
        if (!moved) {
            m_slimPostponed.insert(job.urlHash);
            return true;
        }
        twins.finish();
        updateSlim(twinHash, QStringLiteral("linked = ?"), {1});
        updateSlim(job.urlHash, QStringLiteral("size_bytes = ?, slim = ?, original_bytes = ?, content_hash = ?, linked = 1"),
                   {size, state, result.originalSize, result.contentHash});
        scheduleStatsRefresh();
        return true;
    }
    return false;
}

void MediaArchive::passToTwins(const Slim::Job& job, const QString& contentHash, qint64 slimSize) {
    QList<std::pair<QString, QString>> twins;
    Db::Query q(m_db);
    q.prepare(QStringLiteral("SELECT url_hash, local_path FROM media_items "
                             "WHERE content_hash = :c AND linked = 1 AND kind = :k AND url_hash <> :h;"));
    q.bindValue(QStringLiteral(":c"), contentHash);
    q.bindValue(QStringLiteral(":k"), job.kind);
    q.bindValue(QStringLiteral(":h"), job.urlHash);
    if (!q.exec()) return;
    while (q.next()) twins.append({q.textAt(0), containedPath(q.textAt(1))});
    q.finish();
    const QString link = job.tempPath + QStringLiteral(".link");
    for (const auto& [twinHash, twinPath] : std::as_const(twins)) {
        QFile::remove(link);
        const bool passed = !twinPath.isEmpty() && (!m_storedElsewhere || m_storedElsewhere(twinHash))
            && Slim::linkFile(job.path, link) && Slim::moveOver(link, twinPath);
        if (passed) updateSlim(twinHash, QStringLiteral("size_bytes = ?, slim = ?"), {slimSize, int(Slim::Reencoded)});
        else updateSlim(twinHash, QStringLiteral("slim = ?, linked = 0"), {int(Slim::Untouched)});
    }
    QFile::remove(link);
}

void MediaArchive::updateSlim(const QString& urlHash, const QString& assignments, const QVariantList& binds) {
    Db::Query q(m_db);
    q.prepare(QStringLiteral("UPDATE media_items SET %1 WHERE url_hash = ?;").arg(assignments));
    for (const QVariant& bind : binds) q.addBindValue(bind);
    q.addBindValue(urlHash);
    q.exec();
}

}
