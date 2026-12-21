#pragma once

#include <QHash>
#include <QImage>
#include <QList>
#include <QObject>
#include <QProcess>
#include <QString>
#include <QTimer>
#include <QVariantList>
#include <atomic>
#include <functional>

namespace acervo {

class SettingsManager;
class NetworkClient;

struct NeuralModelSpec {
    int index = 0;
    QString id;
    QString label;
    QString engine; // "realcugan" or "upscayl"
    QString folderName;
    int maxScale = 2;
    bool supportsDenoise = false;
    QString sizeHint;
};

class NeuralUpscaleService : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList models READ modelsVariant NOTIFY stateChanged)
    Q_PROPERTY(QVariantList gpus READ gpusVariant NOTIFY stateChanged)
    Q_PROPERTY(int downloadingModelIndex READ downloadingModelIndex NOTIFY stateChanged)
    Q_PROPERTY(double downloadProgress READ downloadProgress NOTIFY stateChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY stateChanged)
    Q_PROPERTY(bool busy READ isBusy NOTIFY stateChanged)

public:
    explicit NeuralUpscaleService(SettingsManager* settings, NetworkClient* net, QObject* parent = nullptr);
    ~NeuralUpscaleService() override;

    static QList<NeuralModelSpec> allModels();
    static int computeEffectiveScale(int modelIndex, int settingScale, int srcWidth, int srcHeight);

    QVariantList modelsVariant() const;
    QVariantList gpusVariant() const { return m_gpus; }
    int downloadingModelIndex() const { return m_downloadingModelIndex; }
    double downloadProgress() const { return m_downloadProgress; }
    QString statusText() const { return m_statusText; }
    bool isBusy() const { return m_runningProcess != nullptr; }

    Q_INVOKABLE bool isModelInstalled(int modelIndex) const;
    Q_INVOKABLE void downloadModel(int modelIndex);
    Q_INVOKABLE void deleteModel(int modelIndex);
    Q_INVOKABLE void refreshGpus();
    Q_INVOKABLE void clearDiskCache();

    // Reader integration
    void setSessionGeneration(int gen);
    void setFocusPage(int pageIndex);
    void enqueuePage(int generation, int pageIndex, const QString& sourceKey,
                     const QString& localInputPath, const QImage& fallbackImage,
                     std::function<void(const QString& upscaledFilePath)> onReady);
    QString cachedUpscaledPath(const QString& sourceKey, int srcW, int srcH) const;
    void cancelAllJobs();

signals:
    void stateChanged();
    void toastMessage(const QString& msg);

private:
    struct Job {
        int generation = 0;
        int pageIndex = 0;
        QString sourceKey;
        QString inputPath;
        QImage fallbackImage;
        int width = 0;
        int height = 0;
        std::function<void(const QString&)> onReady;
    };

    QString findEngineExecutable(const QString& engine) const;
    QString findModelDirectory(int modelIndex) const;
    void invalidatePathCaches();
    QString cacheKeyFor(const QString& sourceKey, int modelIdx, int denoise, int scale, int w, int h) const;
    void pruneDiskCache();
    void pumpJobs();
    void startJob(const Job& job);
    int jobScore(int pageIndex) const;

    void ensureEngineInstalled(const QString& engine, std::function<void(bool ok, QString err)> cb);
    void downloadArchiveAndExtract(const QString& url, const QString& targetDir, bool flattenParamBin,
                                   std::function<void(bool ok, QString err)> cb);

    SettingsManager* m_settings = nullptr;
    NetworkClient* m_net = nullptr;

    QVariantList m_gpus;
    int m_downloadingModelIndex = -1;
    double m_downloadProgress = 0.0;
    QString m_statusText;

    int m_generation = 0;
    int m_focusPage = 0;
    QList<Job> m_queue;
    QProcess* m_runningProcess = nullptr;
    int m_runningPageIndex = -1;
    int m_runningGeneration = -1;
    int m_diskWritesSincePrune = 0;
    QTimer m_settleTimer;
    QTimer m_breatherTimer;
    mutable QHash<QString, QString> m_cachedEnginePaths;
    mutable QHash<int, QString> m_cachedModelDirs;
    std::atomic<bool> m_pruning{false};
};

} // namespace acervo
