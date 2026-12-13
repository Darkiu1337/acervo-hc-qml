#pragma once

#include "../models/GalleryTypes.h"
#include "EHParser.h"
#include <QObject>
#include <QString>
#include <functional>

namespace acervo {

class NetworkClient;
class SettingsManager;
class CookieJar;

class EHClient : public QObject {
    Q_OBJECT
public:
    explicit EHClient(NetworkClient* net, SettingsManager* settings, CookieJar* cookies, QObject* parent = nullptr);

    bool isEx() const;
    QString baseUrl() const;
    QString apiUrl() const;

    void fetchGalleryList(const SearchConfig& config, const QString& nextGid, const QString& prevGid,
                          const QString& seekDate,
                          std::function<void(GalleryPageResult, QString error)> cb);
    void fetchPopular(std::function<void(GalleryPageResult, QString error)> cb);
    void fetchRanklist(int tl, int page, std::function<void(GalleryPageResult, QString error)> cb);
    void fetchFavorites(int favCat, const QString& keyword, const QString& nextGid, const QString& seekDate,
                        std::function<void(GalleryPageResult, QString error)> cb);
    void setFavoriteSortOrder(const QString& orderCode, std::function<void(bool ok, QString error)> cb);
    void fetchWatched(const SearchConfig& config, const QString& nextGid, const QString& seekDate,
                      std::function<void(GalleryPageResult, QString error)> cb);

    void fetchDetail(const QString& galleryUrl, int thumbPage, bool showAllComments, bool bypassCache,
                     std::function<void(std::optional<GalleryDetail>, QString error)> cb);
    void fetchImagePage(const QString& imagePageUrl, const QString& reloadKey, bool bypassCache,
                        std::function<void(EHImagePageInfo, QString error)> cb);
    void fetchGalleryMetadata(const QList<QPair<qint64, QString>>& gidTokens,
                              std::function<void(QList<Gallery>, QString error)> cb);

    // Interactive actions
    void rateGallery(qint64 gid, const QString& token, const QString& apiKey, int ratingHalfStars,
                     std::function<void(bool ok, double newAvg, int newCount, QString error)> cb);
    void addFavorite(qint64 gid, const QString& token, int favCat, const QString& note,
                     std::function<void(bool ok, QString error)> cb);
    void removeFavorite(qint64 gid, const QString& token,
                        std::function<void(bool ok, QString error)> cb);
    void fetchFavoritePopup(qint64 gid, const QString& token,
                            std::function<void(EHFavoritePopupInfo, QString error)> cb);
    void postComment(const QString& galleryUrl, const QString& content,
                     std::function<void(bool ok, QString error)> cb);
    void voteComment(qint64 gid, const QString& token, const QString& apiKey, qint64 commentId, int vote,
                     std::function<void(bool ok, int newScore, QString error)> cb);
    void voteTag(qint64 gid, const QString& token, const QString& apiKey, const QString& tagRaw, int vote,
                 std::function<void(bool ok, QString error)> cb);

    // Torrents, Archives, H@H
    void fetchTorrents(qint64 gid, const QString& token,
                       std::function<void(QList<GalleryTorrent>, QString error)> cb);
    void fetchArchiveInfo(const QString& archivePageUrl,
                          std::function<void(GalleryArchiveInfo, QString error)> cb);
    void unlockArchive(const QString& archivePageUrl, bool isOriginal,
                       std::function<void(QString continueUrl, QString error)> cb);
    void resolveArchiveDownloadUrl(const QString& continueUrl,
                                   std::function<void(QString downloadUrl, QString error)> cb);
    void requestHathDownload(const QString& archivePageUrl, const QString& resolution,
                             std::function<void(bool ok, QString message)> cb);

    // Account / Profile / Image Limit / Igneous refresh
    void fetchProfile(std::function<void(EHProfileInfo, QString error)> cb);
    void fetchImageLimit(std::function<void(EHImageLimitInfo, QString error)> cb);
    void resetImageLimit(std::function<void(bool ok, QString error)> cb);
    void refreshIgneous(std::function<void(bool ok, QString error)> cb);
    void loginWithPassword(const QString& username, const QString& password,
                           std::function<void(bool ok, QString error)> cb);

private:
    void fetchDetailInternal(const QString& galleryUrl, int thumbPage, bool showAllComments,
                             bool bypassCache, bool allowExFallback,
                             std::function<void(std::optional<GalleryDetail>, QString error)> cb);
    QUrl buildSearchUrl(const QString& basePath, const SearchConfig& cfg,
                        const QString& nextGid, const QString& prevGid, const QString& seekDate) const;

    NetworkClient* m_net = nullptr;
    SettingsManager* m_settings = nullptr;
    CookieJar* m_cookies = nullptr;
};

} // namespace acervo
