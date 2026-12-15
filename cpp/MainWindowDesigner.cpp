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
void clearLayout(QLayout *layout)
{
    if (!layout)
        return;
    while (QLayoutItem *item = layout->takeAt(0)) {
        if (QLayout *child = item->layout())
            clearLayout(child);
        delete item->widget();
        delete item;
    }
}

// One designer-palette entry: click inserts at the cursor, dragging carries
// the item JSON to the editor, which prompts for fields at the drop point.
class PaletteButton : public QToolButton
{
public:
    explicit PaletteButton(const QJsonObject &item, QWidget *parent)
        : QToolButton(parent)
        , m_item(item)
    {
        setCursor(Qt::PointingHandCursor);
    }

protected:
    void mousePressEvent(QMouseEvent *event) override
    {
        m_press = event->pos();
        QToolButton::mousePressEvent(event);
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        if (!(event->buttons() & Qt::LeftButton)
            || (event->pos() - m_press).manhattanLength() < 12) {
            QToolButton::mouseMoveEvent(event);
            return;
        }
        auto *mime = new QMimeData;
        mime->setData(QStringLiteral("application/x-fastide-palette"),
                      QJsonDocument(m_item).toJson(QJsonDocument::Compact));
        QDrag drag(this);
        drag.setMimeData(mime);
        drag.setPixmap(icon().pixmap(20, 20));
        drag.exec(Qt::CopyAction);
    }

private:
    QJsonObject m_item;
    QPoint m_press;
};
} // namespace

void MainWindow::createDesigner()
{
    auto *container = new QWidget(this);
    container->setObjectName(QStringLiteral("DesignerPanel"));
    m_designerLayout = new QVBoxLayout(container);
    m_designerLayout->setContentsMargins(6, 4, 6, 8);
    m_designerLayout->setSpacing(2);

    auto *scroll = new QScrollArea(this);
    scroll->setObjectName(QStringLiteral("DesignerScroll"));
    scroll->setWidget(container);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);

    m_designerDock = new QDockWidget(QStringLiteral("Designer"), this);
    m_designerDock->setObjectName(QStringLiteral("MarkdownDesignerDock"));
    m_designerDock->setWidget(scroll);
    m_designerDock->setMinimumWidth(220);
    m_designerDock->setTitleBarWidget(new QWidget(m_designerDock));
    addDockWidget(Qt::RightDockWidgetArea, m_designerDock);
    m_designerDock->hide();
    connect(m_designerDock, &QDockWidget::visibilityChanged, this, [this](bool visible) {
        if (m_designerAction && m_designerAction->isChecked() != visible) {
            m_designerAction->blockSignals(true);
            m_designerAction->setChecked(visible);
            m_designerAction->blockSignals(false);
        }
    });
}

void MainWindow::toggleDesigner(bool on)
{
    if (!m_designerDock)
        return;
    m_designerDock->setVisible(on);
    for (int index = 0; index < m_tabs->count(); ++index)
        updateBreadcrumb(m_tabs->widget(index), editorIn(m_tabs->widget(index)));
    if (on) {
        refreshDesignerPalette();
        Motion::fadeIn(m_designerDock->widget(), motionMs(160));
    }
}

