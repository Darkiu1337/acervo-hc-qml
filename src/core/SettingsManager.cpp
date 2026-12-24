#include "SettingsManager.h"
#include "AppPaths.h"
#include "DatabaseManager.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>

namespace acervo {

namespace {
constexpr unsigned int kDirtyStyle    = 1u << 0;
constexpr unsigned int kDirtyPref     = 1u << 1;
constexpr unsigned int kDirtyEh       = 1u << 2;
constexpr unsigned int kDirtyRead     = 1u << 3;
constexpr unsigned int kDirtyDownload = 1u << 4;
constexpr unsigned int kDirtyNetwork  = 1u << 5;
constexpr unsigned int kDirtySecurity = 1u << 6;
constexpr unsigned int kDirtySync     = 1u << 7;
constexpr unsigned int kDirtyWindow   = 1u << 8;
} // namespace

SettingsManager::SettingsManager(DatabaseManager* db, QObject* parent)
    : QObject(parent), m_db(db) {
    m_keyboardShortcuts = defaultShortcuts();
    m_syncCategories = defaultSyncCategories();
    m_downloadPath = AppPaths::instance().defaultDownloadDir();
    m_singleImageSavePath = AppPaths::instance().defaultSaveDir();
    m_extraGalleryScanPaths = {AppPaths::instance().defaultLocalGalleryDir()};
    m_flushTimer.setSingleShot(true);
    m_flushTimer.setInterval(250);
    connect(&m_flushTimer, &QTimer::timeout, this, &SettingsManager::flushPending);
}

SettingsManager::~SettingsManager() {
    flushPending();
}

void SettingsManager::scheduleSave(unsigned int mask) {
    m_dirtyMask |= mask;
    if (!m_flushTimer.isActive()) m_flushTimer.start();
}

void SettingsManager::flushPending() {
    if (m_dirtyMask == 0) return;
    const unsigned int mask = m_dirtyMask;
    m_dirtyMask = 0;
    m_flushTimer.stop();
    if (mask & kDirtyStyle) saveStyle();
    if (mask & kDirtyPref) savePreference();
    if (mask & kDirtyEh) saveEh();
    if (mask & kDirtyRead) saveRead();
    if (mask & kDirtyDownload) saveDownload();
    if (mask & kDirtyNetwork) saveNetwork();
    if (mask & kDirtySecurity) saveSecurity();
    if (mask & kDirtySync) saveSync();
    if (mask & kDirtyWindow) saveWindow();
}

QVariantMap SettingsManager::defaultShortcuts() {
    return {
        {QStringLiteral("toNext"), QStringLiteral("PageDown")},
        {QStringLiteral("toPrev"), QStringLiteral("PageUp")},
        {QStringLiteral("toLeft"), QStringLiteral("Left")},
        {QStringLiteral("toRight"), QStringLiteral("Right")},
        {QStringLiteral("toggleMenu"), QStringLiteral("Space")},
        {QStringLiteral("toggleFirstPageAlone"), QStringLiteral("M")},
        {QStringLiteral("toggleFullScreen"), QStringLiteral("F11")},
        {QStringLiteral("toggleUpscale"), QStringLiteral("U")},
        {QStringLiteral("jumpPage"), QStringLiteral("G")},
        {QStringLiteral("back"), QStringLiteral("Escape")},
    };
}

QVariantMap SettingsManager::defaultSyncCategories() {
    return {
        {QStringLiteral("appSettings"), true},
        {QStringLiteral("accountsAndCookies"), true},
        {QStringLiteral("favorites"), true},
        {QStringLiteral("alreadyRead"), true},
        {QStringLiteral("readProgress"), true},
        {QStringLiteral("history"), true},
        {QStringLiteral("watchedProgress"), true},
        {QStringLiteral("searchAndBlockRules"), true},
    };
}

QJsonObject SettingsManager::readJson(const QString& key) const {
    if (!m_db) return {};
    const auto raw = m_db->getConfig(key);
    if (!raw.has_value()) return {};
    const QJsonDocument doc = QJsonDocument::fromJson(raw->toUtf8());
    return doc.isObject() ? doc.object() : QJsonObject{};
}

void SettingsManager::writeJson(const QString& key, const QJsonObject& obj) {
    if (!m_db) return;
    m_db->setConfig(key, QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact)));
}

