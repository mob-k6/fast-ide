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
class QDragEnterEvent;
class QDropEvent;

// One completion entry from an LSP server (or a local fallback source).
struct CompletionCandidate
{
    QString label;
    QString insertText; // falls back to label when empty
    QString detail;
};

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
    // Ask the owner (MainWindow) for completions; it replies via
    // showExternalCompletions (LSP) or showLocalCompletions (fallback).
    void triggerCompletion();
    void showLocalCompletions();
    void showExternalCompletions(const QList<CompletionCandidate> &candidates);

    // Macro recording: keystrokes are captured as encoded steps
    // ("t:<text>" / "k:<Qt::Key int>") and replayed through keyPressEvent.
    bool isRecordingMacro() const { return m_recordingMacro; }
    void startMacroRecording();
    QStringList stopMacroRecording();
    void playMacro(const QStringList &steps);

    void foldAll();
    void unfoldAll();
    void indentSelection(bool forward);
    void toggleComment();

    void lineNumberAreaPaintEvent(QPaintEvent *event);

signals:
    void cursorMoved(int line, int column);
    void hoverRequested(int line, int column);
    void completionRequested(int line, int column);
    // A designer-palette item (JSON) dropped at a position; the owner prompts
    // for its fields and inserts the expanded template there.
    void paletteDropRequested(const QString &itemJson, int line, int column);
    // Local files dropped from the OS/Explorer (image/md insertion policy
    // belongs to the owner).
    void filesDropped(const QStringList &paths, int line, int column);
    void fileNameChanged();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private slots:
    void updateGutterWidth();
    void updateGutter(const QRect &rect, int dy);
    void refreshHighlights();
    void onTextChanged();
    void insertCompletion(const QString &word);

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
    void showCompletions(const QStringList &displayWords);
    void recordMacroStep(QKeyEvent *event);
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
    QHash<QString, QString> m_completionInsert; // displayed string -> text to insert
    bool m_recordingMacro = false;
    bool m_playingMacro = false;
    QStringList m_macroSteps;
};
