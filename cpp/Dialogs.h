#pragma once

#include <QDialog>
#include <QJsonArray>
#include <QSet>
#include <QHash>
#include <QStringList>

#include "Languages.h"
#include "Theme.h"
#include "Themes.h"

class QCheckBox;
class QComboBox;
class QFontComboBox;
class QLabel;
class QAction;
class QLineEdit;
class QListWidget;
class QJsonObject;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QTabWidget;

class SettingsDialog : public QDialog
{
    Q_OBJECT
public:
    SettingsDialog(const QString &fontFamily, int fontSize, int tabWidth, bool useSpaces,
                   bool wordWrap, const QList<ThemeSpec> &themes, const QString &themeId,
                   const QStringList &themeDirectories, const QList<LanguageSpec> &languages,
                   const QHash<QString, QStringList> &overrides, const ThemeSpec &theme,
                   bool animationsEnabled = true, QWidget *parent = nullptr);

    QString themeId() const;
    // Theme with every colour the user changed on the Palette page.
    const ThemeSpec &editedTheme() const { return m_theme; }
    bool paletteChanged() const { return m_paletteChanged; }
    QString fontFamily() const;
    int fontSize() const;
    int tabWidth() const;
    bool useSpaces() const;
    bool wordWrap() const;
    bool animationsEnabled() const;
    QHash<QString, QStringList> languageOverrides() const;

signals:
    // Fired on every palette edit / theme switch so the IDE can preview live.
    void paletteEdited(const ThemeSpec &theme);

private:
    void loadLanguageCommands();
    void buildPalettePage(QTabWidget *tabs);
    void refreshSwatches();
    void pickColor(const QString &key);
    void loadThemeColors();

    QList<ThemeSpec> m_themes;
    ThemeSpec m_theme;
    bool m_paletteChanged = false;
    QHash<QString, QPushButton *> m_swatches;

    QList<LanguageSpec> m_languages;
    QHash<QString, QStringList> m_overrides;
    QComboBox *m_language = nullptr;
    QLineEdit *m_buildCommand = nullptr;
    QLineEdit *m_runCommand = nullptr;
    QLineEdit *m_lspCommand = nullptr;
    QComboBox *m_themeCombo = nullptr;
    QFontComboBox *m_font = nullptr;
    QSpinBox *m_fontSize = nullptr;
    QSpinBox *m_tabWidth = nullptr;
    QCheckBox *m_spaces = nullptr;
    QCheckBox *m_wrap = nullptr;
    QCheckBox *m_animations = nullptr;
};

// Ctrl+Shift+P: search every action in the IDE by name, run it with Enter.
class CommandPaletteDialog : public QDialog
{
    Q_OBJECT
public:
    explicit CommandPaletteDialog(const QList<QAction *> &actions, QWidget *parent = nullptr);

    QAction *selectedAction() const;

private:
    void applyFilter(const QString &text);

    QList<QAction *> m_actions;
    QListWidget *m_list = nullptr;
};

// Per-project configuration: default language, run arguments and build/run
// commands. Saved to <project>/.fast-ide/project.json by the Rust side.
class ProjectDialog : public QDialog
{
    Q_OBJECT
public:
    ProjectDialog(const QString &root, const QList<LanguageSpec> &languages,
                  const QString &configPath, const QString &language, const QString &runArguments,
                  const QHash<QString, QStringList> &overrides, QWidget *parent = nullptr);

    QString language() const;
    QString runArguments() const;
    QHash<QString, QStringList> languageOverrides() const;

signals:
    // Fired on every palette edit / theme switch so the IDE can preview live.
    void paletteEdited(const ThemeSpec &theme);

private:
    void loadLanguageCommands();

    QList<LanguageSpec> m_languages;
    QHash<QString, QStringList> m_overrides;
    QComboBox *m_defaultLanguage = nullptr;
    QLineEdit *m_runArguments = nullptr;
    QComboBox *m_language = nullptr;
    QLineEdit *m_buildCommand = nullptr;
    QLineEdit *m_runCommand = nullptr;
};

// Plugin catalog: built-in entries plus an optional remote JSON index.
// Installing copies a .so or manifest into the user plugins folder.
class MarketplaceDialog : public QDialog
{
    Q_OBJECT
public:
    MarketplaceDialog(const QStringList &installedFiles, const QString &indexUrl,
                      QWidget *parent = nullptr);

    void addEntries(const QJsonArray &entries);
    void setInstalled(const QString &fileName);
    void setInstallProgress(int percent); // -1 restores the Install button
    QString indexUrl() const;

signals:
    void installRequested(const QString &name, const QString &kind, const QString &url,
                          const QString &fileName, const QString &payload, const QString &sha256);

private:
    void rebuildList();
    QString entryLabel(const QJsonObject &entry) const;
    void refreshSelection();

    QJsonArray m_entries;
    QSet<QString> m_installed;
    QListWidget *m_list = nullptr;
    QLineEdit *m_search = nullptr;
    QLineEdit *m_indexUrl = nullptr;
    QLabel *m_detail = nullptr;
    QLabel *m_count = nullptr;
    QComboBox *m_kindFilter = nullptr;
    QPushButton *m_install = nullptr;
};

class PluginsDialog : public QDialog
{
    Q_OBJECT
public:
    explicit PluginsDialog(const QString &report, QWidget *parent = nullptr);

    void setReport(const QString &report);

signals:
    void reloadRequested();
    void loadPluginFileRequested(const QString &path);
    void loadPluginUrlRequested(const QString &url);

private:
    QPlainTextEdit *m_report = nullptr;
};

class EnvDialog : public QDialog
{
    Q_OBJECT
public:
    EnvDialog(const QStringList &interpreters, const QString &projectRoot, const QString &current,
              QWidget *parent = nullptr);

    QString selectedInterpreter() const;
    void appendLog(const QString &text);

signals:
    void venvRequested(const QString &baseInterpreter, const QString &target);
    void installRequested(const QString &interpreter, const QString &spec);

private:
    void browse();

    QString m_projectRoot;
    QComboBox *m_interpreters = nullptr;
    QLineEdit *m_package = nullptr;
    QLabel *m_status = nullptr;
    QPlainTextEdit *m_log = nullptr;
};
