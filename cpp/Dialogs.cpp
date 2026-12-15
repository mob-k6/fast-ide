#include "Dialogs.h"

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFontComboBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QJsonArray>
#include <QJsonObject>
#include <QGroupBox>
#include <QInputDialog>
#include <QLabel>
#include <QAction>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSet>
#include <QSpinBox>
#include <QSysInfo>
#include <QTabWidget>
#include <QVBoxLayout>

SettingsDialog::SettingsDialog(const QString &fontFamily, int fontSize, int tabWidth,
                               bool useSpaces, bool wordWrap, const QList<ThemeSpec> &themes,
                               const QString &themeId, const QStringList &themeDirectories,
                               const QList<LanguageSpec> &languages,
                               const QHash<QString, QStringList> &overrides, const ThemeSpec &theme,
                               bool animationsEnabled, QWidget *parent)
    : QDialog(parent)
    , m_themes(themes)
    , m_theme(theme)
    , m_languages(languages)
    , m_overrides(overrides)
{
    setWindowTitle(QStringLiteral("Editor Settings"));
    setMinimumWidth(520);

    m_themeCombo = new QComboBox(this);
    for (const ThemeSpec &theme : themes)
        m_themeCombo->addItem(theme.name, theme.id);
    const int current = m_themeCombo->findData(themeId);
    if (current >= 0)
        m_themeCombo->setCurrentIndex(current);

    m_font = new QFontComboBox(this);
    m_font->setCurrentFont(QFont(fontFamily));
    m_font->setEditable(false);

    m_fontSize = new QSpinBox(this);
    m_fontSize->setRange(6, 40);
    m_fontSize->setValue(fontSize);

    m_tabWidth = new QSpinBox(this);
    m_tabWidth->setRange(1, 16);
    m_tabWidth->setValue(tabWidth);

    m_spaces = new QCheckBox(QStringLiteral("Insert spaces for indentation"), this);
    m_spaces->setChecked(useSpaces);

    m_wrap = new QCheckBox(QStringLiteral("Wrap long lines"), this);
    m_wrap->setChecked(wordWrap);

    m_animations = new QCheckBox(QStringLiteral("Interface animations"), this);
    m_animations->setChecked(animationsEnabled);
    m_animations->setToolTip(QStringLiteral("Short fade/slide transitions for panels (respects FASTIDE_NO_ANIMATIONS)"));

    // The theme picker lives here (not on the toolbar) so all appearance
    // options are in one place.
    auto *themeHint = new QLabel(this);
    if (themeDirectories.isEmpty()) {
        themeHint->setText(QStringLiteral("Add your own themes with the Themes & Plugins dialog."));
    } else {
        QStringList paths;
        for (const QString &directory : themeDirectories)
            paths.append(QDir::toNativeSeparators(directory));
        themeHint->setText(QStringLiteral("Custom themes are read from:\n%1")
                               .arg(paths.join(QLatin1Char('\n'))));
    }
    themeHint->setObjectName(QStringLiteral("HintLabel"));
    themeHint->setWordWrap(true);
    themeHint->setEnabled(false);

    auto *form = new QFormLayout;
    form->setSpacing(12);
    form->setHorizontalSpacing(16);
    form->addRow(QStringLiteral("Theme"), m_themeCombo);
    form->addRow(QString(), themeHint);
    form->addRow(QStringLiteral("Font"), m_font);
    form->addRow(QStringLiteral("Font size"), m_fontSize);
    form->addRow(QStringLiteral("Tab width"), m_tabWidth);
    form->addRow(QString(), m_spaces);
    form->addRow(QString(), m_wrap);
    form->addRow(QString(), m_animations);

    m_language = new QComboBox(this);
    for (const LanguageSpec &language : languages)
        m_language->addItem(QStringLiteral("%1 (%2)").arg(language.name, language.id), language.id);

    m_buildCommand = new QLineEdit(this);
    m_runCommand = new QLineEdit(this);
    m_lspCommand = new QLineEdit(this);

    auto *commands = new QFormLayout;
    commands->setSpacing(12);
    commands->setHorizontalSpacing(16);
    commands->addRow(QStringLiteral("Language"), m_language);
    commands->addRow(QStringLiteral("Build command"), m_buildCommand);
    commands->addRow(QStringLiteral("Run command"), m_runCommand);
    commands->addRow(QStringLiteral("LSP server"), m_lspCommand);

    auto *hint = new QLabel(
        QStringLiteral("Placeholders: {file} {dir} {base} {name} {ext} {project} {interpreter}. "
                       "Leave empty to use the language default."),
        this);
    hint->setObjectName(QStringLiteral("HintLabel"));
    hint->setWordWrap(true);

    auto *commandsPage = new QWidget(this);
    auto *commandsLayout = new QVBoxLayout(commandsPage);
    commandsLayout->addLayout(commands);
    commandsLayout->addWidget(hint);
    commandsLayout->addStretch(1);

    auto *editorPage = new QWidget(this);
    auto *editorLayout = new QVBoxLayout(editorPage);
    editorLayout->addLayout(form);
    editorLayout->addStretch(1);

    auto *tabs = new QTabWidget(this);
    tabs->addTab(editorPage, QStringLiteral("Editor"));
    tabs->addTab(commandsPage, QStringLiteral("Build & Run"));
    buildPalettePage(tabs);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    connect(m_language, &QComboBox::currentIndexChanged, this, &SettingsDialog::loadLanguageCommands);
    connect(m_themeCombo, &QComboBox::currentIndexChanged, this, &SettingsDialog::loadThemeColors);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(12);
    layout->addWidget(tabs, 1);
    layout->addWidget(buttons);

    loadLanguageCommands();
}

