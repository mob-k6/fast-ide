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

namespace
{
QString displayPath(const QString &path)
{
    return QDir::toNativeSeparators(path);
}

// Markdown/MDX files get a Preview button in their editor breadcrumb bar.
bool isMarkdownPath(const QString &path)
{
    const QString suffix = QFileInfo(path).suffix().toLower();
    return suffix == QLatin1String("md") || suffix == QLatin1String("markdown")
        || suffix == QLatin1String("mdx");
}

// Editor pages are wrapped (breadcrumb + editor); unwrap here.
CodeEditor *editorIn(QWidget *page)
{
    return page ? page->findChild<CodeEditor *>() : nullptr;
}

void clearLayout(QLayout *layout)
{
    if (!layout)
        return;
    while (QLayoutItem *item = layout->takeAt(0)) {
        if (QLayout *child = item->layout())
            clearLayout(child);
        delete item->widget();
        delete item;
    }
}

// One designer-palette entry: click inserts at the cursor, dragging carries
// the item JSON to the editor, which prompts for fields at the drop point.
class PaletteButton : public QToolButton
{
public:
    explicit PaletteButton(const QJsonObject &item, QWidget *parent)
        : QToolButton(parent)
        , m_item(item)
    {
        setCursor(Qt::PointingHandCursor);
    }

protected:
    void mousePressEvent(QMouseEvent *event) override
    {
        m_press = event->pos();
        QToolButton::mousePressEvent(event);
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        if (!(event->buttons() & Qt::LeftButton)
            || (event->pos() - m_press).manhattanLength() < 12) {
            QToolButton::mouseMoveEvent(event);
            return;
        }
        auto *mime = new QMimeData;
        mime->setData(QStringLiteral("application/x-fastide-palette"),
                      QJsonDocument(m_item).toJson(QJsonDocument::Compact));
        QDrag drag(this);
        drag.setMimeData(mime);
        drag.setPixmap(icon().pixmap(20, 20));
        drag.exec(Qt::CopyAction);
    }

private:
    QJsonObject m_item;
    QPoint m_press;
};

QKeySequence shortcut(const char *text)
{
    return QKeySequence(QString::fromLatin1(text));
}

struct LspLocation
{
    QString path;
    int line = 0;
    int column = 0;
};

QList<LspLocation> parseLspLocations(const QString &json)
{
    QList<LspLocation> locations;
    const QJsonDocument document = QJsonDocument::fromJson(json.toUtf8());
    const QJsonValue root = document.isArray() ? QJsonValue(document.array())
                                               : QJsonValue(document.object());
    const QJsonArray items = root.isArray() ? root.toArray() : QJsonArray{ root };
    for (const QJsonValue &item : items) {
        const QJsonObject object = item.toObject();
        QString uri = object.value(QStringLiteral("uri")).toString();
        QJsonObject range = object.value(QStringLiteral("range")).toObject();
        if (uri.isEmpty()) { // LocationLink
            uri = object.value(QStringLiteral("targetUri")).toString();
            range = object.value(QStringLiteral("targetSelectionRange")).toObject();
            if (range.isEmpty())
                range = object.value(QStringLiteral("targetRange")).toObject();
        }
        if (uri.isEmpty())
            continue;
        const QJsonObject start = range.value(QStringLiteral("start")).toObject();
        locations.append({ QUrl(uri).toLocalFile(), start.value(QStringLiteral("line")).toInt(),
                           start.value(QStringLiteral("character")).toInt() });
    }
    return locations;
}

QString severityWord(int severity)
{
    switch (severity) {
    case 1: return QStringLiteral("error");
    case 2: return QStringLiteral("warning");
    case 3: return QStringLiteral("information");
    case 4: return QStringLiteral("hint");
    default: return QStringLiteral("diagnostic");
    }
}

// Hover contents can be a string, {value}, or an array of either.
QString hoverTextOf(const QJsonValue &contents)
{
    if (contents.isString())
        return contents.toString();
    if (contents.isArray()) {
        QStringList parts;
        for (const QJsonValue &part : contents.toArray()) {
            const QString text = hoverTextOf(part);
            if (!text.isEmpty())
                parts.append(text);
        }
        return parts.join(QLatin1Char('\n'));
    }
    return contents.toObject().value(QStringLiteral("value")).toString();
}

QString stripMarkdownFences(const QString &text)
{
    QStringList lines;
    for (const QString &line : text.split(QLatin1Char('\n'))) {
        if (line.trimmed().startsWith(QLatin1String("```")))
            continue;
        lines.append(line);
    }
    return lines.join(QLatin1Char('\n')).trimmed();
}
} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setWindowTitle(QStringLiteral("Fast IDE"));
    setWindowIcon(Icons::app());
    resize(1360, 860);

    m_fontFamily = Theme::monoFontFamily();
    loadSettings();

    m_tabs = new QTabWidget(this);
    m_tabs->setObjectName(QStringLiteral("EditorTabs"));
    m_tabs->setDocumentMode(true);
    m_tabs->setMovable(true);
    m_tabs->setTabsClosable(true);
    setCentralWidget(m_tabs);
    connect(m_tabs, &QTabWidget::tabCloseRequested, this, &MainWindow::closeTab);
    connect(m_tabs, &QTabWidget::currentChanged, this, [this] {
        updateWindowTitle();
        updateFindBar();
        updateLanguageActions();
        if (m_previewDock && m_previewDock->isVisible())
            refreshPreview();
        refreshDesignerPalette();
    });

    createActions();
    createMenus();
    createToolBar();
    createExplorer();
    createBottomPanel();
    createActivityBar();
    createStatusBar();
    createFindBar();
    createPreview();
    createDesigner();

    connect(&m_runner, &python_ide::Runner::output, this,
            [this](const QString &chunk, bool isError) { appendOutput(chunk, isError); });
    connect(&m_runner, &python_ide::Runner::finished, this, [this](int code) {
        setRunning(false);
        appendOutput(QStringLiteral("\n[process exited with code %1]\n").arg(code), code != 0);
    });
    connect(&m_runner, &python_ide::Runner::console_output, this, [this](const QString &chunk) {
        m_console->moveCursor(QTextCursor::End);
        m_console->insertPlainText(chunk);
        m_console->verticalScrollBar()->setValue(m_console->verticalScrollBar()->maximum());
    });
    connect(&m_runner, &python_ide::Runner::console_finished, this, [this](int code) {
        m_terminalStartAction->setEnabled(true);
        m_consoleStartAction->setEnabled(isPythonContext());
        m_terminalStopAction->setEnabled(false);
        m_consoleStopAction->setEnabled(false);
        m_console->appendPlainText(QStringLiteral("\n[%1 exited with code %2]")
                                       .arg(m_terminalIsPython ? QStringLiteral("Python console")
                                                               : QStringLiteral("Terminal"))
                                       .arg(code));
    });

    connect(&m_environment, &python_ide::Environment::venv_created, this,
            [this](bool ok, const QString &message) {
                const QString text = (ok ? QStringLiteral("\u2713 ") : QStringLiteral("\u2717 ")) + message;
                if (m_envDialog)
                    m_envDialog->appendLog(text);
                appendOutput(text + QStringLiteral("\n"), !ok);
            });
    connect(&m_environment, &python_ide::Environment::packages_finished, this,
            [this](bool ok, const QString &message) {
                const QString text = (ok ? QStringLiteral("\u2713 ") : QStringLiteral("\u2717 ")) + message;
                if (m_envDialog)
                    m_envDialog->appendLog(text);
                appendOutput(text + QStringLiteral("\n"), !ok);
            });

    connect(&m_tools, &python_ide::ToolRunner::output, this, [this](const QString &line) {
        m_toolProblems += line;
        renderProblems();
    });
    connect(&m_tools, &python_ide::ToolRunner::finished, this, &MainWindow::onToolFinished);

    connect(&m_build, &python_ide::ToolRunner::output, this,
            [this](const QString &line) { appendOutput(line, false); });
    connect(&m_build, &python_ide::ToolRunner::finished, this, &MainWindow::onBuildFinished);

    m_syncTimer = new QTimer(this);
    m_syncTimer->setSingleShot(true);
    m_syncTimer->setInterval(300);
    connect(m_syncTimer, &QTimer::timeout, this, [this] {
        if (m_syncEditor && m_lspRunning && !m_syncEditor->fileName().isEmpty())
            m_lsp.change_file(m_syncEditor->fileName(), m_syncEditor->toPlainText());
    });
    m_hoverTimer = new QTimer(this);
    m_hoverTimer->setSingleShot(true);
    m_hoverTimer->setInterval(350);
    connect(m_hoverTimer, &QTimer::timeout, this, [this] {
        if (m_hoverEditor && m_lspRunning && !m_hoverEditor->fileName().isEmpty()) {
            m_lsp.change_file(m_hoverEditor->fileName(), m_hoverEditor->toPlainText());
            m_lsp.hover(m_hoverEditor->fileName(), m_hoverLine, m_hoverColumn);
        }
    });

    connect(&m_lsp, &python_ide::LspClient::diagnostics, this, &MainWindow::onLspDiagnostics);
    connect(&m_lsp, &python_ide::LspClient::definition_result, this, &MainWindow::onDefinitionResult);
    connect(&m_lsp, &python_ide::LspClient::references_result, this, &MainWindow::onReferencesResult);
    connect(&m_lsp, &python_ide::LspClient::hover_result, this, &MainWindow::onHoverResult);
    connect(&m_lsp, &python_ide::LspClient::completion_result, this, &MainWindow::onCompletionResult);
    connect(&m_lsp, &python_ide::LspClient::rename_result, this, &MainWindow::onRenameResult);
    connect(&m_lsp, &python_ide::LspClient::server_message, this,
            [this](const QString &text) {
                if (!text.trimmed().isEmpty())
                    showStatus(text.left(220), 6000);
            });
    connect(&m_lsp, &python_ide::LspClient::exited, this, [this](int) {
        m_lspRunning = false;
        m_lspLanguageId.clear();
        m_lspOpenDocs.clear();
        updateLspStatus();
    });

    m_net = new QNetworkAccessManager(this);
    m_installProcess = new QProcess(this);
    connect(m_installProcess, &QProcess::readyReadStandardOutput, this, [this] {
        appendOutput(QString::fromUtf8(m_installProcess->readAllStandardOutput()));
    });
    connect(m_installProcess, &QProcess::readyReadStandardError, this, [this] {
        appendOutput(QString::fromUtf8(m_installProcess->readAllStandardError()), true);
    });
    connect(m_installProcess, &QProcess::finished, this, [this](int code, QProcess::ExitStatus) {
        if (!m_installLanguage.isEmpty())
            finishLspInstall(m_installLanguage, code == 0);
    });

    refreshThemes();
    applyTheme();
    applyEditorSettings();

    QSettings windowState(QStringLiteral("fast-ide"), QStringLiteral("fast-ide"));
    restoreGeometry(windowState.value(QStringLiteral("geometry")).toByteArray());
    restoreState(windowState.value(QStringLiteral("windowState")).toByteArray());

    const QString lastProject = [this] {
        const QString json = m_settings.load();
        if (json.isEmpty())
            return QString();
        return QJsonDocument::fromJson(json.toUtf8()).object().value(QStringLiteral("lastProject")).toString();
    }();
    if (!lastProject.isEmpty() && QDir(lastProject).exists())
        setProject(lastProject);

    refreshLanguages();

    if (m_tabs->count() == 0) {
        createEditor(QString(), QStringLiteral(
            "# Fast IDE — Rust + Qt 6\n"
            "# F5 runs this file, Ctrl+Shift+K opens the Python console.\n"
            "\n"
            "def greet(name: str) -> str:\n"
            "    return f\"Hello, {name}!\"\n"
            "\n"
            "\n"
            "if __name__ == \"__main__\":\n"
            "    print(greet(\"world\"))\n"));
    }

    updateInterpreterLabel();
    updateWindowTitle();

    if (qEnvironmentVariableIsSet("IDE_SHOW_PREVIEW")) {
        if (m_previewAction)
            m_previewAction->setChecked(true);
        togglePreview(true);
    }

    if (qEnvironmentVariableIsSet("IDE_SMOKE_TEST")
        || qEnvironmentVariableIsSet("IDE_SMOKE_CPP"))
        runSmokeTest();
}

MainWindow::~MainWindow() = default;

QJsonObject MainWindow::settingsObject() const
{
    QJsonObject object;
    object.insert(QStringLiteral("theme"), m_themeId);
    object.insert(QStringLiteral("fontFamily"), m_fontFamily);
    object.insert(QStringLiteral("fontSize"), m_fontSize);
    object.insert(QStringLiteral("tabWidth"), m_tabWidth);
    object.insert(QStringLiteral("useSpaces"), m_useSpaces);
    object.insert(QStringLiteral("wordWrap"), m_wordWrap);
    object.insert(QStringLiteral("lastProject"), m_projectRoot);
    object.insert(QStringLiteral("recent"), QJsonArray::fromStringList(m_recentProjects));
    object.insert(QStringLiteral("interpreter"), m_interpreter);
    object.insert(QStringLiteral("marketplaceIndex"), m_marketplaceIndex);
    object.insert(QStringLiteral("animationsEnabled"), m_animationsEnabled);

    QJsonObject languageOverrides;
    for (auto it = m_languageOverrides.constBegin(); it != m_languageOverrides.constEnd(); ++it) {
        QJsonObject entry;
        entry.insert(QStringLiteral("buildCommand"), it.value().value(0));
        entry.insert(QStringLiteral("runCommand"), it.value().value(1));
        entry.insert(QStringLiteral("lspServer"), it.value().value(2));
        languageOverrides.insert(it.key(), entry);
    }
    object.insert(QStringLiteral("languages"), languageOverrides);

    QJsonObject interpreters;
    for (auto it = m_projectInterpreters.constBegin(); it != m_projectInterpreters.constEnd(); ++it)
        interpreters.insert(it.key(), it.value());
    object.insert(QStringLiteral("projectInterpreters"), interpreters);

    QJsonObject macros;
    for (auto it = m_macros.constBegin(); it != m_macros.constEnd(); ++it)
        macros.insert(it.key(), QJsonArray::fromStringList(it.value()));
    object.insert(QStringLiteral("macros"), macros);

    QJsonObject trustedProjects;
    for (auto it = m_trustedProjectPlugins.constBegin(); it != m_trustedProjectPlugins.constEnd(); ++it) {
        QJsonObject files;
        for (auto file = it.value().constBegin(); file != it.value().constEnd(); ++file)
            files.insert(file.key(), file.value());
        trustedProjects.insert(it.key(), files);
    }
    object.insert(QStringLiteral("trustedProjectPlugins"), trustedProjects);
    return object;
}

void MainWindow::loadSettings()
{
    const QString json = m_settings.load();
    if (json.isEmpty())
        return;
    const QJsonObject object = QJsonDocument::fromJson(json.toUtf8()).object();
    const QString theme = object.value(QStringLiteral("theme")).toString();
    if (!theme.isEmpty())
        m_themeId = theme;
    m_dark = m_themeId != QLatin1String("light");
    m_fontFamily = object.value(QStringLiteral("fontFamily")).toString(m_fontFamily);
    m_fontSize = object.value(QStringLiteral("fontSize")).toInt(11);
    m_tabWidth = object.value(QStringLiteral("tabWidth")).toInt(4);
    m_useSpaces = object.value(QStringLiteral("useSpaces")).toBool(true);
    m_wordWrap = object.value(QStringLiteral("wordWrap")).toBool(false);
    m_interpreter = object.value(QStringLiteral("interpreter")).toString();
    m_marketplaceIndex = object.value(QStringLiteral("marketplaceIndex")).toString();
    m_animationsEnabled = object.value(QStringLiteral("animationsEnabled")).toBool(true);
    m_recentProjects = [&object] {
        QStringList list;
        for (const QJsonValue &value : object.value(QStringLiteral("recent")).toArray())
            list.append(value.toString());
        return list;
    }();
    const QJsonObject languageOverrides = object.value(QStringLiteral("languages")).toObject();
    for (auto it = languageOverrides.constBegin(); it != languageOverrides.constEnd(); ++it) {
        const QJsonObject entry = it.value().toObject();
        m_languageOverrides.insert(
            it.key(), { entry.value(QStringLiteral("buildCommand")).toString(),
                        entry.value(QStringLiteral("runCommand")).toString(),
                        entry.value(QStringLiteral("lspServer")).toString() });
    }

    const QJsonObject interpreters = object.value(QStringLiteral("projectInterpreters")).toObject();
    for (auto it = interpreters.constBegin(); it != interpreters.constEnd(); ++it)
        m_projectInterpreters.insert(it.key(), it.value().toString());

    const QJsonObject macros = object.value(QStringLiteral("macros")).toObject();
    for (auto it = macros.constBegin(); it != macros.constEnd(); ++it) {
        QStringList steps;
        for (const QJsonValue &step : it.value().toArray())
            steps.append(step.toString());
        if (!steps.isEmpty())
            m_macros.insert(it.key(), steps);
    }

    const QJsonObject trustedProjects =
        object.value(QStringLiteral("trustedProjectPlugins")).toObject();
    for (auto it = trustedProjects.constBegin(); it != trustedProjects.constEnd(); ++it) {
        QHash<QString, QString> files;
        const QJsonObject entries = it.value().toObject();
        for (auto file = entries.constBegin(); file != entries.constEnd(); ++file)
            files.insert(file.key(), file.value().toString());
        if (!files.isEmpty())
            m_trustedProjectPlugins.insert(it.key(), files);
    }
}