void MainWindow::refreshDesignerPalette()
{
    if (!m_designerLayout)
        return;
    CodeEditor *editor = currentEditor();
    const LanguageSpec *language = currentLanguage();
    const QString signature =
        editor ? editor->fileName() + QLatin1Char('|') + (language ? language->id : QString()) : QString();
    if (signature == m_designerSignature)
        return;
    m_designerSignature = signature;

    clearLayout(m_designerLayout);
    QWidget *container = m_designerLayout->parentWidget();
    auto addHint = [this, container](const QString &text) {
        auto *hint = new QLabel(text, container);
        hint->setWordWrap(true);
        hint->setObjectName(QStringLiteral("DesignerHint"));
        m_designerLayout->addWidget(hint);
    };
    if (!editor || !language) {
        addHint(QStringLiteral("Open a Markdown or MDX file to use the designer palette."));
        m_designerLayout->addStretch(1);
        return;
    }

    const QString allowedJson =
        QString::fromUtf8(QJsonDocument(QJsonArray::fromStringList(m_allowedProjectPlugins)).toJson());
    const QJsonObject document =
        QJsonDocument::fromJson(m_plugins.palettes(m_projectRoot, allowedJson).toUtf8()).object();
    const QString extension = QFileInfo(editor->fileName()).suffix().toLower();

    QStringList categories;
    QHash<QString, QList<QJsonObject>> byCategory;
    for (const QJsonValue &paletteValue : document.value(QStringLiteral("palettes")).toArray()) {
        const QJsonObject palette = paletteValue.toObject();
        QStringList languages;
        for (const QJsonValue &value : palette.value(QStringLiteral("languages")).toArray())
            languages.append(value.toString().toLower());
        if (!languages.contains(language->id.toLower()) && !languages.contains(extension)
            && !languages.contains(QStringLiteral("*")))
            continue;
        for (const QJsonValue &itemValue : palette.value(QStringLiteral("items")).toArray()) {
            const QJsonObject item = itemValue.toObject();
            QString category = item.value(QStringLiteral("category")).toString();
            if (category.isEmpty())
                category = QStringLiteral("General");
            if (!categories.contains(category))
                categories.append(category);
            byCategory[category].append(item);
        }
    }

    if (categories.isEmpty()) {
        addHint(QStringLiteral("No designer palette for this file type yet. Install one "
                               "from Tools > Plugin Marketplace (Markdown Designer)."));
        m_designerLayout->addStretch(1);
        return;
    }

    for (const QString &category : categories) {
        auto *heading = new QLabel(category, container);
        heading->setObjectName(QStringLiteral("DesignerCategory"));
        m_designerLayout->addWidget(heading);
        auto *grid = new QGridLayout;
        grid->setContentsMargins(0, 0, 0, 0);
        grid->setSpacing(4);
        const QList<QJsonObject> items = byCategory.value(category);
        for (int i = 0; i < items.size(); ++i) {
            const QJsonObject item = items.at(i);
            auto *button = new PaletteButton(item, container);
            button->setObjectName(QStringLiteral("PaletteButton"));
            const QString iconName = item.value(QStringLiteral("icon")).toString();
            button->setIcon(Icons::get({ iconName.isEmpty() ? QStringLiteral("document-new") : iconName },
                                       QStyle::SP_FileIcon));
            button->setText(item.value(QStringLiteral("label")).toString());
            button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
            const QString templateText = item.value(QStringLiteral("template")).toString();
            button->setToolTip(templateText.section(QLatin1Char('\n'), 0, 1).trimmed());
            connect(button, &QToolButton::clicked, this, [this, item] {
                insertPaletteItemFor(currentEditor(), item, -1, -1);
            });
            grid->addWidget(button, i / 2, i % 2);
        }
        m_designerLayout->addLayout(grid);
    }
    m_designerLayout->addStretch(1);
}

