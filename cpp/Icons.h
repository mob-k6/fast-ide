#pragma once

#include <QIcon>
#include <QStringList>
#include <QStyle>

namespace Icons
{
// Theme icon from the desktop's icon set, else a built-in Qt style icon, so a
// missing theme never leaves a blank button.
QIcon get(const QStringList &names, QStyle::StandardPixmap fallback);

QIcon app();      // window / taskbar icon
QIcon fileType(const QString &path); // explorer, tabs, recent projects
} // namespace Icons
