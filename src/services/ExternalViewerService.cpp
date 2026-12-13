#include "ExternalViewerService.h"
#include "../core/AppPaths.h"
#include "../core/SettingsManager.h"
#include "../network/EHClient.h"
#include "../network/NetworkClient.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <memory>

namespace acervo {

ExternalViewerService::ExternalViewerService(SettingsManager* settings, NetworkClient* net, EHClient* eh, QObject* parent)
    : QObject(parent), m_settings(settings), m_net(net), m_eh(eh) {
    m_orphanTimer.setInterval(10 * 60 * 1000);
    connect(&m_orphanTimer, &QTimer::timeout, this, &ExternalViewerService::cleanupOrphanTempDirs);
    m_orphanTimer.start();
    cleanupOrphanTempDirs();
}

QVariantList ExternalViewerService::scanInstalledViewers() const {
    static const QList<QPair<QString, QString>> kCandidates = {
        {QStringLiteral("nomacs"), QStringLiteral("nomacs")},
        {QStringLiteral("imv"), QStringLiteral("imv")},
        {QStringLiteral("qview"), QStringLiteral("qView")},
        {QStringLiteral("gwenview"), QStringLiteral("Gwenview")},
        {QStringLiteral("loupe"), QStringLiteral("Loupe")},
        {QStringLiteral("nsxiv"), QStringLiteral("nsxiv")},
        {QStringLiteral("sxiv"), QStringLiteral("sxiv")},
        {QStringLiteral("feh"), QStringLiteral("feh")},
        {QStringLiteral("viewnior"), QStringLiteral("Viewnior")},
        {QStringLiteral("ristretto"), QStringLiteral("Ristretto")},
        {QStringLiteral("eog"), QStringLiteral("Eye of GNOME")},
    };
    QVariantList out;
    for (const auto& c : kCandidates) {
        const QString found = QStandardPaths::findExecutable(c.first);
        if (!found.isEmpty()) {
            out.append(QVariantMap{{QStringLiteral("name"), c.second}, {QStringLiteral("path"), found}});
        }
    }
    return out;
}

QStringList ExternalViewerService::buildArgs(const QString& viewerPath, const QString& targetPath) const {
    const QString custom = m_settings ? m_settings->externalViewerArgs().trimmed() : QString();
    if (!custom.isEmpty()) {
        QStringList args = QProcess::splitCommand(custom);
        bool replaced = false;
        for (QString& a : args) {
            if (a.contains(QStringLiteral("{path}"))) {
                a.replace(QStringLiteral("{path}"), targetPath);
                replaced = true;
            }
        }
        if (!replaced) args.append(targetPath);
        return args;
    }
    const QString base = QFileInfo(viewerPath).fileName().toLower();
    if (base == QLatin1String("nomacs")) {
        return {QStringLiteral("--private"), targetPath};
    }
    return {targetPath};
}

bool ExternalViewerService::openLocalFile(const QString& filePath) {
    const QString viewer = m_settings ? m_settings->externalViewerPath().trimmed() : QString();
    if (viewer.isEmpty()) {
        emit toastMessage(QStringLiteral("Configure um visualizador externo em Configurações → Leitor"));
        return false;
    }
    return launchProcess(viewer, filePath, QString());
}

bool ExternalViewerService::launchProcess(const QString& viewerPath, const QString& targetPath, const QString& cleanupDir) {
    auto* proc = new QProcess(this);
    const QStringList args = buildArgs(viewerPath, targetPath);
    const qint64 startMs = QDateTime::currentMSecsSinceEpoch();
    const QString procName = QFileInfo(viewerPath).fileName().left(15); // Linux /proc/pid/comm max 15 chars

    connect(proc, &QProcess::errorOccurred, this, [this, proc, viewerPath, cleanupDir](QProcess::ProcessError err) {
        if (err == QProcess::FailedToStart) {
            emit toastMessage(QStringLiteral("Falha ao abrir visualizador externo: %1").arg(viewerPath));
            if (!cleanupDir.isEmpty()) QDir(cleanupDir).removeRecursively();
            proc->deleteLater();
        }
    });

    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this, proc, cleanupDir, startMs, procName](int, QProcess::ExitStatus) {
                proc->deleteLater();
                if (cleanupDir.isEmpty()) return;
                if (QDateTime::currentMSecsSinceEpoch() - startMs < 2000) {
                    // Single-instance viewer handed off to existing process; poll pgrep asynchronously
                    auto* poll = new QTimer(this);
                    poll->setInterval(3000);
                    auto checks = std::make_shared<int>(0);
                    connect(poll, &QTimer::timeout, this, [this, poll, cleanupDir, procName, checks]() {
                        if (++(*checks) > 1200) { // 1h hard cap
                            poll->stop();
                            poll->deleteLater();
                            return;
                        }
                        auto* pg = new QProcess(this);
                        connect(pg, &QProcess::errorOccurred, pg, [pg, poll](QProcess::ProcessError err) {
                            if (err == QProcess::FailedToStart) {
                                // pgrep unavailable; let orphan timer clean up later instead of leaking timer forever
                                poll->stop();
                                poll->deleteLater();
                                pg->deleteLater();
                            }
                        });
                        connect(pg, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), pg,
                                [pg, poll, cleanupDir](int code, QProcess::ExitStatus) {
                                    pg->deleteLater();
                                    if (code != 0) {
                                        QDir(cleanupDir).removeRecursively();
                                        poll->stop();
                                        poll->deleteLater();
                                    }
                                });
                        pg->start(QStringLiteral("pgrep"), {QStringLiteral("-x"), procName});
                    });
                    poll->start();
                } else {
                    QDir(cleanupDir).removeRecursively();
                }
            });

    proc->start(viewerPath, args);
    return true;
}

