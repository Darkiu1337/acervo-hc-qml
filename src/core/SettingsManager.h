#pragma once

#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariantMap>

namespace acervo {

class DatabaseManager;

class SettingsManager : public QObject {
    Q_OBJECT

    // Appearance & Style
    Q_PROPERTY(QString themeMode READ themeMode WRITE setThemeMode NOTIFY themeChanged)
    Q_PROPERTY(QString customAccent READ customAccent WRITE setCustomAccent NOTIFY themeChanged)
    Q_PROPERTY(QString fontFamily READ fontFamily WRITE setFontFamily NOTIFY styleSettingsChanged)
    Q_PROPERTY(QString locale READ locale WRITE setLocale NOTIFY localeChanged)
    Q_PROPERTY(QString listMode READ listMode WRITE setListMode NOTIFY listModeChanged)
    Q_PROPERTY(QVariantMap pageListModes READ pageListModes NOTIFY listModeChanged)
    Q_PROPERTY(int gridColumnCount READ gridColumnCount WRITE setGridColumnCount NOTIFY listModeChanged)
    Q_PROPERTY(bool navExpanded READ navExpanded WRITE setNavExpanded NOTIFY navExpandedChanged)
    Q_PROPERTY(bool showAllGalleryTitles READ showAllGalleryTitles WRITE setShowAllGalleryTitles NOTIFY changed)
    Q_PROPERTY(bool showComments READ showComments WRITE setShowComments NOTIFY changed)
    Q_PROPERTY(bool showAllComments READ showAllComments WRITE setShowAllComments NOTIFY changed)
    Q_PROPERTY(bool showUtcTime READ showUtcTime WRITE setShowUtcTime NOTIFY changed)
    Q_PROPERTY(bool enableTagTranslation READ enableTagTranslation WRITE setEnableTagTranslation NOTIFY changed)
    Q_PROPERTY(bool confirmDestructiveActions READ confirmDestructiveActions WRITE setConfirmDestructiveActions NOTIFY changed)
    Q_PROPERTY(bool checkClipboard READ checkClipboard WRITE setCheckClipboard NOTIFY changed)
    Q_PROPERTY(bool useBuiltInBlockedUsers READ useBuiltInBlockedUsers WRITE setUseBuiltInBlockedUsers NOTIFY changed)
    Q_PROPERTY(bool launchInFullScreen READ launchInFullScreen WRITE setLaunchInFullScreen NOTIFY changed)
    Q_PROPERTY(bool enableDefaultFavorite READ enableDefaultFavorite WRITE setEnableDefaultFavorite NOTIFY changed)
    Q_PROPERTY(int defaultFavoriteSlot READ defaultFavoriteSlot WRITE setDefaultFavoriteSlot NOTIFY changed)

    // E-Hentai / ExHentai
    Q_PROPERTY(QString ehSite READ ehSite WRITE setEhSite NOTIFY ehSiteChanged)
    Q_PROPERTY(bool redirect2Eh READ redirect2Eh WRITE setRedirect2Eh NOTIFY changed)
    Q_PROPERTY(QStringList favoriteNames READ favoriteNames WRITE setFavoriteNames NOTIFY changed)

