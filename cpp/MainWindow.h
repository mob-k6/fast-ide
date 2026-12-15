#pragma once

#include "Languages.h"
#include "Themes.h"

#include <QHash>
#include <QPointer>
#include <QSet>
#include <QMainWindow>
#include <QStringList>

#include <ide_qt/src/env.cxxqt.h>
#include <ide_qt/src/lsp.cxxqt.h>
#include <ide_qt/src/plugins.cxxqt.h>
#include <ide_qt/src/runner.cxxqt.h>
#include <ide_qt/src/settings.cxxqt.h>
#include <ide_qt/src/tools.cxxqt.h>
#include <ide_qt/src/workspace.cxxqt.h>

class CodeEditor;
class EnvDialog;
class MarketplaceDialog;
class QAction;
class QCheckBox;
class QFileSystemModel;
class QJsonObject;
class QLabel;
class QLineEdit;
class QMenu;
class QPlainTextEdit;
class QDockWidget;
class QPropertyAnimation;
class QToolButton;
class QNetworkAccessManager;
class QProcess;
class QTabWidget;
class QTextBrowser;
class QTimer;
class QToolBar;
class QTreeView;
class QUrl;
class QVBoxLayout;

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;
    void openPath(const QString &path);

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    enum class ToolPurpose { None, Lint, Format, TypeCheck };

    void createActions();
    void createMenus();
    void createToolBar();
    void createActivityBar();
    void createExplorer();
    void createBottomPanel();
    void createStatusBar();
    void createFindBar();
    void createPreview();
    void togglePreview(bool on);
    void refreshPreview();
    void createDesigner();
    void toggleDesigner(bool on);
    void refreshDesignerPalette();
    // Prompt for a palette item's fields and insert the expanded template
    // (at line/column when >= 0, else at the editor cursor/selection).
    void insertPaletteItemFor(CodeEditor *editor, const QJsonObject &item, int line, int column);

    void loadSettings();
    void saveSettings();
    QJsonObject settingsObject() const;
    void applyTheme();
    void applyThemeSpec(const ThemeSpec &theme);
    void refreshThemes();
    const ThemeSpec &currentTheme() const;
    void setTheme(const QString &id);
    void rebuildThemeMenu();
    void applyEditorSettings();

    CodeEditor *currentEditor() const;
    CodeEditor *createEditor(const QString &path = QString(), const QString &text = QString());
    CodeEditor *editorForPath(const QString &path) const;

    void newFile();
    void openFileDialog();
    bool openFile(const QString &path);
    void openProjectDialog();
    void setProject(const QString &root);
    void saveCurrent();
    bool saveCurrentAs();
    bool saveEditor(CodeEditor *editor, const QString &path);
    void closeTab(int index);
    bool closeAll();
    bool maybeClose(CodeEditor *editor);

    void runFile();
    void runSelection();
    void runWithArguments();
    void stopProgram();
    void setRunning(bool running);
    void startConsole();
    void startTerminal();
    void stopConsole();
    void sendConsoleLine();
    bool isPythonContext() const;
    void updateLanguageActions();
    void clearOutput();
    void appendOutput(const QString &text, bool error = false);

    void showEnvironments();
    void showEditorSettings();
    void lintWithRuff();
    void formatWithRuff();
    void typeCheckWithPyright();
    void runTool(const QString &program, const QStringList &arguments, ToolPurpose purpose);
    void onToolFinished(int code);

    void refreshLanguages();
    // Ask once per unchanged set whether this project's local plugins may
    // load; returns the allowed bare file names (hash-pinned in settings).
    QStringList gateProjectPlugins();
    const LanguageSpec *currentLanguage() const;
    QString commandFor(const LanguageSpec &language, bool build) const;
    void buildFile(bool thenRun);
    void runProgram();
    void onBuildFinished(int code);
    void showPlugins();
    void showMarketplace();
    void installMarketplaceEntry(const QString &name, const QString &kind, const QString &url,
                                 const QString &fileName, const QString &payload,
                                 const QString &sha256);
    // Install a plugin/theme file the user picked from disk, then refresh.
    void loadPluginFile(const QString &path);
    // Install a plugin from a GitHub file/release/repository link.
    void loadPluginFromUrl(const QString &url);
    void downloadPluginUrl(const QUrl &url, const QString &fileNameHint);
    int motionMs(int durationMs) const { return m_animationsEnabled ? durationMs : 0; }
    QString pluginReport() const;
    void showStatus(const QString &text, int ms = 3000);

    void ensureLspServer();
    void stopLspServer();
    QString lspInstallDir() const;
    QString installedLspBinary(const QString &languageId) const;
    void installLspServer(const QString &languageId);
    void finishLspInstall(const QString &languageId, bool ok);
    void installLspForCurrent();
    QString lspServerFor(const LanguageSpec &language) const;
    void renderProblems();
    void onLspDiagnostics(const QString &path, const QString &json);
    void onDefinitionResult(const QString &json);
    void onReferencesResult(const QString &json);
    void onHoverResult(const QString &json);
    void onCompletionResult(const QString &json);
    void onRenameResult(const QString &json);
    void rebuildMacroMenus();
    void gotoDefinition();
    void findReferences();
    void renameSymbol();

    void loadProjectConfig();
    void saveProjectConfig();
    void showProjectSettings();
    void closeProject();
    QString effectiveRunArguments() const;

    void findInProject();
    void addRecentProject(const QString &root);
    void updateRecentMenu();
    void updateTabTitles();
    void updateBreadcrumb(QWidget *page, CodeEditor *editor);
    void updateWindowTitle();
    void updateLspStatus();
    int problemsCount() const;
    void setDockVisible(QDockWidget *dock, bool visible);
    void clearPanelPage();
    void updatePositionLabel(int line, int column);
    void updateInterpreterLabel();
    void focusFind(bool replace);
    void performFind(bool backwards);
    void replaceOne();
    void replaceAllOccurrences();
    void updateFindBar();
    void goToLineDialog();
    void showAbout();
    void showCommandPalette();
    void startTerminalIn(const QString &directory);
    void runSmokeTest();

    QString projectCwd() const;
    QString activeInterpreter() const;
    QStringList knownInterpreters() const;

    // Rust-owned state and behaviour.
    python_ide::Workspace m_workspace;
    python_ide::Settings m_settings;
    python_ide::Runner m_runner;
    python_ide::Environment m_environment;
    python_ide::ToolRunner m_tools;
    python_ide::ToolRunner m_build;
    python_ide::PluginHost m_plugins;
    python_ide::LspClient m_lsp;

    QTabWidget *m_tabs = nullptr;
    QTreeView *m_tree = nullptr;
    QFileSystemModel *m_fsModel = nullptr;
    QTabWidget *m_bottom = nullptr;
    QWidget *m_outputPage = nullptr;
    QWidget *m_problemsPage = nullptr;
    QWidget *m_consolePage = nullptr;
    QPlainTextEdit *m_output = nullptr;
    QPlainTextEdit *m_problems = nullptr;
    QPlainTextEdit *m_console = nullptr;
    QLineEdit *m_consoleInput = nullptr;
    QToolBar *m_findBar = nullptr;
    QLineEdit *m_findEdit = nullptr;
    QLineEdit *m_replaceEdit = nullptr;
    QCheckBox *m_caseCheck = nullptr;
    QCheckBox *m_wordCheck = nullptr;
    QAction *m_findNextAction = nullptr;
    QAction *m_findPreviousAction = nullptr;
    QAction *m_replaceAction = nullptr;
    QAction *m_replaceAllAction = nullptr;
    QLabel *m_positionLabel = nullptr;
    QLabel *m_languageLabel = nullptr;
    QLabel *m_lspLabel = nullptr;
    QToolButton *m_interpreterButton = nullptr;
    QToolButton *m_problemsButton = nullptr;
    QLabel *m_stateLabel = nullptr;
    QLabel *m_explorerTitle = nullptr;
    QDockWidget *m_explorerDock = nullptr;
    QDockWidget *m_panelDock = nullptr;
    QPointer<QPropertyAnimation> m_explorerAnim;
    QPointer<QPropertyAnimation> m_panelAnim;
    int m_explorerWidthSaved = 260;
    int m_panelHeightSaved = 190;
    QMenu *m_recentMenu = nullptr;
    QMenu *m_themeMenu = nullptr;
    QAction *m_runAction = nullptr;
    QAction *m_stopAction = nullptr;
    QAction *m_consoleStartAction = nullptr;
    QAction *m_consoleStopAction = nullptr;
    QAction *m_terminalStartAction = nullptr;
    QAction *m_terminalStopAction = nullptr;
    QAction *m_runSelectionAction = nullptr;
    QAction *m_lintAction = nullptr;
    QAction *m_formatAction = nullptr;
    QAction *m_typeCheckAction = nullptr;
    QAction *m_newAction = nullptr;
    QAction *m_openAction = nullptr;
    QAction *m_saveAction = nullptr;
    QAction *m_buildAction = nullptr;
    QAction *m_findAction = nullptr;
    QAction *m_findInFilesAction = nullptr;
    QAction *m_settingsAction = nullptr;
    QAction *m_marketplaceAction = nullptr;
    QAction *m_explorerAction = nullptr;
    QAction *m_panelAction = nullptr;
    QAction *m_previewAction = nullptr;
    QAction *m_recordMacroAction = nullptr;
    QMenu *m_macroPlayMenu = nullptr;
    QMenu *m_macroDeleteMenu = nullptr;
    QHash<QString, QStringList> m_macros;
    QHash<QString, QHash<QString, QString>> m_trustedProjectPlugins;
    QSet<QString> m_declinedProjectTrust;
    QStringList m_allowedProjectPlugins;
    QTextBrowser *m_preview = nullptr;
    QDockWidget *m_previewDock = nullptr;
    QTimer *m_previewTimer = nullptr;
    QDockWidget *m_designerDock = nullptr;
    QVBoxLayout *m_designerLayout = nullptr;
    QAction *m_designerAction = nullptr;
    QString m_designerSignature;
    QAction *m_animationsAction = nullptr;
    QLabel *m_consolePrompt = nullptr;
    bool m_terminalIsPython = false;
    QAction *m_foldAction = nullptr;
    QAction *m_unfoldAction = nullptr;
    EnvDialog *m_envDialog = nullptr;

    QString m_projectRoot;
    QList<LanguageSpec> m_languages;
    QStringList m_pluginDirectories;
    QStringList m_pluginErrors;
    QHash<QString, QStringList> m_languageOverrides;
    QHash<QString, QStringList> m_projectLanguages;
    QString m_projectLanguage;
    QString m_projectRunArguments;
    QList<ThemeSpec> m_themes;
    QStringList m_themeDirectories;
    QStringList m_themeErrors;
    QString m_themeId = QStringLiteral("dark");
    QStringList m_recentProjects;
    QHash<QString, QString> m_projectInterpreters;
    QString m_interpreter;
    QString m_runArguments;
    QString m_pendingFormatPath;
    QString m_toolProblems;
    QString m_marketplaceIndex;
    MarketplaceDialog *m_marketplace = nullptr;
    QHash<QString, QList<LspDiagnostic>> m_diagnostics;
    bool m_lspRunning = false;
    QString m_lspLanguageId;
    QSet<QString> m_lspOpenDocs;
    QSet<QString> m_lspUnavailable;
    QSet<QString> m_lspInstallAttempted;
    QSet<QString> m_lspInstalling;
    QString m_installLanguage;
    QProcess *m_installProcess = nullptr;
    QNetworkAccessManager *m_net = nullptr;
    QTimer *m_syncTimer = nullptr;
    QTimer *m_hoverTimer = nullptr;
    QPointer<CodeEditor> m_syncEditor;
    QPointer<CodeEditor> m_hoverEditor;
    QPointer<CodeEditor> m_completionEditor;
    QPointer<CodeEditor> m_macroEditor;
    int m_hoverLine = -1;
    int m_hoverColumn = -1;
    ToolPurpose m_toolPurpose = ToolPurpose::None;
    bool m_dark = true;
    bool m_animationsEnabled = true;
    QString m_fontFamily;
    int m_fontSize = 11;
    int m_tabWidth = 4;
    bool m_useSpaces = true;
    bool m_wordWrap = false;
    bool m_running = false;
    bool m_buildThenRun = false;
    QTimer *m_statusTimer = nullptr;
};