void MainWindow::insertPaletteItemFor(CodeEditor *editor, const QJsonObject &item, int line, int column)
{
    if (!editor)
        return;
    const QString itemLabel = item.value(QStringLiteral("label")).toString();

    QHash<QString, QJsonObject> fieldDefs;
    for (const QJsonValue &field : item.value(QStringLiteral("fields")).toArray())
        fieldDefs.insert(field.toObject().value(QStringLiteral("name")).toString(), field.toObject());

    const QString selection =
        line < 0 ? editor->textCursor().selectedText().replace(QChar(0x2029), QLatin1Char('\n')) : QString();

    const auto promptField = [this, editor, &fieldDefs, &itemLabel](const QString &name) -> std::optional<QString> {
        const QJsonObject def = fieldDefs.value(name);
        const QString kind = def.value(QStringLiteral("kind")).toString(QStringLiteral("text"));
        QString prompt = def.value(QStringLiteral("prompt")).toString();
        if (prompt.isEmpty())
            prompt = name;
        const QString fallback = def.value(QStringLiteral("default")).toString();
        bool ok = false;
        QString value;
        if (kind == QLatin1String("number")) {
            value = QString::number(QInputDialog::getInt(
                this, itemLabel, prompt + QStringLiteral(":"), fallback.toInt(), 0, 100000, 1, &ok));
        } else if (kind == QLatin1String("file")) {
            const QString startDir = editor->fileName().isEmpty()
                ? m_projectRoot
                : QFileInfo(editor->fileName()).absolutePath();
            const QString chosen = QFileDialog::getOpenFileName(this, prompt, startDir);
            if (chosen.isEmpty())
                return std::nullopt;
            const QString base = startDir.isEmpty() ? QDir::homePath() : startDir;
            return QDir(base).relativeFilePath(chosen);
        } else {
            value = QInputDialog::getText(this, itemLabel, prompt + QStringLiteral(":"),
                                          QLineEdit::Normal, fallback, &ok);
        }
        if (!ok)
            return std::nullopt;
        return value;
    };

    QString outText;
    int firstStart = -1;
    int firstLength = 0;

    if (item.value(QStringLiteral("generator")).toString() == QLatin1String("table")) {
        const auto rows = promptField(QStringLiteral("rows"));
        const auto cols = promptField(QStringLiteral("cols"));
        if (!rows || !cols)
            return;
        const int rowCount = qBound(1, rows->toInt(), 50);
        const int colCount = qBound(1, cols->toInt(), 20);
        QStringList header;
        QStringList separator;
        for (int c = 0; c < colCount; ++c) {
            header.append(QStringLiteral("Column %1").arg(c + 1));
            separator.append(QStringLiteral("---"));
        }
        QStringList lines{ QStringLiteral("| ") + header.join(QStringLiteral(" | ")) + QStringLiteral(" |"),
                           QStringLiteral("| ") + separator.join(QStringLiteral(" | ")) + QStringLiteral(" |") };
        const QString emptyRow = QStringLiteral("|") + QString(QStringLiteral("  |")).repeated(colCount);
        for (int r = 0; r < rowCount; ++r)
            lines.append(emptyRow);
        outText = lines.join(QLatin1Char('\n')) + QLatin1Char('\n');
    } else {
        const QString templ = item.value(QStringLiteral("template")).toString();
        static const QRegularExpression tokenRe(QStringLiteral("\\{\\{([A-Za-z0-9_]+)\\}\\}"));
        int last = 0;
        auto match = tokenRe.globalMatch(templ);
        while (match.hasNext()) {
            const QRegularExpressionMatch m = match.next();
            outText += templ.mid(last, m.capturedStart() - last);
            const QString name = m.captured(1);
            QString value;
            if (name == QLatin1String("selection") && !selection.isEmpty()) {
                value = selection;
            } else {
                const auto prompted = promptField(name);
                if (!prompted)
                    return;
                value = *prompted;
            }
            if (firstStart < 0) {
                firstStart = outText.size();
                firstLength = value.size();
            }
            outText += value;
            last = m.capturedEnd();
        }
        outText += templ.mid(last);
    }

    QTextCursor cursor = editor->textCursor();
    if (line >= 0) {
        const QTextBlock block = editor->document()->findBlockByNumber(qMax(0, line));
        if (!block.isValid())
            return;
        cursor = QTextCursor(block);
        cursor.setPosition(qMin(block.position() + qMax(0, column), block.position() + block.length()));
    }
    const int insertPosition = cursor.position();
    cursor.insertText(outText);
    if (firstStart >= 0) {
        cursor.setPosition(insertPosition + firstStart);
        if (firstLength > 0)
            cursor.setPosition(insertPosition + firstStart + firstLength, QTextCursor::KeepAnchor);
    }
    editor->setTextCursor(cursor);
    editor->setFocus();
}

