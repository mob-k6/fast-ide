#include "Theme.h"

#include <QFontDatabase>
#include <QMap>
#include <QStringList>

#include <algorithm>
#include <cmath>

namespace
{
QString color(const QColor &color) { return color.name(QColor::HexRgb); }

QString rgba(const QColor &color, double alpha)
{
    return QStringLiteral("rgba(%1,%2,%3,%4)")
        .arg(color.red())
        .arg(color.green())
        .arg(color.blue())
        .arg(QString::number(qBound(0.0, alpha, 1.0), 'f', 2));
}

QColor blend(const QColor &from, const QColor &to, int percentTo)
{
    if (!from.isValid() || !to.isValid())
        return from;
    auto part = [percentTo](int a, int b) { return (a * (100 - percentTo) + b * percentTo + 50) / 100; };
    return QColor(part(from.red(), to.red()), part(from.green(), to.green()),
                  part(from.blue(), to.blue()));
}

// White or near-black, whichever reads better on `background`.
QColor textOn(const QColor &background)
{
    auto luminance = [](const QColor &c) {
        auto linear = [](int value) {
            const double channel = value / 255.0;
            return channel <= 0.04045 ? channel / 12.92 : std::pow((channel + 0.055) / 1.055, 2.4);
        };
        return 0.2126 * linear(c.red()) + 0.7152 * linear(c.green()) + 0.0722 * linear(c.blue());
    };
    const double lum = luminance(background);
    const double onWhite = 1.05 / (lum + 0.05);
    const double onInk = (lum + 0.05) / (luminance(QColor(0x10131a)) + 0.05);
    return onWhite >= onInk ? QColor(0xffffff) : QColor(0x10131a);
}
} // namespace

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

