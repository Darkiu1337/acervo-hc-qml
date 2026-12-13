#include "ArchiveBotClient.h"
#include "../core/SettingsManager.h"
#include "NetworkClient.h"

#include <QJsonDocument>
#include <QJsonObject>

namespace acervo {

ArchiveBotClient::ArchiveBotClient(NetworkClient* net, SettingsManager* settings, QObject* parent)
    : QObject(parent), m_net(net), m_settings(settings) {}

bool ArchiveBotClient::isArchiveAtHome() const {
    return m_settings && m_settings->archiveBotType() == QLatin1String("archiveAtHome");
}

QString ArchiveBotClient::baseUrl() const {
    QString addr = m_settings ? m_settings->archiveBotAddress().trimmed() : QString();
    while (addr.endsWith(QLatin1Char('/'))) addr.chop(1);
    if (addr.isEmpty()) {
        return isArchiveAtHome() ? QStringLiteral("https://api.archive-at-home.org/jhentai")
                                 : QStringLiteral("https://ehbot-api.ntr.you");
    }
    return addr;
}

QString ArchiveBotClient::apiKey() const {
    return m_settings ? m_settings->archiveBotApiKey().trimmed() : QString();
}

void ArchiveBotClient::checkBalance(std::function<void(bool, int, QString)> cb) {
    if (apiKey().isEmpty()) {
        cb(false, 0, QStringLiteral("Configure a API Key do Archive Bot nas configurações"));
        return;
    }
    if (isArchiveAtHome()) {
        RequestOptions opts;
        opts.headers = {
            {QStringLiteral("Authorization"), QStringLiteral("Bearer ") + apiKey()},
            {QStringLiteral("X-Client"), QStringLiteral("app/jhentai")},
        };
        m_net->get(QUrl(baseUrl() + QStringLiteral("/api/v1/me/balance")), opts, [cb = std::move(cb)](HttpResponse resp) {
            if (!resp.ok()) { cb(false, 0, resp.errorString); return; }
            const auto o = QJsonDocument::fromJson(resp.body).object();
            if (o.value(QStringLiteral("code")).toInt(-1) != 0) {
                cb(false, 0, o.value(QStringLiteral("msg")).toString(QStringLiteral("Erro")));
                return;
            }
            cb(true, o.value(QStringLiteral("data")).toObject().value(QStringLiteral("balance")).toInt(), {});
        });
    } else {
        QJsonObject body{{QStringLiteral("apikey"), apiKey()}};
        m_net->postJson(QUrl(baseUrl() + QStringLiteral("/balance")),
                        QJsonDocument(body).toJson(QJsonDocument::Compact), {},
                        [cb = std::move(cb)](HttpResponse resp) {
                            if (!resp.ok()) { cb(false, 0, resp.errorString); return; }
                            const auto o = QJsonDocument::fromJson(resp.body).object();
                            if (o.value(QStringLiteral("code")).toInt(-1) != 0) {
                                cb(false, 0, o.value(QStringLiteral("msg")).toString(QStringLiteral("Erro")));
                                return;
                            }
                            cb(true, o.value(QStringLiteral("data")).toObject().value(QStringLiteral("current_GP")).toInt(), {});
                        });
    }
}

void ArchiveBotClient::checkIn(std::function<void(bool, int, int, QString)> cb) {
    if (apiKey().isEmpty()) {
        cb(false, 0, 0, QStringLiteral("Configure a API Key do Archive Bot nas configurações"));
        return;
    }
    if (isArchiveAtHome()) {
        RequestOptions opts;
        opts.headers = {
            {QStringLiteral("Authorization"), QStringLiteral("Bearer ") + apiKey()},
            {QStringLiteral("X-Client"), QStringLiteral("app/jhentai")},
        };
        m_net->postJson(QUrl(baseUrl() + QStringLiteral("/api/v1/me/checkin")), "{}", opts,
                        [cb = std::move(cb)](HttpResponse resp) {
                            if (!resp.ok()) { cb(false, 0, 0, resp.errorString); return; }
                            const auto o = QJsonDocument::fromJson(resp.body).object();
                            if (o.value(QStringLiteral("code")).toInt(-1) != 0) {
                                cb(false, 0, 0, o.value(QStringLiteral("msg")).toString(QStringLiteral("Erro")));
                                return;
                            }
                            const auto d = o.value(QStringLiteral("data")).toObject();
                            cb(true, d.value(QStringLiteral("reward")).toInt(), d.value(QStringLiteral("balance")).toInt(), {});
                        });
    } else {
        QJsonObject body{{QStringLiteral("apikey"), apiKey()}};
        m_net->postJson(QUrl(baseUrl() + QStringLiteral("/checkin")),
                        QJsonDocument(body).toJson(QJsonDocument::Compact), {},
                        [cb = std::move(cb)](HttpResponse resp) {
                            if (!resp.ok()) { cb(false, 0, 0, resp.errorString); return; }
                            const auto o = QJsonDocument::fromJson(resp.body).object();
                            if (o.value(QStringLiteral("code")).toInt(-1) != 0) {
                                cb(false, 0, 0, o.value(QStringLiteral("msg")).toString(QStringLiteral("Erro")));
                                return;
                            }
                            const auto d = o.value(QStringLiteral("data")).toObject();
                            cb(true, d.value(QStringLiteral("get_GP")).toInt(), d.value(QStringLiteral("current_GP")).toInt(), {});
                        });
    }
}

void ArchiveBotClient::resolveArchive(qint64 gid, const QString& token, bool forceResolve, bool isOriginal,
                                      std::function<void(bool, QString, QString)> cb) {
    if (apiKey().isEmpty()) {
        cb(false, {}, QStringLiteral("API Key do Archive Bot não configurada"));
        return;
    }

    auto normalizeArchiveUrl = [isOriginal](QString url) {
        if (!isOriginal && url.endsWith(QStringLiteral("/2"))) {
            url.chop(2);
            url += QStringLiteral("/3");
        }
        return url;
    };

    if (isArchiveAtHome()) {
        RequestOptions opts;
        opts.headers = {
            {QStringLiteral("Authorization"), QStringLiteral("Bearer ") + apiKey()},
            {QStringLiteral("X-Client"), QStringLiteral("app/jhentai")},
        };
        QJsonObject body{
            {QStringLiteral("gallery_id"), QString::number(gid)},
            {QStringLiteral("gallery_key"), token},
            {QStringLiteral("force"), forceResolve},
        };
        m_net->postJson(QUrl(baseUrl() + QStringLiteral("/api/v1/parse")),
                        QJsonDocument(body).toJson(QJsonDocument::Compact), opts,
                        [normalizeArchiveUrl, cb = std::move(cb)](HttpResponse resp) {
                            if (!resp.ok()) { cb(false, {}, resp.errorString); return; }
                            const auto o = QJsonDocument::fromJson(resp.body).object();
                            if (o.value(QStringLiteral("code")).toInt(-1) != 0) {
                                cb(false, {}, o.value(QStringLiteral("msg")).toString(QStringLiteral("Falha no Bot")));
                                return;
                            }
                            cb(true, normalizeArchiveUrl(o.value(QStringLiteral("data")).toObject().value(QStringLiteral("archive_url")).toString()), {});
                        });
    } else {
        QJsonObject body{
            {QStringLiteral("apikey"), apiKey()},
            {QStringLiteral("gid"), gid},
            {QStringLiteral("token"), token},
            {QStringLiteral("force_resolve"), forceResolve},
        };
        m_net->postJson(QUrl(baseUrl() + QStringLiteral("/resolve")),
                        QJsonDocument(body).toJson(QJsonDocument::Compact), {},
                        [normalizeArchiveUrl, cb = std::move(cb)](HttpResponse resp) {
                            if (!resp.ok()) { cb(false, {}, resp.errorString); return; }
                            const auto o = QJsonDocument::fromJson(resp.body).object();
                            if (o.value(QStringLiteral("code")).toInt(-1) != 0) {
                                cb(false, {}, o.value(QStringLiteral("msg")).toString(QStringLiteral("Falha no Bot")));
                                return;
                            }
                            cb(true, normalizeArchiveUrl(o.value(QStringLiteral("data")).toObject().value(QStringLiteral("archive_url")).toString()), {});
                        });
    }
}

} // namespace acervo
