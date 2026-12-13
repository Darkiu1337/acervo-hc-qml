#pragma once

#include <QString>

namespace acervo {

class AppPaths {
public:
    static AppPaths& instance();

    void init();

    QString dataDir() const { return m_dataDir; }
    QString cacheDir() const { return m_cacheDir; }
    QString dbPath() const;
    QString legacyGetStoragePath() const;
    QString defaultDownloadDir() const;
    QString defaultLocalGalleryDir() const;
    QString defaultSaveDir() const;
    QString imageCacheDir() const;
    QString neuralModelsDir() const;
    QString neuralUpscaleCacheDir() const;
    QString externalViewerTempDir() const;
    QString logsDir() const;

    static QString sanitizeFileName(const QString& raw, int maxUtf8Bytes = 180);

private:
    AppPaths() = default;
    QString m_dataDir;
    QString m_cacheDir;
};

} // namespace acervo
