#include "TagTranslationService.h"
#include "../core/DatabaseManager.h"
#include "../core/Logger.h"
#include "../core/SettingsManager.h"
#include "../network/NetworkClient.h"

#include <QDateTime>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QRegularExpression>
#include <QSet>
#include <QtConcurrent>
#include <algorithm>
#include <zlib.h>

namespace acervo {

namespace {

bool gunzipBytes(const QByteArray& gz, QByteArray& out, int maxOutputBytes = 64 * 1024 * 1024) {
    if (gz.isEmpty()) return false;
    z_stream zs{};
    zs.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(gz.constData()));
    zs.avail_in = static_cast<uInt>(gz.size());
    if (inflateInit2(&zs, 16 + MAX_WBITS) != Z_OK) return false;

    out.clear();
    char buf[65536];
    int ret = Z_OK;
    while (ret == Z_OK) {
        zs.next_out = reinterpret_cast<Bytef*>(buf);
        zs.avail_out = sizeof(buf);
        ret = inflate(&zs, 0);
        const int produced = static_cast<int>(sizeof(buf) - zs.avail_out);
        if (produced > 0) {
            if (out.size() + produced > maxOutputBytes) {
                inflateEnd(&zs);
                out.clear();
                return false;
            }
            out.append(buf, produced);
        }
    }
    inflateEnd(&zs);
    return ret == Z_STREAM_END;
}

struct EhNamespaceDef {
    const char* ns;
    const char* alias;
    const char* label;
    const char* example;
};

static constexpr EhNamespaceDef kNamespaces[] = {
    {"female",    "f",   "Feminino",    "female:\"sole female$\""},
    {"male",      "m",   "Masculino",   "male:\"sole male$\""},
    {"mixed",     "x",   "Misto",       "mixed:\"group$\""},
    {"artist",    "a",   "Artista",     "artist:\"nome$\""},
    {"group",     "g",   "Grupo",       "group:\"circulo$\""},
    {"parody",    "p",   "Paródia",     "parody:\"obra$\""},
    {"character", "c",   "Personagem",  "character:\"nome$\""},
    {"language",  "l",   "Idioma",      "language:portuguese"},
    {"other",     "o",   "Outros",      "other:\"full color$\""},
    {"cosplayer", "cos", "Cosplayer",   "cosplayer:\"nome$\""},
    {"reclass",   "r",   "Recategoria", "reclass:\"manga$\""},
    {"uploader",  "",    "Uploader",    "uploader:\"nome\""},
    {"location",  "",    "Local",       "location:\"nome$\""},
};

const EhNamespaceDef* findNamespaceDef(const QString& ns) {
    for (const auto& def : kNamespaces) {
        if (ns == QLatin1String(def.ns)) return &def;
    }
    return nullptr;
}

} // namespace

TagTranslationService::TagTranslationService(DatabaseManager* db, NetworkClient* net, SettingsManager* settings, QObject* parent)
    : QObject(parent), m_db(db), m_net(net), m_settings(settings) {}

void TagTranslationService::load() {
    if (!m_db) return;
    m_tagCount = m_db->countTags();
    m_tagCountIndex = m_db->countTagCounts();
    m_lastTimestamp = m_db->getConfig(QStringLiteral("tagTranslationServiceTimestamp")).value_or(QString());
    emit statusChanged();
}

void TagTranslationService::translateTags(QList<GalleryTag>& tags) const {
    if (!m_db || !m_settings || !m_settings->enableTagTranslation() || m_tagCount == 0 || tags.isEmpty()) return;
    QList<QPair<QString, QString>> keys;
    keys.reserve(tags.size());
    for (const auto& t : tags) keys.append({t.ns, t.key});
    const auto found = m_db->lookupTags(keys);
    for (auto& t : tags) {
        const auto it = found.constFind(t.ns + QStringLiteral("::") + t.key);
        if (it != found.constEnd()) {
            t.translatedNs = it->translatedNamespace;
            t.translatedKey = it->tagName;
            t.intro = it->intro;
        }
    }
}