void SettingsDialog::loadLanguageCommands()
{
    const QString id = m_language->currentData().toString();
    const QStringList override = m_overrides.value(id);
    const LanguageSpec *language = Languages::byId(m_languages, id);
    m_buildCommand->setText(override.value(0));
    m_runCommand->setText(override.value(1));
    m_lspCommand->setText(override.value(2));
    m_buildCommand->setPlaceholderText(language ? language->buildCommand
                                                : QStringLiteral("no build step"));
    m_runCommand->setPlaceholderText(language ? language->runCommand : QString());
    const QString defaultServer = language ? Languages::defaultLspServer(language->id) : QString();
    m_lspCommand->setPlaceholderText(defaultServer.isEmpty()
                                         ? QStringLiteral("no LSP server for this language")
                                         : QStringLiteral("default: ") + defaultServer);
}

QHash<QString, QStringList> SettingsDialog::languageOverrides() const
{
    QHash<QString, QStringList> result = m_overrides;
    const QString id = m_language->currentData().toString();
    const QStringList values{ m_buildCommand->text().trimmed(), m_runCommand->text().trimmed(),
                              m_lspCommand->text().trimmed() };
    if (values.at(0).isEmpty() && values.at(1).isEmpty() && values.at(2).isEmpty())
        result.remove(id);
    else if (!id.isEmpty())
        result.insert(id, values);
    return result;
}

QString SettingsDialog::themeId() const { return m_themeCombo->currentData().toString(); }
QString SettingsDialog::fontFamily() const { return m_font->currentFont().family(); }
int SettingsDialog::fontSize() const { return m_fontSize->value(); }
int SettingsDialog::tabWidth() const { return m_tabWidth->value(); }
bool SettingsDialog::useSpaces() const { return m_spaces->isChecked(); }
bool SettingsDialog::wordWrap() const { return m_wrap->isChecked(); }
bool SettingsDialog::animationsEnabled() const { return m_animations && m_animations->isChecked(); }

EnvDialog::EnvDialog(const QStringList &interpreters, const QString &projectRoot, const QString &current,
                     QWidget *parent)
    : QDialog(parent)
    , m_projectRoot(projectRoot)
{
    setWindowTitle(QStringLiteral("Python Environments"));
    resize(620, 420);

    m_interpreters = new QComboBox(this);
    m_interpreters->setEditable(true);
    m_interpreters->addItems(interpreters);
    if (!current.isEmpty())
        m_interpreters->setCurrentText(current);
    else if (!interpreters.isEmpty())
        m_interpreters->setCurrentIndex(0);

    auto *browseButton = new QPushButton(QStringLiteral("Browse..."), this);
    connect(browseButton, &QPushButton::clicked, this, &EnvDialog::browse);

    auto *interpreterRow = new QHBoxLayout;
    interpreterRow->addWidget(m_interpreters, 1);
    interpreterRow->addWidget(browseButton);

    auto *venvButton = new QPushButton(QStringLiteral("Create .venv"), this);
    venvButton->setToolTip(projectRoot.isEmpty()
                               ? QStringLiteral("Open a project folder first")
                               : QStringLiteral("Create a virtual environment in the project"));
    venvButton->setEnabled(!projectRoot.isEmpty());
    connect(venvButton, &QPushButton::clicked, this, [this] {
        const QString base = m_interpreters->currentText().trimmed();
        if (!base.isEmpty())
            emit venvRequested(base, m_projectRoot + QStringLiteral("/.venv"));
    });

    auto *requirementsButton = new QPushButton(QStringLiteral("Install requirements.txt"), this);
    requirementsButton->setEnabled(!projectRoot.isEmpty());
    connect(requirementsButton, &QPushButton::clicked, this, [this] {
        emit installRequested(m_interpreters->currentText().trimmed(),
                              m_projectRoot + QStringLiteral("/requirements.txt"));
    });

    m_package = new QLineEdit(this);
    m_package->setPlaceholderText(QStringLiteral("package or -r requirements.txt"));
    auto *installButton = new QPushButton(QStringLiteral("Install"), this);
    connect(installButton, &QPushButton::clicked, this, [this] {
        const QString spec = m_package->text().trimmed();
        if (!spec.isEmpty())
            emit installRequested(m_interpreters->currentText().trimmed(), spec);
    });
    auto *packageRow = new QHBoxLayout;
    packageRow->addWidget(m_package, 1);
    packageRow->addWidget(installButton);

    m_status = new QLabel(projectRoot.isEmpty()
                              ? QStringLiteral("No project folder open")
                              : QStringLiteral("Project: %1").arg(projectRoot),
                          this);
    m_status->setWordWrap(true);

    m_log = new QPlainTextEdit(this);
    m_log->setReadOnly(true);
    m_log->setPlaceholderText(QStringLiteral("Environment output"));

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(12);
    auto *interpreterGroup = new QGroupBox(QStringLiteral("Interpreter"), this);
    auto *interpreterLayout = new QVBoxLayout(interpreterGroup);
    interpreterLayout->addLayout(interpreterRow);
    interpreterLayout->addWidget(venvButton);
    layout->addWidget(interpreterGroup);
    auto *packagesGroup = new QGroupBox(QStringLiteral("Packages"), this);
    auto *packagesLayout = new QVBoxLayout(packagesGroup);
    packagesLayout->addLayout(packageRow);
    packagesLayout->addWidget(requirementsButton);
    layout->addWidget(packagesGroup);
    layout->addWidget(m_status);
    layout->addWidget(m_log, 1);
    layout->addWidget(buttons);
}

QString EnvDialog::selectedInterpreter() const { return m_interpreters->currentText().trimmed(); }

void EnvDialog::appendLog(const QString &text)
{
    m_log->appendPlainText(text);
    m_status->setText(text.left(300));
}

void EnvDialog::browse()
{
    const QString path = QFileDialog::getOpenFileName(this, QStringLiteral("Select Python interpreter"),
                                                     QStringLiteral("/usr/bin"));
    if (!path.isEmpty())
        m_interpreters->setCurrentText(path);
}

