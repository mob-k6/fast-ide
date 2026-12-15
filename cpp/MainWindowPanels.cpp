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

void MainWindow::createToolBar()
{
    auto *toolBar = addToolBar(QStringLiteral("Main"));
    toolBar->setObjectName(QStringLiteral("MainToolBar"));
    toolBar->setMovable(false);
    toolBar->setFloatable(false);
    toolBar->setIconSize(QSize(16, 16));
    toolBar->setToolButtonStyle(Qt::ToolButtonIconOnly);

    // Reuse the menu QAction members: enabled/checked state cannot desync.
    toolBar->addAction(m_newAction);
    toolBar->addAction(m_openAction);
    toolBar->addAction(m_saveAction);
    toolBar->addSeparator();
    toolBar->addAction(m_runAction);
    toolBar->addAction(m_buildAction);
    toolBar->addAction(m_stopAction);
    toolBar->addSeparator();
    toolBar->addAction(m_findAction);
    toolBar->addAction(m_lintAction);
}

void MainWindow::createActivityBar()
{
    auto *bar = new QToolBar(QStringLiteral("Activity"), this);
    bar->setObjectName(QStringLiteral("ActivityBar"));
    bar->setMovable(false);
    bar->setFloatable(false);
    bar->setFixedWidth(44);
    bar->setIconSize(QSize(20, 20));
    bar->setToolButtonStyle(Qt::ToolButtonIconOnly);
    addToolBar(Qt::LeftToolBarArea, bar);

    bar->addAction(m_explorerAction);
    bar->addAction(m_findInFilesAction);
    bar->addAction(m_runAction);
    bar->addAction(m_marketplaceAction);
    bar->addAction(m_panelAction);
    auto *spacer = new QWidget(bar);
    spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    bar->addWidget(spacer); // pushes Settings to the bottom
    bar->addAction(m_settingsAction);
}

void MainWindow::setDockVisible(QDockWidget *dock, bool visible)
{
    if (!dock)
        return;
    const bool horizontal = dock == m_explorerDock;
    QPointer<QPropertyAnimation> &anim = horizontal ? m_explorerAnim : m_panelAnim;
    if (anim) { // stop-and-snap: never strand a half-size dock
        QPropertyAnimation *running = anim.data();
        anim.clear();
        running->stop(); // DeleteWhenStopped disposes of it
        dock->setMaximumWidth(QWIDGETSIZE_MAX);
        dock->setMaximumHeight(QWIDGETSIZE_MAX);
    }
    if (dock->isVisible() == visible)
        return;
    if (!visible) {
        if (horizontal && dock->width() > 0)
            m_explorerWidthSaved = dock->width();
        if (!horizontal && dock->height() > 0)
            m_panelHeightSaved = dock->height();
        dock->hide();
        return;
    }
    dock->show();
    // Spike (§6 A1/A2): animate the show only. If the dock splitter ignores
    // maximumWidth/Height the panel simply appears instantly (harmless);
    // hiding stays instant so there is never a delayed-vanish lag.
    if (motionMs(180) <= 0)
        return;
    const int target = horizontal ? qMax(200, m_explorerWidthSaved) : qMax(120, m_panelHeightSaved);
    const QByteArray property = horizontal ? QByteArrayLiteral("maximumWidth")
                                           : QByteArrayLiteral("maximumHeight");
    if (horizontal)
        dock->setMaximumWidth(0);
    else
        dock->setMaximumHeight(0);
    auto *animation = new QPropertyAnimation(dock, property, dock);
    animation->setDuration(motionMs(180));
    animation->setEasingCurve(QEasingCurve::OutCubic);
    animation->setStartValue(0);
    animation->setEndValue(target);
    anim = animation;
    connect(animation, &QPropertyAnimation::finished, this, [dock, animation] {
        dock->setMaximumWidth(QWIDGETSIZE_MAX);
        dock->setMaximumHeight(QWIDGETSIZE_MAX);
        animation->deleteLater();
    });
    animation->start(QAbstractAnimation::DeleteWhenStopped);
}

