#include "BrowseController.h"
#include "../core/SettingsManager.h"
#include "../network/EHClient.h"
#include "../network/NHentaiClient.h"
#include "../network/XlecxClient.h"
#include "../network/XlecxParser.h"
#include "../services/AlreadyReadService.h"
#include "../services/BlockRuleService.h"
#include "../services/DownloadService.h"
#include "../services/HistoryService.h"
#include "../services/LocalFavoriteService.h"
#include "../services/QuickSearchService.h"
#include "../services/ReadProgressService.h"
#include "../services/TagTranslationService.h"
#include "../services/WatchedProgressService.h"

#include <QJsonObject>
#include <algorithm>

namespace acervo {

BrowseController::BrowseController(SettingsManager* settings, EHClient* eh, XlecxClient* xlecx, NHentaiClient* nh,
                                   AlreadyReadService* alreadyRead, ReadProgressService* readProgress,
                                   WatchedProgressService* watchedProgress, HistoryService* history,
                                   LocalFavoriteService* localFavs, QuickSearchService* quickSearch,
                                   BlockRuleService* blockRules, TagTranslationService* tagTrans,
                                   DownloadService* downloads, QObject* parent)
    : QObject(parent), m_settings(settings), m_eh(eh), m_xlecxClient(xlecx), m_nhClient(nh),
      m_alreadyRead(alreadyRead), m_readProgress(readProgress), m_watchedProgress(watchedProgress),
      m_history(history), m_localFavs(localFavs), m_quickSearch(quickSearch), m_blockRules(blockRules),
      m_tagTrans(tagTrans), m_downloads(downloads) {
    // Initialize one default search tab
    SearchTabState initTab;
    initTab.id = m_nextSearchTabId++;
    m_searchTabs.append(std::move(initTab));

    if (m_alreadyRead) {
        connect(m_alreadyRead, &AlreadyReadService::changed, this, &BrowseController::reloadAlreadyRead);
        connect(m_alreadyRead, &AlreadyReadService::crossMatchedGidFound, this, [this](qint64 candGid, qint64) {
            updateAllModelsForAlreadyRead(candGid, true);
        });
    }
    if (m_readProgress) {
        connect(m_readProgress, &ReadProgressService::progressChanged, this, &BrowseController::updateAllModelsForProgress);
    }
    if (m_downloads) {
        connect(m_downloads, &DownloadService::galleryDownloadStateChanged, this, &BrowseController::updateAllModelsForDownload);
    }
    if (m_history) {
        connect(m_history, &HistoryService::changed, this, &BrowseController::reloadHistory);
    }
    if (m_localFavs) {
        connect(m_localFavs, &LocalFavoriteService::changed, this, [this]() {
            if (m_favoriteMode == QLatin1String("local")) loadFavorites(true);
        });
    }
}

bool BrowseController::searchLoading() const {
    return (m_activeSearchTab >= 0 && m_activeSearchTab < m_searchTabs.size())
               ? m_searchTabs.at(m_activeSearchTab).feed.loading
               : false;
}

QString BrowseController::searchError() const {
    return (m_activeSearchTab >= 0 && m_activeSearchTab < m_searchTabs.size())
               ? m_searchTabs.at(m_activeSearchTab).feed.error
               : QString();
}

QString BrowseController::searchTotalText() const {
    return (m_activeSearchTab >= 0 && m_activeSearchTab < m_searchTabs.size())
               ? m_searchTabs.at(m_activeSearchTab).totalText
               : QString();
}

QVariantList BrowseController::searchTabsVariant() const {
    QVariantList out;
    for (int i = 0; i < m_searchTabs.size(); ++i) {
        const auto& t = m_searchTabs.at(i);
        out.append(QVariantMap{
            {QStringLiteral("index"), i},
            {QStringLiteral("title"), t.title},
            {QStringLiteral("keyword"), t.config.keyword},
            {QStringLiteral("config"), t.config.toVariantMap()},
            {QStringLiteral("count"), static_cast<int>(t.items.size())},
        });
    }
    return out;
}

QVariantList BrowseController::xlecxCategoriesVariant() const {
    QVariantList out;
    for (const auto& c : XlecxParser::categories()) {
        out.append(QVariantMap{{QStringLiteral("id"), c.id}, {QStringLiteral("label"), c.label}});
    }
    return out;
}

void BrowseController::ensureTabLoaded(const QString& tab) {
    if (tab == QLatin1String("home") && !m_home.loaded) loadHome(true);
    else if (tab == QLatin1String("popular") && !m_popular.loaded) loadPopular();
    else if (tab == QLatin1String("ranklist") && !m_ranklist.loaded) loadRanklist(true);
    else if (tab == QLatin1String("favorites") && !m_favorites.loaded) loadFavorites(true);
    else if (tab == QLatin1String("watched") && !m_watched.loaded) loadWatched(true);
    else if (tab == QLatin1String("xlecx") && !m_xlecx.loaded) {
        loadXlecx(true);
        loadXlecxTagCatalog(false);
    } else if (tab == QLatin1String("nhentai") && !m_nhentai.loaded) loadNHentai(true);
    else if (tab == QLatin1String("history")) reloadHistory();
    else if (tab == QLatin1String("alreadyRead")) reloadAlreadyRead();
}

void BrowseController::refreshCurrentFeed(const QString& tab) {
    if (tab == QLatin1String("home")) loadHome(true);
    else if (tab == QLatin1String("popular")) loadPopular();
    else if (tab == QLatin1String("ranklist")) loadRanklist(true);
    else if (tab == QLatin1String("favorites")) loadFavorites(true);
    else if (tab == QLatin1String("watched")) loadWatched(true);
    else if (tab == QLatin1String("search") && m_activeSearchTab < m_searchTabs.size()) {
        const auto& tabSt = m_searchTabs.at(m_activeSearchTab);
        runSearch(tabSt.config.keyword, tabSt.config.toVariantMap(), true);
    } else if (tab == QLatin1String("xlecx")) loadXlecx(true);
    else if (tab == QLatin1String("nhentai")) loadNHentai(true);
    else if (tab == QLatin1String("history")) reloadHistory();
    else if (tab == QLatin1String("alreadyRead")) reloadAlreadyRead();
}

QList<Gallery> BrowseController::postProcess(QList<Gallery> raw, bool hideAlreadyRead, bool applyWatchedDim,
                                             const ClientFilter* clientFilter) {
    if (m_blockRules) raw = m_blockRules->filterGalleries(raw);

    QList<Gallery> out;
    out.reserve(raw.size());
    for (auto& g : raw) {
        if (m_tagTrans) m_tagTrans->translateTags(g.tags);
        if (m_readProgress) g.readProgress = m_readProgress->getProgress(g.gid);
        if (m_downloads) g.isDownloaded = m_downloads->isGalleryDownloaded(g.gid);
        if (m_localFavs && g.source != GallerySource::EH) g.isFavorite = m_localFavs->isFavorite(g.gid);
        if (applyWatchedDim && m_watchedProgress) g.isWatchedSeen = m_watchedProgress->isSeen(g.gid);
        if (m_alreadyRead) g.isAlreadyRead = m_alreadyRead->isAlreadyRead(g);

        if (hideAlreadyRead && g.isAlreadyRead) continue;
        if (clientFilter && clientFilter->isActive() && !clientFilter->matches(g)) continue;
        out.append(std::move(g));
    }

    if (hideAlreadyRead && m_alreadyRead && !out.isEmpty()) {
        m_alreadyRead->scheduleVisualCheck(out);
    }
    return out;
}

void BrowseController::updateAllModelsForAlreadyRead(qint64 gid, bool read) {
    auto apply = [&](GalleryListModel& m, bool hideWhenRead) {
        if (read && hideWhenRead) m.removeByGid(gid);
        else m.updateAlreadyRead(gid, read);
    };
    if (read) {
        m_popularRaw.erase(std::remove_if(m_popularRaw.begin(), m_popularRaw.end(),
                                          [gid](const Gallery& g) { return g.gid == gid; }),
                           m_popularRaw.end());
        for (auto& tab : m_searchTabs) {
            tab.items.erase(std::remove_if(tab.items.begin(), tab.items.end(),
                                           [gid](const Gallery& g) { return g.gid == gid; }),
                            tab.items.end());
        }
    }
    apply(m_homeModel, true);
    apply(m_popularModel, true);
    apply(m_watchedModel, true);
    apply(m_searchModel, true);
    apply(m_xlecxModel, true);
    apply(m_nhentaiModel, true);
    apply(m_ranklistModel, false);
    apply(m_favoritesModel, false);
    apply(m_historyModel, false);
}

void BrowseController::updateAllModelsForProgress(qint64 gid, int prog) {
    for (GalleryListModel* m : {&m_homeModel, &m_popularModel, &m_ranklistModel, &m_favoritesModel,
                                &m_watchedModel, &m_searchModel, &m_xlecxModel, &m_nhentaiModel,
                                &m_historyModel, &m_alreadyReadModel}) {
        m->updateReadProgress(gid, prog);
    }
}

void BrowseController::updateAllModelsForDownload(qint64 gid, bool done) {
    for (GalleryListModel* m : {&m_homeModel, &m_popularModel, &m_ranklistModel, &m_favoritesModel,
                                &m_watchedModel, &m_searchModel, &m_xlecxModel, &m_nhentaiModel,
                                &m_historyModel, &m_alreadyReadModel}) {
        m->updateDownloaded(gid, done);
    }
}

void BrowseController::loadHome(bool reset, const QString& seekDate) {
    if (!m_eh) return;
    if (!reset && (m_home.loading || !m_home.hasMore)) return;
    const quint64 gen = ++m_home.requestGen;
    if (reset) {
        m_home.nextGid.clear();
        m_home.hasMore = true;
        m_home.emptySkips = 0;
    }
    m_home.loading = true;
    m_home.error.clear();
    emit loadingChanged();
    emit errorChanged();

    m_eh->fetchGalleryList(m_homeConfig, reset ? QString() : m_home.nextGid, QString(), seekDate,
                           [this, reset, gen](GalleryPageResult res, QString err) {
                               if (m_home.requestGen != gen) return;
                               m_home.loading = false;
                               m_home.loaded = true;
                               if (!err.isEmpty()) {
                                   m_home.error = err;
                                   emit loadingChanged();
                                   emit errorChanged();
                                   return;
                               }
                               m_home.nextGid = res.nextGid;
                               m_home.hasMore = res.hasMore;
                               const auto items = postProcess(res.galleries, true, false);
                               if (reset) m_homeModel.setItems(items);
                               else m_homeModel.appendItems(items);
                               emit loadingChanged();

                               // Auto-skip if all galleries on this page were already read
                               if (items.isEmpty() && m_home.hasMore && m_home.emptySkips < 4) {
                                   ++m_home.emptySkips;
                                   loadHome(false);
                               } else {
                                   m_home.emptySkips = 0;
                               }
                           });
}

void BrowseController::setHomeSearchConfig(const QVariantMap& cfg) {
    m_homeConfig = SearchConfig::fromVariantMap(cfg);
    emit filterChanged();
    loadHome(true);
}

void BrowseController::loadPopular() {
    if (!m_eh) return;
    const quint64 gen = ++m_popular.requestGen;
    m_popular.loading = true;
    m_popular.error.clear();
    emit loadingChanged();
    emit errorChanged();

    m_eh->fetchPopular([this, gen](GalleryPageResult res, QString err) {
        if (m_popular.requestGen != gen) return;
        m_popular.loading = false;
        m_popular.loaded = true;
        if (!err.isEmpty()) {
            m_popular.error = err;
            emit loadingChanged();
            emit errorChanged();
            return;
        }
        m_popularRaw = res.galleries;
        m_popularModel.setItems(postProcess(m_popularRaw, true, false, &m_popularFilter));
        emit loadingChanged();
    });
}

void BrowseController::setPopularClientFilter(const QVariantMap& filter) {
    m_popularFilter = ClientFilter::fromVariantMap(filter);
    m_popularModel.setItems(postProcess(m_popularRaw, true, false, &m_popularFilter));
    emit filterChanged();
}

void BrowseController::setRanklistTl(int tl) {
    if (m_ranklistTl == tl) return;
    m_ranklistTl = tl;
    emit filterChanged();
    loadRanklist(true);
}

void BrowseController::loadRanklist(bool reset, int jumpPage) {
    if (!m_eh) return;
    const bool fresh = reset || jumpPage >= 0;
    if (!fresh && (m_ranklist.loading || !m_ranklist.hasMore)) return;
    const quint64 gen = ++m_ranklist.requestGen;
    const int page = (jumpPage >= 0) ? jumpPage : (reset ? 0 : m_ranklist.currentPage + 1);
    m_ranklist.loading = true;
    m_ranklist.error.clear();
    emit loadingChanged();
    emit errorChanged();

    m_eh->fetchRanklist(m_ranklistTl, page, [this, reset, jumpPage, gen](GalleryPageResult res, QString err) {
        if (m_ranklist.requestGen != gen) return;
        m_ranklist.loading = false;
        m_ranklist.loaded = true;
        if (!err.isEmpty()) {
            m_ranklist.error = err;
            emit loadingChanged();
            emit errorChanged();
            return;
        }
        m_ranklist.currentPage = res.currentPage;
        m_ranklist.hasMore = res.hasMore;
        if (reset || jumpPage >= 0) m_ranklistRaw = res.galleries;
        else m_ranklistRaw.append(res.galleries);

        const auto filtered = postProcess(res.galleries, false, false, &m_ranklistFilter);
        if (reset || jumpPage >= 0) m_ranklistModel.setItems(filtered);
        else m_ranklistModel.appendItems(filtered);
        emit loadingChanged();
    });
}

void BrowseController::setRanklistClientFilter(const QVariantMap& filter) {
    m_ranklistFilter = ClientFilter::fromVariantMap(filter);
    m_ranklistModel.setItems(postProcess(m_ranklistRaw, false, false, &m_ranklistFilter));
    emit filterChanged();
}

void BrowseController::setFavoriteMode(const QString& m) {
    if (m_favoriteMode == m) return;
    m_favoriteMode = m;
    emit filterChanged();
    loadFavorites(true);
}

void BrowseController::setFavoriteSlot(int s) {
    if (m_favoriteSlot == s) return;
    m_favoriteSlot = s;
    emit filterChanged();
    if (m_favoriteMode == QLatin1String("eh")) loadFavorites(true);
}

void BrowseController::loadFavorites(bool reset, const QString& keyword, const QString& seekDate) {
    if (m_favoriteMode == QLatin1String("local")) {
        ++m_favorites.requestGen;
        m_favorites.loading = false;
        m_favorites.loaded = true;
        m_favorites.error.clear();
        auto items = m_localFavs ? m_localFavs->items() : QList<Gallery>{};
        if (!keyword.trimmed().isEmpty()) {
            ClientFilter cf;
            cf.keyword = keyword;
            items = postProcess(items, false, false, &cf);
        } else {
            items = postProcess(items, false, false);
        }
        m_favoritesModel.setItems(items);
        emit loadingChanged();
        emit errorChanged();
        return;
    }

    if (!m_eh) return;
    if (!reset && (m_favorites.loading || !m_favorites.hasMore)) return;
    const quint64 gen = ++m_favorites.requestGen;
    if (reset) {
        m_favorites.nextGid.clear();
        m_favorites.hasMore = true;
        if (!keyword.isNull()) m_favoriteKeyword = keyword;
    }
    m_favorites.loading = true;
    m_favorites.error.clear();
    emit loadingChanged();
    emit errorChanged();

    m_eh->fetchFavorites(m_favoriteSlot, m_favoriteKeyword, reset ? QString() : m_favorites.nextGid, seekDate,
                         [this, reset, gen](GalleryPageResult res, QString err) {
                             if (m_favorites.requestGen != gen || m_favoriteMode != QLatin1String("eh")) return;
                             m_favorites.loading = false;
                             m_favorites.loaded = true;
                             if (!err.isEmpty()) {
                                 m_favorites.error = err;
                                 emit loadingChanged();
                                 emit errorChanged();
                                 return;
                             }
                             m_favorites.nextGid = res.nextGid;
                             m_favorites.hasMore = res.hasMore;
                             const auto items = postProcess(res.galleries, false, false);
                             if (reset) m_favoritesModel.setItems(items);
                             else m_favoritesModel.appendItems(items);
                             emit loadingChanged();
                         });
}

void BrowseController::setFavoriteSortOrder(const QString& code) {
    if (!m_eh) return;
    m_eh->setFavoriteSortOrder(code, [this](bool ok, QString err) {
        if (ok) loadFavorites(true);
        else emit toastMessage(err);
    });
}

void BrowseController::loadWatched(bool reset, const QString& seekDate, qint64 jumpGid) {
    if (!m_eh) return;
    if (!reset && (m_watched.loading || !m_watched.hasMore)) return;
    const quint64 gen = ++m_watched.requestGen;
    if (reset) {
        m_watched.nextGid = (jumpGid > 0) ? QString::number(jumpGid + 1) : QString();
        m_watched.hasMore = true;
    }
    m_watched.loading = true;
    m_watched.error.clear();
    emit loadingChanged();
    emit errorChanged();

    m_eh->fetchWatched(SearchConfig{}, m_watched.nextGid, seekDate,
                       [this, reset, gen](GalleryPageResult res, QString err) {
                           if (m_watched.requestGen != gen) return;
                           m_watched.loading = false;
                           m_watched.loaded = true;
                           if (!err.isEmpty()) {
                               m_watched.error = err;
                               emit loadingChanged();
                               emit errorChanged();
                               return;
                           }
                           m_watched.nextGid = res.nextGid;
                           m_watched.hasMore = res.hasMore;
                           const auto items = postProcess(res.galleries, true, true);
                           if (reset) m_watchedModel.setItems(items);
                           else m_watchedModel.appendItems(items);
                           emit loadingChanged();
                       });
}

void BrowseController::markWatchedVisibleSeen(const QVariantList& gids) {
    if (!m_watchedProgress) return;
    QList<qint64> ids;
    for (const auto& v : gids) {
        const qint64 id = v.toLongLong();
        if (id > 0) {
            ids.append(id);
            m_watchedModel.updateWatchedSeen(id, true);
        }
    }
    m_watchedProgress->markSeenBatch(ids);
}

// --- Multi-Tab Search ---

void BrowseController::newSearchTab(const QString& keyword, const QVariantMap& cfg) {
    SearchTabState tab;
    tab.id = m_nextSearchTabId++;
    if (!cfg.isEmpty()) tab.config = SearchConfig::fromVariantMap(cfg);
    if (!keyword.trimmed().isEmpty()) {
        tab.config.keyword = keyword.trimmed();
        tab.title = keyword.trimmed().left(24);
    }
    m_searchTabs.append(std::move(tab));
    m_activeSearchTab = static_cast<int>(m_searchTabs.size()) - 1;
    m_searchModel.clear();
    emit searchTabsChanged();
    emit switchTabRequested(QStringLiteral("search"));
    if (!keyword.trimmed().isEmpty() || !cfg.isEmpty()) {
        runSearch(m_searchTabs[m_activeSearchTab].config.keyword,
                  m_searchTabs[m_activeSearchTab].config.toVariantMap(), true);
    }
}

void BrowseController::closeSearchTab(int index) {
    if (m_searchTabs.size() <= 1 || index < 0 || index >= m_searchTabs.size()) return;
    m_searchTabs.removeAt(index);
    if (index < m_activeSearchTab) {
        --m_activeSearchTab;
    } else if (m_activeSearchTab >= m_searchTabs.size()) {
        m_activeSearchTab = static_cast<int>(m_searchTabs.size()) - 1;
    }
    m_searchModel.setItems(m_searchTabs.at(m_activeSearchTab).items);
    emit searchTabsChanged();
    emit loadingChanged();
    emit errorChanged();
}

void BrowseController::setActiveSearchTab(int idx) {
    if (idx < 0 || idx >= m_searchTabs.size() || idx == m_activeSearchTab) return;
    m_activeSearchTab = idx;
    m_searchModel.setItems(m_searchTabs.at(idx).items);
    emit searchTabsChanged();
    emit loadingChanged();
    emit errorChanged();
}

void BrowseController::runSearch(const QString& keyword, const QVariantMap& cfg, bool reset, const QString& seekDate) {
    if (!m_eh || m_activeSearchTab < 0 || m_activeSearchTab >= m_searchTabs.size()) return;

    // Direct URL detection in search bar
    if (reset && ParsedGalleryUrl::tryParse(keyword).has_value()) {
        emit directOpenUrlRequested(keyword.trimmed());
        return;
    }

    auto& tab = m_searchTabs[m_activeSearchTab];
    if (!reset && (tab.feed.loading || !tab.feed.hasMore)) return;

    const quint64 tabId = tab.id;
    const quint64 gen = ++tab.feed.requestGen;

    if (reset) {
        if (!cfg.isEmpty()) tab.config = SearchConfig::fromVariantMap(cfg);
        tab.config.keyword = keyword.trimmed();
        tab.title = tab.config.keyword.isEmpty() ? QStringLiteral("Busca") : tab.config.keyword.left(24);
        tab.feed.nextGid.clear();
        tab.feed.hasMore = true;
        if (!tab.config.keyword.isEmpty() && m_quickSearch) m_quickSearch->recordSearch(tab.config.keyword);
    }

    tab.feed.loading = true;
    tab.feed.error.clear();
    emit searchTabsChanged();
    emit loadingChanged();
    emit errorChanged();

    m_eh->fetchGalleryList(tab.config, reset ? QString() : tab.feed.nextGid, QString(), seekDate,
                           [this, tabId, gen, reset](GalleryPageResult res, QString err) {
                               int foundIdx = -1;
                               for (int i = 0; i < m_searchTabs.size(); ++i) {
                                   if (m_searchTabs.at(i).id == tabId) { foundIdx = i; break; }
                               }
                               if (foundIdx < 0) return;
                               auto& t = m_searchTabs[foundIdx];
                               if (t.feed.requestGen != gen) return;
                               t.feed.loading = false;
                               t.feed.loaded = true;
                               if (!err.isEmpty()) {
                                   t.feed.error = err;
                                   emit loadingChanged();
                                   emit errorChanged();
                                   return;
                               }
                               t.feed.nextGid = res.nextGid;
                               t.feed.hasMore = res.hasMore;
                               t.totalText = res.totalCountText;
                               const auto items = postProcess(res.galleries, true, false);
                               if (reset) t.items = items;
                               else t.items.append(items);

                               if (foundIdx == m_activeSearchTab) {
                                   if (reset) m_searchModel.setItems(items);
                                   else m_searchModel.appendItems(items);
                               }
                               emit searchTabsChanged();
                               emit loadingChanged();
                           });
}

void BrowseController::loadMoreSearch() {
    if (m_activeSearchTab < 0 || m_activeSearchTab >= m_searchTabs.size()) return;
    const auto& t = m_searchTabs.at(m_activeSearchTab);
    runSearch(t.config.keyword, t.config.toVariantMap(), false);
}

// --- Xlecx ---

void BrowseController::loadXlecx(bool reset) {
    if (!m_xlecxClient) return;
    if (!reset && (m_xlecx.loading || !m_xlecx.hasMore)) return;
    const quint64 gen = ++m_xlecx.requestGen;
    const int page = reset ? 1 : (m_xlecx.currentPage + 1);
    if (reset) m_xlecx.emptySkips = 0;

    m_xlecx.loading = true;
    m_xlecx.error.clear();
    emit loadingChanged();
    emit errorChanged();

    m_xlecxClient->fetchListing(m_xlecxFilter, page, [this, reset, gen](GalleryPageResult res, QString err) {
        if (m_xlecx.requestGen != gen) return;
        m_xlecx.loading = false;
        m_xlecx.loaded = true;
        if (!err.isEmpty()) {
            m_xlecx.error = err;
            emit loadingChanged();
            emit errorChanged();
            return;
        }
        m_xlecx.currentPage = res.currentPage;
        m_xlecx.hasMore = res.hasMore;
        const auto items = postProcess(res.galleries, true, false);
        if (reset) m_xlecxModel.setItems(items);
        else m_xlecxModel.appendItems(items);
        emit loadingChanged();

        if (items.isEmpty() && m_xlecx.hasMore && m_xlecx.emptySkips < 3) {
            ++m_xlecx.emptySkips;
            loadXlecx(false);
        }
    });
}

void BrowseController::setXlecxFilter(const QVariantMap& filter) {
    m_xlecxFilter = XlecxFilter::fromVariantMap(filter);
    emit filterChanged();
    loadXlecx(true);
}

void BrowseController::setXlecxSort(const QString& sortKey) {
    m_xlecxFilter.sort = sortKey;
    m_xlecxFilter.order = (sortKey == QLatin1String("title")) ? QStringLiteral("asc") : QStringLiteral("desc");
    m_xlecxFilter.keyword.clear();
    emit filterChanged();
    loadXlecx(true);
}

void BrowseController::searchXlecx(const QString& keyword) {
    m_xlecxFilter.keyword = keyword.trimmed();
    if (!m_xlecxFilter.keyword.isEmpty() && m_quickSearch) {
        m_quickSearch->recordXlecxSearch(m_xlecxFilter.keyword);
    }
    emit filterChanged();
    loadXlecx(true);
}

void BrowseController::loadXlecxTagCatalog(bool force) {
    if (!m_xlecxClient) return;
    m_xlecxClient->fetchTagCatalog(force, [this](QList<XlecxTagCatalogEntry> list, QString) {
        QVariantList out;
        out.reserve(list.size());
        for (const auto& t : list) {
            out.append(QVariantMap{{QStringLiteral("slug"), t.slug}, {QStringLiteral("label"), t.label}, {QStringLiteral("count"), t.count}});
        }
        m_xlecxTags = std::move(out);
        emit xlecxTagsChanged();
    });
}

// --- nhentai ---

void BrowseController::setNhentaiQuery(const QString& q) {
    if (m_nhQuery == q) return;
    m_nhQuery = q;
    emit filterChanged();
}

void BrowseController::setNhentaiSort(const QString& s) {
    if (m_nhSort == s) return;
    m_nhSort = s;
    emit filterChanged();
    loadNHentai(true);
}

void BrowseController::setNhentaiLanguage(const QString& l) {
    if (m_nhLanguage == l) return;
    m_nhLanguage = l;
    emit filterChanged();
    loadNHentai(true);
}

bool BrowseController::submitNHentaiSearch(const QString& input) {
    if (const auto directId = NHentaiClient::tryParseDirectCode(input); directId.has_value()) {
        emit directOpenUrlRequested(QStringLiteral("https://nhentai.net/g/%1/").arg(*directId));
        return true;
    }
    m_nhQuery = input.trimmed();
    emit filterChanged();
    loadNHentai(true);
    return false;
}

void BrowseController::loadNHentai(bool reset) {
    if (!m_nhClient) return;
    if (!reset && (m_nhentai.loading || !m_nhentai.hasMore)) return;
    const quint64 gen = ++m_nhentai.requestGen;
    const int page = reset ? 1 : (m_nhentai.currentPage + 1);
    if (reset) m_nhentai.emptySkips = 0;

    m_nhentai.loading = true;
    m_nhentai.error.clear();
    emit loadingChanged();
    emit errorChanged();

    m_nhClient->fetchGalleries(m_nhQuery, m_nhSort, m_nhLanguage, page,
                               [this, reset, gen](GalleryPageResult res, QString err) {
                                   if (m_nhentai.requestGen != gen) return;
                                   m_nhentai.loading = false;
                                   m_nhentai.loaded = true;
                                   if (!err.isEmpty()) {
                                       m_nhentai.error = err;
                                       emit loadingChanged();
                                       emit errorChanged();
                                       return;
                                   }
                                   m_nhentai.currentPage = res.currentPage;
                                   m_nhentai.hasMore = res.hasMore;
                                   const auto items = postProcess(res.galleries, true, false);
                                   if (reset) m_nhentaiModel.setItems(items);
                                   else m_nhentaiModel.appendItems(items);
                                   emit loadingChanged();

                                   if (items.isEmpty() && m_nhentai.hasMore && m_nhentai.emptySkips < 3) {
                                       ++m_nhentai.emptySkips;
                                       loadNHentai(false);
                                   }
                               });
}

void BrowseController::reloadHistory() {
    if (!m_history) return;
    auto list = m_history->getPage(0, 200);
    m_historyModel.setItems(postProcess(list, false, false));
}

void BrowseController::reloadAlreadyRead() {
    if (!m_alreadyRead) return;
    auto list = m_alreadyRead->entries();
    for (auto& g : list) {
        g.isAlreadyRead = true;
        if (m_readProgress) g.readProgress = m_readProgress->getProgress(g.gid);
    }
    m_alreadyReadModel.setItems(list);
}

void BrowseController::toggleAlreadyRead(const QVariantMap& galleryMap) {
    if (!m_alreadyRead) return;
    Gallery g = Gallery::fromJson(QJsonObject::fromVariantMap(galleryMap));
    if (g.gid <= 0) return;
    const bool nowRead = m_alreadyRead->toggleRead(g);
    updateAllModelsForAlreadyRead(g.gid, nowRead);
    emit toastMessage(nowRead ? QStringLiteral("Marcado como já lido (oculto nas 3 fontes)")
                              : QStringLiteral("Removido de já lidos"));
}

void BrowseController::toggleLocalFavorite(const QVariantMap& galleryMap) {
    if (!m_localFavs) return;
    Gallery g = Gallery::fromJson(QJsonObject::fromVariantMap(galleryMap));
    if (g.gid <= 0) return;
    const bool nowFav = m_localFavs->toggle(g);
    for (GalleryListModel* m : {&m_xlecxModel, &m_nhentaiModel, &m_favoritesModel, &m_historyModel}) {
        m->updateFavorite(g.gid, nowFav, 0);
    }
    emit toastMessage(nowFav ? QStringLiteral("Adicionado aos Favoritos Locais")
                             : QStringLiteral("Removido dos Favoritos Locais"));
}

void BrowseController::bookmarkWatched(const QVariantMap& galleryMap) {
    if (!m_watchedProgress) return;
    const qint64 gid = galleryMap.value(QStringLiteral("gid")).toLongLong();
    const QString title = galleryMap.value(QStringLiteral("title")).toString();
    const QString cover = galleryMap.value(QStringLiteral("coverUrl")).toString();
    if (gid <= 0) return;
    m_watchedProgress->addBookmark(gid, title, cover);
    emit toastMessage(QStringLiteral("Posição marcada em Acompanhados"));
}

} // namespace acervo