    // Reader
    Q_PROPERTY(int readDirection READ readDirection WRITE setReadDirection NOTIFY readerSettingsChanged)
    Q_PROPERTY(bool splitWidePages READ splitWidePages WRITE setSplitWidePages NOTIFY readerSettingsChanged)
    Q_PROPERTY(bool reverseSplitWidePages READ reverseSplitWidePages WRITE setReverseSplitWidePages NOTIFY readerSettingsChanged)
    Q_PROPERTY(bool displayFirstPageAlone READ displayFirstPageAlone WRITE setDisplayFirstPageAlone NOTIFY readerSettingsChanged)
    Q_PROPERTY(bool alignToTopWhenTurnPage READ alignToTopWhenTurnPage WRITE setAlignToTopWhenTurnPage NOTIFY readerSettingsChanged)
    Q_PROPERTY(int zoomStepPercent READ zoomStepPercent WRITE setZoomStepPercent NOTIFY readerSettingsChanged)
    Q_PROPERTY(int imageSpace READ imageSpace WRITE setImageSpace NOTIFY readerSettingsChanged)
    Q_PROPERTY(int imageRegionWidthRatio READ imageRegionWidthRatio WRITE setImageRegionWidthRatio NOTIFY readerSettingsChanged)
    Q_PROPERTY(bool showThumbnails READ showThumbnails WRITE setShowThumbnails NOTIFY readerSettingsChanged)
    Q_PROPERTY(bool showStatusInfo READ showStatusInfo WRITE setShowStatusInfo NOTIFY readerSettingsChanged)
    Q_PROPERTY(double autoModeInterval READ autoModeInterval WRITE setAutoModeInterval NOTIFY readerSettingsChanged)
    Q_PROPERTY(bool autoDetectWebtoon READ autoDetectWebtoon WRITE setAutoDetectWebtoon NOTIFY readerSettingsChanged)
    Q_PROPERTY(double wheelScrollSpeed READ wheelScrollSpeed WRITE setWheelScrollSpeed NOTIFY readerSettingsChanged)
    Q_PROPERTY(int preloadPageCount READ preloadPageCount WRITE setPreloadPageCount NOTIFY readerSettingsChanged)
    Q_PROPERTY(QString tapZonePreset READ tapZonePreset WRITE setTapZonePreset NOTIFY readerSettingsChanged)
    Q_PROPERTY(bool arrowPanWhenZoomed READ arrowPanWhenZoomed WRITE setArrowPanWhenZoomed NOTIFY readerSettingsChanged)
    Q_PROPERTY(int arrowPanStepPercent READ arrowPanStepPercent WRITE setArrowPanStepPercent NOTIFY readerSettingsChanged)
    Q_PROPERTY(QString pageTurnTransition READ pageTurnTransition WRITE setPageTurnTransition NOTIFY readerSettingsChanged)
    Q_PROPERTY(int pageTurnDurationMs READ pageTurnDurationMs WRITE setPageTurnDurationMs NOTIFY readerSettingsChanged)
    Q_PROPERTY(QVariantMap keyboardShortcuts READ keyboardShortcuts WRITE setKeyboardShortcuts NOTIFY readerSettingsChanged)

    // Neural Upscale (Vulkan)
    Q_PROPERTY(bool enableNeuralUpscale READ enableNeuralUpscale WRITE setEnableNeuralUpscale NOTIFY neuralSettingsChanged)
    Q_PROPERTY(int neuralUpscaleModel READ neuralUpscaleModel WRITE setNeuralUpscaleModel NOTIFY neuralSettingsChanged)
    Q_PROPERTY(int neuralUpscaleScale READ neuralUpscaleScale WRITE setNeuralUpscaleScale NOTIFY neuralSettingsChanged)
    Q_PROPERTY(int neuralUpscaleDenoise READ neuralUpscaleDenoise WRITE setNeuralUpscaleDenoise NOTIFY neuralSettingsChanged)
    Q_PROPERTY(int neuralUpscaleGpuId READ neuralUpscaleGpuId WRITE setNeuralUpscaleGpuId NOTIFY neuralSettingsChanged)
    Q_PROPERTY(int neuralUpscalePreload READ neuralUpscalePreload WRITE setNeuralUpscalePreload NOTIFY neuralSettingsChanged)

    // External Viewer
    Q_PROPERTY(bool useExternalViewer READ useExternalViewer WRITE setUseExternalViewer NOTIFY changed)
    Q_PROPERTY(QString externalViewerPath READ externalViewerPath WRITE setExternalViewerPath NOTIFY changed)
    Q_PROPERTY(QString externalViewerArgs READ externalViewerArgs WRITE setExternalViewerArgs NOTIFY changed)
    Q_PROPERTY(QString externalViewerStreamMode READ externalViewerStreamMode WRITE setExternalViewerStreamMode NOTIFY changed)

