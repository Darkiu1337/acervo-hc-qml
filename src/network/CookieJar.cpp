#include "CookieJar.h"
#include "../core/DatabaseManager.h"

#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

namespace acervo {

CookieJar::CookieJar(DatabaseManager* db, QObject* parent) : QObject(parent), m_db(db) {}

void CookieJar::load() {
    if (!m_db) return;

    m_ehCookies.clear();
    if (const auto raw = m_db->getConfig(QStringLiteral("ehCookies")); raw.has_value()) {
        const auto obj = QJsonDocument::fromJson(raw->toUtf8()).object();
        for (auto it = obj.begin(); it != obj.end(); ++it) {
            const QString k = it.key();
            const QString v = it.value().toString();
            if (!v.isEmpty() && k != QLatin1String("__utmp") && !(k == QLatin1String("igneous") && v == QLatin1String("mystery"))) {
                m_ehCookies.insert(k, v);
            }
        }
    }

    if (const auto raw = m_db->getConfig(QStringLiteral("userSetting")); raw.has_value()) {
        const auto obj = QJsonDocument::fromJson(raw->toUtf8()).object();
        m_ehUserName = obj.value(QStringLiteral("nickName")).toString(obj.value(QStringLiteral("userName")).toString());
        m_ehAvatarUrl = obj.value(QStringLiteral("avatarImgUrl")).toString();
        const QString mid = obj.value(QStringLiteral("ipbMemberId")).toVariant().toString();
        const QString ph = obj.value(QStringLiteral("ipbPassHash")).toString();
        if (!mid.isEmpty() && mid != QLatin1String("0") && !m_ehCookies.contains(QStringLiteral("ipb_member_id"))) {
            m_ehCookies.insert(QStringLiteral("ipb_member_id"), mid);
        }
        if (!ph.isEmpty() && !m_ehCookies.contains(QStringLiteral("ipb_pass_hash"))) {
            m_ehCookies.insert(QStringLiteral("ipb_pass_hash"), ph);
        }
    }

    m_xlecxCookies.clear();
    m_xlecxUserName.clear();
    if (const auto raw = m_db->getConfig(QStringLiteral("xlecxSession")); raw.has_value()) {
        const auto obj = QJsonDocument::fromJson(raw->toUtf8()).object();
        const QString sid = obj.value(QStringLiteral("phpsessid")).toString();
        const QString uid = obj.value(QStringLiteral("dleUserId")).toString();
        const QString pwd = obj.value(QStringLiteral("dlePassword")).toString();
        if (!sid.isEmpty()) m_xlecxCookies.insert(QStringLiteral("PHPSESSID"), sid);
        if (!uid.isEmpty()) m_xlecxCookies.insert(QStringLiteral("dle_user_id"), uid);
        if (!pwd.isEmpty()) m_xlecxCookies.insert(QStringLiteral("dle_password"), pwd);
        m_xlecxUserName = obj.value(QStringLiteral("username")).toString();
    }

    emit authChanged();
}

bool CookieJar::isEhLoggedIn() const {
    const QString id = m_ehCookies.value(QStringLiteral("ipb_member_id"));
    const QString hash = m_ehCookies.value(QStringLiteral("ipb_pass_hash"));
    return !id.isEmpty() && id != QLatin1String("0") && !hash.isEmpty();
}

bool CookieJar::hasIgneous() const {
    const QString ig = m_ehCookies.value(QStringLiteral("igneous"));
    return !ig.isEmpty() && ig != QLatin1String("mystery") && ig != QLatin1String("deleted") && ig != QLatin1String("null");
}

void CookieJar::setEhProfile(const QString& userName, const QString& avatarUrl) {
    m_ehUserName = userName;
    m_ehAvatarUrl = avatarUrl;
    saveEh();
    emit authChanged();
}

QString CookieJar::ehCookieHeader(bool includeIgneous) const {
    QStringList parts;
    parts.append(QStringLiteral("nw=1"));
    parts.append(QStringLiteral("datatags=1"));
    for (auto it = m_ehCookies.constBegin(); it != m_ehCookies.constEnd(); ++it) {
        if (it.key() == QLatin1String("nw") || it.key() == QLatin1String("datatags")) continue;
        if (!includeIgneous && it.key() == QLatin1String("igneous")) continue;
        if (!it.value().isEmpty()) {
            parts.append(it.key() + QLatin1Char('=') + it.value());
        }
    }
    return parts.join(QStringLiteral("; "));
}

QString CookieJar::exportEhCookieString() const {
    QStringList parts;
    for (const QString& k : {QStringLiteral("ipb_member_id"), QStringLiteral("ipb_pass_hash"),
                             QStringLiteral("igneous"), QStringLiteral("sk")}) {
        const QString v = m_ehCookies.value(k);
        if (!v.isEmpty()) parts.append(k + QLatin1Char('=') + v);
    }
    return parts.join(QStringLiteral("; "));
}

bool CookieJar::importEhCookieString(const QString& raw) {
    static const QRegularExpression idRe(QStringLiteral(R"(ipb_member_id\s*[=:]\s*([A-Za-z0-9_-]+))"));
    static const QRegularExpression hashRe(QStringLiteral(R"(ipb_pass_hash\s*[=:]\s*([A-Za-z0-9_-]+))"));
    static const QRegularExpression igRe(QStringLiteral(R"(igneous\s*[=:]\s*([A-Za-z0-9_-]+))"));
    static const QRegularExpression skRe(QStringLiteral(R"(\bsk\s*[=:]\s*([A-Za-z0-9_-]+))"));

    const auto idM = idRe.match(raw);
    const auto hashM = hashRe.match(raw);
    if (!idM.hasMatch() || !hashM.hasMatch()) return false;

    // Reset previous account cookies/profile so switching accounts never mixes sessions
    m_ehCookies.clear();
    m_ehUserName.clear();
    m_ehAvatarUrl.clear();

    m_ehCookies.insert(QStringLiteral("ipb_member_id"), idM.captured(1));
    m_ehCookies.insert(QStringLiteral("ipb_pass_hash"), hashM.captured(1));
    if (const auto igM = igRe.match(raw); igM.hasMatch()) {
        const QString ig = igM.captured(1);
        if (ig != QLatin1String("mystery") && ig != QLatin1String("deleted") && ig != QLatin1String("null")) {
            m_ehCookies.insert(QStringLiteral("igneous"), ig);
        }
    }
    if (const auto skM = skRe.match(raw); skM.hasMatch()) {
        m_ehCookies.insert(QStringLiteral("sk"), skM.captured(1));
    }
    saveEh();
    emit authChanged();
    return true;
}

void CookieJar::storeEhCookies(const QList<QNetworkCookie>& cookies) {
    bool modified = false;
    const QDateTime nowUtc = QDateTime::currentDateTimeUtc();
    for (const QNetworkCookie& c : cookies) {
        const QString name = QString::fromUtf8(c.name());
        const QString val = QString::fromUtf8(c.value());
        if (name == QLatin1String("__utmp") || name == QLatin1String("nw") || name == QLatin1String("datatags")) {
            continue;
        }
        const bool expired = !c.isSessionCookie() && c.expirationDate().isValid() && c.expirationDate() <= nowUtc;
        if (name == QLatin1String("igneous") &&
            (val.isEmpty() || val == QLatin1String("mystery") || val == QLatin1String("deleted") || expired)) {
            continue;
        }
        if (val.isEmpty() || val == QLatin1String("deleted") || expired) {
            if (m_ehCookies.remove(name) > 0) modified = true;
        } else if (m_ehCookies.value(name) != val) {
            m_ehCookies.insert(name, val);
            modified = true;
        }
    }
    if (modified) {
        saveEh();
        emit authChanged();
    }
}

void CookieJar::setEhCookie(const QString& name, const QString& value) {
    if (name == QLatin1String("igneous") && value == QLatin1String("mystery")) return;
    if (value.isEmpty()) {
        m_ehCookies.remove(name);
    } else {
        m_ehCookies.insert(name, value);
    }
    saveEh();
    emit authChanged();
}

void CookieJar::removeEhCookie(const QString& name) {
    if (m_ehCookies.remove(name) > 0) {
        saveEh();
        emit authChanged();
    }
}

void CookieJar::clearEhSession() {
    m_ehCookies.clear();
    m_ehUserName.clear();
    m_ehAvatarUrl.clear();
    saveEh();
    emit authChanged();
}

bool CookieJar::isXlecxLoggedIn() const {
    return !m_xlecxCookies.value(QStringLiteral("dle_user_id")).isEmpty() &&
           !m_xlecxCookies.value(QStringLiteral("dle_password")).isEmpty();
}

QString CookieJar::xlecxCookieHeader() const {
    QStringList parts;
    for (auto it = m_xlecxCookies.constBegin(); it != m_xlecxCookies.constEnd(); ++it) {
        if (!it.value().isEmpty()) {
            parts.append(it.key() + QLatin1Char('=') + it.value());
        }
    }
    return parts.join(QStringLiteral("; "));
}

void CookieJar::setXlecxSession(const QHash<QString, QString>& cookies, const QString& username) {
    m_xlecxCookies = cookies;
    if (!username.isEmpty()) m_xlecxUserName = username;
    saveXlecx();
    emit authChanged();
}

bool CookieJar::importXlecxCookieString(const QString& raw) {
    static const QRegularExpression pairRe(QStringLiteral(R"(([A-Za-z0-9_]+)\s*=\s*([^;\s]+))"));
    QHash<QString, QString> found;
    auto it = pairRe.globalMatch(raw);
    while (it.hasNext()) {
        const auto m = it.next();
        const QString k = m.captured(1);
        const QString v = m.captured(2);
        if (k == QLatin1String("PHPSESSID") || k == QLatin1String("dle_user_id") || k == QLatin1String("dle_password")) {
            found.insert(k, v);
        }
    }
    if (!found.contains(QStringLiteral("dle_user_id")) || !found.contains(QStringLiteral("dle_password"))) {
        return false;
    }
    m_xlecxCookies = found;
    m_xlecxUserName.clear();
    saveXlecx();
    emit authChanged();
    return true;
}

void CookieJar::clearXlecxSession() {
    m_xlecxCookies.clear();
    m_xlecxUserName.clear();
    saveXlecx();
    emit authChanged();
}

bool CookieJar::isEhHost(const QString& host) {
    const QString h = host.toLower();
    return h == QLatin1String("e-hentai.org") || h == QLatin1String("exhentai.org") ||
           h == QLatin1String("api.e-hentai.org") || h == QLatin1String("forums.e-hentai.org") ||
           h == QLatin1String("upld.e-hentai.org") || h.endsWith(QLatin1String(".e-hentai.org")) ||
           h.endsWith(QLatin1String(".exhentai.org"));
}

bool CookieJar::isXlecxHost(const QString& host) {
    const QString h = host.toLower();
    return h == QLatin1String("xlecx.one") || h.endsWith(QLatin1String(".xlecx.one"));
}

void CookieJar::saveEh() {
    if (!m_db) return;
    QJsonObject obj;
    for (auto it = m_ehCookies.constBegin(); it != m_ehCookies.constEnd(); ++it) {
        obj.insert(it.key(), it.value());
    }
    m_db->setConfig(QStringLiteral("ehCookies"),
                    QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact)));

    QJsonObject userObj;
    userObj[QStringLiteral("userName")] = m_ehUserName;
    userObj[QStringLiteral("nickName")] = m_ehUserName;
    userObj[QStringLiteral("avatarImgUrl")] = m_ehAvatarUrl;
    userObj[QStringLiteral("ipbMemberId")] = m_ehCookies.value(QStringLiteral("ipb_member_id"));
    userObj[QStringLiteral("ipbPassHash")] = m_ehCookies.value(QStringLiteral("ipb_pass_hash"));
    m_db->setConfig(QStringLiteral("userSetting"),
                    QString::fromUtf8(QJsonDocument(userObj).toJson(QJsonDocument::Compact)));
}

void CookieJar::saveXlecx() {
    if (!m_db) return;
    QJsonObject obj;
    obj[QStringLiteral("phpsessid")] = m_xlecxCookies.value(QStringLiteral("PHPSESSID"));
    obj[QStringLiteral("dleUserId")] = m_xlecxCookies.value(QStringLiteral("dle_user_id"));
    obj[QStringLiteral("dlePassword")] = m_xlecxCookies.value(QStringLiteral("dle_password"));
    obj[QStringLiteral("username")] = m_xlecxUserName;
    m_db->setConfig(QStringLiteral("xlecxSession"),
                    QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact)));
}

} // namespace acervo
