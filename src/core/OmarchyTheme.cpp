#include "OmarchyTheme.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <QTextStream>
#include <algorithm>
#include <cmath>

namespace acervo {

namespace {

double luminance(const QColor& c) {
    auto linear = [](double v) {
        return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * linear(c.redF()) + 0.7152 * linear(c.greenF()) + 0.0722 * linear(c.blueF());
}

QColor blend(const QColor& a, const QColor& b, double t) {
    const double clamped = std::clamp(t, 0.0, 1.0);
    const double u = 1.0 - clamped;
    return QColor::fromRgbF(
        static_cast<float>(a.redF() * u + b.redF() * clamped),
        static_cast<float>(a.greenF() * u + b.greenF() * clamped),
        static_cast<float>(a.blueF() * u + b.blueF() * clamped),
        static_cast<float>(a.alphaF() * u + b.alphaF() * clamped));
}

QColor withAlpha(const QColor& c, double a) {
    QColor out = c;
    out.setAlphaF(static_cast<float>(std::clamp(a, 0.0, 1.0)));
    return out;
}

QString unescapeXml(QString s) {
    s.replace(QStringLiteral("&apos;"), QStringLiteral("'"));
    s.replace(QStringLiteral("&quot;"), QStringLiteral("\""));
    s.replace(QStringLiteral("&lt;"), QStringLiteral("<"));
    s.replace(QStringLiteral("&gt;"), QStringLiteral(">"));
    s.replace(QStringLiteral("&amp;"), QStringLiteral("&"));
    return s;
}

QString matchInstalledFamily(const QString& candidate, const QStringList& installed) {
    if (candidate.isEmpty() || candidate.contains(QLatin1Char(','))) return {};
    for (const QString& f : installed) {
        if (f.compare(candidate, Qt::CaseInsensitive) == 0) {
            return f;
        }
    }
    return {};
}

QString readFontconfigFamily(const QStringList& installed) {
    QFile file(QDir::homePath() + QStringLiteral("/.config/fontconfig/fonts.conf"));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return {};
    }
    const QString content = QString::fromUtf8(file.readAll());
    static const QRegularExpression re(
        QStringLiteral(R"re(<edit[^>]*name=["']family["'][^>]*>[\s\S]*?<string>([^<]+)</string>)re"));
    const auto m = re.match(content);
    if (!m.hasMatch()) return {};
    const QString parsed = unescapeXml(m.captured(1)).trimmed();
    return matchInstalledFamily(parsed, installed);
}

QString resolveSystemUiFont(const QStringList& installed, const QString& fcFamily) {
    Q_UNUSED(installed)
    if (!fcFamily.isEmpty()) {
        return fcFamily;
    }
    const QString general = QFontDatabase::systemFont(QFontDatabase::GeneralFont).family().trimmed();
    if (!general.isEmpty() && !general.contains(QLatin1Char(','))) {
        return general;
    }
    const QString appFam = QGuiApplication::font().family().trimmed();
    if (!appFam.isEmpty() && !appFam.contains(QLatin1Char(','))) {
        return appFam;
    }
    return QStringLiteral("sans-serif");
}

QString resolveSystemMonoFont(const QString& activeUiFont, const QString& fcFamily) {
    if (!activeUiFont.isEmpty() && !activeUiFont.contains(QLatin1Char(','))
        && QFontDatabase::isFixedPitch(activeUiFont)) {
        return activeUiFont;
    }
    if (!fcFamily.isEmpty() && QFontDatabase::isFixedPitch(fcFamily)) {
        return fcFamily;
    }
    const QString fixed = QFontDatabase::systemFont(QFontDatabase::FixedFont).family().trimmed();
    if (!fixed.isEmpty() && !fixed.contains(QLatin1Char(','))) {
        return fixed;
    }
    return QStringLiteral("monospace");
}

QStringList buildAvailableFonts(const QStringList& installed, const QString& systemFont, const QString& activeFont) {
    static const QStringList kSubVariantSuffixes = {
        QStringLiteral(" Light"),
        QStringLiteral(" ExtraLight"),
        QStringLiteral(" UltraLight"),
        QStringLiteral(" Thin"),
        QStringLiteral(" Hair"),
        QStringLiteral(" Book"),
        QStringLiteral(" Regular"),
        QStringLiteral(" Medium"),
        QStringLiteral(" Med"),
        QStringLiteral(" Ret"),
        QStringLiteral(" SemiBold"),
        QStringLiteral(" SemBd"),
        QStringLiteral(" DemiBold"),
        QStringLiteral(" Bold"),
        QStringLiteral(" ExtraBold"),
        QStringLiteral(" Heavy"),
        QStringLiteral(" Black"),
        QStringLiteral(" Ultra"),
        QStringLiteral(" Condensed"),
        QStringLiteral(" Compressed"),
        QStringLiteral(" Two"),
        QStringLiteral(" Four"),
        QStringLiteral(" Eight"),
    };

    QSet<QString> installedLower;
    installedLower.reserve(installed.size());
    for (const QString& f : installed) {
        const QString t = f.trimmed();
        if (!t.isEmpty()) installedLower.insert(t.toLower());
    }

    auto isSubVariant = [&](const QString& name) {
        for (const QString& suf : kSubVariantSuffixes) {
            if (name.endsWith(suf, Qt::CaseInsensitive)) {
                const QString stripped = name.left(name.size() - suf.size()).trimmed();
                if (!stripped.isEmpty() && installedLower.contains(stripped.toLower())) {
                    return true;
                }
            }
        }
        return false;
    };

    QSet<QString> seenLower;
    QStringList out;
    out.reserve(installed.size());

    auto addUnique = [&](const QString& raw) {
        const QString name = raw.trimmed();
        if (name.isEmpty() || name.contains(QLatin1Char(','))) return;
        const QString key = name.toLower();
        if (seenLower.contains(key)) return;
        seenLower.insert(key);
        out.append(name);
    };

    for (const QString& raw : installed) {
        const QString name = raw.trimmed();
        if (name.isEmpty() || name.contains(QLatin1Char(',')) || name.startsWith(QLatin1Char('.'))) {
            continue;
        }
        if (name.startsWith(QLatin1String("Noto "))
            && name != QLatin1String("Noto Sans")
            && name != QLatin1String("Noto Sans Mono")
            && name != QLatin1String("Noto Serif")
            && !name.startsWith(QLatin1String("Noto Sans CJK"))) {
            continue;
        }
        if (isSubVariant(name)) {
            continue;
        }
        addUnique(name);
    }

    if (!systemFont.isEmpty()) addUnique(systemFont);
    if (!activeFont.isEmpty()) addUnique(activeFont);

    std::sort(out.begin(), out.end(), [](const QString& a, const QString& b) {
        const int cmp = QString::compare(a, b, Qt::CaseInsensitive);
        if (cmp != 0) return cmp < 0;
        return a < b;
    });
    return out;
}

} // namespace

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

