#include "DownloadService.h"
#include "../core/AppPaths.h"
#include "../core/Logger.h"
#include "../core/SettingsManager.h"
#include "../network/ArchiveBotClient.h"
#include "../network/EHClient.h"
#include "../network/NHentaiClient.h"
#include "../network/NetworkClient.h"
#include "../network/XlecxClient.h"
#include "ReadProgressService.h"

#include <QCollator>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QXmlStreamWriter>
#include <QtConcurrent>
#include <algorithm>
#include <archive.h>
#include <archive_entry.h>

namespace acervo {

namespace {

bool isImageFileName(const QString& name) {
    const QString low = name.toLower();
    return low.endsWith(QStringLiteral(".jpg")) || low.endsWith(QStringLiteral(".jpeg")) ||
           low.endsWith(QStringLiteral(".png")) || low.endsWith(QStringLiteral(".webp")) ||
           low.endsWith(QStringLiteral(".gif")) || low.endsWith(QStringLiteral(".avif")) ||
           low.endsWith(QStringLiteral(".jxl"));
}

QString extensionFromUrl(const QString& url) {
    if (url.contains(QStringLiteral("fullimg"))) return QStringLiteral("jpg");
    const QString path = QUrl(url).path();
    const int dot = path.lastIndexOf(QLatin1Char('.'));
    if (dot > 0 && path.size() - dot <= 6) {
        const QString ext = path.mid(dot + 1).toLower();
        if (ext == QLatin1String("jpg") || ext == QLatin1String("jpeg") || ext == QLatin1String("png") ||
            ext == QLatin1String("webp") || ext == QLatin1String("gif") || ext == QLatin1String("avif")) {
            return ext;
        }
    }
    return QStringLiteral("jpg");
}

QString archiveStatusLabel(int code) {
    if (code >= 90) return QStringLiteral("Concluído");
    if (code >= 80) return QStringLiteral("Extraindo...");
    if (code >= 60) return QStringLiteral("Baixando...");
    if (code >= 30) return QStringLiteral("Desbloqueando...");
    if (code == 10) return QStringLiteral("Requer desbloqueio");
    return QStringLiteral("Pausado");
}

} // namespace

DownloadService::DownloadService(DatabaseManager* db, SettingsManager* settings, NetworkClient* net,
                                 EHClient* eh, XlecxClient* xlecx, NHentaiClient* nh,
                                 ArchiveBotClient* bot, ReadProgressService* readProgress, QObject* parent)
    : QObject(parent), m_db(db), m_settings(settings), m_net(net),
      m_eh(eh), m_xlecx(xlecx), m_nh(nh), m_bot(bot), m_readProgress(readProgress) {}

bool DownloadService::naturalLess(const QString& a, const QString& b) {
    QCollator coll;
    coll.setNumericMode(true);
    coll.setCaseSensitivity(Qt::CaseInsensitive);
    return coll.compare(a, b) < 0;
}

void DownloadService::load() {
    m_galleries.clear();
    m_galleryDoneCounts.clear();
    m_archives.clear();

    if (m_db) {
        m_galleryGroups = m_db->getGalleryGroups();
        m_archiveGroups = m_db->getArchiveGroups();
        for (auto r : m_db->getAllDownloadedGalleries()) {
            if (r.downloadStatusIndex == 1) {
                r.downloadStatusIndex = 0; // Paused on cold start until user resumes
                m_db->updateDownloadedGalleryStatus(r.gid, 0);
            }
            m_galleries.insert(r.gid, r);
            m_galleryDoneCounts.insert(r.gid, m_db->countDownloadedImages(r.gid));
        }
        for (auto a : m_db->getAllDownloadedArchives()) {
            if (a.archiveStatusIndex > 20 && a.archiveStatusIndex < 90) {
                a.archiveStatusIndex = 20;
                m_db->updateDownloadedArchiveStatus(a.gid, 20);
            }
            m_archives.insert(a.gid, a);
        }
    }

    scanLocalGalleries();
    rebuildModels();
    emit groupsChanged();
}

void DownloadService::setSelectedGroup(const QString& g) {
    if (m_selectedGroup == g) return;
    m_selectedGroup = g;
    rebuildModels();
    emit filterChanged();
}

void DownloadService::setSearchQuery(const QString& q) {
    if (m_searchQuery == q) return;
    m_searchQuery = q;
    rebuildModels();
    emit filterChanged();
}

bool DownloadService::isGalleryDownloaded(qint64 gid) const {
    const auto it = m_galleries.constFind(gid);
    return it != m_galleries.constEnd() && it->downloadStatusIndex == 2;
}

QString DownloadService::galleryFolderPath(const DownloadedGalleryRow& row) const {
    const QString root = m_settings ? m_settings->downloadPath() : AppPaths::instance().defaultDownloadDir();
    const QString safe = row.sanitizedTitle.isEmpty() ? AppPaths::sanitizeFileName(row.title) : row.sanitizedTitle;
    return QDir(root).filePath(QStringLiteral("%1 - %2").arg(row.gid).arg(safe));
}

QStringList DownloadService::downloadedImagePaths(qint64 gid) const {
    QStringList out;
    const auto it = m_galleries.constFind(gid);
    if (it == m_galleries.constEnd()) return out;
    const QString folder = galleryFolderPath(it.value());
    QDir dir(folder);
    if (!dir.exists()) return out;
    QStringList files = dir.entryList(QDir::Files);
    files.erase(std::remove_if(files.begin(), files.end(), [](const QString& f) { return !isImageFileName(f); }), files.end());
    std::sort(files.begin(), files.end(), naturalLess);
    for (const QString& f : files) out.append(dir.filePath(f));
    return out;
}

void DownloadService::rebuildModels() {
    const QString q = m_searchQuery.trimmed().toLower();

    auto matchesFilter = [&](const QString& title, const QString& tags, const QString& group) {
        if (!m_selectedGroup.isEmpty() && m_selectedGroup != QLatin1String("All") && group != m_selectedGroup) {
            return false;
        }
        if (!q.isEmpty() && !title.toLower().contains(q) && !tags.toLower().contains(q)) {
            return false;
        }
        return true;
    };

    QList<DownloadDisplayItem> gItems;
    for (const auto& r : m_galleries) {
        if (!matchesFilter(r.title, r.tags, r.groupName)) continue;
        DownloadDisplayItem it;
        it.gid = r.gid;
        it.kind = QStringLiteral("gallery");
        it.title = r.title;
        it.category = r.category;
        it.groupName = r.groupName;
        it.galleryUrl = r.galleryUrl;
        it.localDir = galleryFolderPath(r);
        it.pageCount = r.pageCount;
        it.downloadedCount = m_galleryDoneCounts.value(r.gid, 0);
        it.statusCode = r.downloadStatusIndex;
        it.statusLabel = (r.downloadStatusIndex == 2) ? QStringLiteral("Concluído")
                                                      : (r.downloadStatusIndex == 1 ? QStringLiteral("Baixando...") : QStringLiteral("Pausado"));
        it.priority = r.priority;
        it.publishTime = r.publishTime;
        it.tags = r.tags;
        if (m_readProgress) it.readProgress = m_readProgress->getProgress(r.gid);
        const auto imgs = downloadedImagePaths(r.gid);
        if (!imgs.isEmpty()) it.coverPath = imgs.first();
        gItems.append(std::move(it));
    }
    std::sort(gItems.begin(), gItems.end(), [](const auto& a, const auto& b) {
        if (a.statusCode != b.statusCode) return a.statusCode == 1;
        return a.gid > b.gid;
    });
    m_galleryModel.setItems(gItems);

    QList<DownloadDisplayItem> aItems;
    for (const auto& a : m_archives) {
        if (!matchesFilter(a.title, a.tags, a.groupName)) continue;
        DownloadDisplayItem it;
        it.gid = a.gid;
        it.kind = QStringLiteral("archive");
        it.title = a.title;
        it.category = a.category;
        it.groupName = a.groupName;
        it.galleryUrl = a.galleryUrl;
        it.localDir = archiveUnpackedDir(a);
        it.pageCount = a.pageCount;
        it.sizeBytes = a.size;
        it.statusCode = a.archiveStatusIndex;
        it.statusLabel = archiveStatusLabel(a.archiveStatusIndex);
        it.publishTime = a.publishTime;
        it.tags = a.tags;
        if (m_readProgress) it.readProgress = m_readProgress->getProgress(a.gid);
        const auto imgs = archiveImagePaths(a.gid);
        it.downloadedCount = static_cast<int>(imgs.size());
        it.coverPath = !imgs.isEmpty() ? imgs.first() : a.coverUrl;
        aItems.append(std::move(it));
    }
    m_archiveModel.setItems(aItems);

    QList<DownloadDisplayItem> lItems;
    for (const auto& loc : m_localGalleries) {
        if (!q.isEmpty() && !loc.title.toLower().contains(q)) continue;
        lItems.append(loc);
    }
    m_localModel.setItems(lItems);
}

void DownloadService::downloadGallery(const QVariantMap& map, const QString& groupName, bool originalImage) {
    Gallery g = Gallery::fromJson(QJsonObject::fromVariantMap(map));
    if (g.gid <= 0) return;
    downloadGallery(g, {}, groupName, originalImage);
}

void DownloadService::downloadGallery(const Gallery& g, const QList<GalleryThumbnail>& knownThumbs,
                                      const QString& groupName, bool originalImage) {
    if (g.gid <= 0 || !m_db) return;
    const QString grp = groupName.isEmpty() ? QStringLiteral("Default") : groupName;
    m_db->ensureGalleryGroup(grp);
    if (!m_galleryGroups.contains(grp)) {
        m_galleryGroups.append(grp);
        emit groupsChanged();
    }

    DownloadedGalleryRow row;
    row.gid = g.gid;
    row.token = g.token;
    row.title = g.title;
    row.category = g.category;
    row.pageCount = g.pageCount;
    row.galleryUrl = g.galleryUrl;
    row.uploader = g.uploader;
    row.publishTime = g.publishTime;
    row.downloadStatusIndex = 1; // downloading
    row.insertTime = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    row.downloadOriginalImage = originalImage;
    row.priority = 4;
    row.groupName = grp;
    QStringList tagStrs;
    for (const auto& t : g.tags) tagStrs.append(t.raw());
    row.tags = tagStrs.join(QStringLiteral(", "));
    row.sanitizedTitle = AppPaths::sanitizeFileName(g.title, 180);

    m_db->upsertDownloadedGallery(row);
    m_galleries.insert(row.gid, row);
    m_pausedGids.remove(row.gid);

    QDir().mkpath(galleryFolderPath(row));
    writeGalleryMetadata(row);

    if (!knownThumbs.isEmpty() && knownThumbs.size() >= g.pageCount && g.pageCount > 0) {
        for (int i = 0; i < knownThumbs.size(); ++i) {
            PendingImageTask task;
            task.gid = g.gid;
            task.serialNo = i;
            task.priority = row.priority;
            task.href = knownThumbs[i].href;
            task.directUrl = knownThumbs[i].fullUrl;
            task.source = g.source;
            task.downloadOriginal = originalImage;
            m_imageQueue.append(std::move(task));
        }
        rebuildModels();
        pumpQueue();
    } else {
        rebuildModels();
        startNextGalleryResolve(row.gid);
    }
    emit toastMessage(QStringLiteral("Download iniciado: %1").arg(g.title.left(48)));
}

void DownloadService::startNextGalleryResolve(qint64 gid) {
    if (m_resolvingGalleries.contains(gid) || !m_galleries.contains(gid)) return;
    m_resolvingGalleries.insert(gid);
    const auto row = m_galleries.value(gid);
    const GallerySource src = sourceFromGid(gid);

    auto enqueueFromDetail = [this, gid, row, src](std::optional<GalleryDetail> det, QString err) {
        m_resolvingGalleries.remove(gid);
        if (!det.has_value() || m_pausedGids.contains(gid)) {
            if (!err.isEmpty()) ACERVO_LOG_WARN("download", QStringLiteral("Resolve failed for %1: %2").arg(gid).arg(err));
            return;
        }
        if (det->gallery.pageCount > 0 && row.pageCount != det->gallery.pageCount) {
            m_galleries[gid].pageCount = det->gallery.pageCount;
            if (m_db) m_db->upsertDownloadedGallery(m_galleries[gid]);
        }

        // Skip already downloaded serials
        QSet<int> doneSerials;
        if (m_db) {
            for (const auto& img : m_db->getGalleryImages(gid)) {
                if (img.downloadStatusIndex == 2) doneSerials.insert(img.serialNo);
            }
        }

        auto enqueueThumbs = [&](const QList<GalleryThumbnail>& thumbs) {
            for (const auto& th : thumbs) {
                if (doneSerials.contains(th.pageIndex)) continue;
                PendingImageTask task;
                task.gid = gid;
                task.serialNo = th.pageIndex;
                task.priority = row.priority;
                task.href = th.href;
                task.directUrl = th.fullUrl;
                task.source = src;
                task.downloadOriginal = row.downloadOriginalImage;
                m_imageQueue.append(std::move(task));
            }
        };

        enqueueThumbs(det->thumbnails);

        // If EH has multiple thumbnail pages, fetch remaining thumbnail pages too
        if (src == GallerySource::EH && det->thumbnailsPageCount > 1 && m_eh) {
            for (int p = 1; p < det->thumbnailsPageCount; ++p) {
                m_eh->fetchDetail(row.galleryUrl, p, false, false,
                                  [this, gid, row, doneSerials](std::optional<GalleryDetail> pageDet, QString) {
                                      if (!pageDet.has_value() || m_pausedGids.contains(gid)) return;
                                      for (const auto& th : pageDet->thumbnails) {
                                          if (doneSerials.contains(th.pageIndex)) continue;
                                          PendingImageTask task;
                                          task.gid = gid;
                                          task.serialNo = th.pageIndex;
                                          task.priority = row.priority;
                                          task.href = th.href;
                                          task.directUrl = th.fullUrl;
                                          task.source = GallerySource::EH;
                                          task.downloadOriginal = row.downloadOriginalImage;
                                          m_imageQueue.append(std::move(task));
                                      }
                                      pumpQueue();
                                  });
            }
        }
        pumpQueue();
    };

    if (src == GallerySource::Xlecx && m_xlecx) {
        m_xlecx->fetchDetail(row.galleryUrl, externalIdFromGid(gid), enqueueFromDetail);
    } else if (src == GallerySource::NHentai && m_nh) {
        m_nh->fetchDetail(externalIdFromGid(gid), enqueueFromDetail);
    } else if (m_eh) {
        m_eh->fetchDetail(row.galleryUrl, 0, false, false, enqueueFromDetail);
    }
}

void DownloadService::pumpQueue() {
    const int maxConc = m_settings ? qBound(1, m_settings->downloadConcurrency(), 16) : 6;
    std::stable_sort(m_imageQueue.begin(), m_imageQueue.end(), [](const PendingImageTask& a, const PendingImageTask& b) {
        if (a.priority != b.priority) return a.priority < b.priority;
        if (a.gid != b.gid) return a.gid < b.gid;
        return a.serialNo < b.serialNo;
    });

    while (m_activeImageDownloads < maxConc && !m_imageQueue.isEmpty()) {
        PendingImageTask task = m_imageQueue.takeFirst();
        if (m_pausedGids.contains(task.gid) || !m_galleries.contains(task.gid)) continue;
        ++m_activeImageDownloads;
        emit statsChanged();
        executeImageTask(task);
    }
}

void DownloadService::executeImageTask(const PendingImageTask& task) {
    auto downloadDirect = [this, task](const QString& finalUrl, const QString& hash) {
        if (finalUrl.isEmpty() || m_pausedGids.contains(task.gid) || !m_galleries.contains(task.gid)) {
            finishImageTask(task.gid, task.serialNo, {}, finalUrl, hash, false);
            return;
        }
        const auto row = m_galleries.value(task.gid);
        const QString folder = galleryFolderPath(row);
        const QString ext = extensionFromUrl(finalUrl);
        const QString fileName = QStringLiteral("%1.%2").arg(task.serialNo + 1, 5, 10, QLatin1Char('0')).arg(ext);
        const QString fullPath = QDir(folder).filePath(fileName);
        const QString relPath = QDir(AppPaths::instance().dataDir()).relativeFilePath(fullPath);

        RequestOptions opts;
        opts.timeoutMs = 120000;
        if (task.source == GallerySource::EH) {
            opts.useEhCookies = true;
            opts.allowDomainFronting = true;
        } else if (task.source == GallerySource::Xlecx) {
            opts.useXlecxCookies = true;
            opts.headers.insert(QStringLiteral("Referer"), QStringLiteral("https://xlecx.one/"));
        } else if (task.source == GallerySource::NHentai) {
            opts.headers.insert(QStringLiteral("Referer"), QStringLiteral("https://nhentai.net/"));
        }

        m_net->downloadToFile(QUrl(finalUrl), fullPath, opts, nullptr,
                              [this, task, relPath, finalUrl, hash](bool ok, int, const QString& err) {
                                  if (!ok) {
                                      ACERVO_LOG_WARN("download", QStringLiteral("Failed page %1 of %2: %3")
                                                                      .arg(task.serialNo).arg(task.gid).arg(err));
                                  }
                                  finishImageTask(task.gid, task.serialNo, relPath, finalUrl, hash, ok);
                              });
    };

    if (!task.directUrl.isEmpty() || task.source != GallerySource::EH) {
        downloadDirect(!task.directUrl.isEmpty() ? task.directUrl : task.href, QString());
        return;
    }

    if (!m_eh) {
        finishImageTask(task.gid, task.serialNo, {}, {}, {}, false);
        return;
    }

    m_eh->fetchImagePage(task.href, QString(), false, [this, task, downloadDirect](EHImagePageInfo info, QString err) {
        if (!err.isEmpty() || info.imageUrl.isEmpty()) {
            if (info.exceedLimit) {
                pauseAllGalleries();
                emit toastMessage(QStringLiteral("Limite de imagens E-Hentai atingido — downloads pausados"));
            }
            finishImageTask(task.gid, task.serialNo, {}, {}, {}, false);
            return;
        }
        const QString url = (task.downloadOriginal && !info.originalImageUrl.isEmpty()) ? info.originalImageUrl : info.imageUrl;
        downloadDirect(url, info.imageHash);
    });
}

void DownloadService::finishImageTask(qint64 gid, int serialNo, const QString& relPath,
                                      const QString& url, const QString& hash, bool ok) {
    m_activeImageDownloads = qMax(0, m_activeImageDownloads - 1);
    if (ok && m_db && m_galleries.contains(gid)) {
        DownloadedImageRow img;
        img.gid = gid;
        img.serialNo = serialNo;
        img.url = url;
        img.path = relPath;
        img.imageHash = hash;
        img.downloadStatusIndex = 2;
        m_db->upsertDownloadedImage(img);

        const int done = m_db->countDownloadedImages(gid);
        m_galleryDoneCounts.insert(gid, done);

        auto& row = m_galleries[gid];
        if (row.pageCount > 0 && done >= row.pageCount) {
            row.downloadStatusIndex = 2;
            m_db->updateDownloadedGalleryStatus(gid, 2);
            writeGalleryMetadata(row);
            emit galleryDownloadStateChanged(gid, true);
            emit toastMessage(QStringLiteral("Download concluído: %1").arg(row.title.left(44)));
        }
        rebuildModels();
    }
    emit statsChanged();
    pumpQueue();
}

void DownloadService::writeGalleryMetadata(const DownloadedGalleryRow& row) {
    const QString folder = galleryFolderPath(row);
    QDir().mkpath(folder);
    QJsonObject meta;
    meta[QStringLiteral("gid")] = row.gid;
    meta[QStringLiteral("token")] = row.token;
    meta[QStringLiteral("title")] = row.title;
    meta[QStringLiteral("category")] = row.category;
    meta[QStringLiteral("pageCount")] = row.pageCount;
    meta[QStringLiteral("galleryUrl")] = row.galleryUrl;
    meta[QStringLiteral("uploader")] = row.uploader;
    meta[QStringLiteral("publishTime")] = row.publishTime;
    meta[QStringLiteral("tags")] = row.tags;
    QFile f(QDir(folder).filePath(QStringLiteral("metadata")));
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        f.write(QJsonDocument(meta).toJson(QJsonDocument::Compact));
    }

