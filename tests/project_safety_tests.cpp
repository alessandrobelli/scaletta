#include <QtTest>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>

#include <sys/stat.h>
#include <unistd.h>

#include "frontmatter.h"
#include "project.h"

using namespace Qt::StringLiterals;

namespace {
void writeBytes(const QString &path, const QByteArray &bytes) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    QVERIFY2(file.open(QIODevice::WriteOnly), qPrintable(path));
    file.write(bytes);
}
void write(const QString &path, const QString &text) { writeBytes(path, text.toUtf8()); }
QByteArray readBytes(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return QByteArrayLiteral("<unreadable>");
    return file.readAll();
}
QString read(const QString &path) { return QString::fromUtf8(readBytes(path)); }
QStringList column(const QVariantList &list, const QString &key) {
    QStringList values;
    for (const QVariant &entry : list)
        values.append(entry.toMap().value(key).toString());
    return values;
}
QList<int> numbers(const QVariantList &list, const QString &key) {
    QList<int> values;
    for (const QVariant &entry : list)
        values.append(entry.toMap().value(key).toInt());
    return values;
}

struct Fixture {
    QTemporaryDir folder;
    QTemporaryDir state;
    QSettings settings;
    Fixture() : settings(state.filePath(u"project.ini"_s), QSettings::IniFormat) {}
    QString path(const QString &relative) const { return folder.filePath(relative); }
};

const QString basicSettings = u"# Lighthouse\n\n## Parts\n- Demo: Beat sheet\n\n## Pieces\n- Quests: Quests\n\n"
                              "## Checklists\n- Senses: sight, sound\n"_s;
} // namespace

class ProjectSafetyTest : public QObject {
    Q_OBJECT
private slots:
    // 1. Anything in Scaletta.md that is not one of the three lists is thrown
    // away by the first change made in the settings page.
    void settingsRewriteKeepsWhatTheWriterWroteInTheNote() {
        Fixture f;
        const QString note = u"---\ntags: [project]\n---\n# Lighthouse\n\nMy pitch: a keeper and a lamp that will not light.\n\n"
                             "## Parts\n- Demo: Beat sheet\n<!-- the demo ships first -->\n\n"
                             "## Pieces\n- Quests: Quests\n\n## Checklists\n- Senses: sight, sound\n\n"
                             "## To do\n- [ ] decide the ending\n- call Marta about the map\n"_s;
        write(f.path(u"Scaletta.md"_s), note);
        Project project(nullptr, &f.settings);
        project.setFolder(f.folder.path());
        project.addChecklist();
        const QString after = read(f.path(u"Scaletta.md"_s));
        qInfo().noquote() << "AFTER:\n" + after;
        QVERIFY(after.contains(u"My pitch: a keeper and a lamp that will not light."_s));
        QVERIFY(after.contains(u"call Marta about the map"_s));
        QVERIFY(after.contains(u"tags: [project]"_s));
    }

    // 2. A settings note that cannot be understood is replaced by defaults.
    void aSettingsNoteThatCouldNotBeReadIsNotReplaced() {
        Fixture f;
        // UTF-16 with a BOM, as Windows Notepad's "Unicode" writes.
        QByteArray utf16("\xFF\xFE", 2);
        const QString text = basicSettings;
        utf16.append(reinterpret_cast<const char *>(text.utf16()), text.size() * 2);
        writeBytes(f.path(u"Scaletta.md"_s), utf16);
        Project project(nullptr, &f.settings);
        project.setFolder(f.folder.path());
        qInfo() << "parts read:" << column(project.parts(), u"name"_s) << "kinds:" << column(project.kinds(), u"name"_s);
        project.addPart();
        QCOMPARE(readBytes(f.path(u"Scaletta.md"_s)).left(40), utf16.left(40));
    }

    // 3. "edit" on a built-in structure overwrites a file of that name that
    // appeared since the project was last read (another window, a sync).
    void structurePathDoesNotOverwriteAFileItHasNotSeen() {
        Fixture f;
        write(f.path(u"Scaletta.md"_s), basicSettings);
        Project project(nullptr, &f.settings);
        project.setFolder(f.folder.path());
        // Another window (its own Project) copies and edits the built-in.
        Project other(nullptr, &f.settings);
        const QString path = other.structurePath(u"Three acts"_s);
        const QString mine = u"# Three acts\n\n## Inizio\nMy own notes.\n\n## Mezzo\nMore notes.\n\n## Fine\nEnd.\n"_s;
        write(path, mine);
        // This window still lists it as built-in and the writer presses edit.
        QCOMPARE(project.structurePath(u"Three acts"_s), path);
        QCOMPARE(read(path), mine);
    }

