#include "AppPaths.h"

#include <QDir>
#include <QFile>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QtGlobal>

namespace acervo {

AppPaths& AppPaths::instance() {
    static AppPaths s;
    return s;
}

void AppPaths::init() {
    const QString envData = qEnvironmentVariable("ACERVO_DATA_DIR");
    if (!envData.isEmpty()) {
        m_dataDir = QDir::cleanPath(envData);
    } else {
        const QString genericData = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
        m_dataDir = QDir(genericData).filePath(QStringLiteral("app.acervo.hc"));
    }

    const QString envCache = qEnvironmentVariable("ACERVO_CACHE_DIR");
    if (!envCache.isEmpty()) {
        m_cacheDir = QDir::cleanPath(envCache);
    } else if (!envData.isEmpty()) {
        m_cacheDir = QDir(m_dataDir).filePath(QStringLiteral("cache"));
    } else {
        const QString genericCache = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation);
        m_cacheDir = QDir(genericCache).filePath(QStringLiteral("app.acervo.hc"));
    }

    QDir().mkpath(m_dataDir);
    QDir().mkpath(m_cacheDir);
    // Restrict private user data and cache directories to owner-only (0700)
    const auto ownerDirPerms = QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner;
    QFile::setPermissions(m_dataDir, ownerDirPerms);
    QFile::setPermissions(m_cacheDir, ownerDirPerms);
    QDir().mkpath(defaultDownloadDir());
    QDir().mkpath(defaultLocalGalleryDir());
    QDir().mkpath(defaultSaveDir());
    QDir().mkpath(imageCacheDir());
    QDir().mkpath(neuralModelsDir());
    QDir().mkpath(neuralUpscaleCacheDir());
    QDir().mkpath(externalViewerTempDir());
    QDir().mkpath(logsDir());
}

QString AppPaths::dbPath() const {
    return QDir(m_dataDir).filePath(QStringLiteral("db.sqlite"));
}

QString AppPaths::legacyGetStoragePath() const {
    return QDir(m_dataDir).filePath(QStringLiteral("acervo_hc.gs"));
}

QString AppPaths::defaultDownloadDir() const {
    return QDir(m_dataDir).filePath(QStringLiteral("download"));
}

QString AppPaths::defaultLocalGalleryDir() const {
    return QDir(m_dataDir).filePath(QStringLiteral("local_gallery"));
}

QString AppPaths::defaultSaveDir() const {
    return QDir(m_dataDir).filePath(QStringLiteral("save"));
}

QString AppPaths::imageCacheDir() const {
    return QDir(m_cacheDir).filePath(QStringLiteral("images"));
}

QString AppPaths::neuralModelsDir() const {
    return QDir(m_cacheDir).filePath(QStringLiteral("neural_models"));
}

QString AppPaths::neuralUpscaleCacheDir() const {
    return QDir(m_cacheDir).filePath(QStringLiteral("neural_upscale"));
}

QString AppPaths::externalViewerTempDir() const {
    return QDir(m_cacheDir).filePath(QStringLiteral("external_viewer"));
}

QString AppPaths::logsDir() const {
    return QDir(m_dataDir).filePath(QStringLiteral("logs"));
}

QString AppPaths::sanitizeFileName(const QString& raw, int maxUtf8Bytes) {
    static const QRegularExpression illegalRe(QStringLiteral(R"([/|?,:*"<>\\.\x00-\x1f])"));
    QString cleaned = raw;
    cleaned.replace(illegalRe, QStringLiteral(" "));
    cleaned = cleaned.simplified();
    if (cleaned.isEmpty()) {
        cleaned = QStringLiteral("gallery");
    }

    QByteArray utf8 = cleaned.toUtf8();
    if (utf8.size() <= maxUtf8Bytes) {
        return cleaned;
    }

    if (maxUtf8Bytes <= 0) {
        return QStringLiteral("gallery");
    }

    // Truncate cleanly at UTF-8 codepoint boundary.
    int len = maxUtf8Bytes;
    while (len > 0 && (static_cast<unsigned char>(utf8[len]) & 0xC0) == 0x80) {
        --len;
    }
    const QString result = QString::fromUtf8(utf8.left(len)).trimmed();
    return result.isEmpty() ? QStringLiteral("gallery") : result;
}

} // namespace acervo
