#include "Icons.h"

#include <QApplication>
#include <QFileInfo>
#include <QHash>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>

#include <cmath>
#include <initializer_list>

namespace Icons
{
namespace
{
// Built-in modern line icons, drawn on a 24px grid (48px backing for HiDPI).
// One distinct glyph per UI activity so the same picture never means two
// different things, and the look is identical on every OS/theme.
// shortcut: one ink colour for all states (no per-theme recolouring); on an
// accent-filled checked button the grey icon is still readable.
enum class UiGlyph
{
    FilePlus, FileOpen, Save, Search, SearchFiles, Play, Stop, Gear, Sliders,
    ShieldCheck, Grid, FolderOpen, FolderPlus, Terminal, Pencil, Trash,
    Collapse, Alert, Clear, Close, ChevronLeft, ChevronRight, Eye, LogLines,
    Monitor, Drive, Heading, Bold, Italic, Strike, CodeText, Link, Image,
    List, OrderedList, TaskList, Table, Quote, Callout, Component,
};

const QHash<QString, UiGlyph> &uiGlyphs()
{
    static const QHash<QString, UiGlyph> glyphs = {
        { QStringLiteral("document-new"), UiGlyph::FilePlus },
        { QStringLiteral("document-open"), UiGlyph::FileOpen },
        { QStringLiteral("document-save"), UiGlyph::Save },
        { QStringLiteral("edit-find"), UiGlyph::Search },
        { QStringLiteral("find-in-files"), UiGlyph::SearchFiles },
        { QStringLiteral("media-playback-start"), UiGlyph::Play },
        { QStringLiteral("media-playback-stop"), UiGlyph::Stop },
        { QStringLiteral("applications-engineering"), UiGlyph::Gear },
        { QStringLiteral("configure"), UiGlyph::Sliders },
        { QStringLiteral("preferences-system"), UiGlyph::Sliders },
        { QStringLiteral("shield-check"), UiGlyph::ShieldCheck },
        { QStringLiteral("tools-check-spelling"), UiGlyph::ShieldCheck },
        { QStringLiteral("emblem-important"), UiGlyph::Alert },
        { QStringLiteral("application-x-extension"), UiGlyph::Grid },
        { QStringLiteral("puzzle-piece"), UiGlyph::Grid },
        { QStringLiteral("folder-open"), UiGlyph::FolderOpen },
        { QStringLiteral("folder"), UiGlyph::FolderOpen },
        { QStringLiteral("folder-new"), UiGlyph::FolderPlus },
        { QStringLiteral("utilities-terminal"), UiGlyph::Terminal },
        { QStringLiteral("edit-rename"), UiGlyph::Pencil },
        { QStringLiteral("edit-delete"), UiGlyph::Trash },
        { QStringLiteral("user-trash"), UiGlyph::Trash },
        { QStringLiteral("view-collapse-all"), UiGlyph::Collapse },
        { QStringLiteral("dialog-warning"), UiGlyph::Alert },
        { QStringLiteral("edit-clear"), UiGlyph::Clear },
        { QStringLiteral("window-close"), UiGlyph::Close },
        { QStringLiteral("go-previous"), UiGlyph::ChevronLeft },
        { QStringLiteral("go-up"), UiGlyph::ChevronLeft },
        { QStringLiteral("go-next"), UiGlyph::ChevronRight },
        { QStringLiteral("go-down"), UiGlyph::ChevronRight },
        { QStringLiteral("eye-open"), UiGlyph::Eye },
        { QStringLiteral("view-preview"), UiGlyph::Eye },
        { QStringLiteral("document-preview"), UiGlyph::Eye },
        { QStringLiteral("utilities-log-viewer"), UiGlyph::LogLines },
        { QStringLiteral("computer"), UiGlyph::Monitor },
        { QStringLiteral("user-desktop"), UiGlyph::Monitor },
        { QStringLiteral("drive-harddisk"), UiGlyph::Drive },
        { QStringLiteral("format-heading"), UiGlyph::Heading },
        { QStringLiteral("format-text-bold"), UiGlyph::Bold },
        { QStringLiteral("format-text-italic"), UiGlyph::Italic },
        { QStringLiteral("format-text-strikethrough"), UiGlyph::Strike },
        { QStringLiteral("format-text-code"), UiGlyph::CodeText },
        { QStringLiteral("format-link"), UiGlyph::Link },
        { QStringLiteral("format-image"), UiGlyph::Image },
        { QStringLiteral("format-list"), UiGlyph::List },
        { QStringLiteral("format-list-ordered"), UiGlyph::OrderedList },
        { QStringLiteral("format-list-task"), UiGlyph::TaskList },
        { QStringLiteral("format-table"), UiGlyph::Table },
        { QStringLiteral("format-quote"), UiGlyph::Quote },
        { QStringLiteral("callout-message"), UiGlyph::Callout },
        { QStringLiteral("component-brackets"), UiGlyph::Component },
        { QStringLiteral("edit-design"), UiGlyph::Pencil },
    };
    return glyphs;
}

QIcon drawnUiIcon(UiGlyph glyph)
{
    const QString key = QStringLiteral("ui:%1").arg(static_cast<int>(glyph));
    static QHash<QString, QIcon> cache;
    if (const QIcon cached = cache.value(key); !cached.isNull())
        return cached;

    QPixmap pixmap(48, 48);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.scale(2.0, 2.0); // draw on a 24px grid
    const QColor ink(QStringLiteral("#8598ad"));
    QPen pen(ink);
    pen.setWidthF(1.7);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);

