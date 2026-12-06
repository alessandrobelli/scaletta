#pragma once

#include <QObject>
#include <QPointer>
#include <QByteArray>
#include <QFileSystemWatcher>
#include <QFutureWatcher>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <memory>

#include "frontmatter.h"

class MarkdownHighlighter;
class QFont;
class QTextDocument;
class QWindow;
class QLockFile;
class Vault;
class Project;
Q_MOC_INCLUDE("vault.h")
Q_MOC_INCLUDE("project.h")

class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QUrl fileUrl READ fileUrl NOTIFY fileUrlChanged)
    Q_PROPERTY(QString fileName READ fileName NOTIFY fileUrlChanged)
    Q_PROPERTY(bool modified READ modified NOTIFY modifiedChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(int wordCount READ wordCount NOTIFY wordCountChanged)
    Q_PROPERTY(bool darkMode READ darkMode WRITE setDarkMode NOTIFY darkModeChanged)
    Q_PROPERTY(qreal textScale READ textScale NOTIFY textScaleChanged)
    Q_PROPERTY(QString themeBackground READ themeBackground NOTIFY themeColorsChanged)
    Q_PROPERTY(QString themeForeground READ themeForeground NOTIFY themeColorsChanged)
    Q_PROPERTY(QString themeAccent READ themeAccent NOTIFY themeColorsChanged)
    Q_PROPERTY(QString themeAccentForeground READ themeAccentForeground NOTIFY themeColorsChanged)
    Q_PROPERTY(QString themeSelection READ themeSelection NOTIFY themeColorsChanged)
    Q_PROPERTY(QString themeSelectionForeground READ themeSelectionForeground NOTIFY themeColorsChanged)
    Q_PROPERTY(QString themePanelBackground READ themePanelBackground NOTIFY themeColorsChanged)
    Q_PROPERTY(QString editorFont READ editorFont WRITE setEditorFont NOTIFY editorFontChanged)
    Q_PROPERTY(QStringList availableFonts READ availableFonts CONSTANT)
    // The optional notes folder and its tabs.
    Q_PROPERTY(Vault *vault READ vault CONSTANT)
    // The writing project in that folder: its structures, pieces and counts.
    Q_PROPERTY(Project *project READ project CONSTANT)
    // A piece of the project shows without its frontmatter, which is where
    // its place in the structure and its ticked checklist items are kept.
    Q_PROPERTY(bool pieceMode READ pieceMode NOTIFY pieceChanged)
    // Goes up when the hidden frontmatter changes, for bindings on pieceList().
    Q_PROPERTY(int pieceRevision READ pieceRevision NOTIFY pieceChanged)
    // Shows a piece's frontmatter as text, to edit the fields kept there.
    Q_PROPERTY(bool showFields READ showFields WRITE setShowFields NOTIFY showFieldsChanged)
    // The colour of the structure strip and of the structure chart.
    Q_PROPERTY(QString stripColor READ stripColor WRITE setStripColor NOTIFY stripColorChanged)
    // The keys of the actions a writer sets in Settings: action to keys,
    // as text ("Alt+Left"), empty for an action left without any.
    Q_PROPERTY(QVariantMap shortcuts READ shortcuts NOTIFY shortcutsChanged)
    // Whether the first-run guide has been seen through or dismissed.
    Q_PROPERTY(bool welcomed READ welcomed WRITE setWelcomed NOTIFY welcomedChanged)

public:
    explicit Backend(QObject *parent = nullptr);
    ~Backend() override;

    void setParentWindow(QWindow *window);
    Vault *vault() const { return m_vault; }
    Project *project() const { return m_project; }
    bool pieceMode() const { return m_pieceMode; }
    int pieceRevision() const { return m_pieceRevision; }
    bool showFields() const { return m_showFields; }
    void setShowFields(bool show);
    QString stripColor() const { return m_stripColor; }
    QVariantMap shortcuts() const { return m_shortcuts; }
    // The actions that have keys to set, in the order they are listed.
    Q_INVOKABLE QStringList shortcutActions() const;
    Q_INVOKABLE QString defaultShortcut(const QString &action) const;
    // The keys of one key press as text; empty while only Ctrl, Alt or
    // Shift is down, which is not a whole press yet.
    Q_INVOKABLE QString keysText(int key, int modifiers) const;
    // Keys as they are shown: "Alt+←".
    Q_INVOKABLE QString shownKeys(const QString &keys) const;
    // Why these keys cannot be the action's, in words: they are for
    // writing, or something already has them. Empty when they can be.
    Q_INVOKABLE QString shortcutProblem(const QString &action, const QString &keys) const;
    // The action that has these keys now, empty when none has.
    Q_INVOKABLE QString shortcutHolder(const QString &keys) const;
    // A word of care about keys that can be set but may never arrive,
    // because desktops tend to keep them. Empty for most keys.
    Q_INVOKABLE QString shortcutCaution(const QString &keys) const;
    // Gives an action its keys, or none when `keys` is empty. False, with
    // the reason of shortcutProblem in the status line, when it cannot.
    Q_INVOKABLE bool setShortcut(const QString &action, const QString &keys);
    Q_INVOKABLE void resetShortcut(const QString &action);
    // The keys the app keeps for itself, for the test that holds this
    // list against the window's own shortcuts.
    static QStringList reservedKeys();
    void setStripColor(const QString &color);
    bool welcomed() const;
    void setWelcomed(bool welcomed);

    QUrl fileUrl() const { return m_fileUrl; }
    QString fileName() const;

    bool modified() const { return m_modified; }
    QString status() const { return m_status; }
    int wordCount() const { return m_wordCount; }
    bool darkMode() const { return m_darkMode; }
    void setDarkMode(bool darkMode);
    // What the desktop asks for, times what the user asked for on top of it.
    qreal textScale() const { return m_desktopTextScale * m_textZoom; }
    void setDesktopTextScale(qreal textScale);
    QString themeBackground() const { return m_themeBackground; }
    QString themeForeground() const { return m_themeForeground; }
    QString themeAccent() const { return m_themeAccent; }
    QString themeAccentForeground() const { return readableOn(m_themeAccent); }
    QString themeSelection() const { return m_themeSelection; }
    QString themePanelBackground() const { return m_themePanelBackground; }
    QString themeSelectionForeground() const { return m_themeSelectionForeground; }
    QString editorFont() const { return m_editorFont; }
    void setEditorFont(const QString &family);
    QStringList availableFonts() const;
    static QString defaultEditorFont();
    static QStringList selectableFontFamilies(const QStringList &families);
    static int countWords(const QString &text);
    static QString normalizedLinkUrl(const QString &clipboardText);
    static QString suggestedFileName(const QString &text);
    static QString untitledName();
    static QString tomlValue(const QString &text);
    static QString readableOn(const QString &color);
    static QFont printFont(const QFont &editorFont, qreal screenDpi);

    Q_INVOKABLE void attachDocument(QObject *textDocument);
    Q_INVOKABLE void openDialog();
    Q_INVOKABLE QString suggestedOpenDirectory() const;
    Q_INVOKABLE void open(const QUrl &url);
    void openOrStartFile(const QUrl &url);
    Q_INVOKABLE void save();
    Q_INVOKABLE void saveAsDialog();
    Q_INVOKABLE void saveAs(const QUrl &url);
    Q_INVOKABLE void setStatus(const QString &status);
    Q_INVOKABLE void discardRecovery();
    Q_INVOKABLE void reloadFromDisk();
    Q_INVOKABLE void keepExternalVersion();
    Q_INVOKABLE void increaseTextSize();
    Q_INVOKABLE void decreaseTextSize();
    Q_INVOKABLE void resetTextSize();
    Q_INVOKABLE void holdAutoSave(bool held);
    // Writes pending changes now, as auto-save would a moment later, before
    // the tab shows another file. Returns whether nothing is left unsaved.
    Q_INVOKABLE bool flushAutoSave();
    // An empty untitled document, for closing the last tab.
    Q_INVOKABLE void newDocument();
    Q_INVOKABLE void printDocument();
    Q_INVOKABLE void copyAsHtml();
    Q_INVOKABLE void newWindow();
    // A text in every language the app speaks, the English first: to know
    // again something the app named itself when the project was set up in
    // another language.
    Q_INVOKABLE QStringList translationsOf(const QString &text) const;
    Q_INVOKABLE QString clipboardUrl() const;
    Q_INVOKABLE QString clipboardText() const;
    Q_INVOKABLE QString documentText() const { return currentDocumentText(); }
    Q_INVOKABLE bool editorTextChanged();
    Q_INVOKABLE void setCaretPosition(int position);
    Q_INVOKABLE QString linkUrlAt(int position) const;
    Q_INVOKABLE QVariantMap emphasisSpanAt(int position, const QString &marker) const;
    Q_INVOKABLE int cursorPositionStep(int position, int direction) const;
    Q_INVOKABLE void setSearchHighlight(const QString &query, int currentMatchStart);
    Q_INVOKABLE QVariantList searchMatches(const QString &query) const;
    Q_INVOKABLE void replaceRange(int start, int end, const QString &text);
    Q_INVOKABLE void replaceAll(const QString &query, const QString &replacement);
    Q_INVOKABLE bool insideFence(int position) const;
    Q_INVOKABLE QVariantMap windowGeometry() const;
    Q_INVOKABLE void saveWindowGeometry(int x, int y, int width, int height, bool maximized);
    Q_INVOKABLE void documentFontChanged();
    // A list kept in the open piece's hidden frontmatter, such as `beats`
    // or a checklist's key. Setting one saves the piece at once, so the
    // strip and the dashboard, which read the files, show it straight away.
    Q_INVOKABLE QStringList pieceList(const QString &key) const;
    Q_INVOKABLE void setPieceList(const QString &key, const QStringList &values);
    // A beat renamed in a structure note takes the pieces placed on it
    // along. Checked when the note is left, not on every keystroke.
    Q_INVOKABLE void settleStructureEdit();

public slots:
    // The untitled name follows the language.
    void retranslate();

signals:
    void fileUrlChanged();
    void modifiedChanged();
    void statusChanged();
    void wordCountChanged();
    void darkModeChanged();
    void textScaleChanged();
    void themeColorsChanged();
    void editorFontChanged();
    void pieceChanged();
    void showFieldsChanged();
    void stripColorChanged();
    void shortcutsChanged();
    void welcomedChanged();
    void saveFailed();
    void openDialogRequested();
    void saveDialogRequested(const QUrl &suggestedUrl);
    void saveSucceeded();
    void fileOpened();
    void externalChangeDetected(bool deleted, bool locallyModified);

private:
    friend class OmawriteTest;
    friend class PieceTest;

    // Splits a piece into its hidden frontmatter and the text to show, or
    // shows any other file whole.
    void loadFileText(const QString &text, const QUrl &url);
    void setKnownFile(const QByteArray &contents, const QString &text);
    QString hiddenPrefix() const;
    QString fullDocumentText() const;
    void trackStructure();
    void rememberStructureEdit(const QString &path, const QStringList &beats);
    void forgetStructureEdit(const QString &path);
    void finishStructureEdits();
    bool savesAsItIs(bool unchanged, bool utf8, bool mark, bool windowsEndings, bool plainEndings) const;
    void adoptProjectRewrite();

    void loadDocumentText(const QString &text);
    qreal steppedTextZoom(int direction) const;
    void setTextZoom(qreal zoom);
    void setFileUrl(const QUrl &url);
    void setModified(bool modified);
    void saveTo(const QUrl &url);
    QUrl suggestedSaveUrl() const;
    QString currentDocumentText() const;
    void setWordCount(int words);
    void refreshWordCount();
    void scheduleWordCount();
    void applyDocumentTypography();
    void reapplyTypographyToChange();
    void scheduleRecovery();
    void writeRecovery();
    void scheduleAutoSave();
    void autoSave();
    void suspendAutoSave();
    void restoreRecovery();
    void clearRecovery();
    bool diskMatchesKnownContents() const;
    void reportExternalChange(bool deleted);
    void setKnownFileContents(const QByteArray &contents, const QString &text);
    void clearKnownFileContents();
    void unwatchFiles();
    void watchCurrentFile();
    void checkWatchedFile();
    void loadOmarchyTheme();
    void watchOmarchyTheme();

    QUrl m_fileUrl;
    bool m_modified = false;
    QString m_status;
    int m_wordCount = 0;
    bool m_darkMode = true;
    // The desktop's light/dark setting, used when the Omarchy theme names none.
    bool m_systemDarkMode = true;
    qreal m_desktopTextScale = 1.0;
    qreal m_textZoom = 1.0;
    bool m_loading = false;
    bool m_formattingTypography = false;
    int m_lastChangePos = 0;
    int m_lastChangeAdded = 0;
    QTimer m_wordCountTimer;
    // Counting a large document stalls typing, so counts run on a worker
    // thread. A load outdates the count in flight, and its result is dropped.
    QFutureWatcher<int> m_wordCountWatcher;
    bool m_wordCountStale = false;
    bool m_wordCountAgain = false;
    QTimer m_recoveryTimer;
    QTimer m_autoSaveTimer;
    QFileSystemWatcher m_fileWatcher;
    QTimer m_fileCheckTimer;
    bool m_fileMissing = false;
    QPointer<QTextDocument> m_document;
    QPointer<QWindow> m_parentWindow;
    QPointer<MarkdownHighlighter> m_highlighter;
    int m_caretPosition = 0;
    QString m_lastDocumentText;
    QByteArray m_lastKnownFileContents;
    QString m_lastKnownFileText;
    bool m_hasKnownFileContents = false;
    bool m_autoSaveSuspended = false;
    bool m_autoSaveHeld = false;
    QString m_recoveryPath;
    std::unique_ptr<QLockFile> m_recoveryLock;

    QString m_themeBackground;
    QString m_themeForeground;
    QString m_themeAccent;
    QString m_themeSelection;
    QString m_themePanelBackground;
    QString m_themeSelectionForeground;
    QString m_editorFont;
    Vault *m_vault = nullptr;
    Project *m_project = nullptr;
    bool m_pieceMode = false;
    bool m_showFields = false;
    int m_pieceRevision = 0;
    // The frontmatter of the piece on screen (its body left empty), the
    // blank lines that followed it, and whether the block was added here.
    Frontmatter::Parts m_front;
    QString m_frontGap;
    bool m_frontAdded = false;
    // What the file held before the text on screen, as last read or written.
    QString m_knownPrefix;
    // The hidden part as last known from disk, kept past an outside change.
    QString m_priorPrefix;
    bool m_hasPriorPrefix = false;
    // The form the open piece is saved back in.
    bool m_keepMark = false;
    bool m_keepWindowsEndings = false;
    QString m_structurePath;
    // The structure note on screen and its beats when it was opened.
    QString m_structureName;
    QStringList m_structureBeats;
    QString m_stripColor;
    QVariantMap m_shortcuts;
    QFileSystemWatcher m_themeWatcher;
    QTimer m_themeReloadTimer;
};
