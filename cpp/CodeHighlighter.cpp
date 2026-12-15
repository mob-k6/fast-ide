#include "CodeHighlighter.h"

#include <QRegularExpression>

namespace
{
QTextCharFormat styled(const QColor &color, bool italic = false, bool bold = false)
{
    QTextCharFormat result;
    result.setForeground(color);
    result.setFontItalic(italic);
    result.setFontWeight(bold ? QFont::Bold : QFont::Normal);
    return result;
}

QString wordsPattern(const QStringList &words)
{
    if (words.isEmpty())
        return QString();
    return QStringLiteral("\\b(?:%1)\\b").arg(words.join(QLatin1Char('|')));
}
} // namespace

CodeHighlighter::CodeHighlighter(QTextDocument *document, const EditorColors &colors)
    : QSyntaxHighlighter(document)
{
    setColors(colors);
}

void CodeHighlighter::setColors(const EditorColors &colors)
{
    m_colors = colors;
    m_keyword = styled(colors.keyword, false, true);
    m_builtin = styled(colors.builtin);
    m_string = styled(colors.string);
    m_comment = styled(colors.comment, true);
    m_number = styled(colors.number);
    m_function = styled(colors.function);
    m_directive = styled(colors.decorator, true);
    rebuildRules();
}

void CodeHighlighter::setLanguage(const LanguageSpec &language)
{
    m_language = language;
    rebuildRules();
}

bool CodeHighlighter::isMarkdown() const
{
    return m_language.id == QLatin1String("markdown") || m_language.id == QLatin1String("mdx");
}

void CodeHighlighter::rebuildRules()
{
    m_rules.clear();

    // Markdown/MDX are highlighted by highlightMarkdownBlock(); the generic
    // keyword/number rules would only add noise to prose.
    if (isMarkdown()) {
        rehighlight();
        return;
    }

    const QString keywords = wordsPattern(m_language.keywords);
    if (!keywords.isEmpty())
        m_rules.append({ QRegularExpression(keywords), m_keyword });
    const QString builtins = wordsPattern(m_language.builtins);
    if (!builtins.isEmpty())
        m_rules.append({ QRegularExpression(builtins), m_builtin });

    m_rules.append({ QRegularExpression(QStringLiteral(
                         "\\b(?:0[xX][0-9a-fA-F_]+|0[bB][01_]+|\\d[\\d_]*(?:\\.[\\d_]*)?"
                         "(?:[eE][+-]?\\d+)?[uUlLfFjJ]*)\\b")),
                     m_number });

    if (m_language.id == QLatin1String("python")) {
        m_rules.append({ QRegularExpression(QStringLiteral("\\b(?:self|cls)\\b")),
                         styled(m_colors.selfName, true) });
        m_rules.append({ QRegularExpression(QStringLiteral("^\\s*@[\\w.]+")), m_directive });
        m_rules.append({ QRegularExpression(QStringLiteral("\\b(?:def|class)\\s+(\\w+)")), m_function });
    } else if (!m_language.blockCommentStart.isEmpty()) {
        // Preprocessor lines: #include, #define, ...
        m_rules.append({ QRegularExpression(QStringLiteral("^\\s*#\\s*\\w+")), m_directive });
        m_rules.append(
            { QRegularExpression(QStringLiteral("\\b([A-Za-z_]\\w*)\\s*(?=\\()")), m_function });
    }

    rehighlight();
}

bool CodeHighlighter::insideSpans(int position, const QVector<QPair<int, int>> &spans) const
{
    for (const auto &span : spans) {
        if (position >= span.first && position < span.second)
            return true;
    }
    return false;
}

void CodeHighlighter::mark(int start, int end, const QTextCharFormat &format,
                           QVector<QPair<int, int>> &spans)
{
    if (end <= start)
        return;
    setFormat(start, end - start, format);
    spans.append({ start, end });
}

