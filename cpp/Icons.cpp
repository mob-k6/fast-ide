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

    QPixmap pixmap(32, 32);
    pixmap.setDevicePixelRatio(2.0);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(spec.color));
    painter.drawRoundedRect(QRectF(3, 4, 26, 24), 6, 6);
    QFont font(QStringLiteral("Sans Serif"));
    font.setPixelSize(spec.label.size() <= 2 ? 15 : 12);
    font.setBold(true);
    painter.setFont(font);
    painter.setPen(spec.darkText ? QColor(QStringLiteral("#1b1e24")) : QColor(Qt::white));
    painter.drawText(QRectF(3, 4, 26, 24), Qt::AlignCenter, spec.label);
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
    pixmap.setDevicePixelRatio(2.0);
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

    BadgeSpec special;
    QStringList specialThemes;
    if (specialName(info.fileName(), special, specialThemes)) {
        for (const QString &name : specialThemes) {
            if (const QIcon themed = QIcon::fromTheme(name); !themed.isNull())
                return themed;
        }
        return badgeIcon(special);
    }

    const QString suffix = info.suffix().toLower();
    for (const TypeSpec &spec : typeSpecs()) {
        if (!spec.suffixes.contains(suffix))
            continue;
        for (const QString &name : spec.themeNames) {
            if (const QIcon themed = QIcon::fromTheme(name); !themed.isNull())
                return themed;
        }
        return badgeIcon(spec.badge);
    }

    // Unknown type: keep the themed generic icon if there is one, else a
    // badge built from the extension so the type is still recognisable.
    if (const QIcon themed = QIcon::fromTheme(QStringLiteral("text-x-generic")); !themed.isNull())
        return themed;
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
