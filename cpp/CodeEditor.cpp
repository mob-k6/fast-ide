#include "CodeEditor.h"

#include <QAbstractItemView>
#include <QCompleter>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QEvent>
#include <QMimeData>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QRegularExpression>
#include <QStringListModel>
#include <QTextBlock>
#include <QTextDocument>
#include <QToolTip>

#include "CodeHighlighter.h"

static QChar closerFor(QChar opener);
static QChar openerFor(QChar closer);

class LineNumberArea : public QWidget
{
public:
    explicit LineNumberArea(CodeEditor *editor)
        : QWidget(editor)
        , m_editor(editor)
    {
    }

    QSize sizeHint() const override { return QSize(m_editor->gutterWidth(), 0); }

protected:
    void paintEvent(QPaintEvent *event) override { m_editor->lineNumberAreaPaintEvent(event); }

private:
    CodeEditor *m_editor;
};

CodeEditor::CodeEditor(const EditorColors &colors, QWidget *parent)
    : QPlainTextEdit(parent)
    , m_colors(colors)
{
    m_lineNumberArea = new LineNumberArea(this);
    m_highlighter = new CodeHighlighter(document(), colors);

    setLineWrapMode(QPlainTextEdit::NoWrap);
    setTabChangesFocus(false);
    setCenterOnScroll(true);
    setCursorWidth(2);

    QFont editorFont(Theme::monoFontFamily());
    editorFont.setPointSize(11);
    editorFont.setStyleHint(QFont::Monospace);
    setFont(editorFont);

    setColors(colors);

    connect(this, &QPlainTextEdit::blockCountChanged, this, &CodeEditor::updateGutterWidth);
    connect(this, &QPlainTextEdit::updateRequest, this, &CodeEditor::updateGutter);
    connect(this, &QPlainTextEdit::cursorPositionChanged, this, &CodeEditor::refreshHighlights);
    connect(this, &QPlainTextEdit::cursorPositionChanged, this, [this] {
        const QTextCursor cursor = textCursor();
        emit cursorMoved(cursor.blockNumber() + 1, cursor.positionInBlock() + 1);
    });
    connect(this, &QPlainTextEdit::textChanged, this, &CodeEditor::onTextChanged);

    m_completerModel = new QStringListModel(this);
    m_completer = new QCompleter(m_completerModel, this);
    // The viewport is the focus/event widget in a QPlainTextEdit; binding
    // the completer there is what makes the popup track focus and keys.
    m_completer->setWidget(viewport());
    m_completer->setCompletionMode(QCompleter::PopupCompletion);
    m_completer->setCaseSensitivity(Qt::CaseInsensitive);
    connect(m_completer, QOverload<const QString &>::of(&QCompleter::activated), this,
            &CodeEditor::insertCompletion);

    // Hover needs mouse-move events without a button held; plain widget
    // overrides never see them, so watch the viewport instead.
    viewport()->setMouseTracking(true);
    viewport()->installEventFilter(this);

    updateGutterWidth();
}

void CodeEditor::setColors(const EditorColors &colors)
{
    m_colors = colors;
    QPalette pal = palette();
    pal.setColor(QPalette::Base, colors.background);
    pal.setColor(QPalette::Text, colors.text);
    pal.setColor(QPalette::Highlight, colors.selection);
    pal.setColor(QPalette::HighlightedText, colors.text);
    setPalette(pal);
    // QPlainTextEdit paints from the viewport palette, not the widget's;
    // without this, editor background/text colours never show.
    viewport()->setPalette(pal);
    m_highlighter->setColors(colors);
    m_lineNumberArea->update();
    refreshHighlights();
}

void CodeEditor::setLanguage(const LanguageSpec &language)
{
    m_language = language;
    m_highlighter->setLanguage(language);
}

void CodeEditor::setTabWidth(int width)
{
    m_tabWidth = qBound(1, width, 16);
    setTabStopDistance(fontMetrics().horizontalAdvance(QLatin1Char(' ')) * m_tabWidth);
}

void CodeEditor::setUseSpaces(bool useSpaces) { m_useSpaces = useSpaces; }

