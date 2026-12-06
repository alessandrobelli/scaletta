#include <QtTest>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>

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

void write(const QString &path, const QString &text) {
    writeBytes(path, text.toUtf8());
}

QByteArray readBytes(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return QByteArrayLiteral("<unreadable>");
    return file.readAll();
}

QString read(const QString &path) {
    return QString::fromUtf8(readBytes(path));
}

QStringList column(const QVariantList &list, const QString &key) {
    QStringList values;
    for (const QVariant &entry : list)
        values.append(entry.toMap().value(key).toString());
    return values;
}

QList<int> numbers(const QVariantList &list, const QString &key = {}) {
    QList<int> values;
    for (const QVariant &entry : list)
        values.append(key.isEmpty() ? entry.toInt() : entry.toMap().value(key).toInt());
    return values;
}

const QString settingsExample = u"# Lighthouse\n"
                                "\n"
                                "## Parts\n"
                                "- Demo: Beat sheet\n"
                                "- Full game: Hero's Journey\n"
                                "\n"
                                "## Pieces\n"
                                "- Quests: Quests\n"
                                "- Notes: 30 Notes\n"
                                "\n"
                                "## Checklists\n"
                                "- Senses: sight, sound, touch, smell, taste\n"
                                "- Ending: Blind loop, The way out, Become the Clerk\n"_s;

const QString wakeUp = u"---\n"
                       "beats:\n"
                       "  - Demo / Hook\n"
                       "  - Full game / Call\n"
                       "senses:\n"
                       "  - sight\n"
                       "  - Smell\n"
                       "  - telepathy\n"
                       "---\n"
                       "One two three four.\n"_s;

const QString findTheKey = u"---\n"
                           "tags:\n"
                           "  - quest\n"
                           "status: draft\n"
                           "beats: [Demo / Turn]\n"
                           "ending: Blind loop\n"
                           "---\n"
                           "five words are right here\n"_s;

const QString lost = u"---\nbeats:\n  - Demo / Nowhere\n---\nlost\n"_s;
const QString plain = u"No frontmatter at all.\n"_s;
const QString idea = u"---\nbeats:\n  - Full game / Ordeal\n---\nan idea\n"_s;

// A small project on disk, and a settings file of its own.
struct Fixture {
    QTemporaryDir folder;
    QTemporaryDir state;
    QSettings settings;

    Fixture() : settings(state.filePath(u"project.ini"_s), QSettings::IniFormat) {}

    QString path(const QString &relative) const { return folder.filePath(relative); }

    void fill() {
        write(path(u"Scaletta.md"_s), settingsExample);
        write(path(u"Structures/Beat sheet.md"_s),
              u"# Whatever this says\n\n## Hook\nGrab them.\n  Fast.  \n\n## Turn\n\n## End\nClose it.\n"_s);
        write(path(u"Quests/01 Wake up.md"_s), wakeUp);
        write(path(u"Quests/02 Find the key.md"_s), findTheKey);
        write(path(u"Quests/03 Lost.md"_s), lost);
        write(path(u"Quests/04 Plain.md"_s), plain);
        write(path(u"Quests/_template.md"_s), wakeUp);
        write(path(u"Quests/.hidden.md"_s), wakeUp);
        write(path(u"Quests/00 Index.md"_s), wakeUp);
        write(path(u"Quests/index.md"_s), wakeUp);
        write(path(u"Quests/notes.txt"_s), wakeUp);
        write(path(u"Quests/Deeper/Too deep.md"_s), wakeUp);
        write(path(u"30 Notes/Idea.md"_s), idea);
    }
};
} // namespace

class ProjectTest : public QObject {
    Q_OBJECT

private slots:
    void splitJoinRoundTrip_data() {
        QTest::addColumn<QString>("text");
        QTest::addColumn<bool>("has");
        QTest::addColumn<QString>("yaml");
        QTest::addColumn<QString>("body");

        QTest::newRow("empty") << u""_s << false << u""_s << u""_s;
        QTest::newRow("no frontmatter") << u"# Title\n\nText.\n"_s << false << u""_s << u"# Title\n\nText.\n"_s;
        QTest::newRow("only a delimiter") << u"---"_s << false << u""_s << u"---"_s;
        QTest::newRow("only a delimiter line") << u"---\n"_s << false << u""_s << u"---\n"_s;
        QTest::newRow("never closed") << u"---\nkey: a\n\nText.\n"_s << false << u""_s
                                      << u"---\nkey: a\n\nText.\n"_s;
        QTest::newRow("block and body") << u"---\nkey: a\n---\nText.\n"_s << true << u"key: a\n"_s
                                        << u"Text.\n"_s;
        QTest::newRow("empty block") << u"---\n---\nText."_s << true << u""_s << u"Text."_s;
        QTest::newRow("crlf") << u"---\r\nkey: a\r\nother: b\r\n---\r\nText.\r\n"_s << true
                              << u"key: a\r\nother: b\r\n"_s << u"Text.\r\n"_s;
        QTest::newRow("ends at the closing line") << u"---\nkey: a\n---"_s << true << u"key: a\n"_s
                                                  << u""_s;
        QTest::newRow("ends after the closing line") << u"---\nkey: a\n---\n"_s << true
                                                     << u"key: a\n"_s << u""_s;
        QTest::newRow("closed with dots") << u"---\nkey: a\n...\nText.\n"_s << true << u"key: a\n"_s
                                          << u"Text.\n"_s;
        QTest::newRow("spaces after the delimiters") << u"--- \nkey: a\n---\t\nText.\n"_s << true
                                                     << u"key: a\n"_s << u"Text.\n"_s;
        QTest::newRow("not at the start") << u"Text.\n---\nkey: a\n---\n"_s << false << u""_s
                                          << u"Text.\n---\nkey: a\n---\n"_s;
        QTest::newRow("four dashes") << u"----\nkey: a\n---\n"_s << false << u""_s
                                     << u"----\nkey: a\n---\n"_s;
        QTest::newRow("a rule later in the body") << u"---\nkey: a\n---\nText.\n\n---\n\nMore.\n"_s
                                                  << true << u"key: a\n"_s
                                                  << u"Text.\n\n---\n\nMore.\n"_s;
    }

    void splitJoinRoundTrip() {
        QFETCH(QString, text);
        QFETCH(bool, has);
        QFETCH(QString, yaml);
        QFETCH(QString, body);

        const Frontmatter::Parts parts = Frontmatter::split(text);
        QCOMPARE(parts.has, has);
        QCOMPARE(parts.yaml, yaml);
        QCOMPARE(parts.body, body);
        QCOMPARE(Frontmatter::join(parts), text);
    }

    void splitKeepsTheDelimiterLines() {
        const Frontmatter::Parts crlf = Frontmatter::split(u"---\r\nkey: a\r\n...\r\nText."_s);
        QCOMPARE(crlf.open, u"---\r\n"_s);
        QCOMPARE(crlf.close, u"...\r\n"_s);

        const Frontmatter::Parts atEnd = Frontmatter::split(u"---\nkey: a\n---"_s);
        QCOMPARE(atEnd.open, u"---\n"_s);
        QCOMPARE(atEnd.close, u"---"_s);
    }

    void joinCreatesABlock() {
        Frontmatter::Parts parts = Frontmatter::split(u"Text.\n"_s);
        QVERIFY(!parts.has);
        parts.yaml = Frontmatter::setList(parts.yaml, u"beats"_s, {u"Demo / Hook"_s});
        QCOMPARE(Frontmatter::join(parts), u"---\nbeats:\n  - Demo / Hook\n---\nText.\n"_s);
    }