void MainWindow::clearPanelPage()
{
    if (!m_bottom)
        return;
    if (m_bottom->currentWidget() == m_outputPage) {
        clearOutput();
    } else if (m_bottom->currentWidget() == m_problemsPage) {
        m_toolProblems.clear();
        renderProblems();
    } else if (m_bottom->currentWidget() == m_consolePage) {
        if (m_console)
            m_console->clear();
        if (m_consoleInput)
            m_consoleInput->clear();
    }
}

void MainWindow::createExplorer()
{
    m_fsModel = new QFileSystemModel(this);
    m_fsModel->setIconProvider(new Icons::FileIconProvider());
    m_fsModel->setRootPath(QDir::homePath());
    m_fsModel->setFilter(QDir::AllEntries | QDir::NoDotAndDotDot);

    m_tree = new QTreeView(this);
    m_tree->setObjectName(QStringLiteral("ExplorerTree"));
    m_tree->setModel(m_fsModel);
    m_tree->setHeaderHidden(true);
    for (int column = 1; column < m_fsModel->columnCount(); ++column)
        m_tree->hideColumn(column);
    m_tree->setRootIndex(m_fsModel->index(QDir::homePath()));
    m_tree->setAnimated(true);
    m_tree->setIconSize(QSize(16, 16));
    m_tree->setUniformRowHeights(true);
    m_tree->setAlternatingRowColors(false);
    m_tree->setIndentation(14);
    m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
    // Drag files onto a Markdown editor to insert image/link references.
    m_tree->setDragEnabled(true);
    m_tree->setDragDropMode(QAbstractItemView::DragOnly);

    // Shared by the header buttons and the context menu below.
    auto createFileIn = [this](const QString &baseDir) {
        bool ok = false;
        const QString name = QInputDialog::getText(this, QStringLiteral("New File"),
                                                   QStringLiteral("File name:"), QLineEdit::Normal,
                                                   QStringLiteral("script.py"), &ok);
        if (ok && !name.trimmed().isEmpty()) {
            const QString path = baseDir + QLatin1Char('/') + name.trimmed();
            const QString error = m_workspace.create_file(path);
            if (!error.isEmpty())
                QMessageBox::warning(this, QStringLiteral("New File"), error);
            else if (path.endsWith(QStringLiteral(".py")))
                openFile(path);
        }
    };
    auto createFolderIn = [this](const QString &baseDir) {
        bool ok = false;
        const QString name = QInputDialog::getText(this, QStringLiteral("New Folder"),
                                                   QStringLiteral("Folder name:"), QLineEdit::Normal,
                                                   QStringLiteral("package"), &ok);
        if (ok && !name.trimmed().isEmpty()) {
            const QString error = m_workspace.create_dir(baseDir + QLatin1Char('/') + name.trimmed());
            if (!error.isEmpty())
                QMessageBox::warning(this, QStringLiteral("New Folder"), error);
        }
    };

    connect(m_tree, &QTreeView::doubleClicked, this, [this](const QModelIndex &index) {
        const QFileInfo info = m_fsModel->fileInfo(index);
        if (info.isDir()) {
            m_tree->setExpanded(index, !m_tree->isExpanded(index));
        } else if (info.isFile()) {
            openFile(info.absoluteFilePath());
        }
    });

    connect(m_tree, &QTreeView::customContextMenuRequested, this,
            [this, createFileIn, createFolderIn](const QPoint &position) {
        const QModelIndex index = m_tree->indexAt(position);
        QFileInfo info = index.isValid() ? m_fsModel->fileInfo(index) : QFileInfo(m_projectRoot);
        const QString baseDir = info.isDir() ? info.absoluteFilePath() : info.absolutePath();

        QMenu menu(this);
        QAction *open = menu.addAction(Icons::get({ QStringLiteral("document-open") }, QStyle::SP_DialogOpenButton),
                                       QStringLiteral("Open"));
        open->setEnabled(index.isValid() && info.isFile());
        QAction *newFile = menu.addAction(Icons::get({ QStringLiteral("document-new") }, QStyle::SP_FileIcon),
                                          QStringLiteral("New File..."));
        QAction *newFolder = menu.addAction(Icons::get({ QStringLiteral("folder-new") }, QStyle::SP_DirIcon),
                                            QStringLiteral("New Folder..."));
        menu.addSeparator();
        QAction *rename = menu.addAction(Icons::get({ QStringLiteral("edit-rename") }, QStyle::SP_FileDialogDetailedView),
                                         QStringLiteral("Rename..."));
        rename->setEnabled(index.isValid());
        QAction *remove = menu.addAction(Icons::get({ QStringLiteral("edit-delete") }, QStyle::SP_TrashIcon),
                                         QStringLiteral("Delete"));
        remove->setEnabled(index.isValid());
        menu.addSeparator();
        QAction *terminal = menu.addAction(
            Icons::get({ QStringLiteral("utilities-terminal") }, QStyle::SP_ComputerIcon),
            QStringLiteral("Open Terminal Here"));
        terminal->setEnabled(index.isValid() || !m_projectRoot.isEmpty());

        QAction *chosen = menu.exec(m_tree->viewport()->mapToGlobal(position));
        if (!chosen)
            return;
        if (chosen == open) {
            openFile(info.absoluteFilePath());
            return;
        }
        if (chosen == terminal) {
            startTerminalIn(baseDir);
            return;
        }
        if (chosen == newFile) {
            createFileIn(baseDir);
            return;
        }
        if (chosen == newFolder) {
            createFolderIn(baseDir);
            return;
        }
        if (chosen == rename) {
            bool ok = false;
            const QString name = QInputDialog::getText(this, QStringLiteral("Rename"),
                                                       QStringLiteral("New name:"), QLineEdit::Normal,
                                                       info.fileName(), &ok);
            if (ok && !name.trimmed().isEmpty()) {
                const QString error = m_workspace.rename_path(info.absoluteFilePath(),
                                                             info.absolutePath() + QLatin1Char('/')
                                                                 + name.trimmed());
                if (!error.isEmpty())
                    QMessageBox::warning(this, QStringLiteral("Rename"), error);
            }
            return;
        }
        if (chosen == remove) {
            if (QMessageBox::question(this, QStringLiteral("Delete"),
                                      QStringLiteral("Delete %1?").arg(info.fileName()))
                == QMessageBox::Yes) {
                const QString error = m_workspace.delete_path(info.absoluteFilePath());
                if (!error.isEmpty())
                    QMessageBox::warning(this, QStringLiteral("Delete"), error);
            }
        }
    });

    auto *container = new QWidget(this);
    auto *containerLayout = new QVBoxLayout(container);
    containerLayout->setContentsMargins(0, 0, 0, 0);
    containerLayout->setSpacing(0);

    auto *header = new QWidget(container);
    header->setObjectName(QStringLiteral("ExplorerHeader"));
    auto *headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(8, 2, 4, 2);
    headerLayout->setSpacing(2);
    m_explorerTitle = new QLabel(QStringLiteral("NO PROJECT"), header);
    m_explorerTitle->setObjectName(QStringLiteral("ExplorerTitle"));
    headerLayout->addWidget(m_explorerTitle, 1);
    auto *newFileButton = new QToolButton(header);
    newFileButton->setIcon(Icons::get({ QStringLiteral("document-new") }, QStyle::SP_FileIcon));
    newFileButton->setIconSize(QSize(16, 16));
    newFileButton->setToolTip(QStringLiteral("New File"));
    connect(newFileButton, &QToolButton::clicked, this,
            [this, createFileIn] { createFileIn(projectCwd()); });
    auto *newFolderButton = new QToolButton(header);
    newFolderButton->setIcon(Icons::get({ QStringLiteral("folder-new") }, QStyle::SP_DirIcon));
    newFolderButton->setIconSize(QSize(16, 16));
    newFolderButton->setToolTip(QStringLiteral("New Folder"));
    connect(newFolderButton, &QToolButton::clicked, this,
            [this, createFolderIn] { createFolderIn(projectCwd()); });
    auto *collapseButton = new QToolButton(header);
    collapseButton->setIcon(Icons::get({ QStringLiteral("view-collapse-all") }, QStyle::SP_FileDialogDetailedView));
    collapseButton->setIconSize(QSize(16, 16));
    collapseButton->setToolTip(QStringLiteral("Collapse All"));
    connect(collapseButton, &QToolButton::clicked, this, [this] {
        if (m_tree)
            m_tree->collapseAll();
    });
    headerLayout->addWidget(newFileButton);
    headerLayout->addWidget(newFolderButton);
    headerLayout->addWidget(collapseButton);
    containerLayout->addWidget(header);
    containerLayout->addWidget(m_tree, 1);

    m_explorerDock = new QDockWidget(QStringLiteral("Explorer"), this);
    m_explorerDock->setObjectName(QStringLiteral("ExplorerDock"));
    // The custom header above the tree replaces the dock title bar.
    m_explorerDock->setTitleBarWidget(new QWidget(m_explorerDock));
    m_explorerDock->setWindowIcon(Icons::get({ QStringLiteral("folder") }, QStyle::SP_DirIcon));
    m_explorerDock->setFeatures(QDockWidget::DockWidgetClosable | QDockWidget::DockWidgetMovable);
    m_explorerDock->setWidget(container);
    m_explorerDock->setMinimumWidth(200);
    addDockWidget(Qt::LeftDockWidgetArea, m_explorerDock);
    connect(m_explorerDock, &QDockWidget::visibilityChanged, this, [this](bool visible) {
        if (m_explorerAction) {
            m_explorerAction->blockSignals(true);
            m_explorerAction->setChecked(visible);
            m_explorerAction->blockSignals(false);
        }
    });
}