    // ComicInfo.xml for interoperability with Komga/YACReader/Mihon
    QFile cf(QDir(folder).filePath(QStringLiteral("ComicInfo.xml")));
    if (cf.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        QXmlStreamWriter x(&cf);
        x.setAutoFormatting(true);
        x.writeStartDocument();
        x.writeStartElement(QStringLiteral("ComicInfo"));
        x.writeTextElement(QStringLiteral("Title"), row.title);
        x.writeTextElement(QStringLiteral("Writer"), row.uploader);
        x.writeTextElement(QStringLiteral("Genre"), row.category);
        x.writeTextElement(QStringLiteral("Tags"), row.tags);
        x.writeTextElement(QStringLiteral("PageCount"), QString::number(row.pageCount));
        x.writeTextElement(QStringLiteral("Web"), row.galleryUrl);
        x.writeEndElement();
        x.writeEndDocument();
    }
}

void DownloadService::pauseGallery(qint64 gid) {
    m_pausedGids.insert(gid);
    m_imageQueue.erase(std::remove_if(m_imageQueue.begin(), m_imageQueue.end(),
                                      [gid](const PendingImageTask& t) { return t.gid == gid; }),
                       m_imageQueue.end());
    if (m_galleries.contains(gid) && m_galleries[gid].downloadStatusIndex != 2) {
        m_galleries[gid].downloadStatusIndex = 0;
        if (m_db) m_db->updateDownloadedGalleryStatus(gid, 0);
    }
    rebuildModels();
}

