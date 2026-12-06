#include <QtTest>

#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickTextDocument>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTextDocument>

#include "backend.h"
#include "project.h"
#include "vault.h"

using namespace Qt::StringLiterals;

// Review cases. Every save here is of a document that has a file: nothing
// asks for a file chooser.
class PieceTest : public QObject {
    Q_OBJECT

    QTemporaryDir m_settingsDirectory;

    static void writeBytes(const QString &path, const QByteArray &bytes) {
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(bytes);
    }
    static void write(const QString &path, const QString &text) { writeBytes(path, text.toUtf8()); }
    static QByteArray readBytes(const QString &path) {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray("<unreadable>");
    }
    static QString read(const QString &path) { return QString::fromUtf8(readBytes(path)); }

    static QTextDocument *attach(Backend *backend) {
        auto *engine = new QQmlEngine(backend);
        auto *component = new QQmlComponent(engine);
        component->setData("import QtQuick\nTextEdit { }", QUrl::fromLocalFile(u"Harness.qml"_s));
        QObject *editor = component->create();
        if (!editor)
            return nullptr;
        editor->setParent(backend);
        auto *quickDocument = qobject_cast<QQuickTextDocument *>(
            editor->property("textDocument").value<QObject *>());
        if (!quickDocument)
            return nullptr;
        backend->attachDocument(quickDocument);
        return quickDocument->textDocument();
    }