    void list_data() {
        QTest::addColumn<QString>("yaml");
        QTest::addColumn<QStringList>("values");

        QTest::newRow("block") << u"beats:\n  - Demo / Hook\n  - Full game / Call\nstatus: draft\n"_s
                               << QStringList{u"Demo / Hook"_s, u"Full game / Call"_s};
        QTest::newRow("unindented block") << u"status: draft\nbeats:\n- Demo / Hook\n- Full game / Call\n"_s
                                          << QStringList{u"Demo / Hook"_s, u"Full game / Call"_s};
        QTest::newRow("flow") << u"beats: [Demo / Hook, Full game / Call]\n"_s
                              << QStringList{u"Demo / Hook"_s, u"Full game / Call"_s};
        QTest::newRow("flow with quotes") << u"beats: [a, \"b, c\", 'd']\n"_s
                                          << QStringList{u"a"_s, u"b, c"_s, u"d"_s};
        QTest::newRow("flow over lines") << u"beats: [a,\n  \"b, c\",\n  d]\nstatus: draft\n"_s
                                         << QStringList{u"a"_s, u"b, c"_s, u"d"_s};
        QTest::newRow("empty flow") << u"beats: []\n"_s << QStringList{};
        QTest::newRow("scalar") << u"beats: Demo / Hook\n"_s << QStringList{u"Demo / Hook"_s};
        QTest::newRow("double quoted") << u"beats: \"Demo: one / \\\"Hook\\\"\"\n"_s
                                       << QStringList{u"Demo: one / \"Hook\""_s};
        QTest::newRow("single quoted") << u"beats: 'It''s / here'\n"_s
                                       << QStringList{u"It's / here"_s};
        QTest::newRow("quoted items") << u"beats:\n  - \"Demo / A: B\"\n  - 'Demo / C'\n"_s
                                      << QStringList{u"Demo / A: B"_s, u"Demo / C"_s};
        QTest::newRow("comments") << u"beats: # where it sits\n  - Demo / Hook # the start\n  - C# / D#\n"_s
                                  << QStringList{u"Demo / Hook"_s, u"C# / D#"_s};
        QTest::newRow("blank line inside") << u"beats:\n  - a\n\n  - b\n\nstatus: draft\n"_s
                                           << QStringList{u"a"_s, u"b"_s};
        QTest::newRow("crlf") << u"beats:\r\n  - a\r\n  - b\r\nstatus: draft\r\n"_s
                              << QStringList{u"a"_s, u"b"_s};
        QTest::newRow("absent") << u"status: draft\n"_s << QStringList{};
        QTest::newRow("no value") << u"beats:\nstatus: draft\n"_s << QStringList{};
        QTest::newRow("null") << u"beats: null\n"_s << QStringList{};
        QTest::newRow("longer key") << u"beatsheet:\n  - a\n"_s << QStringList{};
        QTest::newRow("nested key") << u"meta:\n  beats:\n    - a\n"_s << QStringList{};
        QTest::newRow("nested map") << u"beats:\n  first: a\n  - b\n"_s << QStringList{};
        QTest::newRow("items of an item") << u"beats:\n  - a\n    - inner\n  - b\n"_s
                                          << QStringList{u"a"_s, u"b"_s};
        QTest::newRow("no line ending") << u"beats:\n  - a"_s << QStringList{u"a"_s};
    }

    void list() {
        QFETCH(QString, yaml);
        QFETCH(QStringList, values);
        QCOMPARE(Frontmatter::list(yaml, u"beats"_s), values);
    }

    void setListLeavesTheOtherLinesAlone() {
        const QString before = u"title: \"The Clerk: a study\"\n"
                               "tags:\n"
                               "  - quest\n"
                               "  - act-1\n"
                               "status: draft\n"
                               "requires: []\n"
                               "# where it sits\n"_s;
        const QString after = u"meta:\n"
                              "  author: me\n"
                              "  beats:\n"
                              "    - not this one\n"
                              "aliases: [one, \"two, three\"]\n"_s;
        const QString yaml = before + u"beats:\n  - Demo / Catalyst\n"_s + after;

        // Replaced where it stands.
        const QStringList values{u"Demo / Midpoint"_s, u"Full game / Ordeal"_s};
        QCOMPARE(Frontmatter::setList(yaml, u"beats"_s, values),
                 before + u"beats:\n  - Demo / Midpoint\n  - Full game / Ordeal\n"_s + after);
        // Removed.
        QCOMPARE(Frontmatter::setList(yaml, u"beats"_s, {}), before + after);
        // A new key goes at the end.
        QCOMPARE(Frontmatter::setList(yaml, u"senses"_s, {u"sight"_s}),
                 yaml + u"senses:\n  - sight\n"_s);
        // Removing a key that is not there changes nothing.
        QCOMPARE(Frontmatter::setList(yaml, u"senses"_s, {}), yaml);
        // The flow form becomes the block form, in the same place.
        QCOMPARE(Frontmatter::setList(yaml, u"requires"_s, {u"a key"_s}),
                 QString(yaml).replace(u"requires: []\n"_s, u"requires:\n  - a key\n"_s));
        QCOMPARE(Frontmatter::setList(yaml, u"aliases"_s, {u"one"_s}),
                 before + u"beats:\n  - Demo / Catalyst\n"_s
                     + QString(after).replace(u"aliases: [one, \"two, three\"]\n"_s,
                                              u"aliases:\n  - one\n"_s));
    }

    void setListEdges() {
        QCOMPARE(Frontmatter::setList(u""_s, u"beats"_s, {u"a"_s}), u"beats:\n  - a\n"_s);
        // A block cut short still gets whole lines.
        QCOMPARE(Frontmatter::setList(u"status: draft"_s, u"beats"_s, {u"a"_s}),
                 u"status: draft\nbeats:\n  - a\n"_s);
        // Items written at the key's column stay there.
        QCOMPARE(Frontmatter::setList(u"beats:\n- a\n- b\nstatus: draft\n"_s, u"beats"_s, {u"c"_s}),
                 u"beats:\n- c\nstatus: draft\n"_s);
        // The blank line before the next key is not the list's.
        QCOMPARE(Frontmatter::setList(u"beats:\n  - a\n\nstatus: draft\n"_s, u"beats"_s, {}),
                 u"\nstatus: draft\n"_s);
        // A flow list over several lines goes as a whole.
        QCOMPARE(Frontmatter::setList(u"beats: [a,\n  b]\nstatus: draft\n"_s, u"beats"_s, {u"c"_s}),
                 u"beats:\n  - c\nstatus: draft\n"_s);
    }

    void setListKeepsWindowsLineEndings() {
        const QString yaml = u"status: draft\r\nbeats:\r\n  - a\r\ntags: [x]\r\n"_s;
        QCOMPARE(Frontmatter::setList(yaml, u"beats"_s, {u"b"_s, u"c"_s}),
                 u"status: draft\r\nbeats:\r\n  - b\r\n  - c\r\ntags: [x]\r\n"_s);
        QCOMPARE(Frontmatter::setList(yaml, u"senses"_s, {u"sight"_s}),
                 yaml + u"senses:\r\n  - sight\r\n"_s);
    }

    void setListQuotesWhatYamlWouldMisread() {
        const QStringList values{
            u"Demo / Hook"_s,     u"it's fine"_s,      u"Act 1: Dawn"_s, u"a #tag"_s,
            u"[bracket"_s,        u"{brace"_s,         u"*star"_s,       u"&and"_s,
            u"!bang"_s,           u"|pipe"_s,          u">more"_s,       u"'single"_s,
            u"\"double\" quote"_s, u"%percent"_s,      u"@at"_s,         u"-dash"_s,
            u" leading"_s,        u"trailing "_s,      u"back\\slash: x"_s, u"true"_s,
            u"42"_s,              u""_s,               u"ends with:"_s,
        };
        const QString yaml = Frontmatter::setList(u""_s, u"beats"_s, values);
        QCOMPARE(yaml, u"beats:\n"
                       "  - Demo / Hook\n"
                       "  - it's fine\n"
                       "  - \"Act 1: Dawn\"\n"
                       "  - \"a #tag\"\n"
                       "  - \"[bracket\"\n"
                       "  - \"{brace\"\n"
                       "  - \"*star\"\n"
                       "  - \"&and\"\n"
                       "  - \"!bang\"\n"
                       "  - \"|pipe\"\n"
                       "  - \">more\"\n"
                       "  - \"'single\"\n"
                       "  - \"\\\"double\\\" quote\"\n"
                       "  - \"%percent\"\n"
                       "  - \"@at\"\n"
                       "  - \"-dash\"\n"
                       "  - \" leading\"\n"
                       "  - \"trailing \"\n"
                       "  - \"back\\\\slash: x\"\n"
                       "  - \"true\"\n"
                       "  - \"42\"\n"
                       "  - \"\"\n"
                       "  - \"ends with:\"\n"_s);
        QCOMPARE(Frontmatter::list(yaml, u"beats"_s), values);
    }

    void renameKey() {
        const QString yaml = u"status: draft\nsenses:\n  - sight\n  - smell\nsenses_extra: [a]\n"_s;
        QCOMPARE(Frontmatter::renameKey(yaml, u"senses"_s, u"five_senses"_s),
                 u"status: draft\nfive_senses:\n  - sight\n  - smell\nsenses_extra: [a]\n"_s);
        QCOMPARE(Frontmatter::renameKey(u"senses: [a, b] # ticked\r\n"_s, u"senses"_s, u"s"_s),
                 u"s: [a, b] # ticked\r\n"_s);
        // Absent, or the new name is taken: nothing changes.
        QCOMPARE(Frontmatter::renameKey(yaml, u"ending"_s, u"finale"_s), yaml);
        QCOMPARE(Frontmatter::renameKey(yaml, u"senses"_s, u"status"_s), yaml);
    }