    // Downloads & Archives
    Q_PROPERTY(QString downloadPath READ downloadPath WRITE setDownloadPath NOTIFY changed)
    Q_PROPERTY(QString singleImageSavePath READ singleImageSavePath WRITE setSingleImageSavePath NOTIFY changed)
    Q_PROPERTY(QStringList extraGalleryScanPaths READ extraGalleryScanPaths WRITE setExtraGalleryScanPaths NOTIFY changed)
    Q_PROPERTY(bool downloadOriginalByDefault READ downloadOriginalByDefault WRITE setDownloadOriginalByDefault NOTIFY changed)
    Q_PROPERTY(int downloadConcurrency READ downloadConcurrency WRITE setDownloadConcurrency NOTIFY changed)
    Q_PROPERTY(bool deleteArchiveAfterDownload READ deleteArchiveAfterDownload WRITE setDeleteArchiveAfterDownload NOTIFY changed)
    Q_PROPERTY(QString archiveBotType READ archiveBotType WRITE setArchiveBotType NOTIFY changed)
    Q_PROPERTY(QString archiveBotAddress READ archiveBotAddress WRITE setArchiveBotAddress NOTIFY changed)
    Q_PROPERTY(QString archiveBotApiKey READ archiveBotApiKey WRITE setArchiveBotApiKey NOTIFY changed)
    Q_PROPERTY(bool preferBotSource READ preferBotSource WRITE setPreferBotSource NOTIFY changed)

    // Network
    Q_PROPERTY(bool enableDomainFronting READ enableDomainFronting WRITE setEnableDomainFronting NOTIFY networkSettingsChanged)
    Q_PROPERTY(QString proxyType READ proxyType WRITE setProxyType NOTIFY networkSettingsChanged)
    Q_PROPERTY(QString proxyAddress READ proxyAddress WRITE setProxyAddress NOTIFY networkSettingsChanged)
    Q_PROPERTY(QString proxyUsername READ proxyUsername WRITE setProxyUsername NOTIFY networkSettingsChanged)
    Q_PROPERTY(QString proxyPassword READ proxyPassword WRITE setProxyPassword NOTIFY networkSettingsChanged)
    Q_PROPERTY(int connectTimeoutMs READ connectTimeoutMs WRITE setConnectTimeoutMs NOTIFY networkSettingsChanged)
    Q_PROPERTY(int receiveTimeoutMs READ receiveTimeoutMs WRITE setReceiveTimeoutMs NOTIFY networkSettingsChanged)

    // Security
    Q_PROPERTY(bool enablePrivacyBlur READ enablePrivacyBlur WRITE setEnablePrivacyBlur NOTIFY changed)
    Q_PROPERTY(bool enablePasswordLock READ enablePasswordLock WRITE setEnablePasswordLock NOTIFY changed)
    Q_PROPERTY(bool enableAuthOnResume READ enableAuthOnResume WRITE setEnableAuthOnResume NOTIFY changed)

    // Google Drive Sync
    Q_PROPERTY(bool syncEnabled READ syncEnabled WRITE setSyncEnabled NOTIFY syncSettingsChanged)
    Q_PROPERTY(bool syncOnStartup READ syncOnStartup WRITE setSyncOnStartup NOTIFY syncSettingsChanged)
    Q_PROPERTY(int syncIntervalMinutes READ syncIntervalMinutes WRITE setSyncIntervalMinutes NOTIFY syncSettingsChanged)
    Q_PROPERTY(QString syncCustomClientId READ syncCustomClientId WRITE setSyncCustomClientId NOTIFY syncSettingsChanged)
    Q_PROPERTY(QString syncCustomClientSecret READ syncCustomClientSecret WRITE setSyncCustomClientSecret NOTIFY syncSettingsChanged)
    Q_PROPERTY(QVariantMap syncCategories READ syncCategories WRITE setSyncCategories NOTIFY syncSettingsChanged)

