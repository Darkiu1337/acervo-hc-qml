#include "controllers/AppController.h"
#include "controllers/BrowseController.h"
#include "controllers/DetailController.h"
#include "core/AppPaths.h"
#include "core/DatabaseManager.h"
#include "core/I18n.h"
#include "core/Logger.h"
#include "core/OmarchyTheme.h"
#include "core/SecurityManager.h"
#include "core/SettingsManager.h"
#include "core/SingleInstance.h"
#include "core/SvgIconProvider.h"
#include "network/ArchiveBotClient.h"
#include "network/CookieJar.h"
#include "network/EHClient.h"
#include "network/GoogleSyncClient.h"
#include "network/NHentaiClient.h"
#include "network/NetworkClient.h"
#include "network/XlecxClient.h"
#include "reader/AcervoImageProvider.h"
#include "reader/ImageCacheManager.h"
#include "reader/ReaderController.h"
#include "services/AlreadyReadService.h"
#include "services/BlockRuleService.h"
#include "services/DownloadService.h"
#include "services/ExternalViewerService.h"
#include "services/GoogleSyncService.h"
#include "services/HistoryService.h"
#include "services/LocalFavoriteService.h"
#include "services/NeuralUpscaleService.h"
#include "services/QuickSearchService.h"
#include "services/ReadProgressService.h"
#include "services/TagTranslationService.h"
#include "services/WatchedProgressService.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFont>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QSurfaceFormat>
#include <QThreadPool>
#include <QTimer>
#include <QUrl>
#include <iostream>

using namespace acervo;

static QString normalizeUriArg(const QString& raw) {
    const QString s = raw.trimmed();
    if (s.startsWith(QStringLiteral("acervo-hc://"), Qt::CaseInsensitive)) {
        const QString rest = s.mid(12);
        if (rest.startsWith(QStringLiteral("http://")) || rest.startsWith(QStringLiteral("https://"))) {
            return rest;
        }
        return QStringLiteral("https://") + rest;
    }
    return s;
}

static QString parseGalleryArg(const QStringList& args) {
    for (int i = 1; i < args.size(); ++i) {
        const QString& a = args.at(i);
        if ((a == QLatin1String("-g") || a == QLatin1String("--gallery")) && i + 1 < args.size()) {
            return normalizeUriArg(args.at(i + 1));
        }
        if (a.startsWith(QStringLiteral("--gallery="))) {
            return normalizeUriArg(a.mid(10));
        }
        if (a.startsWith(QStringLiteral("http://")) || a.startsWith(QStringLiteral("https://")) ||
            a.startsWith(QStringLiteral("acervo-hc://"), Qt::CaseInsensitive)) {
            return normalizeUriArg(a);
        }
    }
    return {};
}

