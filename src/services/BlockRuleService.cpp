#include "BlockRuleService.h"
#include "../core/SettingsManager.h"
#include "../network/NetworkClient.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QPointer>
#include <QRegularExpression>
#include <QUuid>

namespace acervo {

BlockRuleService::BlockRuleService(DatabaseManager* db, SettingsManager* settings, NetworkClient* net, QObject* parent)
    : QObject(parent), m_db(db), m_settings(settings), m_net(net) {}

void BlockRuleService::load() {
    m_rules.clear();
    m_galleryGroups.clear();
    m_commentGroups.clear();

    if (m_db) {
        m_rules = m_db->getAllBlockRules();
        for (const auto& r : m_rules) {
            CompiledRule cr;
            cr.row = r;
            if (r.pattern == 70) {
                cr.regex = QRegularExpression(r.expression, QRegularExpression::CaseInsensitiveOption);
            }
            if (r.target == 0) m_galleryGroups[r.groupId].append(std::move(cr));
            else m_commentGroups[r.groupId].append(std::move(cr));
        }

        if (const auto cached = m_db->getConfig(QStringLiteral("builtInBlockedUser")); cached.has_value()) {
            loadBuiltInFromJson(cached->toUtf8());
        } else {
            QFile res(QStringLiteral(":/AcervoHC/built_in_blocked_user.json"));
            if (res.open(QIODevice::ReadOnly)) loadBuiltInFromJson(res.readAll());
        }
    }
    emit changed();
}

void BlockRuleService::loadBuiltInFromJson(const QByteArray& json) {
    QJsonParseError pe;
    const auto doc = QJsonDocument::fromJson(json, &pe);
    if (pe.error != QJsonParseError::NoError || !doc.isObject()) return;
    const auto arr = doc.object().value(QStringLiteral("blockedUsers")).toArray();
    m_builtInUserIds.clear();
    m_builtInUserNames.clear();
    for (const auto& v : arr) {
        const auto o = v.toObject();
        const QString uid = o.value(QStringLiteral("userId")).toVariant().toString();
        const QString name = o.value(QStringLiteral("name")).toString();
        if (!uid.isEmpty()) m_builtInUserIds.insert(uid);
        if (!name.isEmpty()) m_builtInUserNames.insert(name.toLower());
    }
}

void BlockRuleService::refreshBuiltInBlockedUsers() {
    if (!m_net) return;
    const QUrl url(QStringLiteral("https://raw.githubusercontent.com/Darkiu1337/acervo-hc/refs/heads/master/built_in_blocked_user.json"));
    QPointer<BlockRuleService> self(this);
    m_net->get(url, {}, [self](HttpResponse resp) {
        if (!self || !resp.ok() || resp.body.isEmpty()) return;
        QJsonParseError pe;
        const auto doc = QJsonDocument::fromJson(resp.body, &pe);
        if (pe.error != QJsonParseError::NoError || !doc.isObject() ||
            !doc.object().contains(QStringLiteral("blockedUsers"))) {
            return;
        }
        self->loadBuiltInFromJson(resp.body);
        if (self->m_db) self->m_db->setConfig(QStringLiteral("builtInBlockedUser"), QString::fromUtf8(resp.body));
    });
}

bool BlockRuleService::matchValue(const QString& candidate, int pattern, const QString& expr, const QRegularExpression& compiledRegex) {
    auto parseNum = [](const QString& s, bool* ok) -> double {
        QString t = s.trimmed();
        if (t.startsWith(QStringLiteral("Score "), Qt::CaseInsensitive)) t = t.mid(6).trimmed();
        return t.toDouble(ok);
    };
    switch (pattern) {
    case 0: // equal
        return candidate.compare(expr, Qt::CaseInsensitive) == 0;
    case 10: { // gt
        bool okC = false, okE = false;
        const double cv = parseNum(candidate, &okC), ev = parseNum(expr, &okE);
        return okC && okE && cv > ev;
    }
    case 20: { // gte
        bool okC = false, okE = false;
        const double cv = parseNum(candidate, &okC), ev = parseNum(expr, &okE);
        return okC && okE && cv >= ev;
    }
    case 30: { // st (<)
        bool okC = false, okE = false;
        const double cv = parseNum(candidate, &okC), ev = parseNum(expr, &okE);
        return okC && okE && cv < ev;
    }
    case 40: { // ste (<=)
        bool okC = false, okE = false;
        const double cv = parseNum(candidate, &okC), ev = parseNum(expr, &okE);
        return okC && okE && cv <= ev;
    }
    case 50: // like (contains)
        return candidate.contains(expr, Qt::CaseInsensitive);
    case 60: // notContain
        return !candidate.contains(expr, Qt::CaseInsensitive);
    case 70: { // regex (precompiled on load)
        return compiledRegex.isValid() && compiledRegex.match(candidate).hasMatch();
    }
    default:
        return false;
    }
}

bool BlockRuleService::matchGalleryRule(const Gallery& g, const CompiledRule& cr) {
    const BlockRuleRow& r = cr.row;
    switch (r.attribute) {
    case 0: // title (De Morgan: for notContain, NEITHER title nor altTitle may contain expr)
        if (r.pattern == 60) {
            return matchValue(g.title, r.pattern, r.expression, cr.regex) &&
                   (g.altTitle.isEmpty() || matchValue(g.altTitle, r.pattern, r.expression, cr.regex));
        }
        return matchValue(g.title, r.pattern, r.expression, cr.regex) ||
               (!g.altTitle.isEmpty() && matchValue(g.altTitle, r.pattern, r.expression, cr.regex));
    case 10: { // tag
        if (r.pattern == 60) {
            for (const auto& t : g.tags) {
                if (t.raw().contains(r.expression, Qt::CaseInsensitive)) return false;
                if (!t.translatedKey.isEmpty() &&
                    (t.translatedNs + QLatin1Char(':') + t.translatedKey).contains(r.expression, Qt::CaseInsensitive)) {
                    return false;
                }
            }
            return true;
        }
        for (const auto& t : g.tags) {
            if (matchValue(t.raw(), r.pattern, r.expression, cr.regex)) return true;
            if (!t.translatedKey.isEmpty() &&
                matchValue(t.translatedNs + QLatin1Char(':') + t.translatedKey, r.pattern, r.expression, cr.regex)) {
                return true;
            }
        }
        return false;
    }
    case 20: // uploader
        return matchValue(g.uploader, r.pattern, r.expression, cr.regex);
    case 30: // gid
        return matchValue(QString::number(g.gid), r.pattern, r.expression, cr.regex);
    default:
        return false;
    }
}

bool BlockRuleService::matchCommentRule(const GalleryComment& c, const CompiledRule& cr) {
    const BlockRuleRow& r = cr.row;
    switch (r.attribute) {
    case 100: return matchValue(c.username, r.pattern, r.expression, cr.regex);
    case 110: return matchValue(c.userId, r.pattern, r.expression, cr.regex);
    case 120: return matchValue(c.score, r.pattern, r.expression, cr.regex);
    case 130: return matchValue(c.contentText, r.pattern, r.expression, cr.regex);
    default: return false;
    }
}

bool BlockRuleService::isGalleryBlocked(const Gallery& g) const {
    for (auto it = m_galleryGroups.constBegin(); it != m_galleryGroups.constEnd(); ++it) {
        bool allMatch = !it.value().isEmpty();
        for (const auto& r : it.value()) {
            if (!matchGalleryRule(g, r)) {
                allMatch = false;
                break;
            }
        }
        if (allMatch) return true;
    }
    return false;
}

bool BlockRuleService::isCommentBlocked(const GalleryComment& c) const {
    if (m_settings && m_settings->useBuiltInBlockedUsers()) {
        if (!c.userId.isEmpty() && m_builtInUserIds.contains(c.userId)) return true;
        if (!c.username.isEmpty() && m_builtInUserNames.contains(c.username.toLower())) return true;
    }
    for (auto it = m_commentGroups.constBegin(); it != m_commentGroups.constEnd(); ++it) {
        bool allMatch = !it.value().isEmpty();
        for (const auto& r : it.value()) {
            if (!matchCommentRule(c, r)) {
                allMatch = false;
                break;
            }
        }
        if (allMatch) return true;
    }
    return false;
}

QList<Gallery> BlockRuleService::filterGalleries(const QList<Gallery>& input) const {
    if (m_galleryGroups.isEmpty()) return input;
    QList<Gallery> out;
    out.reserve(input.size());
    for (const auto& g : input) {
        if (!isGalleryBlocked(g)) out.append(g);
    }
    return out;
}

QList<GalleryComment> BlockRuleService::filterComments(const QList<GalleryComment>& input) const {
    QList<GalleryComment> out;
    out.reserve(input.size());
    for (const auto& c : input) {
        if (!isCommentBlocked(c)) out.append(c);
    }
    return out;
}

QVariantList BlockRuleService::rulesVariant() const {
    QVariantList out;
    for (const auto& r : m_rules) {
        out.append(QVariantMap{
            {QStringLiteral("id"), r.id},
            {QStringLiteral("groupId"), r.groupId},
            {QStringLiteral("target"), r.target},
            {QStringLiteral("attribute"), r.attribute},
            {QStringLiteral("pattern"), r.pattern},
            {QStringLiteral("expression"), r.expression},
        });
    }
    return out;
}

void BlockRuleService::addSimpleRule(int target, int attribute, int pattern, const QString& expression) {
    if (!m_db || expression.trimmed().isEmpty()) return;
    BlockRuleRow r;
    r.groupId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    r.target = target;
    r.attribute = attribute;
    r.pattern = pattern;
    r.expression = expression.trimmed();
    m_db->insertBlockRule(r);
    load();
}

void BlockRuleService::removeRuleGroup(const QString& groupId) {
    if (!m_db) return;
    m_db->deleteBlockRuleGroup(groupId);
    load();
}

void BlockRuleService::clearAllRules() {
    if (!m_db) return;
    m_db->clearBlockRules();
    load();
}

} // namespace acervo
