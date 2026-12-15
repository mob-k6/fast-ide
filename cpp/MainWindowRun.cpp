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

QString MainWindow::effectiveRunArguments() const
{
    if (!m_projectRoot.isEmpty())
        return m_projectRunArguments;
    return m_runArguments;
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