QString uiFontFamily()
{
    const QStringList families = QFontDatabase::families();
    for (const QString &candidate : { QStringLiteral("Noto Sans"), QStringLiteral("Cantarell"),
                                      QStringLiteral("DejaVu Sans") }) {
        if (families.contains(candidate))
            return candidate;
    }
    return QStringLiteral("sans-serif");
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
    pal.setColor(QPalette::HighlightedText,
                 theme.accentForeground.isValid() ? theme.accentForeground : QColor(0xffffff));
    pal.setColor(QPalette::ToolTipBase, theme.hover);
    pal.setColor(QPalette::ToolTipText, theme.foreground);
    pal.setColor(QPalette::PlaceholderText,
                 theme.mutedForeground.isValid() ? theme.mutedForeground : theme.editor.comment);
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
    // Tokens fall back to the older colours so a ThemeSpec built by hand
    // (without going through Themes::parse/derive) still styles sensibly.
    const QColor accent = theme.accent.isValid() ? theme.accent
                                                  : QColor(theme.dark ? 0x2f6be0 : 0x1f5fd0);
    const QColor surface = theme.surface.isValid() ? theme.surface : theme.hover;
    const QColor mutedForeground = theme.mutedForeground.isValid() ? theme.mutedForeground
                                                                     : theme.foreground;
    const QColor accentForeground = theme.accentForeground.isValid() ? theme.accentForeground
                                                                      : QColor(0xffffff);
    const QColor error = theme.error.isValid() ? theme.error
                                                : QColor(theme.dark ? 0xf48771 : 0xa31515);
    const QColor sidebarBackground = theme.sidebarBackground.isValid() ? theme.sidebarBackground
                                                                        : theme.background;
    const QColor panelBackground = theme.panelBackground.isValid() ? theme.panelBackground
                                                                    : theme.background;
    const QColor statusBackground = theme.statusBackground.isValid() ? theme.statusBackground
                                                                     : surface;
    const QColor statusForeground = theme.statusForeground.isValid() ? theme.statusForeground
                                                                     : theme.foreground;
    const QColor focusRing = theme.focusRing.isValid() ? theme.focusRing : accent;
    const QColor danger = theme.danger.isValid() ? theme.danger : error;
    const QColor warning = theme.warning.isValid() ? theme.warning
                                                   : QColor(theme.dark ? 0xe2c08d : 0xb06000);
    const QColor success = theme.success.isValid() ? theme.success
                                                   : QColor(theme.dark ? 0x89d185 : 0x098658);
    const QColor codeBackground = theme.codeBackground.isValid() ? theme.codeBackground
                                                                  : theme.background;
    const QColor codeForeground = theme.codeForeground.isValid() ? theme.codeForeground
                                                                  : theme.foreground;

    const QMap<QString, QString> tokens = {
        { QStringLiteral("{{border}}"), color(theme.border) },
        { QStringLiteral("{{surface}}"), color(surface) },
        { QStringLiteral("{{foreground}}"), color(theme.foreground) },
        { QStringLiteral("{{mutedForeground}}"), color(mutedForeground) },
        { QStringLiteral("{{accent}}"), color(accent) },
        { QStringLiteral("{{accentForeground}}"), color(accentForeground) },
        { QStringLiteral("{{accentHover}}"), color(theme.dark ? accent.lighter(112) : accent.darker(112)) },
        { QStringLiteral("{{accentPressed}}"), color(accent.darker(112)) },
        { QStringLiteral("{{accentSoft}}"), rgba(accent, theme.dark ? 0.18 : 0.12) },
        { QStringLiteral("{{hover}}"), color(theme.hover) },
        { QStringLiteral("{{selection}}"), color(theme.selection) },
        { QStringLiteral("{{scrollbar}}"), color(theme.scrollbar) },
        { QStringLiteral("{{scrollbarHover}}"), color(blend(theme.scrollbar, theme.foreground, 25)) },
        { QStringLiteral("{{codeBackground}}"), color(codeBackground) },
        { QStringLiteral("{{codeForeground}}"), color(codeForeground) },
        { QStringLiteral("{{error}}"), color(error) },
        { QStringLiteral("{{errorHover}}"), color(theme.dark ? error.lighter(112) : error.darker(112)) },
        { QStringLiteral("{{dangerForeground}}"), color(textOn(error)) },
        { QStringLiteral("{{sidebarBackground}}"), color(sidebarBackground) },
        { QStringLiteral("{{panelBackground}}"), color(panelBackground) },
        { QStringLiteral("{{statusBackground}}"), color(statusBackground) },
        { QStringLiteral("{{statusForeground}}"), color(statusForeground) },
        { QStringLiteral("{{focusRing}}"), color(focusRing) },
        { QStringLiteral("{{danger}}"), color(danger) },
        { QStringLiteral("{{warning}}"), color(warning) },
        { QStringLiteral("{{success}}"), color(success) },
    };

    QString sheet = QStringLiteral(R"(
QMainWindow::separator { background: {{border}}; width: 1px; height: 1px; }
QDialog, QMessageBox { background: {{surface}}; }
QToolBar { border: none; padding: 4px; spacing: 4px; background: transparent; }
QToolBar::separator { background: {{border}}; width: 1px; margin: 5px 7px; }
QToolButton { padding: 4px 7px; min-height: 22px; border: 1px solid transparent; border-radius: 6px; background: transparent; }
QToolButton:hover { background: {{hover}}; }
QToolButton:pressed { background: {{selection}}; }
QToolButton:checked { background: {{accent}}; color: {{accentForeground}}; }
QToolButton:focus { border: 1px solid {{accent}}; }
QMenuBar { background: transparent; border: none; spacing: 2px; padding: 2px 4px; }
QMenuBar::item { padding: 4px 8px; min-height: 22px; background: transparent; border-radius: 6px; }
QMenuBar::item:selected { background: {{hover}}; }
QMenu { background: {{surface}}; border: 1px solid {{border}}; border-radius: 8px; padding: 6px; }
QMenu::item { padding: 5px 24px 5px 20px; min-height: 22px; border-radius: 6px; }
QMenu::item:selected { background: {{accent}}; color: {{accentForeground}}; }
QMenu::item:disabled { color: {{mutedForeground}}; }
QMenu::separator { height: 1px; background: {{border}}; margin: 6px 10px; }
QTabWidget::pane { border: none; background: transparent; }
QTabBar::tab { padding: 5px 12px; min-height: 22px; margin-right: 2px; border: none; border-bottom: 2px solid transparent; border-radius: 6px; background: transparent; color: {{mutedForeground}}; }
QTabBar::tab:selected { background: {{accentSoft}}; color: {{foreground}}; font-weight: 600; border-bottom: 2px solid {{accent}}; }
QTabBar::tab:hover:!selected { background: {{hover}}; color: {{foreground}}; }
QTabBar::tab:disabled { color: {{mutedForeground}}; }
QTabBar::close-button { subcontrol-position: right; }
QDockWidget { border: none; }
QDockWidget::title { text-align: left; padding: 5px 10px; background: {{sidebarBackground}}; color: {{mutedForeground}}; border-bottom: 1px solid {{border}}; font-weight: 600; font-size: 11px; }
QTreeView, QListView { border: none; background: transparent; }
QTreeView:focus, QListView:focus { border: 1px solid {{accent}}; border-radius: 6px; }
QTreeView::item, QListView::item { padding: 3px 6px; min-height: 22px; border-radius: 6px; }
QTreeView::item:selected, QListView::item:selected { background: {{selection}}; color: {{accentForeground}}; }
QTreeView::item:hover:!selected, QListView::item:hover:!selected { background: {{hover}}; }
QTreeView::branch:hover { background: transparent; }
QHeaderView::section { background: {{surface}}; color: {{mutedForeground}}; border: none; border-bottom: 1px solid {{border}}; padding: 5px 8px; font-weight: 600; }
QStatusBar { border-top: 1px solid {{border}}; background: {{surface}}; }
QStatusBar::item { border: none; }
QStatusBar QLabel { padding: 0 6px; color: {{mutedForeground}}; }
QSplitter::handle { background: {{border}}; }
QSplitter::handle:hover { background: {{accent}}; }
QScrollBar:vertical { width: 8px; background: transparent; margin: 0; }
QScrollBar::handle:vertical { background: {{scrollbar}}; min-height: 24px; border-radius: 4px; margin: 2px; }
QScrollBar::handle:vertical:hover { background: {{scrollbarHover}}; }
QScrollBar:horizontal { height: 8px; background: transparent; margin: 0; }
QScrollBar::handle:horizontal { background: {{scrollbar}}; min-width: 24px; border-radius: 4px; margin: 2px; }
QScrollBar::handle:horizontal:hover { background: {{scrollbarHover}}; }
QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; border: none; }
QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }
QScrollBar::corner { background: transparent; border: none; }
QLineEdit, QComboBox, QSpinBox, QDoubleSpinBox, QDateEdit, QTimeEdit, QDateTimeEdit { background: {{codeBackground}}; color: {{codeForeground}}; padding: 4px 8px; min-height: 22px; border: 1px solid {{border}}; border-radius: 6px; selection-background-color: {{selection}}; selection-color: {{accentForeground}}; }
QLineEdit:focus, QComboBox:focus, QSpinBox:focus, QDoubleSpinBox:focus, QDateEdit:focus, QTimeEdit:focus, QDateTimeEdit:focus { border: 1px solid {{accent}}; }
QLineEdit:disabled, QComboBox:disabled, QSpinBox:disabled, QDoubleSpinBox:disabled { color: {{mutedForeground}}; }
QComboBox::drop-down { border: none; width: 22px; subcontrol-origin: padding; subcontrol-position: top right; }
QSpinBox::up-button, QDoubleSpinBox::up-button { border: none; width: 18px; background: transparent; }
QSpinBox::down-button, QDoubleSpinBox::down-button { border: none; width: 18px; background: transparent; }
QPushButton { background: {{surface}}; color: {{foreground}}; padding: 5px 12px; min-height: 22px; border: 1px solid {{border}}; border-radius: 6px; }
QPushButton:hover { background: {{hover}}; }
QPushButton:pressed { background: {{selection}}; }
QPushButton:focus { border: 1px solid {{accent}}; }
QPushButton:disabled { background: transparent; color: {{mutedForeground}}; border-color: {{border}}; }
QPushButton:default { background: {{accent}}; color: {{accentForeground}}; border: 1px solid {{accent}}; font-weight: 600; }
QPushButton:default:hover { background: {{accentHover}}; border-color: {{accentHover}}; }
QPushButton:default:pressed { background: {{accentPressed}}; border-color: {{accentPressed}}; }
QPushButton[danger="true"] { background: {{error}}; color: {{dangerForeground}}; border: 1px solid {{error}}; }
QPushButton[danger="true"]:hover { background: {{errorHover}}; border-color: {{errorHover}}; }
QGroupBox { border: 1px solid {{border}}; border-radius: 8px; margin-top: 8px; padding-top: 10px; }
QGroupBox::title { subcontrol-origin: margin; left: 10px; padding: 0 4px; }
QProgressBar { background: {{codeBackground}}; border: 1px solid {{border}}; border-radius: 6px; text-align: center; min-height: 18px; }
QProgressBar::chunk { background: {{accent}}; border-radius: 5px; }
QToolTip { background: {{surface}}; color: {{foreground}}; border: 1px solid {{border}}; border-radius: 6px; padding: 6px 8px; }
/* UI overhaul §5: chrome surfaces (objectName-scoped, appended last). */
QMainWindow { background: {{background}}; }
#MainToolBar { background: {{background}}; border-bottom: 1px solid {{border}}; padding: 3px 4px; spacing: 2px; }
#ActivityBar { background: {{sidebarBackground}}; border-right: 1px solid {{border}}; padding: 6px 4px; spacing: 4px; }
#MainToolBar QToolButton, #FindToolBar QToolButton, #ExplorerHeader QToolButton { padding: 4px; min-height: 0; border-radius: 6px; }
#ActivityBar QToolButton { padding: 8px; border-radius: 6px; border: none; border-left: 2px solid transparent; }
#ActivityBar QToolButton:hover { background: {{hover}}; }
#ActivityBar QToolButton:checked { background: {{hover}}; color: {{foreground}}; border-left: 2px solid {{focusRing}}; }
#FindToolBar { background: {{surface}}; border-bottom: 1px solid {{border}}; }
QDockWidget { background: {{sidebarBackground}}; }
QDockWidget::title { background: {{sidebarBackground}}; color: {{mutedForeground}}; }
QDockWidget::close-button, QDockWidget::float-button { background: transparent; border-radius: 4px; }
QDockWidget::close-button:hover, QDockWidget::float-button:hover { background: {{hover}}; }
QLabel#ExplorerTitle { color: {{mutedForeground}}; font-weight: 600; font-size: 11px; padding: 2px 4px; }
QTreeView#ExplorerTree { background: {{sidebarBackground}}; border: none; outline: none; }
QTreeView#ExplorerTree::item:selected { color: {{foreground}}; }
QTabWidget#EditorTabs::pane { border: none; background: {{codeBackground}}; }
QTabBar#EditorTabs QTabBar::tab { padding: 5px 10px; min-height: 20px; margin: 0 2px 0 0; border: none; border-bottom: 2px solid transparent; border-radius: 6px 6px 0 0; color: {{mutedForeground}}; background: {{background}}; }
QTabBar#EditorTabs QTabBar::tab:hover:!selected { background: {{hover}}; color: {{foreground}}; }
QTabBar#EditorTabs QTabBar::tab:selected { background: {{codeBackground}}; color: {{foreground}}; border-bottom: 2px solid {{accent}}; }
QTabBar::close-button { border-radius: 3px; padding: 2px; }
QTabBar::close-button:hover { background: {{hover}}; }
QDockWidget#PanelDock { background: {{panelBackground}}; }
QDockWidget#PanelDock::title { background: {{panelBackground}}; }
QTabWidget#BottomPanel::pane { border: none; background: {{panelBackground}}; }
QTabBar#BottomPanel QTabBar::tab { padding: 4px 9px; min-height: 20px; margin-right: 2px; border: none; border-radius: 6px 6px 0 0; color: {{mutedForeground}}; background: transparent; }
QTabBar#BottomPanel QTabBar::tab:selected { background: {{panelBackground}}; color: {{foreground}}; border-bottom: 2px solid {{accent}}; }
QTabWidget#BottomPanel QPlainTextEdit { background: {{panelBackground}}; border: none; }
QWidget#BreadcrumbBar { background: {{codeBackground}}; border-bottom: 1px solid {{border}}; }
QLabel#BreadcrumbLabel { color: {{mutedForeground}}; padding: 1px 10px; }
QLabel#DesignerCategory { color: {{mutedForeground}}; font-weight: 600; font-size: 11px; padding: 10px 4px 3px; }
QLabel#DesignerHint { color: {{mutedForeground}}; padding: 8px 6px; }
QToolButton#PaletteButton { text-align: left; }
QStatusBar { background: {{statusBackground}}; color: {{statusForeground}}; border-top: 1px solid {{border}}; }
QStatusBar QLabel { padding: 1px 6px; color: {{statusForeground}}; }
QLabel#StatusLanguage, QLabel#StatusLsp { color: {{mutedForeground}}; }
QLabel#StatusLsp[running="true"] { color: {{accent}}; }
QToolButton#StatusProblems, QToolButton#InterpreterButton { background: transparent; border: none; padding: 2px 8px; color: {{statusForeground}}; border-radius: 4px; }
QToolButton#StatusProblems:hover, QToolButton#InterpreterButton:hover { background: {{hover}}; }
QLabel#HintLabel { color: {{mutedForeground}}; }
QPushButton#PaletteSwatch { border-radius: 4px; padding: 2px 6px; }
QCheckBox { spacing: 8px; }
QCheckBox::indicator { width: 16px; height: 16px; border-radius: 4px; border: 1px solid {{border}}; background: {{surface}}; }
QCheckBox::indicator:checked { background: {{accent}}; border-color: {{accent}}; }
QCheckBox::indicator:hover { border-color: {{accent}}; }
QListWidget#PluginList, QListView#PluginList { background: {{surface}}; }
QLabel#KindBadge { background: {{hover}}; color: {{mutedForeground}}; border-radius: 4px; padding: 1px 6px; }
QLabel#PluginName { font-weight: 600; color: {{foreground}}; }
QLabel#PluginMeta { color: {{mutedForeground}}; }
QToolButton:focus { border: 1px solid {{focusRing}}; }
QLineEdit:focus, QComboBox:focus, QSpinBox:focus { border: 1px solid {{focusRing}}; }
QPlainTextEdit:focus { border: none; }
QScrollBar::handle:vertical:hover, QScrollBar::handle:horizontal:hover { background: {{mutedForeground}}; }
)");
    // Longest keys first so "{{accent}}" cannot eat "{{accentHover}}".
    QStringList keys = tokens.keys();
    std::sort(keys.begin(), keys.end(),
              [](const QString &a, const QString &b) { return a.size() > b.size(); });
    for (const QString &key : keys)
        sheet.replace(key, tokens.value(key));
    return sheet;
}

EditorColors editorColors(const ThemeSpec &theme) { return theme.editor; }
} // namespace Theme