    auto pathOf = [](std::initializer_list<QPointF> points, bool close) {
        QPainterPath path;
        bool first = true;
        for (const QPointF &point : points) {
            if (first)
                path.moveTo(point);
            else
                path.lineTo(point);
            first = false;
        }
        if (close)
            path.closeSubpath();
        return path;
    };
    auto stroke = [&painter, &pathOf](std::initializer_list<QPointF> points, bool close = false) {
        painter.drawPath(pathOf(points, close));
    };
    auto dot = [&painter, &ink](const QPointF &center, double radius) {
        painter.setBrush(ink);
        painter.setPen(Qt::NoPen);
        painter.drawEllipse(center, radius, radius);
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(ink, 1.7));
    };
    auto glyphText = [&painter, &ink](const QString &text, int pixelSize, bool bold, bool italic = false) {
        QFont font(QStringLiteral("Sans Serif"));
        font.setPixelSize(pixelSize);
        font.setBold(bold);
        font.setItalic(italic);
        painter.setFont(font);
        painter.setPen(ink);
        painter.drawText(QRectF(1, 2, 22, 20), Qt::AlignCenter, text);
        painter.setPen(QPen(ink, 1.7));
    };
    auto page = [&stroke](bool fold) {
        stroke({ { 6, 3 }, { 15, 3 }, { 18, 6 }, { 18, 21 }, { 6, 21 } }, true);
        if (fold)
            stroke({ { 15, 3 }, { 15, 6 }, { 18, 6 } });
    };

