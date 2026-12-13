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

QVariantList TagTranslationService::autocomplete(const QString& query, int limit) const {
    QVariantList out;
    if (query.isEmpty() || query.endsWith(QLatin1Char(' '))) return out;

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

    // Quote-aware scan to locate the start of the active trailing token
    bool inQuotes = false;
    int tokenStart = 0;
    for (int i = 0; i < query.size(); ++i) {
        const QChar ch = query.at(i);
        if (ch == QLatin1Char('"')) {
            inQuotes = !inQuotes;
        } else if (ch.isSpace() && !inQuotes) {
            tokenStart = i + 1;
        }
    }
    if (tokenStart >= query.size()) return out;

    QString token = query.mid(tokenStart);
    QString prefix;
    if (token.startsWith(QLatin1Char('-')) || token.startsWith(QLatin1Char('~'))) {
        prefix = token.left(1);
        token = token.mid(1);
    }
    if (token.isEmpty()) return out;

    const int colon = token.indexOf(QLatin1Char(':'));
    if (colon < 0) {
        // Suggest matching E-Hentai/ExHentai category namespaces (even when tag DB isn't downloaded yet)
        const QString low = token.toLower();
        for (const auto& def : kNamespaces) {
            const QString ns = QString::fromLatin1(def.ns);
            const QString alias = QString::fromLatin1(def.alias);
            const QString label = QString::fromUtf8(def.label);
            const bool matches = ns.startsWith(low) ||
                                 (!alias.isEmpty() && alias == low) ||
                                 label.toLower().startsWith(low);
            if (matches) {
                out.append(QVariantMap{
                    {QStringLiteral("isNamespace"), true},
                    {QStringLiteral("ns"), ns},
                    {QStringLiteral("alias"), alias},
                    {QStringLiteral("key"), QString()},
                    {QStringLiteral("translatedNs"), label},
                    {QStringLiteral("translatedKey"),
                     alias.isEmpty()
                         ? QStringLiteral("%1 · ex: %2").arg(label, QString::fromUtf8(def.example))
                         : QStringLiteral("%1 (atalho %2:) · ex: %3").arg(label, alias, QString::fromUtf8(def.example))},
                    {QStringLiteral("token"), prefix + ns + QLatin1Char(':')},
                    {QStringLiteral("replaceStart"), tokenStart},
                    {QStringLiteral("count"), 0},
                });
            }
        }
    }

    // Resolve short namespace aliases (e.g. f: -> female, a: -> artist, l: -> language)
    QString nsFilter;
    QString searchPart = token;
    if (colon >= 0) {
        nsFilter = token.left(colon).trimmed().toLower();
        for (const auto& def : kNamespaces) {
            if (def.alias[0] != '\0' && nsFilter == QLatin1String(def.alias)) {
                nsFilter = QString::fromLatin1(def.ns);
                break;
            }
        }
        searchPart = token.mid(colon + 1);
        if (searchPart.startsWith(QLatin1Char('"'))) searchPart.remove(0, 1);
        if (searchPart.endsWith(QLatin1Char('"'))) searchPart.chop(1);
        if (searchPart.endsWith(QLatin1Char('$'))) searchPart.chop(1);

        // If user just typed "female:" or "f:" (before 2 chars of tag name), show inline syntax hint
        if (searchPart.size() < 2) {
            for (const auto& def : kNamespaces) {
                if (nsFilter == QLatin1String(def.ns)) {
                    out.append(QVariantMap{
                        {QStringLiteral("isNamespace"), true},
                        {QStringLiteral("isHint"), true},
                        {QStringLiteral("ns"), nsFilter},
                        {QStringLiteral("alias"), QString::fromLatin1(def.alias)},
                        {QStringLiteral("key"), QStringLiteral("\"tag$\"")},
                        {QStringLiteral("translatedNs"), QString::fromUtf8(def.label)},
                        {QStringLiteral("translatedKey"),
                         QStringLiteral("%1 · use aspas se tiver espaço e $ para exato · ex: %2")
                             .arg(QString::fromUtf8(def.label), QString::fromUtf8(def.example))},
                        {QStringLiteral("token"), prefix + nsFilter + QStringLiteral(":\"")},
                        {QStringLiteral("replaceStart"), tokenStart},
                        {QStringLiteral("count"), 0},
                    });
                    break;
                }
            }
            return out;
        }
    }

    if (!m_db || searchPart.size() < 2) return out;

    auto rows = m_db->searchTags(searchPart, nsFilter.isEmpty() ? limit * 2 : limit * 6);
    if (!nsFilter.isEmpty()) {
        rows.erase(std::remove_if(rows.begin(), rows.end(),
                                  [&nsFilter](const TagTranslationRow& r) {
                                      return r.ns.compare(nsFilter, Qt::CaseInsensitive) != 0 &&
                                             r.translatedNamespace.compare(nsFilter, Qt::CaseInsensitive) != 0;
                                  }),
                   rows.end());
    }
    QStringList countKeys;
    for (const auto& r : rows) countKeys.append(r.ns + QLatin1Char(':') + r.key);
    const auto counts = m_db->lookupTagCounts(countKeys);

    std::sort(rows.begin(), rows.end(), [&](const TagTranslationRow& a, const TagTranslationRow& b) {
        const int ca = counts.value(a.ns + QLatin1Char(':') + a.key, 0);
        const int cb = counts.value(b.ns + QLatin1Char(':') + b.key, 0);
        if (ca != cb) return ca > cb;
        return a.key.size() < b.key.size();
    });

    const int remaining = qMax(0, limit - static_cast<int>(out.size()));
    for (int i = 0; i < qMin(static_cast<int>(rows.size()), remaining); ++i) {
        const auto& r = rows.at(i);
        const QString fullToken = prefix + QStringLiteral("%1:\"%2$\"").arg(r.ns, r.key);
        out.append(QVariantMap{
            {QStringLiteral("isNamespace"), false},
            {QStringLiteral("ns"), r.ns},
            {QStringLiteral("key"), r.key},
            {QStringLiteral("translatedNs"), r.translatedNamespace},
            {QStringLiteral("translatedKey"), r.tagName},
            {QStringLiteral("token"), fullToken},
            {QStringLiteral("replaceStart"), tokenStart},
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
