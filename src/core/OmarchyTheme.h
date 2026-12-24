#pragma once

#include <QColor>
#include <QFileSystemWatcher>
#include <QLocalSocket>
#include <QObject>
#include <QProcess>
#include <QString>
#include <QStringList>
#include <QTimer>

namespace acervo {

class OmarchyTheme : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString themeMode READ themeMode WRITE setThemeMode NOTIFY changed)
    Q_PROPERTY(QString themeName READ themeName NOTIFY changed)
    Q_PROPERTY(bool isDark READ isDark NOTIFY changed)
    Q_PROPERTY(QString customAccent READ customAccent WRITE setCustomAccent NOTIFY changed)

    Q_PROPERTY(QString fontFamily READ fontFamily WRITE setFontFamily NOTIFY changed)
    Q_PROPERTY(QString systemFont READ systemFont NOTIFY changed)
    Q_PROPERTY(QStringList availableFonts READ availableFonts NOTIFY changed)
    Q_PROPERTY(QString uiFont READ uiFont NOTIFY changed)
    Q_PROPERTY(QString monoFont READ monoFont NOTIFY changed)
    Q_PROPERTY(int radius READ radius NOTIFY changed)
    Q_PROPERTY(int controlRadius READ controlRadius NOTIFY changed)
    Q_PROPERTY(int panelRadius READ panelRadius NOTIFY changed)

    Q_PROPERTY(QColor background READ background NOTIFY changed)
    Q_PROPERTY(QColor darkBackground READ darkBackground NOTIFY changed)
    Q_PROPERTY(QColor darkerBackground READ darkerBackground NOTIFY changed)
    Q_PROPERTY(QColor lighterBackground READ lighterBackground NOTIFY changed)

    Q_PROPERTY(QColor foreground READ foreground NOTIFY changed)
    Q_PROPERTY(QColor darkForeground READ darkForeground NOTIFY changed)
    Q_PROPERTY(QColor lightForeground READ lightForeground NOTIFY changed)
    Q_PROPERTY(QColor brightForeground READ brightForeground NOTIFY changed)

    Q_PROPERTY(QColor accent READ accent NOTIFY changed)
    Q_PROPERTY(QColor accentForeground READ accentForeground NOTIFY changed)
    Q_PROPERTY(QColor dangerForeground READ dangerForeground NOTIFY changed)
    Q_PROPERTY(QColor selection READ selection NOTIFY changed)
    Q_PROPERTY(QColor muted READ muted NOTIFY changed)

    // Precomputed unified Rune surface & color tokens
    Q_PROPERTY(QColor surface READ surface NOTIFY changed)
    Q_PROPERTY(QColor surfaceElevated READ surfaceElevated NOTIFY changed)
    Q_PROPERTY(QColor surfaceElevatedHover READ surfaceElevatedHover NOTIFY changed)
    Q_PROPERTY(QColor surfaceElevatedPressed READ surfaceElevatedPressed NOTIFY changed)
    Q_PROPERTY(QColor surfaceRecessed READ surfaceRecessed NOTIFY changed)
    Q_PROPERTY(QColor surfaceHover READ surfaceHover NOTIFY changed)
    Q_PROPERTY(QColor ghostPressed READ ghostPressed NOTIFY changed)
    Q_PROPERTY(QColor surfaceHighlight READ surfaceHighlight NOTIFY changed)
    Q_PROPERTY(QColor borderSubtle READ borderSubtle NOTIFY changed)
    Q_PROPERTY(QColor borderStrong READ borderStrong NOTIFY changed)
    Q_PROPERTY(QColor textSecondary READ textSecondary NOTIFY changed)
    Q_PROPERTY(QColor textMuted READ textMuted NOTIFY changed)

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
    ~OmarchyTheme() override;

    QString themeMode() const { return m_themeMode; }
    void setThemeMode(const QString& mode);

    QString customAccent() const { return m_customAccent; }
    void setCustomAccent(const QString& hex);

    QString themeName() const { return m_themeName; }
    bool isDark() const { return m_isDark; }

    QString fontFamily() const { return m_fontFamily; }
    void setFontFamily(const QString& family);
    QString systemFont() const { return m_systemFont; }
    QStringList availableFonts() const { return m_availableFonts; }
    QString uiFont() const { return m_uiFont; }
    QString monoFont() const { return m_monoFont; }
    int radius() const { return m_radius; }
    int controlRadius() const;
    int panelRadius() const;

    QColor background() const { return m_background; }
    QColor darkBackground() const { return m_darkBackground; }
    QColor darkerBackground() const { return m_darkerBackground; }
    QColor lighterBackground() const { return m_lighterBackground; }

    QColor foreground() const { return m_foreground; }
    QColor darkForeground() const { return m_darkForeground; }
    QColor lightForeground() const { return m_lightForeground; }
    QColor brightForeground() const { return m_brightForeground; }

    QColor accent() const;
    QColor accentForeground() const { return m_accentForeground; }
    QColor dangerForeground() const { return m_dangerForeground; }
    QColor selection() const { return m_selection; }
    QColor muted() const { return m_muted; }

    QColor surface() const { return m_surface; }
    QColor surfaceElevated() const { return m_surfaceElevated; }
    QColor surfaceElevatedHover() const { return m_surfaceElevatedHover; }
    QColor surfaceElevatedPressed() const { return m_surfaceElevatedPressed; }
    QColor surfaceRecessed() const { return m_surfaceRecessed; }
    QColor surfaceHover() const { return m_surfaceHover; }
    QColor ghostPressed() const { return m_ghostPressed; }
    QColor surfaceHighlight() const { return m_surfaceHighlight; }
    QColor borderSubtle() const { return m_borderSubtle; }
    QColor borderStrong() const { return m_borderStrong; }
    QColor textSecondary() const { return m_textSecondary; }
    QColor textMuted() const { return m_textMuted; }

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
    void resolveFonts();
    void applyBuiltInDark();
    void applyBuiltInLight();
    bool loadFromToml(const QString& path);
    void recomputeDerivedColors();
    void refreshRounding();

    QFileSystemWatcher m_watcher;
    QTimer m_debounceTimer;

    QString m_fontFamily;
    QString m_systemFont;
    QString m_uiFont;
    QString m_monoFont;
    QStringList m_availableFonts;

    QString m_hyprctl;
    int m_radius = 0;
    bool m_roundingAgain = false;
    QProcess m_roundingProcess;
    QTimer m_roundingTimeout;
    QLocalSocket m_events;
    QTimer m_reconnect;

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
    QColor m_accentForeground{QStringLiteral("#FFFFFF")};
    QColor m_dangerForeground{QStringLiteral("#FFFFFF")};
    QColor m_selection{QStringLiteral("#1E1E1E")};
    QColor m_muted{QStringLiteral("#666666")};

    QColor m_surface;
    QColor m_surfaceElevated;
    QColor m_surfaceElevatedHover;
    QColor m_surfaceElevatedPressed;
    QColor m_surfaceRecessed;
    QColor m_surfaceHover;
    QColor m_ghostPressed;
    QColor m_surfaceHighlight;
    QColor m_borderSubtle;
    QColor m_borderStrong;
    QColor m_textSecondary;
    QColor m_textMuted;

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
