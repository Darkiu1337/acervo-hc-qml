#pragma once

#include "../models/GalleryTypes.h"
#include <QObject>
#include <QStringList>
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
class BlockRuleService;
class TagTranslationService;
class DownloadService;
class ExternalViewerService;
class ReaderController;
class BrowseController;

class DetailController : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool open READ isOpen NOTIFY stateChanged)
    Q_PROPERTY(bool loading READ isLoading NOTIFY stateChanged)
    Q_PROPERTY(QString error READ error NOTIFY stateChanged)
    Q_PROPERTY(QVariantMap detail READ detailVariant NOTIFY detailChanged)
    Q_PROPERTY(QVariantList tagGroups READ tagGroupsVariant NOTIFY detailChanged)
    Q_PROPERTY(QVariantList thumbnails READ thumbnailsVariant NOTIFY detailChanged)
    Q_PROPERTY(QVariantList comments READ commentsVariant NOTIFY detailChanged)
    Q_PROPERTY(QVariantList torrents READ torrentsVariant NOTIFY extraChanged)
    Q_PROPERTY(QVariantMap archiveInfo READ archiveInfoVariant NOTIFY extraChanged)
    Q_PROPERTY(QVariantMap favoritePopup READ favoritePopupVariant NOTIFY extraChanged)
    Q_PROPERTY(bool loadingTorrents READ isLoadingTorrents NOTIFY extraChanged)
    Q_PROPERTY(bool loadingArchive READ isLoadingArchive NOTIFY extraChanged)
    Q_PROPERTY(bool isFavorite READ isFavorite NOTIFY flagsChanged)
    Q_PROPERTY(bool isAlreadyRead READ isAlreadyRead NOTIFY flagsChanged)
    Q_PROPERTY(bool isDownloaded READ isDownloaded NOTIFY flagsChanged)
    Q_PROPERTY(int readProgress READ readProgress NOTIFY flagsChanged)
    Q_PROPERTY(bool multiSelectTags READ multiSelectTags WRITE setMultiSelectTags NOTIFY tagSelectionChanged)
    Q_PROPERTY(QStringList selectedTags READ selectedTags NOTIFY tagSelectionChanged)
    Q_PROPERTY(bool canLoadMoreThumbs READ canLoadMoreThumbs NOTIFY detailChanged)

public:
    explicit DetailController(SettingsManager* settings, EHClient* eh, XlecxClient* xlecx, NHentaiClient* nh,
                              AlreadyReadService* alreadyRead, ReadProgressService* readProgress,
                              WatchedProgressService* watchedProgress, HistoryService* history,
                              LocalFavoriteService* localFavs, BlockRuleService* blockRules,
                              TagTranslationService* tagTrans, DownloadService* downloads,
                              ExternalViewerService* externalViewer, ReaderController* reader,
                              BrowseController* browse, QObject* parent = nullptr);

    bool isOpen() const { return m_open; }
    bool isLoading() const { return m_loading; }
    QString error() const { return m_error; }
    QVariantMap detailVariant() const { return m_detail.toVariantMap(); }
    QVariantList tagGroupsVariant() const;
    QVariantList thumbnailsVariant() const;
    QVariantList commentsVariant() const;
    QVariantList torrentsVariant() const;
    QVariantMap archiveInfoVariant() const { return m_archiveInfo.toVariantMap(); }
    QVariantMap favoritePopupVariant() const { return m_favPopup; }
    bool isLoadingTorrents() const { return m_loadingTorrents; }
    bool isLoadingArchive() const { return m_loadingArchive; }
    bool isFavorite() const;
    bool isAlreadyRead() const;
    bool isDownloaded() const;
    int readProgress() const;
    bool multiSelectTags() const { return m_multiSelectTags; }
    void setMultiSelectTags(bool on);
    QStringList selectedTags() const { return m_selectedTags; }
    bool canLoadMoreThumbs() const { return m_nextThumbPage < m_detail.thumbnailsPageCount; }

    Q_INVOKABLE void openGallery(const QVariantMap& galleryMap, bool fromWatched = false);
    Q_INVOKABLE void openByUrl(const QString& url);
    Q_INVOKABLE void openArchivePreview(qint64 gid);
    Q_INVOKABLE void openLocalPreview(const QString& folderPath, const QString& title);
    Q_INVOKABLE void closeDetail();
    Q_INVOKABLE void refresh();

    Q_INVOKABLE void startReading(int pageIndex = -1);
    Q_INVOKABLE void downloadCurrent(const QString& groupName = QStringLiteral("Default"), bool original = false);
    Q_INVOKABLE void toggleFavoriteQuick();
    Q_INVOKABLE void loadFavoritePopup();
    Q_INVOKABLE void saveEhFavorite(int favSlot, const QString& note);
    Q_INVOKABLE void removeEhFavorite();
    Q_INVOKABLE void toggleAlreadyRead();
    Q_INVOKABLE void rateGallery(int halfStars);
    Q_INVOKABLE void postComment(const QString& text);
    Q_INVOKABLE void voteComment(qint64 commentId, int vote);
    Q_INVOKABLE void voteTag(const QString& rawTag, int vote);
    Q_INVOKABLE void loadMoreThumbnails();
    Q_INVOKABLE void loadTorrents();
    Q_INVOKABLE void loadArchiveInfo();
    Q_INVOKABLE void requestHath(const QString& resolution);
    Q_INVOKABLE void resetReadProgress();
    Q_INVOKABLE void openInExternalViewer();

    // Tag & search integration
    Q_INVOKABLE void toggleTagSelection(const QString& searchToken);
    Q_INVOKABLE void clearTagSelection();
    Q_INVOKABLE void searchTag(const QString& ns, const QString& key);
    Q_INVOKABLE void searchSelectedTags();
    Q_INVOKABLE void searchSimilarOnEh();
    Q_INVOKABLE void searchUploader();

signals:
    void stateChanged();
    void detailChanged();
    void flagsChanged();
    void extraChanged();
    void tagSelectionChanged();
    void toastMessage(const QString& msg);

private:
    void fetchCurrent(bool bypassCache);
    void applyLoadedDetail(GalleryDetail det);

    SettingsManager* m_settings = nullptr;
    EHClient* m_eh = nullptr;
    XlecxClient* m_xlecx = nullptr;
    NHentaiClient* m_nh = nullptr;
    AlreadyReadService* m_alreadyRead = nullptr;
    ReadProgressService* m_readProgress = nullptr;
    WatchedProgressService* m_watchedProgress = nullptr;
    HistoryService* m_history = nullptr;
    LocalFavoriteService* m_localFavs = nullptr;
    BlockRuleService* m_blockRules = nullptr;
    TagTranslationService* m_tagTrans = nullptr;
    DownloadService* m_downloads = nullptr;
    ExternalViewerService* m_externalViewer = nullptr;
    ReaderController* m_reader = nullptr;
    BrowseController* m_browse = nullptr;

    bool m_open = false;
    bool m_loading = false;
    bool m_loadingTorrents = false;
    bool m_loadingArchive = false;
    quint64 m_sessionGen = 0;
    bool m_isLocalArchivePreview = false;
    QString m_localPreviewMode; // "archive" or "local"
    QStringList m_localPreviewFiles;
    QString m_error;
    GalleryDetail m_detail;
    int m_nextThumbPage = 1;
    bool m_loadingMoreThumbs = false;
    QList<GalleryTorrent> m_torrents;
    GalleryArchiveInfo m_archiveInfo;
    QVariantMap m_favPopup;

    bool m_multiSelectTags = false;
    QStringList m_selectedTags;
};

} // namespace acervo