    // 3b. The same when the file is there but could not be read.
    void structurePathDoesNotOverwriteAnUnreadableFile() {
        Fixture f;
        write(f.path(u"Scaletta.md"_s), basicSettings);
        const QString path = f.path(u"Structures/Three acts.md"_s);
        const QString mine = u"# Three acts\n\n## Inizio\nMy own notes.\n"_s;
        write(path, mine);
        QFile::setPermissions(path, QFileDevice::WriteOwner);
        Project project(nullptr, &f.settings);
        project.setFolder(f.folder.path());
        qInfo() << "listed as builtin:" << project.structures();
        const QString got = project.structurePath(u"Three acts"_s);
        QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        qInfo() << "structurePath returned" << got;
        QCOMPARE(read(path), mine);
    }

    // 4. Removing one beat and adding another in the same sitting moves the
    // removed beat's pieces onto a beat that already existed.
    void renameBeatsDoesNotMergeOntoABeatThatWasAlreadyThere() {
        Fixture f;
        write(f.path(u"Scaletta.md"_s), basicSettings);
        write(f.path(u"Structures/Beat sheet.md"_s), u"## Hook\n## Refusal\n## Turn\n## End\n"_s);
        const QString onRefusal = u"---\nbeats:\n  - Demo / Refusal\n---\nrefusal quest\n"_s;
        const QString onTurn = u"---\nbeats:\n  - Demo / Turn\n---\nturn quest\n"_s;
        write(f.path(u"Quests/A.md"_s), onRefusal);
        write(f.path(u"Quests/B.md"_s), onTurn);
        Project project(nullptr, &f.settings);
        project.setFolder(f.folder.path());
        // The writer deletes "Refusal" and adds "Epilogue" at the end.
        write(f.path(u"Structures/Beat sheet.md"_s), u"## Hook\n## Turn\n## End\n## Epilogue\n"_s);
        project.refresh();
        project.renameBeats(u"Beat sheet"_s, {u"Hook"_s, u"Refusal"_s, u"Turn"_s, u"End"_s},
                            {u"Hook"_s, u"Turn"_s, u"End"_s, u"Epilogue"_s});
        qInfo().noquote() << "A.md:\n" + read(f.path(u"Quests/A.md"_s));
        QCOMPARE(read(f.path(u"Quests/A.md"_s)), onRefusal);
    }

    // 4b. Renumbering: "Part 1, Part 2" becomes "Part 2, Part 3".
    void renameBeatsFollowsAShiftedSeries() {
        Fixture f;
        write(f.path(u"Scaletta.md"_s), basicSettings);
        write(f.path(u"Structures/Beat sheet.md"_s), u"## Part 1\n## Part 2\n"_s);
        write(f.path(u"Quests/A.md"_s), u"---\nbeats:\n  - Demo / Part 1\n---\na\n"_s);
        write(f.path(u"Quests/B.md"_s), u"---\nbeats:\n  - Demo / Part 2\n---\nb\n"_s);
        Project project(nullptr, &f.settings);
        project.setFolder(f.folder.path());
        write(f.path(u"Structures/Beat sheet.md"_s), u"## Part 2\n## Part 3\n"_s);
        project.refresh();
        project.renameBeats(u"Beat sheet"_s, {u"Part 1"_s, u"Part 2"_s}, {u"Part 2"_s, u"Part 3"_s});
        qInfo().noquote() << "A:" << read(f.path(u"Quests/A.md"_s)) << "B:" << read(f.path(u"Quests/B.md"_s));
        // Renumbered, or one beat dropped and one added: it cannot be told,
        // so neither piece is rewritten and they never share a beat. A is
        // unplaced until it is put back; B is where its name still stands.
        QCOMPARE(read(f.path(u"Quests/A.md"_s)), u"---\nbeats:\n  - Demo / Part 1\n---\na\n"_s);
        QCOMPARE(read(f.path(u"Quests/B.md"_s)), u"---\nbeats:\n  - Demo / Part 2\n---\nb\n"_s);
        QCOMPARE(numbers(project.pieces(0, 0), u"beat"_s), (QList<int>{-1, 0}));
    }

    // 5. A checklist named after a key the notes already use takes that key
    // over, and renaming the checklist renames the writer's key everywhere.
    void renamingAChecklistLeavesKeysItNeverWrote() {
        Fixture f;
        write(f.path(u"Scaletta.md"_s), basicSettings);
        const QString a = u"---\nstatus: draft\ntags: [quest, act1]\n---\na\n"_s;
        write(f.path(u"Quests/A.md"_s), a);
        Project project(nullptr, &f.settings);
        project.setFolder(f.folder.path());
        project.setChecklistName(0, u"Status"_s);   // no piece has `senses`: nothing rewritten
        QCOMPARE(read(f.path(u"Quests/A.md"_s)), a);
        project.setChecklistName(0, u"Stage"_s);
        qInfo().noquote() << "A.md after Status -> Stage:\n" + read(f.path(u"Quests/A.md"_s));
        QCOMPARE(read(f.path(u"Quests/A.md"_s)), a);
    }

