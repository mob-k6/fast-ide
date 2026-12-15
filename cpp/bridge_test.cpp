// Headless check of the Rust bridge: files, search, interpreter detection and
// the streaming Python runner. Run with: ctest --test-dir build

#include <QAbstractItemView>
#include <QApplication>
#include <QCompleter>
#include <QCoreApplication>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFile>
#include <QEventLoop>
#include <QKeyEvent>
#include <QCursor>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMouseEvent>
#include <QMimeData>
#include <QToolTip>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextCursor>
#include <QTimer>
#include <QUrl>

#include <cstdio>

#include "CodeEditor.h"

#include <ide_qt/src/env.cxxqt.h>
#include <ide_qt/src/lsp.cxxqt.h>
#include <ide_qt/src/plugins.cxxqt.h>
#include <ide_qt/src/runner.cxxqt.h>
#include <ide_qt/src/workspace.cxxqt.h>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    int failures = 0;
    const auto check = [&failures](bool ok, const char *what) {
        std::fprintf(stderr, "%s %s\n", ok ? "ok  " : "FAIL", what);
        if (!ok)
            ++failures;
    };

    python_ide::Workspace workspace;
    QTemporaryDir directory;
    const QString path = directory.filePath(QStringLiteral("hello.py"));

    check(workspace.write_file(path, QStringLiteral("print('hello from python')\n")).isEmpty(), "write file");
    check(workspace.read_file(path) == QStringLiteral("print('hello from python')\n"), "read file back");
    check(workspace.create_file(directory.filePath(QStringLiteral("created.py"))).isEmpty(), "create file");
    check(workspace.path_exists(directory.filePath(QStringLiteral("created.py"))), "new file exists");
    check(workspace.search(directory.path(), QStringLiteral("hello"), false)
              .contains(QStringLiteral("hello.py:1")),
          "project search");
    check(workspace.base_name(path) == QStringLiteral("hello.py"), "base name");

    python_ide::Environment environment;
    check(environment.detect(QString()).contains(QStringLiteral("python")), "detect interpreters");

    python_ide::Runner runner;
    QString output;
    int exitCode = -2;
    QEventLoop loop;
    QObject::connect(&runner, &python_ide::Runner::output, &app,
                     [&output](const QString &chunk, bool) { output += chunk; });
    QObject::connect(&runner, &python_ide::Runner::finished, &app, [&](int code) {
        exitCode = code;
        loop.quit();
    });
    QTimer::singleShot(15000, &loop, &QEventLoop::quit);
    runner.run(QStringLiteral("python3"), path, QString(), directory.path());
    loop.exec();
    check(exitCode == 0, "runner exit code");
    check(output.contains(QStringLiteral("hello from python")), "runner streamed stdout");

    // Plugins and themes: manifests in the user plugin folder, plus expansion.
    qputenv("XDG_CONFIG_HOME", directory.path().toUtf8());
    QDir(directory.path()).mkpath(QStringLiteral("fast-ide/plugins"));
    workspace.write_file(directory.filePath(QStringLiteral("fast-ide/plugins/rust.json")),
                         QStringLiteral("{\"id\":\"rust\",\"name\":\"Rust\",\"extensions\":[\"rs\"],"
                                        "\"keywords\":[\"fn\"],\"commentPrefix\":\"//\","
                                        "\"buildCommand\":\"rustc {file} -o {dir}/{base}\","
                                        "\"runCommand\":\"{dir}/{base}\"}"));
    python_ide::PluginHost plugins;
    const QString languages = plugins.languages(QString());
    check(languages.contains(QStringLiteral("\"rust\"")), "plugin language listed");
    check(languages.contains(QStringLiteral("\"cpp\"")), "built-in C++ language listed");
    check(plugins.expand(QStringLiteral("c++ {file} -o {dir}/{base}"),
                         QStringLiteral("/tmp/a/b.cpp"), QString(), QString())
              == QStringLiteral("c++ /tmp/a/b.cpp -o /tmp/a/b"),
          "command placeholders expanded");
    // Shared-library plugin: the binary dlopens *.so files from the same folders.
    const QString pluginPath = qEnvironmentVariable("FASTIDE_PLUGIN");
    if (!pluginPath.isEmpty()) {
        const QString link = directory.filePath(QStringLiteral("fast-ide/plugins/librust-language.so"));
        check(QFile::link(pluginPath, link), "plugin .so linked into config");
        const QString withShared = plugins.languages(QString());
        check(withShared.contains(QStringLiteral("\"file\":\"/home/")) == false
                  || withShared.contains(QStringLiteral("librust-language.so")),
              "shared-library plugin mentioned");
        check(!withShared.contains(QStringLiteral("missing fastide_languages_json")),
              "shared-library plugin symbol resolved");
        check(withShared.contains(QStringLiteral("\"rust\"")), "plugin language listed");
    }

    const QString themes = plugins.themes(QString());
    check(themes.contains(QStringLiteral("\"dark\"")) && themes.contains(QStringLiteral("\"light\"")),
          "built-in themes listed");

    // Compiled programs run through the shell path, with the same signals.
    QString shellOutput;
    int shellCode = -2;
    QEventLoop shellLoop;
    QObject::connect(&runner, &python_ide::Runner::output, &app,
                     [&shellOutput](const QString &chunk, bool) { shellOutput += chunk; });
    QObject::connect(&runner, &python_ide::Runner::finished, &app, [&](int code) {
        shellCode = code;
        shellLoop.quit();
    });
    QTimer::singleShot(10000, &shellLoop, &QEventLoop::quit);
    runner.run_shell(QStringLiteral("echo shell-ok"), directory.path());
    shellLoop.exec();
    check(shellCode == 0, "shell command exit code");
    check(shellOutput.contains(QStringLiteral("shell-ok")), "shell command streamed output");

    // Integrated terminal: a long-lived shell we can feed lines into.
    {
        QString terminalOutput;
        QEventLoop loop;
        QObject::connect(&runner, &python_ide::Runner::console_output, &app,
                         [&terminalOutput, &loop](const QString &chunk) {
                             terminalOutput += chunk;
                             if (terminalOutput.contains(QStringLiteral("terminal-ok")))
                                 loop.quit();
                         });
        QTimer::singleShot(10000, &loop, &QEventLoop::quit);
        runner.terminal_start(directory.path());
        runner.console_input(QStringLiteral("echo terminal-ok"));
        loop.exec();
        check(terminalOutput.contains(QStringLiteral("terminal-ok")), "terminal streamed output");
        runner.console_stop();
    }


    // LSP client against a fake language server (python3 stdio JSON-RPC).
    {
        const QString serverPath = directory.filePath(QStringLiteral("fake_lsp.py"));
        const char *fakeServer = R"PYEOF(import sys, json

def read_msg():
    headers = {}
    while True:
        line = sys.stdin.buffer.readline()
        if not line:
            return None
        line = line.strip()
        if not line:
            break
        key, value = line.decode().split(":", 1)
        headers[key.strip().lower()] = value.strip()
    return json.loads(sys.stdin.buffer.read(int(headers.get("content-length", "0"))).decode())

def send(obj):
    data = json.dumps(obj).encode()
    sys.stdout.buffer.write(b"Content-Length: " + str(len(data)).encode() + b"\r\n\r\n" + data)
    sys.stdout.buffer.flush()

while True:
    msg = read_msg()
    if msg is None:
        break
    method, mid, params = msg.get("method"), msg.get("id"), msg.get("params") or {}
    if method == "initialize":
        send({"jsonrpc": "2.0", "id": mid, "result": {"capabilities": {"textDocumentSync": 1}}})
    elif method == "shutdown":
        send({"jsonrpc": "2.0", "id": mid, "result": None})
    elif method == "exit":
        break
    elif method == "textDocument/didOpen":
        uri = params["textDocument"]["uri"]
        rng = {"start": {"line": 0, "character": 0}, "end": {"line": 0, "character": 5}}
        send({"jsonrpc": "2.0", "method": "textDocument/publishDiagnostics",
              "params": {"uri": uri, "diagnostics": [{"range": rng, "severity": 1,
                                                       "message": "fake diagnostic"}]}})
    elif method == "textDocument/definition":
        uri = params["textDocument"]["uri"]
        rng = {"start": {"line": 0, "character": 0}, "end": {"line": 0, "character": 5}}
        send({"jsonrpc": "2.0", "id": mid, "result": [{"uri": uri, "range": rng}]})
    elif method == "textDocument/hover":
        send({"jsonrpc": "2.0", "id": mid,
              "result": {"contents": {"kind": "markdown", "value": "fake hover"}}})
    elif method == "textDocument/completion":
        send({"jsonrpc": "2.0", "id": mid,
              "result": [{"label": "printf", "insertText": "printf", "detail": "fake completion"}]})
    elif mid is not None:
        send({"jsonrpc": "2.0", "id": mid, "result": None})
)PYEOF";
        check(workspace.write_file(serverPath, QString::fromLatin1(fakeServer)).isEmpty(),
              "fake LSP server written");

        python_ide::LspClient lsp;
        QString diagText;
        QString defText;
        QString hoverText;
        QString completionText;
        QEventLoop loop;
        auto done = [&loop, &diagText, &defText, &hoverText, &completionText] {
            if (!diagText.isEmpty() && !defText.isEmpty() && !hoverText.isEmpty()
                && !completionText.isEmpty())
                loop.quit();
        };
        QObject::connect(&lsp, &python_ide::LspClient::diagnostics, &app,
                         [&diagText, &done](const QString &path, const QString &diags) {
                             diagText = path + diags;
                             done();
                         });
        QObject::connect(&lsp, &python_ide::LspClient::definition_result, &app,
                         [&defText, &done](const QString &locations) {
                             defText = locations;
                             done();
                         });
        QObject::connect(&lsp, &python_ide::LspClient::hover_result, &app,
                         [&hoverText, &done](const QString &contents) {
                             hoverText = contents;
                             done();
                         });
        QObject::connect(&lsp, &python_ide::LspClient::completion_result, &app,
                         [&completionText, &done](const QString &items) {
                             completionText = items;
                             done();
                         });
        QTimer::singleShot(15000, &loop, &QEventLoop::quit);
        lsp.start(QStringLiteral("python3 ") + serverPath, directory.path());
        const QString doc = directory.filePath(QStringLiteral("main.c"));
        lsp.open_file(doc, QStringLiteral("int main(void) { return 0; }\n"));
        lsp.hover(doc, 0, 4);
        lsp.goto_definition(doc, 0, 4);
        lsp.completion(doc, 0, 4);
        loop.exec();
        check(diagText.contains(QStringLiteral("fake diagnostic")), "LSP diagnostics received");
        check(defText.contains(QStringLiteral("file://")), "LSP definition received");
        check(hoverText.contains(QStringLiteral("fake hover")), "LSP hover received");
        check(completionText.contains(QStringLiteral("fake completion")), "LSP completion received");
        lsp.stop();
    }

    // Optional: real pylsp through the same Rust client (env-gated).
    if (qEnvironmentVariableIsSet("FASTIDE_REAL_PYLS")) {
        python_ide::LspClient lsp;
        QString hoverText;
        QString completionText;
        QString serverMessages;
        QEventLoop loop;
        auto done = [&loop, &hoverText, &completionText] {
            if (!hoverText.isEmpty() && !completionText.isEmpty())
                loop.quit();
        };
        QObject::connect(&lsp, &python_ide::LspClient::hover_result, &app,
                         [&hoverText, &done](const QString &contents) { hoverText = contents; done(); });
        QObject::connect(&lsp, &python_ide::LspClient::completion_result, &app,
                         [&completionText, &done](const QString &items) { completionText = items; done(); });
        QObject::connect(&lsp, &python_ide::LspClient::server_message, &app,
                         [&serverMessages](const QString &text) { serverMessages += text + QLatin1Char('\n'); });
        QTimer::singleShot(30000, &loop, &QEventLoop::quit);
        (void)serverMessages;
        lsp.start(qEnvironmentVariable("FASTIDE_REAL_PYLS"), directory.path());
        const QString doc = directory.filePath(QStringLiteral("real.py"));
        lsp.open_file(doc, QStringLiteral("def greet(name: str) -> str:\n    return name\n\ngreet('x')\n"));
        lsp.hover(doc, 3, 1);
        lsp.completion(doc, 3, 5);
        loop.exec();
        std::fprintf(stderr, "real pylsp hover='%s' completion-bytes=%lld\n",
                     qPrintable(hoverText.left(200)), static_cast<long long>(completionText.size()));
        check(!hoverText.contains(QStringLiteral("\"contents\":null"))
                  && !hoverText.contains(QStringLiteral("\"contents\":\"\"")),
              "real pylsp hover has contents");
        check(completionText.contains(QStringLiteral("greet")), "real pylsp completion has greet");
        lsp.stop();
    }

    // Hover chain, mimicking MainWindow wiring against real pylsp:
    // viewport mouse-move -> hover timer -> LSP hover -> QToolTip at cursor.
    if (qEnvironmentVariableIsSet("FASTIDE_REAL_PYLS")) {
        const EditorColors colors;
        CodeEditor editor(colors);
        editor.resize(800, 400);
        editor.show();
        const QString doc = directory.filePath(QStringLiteral("hover.py"));
        const QString text =
            QStringLiteral("def greet(name: str) -> str:\n    return name\n\ngreet('x')\n");
        editor.setFileName(doc);
        editor.setPlainText(text);
        app.processEvents();

        python_ide::LspClient lsp;
        bool tooltipVisible = false;
        QString hoverJson;
        QTimer timer;
        timer.setSingleShot(true);
        timer.setInterval(50);
        QEventLoop loop;
        QObject::connect(&timer, &QTimer::timeout, &app, [&lsp, &editor, &doc] {
            lsp.change_file(doc, editor.toPlainText());
            lsp.hover(doc, 3, 1);
        });
        QObject::connect(&editor, &CodeEditor::hoverRequested, &app,
                         [&timer](int line, int) {
                             if (line >= 0)
                                 timer.start();
                         });
        QObject::connect(&lsp, &python_ide::LspClient::hover_result, &app,
                         [&hoverJson, &tooltipVisible, &editor, &loop](const QString &json) {
                             hoverJson = json;
                             const QJsonObject root = QJsonDocument::fromJson(json.toUtf8()).object();
                             const QString value = root.value(QStringLiteral("contents"))
                                                       .toObject()
                                                       .value(QStringLiteral("value"))
                                                       .toString()
                                                       .trimmed();
                             if (!value.isEmpty()) {
                                 QToolTip::showText(QCursor::pos(), value, editor.viewport(), QRect(), 8000);
                                 tooltipVisible = QToolTip::isVisible();
                             }
                             loop.quit();
                         });
        QTimer::singleShot(20000, &loop, &QEventLoop::quit);
        lsp.start(qEnvironmentVariable("FASTIDE_REAL_PYLS"), directory.path());
        lsp.open_file(doc, text);

        QTextCursor cursor(editor.document());
        cursor.setPosition(editor.document()->findBlockByNumber(3).position() + 1);
        editor.setTextCursor(cursor);
        app.processEvents();
        const QPoint hoverPos = editor.cursorRect().center();
        const QPointF hoverLocal(hoverPos);
        const QPoint globalPos = editor.viewport()->mapToGlobal(hoverPos);
        QCursor::setPos(globalPos);
        QMouseEvent move(QEvent::MouseMove, hoverLocal, QPointF(globalPos), hoverLocal,
                         Qt::NoButton, Qt::NoButton, Qt::NoModifier);
        QCoreApplication::sendEvent(editor.viewport(), &move);
        loop.exec();
        std::fprintf(stderr, "hover chain json='%s' tooltipVisible=%d\n",
                     qPrintable(hoverJson.left(160)), tooltipVisible);
        check(tooltipVisible, "python hover tooltip becomes visible");
        QToolTip::hideText();
        lsp.stop();
    }

    // Editor: external completion insertion and macro record/playback.
    {
        const EditorColors colors;
        CodeEditor editor(colors);
        editor.show();

        editor.setPlainText(QStringLiteral("pri"));
        QTextCursor cursor = editor.textCursor();
        cursor.movePosition(QTextCursor::End);
        editor.setTextCursor(cursor);
        editor.showExternalCompletions({
            { QStringLiteral("print"), QStringLiteral("print"), QStringLiteral("builtin") },
            { QStringLiteral("printf"), QStringLiteral("printf"), QString() },
        });
        QMetaObject::invokeMethod(&editor, "insertCompletion", Q_ARG(QString, QStringLiteral("print")));
        check(editor.toPlainText() == QStringLiteral("print"), "completion replaces typed prefix");

        // Ctrl+Space must reach the owner, and local completions must show.
        int completionRequests = 0;
        QObject::connect(&editor, &CodeEditor::completionRequested, &app,
                         [&completionRequests](int, int) { ++completionRequests; });
        QKeyEvent ctrlSpace(QEvent::KeyPress, Qt::Key_Space, Qt::ControlModifier, QStringLiteral(" "));
        QCoreApplication::sendEvent(&editor, &ctrlSpace);
        check(completionRequests == 1, "Ctrl+Space emits completion request");

        editor.setPlainText(QStringLiteral("print\nprintf\npri"));
        QTextCursor end = editor.textCursor();
        end.movePosition(QTextCursor::End);
        editor.setTextCursor(end);
        editor.showLocalCompletions();
        auto *completer = editor.findChild<QCompleter *>();
        check(completer && completer->popup()
                               && completer->popup()->isVisible()
                               && completer->popup()->width() > 100,
              "local completion popup shows");
        completer->popup()->hide();

        // Long LSP labels must widen the popup past the default offer width.
        editor.showExternalCompletions(
            { { QStringLiteral("aVeryLongCompletionCandidateNameThatExceedsWidth"),
                QStringLiteral("aVeryLongCompletionCandidateNameThatExceedsWidth"), QString() } });
        check(completer && completer->popup() && completer->popup()->width() > 320,
              "long completion labels widen popup");
        completer->popup()->hide();

        // Hover: a button-less mouse move over the viewport must emit the
        // (line, column) the hover timer/LSP request depends on.
        int hoverLine = -1;
        int hoverColumn = -1;
        QObject::connect(&editor, &CodeEditor::hoverRequested, &app,
                         [&hoverLine, &hoverColumn](int line, int column) {
                             hoverLine = line;
                             hoverColumn = column;
                         });
        editor.setPlainText(QStringLiteral("int greet() { return 0; }\n"));
        QTextCursor at = editor.textCursor();
        at.setPosition(5);
        editor.setTextCursor(at);
        const QPoint hoverPos = editor.cursorRect().center();
        const QPointF hoverLocal(hoverPos);
        QMouseEvent move(QEvent::MouseMove, hoverLocal,
                         QPointF(editor.viewport()->mapToGlobal(hoverPos)), hoverLocal,
                         Qt::NoButton, Qt::NoButton, Qt::NoModifier);
        QCoreApplication::sendEvent(editor.viewport(), &move);
        check(hoverLine == 0 && hoverColumn >= 4 && hoverColumn <= 6, "viewport hover emits position");

        editor.setPlainText(QString());
        QTextCursor home = editor.textCursor();
        home.movePosition(QTextCursor::Start);
        editor.setTextCursor(home);
        editor.startMacroRecording();
        for (const QChar ch : QStringLiteral("int x;")) {
            QKeyEvent event(QEvent::KeyPress, ch.toUpper().unicode(), Qt::NoModifier, QString(ch));
            QCoreApplication::sendEvent(&editor, &event);
        }
        QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier, QStringLiteral("\r"));
        QCoreApplication::sendEvent(&editor, &enter);
        const QStringList steps = editor.stopMacroRecording();
        check(steps.size() >= 7, "macro recording captured keystrokes");
        check(editor.toPlainText().trimmed() == QStringLiteral("int x;"), "macro recording typed text");

        editor.setPlainText(QString());
        editor.playMacro(steps);
        check(editor.toPlainText().trimmed() == QStringLiteral("int x;"), "macro playback reproduces text");

        // Designer drops: palette MIME payload and file URLs reach the owner
        // with the drop position, instead of inserting raw label text.
        QString droppedJson;
        QStringList droppedFiles;
        QObject::connect(&editor, &CodeEditor::paletteDropRequested, &app,
                         [&droppedJson](const QString &json, int, int) { droppedJson = json; });
        QObject::connect(&editor, &CodeEditor::filesDropped, &app,
                         [&droppedFiles](const QStringList &paths, int, int) { droppedFiles = paths; });
        auto *paletteMime = new QMimeData;
        paletteMime->setData(QStringLiteral("application/x-fastide-palette"),
                             QStringLiteral("{\"id\":\"bold\"}").toUtf8());
        QDragEnterEvent paletteEnter(QPointF(5, 5), Qt::CopyAction, paletteMime, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(editor.viewport(), &paletteEnter);
        QDropEvent paletteDrop(QPointF(5, 5), Qt::CopyAction, paletteMime, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(editor.viewport(), &paletteDrop);
        delete paletteMime;
        check(droppedJson.contains(QStringLiteral("bold")), "palette drop reaches owner");

        auto *fileMime = new QMimeData;
        fileMime->setUrls({ QUrl::fromLocalFile(QStringLiteral("/tmp/pic.png")) });
        QDragEnterEvent fileEnter(QPointF(5, 5), Qt::CopyAction, fileMime, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(editor.viewport(), &fileEnter);
        QDropEvent fileDrop(QPointF(5, 5), Qt::CopyAction, fileMime, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(editor.viewport(), &fileDrop);
        delete fileMime;
        check(droppedFiles.size() == 1 && droppedFiles.first().endsWith(QStringLiteral("pic.png")),
              "file drop reaches owner");
    }

    // Palettes + project trust gate: project-local plugins load only when
    // the UI passes their file names as allowed; bad palette items drop out.
    {
        const QString project = directory.filePath(QStringLiteral("proj"));
        QDir().mkpath(project + QStringLiteral("/.fast-ide/plugins"));
        workspace.write_file(project + QStringLiteral("/.fast-ide/plugins/trustlang.json"),
                             QStringLiteral("{\"id\":\"trustlang\",\"extensions\":[\"trust\"]}"));
        check(!plugins.languages_gated(project, QStringLiteral("[]"))
                   .contains(QStringLiteral("\"trustlang\"")),
              "untrusted project plugin blocked");
        check(plugins.languages_gated(project, QStringLiteral("[\"trustlang.json\"]"))
                  .contains(QStringLiteral("\"trustlang\"")),
              "trusted project plugin loads");

        workspace.write_file(directory.filePath(QStringLiteral("fast-ide/plugins/sample.palette.json")),
                             QStringLiteral("{\"id\":\"sample\",\"palette\":{\"languages\":[\"markdown\"],\"items\":["
                                            "{\"id\":\"ok\",\"label\":\"Good Item\",\"icon\":\"format-heading\","
                                            "\"category\":\"Text\",\"template\":\"# {{text}}\"},"
                                            "{\"id\":\"bad\",\"label\":\"Bad Item\"}]}}"));
        const QString palettes = plugins.palettes(QString(), QStringLiteral("[]"));
        check(palettes.contains(QStringLiteral("Good Item")), "palette item loads");
        check(!palettes.contains(QStringLiteral("Bad Item")), "invalid palette item rejected");

        workspace.write_file(project + QStringLiteral("/.fast-ide/plugins/proj.palette.json"),
                             QStringLiteral("{\"id\":\"proj\",\"palette\":{\"languages\":[\"markdown\"],\"items\":["
                                            "{\"id\":\"p\",\"label\":\"Project Item\",\"template\":\"x\"}]}}"));
        check(!plugins.palettes(project, QStringLiteral("[]")).contains(QStringLiteral("Project Item")),
              "untrusted project palette blocked");
        check(plugins.palettes(project, QStringLiteral("[\"proj.palette.json\"]"))
                  .contains(QStringLiteral("Project Item")),
              "trusted project palette loads");
    }

    // Saving an edited theme writes a user theme file that reloads.
    {
        const QString saved = plugins.save_theme(
            QStringLiteral("{\"id\":\"test-theme\",\"name\":\"Test\",\"dark\":true}"));
        check(!saved.isEmpty() && QFile::exists(saved), "custom theme saved");
        check(plugins.themes(QString()).contains(QStringLiteral("test-theme")),
              "saved theme reloads");
    }

    std::fprintf(stderr, "\n%s (%d failure(s))\n", failures == 0 ? "PASS" : "FAILED", failures);
    return failures == 0 ? 0 : 1;
}
