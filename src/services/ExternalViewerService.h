#pragma once

#include "../models/GalleryTypes.h"
#include <QNetworkReply>
#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariantList>

namespace acervo {

class SettingsManager;
class NetworkClient;
class EHClient;

class ExternalViewerService : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool busy READ isBusy NOTIFY progressChanged)
    Q_PROPERTY(QString stage READ stage NOTIFY progressChanged)
    Q_PROPERTY(int donePages READ donePages NOTIFY progressChanged)
    Q_PROPERTY(int totalPages READ totalPages NOTIFY progressChanged)
public:
    explicit ExternalViewerService(SettingsManager* settings, NetworkClient* net, EHClient* eh, QObject* parent = nullptr);

    bool isBusy() const { return m_busy; }
    QString stage() const { return m_stage; }
    int donePages() const { return m_donePages; }
    int totalPages() const { return m_totalPages; }

    Q_INVOKABLE QVariantList scanInstalledViewers() const;
    Q_INVOKABLE bool openLocalFile(const QString& filePath);
    void openOnlineGallery(qint64 gid, GallerySource source, const QList<GalleryThumbnail>& pages, int startIndex);
    Q_INVOKABLE void cancel();
    void cleanupOrphanTempDirs();

signals:
    void progressChanged();
    void toastMessage(const QString& msg);

private:
    QStringList buildArgs(const QString& viewerPath, const QString& targetPath) const;
    bool launchProcess(const QString& viewerPath, const QString& targetPath, const QString& cleanupDir);
    void downloadNextOnlinePage();

    SettingsManager* m_settings = nullptr;
    NetworkClient* m_net = nullptr;
    EHClient* m_eh = nullptr;

    bool m_busy = false;
    bool m_cancelled = false;
    quint64 m_generation = 0;
    QPointer<QNetworkReply> m_activeReply;
    QString m_stage;
    int m_donePages = 0;
    int m_totalPages = 0;
    QString m_sessionDir;
    QString m_firstFilePath;
    bool m_viewerLaunched = false;
    bool m_streamMode = false;
    GallerySource m_currentSource = GallerySource::EH;
    QList<QPair<int, GalleryThumbnail>> m_pendingOrder;
    QTimer m_orphanTimer;
};

} // namespace acervo
