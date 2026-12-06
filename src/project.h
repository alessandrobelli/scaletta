#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

class QSettings;

// A writing project: a folder with a settings note (Scaletta.md), a
// Structures folder, and one folder per kind of piece (quests, notes,
// chapters...). A part of the story follows one structure, and every piece
// can be placed on one beat of it. Where a piece sits and what is ticked on
// it live in the piece's own frontmatter, so the project is plain files all
// the way down and nothing here is the only copy of anything.
//
// Everything is off until a project folder is chosen, and the app then
// behaves exactly as it does without it.
class Project : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString folder READ folder WRITE setFolder NOTIFY folderChanged)
    Q_PROPERTY(bool enabled READ enabled NOTIFY folderChanged)
    // The title line of Scaletta.md.
    Q_PROPERTY(QString name READ name WRITE setName NOTIFY changed)
    // Each entry: `name`, `structure` (a structure's name).
    Q_PROPERTY(QVariantList parts READ parts NOTIFY changed)
    // Each entry: `name` (the tab's label), `folder` (relative to the project).
    Q_PROPERTY(QVariantList kinds READ kinds NOTIFY changed)
    // Each entry: `name`, `key` (the frontmatter key), `items` (QStringList),
    // `itemsText` (the items joined with ", ", as typed in the settings).
    Q_PROPERTY(QVariantList checklists READ checklists NOTIFY changed)
    // The project's own structures, then the built-in ones it does not
    // override by name. Each entry: `name`, `beats` (how many), `builtin`,
    // `about` (what its note says before the first beat).
    Q_PROPERTY(QVariantList structures READ structures NOTIFY changed)
    // Goes up whenever anything a view reads may have changed: the settings,
    // a structure, or a piece file. Views bind to it to recompute.
    Q_PROPERTY(int revision READ revision NOTIFY changed)
    // True while the pieces are still being read for the first time.
    Q_PROPERTY(bool loading READ loading NOTIFY changed)