    // Window
    Q_PROPERTY(int windowWidth READ windowWidth WRITE setWindowWidth NOTIFY windowStateChanged)
    Q_PROPERTY(int windowHeight READ windowHeight WRITE setWindowHeight NOTIFY windowStateChanged)
    Q_PROPERTY(bool windowMaximized READ windowMaximized WRITE setWindowMaximized NOTIFY windowStateChanged)
    Q_PROPERTY(double detailSplitRatio READ detailSplitRatio WRITE setDetailSplitRatio NOTIFY windowStateChanged)

public:
    explicit SettingsManager(DatabaseManager* db, QObject* parent = nullptr);
    ~SettingsManager() override;

    void load();
    void saveAll();
    void flushPending();

    // Per-page list mode override
    QVariantMap pageListModes() const;
    Q_INVOKABLE QString pageListMode(const QString& pageKey) const;
    Q_INVOKABLE void setPageListMode(const QString& pageKey, const QString& mode);

    // Per-gallery neural mode ("default", "on", "off")
    Q_INVOKABLE QString galleryNeuralMode(qint64 gid) const;
    Q_INVOKABLE void setGalleryNeuralMode(qint64 gid, const QString& mode);

    // Getters / Setters
    QString themeMode() const { return m_themeMode; }
    void setThemeMode(const QString& v);
    QString customAccent() const { return m_customAccent; }
    void setCustomAccent(const QString& v);
    QString fontFamily() const { return m_fontFamily; }
    void setFontFamily(const QString& v);
    QString locale() const { return m_locale; }
    void setLocale(const QString& v);
    QString listMode() const { return m_listMode; }
    void setListMode(const QString& v);
    int gridColumnCount() const { return m_gridColumnCount; }
    void setGridColumnCount(int v);
    bool navExpanded() const { return m_navExpanded; }
    void setNavExpanded(bool v);
    bool showAllGalleryTitles() const { return m_showAllGalleryTitles; }
    void setShowAllGalleryTitles(bool v);
    bool showComments() const { return m_showComments; }
    void setShowComments(bool v);
    bool showAllComments() const { return m_showAllComments; }
    void setShowAllComments(bool v);
    bool showUtcTime() const { return m_showUtcTime; }
    void setShowUtcTime(bool v);
    bool enableTagTranslation() const { return m_enableTagTranslation; }
    void setEnableTagTranslation(bool v);
    bool confirmDestructiveActions() const { return m_confirmDestructiveActions; }
    void setConfirmDestructiveActions(bool v);
    bool checkClipboard() const { return m_checkClipboard; }
    void setCheckClipboard(bool v);
    bool useBuiltInBlockedUsers() const { return m_useBuiltInBlockedUsers; }
    void setUseBuiltInBlockedUsers(bool v);
    bool launchInFullScreen() const { return m_launchInFullScreen; }
    void setLaunchInFullScreen(bool v);
    bool enableDefaultFavorite() const { return m_enableDefaultFavorite; }
    void setEnableDefaultFavorite(bool v);
    int defaultFavoriteSlot() const { return m_defaultFavoriteSlot; }
    void setDefaultFavoriteSlot(int v);

    QString ehSite() const { return m_ehSite; }
    void setEhSite(const QString& v);
    bool redirect2Eh() const { return m_redirect2Eh; }
    void setRedirect2Eh(bool v);
    QStringList favoriteNames() const { return m_favoriteNames; }
    void setFavoriteNames(const QStringList& v);