void CodeHighlighter::highlightStrings(const QString &text, int from,
                                       const QVector<QPair<int, int>> &commentSpans,
                                       QVector<QPair<int, int>> &spans)
{
    static const QRegularExpression stringExpression(
        QStringLiteral(R"((?:[rRbBuUfFL]{0,2})("([^"\\]|\\.)*"|'([^'\\]|\\.)*'))"));
    auto iterator = stringExpression.globalMatch(text, from);
    while (iterator.hasNext()) {
        const auto match = iterator.next();
        if (insideSpans(match.capturedStart(), commentSpans))
            continue;
        mark(match.capturedStart(), match.capturedStart() + match.capturedLength(), m_string, spans);
    }
}

void CodeHighlighter::applyRules(const QString &text, int from, int to)
{
    const QString slice = text.mid(from, to - from);
    for (const auto &rule : m_rules) {
        auto iterator = rule.first.globalMatch(slice);
        while (iterator.hasNext()) {
            const auto match = iterator.next();
            if (match.lastCapturedIndex() >= 1 && match.capturedLength(1) > 0) {
                setFormat(from + match.capturedStart(1), match.capturedLength(1), rule.second);
            } else {
                setFormat(from + match.capturedStart(), match.capturedLength(), rule.second);
            }
        }
    }
}

void CodeHighlighter::applyMarkdownInline(const QString &text, const QRegularExpression &pattern,
                                          const QTextCharFormat &format, int capture)
{
    auto iterator = pattern.globalMatch(text);
    while (iterator.hasNext()) {
        const auto match = iterator.next();
        const int group = capture > 0 && match.capturedLength(capture) > 0 ? capture : 0;
        setFormat(match.capturedStart(group), match.capturedLength(group), format);
    }
}

void CodeHighlighter::highlightMarkdownBlock(const QString &text)
{
    const bool mdx = m_language.id == QLatin1String("mdx");
    const QString trimmed = text.trimmed();
    const auto fenceRun = [](const QString &t) {
        if (t.isEmpty() || (t.at(0) != QLatin1Char('`') && t.at(0) != QLatin1Char('~')))
            return 0;
        int count = 0;
        while (count < t.size() && t.at(count) == t.at(0))
            ++count;
        return count >= 3 ? count : 0;
    };

    QTextCharFormat codeBlock = styled(m_colors.text);
    codeBlock.setBackground(m_colors.currentLine);
    QTextCharFormat fence = styled(m_colors.decorator, true);
    fence.setBackground(m_colors.currentLine);

    // YAML front matter between --- lines at the very top of the file.
    if (previousBlockState() == InFrontMatter) {
        if (trimmed == QLatin1String("---") || trimmed == QLatin1String("...")) {
            setFormat(0, text.length(), styled(m_colors.decorator));
            setCurrentBlockState(Normal);
        } else {
            setFormat(0, text.length(), styled(m_colors.string));
            setCurrentBlockState(InFrontMatter);
        }
        return;
    }
    if (currentBlock().blockNumber() == 0 && trimmed == QLatin1String("---")) {
        setFormat(0, text.length(), styled(m_colors.decorator));
        setCurrentBlockState(InFrontMatter);
        return;
    }

    if (previousBlockState() == InFencedCode) {
        setFormat(0, text.length(), codeBlock);
        setCurrentBlockState(fenceRun(trimmed) > 0 ? Normal : InFencedCode);
        return;
    }
    if (fenceRun(trimmed) > 0) {
        setFormat(0, text.length(), fence);
        setCurrentBlockState(InFencedCode);
        return;
    }
    setCurrentBlockState(Normal);

    const QTextCharFormat heading = styled(m_colors.keyword, false, true);
    const QTextCharFormat strong = styled(m_colors.text, false, true);
    const QTextCharFormat emphasis = styled(m_colors.text, true);
    QTextCharFormat link = styled(m_colors.builtin);
    link.setFontUnderline(true);
    QTextCharFormat inlineCode = styled(m_colors.string);
    inlineCode.setBackground(m_colors.currentLine);

    // Whole-line structure first; inline passes below overwrite parts of it.
    applyMarkdownInline(text, QRegularExpression(QStringLiteral(R"(^#{1,6}\s+.*$)")), heading);
    applyMarkdownInline(text, QRegularExpression(QStringLiteral(R"(^\s*([-*_])(\s*\1){2,}\s*$)")),
                        styled(m_colors.decorator, true));
    applyMarkdownInline(text, QRegularExpression(QStringLiteral(R"(^\s*(=+|-+)\s*$)")), heading);
    applyMarkdownInline(text, QRegularExpression(QStringLiteral(R"(^\s{0,3}>.*$)")),
                        styled(m_colors.comment, true));
    applyMarkdownInline(text, QRegularExpression(QStringLiteral(R"(^[\s|:\-]+$)")),
                        styled(m_colors.comment, true));
    applyMarkdownInline(text, QRegularExpression(QStringLiteral(R"(^\s*([-*+]|\d{1,9}[.)])\s+)")),
                        styled(m_colors.decorator, false, true), 1);

    if (mdx && (trimmed.startsWith(QLatin1String("import ")) || trimmed.startsWith(QLatin1String("import{"))
                || trimmed.startsWith(QLatin1String("export "))))
        setFormat(0, text.length(), styled(m_colors.decorator, true));

    applyMarkdownInline(text, QRegularExpression(QStringLiteral(R"(\*\*[^*\n]+\*\*|__[^_\n]+__)")), strong);
    applyMarkdownInline(text, QRegularExpression(QStringLiteral(R"(~~[^~\n]+~~)")),
                        styled(m_colors.comment, true));
    applyMarkdownInline(text, QRegularExpression(QStringLiteral(R"(\*[^*\n]+\*|(?<!\w)_[^_\n]+_(?!\w))")),
                        emphasis);
    applyMarkdownInline(text, QRegularExpression(QStringLiteral(R"(!?\[[^\]\n]*\]\([^)\n]*\))")), link);
    applyMarkdownInline(text, QRegularExpression(QStringLiteral(R"(!?\[[^\]\n]*\]\[[^\]\n]*\))")), link);
    applyMarkdownInline(text, QRegularExpression(QStringLiteral(R"(<!--.*?-->)")), m_comment);
    if (mdx) {
        applyMarkdownInline(text, QRegularExpression(QStringLiteral(R"(\{/\*.*?\*/\})")), m_comment);
        applyMarkdownInline(text, QRegularExpression(QStringLiteral(R"(</?([A-Za-z][\w.]*))")), heading, 1);
        applyMarkdownInline(text, QRegularExpression(QStringLiteral(R"(([A-Za-z_][\w-]*)\s*=))")),
                            styled(m_colors.builtin), 1);
        applyMarkdownInline(text, QRegularExpression(QStringLiteral(R"(\{[^{}]*\})")), styled(m_colors.function));
    }
    applyMarkdownInline(text, QRegularExpression(QStringLiteral(R"(<((?:https?://|mailto:)[^\s>]+|[^\s>]+@[^\s>]+)>))")),
                        link, 1);
    // Inline code last so nothing inside backticks is recoloured.
    applyMarkdownInline(text, QRegularExpression(QStringLiteral(R"(``[^`\n]+``|`[^`\n]+`)")), inlineCode);
}

void CodeHighlighter::highlightBlock(const QString &text)
{
    if (isMarkdown()) {
        highlightMarkdownBlock(text);
        return;
    }

    QVector<QPair<int, int>> commentSpans;
    QVector<QPair<int, int>> spans;
    int searchFrom = 0;
    const bool python = m_language.id == QLatin1String("python");

    const QString &blockEnd = m_language.blockCommentEnd;
    const QString &blockStart = m_language.blockCommentStart;

    if (previousBlockState() == InBlockComment) {
        const int end = blockEnd.isEmpty() ? -1 : text.indexOf(blockEnd);
        if (end < 0) {
            mark(0, text.length(), m_comment, commentSpans);
            setCurrentBlockState(InBlockComment);
            return;
        }
        const int endPosition = end + blockEnd.length();
        mark(0, endPosition, m_comment, commentSpans);
        searchFrom = endPosition;
    }

    if (python && previousBlockState() == InTripleString) {
        const int end = text.indexOf(m_tripleEnd);
        if (end < 0) {
            mark(0, text.length(), m_string, spans);
            setCurrentBlockState(InTripleString);
            return;
        }
        const int endPosition = end + m_tripleEnd.length();
        mark(0, endPosition, m_string, spans);
        searchFrom = endPosition;
    }

    setCurrentBlockState(Normal);

    if (!blockStart.isEmpty()) {
        int cursor = searchFrom;
        while (cursor < text.length()) {
            const int start = text.indexOf(blockStart, cursor);
            if (start < 0)
                break;
            const int end = blockEnd.isEmpty() ? -1 : text.indexOf(blockEnd, start + blockStart.length());
            if (end < 0) {
                mark(start, text.length(), m_comment, commentSpans);
                setCurrentBlockState(InBlockComment);
                break;
            }
            const int endPosition = end + blockEnd.length();
            mark(start, endPosition, m_comment, commentSpans);
            cursor = endPosition;
        }
    }

    const QString &prefix = m_language.commentPrefix;
    if (!prefix.isEmpty()) {
        int from = searchFrom;
        for (;;) {
            const int start = text.indexOf(prefix, from);
            if (start < 0)
                break;
            if (!insideSpans(start, commentSpans) && !insideSpans(start, spans)) {
                mark(start, text.length(), m_comment, commentSpans);
                break;
            }
            from = start + prefix.length();
        }
    }

    // Triple-quoted strings are Python's multi-line strings.
    if (python && currentBlockState() != InBlockComment) {
        const int doubleIndex = text.indexOf(QStringLiteral("\"\"\""), searchFrom);
        const int singleIndex = text.indexOf(QStringLiteral("'''"), searchFrom);
        int tripleStart = -1;
        if (doubleIndex >= 0 && (singleIndex < 0 || doubleIndex < singleIndex)) {
            tripleStart = doubleIndex;
            m_tripleEnd = QStringLiteral("\"\"\"");
        } else if (singleIndex >= 0) {
            tripleStart = singleIndex;
            m_tripleEnd = QStringLiteral("'''");
        }
        if (tripleStart >= 0 && !insideSpans(tripleStart, commentSpans)) {
            const int close = text.indexOf(m_tripleEnd, tripleStart + 3);
            if (close < 0) {
                mark(tripleStart, text.length(), m_string, spans);
                setCurrentBlockState(InTripleString);
            } else {
                mark(tripleStart, close + 3, m_string, spans);
            }
        }
    }

    applyRules(text, 0, text.length());
    highlightStrings(text, searchFrom, commentSpans, spans);

    // Strings and comments win over token rules.
    for (const auto &span : spans) {
        setFormat(span.first, span.second - span.first, m_string);
    }
    for (const auto &span : commentSpans) {
        setFormat(span.first, span.second - span.first, m_comment);
    }
}