void CodeEditor::setEditorFont(const QString &family, int pointSize)
{
    QFont editorFont(family);
    editorFont.setPointSize(qBound(6, pointSize, 42));
    editorFont.setStyleHint(QFont::Monospace);
    setFont(editorFont);
    setTabStopDistance(fontMetrics().horizontalAdvance(QLatin1Char(' ')) * m_tabWidth);
    // Airier line height, applied once per font change (not per keystroke).
    for (QTextBlock block = document()->begin(); block.isValid(); block = block.next()) {
        QTextBlockFormat format = block.blockFormat();
        format.setLineHeight(125, QTextBlockFormat::ProportionalHeight);
        QTextCursor cursor(block);
        cursor.setBlockFormat(format);
    }
    updateGutterWidth();
}

void CodeEditor::applyWordWrap(bool wrap)
{
    setLineWrapMode(wrap ? QPlainTextEdit::WidgetWidth : QPlainTextEdit::NoWrap);
}

QString CodeEditor::displayName() const
{
    if (m_fileName.isEmpty())
        return QStringLiteral("untitled.py");
    const int slash = m_fileName.lastIndexOf(QLatin1Char('/'));
    return slash >= 0 ? m_fileName.mid(slash + 1) : m_fileName;
}

void CodeEditor::setFileName(const QString &fileName)
{
    m_fileName = fileName;
    emit fileNameChanged();
}

int CodeEditor::gutterWidth() const
{
    const int digits = QString::number(qMax(1, blockCount())).length();
    return foldMarkerWidth() + 14 + fontMetrics().horizontalAdvance(QLatin1Char('9')) * digits;
}

int CodeEditor::indentationOf(const QTextBlock &block) const
{
    int width = 0;
    const QString text = block.text();
    for (const QChar character : text) {
        if (character == QLatin1Char(' '))
            ++width;
        else if (character == QLatin1Char('\t'))
            width += m_tabWidth;
        else
            break;
    }
    return width;
}

QString CodeEditor::indentUnit() const
{
    return m_useSpaces ? QString(m_tabWidth, QLatin1Char(' ')) : QStringLiteral("\t");
}

QString CodeEditor::leadingWhitespace(const QString &text) const
{
    int index = 0;
    while (index < text.size() && (text.at(index) == QLatin1Char(' ') || text.at(index) == QLatin1Char('\t')))
        ++index;
    return text.left(index);
}

bool CodeEditor::isFoldStart(const QTextBlock &block) const
{
    if (block.text().trimmed().isEmpty())
        return false;
    const int indent = indentationOf(block);
    QTextBlock next = block.next();
    while (next.isValid() && next.text().trimmed().isEmpty())
        next = next.next();
    return next.isValid() && indentationOf(next) > indent;
}

void CodeEditor::toggleFold(const QTextBlock &block)
{
    const int number = block.blockNumber();
    const bool folding = !m_foldedBlocks.contains(number);
    const int baseIndent = indentationOf(block);

    if (folding) {
        m_foldedBlocks.insert(number);
        for (QTextBlock child = block.next(); child.isValid(); child = child.next()) {
            if (indentationOf(child) <= baseIndent && !child.text().trimmed().isEmpty())
                break;
            child.setVisible(false);
        }
    } else {
        m_foldedBlocks.remove(number);
        for (QTextBlock child = block.next(); child.isValid(); child = child.next()) {
            if (indentationOf(child) <= baseIndent && !child.text().trimmed().isEmpty())
                break;
            child.setVisible(true);
        }
    }
    viewport()->update();
    m_lineNumberArea->update();
    updateGutterWidth();
}

void CodeEditor::clearFolds()
{
    if (m_foldedBlocks.isEmpty())
        return;
    m_foldedBlocks.clear();
    // shortcut: folds only survive while the document is untouched.
    for (QTextBlock block = document()->firstBlock(); block.isValid(); block = block.next()) {
        if (!block.isVisible())
            block.setVisible(true);
    }
    viewport()->update();
    m_lineNumberArea->update();
}

void CodeEditor::foldAll()
{
    for (QTextBlock block = document()->firstBlock(); block.isValid(); block = block.next()) {
        if (block.isVisible() && isFoldStart(block) && !m_foldedBlocks.contains(block.blockNumber()))
            toggleFold(block);
    }
}

void CodeEditor::unfoldAll() { clearFolds(); }

void CodeEditor::goToLine(int line)
{
    const QTextBlock block = document()->findBlockByNumber(qMax(0, line - 1));
    if (!block.isValid())
        return;
    QTextCursor cursor(block);
    setTextCursor(cursor);
    centerCursor();
}