PluginsDialog::PluginsDialog(const QString &report, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("Languages & Plugins"));
    resize(720, 480);

    m_report = new QPlainTextEdit(this);
    m_report->setReadOnly(true);
    QFont mono(QStringLiteral("monospace"));
    mono.setStyleHint(QFont::Monospace);
    m_report->setFont(mono);
    setReport(report);

    auto *reload = new QPushButton(QStringLiteral("Reload Plugins"), this);
    connect(reload, &QPushButton::clicked, this, &PluginsDialog::reloadRequested);

    auto *load = new QPushButton(QStringLiteral("Load Plugin from File..."), this);
    load->setToolTip(QStringLiteral("Install a language manifest (.json), palette "
                                    "(*.palette.json), theme (.json) or native plugin "
                                    "(.so/.dll/.dylib) from disk"));
    connect(load, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getOpenFileName(
            this, QStringLiteral("Load plugin file"), QDir::homePath(),
            QStringLiteral("Plugin files (*.json *.so *.dll *.dylib);;"
                           "JSON manifests (*.json);;"
                           "Native libraries (*.so *.dll *.dylib);;"
                           "All files (*)"));
        if (!path.isEmpty())
            emit loadPluginFileRequested(path);
    });

    auto *loadLink = new QPushButton(QStringLiteral("Load from GitHub Link..."), this);
    loadLink->setToolTip(QStringLiteral("Install a plugin from a GitHub raw file, release asset, "
                                        "or repository (latest release) link"));
    connect(loadLink, &QPushButton::clicked, this, [this] {
        bool ok = false;
        const QString url = QInputDialog::getText(
            this, QStringLiteral("Load plugin from GitHub link"),
            QStringLiteral("Paste a GitHub file, release asset, or repository URL:"),
            QLineEdit::Normal, QString(), &ok);
        if (ok && !url.trimmed().isEmpty())
            emit loadPluginUrlRequested(url.trimmed());
    });

    auto *row = new QHBoxLayout;
    row->addWidget(load);
    row->addWidget(loadLink);
    row->addStretch(1);
    row->addWidget(reload);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(m_report, 1);
    layout->addLayout(row);
    layout->addWidget(buttons);
}

void PluginsDialog::setReport(const QString &report) { m_report->setPlainText(report); }

ProjectDialog::ProjectDialog(const QString &root, const QList<LanguageSpec> &languages,
                             const QString &configPath, const QString &language,
                             const QString &runArguments,
                             const QHash<QString, QStringList> &overrides, QWidget *parent)
    : QDialog(parent)
    , m_languages(languages)
    , m_overrides(overrides)
{
    setWindowTitle(QStringLiteral("Project Settings"));
    setMinimumWidth(460);

    auto *rootLabel = new QLabel(QDir::toNativeSeparators(root), this);
    rootLabel->setWordWrap(true);

    m_defaultLanguage = new QComboBox(this);
    m_defaultLanguage->addItem(QStringLiteral("(by file extension)"), QString());
    for (const LanguageSpec &spec : languages)
        m_defaultLanguage->addItem(spec.name, spec.id);
    const int defaultIndex = m_defaultLanguage->findData(language);
    if (defaultIndex >= 0)
        m_defaultLanguage->setCurrentIndex(defaultIndex);

    m_runArguments = new QLineEdit(runArguments, this);
    m_runArguments->setPlaceholderText(QStringLiteral("Arguments passed to the program"));

    m_language = new QComboBox(this);
    for (const LanguageSpec &spec : languages)
        m_language->addItem(QStringLiteral("%1 (%2)").arg(spec.name, spec.id), spec.id);
    const int languageIndex = m_language->findData(language);
    if (languageIndex >= 0)
        m_language->setCurrentIndex(languageIndex);

    m_buildCommand = new QLineEdit(this);
    m_runCommand = new QLineEdit(this);

    auto *form = new QFormLayout;
    form->addRow(QStringLiteral("Project"), rootLabel);
    form->addRow(QStringLiteral("Default language"), m_defaultLanguage);
    form->addRow(QStringLiteral("Run arguments"), m_runArguments);

    auto *commands = new QFormLayout;
    commands->addRow(QStringLiteral("Language"), m_language);
    commands->addRow(QStringLiteral("Build command"), m_buildCommand);
    commands->addRow(QStringLiteral("Run command"), m_runCommand);

    auto *hint = new QLabel(
        QStringLiteral("Placeholders: {file} {dir} {base} {name} {ext} {project} {interpreter}. "
                       "Leave empty to use the language default. Saved to %1.")
            .arg(QDir::toNativeSeparators(configPath)),
        this);
    hint->setObjectName(QStringLiteral("HintLabel"));
    hint->setWordWrap(true);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_language, &QComboBox::currentIndexChanged, this, &ProjectDialog::loadLanguageCommands);

    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addSpacing(8);
    layout->addLayout(commands);
    layout->addWidget(hint);
    layout->addWidget(buttons);

    loadLanguageCommands();
}

void ProjectDialog::loadLanguageCommands()
{
    const QString id = m_language->currentData().toString();
    const QStringList override = m_overrides.value(id);
    const LanguageSpec *spec = Languages::byId(m_languages, id);
    m_buildCommand->setText(override.value(0));
    m_runCommand->setText(override.value(1));
    m_buildCommand->setPlaceholderText(spec ? spec->buildCommand : QStringLiteral("no build step"));
    m_runCommand->setPlaceholderText(spec ? spec->runCommand : QString());
}

QString ProjectDialog::language() const { return m_defaultLanguage->currentData().toString(); }
QString ProjectDialog::runArguments() const { return m_runArguments->text().trimmed(); }

