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

// How a piece of the project is shown and saved: its frontmatter stays out
// of the editor and comes back untouched, apart from the keys set here.
class PieceTest : public QObject {
    Q_OBJECT

    QTemporaryDir m_settingsDirectory;

    static void write(const QString &path, const QString &text) {
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(text.toUtf8());
    }

    static QString read(const QString &path) {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
    }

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

    // A project with one kind of piece, one checklist and a quest in it.
    struct Fixture {
        QTemporaryDir folder;
        QString quest;
        const QString front = u"---\ntags:\n  - quest\nstatus: draft\nrequires: []\n---\n"_s;
        const QString body = u"## Summary\nThe player opens his eyes.\n"_s;

        Fixture() {
            write(folder.filePath(u"Scaletta.md"_s),
                  u"# Test\n\n## Parts\n- Demo: Three acts\n\n## Pieces\n- Quests: Quests\n\n"
                  "## Checklists\n- Senses: sight, sound\n"_s);
            quest = folder.filePath(u"Quests/01 First.md"_s);
            write(quest, front + u"\n"_s + body);
            write(folder.filePath(u"Plain.md"_s), front + body);
        }
    };

private slots:
    void initTestCase() {
        QStandardPaths::setTestModeEnabled(true);
        QVERIFY(m_settingsDirectory.isValid());
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_settingsDirectory.path());
    }

    void init() {
        QSettings().clear();
    }

    void hidesAPiecesFrontmatterAndSavesItBack() {
        Fixture fixture;
        Backend backend;
        QTextDocument *document = attach(&backend);
        QVERIFY(document);
        backend.vault()->setFolder(fixture.folder.path());
        QVERIFY(backend.project()->enabled());

        backend.open(QUrl::fromLocalFile(fixture.quest));
        QVERIFY(backend.pieceMode());
        QCOMPARE(backend.documentText(), fixture.body);
        QVERIFY(!backend.modified());
        QCOMPARE(backend.pieceList(u"tags"_s), QStringList{u"quest"_s});

        document->setPlainText(fixture.body + u"More.\n"_s);
        QVERIFY(backend.editorTextChanged());
        QVERIFY(backend.modified());
        backend.save();
        QVERIFY(!backend.modified());
        QCOMPARE(read(fixture.quest), fixture.front + u"\n"_s + fixture.body + u"More.\n"_s);

        // Typing the text back to what is on disk is no change.
        document->setPlainText(fixture.body);
        QVERIFY(backend.editorTextChanged());
        QVERIFY(backend.modified());
        document->setPlainText(fixture.body + u"More.\n"_s);
        QVERIFY(backend.editorTextChanged());
        QVERIFY(!backend.modified());
    }

    void showsOtherFilesWhole() {
        Fixture fixture;
        Backend backend;
        QVERIFY(attach(&backend));
        backend.vault()->setFolder(fixture.folder.path());

        backend.open(QUrl::fromLocalFile(fixture.folder.filePath(u"Plain.md"_s)));
        QVERIFY(!backend.pieceMode());
        QCOMPARE(backend.documentText(), fixture.front + fixture.body);
    }

    void placingAndTickingSaveAtOnceAndTouchNothingElse() {
        Fixture fixture;
        Backend backend;
        QVERIFY(attach(&backend));
        backend.vault()->setFolder(fixture.folder.path());
        backend.open(QUrl::fromLocalFile(fixture.quest));

        QSignalSpy changed(&backend, &Backend::pieceChanged);
        backend.setPieceList(u"beats"_s, backend.project()->withPlacement({}, 0, 1));
        QCOMPARE(changed.count(), 1);
        QVERIFY(!backend.modified());
        QCOMPARE(read(fixture.quest),
                 u"---\ntags:\n  - quest\nstatus: draft\nrequires: []\nbeats:\n  - Demo / Confrontation\n---\n\n"_s
                     + fixture.body);
        // The project reads the files, so the strip sees it straight away.
        QCOMPARE(backend.project()->pieces(0, 0).at(0).toMap().value(u"beat"_s).toInt(), 1);

        backend.setPieceList(u"senses"_s, {u"sound"_s});
        QCOMPARE(backend.pieceList(u"senses"_s), QStringList{u"sound"_s});
        backend.setPieceList(u"senses"_s, {});
        backend.setPieceList(u"beats"_s, {});
        QCOMPARE(read(fixture.quest), fixture.front + u"\n"_s + fixture.body);
    }

    void aPieceWithoutFrontmatterGetsABlockOnlyWhileItHoldsSomething() {
        Fixture fixture;
        const QString bare = fixture.folder.filePath(u"Quests/02 Bare.md"_s);
        write(bare, u"Just text.\n"_s);
        Backend backend;
        QVERIFY(attach(&backend));
        backend.vault()->setFolder(fixture.folder.path());
        backend.open(QUrl::fromLocalFile(bare));
        QVERIFY(backend.pieceMode());
        QCOMPARE(backend.documentText(), u"Just text.\n"_s);

        backend.setPieceList(u"senses"_s, {u"sight"_s});
        QCOMPARE(read(bare), u"---\nsenses:\n  - sight\n---\n\nJust text.\n"_s);
        backend.setPieceList(u"senses"_s, {});
        QCOMPARE(read(bare), u"Just text.\n"_s);
    }

    void showingFieldsBringsTheFrontmatterBackAsText() {
        Fixture fixture;
        Backend backend;
        QVERIFY(attach(&backend));
        backend.vault()->setFolder(fixture.folder.path());
        backend.open(QUrl::fromLocalFile(fixture.quest));

        backend.setShowFields(true);
        QVERIFY(!backend.pieceMode());
        QCOMPARE(backend.documentText(), fixture.front + u"\n"_s + fixture.body);
        backend.setShowFields(false);
        QVERIFY(backend.pieceMode());
        QCOMPARE(backend.documentText(), fixture.body);
        QCOMPARE(read(fixture.quest), fixture.front + u"\n"_s + fixture.body);
    }

    void aRenamedChecklistReachesTheOpenPieceWithoutAPrompt() {
        Fixture fixture;
        Backend backend;
        QVERIFY(attach(&backend));
        backend.vault()->setFolder(fixture.folder.path());
        backend.open(QUrl::fromLocalFile(fixture.quest));
        backend.setPieceList(u"senses"_s, {u"sight"_s});

        QSignalSpy external(&backend, &Backend::externalChangeDetected);
        backend.project()->setChecklistName(0, u"Feel"_s);
        QCOMPARE(backend.pieceList(u"feel"_s), QStringList{u"sight"_s});
        QVERIFY(backend.pieceList(u"senses"_s).isEmpty());
        QVERIFY(!backend.modified());
        // The watcher finds the file as the backend already knows it.
        QTest::qWait(300);
        QCOMPARE(external.count(), 0);
        QCOMPARE(backend.documentText(), fixture.body);
    }

    void aRenamedBeatTakesItsPiecesAlongWhenTheStructureNoteIsLeft() {
        Fixture fixture;
        Backend backend;
        QTextDocument *document = attach(&backend);
        QVERIFY(document);
        backend.vault()->setFolder(fixture.folder.path());
        backend.open(QUrl::fromLocalFile(fixture.quest));
        backend.setPieceList(u"beats"_s, {u"Demo / Setup"_s});

        const QString note = backend.project()->structurePath(u"Three acts"_s);
        QVERIFY(!note.isEmpty());
        backend.open(QUrl::fromLocalFile(note));
        QString text = backend.documentText();
        QVERIFY(text.contains(u"## Setup"_s));
        text.replace(u"## Setup"_s, u"## Opening"_s);
        document->setPlainText(text);
        QVERIFY(backend.editorTextChanged());
        backend.save();
        // Not yet: half-typed names would scatter the pieces.
        QVERIFY(read(fixture.quest).contains(u"Demo / Setup"_s));

        backend.open(QUrl::fromLocalFile(fixture.quest));
        QCOMPARE(backend.pieceList(u"beats"_s), QStringList{u"Demo / Opening"_s});
        QCOMPARE(backend.project()->beatOf(backend.pieceList(u"beats"_s), 0), 0);
    }

    void aRecoveredPieceComesBackWhole() {
        Fixture fixture;
        {
            Backend backend;
            QTextDocument *document = attach(&backend);
            QVERIFY(document);
            backend.vault()->setFolder(fixture.folder.path());
            backend.open(QUrl::fromLocalFile(fixture.quest));
            backend.holdAutoSave(true);
            document->setPlainText(u"Unsaved words.\n"_s);
            QVERIFY(backend.editorTextChanged());
            backend.writeRecovery();
        }
        Backend backend;
        QVERIFY(attach(&backend));
        QVERIFY(backend.modified());
        QVERIFY(backend.pieceMode());
        QCOMPARE(backend.documentText(), u"Unsaved words.\n"_s);
        backend.save();
        QCOMPARE(read(fixture.quest), fixture.front + u"\n"_s + u"Unsaved words.\n"_s);
    }
};

QTEST_MAIN(PieceTest)
#include "piece_tests.moc"