void MainWindow::createBottomPanel()
{
    auto *outputPage = new QWidget(this);
    auto *outputLayout = new QVBoxLayout(outputPage);
    outputLayout->setContentsMargins(0, 0, 0, 0);
    m_output = new QPlainTextEdit(outputPage);
    m_output->setReadOnly(true);
    m_output->setPlaceholderText(QStringLiteral("Program output appears here."));
    QFont mono(Theme::monoFontFamily());
    mono.setPointSize(10);
    m_output->setFont(mono);
    outputLayout->addWidget(m_output);
    m_outputPage = outputPage;

    auto *problemsPage = new QWidget(this);
    auto *problemsLayout = new QVBoxLayout(problemsPage);
    problemsLayout->setContentsMargins(0, 0, 0, 0);
    m_problems = new QPlainTextEdit(problemsPage);
    m_problems->setReadOnly(true);
    m_problems->setFont(mono);
    m_problems->setPlaceholderText(QStringLiteral("Ruff, Pyright and project search results."));
    problemsLayout->addWidget(m_problems);
    m_problemsPage = problemsPage;

    auto *consolePage = new QWidget(this);
    auto *consoleLayout = new QVBoxLayout(consolePage);
    consoleLayout->setContentsMargins(0, 0, 0, 0);
    m_console = new QPlainTextEdit(consolePage);
    m_console->setReadOnly(true);
    m_console->setFont(mono);
    m_console->setPlaceholderText(QStringLiteral("Start a terminal (Ctrl+`) or the Python console (Ctrl+Shift+K)."));
    consoleLayout->addWidget(m_console, 1);
    auto *inputRow = new QHBoxLayout;
    m_consolePrompt = new QLabel(QStringLiteral("$"), consolePage);
    auto *prompt = m_consolePrompt;
    prompt->setFont(mono);
    m_consoleInput = new QLineEdit(consolePage);
    m_consoleInput->setFont(mono);
    m_consoleInput->setPlaceholderText(QStringLiteral("Shell command, Enter to run"));
    inputRow->addWidget(prompt);
    inputRow->addWidget(m_consoleInput, 1);
    consoleLayout->addLayout(inputRow);
    connect(m_consoleInput, &QLineEdit::returnPressed, this, &MainWindow::sendConsoleLine);
    m_consolePage = consolePage;

    m_bottom = new QTabWidget(this);
    m_bottom->setObjectName(QStringLiteral("BottomPanel"));
    m_bottom->setDocumentMode(true);
    m_bottom->addTab(m_outputPage, Icons::get({ QStringLiteral("utilities-log-viewer") },
                                              QStyle::SP_FileDialogDetailedView),
                     QStringLiteral("Output"));
    m_bottom->addTab(m_problemsPage, Icons::get({ QStringLiteral("dialog-warning") },
                                                QStyle::SP_MessageBoxWarning),
                     QStringLiteral("Problems"));
    m_bottom->addTab(m_consolePage, Icons::get({ QStringLiteral("utilities-terminal") },
                                               QStyle::SP_ComputerIcon),
                     QStringLiteral("Terminal"));

    connect(m_bottom, &QTabWidget::currentChanged, this, [this](int index) {
        if (QWidget *page = m_bottom->widget(index))
            Motion::fadeIn(page, motionMs(140));
    });

    auto *corner = new QWidget(m_bottom);
    auto *cornerLayout = new QHBoxLayout(corner);
    cornerLayout->setContentsMargins(0, 0, 0, 0);
    cornerLayout->setSpacing(2);
    auto *clearButton = new QToolButton(corner);
    clearButton->setIcon(Icons::get({ QStringLiteral("edit-clear") }, QStyle::SP_DialogResetButton));
    clearButton->setIconSize(QSize(16, 16));
    clearButton->setToolTip(QStringLiteral("Clear current panel page"));
    connect(clearButton, &QToolButton::clicked, this, &MainWindow::clearPanelPage);
    auto *closeButton = new QToolButton(corner);
    closeButton->setIcon(Icons::get({ QStringLiteral("window-close") }, QStyle::SP_DialogCloseButton));
    closeButton->setIconSize(QSize(16, 16));
    closeButton->setToolTip(QStringLiteral("Close Panel"));
    connect(closeButton, &QToolButton::clicked, this, [this] { setDockVisible(m_panelDock, false); });
    cornerLayout->addWidget(clearButton);
    cornerLayout->addWidget(closeButton);
    m_bottom->setCornerWidget(corner, Qt::TopRightCorner);

    m_panelDock = new QDockWidget(QStringLiteral("Panel"), this);
    m_panelDock->setObjectName(QStringLiteral("PanelDock"));
    // The Output/Problems/Terminal tabs act as the panel's title.
    m_panelDock->setTitleBarWidget(new QWidget(m_panelDock));
    m_panelDock->setWidget(m_bottom);
    m_panelDock->setMinimumHeight(120);
    addDockWidget(Qt::BottomDockWidgetArea, m_panelDock);
    connect(m_panelDock, &QDockWidget::visibilityChanged, this, [this](bool visible) {
        if (m_panelAction) {
            m_panelAction->blockSignals(true);
            m_panelAction->setChecked(visible);
            m_panelAction->blockSignals(false);
        }
    });
}

