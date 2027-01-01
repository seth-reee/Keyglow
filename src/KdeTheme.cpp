#include "KdeTheme.h"

#include <QColor>
#include <QDir>
#include <QFile>
#include <QHash>
#include <QPalette>
#include <QStandardPaths>
#include <QStyle>
#include <QStyleFactory>
#include <QTextStream>

namespace keyglow {

namespace {

bool isKdeSession() {
    const QByteArray desktop = qgetenv("XDG_CURRENT_DESKTOP").toUpper();
    if (desktop.contains("KDE")) {
        return true;
    }
    return !qgetenv("KDE_FULL_SESSION").isEmpty();
}

bool parseRgb(const QString &value, QColor &out) {
    const QStringList parts = value.split(QLatin1Char(','));
    if (parts.size() < 3) {
        return false;
    }
    bool okR = false, okG = false, okB = false;
    const int r = parts[0].trimmed().toInt(&okR);
    const int g = parts[1].trimmed().toInt(&okG);
    const int b = parts[2].trimmed().toInt(&okB);
    if (!okR || !okG || !okB) {
        return false;
    }
    out = QColor(qBound(0, r, 255), qBound(0, g, 255), qBound(0, b, 255));
    return out.isValid();
}

QColor blend(const QColor &a, const QColor &b, double factorA) {
    const double fb = 1.0 - factorA;
    return QColor(
        qBound(0, qRound(a.red() * factorA + b.red() * fb), 255),
        qBound(0, qRound(a.green() * factorA + b.green() * fb), 255),
        qBound(0, qRound(a.blue() * factorA + b.blue() * fb), 255));
}

using SectionMap = QHash<QString, QHash<QString, QString>>;

SectionMap parseKdeGlobals(const QString &path) {
    SectionMap sections;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return sections;
    }

    QTextStream in(&file);
    QString currentSection;
    while (!in.atEnd()) {
        const QString line = in.readLine().trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#')) || line.startsWith(QLatin1Char(';'))) {
            continue;
        }
        if (line.startsWith(QLatin1Char('[')) && line.endsWith(QLatin1Char(']'))) {
            currentSection = line.mid(1, line.size() - 2);
            continue;
        }
        const int eq = line.indexOf(QLatin1Char('='));
        if (eq > 0 && !currentSection.isEmpty()) {
            const QString key = line.left(eq).trimmed();
            const QString val = line.mid(eq + 1).trimmed();
            sections[currentSection].insert(key, val);
        }
    }
    return sections;
}

QColor readColor(const SectionMap &sections, const QString &section, const QString &key, const QColor &fallback) {
    const auto secIt = sections.constFind(section);
    if (secIt == sections.constEnd()) {
        return fallback;
    }
    const auto keyIt = secIt->constFind(key);
    if (keyIt == secIt->constEnd()) {
        return fallback;
    }
    QColor parsed;
    return parseRgb(*keyIt, parsed) ? parsed : fallback;
}

} // namespace