    // Live Hyprland window rounding sync (disabled gracefully when offscreen or no Hyprland)
    const bool offscreen = qEnvironmentVariable("QT_QPA_PLATFORM") == QLatin1String("offscreen");
    const bool hyprland = !offscreen && !qEnvironmentVariableIsEmpty("HYPRLAND_INSTANCE_SIGNATURE");
    m_hyprctl = hyprland ? QStandardPaths::findExecutable(QStringLiteral("hyprctl")) : QString();

    m_roundingTimeout.setSingleShot(true);
    m_roundingTimeout.setInterval(500);
    connect(&m_roundingTimeout, &QTimer::timeout, &m_roundingProcess, &QProcess::kill);
    connect(&m_roundingProcess, &QProcess::errorOccurred, this, [this]() { m_roundingTimeout.stop(); });
    connect(&m_roundingProcess, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        m_roundingTimeout.stop();
        const auto value = QJsonDocument::fromJson(m_roundingProcess.readAllStandardOutput()).object().value(QStringLiteral("int"));
        if (code == 0 && status == QProcess::NormalExit && value.isDouble() && value.toInt(-1) >= 0
            && value.toInt() != m_radius) {
            m_radius = value.toInt();
            emit changed();
        }
        if (m_roundingAgain) {
            m_roundingAgain = false;
            refreshRounding();
        }
    });

    const QString eventsPath = hyprland
        ? (qEnvironmentVariable("XDG_RUNTIME_DIR") + QStringLiteral("/hypr/")
           + qEnvironmentVariable("HYPRLAND_INSTANCE_SIGNATURE") + QStringLiteral("/.socket2.sock"))
        : QString();

    connect(&m_events, &QLocalSocket::readyRead, this, [this]() {
        while (m_events.canReadLine()) {
            if (m_events.readLine().startsWith("configreloaded>>")) {
                refreshRounding();
            }
        }
    });
    connect(&m_events, &QLocalSocket::connected, this, [this]() {
        m_reconnect.setInterval(1000);
        refreshRounding();
    });
    m_reconnect.setSingleShot(true);
    m_reconnect.setInterval(1000);
    connect(&m_events, &QLocalSocket::disconnected, &m_reconnect, qOverload<>(&QTimer::start));
    connect(&m_events, &QLocalSocket::errorOccurred, &m_reconnect, qOverload<>(&QTimer::start));
    connect(&m_reconnect, &QTimer::timeout, this, [this, eventsPath]() {
        m_reconnect.setInterval(std::min(m_reconnect.interval() * 2, 60000));
        m_events.abort();
        m_events.connectToServer(eventsPath, QIODevice::ReadOnly);
    });
    if (!eventsPath.isEmpty()) {
        m_events.connectToServer(eventsPath, QIODevice::ReadOnly);
    }

    refreshRounding();
    reload();
}