void DownloadService::resumeGallery(qint64 gid) {
    if (!m_galleries.contains(gid)) return;
    m_pausedGids.remove(gid);
    if (m_galleries[gid].downloadStatusIndex == 2) return;
    m_galleries[gid].downloadStatusIndex = 1;
    if (m_db) m_db->updateDownloadedGalleryStatus(gid, 1);
    rebuildModels();
    startNextGalleryResolve(gid);
}

void DownloadService::pauseAllGalleries() {
    for (auto it = m_galleries.begin(); it != m_galleries.end(); ++it) {
        if (it->downloadStatusIndex == 1) pauseGallery(it.key());
    }
}

void DownloadService::resumeAllGalleries() {
    for (auto it = m_galleries.begin(); it != m_galleries.end(); ++it) {
        if (it->downloadStatusIndex == 0) resumeGallery(it.key());
    }
}

void DownloadService::deleteGallery(qint64 gid, bool deleteFiles) {
    pauseGallery(gid);
    if (m_galleries.contains(gid)) {
        const QString folder = galleryFolderPath(m_galleries.value(gid));
        if (deleteFiles && QDir(folder).exists()) QDir(folder).removeRecursively();
        m_galleries.remove(gid);
        m_galleryDoneCounts.remove(gid);
    }
    if (m_db) m_db->deleteDownloadedGallery(gid);
    rebuildModels();
    emit galleryDownloadStateChanged(gid, false);
}