    switch (glyph) {
    case UiGlyph::FilePlus:
        page(true);
        stroke({ { 12, 10 }, { 12, 16.5 } });
        stroke({ { 8.8, 13.2 }, { 15.2, 13.2 } });
        break;
    case UiGlyph::FileOpen:
        page(true);
        stroke({ { 12, 17 }, { 12, 9.5 } });
        stroke({ { 8.5, 12.8 }, { 12, 9.3 }, { 15.5, 12.8 } });
        break;
    case UiGlyph::Save:
        stroke({ { 12, 4.5 }, { 12, 13.5 } });
        stroke({ { 8.8, 10.8 }, { 12, 14 }, { 15.2, 10.8 } });
        stroke({ { 4, 14.5 }, { 4, 19.5 }, { 20, 19.5 }, { 20, 14.5 } });
        break;
    case UiGlyph::Search:
        painter.drawEllipse(QRectF(4, 4, 13, 13));
        stroke({ { 15, 15 }, { 20, 20 } });
        break;
    case UiGlyph::SearchFiles:
        stroke({ { 4, 6.5 }, { 13, 6.5 } });
        stroke({ { 4, 11 }, { 11, 11 } });
        painter.drawEllipse(QRectF(10, 10, 9, 9));
        stroke({ { 17.2, 17.2 }, { 20.5, 20.5 } });
        break;
    case UiGlyph::Play:
        painter.setBrush(ink);
        painter.setPen(ink);
        painter.drawPath(pathOf({ { 8, 5 }, { 19, 12 }, { 8, 19 } }, true));
        break;
    case UiGlyph::Stop:
        painter.setBrush(ink);
        painter.setPen(ink);
        painter.drawRoundedRect(QRectF(7, 7, 10, 10), 2, 2);
        break;
    case UiGlyph::Gear: {
        painter.drawEllipse(QRectF(7, 7, 10, 10));
        for (int i = 0; i < 8; ++i) {
            const double rad = i * 3.14159265 / 4.0;
            const double c = std::cos(rad);
            const double s = std::sin(rad);
            stroke({ { 12.0 + 5.4 * c, 12.0 + 5.4 * s }, { 12.0 + 8.2 * c, 12.0 + 8.2 * s } });
        }
        painter.drawEllipse(QRectF(10.2, 10.2, 3.6, 3.6));
        break;
    }
    case UiGlyph::Sliders:
        stroke({ { 4, 7 }, { 20, 7 } });
        stroke({ { 4, 12 }, { 20, 12 } });
        stroke({ { 4, 17 }, { 20, 17 } });
        dot({ 9, 7 }, 1.9);
        dot({ 15, 12 }, 1.9);
        dot({ 8, 17 }, 1.9);
        break;
    case UiGlyph::ShieldCheck:
        stroke({ { 12, 3 }, { 19, 5.5 }, { 19, 11 }, { 12, 21 }, { 5, 11 }, { 5, 5.5 } }, true);
        stroke({ { 8.5, 12 }, { 11, 14.5 }, { 15.5, 9.5 } });
        break;
    case UiGlyph::Grid:
        for (const QPointF &origin : { QPointF(4.5, 4.5), QPointF(13, 4.5), QPointF(4.5, 13), QPointF(13, 13) })
            painter.drawRoundedRect(QRectF(origin, QSizeF(6.5, 6.5)), 1.5, 1.5);
        break;
    case UiGlyph::FolderOpen:
        stroke({ { 3.5, 7 }, { 9.5, 7 }, { 11.5, 10 }, { 20.5, 10 }, { 20.5, 19.5 }, { 3.5, 19.5 } }, true);
        break;
    case UiGlyph::FolderPlus:
        stroke({ { 3.5, 8 }, { 9.5, 8 }, { 11.5, 10.5 }, { 16.5, 10.5 }, { 16.5, 19 }, { 3.5, 19 } }, true);
        stroke({ { 19.3, 16.8 }, { 19.3, 21.5 } });
        stroke({ { 17, 19.2 }, { 21.7, 19.2 } });
        break;
    case UiGlyph::Terminal:
        painter.drawRoundedRect(QRectF(3, 5, 18, 14), 2, 2);
        stroke({ { 6.5, 9 }, { 9.5, 12 }, { 6.5, 15 } });
        stroke({ { 12, 15.5 }, { 16.5, 15.5 } });
        break;
    case UiGlyph::Pencil:
        stroke({ { 4.5, 19.5 }, { 5.5, 15.5 }, { 15.5, 5.5 }, { 18.5, 8.5 }, { 8.5, 18.5 } }, true);
        stroke({ { 5.5, 15.5 }, { 8.5, 18.5 } });
        break;
    case UiGlyph::Trash:
        stroke({ { 4.5, 7 }, { 19.5, 7 } });
        stroke({ { 10, 7 }, { 10, 4.8 }, { 14, 4.8 }, { 14, 7 } });
        stroke({ { 6.5, 7 }, { 7.5, 20 }, { 16.5, 20 }, { 17.5, 7 } });
        stroke({ { 10, 10.5 }, { 10, 16.5 } });
        stroke({ { 12, 10.5 }, { 12, 16.5 } });
        stroke({ { 14, 10.5 }, { 14, 16.5 } });
        break;
    case UiGlyph::Collapse:
        stroke({ { 6, 5.5 }, { 12, 10.5 }, { 18, 5.5 } });
        stroke({ { 6, 18.5 }, { 12, 13.5 }, { 18, 18.5 } });
        break;
    case UiGlyph::Alert:
        stroke({ { 12, 4 }, { 21, 20 }, { 3, 20 } }, true);
        stroke({ { 12, 10 }, { 12, 14.5 } });
        dot({ 12, 17.2 }, 1.1);
        break;
    case UiGlyph::Clear: {
        QPainterPath arc;
        for (int degrees = 50; degrees >= -230; degrees -= 18) {
            const double rad = degrees * 3.14159265 / 180.0;
            const QPointF point(12.0 + 7.5 * std::cos(rad), 12.0 - 7.5 * std::sin(rad));
            if (degrees == 50)
                arc.moveTo(point);
            else
                arc.lineTo(point);
        }
        painter.drawPath(arc);
        stroke({ { 16.8, 17.7 }, { 13.4, 17.9 } });
        stroke({ { 16.8, 17.7 }, { 16.9, 14.5 } });
        break;
    }
    case UiGlyph::Close:
        stroke({ { 6.5, 6.5 }, { 17.5, 17.5 } });
        stroke({ { 17.5, 6.5 }, { 6.5, 17.5 } });
        break;
    case UiGlyph::ChevronLeft:
        stroke({ { 14.5, 5 }, { 7.5, 12 }, { 14.5, 19 } });
        break;
    case UiGlyph::ChevronRight:
        stroke({ { 9.5, 5 }, { 16.5, 12 }, { 9.5, 19 } });
        break;
    case UiGlyph::Eye: {
        QPainterPath outline;
        outline.moveTo(2.5, 12);
        outline.quadTo(12, 4.5, 21.5, 12);
        outline.quadTo(12, 19.5, 2.5, 12);
        painter.drawPath(outline);
        painter.drawEllipse(QRectF(9, 9, 6, 6));
        dot({ 12, 12 }, 1.4);
        break;
    }
    case UiGlyph::LogLines:
        stroke({ { 5, 6.5 }, { 19, 6.5 } });
        stroke({ { 5, 12 }, { 19, 12 } });
        stroke({ { 5, 17.5 }, { 13.5, 17.5 } });
        break;
    case UiGlyph::Monitor:
        painter.drawRoundedRect(QRectF(4, 4.5, 16, 11), 2, 2);
        stroke({ { 12, 15.5 }, { 12, 19.5 } });
        stroke({ { 8, 19.5 }, { 16, 19.5 } });
        break;
    case UiGlyph::Drive:
        painter.drawRoundedRect(QRectF(3, 7.5, 18, 9), 2, 2);
        stroke({ { 5.5, 12 }, { 9.5, 12 } });
        dot({ 16.8, 12 }, 1.3);
        break;
    case UiGlyph::Heading:
        glyphText(QStringLiteral("H"), 15, true);
        break;
    case UiGlyph::Bold:
        glyphText(QStringLiteral("B"), 15, true);
        break;
    case UiGlyph::Italic:
        glyphText(QStringLiteral("I"), 15, false, true);
        break;
    case UiGlyph::Strike:
        glyphText(QStringLiteral("S"), 15, true);
        stroke({ { 4.5, 12 }, { 19.5, 12 } });
        break;
    case UiGlyph::CodeText:
        glyphText(QStringLiteral("</>"), 10, true);
        break;
    case UiGlyph::Component:
        glyphText(QStringLiteral("{}"), 12, true);
        break;
    case UiGlyph::Quote:
        glyphText(QStringLiteral("\""), 18, true);
        break;
    case UiGlyph::Link:
        for (const QPointF &center : { QPointF(9, 15), QPointF(15, 9) }) {
            painter.save();
            painter.translate(center);
            painter.rotate(-45);
            painter.drawEllipse(QRectF(-6, -3.2, 12, 6.4));
            painter.restore();
        }
        break;
    case UiGlyph::Image:
        painter.drawRoundedRect(QRectF(4, 5, 16, 14), 2, 2);
        painter.drawEllipse(QRectF(14.5, 7, 3.5, 3.5));
        stroke({ { 5, 18 }, { 10, 12.5 }, { 13.5, 15.5 }, { 16.5, 13 }, { 19, 18 } });
        break;
    case UiGlyph::List:
        for (const double y : { 7.0, 12.0, 17.0 }) {
            dot({ 6, y }, 1.3);
            stroke({ { 10, y }, { 20, y } });
        }
        break;
    case UiGlyph::OrderedList:
        for (const double y : { 7.0, 12.0, 17.0 }) {
            painter.drawRect(QRectF(4.3, y - 1.7, 3.4, 3.4));
            stroke({ { 9.5, y }, { 20, y } });
        }
        break;
    case UiGlyph::TaskList:
        painter.drawRect(QRectF(4, 5.5, 5, 5));
        stroke({ { 5.3, 8 }, { 6.6, 9.3 }, { 8.2, 6.2 } });
        stroke({ { 11.5, 8 }, { 20, 8 } });
        painter.drawRect(QRectF(4, 13.5, 5, 5));
        stroke({ { 11.5, 16 }, { 20, 16 } });
        break;
    case UiGlyph::Table:
        painter.drawRect(QRectF(4, 5, 16, 14));
        stroke({ { 9.3, 5 }, { 9.3, 19 } });
        stroke({ { 14.6, 5 }, { 14.6, 19 } });
        stroke({ { 4, 9.6 }, { 20, 9.6 } });
        stroke({ { 4, 14.3 }, { 20, 14.3 } });
        break;
    case UiGlyph::Callout:
        painter.drawRoundedRect(QRectF(4, 5.5, 16, 11), 2, 2);
        stroke({ { 8, 16.5 }, { 8, 20.5 }, { 12.5, 16.5 } });
        stroke({ { 7, 9.5 }, { 17, 9.5 } });
        stroke({ { 7, 13 }, { 14, 13 } });
        break;
    }
    painter.end();