void SettingsManager::load() {
    if (!m_db) return;

    // styleSetting
    {
        const auto o = readJson(QStringLiteral("styleSetting"));
        if (o.contains(QStringLiteral("qtThemeMode"))) m_themeMode = o.value(QStringLiteral("qtThemeMode")).toString(m_themeMode);
        if (o.contains(QStringLiteral("qtCustomAccent"))) m_customAccent = o.value(QStringLiteral("qtCustomAccent")).toString();
        if (o.contains(QStringLiteral("qtFontFamily"))) m_fontFamily = o.value(QStringLiteral("qtFontFamily")).toString();
        if (o.contains(QStringLiteral("qtListMode"))) m_listMode = o.value(QStringLiteral("qtListMode")).toString(m_listMode);
        if (o.contains(QStringLiteral("qtGridColumnCount"))) m_gridColumnCount = o.value(QStringLiteral("qtGridColumnCount")).toInt(0);
        if (o.contains(QStringLiteral("qtNavExpanded"))) m_navExpanded = o.value(QStringLiteral("qtNavExpanded")).toBool(false);
        const auto pm = o.value(QStringLiteral("qtPageListModes")).toObject();
        for (auto it = pm.begin(); it != pm.end(); ++it) {
            m_pageListModes.insert(it.key(), it.value().toString());
        }
    }

    // preferenceSetting
    {
        const auto o = readJson(QStringLiteral("preferenceSetting"));
        if (o.contains(QStringLiteral("qtLocale"))) {
            m_locale = o.value(QStringLiteral("qtLocale")).toString(m_locale);
        } else {
            QFile langFile(QDir::homePath() + QStringLiteral("/.config/omarchy/language"));
            if (langFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
                const QString lang = QString::fromUtf8(langFile.readAll()).trimmed();
                if (lang.startsWith(QStringLiteral("en"), Qt::CaseInsensitive)) {
                    m_locale = QStringLiteral("en-US");
                }
            }
        }
        m_showAllGalleryTitles = o.value(QStringLiteral("showAllGalleryTitles")).toBool(m_showAllGalleryTitles);
        m_showComments = o.value(QStringLiteral("showComments")).toBool(m_showComments);
        m_showAllComments = o.value(QStringLiteral("showAllComments")).toBool(m_showAllComments);
        m_showUtcTime = o.value(QStringLiteral("showUtcTime")).toBool(m_showUtcTime);
        m_enableTagTranslation = o.value(QStringLiteral("enableTagZHTranslation")).toBool(m_enableTagTranslation);
        m_confirmDestructiveActions = o.value(QStringLiteral("confirmDestructiveActions")).toBool(m_confirmDestructiveActions);
        m_checkClipboard = o.value(QStringLiteral("enableCheckClipboard")).toBool(m_checkClipboard);
        m_useBuiltInBlockedUsers = o.value(QStringLiteral("useBuiltInBlockedUsers")).toBool(m_useBuiltInBlockedUsers);
        m_launchInFullScreen = o.value(QStringLiteral("launchInFullScreen")).toBool(m_launchInFullScreen);
        m_enableDefaultFavorite = o.value(QStringLiteral("enableDefaultFavorite")).toBool(m_enableDefaultFavorite);
        m_defaultFavoriteSlot = o.value(QStringLiteral("defaultFavoriteSlot")).toInt(m_defaultFavoriteSlot);
    }

    // ehSetting
    {
        const auto o = readJson(QStringLiteral("ehSetting"));
        const QString site = o.value(QStringLiteral("site")).toString();
        if (site == QLatin1String("EH") || site == QLatin1String("EX")) m_ehSite = site;
        m_redirect2Eh = o.value(QStringLiteral("redirect2Eh")).toBool(m_redirect2Eh);
        const auto favs = readJson(QStringLiteral("favoriteSetting")).value(QStringLiteral("favoriteTagNames")).toArray();
        if (favs.size() == 10) {
            m_favoriteNames.clear();
            for (const auto& v : favs) m_favoriteNames.append(v.toString());
        }
    }

    // readSetting
    {
        const auto o = readJson(QStringLiteral("readSetting"));
        if (o.contains(QStringLiteral("qtReadDirection"))) m_readDirection = o.value(QStringLiteral("qtReadDirection")).toInt(0);
        m_splitWidePages = o.value(QStringLiteral("splitWidePages")).toBool(m_splitWidePages);
        m_reverseSplitWidePages = o.value(QStringLiteral("reverseSplitWidePages")).toBool(m_reverseSplitWidePages);
        m_displayFirstPageAlone = o.value(QStringLiteral("displayFirstPageAlone")).toBool(m_displayFirstPageAlone);
        m_alignToTopWhenTurnPage = o.value(QStringLiteral("alignToTopWhenTurnPage")).toBool(m_alignToTopWhenTurnPage);
        m_zoomStepPercent = o.value(QStringLiteral("zoomStepPercent")).toInt(m_zoomStepPercent);
        m_imageSpace = o.value(QStringLiteral("imageSpace")).toInt(m_imageSpace);
        m_imageRegionWidthRatio = o.value(QStringLiteral("imageRegionWidthRatio")).toInt(m_imageRegionWidthRatio);
        m_showThumbnails = o.value(QStringLiteral("showThumbnails")).toBool(m_showThumbnails);
        m_showStatusInfo = o.value(QStringLiteral("showStatusInfo")).toBool(m_showStatusInfo);
        m_autoModeInterval = o.value(QStringLiteral("autoModeInterval")).toDouble(m_autoModeInterval);
        m_autoDetectWebtoon = o.value(QStringLiteral("autoDetectWebtoon")).toBool(m_autoDetectWebtoon);
        m_preloadPageCount = o.value(QStringLiteral("preloadPageCount")).toInt(m_preloadPageCount);
        if (o.contains(QStringLiteral("tapZonePreset"))) m_tapZonePreset = o.value(QStringLiteral("tapZonePreset")).toString(m_tapZonePreset);
        if (o.contains(QStringLiteral("arrowPanWhenZoomed"))) m_arrowPanWhenZoomed = o.value(QStringLiteral("arrowPanWhenZoomed")).toBool(true);
        if (o.contains(QStringLiteral("arrowPanStepPercent"))) m_arrowPanStepPercent = qBound(4, o.value(QStringLiteral("arrowPanStepPercent")).toInt(12), 40);
        if (o.contains(QStringLiteral("pageTurnTransition"))) m_pageTurnTransition = o.value(QStringLiteral("pageTurnTransition")).toString(m_pageTurnTransition);
        if (o.contains(QStringLiteral("pageTurnDurationMs"))) m_pageTurnDurationMs = qBound(80, o.value(QStringLiteral("pageTurnDurationMs")).toInt(180), 400);

        m_enableNeuralUpscale = o.value(QStringLiteral("enableNeuralUpscale")).toBool(m_enableNeuralUpscale);
        m_neuralUpscaleModel = o.value(QStringLiteral("neuralUpscaleModel")).toInt(m_neuralUpscaleModel);
        m_neuralUpscaleScale = o.value(QStringLiteral("neuralUpscaleScale")).toInt(m_neuralUpscaleScale);
        m_neuralUpscaleDenoise = o.value(QStringLiteral("neuralUpscaleDenoise")).toInt(m_neuralUpscaleDenoise);
        m_neuralUpscaleGpuId = o.value(QStringLiteral("neuralUpscaleGpuId")).toInt(m_neuralUpscaleGpuId);
        m_neuralUpscalePreload = o.value(QStringLiteral("neuralUpscalePreload")).toInt(m_neuralUpscalePreload);

        m_useExternalViewer = o.value(QStringLiteral("useThirdPartyViewer")).toBool(m_useExternalViewer);
        m_externalViewerPath = o.value(QStringLiteral("thirdPartyViewerPath")).toString(m_externalViewerPath);
        m_externalViewerArgs = o.value(QStringLiteral("externalViewerArgs")).toString(m_externalViewerArgs);
        if (o.contains(QStringLiteral("externalViewerStreamMode"))) {
            m_externalViewerStreamMode = o.value(QStringLiteral("externalViewerStreamMode")).toString(m_externalViewerStreamMode);
        }

        const auto ms = readJson(QStringLiteral("mouseSetting"));
        if (ms.contains(QStringLiteral("wheelScrollSpeed"))) m_wheelScrollSpeed = ms.value(QStringLiteral("wheelScrollSpeed")).toDouble(1.0);

        const auto ks = readJson(QStringLiteral("keyboardShortcutSetting"));
        if (!ks.isEmpty()) {
            for (auto it = ks.begin(); it != ks.end(); ++it) {
                if (it.value().isString()) m_keyboardShortcuts.insert(it.key(), it.value().toString());
            }
        }
    }

    // downloadSetting & archiveBotSetting
    {
        const auto o = readJson(QStringLiteral("downloadSetting"));
        const QString dp = o.value(QStringLiteral("downloadPath")).toString();
        if (!dp.isEmpty()) m_downloadPath = dp;
        const QString sp = o.value(QStringLiteral("singleImageSavePath")).toString();
        if (!sp.isEmpty()) m_singleImageSavePath = sp;
        const auto scans = o.value(QStringLiteral("extraGalleryScanPath")).toArray();
        if (!scans.isEmpty()) {
            m_extraGalleryScanPaths.clear();
            for (const auto& v : scans) m_extraGalleryScanPaths.append(v.toString());
        }
        m_downloadOriginalByDefault = o.value(QStringLiteral("downloadOriginalImageByDefault")).toBool(m_downloadOriginalByDefault);
        m_downloadConcurrency = qBound(1, o.value(QStringLiteral("downloadTaskConcurrency")).toInt(m_downloadConcurrency), 16);
        m_deleteArchiveAfterDownload = o.value(QStringLiteral("deleteArchiveFileAfterDownload")).toBool(m_deleteArchiveAfterDownload);

        const auto ab = readJson(QStringLiteral("archiveBotSetting"));
        if (ab.contains(QStringLiteral("botType"))) m_archiveBotType = ab.value(QStringLiteral("botType")).toString(m_archiveBotType);
        if (ab.contains(QStringLiteral("apiAddress"))) m_archiveBotAddress = ab.value(QStringLiteral("apiAddress")).toString(m_archiveBotAddress);
        m_archiveBotApiKey = ab.value(QStringLiteral("apiKey")).toString(m_archiveBotApiKey);
        m_preferBotSource = ab.value(QStringLiteral("preferBotSource")).toBool(m_preferBotSource);
    }

    // networkSetting
    {
        const auto o = readJson(QStringLiteral("networkSetting"));
        m_enableDomainFronting = o.value(QStringLiteral("enableDomainFronting")).toBool(m_enableDomainFronting);
        if (o.contains(QStringLiteral("proxyType"))) m_proxyType = o.value(QStringLiteral("proxyType")).toString(m_proxyType);
        if (o.contains(QStringLiteral("proxyAddress"))) m_proxyAddress = o.value(QStringLiteral("proxyAddress")).toString(m_proxyAddress);
        m_proxyUsername = o.value(QStringLiteral("proxyUsername")).toString(m_proxyUsername);
        m_proxyPassword = o.value(QStringLiteral("proxyPassword")).toString(m_proxyPassword);
        m_connectTimeoutMs = qBound(2000, o.value(QStringLiteral("connectTimeout")).toInt(m_connectTimeoutMs), 60000);
        m_receiveTimeoutMs = qBound(3000, o.value(QStringLiteral("receiveTimeout")).toInt(m_receiveTimeoutMs), 120000);
    }

    // securitySetting
    {
        const auto o = readJson(QStringLiteral("securitySetting"));
        m_enablePrivacyBlur = o.value(QStringLiteral("enableBlur")).toBool(m_enablePrivacyBlur);
        m_enablePasswordLock = o.value(QStringLiteral("enablePasswordAuth")).toBool(m_enablePasswordLock);
        m_enableAuthOnResume = o.value(QStringLiteral("enableAuthOnResume")).toBool(m_enableAuthOnResume);
        m_encryptedPassword = o.value(QStringLiteral("encryptedPassword")).toString(m_encryptedPassword);
    }

    // googleSyncSetting
    {
        const auto o = readJson(QStringLiteral("googleSyncSetting"));
        m_syncEnabled = o.value(QStringLiteral("autoSyncEnabled")).toBool(m_syncEnabled);
        m_syncOnStartup = o.value(QStringLiteral("syncOnStartup")).toBool(m_syncOnStartup);
        m_syncIntervalMinutes = qBound(5, o.value(QStringLiteral("autoSyncIntervalMinutes")).toInt(m_syncIntervalMinutes), 1440);
        m_syncCustomClientId = o.value(QStringLiteral("customClientId")).toString(m_syncCustomClientId);
        m_syncCustomClientSecret = o.value(QStringLiteral("customClientSecret")).toString(m_syncCustomClientSecret);
        const auto cats = o.value(QStringLiteral("categories")).toObject();
        if (!cats.isEmpty()) {
            for (auto it = cats.begin(); it != cats.end(); ++it) {
                m_syncCategories.insert(it.key(), it.value().toBool(true));
            }
        }
    }

    // windowState
    {
        const auto o = readJson(QStringLiteral("qtWindowState"));
        m_windowWidth = qBound(800, o.value(QStringLiteral("width")).toInt(m_windowWidth), 3840);
        m_windowHeight = qBound(560, o.value(QStringLiteral("height")).toInt(m_windowHeight), 2160);
        m_windowMaximized = o.value(QStringLiteral("maximized")).toBool(m_windowMaximized);
        m_detailSplitRatio = qBound(0.28, o.value(QStringLiteral("detailSplitRatio")).toDouble(m_detailSplitRatio), 0.65);
    }

    emit changed();
    emit themeChanged();
    emit styleSettingsChanged();
    emit localeChanged();
    emit listModeChanged();
    emit navExpandedChanged();
    emit ehSiteChanged();
    emit readerSettingsChanged();
    emit neuralSettingsChanged();
    emit networkSettingsChanged();
    emit syncSettingsChanged();
    emit windowStateChanged();
}