    int readDirection() const { return m_readDirection; }
    void setReadDirection(int v);
    bool splitWidePages() const { return m_splitWidePages; }
    void setSplitWidePages(bool v);
    bool reverseSplitWidePages() const { return m_reverseSplitWidePages; }
    void setReverseSplitWidePages(bool v);
    bool displayFirstPageAlone() const { return m_displayFirstPageAlone; }
    void setDisplayFirstPageAlone(bool v);
    bool alignToTopWhenTurnPage() const { return m_alignToTopWhenTurnPage; }
    void setAlignToTopWhenTurnPage(bool v);
    int zoomStepPercent() const { return m_zoomStepPercent; }
    void setZoomStepPercent(int v);
    int imageSpace() const { return m_imageSpace; }
    void setImageSpace(int v);
    int imageRegionWidthRatio() const { return m_imageRegionWidthRatio; }
    void setImageRegionWidthRatio(int v);
    bool showThumbnails() const { return m_showThumbnails; }
    void setShowThumbnails(bool v);
    bool showStatusInfo() const { return m_showStatusInfo; }
    void setShowStatusInfo(bool v);
    double autoModeInterval() const { return m_autoModeInterval; }
    void setAutoModeInterval(double v);
    bool autoDetectWebtoon() const { return m_autoDetectWebtoon; }
    void setAutoDetectWebtoon(bool v);
    double wheelScrollSpeed() const { return m_wheelScrollSpeed; }
    void setWheelScrollSpeed(double v);
    int preloadPageCount() const { return m_preloadPageCount; }
    void setPreloadPageCount(int v);
    QString tapZonePreset() const { return m_tapZonePreset; }
    void setTapZonePreset(const QString& v);
    bool arrowPanWhenZoomed() const { return m_arrowPanWhenZoomed; }
    void setArrowPanWhenZoomed(bool v);
    int arrowPanStepPercent() const { return m_arrowPanStepPercent; }
    void setArrowPanStepPercent(int v);
    QString pageTurnTransition() const { return m_pageTurnTransition; }
    void setPageTurnTransition(const QString& v);
    int pageTurnDurationMs() const { return m_pageTurnDurationMs; }
    void setPageTurnDurationMs(int v);
    QVariantMap keyboardShortcuts() const { return m_keyboardShortcuts; }
    void setKeyboardShortcuts(const QVariantMap& v);
    Q_INVOKABLE void resetKeyboardShortcuts();

    bool enableNeuralUpscale() const { return m_enableNeuralUpscale; }
    void setEnableNeuralUpscale(bool v);
    int neuralUpscaleModel() const { return m_neuralUpscaleModel; }
    void setNeuralUpscaleModel(int v);
    int neuralUpscaleScale() const { return m_neuralUpscaleScale; }
    void setNeuralUpscaleScale(int v);
    int neuralUpscaleDenoise() const { return m_neuralUpscaleDenoise; }
    void setNeuralUpscaleDenoise(int v);
    int neuralUpscaleGpuId() const { return m_neuralUpscaleGpuId; }
    void setNeuralUpscaleGpuId(int v);
    int neuralUpscalePreload() const { return m_neuralUpscalePreload; }
    void setNeuralUpscalePreload(int v);

    bool useExternalViewer() const { return m_useExternalViewer; }
    void setUseExternalViewer(bool v);
    QString externalViewerPath() const { return m_externalViewerPath; }
    void setExternalViewerPath(const QString& v);
    QString externalViewerArgs() const { return m_externalViewerArgs; }
    void setExternalViewerArgs(const QString& v);
    QString externalViewerStreamMode() const { return m_externalViewerStreamMode; }
    void setExternalViewerStreamMode(const QString& v);

    QString downloadPath() const { return m_downloadPath; }
    void setDownloadPath(const QString& v);
    QString singleImageSavePath() const { return m_singleImageSavePath; }
    void setSingleImageSavePath(const QString& v);
    QStringList extraGalleryScanPaths() const { return m_extraGalleryScanPaths; }
    void setExtraGalleryScanPaths(const QStringList& v);
    bool downloadOriginalByDefault() const { return m_downloadOriginalByDefault; }
    void setDownloadOriginalByDefault(bool v);
    int downloadConcurrency() const { return m_downloadConcurrency; }
    void setDownloadConcurrency(int v);
    bool deleteArchiveAfterDownload() const { return m_deleteArchiveAfterDownload; }
    void setDeleteArchiveAfterDownload(bool v);
    QString archiveBotType() const { return m_archiveBotType; }
    void setArchiveBotType(const QString& v);
    QString archiveBotAddress() const { return m_archiveBotAddress; }
    void setArchiveBotAddress(const QString& v);
    QString archiveBotApiKey() const { return m_archiveBotApiKey; }
    void setArchiveBotApiKey(const QString& v);
    bool preferBotSource() const { return m_preferBotSource; }
    void setPreferBotSource(bool v);