void DownloadService::setGalleryGroup(qint64 gid, const QString& groupName) {
    if (!m_galleries.contains(gid) || groupName.isEmpty()) return;
    createGroup(groupName);
    m_galleries[gid].groupName = groupName;
    if (m_db) m_db->updateDownloadedGalleryGroup(gid, groupName);
    rebuildModels();
}

void DownloadService::setGalleryPriority(qint64 gid, int priority) {
    if (!m_galleries.contains(gid)) return;
    const int p = qBound(1, priority, 5);
    m_galleries[gid].priority = p;
    if (m_db) m_db->updateDownloadedGalleryPriority(gid, p);
    rebuildModels();
}

void DownloadService::createGroup(const QString& groupName) {
    const QString g = groupName.trimmed();
    if (g.isEmpty() || m_galleryGroups.contains(g)) return;
    if (m_db) m_db->ensureGalleryGroup(g);
    m_galleryGroups.append(g);
    emit groupsChanged();
}

void DownloadService::renameGroup(const QString& oldName, const QString& newName) {
    if (oldName == QLatin1String("Default") || newName.trimmed().isEmpty()) return;
    if (m_db) m_db->renameGalleryGroup(oldName, newName.trimmed());
    for (auto& g : m_galleries) {
        if (g.groupName == oldName) g.groupName = newName.trimmed();
    }
    m_galleryGroups = m_db ? m_db->getGalleryGroups() : QStringList{QStringLiteral("Default")};
    rebuildModels();
    emit groupsChanged();
}