    void defaultsWithoutSettingsNote() {
        Fixture fixture;
        Project project(nullptr, &fixture.settings);
        QVERIFY(!project.enabled());
        QVERIFY(project.parts().isEmpty());
        // Nothing to write to yet.
        project.addPart();
        project.setName(u"Nowhere"_s);
        QVERIFY(project.parts().isEmpty());
        QCOMPARE(project.name(), QString());
        QCOMPARE(project.revision(), 0);

        project.setFolder(fixture.folder.path());
        QVERIFY(project.enabled());
        QCOMPARE(project.folder(), QDir(fixture.folder.path()).absolutePath());
        QCOMPARE(project.name(), QDir(fixture.folder.path()).dirName());
        QCOMPARE(column(project.parts(), u"name"_s), QStringList{u"Story"_s});
        QCOMPARE(column(project.parts(), u"structure"_s), QStringList{u"Three acts"_s});
        QVERIFY(project.kinds().isEmpty());
        QVERIFY(project.checklists().isEmpty());
        QVERIFY(!QFileInfo::exists(fixture.path(u"Scaletta.md"_s)));
        project.refresh();
        QVERIFY(!QFileInfo::exists(fixture.path(u"Scaletta.md"_s)));

        // The first change creates the note.
        project.setName(u"Lighthouse"_s);
        QCOMPARE(read(fixture.path(u"Scaletta.md"_s)),
                 u"# Lighthouse\n\n## Parts\n- Story: Three acts\n\n## Pieces\n\n## Checklists\n"_s);
    }

    void readsTheSettingsNoteLeniently() {
        Fixture fixture;
        write(fixture.path(u"Scaletta.md"_s),
              u"---\ntags: [settings]\n---\n"
              "\n"
              "#   Lighthouse  \r\n"
              "\n"
              "Some words about the project.\n"
              "- A bullet before any section: ignored\n"
              "\n"
              "##  parts\n"
              "\n"
              "*  Demo :   Beat sheet  \n"
              "\n"
              "- Full game: Hero's Journey: revised\n"
              "- Epilogue\n"
              "\n"
              "## Somebody's own section\n"
              "- Not a part: at all\n"
              "\n"
              "## PIECES\n"
              "- Quests: Quests\r\n"
              "+ Notes: 30 Notes\n"
              "- Scenes\n"
              "\n"
              "## Checklists\n"
              "- Senses:  sight ,sound,, touch , Sight\n"
              "- Empty:\n"
              "-No space: not a bullet\n"_s);
        Project project(nullptr, &fixture.settings);
        project.setFolder(fixture.folder.path());

        QCOMPARE(project.name(), u"Lighthouse"_s);
        QCOMPARE(column(project.parts(), u"name"_s), (QStringList{u"Demo"_s, u"Full game"_s, u"Epilogue"_s}));
        QCOMPARE(column(project.parts(), u"structure"_s),
                 (QStringList{u"Beat sheet"_s, u"Hero's Journey: revised"_s, u"Three acts"_s}));
        QCOMPARE(column(project.kinds(), u"name"_s), (QStringList{u"Quests"_s, u"Notes"_s, u"Scenes"_s}));
        QCOMPARE(column(project.kinds(), u"folder"_s), (QStringList{u"Quests"_s, u"30 Notes"_s, u"Scenes"_s}));
        const QVariantList checklists = project.checklists();
        QCOMPARE(column(checklists, u"name"_s), (QStringList{u"Senses"_s, u"Empty"_s}));
        QCOMPARE(checklists.at(0).toMap().value(u"items"_s).toStringList(),
                 (QStringList{u"sight"_s, u"sound"_s, u"touch"_s}));
        QCOMPARE(checklists.at(0).toMap().value(u"itemsText"_s).toString(), u"sight, sound, touch"_s);
        QCOMPARE(checklists.at(1).toMap().value(u"items"_s).toStringList(), QStringList{});
    }

    void readsTheExampleAsWritten() {
        Fixture fixture;
        write(fixture.path(u"Scaletta.md"_s), settingsExample);
        Project project(nullptr, &fixture.settings);
        project.setFolder(fixture.folder.path());

        QCOMPARE(project.name(), u"Lighthouse"_s);
        QCOMPARE(column(project.parts(), u"name"_s), (QStringList{u"Demo"_s, u"Full game"_s}));
        QCOMPARE(column(project.parts(), u"structure"_s), (QStringList{u"Beat sheet"_s, u"Hero's Journey"_s}));
        QCOMPARE(column(project.kinds(), u"folder"_s), (QStringList{u"Quests"_s, u"30 Notes"_s}));
        QCOMPARE(column(project.checklists(), u"key"_s), (QStringList{u"senses"_s, u"ending"_s}));
        QCOMPARE(column(project.checklists(), u"itemsText"_s),
                 (QStringList{u"sight, sound, touch, smell, taste"_s,
                              u"Blind loop, The way out, Become the Clerk"_s}));
        // Reading alone never rewrites the note.
        QCOMPARE(read(fixture.path(u"Scaletta.md"_s)), settingsExample);
    }

    void writesTheSettingsNote() {
        Fixture fixture;
        const QString note = fixture.path(u"Scaletta.md"_s);
        {
            Project project(nullptr, &fixture.settings);
            project.setFolder(fixture.folder.path());

            project.setName(u"Lighthouse"_s);
            project.setPartName(0, u"Demo"_s);
            project.setPartStructure(0, u"Beat sheet"_s);
            project.addPart();
            QCOMPARE(project.parts().at(1).toMap().value(u"name"_s).toString(), u"New part"_s);
            QCOMPARE(project.parts().at(1).toMap().value(u"structure"_s).toString(), u"Three acts"_s);
            project.setPartName(1, u"Full game"_s);
            project.setPartStructure(1, u"Hero's Journey"_s);

            project.addKind();
            QCOMPARE(project.kinds().at(0).toMap().value(u"name"_s).toString(), u"New kind"_s);
            QCOMPARE(project.kinds().at(0).toMap().value(u"folder"_s).toString(), u"New kind"_s);
            project.setKindName(0, u"Quests"_s);
            project.setKindFolder(0, u"Quests"_s);
            project.addKind();
            project.setKindName(1, u"Notes"_s);
            project.setKindFolder(1, u"30 Notes/"_s);

            project.addChecklist();
            const QVariantMap added = project.checklists().at(0).toMap();
            QCOMPARE(added.value(u"name"_s).toString(), u"New checklist"_s);
            QCOMPARE(added.value(u"key"_s).toString(), u"new_checklist"_s);
            QCOMPARE(added.value(u"items"_s).toStringList(), (QStringList{u"one"_s, u"two"_s}));
            QCOMPARE(added.value(u"itemsText"_s).toString(), u"one, two"_s);
            project.setChecklistName(0, u"Senses"_s);
            project.setChecklistItems(0, u"sight, sound,touch ,smell,  taste,"_s);
            project.addChecklist();
            project.setChecklistName(1, u"Ending"_s);
            project.setChecklistItems(1, u"Blind loop, The way out, Become the Clerk"_s);

            QCOMPARE(read(note), settingsExample);
        }

        // Another window reads back what was written, then takes it apart.
        Project project(nullptr, &fixture.settings);
        QCOMPARE(project.folder(), QDir(fixture.folder.path()).absolutePath());
        QCOMPARE(project.name(), u"Lighthouse"_s);
        QCOMPARE(column(project.parts(), u"name"_s), (QStringList{u"Demo"_s, u"Full game"_s}));
        QCOMPARE(column(project.kinds(), u"folder"_s), (QStringList{u"Quests"_s, u"30 Notes"_s}));
        QCOMPARE(column(project.checklists(), u"name"_s), (QStringList{u"Senses"_s, u"Ending"_s}));

        // Out of range: ignored, and the note is not touched.
        const int revision = project.revision();
        project.setPartName(2, u"X"_s);
        project.setPartStructure(-1, u"X"_s);
        project.removePart(2);
        project.setKindName(2, u"X"_s);
        project.setKindFolder(5, u"X"_s);
        project.removeKind(-1);
        project.setChecklistName(2, u"X"_s);
        project.setChecklistItems(2, u"X"_s);
        project.removeChecklist(7);
        QCOMPARE(project.revision(), revision);
        QCOMPARE(read(note), settingsExample);

        project.removeChecklist(0);
        project.removeKind(0);
        project.removePart(0);
        QCOMPARE(read(note), u"# Lighthouse\n\n## Parts\n- Full game: Hero's Journey\n\n## Pieces\n- Notes: 30 Notes\n\n"
                             "## Checklists\n- Ending: Blind loop, The way out, Become the Clerk\n"_s);
        // There is always a part.
        project.removePart(0);
        QCOMPARE(column(project.parts(), u"name"_s), QStringList{u"Full game"_s});
        project.removeChecklist(0);
        project.removeKind(0);
        QCOMPARE(read(note), u"# Lighthouse\n\n## Parts\n- Full game: Hero's Journey\n\n## Pieces\n\n## Checklists\n"_s);
    }

