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
                if (!text.trimmed().isEmpty()) {
                    showStatus(text.left(220), 6000);
                    // Keep server errors visible past the transient status
                    // text, in the Output panel where they can be read.
                    if (text.startsWith(QStringLiteral("[lsp]"))
                        || text.contains(QStringLiteral("failed"), Qt::CaseInsensitive)
                        || text.contains(QStringLiteral("Cannot start"), Qt::CaseInsensitive))
                        appendOutput(text + QLatin1Char('\n'), true);
                }
            });
    connect(&m_lsp, &python_ide::LspClient::exited, this, [this](int code) {
        appendOutput(QStringLiteral("LSP server exited (code %1).\n").arg(code), code != 0);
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

void MainWindow::showStatus(const QString &text, int ms)
{
    // Status bar temporary messages overlap the permanent labels, so reuse one.
    if (!m_stateLabel)
        return;
    m_stateLabel->setText(text);
    Motion::fadeIn(m_stateLabel, motionMs(160));
    m_statusTimer->start(ms);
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