void ExternalViewerService::openOnlineGallery(qint64 gid, GallerySource source,
                                              const QList<GalleryThumbnail>& pages, int startIndex) {
    const QString viewer = m_settings ? m_settings->externalViewerPath().trimmed() : QString();
    if (viewer.isEmpty()) {
        emit toastMessage(QStringLiteral("Configure um visualizador externo em Configurações → Leitor"));
        return;
    }
    if (pages.isEmpty()) return;

    cancel();
    ++m_generation;
    m_cancelled = false;
    m_busy = true;
    m_viewerLaunched = false;
    m_firstFilePath.clear();
    m_currentSource = source;
    m_donePages = 0;
    m_totalPages = static_cast<int>(pages.size());
    m_stage = QStringLiteral("Preparando páginas...");
    m_sessionDir = QDir(AppPaths::instance().externalViewerTempDir())
                       .filePath(QStringLiteral("%1_%2").arg(gid).arg(QDateTime::currentMSecsSinceEpoch()));
    QDir().mkpath(m_sessionDir);

    const QString mode = m_settings ? m_settings->externalViewerStreamMode() : QStringLiteral("auto");
    const QString base = QFileInfo(viewer).fileName().toLower();
    m_streamMode = (mode == QLatin1String("stream")) || (mode == QLatin1String("auto") && base == QLatin1String("nomacs"));

    // Order: startIndex, then forward, then backward
    m_pendingOrder.clear();
    const int s = qBound(0, startIndex, m_totalPages - 1);
    for (int i = s; i < m_totalPages; ++i) m_pendingOrder.append({i, pages.at(i)});
    for (int i = s - 1; i >= 0; --i) m_pendingOrder.append({i, pages.at(i)});

    emit progressChanged();
    downloadNextOnlinePage();
}

void ExternalViewerService::downloadNextOnlinePage() {
    if (m_cancelled) {
        m_busy = false;
        emit progressChanged();
        return;
    }
    if (m_pendingOrder.isEmpty()) {
        m_busy = false;
        m_stage = QStringLiteral("Pronto");
        emit progressChanged();
        if (!m_viewerLaunched && !m_firstFilePath.isEmpty()) {
            m_viewerLaunched = true;
            launchProcess(m_settings->externalViewerPath(), m_firstFilePath, m_sessionDir);
        }
        return;
    }

    const quint64 gen = m_generation;
    const auto pair = m_pendingOrder.takeFirst();
    const int idx = pair.first;
    const auto th = pair.second;
    m_stage = QStringLiteral("Baixando página %1/%2...").arg(m_donePages + 1).arg(m_totalPages);
    emit progressChanged();

    QPointer<ExternalViewerService> self(this);
    auto doFetch = [self, gen, idx](const QString& url) {
        if (!self || self->m_generation != gen || self->m_cancelled) return;
        if (url.isEmpty()) {
            self->cancel();
            return;
        }
        const QString dest = QDir(self->m_sessionDir).filePath(QStringLiteral("%1.jpg").arg(idx + 1, 5, 10, QLatin1Char('0')));
        RequestOptions opts;
        opts.timeoutMs = 60000;
        if (self->m_currentSource == GallerySource::EH) { opts.useEhCookies = true; opts.allowDomainFronting = true; }
        else if (self->m_currentSource == GallerySource::Xlecx) { opts.useXlecxCookies = true; opts.headers.insert(QStringLiteral("Referer"), QStringLiteral("https://xlecx.one/")); }
        else if (self->m_currentSource == GallerySource::NHentai) { opts.headers.insert(QStringLiteral("Referer"), QStringLiteral("https://nhentai.net/")); }

        self->m_activeReply = self->m_net->downloadToFile(QUrl(url), dest, opts, nullptr, [self, gen, dest](bool ok, int, const QString&) {
            if (!self || self->m_generation != gen) return;
            self->m_activeReply.clear();
            if (!ok || self->m_cancelled) {
                self->cancel();
                return;
            }
            ++self->m_donePages;
            if (self->m_firstFilePath.isEmpty()) self->m_firstFilePath = dest;
            if (self->m_streamMode && !self->m_viewerLaunched) {
                self->m_viewerLaunched = true;
                self->launchProcess(self->m_settings->externalViewerPath(), self->m_firstFilePath, self->m_sessionDir);
            }
            emit self->progressChanged();
            self->downloadNextOnlinePage();
        });
    };

    if (!th.fullUrl.isEmpty() || m_currentSource != GallerySource::EH) {
        doFetch(!th.fullUrl.isEmpty() ? th.fullUrl : th.href);
    } else if (m_eh) {
        m_eh->fetchImagePage(th.href, QString(), false, [doFetch](EHImagePageInfo info, QString) {
            doFetch(info.imageUrl);
        });
    }
}

void ExternalViewerService::cancel() {
    ++m_generation;
    m_cancelled = true;
    if (m_activeReply) {
        m_activeReply->abort();
        m_activeReply.clear();
    }
    m_pendingOrder.clear();
    m_firstFilePath.clear();
    m_busy = false;
    emit progressChanged();
}

void ExternalViewerService::cleanupOrphanTempDirs() {
    QDir root(AppPaths::instance().externalViewerTempDir());
    if (!root.exists()) return;
    const qint64 cutoff = QDateTime::currentMSecsSinceEpoch() - 24LL * 3600 * 1000;
    for (const QFileInfo& fi : root.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (fi.lastModified().toMSecsSinceEpoch() < cutoff) {
            QDir(fi.absoluteFilePath()).removeRecursively();
        }
    }
}

} // namespace acervo