    void namesThatCouldNotBeReadBackAreRefusedOrMended() {
        Fixture fixture;
        write(fixture.path(u"Scaletta.md"_s), settingsExample);
        Project project(nullptr, &fixture.settings);
        project.setFolder(fixture.folder.path());
        const int revision = project.revision();

        // Empty, unchanged, or another part's name.
        project.setName(u"  "_s);
        project.setName(u"Lighthouse"_s);
        project.setPartName(0, u""_s);
        project.setPartName(0, u"full GAME"_s);
        project.setPartStructure(0, u" "_s);
        project.setKindName(0, u""_s);
        project.setKindFolder(0, u"  "_s);
        project.setChecklistName(0, u""_s);
        // A checklist needs a key of its own, and `beats` is taken.
        project.setChecklistName(0, u"!!!"_s);
        project.setChecklistName(0, u"Beats"_s);
        project.setChecklistName(0, u"ENDING"_s);
        project.setChecklistItems(0, u"sight,sound,touch,smell,taste"_s);
        QCOMPARE(project.revision(), revision);
        QCOMPARE(read(fixture.path(u"Scaletta.md"_s)), settingsExample);

        // What the note's lines and a placement are split on cannot be in a name.
        project.setPartName(0, u"Act 1: Dawn / Dusk"_s);
        project.setKindName(0, u"Side:  quests\n"_s);
        project.setChecklistItems(1, u""_s);
        project.addPart();
        project.addPart();
        project.addChecklist();
        project.addChecklist();
        const QStringList partNames{u"Act 1 - Dawn - Dusk"_s, u"Full game"_s, u"New part"_s, u"New part 2"_s};
        QCOMPARE(column(project.parts(), u"name"_s), partNames);
        QCOMPARE(column(project.checklists(), u"key"_s),
                 (QStringList{u"senses"_s, u"ending"_s, u"new_checklist"_s, u"new_checklist_2"_s}));

        Project again(nullptr, &fixture.settings);
        QCOMPARE(column(again.parts(), u"name"_s), partNames);
        QCOMPARE(column(again.kinds(), u"name"_s), (QStringList{u"Side - quests"_s, u"Notes"_s}));
        QCOMPARE(again.checklists().at(1).toMap().value(u"name"_s).toString(), u"Ending"_s);
        QCOMPARE(again.checklists().at(1).toMap().value(u"items"_s).toStringList(), QStringList{});
    }

    void remembersTheFolder() {
        Fixture fixture;
        QString gone;
        {
            QTemporaryDir other;
            gone = other.path();
            Project project(nullptr, &fixture.settings);
            project.setFolder(fixture.folder.path() + u"/"_s);
            QCOMPARE(fixture.settings.value(u"project/folder"_s).toString(),
                     QDir(fixture.folder.path()).absolutePath());
            Project second(nullptr, &fixture.settings);
            QCOMPARE(second.folder(), project.folder());
            QVERIFY(second.enabled());

            project.setFolder(gone);
            QCOMPARE(fixture.settings.value(u"project/folder"_s).toString(), gone);
        }
        // A folder that has since been deleted is not restored.
        QVERIFY(!QDir(gone).exists());
        Project project(nullptr, &fixture.settings);
        QVERIFY(!project.enabled());
        QCOMPARE(project.folder(), QString());

        project.setFolder(fixture.folder.path());
        project.setFolder(QString());
        QVERIFY(!project.enabled());
        QVERIFY(project.parts().isEmpty());
        QCOMPARE(fixture.settings.value(u"project/folder"_s).toString(), QString());
    }

    void listsStructures() {
        Fixture fixture;
        fixture.fill();
        // A project file takes the place of the built-in with its name.
        write(fixture.path(u"Structures/three acts.md"_s), u"## One\n## Two\n"_s);
        write(fixture.path(u"Structures/.hidden.md"_s), u"## One\n"_s);
        write(fixture.path(u"Structures/readme.txt"_s), u"## One\n"_s);
        Project project(nullptr, &fixture.settings);
        project.setFolder(fixture.folder.path());

        const QVariantList structures = project.structures();
        QCOMPARE(column(structures, u"name"_s),
                 (QStringList{u"Beat sheet"_s, u"three acts"_s, u"Hero's Journey"_s, u"Story Circle"_s,
                              u"Save the Cat"_s, u"Kishōtenketsu"_s, u"Narrative Legos"_s}));
        QCOMPARE(numbers(structures, u"beats"_s), (QList<int>{3, 2, 12, 8, 15, 4, 6}));
        QCOMPARE(column(structures, u"builtin"_s),
                 (QStringList{u"false"_s, u"false"_s, u"true"_s, u"true"_s, u"true"_s, u"true"_s,
                              u"true"_s}));
        QCOMPARE(project.beatNames(u"Three acts"_s), (QStringList{u"One"_s, u"Two"_s}));

        // Without a project the built-in ones are still there.
        project.setFolder(QString());
        QCOMPARE(column(project.structures(), u"name"_s),
                 (QStringList{u"Hero's Journey"_s, u"Story Circle"_s, u"Save the Cat"_s,
                              u"Kishōtenketsu"_s, u"Three acts"_s, u"Narrative Legos"_s}));
        QCOMPARE(project.beatNames(u"Three acts"_s),
                 (QStringList{u"Setup"_s, u"Confrontation"_s, u"Resolution"_s}));
    }

    void parsesBeats() {
        Fixture fixture;
        fixture.fill();
        write(fixture.path(u"Structures/Odd.md"_s),
              u"---\ntags: [structure]\n---\n# Odd\nBefore any beat: ignored.\n\n##\nNameless: ignored.\n\n"
              "## First   \r\nLine one.\r\n\r\n### Not a beat\r\nLine two.\r\n##Neither\r\n## Second\r\n"_s);
        Project project(nullptr, &fixture.settings);
        project.setFolder(fixture.folder.path());

        const QVariantList beats = project.beats(u"Beat sheet"_s);
        QCOMPARE(column(beats, u"name"_s), (QStringList{u"Hook"_s, u"Turn"_s, u"End"_s}));
        QCOMPARE(column(beats, u"ref"_s), (QStringList{u"Grab them. Fast."_s, u""_s, u"Close it."_s}));
        QCOMPARE(project.beatNames(u"  beat SHEET "_s), (QStringList{u"Hook"_s, u"Turn"_s, u"End"_s}));

        const QVariantList odd = project.beats(u"Odd"_s);
        QCOMPARE(column(odd, u"name"_s), (QStringList{u"First"_s, u"Second"_s}));
        QCOMPARE(column(odd, u"ref"_s),
                 (QStringList{u"Line one. ### Not a beat Line two. ##Neither"_s, u""_s}));

        const QVariantList journey = project.beats(u"Hero's Journey"_s);
        QCOMPARE(journey.size(), 12);
        QCOMPARE(journey.first().toMap().value(u"name"_s).toString(), u"Ordinary World"_s);
        QCOMPARE(journey.first().toMap().value(u"ref"_s).toString(), u"Life before anything changes."_s);
        QCOMPARE(journey.last().toMap().value(u"name"_s).toString(), u"Return"_s);
        QCOMPARE(journey.last().toMap().value(u"ref"_s).toString(), u"Home, or not, carrying what was won."_s);
        QCOMPARE(project.beatNames(u"Story Circle"_s),
                 (QStringList{u"You"_s, u"Need"_s, u"Go"_s, u"Search"_s, u"Find"_s, u"Take"_s, u"Return"_s,
                              u"Change"_s}));
        QCOMPARE(project.beatNames(u"Kishōtenketsu"_s), (QStringList{u"Ki"_s, u"Shō"_s, u"Ten"_s, u"Ketsu"_s}));
        QCOMPARE(project.beats(u"Save the Cat"_s).at(8).toMap().value(u"ref"_s).toString(),
                 u"A false win or a false loss. Stakes rise."_s);

        QVERIFY(project.beats(u"No such structure"_s).isEmpty());
        QVERIFY(project.beatNames(u"No such structure"_s).isEmpty());
    }

    void structurePathCopiesABuiltIn() {
        Fixture fixture;
        fixture.fill();
        Project project(nullptr, &fixture.settings);
        QCOMPARE(project.structurePath(u"Story Circle"_s), QString());
        project.setFolder(fixture.folder.path());
        QSignalSpy changed(&project, &Project::changed);

        // The project's own: just its path.
        QCOMPARE(project.structurePath(u"beat sheet"_s),
                 QDir(fixture.folder.path()).absoluteFilePath(u"Structures/Beat sheet.md"_s));
        QCOMPARE(project.structurePath(u"No such structure"_s), QString());
        QCOMPARE(changed.count(), 0);

        const QString path = project.structurePath(u"story circle"_s);
        QCOMPARE(path, QDir(fixture.folder.path()).absoluteFilePath(u"Structures/Story Circle.md"_s));
        QVERIFY(read(path).startsWith(u"# Story Circle\n\nDan Harmon's eight steps, made to loop. For episodes and quests.\n\n"
                                     "## You\nA character in a zone of comfort.\n\n## Need\n"_s));
        QVERIFY(read(path).endsWith(u"## Change\nHaving changed.\n"_s));
        QCOMPARE(changed.count(), 1);
        QCOMPARE(column(project.structures(), u"name"_s).mid(0, 2),
                 (QStringList{u"Beat sheet"_s, u"Story Circle"_s}));
        QCOMPARE(project.structures().at(1).toMap().value(u"builtin"_s).toBool(), false);
        QCOMPARE(project.beats(u"Story Circle"_s).size(), 8);

        // The copy is the writer's from here on and is not written over.
        write(path, u"## Mine\n"_s);
        QCOMPARE(project.structurePath(u"Story Circle"_s), path);
        QCOMPARE(read(path), u"## Mine\n"_s);

        // The folder is made when there is none.
        Fixture bare;
        Project second(nullptr, &bare.settings);
        second.setFolder(bare.folder.path());
        const QString copied = second.structurePath(u"Kishōtenketsu"_s);
        QCOMPARE(copied, QDir(bare.folder.path()).absoluteFilePath(u"Structures/Kishōtenketsu.md"_s));
        QVERIFY(read(copied).contains(u"## Shō\nDevelop them, without conflict.\n"_s));
    }