OmarchyTheme::~OmarchyTheme() {
    m_events.disconnect();
    m_events.abort();
    m_roundingProcess.disconnect();
    if (m_roundingProcess.state() != QProcess::NotRunning) {
        m_roundingProcess.kill();
        m_roundingProcess.waitForFinished(1000);
    }
}

void OmarchyTheme::refreshRounding() {
    if (m_hyprctl.isEmpty()) return;
    if (m_roundingProcess.state() != QProcess::NotRunning) {
        m_roundingAgain = true;
        return;
    }
    m_roundingProcess.start(m_hyprctl, {QStringLiteral("-j"), QStringLiteral("getoption"), QStringLiteral("decoration:rounding")});
    m_roundingTimeout.start();
}

int OmarchyTheme::controlRadius() const {
    return std::clamp(m_radius > 0 ? m_radius : 6, 4, 8);
}

int OmarchyTheme::panelRadius() const {
    return std::clamp(m_radius > 0 ? m_radius + 2 : 10, 6, 14);
}

void OmarchyTheme::setThemeMode(const QString& mode) {
    if (m_themeMode == mode) return;
    m_themeMode = mode;
    reload();
}

void OmarchyTheme::setCustomAccent(const QString& hex) {
    if (m_customAccent == hex) return;
    m_customAccent = hex;
    recomputeDerivedColors();
    emit changed();
}

void OmarchyTheme::setFontFamily(const QString& family) {
    const QString trimmed = family.trimmed();
    if (m_fontFamily == trimmed) return;
    m_fontFamily = trimmed;
    resolveFonts();
    emit changed();
}

