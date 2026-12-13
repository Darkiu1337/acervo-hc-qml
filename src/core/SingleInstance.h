#pragma once

#include <QLocalServer>
#include <QLockFile>
#include <QObject>
#include <QString>
#include <memory>

namespace acervo {

class SingleInstance : public QObject {
    Q_OBJECT
public:
    explicit SingleInstance(const QString& serverName, QObject* parent = nullptr);
    ~SingleInstance() override;

    // Returns true if another instance was already running and received the message.
    bool sendToExisting(const QString& payload, int timeoutMs = 600);
    bool listen();

signals:
    void messageReceived(const QString& payload);

private slots:
    void handleNewConnection();

private:
    QString m_serverName;
    QLocalServer* m_server = nullptr;
    std::unique_ptr<QLockFile> m_lockFile;
};

} // namespace acervo