    void createStructureNumbersTheName() {
        Fixture fixture;
        Project project(nullptr, &fixture.settings);
        QCOMPARE(project.createStructure(), QString());
        project.setFolder(fixture.folder.path());
        QSignalSpy changed(&project, &Project::changed);

        const QDir folder(fixture.folder.path());
        const QString first = project.createStructure();
        QCOMPARE(first, folder.absoluteFilePath(u"Structures/Untitled structure.md"_s));
        QCOMPARE(read(first), u"# Untitled structure\n\n## First beat\nWhat belongs here.\n\n"
                              "## Second beat\nWhat belongs here.\n"_s);
        const QString second = project.createStructure();
        QCOMPARE(second, folder.absoluteFilePath(u"Structures/Untitled structure 2.md"_s));
        QVERIFY(read(second).startsWith(u"# Untitled structure 2\n\n## First beat\n"_s));
        // A file that appeared since the last refresh is not written over.
        write(fixture.path(u"Structures/Untitled structure 3.md"_s), u"## Mine\n"_s);
        QCOMPARE(project.createStructure(), folder.absoluteFilePath(u"Structures/Untitled structure 4.md"_s));
        QCOMPARE(read(fixture.path(u"Structures/Untitled structure 3.md"_s)), u"## Mine\n"_s);

        QCOMPARE(changed.count(), 3);
        QCOMPARE(column(project.structures(), u"name"_s).mid(0, 4),
                 (QStringList{u"Untitled structure"_s, u"Untitled structure 2"_s, u"Untitled structure 3"_s,
                              u"Untitled structure 4"_s}));
        QCOMPARE(project.beatNames(u"Untitled structure 2"_s), (QStringList{u"First beat"_s, u"Second beat"_s}));
    }

    void createStructureWithAName() {
        Fixture fixture;
        fixture.fill();
        Project project(nullptr, &fixture.settings);
        QCOMPARE(project.createStructure(u"Too early"_s), QString());
        project.setFolder(fixture.folder.path());
        QSignalSpy changed(&project, &Project::changed);
        const QDir folder(fixture.folder.path());

        const QString path = project.createStructure(u"  Five acts.MD "_s);
        QCOMPARE(path, folder.absoluteFilePath(u"Structures/Five acts.md"_s));
        QCOMPARE(read(path), u"# Five acts\n\n## First beat\nWhat belongs here.\n\n"
                             "## Second beat\nWhat belongs here.\n"_s);
        QCOMPARE(changed.count(), 1);
        QCOMPARE(column(project.structures(), u"name"_s).mid(0, 2), (QStringList{u"Beat sheet"_s, u"Five acts"_s}));
        QCOMPARE(project.beatNames(u"Five acts"_s), (QStringList{u"First beat"_s, u"Second beat"_s}));

        // Taken, whatever the case, or unusable.
        write(path, u"## Mine\n"_s);
        QCOMPARE(project.createStructure(u"Five acts"_s), QString());
        QCOMPARE(project.createStructure(u"five ACTS.md"_s), QString());
        QCOMPARE(project.createStructure(u"BEAT sheet"_s), QString());
        QCOMPARE(read(path), u"## Mine\n"_s);
        // On disk since the last refresh.
        write(fixture.path(u"Structures/Seven acts.md"_s), u"## Mine\n"_s);
        QCOMPARE(project.createStructure(u"Seven acts"_s), QString());
        QCOMPARE(read(fixture.path(u"Structures/Seven acts.md"_s)), u"## Mine\n"_s);
        QCOMPARE(project.createStructure(u"a/b"_s), QString());
        QCOMPARE(project.createStructure(u"../escaped"_s), QString());
        QCOMPARE(project.createStructure(u".hidden"_s), QString());
        QCOMPARE(project.createStructure(u".md"_s), QString());
        QCOMPARE(changed.count(), 1);
        QVERIFY(!QFileInfo::exists(fixture.path(u"escaped.md"_s)));

        // Only spaces is no name at all.
        QCOMPARE(project.createStructure(u"   "_s), folder.absoluteFilePath(u"Structures/Untitled structure.md"_s));
        // A built-in's name is taken, in any case: a new note under it
        // would stand in for the built-in in every part that follows it.
        const QStringList circle = project.beatNames(u"Story Circle"_s);
        QCOMPARE(project.createStructure(u"Story Circle"_s), QString());
        QCOMPARE(project.createStructure(u"story CIRCLE"_s), QString());
        QVERIFY(!QFileInfo::exists(folder.absoluteFilePath(u"Structures/Story Circle.md"_s)));
        QVERIFY(!QFileInfo::exists(folder.absoluteFilePath(u"Structures/story CIRCLE.md"_s)));
        QCOMPARE(project.beatNames(u"Story Circle"_s), circle);
        QCOMPARE(changed.count(), 2);
    }

    void listsPieces() {
        Fixture fixture;
        fixture.fill();
        Project project(nullptr, &fixture.settings);
        project.setFolder(fixture.folder.path());
        const QDir folder(fixture.folder.path());

        const QVariantList demo = project.pieces(0, 0);
        QCOMPARE(column(demo, u"title"_s),
                 (QStringList{u"01 Wake up"_s, u"02 Find the key"_s, u"03 Lost"_s, u"04 Plain"_s}));
        QCOMPARE(demo.first().toMap().value(u"path"_s).toString(),
                 folder.absoluteFilePath(u"Quests/01 Wake up.md"_s));
        // Placed, placed in the flow form, on a beat the structure does not
        // have, and with no frontmatter at all.
        QCOMPARE(numbers(demo, u"beat"_s), (QList<int>{0, 1, -1, -1}));
        QCOMPARE(numbers(project.pieces(0, 1), u"beat"_s), (QList<int>{1, -1, -1, -1}));

        QCOMPARE(column(project.pieces(1, 1), u"title"_s), QStringList{u"Idea"_s});
        QCOMPARE(numbers(project.pieces(1, 1), u"beat"_s), QList<int>{7});
        QCOMPARE(numbers(project.pieces(1, 0), u"beat"_s), QList<int>{-1});
        // No such part: every piece is unplaced.
        QCOMPARE(numbers(project.pieces(0, 5), u"beat"_s), (QList<int>{-1, -1, -1, -1}));
        QVERIFY(project.pieces(2, 0).isEmpty());
        QVERIFY(project.pieces(-1, 0).isEmpty());

        // The part's current structure decides: on another one the same
        // entries name beats it does not have.
        project.setPartStructure(0, u"Three acts"_s);
        QCOMPARE(numbers(project.pieces(0, 0), u"beat"_s), (QList<int>{-1, -1, -1, -1}));
        project.setPartStructure(0, u"Beat sheet"_s);
        QCOMPARE(numbers(project.pieces(0, 0), u"beat"_s), (QList<int>{0, 1, -1, -1}));

        // A kind whose folder is missing has no pieces; files show up on refresh.
        project.addKind();
        QVERIFY(project.pieces(2, 0).isEmpty());
        write(fixture.path(u"New kind/b.md"_s), u"b\n"_s);
        write(fixture.path(u"New kind/A.md"_s), u"a\n"_s);
        write(fixture.path(u"New kind/C.MD"_s), u"c\n"_s);
        QVERIFY(project.pieces(2, 0).isEmpty());
        project.refresh();
        QCOMPARE(column(project.pieces(2, 0), u"title"_s), (QStringList{u"A"_s, u"b"_s, u"C"_s}));
        write(fixture.path(u"New kind/b 2.md"_s), u"b\n"_s);
        project.refresh();
        QCOMPARE(column(project.pieces(2, 0), u"title"_s), (QStringList{u"A"_s, u"b"_s, u"b 2"_s, u"C"_s}));

        // A kind kept in the project's top folder does not count the settings note.
        write(fixture.path(u"Loose.md"_s), u"loose\n"_s);
        project.setKindFolder(2, u"."_s);
        QCOMPARE(column(project.pieces(2, 0), u"title"_s), QStringList{u"Loose"_s});
    }