void TagTranslationService::translateGalleries(QList<Gallery>& galleries) const {
    if (!m_db || !m_settings || !m_settings->enableTagTranslation() || m_tagCount == 0 || galleries.isEmpty()) return;
    QList<QPair<QString, QString>> keys;
    QSet<QString> seen;
    for (const auto& g : galleries) {
        for (const auto& t : g.tags) {
            const QString k = t.ns + QStringLiteral("::") + t.key;
            if (!seen.contains(k)) {
                seen.insert(k);
                keys.append({t.ns, t.key});
            }
        }
    }
    if (keys.isEmpty()) return;
    const auto found = m_db->lookupTags(keys);
    for (auto& g : galleries) {
        for (auto& t : g.tags) {
            const auto it = found.constFind(t.ns + QStringLiteral("::") + t.key);
            if (it != found.constEnd()) {
                t.translatedNs = it->translatedNamespace;
                t.translatedKey = it->tagName;
                t.intro = it->intro;
            }
        }
    }
}

QVariantList TagTranslationService::autocomplete(const QString& query, int limit, int cursorPos) const {
    QVariantList out;
    if (query.isEmpty() || limit <= 0) return out;

    const int effCursor = (cursorPos >= 0 && cursorPos <= query.size()) ? cursorPos : query.size();
    if (effCursor <= 0) return out;

    struct BuiltinTag {
        const char* ns;
        const char* key;
        const char* label;
    };
    static constexpr BuiltinTag kBuiltinTags[] = {
        {"language", "portuguese", "Português"},
        {"language", "english",    "Inglês"},
        {"language", "japanese",   "Japonês"},
        {"language", "chinese",    "Chinês"},
        {"language", "spanish",    "Espanhol"},
        {"language", "korean",     "Coreano"},
        {"language", "french",     "Francês"},
        {"language", "german",     "Alemão"},
        {"language", "italian",    "Italiano"},
        {"language", "russian",    "Russo"},
        {"language", "translated", "Traduzido"},
        {"language", "rewrite",    "Rewrite"},
        {"language", "textless",   "Sem texto"},
        {"reclass",  "doujinshi",  "Doujinshi"},
        {"reclass",  "manga",      "Manga"},
        {"reclass",  "artistcg",   "Artist CG"},
        {"reclass",  "gamecg",     "Game CG"},
        {"reclass",  "western",    "Western"},
        {"reclass",  "non-h",      "Non-H"},
        {"reclass",  "imageset",   "Image Set"},
        {"reclass",  "cosplay",    "Cosplay"},
        {"reclass",  "asianporn",  "Asian Porn"},
        {"reclass",  "misc",       "Misc"},
    };

    // Quote-aware scan up to effCursor to locate the active token
    bool inQuotes = false;
    int tokenStart = 0;
    for (int i = 0; i < effCursor; ++i) {
        const QChar ch = query.at(i);
        if (ch == QLatin1Char('"')) {
            inQuotes = !inQuotes;
        } else if (ch.isSpace() && !inQuotes) {
            tokenStart = i + 1;
        }
    }
    if (tokenStart >= effCursor) return out;

    // Extend tokenEnd forward from effCursor to the end of the same token
    int tokenEnd = effCursor;
    bool scanQuotes = inQuotes;
    while (tokenEnd < query.size()) {
        const QChar ch = query.at(tokenEnd);
        if (ch == QLatin1Char('"')) {
            scanQuotes = !scanQuotes;
            ++tokenEnd;
            if (!scanQuotes) break;
        } else if (ch.isSpace() && !scanQuotes) {
            break;
        } else {
            ++tokenEnd;
        }
    }

    QString token = query.mid(tokenStart, tokenEnd - tokenStart);
    QString prefix;
    if (token.startsWith(QLatin1Char('-')) || token.startsWith(QLatin1Char('~'))) {
        prefix = token.left(1);
        token = token.mid(1);
    }
    if (token.isEmpty()) return out;

    const bool showZh = m_settings && m_settings->enableTagTranslation();
    const int colon = token.indexOf(QLatin1Char(':'));
    if (colon < 0 && !inQuotes) {
        // Suggest matching E-Hentai/ExHentai category namespaces (even when tag DB isn't downloaded yet)
        struct NsMatch {
            int rank = 99;
            QString ns;
            QString alias;
            QString label;
            QString example;
        };
        QList<NsMatch> matches;
        const QString low = token.toLower();
        for (const auto& def : kNamespaces) {
            const QString ns = QString::fromLatin1(def.ns);
            if (ns == QLatin1String("location") && low.size() < 2) continue; // keep "l" unambiguously -> language
            const QString alias = QString::fromLatin1(def.alias);
            const QString label = QString::fromUtf8(def.label);
            int rank = -1;
            if (!alias.isEmpty() && alias == low) rank = 0;
            else if (ns == low) rank = 1;
            else if (ns.startsWith(low)) rank = 2;
            else if (label.toLower().startsWith(low)) rank = 3;
            if (rank >= 0) {
                matches.append({rank, ns, alias, label, QString::fromUtf8(def.example)});
            }
        }
        std::sort(matches.begin(), matches.end(), [](const NsMatch& a, const NsMatch& b) {
            if (a.rank != b.rank) return a.rank < b.rank;
            if (a.ns.size() != b.ns.size()) return a.ns.size() < b.ns.size();
            return a.ns < b.ns;
        });
        for (const auto& m : matches) {
            const QString targetToken = prefix + m.ns + QLatin1Char(':');
            const QString targetBody = m.ns + QLatin1Char(':');
            const bool isCont = targetBody.startsWith(token, Qt::CaseInsensitive);
            const QString ghostSuffix = isCont
                                            ? targetBody.mid(token.size())
                                            : QStringLiteral("→ %1").arg(targetToken);
            out.append(QVariantMap{
                {QStringLiteral("isNamespace"), true},
                {QStringLiteral("isHint"), false},
                {QStringLiteral("ns"), m.ns},
                {QStringLiteral("alias"), m.alias},
                {QStringLiteral("key"), QString()},
                {QStringLiteral("translatedNs"), m.label},
                {QStringLiteral("translatedKey"),
                 m.alias.isEmpty()
                     ? QStringLiteral("%1 · ex: %2").arg(m.label, m.example)
                     : QStringLiteral("%1 (atalho %2:) · ex: %3").arg(m.label, m.alias, m.example)},
                {QStringLiteral("token"), targetToken},
                {QStringLiteral("ghostSuffix"), ghostSuffix},
                {QStringLiteral("ghostIsContinuation"), isCont},
                {QStringLiteral("replaceStart"), tokenStart},
                {QStringLiteral("replaceEnd"), tokenEnd},
                {QStringLiteral("count"), 0},
            });
            if (out.size() >= limit) return out;
        }
    }

    // Helper: query both `tag` and `tag_count`, dedupe, enrich with counts & labels
    struct TagCandidate {
        QString ns;
        QString key;
        QString translatedNs;
        QString tagName;
        int count = 0;
    };

    auto queryCandidates = [&](const QString& qText, const QString& nsFilter, int maxFetch) -> QList<TagCandidate> {
        QList<TagCandidate> merged;
        if (!m_db || qText.isEmpty() || maxFetch <= 0) return merged;

        QHash<QString, int> indexByKey;
        auto upsert = [&](const QString& ns, const QString& key, const QString& transNs, const QString& tagName, int cnt) {
            if (ns.isEmpty() || key.isEmpty()) return;
            const QString fullKey = ns + QLatin1Char(':') + key;
            const auto it = indexByKey.constFind(fullKey);
            if (it != indexByKey.constEnd()) {
                auto& existing = merged[*it];
                if (existing.count < cnt) existing.count = cnt;
                if (existing.tagName.isEmpty() && !tagName.isEmpty()) existing.tagName = tagName;
                if (existing.translatedNs.isEmpty() && !transNs.isEmpty()) existing.translatedNs = transNs;
                return;
            }
            indexByKey.insert(fullKey, static_cast<int>(merged.size()));
            merged.append({ns, key, transNs, tagName, cnt});
        };

        // 1. High-coverage gallery count index (~140k categorized EH tags)
        const auto countRows = m_db->searchTagCounts(qText, maxFetch, nsFilter);
        for (const auto& p : countRows) {
            const int sep = p.first.indexOf(QLatin1Char(':'));
            if (sep <= 0) continue;
            const QString ns = p.first.left(sep);
            const QString key = p.first.mid(sep + 1);
            const EhNamespaceDef* def = findNamespaceDef(ns);
            upsert(ns, key, def ? QString::fromUtf8(def->label) : ns, QString(), p.second);
        }

        // 2. EhTagTranslation table (~45k tags with translations + English keys)
        const auto tagRows = m_db->searchTags(qText, maxFetch, nsFilter);
        for (const auto& r : tagRows) {
            upsert(r.ns, r.key, r.translatedNamespace, r.tagName, 0);
        }

        // Fill in any missing counts for entries found only in `tag`
        QStringList missingKeys;
        for (const auto& c : merged) {
            if (c.count == 0) missingKeys.append(c.ns + QLatin1Char(':') + c.key);
        }
        if (!missingKeys.isEmpty()) {
            const auto counts = m_db->lookupTagCounts(missingKeys);
            for (auto& c : merged) {
                if (c.count == 0) {
                    c.count = counts.value(c.ns + QLatin1Char(':') + c.key, 0);
                }
            }
        }
        return merged;
    };

    // Resolve short namespace aliases (e.g. f: -> female, a: -> artist, l: -> language)
    QString nsFilter;
    QString searchPart = token;
    int effectiveReplaceStart = tokenStart;
    QString effectivePrefix = prefix;
    bool hasLeadingQuote = false;
    bool alreadyExact = false;

    if (colon >= 0) {
        nsFilter = token.left(colon).trimmed().toLower();
        for (const auto& def : kNamespaces) {
            if (def.alias[0] != '\0' && nsFilter == QLatin1String(def.alias)) {
                nsFilter = QString::fromLatin1(def.ns);
                break;
            }
        }
        searchPart = token.mid(colon + 1);
        if (searchPart.startsWith(QLatin1Char('"'))) {
            hasLeadingQuote = true;
            searchPart.remove(0, 1);
        }
        if (searchPart.endsWith(QLatin1Char('"'))) {
            alreadyExact = true;
            searchPart.chop(1);
        }
        if (searchPart.endsWith(QLatin1Char('$'))) {
            alreadyExact = true;
            searchPart.chop(1);
        }
    }

    const int remaining = qMax(0, limit - static_cast<int>(out.size()));
    if (remaining <= 0) return out;

    QList<TagCandidate> rows;
    if (m_db) {
        if (colon >= 0) {
            if (!searchPart.isEmpty()) {
                rows = queryCandidates(searchPart, nsFilter, remaining * 4);
            }
        } else if (!inQuotes) {
            // Collect up to 3 preceding unquoted plain words so multi-word tags like "big ass"
            // or "english mavis dracula" match their full E-Hentai tag name and replace cleanly.
            QVector<int> wordStarts;
            wordStarts.append(tokenStart);
            int scanPos = tokenStart;
            for (int w = 0; w < 3 && scanPos > 0; ++w) {
                int end = scanPos;
                while (end > 0 && query.at(end - 1).isSpace()) --end;
                if (end <= 0) break;
                int start = end;
                while (start > 0 && !query.at(start - 1).isSpace()) --start;
                const QString prevWord = query.mid(start, end - start);
                if (prevWord.contains(QLatin1Char(':')) || prevWord.contains(QLatin1Char('"'))) break;
                wordStarts.prepend(start);
                scanPos = start;
            }

            // Try longest multi-word phrases first (requires exact/prefix match on key for multi-word phrases)
            for (int i = 0; i < wordStarts.size() - 1; ++i) {
                const int sIdx = wordStarts.at(i);
                QString phrase = query.mid(sIdx, tokenEnd - sIdx);
                QString candPrefix;
                if (phrase.startsWith(QLatin1Char('-')) || phrase.startsWith(QLatin1Char('~'))) {
                    candPrefix = phrase.left(1);
                    phrase = phrase.mid(1);
                }
                if (phrase.size() < 2) continue;
                auto candRows = queryCandidates(phrase, QString(), remaining * 4);
                // Keep multi-word match only when at least one result starts with or equals the phrase
                const QString lowPhrase = phrase.toLower();
                bool strongHit = false;
                for (const auto& c : candRows) {
                    if (c.key.toLower().startsWith(lowPhrase)) {
                        strongHit = true;
                        break;
                    }
                }
                if (strongHit) {
                    rows = std::move(candRows);
                    searchPart = phrase;
                    effectiveReplaceStart = sIdx;
                    effectivePrefix = candPrefix;
                    break;
                }
            }

            if (rows.isEmpty() && searchPart.size() >= 2) {
                rows = queryCandidates(searchPart, QString(), remaining * 4);
            }
        }
    }

    // If DB returned nothing (e.g. tag database not downloaded yet), provide built-in canonical EH values for language:/reclass:
    if (rows.isEmpty() && colon >= 0 && !nsFilter.isEmpty()) {
        const EhNamespaceDef* def = findNamespaceDef(nsFilter);
        const QString transNs = def ? QString::fromUtf8(def->label) : nsFilter;
        const QString lowSearch = searchPart.toLower();
        for (const auto& bt : kBuiltinTags) {
            if (nsFilter != QLatin1String(bt.ns)) continue;
            const QString key = QString::fromLatin1(bt.key);
            const QString label = QString::fromUtf8(bt.label);
            if (lowSearch.isEmpty() || key.startsWith(lowSearch) || label.toLower().startsWith(lowSearch) ||
                key.contains(lowSearch) || label.toLower().contains(lowSearch)) {
                rows.append({QString::fromLatin1(bt.ns), key, transNs, label, 0});
            }
        }
    }

    // When user just typed "female:" or "f:" (empty tag name) and no rows were added, show inline syntax hint
    if (colon >= 0 && rows.isEmpty() && searchPart.size() < 2) {
        if (const EhNamespaceDef* def = findNamespaceDef(nsFilter)) {
            const QString ghostSuffix = hasLeadingQuote ? QStringLiteral("tag$\"") : QStringLiteral("\"tag$\"");
            const QString targetToken = effectivePrefix + nsFilter + QStringLiteral(":\"");
            out.append(QVariantMap{
                {QStringLiteral("isNamespace"), true},
                {QStringLiteral("isHint"), true},
                {QStringLiteral("ns"), nsFilter},
                {QStringLiteral("alias"), QString::fromLatin1(def->alias)},
                {QStringLiteral("key"), QStringLiteral("\"tag$\"")},
                {QStringLiteral("translatedNs"), QString::fromUtf8(def->label)},
                {QStringLiteral("translatedKey"),
                 QStringLiteral("%1 · use aspas se tiver espaço e $ para exato · ex: %2")
                     .arg(QString::fromUtf8(def->label), QString::fromUtf8(def->example))},
                {QStringLiteral("token"), targetToken},
                {QStringLiteral("ghostSuffix"), ghostSuffix},
                {QStringLiteral("ghostIsContinuation"), true},
                {QStringLiteral("replaceStart"), effectiveReplaceStart},
                {QStringLiteral("replaceEnd"), tokenEnd},
                {QStringLiteral("count"), 0},
            });
        }
        return out;
    }

    if (rows.isEmpty()) return out;

    const QString lowSearch = searchPart.toLower();
    auto matchRank = [&lowSearch](const TagCandidate& r) {
        if (lowSearch.isEmpty()) return 0;
        const QString k = r.key.toLower();
        if (k == lowSearch) return 0;
        if (k.startsWith(lowSearch)) return 1;
        if (!r.tagName.isEmpty() && r.tagName.toLower().startsWith(lowSearch)) return 2;
        return 3;
    };

    std::sort(rows.begin(), rows.end(), [&](const TagCandidate& a, const TagCandidate& b) {
        const int ra = matchRank(a);
        const int rb = matchRank(b);
        if (ra != rb) return ra < rb;
        if (a.count != b.count) return a.count > b.count;
        if (a.key.size() != b.key.size()) return a.key.size() < b.key.size();
        return a.key < b.key;
    });

    for (int i = 0; i < qMin(static_cast<int>(rows.size()), remaining); ++i) {
        const auto& r = rows.at(i);
        const QString fullToken = effectivePrefix + QStringLiteral("%1:\"%2$\"").arg(r.ns, r.key);
        const EhNamespaceDef* def = findNamespaceDef(r.ns);
        const QString ptLabel = def ? QString::fromUtf8(def->label) : r.ns;
        // Show Chinese tag translation only when enabled; otherwise show clean category name
        const QString displayDesc = (showZh && !r.tagName.isEmpty()) ? r.tagName : ptLabel;

        bool isCont = false;
        QString ghostSuffix;
        if (colon >= 0 && !nsFilter.isEmpty()) {
            if (searchPart.isEmpty()) {
                isCont = true;
                ghostSuffix = hasLeadingQuote ? QStringLiteral("%1$\"").arg(r.key)
                                              : QStringLiteral("\"%1$\"").arg(r.key);
            } else if (!alreadyExact && r.key.startsWith(searchPart, Qt::CaseInsensitive)) {
                isCont = true;
                ghostSuffix = r.key.mid(searchPart.size()) + QStringLiteral("$\"");
            } else if (!alreadyExact || r.key.compare(searchPart, Qt::CaseInsensitive) != 0) {
                ghostSuffix = QStringLiteral("→ %1").arg(fullToken);
            }
        } else {
            ghostSuffix = QStringLiteral("→ %1").arg(fullToken);
        }
        out.append(QVariantMap{
            {QStringLiteral("isNamespace"), false},
            {QStringLiteral("isHint"), false},
            {QStringLiteral("ns"), r.ns},
            {QStringLiteral("key"), r.key},
            {QStringLiteral("translatedNs"), ptLabel},
            {QStringLiteral("translatedKey"), displayDesc},
            {QStringLiteral("token"), fullToken},
            {QStringLiteral("ghostSuffix"), ghostSuffix},
            {QStringLiteral("ghostIsContinuation"), isCont},
            {QStringLiteral("replaceStart"), effectiveReplaceStart},
            {QStringLiteral("replaceEnd"), tokenEnd},
            {QStringLiteral("count"), r.count},
        });
    }
    return out;
}

