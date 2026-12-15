#pragma once

#include <QPlainTextEdit>
#include <QHash>
#include <QSet>
#include <QStringList>

#include "Languages.h"
#include "Theme.h"

class LineNumberArea;
class CodeHighlighter;
class QCompleter;
class QStringListModel;

class CodeEditor : public QPlainTextEdit
{
    Q_OBJECT
public:
    explicit CodeEditor(const EditorColors &colors, QWidget *parent = nullptr);

    void setColors(const EditorColors &colors);
    void setLanguage(const LanguageSpec &language);
    void setTabWidth(int width);
    void setUseSpaces(bool useSpaces);
    void setEditorFont(const QString &family, int pointSize);
    void applyWordWrap(bool wrap);

    QString fileName() const { return m_fileName; }
    void setFileName(const QString &fileName);
    QString displayName() const;

    void goToLine(int line);
    void goToPosition(int line, int column);
    void setDiagnostics(const QList<LspDiagnostic> &diagnostics);
    void findNext(const QString &needle, bool backwards, bool caseSensitive, bool wholeWord);
    bool replaceCurrent(const QString &needle, const QString &replacement, bool caseSensitive, bool wholeWord);
    int replaceAll(const QString &needle, const QString &replacement, bool caseSensitive, bool wholeWord);
    void setSearchHighlight(const QString &needle, bool caseSensitive);
    void triggerCompletion();

    void foldAll();
    void unfoldAll();
    void indentSelection(bool forward);
    void toggleComment();

    void lineNumberAreaPaintEvent(QPaintEvent *event);

signals:
    void cursorMoved(int line, int column);
    void hoverRequested(int line, int column);
    void fileNameChanged();

protected:
    void resizeEvent(QResizeEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;

private slots:
    void updateGutterWidth();
    void updateGutter(const QRect &rect, int dy);
    void refreshHighlights();
    void onTextChanged();

private:
    friend class LineNumberArea;

    int gutterWidth() const;
    int foldMarkerWidth() const { return 12; }
    int indentationOf(const QTextBlock &block) const;
    QString indentUnit() const;
    QString leadingWhitespace(const QString &text) const;
    bool isFoldStart(const QTextBlock &block) const;
    void toggleFold(const QTextBlock &block);
    void clearFolds();
    void highlightMatchingBrackets();
    void showCompletions();
    void insertCompletion(const QString &word);
    QTextDocument::FindFlags findFlags(bool backwards, bool caseSensitive, bool wholeWord) const;

    EditorColors m_colors;
    QString m_fileName;
    int m_tabWidth = 4;
    bool m_useSpaces = true;
    LineNumberArea *m_lineNumberArea = nullptr;
    CodeHighlighter *m_highlighter = nullptr;
    LanguageSpec m_language;
    QSet<int> m_foldedBlocks;
    QList<LspDiagnostic> m_diagnostics;
    QHash<int, int> m_diagnosticLines; // line -> worst severity (1=error, 2=warning)
    int m_hoverLine = -1;
    int m_hoverColumn = -1;
    QString m_searchText;
    bool m_searchCaseSensitive = false;
    QCompleter *m_completer = nullptr;
    QStringListModel *m_completerModel = nullptr;
};
