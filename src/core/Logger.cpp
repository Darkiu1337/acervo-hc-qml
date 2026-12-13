#include "Logger.h"
#include "AppPaths.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTextStream>
#include <iostream>

namespace acervo {

Logger& Logger::instance() {
    static Logger s;
    return s;
}

void Logger::init(bool enabled, bool verbose) {
    QMutexLocker lock(&m_mutex);
    m_enabled = enabled;
    m_verbose = verbose || qEnvironmentVariableIntValue("ACERVO_VERBOSE") == 1;
    m_console = qEnvironmentVariableIntValue("ACERVO_LOG_CONSOLE") == 1;
    const QString root = AppPaths::instance().logsDir();
    QDir().mkpath(QDir(root).filePath(QStringLiteral("verbose")));
    QDir().mkpath(QDir(root).filePath(QStringLiteral("warning")));
    QDir().mkpath(QDir(root).filePath(QStringLiteral("download")));
}

void Logger::setEnabled(bool enabled) {
    QMutexLocker lock(&m_mutex);
    m_enabled = enabled;
}

void Logger::setVerbose(bool verbose) {
    QMutexLocker lock(&m_mutex);
    m_verbose = verbose;
}

void Logger::log(Level level, const QString& category, const QString& message) {
    QMutexLocker lock(&m_mutex);
    if (!m_enabled && level < Level::Error) {
        return;
    }
    if (level <= Level::Debug && !m_verbose && !m_console) {
        return;
    }

    static const char* kLevelNames[] = {"TRACE", "DEBUG", "INFO", "WARN", "ERROR"};
    const QString ts = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss.zzz"));
    const QString line = QStringLiteral("[%1] [%2] [%3] %4\n")
                             .arg(ts, QLatin1String(kLevelNames[static_cast<int>(level)]), category, message);

    if (m_console || level >= Level::Error) {
        std::cerr << line.toStdString();
    }

    if (category == QLatin1String("download")) {
        appendToFile(QStringLiteral("download"), line);
    }
    if (level >= Level::Warn) {
        appendToFile(QStringLiteral("warning"), line);
    }
    if (m_verbose || level >= Level::Info) {
        appendToFile(QStringLiteral("verbose"), line);
    }
}

void Logger::appendToFile(const QString& subdir, const QString& line) {
    const QString date = QDate::currentDate().toString(QStringLiteral("yyyy-MM-dd"));
    const QString dirPath = QDir(AppPaths::instance().logsDir()).filePath(subdir);
    QDir().mkpath(dirPath);
    QFile file(QDir(dirPath).filePath(date + QStringLiteral(".log")));
    if (file.open(QIODevice::Append | QIODevice::Text)) {
        file.write(line.toUtf8());
    }
}

QStringList Logger::listLogFiles() const {
    QMutexLocker lock(&m_mutex);
    QStringList result;
    const QString root = AppPaths::instance().logsDir();
    for (const QString& sub : {QStringLiteral("warning"), QStringLiteral("verbose"), QStringLiteral("download")}) {
        QDir dir(QDir(root).filePath(sub));
        const QFileInfoList entries = dir.entryInfoList({QStringLiteral("*.log")}, QDir::Files, QDir::Name | QDir::Reversed);
        for (const QFileInfo& fi : entries) {
            result.append(sub + QLatin1Char('/') + fi.fileName());
        }
    }
    return result;
}

QString Logger::readLogFile(const QString& relativePath, int maxBytes) const {
    QMutexLocker lock(&m_mutex);
    if (relativePath.isEmpty() || QDir::isAbsolutePath(relativePath) || relativePath.contains(QStringLiteral(".."))) {
        return {};
    }
    const QString canonicalRoot = QFileInfo(AppPaths::instance().logsDir()).canonicalFilePath();
    if (canonicalRoot.isEmpty()) return {};
    const QString candidate = QDir(canonicalRoot).filePath(relativePath);
    const QString canonicalFile = QFileInfo(candidate).canonicalFilePath();
    if (canonicalFile.isEmpty() || !canonicalFile.startsWith(canonicalRoot + QLatin1Char('/'))) {
        return {};
    }
    QFile file(canonicalFile);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return {};
    }
    const int cappedBytes = qBound(1024, maxBytes, 2 * 1024 * 1024);
    if (file.size() > cappedBytes) {
        file.seek(file.size() - cappedBytes);
    }
    return QString::fromUtf8(file.readAll());
}

void Logger::clearLogs() {
    QMutexLocker lock(&m_mutex);
    const QString root = AppPaths::instance().logsDir();
    for (const QString& sub : {QStringLiteral("warning"), QStringLiteral("verbose"), QStringLiteral("download")}) {
        QDir dir(QDir(root).filePath(sub));
        for (const QString& f : dir.entryList({QStringLiteral("*.log")}, QDir::Files)) {
            dir.remove(f);
        }
    }
}

} // namespace acervo
