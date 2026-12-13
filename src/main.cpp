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

#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QCryptographicHash>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSurfaceFormat>
#include <QTimer>

using namespace acervo;

static QString parseGalleryArg(const QStringList& args) {
    for (int i = 1; i < args.size(); ++i) {
        const QString& a = args.at(i);
        if ((a == QLatin1String("-g") || a == QLatin1String("--gallery")) && i + 1 < args.size()) {
            return args.at(i + 1).trimmed();
        }
        if (a.startsWith(QStringLiteral("--gallery="))) {
            return a.mid(10).trimmed();
        }
        if (a.startsWith(QStringLiteral("http://")) || a.startsWith(QStringLiteral("https://"))) {
            return a.trimmed();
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

    // Single-instance IPC (isolated per dataDir so tests/portable runs don't collide)
    const QString ipcHash = QString::fromLatin1(
        QCryptographicHash::hash(AppPaths::instance().dataDir().toUtf8(), QCryptographicHash::Md5).toHex().left(12));
    SingleInstance singleInstance(QStringLiteral("app.acervo.hc.ipc.") + ipcHash);
    if (singleInstance.sendToExisting(cliGalleryUrl.isEmpty() ? QStringLiteral("ACTIVATE") : (QStringLiteral("OPEN:") + cliGalleryUrl))) {
        return 0;
    }
    singleInstance.listen();

    // Core services
    DatabaseManager db;
    db.open(AppPaths::instance().dbPath());
    db.importLegacyGetStorageIfNeeded(AppPaths::instance().legacyGetStoragePath());
    db.pruneExpiredHttpCache();

    SettingsManager settings(&db);
    settings.load();

    OmarchyTheme omarchyTheme;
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

    // Focus / open URL on IPC message from secondary invocation
    QObject::connect(&singleInstance, &SingleInstance::messageReceived, &app, [&](const QString& payload) {
        for (QWindow* w : app.topLevelWindows()) {
            w->show();
            w->raise();
            w->requestActivate();
        }
        if (payload.startsWith(QStringLiteral("OPEN:"))) {
            appController.openGalleryUrl(payload.mid(5));
        }
    });

    // Post-startup tasks
    QTimer::singleShot(150, &app, [&]() {
        browse.ensureTabLoaded(appController.currentTab());
        if (!cliGalleryUrl.isEmpty()) {
            appController.openGalleryUrl(cliGalleryUrl);
        }
        if (cookieJar.isEhLoggedIn()) {
            appController.fetchEhProfileAndLimit();
        }
        blockRules.refreshBuiltInBlockedUsers();
        neuralUpscale.refreshGpus();
        appController.checkClipboard();
    });

    QObject::connect(&app, &QGuiApplication::applicationStateChanged, &app, [&](Qt::ApplicationState state) {
        const bool active = (state == Qt::ApplicationActive);
        security.setWindowActive(active);
        if (active) appController.checkClipboard();
    });

    const int rc = app.exec();
    settings.flushPending();
    neuralUpscale.cancelAllJobs();
    neuralUpscale.clearDiskCache();
    return rc;
}