    const QIcon icon(pixmap);
    cache.insert(key, icon);
    return icon;
}
} // namespace

QIcon get(const QStringList &names, QStyle::StandardPixmap fallback)
{
    // Built-in glyphs first: consistent modern set on every platform, and no
    // two activities share a picture. Theme/stock icons only as fallback
    // for names without a glyph.
    for (const QString &name : names) {
        const auto it = uiGlyphs().constFind(name);
        if (it != uiGlyphs().constEnd())
            return drawnUiIcon(it.value());
    }
    for (const QString &name : names) {
        if (const QIcon icon = QIcon::fromTheme(name); !icon.isNull())
            return icon;
    }
    return QApplication::style()->standardIcon(fallback);
}

QIcon app()
{
    // Bundled tile icon (assets/fast-ide.svg via qrc) wins over the desktop
    // theme so the app looks the same on every Linux setup.
    if (const QIcon bundled(QStringLiteral(":/icons/fast-ide.svg")); !bundled.isNull())
        return bundled;
    return get({ QStringLiteral("fast-ide"), QStringLiteral("applications-development"),
                 QStringLiteral("utilities-terminal"), QStringLiteral("accessories-terminal") },
               QStyle::SP_ComputerIcon);
}

namespace
{
struct BadgeSpec
{
    QString label;
    const char *color = "";
    bool darkText = false;
};

// Small helper so table rows stay one line each.
BadgeSpec badge(const char *label, const char *color, bool darkText = false)
{
    return { label, color, darkText };
}

struct TypeSpec
{
    QStringList suffixes;
    QStringList themeNames;
    BadgeSpec badge;
};

// Colour badge icon (HiDPI-aware: 32px backing for a 16px logical icon).
QIcon badgeIcon(const BadgeSpec &spec)
{
    const QString key = QStringLiteral("%1|%2|%3")
                            .arg(spec.label)
                            .arg(QString::fromLatin1(spec.color))
                            .arg(spec.darkText ? 1 : 0);
    static QHash<QString, QIcon> cache;
    if (const QIcon cached = cache.value(key); !cached.isNull())
        return cached;

    // No setDevicePixelRatio: painter coordinates would be scaled by it and
    // the 32px layout would overflow the pixmap (clipped badge text).
    // A 32px pixmap serves both 16px (downscaled) and 16px@2x exactly.
    QPixmap pixmap(32, 32);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(spec.color));
    painter.drawRoundedRect(QRectF(2, 3, 28, 26), 7, 7);
    QFont font(QStringLiteral("Sans Serif"));
    font.setPixelSize(spec.label.size() <= 2 ? 16 : 13);
    font.setBold(true);
    painter.setFont(font);
    painter.setPen(spec.darkText ? QColor(QStringLiteral("#1b1e24")) : QColor(Qt::white));
    painter.drawText(QRectF(2, 3, 28, 26), Qt::AlignCenter, spec.label);
    painter.end();

