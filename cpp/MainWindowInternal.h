#pragma once

// Helpers shared by the MainWindow*.cpp split files. Keep this the only
// place for cross-file free functions; everything else lives with the
// MainWindow method that owns it.

#include <QDir>
#include <QFileInfo>
#include <QKeySequence>
#include <QString>

#include "CodeEditor.h"

namespace mwdetail
{
inline QString displayPath(const QString &path)
{
    return QDir::toNativeSeparators(path);
}

// Markdown/MDX files get Preview/Designer buttons in the breadcrumb bar.
inline bool isMarkdownPath(const QString &path)
{
    const QString suffix = QFileInfo(path).suffix().toLower();
    return suffix == QLatin1String("md") || suffix == QLatin1String("markdown")
        || suffix == QLatin1String("mdx");
}

// Editor pages are wrapped (breadcrumb + editor); unwrap here.
inline CodeEditor *editorIn(QWidget *page)
{
    return page ? page->findChild<CodeEditor *>() : nullptr;
}

inline QKeySequence shortcut(const char *text)
{
    return QKeySequence(QString::fromLatin1(text));
}
} // namespace mwdetail
