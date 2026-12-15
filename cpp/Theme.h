#pragma once

#include <QColor>
#include <QPalette>
#include <QString>

struct EditorColors
{
    QColor background;
    QColor text;
    QColor gutterBackground;
    QColor gutterText;
    QColor currentLine;
    QColor selection;
    QColor keyword;
    QColor builtin;
    QColor string;
    QColor comment;
    QColor number;
    QColor function;
    QColor decorator;
    QColor selfName;
    QColor operatorColor;
    QColor bracketMatch;
    QColor searchHighlight;
    QColor diagnosticError;
    QColor diagnosticWarning;
    QColor diagnosticInfo;
    QColor gutterActiveText; // current-line number; defaults to text
};

// A theme is plain data: UI palette plus editor colours. Built-ins and
// user/plugin theme files share this shape (see Themes::parse).
struct ThemeSpec
{
    QString id = QStringLiteral("dark");
    QString name = QStringLiteral("Fast Dark");
    bool dark = true;
    QColor background;
    QColor foreground;
    QColor accent;
    QColor border;
    QColor hover;
    QColor selection;
    QColor scrollbar;
    QColor codeBackground;
    QColor codeForeground;
    QColor surface;
    QColor mutedForeground;
    QColor accentForeground;
    QColor success;
    QColor warning;
    QColor error;
    // UI-overhaul tokens (§3.2): seeded from fallback() for old themes.
    QColor sidebarBackground;
    QColor panelBackground;
    QColor statusBackground;
    QColor statusForeground;
    QColor focusRing;
    QColor danger; // alias of error (kept in sync by Themes::derive)
    EditorColors editor;
    QString manifest;
};

namespace Theme
{
QPalette palette(const ThemeSpec &theme);
QString styleSheet(const ThemeSpec &theme);
EditorColors editorColors(const ThemeSpec &theme);
QString monoFontFamily();
QString uiFontFamily();
} // namespace Theme