void MainWindow::saveSettings()
{
    m_settings.save(QString::fromUtf8(QJsonDocument(settingsObject()).toJson(QJsonDocument::Compact)));
}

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

void MainWindow::createToolBar()
{
    auto *toolBar = addToolBar(QStringLiteral("Main"));
    toolBar->setObjectName(QStringLiteral("MainToolBar"));
    toolBar->setMovable(false);
    toolBar->setFloatable(false);
    toolBar->setIconSize(QSize(16, 16));
    toolBar->setToolButtonStyle(Qt::ToolButtonIconOnly);

    // Reuse the menu QAction members: enabled/checked state cannot desync.
    toolBar->addAction(m_newAction);
    toolBar->addAction(m_openAction);
    toolBar->addAction(m_saveAction);
    toolBar->addSeparator();
    toolBar->addAction(m_runAction);
    toolBar->addAction(m_buildAction);
    toolBar->addAction(m_stopAction);
    toolBar->addSeparator();
    toolBar->addAction(m_findAction);
    toolBar->addAction(m_lintAction);
}

void MainWindow::createActivityBar()
{
    auto *bar = new QToolBar(QStringLiteral("Activity"), this);
    bar->setObjectName(QStringLiteral("ActivityBar"));
    bar->setMovable(false);
    bar->setFloatable(false);
    bar->setFixedWidth(44);
    bar->setIconSize(QSize(20, 20));
    bar->setToolButtonStyle(Qt::ToolButtonIconOnly);
    addToolBar(Qt::LeftToolBarArea, bar);

    bar->addAction(m_explorerAction);
    bar->addAction(m_findInFilesAction);
    bar->addAction(m_runAction);
    bar->addAction(m_marketplaceAction);
    bar->addAction(m_panelAction);
    auto *spacer = new QWidget(bar);
    spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    bar->addWidget(spacer); // pushes Settings to the bottom
    bar->addAction(m_settingsAction);
}

void MainWindow::setDockVisible(QDockWidget *dock, bool visible)
{
    if (!dock)
        return;
    const bool horizontal = dock == m_explorerDock;
    QPointer<QPropertyAnimation> &anim = horizontal ? m_explorerAnim : m_panelAnim;
    if (anim) { // stop-and-snap: never strand a half-size dock
        QPropertyAnimation *running = anim.data();
        anim.clear();
        running->stop(); // DeleteWhenStopped disposes of it
        dock->setMaximumWidth(QWIDGETSIZE_MAX);
        dock->setMaximumHeight(QWIDGETSIZE_MAX);
    }
    if (dock->isVisible() == visible)
        return;
    if (!visible) {
        if (horizontal && dock->width() > 0)
            m_explorerWidthSaved = dock->width();
        if (!horizontal && dock->height() > 0)
            m_panelHeightSaved = dock->height();
        dock->hide();
        return;
    }
    dock->show();
    // Spike (§6 A1/A2): animate the show only. If the dock splitter ignores
    // maximumWidth/Height the panel simply appears instantly (harmless);
    // hiding stays instant so there is never a delayed-vanish lag.
    if (motionMs(180) <= 0)
        return;
    const int target = horizontal ? qMax(200, m_explorerWidthSaved) : qMax(120, m_panelHeightSaved);
    const QByteArray property = horizontal ? QByteArrayLiteral("maximumWidth")
                                           : QByteArrayLiteral("maximumHeight");
    if (horizontal)
        dock->setMaximumWidth(0);
    else
        dock->setMaximumHeight(0);
    auto *animation = new QPropertyAnimation(dock, property, dock);
    animation->setDuration(motionMs(180));
    animation->setEasingCurve(QEasingCurve::OutCubic);
    animation->setStartValue(0);
    animation->setEndValue(target);
    anim = animation;
    connect(animation, &QPropertyAnimation::finished, this, [dock, animation] {
        dock->setMaximumWidth(QWIDGETSIZE_MAX);
        dock->setMaximumHeight(QWIDGETSIZE_MAX);
        animation->deleteLater();
    });
    animation->start(QAbstractAnimation::DeleteWhenStopped);
}

void MainWindow::clearPanelPage()
{
    if (!m_bottom)
        return;
    if (m_bottom->currentWidget() == m_outputPage) {
        clearOutput();
    } else if (m_bottom->currentWidget() == m_problemsPage) {
        m_toolProblems.clear();
        renderProblems();
    } else if (m_bottom->currentWidget() == m_consolePage) {
        if (m_console)
            m_console->clear();
        if (m_consoleInput)
            m_consoleInput->clear();
    }
}

void MainWindow::openPath(const QString &path)
{
    const QFileInfo info(path);
    if (info.isDir()) {
        setProject(info.absoluteFilePath());
    } else if (info.isFile()) {
        if (m_projectRoot.isEmpty() || !info.absoluteFilePath().startsWith(m_projectRoot))
            setProject(info.absolutePath());
        openFile(info.absoluteFilePath());
    }
}

void MainWindow::createExplorer()
{
    m_fsModel = new QFileSystemModel(this);
    m_fsModel->setIconProvider(new Icons::FileIconProvider());
    m_fsModel->setRootPath(QDir::homePath());
    m_fsModel->setFilter(QDir::AllEntries | QDir::NoDotAndDotDot);

    m_tree = new QTreeView(this);
    m_tree->setObjectName(QStringLiteral("ExplorerTree"));
    m_tree->setModel(m_fsModel);
    m_tree->setHeaderHidden(true);
    for (int column = 1; column < m_fsModel->columnCount(); ++column)
        m_tree->hideColumn(column);
    m_tree->setRootIndex(m_fsModel->index(QDir::homePath()));
    m_tree->setAnimated(true);
    m_tree->setIconSize(QSize(16, 16));
    m_tree->setUniformRowHeights(true);
    m_tree->setAlternatingRowColors(false);
    m_tree->setIndentation(14);
    m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
    // Drag files onto a Markdown editor to insert image/link references.
    m_tree->setDragEnabled(true);
    m_tree->setDragDropMode(QAbstractItemView::DragOnly);

    // Shared by the header buttons and the context menu below.
    auto createFileIn = [this](const QString &baseDir) {
        bool ok = false;
        const QString name = QInputDialog::getText(this, QStringLiteral("New File"),
                                                   QStringLiteral("File name:"), QLineEdit::Normal,
                                                   QStringLiteral("script.py"), &ok);
        if (ok && !name.trimmed().isEmpty()) {
            const QString path = baseDir + QLatin1Char('/') + name.trimmed();
            const QString error = m_workspace.create_file(path);
            if (!error.isEmpty())
                QMessageBox::warning(this, QStringLiteral("New File"), error);
            else if (path.endsWith(QStringLiteral(".py")))
                openFile(path);
        }
    };
    auto createFolderIn = [this](const QString &baseDir) {
        bool ok = false;
        const QString name = QInputDialog::getText(this, QStringLiteral("New Folder"),
                                                   QStringLiteral("Folder name:"), QLineEdit::Normal,
                                                   QStringLiteral("package"), &ok);
        if (ok && !name.trimmed().isEmpty()) {
            const QString error = m_workspace.create_dir(baseDir + QLatin1Char('/') + name.trimmed());
            if (!error.isEmpty())
                QMessageBox::warning(this, QStringLiteral("New Folder"), error);
        }
    };

    connect(m_tree, &QTreeView::doubleClicked, this, [this](const QModelIndex &index) {
        const QFileInfo info = m_fsModel->fileInfo(index);
        if (info.isDir()) {
            m_tree->setExpanded(index, !m_tree->isExpanded(index));
        } else if (info.isFile()) {
            openFile(info.absoluteFilePath());
        }
    });

    connect(m_tree, &QTreeView::customContextMenuRequested, this,
            [this, createFileIn, createFolderIn](const QPoint &position) {
        const QModelIndex index = m_tree->indexAt(position);
        QFileInfo info = index.isValid() ? m_fsModel->fileInfo(index) : QFileInfo(m_projectRoot);
        const QString baseDir = info.isDir() ? info.absoluteFilePath() : info.absolutePath();

        QMenu menu(this);
        QAction *open = menu.addAction(Icons::get({ QStringLiteral("document-open") }, QStyle::SP_DialogOpenButton),
                                       QStringLiteral("Open"));
        open->setEnabled(index.isValid() && info.isFile());
        QAction *newFile = menu.addAction(Icons::get({ QStringLiteral("document-new") }, QStyle::SP_FileIcon),
                                          QStringLiteral("New File..."));
        QAction *newFolder = menu.addAction(Icons::get({ QStringLiteral("folder-new") }, QStyle::SP_DirIcon),
                                            QStringLiteral("New Folder..."));
        menu.addSeparator();
        QAction *rename = menu.addAction(Icons::get({ QStringLiteral("edit-rename") }, QStyle::SP_FileDialogDetailedView),
                                         QStringLiteral("Rename..."));
        rename->setEnabled(index.isValid());
        QAction *remove = menu.addAction(Icons::get({ QStringLiteral("edit-delete") }, QStyle::SP_TrashIcon),
                                         QStringLiteral("Delete"));
        remove->setEnabled(index.isValid());
        menu.addSeparator();
        QAction *terminal = menu.addAction(
            Icons::get({ QStringLiteral("utilities-terminal") }, QStyle::SP_ComputerIcon),
            QStringLiteral("Open Terminal Here"));
        terminal->setEnabled(index.isValid() || !m_projectRoot.isEmpty());

        QAction *chosen = menu.exec(m_tree->viewport()->mapToGlobal(position));
        if (!chosen)
            return;
        if (chosen == open) {
            openFile(info.absoluteFilePath());
            return;
        }
        if (chosen == terminal) {
            startTerminalIn(baseDir);
            return;
        }
        if (chosen == newFile) {
            createFileIn(baseDir);
            return;
        }
        if (chosen == newFolder) {
            createFolderIn(baseDir);
            return;
        }
        if (chosen == rename) {
            bool ok = false;
            const QString name = QInputDialog::getText(this, QStringLiteral("Rename"),
                                                       QStringLiteral("New name:"), QLineEdit::Normal,
                                                       info.fileName(), &ok);
            if (ok && !name.trimmed().isEmpty()) {
                const QString error = m_workspace.rename_path(info.absoluteFilePath(),
                                                             info.absolutePath() + QLatin1Char('/')
                                                                 + name.trimmed());
                if (!error.isEmpty())
                    QMessageBox::warning(this, QStringLiteral("Rename"), error);
            }
            return;
        }
        if (chosen == remove) {
            if (QMessageBox::question(this, QStringLiteral("Delete"),
                                      QStringLiteral("Delete %1?").arg(info.fileName()))
                == QMessageBox::Yes) {
                const QString error = m_workspace.delete_path(info.absoluteFilePath());
                if (!error.isEmpty())
                    QMessageBox::warning(this, QStringLiteral("Delete"), error);
            }
        }
    });

    auto *container = new QWidget(this);
    auto *containerLayout = new QVBoxLayout(container);
    containerLayout->setContentsMargins(0, 0, 0, 0);
    containerLayout->setSpacing(0);

    auto *header = new QWidget(container);
    header->setObjectName(QStringLiteral("ExplorerHeader"));
    auto *headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(8, 2, 4, 2);
    headerLayout->setSpacing(2);
    m_explorerTitle = new QLabel(QStringLiteral("NO PROJECT"), header);
    m_explorerTitle->setObjectName(QStringLiteral("ExplorerTitle"));
    headerLayout->addWidget(m_explorerTitle, 1);
    auto *newFileButton = new QToolButton(header);
    newFileButton->setIcon(Icons::get({ QStringLiteral("document-new") }, QStyle::SP_FileIcon));
    newFileButton->setIconSize(QSize(16, 16));
    newFileButton->setToolTip(QStringLiteral("New File"));
    connect(newFileButton, &QToolButton::clicked, this,
            [this, createFileIn] { createFileIn(projectCwd()); });
    auto *newFolderButton = new QToolButton(header);
    newFolderButton->setIcon(Icons::get({ QStringLiteral("folder-new") }, QStyle::SP_DirIcon));
    newFolderButton->setIconSize(QSize(16, 16));
    newFolderButton->setToolTip(QStringLiteral("New Folder"));
    connect(newFolderButton, &QToolButton::clicked, this,
            [this, createFolderIn] { createFolderIn(projectCwd()); });
    auto *collapseButton = new QToolButton(header);
    collapseButton->setIcon(Icons::get({ QStringLiteral("view-collapse-all") }, QStyle::SP_FileDialogDetailedView));
    collapseButton->setIconSize(QSize(16, 16));
    collapseButton->setToolTip(QStringLiteral("Collapse All"));
    connect(collapseButton, &QToolButton::clicked, this, [this] {
        if (m_tree)
            m_tree->collapseAll();
    });
    headerLayout->addWidget(newFileButton);
    headerLayout->addWidget(newFolderButton);
    headerLayout->addWidget(collapseButton);
    containerLayout->addWidget(header);
    containerLayout->addWidget(m_tree, 1);

    m_explorerDock = new QDockWidget(QStringLiteral("Explorer"), this);
    m_explorerDock->setObjectName(QStringLiteral("ExplorerDock"));
    // The custom header above the tree replaces the dock title bar.
    m_explorerDock->setTitleBarWidget(new QWidget(m_explorerDock));
    m_explorerDock->setWindowIcon(Icons::get({ QStringLiteral("folder") }, QStyle::SP_DirIcon));
    m_explorerDock->setFeatures(QDockWidget::DockWidgetClosable | QDockWidget::DockWidgetMovable);
    m_explorerDock->setWidget(container);
    m_explorerDock->setMinimumWidth(200);
    addDockWidget(Qt::LeftDockWidgetArea, m_explorerDock);
    connect(m_explorerDock, &QDockWidget::visibilityChanged, this, [this](bool visible) {
        if (m_explorerAction) {
            m_explorerAction->blockSignals(true);
            m_explorerAction->setChecked(visible);
            m_explorerAction->blockSignals(false);
        }
    });
}