void DownloadService::deleteGroup(const QString& groupName) {
    if (groupName == QLatin1String("Default")) return;
    if (m_db) m_db->deleteGalleryGroup(groupName);
    for (auto& g : m_galleries) {
        if (g.groupName == groupName) g.groupName = QStringLiteral("Default");
    }
    m_galleryGroups = m_db ? m_db->getGalleryGroups() : QStringList{QStringLiteral("Default")};
    rebuildModels();
    emit groupsChanged();
}

// --- Archives ---

QString DownloadService::archiveUnpackedDir(const DownloadedArchiveRow& row) const {
    const QString root = m_settings ? m_settings->downloadPath() : AppPaths::instance().defaultDownloadDir();
    const QString safe = row.sanitizedTitle.isEmpty() ? AppPaths::sanitizeFileName(row.title, 160) : row.sanitizedTitle;
    return QDir(root).filePath(QStringLiteral("Archive - %1 - %2").arg(row.gid).arg(safe));
}

QStringList DownloadService::archiveImagePaths(qint64 gid) const {
    const auto it = m_archives.constFind(gid);
    if (it == m_archives.constEnd()) return {};
    return localGalleryImages(archiveUnpackedDir(it.value()));
}

void DownloadService::downloadArchive(const QVariantMap& detailMap, bool isOriginal, bool useBot, const QString& groupName) {
    const qint64 gid = detailMap.value(QStringLiteral("gid")).toLongLong();
    if (gid <= 0 || !m_db) return;
    const QString grp = groupName.isEmpty() ? QStringLiteral("Default") : groupName;
    m_db->ensureArchiveGroup(grp);

    DownloadedArchiveRow row;
    row.gid = gid;
    row.token = detailMap.value(QStringLiteral("token")).toString();
    row.title = detailMap.value(QStringLiteral("title")).toString();
    row.category = detailMap.value(QStringLiteral("category")).toString();
    row.pageCount = detailMap.value(QStringLiteral("pageCount")).toInt();
    row.galleryUrl = detailMap.value(QStringLiteral("galleryUrl")).toString();
    row.coverUrl = detailMap.value(QStringLiteral("coverUrl")).toString();
    row.uploader = detailMap.value(QStringLiteral("uploader")).toString();
    row.publishTime = detailMap.value(QStringLiteral("publishTime")).toString();
    row.archivePageUrl = detailMap.value(QStringLiteral("archiveUrl")).toString();
    row.isOriginal = isOriginal;
    row.parseSource = useBot ? 1 : 0;
    row.archiveStatusIndex = 30;
    row.insertTime = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    row.groupName = grp;
    row.sanitizedTitle = AppPaths::sanitizeFileName(row.title, 160);

    m_db->upsertDownloadedArchive(row);
    m_archives.insert(gid, row);
    rebuildModels();
    startArchivePipeline(row);
}