    void kindOf() {
        Fixture fixture;
        fixture.fill();
        Project project(nullptr, &fixture.settings);
        QCOMPARE(project.kindOf(fixture.path(u"Quests/01 Wake up.md"_s)), -1);
        project.setFolder(fixture.folder.path());

        QCOMPARE(project.kindOf(fixture.path(u"Quests/01 Wake up.md"_s)), 0);
        QCOMPARE(project.kindOf(fixture.path(u"30 Notes/Idea.md"_s)), 1);
        QVERIFY(project.isPiece(fixture.path(u"30 Notes/../Quests/./04 Plain.md"_s)));
        // Saved a moment ago, not read yet.
        QCOMPARE(project.kindOf(fixture.path(u"Quests/Brand new.md"_s)), 0);

        QCOMPARE(project.kindOf(fixture.path(u"Quests/00 Index.md"_s)), -1);
        QCOMPARE(project.kindOf(fixture.path(u"Quests/_template.md"_s)), -1);
        QCOMPARE(project.kindOf(fixture.path(u"Quests/notes.txt"_s)), -1);
        QCOMPARE(project.kindOf(fixture.path(u"Quests/Deeper/Too deep.md"_s)), -1);
        QCOMPARE(project.kindOf(fixture.path(u"Structures/Beat sheet.md"_s)), -1);
        QCOMPARE(project.kindOf(fixture.path(u"Scaletta.md"_s)), -1);
        QCOMPARE(project.kindOf(QString()), -1);
        QVERIFY(!project.isPiece(fixture.path(u"Scaletta.md"_s)));
    }

    void checklistKey() {
        QCOMPARE(Project::checklistKey(u"Senses"_s), u"senses"_s);
        QCOMPARE(Project::checklistKey(u"  The five   senses! "_s), u"the_five_senses"_s);
        QCOMPARE(Project::checklistKey(u"Hero's check-list_2"_s), u"heros_checklist_2"_s);
        QCOMPARE(Project::checklistKey(u"Perché"_s), u"perché"_s);
        QCOMPARE(Project::checklistKey(u"?!"_s), QString());
    }

    void beatOfAndWithPlacement() {
        Fixture fixture;
        fixture.fill();
        Project project(nullptr, &fixture.settings);
        project.setFolder(fixture.folder.path());

        const QStringList value{u"Full game / Call"_s, u"demo /  TURN "_s, u"A stray value"_s,
                                u"Removed part / Somewhere"_s};
        QCOMPARE(project.beatOf(value, 0), 1);
        QCOMPARE(project.beatOf(value, 1), 1);
        QCOMPARE(project.beatOf(value, 2), -1);
        QCOMPARE(project.beatOf({}, 0), -1);
        QCOMPARE(project.beatOf({u"Demo / Nowhere"_s}, 0), -1);
        QCOMPARE(project.beatOf({u"Demo"_s}, 0), -1);
        // A beat's own name may hold the separator: only the first one splits.
        write(fixture.path(u"Structures/Beat sheet.md"_s), u"## Hook\n## Rise / Fall\n"_s);
        project.refresh();
        QCOMPARE(project.beatOf({u"Demo / Rise / Fall"_s}, 0), 1);
        QCOMPARE(project.withPlacement({}, 0, 1), QStringList{u"Demo / Rise / Fall"_s});
        write(fixture.path(u"Structures/Beat sheet.md"_s), u"## Hook\n## Turn\n## End\n"_s);
        project.refresh();

        // The part's entries go, the new one is added last, the rest stay in order.
        QCOMPARE(project.withPlacement(value, 0, 2),
                 (QStringList{u"Full game / Call"_s, u"A stray value"_s, u"Removed part / Somewhere"_s,
                              u"Demo / End"_s}));
        QCOMPARE(project.withPlacement(value, 1, 7),
                 (QStringList{u"demo /  TURN "_s, u"A stray value"_s, u"Removed part / Somewhere"_s,
                              u"Full game / Ordeal"_s}));
        QCOMPARE(project.withPlacement({u"Demo / Hook"_s, u"Demo / Nowhere"_s}, 0, 1),
                 QStringList{u"Demo / Turn"_s});
        QCOMPARE(project.withPlacement({}, 0, 0), QStringList{u"Demo / Hook"_s});
        // Unplaced.
        QCOMPARE(project.withPlacement(value, 0, -1),
                 (QStringList{u"Full game / Call"_s, u"A stray value"_s, u"Removed part / Somewhere"_s}));
        // No such part or beat: as it was.
        QCOMPARE(project.withPlacement(value, 2, 0), value);
        QCOMPARE(project.withPlacement(value, -1, 0), value);
        QCOMPARE(project.withPlacement(value, 0, 3), value);

        QCOMPARE(project.beatOf(project.withPlacement(value, 0, 2), 0), 2);
        QCOMPARE(project.beatOf(project.withPlacement(value, 0, 2), 1), 1);
    }

    void setPartNameRewritesPlacements() {
        Fixture fixture;
        fixture.fill();
        const QString windows = u"---\r\ntags: [a]\r\nbeats:\r\n  - DEMO / End\r\n  - Full game / Call\r\n"
                                "status: draft\r\n---\r\nBody.\r\n"_s;
        write(fixture.path(u"Quests/05 Windows.md"_s), windows);
        // Bytes that are not UTF-8 after the block go back as they were.
        const QByteArray latin = QByteArrayLiteral("---\nbeats:\n  - Demo / Hook\n---\nCaf\xE9 \xFF.\n");
        writeBytes(fixture.path(u"Quests/06 Latin.md"_s), latin);
        Project project(nullptr, &fixture.settings);
        project.setFolder(fixture.folder.path());
        QSignalSpy changed(&project, &Project::changed);

        project.setPartName(0, u"Prologue"_s);
        QCOMPARE(changed.count(), 1);
        QCOMPARE(column(project.parts(), u"name"_s), (QStringList{u"Prologue"_s, u"Full game"_s}));
        QVERIFY(read(fixture.path(u"Scaletta.md"_s)).contains(u"- Prologue: Beat sheet\n"_s));

        QCOMPARE(read(fixture.path(u"Quests/01 Wake up.md"_s)),
                 QString(wakeUp).replace(u"Demo / Hook"_s, u"Prologue / Hook"_s));
        // Only the key's lines change, here from the flow form.
        QCOMPARE(read(fixture.path(u"Quests/02 Find the key.md"_s)),
                 QString(findTheKey).replace(u"beats: [Demo / Turn]\n"_s, u"beats:\n  - Prologue / Turn\n"_s));
        // An entry for a beat that does not exist follows its part too.
        QCOMPARE(read(fixture.path(u"Quests/03 Lost.md"_s)), u"---\nbeats:\n  - Prologue / Nowhere\n---\nlost\n"_s);
        QCOMPARE(read(fixture.path(u"Quests/05 Windows.md"_s)),
                 QString(windows).replace(u"DEMO / End"_s, u"Prologue / End"_s));
        QCOMPARE(readBytes(fixture.path(u"Quests/06 Latin.md"_s)),
                 QByteArray(latin).replace("Demo / Hook", "Prologue / Hook"));

        // Nothing about them changed.
        QCOMPARE(read(fixture.path(u"Quests/04 Plain.md"_s)), plain);
        QCOMPARE(read(fixture.path(u"30 Notes/Idea.md"_s)), idea);
        // Not pieces: left alone even though they hold the old name.
        QCOMPARE(read(fixture.path(u"Quests/_template.md"_s)), wakeUp);
        QCOMPARE(read(fixture.path(u"Quests/00 Index.md"_s)), wakeUp);
        QCOMPARE(read(fixture.path(u"Quests/Deeper/Too deep.md"_s)), wakeUp);

        // Nothing dropped off the board.
        QCOMPARE(numbers(project.pieces(0, 0), u"beat"_s), (QList<int>{0, 1, -1, -1, 2, 0}));
        QCOMPARE(numbers(project.pieces(0, 1), u"beat"_s), (QList<int>{1, -1, -1, -1, 1, -1}));
    }

    void renamingLeavesUnchangedFilesUnwritten() {
        Fixture fixture;
        fixture.fill();
        Project project(nullptr, &fixture.settings);
        project.setFolder(fixture.folder.path());

        // Dated in the past, so a rewrite would show.
        const QString untouched = fixture.path(u"30 Notes/Idea.md"_s);
        const QString unplaced = fixture.path(u"Quests/04 Plain.md"_s);
        const QDateTime longAgo = QDateTime::currentDateTimeUtc().addDays(-3);
        for (const QString &path : {untouched, unplaced}) {
            QFile file(path);
            QVERIFY(file.open(QIODevice::ReadWrite));
            QVERIFY(file.setFileTime(longAgo, QFileDevice::FileModificationTime));
        }

        project.setPartName(0, u"Prologue"_s);
        project.setChecklistName(0, u"Five senses"_s);
        project.renameBeats(u"Beat sheet"_s, {u"Hook"_s, u"Turn"_s, u"End"_s}, {u"Opening"_s, u"Turn"_s, u"End"_s});
        QVERIFY(QFileInfo(untouched).lastModified(QTimeZone::UTC).secsTo(longAgo) == 0);
        QVERIFY(QFileInfo(unplaced).lastModified(QTimeZone::UTC).secsTo(longAgo) == 0);
        QCOMPARE(read(untouched), idea);
        QCOMPARE(read(unplaced), plain);
    }