void MainWindow::createBottomPanel()
{
    auto *outputPage = new QWidget(this);
    auto *outputLayout = new QVBoxLayout(outputPage);
    outputLayout->setContentsMargins(0, 0, 0, 0);
    m_output = new QPlainTextEdit(outputPage);
    m_output->setReadOnly(true);
    m_output->setPlaceholderText(QStringLiteral("Program output appears here."));
    QFont mono(Theme::monoFontFamily());
    mono.setPointSize(10);
    m_output->setFont(mono);
    outputLayout->addWidget(m_output);
    m_outputPage = outputPage;

    auto *problemsPage = new QWidget(this);
    auto *problemsLayout = new QVBoxLayout(problemsPage);
    problemsLayout->setContentsMargins(0, 0, 0, 0);
    m_problems = new QPlainTextEdit(problemsPage);
    m_problems->setReadOnly(true);
    m_problems->setFont(mono);
    m_problems->setPlaceholderText(QStringLiteral("Ruff, Pyright and project search results."));
    problemsLayout->addWidget(m_problems);
    m_problemsPage = problemsPage;

    auto *consolePage = new QWidget(this);
    auto *consoleLayout = new QVBoxLayout(consolePage);
    consoleLayout->setContentsMargins(0, 0, 0, 0);
    m_console = new QPlainTextEdit(consolePage);
    m_console->setReadOnly(true);
    m_console->setFont(mono);
    m_console->setPlaceholderText(QStringLiteral("Start a terminal (Ctrl+`) or the Python console (Ctrl+Shift+K)."));
    consoleLayout->addWidget(m_console, 1);
    auto *inputRow = new QHBoxLayout;
    m_consolePrompt = new QLabel(QStringLiteral("$"), consolePage);
    auto *prompt = m_consolePrompt;
    prompt->setFont(mono);
    m_consoleInput = new QLineEdit(consolePage);
    m_consoleInput->setFont(mono);
    m_consoleInput->setPlaceholderText(QStringLiteral("Shell command, Enter to run"));
    inputRow->addWidget(prompt);
    inputRow->addWidget(m_consoleInput, 1);
    consoleLayout->addLayout(inputRow);
    connect(m_consoleInput, &QLineEdit::returnPressed, this, &MainWindow::sendConsoleLine);
    m_consolePage = consolePage;

    m_bottom = new QTabWidget(this);
    m_bottom->setObjectName(QStringLiteral("BottomPanel"));
    m_bottom->setDocumentMode(true);
    m_bottom->addTab(m_outputPage, Icons::get({ QStringLiteral("utilities-log-viewer") },
                                              QStyle::SP_FileDialogDetailedView),
                     QStringLiteral("Output"));
    m_bottom->addTab(m_problemsPage, Icons::get({ QStringLiteral("dialog-warning") },
                                                QStyle::SP_MessageBoxWarning),
                     QStringLiteral("Problems"));
    m_bottom->addTab(m_consolePage, Icons::get({ QStringLiteral("utilities-terminal") },
                                               QStyle::SP_ComputerIcon),
                     QStringLiteral("Terminal"));

    connect(m_bottom, &QTabWidget::currentChanged, this, [this](int index) {
        if (QWidget *page = m_bottom->widget(index))
            Motion::fadeIn(page, motionMs(140));
    });

    auto *corner = new QWidget(m_bottom);
    auto *cornerLayout = new QHBoxLayout(corner);
    cornerLayout->setContentsMargins(0, 0, 0, 0);
    cornerLayout->setSpacing(2);
    auto *clearButton = new QToolButton(corner);
    clearButton->setIcon(Icons::get({ QStringLiteral("edit-clear") }, QStyle::SP_DialogResetButton));
    clearButton->setIconSize(QSize(16, 16));
    clearButton->setToolTip(QStringLiteral("Clear current panel page"));
    connect(clearButton, &QToolButton::clicked, this, &MainWindow::clearPanelPage);
    auto *closeButton = new QToolButton(corner);
    closeButton->setIcon(Icons::get({ QStringLiteral("window-close") }, QStyle::SP_DialogCloseButton));
    closeButton->setIconSize(QSize(16, 16));
    closeButton->setToolTip(QStringLiteral("Close Panel"));
    connect(closeButton, &QToolButton::clicked, this, [this] { setDockVisible(m_panelDock, false); });
    cornerLayout->addWidget(clearButton);
    cornerLayout->addWidget(closeButton);
    m_bottom->setCornerWidget(corner, Qt::TopRightCorner);

    m_panelDock = new QDockWidget(QStringLiteral("Panel"), this);
    m_panelDock->setObjectName(QStringLiteral("PanelDock"));
    // The Output/Problems/Terminal tabs act as the panel's title.
    m_panelDock->setTitleBarWidget(new QWidget(m_panelDock));
    m_panelDock->setWidget(m_bottom);
    m_panelDock->setMinimumHeight(120);
    addDockWidget(Qt::BottomDockWidgetArea, m_panelDock);
    connect(m_panelDock, &QDockWidget::visibilityChanged, this, [this](bool visible) {
        if (m_panelAction) {
            m_panelAction->blockSignals(true);
            m_panelAction->setChecked(visible);
            m_panelAction->blockSignals(false);
        }
    });
}

void MainWindow::createStatusBar()
{
    m_positionLabel = new QLabel(QStringLiteral("Ln 1, Col 1"), this);
    m_positionLabel->setObjectName(QStringLiteral("StatusPosition"));
    m_languageLabel = new QLabel(this);
    m_languageLabel->setObjectName(QStringLiteral("StatusLanguage"));
    m_stateLabel = new QLabel(QStringLiteral("Ready"), this);
    m_stateLabel->setObjectName(QStringLiteral("StatusState"));
    m_lspLabel = new QLabel(QStringLiteral("LSP"), this);
    m_lspLabel->setObjectName(QStringLiteral("StatusLsp"));
    m_lspLabel->setProperty("running", false);
    m_lspLabel->setToolTip(QStringLiteral("Language server: not running"));

    m_problemsButton = new QToolButton(this);
    m_problemsButton->setObjectName(QStringLiteral("StatusProblems"));
    m_problemsButton->setText(QStringLiteral("Problems: 0"));
    m_problemsButton->setToolTip(QStringLiteral("Show Problems panel"));
    m_problemsButton->setAutoRaise(true);
    connect(m_problemsButton, &QToolButton::clicked, this, [this] {
        setDockVisible(m_panelDock, true);
        if (m_bottom && m_problemsPage)
            m_bottom->setCurrentWidget(m_problemsPage);
    });

    m_interpreterButton = new QToolButton(this);
    m_interpreterButton->setObjectName(QStringLiteral("InterpreterButton"));
    m_interpreterButton->setText(QStringLiteral("no interpreter"));
    m_interpreterButton->setToolTip(QStringLiteral("Click to choose a Python environment"));
    m_interpreterButton->setAutoRaise(true);
    connect(m_interpreterButton, &QToolButton::clicked, this, &MainWindow::showEnvironments);

    statusBar()->addWidget(m_positionLabel);
    statusBar()->addWidget(m_languageLabel);
    statusBar()->addWidget(m_stateLabel);
    statusBar()->addPermanentWidget(m_problemsButton);
    statusBar()->addPermanentWidget(m_lspLabel);
    statusBar()->addPermanentWidget(m_interpreterButton);

    m_statusTimer = new QTimer(this);
    m_statusTimer->setSingleShot(true);
    connect(m_statusTimer, &QTimer::timeout, this, [this] {
        m_stateLabel->setText(m_running ? QStringLiteral("Running...") : QStringLiteral("Ready"));
    });
}

int MainWindow::problemsCount() const
{
    int count = 0;
    for (auto it = m_diagnostics.constBegin(); it != m_diagnostics.constEnd(); ++it)
        count += it.value().size();
    for (const QString &line : m_toolProblems.split(QLatin1Char('\n'))) {
        const QString trimmed = line.trimmed();
        // Banner lines added by runTool/onToolFinished are not problems.
        if (trimmed.isEmpty() || trimmed.startsWith(QChar(0x25B6))
            || trimmed.startsWith(QChar(0x2713)) || trimmed.startsWith(QChar(0x2717)))
            continue;
        ++count;
    }
    return count;
}

void MainWindow::updateLspStatus()
{
    if (!m_lspLabel)
        return;
    m_lspLabel->setProperty("running", m_lspRunning);
    m_lspLabel->style()->polish(m_lspLabel);
    m_lspLabel->setToolTip(m_lspRunning
                               ? QStringLiteral("Language server: %1").arg(m_lspLanguageId)
                               : QStringLiteral("Language server: not running"));
}

void MainWindow::showStatus(const QString &text, int ms)
{
    // Status bar temporary messages overlap the permanent labels, so reuse one.
    if (!m_stateLabel)
        return;
    m_stateLabel->setText(text);
    Motion::fadeIn(m_stateLabel, motionMs(160));
    m_statusTimer->start(ms);
}

void MainWindow::createFindBar()
{
    m_findBar = new QToolBar(QStringLiteral("Find"), this);
    m_findBar->setObjectName(QStringLiteral("FindToolBar"));
    m_findBar->setMovable(false);
    addToolBar(Qt::TopToolBarArea, m_findBar);
    m_findBar->hide();

    m_findEdit = new QLineEdit(this);
    m_findEdit->setPlaceholderText(QStringLiteral("Find"));
    m_findEdit->setMinimumWidth(220);
    m_findBar->addWidget(m_findEdit);

    m_caseCheck = new QCheckBox(QStringLiteral("Aa"), this);
    m_caseCheck->setToolTip(QStringLiteral("Match case"));
    m_findBar->addWidget(m_caseCheck);

    m_wordCheck = new QCheckBox(QStringLiteral("Word"), this);
    m_wordCheck->setToolTip(QStringLiteral("Whole words only"));
    m_findBar->addWidget(m_wordCheck);

    m_findPreviousAction = m_findBar->addAction(
        Icons::get({ QStringLiteral("go-previous"), QStringLiteral("go-up") }, QStyle::SP_ArrowBack),
        QStringLiteral("Previous"));
    m_findNextAction = m_findBar->addAction(
        Icons::get({ QStringLiteral("go-next"), QStringLiteral("go-down") }, QStyle::SP_ArrowForward),
        QStringLiteral("Next"));

    m_replaceEdit = new QLineEdit(this);
    m_replaceEdit->setPlaceholderText(QStringLiteral("Replace with"));
    m_replaceEdit->setMinimumWidth(180);
    m_findBar->addWidget(m_replaceEdit);
    m_replaceAction = m_findBar->addAction(QStringLiteral("Replace"));
    m_replaceAllAction = m_findBar->addAction(QStringLiteral("Replace All"));

    QAction *closeAction = m_findBar->addAction(QStringLiteral("\u2715"));
    closeAction->setToolTip(QStringLiteral("Close (Esc)"));
    auto *escapeAction = new QAction(this);
    escapeAction->setShortcut(Qt::Key_Escape);
    escapeAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    m_findBar->addAction(escapeAction);
    connect(escapeAction, &QAction::triggered, this, [this] { m_findBar->hide(); });
    connect(closeAction, &QAction::triggered, this, [this] { m_findBar->hide(); });

    connect(m_findEdit, &QLineEdit::returnPressed, this, [this] { performFind(false); });
    connect(m_findEdit, &QLineEdit::textChanged, this, &MainWindow::updateFindBar);
    connect(m_caseCheck, &QCheckBox::toggled, this, &MainWindow::updateFindBar);
    connect(m_wordCheck, &QCheckBox::toggled, this, &MainWindow::updateFindBar);
    connect(m_findNextAction, &QAction::triggered, this, [this] { performFind(false); });
    connect(m_findPreviousAction, &QAction::triggered, this, [this] { performFind(true); });
    connect(m_replaceAction, &QAction::triggered, this, &MainWindow::replaceOne);
    connect(m_replaceAllAction, &QAction::triggered, this, &MainWindow::replaceAllOccurrences);
}

void MainWindow::createPreview()
{
    m_preview = new QTextBrowser(this);
    m_preview->setObjectName(QStringLiteral("MarkdownPreview"));
    m_preview->setReadOnly(true);
    m_preview->setOpenExternalLinks(true);
    m_preview->setPlaceholderText(
        QStringLiteral("Open a .md or .mdx file to see its rendered preview here. Edit in the "
                       "source editor — Ctrl+S saves; the preview follows as you type."));

    m_previewDock = new QDockWidget(QStringLiteral("Preview"), this);
    m_previewDock->setObjectName(QStringLiteral("MarkdownPreviewDock"));
    m_previewDock->setWidget(m_preview);
    m_previewDock->setMinimumWidth(220);
    addDockWidget(Qt::RightDockWidgetArea, m_previewDock);
    m_previewDock->hide();
    connect(m_previewDock, &QDockWidget::visibilityChanged, this, [this](bool visible) {
        if (m_previewAction && m_previewAction->isChecked() != visible)
            m_previewAction->setChecked(visible);
    });

    m_previewTimer = new QTimer(this);
    m_previewTimer->setSingleShot(true);
    m_previewTimer->setInterval(300);
    connect(m_previewTimer, &QTimer::timeout, this, &MainWindow::refreshPreview);
}

void MainWindow::createDesigner()
{
    auto *container = new QWidget(this);
    container->setObjectName(QStringLiteral("DesignerPanel"));
    m_designerLayout = new QVBoxLayout(container);
    m_designerLayout->setContentsMargins(6, 4, 6, 8);
    m_designerLayout->setSpacing(2);

    auto *scroll = new QScrollArea(this);
    scroll->setObjectName(QStringLiteral("DesignerScroll"));
    scroll->setWidget(container);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);

    m_designerDock = new QDockWidget(QStringLiteral("Designer"), this);
    m_designerDock->setObjectName(QStringLiteral("MarkdownDesignerDock"));
    m_designerDock->setWidget(scroll);
    m_designerDock->setMinimumWidth(220);
    m_designerDock->setTitleBarWidget(new QWidget(m_designerDock));
    addDockWidget(Qt::RightDockWidgetArea, m_designerDock);
    m_designerDock->hide();
    connect(m_designerDock, &QDockWidget::visibilityChanged, this, [this](bool visible) {
        if (m_designerAction && m_designerAction->isChecked() != visible) {
            m_designerAction->blockSignals(true);
            m_designerAction->setChecked(visible);
            m_designerAction->blockSignals(false);
        }
    });
}

void MainWindow::toggleDesigner(bool on)
{
    if (!m_designerDock)
        return;
    m_designerDock->setVisible(on);
    for (int index = 0; index < m_tabs->count(); ++index)
        updateBreadcrumb(m_tabs->widget(index), editorIn(m_tabs->widget(index)));
    if (on) {
        refreshDesignerPalette();
        Motion::fadeIn(m_designerDock->widget(), motionMs(160));
    }
}

void MainWindow::refreshDesignerPalette()
{
    if (!m_designerLayout)
        return;
    CodeEditor *editor = currentEditor();
    const LanguageSpec *language = currentLanguage();
    const QString signature =
        editor ? editor->fileName() + QLatin1Char('|') + (language ? language->id : QString()) : QString();
    if (signature == m_designerSignature)
        return;
    m_designerSignature = signature;

    clearLayout(m_designerLayout);
    QWidget *container = m_designerLayout->parentWidget();
    auto addHint = [this, container](const QString &text) {
        auto *hint = new QLabel(text, container);
        hint->setWordWrap(true);
        hint->setObjectName(QStringLiteral("DesignerHint"));
        m_designerLayout->addWidget(hint);
    };
    if (!editor || !language) {
        addHint(QStringLiteral("Open a Markdown or MDX file to use the designer palette."));
        m_designerLayout->addStretch(1);
        return;
    }

    const QString allowedJson =
        QString::fromUtf8(QJsonDocument(QJsonArray::fromStringList(m_allowedProjectPlugins)).toJson());
    const QJsonObject document =
        QJsonDocument::fromJson(m_plugins.palettes(m_projectRoot, allowedJson).toUtf8()).object();
    const QString extension = QFileInfo(editor->fileName()).suffix().toLower();

    QStringList categories;
    QHash<QString, QList<QJsonObject>> byCategory;
    for (const QJsonValue &paletteValue : document.value(QStringLiteral("palettes")).toArray()) {
        const QJsonObject palette = paletteValue.toObject();
        QStringList languages;
        for (const QJsonValue &value : palette.value(QStringLiteral("languages")).toArray())
            languages.append(value.toString().toLower());
        if (!languages.contains(language->id.toLower()) && !languages.contains(extension)
            && !languages.contains(QStringLiteral("*")))
            continue;
        for (const QJsonValue &itemValue : palette.value(QStringLiteral("items")).toArray()) {
            const QJsonObject item = itemValue.toObject();
            QString category = item.value(QStringLiteral("category")).toString();
            if (category.isEmpty())
                category = QStringLiteral("General");
            if (!categories.contains(category))
                categories.append(category);
            byCategory[category].append(item);
        }
    }

    if (categories.isEmpty()) {
        addHint(QStringLiteral("No designer palette for this file type yet. Install one "
                               "from Tools > Plugin Marketplace (Markdown Designer)."));
        m_designerLayout->addStretch(1);
        return;
    }

    for (const QString &category : categories) {
        auto *heading = new QLabel(category, container);
        heading->setObjectName(QStringLiteral("DesignerCategory"));
        m_designerLayout->addWidget(heading);
        auto *grid = new QGridLayout;
        grid->setContentsMargins(0, 0, 0, 0);
        grid->setSpacing(4);
        const QList<QJsonObject> items = byCategory.value(category);
        for (int i = 0; i < items.size(); ++i) {
            const QJsonObject item = items.at(i);
            auto *button = new PaletteButton(item, container);
            button->setObjectName(QStringLiteral("PaletteButton"));
            const QString iconName = item.value(QStringLiteral("icon")).toString();
            button->setIcon(Icons::get({ iconName.isEmpty() ? QStringLiteral("document-new") : iconName },
                                       QStyle::SP_FileIcon));
            button->setText(item.value(QStringLiteral("label")).toString());
            button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
            const QString templateText = item.value(QStringLiteral("template")).toString();
            button->setToolTip(templateText.section(QLatin1Char('\n'), 0, 1).trimmed());
            connect(button, &QToolButton::clicked, this, [this, item] {
                insertPaletteItemFor(currentEditor(), item, -1, -1);
            });
            grid->addWidget(button, i / 2, i % 2);
        }
        m_designerLayout->addLayout(grid);
    }
    m_designerLayout->addStretch(1);
}

