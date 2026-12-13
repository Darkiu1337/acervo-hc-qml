#include <QtTest>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

#include "core/AppPaths.h"
#include "core/DatabaseManager.h"
#include "core/Logger.h"
#include "core/OmarchyTheme.h"
#include "core/SecurityManager.h"
#include "core/SettingsManager.h"
#include "models/GalleryTypes.h"
#include "network/EHParser.h"
#include "network/GoogleSyncClient.h"
#include "network/NHentaiClient.h"
#include "network/XlecxParser.h"
#include "services/BlockRuleService.h"
#include "services/DownloadService.h"
#include "services/GalleryIdentityMatcher.h"
#include "services/GoogleSyncService.h"
#include "services/NeuralUpscaleService.h"
#include "services/ReadProgressService.h"

using namespace acervo;

class AcervoTests : public QObject {
    Q_OBJECT

private slots:
    void testUrlParsing() {
        auto eh = ParsedGalleryUrl::tryParse(QStringLiteral("https://e-hentai.org/g/1234567/abcdef0123/"));
        QVERIFY(eh.has_value());
        QCOMPARE(eh->source, GallerySource::EH);
        QCOMPARE(eh->gid, 1234567LL);
        QCOMPARE(eh->token, QStringLiteral("abcdef0123"));
        QVERIFY(!eh->isEx);

        auto ex = ParsedGalleryUrl::tryParse(QStringLiteral("https://exhentai.org/g/98765/1234567890"));
        QVERIFY(ex.has_value());
        QVERIFY(ex->isEx);

        auto xl = ParsedGalleryUrl::tryParse(QStringLiteral("https://xlecx.one/65195-some-comic.html"));
        QVERIFY(xl.has_value());
        QCOMPARE(xl->source, GallerySource::Xlecx);
        QCOMPARE(xl->gid, kXlecxGidOffset + 65195LL);

        auto nh = ParsedGalleryUrl::tryParse(QStringLiteral("https://nhentai.net/g/699178/"));
        QVERIFY(nh.has_value());
        QCOMPARE(nh->source, GallerySource::NHentai);
        QCOMPARE(nh->gid, kNHentaiGidOffset + 699178LL);

        auto nhCode = NHentaiClient::tryParseDirectCode(QStringLiteral("#699178"));
        QVERIFY(nhCode.has_value());
        QCOMPARE(*nhCode, 699178LL);
    }

    void testEHParser() {
        QCOMPARE(EHParser::parseRatingFromStyle(QStringLiteral("background-position:0px -1px")), 5.0);
        QCOMPARE(EHParser::parseRatingFromStyle(QStringLiteral("background-position:-16px -21px")), 3.5);
        QCOMPARE(EHParser::favoriteIndexFromBorderColor(QStringLiteral("f00")), 1);
        QCOMPARE(EHParser::unescapeHtml(QStringLiteral("A &amp; B &#039;C&#039; &#x2605;")), QStringLiteral("A & B 'C' ★"));

        const QString imgHtml = QStringLiteral(
            "<img id=\"img\" src=\"https://example.hath.network/h/123/page.jpg\" style=\"height:1800px;width:1280px\">"
            "<a id=\"loadfail\" onclick=\"return nl('999-abc')\"></a>"
            "<a href=\"https://e-hentai.org/fullimg/123/orig.png\">Download original 2400 x 3400</a>"
            "<a href=\"https://e-hentai.org/?f_shash=deadbeef1234\"></a>");
        const auto info = EHParser::parseImagePage(imgHtml);
        QVERIFY(info.error.isEmpty());
        QCOMPARE(info.width, 1280);
        QCOMPARE(info.height, 1800);
        QCOMPARE(info.reloadKey, QStringLiteral("999-abc"));
        QCOMPARE(info.imageHash, QStringLiteral("deadbeef1234"));
        QCOMPARE(info.originalWidth, 2400);
    }

