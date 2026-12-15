#include "Icons.h"

#include <QApplication>
#include <QFileInfo>
#include <QHash>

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
    return get({ QStringLiteral("applications-development"),
                 QStringLiteral("utilities-terminal"),
                 QStringLiteral("accessories-terminal") },
               QStyle::SP_ComputerIcon);
}

QIcon fileType(const QString &path)
{
    const QFileInfo info(path);
    if (info.isDir())
        return get({ QStringLiteral("folder") }, QStyle::SP_DirIcon);

    const QString suffix = info.suffix().toLower();
    if (suffix == QLatin1String("py") || suffix == QLatin1String("pyi"))
        return get({ QStringLiteral("text-x-python"), QStringLiteral("text-x-python3") },
                   QStyle::SP_FileIcon);
    if (suffix == QLatin1String("c"))
        return get({ QStringLiteral("text-x-csrc") }, QStyle::SP_FileIcon);
    if (suffix == QLatin1String("h") || suffix == QLatin1String("hpp"))
        return get({ QStringLiteral("text-x-chdr") }, QStyle::SP_FileIcon);
    if (suffix == QLatin1String("cpp") || suffix == QLatin1String("cc")
        || suffix == QLatin1String("cxx"))
        return get({ QStringLiteral("text-x-c++src") }, QStyle::SP_FileIcon);
    if (suffix == QLatin1String("md"))
        return get({ QStringLiteral("text-markdown") }, QStyle::SP_FileIcon);
    if (suffix == QLatin1String("json"))
        return get({ QStringLiteral("application-json") }, QStyle::SP_FileIcon);
    return get({ QStringLiteral("text-x-generic") }, QStyle::SP_FileIcon);
}
} // namespace Icons