    void renamingAChecklistOntoTagsDoesNotPourTicksIntoTags() {
        Fixture f;
        write(f.path(u"Scaletta.md"_s), basicSettings);
        const QString a = u"---\ntags: [quest, act1]   # my tags\nsenses:\n  - sight\n---\na\n"_s;
        write(f.path(u"Quests/A.md"_s), a);
        Project project(nullptr, &f.settings);
        project.setFolder(f.folder.path());
        project.setChecklistName(0, u"Tags"_s);
        qInfo().noquote() << "A.md after Senses -> Tags:\n" + read(f.path(u"Quests/A.md"_s));
        QVERIFY(read(f.path(u"Quests/A.md"_s)).contains(u"tags: [quest, act1]   # my tags\n"_s));
    }

    // 6. A piece saved with a byte-order mark is on the board, and a rename
    // of its part leaves it behind.
    void aPieceWithAByteOrderMarkFollowsARename() {
        Fixture f;
        write(f.path(u"Scaletta.md"_s), basicSettings);
        write(f.path(u"Structures/Beat sheet.md"_s), u"## Hook\n## Turn\n"_s);
        writeBytes(f.path(u"Quests/A.md"_s), QByteArray("\xEF\xBB\xBF---\nbeats:\n  - Demo / Turn\n---\na\n"));
        write(f.path(u"Quests/B.md"_s), u"---\nbeats:\n  - Demo / Turn\n---\nb\n"_s);
        Project project(nullptr, &f.settings);
        project.setFolder(f.folder.path());
        QCOMPARE(numbers(project.pieces(0, 0), u"beat"_s), (QList<int>{1, 1}));
        project.setPartName(0, u"Prologue"_s);
        qInfo() << "A.md:" << readBytes(f.path(u"Quests/A.md"_s));
        QCOMPARE(numbers(project.pieces(0, 0), u"beat"_s), (QList<int>{1, 1}));
    }

