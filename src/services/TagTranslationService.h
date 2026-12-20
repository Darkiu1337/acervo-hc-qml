#pragma once

#include "../models/GalleryTypes.h"
#include <QObject>
#include <QVariantList>

namespace acervo {

class DatabaseManager;
class NetworkClient;
class SettingsManager;

class TagTranslationService : public QObject {
    Q_OBJECT
    Q_PROPERTY(int tagCount READ tagCount NOTIFY statusChanged)
    Q_PROPERTY(bool downloading READ isDownloading NOTIFY statusChanged)
    Q_PROPERTY(QString lastTimestamp READ lastTimestamp NOTIFY statusChanged)
public:
    explicit TagTranslationService(DatabaseManager* db, NetworkClient* net, SettingsManager* settings, QObject* parent = nullptr);

    void load();
    int tagCount() const { return m_tagCount; }
    bool isDownloading() const { return m_downloading; }
    QString lastTimestamp() const { return m_lastTimestamp; }

    void translateTags(QList<GalleryTag>& tags) const;
    Q_INVOKABLE QVariantList autocomplete(const QString& query, int limit = 25, int cursorPos = -1) const;
    Q_INVOKABLE void updateDatabase();

signals:
    void statusChanged();
    void toastMessage(const QString& msg);

private:
    DatabaseManager* m_db = nullptr;
    NetworkClient* m_net = nullptr;
    SettingsManager* m_settings = nullptr;
    int m_tagCount = 0;
    bool m_downloading = false;
    QString m_lastTimestamp;
};

} // namespace acervo
