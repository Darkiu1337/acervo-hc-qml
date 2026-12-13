#pragma once

#include <QMutex>
#include <QObject>
#include <QString>
#include <QStringList>

namespace acervo {

class Logger : public QObject {
    Q_OBJECT
public:
    enum class Level {
        Trace = 0,
        Debug = 1,
        Info = 2,
        Warn = 3,
        Error = 4,
    };

    static Logger& instance();

    void init(bool enabled = true, bool verbose = false);
    void setEnabled(bool enabled);
    void setVerbose(bool verbose);

    void log(Level level, const QString& category, const QString& message);
    void trace(const QString& cat, const QString& msg) { log(Level::Trace, cat, msg); }
    void debug(const QString& cat, const QString& msg) { log(Level::Debug, cat, msg); }
    void info(const QString& cat, const QString& msg) { log(Level::Info, cat, msg); }
    void warn(const QString& cat, const QString& msg) { log(Level::Warn, cat, msg); }
    void error(const QString& cat, const QString& msg) { log(Level::Error, cat, msg); }

    Q_INVOKABLE QStringList listLogFiles() const;
    Q_INVOKABLE QString readLogFile(const QString& fileName, int maxBytes = 131072) const;
    Q_INVOKABLE void clearLogs();

private:
    Logger() = default;
    void appendToFile(const QString& subdir, const QString& line);

    mutable QMutex m_mutex;
    bool m_enabled = true;
    bool m_verbose = false;
    bool m_console = false;
};

#define ACERVO_LOG_INFO(cat, msg) ::acervo::Logger::instance().info(QStringLiteral(cat), (msg))
#define ACERVO_LOG_WARN(cat, msg) ::acervo::Logger::instance().warn(QStringLiteral(cat), (msg))
#define ACERVO_LOG_ERROR(cat, msg) ::acervo::Logger::instance().error(QStringLiteral(cat), (msg))
#define ACERVO_LOG_DEBUG(cat, msg) ::acervo::Logger::instance().debug(QStringLiteral(cat), (msg))

} // namespace acervo