void SettingsManager::saveAll() {
    m_dirtyMask = 0;
    m_flushTimer.stop();
    saveStyle();
    savePreference();
    saveEh();
    saveRead();
    saveDownload();
    saveNetwork();
    saveSecurity();
    saveSync();
    saveWindow();
}

void SettingsManager::saveStyle() {
    QJsonObject o = readJson(QStringLiteral("styleSetting"));
    o[QStringLiteral("qtThemeMode")] = m_themeMode;
    o[QStringLiteral("qtCustomAccent")] = m_customAccent;
    o[QStringLiteral("qtFontFamily")] = m_fontFamily;
    o[QStringLiteral("qtListMode")] = m_listMode;
    o[QStringLiteral("qtGridColumnCount")] = m_gridColumnCount;
    o[QStringLiteral("qtNavExpanded")] = m_navExpanded;
    QJsonObject pm;
    for (auto it = m_pageListModes.begin(); it != m_pageListModes.end(); ++it) {
        pm.insert(it.key(), it.value());
    }
    o[QStringLiteral("qtPageListModes")] = pm;
    writeJson(QStringLiteral("styleSetting"), o);
}

void SettingsManager::savePreference() {
    QJsonObject o = readJson(QStringLiteral("preferenceSetting"));
    o[QStringLiteral("qtLocale")] = m_locale;
    o[QStringLiteral("showAllGalleryTitles")] = m_showAllGalleryTitles;
    o[QStringLiteral("showComments")] = m_showComments;
    o[QStringLiteral("showAllComments")] = m_showAllComments;
    o[QStringLiteral("showUtcTime")] = m_showUtcTime;
    o[QStringLiteral("enableTagZHTranslation")] = m_enableTagTranslation;
    o[QStringLiteral("confirmDestructiveActions")] = m_confirmDestructiveActions;
    o[QStringLiteral("enableCheckClipboard")] = m_checkClipboard;
    o[QStringLiteral("useBuiltInBlockedUsers")] = m_useBuiltInBlockedUsers;
    o[QStringLiteral("launchInFullScreen")] = m_launchInFullScreen;
    o[QStringLiteral("enableDefaultFavorite")] = m_enableDefaultFavorite;
    o[QStringLiteral("defaultFavoriteSlot")] = m_defaultFavoriteSlot;
    writeJson(QStringLiteral("preferenceSetting"), o);
}