void applyKdePaletteFallbackIfNeeded(QApplication &app) {
    if (!isKdeSession()) {
        return;
    }

    // If Qt already loaded a native KDE widget style (e.g., native NixOS build), leave it untouched.
    if (QStyle *currentStyle = app.style()) {
        const QString name = currentStyle->objectName().toLower();
        if (name.contains(QStringLiteral("breeze")) || name.contains(QStringLiteral("oxygen"))) {
            return;
        }
    }

    const QString configDir = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    const QString kdeGlobalsPath = configDir.isEmpty()
                                       ? QDir::home().filePath(QStringLiteral(".config/kdeglobals"))
                                       : QDir(configDir).filePath(QStringLiteral("kdeglobals"));

    const SectionMap sections = parseKdeGlobals(kdeGlobalsPath);
    if (!sections.contains(QStringLiteral("Colors:Window"))) {
        return;
    }

    if (QStyle *fusion = QStyleFactory::create(QStringLiteral("Fusion"))) {
        app.setStyle(fusion);
    }

    QPalette pal = app.palette();

    const QColor winBg = readColor(sections, QStringLiteral("Colors:Window"), QStringLiteral("BackgroundNormal"), pal.color(QPalette::Window));
    const QColor winFg = readColor(sections, QStringLiteral("Colors:Window"), QStringLiteral("ForegroundNormal"), pal.color(QPalette::WindowText));
    const QColor winInactiveFg = readColor(sections, QStringLiteral("Colors:Window"), QStringLiteral("ForegroundInactive"), blend(winFg, winBg, 0.55));

    const QColor viewBg = readColor(sections, QStringLiteral("Colors:View"), QStringLiteral("BackgroundNormal"), pal.color(QPalette::Base));
    const QColor viewAltBg = readColor(sections, QStringLiteral("Colors:View"), QStringLiteral("BackgroundAlternate"), pal.color(QPalette::AlternateBase));
    const QColor viewFg = readColor(sections, QStringLiteral("Colors:View"), QStringLiteral("ForegroundNormal"), pal.color(QPalette::Text));
    const QColor viewInactiveFg = readColor(sections, QStringLiteral("Colors:View"), QStringLiteral("ForegroundInactive"), winInactiveFg);
    const QColor linkColor = readColor(sections, QStringLiteral("Colors:View"), QStringLiteral("ForegroundLink"), pal.color(QPalette::Link));
    const QColor visitedColor = readColor(sections, QStringLiteral("Colors:View"), QStringLiteral("ForegroundVisited"), pal.color(QPalette::LinkVisited));

    const QColor btnBg = readColor(sections, QStringLiteral("Colors:Button"), QStringLiteral("BackgroundNormal"), pal.color(QPalette::Button));
    const QColor btnFg = readColor(sections, QStringLiteral("Colors:Button"), QStringLiteral("ForegroundNormal"), pal.color(QPalette::ButtonText));
    const QColor btnInactiveFg = readColor(sections, QStringLiteral("Colors:Button"), QStringLiteral("ForegroundInactive"), winInactiveFg);

    const QColor selBg = readColor(sections, QStringLiteral("Colors:Selection"), QStringLiteral("BackgroundNormal"), pal.color(QPalette::Highlight));
    const QColor selFg = readColor(sections, QStringLiteral("Colors:Selection"), QStringLiteral("ForegroundNormal"), pal.color(QPalette::HighlightedText));
    const QColor accent = readColor(sections, QStringLiteral("Colors:Window"), QStringLiteral("DecorationFocus"), selBg);

    const QColor tipBg = readColor(sections, QStringLiteral("Colors:Tooltip"), QStringLiteral("BackgroundNormal"), pal.color(QPalette::ToolTipBase));
    const QColor tipFg = readColor(sections, QStringLiteral("Colors:Tooltip"), QStringLiteral("ForegroundNormal"), pal.color(QPalette::ToolTipText));

    const bool isDark = winBg.lightness() < 128;
    const QColor light = isDark ? winBg.lighter(150) : winBg.lighter(120);
    const QColor midlight = isDark ? winBg.lighter(125) : winBg.lighter(108);
    const QColor mid = blend(winBg, winFg, 0.78);
    const QColor dark = isDark ? winBg.darker(150) : winBg.darker(135);
    const QColor shadow = isDark ? winBg.darker(220) : winBg.darker(180);

    for (QPalette::ColorGroup group : {QPalette::Active, QPalette::Inactive}) {
        pal.setColor(group, QPalette::Window, winBg);
        pal.setColor(group, QPalette::WindowText, winFg);
        pal.setColor(group, QPalette::Base, viewBg);
        pal.setColor(group, QPalette::AlternateBase, viewAltBg);
        pal.setColor(group, QPalette::Text, viewFg);
        pal.setColor(group, QPalette::PlaceholderText, viewInactiveFg);
        pal.setColor(group, QPalette::Button, btnBg);
        pal.setColor(group, QPalette::ButtonText, btnFg);
        pal.setColor(group, QPalette::BrightText, Qt::white);
        pal.setColor(group, QPalette::ToolTipBase, tipBg);
        pal.setColor(group, QPalette::ToolTipText, tipFg);
        pal.setColor(group, QPalette::Highlight, selBg);
        pal.setColor(group, QPalette::HighlightedText, selFg);
        pal.setColor(group, QPalette::Link, linkColor);
        pal.setColor(group, QPalette::LinkVisited, visitedColor);
        pal.setColor(group, QPalette::Light, light);
        pal.setColor(group, QPalette::Midlight, midlight);
        pal.setColor(group, QPalette::Mid, mid);
        pal.setColor(group, QPalette::Dark, dark);
        pal.setColor(group, QPalette::Shadow, shadow);
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
        pal.setColor(group, QPalette::Accent, accent);
#else
        Q_UNUSED(accent);
#endif
    }

    // Disabled state colors
    pal.setColor(QPalette::Disabled, QPalette::Window, winBg);
    pal.setColor(QPalette::Disabled, QPalette::WindowText, blend(winInactiveFg, winBg, 0.72));
    pal.setColor(QPalette::Disabled, QPalette::Base, viewBg);
    pal.setColor(QPalette::Disabled, QPalette::AlternateBase, viewAltBg);
    pal.setColor(QPalette::Disabled, QPalette::Text, blend(viewInactiveFg, viewBg, 0.72));
    pal.setColor(QPalette::Disabled, QPalette::PlaceholderText, blend(viewInactiveFg, viewBg, 0.55));
    pal.setColor(QPalette::Disabled, QPalette::Button, blend(btnBg, winBg, 0.65));
    pal.setColor(QPalette::Disabled, QPalette::ButtonText, blend(btnInactiveFg, btnBg, 0.72));
    pal.setColor(QPalette::Disabled, QPalette::Highlight, blend(selBg, winBg, 0.45));
    pal.setColor(QPalette::Disabled, QPalette::HighlightedText, blend(winFg, winBg, 0.55));
    pal.setColor(QPalette::Disabled, QPalette::Light, light);
    pal.setColor(QPalette::Disabled, QPalette::Midlight, midlight);
    pal.setColor(QPalette::Disabled, QPalette::Mid, mid);
    pal.setColor(QPalette::Disabled, QPalette::Dark, dark);
    pal.setColor(QPalette::Disabled, QPalette::Shadow, shadow);

    app.setPalette(pal);
}

} // namespace keyglow