void MainWindow::insertPaletteItemFor(CodeEditor *editor, const QJsonObject &item, int line, int column)
{
    if (!editor)
        return;
    const QString itemLabel = item.value(QStringLiteral("label")).toString();

    QHash<QString, QJsonObject> fieldDefs;
    for (const QJsonValue &field : item.value(QStringLiteral("fields")).toArray())
        fieldDefs.insert(field.toObject().value(QStringLiteral("name")).toString(), field.toObject());

    const QString selection =
        line < 0 ? editor->textCursor().selectedText().replace(QChar(0x2029), QLatin1Char('\n')) : QString();

    const auto promptField = [this, editor, &fieldDefs, &itemLabel](const QString &name) -> std::optional<QString> {
        const QJsonObject def = fieldDefs.value(name);
        const QString kind = def.value(QStringLiteral("kind")).toString(QStringLiteral("text"));
        QString prompt = def.value(QStringLiteral("prompt")).toString();
        if (prompt.isEmpty())
            prompt = name;
        const QString fallback = def.value(QStringLiteral("default")).toString();
        bool ok = false;
        QString value;
        if (kind == QLatin1String("number")) {
            value = QString::number(QInputDialog::getInt(
                this, itemLabel, prompt + QStringLiteral(":"), fallback.toInt(), 0, 100000, 1, &ok));
        } else if (kind == QLatin1String("file")) {
            const QString startDir = editor->fileName().isEmpty()
                ? m_projectRoot
                : QFileInfo(editor->fileName()).absolutePath();
            const QString chosen = QFileDialog::getOpenFileName(this, prompt, startDir);
            if (chosen.isEmpty())
                return std::nullopt;
            const QString base = startDir.isEmpty() ? QDir::homePath() : startDir;
            return QDir(base).relativeFilePath(chosen);
        } else {
            value = QInputDialog::getText(this, itemLabel, prompt + QStringLiteral(":"),
                                          QLineEdit::Normal, fallback, &ok);
        }
        if (!ok)
            return std::nullopt;
        return value;
    };

    QString outText;
    int firstStart = -1;
    int firstLength = 0;

    if (item.value(QStringLiteral("generator")).toString() == QLatin1String("table")) {
        const auto rows = promptField(QStringLiteral("rows"));
        const auto cols = promptField(QStringLiteral("cols"));
        if (!rows || !cols)
            return;
        const int rowCount = qBound(1, rows->toInt(), 50);
        const int colCount = qBound(1, cols->toInt(), 20);
        QStringList header;
        QStringList separator;
        for (int c = 0; c < colCount; ++c) {
            header.append(QStringLiteral("Column %1").arg(c + 1));
            separator.append(QStringLiteral("---"));
        }
        QStringList lines{ QStringLiteral("| ") + header.join(QStringLiteral(" | ")) + QStringLiteral(" |"),
                           QStringLiteral("| ") + separator.join(QStringLiteral(" | ")) + QStringLiteral(" |") };
        const QString emptyRow = QStringLiteral("|") + QString(QStringLiteral("  |")).repeated(colCount);
        for (int r = 0; r < rowCount; ++r)
            lines.append(emptyRow);
        outText = lines.join(QLatin1Char('\n')) + QLatin1Char('\n');
    } else {
        const QString templ = item.value(QStringLiteral("template")).toString();
        static const QRegularExpression tokenRe(QStringLiteral("\\{\\{([A-Za-z0-9_]+)\\}\\}"));
        int last = 0;
        auto match = tokenRe.globalMatch(templ);
        while (match.hasNext()) {
            const QRegularExpressionMatch m = match.next();
            outText += templ.mid(last, m.capturedStart() - last);
            const QString name = m.captured(1);
            QString value;
            if (name == QLatin1String("selection") && !selection.isEmpty()) {
                value = selection;
            } else {
                const auto prompted = promptField(name);
                if (!prompted)
                    return;
                value = *prompted;
            }
            if (firstStart < 0) {
                firstStart = outText.size();
                firstLength = value.size();
            }
            outText += value;
            last = m.capturedEnd();
        }
        outText += templ.mid(last);
    }

    QTextCursor cursor = editor->textCursor();
    if (line >= 0) {
        const QTextBlock block = editor->document()->findBlockByNumber(qMax(0, line));
        if (!block.isValid())
            return;
        cursor = QTextCursor(block);
        cursor.setPosition(qMin(block.position() + qMax(0, column), block.position() + block.length()));
    }
    const int insertPosition = cursor.position();
    cursor.insertText(outText);
    if (firstStart >= 0) {
        cursor.setPosition(insertPosition + firstStart);
        if (firstLength > 0)
            cursor.setPosition(insertPosition + firstStart + firstLength, QTextCursor::KeepAnchor);
    }
    editor->setTextCursor(cursor);
    editor->setFocus();
}

void MainWindow::togglePreview(bool on)
{
    if (!m_previewDock)
        return;
    m_previewDock->setVisible(on);
    // Keep every tab's Preview button in sync with the dock.
    for (int index = 0; index < m_tabs->count(); ++index) {
        QWidget *page = m_tabs->widget(index);
        updateBreadcrumb(page, editorIn(page));
    }
    if (on) {
        refreshPreview();
        Motion::fadeIn(m_preview, motionMs(160));
    }
}

void MainWindow::refreshPreview()
{
    CodeEditor *editor = currentEditor();
    if (!editor || !m_preview)
        return;
    QString source = editor->toPlainText();

    // MDX reader: QTextDocument renders CommonMark, so drop the MDX-only
    // surface (imports/exports, JSX tags, {expressions}) before rendering.
    if (const LanguageSpec *language = currentLanguage();
        language && language->id == QLatin1String("mdx")) {
        QStringList kept;
        for (const QString &line : source.split(QLatin1Char('\n'))) {
            const QString trimmed = line.trimmed();
            if (trimmed.startsWith(QLatin1String("import "))
                || trimmed.startsWith(QLatin1String("import{"))
                || trimmed.startsWith(QLatin1String("export default"))
                || trimmed.startsWith(QLatin1String("export {")))
                continue;
            kept.append(line);
        }
        source = kept.join(QLatin1Char('\n'));
        source.replace(QRegularExpression(QStringLiteral(R"(</?[A-Za-z][\w.]*[^>\n]*>)")),
                       QStringLiteral(""));
        source.replace(QRegularExpression(QStringLiteral(R"(\{[^{}]*\})")), QStringLiteral(""));
    }

    QTextDocument *document = m_preview->document();
    const QString base = editor->fileName().isEmpty()
        ? m_projectRoot
        : QFileInfo(editor->fileName()).absolutePath();
    document->setBaseUrl(QUrl::fromLocalFile(base.isEmpty() ? QDir::homePath() : base));

    // Keep the reader's place while typing in the source editor.
    auto *bar = m_preview->verticalScrollBar();
    const int savedScroll = bar ? bar->value() : 0;
    document->setMarkdown(source);
    if (bar)
        bar->setValue(savedScroll);
}

CodeEditor *MainWindow::currentEditor() const
{
    return editorIn(m_tabs->currentWidget());
}

CodeEditor *MainWindow::editorForPath(const QString &path) const
{
    const QString canonical = QFileInfo(path).canonicalFilePath();
    for (int index = 0; index < m_tabs->count(); ++index) {
        auto *editor = editorIn(m_tabs->widget(index));
        if (editor && !editor->fileName().isEmpty()
            && QFileInfo(editor->fileName()).canonicalFilePath() == canonical)
            return editor;
    }
    return nullptr;
}

CodeEditor *MainWindow::createEditor(const QString &path, const QString &text)
{
    auto *editor = new CodeEditor(Theme::editorColors(currentTheme()));
    if (const LanguageSpec *language = Languages::forFile(m_languages, path))
        editor->setLanguage(*language);
    else if (const LanguageSpec *preferred = Languages::byId(m_languages, m_projectLanguage))
        editor->setLanguage(*preferred);
    else if (const LanguageSpec *python = Languages::byId(m_languages, QStringLiteral("python")))
        editor->setLanguage(*python);
    editor->setTabWidth(m_tabWidth);
    editor->setUseSpaces(m_useSpaces);
    editor->setEditorFont(m_fontFamily, m_fontSize);
    editor->applyWordWrap(m_wordWrap);
    if (!path.isEmpty())
        editor->setFileName(path);
    editor->setPlainText(text);
    editor->document()->setModified(false);

    connect(editor, &QPlainTextEdit::modificationChanged, this, &MainWindow::updateTabTitles);
    connect(editor, &CodeEditor::fileNameChanged, this, &MainWindow::updateTabTitles);
    connect(editor, &CodeEditor::cursorMoved, this, &MainWindow::updatePositionLabel);
    connect(editor, &QPlainTextEdit::textChanged, this, [this, editor] {
        if (m_lspRunning) {
            m_syncEditor = editor;
            m_syncTimer->start();
        }
        if (m_previewTimer && m_previewDock && m_previewDock->isVisible())
            m_previewTimer->start();
    });
    connect(editor, &CodeEditor::hoverRequested, this, [this, editor](int line, int column) {
        if (line < 0) {
            m_hoverTimer->stop();
            QToolTip::hideText();
            if (m_hoverEditor == editor)
                m_hoverEditor = nullptr;
            return;
        }
        ensureLspServer();
        if (!m_lspRunning)
            return;
        m_hoverEditor = editor;
        m_hoverLine = line;
        m_hoverColumn = column;
        m_hoverTimer->start();
    });
    connect(editor, &CodeEditor::completionRequested, this, [this, editor](int line, int column) {
        m_completionEditor = editor;
        ensureLspServer();
        if (!m_lspRunning || editor->fileName().isEmpty()) {
            editor->showLocalCompletions();
            return;
        }
        m_lsp.change_file(editor->fileName(), editor->toPlainText());
        m_lsp.completion(editor->fileName(), line, column);
    });
    connect(editor, &CodeEditor::paletteDropRequested, this,
            [this, editor](const QString &itemJson, int line, int column) {
                const QJsonObject item = QJsonDocument::fromJson(itemJson.toUtf8()).object();
                if (!item.isEmpty())
                    insertPaletteItemFor(editor, item, line, column);
            });
    connect(editor, &CodeEditor::filesDropped, this,
            [this, editor](const QStringList &paths, int line, int column) {
                const QTextBlock block = editor->document()->findBlockByNumber(qMax(0, line));
                if (!block.isValid())
                    return;
                QTextCursor cursor(block);
                cursor.setPosition(qMin(block.position() + qMax(0, column),
                                        block.position() + block.length()));
                const QString base = editor->fileName().isEmpty()
                    ? m_projectRoot
                    : QFileInfo(editor->fileName()).absolutePath();
                static const QStringList imageExts = { QStringLiteral("png"), QStringLiteral("jpg"),
                                                       QStringLiteral("jpeg"), QStringLiteral("gif"),
                                                       QStringLiteral("svg"), QStringLiteral("webp"),
                                                       QStringLiteral("avif") };
                QStringList lines;
                for (const QString &path : paths) {
                    const QString relative =
                        QDir(base.isEmpty() ? QDir::homePath() : base).relativeFilePath(path);
                    const QFileInfo info(path);
                    if (imageExts.contains(info.suffix().toLower()))
                        lines.append(QStringLiteral("![%1](%2)").arg(info.baseName(), relative));
                    else
                        lines.append(QStringLiteral("[%1](%2)").arg(info.fileName(), relative));
                }
                cursor.insertText(lines.join(QLatin1Char('\n')));
                editor->setTextCursor(cursor);
                editor->setFocus();
            });

    auto *page = new QWidget(m_tabs);
    page->setObjectName(QStringLiteral("EditorPage"));
    auto *pageLayout = new QVBoxLayout(page);
    pageLayout->setContentsMargins(0, 0, 0, 0);
    pageLayout->setSpacing(0);
    auto *breadcrumbBar = new QWidget(page);
    breadcrumbBar->setObjectName(QStringLiteral("BreadcrumbBar"));
    breadcrumbBar->setFixedHeight(24);
    auto *breadcrumbLayout = new QHBoxLayout(breadcrumbBar);
    breadcrumbLayout->setContentsMargins(0, 0, 0, 0);
    auto *breadcrumbLabel = new QLabel(breadcrumbBar);
    breadcrumbLabel->setObjectName(QStringLiteral("BreadcrumbLabel"));
    breadcrumbLayout->addWidget(breadcrumbLabel);
    breadcrumbLayout->addStretch(1);

    auto *previewButton = new QToolButton(breadcrumbBar);
    previewButton->setObjectName(QStringLiteral("MarkdownPreviewButton"));
    previewButton->setIcon(Icons::get({ QStringLiteral("eye-open"), QStringLiteral("view-preview"),
                                        QStringLiteral("document-preview") },
                                       QStyle::SP_FileDialogDetailedView));
    previewButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    previewButton->setText(QStringLiteral("Preview"));
    previewButton->setToolTip(QStringLiteral("Toggle rendered Markdown/MDX preview (Ctrl+Shift+V)"));
    previewButton->setCursor(Qt::PointingHandCursor);
    previewButton->setCheckable(true);
    previewButton->setVisible(isMarkdownPath(editor->fileName()));
    connect(previewButton, &QToolButton::clicked, this,
            [this](bool on) { togglePreview(on); });
    breadcrumbLayout->addWidget(previewButton);

    auto *designerButton = new QToolButton(breadcrumbBar);
    designerButton->setObjectName(QStringLiteral("MarkdownDesignerButton"));
    designerButton->setIcon(Icons::get({ QStringLiteral("edit-design") },
                                       QStyle::SP_FileDialogDetailedView));
    designerButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    designerButton->setText(QStringLiteral("Design"));
    designerButton->setToolTip(QStringLiteral("Toggle Markdown designer palette (Ctrl+Alt+D)"));
    designerButton->setCursor(Qt::PointingHandCursor);
    designerButton->setCheckable(true);
    designerButton->setVisible(isMarkdownPath(editor->fileName()));
    connect(designerButton, &QToolButton::clicked, this,
            [this](bool on) { toggleDesigner(on); });
    breadcrumbLayout->addWidget(designerButton);

    pageLayout->addWidget(breadcrumbBar);
    pageLayout->addWidget(editor, 1);

    const int index = m_tabs->addTab(page, editor->displayName());
    m_tabs->setCurrentIndex(index);
    ensureLspServer();
    editor->setFocus();
    updateTabTitles();
    updateWindowTitle();
    return editor;
}

void MainWindow::updateTabTitles()
{
    for (int index = 0; index < m_tabs->count(); ++index) {
        QWidget *page = m_tabs->widget(index);
        auto *editor = editorIn(page);
        if (!editor)
            continue;
        const bool modified = editor->document()->isModified();
        m_tabs->setTabText(index, editor->displayName() + (modified ? QStringLiteral(" *") : QString()));
        m_tabs->setTabIcon(index, Icons::fileType(editor->fileName()));
        m_tabs->setTabToolTip(index, editor->fileName().isEmpty()
                                         ? QStringLiteral("Unsaved file")
                                         : displayPath(editor->fileName()));
        updateBreadcrumb(page, editor);
    }
}