void CodeEditor::goToPosition(int line, int column)
{
    const QTextBlock block = document()->findBlockByNumber(qMax(0, line));
    if (!block.isValid())
        return;
    QTextCursor cursor(block);
    cursor.setPosition(qMin(block.position() + qMax(0, column), block.position() + block.length()));
    setTextCursor(cursor);
    centerCursor();
    setFocus();
}

void CodeEditor::setDiagnostics(const QList<LspDiagnostic> &diagnostics)
{
    m_diagnostics = diagnostics;
    m_diagnosticLines.clear();
    for (const LspDiagnostic &diagnostic : diagnostics) {
        if (diagnostic.severity != 1 && diagnostic.severity != 2)
            continue;
        const int line = qMax(0, diagnostic.startLine);
        const int worst = m_diagnosticLines.value(line, diagnostic.severity);
        m_diagnosticLines.insert(line, qMin(worst, diagnostic.severity));
    }
    if (m_lineNumberArea)
        m_lineNumberArea->update();
    refreshHighlights();
}

bool CodeEditor::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == viewport()) {
        if (event->type() == QEvent::MouseMove) {
            auto *mouse = static_cast<QMouseEvent *>(event);
            if (mouse->buttons() == Qt::NoButton) {
                const QTextCursor cursor = cursorForPosition(mouse->pos());
                const int line = cursor.blockNumber();
                const int column = cursor.position() - cursor.block().position();
                if (line != m_hoverLine || column != m_hoverColumn) {
                    m_hoverLine = line;
                    m_hoverColumn = column;
                    emit hoverRequested(line, column);
                }
            }
        } else if (event->type() == QEvent::Leave) {
            m_hoverLine = -1;
            m_hoverColumn = -1;
            QToolTip::hideText();
            emit hoverRequested(-1, -1);
        }
    }
    return QPlainTextEdit::eventFilter(watched, event);
}

QTextDocument::FindFlags CodeEditor::findFlags(bool backwards, bool caseSensitive, bool wholeWord) const
{
    QTextDocument::FindFlags flags;
    if (backwards)
        flags |= QTextDocument::FindBackward;
    if (caseSensitive)
        flags |= QTextDocument::FindCaseSensitively;
    if (wholeWord)
        flags |= QTextDocument::FindWholeWords;
    return flags;
}

void CodeEditor::findNext(const QString &needle, bool backwards, bool caseSensitive, bool wholeWord)
{
    if (needle.isEmpty())
        return;
    const auto flags = findFlags(backwards, caseSensitive, wholeWord);
    QTextCursor found = document()->find(needle, textCursor(), flags);
    if (found.isNull()) {
        QTextCursor start = backwards ? QTextCursor(document()->lastBlock()) : QTextCursor(document());
        found = document()->find(needle, start, flags);
    }
    if (!found.isNull()) {
        setTextCursor(found);
        centerCursor();
    }
}

bool CodeEditor::replaceCurrent(const QString &needle, const QString &replacement, bool caseSensitive,
                                bool wholeWord)
{
    QTextCursor cursor = textCursor();
    const QString selected = cursor.selectedText();
    const Qt::CaseSensitivity sensitivity = caseSensitive ? Qt::CaseSensitive : Qt::CaseInsensitive;
    if (cursor.hasSelection() && selected.compare(needle, sensitivity) == 0) {
        cursor.insertText(replacement);
        setTextCursor(cursor);
        findNext(needle, false, caseSensitive, wholeWord);
        return true;
    }
    findNext(needle, false, caseSensitive, wholeWord);
    return false;
}

int CodeEditor::replaceAll(const QString &needle, const QString &replacement, bool caseSensitive,
                           bool wholeWord)
{
    if (needle.isEmpty())
        return 0;
    const auto flags = findFlags(false, caseSensitive, wholeWord);
    QTextCursor cursor(document());
    int count = 0;
    cursor.beginEditBlock();
    for (;;) {
        QTextCursor found = document()->find(needle, cursor, flags);
        if (found.isNull())
            break;
        found.insertText(replacement);
        cursor = found;
        ++count;
    }
    cursor.endEditBlock();
    return count;
}

void CodeEditor::setSearchHighlight(const QString &needle, bool caseSensitive)
{
    m_searchText = needle;
    m_searchCaseSensitive = caseSensitive;
    refreshHighlights();
}

