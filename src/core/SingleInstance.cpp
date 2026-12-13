#include "SingleInstance.h"

#include <QDir>
#include <QFileInfo>
#include <QLocalSocket>
#include <QTimer>

namespace acervo {

SingleInstance::SingleInstance(const QString& serverName, QObject* parent)
    : QObject(parent), m_serverName(serverName) {}

SingleInstance::~SingleInstance() {
    if (m_server) {
        m_server->close();
    }
    if (m_lockFile) {
        m_lockFile->unlock();
    }
}

bool SingleInstance::sendToExisting(const QString& payload, int timeoutMs) {
    QLocalSocket socket;
    socket.connectToServer(m_serverName);
    if (!socket.waitForConnected(timeoutMs)) {
        return false;
    }
    QByteArray data = payload.toUtf8();
    data.append('\n');
    socket.write(data);
    socket.flush();
    const bool written = socket.waitForBytesWritten(timeoutMs);
    socket.disconnectFromServer();
    return written;
}

bool SingleInstance::listen() {
    if (m_server) {
        return true;
    }

    const QString lockPath = QDir::isAbsolutePath(m_serverName)
                                 ? (m_serverName + QStringLiteral(".lock"))
                                 : QDir(QDir::tempPath()).filePath(m_serverName + QStringLiteral(".lock"));
    if (QDir::isAbsolutePath(m_serverName)) {
        QDir().mkpath(QFileInfo(m_serverName).absolutePath());
    }
    m_lockFile = std::make_unique<QLockFile>(lockPath);
    m_lockFile->setStaleLockTime(0);
    if (!m_lockFile->tryLock(100)) {
        return false;
    }

    QLocalServer::removeServer(m_serverName);
    m_server = new QLocalServer(this);
    m_server->setSocketOptions(QLocalServer::UserAccessOption);
    connect(m_server, &QLocalServer::newConnection, this, &SingleInstance::handleNewConnection);
    return m_server->listen(m_serverName);
}

void SingleInstance::handleNewConnection() {
    while (QLocalSocket* client = m_server->nextPendingConnection()) {
        auto buf = std::make_shared<QByteArray>();
        auto done = std::make_shared<bool>(false);
        auto* timer = new QTimer(client);
        timer->setSingleShot(true);
        timer->setInterval(2000);
        connect(timer, &QTimer::timeout, client, [client, done]() {
            if (!*done) {
                *done = true;
                client->disconnectFromServer();
            }
        });
        timer->start();

        connect(client, &QLocalSocket::readyRead, this, [this, client, buf, done]() {
            if (*done) return;
            buf->append(client->readAll());
            if (buf->size() > 8192) {
                *done = true;
                client->disconnectFromServer();
                return;
            }
            const int nl = buf->indexOf('\n');
            if (nl < 0) return;
            *done = true;
            const QString msg = QString::fromUtf8(buf->left(nl)).trimmed();
            if (!msg.isEmpty()) {
                emit messageReceived(msg);
            }
            client->disconnectFromServer();
        });
        connect(client, &QLocalSocket::disconnected, client, &QLocalSocket::deleteLater);
    }
}

} // namespace acervo