void MainWindow::createStatusBar()
{
    m_positionLabel = new QLabel(QStringLiteral("Ln 1, Col 1"), this);
    m_positionLabel->setObjectName(QStringLiteral("StatusPosition"));
    m_languageLabel = new QLabel(this);
    m_languageLabel->setObjectName(QStringLiteral("StatusLanguage"));
    m_stateLabel = new QLabel(QStringLiteral("Ready"), this);
    m_stateLabel->setObjectName(QStringLiteral("StatusState"));
    m_lspLabel = new QLabel(QStringLiteral("LSP"), this);
    m_lspLabel->setObjectName(QStringLiteral("StatusLsp"));
    m_lspLabel->setProperty("running", false);
    m_lspLabel->setToolTip(QStringLiteral("Language server: not running"));

    m_problemsButton = new QToolButton(this);
    m_problemsButton->setObjectName(QStringLiteral("StatusProblems"));
    m_problemsButton->setText(QStringLiteral("Problems: 0"));
    m_problemsButton->setToolTip(QStringLiteral("Show Problems panel"));
    m_problemsButton->setAutoRaise(true);
    connect(m_problemsButton, &QToolButton::clicked, this, [this] {
        setDockVisible(m_panelDock, true);
        if (m_bottom && m_problemsPage)
            m_bottom->setCurrentWidget(m_problemsPage);
    });

    m_interpreterButton = new QToolButton(this);
    m_interpreterButton->setObjectName(QStringLiteral("InterpreterButton"));
    m_interpreterButton->setText(QStringLiteral("no interpreter"));
    m_interpreterButton->setToolTip(QStringLiteral("Click to choose a Python environment"));
    m_interpreterButton->setAutoRaise(true);
    connect(m_interpreterButton, &QToolButton::clicked, this, &MainWindow::showEnvironments);

    statusBar()->addWidget(m_positionLabel);
    statusBar()->addWidget(m_languageLabel);
    statusBar()->addWidget(m_stateLabel);
    statusBar()->addPermanentWidget(m_problemsButton);
    statusBar()->addPermanentWidget(m_lspLabel);
    statusBar()->addPermanentWidget(m_interpreterButton);

    m_statusTimer = new QTimer(this);
    m_statusTimer->setSingleShot(true);
    connect(m_statusTimer, &QTimer::timeout, this, [this] {
        m_stateLabel->setText(m_running ? QStringLiteral("Running...") : QStringLiteral("Ready"));
    });
}