void CodeEditor::refreshHighlights()
{
    QList<QTextEdit::ExtraSelection> selections;

    QTextEdit::ExtraSelection currentLine;
    currentLine.format.setBackground(m_colors.currentLine);
    currentLine.format.setProperty(QTextFormat::FullWidthSelection, true);
    currentLine.cursor = textCursor();
    currentLine.cursor.clearSelection();
    selections.append(currentLine);

    if (!m_searchText.isEmpty()) {
        const auto flags = findFlags(false, m_searchCaseSensitive, false);
        QTextCursor match = document()->find(m_searchText, 0, flags);
        int matches = 0;
        while (!match.isNull() && matches < 1000) {
            QTextEdit::ExtraSelection selection;
            selection.format.setBackground(
                m_colors.searchHighlight.isValid() ? m_colors.searchHighlight : m_colors.selection);
            selection.format.setForeground(m_colors.text);
            selection.cursor = match;
            selections.append(selection);
            match = document()->find(m_searchText, match, flags);
            ++matches;
        }
    }

    const QString text = toPlainText();
    int position = textCursor().position();
    static const QString openers = QStringLiteral("([{");
    static const QString closers = QStringLiteral(")]}");
    int bracketPosition = -1;
    QChar bracket;
    if (position > 0 && openers.contains(text.at(position - 1))) {
        bracketPosition = position - 1;
        bracket = text.at(position - 1);
    } else if (position > 0 && closers.contains(text.at(position - 1))) {
        bracketPosition = position - 1;
        bracket = text.at(position - 1);
    } else if (position < text.size()
               && (openers.contains(text.at(position)) || closers.contains(text.at(position)))) {
        bracketPosition = position;
        bracket = text.at(position);
    }

    if (bracketPosition >= 0) {
        int depth = 0;
        int matchPosition = -1;
        const bool forward = openers.contains(bracket);
        const int step = forward ? 1 : -1;
        const QChar partner = forward ? closerFor(bracket) : openerFor(bracket);
        for (int index = bracketPosition; index >= 0 && index < text.size(); index += step) {
            const QChar character = text.at(index);
            if (character == bracket)
                ++depth;
            else if (character == partner) {
                --depth;
                if (depth == 0) {
                    matchPosition = index;
                    break;
                }
            }
        }
        if (matchPosition >= 0) {
            QTextEdit::ExtraSelection match;
            match.format.setBackground(m_colors.bracketMatch);
            match.cursor = QTextCursor(document());
            match.cursor.setPosition(bracketPosition);
            match.cursor.setPosition(bracketPosition + 1, QTextCursor::KeepAnchor);
            selections.append(match);
            QTextEdit::ExtraSelection other = match;
            other.cursor = QTextCursor(document());
            other.cursor.setPosition(matchPosition);
            other.cursor.setPosition(matchPosition + 1, QTextCursor::KeepAnchor);
            selections.append(other);
        }
    }

    for (const LspDiagnostic &diagnostic : m_diagnostics) {
        const QTextBlock start = document()->findBlockByNumber(qMax(0, diagnostic.startLine));
        const QTextBlock end =
            document()->findBlockByNumber(qMax(qMax(0, diagnostic.startLine), diagnostic.endLine));
        if (!start.isValid() || !end.isValid())
            continue;
        const int from = qMin(start.position() + qMax(0, diagnostic.startColumn),
                              start.position() + start.length());
        int to = qMin(end.position() + qMax(0, diagnostic.endColumn),
                      end.position() + end.length());
        if (to <= from)
            to = qMin(from + 1, document()->characterCount());
        if (to <= from)
            continue;
        QTextCursor span(document());
        span.setPosition(from);
        span.setPosition(to, QTextCursor::KeepAnchor);
        QTextEdit::ExtraSelection selection;
        selection.cursor = span;
        selection.format.setUnderlineStyle(QTextCharFormat::WaveUnderline);
        const QColor underline =
            diagnostic.severity == 1
                ? (m_colors.diagnosticError.isValid() ? m_colors.diagnosticError
                                                      : QColor(QStringLiteral("#f48771")))
            : diagnostic.severity == 2
                ? (m_colors.diagnosticWarning.isValid() ? m_colors.diagnosticWarning
                                                        : QColor(QStringLiteral("#e8b93e")))
            : diagnostic.severity == 3
                ? (m_colors.diagnosticInfo.isValid() ? m_colors.diagnosticInfo
                                                     : QColor(QStringLiteral("#3794ff")))
                : QColor(QStringLiteral("#888888"));
        selection.format.setUnderlineColor(underline);
        selections.append(selection);
    }

    setExtraSelections(selections);
}

