#pragma once

#include <QList>
#include <QString>
#include <QStringList>

// One entry of the language table the Rust PluginHost returns. Built-ins
// (Python, C, C++) and plugin manifests share this shape.
struct LanguageSpec
{
    QString id;
    QString name;
    QString commentPrefix = QStringLiteral("#");
    QString blockCommentStart;
    QString blockCommentEnd;
    QString buildCommand;
    QString runCommand;
    QStringList extensions;
    QStringList keywords;
    QStringList builtins;
    bool plugin = false;
    QString manifest; // plugin file, empty for built-ins
};

// One LSP diagnostic (textDocument/publishDiagnostics item).
struct LspDiagnostic
{
    int startLine = 0;    // 0-based, as sent by the server
    int startColumn = 0;  // UTF-16 code units
    int endLine = 0;
    int endColumn = 0;
    int severity = 1;     // 1 error, 2 warning, 3 information, 4 hint
    QString message;
};

namespace Languages
{
QList<LanguageSpec> parse(const QString &json, QStringList *directories = nullptr,
                          QStringList *errors = nullptr);
const LanguageSpec *forFile(const QList<LanguageSpec> &languages, const QString &path);
const LanguageSpec *byId(const QList<LanguageSpec> &languages, const QString &id);
QString defaultLspServer(const QString &id);
QString report(const QList<LanguageSpec> &languages, const QStringList &directories,
               const QStringList &errors);
} // namespace Languages