void MainWindow::createFindBar()
{
    m_findBar = new QToolBar(QStringLiteral("Find"), this);
    m_findBar->setObjectName(QStringLiteral("FindToolBar"));
    m_findBar->setMovable(false);
    addToolBar(Qt::TopToolBarArea, m_findBar);
    m_findBar->hide();

    m_findEdit = new QLineEdit(this);
    m_findEdit->setPlaceholderText(QStringLiteral("Find"));
    m_findEdit->setMinimumWidth(220);
    m_findBar->addWidget(m_findEdit);

    m_caseCheck = new QCheckBox(QStringLiteral("Aa"), this);
    m_caseCheck->setToolTip(QStringLiteral("Match case"));
    m_findBar->addWidget(m_caseCheck);

    m_wordCheck = new QCheckBox(QStringLiteral("Word"), this);
    m_wordCheck->setToolTip(QStringLiteral("Whole words only"));
    m_findBar->addWidget(m_wordCheck);

    m_findPreviousAction = m_findBar->addAction(
        Icons::get({ QStringLiteral("go-previous"), QStringLiteral("go-up") }, QStyle::SP_ArrowBack),
        QStringLiteral("Previous"));
    m_findNextAction = m_findBar->addAction(
        Icons::get({ QStringLiteral("go-next"), QStringLiteral("go-down") }, QStyle::SP_ArrowForward),
        QStringLiteral("Next"));

    m_replaceEdit = new QLineEdit(this);
    m_replaceEdit->setPlaceholderText(QStringLiteral("Replace with"));
    m_replaceEdit->setMinimumWidth(180);
    m_findBar->addWidget(m_replaceEdit);
    m_replaceAction = m_findBar->addAction(QStringLiteral("Replace"));
    m_replaceAllAction = m_findBar->addAction(QStringLiteral("Replace All"));

    QAction *closeAction = m_findBar->addAction(QStringLiteral("\u2715"));
    closeAction->setToolTip(QStringLiteral("Close (Esc)"));
    auto *escapeAction = new QAction(this);
    escapeAction->setShortcut(Qt::Key_Escape);
    escapeAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    m_findBar->addAction(escapeAction);
    connect(escapeAction, &QAction::triggered, this, [this] { m_findBar->hide(); });
    connect(closeAction, &QAction::triggered, this, [this] { m_findBar->hide(); });

    connect(m_findEdit, &QLineEdit::returnPressed, this, [this] { performFind(false); });
    connect(m_findEdit, &QLineEdit::textChanged, this, &MainWindow::updateFindBar);
    connect(m_caseCheck, &QCheckBox::toggled, this, &MainWindow::updateFindBar);
    connect(m_wordCheck, &QCheckBox::toggled, this, &MainWindow::updateFindBar);
    connect(m_findNextAction, &QAction::triggered, this, [this] { performFind(false); });
    connect(m_findPreviousAction, &QAction::triggered, this, [this] { performFind(true); });
    connect(m_replaceAction, &QAction::triggered, this, &MainWindow::replaceOne);
    connect(m_replaceAllAction, &QAction::triggered, this, &MainWindow::replaceAllOccurrences);
}

