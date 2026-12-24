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
#include "models/GalleryListModel.h"
#include "models/GalleryTypes.h"
#include "network/EHParser.h"
#include "network/GoogleSyncClient.h"
#include "network/NHentaiClient.h"
#include "network/XlecxParser.h"
#include "reader/AcervoImageProvider.h"
#include "reader/ImageCacheManager.h"
#include "services/AlreadyReadService.h"
#include "services/BlockRuleService.h"
#include "services/TagTranslationService.h"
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

    void testFlutterGalleryHistoryModelParsingAndRoundtrip() {
        // Real Flutter GalleryHistoryModel shape: NO "gid", NO "token", string "tags"
        const QJsonObject nhObj{
            {QStringLiteral("galleryUrl"), QStringLiteral("https://nhentai.net/g/703823/")},
            {QStringLiteral("title"), QStringLiteral("NH Sample")},
            {QStringLiteral("category"), QStringLiteral("Doujinshi")},
            {QStringLiteral("coverUrl"), QStringLiteral("https://t.nhentai.net/galleries/1/cover.jpg")},
            {QStringLiteral("pageCount"), 32},
            {QStringLiteral("rating"), 4.5},
            {QStringLiteral("language"), QStringLiteral("english")},
            {QStringLiteral("uploader"), QString()},
            {QStringLiteral("publishTime"), QStringLiteral("2026-12-01")},
            {QStringLiteral("isExpunged"), false},
            {QStringLiteral("tags"), QJsonArray{QStringLiteral("language:english"), QStringLiteral("artist:alice"), QStringLiteral("sole female")}},
            {QStringLiteral("coverHash"), QStringLiteral("0123456789abcdef0123456789abcdef")},
        };
        const Gallery nh = Gallery::fromJson(nhObj);
        QCOMPARE(nh.gid, kNHentaiGidOffset + 703823LL);
        QCOMPARE(nh.source, GallerySource::NHentai);
        QCOMPARE(nh.token, QStringLiteral("nhentai"));
        QCOMPARE(nh.tags.size(), 3);
        QCOMPARE(nh.tags[0].ns, QStringLiteral("language"));
        QCOMPARE(nh.tags[0].key, QStringLiteral("english"));
        QCOMPARE(nh.tags[2].ns, QString());
        QCOMPARE(nh.tags[2].key, QStringLiteral("sole female"));

        const QJsonObject ehObj{
            {QStringLiteral("galleryUrl"), QStringLiteral("https://exhentai.org/g/4328681/cc33a6845c/")},
            {QStringLiteral("title"), QStringLiteral("EH Sample")},
            {QStringLiteral("tags"), QJsonArray{QStringLiteral("parody:original")}},
        };
        const Gallery eh = Gallery::fromJson(ehObj);
        QCOMPARE(eh.gid, 4328681LL);
        QCOMPARE(eh.token, QStringLiteral("cc33a6845c"));
        QCOMPARE(eh.source, GallerySource::EH);

        // Verify Flutter-compatible serialization always provides non-null strings and string tags
        const QJsonObject histJson = nh.toFlutterHistoryJson();
        QVERIFY(histJson.value(QStringLiteral("galleryUrl")).isString());
        QVERIFY(histJson.value(QStringLiteral("language")).isString());
        QVERIFY(histJson.value(QStringLiteral("uploader")).isString());
        QVERIFY(histJson.value(QStringLiteral("publishTime")).isString());
        QVERIFY(histJson.value(QStringLiteral("tags")).isArray());
        QCOMPARE(histJson.value(QStringLiteral("tags")).toArray().first().toString(), QStringLiteral("language:english"));

        const QJsonObject favJson = nh.toFlutterGalleryJson();
        QVERIFY(favJson.value(QStringLiteral("cover")).isObject());
        QVERIFY(favJson.value(QStringLiteral("tags")).isObject());
        QVERIFY(favJson.value(QStringLiteral("externalTags")).isArray());
        const Gallery reparsedFav = Gallery::fromJson(favJson);
        QCOMPARE(reparsedFav.gid, nh.gid);
        QCOMPARE(reparsedFav.coverUrl, nh.coverUrl);
    }

    void testFlutterGoogleSyncPayloadMergeCompatibility() {
        // Remote snapshot shaped exactly like Flutter's GoogleSyncPayload v1
        const QJsonObject flutterAlreadyReadItem{
            {QStringLiteral("galleryUrl"), QStringLiteral("https://nhentai.net/g/703823/")},
            {QStringLiteral("title"), QStringLiteral("Flutter Read 1")},
            {QStringLiteral("category"), QStringLiteral("Doujinshi")},
            {QStringLiteral("coverUrl"), QStringLiteral("https://example.com/1.jpg")},
            {QStringLiteral("pageCount"), 20},
            {QStringLiteral("rating"), 4.5},
            {QStringLiteral("language"), QStringLiteral("english")},
            {QStringLiteral("uploader"), QString()},
            {QStringLiteral("publishTime"), QStringLiteral("2026-12-01")},
            {QStringLiteral("isExpunged"), false},
            {QStringLiteral("tags"), QJsonArray{QStringLiteral("language:english")}},
        };
        const QJsonObject qmlAlreadyReadItem{
            {QStringLiteral("gid"), 999001},
            {QStringLiteral("token"), QStringLiteral("abcdef1234")},
            {QStringLiteral("galleryUrl"), QStringLiteral("https://e-hentai.org/g/999001/abcdef1234/")},
            {QStringLiteral("title"), QStringLiteral("QML Read 2")},
            {QStringLiteral("category"), QStringLiteral("Manga")},
            {QStringLiteral("coverUrl"), QStringLiteral("https://example.com/2.jpg")},
            {QStringLiteral("pageCount"), 10},
            {QStringLiteral("rating"), 4.0},
            {QStringLiteral("tags"), QJsonArray{}},
        };

        const QJsonObject remote{
            {QStringLiteral("schemaVersion"), 1},
            {QStringLiteral("alreadyRead"), QJsonObject{
                {QStringLiteral("updatedAtMs"), 1000},
                {QStringLiteral("items"), QJsonArray{flutterAlreadyReadItem}},
                {QStringLiteral("deletedIds"), QJsonObject{{QStringLiteral("55"), 900}}},
            }},
            {QStringLiteral("readProgress"), QJsonObject{
                {QStringLiteral("4328681"), QJsonObject{{QStringLiteral("value"), QStringLiteral("17")}, {QStringLiteral("updatedAtMs"), 2000}}},
            }},
            {QStringLiteral("history"), QJsonObject{
                {QStringLiteral("updatedAtMs"), 2000},
                {QStringLiteral("items"), QJsonArray{QJsonObject{
                    {QStringLiteral("gid"), 4328681},
                    {QStringLiteral("jsonBody"), QString::fromUtf8(QJsonDocument(flutterAlreadyReadItem).toJson(QJsonDocument::Compact))},
                    {QStringLiteral("lastReadTime"), QStringLiteral("2026-12-08 20:07:12.000")},
                }}},
            }},
            {QStringLiteral("quickSearch"), QJsonObject{
                {QStringLiteral("updatedAtMs"), 2000},
                {QStringLiteral("entries"), QJsonObject{{QStringLiteral("FavQuery"), QJsonObject{{QStringLiteral("keyword"), QStringLiteral("english")}}}}},
                {QStringLiteral("deletedNames"), QJsonObject{}},
            }},
            {QStringLiteral("searchHistory"), QJsonObject{
                {QStringLiteral("updatedAtMs"), 2000},
                {QStringLiteral("items"), QJsonArray{QStringLiteral("remote term")}},
            }},
            {QStringLiteral("ehAccount"), QJsonObject{
                {QStringLiteral("updatedAtMs"), 2000},
                {QStringLiteral("cookiesJson"), QStringLiteral("[\"ipb_member_id=123; Path=/\", \"ipb_pass_hash=deadbeef; Path=/\"]")},
            }},
        };

        const QJsonObject local{
            {QStringLiteral("schemaVersion"), 1},
            {QStringLiteral("sourceDeviceId"), QStringLiteral("qml-test")},
            {QStringLiteral("alreadyRead"), QJsonObject{
                {QStringLiteral("updatedAtMs"), 3000},
                {QStringLiteral("items"), QJsonArray{qmlAlreadyReadItem}},
            }},
            {QStringLiteral("readProgress"), QJsonObject{
                {QStringLiteral("4328681"), QJsonObject{{QStringLiteral("value"), QStringLiteral("5")}, {QStringLiteral("updatedAtMs"), 1000}}},
            }},
            {QStringLiteral("history"), QJsonObject{
                {QStringLiteral("updatedAtMs"), 3000},
                {QStringLiteral("items"), QJsonArray{qmlAlreadyReadItem}},
            }},
            {QStringLiteral("quickSearch"), QJsonObject{
                {QStringLiteral("updatedAtMs"), 3000},
                {QStringLiteral("entries"), QJsonObject{{QStringLiteral("LocalQuery"), QJsonObject{{QStringLiteral("keyword"), QStringLiteral("manga")}}}}},
            }},
            {QStringLiteral("searchHistory"), QJsonObject{
                {QStringLiteral("updatedAtMs"), 3000},
                {QStringLiteral("items"), QJsonArray{QStringLiteral("local term")}},
            }},
            {QStringLiteral("ehAccount"), QJsonObject{
                {QStringLiteral("updatedAtMs"), 0},
            }},
        };

        const QJsonObject merged = GoogleSyncService::mergePayloads(local, remote, {});

        // Both Flutter (no gid) and QML alreadyRead items MUST be present
        const QJsonArray arItems = merged.value(QStringLiteral("alreadyRead")).toObject().value(QStringLiteral("items")).toArray();
        QCOMPARE(arItems.size(), 2);
        QCOMPARE(merged.value(QStringLiteral("alreadyRead")).toObject().value(QStringLiteral("deletedIds")).toObject().value(QStringLiteral("55")).toInt(), 900);

        // String readProgress "17" with newer timestamp MUST win over local "5"
        const QJsonObject rpEntry = merged.value(QStringLiteral("readProgress")).toObject().value(QStringLiteral("4328681")).toObject();
        QCOMPARE(rpEntry.value(QStringLiteral("value")).toString(), QStringLiteral("17"));

        // History MUST preserve both Flutter SyncHistoryEntry and QML entry in SyncHistoryEntry format
        const QJsonArray hItems = merged.value(QStringLiteral("history")).toObject().value(QStringLiteral("items")).toArray();
        QCOMPARE(hItems.size(), 2);
        QVERIFY(hItems[0].toObject().contains(QStringLiteral("jsonBody")));

        // QuickSearch & SearchHistory MUST keep Flutter wrapper structure
        const QJsonObject qsEntries = merged.value(QStringLiteral("quickSearch")).toObject().value(QStringLiteral("entries")).toObject();
        QVERIFY(qsEntries.contains(QStringLiteral("FavQuery")));
        QVERIFY(qsEntries.contains(QStringLiteral("LocalQuery")));
        const QJsonArray shItems = merged.value(QStringLiteral("searchHistory")).toObject().value(QStringLiteral("items")).toArray();
        QCOMPARE(shItems.size(), 2);

        // Logged-out local ehAccount must NOT wipe out logged-in remote Flutter ehAccount
        QVERIFY(!merged.value(QStringLiteral("ehAccount")).toObject().value(QStringLiteral("cookiesJson")).toString().isEmpty());
    }

    void testLegacyGetStorageAlreadyReadRecovery() {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        DatabaseManager db;
        QVERIFY(db.open(tmp.filePath(QStringLiteral("recover.sqlite"))));

        // Simulate a user who already migrated earlier and ended up with 1 QML entry
        db.setConfig(QStringLiteral("qtLegacyGsImported"), QStringLiteral("1"), QString(), false);
        db.setConfig(QStringLiteral("alreadyReadGalleries"),
                     QStringLiteral("[{\"gid\":999001,\"token\":\"abcdef1234\",\"galleryUrl\":\"https://e-hentai.org/g/999001/abcdef1234/\",\"title\":\"QML Item\"}]"),
                     QString(), false);

        // Create legacy Flutter acervo_hc.gs containing Flutter GalleryHistoryModel entries (no gid)
        const QString gsPath = tmp.filePath(QStringLiteral("acervo_hc.gs"));
        QFile gs(gsPath);
        QVERIFY(gs.open(QIODevice::WriteOnly));
        const QJsonObject gsRoot{
            {QStringLiteral("alreadyReadGalleries"), QJsonArray{
                QJsonObject{
                    {QStringLiteral("galleryUrl"), QStringLiteral("https://nhentai.net/g/703823/")},
                    {QStringLiteral("title"), QStringLiteral("Legacy NH")},
                    {QStringLiteral("category"), QStringLiteral("Doujinshi")},
                    {QStringLiteral("coverUrl"), QString()},
                    {QStringLiteral("pageCount"), 20},
                    {QStringLiteral("rating"), 4.5},
                    {QStringLiteral("language"), QStringLiteral("english")},
                    {QStringLiteral("uploader"), QString()},
                    {QStringLiteral("publishTime"), QStringLiteral("2026-12-01")},
                    {QStringLiteral("isExpunged"), false},
                    {QStringLiteral("tags"), QJsonArray{QStringLiteral("language:english")}},
                },
                QJsonObject{
                    {QStringLiteral("galleryUrl"), QStringLiteral("https://exhentai.org/g/4328681/cc33a6845c/")},
                    {QStringLiteral("title"), QStringLiteral("Legacy EX")},
                    {QStringLiteral("category"), QStringLiteral("Manga")},
                    {QStringLiteral("coverUrl"), QString()},
                    {QStringLiteral("pageCount"), 30},
                    {QStringLiteral("rating"), 4.8},
                    {QStringLiteral("language"), QStringLiteral("portuguese")},
                    {QStringLiteral("uploader"), QStringLiteral("u")},
                    {QStringLiteral("publishTime"), QStringLiteral("2026-12-02")},
                    {QStringLiteral("isExpunged"), false},
                    {QStringLiteral("tags"), QJsonArray{QStringLiteral("language:portuguese")}},
                },
            }},
        };
        gs.write(QJsonDocument(gsRoot).toJson(QJsonDocument::Compact));
        gs.close();

        db.importLegacyGetStorageIfNeeded(gsPath);

        AlreadyReadService ar(&db);
        ar.load();
        QCOMPARE(ar.count(), 3);
        QVERIFY(ar.isDirectlyRead(999001));
        QVERIFY(ar.isDirectlyRead(kNHentaiGidOffset + 703823LL));
        QVERIFY(ar.isDirectlyRead(4328681LL));
    }

    void testFlutterCamelCaseSqliteTables() {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const QString dbPath = tmp.filePath(QStringLiteral("flutter_drift.sqlite"));

        // Pre-create Flutter Drift camelCase tables before DatabaseManager::open()
        sqlite3* raw = nullptr;
        QCOMPARE(sqlite3_open(dbPath.toUtf8().constData(), &raw), SQLITE_OK);
        const char* flutterDdl =
            "CREATE TABLE gallery_history_v2 (gid INTEGER NOT NULL PRIMARY KEY, jsonBody TEXT NOT NULL, lastReadTime TEXT NOT NULL);"
            "CREATE TABLE tag (namespace TEXT NOT NULL, _key TEXT NOT NULL, translatedNamespace TEXT, tagName TEXT, fullTagName TEXT, intro TEXT, links TEXT, PRIMARY KEY (namespace, _key));"
            "CREATE TABLE tag_count (namespaceWithKey TEXT NOT NULL PRIMARY KEY, count INTEGER NOT NULL);"
            "CREATE TABLE dio_cache (cacheKey TEXT NOT NULL PRIMARY KEY, url TEXT NOT NULL, expireDate INTEGER NOT NULL, content BLOB, headers BLOB);"
            "CREATE TABLE image (gid INTEGER NOT NULL, url TEXT NOT NULL, originalImageUrl TEXT, serialNo INTEGER NOT NULL, path TEXT NOT NULL, imageHash TEXT NOT NULL, downloadStatusIndex INTEGER NOT NULL, PRIMARY KEY (gid, serialNo));"
            "CREATE TABLE gallery_group (groupName TEXT NOT NULL PRIMARY KEY, sortOrder INTEGER NOT NULL DEFAULT 0);"
            "CREATE TABLE archive_group (groupName TEXT NOT NULL PRIMARY KEY, sortOrder INTEGER NOT NULL DEFAULT 0);"
            "INSERT INTO gallery_history_v2 (gid, jsonBody, lastReadTime) VALUES (4328681, '{\"galleryUrl\":\"https://exhentai.org/g/4328681/cc33a6845c/\",\"title\":\"Flutter Hist\"}', '2026-12-08 20:07:25.000');";
        char* err = nullptr;
        QCOMPARE(sqlite3_exec(raw, flutterDdl, nullptr, nullptr, &err), SQLITE_OK);
        if (err) sqlite3_free(err);
        sqlite3_close(raw);

        DatabaseManager db;
        QVERIFY(db.open(dbPath));

        // 1. gallery_history_v2 read + write
        const auto rows = db.getHistoryPage(0, 10);
        QCOMPARE(rows.size(), 1);
        QCOMPARE(rows[0].gid, 4328681LL);
        QVERIFY(rows[0].jsonBody.contains(QStringLiteral("Flutter Hist")));
        QVERIFY(db.upsertHistory(999, QStringLiteral("{\"title\":\"New\"}"), QStringLiteral("2026-12-13 20:00:00")));
        QCOMPARE(db.getHistoryPage(0, 10).size(), 2);

        // 2. tag & tag_count
        QVERIFY(db.replaceAllTags({{QStringLiteral("language"), QStringLiteral("english"), QStringLiteral("Idioma"), QStringLiteral("Inglês"), QString(), QString(), QString()}}));
        QCOMPARE(db.searchTags(QStringLiteral("Inglês"), 10).size(), 1);
        QVERIFY(db.replaceAllTagCounts({{QStringLiteral("language:english"), 42}}));
        QCOMPARE(db.lookupTagCounts({QStringLiteral("language:english")}).value(QStringLiteral("language:english")), 42);

        // 3. dio_cache
        HttpCacheRow cacheRow;
        cacheRow.cacheKey = QStringLiteral("k1");
        cacheRow.url = QStringLiteral("https://example.com/a");
        cacheRow.expireEpochMs = QDateTime::currentMSecsSinceEpoch() + 60000;
        cacheRow.content = QByteArray("hello");
        QVERIFY(db.putHttpCache(cacheRow));
        QVERIFY(db.getHttpCache(QStringLiteral("k1")).has_value());

        // 4. image, gallery_group, archive_group
        QVERIFY(db.ensureGalleryGroup(QStringLiteral("MyGroup")));
        QVERIFY(db.getGalleryGroups().contains(QStringLiteral("MyGroup")));
        QVERIFY(db.ensureArchiveGroup(QStringLiteral("MyArch")));
        QVERIFY(db.getArchiveGroups().contains(QStringLiteral("MyArch")));
        DownloadedImageRow imgRow;
        imgRow.gid = 1; imgRow.url = QStringLiteral("u"); imgRow.serialNo = 0; imgRow.path = QStringLiteral("p"); imgRow.downloadStatusIndex = 2;
        QVERIFY(db.upsertDownloadedImage(imgRow));
        QCOMPARE(db.countDownloadedImages(1), 1);
    }

    void testXlecxSingleQuotedInlineGalleryAndNumericPrefixes() {
        // Real xlecx.one #content-1 shape: single-quoted src/data-src + numeric prefixes
        const QString html = QStringLiteral(
            "<html><body><h1>Mavis&#039; Vacation</h1>"
            "<div id=\"content-1\"><div class=\"imagegall23\">"
            "<img alt='' src='https://xlecx.one/uploads/posts/2024-02/01_page.webp' data-description='Mavis&#039; Vacation | 1-02-2024, 22:15 | comics'>"
            "<img alt='' data-src='https://xlecx.one/uploads/posts/2024-02/02_page.webp'>"
            "<img alt='' data-src='https://xlecx.one/uploads/posts/2024-02/03_page.webp'>"
            "</div></div>"
            "<script type=\"application/ld+json\">{\"image\":\"https://xlecx.one/uploads/posts/2024-02/1706814496_01_page.webp\"}</script>"
            "</body></html>");
        const auto detail = XlecxParser::parseDetail(html, QStringLiteral("https://xlecx.one/41697-mavis-vacation.html"), 41697);
        QVERIFY(detail.has_value());
        QCOMPARE(detail->gallery.pageCount, 3);
        QCOMPARE(detail->thumbnails.size(), 3);
        QCOMPARE(detail->thumbnails[0].fullUrl, QStringLiteral("https://xlecx.one/uploads/posts/2024-02/01_page.webp"));
        QCOMPARE(detail->thumbnails[1].fullUrl, QStringLiteral("https://xlecx.one/uploads/posts/2024-02/02_page.webp"));
        QCOMPARE(detail->thumbnails[2].fullUrl, QStringLiteral("https://xlecx.one/uploads/posts/2024-02/03_page.webp"));
    }

    void testAsyncImageResponseCancelEmitsFinishedOnce() {
        ImageCacheManager cache(nullptr);
        AcervoImageProvider provider(&cache);
        QQuickImageResponse* resp = provider.requestImageResponse(
            QStringLiteral("net?url=https%3A%2F%2Fexample.com%2F1.jpg&src=eh"), QSize(200, 300));
        QVERIFY(resp != nullptr);
        int finishedCount = 0;
        QObject::connect(resp, &QQuickImageResponse::finished, [&finishedCount]() { ++finishedCount; });
        resp->cancel();
        resp->cancel(); // second cancel must be a no-op
        QCOMPARE(finishedCount, 1);
        delete resp;
    }

    void testEhNamespaceHintsAndAliasAutocomplete() {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        DatabaseManager db;
        QVERIFY(db.open(tmp.filePath(QStringLiteral("tags.sqlite"))));
        QVERIFY(db.replaceAllTags({
            {QStringLiteral("female"), QStringLiteral("sole female"), QStringLiteral("Feminino"), QStringLiteral("Mulher única"), QString(), QString(), QString()},
            {QStringLiteral("male"), QStringLiteral("sole male"), QStringLiteral("Masculino"), QStringLiteral("Homem único"), QString(), QString(), QString()},
        }));
        TagTranslationService svc(&db, nullptr, nullptr);
        svc.load();

        // 1. Namespace prefix suggestion ("-fe" -> "-female:") + inline ghost continuation
        const auto nsSugs = svc.autocomplete(QStringLiteral("-fe"), 10);
        QVERIFY(!nsSugs.isEmpty());
        const auto nsFirst = nsSugs.first().toMap();
        QCOMPARE(nsFirst.value(QStringLiteral("token")).toString(), QStringLiteral("-female:"));
        QVERIFY(nsFirst.value(QStringLiteral("isNamespace")).toBool());
        QCOMPARE(nsFirst.value(QStringLiteral("ghostSuffix")).toString(), QStringLiteral("male:"));
        QVERIFY(nsFirst.value(QStringLiteral("ghostIsContinuation")).toBool());

        // 2. Exact alias ranking ("m" -> male before mixed, "x" -> non-prefix alias hint)
        const auto mSugs = svc.autocomplete(QStringLiteral("m"), 10);
        QVERIFY(mSugs.size() >= 2);
        QCOMPARE(mSugs.first().toMap().value(QStringLiteral("ns")).toString(), QStringLiteral("male"));
        QCOMPARE(mSugs.first().toMap().value(QStringLiteral("ghostSuffix")).toString(), QStringLiteral("ale:"));
        const auto xSugs = svc.autocomplete(QStringLiteral("x"), 10);
        QVERIFY(!xSugs.isEmpty());
        QCOMPARE(xSugs.first().toMap().value(QStringLiteral("ns")).toString(), QStringLiteral("mixed"));
        QVERIFY(!xSugs.first().toMap().value(QStringLiteral("ghostIsContinuation")).toBool());
        QCOMPARE(xSugs.first().toMap().value(QStringLiteral("ghostSuffix")).toString(), QStringLiteral("→ mixed:"));

        // 3. Inline syntax hint right after "f:"
        const auto hintSugs = svc.autocomplete(QStringLiteral("f:"), 10);
        QCOMPARE(hintSugs.size(), 1);
        QCOMPARE(hintSugs.first().toMap().value(QStringLiteral("ns")).toString(), QStringLiteral("female"));
        QCOMPARE(hintSugs.first().toMap().value(QStringLiteral("ghostSuffix")).toString(), QStringLiteral("\"tag$\""));

        // 4. Single-char namespace-scoped DB search ("f:s" -> female:"sole female$")
        const auto oneCharSugs = svc.autocomplete(QStringLiteral("f:s"), 10);
        QCOMPARE(oneCharSugs.size(), 1);
        QCOMPARE(oneCharSugs.first().toMap().value(QStringLiteral("token")).toString(), QStringLiteral("female:\"sole female$\""));
        QCOMPARE(oneCharSugs.first().toMap().value(QStringLiteral("ghostSuffix")).toString(), QStringLiteral("ole female$\""));
        QVERIFY(oneCharSugs.first().toMap().value(QStringLiteral("ghostIsContinuation")).toBool());

        // 5. Alias + quote-aware token parsing ("artist:\"bob\" f:\"sole fem")
        const QString q = QStringLiteral("artist:\"bob\" f:\"sole fem");
        const auto tagSugs = svc.autocomplete(q, 10);
        QCOMPARE(tagSugs.size(), 1);
        const auto first = tagSugs.first().toMap();
        QCOMPARE(first.value(QStringLiteral("token")).toString(), QStringLiteral("female:\"sole female$\""));
        QCOMPARE(first.value(QStringLiteral("replaceStart")).toInt(), 13);
        QCOMPARE(first.value(QStringLiteral("replaceEnd")).toInt(), q.size());
        QCOMPARE(first.value(QStringLiteral("ghostSuffix")).toString(), QStringLiteral("ale$\""));

        // 6. Cursor-aware mid-query completion ("language:english fe artist:bob", cursor after "fe")
        const QString mid = QStringLiteral("language:english fe artist:bob");
        const auto midSugs = svc.autocomplete(mid, 10, 19);
        QVERIFY(!midSugs.isEmpty());
        QCOMPARE(midSugs.first().toMap().value(QStringLiteral("token")).toString(), QStringLiteral("female:"));
        QCOMPARE(midSugs.first().toMap().value(QStringLiteral("replaceStart")).toInt(), 17);
        QCOMPARE(midSugs.first().toMap().value(QStringLiteral("replaceEnd")).toInt(), 19);

        // 7. Built-in fallback hints when DB has no matching rows (language: / reclass:)
        const auto langSugs = svc.autocomplete(QStringLiteral("l:po"), 10);
        QVERIFY(!langSugs.isEmpty());
        QCOMPARE(langSugs.first().toMap().value(QStringLiteral("token")).toString(), QStringLiteral("language:\"portuguese$\""));
        QCOMPARE(langSugs.first().toMap().value(QStringLiteral("ghostSuffix")).toString(), QStringLiteral("rtuguese$\""));
        const auto reclassSugs = svc.autocomplete(QStringLiteral("r:ma"), 10);
        QVERIFY(!reclassSugs.isEmpty());
        QCOMPARE(reclassSugs.first().toMap().value(QStringLiteral("token")).toString(), QStringLiteral("reclass:\"manga$\""));

        // 8. SQL namespace filter + prefix-first ranking in DatabaseManager::searchTags
        QVERIFY(db.replaceAllTags({
            {QStringLiteral("male"), QStringLiteral("alpha male"), QStringLiteral("Masculino"), QString(), QString(), QString(), QString()},
            {QStringLiteral("female"), QStringLiteral("zz so female"), QStringLiteral("Feminino"), QString(), QString(), QString(), QString()},
            {QStringLiteral("female"), QStringLiteral("sole female"), QStringLiteral("Feminino"), QString(), QString(), QString(), QString()},
        }));
        const auto ranked = db.searchTags(QStringLiteral("so"), 10, QStringLiteral("female"));
        QCOMPARE(ranked.size(), 2);
        QCOMPARE(ranked.first().key, QStringLiteral("sole female"));

        // 9. Multi-word unquoted phrase matching + tag_count ranking ("big ass", "english big ass", "-big ass")
        QVERIFY(db.replaceAllTagCounts({
            {QStringLiteral("male:big ass"), 15898},
            {QStringLiteral("female:big ass"), 348683},
            {QStringLiteral("character:mavis dracula"), 1543},
            {QStringLiteral("parody:the incredibles"), 4472},
        }));
        const auto bigAss = svc.autocomplete(QStringLiteral("big ass"), 10);
        QCOMPARE(bigAss.size(), 2);
        QCOMPARE(bigAss.at(0).toMap().value(QStringLiteral("token")).toString(), QStringLiteral("female:\"big ass$\""));
        QCOMPARE(bigAss.at(0).toMap().value(QStringLiteral("count")).toInt(), 348683);
        QCOMPARE(bigAss.at(0).toMap().value(QStringLiteral("replaceStart")).toInt(), 0);
        QCOMPARE(bigAss.at(0).toMap().value(QStringLiteral("replaceEnd")).toInt(), 7);
        QCOMPARE(bigAss.at(0).toMap().value(QStringLiteral("translatedKey")).toString(), QStringLiteral("Feminino"));
        QCOMPARE(bigAss.at(1).toMap().value(QStringLiteral("token")).toString(), QStringLiteral("male:\"big ass$\""));

        const auto engBigAss = svc.autocomplete(QStringLiteral("english big ass"), 10);
        QVERIFY(!engBigAss.isEmpty());
        QCOMPARE(engBigAss.first().toMap().value(QStringLiteral("token")).toString(), QStringLiteral("female:\"big ass$\""));
        QCOMPARE(engBigAss.first().toMap().value(QStringLiteral("replaceStart")).toInt(), 8);
        QCOMPARE(engBigAss.first().toMap().value(QStringLiteral("replaceEnd")).toInt(), 15);

        const auto negBigAss = svc.autocomplete(QStringLiteral("-big ass"), 10);
        QVERIFY(!negBigAss.isEmpty());
        QCOMPARE(negBigAss.first().toMap().value(QStringLiteral("token")).toString(), QStringLiteral("-female:\"big ass$\""));
        QCOMPARE(negBigAss.first().toMap().value(QStringLiteral("replaceStart")).toInt(), 0);
        QCOMPARE(negBigAss.first().toMap().value(QStringLiteral("replaceEnd")).toInt(), 8);

        // Matches tags present only in tag_count index (not in translation table)
        const auto mavis = svc.autocomplete(QStringLiteral("mavis dracula"), 10);
        QCOMPARE(mavis.size(), 1);
        QCOMPARE(mavis.first().toMap().value(QStringLiteral("token")).toString(), QStringLiteral("character:\"mavis dracula$\""));
    }

    void testGalleryListModelIndexSync() {
        GalleryListModel model;
        auto makeG = [](qint64 gid, const QString& title) {
            Gallery g;
            g.gid = gid;
            g.title = title;
            return g;
        };

        model.setItems({makeG(10, QStringLiteral("A")), makeG(20, QStringLiteral("B"))});
        QCOMPARE(model.count(), 2);
        QVERIFY(model.findByGid(10).has_value());
        QVERIFY(model.findByGid(20).has_value());

        // Deduplicated append
        model.appendItems({makeG(20, QStringLiteral("Dup")), makeG(30, QStringLiteral("C"))});
        QCOMPARE(model.count(), 3);
        QCOMPARE(model.findByGid(30)->title, QStringLiteral("C"));

        // Prepend shifts existing rows
        model.prependItems({makeG(5, QStringLiteral("Pre"))});
        QCOMPARE(model.count(), 4);
        QCOMPARE(model.data(model.index(0), GalleryListModel::GidRole).toLongLong(), 5LL);
        QCOMPARE(model.data(model.index(3), GalleryListModel::GidRole).toLongLong(), 30LL);

        // O(1) updates after prepend
        model.updateReadProgress(30, 12);
        model.updateAlreadyRead(20, true);
        model.updateDownloaded(10, true);
        model.updateFavorite(5, true, 3);
        model.updateWatchedSeen(20, true);
        QCOMPARE(model.findByGid(30)->readProgress, 12);
        QVERIFY(model.findByGid(20)->isAlreadyRead);
        QVERIFY(model.findByGid(20)->isWatchedSeen);
        QVERIFY(model.findByGid(10)->isDownloaded);
        QVERIFY(model.findByGid(5)->isFavorite);
        QCOMPARE(model.findByGid(5)->favoriteTagIndex, 3);

        // Removal shifts tail index accurately
        QVERIFY(model.removeByGid(10));
        QVERIFY(!model.removeByGid(10));
        QVERIFY(!model.findByGid(10).has_value());
        QCOMPARE(model.count(), 3);
        model.updateReadProgress(30, 25);
        QCOMPARE(model.findByGid(30)->readProgress, 25);

        model.clear();
        QCOMPARE(model.count(), 0);
        QVERIFY(!model.findByGid(30).has_value());
    }
};

QTEST_GUILESS_MAIN(AcervoTests)
#include "test_main.moc"