public:
    // Tests pass their own settings file; the app uses the default one.
    explicit Project(QObject *parent = nullptr, QSettings *settings = nullptr);
    ~Project() override;

    QString folder() const { return m_folder; }
    // An empty folder turns the project off. Kept in the settings under
    // `project/folder`.
    void setFolder(const QString &folder);
    bool enabled() const { return !m_folder.isEmpty(); }

    QString name() const { return m_name; }
    void setName(const QString &name);
    QVariantList parts() const;
    QVariantList kinds() const;
    QVariantList checklists() const;
    QVariantList structures() const;
    int revision() const { return m_revision; }
    bool loading() const { return m_loading; }
    // For the app: a project made after this reads its pieces off the
    // interface's thread the first time, and says `changed` when they are
    // in. Off by default, so a Project is complete as soon as it is made.
    static void setFirstReadingInBackground(bool on);

    // Reads Scaletta.md, the structures and every piece again from disk.
    Q_INVOKABLE void refresh();
    // The same reading, telling of it only when something came out
    // different: for the moments that merely might have changed the folder
    // (a save, the window coming forward, a page being shown).
    Q_INVOKABLE void check();

    // Each of these writes Scaletta.md at once. A folder without one starts
    // from the folder's name, one part ("Story", on "Three acts"), and no
    // kinds or checklists; the file is created by the first change.
    //
    // Renaming a part rewrites its placements ("Old / Beat" becomes
    // "New / Beat") in every piece, so nothing drops off the board.
    Q_INVOKABLE void setPartName(int index, const QString &name);
    Q_INVOKABLE void setPartStructure(int index, const QString &structure);
    Q_INVOKABLE void addPart();
    Q_INVOKABLE void removePart(int index);
    Q_INVOKABLE void setKindName(int index, const QString &name);
    Q_INVOKABLE void setKindFolder(int index, const QString &folder);
    Q_INVOKABLE void addKind();
    // A kind for a folder, under a tab name, in one change. False, with
    // the reason said, when the folder cannot be a kind's.
    Q_INVOKABLE bool addKindFor(const QString &folder, const QString &name);
    Q_INVOKABLE void removeKind(int index);
    // Renaming a checklist renames its key in every piece.
    Q_INVOKABLE void setChecklistName(int index, const QString &name);
    Q_INVOKABLE void setChecklistItems(int index, const QString &commaSeparated);
    Q_INVOKABLE void addChecklist();
    // A checklist with its name and items, in one change.
    Q_INVOKABLE bool addChecklistWith(const QString &name, const QString &commaSeparated);
    Q_INVOKABLE void removeChecklist(int index);

    // The beats of a structure, in order. Each entry: `name`, `ref` (the
    // lines under the beat's heading, what belongs there).
    Q_INVOKABLE QVariantList beats(const QString &structure) const;
    // Just the names of those beats, in order.
    Q_INVOKABLE QStringList beatNames(const QString &structure) const;
    // Follows the beats renamed in a structure note the writer has finished
    // editing, so the pieces placed on them stay where they were: each
    // "Part / Old name" becomes "Part / New name" in every piece, for the
    // parts on this structure. A name counts as renamed when the one at the
    // same position differs and the old one is nowhere in `after`; lists of
    // different lengths (a beat added or removed) change nothing.
    Q_INVOKABLE void renameBeats(const QString &structure, const QStringList &before,
                                 const QStringList &after);
    // The file to edit for a structure. A built-in one is first copied into
    // the project's Structures folder, so the shipped copy is never changed.
    Q_INVOKABLE QString structurePath(const QString &structure);
    // A new structure file with a two-beat skeleton. Returns its path.
    // Without a name it is "Untitled structure", with a number added when
    // taken; with one, an empty string comes back when the name is unusable
    // or the project already has that structure.
    Q_INVOKABLE QString createStructure(const QString &name = QString());

    // The pieces of a kind, by file name. Each entry: `path` (absolute),
    // `title` (file name without .md), `beat` (its beat in the part's
    // structure, or -1 when unplaced there).
    Q_INVOKABLE QVariantList pieces(int kind, int part) const;
    // An empty piece named `name` in the kind's folder, which is created
    // when missing. Returns its path, or an empty string when the name is
    // unusable or taken, or the file could not be written.
    Q_INVOKABLE QString createPiece(int kind, const QString &name);
    // The kind a file belongs to, or -1 when it is not a piece.
    Q_INVOKABLE int kindOf(const QString &path) const;
    bool isPiece(const QString &path) const { return kindOf(path) >= 0; }

    // The open document's frontmatter is held by the Backend, not read from
    // disk, so these work on the values it hands over.
    //
    // The frontmatter key of a checklist: its name in lower case, spaces as
    // underscores, anything but letters, digits and underscores dropped.
    Q_INVOKABLE static QString checklistKey(const QString &name);
    // The beat a `beats` value puts the piece on in a part, or -1.
    Q_INVOKABLE int beatOf(const QStringList &beatsValue, int part) const;
    // The `beats` value with this part's entry replaced ("Part / Beat"), or
    // removed when beat is -1. Entries for other parts are kept as they are.
    Q_INVOKABLE QStringList withPlacement(const QStringList &beatsValue, int part, int beat) const;

    // Numbers for the dashboard, from the files as they are on disk.
    //
    // One entry per kind: `name`, `counts` (a list of ints, one per beat of
    // the part's structure).
    Q_INVOKABLE QVariantList beatCounts(int part) const;
    // `placed` and `total`, over every kind.
    Q_INVOKABLE QVariantMap placedCount(int part) const;
    // One entry per checklist: `name`, `ticked` (pieces with at least one
    // item ticked), `total` (pieces), `items` (each `name`, `count`).
    Q_INVOKABLE QVariantList checklistCounts() const;
    // One entry per piece, kind by kind: `title`, `words` (in the body,
    // frontmatter left out).
    Q_INVOKABLE QVariantList wordCounts() const;

    // The beat names of a structure note's text.
    static QStringList beatNamesIn(const QString &text);

    // The folders, relative to the project, that hold its notes: one per
    // kind of piece, and Structures. Empty while the project has no kinds,
    // when every note in the folder is as much a part of it as any other.
    QStringList noteFolders() const;

    // The folders directly in the project that hold notes, for choosing
    // which ones are kinds of piece. Each entry: `name`, `notes` (how many).
    // Hidden folders and Structures are left out.
    Q_INVOKABLE QVariantList folders() const;

signals:
    void folderChanged();
    void changed();
    // A change that was not made, or not made everywhere, and why: to show
    // where the writer is looking.
    void problem(const QString &message);

private:
    struct Private;
    Private *d;

    QSettings *m_settings;
    bool m_ownsSettings;
    QString m_folder;
    QString m_name;
    int m_revision = 0;
    bool m_loading = false;
};