void CodeEditor::insertCompletion(const QString &word)
{
    const QString insert = m_completionInsert.value(word, word);
    QTextCursor cursor = textCursor();
    const QString text = cursor.block().text();
    const int position = cursor.positionInBlock();
    int start = position;
    while (start > 0 && (text.at(start - 1).isLetterOrNumber() || text.at(start - 1) == QLatin1Char('_')))
        --start;
    cursor.setPosition(cursor.block().position() + start);
    cursor.setPosition(cursor.block().position() + position, QTextCursor::KeepAnchor);
    cursor.insertText(insert);
    setTextCursor(cursor);
}

void CodeEditor::triggerCompletion()
{
    const QTextCursor cursor = textCursor();
    emit completionRequested(cursor.blockNumber(), cursor.position() - cursor.block().position());
}

void CodeEditor::showLocalCompletions()
{
    static const QRegularExpression wordExpression(QStringLiteral("\\b[A-Za-z_][A-Za-z0-9_]{2,}\\b"));
    QStringList words;
    QSet<QString> seen;
    auto iterator = wordExpression.globalMatch(toPlainText());
    while (iterator.hasNext() && words.size() < 3000) {
        const QString word = iterator.next().captured();
        if (!seen.contains(word)) {
            seen.insert(word);
            words.append(word);
        }
    }
    words.sort(Qt::CaseInsensitive);
    m_completionInsert.clear();
    showCompletions(words);
}

void CodeEditor::showExternalCompletions(const QList<CompletionCandidate> &candidates)
{
    m_completionInsert.clear();
    QStringList words;
    for (const CompletionCandidate &candidate : candidates) {
        if (candidate.label.isEmpty())
            continue;
        QString display = candidate.label;
        const QString detail = candidate.detail.section(QLatin1Char('\n'), 0, 0).trimmed();
        if (!detail.isEmpty() && detail != candidate.label)
            display += QStringLiteral("  ") + detail;
        m_completionInsert.insert(display,
                                  candidate.insertText.isEmpty() ? candidate.label : candidate.insertText);
        words.append(display);
    }
    if (!words.isEmpty())
        showCompletions(words);
}

void CodeEditor::showCompletions(const QStringList &displayWords)
{
    m_completerModel->setStringList(displayWords);
    if (displayWords.isEmpty()) {
        m_completer->popup()->hide();
        return;
    }

    const QTextCursor cursor = textCursor();
    const QString text = cursor.block().text();
    const int position = cursor.positionInBlock();
    int start = position;
    while (start > 0 && (text.at(start - 1).isLetterOrNumber() || text.at(start - 1) == QLatin1Char('_')))
        --start;
    m_completer->setCompletionPrefix(text.mid(start, position - start));
    // cursorRect() is only as wide as the cursor itself (2px): the popup
    // inherits that width and collapses to a line. Offer a wide rect so
    // the completer sizes the popup to its longest item.
    QRect rect = cursorRect();
    rect.setWidth(qMax(rect.width(), 320));
    m_completer->complete(rect);
    if (auto *popup = m_completer->popup()) {
        int widest = 0;
        for (const QString &word : displayWords)
            widest = qMax(widest, fontMetrics().horizontalAdvance(word));
        popup->setMinimumWidth(qBound(200, widest + 28, 560));
        if (m_completer->completionModel()->rowCount() > 0)
            popup->setCurrentIndex(m_completer->completionModel()->index(0, 0));
    }
}

void CodeEditor::startMacroRecording()
{
    m_macroSteps.clear();
    m_recordingMacro = true;
}

QStringList CodeEditor::stopMacroRecording()
{
    m_recordingMacro = false;
    const QStringList steps = m_macroSteps;
    m_macroSteps.clear();
    return steps;
}

void CodeEditor::recordMacroStep(QKeyEvent *event)
{
    if (!m_recordingMacro || m_playingMacro)
        return;
    const Qt::KeyboardModifiers modifiers = event->modifiers();
    if (modifiers.testFlag(Qt::ControlModifier) || modifiers.testFlag(Qt::MetaModifier)
        || modifiers.testFlag(Qt::AltModifier))
        return;
    switch (event->key()) {
    case Qt::Key_Return:
    case Qt::Key_Enter:
    case Qt::Key_Tab:
    case Qt::Key_Backtab:
    case Qt::Key_Backspace:
    case Qt::Key_Delete:
    case Qt::Key_Left:
    case Qt::Key_Right:
    case Qt::Key_Up:
    case Qt::Key_Down:
    case Qt::Key_Home:
    case Qt::Key_End:
    case Qt::Key_PageUp:
    case Qt::Key_PageDown:
        m_macroSteps.append(QStringLiteral("k:%1").arg(event->key()));
        return;
    default:
        break;
    }
    if (!event->text().isEmpty())
        m_macroSteps.append(QStringLiteral("t:") + event->text());
}

