#include "Themes.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QJsonDocument>
#include <QJsonObject>

namespace
{
QColor color(const QJsonObject &object, const QString &key, const QColor &fallback)
{
    const QString text = object.value(key).toString();
    const QColor parsed(text);
    return parsed.isValid() && !text.isEmpty() ? parsed : fallback;
}

QStringList strings(const QJsonValue &value)
{
    QStringList list;
    for (const QJsonValue &item : value.toArray())
        list.append(item.toString());
    return list;
}

ThemeSpec fromJson(const QJsonObject &object)
{
    ThemeSpec theme = Themes::fallback(object.value(QStringLiteral("dark")).toBool(true));
    const QJsonObject ui = object.value(QStringLiteral("ui")).toObject();
    const QJsonObject editor = object.value(QStringLiteral("editor")).toObject();

    theme.id = object.value(QStringLiteral("id")).toString(theme.id);
    theme.name = object.value(QStringLiteral("name")).toString(theme.id);
    theme.manifest = object.value(QStringLiteral("file")).toString();

    theme.background = color(ui, QStringLiteral("background"), theme.background);
    theme.foreground = color(ui, QStringLiteral("foreground"), theme.foreground);
    theme.accent = color(ui, QStringLiteral("accent"), theme.accent);
    theme.border = color(ui, QStringLiteral("border"), theme.border);
    theme.hover = color(ui, QStringLiteral("hover"), theme.hover);
    theme.selection = color(ui, QStringLiteral("selection"), theme.selection);
    theme.scrollbar = color(ui, QStringLiteral("scrollbar"), theme.scrollbar);
    theme.codeBackground = color(ui, QStringLiteral("codeBackground"), theme.codeBackground);
    theme.codeForeground = color(ui, QStringLiteral("codeForeground"), theme.codeForeground);

    EditorColors &colors = theme.editor;
    colors.background = color(editor, QStringLiteral("background"), colors.background);
    colors.text = color(editor, QStringLiteral("text"), colors.text);
    colors.gutterBackground = color(editor, QStringLiteral("gutterBackground"), colors.background);
    colors.gutterText = color(editor, QStringLiteral("gutterText"), colors.gutterText);
    colors.currentLine = color(editor, QStringLiteral("currentLine"), colors.currentLine);
    colors.selection = color(editor, QStringLiteral("selection"), colors.selection);
    colors.keyword = color(editor, QStringLiteral("keyword"), colors.keyword);
    colors.builtin = color(editor, QStringLiteral("builtin"), colors.builtin);
    colors.string = color(editor, QStringLiteral("string"), colors.string);
    colors.comment = color(editor, QStringLiteral("comment"), colors.comment);
    colors.number = color(editor, QStringLiteral("number"), colors.number);
    colors.function = color(editor, QStringLiteral("function"), colors.function);
    colors.decorator = color(editor, QStringLiteral("decorator"), colors.decorator);
    colors.selfName = color(editor, QStringLiteral("selfName"), colors.selfName);
    colors.operatorColor = color(editor, QStringLiteral("operatorColor"), colors.operatorColor);
    colors.bracketMatch = color(editor, QStringLiteral("bracketMatch"), colors.bracketMatch);
    return theme;
}
} // namespace