void MainWindow::updateBreadcrumb(QWidget *page, CodeEditor *editor)
{
    if (!editor)
        return;
    if (auto *button = page ? page->findChild<QToolButton *>(QStringLiteral("MarkdownPreviewButton"))
                             : nullptr) {
        button->setVisible(isMarkdownPath(editor->fileName()));
        button->setChecked(m_previewDock && m_previewDock->isVisible());
    }
    if (auto *button = page ? page->findChild<QToolButton *>(QStringLiteral("MarkdownDesignerButton"))
                             : nullptr) {
        button->setVisible(isMarkdownPath(editor->fileName()));
        button->setChecked(m_designerDock && m_designerDock->isVisible());
    }
    auto *label = page ? page->findChild<QLabel *>(QStringLiteral("BreadcrumbLabel")) : nullptr;
    if (!label)
        return;
    const QString path = editor->fileName();
    if (path.isEmpty()) {
        label->setText(QStringLiteral("Untitled"));
        return;
    }
    QString shown = path;
    if (!m_projectRoot.isEmpty() && path.startsWith(m_projectRoot + QLatin1Char('/')))
        shown = QDir(m_projectRoot).relativeFilePath(path);
    label->setText(shown.split(QLatin1Char('/')).join(QStringLiteral(" \u203A ")));
    label->setToolTip(displayPath(path));
}

void MainWindow::updateWindowTitle()
{
    CodeEditor *editor = currentEditor();
    const QString name = editor ? editor->displayName() : QStringLiteral("Fast IDE");
    QString title = QStringLiteral("%1 \u2014 Fast IDE").arg(name);
    if (!m_projectRoot.isEmpty())
        title += QStringLiteral(" [%1]").arg(QFileInfo(m_projectRoot).fileName());
    setWindowTitle(title);
}

void MainWindow::updatePositionLabel(int line, int column)
{
    if (m_positionLabel)
        m_positionLabel->setText(QStringLiteral("Ln %1, Col %2").arg(line).arg(column));
}

void MainWindow::updateInterpreterLabel()
{
    if (!m_interpreterButton)
        return;
    const QString interpreter = activeInterpreter();
    m_interpreterButton->setText(interpreter.isEmpty() ? QStringLiteral("no interpreter")
                                                      : QFileInfo(interpreter).fileName());
    m_interpreterButton->setToolTip(interpreter.isEmpty()
                                        ? QStringLiteral("Click to choose a Python environment")
                                        : interpreter);
}

QStringList MainWindow::knownInterpreters() const
{
    return m_environment.detect(m_projectRoot).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
}

QString MainWindow::activeInterpreter() const
{
    if (!m_interpreter.isEmpty())
        return m_interpreter;
    const QStringList list = knownInterpreters();
    return list.isEmpty() ? QStringLiteral("python3") : list.first();
}

QString MainWindow::projectCwd() const
{
    if (!m_projectRoot.isEmpty())
        return m_projectRoot;
    if (CodeEditor *editor = currentEditor()) {
        if (!editor->fileName().isEmpty())
            return QFileInfo(editor->fileName()).absolutePath();
    }
    return QDir::homePath();
}

void MainWindow::newFile() { createEditor(); }

void MainWindow::openFileDialog()
{
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("Open File"), projectCwd(),
        QStringLiteral("Python Files (*.py);;All Files (*)"));
    if (!path.isEmpty())
        openFile(path);
}

bool MainWindow::openFile(const QString &path)
{
    if (auto *existing = editorForPath(path)) {
        m_tabs->setCurrentWidget(existing->parentWidget());
        return true;
    }
    if (!m_workspace.path_exists(path)) {
        QMessageBox::warning(this, QStringLiteral("Open File"),
                             QStringLiteral("Cannot open %1").arg(displayPath(path)));
        return false;
    }
    const QString text = m_workspace.read_file(path);
    createEditor(path, text);
    return true;
}

void MainWindow::openProjectDialog()
{
    const QString directory =
        QFileDialog::getExistingDirectory(this, QStringLiteral("Open Folder"), projectCwd());
    if (!directory.isEmpty())
        setProject(directory);
}

void MainWindow::setProject(const QString &root)
{
    m_projectRoot = QDir::cleanPath(root);
    m_fsModel->setRootPath(m_projectRoot);
    m_tree->setRootIndex(m_fsModel->index(m_projectRoot));
    if (m_explorerTitle)
        m_explorerTitle->setText(QFileInfo(m_projectRoot).fileName().toUpper());
    addRecentProject(m_projectRoot);

    const QString remembered = m_projectInterpreters.value(m_projectRoot);
    if (!remembered.isEmpty())
        m_interpreter = remembered;

    loadProjectConfig();
    refreshLanguages();
    refreshThemes();
    applyTheme();
    updateInterpreterLabel();
    updateWindowTitle();
    showStatus(QStringLiteral("Project: %1").arg(displayPath(m_projectRoot)), 4000);
}

void MainWindow::addRecentProject(const QString &root)
{
    m_recentProjects.removeAll(root);
    m_recentProjects.prepend(root);
    while (m_recentProjects.size() > 12)
        m_recentProjects.removeLast();
    updateRecentMenu();
    saveSettings();
}

void MainWindow::updateRecentMenu()
{
    m_recentMenu->clear();
    for (const QString &path : m_recentProjects) {
        QAction *action = m_recentMenu->addAction(Icons::fileType(path), displayPath(path));
        connect(action, &QAction::triggered, this, [this, path] { setProject(path); });
    }
    if (m_recentProjects.isEmpty()) {
        QAction *empty = m_recentMenu->addAction(QStringLiteral("No recent projects"));
        empty->setEnabled(false);
    }
}

void MainWindow::saveCurrent()
{
    CodeEditor *editor = currentEditor();
    if (!editor)
        return;
    if (editor->fileName().isEmpty()) {
        saveCurrentAs();
        return;
    }
    saveEditor(editor, editor->fileName());
}

bool MainWindow::saveCurrentAs()
{
    CodeEditor *editor = currentEditor();
    if (!editor)
        return false;
    QString suggested = editor->fileName();
    if (suggested.isEmpty())
        suggested = projectCwd() + QStringLiteral("/") + editor->displayName();
    const QString path = QFileDialog::getSaveFileName(
        this, QStringLiteral("Save File"), suggested,
        QStringLiteral("Python Files (*.py);;All Files (*)"));
    if (path.isEmpty())
        return false;
    return saveEditor(editor, path);
}

bool MainWindow::saveEditor(CodeEditor *editor, const QString &path)
{
    const QString error = m_workspace.write_file(path, editor->toPlainText());
    if (!error.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("Save File"), error);
        return false;
    }
    editor->setFileName(path);
    if (const LanguageSpec *language = Languages::forFile(m_languages, path))
        editor->setLanguage(*language);
    editor->document()->setModified(false);
    updateTabTitles();
    updateWindowTitle();
    showStatus(QStringLiteral("Saved %1").arg(displayPath(path)), 3000);
    return true;
}

bool MainWindow::maybeClose(CodeEditor *editor)
{
    if (!editor->document()->isModified())
        return true;
    m_tabs->setCurrentWidget(editor->parentWidget());
    const auto reply = QMessageBox::question(
        this, QStringLiteral("Unsaved Changes"),
        QStringLiteral("%1 has unsaved changes. Save before closing?").arg(editor->displayName()),
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
    if (reply == QMessageBox::Cancel)
        return false;
    if (reply == QMessageBox::Save) {
        if (editor->fileName().isEmpty())
            return saveCurrentAs() && !editor->document()->isModified();
        return saveEditor(editor, editor->fileName());
    }
    return true;
}

void MainWindow::closeTab(int index)
{
    auto *editor = editorIn(m_tabs->widget(index));
    if (!editor)
        return;
    if (!maybeClose(editor))
        return;
    if (m_lspRunning && !editor->fileName().isEmpty()) {
        m_lsp.close_file(editor->fileName());
        m_lspOpenDocs.remove(editor->fileName());
    }
    if (m_diagnostics.remove(editor->fileName()) > 0)
        renderProblems();
    QWidget *page = m_tabs->widget(index);
    m_tabs->removeTab(index);
    page->deleteLater(); // editor is a child of the page
    if (m_tabs->count() == 0)
        updateWindowTitle();
}

bool MainWindow::closeAll()
{
    while (m_tabs->count() > 0) {
        auto *editor = editorIn(m_tabs->widget(0));
        if (!editor)
            break;
        if (!maybeClose(editor))
            return false;
        QWidget *page = m_tabs->widget(0);
        m_tabs->removeTab(0);
        page->deleteLater();
    }
    return true;
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (!closeAll()) {
        event->ignore();
        return;
    }
    QSettings windowState(QStringLiteral("fast-ide"), QStringLiteral("fast-ide"));
    windowState.setValue(QStringLiteral("geometry"), saveGeometry());
    windowState.setValue(QStringLiteral("windowState"), saveState());
    saveSettings();
    event->accept();
}

void MainWindow::appendOutput(const QString &text, bool error)
{
    QTextCursor cursor(m_output->document());
    cursor.movePosition(QTextCursor::End);
    QTextCharFormat format;
    format.setForeground(QColor(error ? (m_dark ? QStringLiteral("#f48771") : QStringLiteral("#b00020"))
                                      : (m_dark ? QStringLiteral("#d4d4d4") : QStringLiteral("#1f1f1f"))));
    cursor.insertText(text, format);
    m_output->verticalScrollBar()->setValue(m_output->verticalScrollBar()->maximum());
}

void MainWindow::clearOutput() { m_output->clear(); }

void MainWindow::setRunning(bool running)
{
    m_running = running;
    m_runAction->setEnabled(!running);
    m_stopAction->setEnabled(running);
    if (m_stateLabel)
        m_stateLabel->setText(running ? QStringLiteral("Running...") : QStringLiteral("Ready"));
}

void MainWindow::runFile()
{
    CodeEditor *editor = currentEditor();
    if (!editor)
        return;
    const LanguageSpec *language = currentLanguage();
    if (language && language->id != QLatin1String("python")) {
        buildFile(true);
        return;
    }
    if (editor->document()->isModified() || editor->fileName().isEmpty()) {
        if (editor->fileName().isEmpty()) {
            if (!saveCurrentAs())
                return;
        } else if (!saveEditor(editor, editor->fileName())) {
            return;
        }
    }
    const QString path = editor->fileName();
    if (path.isEmpty())
        return;

    const QString interpreter = activeInterpreter();
    if (interpreter.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("Run"),
                             QStringLiteral("No Python interpreter selected."));
        return;
    }
    const QString runArguments = effectiveRunArguments();
    const QStringList arguments = QProcess::splitCommand(runArguments);
    m_bottom->setCurrentWidget(m_outputPage);
    appendOutput(QStringLiteral("\u25B6 %1 %2 %3\n").arg(interpreter, displayPath(path), runArguments),
                 false);
    m_runner.run(interpreter, path, arguments.join(QLatin1Char('\n')), projectCwd());
    setRunning(true);
}

void MainWindow::runSelection()
{
    CodeEditor *editor = currentEditor();
    if (!editor)
        return;
    const QString code = editor->textCursor().selectedText().replace(QChar(0x2029), QLatin1Char('\n'));
    if (code.trimmed().isEmpty()) {
        showStatus(QStringLiteral("Select some code to run it"), 3000);
        return;
    }
    if (!isPythonContext()) {
        showStatus(QStringLiteral("Run Selection works with Python files"), 3000);
        return;
    }
    m_bottom->setCurrentWidget(m_outputPage);
    appendOutput(QStringLiteral("\u25B6 running selection\n"), false);
    m_runner.run_snippet(activeInterpreter(), code, projectCwd());
    setRunning(true);
}

void MainWindow::runWithArguments()
{
    bool ok = false;
    const QString arguments = QInputDialog::getText(this, QStringLiteral("Run with Arguments"),
                                                    QStringLiteral("Arguments:"), QLineEdit::Normal,
                                                    m_runArguments, &ok);
    if (!ok)
        return;
    m_runArguments = arguments;
    if (!m_projectRoot.isEmpty()) {
        m_projectRunArguments = arguments;
        saveProjectConfig();
    }
    runFile();
}

void MainWindow::stopProgram()
{
    m_runner.stop();
    appendOutput(QStringLiteral("\n[stopped by user]\n"), true);
    setRunning(false);
}

bool MainWindow::isPythonContext() const
{
    const LanguageSpec *language = currentLanguage();
    return !language || language->id == QLatin1String("python");
}

void MainWindow::startTerminal() { startTerminalIn(projectCwd()); }

void MainWindow::startTerminalIn(const QString &directory)
{
    if (m_terminalIsPython) {
        m_runner.console_stop();
    }
    m_terminalIsPython = false;
    m_consolePrompt->setText(QStringLiteral("$"));
    m_consoleInput->setPlaceholderText(QStringLiteral("Shell command, Enter to run"));
    m_console->clear();
    m_console->appendPlainText(QStringLiteral("Shell in %1\n").arg(displayPath(directory)));
    m_terminalStartAction->setEnabled(false);
    m_terminalStopAction->setEnabled(true);
    m_consoleStartAction->setEnabled(isPythonContext());
    m_consoleStopAction->setEnabled(false);
    m_bottom->setCurrentWidget(m_consolePage);
    m_runner.terminal_start(directory);
    m_consoleInput->setFocus();
}

void MainWindow::startConsole()
{
    if (!isPythonContext()) {
        showStatus(QStringLiteral("Python console is only for Python files. Use Terminal (Ctrl+`) instead."),
                   4000);
        return;
    }
    if (activeInterpreter().isEmpty()) {
        showStatus(QStringLiteral("No Python interpreter selected"), 3000);
        return;
    }
    m_terminalIsPython = true;
    m_consolePrompt->setText(QStringLiteral(">>>"));
    m_consoleInput->setPlaceholderText(QStringLiteral("Python statement, Enter to send"));
    m_console->clear();
    m_consoleStartAction->setEnabled(false);
    m_consoleStopAction->setEnabled(true);
    m_terminalStartAction->setEnabled(false);
    m_terminalStopAction->setEnabled(false);
    m_bottom->setCurrentWidget(m_consolePage);
    m_runner.console_start(activeInterpreter(), projectCwd());
    m_consoleInput->setFocus();
}

void MainWindow::stopConsole()
{
    m_runner.console_stop();
    m_terminalStartAction->setEnabled(true);
    m_terminalStopAction->setEnabled(false);
    m_consoleStartAction->setEnabled(isPythonContext());
    m_consoleStopAction->setEnabled(false);
}

void MainWindow::sendConsoleLine()
{
    const QString line = m_consoleInput->text();
    m_consoleInput->clear();
    if (line.isEmpty())
        return;
    // Echo what was typed; piped shells and REPLs do not echo stdin.
    m_console->appendPlainText(m_terminalIsPython ? QStringLiteral(">>> ") + line
                                                  : QStringLiteral("$ ") + line);
    m_runner.console_input(line);
}

void MainWindow::updateLanguageActions()
{
    const bool python = isPythonContext();
    if (m_runSelectionAction)
        m_runSelectionAction->setEnabled(python);
    if (m_lintAction)
        m_lintAction->setEnabled(python);
    if (m_formatAction)
        m_formatAction->setEnabled(python);
    if (m_typeCheckAction)
        m_typeCheckAction->setEnabled(python);
    if (m_consoleStartAction && !m_terminalIsPython)
        m_consoleStartAction->setEnabled(python);
    if (m_interpreterButton)
        m_interpreterButton->setVisible(python);
    if (m_languageLabel) {
        const LanguageSpec *language = currentLanguage();
        m_languageLabel->setText(language ? language->name : QString());
    }
    ensureLspServer();
}

void MainWindow::showEnvironments()
{
    EnvDialog dialog(knownInterpreters(), m_projectRoot, activeInterpreter(), this);
    dialog.setAttribute(Qt::WA_DeleteOnClose, false);
    m_envDialog = &dialog;
    connect(&dialog, &EnvDialog::venvRequested, this, [this, &dialog](const QString &base, const QString &target) {
        dialog.appendLog(QStringLiteral("Creating %1 ...").arg(target));
        m_environment.create_venv(base, target);
    });
    connect(&dialog, &EnvDialog::installRequested, this,
            [this, &dialog](const QString &interpreter, const QString &spec) {
                dialog.appendLog(QStringLiteral("%1 -m pip install %2 ...").arg(interpreter, spec));
                m_environment.install_packages(interpreter, spec);
            });
    const int result = dialog.exec();
    m_envDialog = nullptr;
    if (result == QDialog::Accepted) {
        m_interpreter = dialog.selectedInterpreter();
        if (!m_projectRoot.isEmpty())
            m_projectInterpreters.insert(m_projectRoot, m_interpreter);
        updateInterpreterLabel();
        saveSettings();
    }
}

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


