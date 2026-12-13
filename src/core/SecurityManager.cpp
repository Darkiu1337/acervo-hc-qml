#include "SecurityManager.h"
#include "SettingsManager.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QPasswordDigestor>
#include <QRandomGenerator>

namespace acervo {

namespace {
constexpr int kPbkdf2Iterations = 210000;
constexpr int kSaltBytes = 16;
constexpr int kKeyBytes = 32;
} // namespace

SecurityManager::SecurityManager(SettingsManager* settings, QObject* parent)
    : QObject(parent), m_settings(settings) {
    m_inactiveTimer.setSingleShot(true);
    m_inactiveTimer.setInterval(3000);
    connect(&m_inactiveTimer, &QTimer::timeout, this, [this]() {
        if (m_settings && m_settings->enablePasswordLock() && m_settings->enableAuthOnResume() && hasPassword()) {
            lockNow();
        }
    });

    if (m_settings && m_settings->enablePasswordLock() && hasPassword()) {
        m_locked = true;
    }
}

bool SecurityManager::hasPassword() const {
    return m_settings && !m_settings->encryptedPassword().isEmpty();
}

bool SecurityManager::constantTimeEquals(const QByteArray& a, const QByteArray& b) {
    if (a.size() != b.size()) return false;
    unsigned char diff = 0;
    for (int i = 0; i < a.size(); ++i) {
        diff |= static_cast<unsigned char>(a.at(i) ^ b.at(i));
    }
    return diff == 0;
}

QString SecurityManager::hashPasswordMd5(const QString& plain) {
    return QString::fromLatin1(QCryptographicHash::hash(plain.toUtf8(), QCryptographicHash::Md5).toHex());
}

QString SecurityManager::hashPasswordSha256(const QString& plain) {
    return QStringLiteral("sha256:") +
           QString::fromLatin1(QCryptographicHash::hash(plain.toUtf8(), QCryptographicHash::Sha256).toHex());
}

QString SecurityManager::hashPasswordPbkdf2(const QString& plain) {
    QByteArray salt(kSaltBytes, Qt::Uninitialized);
    QRandomGenerator::system()->generate(salt.begin(), salt.end());
    const QByteArray dk = QPasswordDigestor::deriveKeyPbkdf2(
        QCryptographicHash::Sha256, plain.toUtf8(), salt, kPbkdf2Iterations, kKeyBytes);
    return QStringLiteral("pbkdf2$%1$%2$%3")
        .arg(kPbkdf2Iterations)
        .arg(QString::fromLatin1(salt.toHex()), QString::fromLatin1(dk.toHex()));
}

bool SecurityManager::verifyPbkdf2(const QString& plain, const QString& stored) {
    const QStringList parts = stored.split(QLatin1Char('$'));
    if (parts.size() != 4 || parts.at(0) != QLatin1String("pbkdf2")) return false;
    bool okIter = false;
    const int iters = parts.at(1).toInt(&okIter);
    if (!okIter || iters < 10000 || iters > 5000000) return false;
    const QByteArray salt = QByteArray::fromHex(parts.at(2).toLatin1());
    const QByteArray expected = QByteArray::fromHex(parts.at(3).toLatin1());
    if (salt.isEmpty() || expected.isEmpty()) return false;
    const QByteArray derived = QPasswordDigestor::deriveKeyPbkdf2(
        QCryptographicHash::Sha256, plain.toUtf8(), salt, iters, expected.size());
    return constantTimeEquals(derived, expected);
}

bool SecurityManager::unlock(const QString& password) {
    if (!m_settings || !hasPassword()) {
        m_locked = false;
        m_failedAttempts = 0;
        m_lockoutUntilMs = 0;
        emit stateChanged();
        return true;
    }

    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (now < m_lockoutUntilMs) {
        return false;
    }

    const QString stored = m_settings->encryptedPassword();
    bool ok = false;
    bool needsUpgrade = false;
    if (stored.startsWith(QStringLiteral("pbkdf2$"))) {
        ok = verifyPbkdf2(password, stored);
    } else if (stored.startsWith(QStringLiteral("sha256:"))) {
        ok = constantTimeEquals(hashPasswordSha256(password).toUtf8(), stored.toUtf8());
        needsUpgrade = ok;
    } else {
        // Compatible with Flutter JHenTai MD5 password hash
        ok = constantTimeEquals(hashPasswordMd5(password).toLower().toUtf8(), stored.toLower().toUtf8());
        needsUpgrade = ok;
    }

    if (ok) {
        m_locked = false;
        m_failedAttempts = 0;
        m_lockoutUntilMs = 0;
        if (needsUpgrade) {
            m_settings->setEncryptedPassword(hashPasswordPbkdf2(password));
        }
        emit stateChanged();
    } else {
        ++m_failedAttempts;
        if (m_failedAttempts >= 5) {
            m_lockoutUntilMs = now + 3000;
        }
    }
    return ok;
}

void SecurityManager::lockNow() {
    if (!hasPassword()) return;
    if (!m_locked) {
        m_locked = true;
        emit stateChanged();
    }
}

void SecurityManager::setPassword(const QString& newPassword) {
    if (!m_settings || m_locked || newPassword.isEmpty()) return;
    m_settings->setEncryptedPassword(hashPasswordPbkdf2(newPassword));
    m_settings->setEnablePasswordLock(true);
    emit stateChanged();
}

void SecurityManager::clearPassword() {
    if (!m_settings || m_locked) return;
    m_settings->setEncryptedPassword(QString());
    m_settings->setEnablePasswordLock(false);
    m_locked = false;
    emit stateChanged();
}

void SecurityManager::setWindowActive(bool active) {
    if (!m_settings) return;
    const bool wantBlur = !active && m_settings->enablePrivacyBlur();
    if (m_blurred != wantBlur) {
        m_blurred = wantBlur;
        emit stateChanged();
    }
    if (!active && m_settings->enablePasswordLock() && m_settings->enableAuthOnResume() && hasPassword()) {
        m_inactiveTimer.start();
    } else if (active) {
        m_inactiveTimer.stop();
    }
}

} // namespace acervo
