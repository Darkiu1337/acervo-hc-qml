#include <QtTest>
#include <QFont>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQmlError>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTemporaryDir>

#include "controllers/AppController.h"
#include "controllers/BrowseController.h"
#include "controllers/DetailController.h"
#include "core/AppPaths.h"
#include "core/DatabaseManager.h"
#include "core/I18n.h"
#include "core/OmarchyTheme.h"
#include "core/SecurityManager.h"
#include "core/SettingsManager.h"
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

using namespace acervo;

class AcervoQmlSmokeTest : public QObject {
    Q_OBJECT

private slots:
    void testThemeTokensAndMainQmlLoadsCleanly() {
        QQuickStyle::setStyle(QStringLiteral("Fusion"));

        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        DatabaseManager db;
        QVERIFY(db.open(tmp.filePath(QStringLiteral("smoke.sqlite"))));

        SettingsManager settings(&db);
        settings.load();

        OmarchyTheme omarchyTheme;
        // Verify resolved single-family fonts (no CSS comma-lists!)
        QVERIFY(!omarchyTheme.uiFont().isEmpty());
        QVERIFY(!omarchyTheme.uiFont().contains(QLatin1Char(',')));
        QVERIFY(!omarchyTheme.monoFont().isEmpty());
        QVERIFY(!omarchyTheme.monoFont().contains(QLatin1Char(',')));

        // Verify Rune radius bounds
        QVERIFY(omarchyTheme.controlRadius() >= 4 && omarchyTheme.controlRadius() <= 8);
        QVERIFY(omarchyTheme.panelRadius() >= 6 && omarchyTheme.panelRadius() <= 14);

        // Verify precomputed tokens for dark, light, and omarchy modes
        for (const QString& mode : {QStringLiteral("dark"), QStringLiteral("light"), QStringLiteral("omarchy")}) {
            omarchyTheme.setThemeMode(mode);
            QVERIFY(omarchyTheme.surface().isValid());
            QVERIFY(omarchyTheme.surfaceElevated().isValid());
            QVERIFY(omarchyTheme.surfaceElevatedHover().isValid());
            QVERIFY(omarchyTheme.surfaceElevatedPressed().isValid());
            QVERIFY(omarchyTheme.surfaceRecessed().isValid());
            QVERIFY(omarchyTheme.surfaceHover().isValid());
            QVERIFY(omarchyTheme.ghostPressed().isValid());
            QVERIFY(omarchyTheme.surfaceHighlight().isValid());
            QVERIFY(omarchyTheme.borderSubtle().isValid());
            QVERIFY(omarchyTheme.borderStrong().isValid());
            QVERIFY(omarchyTheme.textSecondary().isValid());
            QVERIFY(omarchyTheme.textMuted().isValid());
            QVERIFY(omarchyTheme.accentForeground().isValid());
            QVERIFY(omarchyTheme.dangerForeground().isValid());
            // Solid elevated surfaces must remain opaque to avoid ColorAnimation flicker
            QCOMPARE(omarchyTheme.surface().alpha(), 255);
            QCOMPARE(omarchyTheme.surfaceElevated().alpha(), 255);
            QCOMPARE(omarchyTheme.surfaceElevatedHover().alpha(), 255);
            QCOMPARE(omarchyTheme.surfaceElevatedPressed().alpha(), 255);
        }
        omarchyTheme.setThemeMode(QStringLiteral("dark"));

        I18n i18n;
        SecurityManager security(&settings);
        CookieJar cookieJar(&db);
        NetworkClient network(&settings, &db, &cookieJar);
        EHClient ehClient(&network, &settings, &cookieJar);
        XlecxClient xlecxClient(&network, &cookieJar, &db);
        NHentaiClient nhentaiClient(&network);
        ArchiveBotClient archiveBot(&network, &settings);
        GoogleSyncClient googleSyncClient(&network);
        ImageCacheManager imageCache(&network);
        ReadProgressService readProgress(&db);
        AlreadyReadService alreadyRead(&db);
        WatchedProgressService watchedProgress(&db);
        HistoryService history(&db);
        LocalFavoriteService localFavorites(&db);
        QuickSearchService quickSearch(&db);
        BlockRuleService blockRules(&db, &settings, &network);
        TagTranslationService tagTranslation(&db, &network, &settings);
        DownloadService downloads(&db, &settings, &network, &ehClient, &xlecxClient, &nhentaiClient, &archiveBot, &readProgress);
        ExternalViewerService externalViewer(&settings, &network, &ehClient);
        NeuralUpscaleService neuralUpscale(&settings, &network);
        GoogleSyncService googleSync(&db, &settings, &cookieJar, &googleSyncClient, &alreadyRead, &localFavorites,
                                     &readProgress, &watchedProgress, &history, &quickSearch, &blockRules);
        ReaderController reader(&db, &settings, &ehClient, &imageCache, &readProgress, &neuralUpscale, &externalViewer);
        BrowseController browse(&settings, &ehClient, &xlecxClient, &nhentaiClient, &alreadyRead, &readProgress,
                                &watchedProgress, &history, &localFavorites, &quickSearch, &blockRules,
                                &tagTranslation, &downloads);
        DetailController detail(&settings, &ehClient, &xlecxClient, &nhentaiClient, &alreadyRead, &readProgress,
                                &watchedProgress, &history, &localFavorites, &blockRules, &tagTranslation,
                                &downloads, &externalViewer, &reader, &browse);
        AppController appController(&settings, &omarchyTheme, &i18n, &cookieJar, &ehClient, &xlecxClient,
                                    &archiveBot, &imageCache, &browse, &detail, &reader);

        QQmlApplicationEngine engine;
        QStringList warnings;
        QObject::connect(&engine, &QQmlApplicationEngine::warnings, &engine,
                         [&warnings](const QList<QQmlError>& list) {
                             for (const QQmlError& e : list) {
                                 warnings.append(e.toString());
                             }
                         });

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

        engine.addImportPath(QStringLiteral("qrc:/"));
        engine.loadFromModule(QStringLiteral("AcervoHC"), QStringLiteral("Main"));

        QCOMPARE(engine.rootObjects().size(), 1);
        auto* win = qobject_cast<QQuickWindow*>(engine.rootObjects().constFirst());
        QVERIFY(win != nullptr);

        // Exercise lazy-loaded views (downloads, history, alreadyRead, settings) to ensure 0 runtime warnings
        for (const QString& tab : {QStringLiteral("downloads"), QStringLiteral("history"),
                                   QStringLiteral("alreadyRead"), QStringLiteral("settings"),
                                   QStringLiteral("home")}) {
            appController.setCurrentTab(tab);
            QCoreApplication::processEvents();
        }

        if (!warnings.isEmpty()) {
            QFAIL(qPrintable(QStringLiteral("QML warnings/errors detected:\n") + warnings.join(QLatin1Char('\n'))));
        }

        win->close();
        QCoreApplication::processEvents();
    }
};

QTEST_MAIN(AcervoQmlSmokeTest)
#include "test_qml_smoke.moc"
