#include "SecurityManager.h"
#include "SettingsManager.h"

#include <QCryptographicHash>

namespace acervo {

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

QString SecurityManager::hashPasswordMd5(const QString& plain) {
    return QString::fromLatin1(QCryptographicHash::hash(plain.toUtf8(), QCryptographicHash::Md5).toHex());
}

QString SecurityManager::hashPasswordSha256(const QString& plain) {
    return QStringLiteral("sha256:") +
           QString::fromLatin1(QCryptographicHash::hash(plain.toUtf8(), QCryptographicHash::Sha256).toHex());
}

bool SecurityManager::unlock(const QString& password) {
    if (!m_settings || !hasPassword()) {
        m_locked = false;
        emit stateChanged();
        return true;
    }
    const QString stored = m_settings->encryptedPassword();
    bool ok = false;
    if (stored.startsWith(QStringLiteral("sha256:"))) {
        ok = (hashPasswordSha256(password) == stored);
    } else {
        // Compatible with Flutter JHenTai MD5 password hash
        ok = (hashPasswordMd5(password).compare(stored, Qt::CaseInsensitive) == 0);
    }
    if (ok) {
        m_locked = false;
        emit stateChanged();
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
    if (!m_settings || newPassword.isEmpty()) return;
    m_settings->setEncryptedPassword(hashPasswordSha256(newPassword));
    m_settings->setEnablePasswordLock(true);
    emit stateChanged();
}

void SecurityManager::clearPassword() {
    if (!m_settings) return;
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