void CodeEditor::playMacro(const QStringList &steps)
{
    if (steps.isEmpty() || m_playingMacro)
        return;
    m_completer->popup()->hide();
    m_playingMacro = true;
    QTextCursor edit(document());
    edit.beginEditBlock();
    for (const QString &step : steps) {
        if (step.startsWith(QLatin1String("t:"))) {
            const QString text = step.mid(2);
            const int key = text.size() == 1 ? text.at(0).toUpper().unicode() : Qt::Key_unknown;
            QKeyEvent event(QEvent::KeyPress, key, Qt::NoModifier, text);
            keyPressEvent(&event);
        } else if (step.startsWith(QLatin1String("k:"))) {
            bool ok = false;
            const int key = step.mid(2).toInt(&ok);
            if (!ok)
                continue;
            QKeyEvent event(QEvent::KeyPress, key, Qt::NoModifier, QString());
            keyPressEvent(&event);
        }
    }
    edit.endEditBlock();
    m_playingMacro = false;
}

void CodeEditor::lineNumberAreaPaintEvent(QPaintEvent *event)
{
    QPainter painter(m_lineNumberArea);
    painter.fillRect(event->rect(), m_colors.gutterBackground);

    QTextBlock block = firstVisibleBlock();
    int blockNumber = block.blockNumber();
    int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
    int bottom = top + qRound(blockBoundingRect(block).height());

    QFont markerFont = font();
    markerFont.setPointSizeF(qMax(6.0, font().pointSizeF() - 2));
    QFont activeFont = font();
    activeFont.setBold(true);
    const QColor activePen = m_colors.gutterActiveText.isValid() ? m_colors.gutterActiveText
                                                                  : m_colors.text;
    const int currentLine = textCursor().blockNumber();

    while (block.isValid() && top <= event->rect().bottom()) {
        if (block.isVisible() && bottom >= event->rect().top()) {
            const bool isCurrent = blockNumber == currentLine;
            painter.setFont(isCurrent ? activeFont : font());
            painter.setPen(isCurrent ? activePen : m_colors.gutterText);
            painter.drawText(foldMarkerWidth() + 2, top, m_lineNumberArea->width() - foldMarkerWidth() - 6,
                             fontMetrics().height(), Qt::AlignRight,
                             QString::number(blockNumber + 1));

            const int severity = m_diagnosticLines.value(blockNumber, 0);
            if (severity == 1 || severity == 2) {
                const QColor dot = severity == 1
                    ? (m_colors.diagnosticError.isValid() ? m_colors.diagnosticError
                                                          : QColor(QStringLiteral("#f48771")))
                    : (m_colors.diagnosticWarning.isValid() ? m_colors.diagnosticWarning
                                                            : QColor(QStringLiteral("#e2c08d")));
                painter.setPen(Qt::NoPen);
                painter.setBrush(dot);
                painter.drawEllipse(QPointF(foldMarkerWidth() / 2.0,
                                            top + fontMetrics().height() / 2.0),
                                    2.5, 2.5);
                painter.setBrush(Qt::NoBrush);
            }

            if (isFoldStart(block)) {
                painter.setFont(markerFont);
                painter.setPen(m_colors.gutterText);
                const QRect markerRect(1, top, foldMarkerWidth() - 1, fontMetrics().height());
                const QString marker = m_foldedBlocks.contains(blockNumber)
                    ? QStringLiteral("\u25B6")
                    : QStringLiteral("\u25BC");
                painter.drawText(markerRect, Qt::AlignCenter, marker);
            }
        }
        block = block.next();
        top = bottom;
        bottom = top + qRound(blockBoundingRect(block).height());
        ++blockNumber;
    }
}

void CodeEditor::updateGutterWidth()
{
    setViewportMargins(gutterWidth(), 0, 0, 0);
}

void CodeEditor::updateGutter(const QRect &rect, int dy)
{
    if (dy)
        m_lineNumberArea->scroll(0, dy);
    else
        m_lineNumberArea->update(0, rect.y(), m_lineNumberArea->width(), rect.height());

    if (rect.contains(viewport()->rect()))
        updateGutterWidth();
}

