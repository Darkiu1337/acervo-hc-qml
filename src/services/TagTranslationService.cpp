#include "TagTranslationService.h"
#include "../core/DatabaseManager.h"
#include "../core/SettingsManager.h"
#include "../network/NetworkClient.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QtConcurrent>
#include <algorithm>

namespace acervo {

TagTranslationService::TagTranslationService(DatabaseManager* db, NetworkClient* net, SettingsManager* settings, QObject* parent)
    : QObject(parent), m_db(db), m_net(net), m_settings(settings) {}

void TagTranslationService::load() {
    if (!m_db) return;
    m_tagCount = m_db->countTags();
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

QVariantList TagTranslationService::autocomplete(const QString& query, int limit, int cursorPos) const {
    QVariantList out;
    if (query.isEmpty() || limit <= 0) return out;

    const int effCursor = (cursorPos >= 0 && cursorPos <= query.size()) ? cursorPos : query.size();
    if (effCursor <= 0) return out;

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
    };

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

    auto findNamespaceDef = [&](const QString& ns) -> const EhNamespaceDef* {
        for (const auto& def : kNamespaces) {
            if (ns == QLatin1String(def.ns)) return &def;
        }
        return nullptr;
    };

    const int colon = token.indexOf(QLatin1Char(':'));
    if (colon < 0) {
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

    // Resolve short namespace aliases (e.g. f: -> female, a: -> artist, l: -> language)
    QString nsFilter;
    QString searchPart = token;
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

    QList<TagTranslationRow> rows;
    if (m_db && ((colon >= 0 && !searchPart.isEmpty()) || (colon < 0 && searchPart.size() >= 2))) {
        rows = m_db->searchTags(searchPart, remaining * 4, nsFilter);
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
                TagTranslationRow r;
                r.ns = QString::fromLatin1(bt.ns);
                r.key = key;
                r.translatedNamespace = transNs;
                r.tagName = label;
                rows.append(std::move(r));
            }
        }
    }

    // When user just typed "female:" or "f:" (empty tag name) and no rows were added, show inline syntax hint
    if (colon >= 0 && rows.isEmpty() && searchPart.size() < 2) {
        if (const EhNamespaceDef* def = findNamespaceDef(nsFilter)) {
            const QString ghostSuffix = hasLeadingQuote ? QStringLiteral("tag$\"") : QStringLiteral("\"tag$\"");
            const QString targetToken = prefix + nsFilter + QStringLiteral(":\"");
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
                {QStringLiteral("replaceStart"), tokenStart},
                {QStringLiteral("replaceEnd"), tokenEnd},
                {QStringLiteral("count"), 0},
            });
        }
        return out;
    }

    if (rows.isEmpty()) return out;

    QStringList countKeys;
    if (m_db) {
        countKeys.reserve(rows.size());
        for (const auto& r : rows) countKeys.append(r.ns + QLatin1Char(':') + r.key);
    }
    const auto counts = m_db ? m_db->lookupTagCounts(countKeys) : QHash<QString, int>{};

    const QString lowSearch = searchPart.toLower();
    auto matchRank = [&lowSearch](const TagTranslationRow& r) {
        if (lowSearch.isEmpty()) return 0;
        const QString k = r.key.toLower();
        if (k == lowSearch) return 0;
        if (k.startsWith(lowSearch)) return 1;
        if (r.tagName.toLower().startsWith(lowSearch)) return 2;
        return 3;
    };

    std::sort(rows.begin(), rows.end(), [&](const TagTranslationRow& a, const TagTranslationRow& b) {
        const int ra = matchRank(a);
        const int rb = matchRank(b);
        if (ra != rb) return ra < rb;
        const int ca = counts.value(a.ns + QLatin1Char(':') + a.key, 0);
        const int cb = counts.value(b.ns + QLatin1Char(':') + b.key, 0);
        if (ca != cb) return ca > cb;
        if (a.key.size() != b.key.size()) return a.key.size() < b.key.size();
        return a.key < b.key;
    });

    for (int i = 0; i < qMin(static_cast<int>(rows.size()), remaining); ++i) {
        const auto& r = rows.at(i);
        const QString fullToken = prefix + QStringLiteral("%1:\"%2$\"").arg(r.ns, r.key);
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
            {QStringLiteral("translatedNs"), r.translatedNamespace},
            {QStringLiteral("translatedKey"), r.tagName},
            {QStringLiteral("token"), fullToken},
            {QStringLiteral("ghostSuffix"), ghostSuffix},
            {QStringLiteral("ghostIsContinuation"), isCont},
            {QStringLiteral("replaceStart"), tokenStart},
            {QStringLiteral("replaceEnd"), tokenEnd},
            {QStringLiteral("count"), counts.value(r.ns + QLatin1Char(':') + r.key, 0)},
        });
    }
    return out;
}

void TagTranslationService::updateDatabase() {
    if (!m_net || !m_db || m_downloading) return;
    m_downloading = true;
    emit statusChanged();

    RequestOptions opts;
    opts.timeoutMs = 120000;
    const QUrl url(QStringLiteral("https://fastly.jsdelivr.net/gh/EhTagTranslation/DatabaseReleases/db.html.json"));
    m_net->get(url, opts, [this](HttpResponse resp) {
        if (!resp.ok() || resp.body.isEmpty()) {
            m_downloading = false;
            emit statusChanged();
            emit toastMessage(QStringLiteral("Falha ao baixar banco de tradução de tags"));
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
            // Build namespace translation lookup from "rows" section if present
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
                m_downloading = false;
                if (count > 0) {
                    m_tagCount = count;
                    m_lastTimestamp = ts;
                    emit toastMessage(QStringLiteral("Banco de tags atualizado (%1 tags)").arg(count));
                }
                emit statusChanged();
            }, Qt::QueuedConnection);
        });
    });
}

} // namespace acervo
