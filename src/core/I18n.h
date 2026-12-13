#pragma once

#include <QHash>
#include <QObject>
#include <QString>

namespace acervo {

class I18n : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString locale READ locale WRITE setLocale NOTIFY localeChanged)
    Q_PROPERTY(int revision READ revision NOTIFY localeChanged)
public:
    explicit I18n(QObject* parent = nullptr);

    QString locale() const { return m_locale; }
    void setLocale(const QString& loc);
    int revision() const { return m_revision; }

    Q_INVOKABLE QString t(const QString& key) const;

signals:
    void localeChanged();

private:
    void loadCatalogs();

    QString m_locale = QStringLiteral("pt-BR");
    int m_revision = 0;
    QHash<QString, QString> m_ptBr;
    QHash<QString, QString> m_enUs;
};

} // namespace acervo