void TagTranslationService::requestAutocomplete(const QString& query, int limit, int cursorPos, const QString& requestTag) {
    const quint64 gen = ++m_acGeneration;
    if (query.isEmpty() || limit <= 0) {
        emit autocompleteReady(requestTag, query, cursorPos, QVariantList{});
        return;
    }
    QPointer<TagTranslationService> self(this);
    (void)QtConcurrent::run([self, gen, query, limit, cursorPos, requestTag]() {
        if (!self || self->m_acGeneration.load() != gen) return;
        const QVariantList results = self->autocomplete(query, limit, cursorPos);
        if (!self || self->m_acGeneration.load() != gen) return;
        QMetaObject::invokeMethod(self, [self, gen, requestTag, query, cursorPos, results]() {
            if (!self || self->m_acGeneration.load() != gen) return;
            emit self->autocompleteReady(requestTag, query, cursorPos, results);
        }, Qt::QueuedConnection);
    });
}

void TagTranslationService::autoEnsureDatabase() {
    if (!m_net || !m_db) return;
    if (m_tagCount > 0 && m_tagCountIndex > 0) return;
    if (m_pendingDownloads > 0) return;

    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (m_lastAutoAttemptMs > 0 && (now - m_lastAutoAttemptMs) < 60000) return;
    m_lastAutoAttemptMs = now;

    if (m_tagCount == 0) fetchTranslationsDb();
    if (m_tagCountIndex == 0) fetchTagCountsDb();
}