void OmarchyTheme::resolveFonts() {
    const QStringList installed = QFontDatabase::families();
    const QString fcFamily = readFontconfigFamily(installed);
    m_systemFont = resolveSystemUiFont(installed, fcFamily);

    QString chosenUi;
    if (!m_fontFamily.isEmpty()) {
        chosenUi = matchInstalledFamily(m_fontFamily, installed);
    }
    m_uiFont = chosenUi.isEmpty() ? m_systemFont : chosenUi;
    if (m_uiFont.isEmpty() || m_uiFont.contains(QLatin1Char(','))) {
        m_uiFont = QStringLiteral("sans-serif");
    }

    m_monoFont = resolveSystemMonoFont(m_uiFont, fcFamily);
    if (m_monoFont.isEmpty() || m_monoFont.contains(QLatin1Char(','))) {
        m_monoFont = QStringLiteral("monospace");
    }

    m_availableFonts = buildAvailableFonts(installed, m_systemFont, m_fontFamily);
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

    const QString home = QDir::homePath();
    QStringList candidates = {
        home + QStringLiteral("/.config/fontconfig"),
        home + QStringLiteral("/.config/fontconfig/fonts.conf"),
    };
    if (m_themeMode == QLatin1String("omarchy")) {
        candidates.append({
            home + QStringLiteral("/.local/state/omarchy/current"),
            home + QStringLiteral("/.local/state/omarchy/current/theme"),
            home + QStringLiteral("/.local/state/omarchy/current/theme.generation"),
            home + QStringLiteral("/.local/state/omarchy/current/theme/colors.toml"),
            home + QStringLiteral("/.config/omarchy/current"),
            home + QStringLiteral("/.config/omarchy/current/theme"),
            home + QStringLiteral("/.config/omarchy/current/theme/colors.toml"),
        });
    }
    for (const QString& p : candidates) {
        if (QFileInfo::exists(p)) {
            m_watcher.addPath(p);
        }
    }
}