void CodeEditor::resizeEvent(QResizeEvent *event)
{
    QPlainTextEdit::resizeEvent(event);
    const QRect area = contentsRect();
    m_lineNumberArea->setGeometry(QRect(area.left(), area.top(), gutterWidth(), area.height()));
}

void CodeEditor::onTextChanged()
{
    clearFolds();
    refreshHighlights();
}

void CodeEditor::dragEnterEvent(QDragEnterEvent *event)
{
    const QMimeData *mime = event->mimeData();
    if (mime->hasFormat(QStringLiteral("application/x-fastide-palette")) || mime->hasUrls()) {
        event->acceptProposedAction();
        return;
    }
    QPlainTextEdit::dragEnterEvent(event);
}

void CodeEditor::dropEvent(QDropEvent *event)
{
    const QMimeData *mime = event->mimeData();
    const QTextCursor cursor = cursorForPosition(event->position().toPoint());
    const int line = cursor.blockNumber();
    const int column = cursor.position() - cursor.block().position();
    if (mime->hasFormat(QStringLiteral("application/x-fastide-palette"))) {
        emit paletteDropRequested(QString::fromUtf8(mime->data(QStringLiteral("application/x-fastide-palette"))),
                                  line, column);
        event->acceptProposedAction();
        return;
    }
    if (mime->hasUrls()) {
        QStringList paths;
        for (const QUrl &url : mime->urls()) {
            if (url.isLocalFile())
                paths.append(url.toLocalFile());
        }
        if (!paths.isEmpty()) {
            emit filesDropped(paths, line, column);
            event->acceptProposedAction();
            return;
        }
    }
    QPlainTextEdit::dropEvent(event);
}

void CodeEditor::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && event->pos().x() < foldMarkerWidth()) {
        const QTextBlock block = cursorForPosition(event->pos()).block();
        if (isFoldStart(block)) {
            toggleFold(block);
            return;
        }
    }
    QPlainTextEdit::mousePressEvent(event);
}

void CodeEditor::keyPressEvent(QKeyEvent *event)
{
    recordMacroStep(event);
    const bool ctrl = event->modifiers().testFlag(Qt::ControlModifier);

    if (ctrl && event->key() == Qt::Key_Slash) {
        toggleComment();
        return;
    }
    if (ctrl && event->key() == Qt::Key_Space) {
        // Accept so the window-level Ctrl+Space action doesn't also fire
        // and restart/replace the popup we are about to show.
        event->accept();
        triggerCompletion();
        return;
    }
    if (event->key() == Qt::Key_Tab) {
        indentSelection(true);
        return;
    }
    if (event->key() == Qt::Key_Backtab) {
        indentSelection(false);
        return;
    }
    if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
        QTextCursor cursor = textCursor();
        if (cursor.hasSelection())
            cursor.removeSelectedText();
        const QString blockText = cursor.block().text();
        QString indent = leadingWhitespace(blockText);
        const QString trimmed = blockText.trimmed();
        const bool pythonStyle = m_language.id == QLatin1String("python");
        if (trimmed.endsWith(QLatin1Char('{'))
            || (pythonStyle && trimmed.endsWith(QLatin1Char(':'))))
            indent += indentUnit();
        cursor.insertText(QStringLiteral("\n") + indent);
        setTextCursor(cursor);
        ensureCursorVisible();
        return;
    }

    const QString typed = event->text();
    if (typed.size() == 1 && !ctrl && !event->modifiers().testFlag(Qt::AltModifier)) {
        const QChar character = typed.at(0);
        static const QString openers = QStringLiteral("([{");
        static const QString quotes = QStringLiteral("\"'");
        QTextCursor cursor = textCursor();

        if (openers.contains(character)) {
            const QChar closer = closerFor(character);
            if (cursor.hasSelection()) {
                const QString selected = cursor.selectedText();
                cursor.insertText(character + selected + closer);
                cursor.setPosition(cursor.position() - 1 - selected.size());
                setTextCursor(cursor);
            } else {
                cursor.insertText(typed + closer);
                cursor.movePosition(QTextCursor::Left);
                setTextCursor(cursor);
            }
            return;
        }
        if (quotes.contains(character)) {
            if (cursor.hasSelection()) {
                const QString selected = cursor.selectedText();
                cursor.insertText(typed + selected + typed);
                cursor.setPosition(cursor.position() - 1 - selected.size());
                setTextCursor(cursor);
                return;
            }
            const QChar previous = cursor.positionInBlock() > 0
                ? cursor.block().text().at(cursor.positionInBlock() - 1)
                : QChar();
            if (!previous.isLetterOrNumber() && previous != QLatin1Char('_'))
                cursor.insertText(typed + typed);
            else
                cursor.insertText(typed);
            cursor.movePosition(QTextCursor::Left);
            setTextCursor(cursor);
            return;
        }
        if (QStringLiteral(")]}").contains(character)) {
            const QString line = cursor.block().text();
            const int positionInBlock = cursor.positionInBlock();
            if (positionInBlock < line.size() && line.at(positionInBlock) == character) {
                cursor.movePosition(QTextCursor::Right);
                setTextCursor(cursor);
                return;
            }
        }
    }

    QPlainTextEdit::keyPressEvent(event);
}