namespace Themes
{
ThemeSpec fallback(bool dark)
{
    ThemeSpec theme;
    theme.dark = dark;
    if (dark) {
        theme.id = QStringLiteral("dark");
        theme.name = QStringLiteral("Fast Dark");
        theme.background = QColor(0x1e1e1e);
        theme.foreground = QColor(0xcccccc);
        theme.accent = QColor(0x007acc);
        theme.border = QColor(0x3c3c3c);
        theme.hover = QColor(0x2a2d2e);
        theme.selection = QColor(0x094771);
        theme.scrollbar = QColor(0x4a4a4a);
        theme.codeBackground = QColor(0x1e1e1e);
        theme.codeForeground = QColor(0xd4d4d4);
        theme.editor = { QColor(0x1e1e1e), QColor(0xd4d4d4), QColor(0x1e1e1e), QColor(0x858585),
                         QColor(0x262626), QColor(0x264f78), QColor(0xc586c0), QColor(0x4ec9b0),
                         QColor(0xce9178), QColor(0x6a9955), QColor(0xb5cea8), QColor(0xdcdcaa),
                         QColor(0xdcdcaa), QColor(0x569cd6), QColor(0xd4d4d4), QColor(0x3a3d41) };
    } else {
        theme.id = QStringLiteral("light");
        theme.name = QStringLiteral("Fast Light");
        theme.background = QColor(0xf3f3f3);
        theme.foreground = QColor(0x1f1f1f);
        theme.accent = QColor(0x0066b8);
        theme.border = QColor(0xd8d8d8);
        theme.hover = QColor(0xe8e8e8);
        theme.selection = QColor(0x0066b8);
        theme.scrollbar = QColor(0xc2c2c2);
        theme.codeBackground = QColor(0xffffff);
        theme.codeForeground = QColor(0x1f1f1f);
        theme.editor = { QColor(0xffffff), QColor(0x1f1f1f), QColor(0xf3f3f3), QColor(0x8a8a8a),
                         QColor(0xf0f4f8), QColor(0xadd6ff), QColor(0xaf00db), QColor(0x267f99),
                         QColor(0xa31515), QColor(0x008000), QColor(0x098658), QColor(0x795e26),
                         QColor(0x795e26), QColor(0x0000ff), QColor(0x1f1f1f), QColor(0xd6e6f7) };
    }
    return theme;
}

QString toJson(const ThemeSpec &theme)
{
    auto colorName = [](const QColor &color) { return color.name(QColor::HexRgb); };

    QJsonObject ui;
    ui.insert(QStringLiteral("background"), colorName(theme.background));
    ui.insert(QStringLiteral("foreground"), colorName(theme.foreground));
    ui.insert(QStringLiteral("accent"), colorName(theme.accent));
    ui.insert(QStringLiteral("border"), colorName(theme.border));
    ui.insert(QStringLiteral("hover"), colorName(theme.hover));
    ui.insert(QStringLiteral("selection"), colorName(theme.selection));
    ui.insert(QStringLiteral("scrollbar"), colorName(theme.scrollbar));
    ui.insert(QStringLiteral("codeBackground"), colorName(theme.codeBackground));
    ui.insert(QStringLiteral("codeForeground"), colorName(theme.codeForeground));

    const EditorColors &editor = theme.editor;
    QJsonObject colors;
    colors.insert(QStringLiteral("background"), colorName(editor.background));
    colors.insert(QStringLiteral("text"), colorName(editor.text));
    colors.insert(QStringLiteral("gutterBackground"), colorName(editor.gutterBackground));
    colors.insert(QStringLiteral("gutterText"), colorName(editor.gutterText));
    colors.insert(QStringLiteral("currentLine"), colorName(editor.currentLine));
    colors.insert(QStringLiteral("selection"), colorName(editor.selection));
    colors.insert(QStringLiteral("keyword"), colorName(editor.keyword));
    colors.insert(QStringLiteral("builtin"), colorName(editor.builtin));
    colors.insert(QStringLiteral("string"), colorName(editor.string));
    colors.insert(QStringLiteral("comment"), colorName(editor.comment));
    colors.insert(QStringLiteral("number"), colorName(editor.number));
    colors.insert(QStringLiteral("function"), colorName(editor.function));
    colors.insert(QStringLiteral("decorator"), colorName(editor.decorator));
    colors.insert(QStringLiteral("selfName"), colorName(editor.selfName));
    colors.insert(QStringLiteral("operatorColor"), colorName(editor.operatorColor));
    colors.insert(QStringLiteral("bracketMatch"), colorName(editor.bracketMatch));

    QJsonObject object;
    object.insert(QStringLiteral("id"), theme.id);
    object.insert(QStringLiteral("name"), theme.name);
    object.insert(QStringLiteral("dark"), theme.dark);
    object.insert(QStringLiteral("ui"), ui);
    object.insert(QStringLiteral("editor"), colors);
    return QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Indented));
}

QList<ThemeSpec> parse(const QString &json, QStringList *directories, QStringList *errors)
{
    QList<ThemeSpec> themes;
    const QJsonObject document = QJsonDocument::fromJson(json.toUtf8()).object();
    for (const QJsonValue &value : document.value(QStringLiteral("themes")).toArray()) {
        const ThemeSpec theme = fromJson(value.toObject());
        if (!theme.id.isEmpty())
            themes.append(theme);
    }
    if (directories)
        *directories = strings(document.value(QStringLiteral("directories")));
    if (errors)
        *errors = strings(document.value(QStringLiteral("errors")));
    return themes;
}

const ThemeSpec *byId(const QList<ThemeSpec> &themes, const QString &id)
{
    for (const ThemeSpec &theme : themes) {
        if (theme.id == id)
            return &theme;
    }
    return nullptr;
}

QString report(const QList<ThemeSpec> &themes, const QStringList &directories,
               const QStringList &errors)
{
    QString report = QStringLiteral("Themes\n");
    for (const ThemeSpec &theme : themes) {
        report += QStringLiteral("  %1 (%2)  %3\n")
                      .arg(theme.name, theme.id, theme.dark ? QStringLiteral("dark")
                                                            : QStringLiteral("light"));
    }
    report += QStringLiteral("\nTheme folders (drop *.json files here)\n");
    for (const QString &directory : directories)
        report += QStringLiteral("  %1\n").arg(directory);
    report += QStringLiteral("\nTheme fields: id, name, dark, ui { background, foreground, accent, "
                             "border, hover, selection, scrollbar }, editor { background, text, "
                             "gutterText, currentLine, selection, keyword, builtin, string, comment, "
                             "number, function, decorator, selfName, bracketMatch }.\n");
    if (!errors.isEmpty()) {
        report += QStringLiteral("\nProblems\n");
        for (const QString &error : errors)
            report += QStringLiteral("  %1\n").arg(error);
    }
    return report;
}
} // namespace Themes
