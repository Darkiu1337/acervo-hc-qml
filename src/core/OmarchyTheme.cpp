#include "OmarchyTheme.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QTextStream>

namespace acervo {

OmarchyTheme::OmarchyTheme(QObject* parent) : QObject(parent) {
    m_debounceTimer.setSingleShot(true);
    m_debounceTimer.setInterval(120);
    connect(&m_debounceTimer, &QTimer::timeout, this, &OmarchyTheme::reload);

    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this]() {
        m_debounceTimer.start();
    });
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this]() {
        m_debounceTimer.start();
    });

    reload();
    setupWatcher();
}

void OmarchyTheme::setThemeMode(const QString& mode) {
    if (m_themeMode == mode) return;
    m_themeMode = mode;
    reload();
}

void OmarchyTheme::setCustomAccent(const QString& hex) {
    if (m_customAccent == hex) return;
    m_customAccent = hex;
    emit changed();
}

QColor OmarchyTheme::accent() const {
    if (!m_customAccent.isEmpty()) {
        QColor c(m_customAccent);
        if (c.isValid()) return c;
    }
    return m_accent;
}

void OmarchyTheme::setupWatcher() {
    if (!m_watcher.files().isEmpty()) m_watcher.removePaths(m_watcher.files());
    if (!m_watcher.directories().isEmpty()) m_watcher.removePaths(m_watcher.directories());
    if (m_themeMode != QLatin1String("omarchy")) return;

    const QString home = QDir::homePath();
    const QStringList candidates = {
        home + QStringLiteral("/.local/state/omarchy/current"),
        home + QStringLiteral("/.local/state/omarchy/current/theme"),
        home + QStringLiteral("/.local/state/omarchy/current/theme.generation"),
        home + QStringLiteral("/.local/state/omarchy/current/theme/colors.toml"),
        home + QStringLiteral("/.config/omarchy/current"),
        home + QStringLiteral("/.config/omarchy/current/theme"),
        home + QStringLiteral("/.config/omarchy/current/theme/colors.toml"),
    };
    for (const QString& p : candidates) {
        if (QFileInfo::exists(p)) {
            m_watcher.addPath(p);
        }
    }
}

void OmarchyTheme::applyBuiltInDark() {
    m_isDark = true;
    m_background = QColor(QStringLiteral("#141312"));
    m_darkBackground = QColor(QStringLiteral("#0f0e0d"));
    m_darkerBackground = QColor(QStringLiteral("#090808"));
    m_lighterBackground = QColor(QStringLiteral("#211f1d"));
    m_foreground = QColor(QStringLiteral("#eae6de"));
    m_darkForeground = QColor(QStringLiteral("#938d85"));
    m_lightForeground = QColor(QStringLiteral("#d6d1c8"));
    m_brightForeground = QColor(QStringLiteral("#f5f2ec"));
    m_accent = QColor(QStringLiteral("#d69a52"));
    m_selection = QColor(QStringLiteral("#35312b"));
    m_muted = QColor(QStringLiteral("#7d756d"));
    m_red = QColor(QStringLiteral("#c76a5a"));
    m_yellow = QColor(QStringLiteral("#d9ab62"));
    m_orange = QColor(QStringLiteral("#d1864a"));
    m_green = QColor(QStringLiteral("#94a172"));
    m_cyan = QColor(QStringLiteral("#8ba9a1"));
    m_blue = QColor(QStringLiteral("#8296a8"));
    m_magenta = QColor(QStringLiteral("#b58d92"));
    m_brown = QColor(QStringLiteral("#8a6540"));
}

