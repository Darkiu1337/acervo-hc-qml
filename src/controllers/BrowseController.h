#pragma once

#include "../models/GalleryListModel.h"
#include "../models/GalleryTypes.h"
#include <QObject>
#include <QVariantList>
#include <QVariantMap>

namespace acervo {

class SettingsManager;
class EHClient;
class XlecxClient;
class NHentaiClient;
class AlreadyReadService;
class ReadProgressService;
class WatchedProgressService;
class HistoryService;
class LocalFavoriteService;
class QuickSearchService;
class BlockRuleService;
class TagTranslationService;
class DownloadService;

class BrowseController : public QObject {
    Q_OBJECT
    Q_PROPERTY(GalleryListModel* homeModel READ homeModel CONSTANT)
    Q_PROPERTY(GalleryListModel* popularModel READ popularModel CONSTANT)
    Q_PROPERTY(GalleryListModel* ranklistModel READ ranklistModel CONSTANT)
    Q_PROPERTY(GalleryListModel* favoritesModel READ favoritesModel CONSTANT)
    Q_PROPERTY(GalleryListModel* watchedModel READ watchedModel CONSTANT)
    Q_PROPERTY(GalleryListModel* searchModel READ searchModel CONSTANT)
    Q_PROPERTY(GalleryListModel* xlecxModel READ xlecxModel CONSTANT)
    Q_PROPERTY(GalleryListModel* nhentaiModel READ nhentaiModel CONSTANT)
    Q_PROPERTY(GalleryListModel* historyModel READ historyModel CONSTANT)
    Q_PROPERTY(GalleryListModel* alreadyReadModel READ alreadyReadModel CONSTANT)

    Q_PROPERTY(bool homeLoading READ homeLoading NOTIFY loadingChanged)
    Q_PROPERTY(bool popularLoading READ popularLoading NOTIFY loadingChanged)
    Q_PROPERTY(bool ranklistLoading READ ranklistLoading NOTIFY loadingChanged)
    Q_PROPERTY(bool favoritesLoading READ favoritesLoading NOTIFY loadingChanged)
    Q_PROPERTY(bool watchedLoading READ watchedLoading NOTIFY loadingChanged)
    Q_PROPERTY(bool searchLoading READ searchLoading NOTIFY loadingChanged)
    Q_PROPERTY(bool xlecxLoading READ xlecxLoading NOTIFY loadingChanged)
    Q_PROPERTY(bool nhentaiLoading READ nhentaiLoading NOTIFY loadingChanged)

    Q_PROPERTY(QString homeError READ homeError NOTIFY errorChanged)
    Q_PROPERTY(QString popularError READ popularError NOTIFY errorChanged)
    Q_PROPERTY(QString ranklistError READ ranklistError NOTIFY errorChanged)
    Q_PROPERTY(QString favoritesError READ favoritesError NOTIFY errorChanged)
    Q_PROPERTY(QString watchedError READ watchedError NOTIFY errorChanged)
    Q_PROPERTY(QString searchError READ searchError NOTIFY errorChanged)
    Q_PROPERTY(QString xlecxError READ xlecxError NOTIFY errorChanged)
    Q_PROPERTY(QString nhentaiError READ nhentaiError NOTIFY errorChanged)

    Q_PROPERTY(int ranklistTl READ ranklistTl WRITE setRanklistTl NOTIFY filterChanged)
    Q_PROPERTY(QString favoriteMode READ favoriteMode WRITE setFavoriteMode NOTIFY filterChanged)
    Q_PROPERTY(int favoriteSlot READ favoriteSlot WRITE setFavoriteSlot NOTIFY filterChanged)

    // Multi-tab search
    Q_PROPERTY(QVariantList searchTabs READ searchTabsVariant NOTIFY searchTabsChanged)
    Q_PROPERTY(int activeSearchTab READ activeSearchTab WRITE setActiveSearchTab NOTIFY searchTabsChanged)
    Q_PROPERTY(QString searchTotalText READ searchTotalText NOTIFY searchTabsChanged)

    // Xlecx state
    Q_PROPERTY(QVariantMap xlecxFilter READ xlecxFilterVariant NOTIFY filterChanged)
    Q_PROPERTY(QVariantList xlecxCategories READ xlecxCategoriesVariant CONSTANT)
    Q_PROPERTY(QVariantList xlecxTags READ xlecxTagsVariant NOTIFY xlecxTagsChanged)

    // nhentai state
    Q_PROPERTY(QString nhentaiQuery READ nhentaiQuery WRITE setNhentaiQuery NOTIFY filterChanged)
    Q_PROPERTY(QString nhentaiSort READ nhentaiSort WRITE setNhentaiSort NOTIFY filterChanged)
    Q_PROPERTY(QString nhentaiLanguage READ nhentaiLanguage WRITE setNhentaiLanguage NOTIFY filterChanged)

