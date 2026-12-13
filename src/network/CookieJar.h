#pragma once

#include <QHash>
#include <QNetworkCookie>
#include <QObject>
#include <QString>
#include <QUrl>

namespace acervo {

class DatabaseManager;

class CookieJar : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool ehLoggedIn READ isEhLoggedIn NOTIFY authChanged)
    Q_PROPERTY(bool hasIgneous READ hasIgneous NOTIFY authChanged)
    Q_PROPERTY(QString ehMemberId READ ehMemberId NOTIFY authChanged)
    Q_PROPERTY(QString ehUserName READ ehUserName NOTIFY authChanged)
    Q_PROPERTY(QString ehAvatarUrl READ ehAvatarUrl NOTIFY authChanged)
    Q_PROPERTY(bool xlecxLoggedIn READ isXlecxLoggedIn NOTIFY authChanged)
    Q_PROPERTY(QString xlecxUserName READ xlecxUserName NOTIFY authChanged)

public:
    explicit CookieJar(DatabaseManager* db, QObject* parent = nullptr);

    void load();

    // E-Hentai / ExHentai cookies
    bool isEhLoggedIn() const;
    bool hasIgneous() const;
    QString ehMemberId() const { return m_ehCookies.value(QStringLiteral("ipb_member_id")); }
    QString ehPassHash() const { return m_ehCookies.value(QStringLiteral("ipb_pass_hash")); }
    QString ehIgneous() const { return m_ehCookies.value(QStringLiteral("igneous")); }
    QString ehUserName() const { return m_ehUserName; }
    QString ehAvatarUrl() const { return m_ehAvatarUrl; }
    void setEhProfile(const QString& userName, const QString& avatarUrl);

    QString ehCookieHeader(bool includeIgneous = true) const;
    QString exportEhCookieString() const;
    Q_INVOKABLE bool importEhCookieString(const QString& raw);
    void storeEhCookies(const QList<QNetworkCookie>& cookies);
    void setEhCookie(const QString& name, const QString& value);
    void removeEhCookie(const QString& name);
    Q_INVOKABLE void clearEhSession();

    // Xlecx cookies
    bool isXlecxLoggedIn() const;
    QString xlecxUserName() const { return m_xlecxUserName; }
    QString xlecxCookieHeader() const;
    QHash<QString, QString> xlecxCookies() const { return m_xlecxCookies; }
    void setXlecxSession(const QHash<QString, QString>& cookies, const QString& username);
    Q_INVOKABLE bool importXlecxCookieString(const QString& raw);
    Q_INVOKABLE void clearXlecxSession();

    static bool isEhHost(const QString& host);
    static bool isXlecxHost(const QString& host);

signals:
    void authChanged();

private:
    void saveEh();
    void saveXlecx();

    DatabaseManager* m_db = nullptr;
    QHash<QString, QString> m_ehCookies;
    QString m_ehUserName;
    QString m_ehAvatarUrl;

    QHash<QString, QString> m_xlecxCookies;
    QString m_xlecxUserName;
};

} // namespace acervo
