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

void MainWindow::createActions()
{
    // File (promoted to members so toolbar/activity share these actions)
    m_newAction = new QAction(Icons::get({ QStringLiteral("document-new") }, QStyle::SP_FileIcon),
                              QStringLiteral("&New File"), this);
    m_newAction->setShortcut(QKeySequence::New);
    m_newAction->setToolTip(QStringLiteral("New File (%1)").arg(m_newAction->shortcut().toString()));
    connect(m_newAction, &QAction::triggered, this, &MainWindow::newFile);
    auto *newAction = m_newAction;

    m_openAction = new QAction(Icons::get({ QStringLiteral("document-open") }, QStyle::SP_DirOpenIcon),
                               QStringLiteral("&Open File..."), this);
    m_openAction->setShortcut(QKeySequence::Open);
    m_openAction->setToolTip(QStringLiteral("Open File (%1)").arg(m_openAction->shortcut().toString()));
    connect(m_openAction, &QAction::triggered, this, &MainWindow::openFileDialog);
    auto *openAction = m_openAction;

    auto *openFolderAction = new QAction(QStringLiteral("Open &Folder..."), this);
    openFolderAction->setShortcut(shortcut("Ctrl+Shift+O"));
    connect(openFolderAction, &QAction::triggered, this, &MainWindow::openProjectDialog);

    m_saveAction = new QAction(Icons::get({ QStringLiteral("document-save") }, QStyle::SP_DialogSaveButton),
                               QStringLiteral("&Save"), this);
    m_saveAction->setShortcut(QKeySequence::Save);
    m_saveAction->setToolTip(QStringLiteral("Save (%1)").arg(m_saveAction->shortcut().toString()));
    connect(m_saveAction, &QAction::triggered, this, &MainWindow::saveCurrent);
    auto *saveAction = m_saveAction;

    auto *saveAsAction = new QAction(QStringLiteral("Save &As..."), this);
    saveAsAction->setShortcut(QKeySequence::SaveAs);
    connect(saveAsAction, &QAction::triggered, this, &MainWindow::saveCurrentAs);

    auto *closeAction = new QAction(QStringLiteral("&Close Tab"), this);
    closeAction->setShortcut(QKeySequence::Close);
    connect(closeAction, &QAction::triggered, this, [this] {
        if (currentEditor())
            closeTab(m_tabs->currentIndex());
    });

    auto *quitAction = new QAction(QStringLiteral("&Quit"), this);
    quitAction->setShortcut(QKeySequence::Quit);
    connect(quitAction, &QAction::triggered, this, &QWidget::close);

    m_recentMenu = new QMenu(QStringLiteral("Recent &Projects"), this);

    // Edit
    auto *undoAction = new QAction(QStringLiteral("&Undo"), this);
    undoAction->setShortcut(QKeySequence::Undo);
    connect(undoAction, &QAction::triggered, this, [this] {
        if (auto *editor = currentEditor())
            editor->undo();
    });
    auto *redoAction = new QAction(QStringLiteral("&Redo"), this);
    redoAction->setShortcut(QKeySequence::Redo);
    connect(redoAction, &QAction::triggered, this, [this] {
        if (auto *editor = currentEditor())
            editor->redo();
    });
    auto *cutAction = new QAction(QStringLiteral("Cu&t"), this);
    cutAction->setShortcut(QKeySequence::Cut);
    connect(cutAction, &QAction::triggered, this, [this] {
        if (auto *editor = currentEditor())
            editor->cut();
    });
    auto *copyAction = new QAction(QStringLiteral("&Copy"), this);
    copyAction->setShortcut(QKeySequence::Copy);
    connect(copyAction, &QAction::triggered, this, [this] {
        if (auto *editor = currentEditor())
            editor->copy();
    });
    auto *pasteAction = new QAction(QStringLiteral("&Paste"), this);
    pasteAction->setShortcut(QKeySequence::Paste);
    connect(pasteAction, &QAction::triggered, this, [this] {
        if (auto *editor = currentEditor())
            editor->paste();
    });

    m_findAction = new QAction(Icons::get({ QStringLiteral("edit-find") }, QStyle::SP_FileDialogContentsView),
                               QStringLiteral("&Find..."), this);
    m_findAction->setShortcut(QKeySequence::Find);
    connect(m_findAction, &QAction::triggered, this, [this] { focusFind(false); });
    auto *findAction = m_findAction;

    auto *replaceAction = new QAction(QStringLiteral("&Replace..."), this);
    replaceAction->setShortcut(QKeySequence::Replace);
    connect(replaceAction, &QAction::triggered, this, [this] { focusFind(true); });

    m_findInFilesAction = new QAction(
        Icons::get({ QStringLiteral("find-in-files") }, QStyle::SP_FileDialogContentsView),
        QStringLiteral("Find in &Files..."), this);
    m_findInFilesAction->setShortcut(shortcut("Ctrl+Shift+F"));
    connect(m_findInFilesAction, &QAction::triggered, this, &MainWindow::findInProject);
    auto *findInFilesAction = m_findInFilesAction;

    auto *gotoAction = new QAction(QStringLiteral("&Go to Line..."), this);
    gotoAction->setShortcut(shortcut("Ctrl+G"));
    connect(gotoAction, &QAction::triggered, this, &MainWindow::goToLineDialog);

    auto *commentAction = new QAction(QStringLiteral("Toggle &Comment"), this);
    connect(commentAction, &QAction::triggered, this, [this] {
        if (auto *editor = currentEditor())
            editor->toggleComment();
    });

    m_foldAction = new QAction(QStringLiteral("Fold &All"), this);
    m_foldAction->setShortcut(shortcut("Ctrl+Alt+["));
    connect(m_foldAction, &QAction::triggered, this, [this] {
        if (auto *editor = currentEditor())
            editor->foldAll();
    });
    m_unfoldAction = new QAction(QStringLiteral("&Unfold All"), this);
    m_unfoldAction->setShortcut(shortcut("Ctrl+Alt+]"));
    connect(m_unfoldAction, &QAction::triggered, this, [this] {
        if (auto *editor = currentEditor())
            editor->unfoldAll();
    });

    auto *gotoDefAction = new QAction(QStringLiteral("Go to &Definition"), this);
    gotoDefAction->setShortcut(shortcut("F12"));
    connect(gotoDefAction, &QAction::triggered, this, &MainWindow::gotoDefinition);

    auto *refsAction = new QAction(QStringLiteral("Find &References"), this);
    refsAction->setShortcut(shortcut("Shift+F12"));
    connect(refsAction, &QAction::triggered, this, &MainWindow::findReferences);

    auto *renameAction = new QAction(QStringLiteral("&Rename Symbol..."), this);
    renameAction->setShortcut(shortcut("F2"));
    connect(renameAction, &QAction::triggered, this, &MainWindow::renameSymbol);

    auto *completeAction = new QAction(QStringLiteral("Trigger &Completion"), this);
    completeAction->setShortcuts({ shortcut("Ctrl+Space"), shortcut("Ctrl+J") });
    completeAction->setToolTip(QStringLiteral("Trigger Completion (Ctrl+Space)"));
    connect(completeAction, &QAction::triggered, this, [this] {
        if (auto *editor = currentEditor())
            editor->triggerCompletion();
    });

    m_recordMacroAction = new QAction(QStringLiteral("&Record Macro"), this);
    m_recordMacroAction->setShortcut(shortcut("Ctrl+Alt+M"));
    m_recordMacroAction->setCheckable(true);
    m_recordMacroAction->setToolTip(QStringLiteral("Record Macro (Ctrl+Alt+M)"));
    connect(m_recordMacroAction, &QAction::triggered, this, [this](bool on) {
        if (on) {
            CodeEditor *editor = currentEditor();
            if (!editor) {
                m_recordMacroAction->setChecked(false);
                return;
            }
            m_macroEditor = editor;
            editor->startMacroRecording();
            m_recordMacroAction->setText(QStringLiteral("Stop Recording &Macro"));
            showStatus(QStringLiteral("Recording macro in the current editor — type, then stop recording"), 5000);
            return;
        }
        m_recordMacroAction->setText(QStringLiteral("&Record Macro"));
        CodeEditor *editor = m_macroEditor.data();
        const QStringList steps = editor ? editor->stopMacroRecording() : QStringList();
        m_macroEditor = nullptr;
        if (steps.isEmpty()) {
            showStatus(QStringLiteral("Macro recording was empty, nothing saved"), 3000);
            return;
        }
        bool ok = false;
        const QString name = QInputDialog::getText(
            this, QStringLiteral("Save Macro"), QStringLiteral("Macro name:"),
            QLineEdit::Normal, QStringLiteral("macro%1").arg(m_macros.size() + 1), &ok);
        if (!ok || name.trimmed().isEmpty())
            return;
        m_macros.insert(name.trimmed(), steps);
        saveSettings();
        rebuildMacroMenus();
        showStatus(QStringLiteral("Macro '%1' saved (%2 step(s))").arg(name.trimmed()).arg(steps.size()), 4000);
    });

    // Run
    m_runAction = new QAction(Icons::get({ QStringLiteral("media-playback-start") }, QStyle::SP_MediaPlay),
                              QStringLiteral("&Run File"), this);
    m_runAction->setShortcut(shortcut("F5"));
    m_runAction->setToolTip(QStringLiteral("Run File (F5)"));
    connect(m_runAction, &QAction::triggered, this, &MainWindow::runFile);

    m_stopAction = new QAction(Icons::get({ QStringLiteral("media-playback-stop") }, QStyle::SP_MediaStop),
                               QStringLiteral("&Stop"), this);
    m_stopAction->setShortcut(shortcut("Shift+F5"));
    m_stopAction->setToolTip(QStringLiteral("Stop (Shift+F5)"));
    m_stopAction->setEnabled(false);
    connect(m_stopAction, &QAction::triggered, this, &MainWindow::stopProgram);

    auto *runSelectionAction = new QAction(QStringLiteral("Run &Selection"), this);
    m_runSelectionAction = runSelectionAction;
    runSelectionAction->setShortcut(shortcut("Ctrl+Return"));
    connect(runSelectionAction, &QAction::triggered, this, &MainWindow::runSelection);

    m_buildAction = new QAction(
        Icons::get({ QStringLiteral("applications-engineering") }, QStyle::SP_DialogApplyButton),
        QStringLiteral("&Build"), this);
    m_buildAction->setShortcut(shortcut("Ctrl+Shift+B"));
    m_buildAction->setToolTip(QStringLiteral("Build (Ctrl+Shift+B)"));
    connect(m_buildAction, &QAction::triggered, this, [this] { buildFile(false); });
    auto *buildAction = m_buildAction;

    auto *buildRunAction = new QAction(QStringLiteral("Build and R&un"), this);
    buildRunAction->setShortcut(shortcut("Ctrl+F5"));
    connect(buildRunAction, &QAction::triggered, this, [this] { buildFile(true); });

    auto *runArgsAction = new QAction(QStringLiteral("Run with &Arguments..."), this);
    runArgsAction->setShortcut(shortcut("Ctrl+Shift+F5"));
    connect(runArgsAction, &QAction::triggered, this, &MainWindow::runWithArguments);

    m_terminalStartAction = new QAction(QStringLiteral("Start &Terminal"), this);
    m_terminalStartAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+`")));
    connect(m_terminalStartAction, &QAction::triggered, this, &MainWindow::startTerminal);

    m_terminalStopAction = new QAction(QStringLiteral("Stop Terminal"), this);
    m_terminalStopAction->setEnabled(false);
    connect(m_terminalStopAction, &QAction::triggered, this, &MainWindow::stopConsole);

    m_consoleStartAction = new QAction(QStringLiteral("Start Python &Console"), this);
    m_consoleStartAction->setShortcut(shortcut("Ctrl+Shift+K"));
    connect(m_consoleStartAction, &QAction::triggered, this, &MainWindow::startConsole);

    m_consoleStopAction = new QAction(QStringLiteral("Stop Python Console"), this);
    m_consoleStopAction->setEnabled(false);
    connect(m_consoleStopAction, &QAction::triggered, this, &MainWindow::stopConsole);

    auto *clearOutputAction = new QAction(QStringLiteral("&Clear Output"), this);
    connect(clearOutputAction, &QAction::triggered, this, &MainWindow::clearOutput);

    // Tools
    m_settingsAction = new QAction(
        Icons::get({ QStringLiteral("configure"), QStringLiteral("preferences-system") },
                   QStyle::SP_FileDialogDetailedView),
        QStringLiteral("Editor &Settings..."), this);
    m_settingsAction->setShortcut(shortcut("Ctrl+,"));
    connect(m_settingsAction, &QAction::triggered, this, &MainWindow::showEditorSettings);
    auto *settingsAction = m_settingsAction;

    auto *envAction = new QAction(QStringLiteral("Python &Environments..."), this);
    envAction->setShortcut(shortcut("Ctrl+Alt+E"));
    connect(envAction, &QAction::triggered, this, &MainWindow::showEnvironments);

    auto *lintAction = new QAction(
        Icons::get({ QStringLiteral("shield-check"), QStringLiteral("tools-check-spelling"),
                     QStringLiteral("emblem-important") },
                   QStyle::SP_DialogApplyButton),
        QStringLiteral("Ruff: &Lint Current File"), this);
    m_lintAction = lintAction;
    lintAction->setShortcut(shortcut("Ctrl+Shift+L"));
    connect(lintAction, &QAction::triggered, this, &MainWindow::lintWithRuff);

    auto *formatAction = new QAction(QStringLiteral("Ruff: &Format Current File"), this);
    m_formatAction = formatAction;
    connect(formatAction, &QAction::triggered, this, &MainWindow::formatWithRuff);

    auto *typeCheckAction = new QAction(QStringLiteral("Pyright: &Type Check Current File"), this);
    m_typeCheckAction = typeCheckAction;
    connect(typeCheckAction, &QAction::triggered, this, &MainWindow::typeCheckWithPyright);

    auto *projectAction = new QAction(QStringLiteral("Project &Settings..."), this);
    connect(projectAction, &QAction::triggered, this, &MainWindow::showProjectSettings);

    auto *closeProjectAction = new QAction(QStringLiteral("&Close Project"), this);
    connect(closeProjectAction, &QAction::triggered, this, &MainWindow::closeProject);

    auto *installLspAction =
        new QAction(QStringLiteral("&Install LSP Server for Current Language"), this);
    connect(installLspAction, &QAction::triggered, this, &MainWindow::installLspForCurrent);

    m_marketplaceAction = new QAction(
        Icons::get({ QStringLiteral("application-x-extension"), QStringLiteral("puzzle-piece") },
                   QStyle::SP_FileIcon),
        QStringLiteral("Plugin &Marketplace..."), this);
    connect(m_marketplaceAction, &QAction::triggered, this, &MainWindow::showMarketplace);
    auto *marketplaceAction = m_marketplaceAction;

    auto *pluginsAction = new QAction(QStringLiteral("Languages && &Plugins..."), this);
    connect(pluginsAction, &QAction::triggered, this, &MainWindow::showPlugins);

    m_themeMenu = new QMenu(QStringLiteral("&Theme"), this);

    auto *wrapAction = new QAction(QStringLiteral("Word &Wrap"), this);
    wrapAction->setCheckable(true);
    wrapAction->setChecked(m_wordWrap);
    connect(wrapAction, &QAction::toggled, this, [this](bool on) {
        m_wordWrap = on;
        applyEditorSettings();
        saveSettings();
    });

    m_animationsAction = new QAction(QStringLiteral("&Animations"), this);
    m_animationsAction->setCheckable(true);
    m_animationsAction->setChecked(m_animationsEnabled);
    m_animationsAction->setToolTip(QStringLiteral("Fade and slide interface animations (respects reduced-motion preference)"));
    connect(m_animationsAction, &QAction::toggled, this, [this](bool on) {
        m_animationsEnabled = on;
        saveSettings();
    });
    auto *animationsAction = m_animationsAction;

    auto *paletteAction = new QAction(QStringLiteral("Command &Palette..."), this);
    paletteAction->setShortcut(shortcut("Ctrl+Shift+P"));
    connect(paletteAction, &QAction::triggered, this, &MainWindow::showCommandPalette);

    m_explorerAction = new QAction(
        Icons::get({ QStringLiteral("folder-open"), QStringLiteral("folder") }, QStyle::SP_DirOpenIcon),
        QStringLiteral("Toggle &Explorer"), this);
    m_explorerAction->setShortcut(shortcut("Ctrl+B"));
    m_explorerAction->setCheckable(true);
    m_explorerAction->setChecked(true);
    m_explorerAction->setToolTip(QStringLiteral("Toggle Explorer (Ctrl+B)"));
    connect(m_explorerAction, &QAction::triggered, this,
            [this](bool on) { setDockVisible(m_explorerDock, on); });
    auto *explorerAction = m_explorerAction;

    m_panelAction = new QAction(
        Icons::get({ QStringLiteral("utilities-terminal") }, QStyle::SP_FileDialogDetailedView),
        QStringLiteral("Toggle &Panel"), this);
    m_panelAction->setShortcut(shortcut("Ctrl+Shift+J"));
    m_panelAction->setCheckable(true);
    m_panelAction->setChecked(true);
    m_panelAction->setToolTip(QStringLiteral("Toggle Panel (Ctrl+Shift+J)"));
    connect(m_panelAction, &QAction::triggered, this,
            [this](bool on) { setDockVisible(m_panelDock, on); });
    auto *panelAction = m_panelAction;

    m_previewAction = new QAction(
        Icons::get({ QStringLiteral("document-preview"), QStringLiteral("text-html") },
                   QStyle::SP_FileDialogDetailedView),
        QStringLiteral("Markdown &Preview"), this);
    m_previewAction->setShortcut(shortcut("Ctrl+Shift+V"));
    m_previewAction->setCheckable(true);
    m_previewAction->setToolTip(QStringLiteral("Rendered Markdown/MDX preview (Ctrl+Shift+V)"));
    connect(m_previewAction, &QAction::triggered, this,
            [this](bool on) { togglePreview(on); });
    auto *previewAction = m_previewAction;

    m_designerAction = new QAction(
        Icons::get({ QStringLiteral("edit-design") }, QStyle::SP_DialogApplyButton),
        QStringLiteral("Markdown &Designer"), this);
    m_designerAction->setShortcut(shortcut("Ctrl+Alt+D"));
    m_designerAction->setCheckable(true);
    m_designerAction->setToolTip(QStringLiteral("Markdown/MDX designer palette (Ctrl+Alt+D)"));
    connect(m_designerAction, &QAction::triggered, this,
            [this](bool on) { toggleDesigner(on); });
    auto *designerAction = m_designerAction;

    auto *aboutAction = new QAction(QStringLiteral("&About Fast IDE"), this);
    connect(aboutAction, &QAction::triggered, this, &MainWindow::showAbout);

    // Menus
    QMenu *fileMenu = menuBar()->addMenu(QStringLiteral("&File"));
    fileMenu->addAction(newAction);
    fileMenu->addAction(openAction);
    fileMenu->addAction(openFolderAction);
    fileMenu->addSeparator();
    fileMenu->addAction(saveAction);
    fileMenu->addAction(saveAsAction);
    fileMenu->addAction(closeAction);
    fileMenu->addMenu(m_recentMenu);
    fileMenu->addSeparator();
    fileMenu->addAction(projectAction);
    fileMenu->addAction(closeProjectAction);
    fileMenu->addSeparator();
    fileMenu->addAction(quitAction);

    QMenu *editMenu = menuBar()->addMenu(QStringLiteral("&Edit"));
    editMenu->addAction(undoAction);
    editMenu->addAction(redoAction);
    editMenu->addSeparator();
    editMenu->addAction(cutAction);
    editMenu->addAction(copyAction);
    editMenu->addAction(pasteAction);
    editMenu->addSeparator();
    editMenu->addAction(findAction);
    editMenu->addAction(replaceAction);
    editMenu->addAction(findInFilesAction);
    editMenu->addAction(gotoAction);
    editMenu->addSeparator();
    editMenu->addAction(commentAction);
    editMenu->addAction(m_foldAction);
    editMenu->addAction(m_unfoldAction);
    editMenu->addAction(completeAction);
    editMenu->addSeparator();
    editMenu->addAction(m_recordMacroAction);
    m_macroPlayMenu = editMenu->addMenu(QStringLiteral("Play &Macro"));
    m_macroDeleteMenu = editMenu->addMenu(QStringLiteral("&Delete Macro"));
    rebuildMacroMenus();
    editMenu->addSeparator();
    editMenu->addAction(gotoDefAction);
    editMenu->addAction(refsAction);
    editMenu->addAction(renameAction);

    QMenu *runMenu = menuBar()->addMenu(QStringLiteral("&Run"));
    runMenu->addAction(m_runAction);
    runMenu->addAction(buildAction);
    runMenu->addAction(buildRunAction);
    runMenu->addAction(runSelectionAction);
    runMenu->addAction(runArgsAction);
    runMenu->addAction(m_stopAction);
    runMenu->addSeparator();
    runMenu->addAction(m_terminalStartAction);
    runMenu->addAction(m_terminalStopAction);
    runMenu->addAction(m_consoleStartAction);
    runMenu->addAction(m_consoleStopAction);
    runMenu->addAction(clearOutputAction);

    QMenu *viewMenu = menuBar()->addMenu(QStringLiteral("&View"));
    viewMenu->addAction(paletteAction);
    viewMenu->addSeparator();
    viewMenu->addAction(explorerAction);
    viewMenu->addAction(panelAction);
    viewMenu->addAction(previewAction);
    viewMenu->addAction(designerAction);
    viewMenu->addAction(wrapAction);
    viewMenu->addAction(animationsAction);
    viewMenu->addMenu(m_themeMenu);
    viewMenu->addAction(settingsAction);

    QMenu *toolsMenu = menuBar()->addMenu(QStringLiteral("&Tools"));
    toolsMenu->addAction(lintAction);
    toolsMenu->addAction(formatAction);
    toolsMenu->addAction(typeCheckAction);
    toolsMenu->addSeparator();
    toolsMenu->addAction(envAction);
    toolsMenu->addAction(projectAction);
    toolsMenu->addAction(installLspAction);
    toolsMenu->addAction(marketplaceAction);
    toolsMenu->addAction(pluginsAction);

    QMenu *helpMenu = menuBar()->addMenu(QStringLiteral("&Help"));
    helpMenu->addAction(aboutAction);
}

void MainWindow::createMenus()
{
    updateRecentMenu();
}

void MainWindow::showCommandPalette()
{
    // Every QAction under the window: menus, toolbar, editor and dialogs.
    const QList<QAction *> actions = findChildren<QAction *>();
    CommandPaletteDialog dialog(actions, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    if (QAction *action = dialog.selectedAction())
        action->trigger();
}

void MainWindow::showAbout()
{
    QMessageBox::about(
        this, QStringLiteral("About Fast IDE"),
        QStringLiteral("<h3>Fast IDE</h3>"
                       "<p>A lightweight, easy-to-use alternative to VS Code for programming "
                       "and development.</p>"
                       "<p>Versatile by design: Python, C, C++, Rust, Markdown/MDX and more, "
                       "through LSP support, themes, and an open plugin ecosystem for "
                       "languages, designer palettes and tools. Fast to start, light on "
                       "resources, and focused on your code.</p>"
                       "<p>Rust owns application state, files and execution. "
                       "Qt 6 Widgets draws the interface, connected through CXX-Qt.</p>"
                       "<p>Qt %1 &middot; Python: %2</p>")
            .arg(QString::fromLatin1(qVersion()), activeInterpreter()));
}

