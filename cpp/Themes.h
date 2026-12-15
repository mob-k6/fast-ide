#pragma once

#include <QList>
#include <QString>
#include <QStringList>

#include "Theme.h"

namespace Themes
{
QList<ThemeSpec> parse(const QString &json, QStringList *directories = nullptr,
                       QStringList *errors = nullptr);
const ThemeSpec *byId(const QList<ThemeSpec> &themes, const QString &id);
QString report(const QList<ThemeSpec> &themes, const QStringList &directories,
               const QStringList &errors);
ThemeSpec fallback(bool dark);
QString toJson(const ThemeSpec &theme);
} // namespace Themes