int main(int argc, char* argv[]) {
    // Force an opaque Wayland/EGL swapchain (no alpha buffer) so tiling compositors
    // like Hyprland never blend the desktop wallpaper through the app window.
    QSurfaceFormat fmt = QSurfaceFormat::defaultFormat();
    fmt.setAlphaBufferSize(0);
    QSurfaceFormat::setDefaultFormat(fmt);
    QQuickWindow::setDefaultAlphaBuffer(false);

    QGuiApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("AcervoHC"));
    app.setApplicationName(QStringLiteral("Acervo H&C"));
    app.setApplicationVersion(QStringLiteral(ACERVO_VERSION_STR));
    app.setDesktopFileName(QStringLiteral("app.acervo.hc"));
    app.setWindowIcon(QIcon(QStringLiteral(":/AcervoHC/assets/icon/acervo-hc_512.png")));

    QQuickStyle::setStyle(QStringLiteral("Fusion"));

    AppPaths::instance().init();
    Logger::instance().init(true, false);

    const QString cliGalleryUrl = parseGalleryArg(app.arguments());
    const QString lookShotPath = qEnvironmentVariable("OMARCHY_LOOK_SCREENSHOT");
    const bool isLookCapture = !lookShotPath.isEmpty();

    // Single-instance IPC inside a private owner-only directory (isolated per dataDir)
    const QString ipcHash = QString::fromLatin1(
        QCryptographicHash::hash(QDir(AppPaths::instance().dataDir()).canonicalPath().toUtf8(), QCryptographicHash::Md5)
            .toHex()
            .left(12));
    const QString runtimeBase = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    const QString ipcDir = !runtimeBase.isEmpty()
                               ? QDir(runtimeBase).filePath(QStringLiteral("app.acervo.hc"))
                               : AppPaths::instance().dataDir();
    QDir().mkpath(ipcDir);
    const QString ipcSocketPath = QDir(ipcDir).filePath(QStringLiteral("ipc.") + ipcHash + QStringLiteral(".sock"));
    SingleInstance singleInstance(ipcSocketPath);
    if (!isLookCapture) {
        if (singleInstance.sendToExisting(cliGalleryUrl.isEmpty() ? QStringLiteral("ACTIVATE") : (QStringLiteral("OPEN:") + cliGalleryUrl))) {
            return 0;
        }
        if (!singleInstance.listen()) {
            ACERVO_LOG_WARN("ipc", QStringLiteral("Failed to listen on single-instance socket: %1").arg(ipcSocketPath));
        }
    }

    // Core services
    DatabaseManager db;
    if (!db.open(AppPaths::instance().dbPath())) {
        std::cerr << "Fatal: failed to open SQLite database at " << AppPaths::instance().dbPath().toStdString() << "\n";
        return 1;
    }
    db.importLegacyGetStorageIfNeeded(AppPaths::instance().legacyGetStoragePath());
    db.pruneExpiredHttpCache();

    SettingsManager settings(&db);
    settings.load();

    OmarchyTheme omarchyTheme;
    omarchyTheme.setFontFamily(settings.fontFamily());
    auto applyAppFont = [&]() {
        const QString family = omarchyTheme.uiFont();
        if (app.font().family() == family
            && app.font().styleStrategy() == QFont::PreferAntialias
            && app.font().hintingPreference() == QFont::PreferNoHinting) {
            return;
        }
        QFont uiFont(family);
        uiFont.setStyleStrategy(QFont::PreferAntialias);
        uiFont.setHintingPreference(QFont::PreferNoHinting);
        app.setFont(uiFont);
    };
    applyAppFont();
    QObject::connect(&settings, &SettingsManager::styleSettingsChanged, &app, [&]() {
        omarchyTheme.setFontFamily(settings.fontFamily());
    });
    QObject::connect(&omarchyTheme, &OmarchyTheme::changed, &app, applyAppFont);
    I18n i18n;
    SecurityManager security(&settings);

    CookieJar cookieJar(&db);
    cookieJar.load();

    NetworkClient network(&settings, &db, &cookieJar);
    EHClient ehClient(&network, &settings, &cookieJar);
    XlecxClient xlecxClient(&network, &cookieJar, &db);
    NHentaiClient nhentaiClient(&network);
    ArchiveBotClient archiveBot(&network, &settings);
    GoogleSyncClient googleSyncClient(&network);

    ImageCacheManager imageCache(&network);

    ReadProgressService readProgress(&db);
    readProgress.load();

    AlreadyReadService alreadyRead(&db);
    alreadyRead.setImageCache(&imageCache);
    alreadyRead.load();

    WatchedProgressService watchedProgress(&db);
    watchedProgress.load();

    HistoryService history(&db);

    LocalFavoriteService localFavorites(&db);
    localFavorites.load();

    QuickSearchService quickSearch(&db);
    quickSearch.load();

    BlockRuleService blockRules(&db, &settings, &network);
    blockRules.load();

    TagTranslationService tagTranslation(&db, &network, &settings);
    tagTranslation.load();

    DownloadService downloads(&db, &settings, &network, &ehClient, &xlecxClient, &nhentaiClient, &archiveBot, &readProgress);
    downloads.load();

    ExternalViewerService externalViewer(&settings, &network, &ehClient);

    NeuralUpscaleService neuralUpscale(&settings, &network);
    neuralUpscale.clearDiskCache();

    GoogleSyncService googleSync(&db, &settings, &cookieJar, &googleSyncClient, &alreadyRead, &localFavorites,
                                 &readProgress, &watchedProgress, &history, &quickSearch, &blockRules);
    googleSync.load();

    ReaderController reader(&db, &settings, &ehClient, &imageCache, &readProgress, &neuralUpscale, &externalViewer);
    BrowseController browse(&settings, &ehClient, &xlecxClient, &nhentaiClient, &alreadyRead, &readProgress,
                            &watchedProgress, &history, &localFavorites, &quickSearch, &blockRules,
                            &tagTranslation, &downloads);
    DetailController detail(&settings, &ehClient, &xlecxClient, &nhentaiClient, &alreadyRead, &readProgress,
                            &watchedProgress, &history, &localFavorites, &blockRules, &tagTranslation,
                            &downloads, &externalViewer, &reader, &browse);
    AppController appController(&settings, &omarchyTheme, &i18n, &cookieJar, &ehClient, &xlecxClient,
                                &archiveBot, &imageCache, &browse, &detail, &reader);

    // Wire cross-controller toast & navigation signals
    QObject::connect(&browse, &BrowseController::toastMessage, &appController,
                     [&](const QString& msg) { appController.showToast(msg); });
    QObject::connect(&detail, &DetailController::toastMessage, &appController,
                     [&](const QString& msg) { appController.showToast(msg); });
    QObject::connect(&reader, &ReaderController::toastMessage, &appController,
                     [&](const QString& msg) { appController.showToast(msg); });
    QObject::connect(&downloads, &DownloadService::toastMessage, &appController,
                     [&](const QString& msg) { appController.showToast(msg); });
    QObject::connect(&externalViewer, &ExternalViewerService::toastMessage, &appController,
                     [&](const QString& msg) { appController.showToast(msg); });
    QObject::connect(&neuralUpscale, &NeuralUpscaleService::toastMessage, &appController,
                     [&](const QString& msg) { appController.showToast(msg); });
    QObject::connect(&googleSync, &GoogleSyncService::toastMessage, &appController,
                     [&](const QString& msg) { appController.showToast(msg); });
    QObject::connect(&tagTranslation, &TagTranslationService::toastMessage, &appController,
                     [&](const QString& msg) { appController.showToast(msg); });

    QObject::connect(&browse, &BrowseController::directOpenUrlRequested, &detail, &DetailController::openByUrl);
    QObject::connect(&browse, &BrowseController::switchTabRequested, &appController, &AppController::setCurrentTab);

    QQmlApplicationEngine engine;
    engine.addImageProvider(QStringLiteral("acervo"), new AcervoImageProvider(&imageCache));
    engine.addImageProvider(QStringLiteral("icon"), new SvgIconProvider());

    auto* ctx = engine.rootContext();
    ctx->setContextProperty(QStringLiteral("Omarchy"), &omarchyTheme);
    ctx->setContextProperty(QStringLiteral("I18n"), &i18n);
    ctx->setContextProperty(QStringLiteral("Settings"), &settings);
    ctx->setContextProperty(QStringLiteral("Security"), &security);
    ctx->setContextProperty(QStringLiteral("Cookies"), &cookieJar);
    ctx->setContextProperty(QStringLiteral("App"), &appController);
    ctx->setContextProperty(QStringLiteral("Browse"), &browse);
    ctx->setContextProperty(QStringLiteral("Detail"), &detail);
    ctx->setContextProperty(QStringLiteral("Reader"), &reader);
    ctx->setContextProperty(QStringLiteral("Downloads"), &downloads);
    ctx->setContextProperty(QStringLiteral("AlreadyRead"), &alreadyRead);
    ctx->setContextProperty(QStringLiteral("WatchedProgress"), &watchedProgress);
    ctx->setContextProperty(QStringLiteral("QuickSearch"), &quickSearch);
    ctx->setContextProperty(QStringLiteral("BlockRules"), &blockRules);
    ctx->setContextProperty(QStringLiteral("TagTranslation"), &tagTranslation);
    ctx->setContextProperty(QStringLiteral("NeuralUpscale"), &neuralUpscale);
    ctx->setContextProperty(QStringLiteral("ExternalViewer"), &externalViewer);
    ctx->setContextProperty(QStringLiteral("GoogleSync"), &googleSync);

    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     []() { QCoreApplication::exit(-1); }, Qt::QueuedConnection);
    engine.addImportPath(QStringLiteral("qrc:/"));
    engine.loadFromModule(QStringLiteral("AcervoHC"), QStringLiteral("Main"));

    // Focus / open URL on IPC message from secondary invocation (respecting Security lock!)
    QString pendingLockedUrl;
    QObject::connect(&security, &SecurityManager::stateChanged, &app, [&]() {
        if (!security.isLocked() && !pendingLockedUrl.isEmpty()) {
            const QString u = pendingLockedUrl;
            pendingLockedUrl.clear();
            appController.openGalleryUrl(u);
        }
    });

    QObject::connect(&singleInstance, &SingleInstance::messageReceived, &app, [&](const QString& payload) {
        for (QWindow* w : app.topLevelWindows()) {
            w->show();
            w->raise();
            w->requestActivate();
        }
        if (payload.startsWith(QStringLiteral("OPEN:"))) {
            const QString targetUrl = payload.mid(5);
            if (security.isLocked()) {
                pendingLockedUrl = targetUrl;
            } else {
                appController.openGalleryUrl(targetUrl);
            }
        }
    });

    // Post-startup tasks
    QTimer::singleShot(150, &app, [&]() {
        browse.ensureTabLoaded(appController.currentTab());
        if (!cliGalleryUrl.isEmpty()) {
            if (security.isLocked()) pendingLockedUrl = cliGalleryUrl;
            else appController.openGalleryUrl(cliGalleryUrl);
        }
        if (!isLookCapture && cookieJar.isEhLoggedIn()) {
            appController.fetchEhProfileAndLimit();
        }
        if (!isLookCapture) {
            blockRules.refreshBuiltInBlockedUsers();
            tagTranslation.autoEnsureDatabase();
            neuralUpscale.refreshGpus();
            imageCache.pruneDiskCacheAsync();
            if (!security.isLocked()) appController.checkClipboard();
        }
    });

    // Offscreen screenshot harness (OMARCHY_LOOK_SCREENSHOT / OMARCHY_LOOK_SIZE / OMARCHY_LOOK_DELAY_MS)
    if (isLookCapture) {
        auto* window = engine.rootObjects().isEmpty()
                           ? nullptr
                           : qobject_cast<QQuickWindow*>(engine.rootObjects().constFirst());
        const QStringList sz = qEnvironmentVariable("OMARCHY_LOOK_SIZE").split(QLatin1Char('x'));
        if (window && sz.size() == 2) {
            const int w = sz[0].toInt();
            const int h = sz[1].toInt();
            if (w > 0 && h > 0) {
                window->setVisibility(QWindow::Windowed);
                window->resize(w, h);
            }
        }
        const int delayMs = qEnvironmentVariableIsSet("OMARCHY_LOOK_DELAY_MS")
                                ? qMax(100, qEnvironmentVariableIntValue("OMARCHY_LOOK_DELAY_MS"))
                                : 1500;
        QTimer::singleShot(delayMs, &app, [window, lookShotPath]() {
            if (window) {
                window->grabWindow().save(lookShotPath);
            }
            QCoreApplication::quit();
        });
    }

    QObject::connect(&app, &QGuiApplication::applicationStateChanged, &app, [&](Qt::ApplicationState state) {
        const bool active = (state == Qt::ApplicationActive);
        security.setWindowActive(active);
        if (active && !isLookCapture && !security.isLocked()) appController.checkClipboard();
    });

    const int rc = app.exec();
    if (!isLookCapture) {
        settings.flushPending();
    }
    neuralUpscale.cancelAllJobs();
    neuralUpscale.clearDiskCache();
    // Ensure detached QtConcurrent jobs finish before stack-allocated services & DB are destroyed
    QThreadPool::globalInstance()->waitForDone(5000);
    return rc;
}