void DownloadService::startArchivePipeline(const DownloadedArchiveRow& row) {
    const qint64 gid = row.gid;
    if (row.parseSource == 1 && m_bot) {
        m_bot->resolveArchive(row.gid, row.token, false, row.isOriginal,
                              [this, gid](bool ok, QString archiveUrl, QString err) {
                                  if (!ok || archiveUrl.isEmpty() || !m_archives.contains(gid)) {
                                      if (m_archives.contains(gid)) {
                                          m_archives[gid].archiveStatusIndex = 20;
                                          if (m_db) m_db->updateDownloadedArchiveStatus(gid, 20);
                                          rebuildModels();
                                      }
                                      emit toastMessage(QStringLiteral("Archive Bot falhou: %1").arg(err));
                                      return;
                                  }
                                  m_archives[gid].downloadUrl = archiveUrl;
                                  downloadArchiveZip(m_archives[gid], archiveUrl);
                              });
        return;
    }

    if (!m_eh || row.archivePageUrl.isEmpty()) {
        emit toastMessage(QStringLiteral("URL do arquivo E-Hentai indisponível"));
        return;
    }

    m_eh->unlockArchive(row.archivePageUrl, row.isOriginal, [this, gid](QString continueUrl, QString err) {
        if (!err.isEmpty() || continueUrl.isEmpty() || !m_archives.contains(gid)) {
            if (m_archives.contains(gid)) {
                m_archives[gid].archiveStatusIndex = 10;
                if (m_db) m_db->updateDownloadedArchiveStatus(gid, 10);
                rebuildModels();
            }
            emit toastMessage(err.isEmpty() ? QStringLiteral("Falha ao desbloquear arquivo") : err);
            return;
        }
        m_archives[gid].downloadPageUrl = continueUrl;
        m_archives[gid].archiveStatusIndex = 50;
        if (m_db) m_db->upsertDownloadedArchive(m_archives[gid]);
        rebuildModels();

        m_eh->resolveArchiveDownloadUrl(continueUrl, [this, gid](QString dlUrl, QString err2) {
            if (!err2.isEmpty() || dlUrl.isEmpty() || !m_archives.contains(gid)) {
                if (m_archives.contains(gid)) {
                    m_archives[gid].archiveStatusIndex = 20;
                    if (m_db) m_db->updateDownloadedArchiveStatus(gid, 20);
                    rebuildModels();
                }
                emit toastMessage(err2);
                return;
            }
            m_archives[gid].downloadUrl = dlUrl;
            downloadArchiveZip(m_archives[gid], dlUrl);
        });
    });
}