void SettingsManager::saveEh() {
    QJsonObject o = readJson(QStringLiteral("ehSetting"));
    o[QStringLiteral("site")] = m_ehSite;
    o[QStringLiteral("redirect2Eh")] = m_redirect2Eh;
    writeJson(QStringLiteral("ehSetting"), o);

    QJsonObject fav = readJson(QStringLiteral("favoriteSetting"));
    QJsonArray arr;
    for (const QString& n : m_favoriteNames) arr.append(n);
    fav[QStringLiteral("favoriteTagNames")] = arr;
    writeJson(QStringLiteral("favoriteSetting"), fav);
}

void SettingsManager::saveRead() {
    QJsonObject o = readJson(QStringLiteral("readSetting"));
    o[QStringLiteral("qtReadDirection")] = m_readDirection;
    o[QStringLiteral("splitWidePages")] = m_splitWidePages;
    o[QStringLiteral("reverseSplitWidePages")] = m_reverseSplitWidePages;
    o[QStringLiteral("displayFirstPageAlone")] = m_displayFirstPageAlone;
    o[QStringLiteral("alignToTopWhenTurnPage")] = m_alignToTopWhenTurnPage;
    o[QStringLiteral("zoomStepPercent")] = m_zoomStepPercent;
    o[QStringLiteral("imageSpace")] = m_imageSpace;
    o[QStringLiteral("imageRegionWidthRatio")] = m_imageRegionWidthRatio;
    o[QStringLiteral("showThumbnails")] = m_showThumbnails;
    o[QStringLiteral("showStatusInfo")] = m_showStatusInfo;
    o[QStringLiteral("autoModeInterval")] = m_autoModeInterval;
    o[QStringLiteral("autoDetectWebtoon")] = m_autoDetectWebtoon;
    o[QStringLiteral("preloadPageCount")] = m_preloadPageCount;
    o[QStringLiteral("tapZonePreset")] = m_tapZonePreset;
    o[QStringLiteral("arrowPanWhenZoomed")] = m_arrowPanWhenZoomed;
    o[QStringLiteral("arrowPanStepPercent")] = m_arrowPanStepPercent;
    o[QStringLiteral("pageTurnDurationMs")] = m_pageTurnDurationMs;
    o[QStringLiteral("pageTurnTransition")] = m_pageTurnTransition;

    o[QStringLiteral("enableNeuralUpscale")] = m_enableNeuralUpscale;
    o[QStringLiteral("neuralUpscaleModel")] = m_neuralUpscaleModel;
    o[QStringLiteral("neuralUpscaleScale")] = m_neuralUpscaleScale;
    o[QStringLiteral("neuralUpscaleDenoise")] = m_neuralUpscaleDenoise;
    o[QStringLiteral("neuralUpscaleGpuId")] = m_neuralUpscaleGpuId;
    o[QStringLiteral("neuralUpscalePreload")] = m_neuralUpscalePreload;

    o[QStringLiteral("useThirdPartyViewer")] = m_useExternalViewer;
    o[QStringLiteral("thirdPartyViewerPath")] = m_externalViewerPath;
    o[QStringLiteral("externalViewerArgs")] = m_externalViewerArgs;
    o[QStringLiteral("externalViewerStreamMode")] = m_externalViewerStreamMode;
    writeJson(QStringLiteral("readSetting"), o);

    QJsonObject ms;
    ms[QStringLiteral("wheelScrollSpeed")] = m_wheelScrollSpeed;
    writeJson(QStringLiteral("mouseSetting"), ms);

    writeJson(QStringLiteral("keyboardShortcutSetting"), QJsonObject::fromVariantMap(m_keyboardShortcuts));
}