    void testXlecxParser() {
        XlecxFilter f;
        f.categoryId = 13;
        f.artist = QStringLiteral("john doe");
        f.includeTags = {QStringLiteral("full-color")};
        f.excludeTags = {QStringLiteral("furry")};
        f.sort = QStringLiteral("rating");
        f.order = QStringLiteral("desc");
        const QString path = XlecxParser::buildFilterPath(f, 2);
        QVERIFY(path.contains(QStringLiteral("!n.m.tags=furry")));
        QVERIFY(path.contains(QStringLiteral("cat=13")));
        QVERIFY(path.contains(QStringLiteral("sort=rating/order=desc/page/2/")));

        const QString listingHtml = QStringLiteral(
            "<a class=\"thumb thumb--model\" href=\"https://xlecx.one/100-video.html\"><h3>Vid</h3><img src=\"/v.jpg\"><div class=\"thumb__label--time\">04:12</div></a>"
            "<a class=\"thumb thumb--model\" href=\"https://xlecx.one/101-comic.html\"><h3>Great Comic</h3><img src=\"/c.jpg\"><div class=\"thumb__label--time\">24 img</div></a>"
            "<a href=\"/page/2/\">Next</a>");
        const auto page = XlecxParser::parseListing(listingHtml, 1);
        QCOMPARE(page.galleries.size(), 1);
        QCOMPARE(page.galleries.first().gid, kXlecxGidOffset + 101LL);
        QCOMPARE(page.galleries.first().pageCount, 24);
        QVERIFY(page.hasMore);
    }

