#include "MainWindow.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QCryptographicHash>
#include <QCursor>
#include <QCloseEvent>
#include <QDrag>
#include <QMimeData>
#include <QDir>
#include <QDockWidget>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QFileSystemModel>
#include <QHBoxLayout>
#include <QIcon>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPlainTextEdit>
#include <QProcess>
#include <QScrollArea>
#include <QScrollBar>
#include <QSettings>
#include <QStandardPaths>
#include <QStatusBar>
#include <QStyle>
#include <QStyleFactory>
#include <QTabWidget>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextBrowser>
#include <QTextDocument>
#include <QEasingCurve>
#include <QPropertyAnimation>
#include <QTimer>
#include <QToolButton>
#include <QToolTip>
#include <QUrl>
#include <QToolBar>
#include <QTreeView>
#include <QVBoxLayout>

#include <QRegularExpression>

#include <algorithm>
#include <cstdio>
#include <optional>

#include "CodeEditor.h"
#include "Dialogs.h"
#include "Icons.h"
#include "Motion.h"
#include "Theme.h"
#include "MainWindowInternal.h"

using mwdetail::displayPath;
using mwdetail::editorIn;
using mwdetail::isMarkdownPath;
using mwdetail::shortcut;

void MainWindow::showEditorSettings()
{
    SettingsDialog dialog(m_fontFamily, m_fontSize, m_tabWidth, m_useSpaces, m_wordWrap, m_themes,
                          m_themeId, m_themeDirectories, m_languages, m_languageOverrides,
                          currentTheme(), m_animationsEnabled, this);
    // Live preview: palette edits and theme switches apply immediately;
    // cancelling restores the theme that was active before the dialog.
    connect(&dialog, &SettingsDialog::paletteEdited, this,
            [this](const ThemeSpec &theme) { applyThemeSpec(theme); });
    if (dialog.exec() != QDialog::Accepted) {
        applyTheme();
        return;
    }
    m_languageOverrides = dialog.languageOverrides();
    m_themeId = dialog.themeId();
    m_fontFamily = dialog.fontFamily();
    m_fontSize = dialog.fontSize();
    m_tabWidth = dialog.tabWidth();
    m_useSpaces = dialog.useSpaces();
    m_wordWrap = dialog.wordWrap();
    m_animationsEnabled = dialog.animationsEnabled();
    if (m_animationsAction)
        m_animationsAction->setChecked(m_animationsEnabled);

    if (dialog.paletteChanged()) {
        // Editing a built-in colours a copy, so the original stays intact.
        ThemeSpec edited = dialog.editedTheme();
        if (edited.manifest.isEmpty() && !edited.id.endsWith(QStringLiteral("-custom"))) {
            edited.name += QStringLiteral(" (custom)");
            edited.id += QStringLiteral("-custom");
        }
        const QString saved = m_plugins.save_theme(Themes::toJson(edited));
        if (saved.isEmpty()) {
            showStatus(QStringLiteral("Could not save the custom theme"), 4000);
        } else {
            m_themeId = edited.id;
            refreshThemes();
            showStatus(QStringLiteral("Theme saved: %1").arg(displayPath(saved)), 4000);
        }
    }
    applyTheme();
    applyEditorSettings();
    saveSettings();
}

void MainWindow::applyEditorSettings()
{
    for (int index = 0; index < m_tabs->count(); ++index) {
        auto *editor = editorIn(m_tabs->widget(index));
        if (!editor)
            continue;
        editor->setTabWidth(m_tabWidth);
        editor->setUseSpaces(m_useSpaces);
        editor->setEditorFont(m_fontFamily, m_fontSize);
        editor->applyWordWrap(m_wordWrap);
    }
    // Panel mono follows the editor size (§3.1), not a hardcoded 10pt.
    QFont panelMono(m_fontFamily);
    panelMono.setPointSize(qMax(8, m_fontSize - 1));
    panelMono.setStyleHint(QFont::Monospace);
    if (m_output)
        m_output->setFont(panelMono);
    if (m_problems)
        m_problems->setFont(panelMono);
    if (m_console)
        m_console->setFont(panelMono);
    if (m_consolePrompt)
        m_consolePrompt->setFont(panelMono);
    if (m_consoleInput)
        m_consoleInput->setFont(panelMono);
}

void MainWindow::applyTheme()
{
    static const bool kFusion = [] {
        QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
        return true;
    }();
    Q_UNUSED(kFusion)

    qApp->setFont(QFont(Theme::uiFontFamily(), 9));
    applyThemeSpec(currentTheme());
    rebuildThemeMenu();
}

void MainWindow::applyThemeSpec(const ThemeSpec &theme)
{
    m_dark = theme.dark;

    // Clearing first makes Qt take the palette for every widget before the
    // stylesheet rules are layered on top.
    qApp->setStyleSheet(QString());
    qApp->setPalette(Theme::palette(theme));
    qApp->setStyleSheet(Theme::styleSheet(theme));

    const EditorColors colors = Theme::editorColors(theme);
    for (int index = 0; index < m_tabs->count(); ++index) {
        if (auto *editor = editorIn(m_tabs->widget(index)))
            editor->setColors(colors);
    }
}

void MainWindow::refreshThemes()
{
    m_themes = Themes::parse(m_plugins.themes(m_projectRoot), &m_themeDirectories, &m_themeErrors);
    if (m_themes.isEmpty())
        m_themes.append(Themes::fallback(m_themeId != QLatin1String("light")));
    if (!Themes::byId(m_themes, m_themeId))
        m_themeId = m_themes.first().id;
    rebuildThemeMenu();
}

const ThemeSpec &MainWindow::currentTheme() const
{
    if (const ThemeSpec *theme = Themes::byId(m_themes, m_themeId))
        return *theme;
    static const ThemeSpec fallback = Themes::fallback(true);
    return fallback;
}

void MainWindow::setTheme(const QString &id)
{
    m_themeId = id;
    applyTheme();
    saveSettings();
    Motion::fadeIn(m_tabs, motionMs(200));
}

void MainWindow::rebuildThemeMenu()
{
    if (!m_themeMenu)
        return;
    m_themeMenu->clear();
    for (const ThemeSpec &theme : m_themes) {
        QAction *action = m_themeMenu->addAction(theme.name);
        action->setCheckable(true);
        action->setChecked(theme.id == m_themeId);
        const QString id = theme.id;
        connect(action, &QAction::triggered, this, [this, id] { setTheme(id); });
    }
    m_themeMenu->addSeparator();
    QAction *reload = m_themeMenu->addAction(QStringLiteral("Reload Themes"));
    connect(reload, &QAction::triggered, this, [this] {
        refreshThemes();
        applyTheme();
    });
}