QHash<QString, QStringList> ProjectDialog::languageOverrides() const
{
    QHash<QString, QStringList> result = m_overrides;
    const QString id = m_language->currentData().toString();
    // LSP override (index 2) is edited in Settings only; preserve it here.
    const QStringList values{ m_buildCommand->text().trimmed(), m_runCommand->text().trimmed(),
                              result.value(id).value(2) };
    if (values.at(0).isEmpty() && values.at(1).isEmpty() && values.at(2).isEmpty())
        result.remove(id);
    else if (!id.isEmpty())
        result.insert(id, values);
    return result;
}

namespace
{
struct PaletteEntry
{
    const char *key;
    const char *label;
    QColor ThemeSpec::*ui;
    QColor EditorColors::*editor;
};

// One mutable colour of the theme. Keys are unique and used by the swatches.
const PaletteEntry kPaletteEntries[] = {
    { "background", "Window background", &ThemeSpec::background, nullptr },
    { "foreground", "Window text", &ThemeSpec::foreground, nullptr },
    { "accent", "Accent", &ThemeSpec::accent, nullptr },
    { "border", "Borders", &ThemeSpec::border, nullptr },
    { "hover", "Hover / buttons", &ThemeSpec::hover, nullptr },
    { "selection", "Selection", &ThemeSpec::selection, nullptr },
    { "scrollbar", "Scrollbar", &ThemeSpec::scrollbar, nullptr },
    { "codeBackground", "Code background", &ThemeSpec::codeBackground, nullptr },
    { "codeForeground", "Code text", &ThemeSpec::codeForeground, nullptr },
    { "surface", "Raised surface (menus/dialogs)", &ThemeSpec::surface, nullptr },
    { "mutedForeground", "Muted text", &ThemeSpec::mutedForeground, nullptr },
    { "sidebarBackground", "Sidebar", &ThemeSpec::sidebarBackground, nullptr },
    { "panelBackground", "Panel", &ThemeSpec::panelBackground, nullptr },
    { "statusBackground", "Status bar", &ThemeSpec::statusBackground, nullptr },
    { "statusForeground", "Status text", &ThemeSpec::statusForeground, nullptr },
    { "focusRing", "Focus ring", &ThemeSpec::focusRing, nullptr },
    { "danger", "Danger", &ThemeSpec::danger, nullptr },
    { "warning", "Warning", &ThemeSpec::warning, nullptr },
    { "success", "Success", &ThemeSpec::success, nullptr },
    { "editor.background", "Editor background", nullptr, &EditorColors::background },
    { "editor.text", "Editor text", nullptr, &EditorColors::text },
    { "editor.gutter", "Gutter background", nullptr, &EditorColors::gutterBackground },
    { "editor.gutterText", "Line numbers", nullptr, &EditorColors::gutterText },
    { "editor.currentLine", "Current line", nullptr, &EditorColors::currentLine },
    { "editor.selection", "Editor selection", nullptr, &EditorColors::selection },
    { "editor.keyword", "Keyword", nullptr, &EditorColors::keyword },
    { "editor.builtin", "Builtin / type", nullptr, &EditorColors::builtin },
    { "editor.string", "String", nullptr, &EditorColors::string },
    { "editor.comment", "Comment", nullptr, &EditorColors::comment },
    { "editor.number", "Number", nullptr, &EditorColors::number },
    { "editor.function", "Function", nullptr, &EditorColors::function },
    { "editor.decorator", "Decorator / directive", nullptr, &EditorColors::decorator },
    { "editor.selfName", "self / operator", nullptr, &EditorColors::selfName },
    { "editor.operator", "Operators", nullptr, &EditorColors::operatorColor },
    { "editor.bracketMatch", "Bracket match", nullptr, &EditorColors::bracketMatch },
    { "editor.gutterActive", "Current line number", nullptr, &EditorColors::gutterActiveText },
};

QColor entryColor(const PaletteEntry &entry, const ThemeSpec &theme)
{
    return entry.ui ? theme.*(entry.ui) : theme.editor.*(entry.editor);
}
} // namespace

void SettingsDialog::buildPalettePage(QTabWidget *tabs)
{
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);

    auto *note = new QLabel(
        QStringLiteral("Change any colour and press OK: the result is saved as a custom theme, "
                       "so the original stays intact."),
        page);
    note->setObjectName(QStringLiteral("HintLabel"));
    note->setWordWrap(true);
    layout->addWidget(note);

    auto addGroup = [this, layout, page](const QString &title, int first, int last) {
        auto *group = new QGroupBox(title, page);
        auto *grid = new QGridLayout(group);
        grid->setColumnStretch(0, 1);
        int row = 0;
        for (int index = first; index < last; ++index) {
            const PaletteEntry &entry = kPaletteEntries[index];
            auto *label = new QLabel(QString::fromLatin1(entry.label), group);
            auto *swatch = new QPushButton(group);
            swatch->setObjectName(QStringLiteral("PaletteSwatch"));
            swatch->setFixedSize(74, 24);
            swatch->setCursor(Qt::PointingHandCursor);
            const QString key = QString::fromLatin1(entry.key);
            m_swatches.insert(key, swatch);
            connect(swatch, &QPushButton::clicked, this, [this, key] { pickColor(key); });
            grid->addWidget(label, row, 0);
            grid->addWidget(swatch, row, 1);
            ++row;
        }
        layout->addWidget(group);
    };

    addGroup(QStringLiteral("Interface"), 0, 19);
    addGroup(QStringLiteral("Editor"), 19, int(sizeof(kPaletteEntries) / sizeof(kPaletteEntries[0])));

    auto *reset = new QPushButton(QStringLiteral("Reset to saved theme"), page);
    connect(reset, &QPushButton::clicked, this, [this, this_theme = m_theme] {
        m_theme = this_theme;
        m_paletteChanged = false;
        refreshSwatches();
    });
    layout->addWidget(reset);
    layout->addStretch(1);

    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setWidget(page);
    scroll->setFrameShape(QFrame::NoFrame);
    tabs->addTab(scroll, QStringLiteral("Palette"));
    refreshSwatches();
}