    // Client filter state (Popular / Ranklist)
    Q_PROPERTY(QVariantMap popularClientFilter READ popularClientFilterVariant NOTIFY filterChanged)
    Q_PROPERTY(QVariantMap ranklistClientFilter READ ranklistClientFilterVariant NOTIFY filterChanged)
    Q_PROPERTY(QVariantMap homeSearchConfig READ homeSearchConfigVariant NOTIFY filterChanged)

public:
    explicit BrowseController(SettingsManager* settings, EHClient* eh, XlecxClient* xlecx, NHentaiClient* nh,
                              AlreadyReadService* alreadyRead, ReadProgressService* readProgress,
                              WatchedProgressService* watchedProgress, HistoryService* history,
                              LocalFavoriteService* localFavs, QuickSearchService* quickSearch,
                              BlockRuleService* blockRules, TagTranslationService* tagTrans,
                              DownloadService* downloads, QObject* parent = nullptr);

    GalleryListModel* homeModel() { return &m_homeModel; }
    GalleryListModel* popularModel() { return &m_popularModel; }
    GalleryListModel* ranklistModel() { return &m_ranklistModel; }
    GalleryListModel* favoritesModel() { return &m_favoritesModel; }
    GalleryListModel* watchedModel() { return &m_watchedModel; }
    GalleryListModel* searchModel() { return &m_searchModel; }
    GalleryListModel* xlecxModel() { return &m_xlecxModel; }
    GalleryListModel* nhentaiModel() { return &m_nhentaiModel; }
    GalleryListModel* historyModel() { return &m_historyModel; }
    GalleryListModel* alreadyReadModel() { return &m_alreadyReadModel; }

    bool homeLoading() const { return m_home.loading; }
    bool popularLoading() const { return m_popular.loading; }
    bool ranklistLoading() const { return m_ranklist.loading; }
    bool favoritesLoading() const { return m_favorites.loading; }
    bool watchedLoading() const { return m_watched.loading; }
    bool searchLoading() const;
    bool xlecxLoading() const { return m_xlecx.loading; }
    bool nhentaiLoading() const { return m_nhentai.loading; }

    QString homeError() const { return m_home.error; }
    QString popularError() const { return m_popular.error; }
    QString ranklistError() const { return m_ranklist.error; }
    QString favoritesError() const { return m_favorites.error; }
    QString watchedError() const { return m_watched.error; }
    QString searchError() const;
    QString xlecxError() const { return m_xlecx.error; }
    QString nhentaiError() const { return m_nhentai.error; }

    int ranklistTl() const { return m_ranklistTl; }
    void setRanklistTl(int tl);
    QString favoriteMode() const { return m_favoriteMode; }
    void setFavoriteMode(const QString& m);
    int favoriteSlot() const { return m_favoriteSlot; }
    void setFavoriteSlot(int s);

    QVariantList searchTabsVariant() const;
    int activeSearchTab() const { return m_activeSearchTab; }
    void setActiveSearchTab(int idx);
    QString searchTotalText() const;

    QVariantMap xlecxFilterVariant() const { return m_xlecxFilter.toVariantMap(); }
    QVariantList xlecxCategoriesVariant() const;
    QVariantList xlecxTagsVariant() const { return m_xlecxTags; }

    QString nhentaiQuery() const { return m_nhQuery; }
    void setNhentaiQuery(const QString& q);
    QString nhentaiSort() const { return m_nhSort; }
    void setNhentaiSort(const QString& s);
    QString nhentaiLanguage() const { return m_nhLanguage; }
    void setNhentaiLanguage(const QString& l);

    QVariantMap popularClientFilterVariant() const { return m_popularFilter.toVariantMap(); }
    QVariantMap ranklistClientFilterVariant() const { return m_ranklistFilter.toVariantMap(); }
    QVariantMap homeSearchConfigVariant() const { return m_homeConfig.toVariantMap(); }

    Q_INVOKABLE void ensureTabLoaded(const QString& tab);
    Q_INVOKABLE void refreshCurrentFeed(const QString& tab);

    // Home / Popular / Ranklist / Favorites / Watched
    Q_INVOKABLE void loadHome(bool reset = true, const QString& seekDate = QString());
    Q_INVOKABLE void setHomeSearchConfig(const QVariantMap& cfg);
    Q_INVOKABLE void loadPopular();
    Q_INVOKABLE void setPopularClientFilter(const QVariantMap& filter);
    Q_INVOKABLE void loadRanklist(bool reset = true, int jumpPage = -1);
    Q_INVOKABLE void setRanklistClientFilter(const QVariantMap& filter);
    Q_INVOKABLE void loadFavorites(bool reset = true, const QString& keyword = QString(), const QString& seekDate = QString());
    Q_INVOKABLE void setFavoriteSortOrder(const QString& code);
    Q_INVOKABLE void loadWatched(bool reset = true, const QString& seekDate = QString(), qint64 jumpGid = 0);
    Q_INVOKABLE void markWatchedVisibleSeen(const QVariantList& gids);