void MainWindow::createPreview()
{
    m_preview = new QTextBrowser(this);
    m_preview->setObjectName(QStringLiteral("MarkdownPreview"));
    m_preview->setReadOnly(true);
    m_preview->setOpenExternalLinks(true);
    m_preview->setPlaceholderText(
        QStringLiteral("Open a .md or .mdx file to see its rendered preview here. Edit in the "
                       "source editor — Ctrl+S saves; the preview follows as you type."));

    m_previewDock = new QDockWidget(QStringLiteral("Preview"), this);
    m_previewDock->setObjectName(QStringLiteral("MarkdownPreviewDock"));
    m_previewDock->setWidget(m_preview);
    m_previewDock->setMinimumWidth(220);
    addDockWidget(Qt::RightDockWidgetArea, m_previewDock);
    m_previewDock->hide();
    connect(m_previewDock, &QDockWidget::visibilityChanged, this, [this](bool visible) {
        if (m_previewAction && m_previewAction->isChecked() != visible)
            m_previewAction->setChecked(visible);
    });

    m_previewTimer = new QTimer(this);
    m_previewTimer->setSingleShot(true);
    m_previewTimer->setInterval(300);
    connect(m_previewTimer, &QTimer::timeout, this, &MainWindow::refreshPreview);
}