void SettingsManager::saveDownload() {
    QJsonObject o = readJson(QStringLiteral("downloadSetting"));
    o[QStringLiteral("downloadPath")] = m_downloadPath;
    o[QStringLiteral("singleImageSavePath")] = m_singleImageSavePath;
    QJsonArray arr;
    for (const QString& p : m_extraGalleryScanPaths) arr.append(p);
    o[QStringLiteral("extraGalleryScanPath")] = arr;
    o[QStringLiteral("downloadOriginalImageByDefault")] = m_downloadOriginalByDefault;
    o[QStringLiteral("downloadTaskConcurrency")] = m_downloadConcurrency;
    o[QStringLiteral("deleteArchiveFileAfterDownload")] = m_deleteArchiveAfterDownload;
    writeJson(QStringLiteral("downloadSetting"), o);

    QJsonObject ab;
    ab[QStringLiteral("botType")] = m_archiveBotType;
    ab[QStringLiteral("apiAddress")] = m_archiveBotAddress;
    ab[QStringLiteral("apiKey")] = m_archiveBotApiKey;
    ab[QStringLiteral("preferBotSource")] = m_preferBotSource;
    writeJson(QStringLiteral("archiveBotSetting"), ab);
}

void SettingsManager::saveNetwork() {
    QJsonObject o = readJson(QStringLiteral("networkSetting"));
    o[QStringLiteral("enableDomainFronting")] = m_enableDomainFronting;
    o[QStringLiteral("proxyType")] = m_proxyType;
    o[QStringLiteral("proxyAddress")] = m_proxyAddress;
    o[QStringLiteral("proxyUsername")] = m_proxyUsername;
    o[QStringLiteral("proxyPassword")] = m_proxyPassword;
    o[QStringLiteral("connectTimeout")] = m_connectTimeoutMs;
    o[QStringLiteral("receiveTimeout")] = m_receiveTimeoutMs;
    writeJson(QStringLiteral("networkSetting"), o);
}