    // Multi-tab EH Search
    Q_INVOKABLE void newSearchTab(const QString& keyword = QString(), const QVariantMap& cfg = {});
    Q_INVOKABLE void closeSearchTab(int index);
    Q_INVOKABLE void runSearch(const QString& keyword, const QVariantMap& cfg = {}, bool reset = true, const QString& seekDate = QString());
    Q_INVOKABLE void loadMoreSearch();

    // Xlecx
    Q_INVOKABLE void loadXlecx(bool reset = true);
    Q_INVOKABLE void setXlecxFilter(const QVariantMap& filter);
    Q_INVOKABLE void setXlecxSort(const QString& sortKey);
    Q_INVOKABLE void searchXlecx(const QString& keyword);
    Q_INVOKABLE void loadXlecxTagCatalog(bool force = false);

    // nhentai
    Q_INVOKABLE void loadNHentai(bool reset = true);
    Q_INVOKABLE bool submitNHentaiSearch(const QString& input); // returns true if jumped directly to #code

    // Local lists
    Q_INVOKABLE void reloadHistory();
    Q_INVOKABLE void reloadAlreadyRead();

    // Card quick actions
    Q_INVOKABLE void toggleAlreadyRead(const QVariantMap& galleryMap);
    Q_INVOKABLE void toggleLocalFavorite(const QVariantMap& galleryMap);
    Q_INVOKABLE void bookmarkWatched(const QVariantMap& galleryMap);

signals:
    void loadingChanged();
    void errorChanged();
    void filterChanged();
    void searchTabsChanged();
    void xlecxTagsChanged();
    void toastMessage(const QString& msg);
    void directOpenUrlRequested(const QString& url);
    void switchTabRequested(const QString& tab);

private:
    struct FeedState {
        bool loaded = false;
        bool loading = false;
        bool hasMore = true;
        QString nextGid;
        int currentPage = 0;
        QString error;
        int emptySkips = 0;
        quint64 requestGen = 0;
    };

    struct SearchTabState {
        quint64 id = 0;
        QString title = QStringLiteral("Busca");
        SearchConfig config;
        QList<Gallery> items;
        FeedState feed;
        QString totalText;
    };

    QList<Gallery> postProcess(QList<Gallery> raw, bool hideAlreadyRead, bool applyWatchedDim,
                               const ClientFilter* clientFilter = nullptr);
    void updateAllModelsForAlreadyRead(qint64 gid, bool read);
    void updateAllModelsForProgress(qint64 gid, int prog);
    void updateAllModelsForDownload(qint64 gid, bool done);

    SettingsManager* m_settings = nullptr;
    EHClient* m_eh = nullptr;
    XlecxClient* m_xlecxClient = nullptr;
    NHentaiClient* m_nhClient = nullptr;
    AlreadyReadService* m_alreadyRead = nullptr;
    ReadProgressService* m_readProgress = nullptr;
    WatchedProgressService* m_watchedProgress = nullptr;
    HistoryService* m_history = nullptr;
    LocalFavoriteService* m_localFavs = nullptr;
    QuickSearchService* m_quickSearch = nullptr;
    BlockRuleService* m_blockRules = nullptr;
    TagTranslationService* m_tagTrans = nullptr;
    DownloadService* m_downloads = nullptr;

    GalleryListModel m_homeModel;
    GalleryListModel m_popularModel;
    GalleryListModel m_ranklistModel;
    GalleryListModel m_favoritesModel;
    GalleryListModel m_watchedModel;
    GalleryListModel m_searchModel;
    GalleryListModel m_xlecxModel;
    GalleryListModel m_nhentaiModel;
    GalleryListModel m_historyModel;
    GalleryListModel m_alreadyReadModel;

    FeedState m_home;
    FeedState m_popular;
    FeedState m_ranklist;
    FeedState m_favorites;
    FeedState m_watched;
    FeedState m_xlecx;
    FeedState m_nhentai;

    SearchConfig m_homeConfig;
    QList<Gallery> m_popularRaw;
    ClientFilter m_popularFilter;
    QList<Gallery> m_ranklistRaw;
    ClientFilter m_ranklistFilter;
    int m_ranklistTl = 15; // 15=day, 13=month, 12=year, 11=allTime

    QString m_favoriteMode = QStringLiteral("eh"); // "eh" or "local"
    int m_favoriteSlot = -1;
    QString m_favoriteKeyword;

    QList<SearchTabState> m_searchTabs;
    int m_activeSearchTab = 0;
    quint64 m_nextSearchTabId = 1;

    XlecxFilter m_xlecxFilter;
    QVariantList m_xlecxTags;

    QString m_nhQuery;
    QString m_nhSort = QStringLiteral("date");
    QString m_nhLanguage = QStringLiteral("all");
};

} // namespace acervo