void MainWindow::togglePreview(bool on)
{
    if (!m_previewDock)
        return;
    m_previewDock->setVisible(on);
    // Keep every tab's Preview button in sync with the dock.
    for (int index = 0; index < m_tabs->count(); ++index) {
        QWidget *page = m_tabs->widget(index);
        updateBreadcrumb(page, editorIn(page));
    }
    if (on) {
        refreshPreview();
        Motion::fadeIn(m_preview, motionMs(160));
    }
}

void MainWindow::refreshPreview()
{
    CodeEditor *editor = currentEditor();
    if (!editor || !m_preview)
        return;
    QString source = editor->toPlainText();

    // MDX reader: QTextDocument renders CommonMark, so drop the MDX-only
    // surface (imports/exports, JSX tags, {expressions}) before rendering.
    if (const LanguageSpec *language = currentLanguage();
        language && language->id == QLatin1String("mdx")) {
        QStringList kept;
        for (const QString &line : source.split(QLatin1Char('\n'))) {
            const QString trimmed = line.trimmed();
            if (trimmed.startsWith(QLatin1String("import "))
                || trimmed.startsWith(QLatin1String("import{"))
                || trimmed.startsWith(QLatin1String("export default"))
                || trimmed.startsWith(QLatin1String("export {")))
                continue;
            kept.append(line);
        }
        source = kept.join(QLatin1Char('\n'));
        source.replace(QRegularExpression(QStringLiteral(R"(</?[A-Za-z][\w.]*[^>\n]*>)")),
                       QStringLiteral(""));
        source.replace(QRegularExpression(QStringLiteral(R"(\{[^{}]*\})")), QStringLiteral(""));
    }

    QTextDocument *document = m_preview->document();
    const QString base = editor->fileName().isEmpty()
        ? m_projectRoot
        : QFileInfo(editor->fileName()).absolutePath();
    document->setBaseUrl(QUrl::fromLocalFile(base.isEmpty() ? QDir::homePath() : base));

    // Keep the reader's place while typing in the source editor.
    auto *bar = m_preview->verticalScrollBar();
    const int savedScroll = bar ? bar->value() : 0;
    document->setMarkdown(source);
    if (bar)
        bar->setValue(savedScroll);
}

int MainWindow::problemsCount() const
{
    int count = 0;
    for (auto it = m_diagnostics.constBegin(); it != m_diagnostics.constEnd(); ++it)
        count += it.value().size();
    for (const QString &line : m_toolProblems.split(QLatin1Char('\n'))) {
        const QString trimmed = line.trimmed();
        // Banner lines added by runTool/onToolFinished are not problems.
        if (trimmed.isEmpty() || trimmed.startsWith(QChar(0x25B6))
            || trimmed.startsWith(QChar(0x2713)) || trimmed.startsWith(QChar(0x2717)))
            continue;
        ++count;
    }
    return count;
}