void MainWindow::focusFind(bool replace)
{
    if (!m_findBar->isVisible()) {
        m_findBar->show();
        Motion::fadeIn(m_findBar, motionMs(160));
    }
    if (replace)
        m_replaceEdit->setFocus();
    else
        m_findEdit->setFocus();
    m_findEdit->selectAll();
    updateFindBar();
}

void MainWindow::updateFindBar()
{
    if (auto *editor = currentEditor())
        editor->setSearchHighlight(m_findEdit->text(), m_caseCheck->isChecked());
}

void MainWindow::performFind(bool backwards)
{
    if (!m_findBar->isVisible())
        focusFind(false);
    CodeEditor *editor = currentEditor();
    if (!editor || m_findEdit->text().isEmpty())
        return;
    editor->findNext(m_findEdit->text(), backwards, m_caseCheck->isChecked(), m_wordCheck->isChecked());
}

void MainWindow::replaceOne()
{
    if (CodeEditor *editor = currentEditor()) {
        editor->replaceCurrent(m_findEdit->text(), m_replaceEdit->text(), m_caseCheck->isChecked(),
                               m_wordCheck->isChecked());
    }
}

void MainWindow::replaceAllOccurrences()
{
    if (CodeEditor *editor = currentEditor()) {
        const int count = editor->replaceAll(m_findEdit->text(), m_replaceEdit->text(),
                                             m_caseCheck->isChecked(), m_wordCheck->isChecked());
        showStatus(QStringLiteral("Replaced %1 occurrence(s)").arg(count), 3000);
    }
}

void MainWindow::goToLineDialog()
{
    CodeEditor *editor = currentEditor();
    if (!editor)
        return;
    bool ok = false;
    const int line = QInputDialog::getInt(this, QStringLiteral("Go to Line"),
                                          QStringLiteral("Line number:"), 1, 1,
                                          qMax(1, editor->blockCount()), 1, &ok);
    if (ok)
        editor->goToLine(line);
}

void MainWindow::findInProject()
{
    if (m_projectRoot.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("Find in Files"),
                                 QStringLiteral("Open a project folder first."));
        return;
    }
    bool ok = false;
    const QString needle = QInputDialog::getText(this, QStringLiteral("Find in Files"),
                                                 QStringLiteral("Search for:"), QLineEdit::Normal,
                                                 m_findEdit->text(), &ok);
    if (!ok || needle.trimmed().isEmpty())
        return;
    const QString results = m_workspace.search(m_projectRoot, needle, false);
    m_toolProblems = results.isEmpty() ? QStringLiteral("No matches for \"%1\"").arg(needle) : results;
    renderProblems();
    m_bottom->setCurrentWidget(m_problemsPage);
    showStatus(QStringLiteral("Search finished"), 3000);
}

void MainWindow::lintWithRuff()
{
    CodeEditor *editor = currentEditor();
    if (!editor || editor->fileName().isEmpty()) {
        showStatus(QStringLiteral("Save the file before linting"), 3000);
        return;
    }
    const QString ruff = QStandardPaths::findExecutable(QStringLiteral("ruff"));
    if (ruff.isEmpty()) {
        m_toolProblems = QStringLiteral(
                               "ruff is not installed.\n\nInstall it with:\n  pacman -S ruff\n  or: %1 -m pip install ruff")
                               .arg(activeInterpreter());
        renderProblems();
        m_bottom->setCurrentWidget(m_problemsPage);
        return;
    }
    if (editor->document()->isModified())
        saveEditor(editor, editor->fileName());
    runTool(ruff, { QStringLiteral("check"),
                    QStringLiteral("--output-format=concise"),
                    editor->fileName() },
            ToolPurpose::Lint);
}

void MainWindow::formatWithRuff()
{
    CodeEditor *editor = currentEditor();
    if (!editor || editor->fileName().isEmpty()) {
        showStatus(QStringLiteral("Save the file before formatting"), 3000);
        return;
    }
    const QString ruff = QStandardPaths::findExecutable(QStringLiteral("ruff"));
    if (ruff.isEmpty()) {
        m_toolProblems = QStringLiteral("ruff is not installed.\n\nInstall it with: pacman -S ruff");
        renderProblems();
        m_bottom->setCurrentWidget(m_problemsPage);
        return;
    }
    if (editor->document()->isModified() && !saveEditor(editor, editor->fileName()))
        return;
    m_pendingFormatPath = editor->fileName();
    runTool(ruff, { QStringLiteral("format"), editor->fileName() }, ToolPurpose::Format);
}

void MainWindow::typeCheckWithPyright()
{
    CodeEditor *editor = currentEditor();
    if (!editor || editor->fileName().isEmpty()) {
        showStatus(QStringLiteral("Save the file before type checking"), 3000);
        return;
    }
    QString pyright = QStandardPaths::findExecutable(QStringLiteral("pyright"));
    if (pyright.isEmpty())
        pyright = QStandardPaths::findExecutable(QStringLiteral("basedpyright"));
    if (pyright.isEmpty()) {
        m_toolProblems = QStringLiteral(
            "pyright is not installed.\n\nInstall it with:\n  pacman -S pyright\n  or: npm i -g pyright");
        renderProblems();
        m_bottom->setCurrentWidget(m_problemsPage);
        return;
    }
    if (editor->document()->isModified())
        saveEditor(editor, editor->fileName());
    runTool(pyright, { editor->fileName() }, ToolPurpose::TypeCheck);
}

void MainWindow::runTool(const QString &program, const QStringList &arguments, ToolPurpose purpose)
{
    m_toolPurpose = purpose;
    m_toolProblems = QStringLiteral("\u25B6 %1 %2\n\n").arg(displayPath(program), arguments.join(QLatin1Char(' ')));
    renderProblems();
    m_bottom->setCurrentWidget(m_problemsPage);
    m_tools.run(program, arguments.join(QLatin1Char('\n')), projectCwd());
}

void MainWindow::onToolFinished(int code)
{
    m_toolProblems += code == 0 ? QStringLiteral("\n\u2713 done\n")
                                : QStringLiteral("\n\u2717 finished with code %1\n").arg(code);
    renderProblems();
    if (m_toolPurpose == ToolPurpose::Format && !m_pendingFormatPath.isEmpty()) {
        if (CodeEditor *editor = editorForPath(m_pendingFormatPath)) {
            if (!editor->document()->isModified())
                editor->setPlainText(m_workspace.read_file(m_pendingFormatPath));
        }
        m_pendingFormatPath.clear();
    }
    m_toolPurpose = ToolPurpose::None;
}


QString MainWindow::lspServerFor(const LanguageSpec &language) const
{
    QStringList overrides = m_languageOverrides.value(language.id);
    if (m_projectLanguages.contains(language.id))
        overrides = m_projectLanguages.value(language.id);
    const QString command = overrides.value(2);
    if (!command.isEmpty())
        return command;
    const QString installed = installedLspBinary(language.id);
    return installed.isEmpty() ? Languages::defaultLspServer(language.id) : installed;
}

void MainWindow::stopLspServer()
{
    if (!m_lspRunning)
        return;
    m_lsp.stop();
    m_lspRunning = false;
    m_lspLanguageId.clear();
    m_lspOpenDocs.clear();
    updateLspStatus();
}

void MainWindow::ensureLspServer()
{
    if (!m_tabs)
        return;
    CodeEditor *editor = currentEditor();
    if (!editor)
        return;
    const LanguageSpec *language = Languages::forFile(m_languages, editor->fileName());
    if (!language && !m_projectLanguage.isEmpty())
        language = Languages::byId(m_languages, m_projectLanguage);
    if (!language) {
        stopLspServer();
        return;
    }
    const QString command = lspServerFor(*language);
    if (command.isEmpty()) {
        stopLspServer();
        return;
    }

    auto openMatchingDocs = [this, language] {
        for (int index = 0; index < m_tabs->count(); ++index) {
            auto *tab = editorIn(m_tabs->widget(index));
            if (!tab || tab->fileName().isEmpty())
                continue;
            const LanguageSpec *tabLanguage = Languages::forFile(m_languages, tab->fileName());
            if (!tabLanguage || tabLanguage->id != language->id)
                continue;
            if (m_lspOpenDocs.contains(tab->fileName()))
                continue;
            m_lsp.open_file(tab->fileName(), tab->toPlainText());
            m_lspOpenDocs.insert(tab->fileName());
        }
    };

    if (m_lspRunning && m_lspLanguageId == language->id) {
        openMatchingDocs();
        return;
    }

    const QString program = command.split(QLatin1Char(' '), Qt::SkipEmptyParts).value(0);
    // Installed servers are absolute paths; findExecutable only searches PATH
    // for bare names, so check absolute/relative paths explicitly first.
    const bool found = QFileInfo(program).isExecutable()
                       || !QStandardPaths::findExecutable(program).isEmpty();
    if (program.isEmpty() || !found) {
        const bool isDefault = command == Languages::defaultLspServer(language->id);
        if (isDefault && !m_lspInstallAttempted.contains(language->id)) {
            m_lspInstallAttempted.insert(language->id);
            showStatus(QStringLiteral("Installing %1 LSP server into your user space (see Output)...")
                           .arg(program),
                       6000);
            installLspServer(language->id);
        } else if (!isDefault && !m_lspUnavailable.contains(command)) {
            m_lspUnavailable.insert(command);
            showStatus(QStringLiteral("LSP server not found: %1 (install it, or set one in Settings > Build & Run)")
                           .arg(program),
                       5000);
        }
        stopLspServer();
        return;
    }

    stopLspServer();
    const QString root = m_projectRoot.isEmpty() ? QFileInfo(editor->fileName()).absolutePath()
                                                 : m_projectRoot;
    m_lsp.start(command, root);
    m_lspRunning = true;
    m_lspLanguageId = language->id;
    updateLspStatus();
    openMatchingDocs();
    showStatus(QStringLiteral("LSP: %1").arg(program), 3000);
}

void MainWindow::renderProblems()
{
    if (!m_problems)
        return;
    QString text = m_toolProblems;
    bool any = false;
    for (auto it = m_diagnostics.constBegin(); it != m_diagnostics.constEnd(); ++it)
        any = any || !it.value().isEmpty();
    if (any) {
        if (!text.isEmpty() && !text.endsWith(QLatin1Char('\n')))
            text += QLatin1Char('\n');
        text += QStringLiteral("\n--- LSP diagnostics ---\n");
        QStringList paths = m_diagnostics.keys();
        paths.sort();
        for (const QString &path : paths) {
            for (const LspDiagnostic &diagnostic : m_diagnostics.value(path)) {
                text += QStringLiteral("%1:%2:%3: %4: %5\n")
                            .arg(displayPath(path))
                            .arg(diagnostic.startLine + 1)
                            .arg(diagnostic.startColumn + 1)
                            .arg(severityWord(diagnostic.severity), diagnostic.message);
            }
        }
    }
    m_problems->setPlainText(text);
    m_problems->moveCursor(QTextCursor::End);

    const int count = problemsCount();
    if (m_bottom && m_problemsPage) {
        const int index = m_bottom->indexOf(m_problemsPage);
        if (index >= 0)
            m_bottom->setTabText(index, count > 0 ? QStringLiteral("Problems (%1)").arg(count)
                                                 : QStringLiteral("Problems"));
    }
    if (m_problemsButton)
        m_problemsButton->setText(QStringLiteral("Problems: %1").arg(count));
}

void MainWindow::onLspDiagnostics(const QString &path, const QString &json)
{
    QList<LspDiagnostic> diagnostics;
    const QJsonArray items = QJsonDocument::fromJson(json.toUtf8()).array();
    for (const QJsonValue &item : items) {
        const QJsonObject object = item.toObject();
        const QJsonObject range = object.value(QStringLiteral("range")).toObject();
        const QJsonObject start = range.value(QStringLiteral("start")).toObject();
        const QJsonObject end = range.value(QStringLiteral("end")).toObject();
        LspDiagnostic diagnostic;
        diagnostic.startLine = start.value(QStringLiteral("line")).toInt();
        diagnostic.startColumn = start.value(QStringLiteral("character")).toInt();
        diagnostic.endLine = end.value(QStringLiteral("line")).toInt(diagnostic.startLine);
        diagnostic.endColumn = end.value(QStringLiteral("character")).toInt(diagnostic.startColumn);
        diagnostic.severity = object.value(QStringLiteral("severity")).toInt(1);
        diagnostic.message = object.value(QStringLiteral("message")).toString();
        diagnostics.append(diagnostic);
    }
    if (diagnostics.isEmpty())
        m_diagnostics.remove(path);
    else
        m_diagnostics.insert(path, diagnostics);
    if (CodeEditor *editor = editorForPath(path))
        editor->setDiagnostics(diagnostics);
    renderProblems();
}

void MainWindow::onDefinitionResult(const QString &json)
{
    const QList<LspLocation> locations = parseLspLocations(json);
    if (locations.isEmpty()) {
        showStatus(QStringLiteral("No definition found"), 3000);
        return;
    }
    const LspLocation &location = locations.first();
    if (location.path.isEmpty())
        return;
    CodeEditor *current = currentEditor();
    if (!current || QFileInfo(current->fileName()).canonicalFilePath()
                        != QFileInfo(location.path).canonicalFilePath())
        openFile(location.path);
    if (CodeEditor *editor = editorForPath(location.path))
        editor->goToPosition(location.line, location.column);
}

void MainWindow::onReferencesResult(const QString &json)
{
    const QList<LspLocation> locations = parseLspLocations(json);
    if (locations.isEmpty()) {
        showStatus(QStringLiteral("No references found"), 3000);
        return;
    }
    QString text = QStringLiteral("References (%1)\n").arg(locations.size());
    for (const LspLocation &location : locations) {
        text += QStringLiteral("%1:%2:%3\n")
                    .arg(displayPath(location.path))
                    .arg(location.line + 1)
                    .arg(location.column + 1);
    }
    m_toolProblems = text;
    renderProblems();
    m_bottom->setCurrentWidget(m_problemsPage);
    showStatus(QStringLiteral("%1 reference(s)").arg(locations.size()), 3000);
}

void MainWindow::onHoverResult(const QString &json)
{
    const QJsonObject root = QJsonDocument::fromJson(json.toUtf8()).object();
    const QString text =
        stripMarkdownFences(hoverTextOf(root.value(QStringLiteral("contents"))));
    if (text.isEmpty() || !m_hoverEditor)
        return;
    QToolTip::showText(QCursor::pos(), text, m_hoverEditor.data(), QRect(), 8000);
}

void MainWindow::onCompletionResult(const QString &json)
{
    CodeEditor *editor = m_completionEditor.data();
    if (!editor)
        return;
    const QJsonDocument document = QJsonDocument::fromJson(json.toUtf8());
    const QJsonArray items = document.isArray() ? document.array()
                                                : document.object().value(QStringLiteral("items")).toArray();
    QList<CompletionCandidate> candidates;
    for (const QJsonValue &value : items) {
        const QJsonObject item = value.toObject();
        const QString label = item.value(QStringLiteral("label")).toString();
        if (label.isEmpty())
            continue;
        CompletionCandidate candidate;
        candidate.label = label;
        candidate.detail = item.value(QStringLiteral("detail")).toString();
        // snippetSupport is false in our capabilities; still, never insert raw
        // snippet syntax if a server sends it anyway.
        if (item.value(QStringLiteral("insertTextFormat")).toInt() != 2) {
            candidate.insertText = item.value(QStringLiteral("insertText")).toString();
            if (candidate.insertText.isEmpty())
                candidate.insertText = item.value(QStringLiteral("textEdit"))
                                           .toObject().value(QStringLiteral("newText")).toString();
        }
        candidates.append(candidate);
    }
    if (candidates.isEmpty())
        editor->showLocalCompletions();
    else
        editor->showExternalCompletions(candidates);
}