    bool enableDomainFronting() const { return m_enableDomainFronting; }
    void setEnableDomainFronting(bool v);
    QString proxyType() const { return m_proxyType; }
    void setProxyType(const QString& v);
    QString proxyAddress() const { return m_proxyAddress; }
    void setProxyAddress(const QString& v);
    QString proxyUsername() const { return m_proxyUsername; }
    void setProxyUsername(const QString& v);
    QString proxyPassword() const { return m_proxyPassword; }
    void setProxyPassword(const QString& v);
    int connectTimeoutMs() const { return m_connectTimeoutMs; }
    void setConnectTimeoutMs(int v);
    int receiveTimeoutMs() const { return m_receiveTimeoutMs; }
    void setReceiveTimeoutMs(int v);

    bool enablePrivacyBlur() const { return m_enablePrivacyBlur; }
    void setEnablePrivacyBlur(bool v);
    bool enablePasswordLock() const { return m_enablePasswordLock; }
    void setEnablePasswordLock(bool v);
    bool enableAuthOnResume() const { return m_enableAuthOnResume; }
    void setEnableAuthOnResume(bool v);
    QString encryptedPassword() const { return m_encryptedPassword; }
    void setEncryptedPassword(const QString& hash);

    bool syncEnabled() const { return m_syncEnabled; }
    void setSyncEnabled(bool v);
    bool syncOnStartup() const { return m_syncOnStartup; }
    void setSyncOnStartup(bool v);
    int syncIntervalMinutes() const { return m_syncIntervalMinutes; }
    void setSyncIntervalMinutes(int v);
    QString syncCustomClientId() const { return m_syncCustomClientId; }
    void setSyncCustomClientId(const QString& v);
    QString syncCustomClientSecret() const { return m_syncCustomClientSecret; }
    void setSyncCustomClientSecret(const QString& v);
    QVariantMap syncCategories() const { return m_syncCategories; }
    void setSyncCategories(const QVariantMap& v);

    int windowWidth() const { return m_windowWidth; }
    void setWindowWidth(int v);
    int windowHeight() const { return m_windowHeight; }
    void setWindowHeight(int v);
    bool windowMaximized() const { return m_windowMaximized; }
    void setWindowMaximized(bool v);
    double detailSplitRatio() const { return m_detailSplitRatio; }
    void setDetailSplitRatio(double v);

signals:
    void changed();
    void themeChanged();
    void styleSettingsChanged();
    void localeChanged();
    void listModeChanged();
    void navExpandedChanged();
    void windowStateChanged();
    void ehSiteChanged();
    void readerSettingsChanged();
    void neuralSettingsChanged();
    void networkSettingsChanged();
    void syncSettingsChanged();

private:
    QJsonObject readJson(const QString& key) const;
    void writeJson(const QString& key, const QJsonObject& obj);
    void saveStyle();
    void savePreference();
    void saveEh();
    void saveRead();
    void saveDownload();
    void saveNetwork();
    void saveSecurity();
    void saveSync();
    void saveWindow();
    void scheduleSave(unsigned int mask);
    static QVariantMap defaultShortcuts();
    static QVariantMap defaultSyncCategories();

    DatabaseManager* m_db = nullptr;
    QTimer m_flushTimer;
    unsigned int m_dirtyMask = 0;

    QString m_themeMode = QStringLiteral("dark");
    QString m_customAccent;
    QString m_fontFamily;
    QString m_locale = QStringLiteral("pt-BR");
    QString m_listMode = QStringLiteral("gridCompact"); // gridCompact, gridDetailed, listCompact, listDetailed
    QHash<QString, QString> m_pageListModes;
    int m_gridColumnCount = 0; // 0 = auto responsive
    bool m_navExpanded = false;
    bool m_showAllGalleryTitles = false;
    bool m_showComments = true;
    bool m_showAllComments = false;
    bool m_showUtcTime = false;
    bool m_enableTagTranslation = false;
    bool m_confirmDestructiveActions = false;
    bool m_checkClipboard = true;
    bool m_useBuiltInBlockedUsers = true;
    bool m_launchInFullScreen = false;
    bool m_enableDefaultFavorite = false;
    int m_defaultFavoriteSlot = 0;

