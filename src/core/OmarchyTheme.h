#pragma once

#include <QColor>
#include <QFileSystemWatcher>
#include <QObject>
#include <QString>
#include <QTimer>

namespace acervo {

class OmarchyTheme : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString themeMode READ themeMode WRITE setThemeMode NOTIFY changed)
    Q_PROPERTY(QString themeName READ themeName NOTIFY changed)
    Q_PROPERTY(bool isDark READ isDark NOTIFY changed)
    Q_PROPERTY(QString customAccent READ customAccent WRITE setCustomAccent NOTIFY changed)

    Q_PROPERTY(QColor background READ background NOTIFY changed)
    Q_PROPERTY(QColor darkBackground READ darkBackground NOTIFY changed)
    Q_PROPERTY(QColor darkerBackground READ darkerBackground NOTIFY changed)
    Q_PROPERTY(QColor lighterBackground READ lighterBackground NOTIFY changed)

    Q_PROPERTY(QColor foreground READ foreground NOTIFY changed)
    Q_PROPERTY(QColor darkForeground READ darkForeground NOTIFY changed)
    Q_PROPERTY(QColor lightForeground READ lightForeground NOTIFY changed)
    Q_PROPERTY(QColor brightForeground READ brightForeground NOTIFY changed)

    Q_PROPERTY(QColor accent READ accent NOTIFY changed)
    Q_PROPERTY(QColor selection READ selection NOTIFY changed)
    Q_PROPERTY(QColor muted READ muted NOTIFY changed)

    Q_PROPERTY(QColor red READ red NOTIFY changed)
    Q_PROPERTY(QColor yellow READ yellow NOTIFY changed)
    Q_PROPERTY(QColor orange READ orange NOTIFY changed)
    Q_PROPERTY(QColor green READ green NOTIFY changed)
    Q_PROPERTY(QColor cyan READ cyan NOTIFY changed)
    Q_PROPERTY(QColor blue READ blue NOTIFY changed)
    Q_PROPERTY(QColor magenta READ magenta NOTIFY changed)
    Q_PROPERTY(QColor brown READ brown NOTIFY changed)

public:
    explicit OmarchyTheme(QObject* parent = nullptr);

    QString themeMode() const { return m_themeMode; }
    void setThemeMode(const QString& mode);

    QString customAccent() const { return m_customAccent; }
    void setCustomAccent(const QString& hex);

    QString themeName() const { return m_themeName; }
    bool isDark() const { return m_isDark; }

    QColor background() const { return m_background; }
    QColor darkBackground() const { return m_darkBackground; }
    QColor darkerBackground() const { return m_darkerBackground; }
    QColor lighterBackground() const { return m_lighterBackground; }

    QColor foreground() const { return m_foreground; }
    QColor darkForeground() const { return m_darkForeground; }
    QColor lightForeground() const { return m_lightForeground; }
    QColor brightForeground() const { return m_brightForeground; }

    QColor accent() const;
    QColor selection() const { return m_selection; }
    QColor muted() const { return m_muted; }

    QColor red() const { return m_red; }
    QColor yellow() const { return m_yellow; }
    QColor orange() const { return m_orange; }
    QColor green() const { return m_green; }
    QColor cyan() const { return m_cyan; }
    QColor blue() const { return m_blue; }
    QColor magenta() const { return m_magenta; }
    QColor brown() const { return m_brown; }

    Q_INVOKABLE void reload();
    Q_INVOKABLE QColor categoryColor(const QString& category) const;
    Q_INVOKABLE QColor namespaceColor(const QString& ns) const;
    Q_INVOKABLE QColor favoriteColor(int favIndex) const;

signals:
    void changed();

private:
    void setupWatcher();
    void applyBuiltInDark();
    void applyBuiltInLight();
    bool loadFromToml(const QString& path);

    QFileSystemWatcher m_watcher;
    QTimer m_debounceTimer;

    QString m_themeMode = QStringLiteral("dark");
    QString m_themeName = QStringLiteral("Acervo Crimson");
    QString m_customAccent;
    bool m_isDark = true;

    QColor m_background{QStringLiteral("#070707")};
    QColor m_darkBackground{QStringLiteral("#030303")};
    QColor m_darkerBackground{QStringLiteral("#030303")};
    QColor m_lighterBackground{QStringLiteral("#151515")};

    QColor m_foreground{QStringLiteral("#FAFAFA")};
    QColor m_darkForeground{QStringLiteral("#8E8E8E")};
    QColor m_lightForeground{QStringLiteral("#E0E0E0")};
    QColor m_brightForeground{QStringLiteral("#FFFFFF")};

    QColor m_accent{QStringLiteral("#C8323C")};
    QColor m_selection{QStringLiteral("#1E1E1E")};
    QColor m_muted{QStringLiteral("#666666")};

    QColor m_red{QStringLiteral("#C8323C")};
    QColor m_yellow{QStringLiteral("#FFD600")};
    QColor m_orange{QStringLiteral("#FF6D00")};
    QColor m_green{QStringLiteral("#00E676")};
    QColor m_cyan{QStringLiteral("#00E5FF")};
    QColor m_blue{QStringLiteral("#2979FF")};
    QColor m_magenta{QStringLiteral("#D500F9")};
    QColor m_brown{QStringLiteral("#B85C28")};
};

} // namespace acervo