void MainWindow::rebuildMacroMenus()
{
    if (!m_macroPlayMenu || !m_macroDeleteMenu)
        return;
    QStringList names = m_macros.keys();
    names.sort(Qt::CaseInsensitive);
    for (QMenu *menu : { m_macroPlayMenu, m_macroDeleteMenu }) {
        while (!menu->actions().isEmpty()) {
            QAction *action = menu->actions().first();
            menu->removeAction(action);
            delete action;
        }
        if (names.isEmpty()) {
            auto *none = new QAction(QStringLiteral("(no macros recorded)"), menu);
            none->setEnabled(false);
            menu->addAction(none);
        }
    }
    for (const QString &name : names) {
        auto *play = new QAction(name, m_macroPlayMenu);
        connect(play, &QAction::triggered, this, [this, name] {
            if (CodeEditor *editor = currentEditor()) {
                editor->setFocus();
                editor->playMacro(m_macros.value(name));
                showStatus(QStringLiteral("Played macro '%1'").arg(name), 3000);
            }
        });
        m_macroPlayMenu->addAction(play);

        auto *del = new QAction(name, m_macroDeleteMenu);
        connect(del, &QAction::triggered, this, [this, name] {
            if (QMessageBox::question(this, QStringLiteral("Delete Macro"),
                                      QStringLiteral("Delete macro '%1'?").arg(name))
                != QMessageBox::Yes)
                return;
            m_macros.remove(name);
            saveSettings();
            rebuildMacroMenus();
            showStatus(QStringLiteral("Macro '%1' deleted").arg(name), 3000);
        });
        m_macroDeleteMenu->addAction(del);
    }
}

void MainWindow::onRenameResult(const QString &json)
{
    const QJsonObject root = QJsonDocument::fromJson(json.toUtf8()).object();
    QHash<QString, QJsonArray> editsByPath;
    const QJsonObject changes = root.value(QStringLiteral("changes")).toObject();
    for (auto it = changes.constBegin(); it != changes.constEnd(); ++it)
        editsByPath.insert(QUrl(it.key()).toLocalFile(), it.value().toArray());
    for (const QJsonValue &item : root.value(QStringLiteral("documentChanges")).toArray()) {
        const QJsonObject object = item.toObject();
        const QString uri =
            object.value(QStringLiteral("textDocument")).toObject().value(QStringLiteral("uri")).toString();
        if (!uri.isEmpty())
            editsByPath.insert(QUrl(uri).toLocalFile(), object.value(QStringLiteral("edits")).toArray());
    }
    if (editsByPath.isEmpty()) {
        showStatus(QStringLiteral("LSP returned no rename edits"), 3000);
        return;
    }

    auto positionOf = [](const QJsonObject &edit, bool start) {
        const QJsonObject range = edit.value(QStringLiteral("range")).toObject();
        const QJsonObject point = range.value(start ? QStringLiteral("start") : QStringLiteral("end")).toObject();
        return qMakePair(point.value(QStringLiteral("line")).toInt(),
                         point.value(QStringLiteral("character")).toInt());
    };

    int applied = 0;
    for (auto it = editsByPath.constBegin(); it != editsByPath.constEnd(); ++it) {
        CodeEditor *editor = editorForPath(it.key());
        if (!editor) {
            openFile(it.key());
            editor = editorForPath(it.key());
        }
        if (!editor)
            continue;
        QList<QJsonObject> edits;
        for (const QJsonValue &value : it.value())
            edits.append(value.toObject());
        std::sort(edits.begin(), edits.end(), [&positionOf](const QJsonObject &a, const QJsonObject &b) {
            const auto startA = positionOf(a, true);
            const auto startB = positionOf(b, true);
            return startA.first != startB.first ? startA.first > startB.first : startA.second > startB.second;
        });
        QTextDocument *document = editor->document();
        auto offsetOf = [document](const QPair<int, int> &point) {
            const QTextBlock block = document->findBlockByNumber(qMax(0, point.first));
            if (!block.isValid())
                return qMax(0, document->characterCount() - 1);
            return qMin(block.position() + qMax(0, point.second), block.position() + block.length());
        };
        for (const QJsonObject &edit : edits) {
            QTextCursor cursor(document);
            cursor.setPosition(offsetOf(positionOf(edit, true)));
            cursor.setPosition(offsetOf(positionOf(edit, false)), QTextCursor::KeepAnchor);
            cursor.insertText(edit.value(QStringLiteral("newText")).toString());
            ++applied;
        }
    }
    showStatus(applied > 0 ? QStringLiteral("Renamed %1 occurrence(s)").arg(applied)
                           : QStringLiteral("Rename failed"),
               3000);
}

void MainWindow::gotoDefinition()
{
    CodeEditor *editor = currentEditor();
    if (!editor || editor->fileName().isEmpty())
        return;
    ensureLspServer();
    if (!m_lspRunning) {
        showStatus(QStringLiteral("No LSP server running for this file"), 3000);
        return;
    }
    const QTextCursor cursor = editor->textCursor();
    m_lsp.goto_definition(editor->fileName(), cursor.blockNumber(),
                          cursor.position() - cursor.block().position());
}

void MainWindow::findReferences()
{
    CodeEditor *editor = currentEditor();
    if (!editor || editor->fileName().isEmpty())
        return;
    ensureLspServer();
    if (!m_lspRunning) {
        showStatus(QStringLiteral("No LSP server running for this file"), 3000);
        return;
    }
    const QTextCursor cursor = editor->textCursor();
    m_lsp.find_references(editor->fileName(), cursor.blockNumber(),
                          cursor.position() - cursor.block().position());
}

void MainWindow::renameSymbol()
{
    CodeEditor *editor = currentEditor();
    if (!editor || editor->fileName().isEmpty())
        return;
    ensureLspServer();
    if (!m_lspRunning) {
        showStatus(QStringLiteral("No LSP server running for this file"), 3000);
        return;
    }
    QTextCursor cursor = editor->textCursor();
    cursor.select(QTextCursor::WordUnderCursor);
    const QString word = cursor.selectedText();
    bool ok = false;
    const QString name = QInputDialog::getText(this, QStringLiteral("Rename Symbol"),
                                               QStringLiteral("New name:"), QLineEdit::Normal, word, &ok);
    if (!ok || name.isEmpty() || name == word)
        return;
    const QTextCursor at = editor->textCursor();
    m_lsp.rename(editor->fileName(), at.blockNumber(), at.position() - at.block().position(), name);
}


QString MainWindow::lspInstallDir() const
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
        + QStringLiteral("/fast-ide/lsp");
}

QString MainWindow::installedLspBinary(const QString &languageId) const
{
    const QString dir = lspInstallDir();
    QString path;
    if (languageId == QLatin1String("python"))
        path = dir + QStringLiteral("/venv/bin/pylsp");
    else if (languageId == QLatin1String("c") || languageId == QLatin1String("cpp"))
        path = dir + QStringLiteral("/venv/bin/clangd");
    else if (languageId == QLatin1String("rust"))
        path = dir + QStringLiteral("/bin/rust-analyzer");
    else
        return QString();
    const QFileInfo info(path);
    return info.exists() && info.isExecutable() ? path : QString();
}

void MainWindow::installLspServer(const QString &languageId)
{
    if (m_lspInstalling.contains(languageId))
        return;
    if (m_installProcess->state() != QProcess::NotRunning) {
        showStatus(QStringLiteral("Another LSP install is in progress"), 3000);
        return;
    }
    const QString dir = lspInstallDir();
    QDir().mkpath(dir);
    m_lspInstalling.insert(languageId);
    m_installLanguage = languageId;
    m_bottom->setCurrentWidget(m_outputPage);

    if (languageId == QLatin1String("rust")) {
        appendOutput(QStringLiteral("Downloading rust-analyzer into %1 ...\n").arg(displayPath(dir)));
        const QUrl url(QStringLiteral(
            "https://github.com/rust-lang/rust-analyzer/releases/latest/download/"
            "rust-analyzer-x86_64-unknown-linux-gnu.gz"));
        QNetworkReply *reply = m_net->get(QNetworkRequest(url));
        connect(reply, &QNetworkReply::finished, this, [this, reply, dir] {
            reply->deleteLater();
            if (reply->error() != QNetworkReply::NoError) {
                appendOutput(QStringLiteral("Download failed: %1\n").arg(reply->errorString()), true);
                finishLspInstall(QStringLiteral("rust"), false);
                return;
            }
            const QString gzPath = dir + QStringLiteral("/rust-analyzer.gz");
            QFile file(gzPath);
            if (!file.open(QIODevice::WriteOnly) || file.write(reply->readAll()) < 0) {
                appendOutput(QStringLiteral("Cannot write %1\n").arg(displayPath(gzPath)), true);
                finishLspInstall(QStringLiteral("rust"), false);
                return;
            }
            file.close();
            const QString binPath = dir + QStringLiteral("/bin/rust-analyzer");
            QDir().mkpath(QFileInfo(binPath).absolutePath());
            const QString script =
                QStringLiteral("gzip -dc '%1' > '%2' && chmod +x '%2'").arg(gzPath, binPath);
            appendOutput(QStringLiteral("Installing rust-analyzer ...\n"));
            m_installProcess->setProgram(QStringLiteral("/bin/sh"));
            m_installProcess->setArguments({ QStringLiteral("-c"), script });
            m_installProcess->start();
        });
        return;
    }

    // Python and C/C++ servers install into a private venv under the install
    // dir, so no pip, system packages or sudo are involved.
    const QString package = languageId == QLatin1String("python")
        ? QStringLiteral("python-lsp-server")
        : QStringLiteral("clangd-bin");
    const QString venv = dir + QStringLiteral("/venv");
    appendOutput(QStringLiteral("Installing %1 into %2 (user space, no sudo) ...\n")
                     .arg(package, displayPath(dir)));
    const QString script =
        QStringLiteral("V='%1'; test -x \"$V/bin/pip\" || python3 -m venv \"$V\"; "
                       "\"$V/bin/pip\" install --quiet %2")
            .arg(venv, package);
    m_installProcess->setProgram(QStringLiteral("/bin/sh"));
    m_installProcess->setArguments({ QStringLiteral("-c"), script });
    m_installProcess->start();
}

void MainWindow::finishLspInstall(const QString &languageId, bool ok)
{
    m_lspInstalling.remove(languageId);
    if (ok) {
        appendOutput(QStringLiteral("LSP server for %1 installed.\n").arg(languageId));
        showStatus(QStringLiteral("LSP server installed for %1").arg(languageId), 4000);
        ensureLspServer();
    } else {
        showStatus(QStringLiteral("LSP install failed for %1 - see Output").arg(languageId), 5000);
    }
}

void MainWindow::installLspForCurrent()
{
    const LanguageSpec *language = currentLanguage();
    if (!language && !m_projectLanguage.isEmpty())
        language = Languages::byId(m_languages, m_projectLanguage);
    if (!language) {
        showStatus(QStringLiteral("Open a source file first"), 3000);
        return;
    }
    if (!installedLspBinary(language->id).isEmpty()) {
        showStatus(QStringLiteral("LSP server for %1 is already installed in your user space")
                       .arg(language->name),
                   4000);
        return;
    }
    m_lspInstallAttempted.remove(language->id);
    m_lspUnavailable.remove(lspServerFor(*language));
    installLspServer(language->id);
}


void MainWindow::showMarketplace()
{
    QStringList installed;
    const QStringList dirs = m_pluginDirectories.isEmpty()
        ? QStringList{ m_plugins.user_plugin_dir() }
        : m_pluginDirectories;
    for (const QString &dir : dirs) {
        const QStringList files = QDir(dir).entryList({ QStringLiteral("*.so"), QStringLiteral("*.json") },
                                                      QDir::Files);
        for (const QString &file : files)
            installed.append(file);
    }
    // Themes installed through the marketplace live in the user themes folder.
    const QStringList themeDirs = m_themeDirectories.isEmpty()
        ? QStringList{ m_plugins.user_theme_dir() }
        : m_themeDirectories;
    for (const QString &dir : themeDirs) {
        const QStringList files = QDir(dir).entryList({ QStringLiteral("*.json") }, QDir::Files);
        for (const QString &file : files)
            installed.append(file);
    }

    MarketplaceDialog dialog(installed, m_marketplaceIndex, this);
    m_marketplace = &dialog;
    connect(&dialog, &MarketplaceDialog::installRequested, this,
            [this](const QString &name, const QString &kind, const QString &url,
                   const QString &fileName, const QString &payload, const QString &sha256) {
                installMarketplaceEntry(name, kind, url, fileName, payload, sha256);
            });

    if (!m_marketplaceIndex.isEmpty()) {
        QNetworkReply *reply = m_net->get(QNetworkRequest(QUrl(m_marketplaceIndex)));
        connect(reply, &QNetworkReply::finished, this, [this, reply, &dialog] {
            reply->deleteLater();
            if (reply->error() != QNetworkReply::NoError) {
                appendOutput(QStringLiteral("Marketplace index failed: %1\n").arg(reply->errorString()),
                             true);
                return;
            }
            const QJsonArray entries = QJsonDocument::fromJson(reply->readAll()).array();
            if (!entries.isEmpty())
                dialog.addEntries(entries);
        });
    }

    dialog.exec();
    m_marketplace = nullptr;
    m_marketplaceIndex = dialog.indexUrl();
    saveSettings();
}

