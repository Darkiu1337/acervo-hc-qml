#pragma once

#include "../models/GalleryTypes.h"
#include <QObject>
#include <QString>
#include <QStringList>
#include <functional>
#include <optional>

namespace acervo {

class NetworkClient;

class NHentaiClient : public QObject {
    Q_OBJECT
public:
    explicit NHentaiClient(NetworkClient* net, QObject* parent = nullptr);

    void fetchGalleries(const QString& query, const QString& sort, const QString& language, int page,
                        std::function<void(GalleryPageResult, QString error)> cb);
    void fetchDetail(qint64 externalId,
                     std::function<void(std::optional<GalleryDetail>, QString error)> cb);
    void fetchRelated(qint64 externalId,
                      std::function<void(QList<Gallery>, QString error)> cb);

    static std::optional<qint64> tryParseDirectCode(const QString& input);
    static QString buildEffectiveQuery(const QString& query, const QString& language, const QString& sort);
    static GalleryPageResult parseSearchJson(const QByteArray& json, int currentPage,
                                             const QStringList& thumbServers);
    static std::optional<GalleryDetail> parseDetailJson(const QByteArray& json,
                                                        const QStringList& imageServers,
                                                        const QStringList& thumbServers);

private:
    void ensureCdnLoaded(std::function<void()> onReady);
    void getJsonWithRetry(const QUrl& url, bool retried, std::function<void(QByteArray body, QString error)> cb);
    static QString resolveHost(const QString& path, const QStringList& hosts, qint64 seed);

    NetworkClient* m_net = nullptr;
    bool m_cdnLoaded = false;
    bool m_cdnLoading = false;
    QList<std::function<void()>> m_cdnWaiters;
    QStringList m_imageServers = {
        QStringLiteral("https://i1.nhentai.net"), QStringLiteral("https://i2.nhentai.net"),
        QStringLiteral("https://i3.nhentai.net"), QStringLiteral("https://i4.nhentai.net"),
    };
    QStringList m_thumbServers = {
        QStringLiteral("https://t1.nhentai.net"), QStringLiteral("https://t2.nhentai.net"),
        QStringLiteral("https://t3.nhentai.net"), QStringLiteral("https://t4.nhentai.net"),
    };
};

} // namespace acervo
