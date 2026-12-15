#include "Icons.h"

#include <QApplication>
#include <QFileInfo>
#include <QHash>
#include <QPainter>
#include <QPixmap>

namespace Icons
{
QIcon get(const QStringList &names, QStyle::StandardPixmap fallback)
{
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