void MainWindow::installMarketplaceEntry(const QString &name, const QString &kind, const QString &url,
                                         const QString &fileName, const QString &payload,
                                         const QString &sha256)
{
    // Remote index entries are untrusted: never let a file name escape the
    // target folder, and never install native code without explicit consent.
    const QString safeName = QFileInfo(fileName).fileName();
    if (safeName.isEmpty() || safeName == QLatin1String(".") || safeName == QLatin1String("..")) {
        showStatus(QStringLiteral("Plugin \"%1\" has an invalid file name").arg(name), 4000);
        return;
    }
    const bool isTheme = kind == QLatin1String("theme");
    const QString dir = isTheme ? m_plugins.user_theme_dir() : m_plugins.user_plugin_dir();
    QDir().mkpath(dir);
    const QString target = dir + QLatin1Char('/') + safeName;

    const bool nativeFile = safeName.endsWith(QStringLiteral(".so"), Qt::CaseInsensitive)
        || safeName.endsWith(QStringLiteral(".dll"), Qt::CaseInsensitive)
        || safeName.endsWith(QStringLiteral(".dylib"), Qt::CaseInsensitive);
    if (nativeFile
        && QMessageBox::warning(
               this, QStringLiteral("Install native plugin?"),
               QStringLiteral("\"%1\" is a native shared library. It will run inside Fast IDE "
                              "with your user permissions and cannot be sandboxed.\n\nInstall it anyway?")
                   .arg(name),
               QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel)
            != QMessageBox::Yes) {
        showStatus(QStringLiteral("Plugin install cancelled: %1").arg(name), 4000);
        return;
    }

    auto validPayload = [this, name, safeName](const QByteArray &data) {
        const auto bytes = [&data](int i) { return static_cast<unsigned char>(data.at(i)); };
        bool nativeOk = true;
        if (safeName.endsWith(QStringLiteral(".dll"), Qt::CaseInsensitive)) {
            nativeOk = data.size() >= 2 && bytes(0) == 0x4d && bytes(1) == 0x5a; // MZ
        } else if (safeName.endsWith(QStringLiteral(".dylib"), Qt::CaseInsensitive)) {
            nativeOk = data.size() >= 4
                && ((bytes(0) == 0xfe && bytes(1) == 0xed && bytes(2) == 0xfa)
                    || (bytes(0) == 0xcf && bytes(1) == 0xfa && bytes(2) == 0xed)
                    || (bytes(0) == 0xca && bytes(1) == 0xfe && bytes(2) == 0xba)
                    || (bytes(0) == 0xbe && bytes(1) == 0xba && bytes(2) == 0xfe));
        } else if (safeName.endsWith(QStringLiteral(".so"), Qt::CaseInsensitive)) {
            nativeOk = data.size() >= 4 && bytes(0) == 0x7f && bytes(1) == 'E' && bytes(2) == 'L'
                && bytes(3) == 'F';
        }
        if (!nativeOk) {
            appendOutput(QStringLiteral("Refusing invalid native library for \"%1\"; nothing written.\n").arg(name),
                         true);
            return false;
        }
        if (!safeName.endsWith(QStringLiteral(".so"), Qt::CaseInsensitive)
            && !safeName.endsWith(QStringLiteral(".dll"), Qt::CaseInsensitive)
            && !safeName.endsWith(QStringLiteral(".dylib"), Qt::CaseInsensitive)
            && !QJsonDocument::fromJson(data).isObject()) {
            appendOutput(QStringLiteral("Refusing invalid JSON for \"%1\"; nothing written.\n").arg(name),
                         true);
            return false;
        }
        return true;
    };

    auto verify = [this, name, sha256, nativeFile](const QByteArray &data) {
        if (sha256.isEmpty()) {
            if (nativeFile) {
                appendOutput(QStringLiteral("Refusing native plugin \"%1\" without a SHA-256 checksum.\n").arg(name),
                             true);
                return false;
            }
            return true;
        }
        const QString actual =
            QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());
        if (actual.compare(sha256, Qt::CaseInsensitive) != 0) {
            appendOutput(QStringLiteral("SHA-256 mismatch for \"%1\" (expected %2, got %3); refusing to install.\n")
                             .arg(name, sha256.left(12), actual.left(12)),
                         true);
            return false;
        }
        return true;
    };

    auto done = [this, name, target, safeName, isTheme](bool ok) {
        if (m_marketplace)
            m_marketplace->setInstallProgress(-1);
        if (ok) {
            appendOutput(QStringLiteral("Installed plugin \"%1\" -> %2\n").arg(name, displayPath(target)));
            refreshLanguages();
            if (isTheme) {
                refreshThemes();
                applyTheme();
            }
            showStatus(QStringLiteral("Plugin installed: %1").arg(name), 4000);
            if (m_marketplace)
                m_marketplace->setInstalled(safeName);
        } else {
            showStatus(QStringLiteral("Plugin install failed: %1").arg(name), 4000);
        }
    };

    if (!payload.isEmpty()) {
        const QByteArray data = payload.toUtf8();
        if (!verify(data) || !validPayload(data)) {
            done(false);
            return;
        }
        QFile file(target);
        done(file.open(QIODevice::WriteOnly) && file.write(data) == data.size());
        return;
    }
    if (url.isEmpty()) {
        showStatus(QStringLiteral("Plugin \"%1\" has no download URL").arg(name), 4000);
        return;
    }
    if (!url.startsWith(QStringLiteral("https://"), Qt::CaseInsensitive)) {
        appendOutput(QStringLiteral("Refusing non-HTTPS download for \"%1\": %2\n").arg(name, url), true);
        done(false);
        return;
    }
    appendOutput(QStringLiteral("Downloading plugin \"%1\" ...\n").arg(name));
    m_bottom->setCurrentWidget(m_outputPage);
    QNetworkReply *reply = m_net->get(QNetworkRequest(QUrl(url)));
    connect(reply, &QNetworkReply::downloadProgress, this,
            [this, reply](qint64 received, qint64 total) {
                if (received > 50 * 1024 * 1024) {
                    reply->abort();
                    return;
                }
                if (m_marketplace && total > 0)
                    m_marketplace->setInstallProgress(
                        static_cast<int>(received * 100 / total));
            });
    connect(reply, &QNetworkReply::finished, this, [this, reply, target, done, verify, validPayload] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            appendOutput(QStringLiteral("Download failed: %1\n").arg(reply->errorString()), true);
            done(false);
            return;
        }
        const QByteArray data = reply->readAll();
        if (data.size() > 50 * 1024 * 1024) {
            appendOutput(QStringLiteral("Download too large for \"%1\"; refusing.\n").arg(target), true);
            done(false);
            return;
        }
        if (!verify(data) || !validPayload(data)) {
            done(false);
            return;
        }
        QFile file(target);
        done(file.open(QIODevice::WriteOnly) && file.write(data) == data.size());
    });
}

void MainWindow::runSmokeTest()
{
    // IDE_SMOKE_TEST runs Python; IDE_SMOKE_CPP compiles and runs C++ instead.
    const bool cpp = qEnvironmentVariableIsSet("IDE_SMOKE_CPP");
    const QString path = QDir::tempPath()
        + (cpp ? QStringLiteral("/fast-ide-smoke.cpp") : QStringLiteral("/fast-ide-smoke.py"));
    const QString marker = cpp ? QStringLiteral("cpp smoke ok") : QStringLiteral("smoke ok");

    CodeEditor *editor = createEditor();
    editor->setPlainText(cpp
                             ? QStringLiteral("#include <cstdio>\n\nint main()\n{\n"
                                              "    std::printf(\"cpp smoke ok\\n\");\n"
                                              "    return 0;\n}\n")
                             : QStringLiteral("print('smoke ok')\n"));
    saveEditor(editor, path);
    connect(&m_runner, &python_ide::Runner::finished, this, [this, marker](int code) {
        const QString text = m_output->toPlainText();
        const bool ok = code == 0 && text.contains(marker);
        std::fprintf(stderr, "smoke: exit=%d output=%s\n", code, qPrintable(text));
        QCoreApplication::exit(ok ? 0 : 1);
    });
    if (cpp)
        buildFile(true);
    else
        runFile();
}

QStringList MainWindow::gateProjectPlugins()
{
    // Project-local plugins are untrusted by default: a cloned repo must not
    // get native code executed (or a hijacked run command) just by opening
    // it. Files are hash-pinned in settings once the user trusts them; any
    // change to a trusted file asks again.
    if (m_projectRoot.isEmpty())
        return {};
    const QDir dir(m_projectRoot + QStringLiteral("/.fast-ide/plugins"));
    if (!dir.exists())
        return {};
    QHash<QString, QString> current;
    const QStringList names = dir.entryList(
        { QStringLiteral("*.json"), QStringLiteral("*.so"), QStringLiteral("*.dll"),
          QStringLiteral("*.dylib") },
        QDir::Files);
    for (const QString &name : names) {
        QFile file(dir.filePath(name));
        if (file.open(QIODevice::ReadOnly))
            current.insert(name, QString::fromLatin1(
                                     QCryptographicHash::hash(file.readAll(), QCryptographicHash::Sha256)
                                         .toHex()));
    }
    if (current.isEmpty())
        return {};

    const QHash<QString, QString> trusted = m_trustedProjectPlugins.value(m_projectRoot);
    QStringList allowed;
    QStringList untrusted;
    for (auto it = current.constBegin(); it != current.constEnd(); ++it) {
        if (trusted.value(it.key()) == it.value())
            allowed.append(it.key());
        else
            untrusted.append(it.key());
    }
    if (untrusted.isEmpty())
        return allowed;

    QString signature = m_projectRoot;
    for (auto it = current.constBegin(); it != current.constEnd(); ++it)
        signature += QLatin1Char('|') + it.key() + QStringLiteral(":") + it.value();
    if (m_declinedProjectTrust.contains(signature))
        return allowed;

    QStringList listing;
    for (const QString &name : untrusted) {
        const bool native = name.endsWith(QStringLiteral(".so"), Qt::CaseInsensitive)
            || name.endsWith(QStringLiteral(".dll"), Qt::CaseInsensitive)
            || name.endsWith(QStringLiteral(".dylib"), Qt::CaseInsensitive);
        listing.append(QStringLiteral("%1  (SHA-256 %2)%3").arg(name, current.value(name).left(12),
                                                                 native ? QStringLiteral(" — native code")
                                                                        : QString()));
    }
    const auto answer = QMessageBox::question(
        this, QStringLiteral("Trust project plugins?"),
        QStringLiteral("This project ships plugins in .fast-ide/plugins that Fast IDE has "
                       "not verified:\n\n%1\n\nNative libraries run inside the IDE with your "
                       "permissions; manifests can also define build/run commands. Load them?")
            .arg(listing.join(QLatin1Char('\n'))),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes) {
        m_declinedProjectTrust.insert(signature);
        appendOutput(QStringLiteral("Blocked untrusted project plugins in %1 (see Tools > Languages & Plugins).\n")
                         .arg(displayPath(m_projectRoot)),
                     true);
        return allowed;
    }
    m_trustedProjectPlugins.insert(m_projectRoot, current);
    saveSettings();
    appendOutput(QStringLiteral("Trusted project plugins in %1.\n").arg(displayPath(m_projectRoot)));
    return current.keys();
}

void MainWindow::refreshLanguages()
{
    m_allowedProjectPlugins = gateProjectPlugins();
    const QString allowedJson =
        QString::fromUtf8(QJsonDocument(QJsonArray::fromStringList(m_allowedProjectPlugins)).toJson());
    m_languages = Languages::parse(m_plugins.languages_gated(m_projectRoot, allowedJson),
                                   &m_pluginDirectories, &m_pluginErrors);
    for (int index = 0; index < m_tabs->count(); ++index) {
        auto *editor = editorIn(m_tabs->widget(index));
        if (!editor)
            continue;
        if (const LanguageSpec *language = Languages::forFile(m_languages, editor->fileName()))
            editor->setLanguage(*language);
    }
    m_designerSignature.clear();
    refreshDesignerPalette();
}

const LanguageSpec *MainWindow::currentLanguage() const
{
    CodeEditor *editor = currentEditor();
    return editor ? Languages::forFile(m_languages, editor->fileName()) : nullptr;
}

QString MainWindow::commandFor(const LanguageSpec &language, bool build) const
{
    const QStringList override = m_projectLanguages.contains(language.id)
        ? m_projectLanguages.value(language.id)
        : m_languageOverrides.value(language.id);
    QString command = build ? override.value(0) : override.value(1);
    if (command.isEmpty())
        command = build ? language.buildCommand : language.runCommand;
    if (command.isEmpty())
        return QString();
    CodeEditor *editor = currentEditor();
    return m_plugins.expand(command, editor ? editor->fileName() : QString(), m_projectRoot,
                            activeInterpreter());
}

void MainWindow::buildFile(bool thenRun)
{
    CodeEditor *editor = currentEditor();
    if (!editor)
        return;
    if (editor->fileName().isEmpty()) {
        if (!saveCurrentAs() || editor->fileName().isEmpty())
            return;
    } else if (editor->document()->isModified() && !saveEditor(editor, editor->fileName())) {
        return;
    }

    const LanguageSpec *language = currentLanguage();
    if (!language) {
        showStatus(QStringLiteral("No language handles this file. Add a plugin under Tools."));
        return;
    }
    const QString command = commandFor(*language, true);
    if (command.isEmpty()) {
        if (thenRun)
            runProgram();
        else
            showStatus(QStringLiteral("%1 has no build command").arg(language->name));
        return;
    }

    m_buildThenRun = thenRun;
    m_bottom->setCurrentWidget(m_outputPage);
    appendOutput(QStringLiteral("\u25B6 build: %1\n").arg(command));
    // shortcut: build commands must fit on one line (args are newline separated
    // in the Rust bridge). Use a script file for anything longer.
    m_build.run(QStringLiteral("/bin/sh"),
                QStringList{ QStringLiteral("-c"), command }.join(QLatin1Char('\n')), projectCwd());
    showStatus(QStringLiteral("Building..."));
}

void MainWindow::onBuildFinished(int code)
{
    appendOutput(code == 0 ? QStringLiteral("\n[build finished]\n")
                           : QStringLiteral("\n[build failed: exit %1]\n").arg(code),
                 code != 0);
    const bool proceed = code == 0 && m_buildThenRun;
    m_buildThenRun = false;
    if (proceed)
        runProgram();
}

void MainWindow::runProgram()
{
    const LanguageSpec *language = currentLanguage();
    if (!language)
        return;
    QString command = commandFor(*language, false);
    if (command.isEmpty()) {
        showStatus(QStringLiteral("%1 has no run command").arg(language->name));
        return;
    }
    const QString runArguments = effectiveRunArguments();
    if (!runArguments.isEmpty())
        command += QLatin1Char(' ') + runArguments;

    m_bottom->setCurrentWidget(m_outputPage);
    appendOutput(QStringLiteral("\u25B6 %1\n").arg(command));
    m_runner.run_shell(command, projectCwd());
    setRunning(true);
}

void MainWindow::loadProjectConfig()
{
    m_projectLanguages.clear();
    m_projectLanguage.clear();
    m_projectRunArguments.clear();
    if (m_projectRoot.isEmpty())
        return;

    const QJsonObject object =
        QJsonDocument::fromJson(m_settings.project_load(m_projectRoot).toUtf8()).object();
    m_projectLanguage = object.value(QStringLiteral("language")).toString();
    m_projectRunArguments = object.value(QStringLiteral("runArguments")).toString();
    const QJsonObject languages = object.value(QStringLiteral("languages")).toObject();
    for (auto it = languages.constBegin(); it != languages.constEnd(); ++it) {
        const QJsonObject entry = it.value().toObject();
        m_projectLanguages.insert(it.key(),
                                  { entry.value(QStringLiteral("buildCommand")).toString(),
                                    entry.value(QStringLiteral("runCommand")).toString(),
                                    entry.value(QStringLiteral("lspServer")).toString() });
    }
}

void MainWindow::saveProjectConfig()
{
    if (m_projectRoot.isEmpty())
        return;

    QJsonObject object;
    object.insert(QStringLiteral("language"), m_projectLanguage);
    object.insert(QStringLiteral("runArguments"), m_projectRunArguments);
    QJsonObject languages;
    for (auto it = m_projectLanguages.constBegin(); it != m_projectLanguages.constEnd(); ++it) {
        QJsonObject entry;
        entry.insert(QStringLiteral("buildCommand"), it.value().value(0));
        entry.insert(QStringLiteral("runCommand"), it.value().value(1));
        entry.insert(QStringLiteral("lspServer"), it.value().value(2));
        languages.insert(it.key(), entry);
    }
    object.insert(QStringLiteral("languages"), languages);
    m_settings.project_save(m_projectRoot, QJsonDocument(object).toJson(QJsonDocument::Compact));
}

void MainWindow::showProjectSettings()
{
    if (m_projectRoot.isEmpty()) {
        showStatus(QStringLiteral("Open a project folder first"), 4000);
        return;
    }

    ProjectDialog dialog(m_projectRoot, m_languages, m_settings.project_path(m_projectRoot),
                         m_projectLanguage, m_projectRunArguments, m_projectLanguages, this);
    if (dialog.exec() != QDialog::Accepted)
        return;

    m_projectLanguage = dialog.language();
    m_projectRunArguments = dialog.runArguments();
    m_projectLanguages = dialog.languageOverrides();
    saveProjectConfig();
    showStatus(QStringLiteral("Project settings saved"), 3000);
}

void MainWindow::closeProject()
{
    m_projectRoot.clear();
    m_projectLanguages.clear();
    m_projectLanguage.clear();
    m_projectRunArguments.clear();
    const QString home = QDir::homePath();
    m_fsModel->setRootPath(home);
    m_tree->setRootIndex(m_fsModel->index(home));
    if (m_explorerTitle)
        m_explorerTitle->setText(QStringLiteral("NO PROJECT"));
    refreshLanguages();
    refreshThemes();
    applyTheme();
    updateInterpreterLabel();
    updateWindowTitle();
    saveSettings();
    showStatus(QStringLiteral("Project closed"), 3000);
}

QString MainWindow::effectiveRunArguments() const
{
    if (!m_projectRoot.isEmpty())
        return m_projectRunArguments;
    return m_runArguments;
}

void MainWindow::showPlugins()
{
    PluginsDialog dialog(pluginReport(), this);
    connect(&dialog, &PluginsDialog::reloadRequested, this, [this, &dialog] {
        refreshLanguages();
        refreshThemes();
        applyTheme();
        dialog.setReport(pluginReport());
    });
    dialog.exec();
}

QString MainWindow::pluginReport() const
{
    return Languages::report(m_languages, m_pluginDirectories, m_pluginErrors)
        + QLatin1Char('\n')
        + Themes::report(m_themes, m_themeDirectories, m_themeErrors);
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
                       "<p>A lightweight, fast Python IDE for Linux, with C/C++ and plugin support.</p>"
                       "<p>Rust owns application state, files and Python execution. "
                       "Qt 6 Widgets draws the interface, connected through CXX-Qt.</p>"
                       "<p>Qt %1 &middot; Python: %2</p>")
            .arg(QString::fromLatin1(qVersion()), activeInterpreter()));
}
