#pragma once

#include <QObject>
#include <QString>
#include <QTimer>

namespace acervo {

class SettingsManager;

class SecurityManager : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool locked READ isLocked NOTIFY stateChanged)
    Q_PROPERTY(bool blurred READ isBlurred NOTIFY stateChanged)
    Q_PROPERTY(bool hasPassword READ hasPassword NOTIFY stateChanged)
public:
    explicit SecurityManager(SettingsManager* settings, QObject* parent = nullptr);

    bool isLocked() const { return m_locked; }
    bool isBlurred() const { return m_blurred; }
    bool hasPassword() const;

    Q_INVOKABLE bool unlock(const QString& password);
    Q_INVOKABLE void lockNow();
    Q_INVOKABLE void setPassword(const QString& newPassword);
    Q_INVOKABLE void clearPassword();
    Q_INVOKABLE void setWindowActive(bool active);

signals:
    void stateChanged();

private:
    static QString hashPasswordMd5(const QString& plain);
    static QString hashPasswordSha256(const QString& plain);
    static QString hashPasswordPbkdf2(const QString& plain);
    static bool verifyPbkdf2(const QString& plain, const QString& stored);
    static bool constantTimeEquals(const QByteArray& a, const QByteArray& b);

    SettingsManager* m_settings = nullptr;
    bool m_locked = false;
    bool m_blurred = false;
    int m_failedAttempts = 0;
    qint64 m_lockoutUntilMs = 0;
    QTimer m_inactiveTimer;
};

} // namespace acervo
