#include "Themes.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QJsonDocument>

#include <cmath>

namespace
{
QColor color(const QJsonObject &object, const QString &key, const QColor &fallback)
{
    const QString text = object.value(key).toString();
    const QColor parsed(text);
    return parsed.isValid() && !text.isEmpty() ? parsed : fallback;
}

// percentTo % of the way from `from` to `to`; integer maths so derivations
// are exactly reproducible (and match the builtin palettes in plugins.rs).
QColor blend(const QColor &from, const QColor &to, int percentTo)
{
    if (!from.isValid() || !to.isValid())
        return from;
    auto part = [percentTo](int a, int b) { return (a * (100 - percentTo) + b * percentTo + 50) / 100; };
    return QColor(part(from.red(), to.red()), part(from.green(), to.green()),
                  part(from.blue(), to.blue()));
}

QColor scaled(const QColor &color, int percent)
{
    if (!color.isValid())
        return color;
    auto part = [percent](int value) { return percent >= 100 ? qMin(255, value * percent / 100)
                                                             : value * percent / 100; };
    return QColor(part(color.red()), part(color.green()), part(color.blue()), color.alpha());
}

double luminance(const QColor &color)
{
    auto linear = [](int value) {
        const double channel = value / 255.0;
        return channel <= 0.04045 ? channel / 12.92 : std::pow((channel + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * linear(color.red()) + 0.7152 * linear(color.green())
           + 0.0722 * linear(color.blue());
}

double contrast(const QColor &a, const QColor &b)
{
    const double hi = qMax(luminance(a), luminance(b));
    const double lo = qMin(luminance(a), luminance(b));
    return (hi + 0.05) / (lo + 0.05);
}

// Fills any still-invalid new colours from the colours that are present.
// Old theme files lack the new keys entirely; this is the only place their
// defaults are derived, and both fallback() and fromJson() run through it.
void derive(ThemeSpec &theme)
{
    if (!theme.surface.isValid())
        theme.surface = theme.dark ? scaled(theme.background, 115) : QColor(0xffffff);
    if (!theme.mutedForeground.isValid())
        theme.mutedForeground = blend(theme.foreground, theme.background, theme.dark ? 40 : 32);
    if (!theme.accentForeground.isValid() && theme.accent.isValid()) {
        const QColor white(0xffffff);
        const QColor ink(0x10131a);
        theme.accentForeground = contrast(white, theme.accent) >= contrast(ink, theme.accent)
                                     ? white
                                     : ink;
    }
    if (!theme.success.isValid())
        theme.success = theme.dark ? QColor(0x89d185) : QColor(0x098658);
    if (!theme.warning.isValid())
        theme.warning = theme.dark ? QColor(0xe2c08d) : QColor(0xb06000);
    if (!theme.error.isValid() && theme.danger.isValid())
        theme.error = theme.danger;
    if (!theme.error.isValid())
        theme.error = theme.dark ? QColor(0xf48771) : QColor(0xa31515);
    if (!theme.danger.isValid())
        theme.danger = theme.error;
    // Overhaul tokens: derived from this theme's own colours for old files
    // that lack them; fallback() overrides with the spec defaults (§3.2).
    if (!theme.sidebarBackground.isValid())
        theme.sidebarBackground = theme.dark ? scaled(theme.background, 110)
                                             : blend(theme.background, theme.foreground, 5);
    if (!theme.panelBackground.isValid())
        theme.panelBackground = theme.dark ? theme.background : theme.codeBackground;
    if (!theme.statusBackground.isValid())
        theme.statusBackground = theme.surface;
    if (!theme.statusForeground.isValid())
        theme.statusForeground = theme.foreground;
    if (!theme.focusRing.isValid())
        theme.focusRing = theme.accent;

    EditorColors &colors = theme.editor;
    if (!colors.searchHighlight.isValid() && theme.accent.isValid()) {
        QColor highlight = theme.accent;
        highlight.setAlpha(theme.dark ? 110 : 90);
        colors.searchHighlight = highlight;
    }
    if (!colors.diagnosticError.isValid())
        colors.diagnosticError = theme.error;
    if (!colors.diagnosticWarning.isValid())
        colors.diagnosticWarning = theme.warning;
    if (!colors.diagnosticInfo.isValid())
        colors.diagnosticInfo = theme.dark ? scaled(theme.accent, 130) : theme.accent;
    if (!colors.gutterActiveText.isValid())
        colors.gutterActiveText = colors.text;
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
    // New keys default to invalid here (not the fallback palette's values) so
    // derive() can rebuild them from this theme's own colours below.
    theme.surface = color(ui, QStringLiteral("surface"), QColor());
    theme.mutedForeground = color(ui, QStringLiteral("mutedForeground"), QColor());
    theme.accentForeground = color(ui, QStringLiteral("accentForeground"), QColor());
    theme.success = color(ui, QStringLiteral("success"), QColor());
    theme.warning = color(ui, QStringLiteral("warning"), QColor());
    theme.error = color(ui, QStringLiteral("error"), QColor());
    theme.danger = color(ui, QStringLiteral("danger"), QColor());
    theme.sidebarBackground = color(ui, QStringLiteral("sidebarBackground"), QColor());
    theme.panelBackground = color(ui, QStringLiteral("panelBackground"), QColor());
    theme.statusBackground = color(ui, QStringLiteral("statusBackground"), QColor());
    theme.statusForeground = color(ui, QStringLiteral("statusForeground"), QColor());
    theme.focusRing = color(ui, QStringLiteral("focusRing"), QColor());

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
    colors.searchHighlight = color(editor, QStringLiteral("searchHighlight"), QColor());
    colors.diagnosticError = color(editor, QStringLiteral("diagnosticError"), QColor());
    colors.diagnosticWarning = color(editor, QStringLiteral("diagnosticWarning"), QColor());
    colors.diagnosticInfo = color(editor, QStringLiteral("diagnosticInfo"), QColor());
    colors.gutterActiveText = color(editor, QStringLiteral("gutterActiveText"), QColor());
    derive(theme);
    return theme;
}
} // namespace

namespace Themes
{
ThemeSpec fallback(bool dark)
{
    ThemeSpec theme;
    theme.dark = dark;
    // Core colours only; derive() fills the new tokens. Keep in sync with
    // builtin_themes() in rust/src/plugins.rs, which spells the derived
    // values out explicitly.
    if (dark) {
        theme.id = QStringLiteral("dark");
        theme.name = QStringLiteral("Fast Dark");
        theme.background = QColor(0x191d24);
        theme.foreground = QColor(0xd8dde4);
        theme.accent = QColor(0x2f6be0);
        theme.border = QColor(0x2b323d);
        theme.hover = QColor(0x232a35);
        theme.selection = QColor(0x214e7d);
        theme.scrollbar = QColor(0x424d5e);
        theme.codeBackground = QColor(0x14181f);
        theme.codeForeground = QColor(0xd9dfe7);
        // Spec §3.2 dark defaults (mirrored in rust builtin_themes()).
        theme.sidebarBackground = QColor(0x1c1c1c);
        theme.panelBackground = QColor(0x1e1e1e);
        theme.statusBackground = QColor(0x252526);
        theme.statusForeground = QColor(0xcccccc);
        theme.focusRing = QColor(0x007acc);
        theme.editor = { QColor(0x14181f), QColor(0xd9dfe7), QColor(0x14181f), QColor(0x8a94a3),
                         QColor(0x1b202a), QColor(0x264f78), QColor(0xc586c0), QColor(0x4ec9b0),
                         QColor(0xce9178), QColor(0x6a9955), QColor(0xb5cea8), QColor(0xdcdcaa),
                         QColor(0xdcdcaa), QColor(0x569cd6), QColor(0xd9dfe7), QColor(0x323a47) };
    } else {
        theme.id = QStringLiteral("light");
        theme.name = QStringLiteral("Fast Light");
        theme.background = QColor(0xf6f4ef);
        theme.foreground = QColor(0x26231f);
        theme.accent = QColor(0x1f5fd0);
        theme.border = QColor(0xddd6c8);
        theme.hover = QColor(0xebe7dd);
        theme.selection = QColor(0x1f5fd0);
        theme.scrollbar = QColor(0xbfb8a8);
        theme.codeBackground = QColor(0xffffff);
        theme.codeForeground = QColor(0x26231f);
        // Spec §3.2 light defaults (mirrored in rust builtin_themes()).
        theme.sidebarBackground = QColor(0xf3f3f3);
        theme.panelBackground = QColor(0xffffff);
        theme.statusBackground = QColor(0xffffff);
        theme.statusForeground = QColor(0x1f1f1f);
        theme.focusRing = QColor(0x0066b8);
        theme.editor = { QColor(0xffffff), QColor(0x26231f), QColor(0xf6f4ef), QColor(0x6f6a60),
                         QColor(0xf1efe8), QColor(0xc3dbfc), QColor(0xaf00db), QColor(0x267f99),
                         QColor(0xa31515), QColor(0x008000), QColor(0x098658), QColor(0x795e26),
                         QColor(0x795e26), QColor(0x2050c8), QColor(0x26231f), QColor(0xd9e6f7) };
    }
    derive(theme);
    return theme;
}

QString toJson(const ThemeSpec &theme)
{
    auto colorName = [](const QColor &color) {
        return color.alpha() < 255 ? color.name(QColor::HexArgb) : color.name(QColor::HexRgb);
    };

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
    ui.insert(QStringLiteral("surface"), colorName(theme.surface));
    ui.insert(QStringLiteral("mutedForeground"), colorName(theme.mutedForeground));
    ui.insert(QStringLiteral("accentForeground"), colorName(theme.accentForeground));
    ui.insert(QStringLiteral("success"), colorName(theme.success));
    ui.insert(QStringLiteral("warning"), colorName(theme.warning));
    ui.insert(QStringLiteral("error"), colorName(theme.error));
    ui.insert(QStringLiteral("danger"), colorName(theme.danger));
    ui.insert(QStringLiteral("sidebarBackground"), colorName(theme.sidebarBackground));
    ui.insert(QStringLiteral("panelBackground"), colorName(theme.panelBackground));
    ui.insert(QStringLiteral("statusBackground"), colorName(theme.statusBackground));
    ui.insert(QStringLiteral("statusForeground"), colorName(theme.statusForeground));
    ui.insert(QStringLiteral("focusRing"), colorName(theme.focusRing));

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
    colors.insert(QStringLiteral("searchHighlight"), colorName(editor.searchHighlight));
    colors.insert(QStringLiteral("diagnosticError"), colorName(editor.diagnosticError));
    colors.insert(QStringLiteral("diagnosticWarning"), colorName(editor.diagnosticWarning));
    colors.insert(QStringLiteral("diagnosticInfo"), colorName(editor.diagnosticInfo));
    colors.insert(QStringLiteral("gutterActiveText"), colorName(editor.gutterActiveText));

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
                             "border, hover, selection, scrollbar, surface, mutedForeground, "
                             "accentForeground, success, warning, error, danger, sidebarBackground, "
                             "panelBackground, statusBackground, statusForeground, focusRing }, editor { background, "
                             "text, gutterText, currentLine, selection, keyword, builtin, string, "
                             "comment, number, function, decorator, selfName, bracketMatch, "
                             "searchHighlight, diagnosticError, diagnosticWarning, diagnosticInfo, "
                             "gutterActiveText }.\n");
    if (!errors.isEmpty()) {
        report += QStringLiteral("\nProblems\n");
        for (const QString &error : errors)
            report += QStringLiteral("  %1\n").arg(error);
    }
    return report;
}
} // namespace Themes