void CodeEditor::toggleComment()
{
    QTextCursor cursor = textCursor();
    int firstBlock = cursor.blockNumber();
    int lastBlock = firstBlock;
    if (cursor.hasSelection()) {
        QTextCursor endCursor(document());
        endCursor.setPosition(cursor.selectionEnd());
        lastBlock = endCursor.blockNumber();
        if (endCursor.positionInBlock() == 0 && lastBlock > firstBlock)
            --lastBlock;
    }

    const QString prefix = m_language.commentPrefix;
    if (prefix.isEmpty())
        return;

    bool allCommented = true;
    for (int number = firstBlock; number <= lastBlock; ++number) {
        const QString text = document()->findBlockByNumber(number).text().trimmed();
        if (!text.isEmpty() && !text.startsWith(prefix))
            allCommented = false;
    }

    QTextCursor edit(document());
    edit.beginEditBlock();
    for (int number = firstBlock; number <= lastBlock; ++number) {
        const QTextBlock block = document()->findBlockByNumber(number);
        const QString text = block.text();
        if (text.trimmed().isEmpty())
            continue;
        edit.setPosition(block.position() + leadingWhitespace(text).size());
        if (allCommented) {
            const bool spaced = text.mid(leadingWhitespace(text).size())
                                    .startsWith(prefix + QLatin1Char(' '));
            edit.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor,
                              prefix.size() + (spaced ? 1 : 0));
            edit.removeSelectedText();
        } else {
            edit.insertText(prefix + QLatin1Char(' '));
        }
    }
    edit.endEditBlock();
}

void CodeEditor::indentSelection(bool forward)
{
    QTextCursor cursor = textCursor();
    const bool hasSelection = cursor.hasSelection();
    const int start = hasSelection ? cursor.selectionStart() : cursor.position();
    const int end = hasSelection ? cursor.selectionEnd() : cursor.position();

    QTextCursor work(document());
    work.setPosition(start);
    work.movePosition(QTextCursor::StartOfBlock);
    const int firstBlock = work.blockNumber();

    QTextCursor endCursor(document());
    endCursor.setPosition(end);
    int lastBlock = endCursor.blockNumber();
    if (hasSelection && endCursor.positionInBlock() == 0 && lastBlock > firstBlock)
        --lastBlock;

    work.beginEditBlock();
    for (;;) {
        if (forward) {
            work.insertText(indentUnit());
        } else {
            const QString text = work.block().text();
            int remove = 0;
            while (remove < text.size() && remove < m_tabWidth && text.at(remove) == QLatin1Char(' '))
                ++remove;
            if (remove == 0 && text.startsWith(QLatin1Char('\t')))
                remove = 1;
            if (remove > 0) {
                work.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor, remove);
                work.removeSelectedText();
            }
        }
        if (work.blockNumber() >= lastBlock || !work.movePosition(QTextCursor::NextBlock))
            break;
    }
    work.endEditBlock();
}

QChar closerFor(QChar opener)
{
    switch (opener.unicode()) {
    case '(':
        return QLatin1Char(')');
    case '[':
        return QLatin1Char(']');
    case '{':
        return QLatin1Char('}');
    default:
        return opener;
    }
}

QChar openerFor(QChar closer)
{
    switch (closer.unicode()) {
    case ')':
        return QLatin1Char('(');
    case ']':
        return QLatin1Char('[');
    case '}':
        return QLatin1Char('{');
    default:
        return closer;
    }
}