void SettingsDialog::refreshSwatches()
{
    for (const PaletteEntry &entry : kPaletteEntries) {
        QPushButton *swatch = m_swatches.value(QString::fromLatin1(entry.key));
        if (!swatch)
            continue;
        const QColor color = entryColor(entry, m_theme);
        swatch->setText(color.name(QColor::HexRgb).toUpper());
        swatch->setStyleSheet(QStringLiteral(
                                  "background:%1; color:%2; border:1px solid %3; border-radius:3px;")
                                  .arg(color.name(),
                                       color.lightness() > 128 ? QStringLiteral("#000000")
                                                              : QStringLiteral("#ffffff"),
                                       color.darker(140).name()));
    }
}

void SettingsDialog::pickColor(const QString &key)
{
    for (const PaletteEntry &entry : kPaletteEntries) {
        if (key != QLatin1String(entry.key))
            continue;
        const QColor current = entryColor(entry, m_theme);
        const QColor color = QColorDialog::getColor(
            current, this, QStringLiteral("Colour: %1").arg(QString::fromLatin1(entry.label)),
            QColorDialog::ShowAlphaChannel);
        if (!color.isValid())
            return;
        if (entry.ui)
            m_theme.*(entry.ui) = color;
        else
            m_theme.editor.*(entry.editor) = color;
        m_paletteChanged = true;
        refreshSwatches();
        emit paletteEdited(m_theme);
        return;
    }
}

void SettingsDialog::loadThemeColors()
{
    const ThemeSpec *theme = Themes::byId(m_themes, m_themeCombo->currentData().toString());
    if (!theme)
        return;
    m_theme = *theme;
    m_paletteChanged = false;
    refreshSwatches();
    emit paletteEdited(m_theme);
}

CommandPaletteDialog::CommandPaletteDialog(const QList<QAction *> &actions, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("Command Palette"));
    resize(600, 440);

    auto *filter = new QLineEdit(this);
    filter->setPlaceholderText(QStringLiteral("Type a command name..."));
    filter->setClearButtonEnabled(true);

    m_list = new QListWidget(this);
    m_list->setIconSize(QSize(16, 16));
    m_list->setFocusPolicy(Qt::StrongFocus);

    // Only actions the user can see in a menu, once each.
    QSet<QString> seen;
    for (QAction *action : actions) {
        if (!action || action->text().isEmpty())
            continue;
        const QString key = action->text() + action->shortcut().toString();
        if (seen.contains(key))
            continue;
        seen.insert(key);
        m_actions.append(action);
    }

    connect(filter, &QLineEdit::textChanged, this, &CommandPaletteDialog::applyFilter);
    connect(filter, &QLineEdit::returnPressed, this, &QDialog::accept);
    connect(m_list, &QListWidget::itemActivated, this, [this](QListWidgetItem *) { accept(); });
    connect(m_list, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *) { accept(); });

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(filter);
    layout->addWidget(m_list, 1);

    applyFilter(QString());
    filter->setFocus();
}

namespace
{
// Subsequence match: every character of `needle` appears in order in `haystack`.
bool fuzzyMatches(const QString &haystack, const QString &needle)
{
    const QString text = haystack.toLower();
    const QString wanted = needle.toLower();
    int position = 0;
    for (const QChar character : wanted) {
        position = text.indexOf(character, position);
        if (position < 0)
            return false;
        ++position;
    }
    return true;
}
} // namespace

void CommandPaletteDialog::applyFilter(const QString &text)
{
    const int current = m_list->currentRow();
    m_list->clear();
    for (QAction *action : m_actions) {
        const QString label = action->text().remove(QLatin1Char('&'));
        if (!text.isEmpty() && !fuzzyMatches(label, text))
            continue;
        const QString shortcut = action->shortcut().toString(QKeySequence::PortableText);
        auto *item = new QListWidgetItem(
            shortcut.isEmpty() ? label : QStringLiteral("%1\t%2").arg(label, shortcut), m_list);
        if (!action->icon().isNull())
            item->setIcon(action->icon());
        item->setData(Qt::UserRole, QVariant::fromValue<QAction *>(action));
        item->setFlags(item->flags() | Qt::ItemNeverHasChildren);
        if (!action->isEnabled())
            item->setFlags(item->flags() & ~Qt::ItemIsEnabled);
    }
    if (m_list->count() > 0)
        m_list->setCurrentRow(qMin(current, m_list->count() - 1) < 0 ? 0 : qMin(current, m_list->count() - 1));
}

QAction *CommandPaletteDialog::selectedAction() const
{
    const QListWidgetItem *item = m_list->currentItem();
    return item ? item->data(Qt::UserRole).value<QAction *>() : nullptr;
}

