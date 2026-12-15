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
        // Instant feedback: local words now, LSP items replace them on reply.
        editor->showLocalCompletions();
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