    void testNHentaiParser() {
        const QByteArray json = R"({
            "id": 555123,
            "upload_date": 1700000000,
            "num_pages": 2,
            "num_favorites": 420,
            "title": {"english": "[Artist] Sample Title [English]", "japanese": "サンプル", "pretty": "Sample Title"},
            "cover": {"path": "galleries/1/cover.jpg"},
            "thumbnail": {"path": "galleries/1/thumb.jpg"},
            "tags": [
                {"id": 1, "type": "artist", "name": "sample artist", "count": 10},
                {"id": 2, "type": "language", "name": "english", "count": 100},
                {"id": 3, "type": "category", "name": "doujinshi", "count": 999}
            ],
            "pages": [
                {"number": 1, "path": "galleries/1/1.jpg", "thumbnail": "galleries/1/1t.jpg", "width": 1200, "height": 1700},
                {"number": 2, "path": "galleries/1/2.jpg", "thumbnail": "galleries/1/2t.jpg", "width": 1200, "height": 1700}
            ]
        })";
        auto det = NHentaiClient::parseDetailJson(json, {QStringLiteral("https://i1.nhentai.net")}, {QStringLiteral("https://t1.nhentai.net")});
        QVERIFY(det.has_value());
        QCOMPARE(det->gallery.gid, kNHentaiGidOffset + 555123LL);
        QCOMPARE(det->gallery.category, QStringLiteral("Doujinshi"));
        QCOMPARE(det->gallery.language, QStringLiteral("english"));
        QCOMPARE(det->thumbnails.size(), 2);
        QCOMPARE(det->thumbnails.first().fullUrl, QStringLiteral("https://i1.nhentai.net/galleries/1/1.jpg"));
    }

    void testIdentityMatcherAndCoverHash() {
        Gallery gEh;
        gEh.gid = 1001;
        gEh.source = GallerySource::EH;
        gEh.title = QStringLiteral("[Circle Alpha (Jane Doe)] Midnight Adventure Ch. 1 [English]");
        gEh.pageCount = 32;

        Gallery gNh;
        gNh.gid = kNHentaiGidOffset + 42;
        gNh.source = GallerySource::NHentai;
        gNh.title = QStringLiteral("(C103) [Jane Doe] Midnight Adventure 1 | 真夜中の冒険 [Portuguese]");
        gNh.pageCount = 33;

        Gallery gSequel;
        gSequel.gid = kNHentaiGidOffset + 43;
        gSequel.source = GallerySource::NHentai;
        gSequel.title = QStringLiteral("[Jane Doe] Midnight Adventure 2 [English]");
        gSequel.pageCount = 32;

        const auto idEh = GalleryIdentity::extract(gEh);
        const auto idNh = GalleryIdentity::extract(gNh);
        const auto idSeq = GalleryIdentity::extract(gSequel);

        QVERIFY(GalleryIdentityMatcher::match(idEh, idNh).matched);
        QVERIFY(!GalleryIdentityMatcher::match(idEh, idSeq).matched); // Sequel lock!

        // Test 128-bit perceptual dHash
        QImage img(64, 64, QImage::Format_RGB32);
        for (int y = 0; y < 64; ++y) {
            for (int x = 0; x < 64; ++x) {
                const int v = ((x * 4 + y * 3) ^ ((x / 8) * 37)) & 255;
                img.setPixelColor(x, y, QColor(v, (v + 50) & 255, (255 - v)));
            }
        }
        auto h1 = CoverPerceptualHash::computeFromImage(img);
        QVERIFY(h1.has_value());
        QCOMPARE(h1->toHex().size(), 32);
        auto h2 = CoverPerceptualHash::fromHex(h1->toHex());
        QVERIFY(h2.has_value());
        QCOMPARE(h1->hammingDistance(*h2), 0);
    }

    void testNeuralScaleGuard() {
        // Auto mode skips >= 2400px wide
        QCOMPARE(NeuralUpscaleService::computeEffectiveScale(0, 0, 2600, 3600), 0);
        // Auto mode uses 3x for < 900px on Real-CUGAN SE (max 4x)
        QCOMPARE(NeuralUpscaleService::computeEffectiveScale(0, 0, 720, 1024), 3);
        // Auto mode uses 2x for 1280px
        QCOMPARE(NeuralUpscaleService::computeEffectiveScale(0, 0, 1280, 1800), 2);
        // SPAN 2x model clamps 4x request to 2x
        QCOMPARE(NeuralUpscaleService::computeEffectiveScale(2, 4, 800, 1200), 2);
    }

    void testGzipAndSyncMerge() {
        const QByteArray orig = QByteArray("{\"hello\":\"acervo\",\"count\":12345}").repeated(20);
        const QByteArray gz = GoogleSyncClient::gzipCompress(orig);
        QVERIFY(gz.size() < orig.size());
        QCOMPARE(GoogleSyncClient::gzipDecompress(gz), orig);

        const auto creds = GoogleSyncClient::parseCredentialsText(
            QStringLiteral(R"({"installed":{"client_id":"123.apps.googleusercontent.com","client_secret":"GOCSPX-secret99"}})"));
        QCOMPARE(creds.first, QStringLiteral("123.apps.googleusercontent.com"));
        QCOMPARE(creds.second, QStringLiteral("GOCSPX-secret99"));

        QJsonObject local{{QStringLiteral("alreadyRead"), QJsonObject{{QStringLiteral("items"), QJsonArray{
            QJsonObject{{QStringLiteral("gid"), 10}, {QStringLiteral("title"), QStringLiteral("A")}, {QStringLiteral("coverHash"), QString()}}
        }}}}};
        QJsonObject remote{{QStringLiteral("alreadyRead"), QJsonObject{{QStringLiteral("items"), QJsonArray{
            QJsonObject{{QStringLiteral("gid"), 10}, {QStringLiteral("title"), QStringLiteral("A")}, {QStringLiteral("coverHash"), QStringLiteral("abcd")}},
            QJsonObject{{QStringLiteral("gid"), 20}, {QStringLiteral("title"), QStringLiteral("B")}}
        }}}}};
        const auto merged = GoogleSyncService::mergePayloads(local, remote, {{QStringLiteral("alreadyRead"), true}});
        const auto items = merged.value(QStringLiteral("alreadyRead")).toObject().value(QStringLiteral("items")).toArray();
        QCOMPARE(items.size(), 2);
        QCOMPARE(items.at(0).toObject().value(QStringLiteral("coverHash")).toString(), QStringLiteral("abcd"));
    }

    void testDatabaseRoundtrip() {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        DatabaseManager db;
        QVERIFY(db.open(tmp.filePath(QStringLiteral("test.sqlite"))));
        QVERIFY(db.setConfig(QStringLiteral("testKey"), QStringLiteral("hello"), QStringLiteral("sub1")));
        QCOMPARE(db.getConfig(QStringLiteral("testKey"), QStringLiteral("sub1")).value_or(QString()), QStringLiteral("hello"));

        QVERIFY(db.upsertHistory(42, QStringLiteral("{\"gid\":42,\"title\":\"Test\"}"), QStringLiteral("2026-01-01")));
        QCOMPARE(db.countHistory(), 1);
    }

    void testGalleryVariantMapSourceRoundtrip() {
        Gallery x;
        x.gid = kXlecxGidOffset + 47560;
        x.source = GallerySource::Xlecx;
        x.title = QStringLiteral("Test Xlecx");
        const Gallery x2 = Gallery::fromJson(QJsonObject::fromVariantMap(x.toVariantMap()));
        QCOMPARE(x2.source, GallerySource::Xlecx);

        Gallery n;
        n.gid = kNHentaiGidOffset + 705406;
        n.source = GallerySource::NHentai;
        n.title = QStringLiteral("Test NHentai");
        const Gallery n2 = Gallery::fromJson(QJsonObject::fromVariantMap(n.toVariantMap()));
        QCOMPARE(n2.source, GallerySource::NHentai);
    }

    void testEHParserFixes() {
        // Single-pass HTML unescape (no double-unescape) & non-BMP code point (emoji)
        QCOMPARE(EHParser::unescapeHtml(QStringLiteral("&amp;lt;b&amp;gt;")), QStringLiteral("&lt;b&gt;"));
        QCOMPARE(EHParser::unescapeHtml(QStringLiteral("&#x1F525;")), QString::fromUtf8("\xF0\x9F\x94\xA5"));

        // Sprite #0 at offset 0 0 must NOT be classified as isLarge=true
        const QString thumbHtml = QStringLiteral(
            "<div id=\"gdt\">"
            "<a href=\"https://e-hentai.org/s/aaaaaaaaaa/12345-1\"><div style=\"width:100px;height:144px;background:transparent url(https://ehgt.org/m/sprite.jpg) 0 0 no-repeat\"></div></a>"
            "<a href=\"https://e-hentai.org/s/bbbbbbbbbb/12345-2\"><div style=\"width:100px;height:144px;background:transparent url(https://ehgt.org/m/sprite.jpg) -100px 0 no-repeat\"></div></a>"
            "</div>");
        const auto thumbs = EHParser::parseThumbnails(thumbHtml, 12345, false, 0);
        QCOMPARE(thumbs.size(), 2);
        QVERIFY(!thumbs.at(0).isLarge);
        QCOMPARE(thumbs.at(0).offsetX, 0);
        QVERIFY(!thumbs.at(1).isLarge);
        QCOMPARE(thumbs.at(1).offsetX, 100);

        // Sad Panda GIF detection
        QVERIFY(!EHParser::detectSiteError(200, QStringLiteral("GIF89a...")).isEmpty());
    }

    void testSecurityManagerPbkdf2AndUpgrade() {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        DatabaseManager db;
        QVERIFY(db.open(tmp.filePath(QStringLiteral("sec.sqlite"))));
        SettingsManager settings(&db);
        SecurityManager sec(&settings);

        sec.setPassword(QStringLiteral("my-secret-pass"));
        QVERIFY(settings.encryptedPassword().startsWith(QStringLiteral("pbkdf2$")));
        sec.lockNow();
        QVERIFY(sec.isLocked());

        // Locked state must block setPassword/clearPassword
        sec.clearPassword();
        QVERIFY(sec.isLocked());
        QVERIFY(sec.hasPassword());

        QVERIFY(!sec.unlock(QStringLiteral("wrong")));
        QVERIFY(sec.isLocked());
        QVERIFY(sec.unlock(QStringLiteral("my-secret-pass")));
        QVERIFY(!sec.isLocked());

        // Legacy unsalted sha256 hash should unlock and auto-upgrade to PBKDF2
        const QString legacy = QStringLiteral("sha256:") +
            QString::fromLatin1(QCryptographicHash::hash(QByteArray("legacy123"), QCryptographicHash::Sha256).toHex());
        settings.setEncryptedPassword(legacy);
        sec.lockNow();
        QVERIFY(sec.unlock(QStringLiteral("legacy123")));
        QVERIFY(settings.encryptedPassword().startsWith(QStringLiteral("pbkdf2$")));
    }

    void testLoggerPathTraversalBlocked() {
        QVERIFY(Logger::instance().readLogFile(QStringLiteral("/etc/passwd")).isEmpty());
        QVERIFY(Logger::instance().readLogFile(QStringLiteral("../db.sqlite")).isEmpty());
    }

    void testBlockRuleNotContainDeMorgan() {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        DatabaseManager db;
        QVERIFY(db.open(tmp.filePath(QStringLiteral("br.sqlite"))));
        SettingsManager settings(&db);
        BlockRuleService br(&db, &settings, nullptr);
        br.load();

        Gallery g;
        g.gid = 100;
        g.title = QStringLiteral("Great English Manga");
        g.altTitle = QStringLiteral("素晴らしい漫画");

        // Title DOES contain "English", so a "notContain English" rule must NOT block it
        br.addSimpleRule(0, 0, 60, QStringLiteral("English"));
        QVERIFY(!br.isGalleryBlocked(g));

        // Neither title nor altTitle contains "Nonexistent", so a "notContain Nonexistent" rule MUST block it
        br.addSimpleRule(0, 0, 60, QStringLiteral("Nonexistent"));
        QVERIFY(br.isGalleryBlocked(g));
    }

    void testReadProgressPageZeroIdempotent() {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        DatabaseManager db;
        QVERIFY(db.open(tmp.filePath(QStringLiteral("prog.sqlite"))));
        ReadProgressService rp(&db);
        rp.load();

        int emits = 0;
        QObject::connect(&rp, &ReadProgressService::progressChanged, [&emits]() { ++emits; });
        rp.setProgress(12345, 0);
        rp.setProgress(12345, 0);
        QCOMPARE(emits, 0);

        rp.setProgress(12345, 5);
        QCOMPARE(emits, 1);
        rp.setProgress(12345, 5);
        QCOMPARE(emits, 1);
        rp.setProgress(12345, 0);
        QCOMPARE(emits, 2);
        rp.setProgress(12345, 0);
        QCOMPARE(emits, 2);
    }

    void testStableLocalGidAndIdentityFixes() {
        const qint64 g1 = DownloadService::stableLocalGid(QStringLiteral("/tmp/some/local/gallery"));
        const qint64 g2 = DownloadService::stableLocalGid(QStringLiteral("/tmp/some/local/gallery"));
        QCOMPARE(g1, g2);
        QVERIFY(g1 >= 1000000000LL && g1 < kNHentaiGidOffset);
        QCOMPARE(AppPaths::sanitizeFileName(QStringLiteral("abc"), 0), QStringLiteral("gallery"));

        // Year in parens should NOT trigger sequel lock
        Gallery a, b;
        a.gid = 1; a.source = GallerySource::EH; a.title = QStringLiteral("[Jane Doe] Summer Story (2024) [English]"); a.pageCount = 24;
        b.gid = kNHentaiGidOffset + 1; b.source = GallerySource::NHentai; b.title = QStringLiteral("[Jane Doe] Summer Story [Portuguese]"); b.pageCount = 24;
        QVERIFY(GalleryIdentityMatcher::match(GalleryIdentity::extract(a), GalleryIdentity::extract(b)).matched);
    }
};

QTEST_GUILESS_MAIN(AcervoTests)
#include "test_main.moc"