void OmarchyTheme::applyBuiltInLight() {
    m_isDark = false;
    m_background = QColor(QStringLiteral("#f6f3ee"));
    m_darkBackground = QColor(QStringLiteral("#ece7df"));
    m_darkerBackground = QColor(QStringLiteral("#e2dcd2"));
    m_lighterBackground = QColor(QStringLiteral("#ffffff"));
    m_foreground = QColor(QStringLiteral("#1f1d1a"));
    m_darkForeground = QColor(QStringLiteral("#6a645c"));
    m_lightForeground = QColor(QStringLiteral("#3a3631"));
    m_brightForeground = QColor(QStringLiteral("#12110f"));
    m_accent = QColor(QStringLiteral("#b46e26"));
    m_selection = QColor(QStringLiteral("#e3d6c4"));
    m_muted = QColor(QStringLiteral("#847d74"));
    m_red = QColor(QStringLiteral("#b34537"));
    m_yellow = QColor(QStringLiteral("#9e731f"));
    m_orange = QColor(QStringLiteral("#b86122"));
    m_green = QColor(QStringLiteral("#566e39"));
    m_cyan = QColor(QStringLiteral("#3e736a"));
    m_blue = QColor(QStringLiteral("#416380"));
    m_magenta = QColor(QStringLiteral("#8a5460"));
    m_brown = QColor(QStringLiteral("#704e2d"));
}