void OmarchyTheme::applyBuiltInDark() {
    m_isDark = true;
    m_background = QColor(QStringLiteral("#070707"));
    m_darkBackground = QColor(QStringLiteral("#030303"));
    m_darkerBackground = QColor(QStringLiteral("#030303"));
    m_lighterBackground = QColor(QStringLiteral("#151515"));
    m_foreground = QColor(QStringLiteral("#FAFAFA"));
    m_darkForeground = QColor(QStringLiteral("#8E8E8E"));
    m_lightForeground = QColor(QStringLiteral("#E0E0E0"));
    m_brightForeground = QColor(QStringLiteral("#FFFFFF"));
    m_accent = QColor(QStringLiteral("#C8323C"));
    m_selection = QColor(QStringLiteral("#1E1E1E"));
    m_muted = QColor(QStringLiteral("#666666"));
    m_red = QColor(QStringLiteral("#C8323C"));
    m_yellow = QColor(QStringLiteral("#FFD600"));
    m_orange = QColor(QStringLiteral("#FF6D00"));
    m_green = QColor(QStringLiteral("#00E676"));
    m_cyan = QColor(QStringLiteral("#00E5FF"));
    m_blue = QColor(QStringLiteral("#2979FF"));
    m_magenta = QColor(QStringLiteral("#D500F9"));
    m_brown = QColor(QStringLiteral("#B85C28"));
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

void OmarchyTheme::recomputeDerivedColors() {
    const bool light = !m_isDark;
    const QColor effAccent = accent();

    m_accentForeground = luminance(effAccent) > 0.179 ? QColor(QStringLiteral("#0a0a0c")) : QColor(QStringLiteral("#ffffff"));
    m_dangerForeground = luminance(m_red) > 0.179 ? QColor(QStringLiteral("#0a0a0c")) : QColor(QStringLiteral("#ffffff"));

    m_surface = light ? blend(m_background, QColor(QStringLiteral("#ffffff")), 0.45)
                      : blend(m_background, m_foreground, 0.045);
    m_surfaceElevated = light ? blend(m_background, QColor(QStringLiteral("#ffffff")), 0.72)
                              : blend(m_background, m_foreground, 0.085);
    m_surfaceElevatedHover = blend(m_surfaceElevated, m_foreground, light ? 0.07 : 0.09);
    m_surfaceElevatedPressed = blend(m_surfaceElevated, m_foreground, light ? 0.12 : 0.15);
    m_surfaceRecessed = light ? blend(m_background, m_foreground, 0.06)
                              : blend(m_background, QColor(QStringLiteral("#000000")), 0.42);
    m_surfaceHover = withAlpha(m_foreground, light ? 0.07 : 0.09);
    m_ghostPressed = withAlpha(m_foreground, light ? 0.12 : 0.15);
    m_surfaceHighlight = light ? withAlpha(QColor(QStringLiteral("#ffffff")), 0.70)
                               : withAlpha(QColor(QStringLiteral("#ffffff")), 0.07);
    m_borderSubtle = withAlpha(m_foreground, light ? 0.12 : 0.11);
    m_borderStrong = withAlpha(m_foreground, light ? 0.24 : 0.22);
    m_textSecondary = withAlpha(m_foreground, light ? 0.74 : 0.72);
    m_textMuted = withAlpha(m_foreground, light ? 0.50 : 0.48);
}

bool OmarchyTheme::loadFromToml(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return false;
    }

    static const QRegularExpression kvRe(QStringLiteral(R"re(^\s*([A-Za-z0-9_-]+)\s*=\s*["']([^"']*)["']\s*(?:#.*)?$)re"));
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

    QString mode = map.value(QStringLiteral("mode"), map.value(QStringLiteral("theme_type")));
    if (mode.isEmpty() && QFileInfo::exists(QFileInfo(path).absolutePath() + QStringLiteral("/light.mode"))) {
        mode = QStringLiteral("light");
    }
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
    m_selection = readColor(QStringLiteral("selection"), readColor(QStringLiteral("selection_background"), m_lighterBackground));
    m_muted = readColor(QStringLiteral("muted"), readColor(QStringLiteral("color8"), m_darkForeground));

    m_red = readColor(QStringLiteral("red"), readColor(QStringLiteral("color1"), m_red));
    m_yellow = readColor(QStringLiteral("yellow"), readColor(QStringLiteral("color3"), m_yellow));
    m_orange = readColor(QStringLiteral("orange"), m_yellow);
    m_green = readColor(QStringLiteral("green"), readColor(QStringLiteral("color2"), m_green));
    m_cyan = readColor(QStringLiteral("cyan"), readColor(QStringLiteral("color6"), m_cyan));
    m_blue = readColor(QStringLiteral("blue"), readColor(QStringLiteral("color4"), m_blue));
    m_magenta = readColor(QStringLiteral("magenta"), readColor(QStringLiteral("color5"), m_magenta));
    m_brown = readColor(QStringLiteral("brown"), m_brown);

    return true;
}

void OmarchyTheme::reload() {
    if (m_themeMode == QLatin1String("dark")) {
        applyBuiltInDark();
        m_themeName = QStringLiteral("Acervo Crimson");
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
            m_themeName = loaded ? QStringLiteral("Omarchy") : QStringLiteral("Acervo Crimson");
        }
        setupWatcher();
    }
    resolveFonts();
    recomputeDerivedColors();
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
        QColor(QStringLiteral("#8E8E8E")),
        QColor(QStringLiteral("#C8323C")),
        QColor(QStringLiteral("#FF6D00")),
        QColor(QStringLiteral("#FFD600")),
        QColor(QStringLiteral("#00E676")),
        QColor(QStringLiteral("#76FF03")),
        QColor(QStringLiteral("#00E5FF")),
        QColor(QStringLiteral("#2979FF")),
        QColor(QStringLiteral("#D500F9")),
        QColor(QStringLiteral("#FF007F")),
    };
    if (favIndex >= 0 && favIndex < 10) return kFavColors[favIndex];
    return accent();
}

} // namespace acervo
