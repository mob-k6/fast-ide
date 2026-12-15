#include "Theme.h"

#include <QFontDatabase>

namespace
{
QString color(const QColor &color) { return color.name(QColor::HexRgb); }
}

namespace Theme
{
QString monoFontFamily()
{
    const QStringList families = QFontDatabase::families();
    for (const QString &candidate : { QStringLiteral("JetBrains Mono"), QStringLiteral("Cascadia Code"),
                                      QStringLiteral("Fira Code"), QStringLiteral("DejaVu Sans Mono"),
                                      QStringLiteral("Liberation Mono") }) {
        if (families.contains(candidate))
            return candidate;
    }
    return QStringLiteral("monospace");
}

QPalette palette(const ThemeSpec &theme)
{
    QPalette pal;
    pal.setColor(QPalette::Window, theme.background);
    pal.setColor(QPalette::WindowText, theme.foreground);
    pal.setColor(QPalette::Base, theme.codeBackground);
    pal.setColor(QPalette::AlternateBase, theme.hover);
    pal.setColor(QPalette::Text, theme.codeForeground);
    pal.setColor(QPalette::Button, theme.hover);
    pal.setColor(QPalette::ButtonText, theme.foreground);
    pal.setColor(QPalette::Highlight, theme.selection);
    pal.setColor(QPalette::HighlightedText, theme.dark ? QColor(0xffffff) : QColor(0xffffff));
    pal.setColor(QPalette::ToolTipBase, theme.hover);
    pal.setColor(QPalette::ToolTipText, theme.foreground);
    pal.setColor(QPalette::PlaceholderText, theme.editor.comment);
    pal.setColor(QPalette::Link, theme.accent);
    pal.setColor(QPalette::Mid, theme.border);
    pal.setColor(QPalette::Dark, theme.border);
    pal.setColor(QPalette::Light, theme.hover);
    const QColor disabled = theme.foreground.darker(theme.dark ? 160 : 200);
    pal.setColor(QPalette::Disabled, QPalette::Text, disabled);
    pal.setColor(QPalette::Disabled, QPalette::WindowText, disabled);
    pal.setColor(QPalette::Disabled, QPalette::ButtonText, disabled);
    return pal;
}

QString styleSheet(const ThemeSpec &theme)
{
    return QStringLiteral(R"(
QMainWindow::separator { background: %1; width: 1px; height: 1px; }
QToolBar { border: none; padding: 3px; spacing: 4px; }
QToolBar::separator { background: %1; width: 1px; margin: 4px 6px; }
QToolButton { padding: 4px 6px; border-radius: 4px; }
QToolButton:hover { background: %2; }
QMenuBar::item { padding: 4px 9px; background: transparent; }
QMenuBar::item:selected { background: %2; border-radius: 3px; }
QMenu { border: 1px solid %1; padding: 5px; }
QMenu::item { padding: 5px 24px 5px 22px; border-radius: 3px; }
QMenu::item:selected { background: %3; color: #ffffff; }
QMenu::separator { height: 1px; background: %1; margin: 5px 8px; }
QTabWidget::pane { border: none; }
QTabBar::tab { padding: 6px 14px; margin-right: 1px; border: none; border-bottom: 2px solid transparent; }
QTabBar::tab:selected { background: %4; border-bottom: 2px solid %3; }
QTabBar::tab:hover:!selected { background: %2; }
QTabBar::close-button { subcontrol-position: right; }
QDockWidget { border: none; }
QDockWidget::title { text-align: left; padding: 5px 8px; background: %2; font-weight: 600; }
QTreeView { border: none; outline: none; }
QTreeView::item { padding: 3px 2px; }
QTreeView::item:selected { background: %3; color: #ffffff; }
QTreeView::branch:hover { background: transparent; }
QHeaderView::section { border: none; border-bottom: 1px solid %1; padding: 4px; }
QStatusBar { border-top: 1px solid %1; }
QStatusBar::item { border: none; }
QStatusBar QLabel { padding: 0 6px; }
QSplitter::handle { background: %1; }
QScrollBar:vertical { width: 12px; background: transparent; margin: 0; }
QScrollBar::handle:vertical { background: %5; min-height: 24px; border-radius: 5px; margin: 2px; }
QScrollBar:horizontal { height: 12px; background: transparent; }
QScrollBar::handle:horizontal { background: %5; min-width: 24px; border-radius: 5px; margin: 2px; }
QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }
QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }
QLineEdit, QComboBox, QSpinBox { padding: 4px 6px; border: 1px solid %1; border-radius: 4px; }
QLineEdit:focus, QComboBox:focus, QSpinBox:focus { border: 1px solid %3; }
QPushButton { padding: 5px 14px; border: 1px solid %1; border-radius: 4px; }
QPushButton:hover { background: %2; }
QPushButton:default { background: %3; color: #ffffff; border-color: %3; }
QToolTip { border: 1px solid %1; padding: 4px; }
)")
        .arg(color(theme.border), color(theme.hover), color(theme.accent), color(theme.background),
             color(theme.scrollbar));
}

EditorColors editorColors(const ThemeSpec &theme) { return theme.editor; }
} // namespace Theme