void DownloadService::downloadArchiveZip(const DownloadedArchiveRow& row, const QString& zipUrl) {
    const qint64 gid = row.gid;
    const QString root = m_settings ? m_settings->downloadPath() : AppPaths::instance().defaultDownloadDir();
    const QString zipPath = QDir(root).filePath(QStringLiteral("ArchiveV2 - %1 - %2.zip").arg(gid).arg(row.sanitizedTitle));
    const QString unpackDir = archiveUnpackedDir(row);

    m_archives[gid].archiveStatusIndex = 60;
    if (m_db) m_db->upsertDownloadedArchive(m_archives[gid]);
    ++m_activeArchiveDownloads;
    rebuildModels();
    emit statsChanged();

    RequestOptions opts;
    opts.timeoutMs = 300000;
    m_net->downloadToFile(QUrl(zipUrl), zipPath, opts, nullptr,
                          [this, gid, zipPath, unpackDir](bool ok, int, const QString& err) {
                              m_activeArchiveDownloads = qMax(0, m_activeArchiveDownloads - 1);
                              emit statsChanged();
                              if (!ok || !m_archives.contains(gid)) {
                                  if (m_archives.contains(gid)) {
                                      m_archives[gid].archiveStatusIndex = 20;
                                      if (m_db) m_db->updateDownloadedArchiveStatus(gid, 20);
                                      rebuildModels();
                                  }
                                  emit toastMessage(QStringLiteral("Download do arquivo falhou: %1").arg(err));
                                  return;
                              }
                              m_archives[gid].archiveStatusIndex = 80;
                              if (m_db) m_db->updateDownloadedArchiveStatus(gid, 80);
                              rebuildModels();

                              const bool delZip = !m_settings || m_settings->deleteArchiveAfterDownload();
                              (void)QtConcurrent::run([this, gid, zipPath, unpackDir, delZip]() {
                                  QString exErr;
                                  const bool exOk = extractArchiveWithLibarchive(zipPath, unpackDir, &exErr);
                                  if (exOk && delZip) QFile::remove(zipPath);
                                  QMetaObject::invokeMethod(this, [this, gid, exOk, exErr, unpackDir]() {
                                      if (!m_archives.contains(gid)) return;
                                      if (exOk) {
                                          m_archives[gid].archiveStatusIndex = 90;
                                          if (m_db) m_db->updateDownloadedArchiveStatus(gid, 90);
                                          QFile f(QDir(unpackDir).filePath(QStringLiteral("ametadata")));
                                          if (f.open(QIODevice::WriteOnly)) {
                                              f.write(QJsonDocument(QJsonObject{{QStringLiteral("gid"), gid}}).toJson());
                                          }
                                          emit toastMessage(QStringLiteral("Arquivo extraído: %1").arg(m_archives[gid].title.left(44)));
                                      } else {
                                          m_archives[gid].archiveStatusIndex = 20;
                                          if (m_db) m_db->updateDownloadedArchiveStatus(gid, 20);
                                          emit toastMessage(QStringLiteral("Erro ao extrair arquivo: %1").arg(exErr));
                                      }
                                      rebuildModels();
                                  }, Qt::QueuedConnection);
                              });
                          });
}

void DownloadService::pauseArchive(qint64 gid) {
    if (!m_archives.contains(gid)) return;
    m_archives[gid].archiveStatusIndex = 20;
    if (m_db) m_db->updateDownloadedArchiveStatus(gid, 20);
    rebuildModels();
}

void DownloadService::resumeArchive(qint64 gid) {
    if (!m_archives.contains(gid)) return;
    startArchivePipeline(m_archives.value(gid));
}

void DownloadService::deleteArchive(qint64 gid, bool deleteFiles) {
    if (m_archives.contains(gid)) {
        const QString dir = archiveUnpackedDir(m_archives.value(gid));
        if (deleteFiles && QDir(dir).exists()) QDir(dir).removeRecursively();
        m_archives.remove(gid);
    }
    if (m_db) m_db->deleteDownloadedArchive(gid);
    rebuildModels();
}

