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
    const QString procName = QFileInfo(viewerPath).fileName();

    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this, proc, cleanupDir, startMs, procName](int, QProcess::ExitStatus) {
                proc->deleteLater();
                if (cleanupDir.isEmpty()) return;
                if (QDateTime::currentMSecsSinceEpoch() - startMs < 2000) {
                    // Single-instance viewer handed off to existing process; poll pgrep every 3s
                    auto* poll = new QTimer(this);
                    poll->setInterval(3000);
                    connect(poll, &QTimer::timeout, this, [poll, cleanupDir, procName]() {
                        QProcess pg;
                        pg.start(QStringLiteral("pgrep"), {QStringLiteral("-x"), procName});
                        pg.waitForFinished(1000);
                        if (pg.exitCode() != 0) {
                            QDir(cleanupDir).removeRecursively();
                            poll->stop();
                            poll->deleteLater();
                        }
                    });
                    poll->start();
                } else {
                    QDir(cleanupDir).removeRecursively();
                }
            });

    proc->start(viewerPath, args);
    if (!proc->waitForStarted(3000)) {
        proc->deleteLater();
        emit toastMessage(QStringLiteral("Falha ao abrir visualizador externo: %1").arg(viewerPath));
        return false;
    }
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
    m_cancelled = false;
    m_busy = true;
    m_viewerLaunched = false;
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

    const auto pair = m_pendingOrder.takeFirst();
    const int idx = pair.first;
    const auto th = pair.second;
    m_stage = QStringLiteral("Baixando página %1/%2...").arg(m_donePages + 1).arg(m_totalPages);
    emit progressChanged();

    auto doFetch = [this, idx](const QString& url) {
        if (m_cancelled || url.isEmpty()) {
            cancel();
            return;
        }
        const QString dest = QDir(m_sessionDir).filePath(QStringLiteral("%1.jpg").arg(idx + 1, 5, 10, QLatin1Char('0')));
        RequestOptions opts;
        opts.timeoutMs = 60000;
        if (m_currentSource == GallerySource::EH) { opts.useEhCookies = true; opts.allowDomainFronting = true; }
        else if (m_currentSource == GallerySource::Xlecx) { opts.useXlecxCookies = true; opts.headers.insert(QStringLiteral("Referer"), QStringLiteral("https://xlecx.one/")); }
        else if (m_currentSource == GallerySource::NHentai) { opts.headers.insert(QStringLiteral("Referer"), QStringLiteral("https://nhentai.net/")); }

        m_net->downloadToFile(QUrl(url), dest, opts, nullptr, [this, dest](bool ok, int, const QString&) {
            if (!ok || m_cancelled) {
                cancel();
                return;
            }
            ++m_donePages;
            if (m_firstFilePath.isEmpty()) m_firstFilePath = dest;
            if (m_streamMode && !m_viewerLaunched) {
                m_viewerLaunched = true;
                launchProcess(m_settings->externalViewerPath(), m_firstFilePath, m_sessionDir);
            }
            emit progressChanged();
            downloadNextOnlinePage();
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
    m_cancelled = true;
    m_pendingOrder.clear();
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