    void setChecklistNameRenamesKeys() {
        Fixture fixture;
        fixture.fill();
        // Left behind by a checklist removed earlier.
        const QString both = u"---\nfive_senses: [taste, sight]\nstatus: draft\nsenses:\n  - Sight\n  - sound\n---\nBoth.\n"_s;
        write(fixture.path(u"30 Notes/Both.md"_s), both);
        Project project(nullptr, &fixture.settings);
        project.setFolder(fixture.folder.path());
        QSignalSpy changed(&project, &Project::changed);

        project.setChecklistName(0, u"Five Senses"_s);
        QCOMPARE(changed.count(), 1);
        QCOMPARE(project.checklists().at(0).toMap().value(u"key"_s).toString(), u"five_senses"_s);
        QVERIFY(read(fixture.path(u"Scaletta.md"_s))
                    .contains(u"- Five Senses: sight, sound, touch, smell, taste\n"_s));

        QCOMPARE(read(fixture.path(u"Quests/01 Wake up.md"_s)),
                 QString(wakeUp).replace(u"senses:\n"_s, u"five_senses:\n"_s));
        QCOMPARE(read(fixture.path(u"Quests/02 Find the key.md"_s)), findTheKey);
        QCOMPARE(read(fixture.path(u"30 Notes/Idea.md"_s)), idea);
        QCOMPARE(read(fixture.path(u"Quests/_template.md"_s)), wakeUp);
        // One list with the ticks of both, never the key twice.
        QCOMPARE(read(fixture.path(u"30 Notes/Both.md"_s)),
                 u"---\nfive_senses:\n  - taste\n  - sight\n  - sound\nstatus: draft\n---\nBoth.\n"_s);

        const QVariantMap senses = project.checklistCounts().at(0).toMap();
        QCOMPARE(senses.value(u"name"_s).toString(), u"Five Senses"_s);
        QCOMPARE(senses.value(u"ticked"_s).toInt(), 2);

        // The same key under another spelling: only the settings change.
        project.setChecklistName(0, u"five senses"_s);
        QCOMPARE(changed.count(), 2);
        QCOMPARE(read(fixture.path(u"Quests/01 Wake up.md"_s)),
                 QString(wakeUp).replace(u"senses:\n"_s, u"five_senses:\n"_s));
        QVERIFY(read(fixture.path(u"Scaletta.md"_s)).contains(u"- five senses: sight"_s));
    }

    void counts() {
        Fixture fixture;
        fixture.fill();
        Project project(nullptr, &fixture.settings);
        project.setFolder(fixture.folder.path());

        const QVariantList demo = project.beatCounts(0);
        QCOMPARE(column(demo, u"name"_s), (QStringList{u"Quests"_s, u"Notes"_s}));
        QCOMPARE(numbers(demo.at(0).toMap().value(u"counts"_s).toList()), (QList<int>{1, 1, 0}));
        QCOMPARE(numbers(demo.at(1).toMap().value(u"counts"_s).toList()), (QList<int>{0, 0, 0}));
        const QVariantList game = project.beatCounts(1);
        QCOMPARE(numbers(game.at(0).toMap().value(u"counts"_s).toList()),
                 (QList<int>{0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}));
        QCOMPARE(numbers(game.at(1).toMap().value(u"counts"_s).toList()),
                 (QList<int>{0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0}));
        QVERIFY(project.beatCounts(2).isEmpty());

        QCOMPARE(project.placedCount(0), (QVariantMap{{u"placed"_s, 2}, {u"total"_s, 5}}));
        QCOMPARE(project.placedCount(1), (QVariantMap{{u"placed"_s, 2}, {u"total"_s, 5}}));
        QCOMPARE(project.placedCount(9), (QVariantMap{{u"placed"_s, 0}, {u"total"_s, 5}}));

        const QVariantList checklists = project.checklistCounts();
        QCOMPARE(column(checklists, u"name"_s), (QStringList{u"Senses"_s, u"Ending"_s}));
        const QVariantMap senses = checklists.at(0).toMap();
        QCOMPARE(senses.value(u"ticked"_s).toInt(), 1);
        QCOMPARE(senses.value(u"total"_s).toInt(), 5);
        QCOMPARE(column(senses.value(u"items"_s).toList(), u"name"_s),
                 (QStringList{u"sight"_s, u"sound"_s, u"touch"_s, u"smell"_s, u"taste"_s}));
        // "telepathy" is ticked in the file but is not one of the items.
        QCOMPARE(numbers(senses.value(u"items"_s).toList(), u"count"_s), (QList<int>{1, 0, 0, 1, 0}));
        const QVariantMap ending = checklists.at(1).toMap();
        QCOMPARE(ending.value(u"ticked"_s).toInt(), 1);
        QCOMPARE(numbers(ending.value(u"items"_s).toList(), u"count"_s), (QList<int>{1, 0, 0}));

        const QVariantList words = project.wordCounts();
        QCOMPARE(column(words, u"title"_s),
                 (QStringList{u"01 Wake up"_s, u"02 Find the key"_s, u"03 Lost"_s, u"04 Plain"_s, u"Idea"_s}));
        QCOMPARE(numbers(words, u"words"_s), (QList<int>{4, 5, 1, 4, 2}));

        // Items added in the settings count what the files already hold.
        project.setChecklistItems(0, u"sight, telepathy"_s);
        QCOMPARE(numbers(project.checklistCounts().at(0).toMap().value(u"items"_s).toList(), u"count"_s),
                 (QList<int>{1, 1}));
    }

    void createPiece() {
        Fixture fixture;
        fixture.fill();
        Project project(nullptr, &fixture.settings);
        QCOMPARE(project.createPiece(0, u"Too early"_s), QString());
        project.setFolder(fixture.folder.path());
        QSignalSpy changed(&project, &Project::changed);
        const QDir folder(fixture.folder.path());
        const int revision = project.revision();

        const QString path = project.createPiece(0, u"  05 New quest  "_s);
        QCOMPARE(path, folder.absoluteFilePath(u"Quests/05 New quest.md"_s));
        QVERIFY(QFileInfo::exists(path));
        QCOMPARE(readBytes(path), QByteArray());
        QCOMPARE(changed.count(), 1);
        QCOMPARE(project.revision(), revision + 1);
        QCOMPARE(column(project.pieces(0, 0), u"title"_s).last(), u"05 New quest"_s);
        QCOMPARE(project.kindOf(path), 0);

        // A typed ".md" is not doubled.
        QCOMPARE(project.createPiece(1, u"Thought.MD"_s), folder.absoluteFilePath(u"30 Notes/Thought.md"_s));
        QVERIFY(!QFileInfo::exists(fixture.path(u"30 Notes/Thought.MD.md"_s)));
        QCOMPARE(changed.count(), 2);

        // Taken, unusable, or no such kind.
        write(path, u"written since\n"_s);
        QCOMPARE(project.createPiece(0, u"05 New quest"_s), QString());
        QCOMPARE(project.createPiece(0, u"05 New quest.md"_s), QString());
        QCOMPARE(read(path), u"written since\n"_s);
        QCOMPARE(project.createPiece(0, u""_s), QString());
        QCOMPARE(project.createPiece(0, u"   "_s), QString());
        QCOMPARE(project.createPiece(0, u".md"_s), QString());
        QCOMPARE(project.createPiece(0, u"a/b"_s), QString());
        QCOMPARE(project.createPiece(0, u"../escaped"_s), QString());
        QCOMPARE(project.createPiece(0, u".hidden"_s), QString());
        QCOMPARE(project.createPiece(2, u"No kind"_s), QString());
        QCOMPARE(project.createPiece(-1, u"No kind"_s), QString());
        QCOMPARE(changed.count(), 2);
        QVERIFY(!QFileInfo::exists(fixture.path(u"escaped.md"_s)));

        // The kind's folder is made when it is missing.
        project.addKind();
        QVERIFY(!QFileInfo::exists(fixture.path(u"New kind"_s)));
        QCOMPARE(project.createPiece(2, u"First"_s), folder.absoluteFilePath(u"New kind/First.md"_s));
        QCOMPARE(column(project.pieces(2, 0), u"title"_s), QStringList{u"First"_s});
    }