    const QIcon icon(pixmap);
    cache.insert(key, icon);
    return icon;
}

// Flat folder drawn when the desktop theme has no folder icon.
QIcon drawnFolder()
{
    static QIcon cached;
    if (!cached.isNull())
        return cached;

    QPixmap pixmap(32, 32);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    const QColor back(QStringLiteral("#6e8098"));
    const QColor front(QStringLiteral("#93a5bd"));
    painter.setPen(Qt::NoPen);
    painter.setBrush(back);
    painter.drawRoundedRect(QRectF(3, 6, 26, 20), 3, 3);
    painter.fillRect(QRectF(3, 6, 13, 5), back); // tab
    painter.setBrush(front);
    painter.drawRoundedRect(QRectF(2, 10, 28, 16), 3, 3);
    painter.end();

    cached = QIcon(pixmap);
    return cached;
}

const QList<TypeSpec> &typeSpecs()
{
    static const QList<TypeSpec> specs = {
        { { QStringLiteral("py"), QStringLiteral("pyi") },
          { QStringLiteral("text-x-python") },
          badge("Py", "#3572A5") },
        { { QStringLiteral("js"), QStringLiteral("mjs"), QStringLiteral("cjs") },
          { QStringLiteral("text-x-javascript"), QStringLiteral("application-javascript") },
          badge("JS", "#E8C33A", true) },
        { { QStringLiteral("jsx") },
          { QStringLiteral("text-x-javascript") },
          badge("JSX", "#61DAFB", true) },
        { { QStringLiteral("ts"), QStringLiteral("mts"), QStringLiteral("cts") },
          { QStringLiteral("text-x-typescript") },
          badge("TS", "#3178C6") },
        { { QStringLiteral("tsx") },
          { QStringLiteral("text-x-typescript") },
          badge("TSX", "#3178C6") },
        { { QStringLiteral("html"), QStringLiteral("htm") },
          { QStringLiteral("text-html") },
          badge("</>", "#E34F26") },
        { { QStringLiteral("css") },
          { QStringLiteral("text-css") },
          badge("#", "#3D8BCE") },
        { { QStringLiteral("scss"), QStringLiteral("sass"), QStringLiteral("less") },
          { QStringLiteral("text-css") },
          badge("CSS", "#CD6799") },
        { { QStringLiteral("json") },
          { QStringLiteral("application-json") },
          badge("{}", "#8C8C5A") },
        { { QStringLiteral("mdx") },
          { QStringLiteral("text-markdown") },
          badge("MDX", "#519ABA") },
        { { QStringLiteral("md"), QStringLiteral("markdown") },
          { QStringLiteral("text-markdown") },
          badge("MD", "#519ABA") },
        { { QStringLiteral("rs") },
          { QStringLiteral("text-x-rust") },
          badge("RS", "#B7410E") },
        { { QStringLiteral("go") },
          { QStringLiteral("text-x-go") },
          badge("Go", "#00ADD8") },
        { { QStringLiteral("c"), QStringLiteral("h") },
          { QStringLiteral("text-x-csrc"), QStringLiteral("text-x-chdr") },
          badge("C", "#7E94A8", true) },
        { { QStringLiteral("cpp"), QStringLiteral("cc"), QStringLiteral("cxx"), QStringLiteral("c++"),
            QStringLiteral("hpp"), QStringLiteral("hh"), QStringLiteral("hxx"), QStringLiteral("h++") },
          { QStringLiteral("text-x-c++src"), QStringLiteral("text-x-c++hdr") },
          badge("C++", "#659AD2") },
        { { QStringLiteral("java") },
          { QStringLiteral("text-x-java") },
          badge("Ja", "#ED8B00", true) },
        { { QStringLiteral("rb") },
          { QStringLiteral("text-x-ruby") },
          badge("Rb", "#CC342D") },
        { { QStringLiteral("php") },
          { QStringLiteral("application-x-php") },
          badge("php", "#5B6ABF") },
        { { QStringLiteral("sh"), QStringLiteral("bash"), QStringLiteral("zsh") },
          { QStringLiteral("text-x-shellscript") },
          badge(">_ ", "#4E9A51") },
        { { QStringLiteral("lua") },
          { QStringLiteral("text-x-lua") },
          badge("Lua", "#2C2D72") },
        { { QStringLiteral("swift") },
          { QStringLiteral("text-x-swift") },
          badge("Sw", "#F05138") },
        { { QStringLiteral("kt"), QStringLiteral("kts") },
          { QStringLiteral("text-x-kotlin") },
          badge("Kt", "#7F52FF") },
        { { QStringLiteral("sql"), QStringLiteral("db"), QStringLiteral("sqlite") },
          { QStringLiteral("application-x-sqlite3") },
          badge("SQL", "#336791") },
        { { QStringLiteral("toml"), QStringLiteral("yaml"), QStringLiteral("yml"), QStringLiteral("ini"),
            QStringLiteral("cfg"), QStringLiteral("conf"), QStringLiteral("env") },
          { QStringLiteral("text-x-toml"), QStringLiteral("text-x-yaml") },
          badge("CFG", "#8C8C5A") },
        { { QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("gif"),
            QStringLiteral("svg"), QStringLiteral("webp"), QStringLiteral("bmp"), QStringLiteral("ico"),
            QStringLiteral("avif") },
          { QStringLiteral("image-x-generic") },
          badge("IMG", "#7A5CA8") },
        { { QStringLiteral("mp3"), QStringLiteral("wav"), QStringLiteral("flac"), QStringLiteral("ogg"),
            QStringLiteral("m4a") },
          { QStringLiteral("audio-x-generic") },
          badge("♫", "#9B4D96") },
        { { QStringLiteral("mp4"), QStringLiteral("mkv"), QStringLiteral("webm"), QStringLiteral("mov"),
            QStringLiteral("avi") },
          { QStringLiteral("video-x-generic") },
          badge("▶", "#C0395B") },
        { { QStringLiteral("zip"), QStringLiteral("tar"), QStringLiteral("gz"), QStringLiteral("xz"),
            QStringLiteral("bz2"), QStringLiteral("7z"), QStringLiteral("rar") },
          { QStringLiteral("package-x-generic") },
          badge("ZIP", "#D9C22A", true) },
        { { QStringLiteral("pdf") },
          { QStringLiteral("application-pdf") },
          badge("PDF", "#D32F2F") },
        { { QStringLiteral("doc"), QStringLiteral("docx"), QStringLiteral("odt"), QStringLiteral("rtf") },
          { QStringLiteral("application-msword") },
          badge("DOC", "#2B579A") },
        { { QStringLiteral("xls"), QStringLiteral("xlsx"), QStringLiteral("ods"), QStringLiteral("csv") },
          { QStringLiteral("application-vnd-ms-excel") },
          badge("XLS", "#217346") },
        { { QStringLiteral("ppt"), QStringLiteral("pptx"), QStringLiteral("odp") },
          { QStringLiteral("application-vnd-ms-powerpoint") },
          badge("PPT", "#D24726") },
        { { QStringLiteral("txt"), QStringLiteral("log"), QStringLiteral("text") },
          { QStringLiteral("text-x-generic") },
          badge("TXT", "#6E7B8B") },
        { { QStringLiteral("ttf"), QStringLiteral("otf"), QStringLiteral("woff"), QStringLiteral("woff2") },
          { QStringLiteral("font-x-generic") },
          badge("Aa", "#555555") },
        { { QStringLiteral("xml"), QStringLiteral("xsl"), QStringLiteral("xsd") },
          {},
          badge("XML", "#E67E22") },
        { { QStringLiteral("zig") }, {}, badge("Zig", "#F7A41D", true) },
        { { QStringLiteral("vue") }, {}, badge("Vue", "#42B883") },
        { { QStringLiteral("svelte") }, {}, badge("Sv", "#FF3E00") },
        { { QStringLiteral("dart") }, {}, badge("Da", "#0175C2") },
        { { QStringLiteral("scala"), QStringLiteral("sc") }, {}, badge("Sc", "#880E4F") },
        { { QStringLiteral("hs"), QStringLiteral("lhs") }, {}, badge("HS", "#5E5086") },
        { { QStringLiteral("r") }, {}, badge("R", "#276DC3") },
        { { QStringLiteral("jl") }, {}, badge("Jl", "#9558B0") },
        { { QStringLiteral("ex"), QStringLiteral("exs") }, {}, badge("Ex", "#6E4A7E") },
        { { QStringLiteral("erl") }, {}, badge("Erl", "#A90533") },
        { { QStringLiteral("clj"), QStringLiteral("cljs") }, {}, badge("Clj", "#5881D8") },
        { { QStringLiteral("groovy") }, {}, badge("Gr", "#4298B9") },
        { { QStringLiteral("sol") }, {}, badge("Sol", "#363636") },
        { { QStringLiteral("nim") }, {}, badge("Nim", "#FFC200", true) },
        { { QStringLiteral("cr") }, {}, badge("Cr", "#222222") },
        { { QStringLiteral("d") }, {}, badge("D", "#B03931") },
        { { QStringLiteral("f90"), QStringLiteral("f95"), QStringLiteral("f03") },
          {},
          badge("F90", "#734F96") },
        { { QStringLiteral("asm"), QStringLiteral("s") }, {}, badge("Asm", "#6E7B8B") },
        { { QStringLiteral("pl"), QStringLiteral("pm") }, {}, badge("Pl", "#39448E") },
        { { QStringLiteral("ps1"), QStringLiteral("psm1") }, {}, badge("PS", "#5391FE") },
        { { QStringLiteral("m") }, {}, badge("Obj", "#3A7CA5") },
    };
    return specs;
}

