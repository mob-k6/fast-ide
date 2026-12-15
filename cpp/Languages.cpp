#include "Languages.h"

#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace
{
QStringList strings(const QJsonValue &value)
{
    QStringList list;
    for (const QJsonValue &item : value.toArray())
        list.append(item.toString());
    return list;
}

LanguageSpec specFrom(const QJsonObject &object)
{
    LanguageSpec spec;
    spec.id = object.value(QStringLiteral("id")).toString();
    spec.name = object.value(QStringLiteral("name")).toString(spec.id);
    spec.commentPrefix = object.value(QStringLiteral("commentPrefix")).toString(QStringLiteral("#"));
    spec.blockCommentStart = object.value(QStringLiteral("blockCommentStart")).toString();
    spec.blockCommentEnd = object.value(QStringLiteral("blockCommentEnd")).toString();
    spec.buildCommand = object.value(QStringLiteral("buildCommand")).toString();
    spec.runCommand = object.value(QStringLiteral("runCommand")).toString();
    spec.extensions = strings(object.value(QStringLiteral("extensions")));
    spec.keywords = strings(object.value(QStringLiteral("keywords")));
    spec.builtins = strings(object.value(QStringLiteral("builtins")));
    spec.plugin = object.value(QStringLiteral("plugin")).toBool();
    spec.manifest = object.value(QStringLiteral("file")).toString();
    return spec;
}
} // namespace

namespace Languages
{
QList<LanguageSpec> parse(const QString &json, QStringList *directories, QStringList *errors)
{
    QList<LanguageSpec> languages;
    const QJsonObject document = QJsonDocument::fromJson(json.toUtf8()).object();
    for (const QJsonValue &value : document.value(QStringLiteral("languages")).toArray()) {
        const LanguageSpec spec = specFrom(value.toObject());
        if (!spec.id.isEmpty())
            languages.append(spec);
    }
    if (directories)
        *directories = strings(document.value(QStringLiteral("directories")));
    if (errors)
        *errors = strings(document.value(QStringLiteral("errors")));
    return languages;
}

const LanguageSpec *forFile(const QList<LanguageSpec> &languages, const QString &path)
{
    const QString suffix = QFileInfo(path).suffix().toLower();
    if (suffix.isEmpty())
        return nullptr;
    for (const LanguageSpec &language : languages) {
        if (language.extensions.contains(suffix))
            return &language;
    }
    return nullptr;
}

const LanguageSpec *byId(const QList<LanguageSpec> &languages, const QString &id)
{
    for (const LanguageSpec &language : languages) {
        if (language.id == id)
            return &language;
    }
    return nullptr;
}
QString report(const QList<LanguageSpec> &languages, const QStringList &directories,
               const QStringList &errors)
{
    QString report = QStringLiteral("Languages\n");
    for (const LanguageSpec &language : languages) {
        report += QStringLiteral("  %1 (%2)  %3  %4\n")
                      .arg(language.name, language.id, language.extensions.join(QLatin1Char(' ')),
                           language.plugin ? QStringLiteral("plugin: ") + language.manifest
                                           : QStringLiteral("built in"));
    }
    report += QStringLiteral("\nPlugin folders (drop *.json manifests or *.so shared libraries here)\n");
    for (const QString &directory : directories)
        report += QStringLiteral("  %1\n").arg(directory);
    report += QStringLiteral("\nManifest fields: id, name, extensions, keywords, builtins, "
                             "commentPrefix, blockCommentStart, blockCommentEnd, buildCommand, "
                             "runCommand.\n");
    if (!errors.isEmpty()) {
        report += QStringLiteral("\nProblems\n");
        for (const QString &error : errors)
            report += QStringLiteral("  %1\n").arg(error);
    }
    return report;
}
QString defaultLspServer(const QString &id)
{
    if (id == QLatin1String("python"))
        return QStringLiteral("pylsp");
    if (id == QLatin1String("c") || id == QLatin1String("cpp"))
        return QStringLiteral("clangd");
    if (id == QLatin1String("rust"))
        return QStringLiteral("rust-analyzer");
    return QString();
}
} // namespace Languages
