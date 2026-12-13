#include "DetailController.h"
#include "../core/SettingsManager.h"
#include "../network/EHClient.h"
#include "../network/NHentaiClient.h"
#include "../network/XlecxClient.h"
#include "../reader/AcervoImageProvider.h"
#include "../reader/ReaderController.h"
#include "../services/AlreadyReadService.h"
#include "../services/BlockRuleService.h"
#include "../services/DownloadService.h"
#include "../services/ExternalViewerService.h"
#include "../services/HistoryService.h"
#include "../services/LocalFavoriteService.h"
#include "../services/ReadProgressService.h"
#include "../services/TagTranslationService.h"
#include "../services/WatchedProgressService.h"
#include "BrowseController.h"

#include <QJsonObject>
#include <QRegularExpression>

namespace acervo {

DetailController::DetailController(SettingsManager* settings, EHClient* eh, XlecxClient* xlecx, NHentaiClient* nh,
                                   AlreadyReadService* alreadyRead, ReadProgressService* readProgress,
                                   WatchedProgressService* watchedProgress, HistoryService* history,
                                   LocalFavoriteService* localFavs, BlockRuleService* blockRules,
                                   TagTranslationService* tagTrans, DownloadService* downloads,
                                   ExternalViewerService* externalViewer, ReaderController* reader,
                                   BrowseController* browse, QObject* parent)
    : QObject(parent), m_settings(settings), m_eh(eh), m_xlecx(xlecx), m_nh(nh),
      m_alreadyRead(alreadyRead), m_readProgress(readProgress), m_watchedProgress(watchedProgress),
      m_history(history), m_localFavs(localFavs), m_blockRules(blockRules), m_tagTrans(tagTrans),
      m_downloads(downloads), m_externalViewer(externalViewer), m_reader(reader), m_browse(browse) {
    if (m_readProgress) {
        connect(m_readProgress, &ReadProgressService::progressChanged, this, [this](qint64 gid, int) {
            // Emit lightweight flagsChanged (NOT detailChanged) so Reader page turns don't rebuild DetailPanel!
            if (m_open && gid == m_detail.gallery.gid) emit flagsChanged();
        });
    }
    if (m_alreadyRead) {
        connect(m_alreadyRead, &AlreadyReadService::changed, this, [this]() {
            if (m_open) emit flagsChanged();
        });
    }
    if (m_downloads) {
        connect(m_downloads, &DownloadService::galleryDownloadStateChanged, this, [this](qint64 gid, bool) {
            if (m_open && gid == m_detail.gallery.gid) {
                emit flagsChanged();
                emit detailChanged();
            }
        });
    }
}

bool DetailController::isFavorite() const {
    if (m_detail.gallery.source == GallerySource::EH) return m_detail.gallery.isFavorite;
    return m_localFavs && m_localFavs->isFavorite(m_detail.gallery.gid);
}

bool DetailController::isAlreadyRead() const {
    return m_alreadyRead && m_alreadyRead->isAlreadyRead(m_detail.gallery);
}

bool DetailController::isDownloaded() const {
    return m_downloads && m_downloads->isGalleryDownloaded(m_detail.gallery.gid);
}

int DetailController::readProgress() const {
    return m_readProgress ? m_readProgress->getProgress(m_detail.gallery.gid) : 0;
}

void DetailController::setMultiSelectTags(bool on) {
    if (m_multiSelectTags == on) return;
    m_multiSelectTags = on;
    if (!on) m_selectedTags.clear();
    emit tagSelectionChanged();
}

QVariantList DetailController::tagGroupsVariant() const {
    QList<QString> nsOrder;
    QHash<QString, QVariantList> grouped;
    for (const auto& t : m_detail.fullTags) {
        const QString ns = t.ns.isEmpty() ? QStringLiteral("misc") : t.ns;
        if (!grouped.contains(ns)) nsOrder.append(ns);
        grouped[ns].append(t.toVariantMap());
    }
    QVariantList out;
    for (const QString& ns : nsOrder) {
        out.append(QVariantMap{{QStringLiteral("ns"), ns}, {QStringLiteral("tags"), grouped.value(ns)}});
    }
    return out;
}

QVariantList DetailController::thumbnailsVariant() const {
    QVariantList out;
    if (m_isLocalArchivePreview) {
        for (int i = 0; i < m_localPreviewFiles.size(); ++i) {
            out.append(QVariantMap{
                {QStringLiteral("pageIndex"), i},
                {QStringLiteral("providerUrl"), AcervoImageProvider::makeFileUrl(m_localPreviewFiles.at(i))},
            });
        }
        return out;
    }

    const QString srcStr = sourceName(m_detail.gallery.source);
    const QStringList dlFiles = isDownloaded() ? m_downloads->downloadedImagePaths(m_detail.gallery.gid) : QStringList{};
    out.reserve(m_detail.thumbnails.size());
    for (const auto& th : m_detail.thumbnails) {
        QString url;
        if (th.pageIndex >= 0 && th.pageIndex < dlFiles.size()) {
            url = AcervoImageProvider::makeFileUrl(dlFiles.at(th.pageIndex));
        } else if (!th.isLarge && th.width > 0 && th.height > 0) {
            url = AcervoImageProvider::makeSpriteUrl(th.thumbUrl, srcStr, th.offsetX, th.offsetY, th.width, th.height);
        } else {
            url = AcervoImageProvider::makeNetUrl(!th.thumbUrl.isEmpty() ? th.thumbUrl : th.fullUrl, srcStr);
        }
        out.append(QVariantMap{
            {QStringLiteral("pageIndex"), th.pageIndex},
            {QStringLiteral("providerUrl"), url},
        });
    }
    return out;
}

QVariantList DetailController::commentsVariant() const {
    QVariantList out;
    for (const auto& c : m_detail.comments) out.append(c.toVariantMap());
    return out;
}

QVariantList DetailController::torrentsVariant() const {
    QVariantList out;
    for (const auto& t : m_torrents) out.append(t.toVariantMap());
    return out;
}

void DetailController::openGallery(const QVariantMap& galleryMap, bool fromWatched) {
    Gallery g = Gallery::fromJson(QJsonObject::fromVariantMap(galleryMap));
    if (g.gid <= 0) return;

    if (fromWatched && m_watchedProgress) {
        m_watchedProgress->setLastAnchor(g.gid, g.title, g.coverUrl);
    }

    ++m_sessionGen;
    m_isLocalArchivePreview = false;
    m_localPreviewFiles.clear();
    m_detail = GalleryDetail{};
    m_detail.gallery = g;
    m_torrents.clear();
    m_archiveInfo = GalleryArchiveInfo{};
    m_favPopup.clear();
    m_loadingMoreThumbs = false;
    m_loadingTorrents = false;
    m_loadingArchive = false;
    m_selectedTags.clear();
    m_multiSelectTags = false;
    m_nextThumbPage = 1;
    m_open = true;
    m_error.clear();
    emit stateChanged();
    emit detailChanged();
    emit flagsChanged();
    emit extraChanged();
    emit tagSelectionChanged();

    fetchCurrent(false);
}

void DetailController::openByUrl(const QString& url) {
    const auto parsed = ParsedGalleryUrl::tryParse(url);
    if (!parsed.has_value()) {
        emit toastMessage(QStringLiteral("URL de galeria não reconhecida"));
        return;
    }
    Gallery g;
    g.gid = parsed->gid;
    g.token = parsed->token;
    g.source = parsed->source;
    g.galleryUrl = parsed->url;
    g.title = QStringLiteral("Carregando #%1...").arg(parsed->externalId);
    openGallery(g.toVariantMap(), false);
}

void DetailController::openArchivePreview(qint64 gid) {
    if (!m_downloads) return;
    const QStringList imgs = m_downloads->archiveImagePaths(gid);
    if (imgs.isEmpty()) {
        emit toastMessage(QStringLiteral("Arquivo ainda não extraído"));
        return;
    }
    ++m_sessionGen;
    m_isLocalArchivePreview = true;
    m_localPreviewMode = QStringLiteral("archive");
    m_localPreviewFiles = imgs;
    m_detail = GalleryDetail{};
    m_detail.gallery.gid = gid;
    m_detail.gallery.pageCount = static_cast<int>(imgs.size());
    m_detail.gallery.coverUrl = imgs.first();
    m_detail.gallery.category = QStringLiteral("Archive");
    m_torrents.clear();
    m_archiveInfo = GalleryArchiveInfo{};
    m_favPopup.clear();
    m_loadingMoreThumbs = false;
    // Find archive title from model
    for (const auto& it : m_downloads->archiveModel()->items()) {
        if (it.gid == gid) { m_detail.gallery.title = it.title; break; }
    }
    m_open = true;
    m_loading = false;
    m_error.clear();
    emit stateChanged();
    emit detailChanged();
    emit flagsChanged();
    emit extraChanged();
}

void DetailController::openLocalPreview(const QString& folderPath, const QString& title) {
    if (!m_downloads) return;
    const QStringList imgs = m_downloads->localGalleryImages(folderPath);
    if (imgs.isEmpty()) return;
    ++m_sessionGen;
    m_isLocalArchivePreview = true;
    m_localPreviewMode = QStringLiteral("local");
    m_localPreviewFiles = imgs;
    m_detail = GalleryDetail{};
    m_detail.gallery.gid = DownloadService::stableLocalGid(folderPath);
    m_detail.gallery.title = title;
    m_detail.gallery.pageCount = static_cast<int>(imgs.size());
    m_detail.gallery.coverUrl = imgs.first();
    m_detail.gallery.category = QStringLiteral("Local");
    m_torrents.clear();
    m_archiveInfo = GalleryArchiveInfo{};
    m_favPopup.clear();
    m_loadingMoreThumbs = false;
    m_open = true;
    m_loading = false;
    m_error.clear();
    emit stateChanged();
    emit detailChanged();
    emit flagsChanged();
    emit extraChanged();
}

void DetailController::closeDetail() {
    if (!m_open) return;
    ++m_sessionGen;
    m_open = false;
    emit stateChanged();
}

void DetailController::refresh() {
    if (m_isLocalArchivePreview) return;
    ++m_sessionGen;
    fetchCurrent(true);
}

void DetailController::fetchCurrent(bool bypassCache) {
    const quint64 gen = m_sessionGen;
    const qint64 gid = m_detail.gallery.gid;
    const GallerySource src = m_detail.gallery.source;
    m_loading = true;
    m_error.clear();
    emit stateChanged();

    auto done = [this, gen, gid](std::optional<GalleryDetail> det, QString err) {
        if (m_sessionGen != gen || m_detail.gallery.gid != gid || m_isLocalArchivePreview) return;
        m_loading = false;
        if (!err.isEmpty() || !det.has_value()) {
            m_error = err.isEmpty() ? QStringLiteral("Erro ao carregar detalhes") : err;
            emit stateChanged();
            return;
        }
        applyLoadedDetail(std::move(*det));
        emit flagsChanged();
    };

    if (src == GallerySource::Xlecx && m_xlecx) {
        m_xlecx->fetchDetail(m_detail.gallery.galleryUrl, externalIdFromGid(gid), done);
    } else if (src == GallerySource::NHentai && m_nh) {
        m_nh->fetchDetail(externalIdFromGid(gid), done);
    } else if (m_eh) {
        const bool allComments = m_settings && m_settings->showAllComments();
        m_eh->fetchDetail(m_detail.gallery.galleryUrl, 0, allComments, bypassCache, done);
    }
}

void DetailController::applyLoadedDetail(GalleryDetail det) {
    if (m_tagTrans) {
        m_tagTrans->translateTags(det.fullTags);
        det.gallery.tags = det.fullTags;
    }
    if (m_blockRules) {
        det.comments = m_blockRules->filterComments(det.comments);
    }
    if (m_readProgress && !det.parentGalleryUrl.isEmpty()) {
        if (const auto parent = ParsedGalleryUrl::tryParse(det.parentGalleryUrl); parent.has_value()) {
            m_readProgress->inheritFromParent(det.gallery.gid, parent->gid, det.gallery.pageCount);
        }
    }
    if (m_history) {
        m_history->record(det.gallery);
    }

    m_detail = std::move(det);
    m_nextThumbPage = m_detail.thumbnailsCurrentPage + 1;
    emit stateChanged();
    emit detailChanged();
}

void DetailController::startReading(int pageIndex) {
    if (!m_reader) return;
    if (m_isLocalArchivePreview) {
        m_reader->openLocalFiles(m_detail.gallery.gid, m_detail.gallery.title, m_localPreviewMode,
                                 m_localPreviewFiles, pageIndex);
        return;
    }
    if (isDownloaded() && m_downloads) {
        const QStringList localFiles = m_downloads->downloadedImagePaths(m_detail.gallery.gid);
        if (!localFiles.isEmpty()) {
            m_reader->openLocalFiles(m_detail.gallery.gid, m_detail.gallery.title, QStringLiteral("downloaded"),
                                     localFiles, pageIndex);
            return;
        }
    }
    m_reader->openOnline(m_detail, pageIndex);
}

void DetailController::downloadCurrent(const QString& groupName, bool original) {
    if (!m_downloads || m_isLocalArchivePreview) return;
    const bool useOrig = original || (m_settings && m_settings->downloadOriginalByDefault());
    m_downloads->downloadGallery(m_detail.gallery, m_detail.thumbnails, groupName, useOrig);
}

void DetailController::toggleFavoriteQuick() {
    if (m_detail.gallery.source != GallerySource::EH) {
        if (m_localFavs) {
            const bool nowFav = m_localFavs->toggle(m_detail.gallery);
            emit flagsChanged();
            emit toastMessage(nowFav ? QStringLiteral("Salvo nos Favoritos Locais")
                                     : QStringLiteral("Removido dos Favoritos Locais"));
        }
        return;
    }
    if (m_detail.gallery.isFavorite) {
        removeEhFavorite();
    } else if (m_settings && m_settings->enableDefaultFavorite()) {
        saveEhFavorite(m_settings->defaultFavoriteSlot(), QString());
    } else {
        loadFavoritePopup();
    }
}

void DetailController::loadFavoritePopup() {
    if (!m_eh || m_detail.gallery.source != GallerySource::EH) return;
    const quint64 gen = m_sessionGen;
    m_eh->fetchFavoritePopup(m_detail.gallery.gid, m_detail.gallery.token,
                             [this, gen](EHFavoritePopupInfo info, QString err) {
                                 if (m_sessionGen != gen) return;
                                 if (!err.isEmpty()) { emit toastMessage(err); return; }
                                 m_favPopup = {
                                     {QStringLiteral("slotNames"), info.slotNames},
                                     {QStringLiteral("currentSlot"), info.currentSlot},
                                     {QStringLiteral("currentNote"), info.currentNote},
                                 };
                                 emit extraChanged();
                             });
}

void DetailController::saveEhFavorite(int favSlot, const QString& note) {
    if (!m_eh) return;
    const quint64 gen = m_sessionGen;
    m_eh->addFavorite(m_detail.gallery.gid, m_detail.gallery.token, favSlot, note,
                      [this, gen, favSlot](bool ok, QString err) {
                          if (m_sessionGen != gen) return;
                          if (ok) {
                              m_detail.gallery.isFavorite = true;
                              m_detail.gallery.favoriteTagIndex = favSlot;
                              emit flagsChanged();
                              emit detailChanged();
                              emit toastMessage(QStringLiteral("Galeria favoritada no E-Hentai"));
                          } else {
                              emit toastMessage(err);
                          }
                      });
}

void DetailController::removeEhFavorite() {
    if (!m_eh) return;
    const quint64 gen = m_sessionGen;
    m_eh->removeFavorite(m_detail.gallery.gid, m_detail.gallery.token, [this, gen](bool ok, QString err) {
        if (m_sessionGen != gen) return;
        if (ok) {
            m_detail.gallery.isFavorite = false;
            m_detail.gallery.favoriteTagIndex = -1;
            emit flagsChanged();
            emit detailChanged();
            emit toastMessage(QStringLiteral("Removida dos favoritos do E-Hentai"));
        } else {
            emit toastMessage(err);
        }
    });
}

void DetailController::toggleAlreadyRead() {
    if (!m_alreadyRead) return;
    const bool nowRead = m_alreadyRead->toggleRead(m_detail.gallery);
    emit flagsChanged();
    emit toastMessage(nowRead ? QStringLiteral("Marcada como já lida") : QStringLiteral("Desmarcada de já lidas"));
}

void DetailController::rateGallery(int halfStars) {
    if (!m_eh || m_detail.gallery.source != GallerySource::EH) return;
    const quint64 gen = m_sessionGen;
    m_eh->rateGallery(m_detail.gallery.gid, m_detail.gallery.token, m_detail.apiKey, halfStars,
                      [this, gen](bool ok, double avg, int cnt, QString err) {
                          if (m_sessionGen != gen) return;
                          if (ok) {
                              m_detail.gallery.rating = avg;
                              m_detail.gallery.hasRated = true;
                              m_detail.ratingCount = cnt;
                              emit detailChanged();
                              emit toastMessage(QStringLiteral("Avaliação enviada (média %1)").arg(avg, 0, 'f', 2));
                          } else {
                              emit toastMessage(err);
                          }
                      });
}

void DetailController::postComment(const QString& text) {
    if (!m_eh || text.trimmed().isEmpty()) return;
    const quint64 gen = m_sessionGen;
    m_eh->postComment(m_detail.gallery.galleryUrl, text.trimmed(), [this, gen](bool ok, QString err) {
        if (m_sessionGen != gen) return;
        if (ok) {
            emit toastMessage(QStringLiteral("Comentário publicado"));
            refresh();
        } else {
            emit toastMessage(err);
        }
    });
}

void DetailController::voteComment(qint64 commentId, int vote) {
    if (!m_eh) return;
    const quint64 gen = m_sessionGen;
    m_eh->voteComment(m_detail.gallery.gid, m_detail.gallery.token, m_detail.apiKey, commentId, vote,
                      [this, gen, commentId, vote](bool ok, int newScore, QString err) {
                          if (m_sessionGen != gen) return;
                          if (!ok) { emit toastMessage(err); return; }
                          for (auto& c : m_detail.comments) {
                              if (c.id == commentId) {
                                  c.score = (newScore >= 0 ? QStringLiteral("+") : QString()) + QString::number(newScore);
                                  c.votedUp = (vote > 0);
                                  c.votedDown = (vote < 0);
                                  break;
                              }
                          }
                          emit detailChanged();
                      });
}

void DetailController::voteTag(const QString& rawTag, int vote) {
    if (!m_eh) return;
    m_eh->voteTag(m_detail.gallery.gid, m_detail.gallery.token, m_detail.apiKey, rawTag, vote,
                  [this](bool ok, QString err) {
                      emit toastMessage(ok ? QStringLiteral("Voto de tag registrado") : err);
                  });
}

void DetailController::loadMoreThumbnails() {
    if (!m_eh || m_loadingMoreThumbs || !canLoadMoreThumbs() || m_detail.gallery.source != GallerySource::EH) return;
    m_loadingMoreThumbs = true;
    const quint64 gen = m_sessionGen;
    const int page = m_nextThumbPage;
    m_eh->fetchDetail(m_detail.gallery.galleryUrl, page, false, false,
                      [this, gen, page](std::optional<GalleryDetail> det, QString) {
                          if (m_sessionGen != gen) return;
                          m_loadingMoreThumbs = false;
                          if (!det.has_value()) return;
                          m_detail.thumbnails.append(det->thumbnails);
                          m_nextThumbPage = page + 1;
                          emit detailChanged();
                      });
}

void DetailController::loadTorrents() {
    if (!m_eh || m_detail.gallery.source != GallerySource::EH) return;
    const quint64 gen = m_sessionGen;
    m_loadingTorrents = true;
    emit extraChanged();
    m_eh->fetchTorrents(m_detail.gallery.gid, m_detail.gallery.token,
                        [this, gen](QList<GalleryTorrent> list, QString err) {
                            if (m_sessionGen != gen) return;
                            m_loadingTorrents = false;
                            if (!err.isEmpty()) { emit extraChanged(); emit toastMessage(err); return; }
                            m_torrents = std::move(list);
                            emit extraChanged();
                        });
}

void DetailController::loadArchiveInfo() {
    if (!m_eh || m_detail.archiveUrl.isEmpty()) return;
    const quint64 gen = m_sessionGen;
    m_loadingArchive = true;
    emit extraChanged();
    m_eh->fetchArchiveInfo(m_detail.archiveUrl, [this, gen](GalleryArchiveInfo info, QString err) {
        if (m_sessionGen != gen) return;
        m_loadingArchive = false;
        if (!err.isEmpty()) { emit extraChanged(); emit toastMessage(err); return; }
        m_archiveInfo = std::move(info);
        emit extraChanged();
    });
}

void DetailController::requestHath(const QString& resolution) {
    if (!m_eh || m_detail.archiveUrl.isEmpty()) return;
    m_eh->requestHathDownload(m_detail.archiveUrl, resolution, [this](bool ok, QString msg) {
        emit toastMessage(ok ? QStringLiteral("Solicitado ao H@H (%1)").arg(msg.left(80)) : msg);
    });
}

void DetailController::resetReadProgress() {
    if (m_readProgress) {
        m_readProgress->resetProgress(m_detail.gallery.gid);
        emit toastMessage(QStringLiteral("Progresso de leitura zerado"));
    }
}

void DetailController::openInExternalViewer() {
    if (!m_externalViewer) return;
    if (m_isLocalArchivePreview && !m_localPreviewFiles.isEmpty()) {
        m_externalViewer->openLocalFile(m_localPreviewFiles.at(qBound(0, readProgress(), static_cast<int>(m_localPreviewFiles.size()) - 1)));
        return;
    }
    if (isDownloaded() && m_downloads) {
        const auto files = m_downloads->downloadedImagePaths(m_detail.gallery.gid);
        if (!files.isEmpty()) {
            m_externalViewer->openLocalFile(files.at(qBound(0, readProgress(), static_cast<int>(files.size()) - 1)));
            return;
        }
    }
    m_externalViewer->openOnlineGallery(m_detail.gallery.gid, m_detail.gallery.source, m_detail.thumbnails, readProgress());
}

void DetailController::toggleTagSelection(const QString& searchToken) {
    if (m_selectedTags.contains(searchToken)) m_selectedTags.removeAll(searchToken);
    else m_selectedTags.append(searchToken);
    emit tagSelectionChanged();
}

void DetailController::clearTagSelection() {
    m_selectedTags.clear();
    m_multiSelectTags = false;
    emit tagSelectionChanged();
}

void DetailController::searchTag(const QString& ns, const QString& key) {
    if (!m_browse) return;
    if (m_detail.gallery.source == GallerySource::Xlecx) {
        XlecxFilter xf;
        if (ns == QLatin1String("artist")) xf.artist = key;
        else if (ns == QLatin1String("parody")) xf.parody = key;
        else if (ns == QLatin1String("group")) xf.group = key;
        else if (ns == QLatin1String("category")) xf.categoryId = XlecxParser::categoryIdFromLabel(key);
        else xf.includeTags = {key};
        m_browse->setXlecxFilter(xf.toVariantMap());
        emit m_browse->switchTabRequested(QStringLiteral("xlecx"));
        return;
    }
    if (m_detail.gallery.source == GallerySource::NHentai) {
        const QString tok = key.contains(QLatin1Char(' ')) ? QStringLiteral("%1:\"%2\"").arg(ns, key)
                                                           : QStringLiteral("%1:%2").arg(ns, key);
        m_browse->submitNHentaiSearch(tok);
        emit m_browse->switchTabRequested(QStringLiteral("nhentai"));
        return;
    }
    const QString tok = ns.isEmpty() ? key : QStringLiteral("%1:\"%2$\"").arg(ns, key);
    m_browse->newSearchTab(tok);
}

void DetailController::searchSelectedTags() {
    if (!m_browse || m_selectedTags.isEmpty()) return;
    const QString q = m_selectedTags.join(QLatin1Char(' '));
    clearTagSelection();
    if (m_detail.gallery.source == GallerySource::NHentai) {
        m_browse->submitNHentaiSearch(q);
        emit m_browse->switchTabRequested(QStringLiteral("nhentai"));
    } else {
        m_browse->newSearchTab(q);
    }
}

void DetailController::searchSimilarOnEh() {
    if (!m_browse) return;
    QString q = m_detail.gallery.title;
    static const QRegularExpression bracketRe(QStringLiteral(R"(\[[^\]]*\]|\([^\)]*\)|\{[^\}]*\}|【[^】]*】)"));
    q.remove(bracketRe);
    q = q.simplified();
    if (!q.isEmpty()) m_browse->newSearchTab(q);
}

void DetailController::searchUploader() {
    if (!m_browse || m_detail.gallery.uploader.isEmpty()) return;
    if (m_detail.gallery.source == GallerySource::Xlecx) {
        searchTag(QStringLiteral("artist"), m_detail.gallery.uploader.split(QLatin1Char(',')).first().trimmed());
    } else if (m_detail.gallery.source == GallerySource::NHentai) {
        searchTag(QStringLiteral("artist"), m_detail.gallery.uploader.split(QLatin1Char(',')).first().trimmed());
    } else {
        m_browse->newSearchTab(QStringLiteral("uploader:\"%1\"").arg(m_detail.gallery.uploader));
    }
}

} // namespace acervo