void SettingsManager::saveSecurity() {
    QJsonObject o = readJson(QStringLiteral("securitySetting"));
    o[QStringLiteral("enableBlur")] = m_enablePrivacyBlur;
    o[QStringLiteral("enablePasswordAuth")] = m_enablePasswordLock;
    o[QStringLiteral("enableAuthOnResume")] = m_enableAuthOnResume;
    o[QStringLiteral("encryptedPassword")] = m_encryptedPassword;
    writeJson(QStringLiteral("securitySetting"), o);
}

void SettingsManager::saveSync() {
    QJsonObject o = readJson(QStringLiteral("googleSyncSetting"));
    o[QStringLiteral("autoSyncEnabled")] = m_syncEnabled;
    o[QStringLiteral("syncOnStartup")] = m_syncOnStartup;
    o[QStringLiteral("autoSyncIntervalMinutes")] = m_syncIntervalMinutes;
    o[QStringLiteral("customClientId")] = m_syncCustomClientId;
    o[QStringLiteral("customClientSecret")] = m_syncCustomClientSecret;
    o[QStringLiteral("categories")] = QJsonObject::fromVariantMap(m_syncCategories);
    writeJson(QStringLiteral("googleSyncSetting"), o);
}

void SettingsManager::saveWindow() {
    QJsonObject o;
    o[QStringLiteral("width")] = m_windowWidth;
    o[QStringLiteral("height")] = m_windowHeight;
    o[QStringLiteral("maximized")] = m_windowMaximized;
    o[QStringLiteral("detailSplitRatio")] = m_detailSplitRatio;
    writeJson(QStringLiteral("qtWindowState"), o);
}

QVariantMap SettingsManager::pageListModes() const {
    QVariantMap out;
    for (auto it = m_pageListModes.cbegin(); it != m_pageListModes.cend(); ++it) {
        out.insert(it.key(), it.value());
    }
    return out;
}

QString SettingsManager::pageListMode(const QString& pageKey) const {
    return m_pageListModes.value(pageKey, m_listMode);
}

void SettingsManager::setPageListMode(const QString& pageKey, const QString& mode) {
    if (m_pageListModes.value(pageKey) == mode) return;
    m_pageListModes.insert(pageKey, mode);
    scheduleSave(kDirtyStyle);
    emit listModeChanged();
}

QString SettingsManager::galleryNeuralMode(qint64 gid) const {
    if (!m_db) return QStringLiteral("default");
    const auto v = m_db->getConfig(QStringLiteral("galleryNeuralMode"), QString::number(gid));
    return v.has_value() ? *v : QStringLiteral("default");
}

void SettingsManager::setGalleryNeuralMode(qint64 gid, const QString& mode) {
    if (!m_db) return;
    if (mode == QLatin1String("default") || mode.isEmpty()) {
        m_db->deleteConfig(QStringLiteral("galleryNeuralMode"), QString::number(gid));
    } else {
        m_db->setConfig(QStringLiteral("galleryNeuralMode"), mode, QString::number(gid));
    }
    emit neuralSettingsChanged();
}

#define IMPL_SETTER(Name, Member, Type, DirtyBit, SignalFn) \
    void SettingsManager::set##Name(Type v) {               \
        if (Member == v) return;                            \
        Member = v;                                         \
        scheduleSave(DirtyBit);                             \
        emit SignalFn();                                    \
    }

