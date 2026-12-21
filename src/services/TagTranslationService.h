#pragma once

#include "../models/GalleryTypes.h"
#include <QObject>
#include <QVariantList>
#include <atomic>

namespace acervo {

class DatabaseManager;
class NetworkClient;
class SettingsManager;

class TagTranslationService : public QObject {
    Q_OBJECT
    Q_PROPERTY(int tagCount READ tagCount NOTIFY statusChanged)
    Q_PROPERTY(int tagCountIndex READ tagCountIndex NOTIFY statusChanged)
    Q_PROPERTY(bool downloading READ isDownloading NOTIFY statusChanged)
    Q_PROPERTY(QString lastTimestamp READ lastTimestamp NOTIFY statusChanged)
public:
    explicit TagTranslationService(DatabaseManager* db, NetworkClient* net, SettingsManager* settings, QObject* parent = nullptr);

    void load();
    int tagCount() const { return m_tagCount; }
    int tagCountIndex() const { return m_tagCountIndex; }
    bool isDownloading() const { return m_pendingDownloads > 0; }
    QString lastTimestamp() const { return m_lastTimestamp; }

    void translateTags(QList<GalleryTag>& tags) const;
    void translateGalleries(QList<Gallery>& galleries) const;
    Q_INVOKABLE QVariantList autocomplete(const QString& query, int limit = 25, int cursorPos = -1) const;
    Q_INVOKABLE void requestAutocomplete(const QString& query, int limit = 12, int cursorPos = -1, const QString& requestTag = QString());
    Q_INVOKABLE void updateDatabase();
    Q_INVOKABLE void autoEnsureDatabase();

signals:
    void statusChanged();
    void toastMessage(const QString& msg);
    void autocompleteReady(const QString& requestTag, const QString& query, int cursorPos, const QVariantList& suggestions);

private:
    void fetchTranslationsDb();
    void fetchTagCountsDb();

    DatabaseManager* m_db = nullptr;
    NetworkClient* m_net = nullptr;
    SettingsManager* m_settings = nullptr;
    int m_tagCount = 0;
    int m_tagCountIndex = 0;
    int m_pendingDownloads = 0;
    qint64 m_lastAutoAttemptMs = 0;
    QString m_lastTimestamp;
    mutable std::atomic<quint64> m_acGeneration{0};
};

} // namespace acervo