    void renameBeats() {
        Fixture fixture;
        fixture.fill();
        // "Full game" follows another structure: its Hook is not this one.
        const QString mixed = u"---\nstatus: draft\nbeats:\n  - Full game / Hook\n  - demo /  hook \n  - Old part / Hook\n---\nMixed.\n"_s;
        write(fixture.path(u"30 Notes/Mixed.md"_s), mixed);
        Project project(nullptr, &fixture.settings);
        project.setFolder(fixture.folder.path());
        QSignalSpy changed(&project, &Project::changed);
        const QStringList before{u"Hook"_s, u"Turn"_s, u"End"_s};

        // A beat added or removed, the same names, a new order, another
        // case, an unknown structure: nothing to follow.
        project.renameBeats(u"Beat sheet"_s, before, {u"Hook"_s, u"Turn"_s});
        project.renameBeats(u"Beat sheet"_s, before, before);
        project.renameBeats(u"Beat sheet"_s, before, {u"Turn"_s, u"Hook"_s, u"End"_s});
        project.renameBeats(u"Beat sheet"_s, before, {u"HOOK"_s, u" turn "_s, u"End"_s});
        project.renameBeats(u"Story Circle"_s, before, {u"Opening"_s, u"Turn"_s, u"End"_s});
        QCOMPARE(changed.count(), 0);
        QCOMPARE(read(fixture.path(u"Quests/01 Wake up.md"_s)), wakeUp);
        QCOMPARE(read(fixture.path(u"30 Notes/Mixed.md"_s)), mixed);

        // The writer renamed two beats in the note.
        write(fixture.path(u"Structures/Beat sheet.md"_s), u"## Opening\n## Twist: the key\n## End\n"_s);
        project.renameBeats(u"beat sheet"_s, before, {u" Opening "_s, u"Twist: the key"_s, u"End"_s});
        QCOMPARE(changed.count(), 1);
        QCOMPARE(project.beatNames(u"Beat sheet"_s), (QStringList{u"Opening"_s, u"Twist: the key"_s, u"End"_s}));

        QCOMPARE(read(fixture.path(u"Quests/01 Wake up.md"_s)),
                 QString(wakeUp).replace(u"Demo / Hook"_s, u"Demo / Opening"_s));
        QCOMPARE(read(fixture.path(u"Quests/02 Find the key.md"_s)),
                 QString(findTheKey).replace(u"beats: [Demo / Turn]\n"_s,
                                             u"beats:\n  - \"Demo / Twist: the key\"\n"_s));
        QCOMPARE(read(fixture.path(u"30 Notes/Mixed.md"_s)),
                 QString(mixed).replace(u"demo /  hook "_s, u"demo / Opening"_s));
        QCOMPARE(read(fixture.path(u"Quests/03 Lost.md"_s)), lost);
        QCOMPARE(read(fixture.path(u"Quests/04 Plain.md"_s)), plain);
        QCOMPARE(read(fixture.path(u"30 Notes/Idea.md"_s)), idea);
        QCOMPARE(read(fixture.path(u"Quests/_template.md"_s)), wakeUp);
        // Still where they were.
        QCOMPARE(numbers(project.pieces(0, 0), u"beat"_s), (QList<int>{0, 1, -1, -1}));

        // A name that was already a beat is not a rename onto it: a beat
        // was deleted and another added, or the list was reordered. Nothing
        // is followed, or two beats' pieces would end up on one.
        const QString wakeUpBefore = read(fixture.path(u"Quests/01 Wake up.md"_s));
        const QString findTheKeyBefore = read(fixture.path(u"Quests/02 Find the key.md"_s));
        project.renameBeats(u"Beat sheet"_s, {u"Opening"_s, u"Twist: the key"_s, u"End"_s},
                            {u"Twist: the key"_s, u"Close"_s, u"End"_s});
        QCOMPARE(read(fixture.path(u"Quests/01 Wake up.md"_s)), wakeUpBefore);
        QCOMPARE(read(fixture.path(u"Quests/02 Find the key.md"_s)), findTheKeyBefore);
        QCOMPARE(changed.count(), 1);
    }

    void revisionAndSignals() {
        Fixture fixture;
        fixture.fill();
        Project project(nullptr, &fixture.settings);
        QSignalSpy changed(&project, &Project::changed);
        QSignalSpy folderChanged(&project, &Project::folderChanged);
        QCOMPARE(project.revision(), 0);

        int expected = 0;
        const auto bumped = [&] {
            ++expected;
            return project.revision() == expected && changed.count() == expected;
        };
        const auto still = [&] { return project.revision() == expected && changed.count() == expected; };

        project.setFolder(fixture.folder.path());
        QVERIFY(bumped());
        QCOMPARE(folderChanged.count(), 1);
        project.setFolder(fixture.folder.path());
        QVERIFY(still());
        QCOMPARE(folderChanged.count(), 1);

        project.refresh();
        QVERIFY(bumped());
        project.setName(u"Another"_s);
        QVERIFY(bumped());
        project.setName(u"Another"_s);
        QVERIFY(still());
        project.setPartName(0, u"Prologue"_s);
        QVERIFY(bumped());
        project.setPartStructure(0, u"Story Circle"_s);
        QVERIFY(bumped());
        project.addPart();
        QVERIFY(bumped());
        project.removePart(2);
        QVERIFY(bumped());
        project.setKindName(0, u"Missions"_s);
        QVERIFY(bumped());
        // A folder another kind reads is refused, and says so.
        QSignalSpy problems(&project, &Project::problem);
        project.setKindFolder(0, u"30 Notes"_s);
        QVERIFY(still());
        QCOMPARE(problems.count(), 1);
        project.setKindFolder(0, u"15 Missions"_s);
        QVERIFY(bumped());
        project.addKind();
        QVERIFY(bumped());
        project.removeKind(2);
        QVERIFY(bumped());
        project.setChecklistName(0, u"Feel"_s);
        QVERIFY(bumped());
        project.setChecklistItems(0, u"warm, cold"_s);
        QVERIFY(bumped());
        project.addChecklist();
        QVERIFY(bumped());
        project.removeChecklist(2);
        QVERIFY(bumped());
        QVERIFY(!project.structurePath(u"Three acts"_s).isEmpty());
        QVERIFY(bumped());
        QVERIFY(!project.createStructure().isEmpty());
        QVERIFY(bumped());
        QVERIFY(!project.createPiece(0, u"Fresh"_s).isEmpty());
        QVERIFY(bumped());

        // Reading changes nothing.
        project.pieces(0, 0);
        project.beats(u"Three acts"_s);
        project.beatCounts(0);
        project.checklistCounts();
        project.wordCounts();
        project.withPlacement({}, 0, 0);
        QVERIFY(still());

        project.setFolder(QString());
        QVERIFY(bumped());
        QCOMPARE(folderChanged.count(), 2);
        QVERIFY(project.pieces(0, 0).isEmpty());
    }

    void listsTheFoldersThatHoldNotes() {
        QTemporaryDir folder;
        QSettings settings(folder.filePath(u"settings.ini"_s), QSettings::IniFormat);
        write(folder.filePath(u"Quests/One.md"_s), u"x\n"_s);
        write(folder.filePath(u"Quests/Two.md"_s), u"x\n"_s);
        write(folder.filePath(u"Quests/00 Index.md"_s), u"x\n"_s);
        write(folder.filePath(u"30 Notes/A.md"_s), u"x\n"_s);
        write(folder.filePath(u"Art/picture.txt"_s), u"x\n"_s);
        write(folder.filePath(u".obsidian/app.md"_s), u"x\n"_s);
        write(folder.filePath(u"_Archive/Old.md"_s), u"x\n"_s);
        write(folder.filePath(u"Structures/Mine.md"_s), u"## One\n"_s);
        Project project(nullptr, &settings);
        QVERIFY(project.folders().isEmpty());
        project.setFolder(folder.path());

        const QVariantList folders = project.folders();
        QCOMPARE(column(folders, u"name"_s), (QStringList{u"30 Notes"_s, u"Quests"_s}));
        QCOMPARE(numbers(folders, u"notes"_s), (QList<int>{1, 2}));
    }

    void aStructureSaysWhatItIsFor() {
        QTemporaryDir folder;
        QSettings settings(folder.filePath(u"settings.ini"_s), QSettings::IniFormat);
        write(folder.filePath(u"Structures/Mine.md"_s),
              u"# Mine\n\nTwenty minutes,\nbeat by beat.\n\n## One\nFirst.\n"_s);
        Project project(nullptr, &settings);
        project.setFolder(folder.path());

        const QVariantList structures = project.structures();
        QCOMPARE(structures.at(0).toMap().value(u"about"_s).toString(), u"Twenty minutes, beat by beat."_s);
        QCOMPARE(project.beats(u"Mine"_s).at(0).toMap().value(u"ref"_s).toString(), u"First."_s);
        for (const QVariant &structure : structures)
            QVERIFY(!structure.toMap().value(u"about"_s).toString().isEmpty());
    }
};

QTEST_GUILESS_MAIN(ProjectTest)
#include "project_tests.moc"