bool OmarchyTheme::loadFromToml(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return false;
    }

    static const QRegularExpression kvRe(QStringLiteral(R"re(^\s*([A-Za-z0-9_-]+)\s*=\s*"([^"]*)"\s*(?:#.*)?$)re"));
    QHash<QString, QString> map;
    QTextStream in(&file);
    while (!in.atEnd()) {
        const QString line = in.readLine().trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#'))) continue;
        const auto m = kvRe.match(line);
        if (m.hasMatch()) {
            map.insert(m.captured(1), m.captured(2));
        }
    }

    if (!map.contains(QStringLiteral("background")) || !map.contains(QStringLiteral("foreground"))) {
        return false;
    }

    auto readColor = [&](const QString& key, QColor fallback) -> QColor {
        const QString val = map.value(key);
        if (!val.isEmpty()) {
            QColor c(val);
            if (c.isValid()) return c;
        }
        return fallback;
    };

    const QString mode = map.value(QStringLiteral("mode"));
    m_background = readColor(QStringLiteral("background"), m_background);
    if (mode == QLatin1String("light")) {
        m_isDark = false;
    } else if (mode == QLatin1String("dark")) {
        m_isDark = true;
    } else {
        m_isDark = m_background.lightnessF() < 0.5;
    }

    if (!m_isDark) {
        const QColor parsedBg = m_background;
        applyBuiltInLight();
        m_background = parsedBg;
    }

    auto liftColor = [](const QColor& c, int delta) -> QColor {
        return QColor(qBound(0, c.red() + delta, 255),
                      qBound(0, c.green() + delta, 255),
                      qBound(0, c.blue() + delta, 255));
    };

    m_darkBackground = readColor(QStringLiteral("dark_background"), m_isDark ? m_background.darker(118) : m_background.darker(105));
    m_darkerBackground = readColor(QStringLiteral("darker_background"), m_isDark ? m_background.darker(145) : m_background.darker(110));
    m_lighterBackground = readColor(QStringLiteral("lighter_background"),
                                    m_isDark ? (m_background.lightness() < 12 ? liftColor(m_background, 20) : m_background.lighter(135))
                                             : QColor(QStringLiteral("#ffffff")));

    m_foreground = readColor(QStringLiteral("foreground"), m_foreground);
    m_darkForeground = readColor(QStringLiteral("dark_foreground"),
                                 m_isDark ? m_foreground.darker(150)
                                          : (m_foreground.lightness() < 12 ? liftColor(m_foreground, 75) : m_foreground.lighter(150)));
    m_lightForeground = readColor(QStringLiteral("light_foreground"), m_foreground);
    m_brightForeground = readColor(QStringLiteral("bright_foreground"), m_isDark ? QColor(QStringLiteral("#ffffff")) : QColor(QStringLiteral("#000000")));

    m_accent = readColor(QStringLiteral("accent"), m_accent);
    m_selection = readColor(QStringLiteral("selection"), m_lighterBackground);
    m_muted = readColor(QStringLiteral("muted"), m_darkForeground);

    m_red = readColor(QStringLiteral("red"), m_red);
    m_yellow = readColor(QStringLiteral("yellow"), m_yellow);
    m_orange = readColor(QStringLiteral("orange"), m_orange);
    m_green = readColor(QStringLiteral("green"), m_green);
    m_cyan = readColor(QStringLiteral("cyan"), m_cyan);
    m_blue = readColor(QStringLiteral("blue"), m_blue);
    m_magenta = readColor(QStringLiteral("magenta"), m_magenta);
    m_brown = readColor(QStringLiteral("brown"), m_brown);

    return true;
}

void OmarchyTheme::reload() {
    if (m_themeMode == QLatin1String("dark")) {
        applyBuiltInDark();
        m_themeName = QStringLiteral("Acervo Obsidian");
        setupWatcher();
    } else if (m_themeMode == QLatin1String("light")) {
        applyBuiltInLight();
        m_themeName = QStringLiteral("Acervo Paper");
        setupWatcher();
    } else {
        applyBuiltInDark();
        const QString home = QDir::homePath();
        const QString stateToml = home + QStringLiteral("/.local/state/omarchy/current/theme/colors.toml");
        const QString configToml = home + QStringLiteral("/.config/omarchy/current/theme/colors.toml");
        bool loaded = loadFromToml(stateToml);
        if (!loaded) loaded = loadFromToml(configToml);

        QFile nameFile(home + QStringLiteral("/.local/state/omarchy/current/theme.name"));
        if (loaded && nameFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
            m_themeName = QString::fromUtf8(nameFile.readAll()).trimmed();
        } else {
            m_themeName = loaded ? QStringLiteral("Omarchy") : QStringLiteral("Acervo Obsidian");
        }
        setupWatcher();
    }
    emit changed();
}

QColor OmarchyTheme::categoryColor(const QString& category) const {
    const QString c = category.toLower();
    if (c == QLatin1String("doujinshi")) return m_red;
    if (c == QLatin1String("manga")) return m_orange;
    if (c == QLatin1String("artist cg")) return m_yellow;
    if (c == QLatin1String("game cg")) return m_green;
    if (c == QLatin1String("western")) return m_green.lighter(115);
    if (c == QLatin1String("non-h")) return m_cyan;
    if (c == QLatin1String("image set")) return m_blue;
    if (c == QLatin1String("cosplay")) return m_magenta;
    if (c == QLatin1String("asian porn")) return m_magenta.darker(115);
    if (c == QLatin1String("misc")) return m_muted;
    if (c == QLatin1String("xlecx")) return m_orange;
    if (c == QLatin1String("nhentai")) return m_red;
    return accent();
}

QColor OmarchyTheme::namespaceColor(const QString& ns) const {
    const QString n = ns.toLower();
    if (n == QLatin1String("female")) return m_magenta;
    if (n == QLatin1String("male")) return m_blue;
    if (n == QLatin1String("artist")) return m_orange;
    if (n == QLatin1String("group")) return m_yellow;
    if (n == QLatin1String("parody")) return m_cyan;
    if (n == QLatin1String("character")) return m_green;
    if (n == QLatin1String("language")) return accent();
    if (n == QLatin1String("mixed")) return m_red;
    if (n == QLatin1String("cosplayer")) return m_magenta.lighter(110);
    return m_muted;
}

QColor OmarchyTheme::favoriteColor(int favIndex) const {
    static const QColor kFavColors[10] = {
        QColor(QStringLiteral("#938d85")),
        QColor(QStringLiteral("#e26b5b")),
        QColor(QStringLiteral("#e5994d")),
        QColor(QStringLiteral("#e0c252")),
        QColor(QStringLiteral("#78b86b")),
        QColor(QStringLiteral("#94d475")),
        QColor(QStringLiteral("#5bbcd6")),
        QColor(QStringLiteral("#648ce0")),
        QColor(QStringLiteral("#9e6ed6")),
        QColor(QStringLiteral("#d678b8")),
    };
    if (favIndex >= 0 && favIndex < 10) return kFavColors[favIndex];
    return accent();
}

} // namespace acervo