    struct Fixture {
        QTemporaryDir folder;
        QString path(const QString &relative) const { return folder.filePath(relative); }
        Fixture(const QString &checklists = u"- Senses: sight, sound\n"_s) {
            write(folder.filePath(u"Scaletta.md"_s),
                  u"# Test\n\n## Parts\n- Demo: Three acts\n\n## Pieces\n- Quests: Quests\n\n"
                  "## Checklists\n"_s + checklists);
        }
    };

private slots:
    void initTestCase() {
        QStandardPaths::setTestModeEnabled(true);
        QVERIFY(m_settingsDirectory.isValid());
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_settingsDirectory.path());
    }
    void init() { QSettings().clear(); }

    // B1. A piece that is only frontmatter, with no newline after the
    // closing "---": the first words typed are glued onto the delimiter.
    void typingIntoAPieceThatIsOnlyFrontmatter() {
        Fixture f;
        const QString quest = f.path(u"Quests/Only.md"_s);
        write(quest, u"---\nstatus: draft\nbeats:\n  - Demo / Setup\n---"_s);
        Backend backend;
        QTextDocument *document = attach(&backend);
        QVERIFY(document);
        backend.vault()->setFolder(f.folder.path());
        backend.open(QUrl::fromLocalFile(quest));
        QVERIFY(backend.pieceMode());
        QCOMPARE(backend.documentText(), QString());
        QCOMPARE(backend.project()->pieces(0, 0).at(0).toMap().value(u"beat"_s).toInt(), 0);

        document->setPlainText(u"Someone knocks.\n"_s);
        QVERIFY(backend.editorTextChanged());
        backend.save();
        qInfo().noquote() << "on disk:\n" + read(quest);
        qInfo() << "beat now" << backend.project()->pieces(0, 0).at(0).toMap().value(u"beat"_s).toInt();
        backend.open(QUrl::fromLocalFile(quest));
        qInfo().noquote() << "editor after reopening:\n" + backend.documentText();
        QCOMPARE(read(quest), u"---\nstatus: draft\nbeats:\n  - Demo / Setup\n---\nSomeone knocks.\n"_s);
    }

    // B2. A piece that opens on a horizontal rule: the text up to the next
    // rule is taken for frontmatter and never shown.
    void aPieceThatStartsWithARule() {
        Fixture f;
        const QString quest = f.path(u"Quests/Rule.md"_s);
        const QString text = u"---\n\nThe tide is out. She walks to the door.\n\n---\n\nSecond scene.\n"_s;
        write(quest, text);
        Backend backend;
        QVERIFY(attach(&backend));
        backend.vault()->setFolder(f.folder.path());
        backend.open(QUrl::fromLocalFile(quest));
        qInfo().noquote() << "editor shows:\n" + backend.documentText();
        backend.setPieceList(u"beats"_s, backend.project()->withPlacement({}, 0, 1));
        qInfo().noquote() << "on disk after placing:\n" + read(quest);
        QCOMPARE(backend.documentText(), text);
    }

    // B3. End to end: in the structure note, one beat is deleted and one is
    // added, then the note is left.
    void deletingABeatAndAddingAnotherMovesPieces() {
        Fixture f;
        const QString onConfrontation = f.path(u"Quests/Middle.md"_s);
        const QString onResolution = f.path(u"Quests/Last.md"_s);
        write(onConfrontation, u"---\nbeats:\n  - Demo / Confrontation\n---\nmiddle\n"_s);
        write(onResolution, u"---\nbeats:\n  - Demo / Resolution\n---\nlast\n"_s);
        Backend backend;
        QTextDocument *document = attach(&backend);
        QVERIFY(document);
        backend.vault()->setFolder(f.folder.path());

        const QString note = backend.project()->structurePath(u"Three acts"_s);
        backend.open(QUrl::fromLocalFile(note));
        document->setPlainText(u"# Three acts\n\n## Setup\nWho.\n\n## Resolution\nThe climax.\n\n## Epilogue\nAfter.\n"_s);
        QVERIFY(backend.editorTextChanged());
        backend.save();
        backend.open(QUrl::fromLocalFile(onConfrontation));
        qInfo().noquote() << "Middle.md:\n" + read(onConfrontation);
        QCOMPARE(read(onConfrontation), u"---\nbeats:\n  - Demo / Confrontation\n---\nmiddle\n"_s);
    }

    // B4. A part renamed while the open piece holds unsaved words.
    void aRenameWhileThePieceHasUnsavedWords() {
        Fixture f;
        const QString quest = f.path(u"Quests/Open.md"_s);
        write(quest, u"---\nbeats:\n  - Demo / Setup\n---\nText.\n"_s);
        Backend backend;
        QTextDocument *document = attach(&backend);
        QVERIFY(document);
        backend.vault()->setFolder(f.folder.path());
        backend.open(QUrl::fromLocalFile(quest));
        backend.holdAutoSave(true); // stands for any reason auto-save is off
        document->setPlainText(u"Text.\nMore.\n"_s);
        QVERIFY(backend.editorTextChanged());
        QVERIFY(backend.modified());

        QSignalSpy external(&backend, &Backend::externalChangeDetected);
        backend.project()->setPartName(0, u"Prologue"_s);
        QVERIFY(read(quest).contains(u"Prologue / Setup"_s));
        QTest::qWait(400);
        qInfo() << "outside-change prompts raised by the app's own rename:" << external.count()
                << "the editor still holds" << backend.pieceList(u"beats"_s);
        backend.holdAutoSave(false);
        backend.save();
        qInfo().noquote() << "on disk after saving:\n" + read(quest);
        QVERIFY(read(quest).contains(u"Prologue / Setup"_s));
    }

    // B5. "Keep my version" after another program changed only the hidden
    // frontmatter: the fields the writer cannot see are put back as well.
    void keepingMyTextKeepsTheOtherProgramsFields() {
        Fixture f;
        const QString quest = f.path(u"Quests/Open.md"_s);
        write(quest, u"---\nstatus: draft\n---\nText.\n"_s);
        Backend backend;
        QTextDocument *document = attach(&backend);
        QVERIFY(document);
        backend.vault()->setFolder(f.folder.path());
        backend.open(QUrl::fromLocalFile(quest));
        backend.holdAutoSave(true);
        document->setPlainText(u"Text.\nMore.\n"_s);
        QVERIFY(backend.editorTextChanged());
        write(quest, u"---\nstatus: done\nreviewed: 2026-12-05\n---\nText.\n"_s);
        backend.keepExternalVersion();
        backend.holdAutoSave(false);
        backend.save();
        qInfo().noquote() << "on disk:\n" + read(quest);
        QVERIFY(read(quest).contains(u"status: done"_s));
    }

    // B6. A checklist whose name has no letter or digit has an empty key.
    void aChecklistWithoutAKey() {
        Fixture f(u"- +/-: plus, minus\n"_s);
        const QString quest = f.path(u"Quests/Open.md"_s);
        write(quest, u"---\nstatus: draft\n---\nText.\n"_s);
        Backend backend;
        QVERIFY(attach(&backend));
        backend.vault()->setFolder(f.folder.path());
        backend.open(QUrl::fromLocalFile(quest));
        // A checklist with nothing to keep its ticks under is not one.
        QVERIFY(backend.project()->checklists().isEmpty());
        const QString key;
        // What PieceHeader.qml's toggle() does, three presses.
        for (int press = 0; press < 3; ++press) {
            QStringList kept = backend.pieceList(key);
            if (!kept.removeOne(u"plus"_s))
                kept.append(u"plus"_s);
            backend.setPieceList(key, kept);
        }
        // And a key that is no key is never written, whoever asks.
        QCOMPARE(read(quest), u"---\nstatus: draft\n---\nText.\n"_s);
    }

    // B7. A piece with a byte-order mark.
    void aPieceWithAByteOrderMark() {
        Fixture f;
        const QString quest = f.path(u"Quests/Bom.md"_s);
        writeBytes(quest, QByteArray("\xEF\xBB\xBF---\nbeats:\n  - Demo / Setup\n---\nText.\n"));
        Backend backend;
        QVERIFY(attach(&backend));
        backend.vault()->setFolder(f.folder.path());
        backend.open(QUrl::fromLocalFile(quest));
        qInfo() << "status:" << backend.status() << "editor:" << backend.documentText()
                << "beats:" << backend.pieceList(u"beats"_s);
        backend.setPieceList(u"beats"_s, backend.project()->withPlacement(backend.pieceList(u"beats"_s), 0, 2));
        qInfo() << "after moving: modified" << backend.modified() << "disk" << readBytes(quest)
                << "board beat" << backend.project()->pieces(0, 0).at(0).toMap().value(u"beat"_s).toInt();
        backend.save();
        qInfo() << "after explicit save:" << readBytes(quest);
    }

    // B8. A piece with Windows line endings.
    void aPieceWithWindowsLineEndings() {
        Fixture f;
        const QString quest = f.path(u"Quests/Crlf.md"_s);
        writeBytes(quest, QByteArray("---\r\nbeats:\r\n  - Demo / Setup\r\n---\r\nText.\r\nMore.\r\n"));
        Backend backend;
        QVERIFY(attach(&backend));
        backend.vault()->setFolder(f.folder.path());
        backend.open(QUrl::fromLocalFile(quest));
        qInfo() << "status:" << backend.status();
        backend.setPieceList(u"beats"_s, backend.project()->withPlacement(backend.pieceList(u"beats"_s), 0, 2));
        qInfo() << "after moving: modified" << backend.modified() << "status" << backend.status()
                << "disk" << readBytes(quest)
                << "board beat" << backend.project()->pieces(0, 0).at(0).toMap().value(u"beat"_s).toInt()
                << "strip (from the editor) beat" << backend.project()->beatOf(backend.pieceList(u"beats"_s), 0);
        // A rename now meets a file the editor holds changed.
        QSignalSpy external(&backend, &Backend::externalChangeDetected);
        backend.project()->setPartName(0, u"Prologue"_s);
        QTest::qWait(400);
        qInfo() << "after a part rename: prompts" << external.count() << "disk" << readBytes(quest)
                << "editor holds" << backend.pieceList(u"beats"_s);
    }

    // B9. The structure note was changed by another program since the
    // project was last read; opening it and leaving it runs the rename with
    // the old list.
    void aStructureChangedElsewhereThenOpened() {
        Fixture f;
        const QString a = f.path(u"Quests/A.md"_s);
        write(a, u"---\nbeats:\n  - Demo / Setup\n---\na\n"_s);
        Backend backend;
        QTextDocument *document = attach(&backend);
        QVERIFY(document);
        backend.vault()->setFolder(f.folder.path());
        // Another program writes the project's own copy with other beats.
        const QString note = f.path(u"Structures/Three acts.md"_s);
        write(note, u"# Three acts\n\n## Hook\n\n## Middle\n\n## End\n"_s);
        backend.open(QUrl::fromLocalFile(note));
        document->setPlainText(u"# Three acts\n\n## Hook\nA word.\n\n## Middle\n\n## End\n"_s);
        QVERIFY(backend.editorTextChanged());
        backend.save();
        backend.open(QUrl::fromLocalFile(a));
        qInfo().noquote() << "A.md:\n" + read(a);
    }

    // B10. The app is killed (logout, shutdown, a crash) after the structure
    // note was saved with a renamed beat and before the note was left.
    void aBeatRenameSurvivesBeingKilled() {
        Fixture f;
        const QString a = f.path(u"Quests/A.md"_s);
        write(a, u"---\nbeats:\n  - Demo / Setup\n---\na\n"_s);
        QString note;
        {
            auto *backend = new Backend; // never deleted: no destructor runs, as on SIGTERM
            QTextDocument *document = attach(backend);
            QVERIFY(document);
            backend->vault()->setFolder(f.folder.path());
            note = backend->project()->structurePath(u"Three acts"_s);
            backend->open(QUrl::fromLocalFile(note));
            QString text = backend->documentText();
            text.replace(u"## Setup"_s, u"## Opening"_s);
            document->setPlainText(text);
            QVERIFY(backend->editorTextChanged());
            backend->save();
            QVERIFY(!backend->modified());
        }
        Backend backend;
        QVERIFY(attach(&backend));
        backend.open(QUrl::fromLocalFile(note));
        backend.open(QUrl::fromLocalFile(a));
        qInfo().noquote() << "A.md:\n" + read(a);
        qInfo() << "beat" << backend.project()->pieces(0, 0).at(0).toMap().value(u"beat"_s).toInt();
        QCOMPARE(backend.project()->pieces(0, 0).at(0).toMap().value(u"beat"_s).toInt(), 0);
    }

    // B11. Explicit save of a piece with Windows line endings after a move.
    void savingAWindowsPieceAfterAMove() {
        Fixture f;
        const QString quest = f.path(u"Quests/Crlf.md"_s);
        const QByteArray before("---\r\ntags: [a]\r\nbeats:\r\n  - Demo / Setup\r\n---\r\nText.\r\nMore.\r\n");
        writeBytes(quest, before);
        Backend backend;
        QVERIFY(attach(&backend));
        backend.vault()->setFolder(f.folder.path());
        backend.open(QUrl::fromLocalFile(quest));
        backend.setPieceList(u"beats"_s, {u"Demo / Resolution"_s});
        backend.save();
        qInfo() << readBytes(quest);
        QCOMPARE(readBytes(quest), QByteArray(before).replace("Setup", "Resolution"));
    }

    // Ctrl+O in a project finds the project's notes: its pieces, its
    // structures and the notes directly in its folder, not whatever else
    // the folder holds. A folder with no kinds lists everything, as a plain
    // notes folder does.
    void theNoteListKeepsToTheProject() {
        Fixture f;
        write(f.path(u"Quests/A.md"_s), u"Text.\n"_s);
        write(f.path(u"Quests/Drafts/Deep.md"_s), u"Text.\n"_s);
        write(f.path(u"Structures/Mine.md"_s), u"## One\n## Two\n"_s);
        write(f.path(u"Archive/Old.md"_s), u"Text.\n"_s);
        write(f.path(u"Loose.md"_s), u"Text.\n"_s);
        Backend backend;
        backend.vault()->setFolder(f.folder.path());
        QStringList listed = backend.vault()->notes();
        listed.sort();
        const QStringList scoped = listed;
        qInfo() << listed;
        QVERIFY(listed.contains(u"Quests/A.md"_s));
        QVERIFY(listed.contains(u"Structures/Mine.md"_s));
        QVERIFY(listed.contains(u"Loose.md"_s));
        QVERIFY(!listed.contains(u"Archive/Old.md"_s));
        QVERIFY(!listed.contains(u"Quests/Drafts/Deep.md"_s));

        // The last kind removed: a plain notes folder again.
        while (!backend.project()->kinds().isEmpty())
            backend.project()->removeKind(0);
        listed = backend.vault()->notes();
        QVERIFY(listed.contains(u"Archive/Old.md"_s));
        QVERIFY(listed.contains(u"Quests/Drafts/Deep.md"_s));

        // And a kind added brings the scope back.
        backend.project()->addKind();
        backend.project()->setKindFolder(0, u"Quests"_s);
        listed = backend.vault()->notes();
        listed.sort();
        QCOMPARE(listed, scoped);
    }

    // Expected to pass: a move while typed words wait for auto-save writes
    // both at once, and a rename reaches an open piece that is saved.
    void heldUp() {
        Fixture f;
        const QString quest = f.path(u"Quests/Open.md"_s);
        write(quest, u"---\nstatus: draft\n---\n\n\nText.\n"_s);
        Backend backend;
        QTextDocument *document = attach(&backend);
        QVERIFY(document);
        backend.vault()->setFolder(f.folder.path());
        backend.open(QUrl::fromLocalFile(quest));
        document->setPlainText(u"Text.\nMore.\n"_s);
        QVERIFY(backend.editorTextChanged());
        backend.setPieceList(u"beats"_s, backend.project()->withPlacement({}, 0, 1));
        QVERIFY(!backend.modified());
        QCOMPARE(read(quest), u"---\nstatus: draft\nbeats:\n  - Demo / Confrontation\n---\n\n\nText.\nMore.\n"_s);
        QSignalSpy external(&backend, &Backend::externalChangeDetected);
        QTest::qWait(700);
        backend.project()->setPartName(0, u"Prologue"_s);
        QTest::qWait(300);
        QCOMPARE(external.count(), 0);
        QCOMPARE(backend.pieceList(u"beats"_s), QStringList{u"Prologue / Confrontation"_s});
        // Another program changes the file while nothing is unsaved: asked, not overwritten.
        write(quest, u"---\nstatus: done\n---\nOther.\n"_s);
        QTRY_COMPARE_WITH_TIMEOUT(external.count(), 1, 2000);
        backend.setPieceList(u"beats"_s, {});
        QCOMPARE(read(quest), u"---\nstatus: done\n---\nOther.\n"_s);
    }
};

QTEST_MAIN(PieceTest)
#include "piece_safety_tests.moc"