void TagTranslationService::updateDatabase() {
    if (!m_net || !m_db || m_pendingDownloads > 0) return;
    fetchTranslationsDb();
    fetchTagCountsDb();
}

void TagTranslationService::fetchTranslationsDb() {
    if (!m_net || !m_db) return;
    ++m_pendingDownloads;
    emit statusChanged();

    RequestOptions opts;
    opts.timeoutMs = 120000;
    const QUrl url(QStringLiteral("https://fastly.jsdelivr.net/gh/EhTagTranslation/DatabaseReleases/db.text.json"));
    m_net->get(url, opts, [this](HttpResponse resp) {
        if (!resp.ok() || resp.body.isEmpty()) {
            m_pendingDownloads = qMax(0, m_pendingDownloads - 1);
            emit statusChanged();
            emit toastMessage(QStringLiteral("Falha ao baixar banco de tags E-Hentai"));
            return;
        }
        const QByteArray payload = resp.body;
        (void)QtConcurrent::run([this, payload]() {
            const auto root = QJsonDocument::fromJson(payload).object();
            const QString ts = root.value(QStringLiteral("head")).toObject()
                                   .value(QStringLiteral("committer")).toObject()
                                   .value(QStringLiteral("when")).toString();

            static const QRegularExpression stripHtml(QStringLiteral(R"(<[^>]+>)"));
            QList<TagTranslationRow> rows;
            const auto dataArr = root.value(QStringLiteral("data")).toArray();
            QHash<QString, QString> nsTransMap;
            for (const auto& nsVal : dataArr) {
                const auto nsObj = nsVal.toObject();
                if (nsObj.value(QStringLiteral("namespace")).toString() == QLatin1String("rows")) {
                    const auto mapObj = nsObj.value(QStringLiteral("data")).toObject();
                    for (auto it = mapObj.begin(); it != mapObj.end(); ++it) {
                        QString nm = it.value().toObject().value(QStringLiteral("name")).toString();
                        nm.remove(stripHtml);
                        if (!nm.isEmpty()) nsTransMap.insert(it.key(), nm);
                    }
                    break;
                }
            }
            for (const auto& nsVal : dataArr) {
                const auto nsObj = nsVal.toObject();
                const QString ns = nsObj.value(QStringLiteral("namespace")).toString();
                if (ns == QLatin1String("rows")) continue;
                QString frontName = nsObj.value(QStringLiteral("frontMatters")).toObject().value(QStringLiteral("name")).toString();
                const QString translatedNs = nsTransMap.value(ns, frontName.isEmpty() ? ns : frontName);
                const auto mapObj = nsObj.value(QStringLiteral("data")).toObject();
                for (auto it = mapObj.begin(); it != mapObj.end(); ++it) {
                    const auto to = it.value().toObject();
                    TagTranslationRow r;
                    r.ns = ns;
                    r.key = it.key();
                    r.translatedNamespace = translatedNs;
                    r.fullTagName = to.value(QStringLiteral("name")).toString();
                    r.tagName = r.fullTagName;
                    r.tagName.remove(stripHtml);
                    r.intro = to.value(QStringLiteral("intro")).toString();
                    r.links = to.value(QStringLiteral("links")).toString();
                    rows.append(std::move(r));
                }
            }
            if (!rows.isEmpty()) {
                m_db->replaceAllTags(rows);
                if (!ts.isEmpty()) m_db->setConfig(QStringLiteral("tagTranslationServiceTimestamp"), ts);
            }
            QMetaObject::invokeMethod(this, [this, ts, count = static_cast<int>(rows.size())]() {
                m_pendingDownloads = qMax(0, m_pendingDownloads - 1);
                if (count > 0) {
                    m_tagCount = count;
                    m_lastTimestamp = ts;
                    if (m_pendingDownloads == 0) {
                        emit toastMessage(QStringLiteral("Índice de tags atualizado (%1 tags)").arg(qMax(m_tagCount, m_tagCountIndex)));
                    }
                }
                emit statusChanged();
            }, Qt::QueuedConnection);
        });
    });
}