    QString m_ehSite = QStringLiteral("EH");
    bool m_redirect2Eh = true;
    QStringList m_favoriteNames = {
        QStringLiteral("Favorites 0"), QStringLiteral("Favorites 1"), QStringLiteral("Favorites 2"),
        QStringLiteral("Favorites 3"), QStringLiteral("Favorites 4"), QStringLiteral("Favorites 5"),
        QStringLiteral("Favorites 6"), QStringLiteral("Favorites 7"), QStringLiteral("Favorites 8"),
        QStringLiteral("Favorites 9"),
    };

    // ReadDirection enum: 0=SingleLTR, 1=SingleRTL, 2=FitWidthLTR, 3=FitWidthRTL,
    // 4=DoubleLTR, 5=DoubleRTL, 6=VerticalList, 7=HorizontalListLTR, 8=HorizontalListRTL
    int m_readDirection = 0;
    bool m_splitWidePages = false;
    bool m_reverseSplitWidePages = false;
    bool m_displayFirstPageAlone = true;
    bool m_alignToTopWhenTurnPage = true;
    int m_zoomStepPercent = 8;
    int m_imageSpace = 6;
    int m_imageRegionWidthRatio = 100;
    bool m_showThumbnails = true;
    bool m_showStatusInfo = true;
    double m_autoModeInterval = 2.5;
    bool m_autoDetectWebtoon = false;
    double m_wheelScrollSpeed = 1.0;
    int m_preloadPageCount = 3;
    QString m_tapZonePreset = QStringLiteral("classic");
    bool m_arrowPanWhenZoomed = true;
    int m_arrowPanStepPercent = 12;
    QString m_pageTurnTransition = QStringLiteral("slideFade"); // none, fade, slideFade, slide
    int m_pageTurnDurationMs = 180;
    QVariantMap m_keyboardShortcuts;

    bool m_enableNeuralUpscale = false;
    int m_neuralUpscaleModel = 0;   // 0=Real-CUGAN SE .. 5=Real-ESRGAN AnimeVideo v3
    int m_neuralUpscaleScale = 0;   // 0=auto, 2, 3, 4
    int m_neuralUpscaleDenoise = 0; // -1..3
    int m_neuralUpscaleGpuId = 0;
    int m_neuralUpscalePreload = 3;

    bool m_useExternalViewer = false;
    QString m_externalViewerPath;
    QString m_externalViewerArgs;
    QString m_externalViewerStreamMode = QStringLiteral("auto");

    QString m_downloadPath;
    QString m_singleImageSavePath;
    QStringList m_extraGalleryScanPaths;
    bool m_downloadOriginalByDefault = false;
    int m_downloadConcurrency = 6;
    bool m_deleteArchiveAfterDownload = true;
    QString m_archiveBotType = QStringLiteral("ehArBot");
    QString m_archiveBotAddress = QStringLiteral("https://ehbot-api.ntr.you");
    QString m_archiveBotApiKey;
    bool m_preferBotSource = false;

    bool m_enableDomainFronting = false;
    QString m_proxyType = QStringLiteral("system");
    QString m_proxyAddress = QStringLiteral("127.0.0.1:1080");
    QString m_proxyUsername;
    QString m_proxyPassword;
    int m_connectTimeoutMs = 8000;
    int m_receiveTimeoutMs = 15000;

    bool m_enablePrivacyBlur = false;
    bool m_enablePasswordLock = false;
    bool m_enableAuthOnResume = false;
    QString m_encryptedPassword;

    bool m_syncEnabled = false;
    bool m_syncOnStartup = true;
    int m_syncIntervalMinutes = 15;
    QString m_syncCustomClientId;
    QString m_syncCustomClientSecret;
    QVariantMap m_syncCategories;

    int m_windowWidth = 1360;
    int m_windowHeight = 840;
    bool m_windowMaximized = false;
    double m_detailSplitRatio = 0.42;
};

} // namespace acervo