bool DownloadService::extractArchiveWithLibarchive(const QString& archivePath, const QString& destDir, QString* errorOut) {
    QDir().mkpath(destDir);
    struct archive* a = archive_read_new();
    archive_read_support_filter_all(a);
    archive_read_support_format_all(a);

    const QByteArray srcUtf8 = archivePath.toUtf8();
    if (archive_read_open_filename(a, srcUtf8.constData(), 16384) != ARCHIVE_OK) {
        if (errorOut) *errorOut = QString::fromUtf8(archive_error_string(a));
        archive_read_free(a);
        return false;
    }

    struct archive_entry* entry = nullptr;
    const QDir baseDir(destDir);
    bool ok = true;

    while (archive_read_next_header(a, &entry) == ARCHIVE_OK) {
        const QString entryPath = QDir::cleanPath(QString::fromUtf8(archive_entry_pathname(entry)));
        if (entryPath.isEmpty() || entryPath.startsWith(QStringLiteral("..")) || QDir::isAbsolutePath(entryPath)) {
            archive_read_data_skip(a);
            continue;
        }
        const QString fullPath = baseDir.filePath(entryPath);
        if (archive_entry_filetype(entry) == AE_IFDIR) {
            QDir().mkpath(fullPath);
            continue;
        }
        QDir().mkpath(QFileInfo(fullPath).absolutePath());
        QFile out(fullPath);
        if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            ok = false;
            if (errorOut) *errorOut = out.errorString();
            break;
        }
        const void* buff = nullptr;
        size_t size = 0;
        la_int64_t offset = 0;
        while (archive_read_data_block(a, &buff, &size, &offset) == ARCHIVE_OK) {
            out.write(static_cast<const char*>(buff), static_cast<qint64>(size));
        }
        out.close();
    }

    archive_read_close(a);
    archive_read_free(a);
    return ok;
}

// --- Local Library Scanner ---

QStringList DownloadService::localGalleryImages(const QString& folderPath) const {
    QStringList out;
    QDir dir(folderPath);
    if (!dir.exists()) return out;
    QStringList files = dir.entryList(QDir::Files);
    files.erase(std::remove_if(files.begin(), files.end(), [](const QString& f) { return !isImageFileName(f); }), files.end());
    std::sort(files.begin(), files.end(), naturalLess);
    for (const QString& f : files) out.append(dir.filePath(f));
    return out;
}

void DownloadService::scanLocalGalleries() {
    m_localGalleries.clear();
    const QStringList roots = m_settings ? m_settings->extraGalleryScanPaths()
                                         : QStringList{AppPaths::instance().defaultLocalGalleryDir()};
    QSet<QString> visited;
    qint64 fakeGid = 9000000000LL;

    for (const QString& root : roots) {
        if (!QDir(root).exists()) continue;
        QDirIterator it(root, QDir::Dirs | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
        QStringList dirs = {root};
        while (it.hasNext()) dirs.append(it.next());

        for (const QString& d : dirs) {
            const QString canon = QFileInfo(d).canonicalFilePath();
            if (canon.isEmpty() || visited.contains(canon)) continue;
            visited.insert(canon);

            // Exclude Acervo-managed download/archive folders
            if (QFile::exists(QDir(canon).filePath(QStringLiteral("metadata"))) ||
                QFile::exists(QDir(canon).filePath(QStringLiteral("ametadata")))) {
                continue;
            }
            const QStringList imgs = localGalleryImages(canon);
            if (imgs.isEmpty()) continue;

            DownloadDisplayItem item;
            item.gid = ++fakeGid;
            item.kind = QStringLiteral("local");
            item.title = QFileInfo(canon).fileName();
            item.category = QStringLiteral("Local");
            item.localDir = canon;
            item.coverPath = imgs.first();
            item.pageCount = static_cast<int>(imgs.size());
            item.downloadedCount = item.pageCount;
            item.statusCode = 2;
            item.statusLabel = QStringLiteral("Local");
            m_localGalleries.append(std::move(item));
        }
    }
    std::sort(m_localGalleries.begin(), m_localGalleries.end(),
              [](const auto& a, const auto& b) { return naturalLess(a.title, b.title); });
    rebuildModels();
}

void DownloadService::deleteLocalGallery(const QString& folderPath) {
    QDir dir(folderPath);
    if (!dir.exists()) return;
    const QStringList allFiles = dir.entryList(QDir::Files);
    bool onlyImages = true;
    for (const QString& f : allFiles) {
        if (!isImageFileName(f)) { onlyImages = false; break; }
    }
    if (onlyImages && dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot).isEmpty()) {
        dir.removeRecursively();
    } else {
        for (const QString& f : allFiles) {
            if (isImageFileName(f)) dir.remove(f);
        }
    }
    scanLocalGalleries();
}

} // namespace acervo
