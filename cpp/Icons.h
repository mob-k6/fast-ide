#pragma once

#include <QAbstractFileIconProvider>
#include <QIcon>
#include <QStringList>
#include <QStyle>

namespace Icons
{
// Theme icon from the desktop's icon set, else a built-in Qt style icon, so a
// missing theme never leaves a blank button.
QIcon get(const QStringList &names, QStyle::StandardPixmap fallback);

QIcon app();      // window / taskbar icon
QIcon folder(bool open = false); // explorer folder (theme icon, drawn fallback)
QIcon fileType(const QString &path); // explorer, tabs, recent projects

// QFileSystemModel icon provider: themed icons when the desktop set has
// them, generated colour badges otherwise — never a blank generic page.
class FileIconProvider final : public QAbstractFileIconProvider
{
public:
    QIcon icon(IconType type) const override;
    QIcon icon(const QFileInfo &info) const override;
};
} // namespace Icons
