#pragma once

#include <QObject>
#include <QString>
#include <functional>

namespace acervo {

class NetworkClient;
class SettingsManager;

class ArchiveBotClient : public QObject {
    Q_OBJECT
public:
    explicit ArchiveBotClient(NetworkClient* net, SettingsManager* settings, QObject* parent = nullptr);

    void checkBalance(std::function<void(bool ok, int balance, QString error)> cb);
    void checkIn(std::function<void(bool ok, int reward, int balance, QString error)> cb);
    void resolveArchive(qint64 gid, const QString& token, bool forceResolve, bool isOriginal,
                        std::function<void(bool ok, QString archiveUrl, QString error)> cb);

private:
    bool isArchiveAtHome() const;
    QString baseUrl() const;
    QString apiKey() const;

    NetworkClient* m_net = nullptr;
    SettingsManager* m_settings = nullptr;
};

} // namespace acervo