namespace
{
// Middle-truncate long values (e.g. a 64-char SHA-256) keeping both ends visible.
QString middleEllipsis(const QString &text, int maxLength = 34)
{
    if (text.size() <= maxLength || maxLength < 5)
        return text;
    const int head = maxLength / 2;
    const int tail = maxLength - head - 3;
    return text.left(head) + QStringLiteral("...") + text.right(tail);
}

QString safeFileName(const QString &name, const QString &kind)
{
    QString cleaned;
    for (const QChar character : name) {
        if (character.isLetterOrNumber() || character == QLatin1Char('-')
            || character == QLatin1Char('_'))
            cleaned += character.toLower();
        else
            cleaned += QLatin1Char('-');
    }
    while (cleaned.startsWith(QLatin1Char('-')))
        cleaned.remove(0, 1);
    while (cleaned.endsWith(QLatin1Char('-')))
        cleaned.chop(1);
    if (kind == QLatin1String("so") || kind == QLatin1String("dll")
        || kind == QLatin1String("dylib"))
        return cleaned + QLatin1Char('.') + kind;
    return cleaned + QStringLiteral(".json");
}

QJsonObject manifestEntry(const QString &name, const QString &description, const QString &json)
{
    QJsonObject entry;
    entry.insert(QStringLiteral("name"), name);
    entry.insert(QStringLiteral("description"), description);
    entry.insert(QStringLiteral("kind"), QStringLiteral("json"));
    entry.insert(QStringLiteral("file"), safeFileName(name, QStringLiteral("json")));
    entry.insert(QStringLiteral("payload"), json);
    return entry;
}

// Built-in catalog. Entries with a "payload" install offline (manifest text);
// remote index entries carry a "url" instead.
QJsonArray builtinMarketplaceEntries()
{
    QJsonArray entries;
    entries.append(manifestEntry(
        QStringLiteral("Go"),
        QStringLiteral("Go language: highlighting, build and run via the go tool."),
        QStringLiteral(
            "{\"id\":\"go\",\"name\":\"Go\","
            "\"extensions\":[\"go\"],\"commentPrefix\":\"//\","
            "\"blockCommentStart\":\"/*\",\"blockCommentEnd\":\"*/\","
            "\"keywords\":[\"break\",\"case\",\"chan\",\"const\",\"continue\",\"default\","
            "\"defer\",\"else\",\"fallthrough\",\"for\",\"func\",\"go\",\"goto\",\"if\","
            "\"import\",\"interface\",\"map\",\"package\",\"range\",\"return\",\"select\","
            "\"struct\",\"switch\",\"type\",\"var\"],"
            "\"builtins\":[\"append\",\"cap\",\"close\",\"complex\",\"copy\",\"delete\","
            "\"imag\",\"len\",\"make\",\"new\",\"panic\",\"print\",\"println\",\"real\",\"recover\"],"
            "\"buildCommand\":\"go build -o {dir}/{base} {file}\","
            "\"runCommand\":\"{dir}/{base}\"}")));
    entries.append(manifestEntry(
        QStringLiteral("Shell (Bash)"),
        QStringLiteral("Shell scripts: highlighting and run with bash."),
        QStringLiteral(
            "{\"id\":\"shell\",\"name\":\"Shell\","
            "\"extensions\":[\"sh\",\"bash\",\"zsh\"],\"commentPrefix\":\"#\","
            "\"blockCommentStart\":\"\",\"blockCommentEnd\":\"\","
            "\"keywords\":[\"if\",\"then\",\"else\",\"elif\",\"fi\",\"for\",\"while\",\"do\","
            "\"done\",\"case\",\"esac\",\"function\",\"in\",\"export\",\"local\",\"return\","
            "\"exit\",\"set\",\"unset\",\" PS3\"],"
            "\"builtins\":[\"echo\",\"cd\",\"ls\",\"pwd\",\"mkdir\",\"rm\",\"cp\",\"mv\","
            "\"grep\",\"sed\",\"awk\",\"cat\",\"chmod\",\"source\",\"test\",\"printf\"],"
            "\"buildCommand\":\"\",\"runCommand\":\"bash {file}\"}")));
    entries.append(manifestEntry(
        QStringLiteral("HTML"),
        QStringLiteral("HTML pages: tag highlighting and block comments."),
        QStringLiteral(
            "{\"id\":\"html\",\"name\":\"HTML\","
            "\"extensions\":[\"html\",\"htm\"],\"commentPrefix\":\"\","
            "\"blockCommentStart\":\"<!--\",\"blockCommentEnd\":\"-->\","
            "\"keywords\":[\"html\",\"head\",\"body\",\"div\",\"span\",\"p\",\"a\",\"img\","
            "\"script\",\"style\",\"link\",\"meta\",\"title\",\"ul\",\"li\",\"table\","
            "\"form\",\"input\",\"button\",\"section\",\"article\",\"header\",\"footer\"],"
            "\"builtins\":[],"
            "\"buildCommand\":\"\",\"runCommand\":\"\"}")));
    return entries;
}

QString hostOsKey()
{
    const QString kernel = QSysInfo::kernelType().toLower();
    if (kernel == QLatin1String("winnt"))
        return QStringLiteral("windows");
    if (kernel == QLatin1String("darwin"))
        return QStringLiteral("macos");
    return QStringLiteral("linux");
}

QString hostArchKey()
{
    const QString arch = QSysInfo::currentCpuArchitecture().toLower();
    if (arch == QLatin1String("arm64"))
        return QStringLiteral("aarch64");
    if (arch == QLatin1String("amd64"))
        return QStringLiteral("x86_64");
    return arch;
}

bool archKeyMatches(const QString &a, const QString &b)
{
    auto normalize = [](QString value) {
        value = value.toLower();
        if (value == QLatin1String("arm64"))
            value = QStringLiteral("aarch64");
        if (value == QLatin1String("amd64"))
            value = QStringLiteral("x86_64");
        return value;
    };
    return normalize(a) == normalize(b);
}

// Marketplace v2: an entry may carry per-platform "artifacts". Returns the
// artifact for this host, the entry itself when it has none (v1 shape), or
// an empty object when artifacts exist but none matches this platform.
QJsonObject artifactForHost(const QJsonObject &entry)
{
    const QJsonArray artifacts = entry.value(QStringLiteral("artifacts")).toArray();
    if (artifacts.isEmpty())
        return entry;
    for (const QJsonValue &value : artifacts) {
        const QJsonObject artifact = value.toObject();
        const QString os = artifact.value(QStringLiteral("os")).toString().toLower();
        const QString arch = artifact.value(QStringLiteral("arch")).toString();
        const bool osOk = os.isEmpty() || os == QLatin1String("any") || os == hostOsKey();
        const bool archOk = arch.isEmpty() || archKeyMatches(arch, hostArchKey());
        if (osOk && archOk)
            return artifact;
    }
    return {};
}

bool isNativeFileName(const QString &name)
{
    return name.endsWith(QStringLiteral(".so"), Qt::CaseInsensitive)
        || name.endsWith(QStringLiteral(".dll"), Qt::CaseInsensitive)
        || name.endsWith(QStringLiteral(".dylib"), Qt::CaseInsensitive);
}

QString entryFileName(const QJsonObject &entry)
{
    const QJsonObject artifact = artifactForHost(entry);
    if (!artifact.isEmpty()) {
        const QString file = artifact.value(QStringLiteral("file")).toString();
        if (!file.isEmpty())
            return file;
    }
    const QString file = entry.value(QStringLiteral("file")).toString();
    if (!file.isEmpty())
        return file;
    const QString name = entry.value(QStringLiteral("name")).toString();
    return safeFileName(name, entry.value(QStringLiteral("kind")).toString(QStringLiteral("json")));
}
} // namespace