IMPL_SETTER(ThemeMode, m_themeMode, const QString&, kDirtyStyle, themeChanged)
IMPL_SETTER(CustomAccent, m_customAccent, const QString&, kDirtyStyle, themeChanged)
IMPL_SETTER(FontFamily, m_fontFamily, const QString&, kDirtyStyle, styleSettingsChanged)
IMPL_SETTER(Locale, m_locale, const QString&, kDirtyPref, localeChanged)
IMPL_SETTER(ListMode, m_listMode, const QString&, kDirtyStyle, listModeChanged)
IMPL_SETTER(GridColumnCount, m_gridColumnCount, int, kDirtyStyle, listModeChanged)
IMPL_SETTER(NavExpanded, m_navExpanded, bool, kDirtyStyle, navExpandedChanged)
IMPL_SETTER(ShowAllGalleryTitles, m_showAllGalleryTitles, bool, kDirtyPref, changed)
IMPL_SETTER(ShowComments, m_showComments, bool, kDirtyPref, changed)
IMPL_SETTER(ShowAllComments, m_showAllComments, bool, kDirtyPref, changed)
IMPL_SETTER(ShowUtcTime, m_showUtcTime, bool, kDirtyPref, changed)
IMPL_SETTER(EnableTagTranslation, m_enableTagTranslation, bool, kDirtyPref, changed)
IMPL_SETTER(ConfirmDestructiveActions, m_confirmDestructiveActions, bool, kDirtyPref, changed)
IMPL_SETTER(CheckClipboard, m_checkClipboard, bool, kDirtyPref, changed)
IMPL_SETTER(UseBuiltInBlockedUsers, m_useBuiltInBlockedUsers, bool, kDirtyPref, changed)
IMPL_SETTER(LaunchInFullScreen, m_launchInFullScreen, bool, kDirtyPref, changed)
IMPL_SETTER(EnableDefaultFavorite, m_enableDefaultFavorite, bool, kDirtyPref, changed)
IMPL_SETTER(DefaultFavoriteSlot, m_defaultFavoriteSlot, int, kDirtyPref, changed)

IMPL_SETTER(EhSite, m_ehSite, const QString&, kDirtyEh, ehSiteChanged)
IMPL_SETTER(Redirect2Eh, m_redirect2Eh, bool, kDirtyEh, changed)
IMPL_SETTER(FavoriteNames, m_favoriteNames, const QStringList&, kDirtyEh, changed)

IMPL_SETTER(ReadDirection, m_readDirection, int, kDirtyRead, readerSettingsChanged)
IMPL_SETTER(SplitWidePages, m_splitWidePages, bool, kDirtyRead, readerSettingsChanged)
IMPL_SETTER(ReverseSplitWidePages, m_reverseSplitWidePages, bool, kDirtyRead, readerSettingsChanged)
IMPL_SETTER(DisplayFirstPageAlone, m_displayFirstPageAlone, bool, kDirtyRead, readerSettingsChanged)
IMPL_SETTER(AlignToTopWhenTurnPage, m_alignToTopWhenTurnPage, bool, kDirtyRead, readerSettingsChanged)
IMPL_SETTER(ZoomStepPercent, m_zoomStepPercent, int, kDirtyRead, readerSettingsChanged)
IMPL_SETTER(ImageSpace, m_imageSpace, int, kDirtyRead, readerSettingsChanged)
IMPL_SETTER(ImageRegionWidthRatio, m_imageRegionWidthRatio, int, kDirtyRead, readerSettingsChanged)
IMPL_SETTER(ShowThumbnails, m_showThumbnails, bool, kDirtyRead, readerSettingsChanged)
IMPL_SETTER(ShowStatusInfo, m_showStatusInfo, bool, kDirtyRead, readerSettingsChanged)
IMPL_SETTER(AutoModeInterval, m_autoModeInterval, double, kDirtyRead, readerSettingsChanged)
IMPL_SETTER(AutoDetectWebtoon, m_autoDetectWebtoon, bool, kDirtyRead, readerSettingsChanged)
IMPL_SETTER(WheelScrollSpeed, m_wheelScrollSpeed, double, kDirtyRead, readerSettingsChanged)
IMPL_SETTER(PreloadPageCount, m_preloadPageCount, int, kDirtyRead, readerSettingsChanged)
IMPL_SETTER(TapZonePreset, m_tapZonePreset, const QString&, kDirtyRead, readerSettingsChanged)
IMPL_SETTER(ArrowPanWhenZoomed, m_arrowPanWhenZoomed, bool, kDirtyRead, readerSettingsChanged)
IMPL_SETTER(ArrowPanStepPercent, m_arrowPanStepPercent, int, kDirtyRead, readerSettingsChanged)
IMPL_SETTER(PageTurnTransition, m_pageTurnTransition, const QString&, kDirtyRead, readerSettingsChanged)
IMPL_SETTER(PageTurnDurationMs, m_pageTurnDurationMs, int, kDirtyRead, readerSettingsChanged)
IMPL_SETTER(KeyboardShortcuts, m_keyboardShortcuts, const QVariantMap&, kDirtyRead, readerSettingsChanged)

void SettingsManager::resetKeyboardShortcuts() {
    setKeyboardShortcuts(defaultShortcuts());
}

