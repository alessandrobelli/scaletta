#include <QtTest>

#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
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

    // The whole window on a project, with one quest open on its kind tab.
    struct Desk {
        Fixture f;
        Backend backend;
        QQmlEngine engine;
        QScopedPointer<QObject> object;
        QQuickWindow *window = nullptr;
        QString quest;

        explicit Desk(const QString &checklists = u"- Senses: sight, sound\n- Ending: Stay, Leave\n"_s)
            : f(checklists) {
            quest = f.path(u"Quests/Knock.md"_s);
            write(quest, u"---\nbeats:\n  - Demo / Setup\n---\nSomeone knocks.\n"_s);
            write(f.path(u"Quests/Row.md"_s), u"Out past the buoy.\n"_s);
            backend.vault()->setFolder(f.folder.path());
            engine.rootContext()->setContextProperty(u"backend"_s, &backend);
            QQmlComponent component(&engine, QUrl::fromLocalFile(QFINDTESTDATA("../src/Main.qml")));
            object.reset(component.create());
            window = qobject_cast<QQuickWindow *>(object.data());
            if (!window)
                return;
            window->resize(1100, 760);
            window->show();
            if (!QTest::qWaitForWindowExposed(window))
                window = nullptr;
        }

        bool openQuest() {
            QMetaObject::invokeMethod(window, "openPiece", Q_ARG(QVariant, quest));
            return QTest::qWaitFor([this] { return backend.pieceMode() && window->property("pieceOpen").toBool(); });
        }

        static void collect(QQuickItem *item, const QString &name, QList<QQuickItem *> *found) {
            if (item->objectName() == name && item->isVisible())
                found->append(item);
            for (QQuickItem *child : item->childItems())
                collect(child, name, found);
        }
        QList<QQuickItem *> named(const QString &name) const {
            QList<QQuickItem *> found;
            collect(window->contentItem(), name, &found);
            return found;
        }
        QObject *focused() const { return window->activeFocusItem(); }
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

    // The keys of the strip and the checklists are the writer's to set,
    // and a key that would be typed, or that is taken, is refused.
    void theKeysOfAnActionAreTheWritersToSet() {
        {
            Backend backend;
            QCOMPARE(backend.shortcutActions().size(), 8);
            QCOMPARE(backend.shortcuts().value(u"beatOn"_s).toString(), u"Alt+Right"_s);
            QCOMPARE(backend.shownKeys(u"Alt+Right"_s), u"Alt+\u2192"_s);
#ifndef Q_OS_MACOS
            QCOMPARE(backend.shownKeys(u"Meta+G"_s), u"Super+G"_s);
#endif
            QCOMPARE(backend.keysText(Qt::Key_Alt, Qt::AltModifier), QString());
            QCOMPARE(backend.keysText(Qt::Key_B, Qt::ControlModifier | Qt::AltModifier), u"Ctrl+Alt+B"_s);
            QSignalSpy changed(&backend, &Backend::shortcutsChanged);

            QVERIFY(backend.setShortcut(u"beatOn"_s, u"Ctrl+Alt+B"_s));
            QCOMPARE(changed.count(), 1);
            QCOMPARE(backend.shortcuts().value(u"beatOn"_s).toString(), u"Ctrl+Alt+B"_s);

            // Would be typed; the app's own; another action's.
            for (const QString &refused : {u"B"_s, u"Shift+B"_s, u"Left"_s, u"Ctrl+S"_s, u"Alt+3"_s, u"F1"_s, u"Alt+Left"_s}) {
                backend.setStatus(QString());
                QVERIFY2(!backend.setShortcut(u"pieceOn"_s, refused), qPrintable(refused));
                QVERIFY2(!backend.status().isEmpty(), qPrintable(refused));
            }
            QCOMPARE(backend.shortcuts().value(u"pieceOn"_s).toString(), u"Alt+Down"_s);
            QVERIFY(!backend.setShortcut(u"nothing"_s, u"Ctrl+Alt+Q"_s));
            QCOMPARE(changed.count(), 1);

            // Each refusal has its own reason.
            const QString written = backend.shortcutProblem(u"pieceOn"_s, u"B"_s);
            const QString texts = backend.shortcutProblem(u"pieceOn"_s, u"Ctrl+C"_s);
            const QString windows = backend.shortcutProblem(u"pieceOn"_s, u"Ctrl+S"_s);
            const QString taken = backend.shortcutProblem(u"pieceOn"_s, u"Alt+Left"_s);
            QCOMPARE(QSet<QString>({written, texts, windows, taken, QString()}).size(), 5);
            QVERIFY(written.contains(u"B"_s) && texts.contains(u"Ctrl+C"_s));
            QCOMPARE(backend.shortcutProblem(u"beatBack"_s, u"Alt+Left"_s), QString());
            QCOMPARE(backend.shortcutHolder(u"Alt+Left"_s), u"beatBack"_s);
            QCOMPARE(backend.shortcutHolder(u"Ctrl+Alt+Q"_s), QString());

            // Keys a desktop tends to keep can be set, with a word of care.
            for (const QString &kept : {u"Meta+G"_s, u"Alt+F4"_s, u"Alt+Space"_s, u"Ctrl+Alt+F2"_s, u"Alt+Tab"_s}) {
                QCOMPARE(backend.shortcutProblem(u"pieceOn"_s, kept), QString());
                QVERIFY2(!backend.shortcutCaution(kept).isEmpty(), qPrintable(kept));
            }
            for (const QString &plain : {u"Alt+N"_s, u"Ctrl+Alt+B"_s, u"F6"_s, u"Alt+Right"_s})
                QVERIFY2(backend.shortcutCaution(plain).isEmpty(), qPrintable(plain));

            // A function key needs nothing held; no keys at all is allowed.
            QVERIFY(backend.setShortcut(u"fields"_s, u"F6"_s));
            QVERIFY(backend.setShortcut(u"structure"_s, QString()));
            QCOMPARE(backend.shortcuts().value(u"structure"_s).toString(), QString());
        }
        {
            // Kept for the next time the app is started.
            Backend again;
            QCOMPARE(again.shortcuts().value(u"beatOn"_s).toString(), u"Ctrl+Alt+B"_s);
            QCOMPARE(again.shortcuts().value(u"fields"_s).toString(), u"F6"_s);
            QCOMPARE(again.shortcuts().value(u"structure"_s).toString(), QString());
            QCOMPARE(again.shortcuts().value(u"beatBack"_s).toString(), u"Alt+Left"_s);
            again.resetShortcut(u"structure"_s);
            QCOMPARE(again.shortcuts().value(u"structure"_s).toString(), u"Alt+S"_s);
        }
    }

    // Alt+Right and Alt+Left walk the open piece along the strip: beat by
    // beat, off the structure after the last one, and no further.
    void aPieceWalksTheStripByKey() {
        Desk desk;
        QVERIFY(desk.window);
        QVERIFY(desk.openQuest());
        QCOMPARE(desk.backend.pieceList(u"beats"_s), QStringList{u"Demo / Setup"_s});

        QTest::keyClick(desk.window, Qt::Key_Right, Qt::AltModifier);
        QCOMPARE(desk.backend.pieceList(u"beats"_s), QStringList{u"Demo / Confrontation"_s});
        QTest::keyClick(desk.window, Qt::Key_Right, Qt::AltModifier);
        QCOMPARE(desk.backend.pieceList(u"beats"_s), QStringList{u"Demo / Resolution"_s});
        QTest::keyClick(desk.window, Qt::Key_Right, Qt::AltModifier);
        QCOMPARE(desk.backend.pieceList(u"beats"_s), QStringList());
        QTest::keyClick(desk.window, Qt::Key_Right, Qt::AltModifier);
        QCOMPARE(desk.backend.pieceList(u"beats"_s), QStringList());
        QTest::keyClick(desk.window, Qt::Key_Left, Qt::AltModifier);
        QCOMPARE(desk.backend.pieceList(u"beats"_s), QStringList{u"Demo / Resolution"_s});
        QTest::keyClick(desk.window, Qt::Key_Left, Qt::AltModifier);
        QTest::keyClick(desk.window, Qt::Key_Left, Qt::AltModifier);
        QTest::keyClick(desk.window, Qt::Key_Left, Qt::AltModifier);
        QCOMPARE(desk.backend.pieceList(u"beats"_s), QStringList{u"Demo / Setup"_s});
        // The text was never typed into.
        QCOMPARE(desk.backend.documentText(), u"Someone knocks.\n"_s);

        // With the fields showing the piece is plain text: it stays put.
        QTest::keyClick(desk.window, Qt::Key_F, Qt::AltModifier);
        QVERIFY(desk.backend.showFields());
        QTest::keyClick(desk.window, Qt::Key_Right, Qt::AltModifier);
        QTest::keyClick(desk.window, Qt::Key_F, Qt::AltModifier);
        QVERIFY(!desk.backend.showFields());
        QTRY_COMPARE(desk.backend.pieceList(u"beats"_s), QStringList{u"Demo / Setup"_s});

        // Alt+Down goes to the next piece of the kind, and round again.
        QTest::keyClick(desk.window, Qt::Key_Down, Qt::AltModifier);
        QTRY_COMPARE(desk.window->property("docTitle").toString(), u"Row"_s);
        QTest::keyClick(desk.window, Qt::Key_Down, Qt::AltModifier);
        QTRY_COMPARE(desk.window->property("docTitle").toString(), u"Knock"_s);
    }

    // Alt+C puts the keyboard on the checklists: arrows walk them, Space
    // ticks, Escape goes back to the text, and no letter lands in it.
    void theChecklistsAreTickedByKey() {
        Desk desk;
        QVERIFY(desk.window);
        QVERIFY(desk.openQuest());
        QObject *editor = desk.window->findChild<QObject *>(u"sourceEditor"_s);
        QVERIFY(editor);
        QTRY_COMPARE(desk.focused(), editor);

        QTest::keyClick(desk.window, Qt::Key_C, Qt::AltModifier);
        QTRY_VERIFY(desk.focused() && desk.focused()->objectName() == u"checklistWalker"_s);
        QTest::keyClick(desk.window, Qt::Key_Space);
        QCOMPARE(desk.backend.pieceList(u"senses"_s), QStringList{u"sight"_s});
        QTest::keyClick(desk.window, Qt::Key_Right);
        QTest::keyClick(desk.window, Qt::Key_Space);
        QCOMPARE(desk.backend.pieceList(u"senses"_s), (QStringList{u"sight"_s, u"sound"_s}));
        QTest::keyClick(desk.window, Qt::Key_Down);
        QTest::keyClick(desk.window, Qt::Key_Right);
        QTest::keyClick(desk.window, Qt::Key_Return);
        QCOMPARE(desk.backend.pieceList(u"ending"_s), QStringList{u"Leave"_s});
        QTest::keyClick(desk.window, Qt::Key_Left);
        QTest::keyClick(desk.window, Qt::Key_Left);
        QTest::keyClick(desk.window, Qt::Key_Space);
        QCOMPARE(desk.backend.pieceList(u"senses"_s), QStringList{u"sight"_s});
        QTest::keyClick(desk.window, Qt::Key_X);
        QTest::keyClick(desk.window, Qt::Key_Escape);
        QTRY_COMPARE(desk.focused(), editor);
        QCOMPARE(desk.backend.documentText(), u"Someone knocks.\n"_s);
    }

    // In the settings a key is set by pressing it. While the field waits,
    // the press is the field's: not the window's shortcut, not Escape's
    // way out of the page.
    void aKeyIsSetInTheSettings() {
        Desk desk;
        QVERIFY(desk.window);
        QMetaObject::invokeMethod(desk.window, "showPage", Q_ARG(QVariant, u"settings"_s));
        QTRY_COMPARE(desk.named(u"keyField"_s).size(), 8);
        QQuickItem *field = desk.named(u"keyField"_s).at(0);
        const auto listen = [&] {
            field->forceActiveFocus();
            QTest::keyClick(desk.window, Qt::Key_Return);
            return field->property("listening").toBool();
        };
        const auto keys = [&] { return desk.backend.shortcuts().value(u"beatBack"_s).toString(); };

        QVERIFY(listen());
        QTest::keyClick(desk.window, Qt::Key_B, Qt::ControlModifier | Qt::AltModifier);
        QCOMPARE(keys(), u"Ctrl+Alt+B"_s);
        QVERIFY(!field->property("listening").toBool());
        QTRY_COMPARE(desk.named(u"keyReset"_s).size(), 1);

        // Refused, each with its reason: a letter, the app's own key,
        // another action's key.
        for (const auto &[key, held] : {std::pair{Qt::Key_A, Qt::KeyboardModifiers(Qt::NoModifier)},
                                        std::pair{Qt::Key_S, Qt::KeyboardModifiers(Qt::ControlModifier)},
                                        std::pair{Qt::Key_Right, Qt::KeyboardModifiers(Qt::AltModifier)}}) {
            desk.backend.setStatus(QString());
            QVERIFY(listen());
            // Waiting again clears what was said about the last press.
            QCOMPARE(field->property("warning").toString(), QString());
            QTest::keyClick(desk.window, key, held);
            QCOMPARE(keys(), u"Ctrl+Alt+B"_s);
            QVERIFY(!desk.backend.status().isEmpty());
            // And said under the row itself, not only in the status line.
            QVERIFY(field->property("refused").toBool());
            QCOMPARE(field->property("warning").toString(), desk.backend.status());
            QTRY_COMPARE(desk.named(u"keyWarning"_s).size(), 1);
            QCOMPARE(desk.named(u"keyWarning"_s).at(0)->property("text").toString(), desk.backend.status());
        }
        // The action that has the key is named.
        QVERIFY(field->property("warning").toString().contains(u"Piece Forward One Beat"_s));

        // A key the desktop may keep is taken, with a word of care.
        QVERIFY(listen());
        QTest::keyClick(desk.window, Qt::Key_G, Qt::MetaModifier);
        QCOMPARE(keys(), u"Meta+G"_s);
        QVERIFY(!field->property("refused").toBool());
        QVERIFY(!field->property("warning").toString().isEmpty());
        QCOMPARE(desk.named(u"keyWarning"_s).size(), 1);
        QVERIFY(listen());
        QTest::keyClick(desk.window, Qt::Key_B, Qt::ControlModifier | Qt::AltModifier);
        QCOMPARE(keys(), u"Ctrl+Alt+B"_s);
        QCOMPARE(desk.named(u"keyWarning"_s).size(), 0);

        QVERIFY(listen());
        QTest::keyClick(desk.window, Qt::Key_Escape);
        QVERIFY(!field->property("listening").toBool());
        QCOMPARE(desk.window->property("page").toString(), u"settings"_s);
        QCOMPARE(keys(), u"Ctrl+Alt+B"_s);

        QVERIFY(listen());
        QTest::keyClick(desk.window, Qt::Key_Backspace);
        QCOMPARE(keys(), QString());

        QMetaObject::invokeMethod(desk.named(u"keyReset"_s).at(0), "clicked");
        QCOMPARE(keys(), u"Alt+Left"_s);
        QCOMPARE(desk.named(u"keyReset"_s).size(), 0);
    }

    // Alt+N asks for the name of a new piece on the open piece's beat, and
    // Alt+S opens the list of structures; neither needs the pointer.
    void aNewPieceAndTheStructuresByKey() {
        Desk desk;
        QVERIFY(desk.window);
        QVERIFY(desk.openQuest());
        QTest::keyClick(desk.window, Qt::Key_Right, Qt::AltModifier);

        QTest::keyClick(desk.window, Qt::Key_N, Qt::AltModifier);
        QTRY_VERIFY(desk.focused() && desk.focused()->objectName() == u"stripNewName"_s);
        for (const char letter : {'T', 'i', 'd', 'e'})
            QTest::keyClick(desk.window, letter);
        QTest::keyClick(desk.window, Qt::Key_Return);
        QTRY_COMPARE(desk.window->property("docTitle").toString(), u"Tide"_s);
        QTRY_COMPARE(desk.backend.pieceList(u"beats"_s), QStringList{u"Demo / Confrontation"_s});
        QVERIFY(QFileInfo::exists(desk.f.path(u"Quests/Tide.md"_s)));
        QObject *editor = desk.window->findChild<QObject *>(u"sourceEditor"_s);
        QTRY_COMPARE(desk.focused(), editor);

        QObject *picker = desk.window->findChild<QObject *>(u"structurePicker"_s);
        QVERIFY(picker);
        QTest::keyClick(desk.window, Qt::Key_S, Qt::AltModifier);
        QTRY_VERIFY(picker->property("opened").toBool());
        // While a list is open the other keys wait.
        QTest::keyClick(desk.window, Qt::Key_Right, Qt::AltModifier);
        QCOMPARE(desk.backend.pieceList(u"beats"_s), QStringList{u"Demo / Confrontation"_s});
        QTest::keyClick(desk.window, Qt::Key_Escape);
        QTRY_VERIFY(!picker->property("visible").toBool());

        // On plain writing there is no strip: the keys do nothing, and
        // are not typed either.
        QMetaObject::invokeMethod(desk.window, "showWrite");
        QTRY_COMPARE(desk.window->property("kindTab").toInt(), -1);
        const QString before = desk.backend.documentText();
        QTest::keyClick(desk.window, Qt::Key_N, Qt::AltModifier);
        QTest::keyClick(desk.window, Qt::Key_C, Qt::AltModifier);
        QCOMPARE(desk.backend.documentText(), before);
        QVERIFY(!desk.focused() || desk.focused()->objectName() != u"stripNewName"_s);
    }
};

QTEST_MAIN(PieceTest)
#include "piece_safety_tests.moc"
