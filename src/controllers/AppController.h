#pragma once

#include <QObject>
#include <QString>
#include <QVariantMap>

namespace acervo {

class SettingsManager;
class OmarchyTheme;
class I18n;
class CookieJar;
class EHClient;
class XlecxClient;
class ArchiveBotClient;
class ImageCacheManager;
class BrowseController;
class DetailController;
class ReaderController;
class Logger;

class AppController : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString currentTab READ currentTab WRITE setCurrentTab NOTIFY currentTabChanged)
    Q_PROPERTY(QVariantMap imageLimitInfo READ imageLimitInfo NOTIFY imageLimitChanged)
    Q_PROPERTY(QString clipboardUrlPrompt READ clipboardUrlPrompt NOTIFY clipboardPromptChanged)
    Q_PROPERTY(QString appVersion READ appVersion CONSTANT)
    Q_PROPERTY(qint64 imageCacheBytes READ imageCacheBytes NOTIFY imageCacheChanged)

public:
    explicit AppController(SettingsManager* settings, OmarchyTheme* theme, I18n* i18n,
                           CookieJar* cookies, EHClient* eh, XlecxClient* xlecx,
                           ArchiveBotClient* archiveBot, ImageCacheManager* imageCache,
                           BrowseController* browse, DetailController* detail,
                           ReaderController* reader, QObject* parent = nullptr);

    QString currentTab() const { return m_currentTab; }
    void setCurrentTab(const QString& tab);
    QVariantMap imageLimitInfo() const { return m_imageLimitInfo; }
    QString clipboardUrlPrompt() const { return m_clipboardUrlPrompt; }
    QString appVersion() const { return QStringLiteral(ACERVO_VERSION_STR); }

    Q_INVOKABLE void toggleEhSite();
    Q_INVOKABLE void openGalleryUrl(const QString& url);
    Q_INVOKABLE void checkClipboard();
    Q_INVOKABLE void dismissClipboardPrompt();
    Q_INVOKABLE void copyText(const QString& text);
    Q_INVOKABLE void openExternalUrl(const QString& url);
    Q_INVOKABLE void openInFileManager(const QString& path);

    // Image URL helpers for QML
    Q_INVOKABLE QString netImageUrl(const QString& url, const QString& source = QStringLiteral("eh")) const;
    Q_INVOKABLE QString fileImageUrl(const QString& path) const;
    Q_INVOKABLE QString spriteImageUrl(const QString& url, const QString& source, int x, int y, int w, int h) const;
    Q_INVOKABLE QString formatBytes(qint64 bytes) const;

    // Account helpers
    Q_INVOKABLE void loginEh(const QString& user, const QString& pass);
    Q_INVOKABLE void importEhCookies(const QString& raw);
    Q_INVOKABLE void refreshIgneous();
    Q_INVOKABLE void fetchEhProfileAndLimit();
    Q_INVOKABLE void resetEhImageLimit();
    Q_INVOKABLE void loginXlecx(const QString& user, const QString& pass);
    Q_INVOKABLE void importXlecxCookies(const QString& raw);

    // Archive bot helpers
    Q_INVOKABLE void checkArchiveBotBalance();
    Q_INVOKABLE void checkInArchiveBot();

    // Cache / Logs helpers
    Q_INVOKABLE qint64 imageCacheBytes() const;
    Q_INVOKABLE void refreshImageCacheBytes();
    Q_INVOKABLE void clearImageCache();
    Q_INVOKABLE QStringList logFiles() const;
    Q_INVOKABLE QString readLogFile(const QString& relPath) const;
    Q_INVOKABLE void clearLogs();

public slots:
    void showToast(const QString& message, const QString& kind = QStringLiteral("info"));

signals:
    void currentTabChanged();
    void imageLimitChanged();
    void clipboardPromptChanged();
    void imageCacheChanged();
    void toastTriggered(const QString& message, const QString& kind);

private:
    SettingsManager* m_settings = nullptr;
    OmarchyTheme* m_theme = nullptr;
    I18n* m_i18n = nullptr;
    CookieJar* m_cookies = nullptr;
    EHClient* m_eh = nullptr;
    XlecxClient* m_xlecx = nullptr;
    ArchiveBotClient* m_archiveBot = nullptr;
    ImageCacheManager* m_imageCache = nullptr;
    BrowseController* m_browse = nullptr;
    DetailController* m_detail = nullptr;
    ReaderController* m_reader = nullptr;

    QString m_currentTab = QStringLiteral("home");
    QVariantMap m_imageLimitInfo;
    QString m_clipboardUrlPrompt;
    QString m_lastSeenClipboard;
};

} // namespace acervo