MarketplaceDialog::MarketplaceDialog(const QStringList &installedFiles, const QString &indexUrl,
                                     QWidget *parent)
    : QDialog(parent)
{
    for (const QString &file : installedFiles)
        m_installed.insert(file);

    setWindowTitle(QStringLiteral("Plugin Marketplace"));
    resize(760, 540);
    setMinimumSize(560, 400);

    m_search = new QLineEdit(this);
    m_search->setPlaceholderText(QStringLiteral("Search plugins..."));
    m_search->setClearButtonEnabled(true);
    m_search->setAccessibleName(QStringLiteral("Search plugins"));

    m_kindFilter = new QComboBox(this);
    m_kindFilter->addItem(QStringLiteral("All kinds"));
    m_kindFilter->addItem(QStringLiteral("Native (.so)"));
    m_kindFilter->addItem(QStringLiteral("JSON"));
    m_kindFilter->setToolTip(QStringLiteral("Filter by kind"));

    m_list = new QListWidget(this);
    m_list->setObjectName(QStringLiteral("PluginList"));

    m_count = new QLabel(this);
    m_count->setObjectName(QStringLiteral("PluginMeta"));

    m_detail = new QLabel(this);
    m_detail->setWordWrap(true);
    m_detail->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_detail->setAccessibleName(QStringLiteral("Plugin details"));

    m_indexUrl = new QLineEdit(indexUrl, this);
    m_indexUrl->setPlaceholderText(QStringLiteral("Catalog index URL, or paste a direct plugin link "
                                                  "(raw .json/.so/.dll file) to install one plugin"));

    m_install = new QPushButton(QStringLiteral("Install Selected"), this);
    auto *close = new QPushButton(QStringLiteral("Close"), this);

    connect(m_search, &QLineEdit::textChanged, this, [this](const QString &) { rebuildList(); });
    connect(m_kindFilter, &QComboBox::currentIndexChanged, this,
            [this](int) { rebuildList(); });
    connect(m_list, &QListWidget::currentItemChanged, this,
            [this](QListWidgetItem *, QListWidgetItem *) { refreshSelection(); });
    connect(m_list, &QListWidget::itemDoubleClicked, this,
            [this, install = m_install](QListWidgetItem *) {
                if (install->isEnabled())
                    install->click();
            });
    connect(m_install, &QPushButton::clicked, this, [this] {
        const QListWidgetItem *item = m_list->currentItem();
        if (!item)
            return;
        const int index = item->data(Qt::UserRole).toInt();
        if (index < 0 || index >= m_entries.size())
            return;
        const QJsonObject entry = m_entries.at(index).toObject();
        const QString fileName = entryFileName(entry);
        if (m_installed.contains(fileName))
            return;
        const QJsonObject artifact = artifactForHost(entry);
        if (artifact.isEmpty())
            return; // no build for this platform/architecture
        const auto field = [&artifact, &entry](const QString &key) {
            return artifact.contains(key) ? artifact.value(key).toString()
                                          : entry.value(key).toString();
        };
        emit installRequested(entry.value(QStringLiteral("name")).toString(),
                              field(QStringLiteral("kind")),
                              field(QStringLiteral("url")),
                              fileName,
                              field(QStringLiteral("payload")),
                              field(QStringLiteral("sha256")));
    });
    connect(close, &QPushButton::clicked, this, &QDialog::reject);

    auto *buttons = new QHBoxLayout;
    buttons->addWidget(m_install);
    buttons->addStretch(1);
    buttons->addWidget(close);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(12);
    auto *searchRow = new QHBoxLayout;
    searchRow->addWidget(m_search, 1);
    searchRow->addWidget(m_kindFilter);
    layout->addLayout(searchRow);
    layout->addWidget(m_list, 1);
    layout->addWidget(m_count);
    layout->addWidget(m_detail);
    auto *indexRow = new QHBoxLayout;
    indexRow->addWidget(new QLabel(QStringLiteral("Index URL:"), this));
    indexRow->addWidget(m_indexUrl, 1);
    layout->addLayout(indexRow);
    layout->addLayout(buttons);

    m_entries = builtinMarketplaceEntries();
    rebuildList();
}

void MarketplaceDialog::addEntries(const QJsonArray &entries)
{
    for (const QJsonValue &entry : entries)
        m_entries.append(entry);
    rebuildList();
}

void MarketplaceDialog::setInstalled(const QString &fileName)
{
    m_installed.insert(fileName);
    rebuildList();
}

QString MarketplaceDialog::indexUrl() const { return m_indexUrl->text().trimmed(); }

QString MarketplaceDialog::entryLabel(const QJsonObject &entry) const
{
    QString label = entry.value(QStringLiteral("name")).toString();
    QString version = entry.value(QStringLiteral("version")).toString();
    if (version.size() > 1 && (version.at(0) == QLatin1Char('v') || version.at(0) == QLatin1Char('V'))
        && version.at(1).isDigit())
        version.remove(0, 1);
    if (!version.isEmpty())
        label += QStringLiteral(" v%1").arg(version);
    const QString kind = entry.value(QStringLiteral("kind")).toString();
    const QString description = entry.value(QStringLiteral("description")).toString();
    if (!kind.isEmpty())
        label += QStringLiteral(" [%1]").arg(kind);
    if (!description.isEmpty())
        label += QStringLiteral(" - ") + description;
    if (m_installed.contains(entryFileName(entry)))
        label += QStringLiteral("  [installed]");
    return label;
}

