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

namespace
{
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
    QString root = m_projectRoot.isEmpty() ? QFileInfo(editor->fileName()).absolutePath()
                                           : m_projectRoot;
    // A loose file opened from $HOME must not make $HOME the workspace root:
    // servers would try to index the whole home directory.
    if (QDir(root).absolutePath() == QDir::homePath())
        root = QFileInfo(editor->fileName()).absolutePath();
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
    // Associate the tooltip with the viewport — the widget actually under
    // the mouse — or the platform tooltip logic can refuse to display it.
    QToolTip::showText(QCursor::pos(), text, m_hoverEditor->viewport(), QRect(), 8000);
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
    // Empty reply: the local completions shown at request time stay up.
    if (!candidates.isEmpty())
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

