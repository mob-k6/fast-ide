#pragma once

#include <QList>
#include <QPair>
#include <QRegularExpression>
#include <QSyntaxHighlighter>
#include <QTextCharFormat>
#include <QVector>

#include "Languages.h"
#include "Theme.h"

// Highlights Python, C, C++ and any language a plugin manifest describes.
class CodeHighlighter : public QSyntaxHighlighter
{
    Q_OBJECT
public:
    explicit CodeHighlighter(QTextDocument *document, const EditorColors &colors);

    void setColors(const EditorColors &colors);
    void setLanguage(const LanguageSpec &language);

protected:
    void highlightBlock(const QString &text) override;

private:
    enum State { Normal = 0, InBlockComment = 1, InTripleString = 2, InFencedCode = 3, InFrontMatter = 4 };

    bool isMarkdown() const;
    void highlightMarkdownBlock(const QString &text);
    void applyMarkdownInline(const QString &text, const QRegularExpression &pattern,
                             const QTextCharFormat &format, int capture = 0);
    void rebuildRules();
    void applyRules(const QString &text, int from, int to);
    void highlightStrings(const QString &text, int from,
                          const QVector<QPair<int, int>> &commentSpans,
                          QVector<QPair<int, int>> &spans);
    void mark(int start, int end, const QTextCharFormat &format, QVector<QPair<int, int>> &spans);
    bool insideSpans(int position, const QVector<QPair<int, int>> &spans) const;

    EditorColors m_colors;
    LanguageSpec m_language;
    QTextCharFormat m_keyword;
    QTextCharFormat m_builtin;
    QTextCharFormat m_string;
    QTextCharFormat m_comment;
    QTextCharFormat m_number;
    QTextCharFormat m_function;
    QTextCharFormat m_directive;
    QList<QPair<QRegularExpression, QTextCharFormat>> m_rules;
    QString m_tripleEnd = QStringLiteral("\"\"\"");
};