// Well-known whole file names beat suffix rules (Dockerfile, Makefile, …).
bool specialName(const QString &fileName, BadgeSpec &badgeOut, QStringList &themeNames)
{
    const QString lower = fileName.toLower();
    if (lower == QLatin1String("dockerfile")) {
        badgeOut = badge("Dk", "#2496ED");
        themeNames = { QStringLiteral("application-x-docker") };
    } else if (lower == QLatin1String("makefile") || lower == QLatin1String("gnumakefile")) {
        badgeOut = badge("Mk", "#8C5A2B");
        themeNames = { QStringLiteral("text-x-makefile") };
    } else if (lower == QLatin1String("cmakelists.txt")) {
        badgeOut = badge("Cm", "#0B6FA4");
        themeNames = { QStringLiteral("text-x-cmake") };
    } else if (lower == QLatin1String(".gitignore") || lower == QLatin1String(".gitattributes")
               || lower == QLatin1String(".gitmodules")) {
        badgeOut = badge("Git", "#F05033");
        themeNames = { QStringLiteral("text-x-git") };
    } else if (lower == QLatin1String("license") || lower.startsWith(QLatin1String("license."))) {
        badgeOut = badge("LIC", "#6E7B8B");
        themeNames = { QStringLiteral("text-x-license") };
    } else if (lower == QLatin1String("cargo.toml") || lower == QLatin1String("cargo.lock")) {
        badgeOut = badge("RS", "#B7410E");
        themeNames = { QStringLiteral("text-x-rust") };
    } else {
        return false;
    }
    return true;
}
} // namespace