void MarketplaceDialog::refreshSelection()
{
    QJsonObject entry;
    if (m_list && m_list->currentItem()) {
        const int index = m_list->currentItem()->data(Qt::UserRole).toInt();
        if (index >= 0 && index < m_entries.size())
            entry = m_entries.at(index).toObject();
    }
    if (entry.isEmpty()) {
        if (m_detail)
            m_detail->clear();
        if (m_install) {
            m_install->setText(QStringLiteral("Install Selected"));
            m_install->setEnabled(false);
        }
        return;
    }

    const QString fileName = entryFileName(entry);
    const QJsonObject artifact = artifactForHost(entry);
    const bool unsupported = entry.contains(QStringLiteral("artifacts")) && artifact.isEmpty();
    const QString kind = artifact.value(QStringLiteral("kind")).toString().isEmpty()
        ? entry.value(QStringLiteral("kind")).toString()
        : artifact.value(QStringLiteral("kind")).toString();
    const bool native = kind == QLatin1String("so") || kind == QLatin1String("dll")
                        || kind == QLatin1String("dylib") || isNativeFileName(fileName);

    QStringList lines;
    const QString description = entry.value(QStringLiteral("description")).toString();
    if (!description.isEmpty())
        lines.append(description);
    const QString version = entry.value(QStringLiteral("version")).toString();
    if (!version.isEmpty())
        lines.append(QStringLiteral("Version: %1").arg(version));
    const QString author = entry.value(QStringLiteral("author")).toString();
    if (!author.isEmpty())
        lines.append(QStringLiteral("Author: %1").arg(author));
    const QString license = entry.value(QStringLiteral("license")).toString();
    if (!license.isEmpty())
        lines.append(QStringLiteral("License: %1").arg(license));
    if (!kind.isEmpty() || native) {
        const QString shownKind = kind.isEmpty() ? QStringLiteral("so") : kind;
        lines.append(QStringLiteral("Kind: %1%2")
                         .arg(shownKind, native ? QStringLiteral(" (native code)") : QString()));
    }
    if (!fileName.isEmpty())
        lines.append(QStringLiteral("File: %1").arg(fileName));
    if (unsupported) {
        lines.append(QStringLiteral("No build for this platform (%1/%2)")
                         .arg(hostOsKey(), hostArchKey()));
    } else if (entry.contains(QStringLiteral("artifacts"))) {
        lines.append(QStringLiteral("Platform: %1/%2")
                         .arg(artifact.value(QStringLiteral("os")).toString(hostOsKey()),
                              artifact.value(QStringLiteral("arch")).toString(hostArchKey())));
    }
    const QString url = artifact.value(QStringLiteral("url")).toString().isEmpty()
        ? entry.value(QStringLiteral("url")).toString()
        : artifact.value(QStringLiteral("url")).toString();
    if (!url.isEmpty())
        lines.append(QStringLiteral("Download URL: %1").arg(url));
    const QString sha256 = artifact.value(QStringLiteral("sha256")).toString().isEmpty()
        ? entry.value(QStringLiteral("sha256")).toString()
        : artifact.value(QStringLiteral("sha256")).toString();
    if (!sha256.isEmpty())
        lines.append(QStringLiteral("SHA-256: %1").arg(middleEllipsis(sha256)));
    const QJsonValue sizeValue = entry.value(QStringLiteral("size"));
    if (!sizeValue.isUndefined() && !sizeValue.isNull()) {
        const QString sizeText = sizeValue.isDouble()
                                     ? QString::number(static_cast<qlonglong>(sizeValue.toDouble()))
                                     : sizeValue.toString();
        if (!sizeText.isEmpty())
            lines.append(QStringLiteral("Size: %1").arg(sizeText));
    }

    if (m_detail)
        m_detail->setText(lines.join(QLatin1Char('\n')));

    const bool installed = m_installed.contains(fileName);
    if (m_install) {
        m_install->setText(installed ? QStringLiteral("Installed")
                                     : unsupported ? QStringLiteral("Unsupported platform")
                                                   : QStringLiteral("Install Selected"));
        m_install->setEnabled(!installed && !unsupported);
    }
}

void MarketplaceDialog::setInstallProgress(int percent)
{
    if (!m_install)
        return;
    if (percent < 0) {
        refreshSelection();
        return;
    }
    m_install->setText(QStringLiteral("Downloading\u2026 %1%").arg(qBound(0, percent, 100)));
    m_install->setEnabled(false);
}

void MarketplaceDialog::rebuildList()
{
    const QString filter = m_search->text().trimmed().toLower();
    const int kindFilter = m_kindFilter ? m_kindFilter->currentIndex() : 0;
    m_list->clear();
    int shown = 0;
    for (int index = 0; index < m_entries.size(); ++index) {
        const QJsonObject entry = m_entries.at(index).toObject();
        const QString kind = entry.value(QStringLiteral("kind")).toString();
        const bool native = kind == QLatin1String("so") || kind == QLatin1String("dll")
                            || kind == QLatin1String("dylib")
                            || isNativeFileName(entryFileName(entry));
        if (kindFilter == 1 && !native)
            continue;
        if (kindFilter == 2 && native)
            continue;
        const QString label = entryLabel(entry);
        if (!filter.isEmpty() && !label.toLower().contains(filter))
            continue;
        ++shown;
        auto *item = new QListWidgetItem(label, m_list);
        item->setData(Qt::UserRole, index);
        item->setToolTip(entry.value(QStringLiteral("url")).toString());
    }
    if (m_count)
        m_count->setText(QStringLiteral("%1 plugin(s)").arg(shown));
    if (m_list->count() > 0 && !m_list->currentItem())
        m_list->setCurrentRow(0);
    refreshSelection();
}