    // 7. A settings note that cannot be written: the pieces are rewritten
    // anyway, and nothing says the note was not.
    void aPartRenameThatCouldNotBeSavedDoesNotRewriteThePieces() {
        Fixture f;
        write(f.path(u"Scaletta.md"_s), basicSettings);
        write(f.path(u"Structures/Beat sheet.md"_s), u"## Hook\n## Turn\n"_s);
        const QString a = u"---\nbeats:\n  - Demo / Turn\n---\na\n"_s;
        write(f.path(u"Quests/A.md"_s), a);
        QFile::setPermissions(f.path(u"Scaletta.md"_s), QFileDevice::ReadOwner);
        {
            Project project(nullptr, &f.settings);
            project.setFolder(f.folder.path());
            project.setPartName(0, u"Prologue"_s);
            qInfo() << "in memory:" << column(project.parts(), u"name"_s);
        }
        QCOMPARE(read(f.path(u"Scaletta.md"_s)), basicSettings); // not written
        Project again(nullptr, &f.settings);
        qInfo() << "after restart: parts" << column(again.parts(), u"name"_s) << "A.md" << read(f.path(u"Quests/A.md"_s))
                << "beat" << numbers(again.pieces(0, 0), u"beat"_s);
        QFile::setPermissions(f.path(u"Scaletta.md"_s), QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        QCOMPARE(numbers(again.pieces(0, 0), u"beat"_s), (QList<int>{1}));
    }

    // 7b. One piece that cannot be written is left on the old name, silently.
    void aPartRenameThatMissesAPieceSaysSo() {
        Fixture f;
        write(f.path(u"Scaletta.md"_s), basicSettings);
        write(f.path(u"Structures/Beat sheet.md"_s), u"## Hook\n## Turn\n"_s);
        write(f.path(u"Quests/A.md"_s), u"---\nbeats:\n  - Demo / Turn\n---\na\n"_s);
        write(f.path(u"Quests/B.md"_s), u"---\nbeats:\n  - Demo / Turn\n---\nb\n"_s);
        QFile::setPermissions(f.path(u"Quests/B.md"_s), QFileDevice::ReadOwner);
        Project project(nullptr, &f.settings);
        project.setFolder(f.folder.path());
        project.setPartName(0, u"Prologue"_s);
        QFile::setPermissions(f.path(u"Quests/B.md"_s), QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        qInfo() << "parts" << column(project.parts(), u"name"_s) << "beats" << numbers(project.pieces(0, 0), u"beat"_s)
                << "B.md" << read(f.path(u"Quests/B.md"_s));
        QCOMPARE(numbers(project.pieces(0, 0), u"beat"_s), (QList<int>{1, 1}));
    }

    // 8. Two windows: the second writes its old copy of the settings over
    // the first one's rename, after the pieces were already rewritten.
    void aSecondWindowDoesNotUndoARename() {
        Fixture f;
        write(f.path(u"Scaletta.md"_s), basicSettings);
        write(f.path(u"Structures/Beat sheet.md"_s), u"## Hook\n## Turn\n"_s);
        write(f.path(u"Quests/A.md"_s), u"---\nbeats:\n  - Demo / Turn\n---\na\n"_s);
        Project one(nullptr, &f.settings);
        one.setFolder(f.folder.path());
        Project two(nullptr, &f.settings);
        one.setPartName(0, u"Prologue"_s);
        two.setChecklistItems(0, u"sight, sound, touch"_s);
        Project fresh(nullptr, &f.settings);
        qInfo().noquote() << "Scaletta.md:\n" + read(f.path(u"Scaletta.md"_s)) << "A.md:\n" + read(f.path(u"Quests/A.md"_s));
        QCOMPARE(column(fresh.parts(), u"name"_s), QStringList{u"Prologue"_s});
        QCOMPARE(numbers(fresh.pieces(0, 0), u"beat"_s), (QList<int>{1}));
    }

    // 9. A kind's folder is not kept inside the project.
    void aKindFolderStaysInsideTheProject() {
        Fixture f;
        QDir(f.folder.path()).mkpath(u"project"_s);
        const QString projectFolder = f.path(u"project"_s);
        write(projectFolder + u"/Scaletta.md"_s, basicSettings);
        write(projectFolder + u"/Structures/Beat sheet.md"_s, u"## Hook\n## Turn\n"_s);
        const QString outside = u"---\nbeats:\n  - Demo / Turn\n---\nnot part of the project\n"_s;
        write(f.path(u"Diary.md"_s), outside);
        Project project(nullptr, &f.settings);
        project.setFolder(projectFolder);
        project.setKindFolder(0, u".."_s);
        qInfo() << "kind folder now" << column(project.kinds(), u"folder"_s) << "pieces" << column(project.pieces(0, 0), u"path"_s);
        project.setPartName(0, u"Prologue"_s);
        const QString made = project.createPiece(0, u"Stray"_s);
        qInfo() << "created" << made;
        QCOMPARE(read(f.path(u"Diary.md"_s)), outside);
    }

    // 10. A piece that is a symbolic link.
    void aLinkedPieceIsStillALinkAfterARename() {
        Fixture f;
        write(f.path(u"Scaletta.md"_s), basicSettings);
        const QString target = f.state.filePath(u"elsewhere.md"_s);
        const QString text = u"---\nbeats:\n  - Demo / Turn\n---\nlinked\n"_s;
        write(target, text);
        QDir().mkpath(f.path(u"Quests"_s));
        QVERIFY(QFile::link(target, f.path(u"Quests/L.md"_s)));
        Project project(nullptr, &f.settings);
        project.setFolder(f.folder.path());
        project.setPartName(0, u"Prologue"_s);
        qInfo() << "still a link:" << QFileInfo(f.path(u"Quests/L.md"_s)).isSymLink() << "target now:" << read(target)
                << "link reads:" << read(f.path(u"Quests/L.md"_s));
        QVERIFY(QFileInfo(f.path(u"Quests/L.md"_s)).isSymLink());
    }

    // 11. A part whose name holds " / ", typed in the settings note by hand.
    void aPartNamedWithASlashDoesNotPileUpPlacements() {
        Fixture f;
        write(f.path(u"Scaletta.md"_s), u"# X\n\n## Parts\n- Act / One: Beat sheet\n\n## Pieces\n- Quests: Quests\n"_s);
        write(f.path(u"Structures/Beat sheet.md"_s), u"## Hook\n## Turn\n"_s);
        Project project(nullptr, &f.settings);
        project.setFolder(f.folder.path());
        QStringList value;
        for (int i = 0; i < 3; ++i)
            value = project.withPlacement(value, 0, i % 2);
        qInfo() << value << "beatOf" << project.beatOf(value, 0);
        QCOMPARE(value.size(), 1);
    }

    // 12. Frontmatter details.
    void frontmatterEdges() {
        // A list whose items carry comments, or sits in flow form with a comment.
        const QString yaml = u"beats:\n  # where it sits\n  - Demo / Hook   # for now\n  - Full / Call\nother: 1\n"_s;
        const QString set = Frontmatter::setList(yaml, u"beats"_s,
                                                 Frontmatter::list(yaml, u"beats"_s) << u"X / Y"_s);
        qInfo().noquote() << set;
        // Escapes other tools write.
        qInfo() << Frontmatter::list(u"beats:\n  - \"Demo / Caf\\u00e9\"\n"_s, u"beats"_s);
        // A quoted key, and a key with a space before the colon.
        qInfo().noquote() << Frontmatter::setList(u"\"beats\": [a / b]\n"_s, u"beats"_s, {u"c / d"_s});
        qInfo().noquote() << Frontmatter::setList(u"beats : [a / b]\n"_s, u"beats"_s, {u"c / d"_s});
        // A flow list that runs on at column 0.
        qInfo().noquote() << Frontmatter::setList(u"beats: [a / b,\nc / d]\nx: 1\n"_s, u"beats"_s, {u"e / f"_s});
        // A block scalar.
        qInfo() << Frontmatter::list(u"beats: |\n  Demo / Hook\n"_s, u"beats"_s);
        // An item that is a map.
        const QString map = u"beats:\n  - part: Demo\n    beat: Hook\nz: 1\n"_s;
        qInfo().noquote() << Frontmatter::setList(map, u"beats"_s, Frontmatter::list(map, u"beats"_s));
    }

    // 13. What a kind's folder lists when it holds things that are not
    // plain files. Nothing is opened here.
    void whatAKindFolderLists() {
        Fixture f;
        const QString quests = f.path(u"Quests"_s);
        QDir().mkpath(quests);
        QDir().mkpath(f.path(u"Elsewhere"_s));
        QCOMPARE(::mkfifo(QFile::encodeName(quests + u"/pipe.md"_s).constData(), 0600), 0);
        QCOMPARE(::mkfifo(QFile::encodeName(f.path(u"Elsewhere/pipe"_s)).constData(), 0600), 0);
        QVERIFY(QFile::link(f.path(u"Elsewhere/pipe"_s), quests + u"/linked pipe.md"_s));
        QVERIFY(QFile::link(u"/dev/zero"_s, quests + u"/zero.md"_s));
        QVERIFY(QFile::link(f.path(u"Elsewhere"_s), quests + u"/folder.md"_s));
        QVERIFY(QFile::link(f.path(u"Elsewhere/nothing"_s), quests + u"/dangling.md"_s));
        write(quests + u"/real.md"_s, u"x\n"_s);
        write(f.path(u"Scaletta.md"_s), basicSettings);
        Project project(nullptr, &f.settings);
        project.setFolder(f.folder.path());
        QCOMPARE(column(project.pieces(0, 0), u"title"_s), QStringList{u"real"_s});
    }

    // 14. Probes that are expected to pass.
    void heldUp() {
        using namespace Frontmatter;
        // "---" inside a block scalar, and the "..." terminator.
        Parts p = split(u"---\nnotes: |\n  ---\n  x\n---\nBody\n"_s);
        QVERIFY(p.has);
        QCOMPARE(p.yaml, u"notes: |\n  ---\n  x\n"_s);
        QCOMPARE(p.body, u"Body\n"_s);
        p = split(u"---\na: 1\n...\n---\nBody\n"_s);
        QCOMPARE(p.yaml, u"a: 1\n"_s);
        QCOMPARE(p.body, u"---\nBody\n"_s);
        for (const QString &text : {u"---\na: 1\n---"_s, u"---\r\na: 1\r\n---\r\n\r\nB"_s, u"---\n---\n"_s,
                                    u"\n---\na: 1\n---\n"_s, u"--- \na: 1\n--- \nB"_s})
            QCOMPARE(join(split(text)), text);
        // Keys that are prefixes of each other, nested keys, duplicate keys.
        const QString yaml = u"endings:\n  - x\nmeta:\n  ending:\n    - deep\nending: Leave\nending_2: y\nending:\n  - second\n"_s;
        QCOMPARE(list(yaml, u"ending"_s), QStringList{u"Leave"_s});
        QCOMPARE(setList(yaml, u"ending"_s, {u"Stay"_s}),
                 u"endings:\n  - x\nmeta:\n  ending:\n    - deep\nending:\n  - Stay\nending_2: y\nending:\n  - second\n"_s);
        // Values come back as they went in.
        const QStringList values{u"a: b"_s, u"x #y"_s, u" lead"_s, u"trail "_s, u"-dash"_s, u"[br]"_s,
                                 u"it's"_s, u"\"q\""_s, u"back\\slash"_s, u"tab\there"_s, u"è / ü — 日本"_s,
                                 u"yes"_s, u"123"_s, u"a,b"_s, u"a / b / c"_s, u"#hash"_s, u""_s, u"null"_s,
                                 u"~"_s, u"{x}"_s, u"a\"b"_s, u"'"_s, u"\\n literal"_s, u"two\nlines"_s,
                                 u"ends:"_s, u"? q"_s, u"1.5e3"_s, u"a\\"_s, u"\\"_s, u"x: 'y' \"z\""_s};
        QCOMPARE(list(setList(u"other: 1\n"_s, u"beats"_s, values), u"beats"_s), values);
        QCOMPARE(list(setList(u"other: 1\r\n"_s, u"beats"_s, values), u"beats"_s), values);
    }

    // 15. Run alone, under a short timeout: a link to a named pipe in a
    // kind's folder. Reading it blocks without using memory.
    // An item respelled in the settings takes its ticks along; items added,
    // dropped or moved leave the pieces alone.
    void aRespelledChecklistItemKeepsItsTicks() {
        QTemporaryDir dir;
        const QString root = dir.path();
        write(root + u"/Scaletta.md"_s, u"# T\n\n## Parts\n- Story: Three acts\n\n## Pieces\n- Quests: Quests\n\n"
                                          "## Checklists\n- Senses: sight, sound\n"_s);
        const QString quest = root + u"/Quests/A.md"_s;
        write(quest, u"---\nstatus: draft\nsenses:\n  - sound\n---\nText.\n"_s);
        QSettings settings(root + u"/s.ini"_s, QSettings::IniFormat);
        Project project(nullptr, &settings);
        project.setFolder(root);

        project.setChecklistItems(0, u"sight, hearing"_s);
        QCOMPARE(read(quest), u"---\nstatus: draft\nsenses:\n  - hearing\n---\nText.\n"_s);

        // Two at once is not a rename anyone can follow.
        project.setChecklistItems(0, u"eyes, ears"_s);
        QCOMPARE(read(quest), u"---\nstatus: draft\nsenses:\n  - hearing\n---\nText.\n"_s);
        // Nor is swapping two that both exist.
        project.setChecklistItems(0, u"sight, hearing"_s);
        project.setChecklistItems(0, u"hearing, sight"_s);
        QCOMPARE(read(quest), u"---\nstatus: draft\nsenses:\n  - hearing\n---\nText.\n"_s);
    }

    // A new piece's name is one line, a name its kind will list, and not
    // another piece's name in other capitals.
    void whatANewPieceCanBeCalled() {
        QTemporaryDir dir;
        const QString root = dir.path();
        write(root + u"/Scaletta.md"_s, u"# T\n\n## Parts\n- Story: Three acts\n\n## Pieces\n- Quests: Quests\n"_s);
        write(root + u"/Quests/A.md"_s, u"Text.\n"_s);
        QSettings settings(root + u"/s.ini"_s, QSettings::IniFormat);
        Project project(nullptr, &settings);
        project.setFolder(root);
        QSignalSpy problems(&project, &Project::problem);

        QCOMPARE(project.createPiece(0, u"a"_s), QString());
        QCOMPARE(project.createPiece(0, u"Index"_s), QString());
        QCOMPARE(project.createPiece(0, u"_draft"_s), QString());
        QCOMPARE(problems.count(), 3);
        QCOMPARE(project.createPiece(0, u"two\nlines"_s), root + u"/Quests/two lines.md"_s);
        QCOMPARE(QDir(root + u"/Quests"_s).entryList(QDir::Files),
                 (QStringList{u"A.md"_s, u"two lines.md"_s}));
    }

    // `check` looks at the disk and says `changed` only when something the
    // pages show is different: an ordinary save of a piece's words is not.
    void checkSpeaksOnlyWhenSomethingShows() {
        QTemporaryDir dir;
        const QString root = dir.path();
        write(root + u"/Scaletta.md"_s, u"# T\n\n## Parts\n- Story: Three acts\n\n## Pieces\n- Quests: Quests\n"_s);
        write(root + u"/Quests/A.md"_s, u"---\nbeats:\n  - Story / Setup\n---\nOne two three.\n"_s);
        QSettings settings(root + u"/s.ini"_s, QSettings::IniFormat);
        Project project(nullptr, &settings);
        project.setFolder(root);
        QSignalSpy changed(&project, &Project::changed);
        const int revision = project.revision();

        project.check();
        QCOMPARE(changed.count(), 0);

        // Words only: the placement is the same, so no page has to redraw,
        // and the count is still right when it is asked for.
        QTest::qWait(20);
        write(root + u"/Quests/A.md"_s, u"---\nbeats:\n  - Story / Setup\n---\nOne two three four five.\n"_s);
        project.check();
        QCOMPARE(changed.count(), 0);
        QCOMPARE(project.revision(), revision);
        QCOMPARE(project.wordCounts().at(0).toMap().value(u"words"_s).toInt(), 5);

        // A placement changed outside, a new piece, a new beat: each shows.
        write(root + u"/Quests/A.md"_s, u"---\nbeats:\n  - Story / Confrontation\n---\nOne two three four five.\n"_s);
        project.check();
        QCOMPARE(changed.count(), 1);
        write(root + u"/Quests/B.md"_s, u"New.\n"_s);
        project.check();
        QCOMPARE(changed.count(), 2);
        write(root + u"/Structures/Mine.md"_s, u"# Mine\n\n## One\n"_s);
        project.check();
        QCOMPARE(changed.count(), 3);
        project.check();
        QCOMPARE(changed.count(), 3);
    }

    // The guide's answers are one change each: a kind with its folder and
    // name, a checklist with its name and items.
    void theGuideAddsInOneStep() {
        QTemporaryDir dir;
        const QString root = dir.path();
        write(root + u"/Notes/A.md"_s, u"Text.\n"_s);
        QSettings settings(root + u"/s.ini"_s, QSettings::IniFormat);
        Project project(nullptr, &settings);
        project.setFolder(root);
        QSignalSpy changed(&project, &Project::changed);

        QVERIFY(project.addKindFor(u"Notes"_s, u"Appunti"_s));
        QCOMPARE(changed.count(), 1);
        QCOMPARE(project.kinds().size(), 1);
        QCOMPARE(project.kinds().at(0).toMap().value(u"name"_s).toString(), u"Appunti"_s);
        QCOMPARE(project.pieces(0, 0).size(), 1);
        // The same folder a second time, or one outside, is refused.
        QVERIFY(!project.addKindFor(u"Notes"_s, u"Again"_s));
        QVERIFY(!project.addKindFor(u"../Elsewhere"_s, u"Out"_s));
        QCOMPARE(project.kinds().size(), 1);
        QCOMPARE(changed.count(), 1);

        QVERIFY(project.addChecklistWith(u"Senses"_s, u"sight, sound , touch"_s));
        QCOMPARE(changed.count(), 2);
        QCOMPARE(project.checklists().size(), 1);
        QCOMPARE(project.checklists().at(0).toMap().value(u"items"_s).toStringList(),
                 QStringList({u"sight"_s, u"sound"_s, u"touch"_s}));
        QVERIFY(!project.addChecklistWith(u"senses"_s, u"a, b"_s));
        QCOMPARE(project.checklists().size(), 1);
        const QString written = read(root + u"/Scaletta.md"_s);
        QVERIFY2(written.contains(u"- Appunti: Notes"_s), qPrintable(written));
        QVERIFY2(written.contains(u"- Senses: sight, sound, touch"_s), qPrintable(written));
    }

    // Two kinds written onto one folder by hand: the first has the pieces,
    // so nothing is listed, placed or counted twice.
    void twoKindsOnOneFolderCountOnce() {
        QTemporaryDir dir;
        const QString root = dir.path();
        write(root + u"/Scaletta.md"_s,
              u"# T\n\n## Parts\n- Story: Three acts\n\n## Pieces\n- Quests: Quests\n- Missions: quests\n"_s);
        write(root + u"/Quests/A.md"_s, u"---\nbeats:\n  - Story / Setup\n---\nOne two.\n"_s);
        QSettings settings(root + u"/s.ini"_s, QSettings::IniFormat);
        Project project(nullptr, &settings);
        project.setFolder(root);
        QCOMPARE(project.kinds().size(), 2);
        QCOMPARE(project.pieces(0, 0).size(), 1);
        QCOMPARE(project.pieces(1, 0).size(), 0);
        QCOMPARE(project.placedCount(0).value(u"total"_s).toInt(), 1);
        int words = 0;
        for (const QVariant &entry : project.wordCounts())
            words += entry.toMap().value(u"words"_s).toInt();
        QCOMPARE(words, 2);
    }

    // The app reads a project's pieces off the interface's thread the first
    // time. Until they are in, the kinds are there and empty; a change made
    // meanwhile is a full reading of its own and is not overwritten after.
    void theFirstReadingCanWait() {
        QTemporaryDir dir;
        const QString root = dir.path();
        write(root + u"/Scaletta.md"_s, u"# T\n\n## Parts\n- Story: Three acts\n\n## Pieces\n- Quests: Quests\n"_s);
        write(root + u"/Quests/A.md"_s, u"---\nbeats:\n  - Story / Setup\n---\nOne two three.\n"_s);
        write(root + u"/Quests/B.md"_s, u"Four.\n"_s);
        QSettings settings(root + u"/s.ini"_s, QSettings::IniFormat);
        QVariantList expected;
        {
            Project now(nullptr, &settings);
            now.setFolder(root);
            QVERIFY(!now.loading());
            expected = now.pieces(0, 0);
            QCOMPARE(expected.size(), 2);
        }

        Project::setFirstReadingInBackground(true);
        {
            Project later(nullptr, &settings);
            QVERIFY(later.loading());
            QCOMPARE(later.kinds().size(), 1);
            QCOMPARE(later.pieces(0, 0).size(), 0);
            QSignalSpy changed(&later, &Project::changed);
            QTRY_VERIFY(!later.loading());
            QCOMPARE(changed.count(), 1);
            QCOMPARE(later.pieces(0, 0), expected);
            QCOMPARE(later.placedCount(0).value(u"placed"_s).toInt(), 1);
            QCOMPARE(later.wordCounts().at(0).toMap().value(u"words"_s).toInt(), 3);
        }
        {
            // A piece made while the reading is on its way stays listed.
            Project busy(nullptr, &settings);
            QVERIFY(busy.loading());
            QVERIFY(!busy.createPiece(0, u"C"_s).isEmpty());
            QVERIFY(!busy.loading());
            QCOMPARE(busy.pieces(0, 0).size(), 3);
            QTest::qWait(150);
            QCOMPARE(busy.pieces(0, 0).size(), 3);
        }
        {
            // Gone before the reading is done: nothing is handed to it.
            Project gone(nullptr, &settings);
            QVERIFY(gone.loading());
        }
        QTest::qWait(150);
        Project::setFirstReadingInBackground(false);
    }

    // A rename's files are written as one job. A linked piece is still a
    // link afterwards, a file keeps its permissions, and nothing is left
    // lying beside the pieces.
    void aRenameWritesItsFilesAsOneJob() {
        QTemporaryDir dir;
        const QString root = dir.path();
        write(root + u"/Scaletta.md"_s, u"# T\n\n## Parts\n- Story: Three acts\n\n## Pieces\n- Quests: Quests\n"_s);
        for (int i = 0; i < 12; ++i)
            write(root + u"/Quests/P%1.md"_s.arg(i), u"---\nbeats:\n  - Story / Setup\n---\nText %1.\n"_s.arg(i));
        write(root + u"/Elsewhere/Real.md"_s, u"---\nbeats:\n  - Story / Setup\n---\nLinked.\n"_s);
        QVERIFY(QFile::link(root + u"/Elsewhere/Real.md"_s, root + u"/Quests/Linked.md"_s));
        QVERIFY(QFile::setPermissions(root + u"/Quests/P3.md"_s, QFile::ReadOwner | QFile::WriteOwner));
        QSettings settings(root + u"/s.ini"_s, QSettings::IniFormat);
        Project project(nullptr, &settings);
        project.setFolder(root);

        project.setPartName(0, u"Tale"_s);
        for (int i = 0; i < 12; ++i)
            QCOMPARE(read(root + u"/Quests/P%1.md"_s.arg(i)), u"---\nbeats:\n  - Tale / Setup\n---\nText %1.\n"_s.arg(i));
        QVERIFY(QFileInfo(root + u"/Quests/Linked.md"_s).isSymLink());
        QCOMPARE(read(root + u"/Elsewhere/Real.md"_s), u"---\nbeats:\n  - Tale / Setup\n---\nLinked.\n"_s);
        QCOMPARE(QFile::permissions(root + u"/Quests/P3.md"_s) & (QFile::ReadGroup | QFile::ReadOther),
                 QFile::Permissions());
        QCOMPARE(QDir(root + u"/Quests"_s).entryList(QDir::Files | QDir::Hidden).size(), 13);
        QCOMPARE(QDir(root + u"/Elsewhere"_s).entryList(QDir::Files | QDir::Hidden).size(), 1);
    }

    void aLinkToAPipeInAKindFolder() {
        Fixture f;
        write(f.path(u"Scaletta.md"_s), basicSettings);
        QDir().mkpath(f.path(u"Quests"_s));
        QDir().mkpath(f.path(u"Elsewhere"_s));
        QCOMPARE(::mkfifo(QFile::encodeName(f.path(u"Elsewhere/pipe"_s)).constData(), 0600), 0);
        QVERIFY(QFile::link(f.path(u"Elsewhere/pipe"_s), f.path(u"Quests/linked pipe.md"_s)));
        qInfo() << "opening the project";
        Project project(nullptr, &f.settings);
        project.setFolder(f.folder.path());
        qInfo() << "opened";
    }
};

QTEST_MAIN(ProjectSafetyTest)
#include "project_safety_tests.moc"