IMPL_SETTER(EnableNeuralUpscale, m_enableNeuralUpscale, bool, kDirtyRead, neuralSettingsChanged)
IMPL_SETTER(NeuralUpscaleModel, m_neuralUpscaleModel, int, kDirtyRead, neuralSettingsChanged)
IMPL_SETTER(NeuralUpscaleScale, m_neuralUpscaleScale, int, kDirtyRead, neuralSettingsChanged)
IMPL_SETTER(NeuralUpscaleDenoise, m_neuralUpscaleDenoise, int, kDirtyRead, neuralSettingsChanged)
IMPL_SETTER(NeuralUpscaleGpuId, m_neuralUpscaleGpuId, int, kDirtyRead, neuralSettingsChanged)
IMPL_SETTER(NeuralUpscalePreload, m_neuralUpscalePreload, int, kDirtyRead, neuralSettingsChanged)

IMPL_SETTER(UseExternalViewer, m_useExternalViewer, bool, kDirtyRead, changed)
IMPL_SETTER(ExternalViewerPath, m_externalViewerPath, const QString&, kDirtyRead, changed)
IMPL_SETTER(ExternalViewerArgs, m_externalViewerArgs, const QString&, kDirtyRead, changed)
IMPL_SETTER(ExternalViewerStreamMode, m_externalViewerStreamMode, const QString&, kDirtyRead, changed)

IMPL_SETTER(DownloadPath, m_downloadPath, const QString&, kDirtyDownload, changed)
IMPL_SETTER(SingleImageSavePath, m_singleImageSavePath, const QString&, kDirtyDownload, changed)
IMPL_SETTER(ExtraGalleryScanPaths, m_extraGalleryScanPaths, const QStringList&, kDirtyDownload, changed)
IMPL_SETTER(DownloadOriginalByDefault, m_downloadOriginalByDefault, bool, kDirtyDownload, changed)
IMPL_SETTER(DownloadConcurrency, m_downloadConcurrency, int, kDirtyDownload, changed)
IMPL_SETTER(DeleteArchiveAfterDownload, m_deleteArchiveAfterDownload, bool, kDirtyDownload, changed)
IMPL_SETTER(ArchiveBotType, m_archiveBotType, const QString&, kDirtyDownload, changed)
IMPL_SETTER(ArchiveBotAddress, m_archiveBotAddress, const QString&, kDirtyDownload, changed)
IMPL_SETTER(ArchiveBotApiKey, m_archiveBotApiKey, const QString&, kDirtyDownload, changed)
IMPL_SETTER(PreferBotSource, m_preferBotSource, bool, kDirtyDownload, changed)

IMPL_SETTER(EnableDomainFronting, m_enableDomainFronting, bool, kDirtyNetwork, networkSettingsChanged)
IMPL_SETTER(ProxyType, m_proxyType, const QString&, kDirtyNetwork, networkSettingsChanged)
IMPL_SETTER(ProxyAddress, m_proxyAddress, const QString&, kDirtyNetwork, networkSettingsChanged)
IMPL_SETTER(ProxyUsername, m_proxyUsername, const QString&, kDirtyNetwork, networkSettingsChanged)
IMPL_SETTER(ProxyPassword, m_proxyPassword, const QString&, kDirtyNetwork, networkSettingsChanged)
IMPL_SETTER(ConnectTimeoutMs, m_connectTimeoutMs, int, kDirtyNetwork, networkSettingsChanged)
IMPL_SETTER(ReceiveTimeoutMs, m_receiveTimeoutMs, int, kDirtyNetwork, networkSettingsChanged)

IMPL_SETTER(EnablePrivacyBlur, m_enablePrivacyBlur, bool, kDirtySecurity, changed)
IMPL_SETTER(EnablePasswordLock, m_enablePasswordLock, bool, kDirtySecurity, changed)
IMPL_SETTER(EnableAuthOnResume, m_enableAuthOnResume, bool, kDirtySecurity, changed)
IMPL_SETTER(EncryptedPassword, m_encryptedPassword, const QString&, kDirtySecurity, changed)

IMPL_SETTER(SyncEnabled, m_syncEnabled, bool, kDirtySync, syncSettingsChanged)
IMPL_SETTER(SyncOnStartup, m_syncOnStartup, bool, kDirtySync, syncSettingsChanged)
IMPL_SETTER(SyncIntervalMinutes, m_syncIntervalMinutes, int, kDirtySync, syncSettingsChanged)
IMPL_SETTER(SyncCustomClientId, m_syncCustomClientId, const QString&, kDirtySync, syncSettingsChanged)
IMPL_SETTER(SyncCustomClientSecret, m_syncCustomClientSecret, const QString&, kDirtySync, syncSettingsChanged)
IMPL_SETTER(SyncCategories, m_syncCategories, const QVariantMap&, kDirtySync, syncSettingsChanged)

IMPL_SETTER(WindowWidth, m_windowWidth, int, kDirtyWindow, windowStateChanged)
IMPL_SETTER(WindowHeight, m_windowHeight, int, kDirtyWindow, windowStateChanged)
IMPL_SETTER(WindowMaximized, m_windowMaximized, bool, kDirtyWindow, windowStateChanged)
IMPL_SETTER(DetailSplitRatio, m_detailSplitRatio, double, kDirtyWindow, windowStateChanged)

#undef IMPL_SETTER

} // namespace acervo