void TagTranslationService::fetchTagCountsDb() {
    if (!m_net || !m_db) return;
    ++m_pendingDownloads;
    emit statusChanged();

    RequestOptions opts;
    opts.timeoutMs = 120000;
    const QUrl url(QStringLiteral("https://github.com/mokurin000/e-hentai-tag-count/releases/latest/download/tagname_count.csv.gz"));
    m_net->get(url, opts, [this](HttpResponse resp) {
        if (!resp.ok() || resp.body.isEmpty()) {
            m_pendingDownloads = qMax(0, m_pendingDownloads - 1);
            emit statusChanged();
            ACERVO_LOG_ERROR("tags", QStringLiteral("Failed to download tagname_count.csv.gz: %1").arg(resp.errorString));
            return;
        }
        const QByteArray payload = resp.body;
        (void)QtConcurrent::run([this, payload]() {
            QByteArray csv;
            if (!gunzipBytes(payload, csv)) {
                QMetaObject::invokeMethod(this, [this]() {
                    m_pendingDownloads = qMax(0, m_pendingDownloads - 1);
                    emit statusChanged();
                }, Qt::QueuedConnection);
                return;
            }

            static const QSet<QString> kAllowedNs = {
                QStringLiteral("female"), QStringLiteral("male"), QStringLiteral("mixed"),
                QStringLiteral("artist"), QStringLiteral("group"), QStringLiteral("parody"),
                QStringLiteral("character"), QStringLiteral("language"), QStringLiteral("other"),
                QStringLiteral("cosplayer"), QStringLiteral("reclass"), QStringLiteral("uploader"),
                QStringLiteral("location"),
            };

            QList<QPair<QString, int>> rows;
            rows.reserve(145000);
            const QList<QByteArray> lines = csv.split('\n');
            for (int i = 1; i < lines.size(); ++i) {
                QByteArray line = lines.at(i).trimmed();
                if (line.isEmpty()) continue;
                const int comma = line.lastIndexOf(',');
                if (comma <= 0) continue;
                bool ok = false;
                const int cnt = line.mid(comma + 1).toInt(&ok);
                if (!ok || cnt <= 0) continue;
                const QString tag = QString::fromUtf8(line.left(comma));
                const int colon = tag.indexOf(QLatin1Char(':'));
                if (colon <= 0) continue;
                const QString ns = tag.left(colon).toLower();
                if (!kAllowedNs.contains(ns)) continue;
                rows.append({tag, cnt});
            }

            if (!rows.isEmpty()) {
                m_db->replaceAllTagCounts(rows);
            }
            QMetaObject::invokeMethod(this, [this, count = static_cast<int>(rows.size())]() {
                m_pendingDownloads = qMax(0, m_pendingDownloads - 1);
                if (count > 0) {
                    m_tagCountIndex = count;
                    if (m_pendingDownloads == 0) {
                        emit toastMessage(QStringLiteral("Índice de tags atualizado (%1 tags)").arg(qMax(m_tagCount, m_tagCountIndex)));
                    }
                }
                emit statusChanged();
            }, Qt::QueuedConnection);
        });
    });
}

} // namespace acervo