QIcon folder(bool open)
{
    (void)open; // QFileSystemModel has no open-state icon type; one folder icon for both.
    if (const QIcon themed = QIcon::fromTheme(QStringLiteral("folder")); !themed.isNull())
        return themed;
    return drawnFolder();
}

QIcon fileType(const QString &path)
{
    const QFileInfo info(path);
    if (info.isDir())
        return folder();

    // Badges first, themed icons second: most desktop themes map e.g.
    // text-x-csrc / text-x-generic to a plain page icon, so asking the theme
    // first is exactly how every file ended up with a general icon. The
    // badge (Py, C++, TS, Zig…) is the language icon users actually want.
    BadgeSpec special;
    QStringList specialThemes;
    if (specialName(info.fileName(), special, specialThemes))
        return badgeIcon(special);

    const QString suffix = info.suffix().toLower();
    for (const TypeSpec &spec : typeSpecs()) {
        if (spec.suffixes.contains(suffix))
            return badgeIcon(spec.badge);
    }

    // Unknown type: badge built from the extension, not the generic page.
    const QString label = suffix.isEmpty() ? QStringLiteral("FILE")
                                           : suffix.left(3).toUpper();
    return badgeIcon({ label, "#6E7B8B", false });
}

QIcon FileIconProvider::icon(IconType type) const
{
    switch (type) {
    case Folder:
        return folder();
    case Computer:
        return get({ QStringLiteral("computer") }, QStyle::SP_ComputerIcon);
    case Desktop:
        return get({ QStringLiteral("user-desktop") }, QStyle::SP_DesktopIcon);
    case Trashcan:
        return get({ QStringLiteral("user-trash") }, QStyle::SP_TrashIcon);
    case Network:
        return get({ QStringLiteral("network-workgroup") }, QStyle::SP_DriveNetIcon);
    case Drive:
        return get({ QStringLiteral("drive-harddisk") }, QStyle::SP_DriveHDIcon);
    case File:
        return fileType(QString());
    }
    return fileType(QString());
}

QIcon FileIconProvider::icon(const QFileInfo &info) const
{
    if (info.isDir())
        return folder();
    return fileType(info.absoluteFilePath());
}
} // namespace Icons
