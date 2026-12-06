#include "project.h"

#include "backend.h"
#include "frontmatter.h"

#include <QDateTime>
#include <QCoreApplication>
#include <QTemporaryFile>
#include <QThreadPool>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QSaveFile>
#include <QSet>
#include <QSettings>
#include <QStringDecoder>

#include <algorithm>
#include <utility>

#ifdef Q_OS_LINUX
#include <cstdio>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif
#include <memory>
#include <functional>

namespace {
const QString folderSetting = QStringLiteral("project/folder");
const QString settingsNote = QStringLiteral("Scaletta.md");
const QString structuresFolder = QStringLiteral("Structures");
const QString beatsKey = QStringLiteral("beats");
const QString defaultStructure = QStringLiteral("Three acts");
bool firstReadingWaits = false;
// Between the part and the beat of a placement: "Demo / Catalyst".
const QString placementSeparator = QStringLiteral(" / ");

struct Beat {
    QString name;
    QString ref;
};

struct Structure {
    QString name;
    QList<Beat> beats;
    bool builtin = false;
    // Empty for a built-in one, which has no file until it is edited.
    QString path;
    // What the note says before its first beat: what the structure is for.
    QString about;
};

// The structures every project starts with. Their names and their beats'
// names are the same in every language, because a placement is stored by
// name; what each is for is said in the writer's language.
struct Builtin {
    QString name;
    QString about;
    QList<Beat> beats;
};

QList<Builtin> builtinStructures() {
    return {
        {QStringLiteral("Hero's Journey"), Project::tr("Leave home, face an ordeal, come back changed."), {
            {QStringLiteral("Ordinary World"), Project::tr("Life before anything changes.")},
            {QStringLiteral("Call"), Project::tr("Something disturbs the normal and asks for a response.")},
            {QStringLiteral("Refusal"), Project::tr("The hero hesitates. We learn what they fear losing.")},
            {QStringLiteral("Mentor"), Project::tr("A tool, advice or a reason to go.")},
            {QStringLiteral("Threshold"), Project::tr("The hero commits and enters the unfamiliar world.")},
            {QStringLiteral("Tests and Allies"), Project::tr("New rules. Who helps and who blocks.")},
            {QStringLiteral("Approach"), Project::tr("Preparing for the central danger.")},
            {QStringLiteral("Ordeal"), Project::tr("The biggest fear is met. Something dies.")},
            {QStringLiteral("Reward"), Project::tr("What the ordeal earned.")},
            {QStringLiteral("Road Back"), Project::tr("Leaving has a cost.")},
            {QStringLiteral("Resurrection"), Project::tr("A final test proves the change is real.")},
            {QStringLiteral("Return"), Project::tr("Home, or not, carrying what was won.")},
        }},
        {QStringLiteral("Story Circle"), Project::tr("Dan Harmon's eight steps, made to loop. For episodes and quests."), {
            {QStringLiteral("You"), Project::tr("A character in a zone of comfort.")},
            {QStringLiteral("Need"), Project::tr("They want something.")},
            {QStringLiteral("Go"), Project::tr("They enter an unfamiliar situation.")},
            {QStringLiteral("Search"), Project::tr("They adapt to it.")},
            {QStringLiteral("Find"), Project::tr("They get what they wanted.")},
            {QStringLiteral("Take"), Project::tr("They pay a heavy price for it.")},
            {QStringLiteral("Return"), Project::tr("They go back to where they started.")},
            {QStringLiteral("Change"), Project::tr("Having changed.")},
        }},
        {QStringLiteral("Save the Cat"), Project::tr("Blake Snyder's fifteen film beats, with a midpoint and a low point."), {
            {QStringLiteral("Opening Image"), Project::tr("A snapshot of life before.")},
            {QStringLiteral("Theme Stated"), Project::tr("Someone says what the story is about.")},
            {QStringLiteral("Set-Up"), Project::tr("The world and what is missing in it.")},
            {QStringLiteral("Catalyst"), Project::tr("The event that changes everything.")},
            {QStringLiteral("Debate"), Project::tr("Should they go?")},
            {QStringLiteral("Break into Two"), Project::tr("They choose and enter the new world.")},
            {QStringLiteral("B Story"), Project::tr("A relationship that carries the theme.")},
            {QStringLiteral("Fun and Games"), Project::tr("The promise of the premise.")},
            {QStringLiteral("Midpoint"), Project::tr("A false win or a false loss. Stakes rise.")},
            {QStringLiteral("Bad Guys Close In"), Project::tr("Pressure from outside and inside.")},
            {QStringLiteral("All Is Lost"), Project::tr("The lowest point.")},
            {QStringLiteral("Dark Night"), Project::tr("Sitting with the loss.")},
            {QStringLiteral("Break into Three"), Project::tr("A new idea, from the B story.")},
            {QStringLiteral("Finale"), Project::tr("The lesson is applied.")},
            {QStringLiteral("Final Image"), Project::tr("The opposite of the opening.")},
        }},
        {QStringLiteral("Kishōtenketsu"), Project::tr("Four movements with a turn instead of a conflict."), {
            {QStringLiteral("Ki"), Project::tr("Introduce the people and the place.")},
            {QStringLiteral("Shō"), Project::tr("Develop them, without conflict.")},
            {QStringLiteral("Ten"), Project::tr("An unexpected turn that changes how we see it.")},
            {QStringLiteral("Ketsu"), Project::tr("Bring both together.")},
        }},
        {QStringLiteral("Three acts"), Project::tr("Setup, confrontation, resolution. The simplest frame."), {
            {QStringLiteral("Setup"), Project::tr("Who, where, and what upsets it.")},
            {QStringLiteral("Confrontation"), Project::tr("Obstacles grow until the worst moment.")},
            {QStringLiteral("Resolution"), Project::tr("The climax and what it leaves behind.")},
        }},
        {QStringLiteral("Narrative Legos"), Project::tr("Not a timeline: bricks the player's choices rearrange. After Ken Levine."), {
            {QStringLiteral("Star"), Project::tr("A character the player can sway. Few of them, each one memorable.")},
            {QStringLiteral("Passion"), Project::tr("One thing a star cares about, for or against. The player can see it.")},
            {QStringLiteral("Deed"), Project::tr("Something the player does that feeds or starves a passion.")},
            {QStringLiteral("Friction"), Project::tr("The same deed pleases one star and angers another.")},
            {QStringLiteral("Regard"), Project::tr("What a star now thinks of the player, all their passions together.")},
            {QStringLiteral("Payoff"), Project::tr("What a star gives or takes away once their regard tips.")},
        }},
    };
}

// A built-in written as the structure note a writer would keep, so copying
// one into a project gives a file to edit.
QString builtinText(const Builtin &builtin) {
    QString text = QStringLiteral("# %1\n\n%2\n").arg(builtin.name, builtin.about);
    for (const Beat &beat : builtin.beats)
        text += QStringLiteral("\n## %1\n%2\n").arg(beat.name, beat.ref);
    return text;
}

// Names typed by hand rarely agree on case or stray spaces.
bool sameName(const QString &a, const QString &b) {
    return a.trimmed().compare(b.trimmed(), Qt::CaseInsensitive) == 0;
}

bool containsName(const QStringList &names, const QString &name) {
    return std::any_of(names.cbegin(), names.cend(),
                       [&](const QString &other) { return sameName(other, name); });
}

// No note comes near this; a file that does is something else.
const qint64 maxNoteBytes = 16 * 1024 * 1024;
const QByteArray utf8Mark = QByteArrayLiteral("\xEF\xBB\xBF");

// Only a regular file is read, and only so much of it. A link in a notes
// folder can point at a pipe, where opening blocks for good, or at a
// device that never ends.
bool readFile(const QString &path, QByteArray *bytes) {
    if (!QFileInfo(path).isFile())
        return false;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.size() > maxNoteBytes)
        return false;
    *bytes = file.read(maxNoteBytes + 1);
    return bytes->size() <= maxNoteBytes;
}

// Text as UTF-8, or nothing when the bytes are something else (UTF-16 from
// another editor, a binary file): guessing would read it as empty, and
// whatever is then saved over it would be the loss of it.
bool decodeText(QByteArray bytes, QString *text) {
    if (bytes.startsWith(utf8Mark))
        bytes.remove(0, utf8Mark.size());
    QStringDecoder decoder(QStringDecoder::Utf8);
    *text = decoder(bytes);
    return !decoder.hasError() && !text->contains(QChar(0));
}

// Through a temporary file, so a crash halfway never leaves a truncated note.
bool writeFile(const QString &path, const QByteArray &bytes) {
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    file.write(bytes);
    return file.commit();
}

// Several files written as one job, each still replaced whole or not at
// all: every one is written beside itself under another name, the disk is
// asked once to make all of them last, and then each takes its file's
// place. Written one by one, each file costs its own wait for the disk,
// which is what froze the window while a rename went through a large
// project. Returns the files that could not be written.
QStringList writeFiles(const QList<std::pair<QString, QByteArray>> &files) {
    QStringList failed;
#ifdef Q_OS_LINUX
    struct Staged {
        QString target;
        QString temporary;
        QString shown;
    };
    QList<Staged> staged;
    for (const auto &[path, bytes] : files) {
        // A linked piece stays a link: what it points at is replaced.
        const QFileInfo info(path);
        const QString target = info.isSymLink() ? info.canonicalFilePath() : path;
        QTemporaryFile temporary(target + QStringLiteral(".XXXXXX"));
        temporary.setAutoRemove(false);
        if (target.isEmpty() || !temporary.open()) {
            failed.append(info.fileName());
            continue;
        }
        const bool written = temporary.write(bytes) == bytes.size() && temporary.flush();
        // The file's own permissions, not the stricter ones of a temporary.
        if (QFileInfo::exists(target))
            temporary.setPermissions(QFile::permissions(target));
        else
            temporary.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup | QFile::ReadOther);
        const QString name = temporary.fileName();
        temporary.close();
        if (!written) {
            QFile::remove(name);
            failed.append(info.fileName());
            continue;
        }
        staged.append({target, name, info.fileName()});
    }

    // One flush for each disk the files are on, in place of one per file.
    QList<dev_t> flushed;
    bool durable = true;
    for (const Staged &file : std::as_const(staged)) {
        const int descriptor = ::open(QFile::encodeName(file.temporary).constData(), O_RDONLY | O_CLOEXEC);
        if (descriptor < 0) {
            durable = false;
            continue;
        }
        struct stat status;
        if (::fstat(descriptor, &status) != 0) {
            durable = false;
        } else if (!flushed.contains(status.st_dev)) {
            if (::syncfs(descriptor) == 0)
                flushed.append(status.st_dev);
            else
                durable = false;
        }
        ::close(descriptor);
    }
    for (const Staged &file : std::as_const(staged)) {
        // Where the one flush could not be had, each file is flushed alone.
        if (!durable) {
            const int descriptor = ::open(QFile::encodeName(file.temporary).constData(), O_RDONLY | O_CLOEXEC);
            if (descriptor >= 0) {
                ::fsync(descriptor);
                ::close(descriptor);
            }
        }
        if (::rename(QFile::encodeName(file.temporary).constData(),
                     QFile::encodeName(file.target).constData()) != 0) {
            QFile::remove(file.temporary);
            failed.append(file.shown);
        }
    }
#else
    for (const auto &[path, bytes] : files) {
        if (!writeFile(path, bytes))
            failed.append(QFileInfo(path).fileName());
    }
#endif
    return failed;
}

QFileInfoList markdownFiles(const QString &folder) {
    if (folder.isEmpty())
        return {};
    QFileInfoList files = QDir(folder).entryInfoList({QStringLiteral("*.md")}, QDir::Files);
    // The listing also gives links to pipes and devices.
    files.removeIf([](const QFileInfo &file) { return !file.isFile(); });
    // By title, not file name: with the ".md" in, "Scene 2" sorts before "Scene".
    std::sort(files.begin(), files.end(), [](const QFileInfo &a, const QFileInfo &b) {
        const int order = a.completeBaseName().compare(b.completeBaseName(), Qt::CaseInsensitive);
        return order != 0 ? order < 0 : a.fileName() < b.fileName();
    });
    return files;
}

// Templates and hidden files (_template.md, .trash.md) and a folder's index
// note ("Index.md", "00 Index.md") are not part of the story.
bool isPieceName(const QString &fileName) {
    if (!fileName.endsWith(QLatin1String(".md"), Qt::CaseInsensitive))
        return false;
    const QString base = fileName.chopped(3).toLower();
    if (base.isEmpty() || base.startsWith(QLatin1Char('_')) || base.startsWith(QLatin1Char('.')))
        return false;
    return base != QLatin1String("index") && !base.endsWith(QLatin1String(" index"));
}

QList<Beat> parseBeats(const QString &text) {
    QList<Beat> beats;
    bool inBeat = false;
    const QStringList lines = Frontmatter::split(text).body.split(QLatin1Char('\n'));
    for (const QString &raw : lines) {
        const QString line = raw.trimmed();
        if (line == QLatin1String("##") || line.startsWith(QLatin1String("## "))) {
            const QString name = line.mid(2).trimmed();
            inBeat = !name.isEmpty();
            if (inBeat)
                beats.append({name, QString()});
            continue;
        }
        // The title: the structure is named after its file.
        if (line == QLatin1String("#") || line.startsWith(QLatin1String("# ")))
            continue;
        if (!inBeat || line.isEmpty())
            continue;
        QString &ref = beats.last().ref;
        if (!ref.isEmpty())
            ref += QLatin1Char(' ');
        ref += line;
    }
    return beats;
}

// The lines of a structure note before its first beat, title left out.
QString parseAbout(const QString &text) {
    QString about;
    const QStringList lines = Frontmatter::split(text).body.split(QLatin1Char('\n'));
    for (const QString &raw : lines) {
        const QString line = raw.trimmed();
        if (line == QLatin1String("##") || line.startsWith(QLatin1String("## ")))
            break;
        if (line.isEmpty() || line == QLatin1String("#") || line.startsWith(QLatin1String("# ")))
            continue;
        if (!about.isEmpty())
            about += QLatin1Char(' ');
        about += line;
    }
    return about;
}

// A name as it can be written in a `- Name: value` line of the settings
// note and read back: on one line, and without the `: ` the line is split on.
QString cleanName(const QString &name) {
    QString cleaned = name.simplified();
    while (cleaned.contains(QLatin1String(": ")))
        cleaned = cleaned.replace(QLatin1String(": "), QLatin1String(" - ")).simplified();
    return cleaned;
}

// A part's name is also the first half of every placement ("Part / Beat").
QString cleanPartName(const QString &name) {
    QString cleaned = cleanName(name);
    while (cleaned.contains(placementSeparator))
        cleaned = cleaned.replace(placementSeparator, QLatin1String(" - ")).simplified();
    return cleaned;
}

QStringList splitItems(const QString &commaSeparated) {
    QStringList items;
    const QStringList typed = commaSeparated.split(QLatin1Char(','));
    for (const QString &item : typed) {
        const QString cleaned = item.simplified();
        if (!cleaned.isEmpty() && !containsName(items, cleaned))
            items.append(cleaned);
    }
    return items;
}

enum class Section { None, Parts, Pieces, Checklists };

// The section a `## Heading` line of the settings note opens.
bool sectionHeading(const QString &trimmed, Section *section) {
    if (!trimmed.startsWith(QLatin1String("##")))
        return false;
    const QString title = trimmed.mid(2).trimmed();
    if (sameName(title, QStringLiteral("Parts")))
        *section = Section::Parts;
    else if (sameName(title, QStringLiteral("Pieces")))
        *section = Section::Pieces;
    else if (sameName(title, QStringLiteral("Checklists")))
        *section = Section::Checklists;
    else
        *section = Section::None;
    return true;
}

bool titleLine(const QString &trimmed) {
    return trimmed.startsWith(QLatin1String("# ")) && !trimmed.mid(2).trimmed().isEmpty();
}

// A `- Name: value` line. Reading and writing agree on what one is through
// this, so a line the reader passes over is a line the writer leaves alone.
bool settingsEntry(const QString &trimmed, QString *name, QString *value) {
    if (trimmed.size() < 2 || !QStringLiteral("-*+").contains(trimmed.at(0)) || !trimmed.at(1).isSpace())
        return false;
    const QString entry = trimmed.mid(2).trimmed();
    *name = entry;
    value->clear();
    const qsizetype cut = entry.indexOf(QLatin1String(": "));
    if (cut >= 0) {
        *name = entry.left(cut).trimmed();
        *value = entry.mid(cut + 2).trimmed();
    } else if (entry.endsWith(QLatin1Char(':'))) {
        // "- Senses:" is a checklist that has no items yet.
        *name = entry.chopped(1).trimmed();
    }
    return !name->isEmpty();
}

// A kind's folder is a path inside the project, never one that leads out.
bool insideProject(const QString &folder) {
    const QString cleaned = QDir::cleanPath(folder);
    return QDir::isRelativePath(cleaned) && cleaned != QLatin1String("..")
           && !cleaned.startsWith(QLatin1String("../"));
}

// "New part", then "New part 2", "New part 3": two parts with one name
// would share their placements, and two checklists their key.
QString numbered(const QString &base, const std::function<bool(const QString &)> &taken) {
    QString name = base;
    for (int n = 2; taken(name); ++n)
        name = QStringLiteral("%1 %2").arg(base).arg(n);
    return name;
}
} // namespace

struct Project::Private {
    struct Part {
        QString name;
        QString structure;
    };
    struct Kind {
        QString name;
        QString folder;
    };
    struct Checklist {
        QString name;
        QStringList items;
    };
    struct Piece {
        QString path;
        QString title;
        // The whole frontmatter block, so a checklist added later is
        // counted without reading the file again.
        QString yaml;
        QStringList beats;
        // Counted when the dashboard asks, not at every reading: -1 until then.
        int words = -1;
    };

    Project *q;
    QList<Part> parts;
    QList<Kind> kinds;
    QList<Checklist> checklists;
    QList<Structure> structures;
    // One list per kind.
    QList<QList<Piece>> pieces;

    QString settingsPath() const { return QDir(q->m_folder).absoluteFilePath(settingsNote); }
    QString structuresPath() const { return QDir(q->m_folder).absoluteFilePath(structuresFolder); }
    // Empty for a folder that leads out of the project: nothing outside it
    // is a piece, and nothing outside it is ever written.
    QString kindPath(int kind) const {
        if (!insideProject(kinds.at(kind).folder))
            return {};
        return QDir::cleanPath(QDir(q->m_folder).absoluteFilePath(kinds.at(kind).folder));
    }
    bool validPart(int index) const { return q->enabled() && index >= 0 && index < parts.size(); }
    bool validKind(int index) const { return q->enabled() && index >= 0 && index < kinds.size(); }
    bool validChecklist(int index) const {
        return q->enabled() && index >= 0 && index < checklists.size();
    }

    void touch() {
        ++q->m_revision;
        emit q->changed();
    }

    void load() {
        readSettings();
        readStructures();
        readPieces();
    }

    // Everything the views show, folded into one number, to tell whether a
    // fresh reading differs from the one before it.
    size_t stamp() const {
        size_t seed = qHashMulti(0, q->m_name, settingsUnderstood, parts.size(), kinds.size(),
                                 checklists.size(), structures.size());
        for (const Part &part : parts)
            seed = qHashMulti(seed, part.name, part.structure);
        for (const Kind &kind : kinds)
            seed = qHashMulti(seed, kind.name, kind.folder);
        for (const Checklist &checklist : checklists)
            seed = qHashMulti(seed, checklist.name, checklist.items);
        for (const Structure &structure : structures) {
            seed = qHashMulti(seed, structure.name, structure.builtin, structure.path, structure.about,
                              structure.beats.size());
            for (const Beat &beat : structure.beats)
                seed = qHashMulti(seed, beat.name, beat.ref);
        }
        for (const QList<Piece> &kind : pieces) {
            seed = qHashMulti(seed, kind.size());
            for (const Piece &piece : kind)
                seed = qHashMulti(seed, piece.path, piece.yaml);
        }
        return seed;
    }

    // False when the settings note is there but could not be made sense of
    // (unreadable, or not UTF-8). The defaults then stand in on screen and
    // nothing is written over the note.
    bool settingsUnderstood = true;

    void readSettings() {
        parts.clear();
        kinds.clear();
        checklists.clear();
        q->m_name.clear();
        settingsUnderstood = true;
        if (!q->enabled())
            return;
        q->m_name = QDir(q->m_folder).dirName();

        QByteArray bytes;
        QString text;
        if (QFileInfo::exists(settingsPath()))
            settingsUnderstood = readFile(settingsPath(), &bytes) && decodeText(bytes, &text);
        if (settingsUnderstood && !text.isEmpty()) {
            Section section = Section::None;
            bool named = false;
            const QStringList lines = Frontmatter::split(text).body.split(QLatin1Char('\n'));
            for (const QString &raw : lines) {
                const QString line = raw.trimmed();
                if (sectionHeading(line, &section))
                    continue;
                if (titleLine(line)) {
                    if (!named) {
                        q->m_name = line.mid(2).trimmed();
                        named = true;
                    }
                    continue;
                }
                QString name;
                QString value;
                if (section == Section::None || !entryOf(section, line, &name, &value))
                    continue;
                if (section == Section::Parts)
                    parts.append({name, value.isEmpty() ? defaultStructure : value});
                else if (section == Section::Pieces)
                    kinds.append({name, value.isEmpty() ? name : value});
                else
                    checklists.append({name, splitItems(value)});
            }
        }
        if (parts.isEmpty())
            parts.append({Project::tr("Story"), defaultStructure});
    }

    // An entry of a section, as the model takes it. A part's name is mended
    // as it is when typed in the settings page, since it is half of every
    // placement; a checklist needs a key of its own to keep its ticks under.
    static bool entryOf(Section section, const QString &trimmed, QString *name, QString *value) {
        if (!settingsEntry(trimmed, name, value))
            return false;
        if (section == Section::Parts) {
            *name = cleanPartName(*name);
            return !name->isEmpty();
        }
        if (section == Section::Checklists) {
            const QString key = Project::checklistKey(*name);
            return !key.isEmpty() && key != beatsKey;
        }
        return true;
    }

    QStringList entryLines(Section section) const {
        QStringList lines;
        if (section == Section::Parts) {
            for (const Part &part : parts)
                lines.append(QStringLiteral("- %1: %2").arg(part.name, part.structure));
        } else if (section == Section::Pieces) {
            for (const Kind &kind : kinds)
                lines.append(QStringLiteral("- %1: %2").arg(kind.name, kind.folder));
        } else if (section == Section::Checklists) {
            for (const Checklist &checklist : checklists) {
                lines.append(checklist.items.isEmpty()
                                 ? QStringLiteral("- %1:").arg(checklist.name)
                                 : QStringLiteral("- %1: %2").arg(checklist.name,
                                                                  checklist.items.join(QStringLiteral(", "))));
            }
        }
        return lines;
    }

    // The note with the title and the entries of the three sections set to
    // the model's, and every other line of it as it was: its frontmatter,
    // what is written between the sections, sections of the writer's own.
    QString mergedSettings(const QString &text) const {
        Frontmatter::Parts note = Frontmatter::split(text);
        const bool windows = note.body.contains(QLatin1String("\r\n"));
        const QString eol = windows ? QStringLiteral("\r\n") : QStringLiteral("\n");
        const QStringList lines = note.body.split(QLatin1Char('\n'));

        const QList<Section> known{Section::Parts, Section::Pieces, Section::Checklists};
        QHash<int, int> heading;    // section -> its first heading line
        QHash<int, int> firstEntry; // section -> its first entry line
        QSet<int> entries;          // every entry line of a known section
        int title = -1;
        Section section = Section::None;
        for (int i = 0; i < lines.size(); ++i) {
            const QString line = lines.at(i).trimmed();
            QString name;
            QString value;
            if (sectionHeading(line, &section)) {
                if (section != Section::None && !heading.contains(static_cast<int>(section)))
                    heading.insert(static_cast<int>(section), i);
            } else if (titleLine(line)) {
                if (title < 0)
                    title = i;
            } else if (section != Section::None && entryOf(section, line, &name, &value)) {
                entries.insert(i);
                if (!firstEntry.contains(static_cast<int>(section)))
                    firstEntry.insert(static_cast<int>(section), i);
            }
        }

        const QString lineEnd = windows ? QStringLiteral("\r") : QString();
        QStringList out;
        if (title < 0) {
            out.append(QStringLiteral("# ") + q->m_name + lineEnd);
            out.append(lineEnd);
        }
        for (int i = 0; i < lines.size(); ++i) {
            const auto emitEntries = [&](Section which) {
                const QStringList own = entryLines(which);
                for (const QString &line : own)
                    out.append(line + lineEnd);
            };
            if (entries.contains(i)) {
                for (const Section which : known) {
                    if (firstEntry.value(static_cast<int>(which), -1) == i)
                        emitEntries(which);
                }
                continue;
            }
            out.append(i == title ? QStringLiteral("# ") + q->m_name + lineEnd : lines.at(i));
            for (const Section which : known) {
                if (heading.value(static_cast<int>(which), -1) == i
                    && !firstEntry.contains(static_cast<int>(which)))
                    emitEntries(which);
            }
        }

        QString body = out.join(QLatin1Char('\n'));
        const QStringList titles{QStringLiteral("Parts"), QStringLiteral("Pieces"), QStringLiteral("Checklists")};
        for (int k = 0; k < known.size(); ++k) {
            if (heading.contains(static_cast<int>(known.at(k))))
                continue;
            if (!body.isEmpty() && !body.endsWith(QLatin1Char('\n')))
                body += eol;
            if (!body.isEmpty() && !body.endsWith(eol + eol))
                body += eol;
            body += QStringLiteral("## ") + titles.at(k) + eol;
            const QStringList own = entryLines(known.at(k));
            for (const QString &line : own)
                body += line + eol;
        }
        note.body = body;
        return Frontmatter::join(note);
    }

    // Writes the model into the note as it is on disk now. False, and
    // nothing written, when the note cannot be read or saved.
    bool writeSettings() const {
        QByteArray bytes;
        QString text;
        if (QFileInfo::exists(settingsPath())
            && (!readFile(settingsPath(), &bytes) || !decodeText(bytes, &text)))
            return false;
        const QByteArray mark = bytes.startsWith(utf8Mark) ? utf8Mark : QByteArray();
        return writeFile(settingsPath(), mark + mergedSettings(text).toUtf8());
    }

    void say(const QString &message) const { emit q->problem(message); }

    // Before a change: the note is read again, so the change is made to
    // what is on disk now and not to a copy another window, or another
    // program, has changed since. False when the note cannot be trusted.
    bool current() {
        if (!q->enabled())
            return false;
        readSettings();
        if (!settingsUnderstood)
            say(Project::tr("Scaletta.md could not be read, so nothing was changed."));
        return settingsUnderstood;
    }

    // After a change: saves it, or takes it back and says so.
    bool store() {
        if (writeSettings())
            return true;
        say(Project::tr("Scaletta.md could not be saved, so nothing was changed."));
        load();
        touch();
        return false;
    }

    void readStructures() {
        structures.clear();
        if (q->enabled()) {
            const QFileInfoList files = markdownFiles(structuresPath());
            for (const QFileInfo &file : files) {
                QByteArray bytes;
                if (file.fileName().startsWith(QLatin1Char('.')) || !readFile(file.absoluteFilePath(), &bytes))
                    continue;
                const QString text = QString::fromUtf8(bytes);
                structures.append({file.completeBaseName(), parseBeats(text), false,
                                   file.absoluteFilePath(), parseAbout(text)});
            }
        }
        // A project file with a built-in's name is that structure, edited.
        const QList<Builtin> builtins = builtinStructures();
        for (const Builtin &builtin : builtins) {
            if (!structure(builtin.name))
                structures.append({builtin.name, builtin.beats, true, QString(), builtin.about});
        }
    }

    const Structure *structure(const QString &name) const {
        for (const Structure &candidate : structures) {
            if (sameName(candidate.name, name))
                return &candidate;
        }
        return nullptr;
    }

    static QFileInfoList piecesIn(const QString &folder, const QString &settings) {
        QFileInfoList files = markdownFiles(folder);
        // A kind may be kept in the project's top folder.
        files.removeIf([&](const QFileInfo &file) {
            return !isPieceName(file.fileName()) || file.absoluteFilePath() == settings;
        });
        return files;
    }

    QFileInfoList pieceInfos(int kind) const { return piecesIn(kindPath(kind), settingsPath()); }

    QStringList pieceFiles(int kind) const {
        QStringList paths;
        const QFileInfoList files = pieceInfos(kind);
        for (const QFileInfo &file : files)
            paths.append(file.absoluteFilePath());
        return paths;
    }

    // What was read of a piece, kept with the size and time its file had:
    // a file that still has both is not opened again. Without this every
    // save, tick and move read the whole project back from disk.
    struct Cached {
        qint64 size = -1;
        QDateTime modified;
        Piece piece;
    };
    QHash<QString, Cached> cache;

    // One folder per kind, empty for a kind that lists nothing: one whose
    // folder leads out of the project, or that another kind already reads
    // (written onto it by hand; the first has the pieces, so nothing is
    // shown or counted twice).
    QStringList kindFolders() const {
        QStringList folders;
        QStringList taken;
        for (int kind = 0; kind < kinds.size(); ++kind) {
            const QString folder = kindPath(kind);
            folders.append(folder.isEmpty() || taken.contains(folder.toLower()) ? QString() : folder);
            taken.append(folder.toLower());
        }
        return folders;
    }

    struct Scan {
        QList<QList<Piece>> pieces;
        QHash<QString, Cached> kept;
    };

    // Reads the pieces of each folder, taking from `known` what has not
    // changed. It touches nothing of the project, so the first reading of
    // a large folder can be done off the interface's thread.
    static Scan scan(const QStringList &folders, const QString &settings, const QHash<QString, Cached> &known) {
        Scan result;
        for (const QString &folder : folders) {
            QList<Piece> found;
            const QFileInfoList files = piecesIn(folder, settings);
            for (const QFileInfo &file : files) {
                const QString path = file.absoluteFilePath();
                const auto before = known.constFind(path);
                if (before != known.constEnd() && before->size == file.size()
                    && before->modified == file.lastModified()) {
                    found.append(before->piece);
                    result.kept.insert(path, *before);
                    continue;
                }
                QByteArray bytes;
                if (!readFile(path, &bytes))
                    continue;
                const Frontmatter::Parts text = Frontmatter::split(QString::fromUtf8(bytes));
                Piece piece;
                piece.path = path;
                piece.title = file.completeBaseName();
                piece.yaml = text.yaml;
                piece.beats = Frontmatter::list(text.yaml, beatsKey);
                found.append(piece);
                result.kept.insert(path, {file.size(), file.lastModified(), piece});
            }
            result.pieces.append(found);
        }
        return result;
    }

    // Counts up with every reading, so a reading that was started in the
    // background and overtaken by a later one is thrown away.
    int generation = 0;
    // False once the project is gone: checked by a background reading
    // before it hands over, on the interface's thread.
    std::shared_ptr<bool> alive = std::make_shared<bool>(true);

    void readPieces() {
        ++generation;
        q->m_loading = false;
        if (!q->enabled()) {
            pieces.clear();
            cache.clear();
            return;
        }
        Scan read = scan(kindFolders(), settingsPath(), cache);
        pieces = read.pieces;
        cache = read.kept;
    }

    // The same reading, started now and taken in when it is done. Until
    // then every kind is there with no pieces, and `loading` says why.
    void readPiecesLater() {
        const int started = ++generation;
        pieces = QList<QList<Piece>>(kinds.size());
        cache.clear();
        if (!q->enabled())
            return;
        q->m_loading = true;
        const QStringList folders = kindFolders();
        const QString settings = settingsPath();
        const std::shared_ptr<bool> stillHere = alive;
        Private *self = this;
        QThreadPool::globalInstance()->start([folders, settings, stillHere, self, started] {
            const Scan read = scan(folders, settings, {});
            QMetaObject::invokeMethod(QCoreApplication::instance(), [read, stillHere, self, started] {
                if (!*stillHere || self->generation != started)
                    return;
                self->pieces = read.pieces;
                self->cache = read.kept;
                self->q->m_loading = false;
                self->touch();
            }, Qt::QueuedConnection);
        });
    }

    struct Rewrite {
        QString path;
        QByteArray bytes;
    };

    // Passes the frontmatter of every piece on disk through `change` and
    // gives back what would have to be written. Nothing is written yet: a
    // rename is only worth starting if it can reach every piece, so the
    // pieces that could not be written are named in `locked` first.
    QList<Rewrite> planRewrite(const std::function<QString(const QString &)> &change,
                               QStringList *locked) const {
        QList<Rewrite> plan;
        QSet<QString> seen;
        for (int kind = 0; kind < kinds.size(); ++kind) {
            const QStringList paths = pieceFiles(kind);
            for (const QString &path : paths) {
                // Two kinds may share a folder.
                if (seen.contains(path))
                    continue;
                seen.insert(path);
                QByteArray bytes;
                if (!readFile(path, &bytes))
                    continue;
                // A byte-order mark comes before the block and stays there.
                const qsizetype start = bytes.startsWith(utf8Mark) ? utf8Mark.size() : 0;
                // Latin-1 gives one character per byte, so the block is
                // found at its byte offsets and the writing after it goes
                // back as the bytes it was, whatever its encoding.
                const Frontmatter::Parts raw = Frontmatter::split(QString::fromLatin1(bytes.mid(start)));
                if (!raw.has)
                    continue;
                const qsizetype yamlStart = start + raw.open.size();
                const QByteArray yamlBytes = bytes.mid(yamlStart, raw.yaml.size());
                const QString yaml = QString::fromUtf8(yamlBytes);
                if (yaml.toUtf8() != yamlBytes)
                    continue; // Not UTF-8: rewriting it could only damage it.
                const QString changed = change(yaml);
                if (changed == yaml)
                    continue;
                if (!QFileInfo(path).isWritable())
                    locked->append(QFileInfo(path).fileName());
                plan.append({path, bytes.left(yamlStart) + changed.toUtf8()
                                       + bytes.mid(yamlStart + raw.yaml.size())});
            }
        }
        return plan;
    }

    // Says which pieces stand in the way, if any do.
    bool canRewrite(const QStringList &locked) const {
        if (locked.isEmpty())
            return true;
        say(Project::tr("Nothing was changed: %1 cannot be written.").arg(locked.join(QStringLiteral(", "))));
        return false;
    }

    // Writes a plan. Returns how many files were written, and says which
    // were not.
    int commitRewrite(const QList<Rewrite> &plan) const {
        QList<std::pair<QString, QByteArray>> files;
        for (const Rewrite &rewrite : plan)
            files.append({rewrite.path, rewrite.bytes});
        const QStringList failed = writeFiles(files);
        if (!failed.isEmpty())
            say(Project::tr("Could not update %1.").arg(failed.join(QStringLiteral(", "))));
        return plan.size() - failed.size();
    }

    // Whether any piece keeps something else under a key: values that are
    // not among a checklist's items are the writer's own, not ticks.
    bool keyHoldsOtherThings(const QString &key, const QStringList &items) const {
        for (const QList<Piece> &ofKind : pieces) {
            for (const Piece &piece : ofKind) {
                const QStringList values = Frontmatter::list(piece.yaml, key);
                for (const QString &value : values) {
                    if (!containsName(items, value))
                        return true;
                }
            }
        }
        return false;
    }

    int beatOf(const QStringList &beatsValue, int part) const {
        if (part < 0 || part >= parts.size())
            return -1;
        const Structure *followed = structure(parts.at(part).structure);
        if (!followed)
            return -1;
        for (const QString &entry : beatsValue) {
            const qsizetype cut = entry.indexOf(placementSeparator);
            if (cut < 0 || !sameName(entry.left(cut), parts.at(part).name))
                continue;
            const QString beat = entry.mid(cut + placementSeparator.size());
            for (int i = 0; i < followed->beats.size(); ++i) {
                if (sameName(followed->beats.at(i).name, beat))
                    return i;
            }
        }
        return -1;
    }

    // The ticked items of a checklist on a piece, as positions in its items.
    // A value that is no longer one of the items counts for nothing.
    QSet<int> ticked(const Piece &piece, const Checklist &checklist) const {
        QSet<int> found;
        const QString key = Project::checklistKey(checklist.name);
        if (key.isEmpty())
            return found;
        const QStringList values = Frontmatter::list(piece.yaml, key);
        for (const QString &value : values) {
            for (int i = 0; i < checklist.items.size(); ++i) {
                if (sameName(checklist.items.at(i), value))
                    found.insert(i);
            }
        }
        return found;
    }
};

Project::Project(QObject *parent, QSettings *settings)
    : QObject(parent),
      d(new Private),
      m_settings(settings ? settings : new QSettings),
      m_ownsSettings(!settings) {
    d->q = this;
    m_folder = m_settings->value(folderSetting).toString();
    if (!m_folder.isEmpty() && !QDir(m_folder).exists())
        m_folder.clear();
    d->readSettings();
    d->readStructures();
    // The tabs and the strip need only the two above. The pieces of a
    // large folder, or one on a slow disk, follow without holding up the
    // window, when the app asks for that.
    if (firstReadingWaits)
        d->readPiecesLater();
    else
        d->readPieces();
}

void Project::setFirstReadingInBackground(bool on) {
    firstReadingWaits = on;
}

Project::~Project() {
    *d->alive = false;
    if (m_ownsSettings)
        delete m_settings;
    delete d;
}

void Project::setFolder(const QString &folder) {
    const QString cleaned = folder.isEmpty() ? QString() : QDir(folder).absolutePath();
    if (cleaned == m_folder)
        return;
    m_folder = cleaned;
    m_settings->setValue(folderSetting, m_folder);
    d->load();
    emit folderChanged();
    d->touch();
}

void Project::setName(const QString &name) {
    const QString cleaned = name.simplified();
    if (cleaned.isEmpty() || !d->current() || cleaned == m_name)
        return;
    m_name = cleaned;
    if (d->store())
        d->touch();
}

QVariantList Project::parts() const {
    QVariantList list;
    for (const Private::Part &part : d->parts) {
        list.append(QVariantMap{{QStringLiteral("name"), part.name},
                                {QStringLiteral("structure"), part.structure}});
    }
    return list;
}

QVariantList Project::kinds() const {
    QVariantList list;
    for (const Private::Kind &kind : d->kinds) {
        list.append(QVariantMap{{QStringLiteral("name"), kind.name},
                                {QStringLiteral("folder"), kind.folder}});
    }
    return list;
}

QVariantList Project::checklists() const {
    QVariantList list;
    for (const Private::Checklist &checklist : d->checklists) {
        list.append(QVariantMap{{QStringLiteral("name"), checklist.name},
                                {QStringLiteral("key"), checklistKey(checklist.name)},
                                {QStringLiteral("items"), checklist.items},
                                {QStringLiteral("itemsText"), checklist.items.join(QStringLiteral(", "))}});
    }
    return list;
}

QVariantList Project::structures() const {
    QVariantList list;
    for (const Structure &structure : d->structures) {
        list.append(QVariantMap{{QStringLiteral("name"), structure.name},
                                {QStringLiteral("beats"), static_cast<int>(structure.beats.size())},
                                {QStringLiteral("builtin"), structure.builtin},
                                {QStringLiteral("about"), structure.about}});
    }
    return list;
}

QVariantList Project::folders() const {
    QVariantList list;
    if (!enabled())
        return list;
    const QFileInfoList folders = QDir(m_folder).entryInfoList(
        QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::IgnoreCase);
    for (const QFileInfo &folder : folders) {
        const QString name = folder.fileName();
        if (name.startsWith(QLatin1Char('.')) || name.startsWith(QLatin1Char('_'))
            || sameName(name, QStringLiteral("Structures")))
            continue;
        int notes = 0;
        const QFileInfoList files = markdownFiles(folder.absoluteFilePath());
        for (const QFileInfo &file : files)
            notes += isPieceName(file.fileName()) ? 1 : 0;
        if (notes > 0)
            list.append(QVariantMap{{QStringLiteral("name"), name}, {QStringLiteral("notes"), notes}});
    }
    return list;
}

void Project::refresh() {
    d->load();
    d->touch();
}

void Project::check() {
    // A first reading still on its way is that check.
    if (m_loading)
        return;
    const size_t before = d->stamp();
    d->load();
    if (d->stamp() != before)
        d->touch();
}

void Project::setPartName(int index, const QString &name) {
    if (!d->current() || !d->validPart(index))
        return;
    const QString cleaned = cleanPartName(name);
    const QString old = d->parts.at(index).name;
    if (cleaned.isEmpty() || cleaned == old)
        return;
    // Taking another part's name would merge their placements for good.
    for (int i = 0; i < d->parts.size(); ++i) {
        if (i != index && sameName(d->parts.at(i).name, cleaned)) {
            d->say(tr("Another part is already called “%1”.").arg(d->parts.at(i).name));
            return;
        }
    }
    QStringList locked;
    const QList<Private::Rewrite> plan = d->planRewrite([&](const QString &yaml) {
        const QStringList before = Frontmatter::list(yaml, beatsKey);
        QStringList after = before;
        for (QString &entry : after) {
            const qsizetype cut = entry.indexOf(placementSeparator);
            if (cut >= 0 && sameName(entry.left(cut), old))
                entry = cleaned + entry.mid(cut);
        }
        return after == before ? yaml : Frontmatter::setList(yaml, beatsKey, after);
    }, &locked);
    if (!d->canRewrite(locked))
        return;
    // The note first: pieces under a name the note does not know would all
    // be unplaced, while a note ahead of its pieces only waits for them.
    d->parts[index].name = cleaned;
    if (!d->store())
        return;
    d->commitRewrite(plan);
    d->readPieces();
    d->touch();
}

void Project::setPartStructure(int index, const QString &structure) {
    const QString cleaned = structure.simplified();
    if (cleaned.isEmpty() || !d->current() || !d->validPart(index)
        || cleaned == d->parts.at(index).structure)
        return;
    d->parts[index].structure = cleaned;
    if (d->store())
        d->touch();
}

void Project::addPart() {
    if (!d->current())
        return;
    const QString name = numbered(tr("New part"), [this](const QString &candidate) {
        return std::any_of(d->parts.cbegin(), d->parts.cend(), [&](const Private::Part &part) {
            return sameName(part.name, candidate);
        });
    });
    d->parts.append({name, defaultStructure});
    if (d->store())
        d->touch();
}

void Project::removePart(int index) {
    // The board always has a part to show.
    if (!d->current() || !d->validPart(index) || d->parts.size() == 1)
        return;
    d->parts.removeAt(index);
    if (d->store())
        d->touch();
}

void Project::setKindName(int index, const QString &name) {
    const QString cleaned = cleanName(name);
    if (cleaned.isEmpty() || !d->current() || !d->validKind(index)
        || cleaned == d->kinds.at(index).name)
        return;
    d->kinds[index].name = cleaned;
    if (d->store())
        d->touch();
}

void Project::setKindFolder(int index, const QString &folder) {
    const QString cleaned = folder.simplified().isEmpty() ? QString()
                                                          : QDir::cleanPath(folder.trimmed());
    if (cleaned.isEmpty() || cleaned.contains(QLatin1Char('\n')) || !d->current()
        || !d->validKind(index) || cleaned == d->kinds.at(index).folder)
        return;
    if (!insideProject(cleaned)) {
        d->say(tr("A kind's folder has to be inside the project's folder."));
        return;
    }
    // Two kinds on one folder would show every piece twice and the second
    // tab never.
    for (int i = 0; i < d->kinds.size(); ++i) {
        if (i != index && QDir::cleanPath(d->kinds.at(i).folder).compare(cleaned, Qt::CaseInsensitive) == 0) {
            d->say(tr("“%1” already reads that folder.").arg(d->kinds.at(i).name));
            return;
        }
    }
    d->kinds[index].folder = cleaned;
    if (!d->store())
        return;
    d->readPieces();
    d->touch();
}

bool Project::addKindFor(const QString &folder, const QString &name) {
    const QString cleaned = folder.simplified().isEmpty() ? QString() : QDir::cleanPath(folder.trimmed());
    if (cleaned.isEmpty() || !d->current())
        return false;
    if (!insideProject(cleaned)) {
        d->say(tr("A kind's folder has to be inside the project's folder."));
        return false;
    }
    for (const Private::Kind &kind : std::as_const(d->kinds)) {
        if (QDir::cleanPath(kind.folder).compare(cleaned, Qt::CaseInsensitive) == 0) {
            d->say(tr("“%1” already reads that folder.").arg(kind.name));
            return false;
        }
    }
    QString wanted = cleanName(name);
    if (wanted.isEmpty())
        wanted = cleaned;
    const QString tab = numbered(wanted, [this](const QString &candidate) {
        return std::any_of(d->kinds.cbegin(), d->kinds.cend(), [&](const Private::Kind &kind) {
            return sameName(kind.name, candidate);
        });
    });
    d->kinds.append({tab, cleaned});
    if (!d->store())
        return false;
    d->readPieces();
    d->touch();
    return true;
}

void Project::addKind() {
    if (!d->current())
        return;
    const QString name = numbered(tr("New kind"), [this](const QString &candidate) {
        return std::any_of(d->kinds.cbegin(), d->kinds.cend(), [&](const Private::Kind &kind) {
            return sameName(kind.name, candidate);
        });
    });
    d->kinds.append({name, name});
    if (!d->store())
        return;
    d->readPieces();
    d->touch();
}

void Project::removeKind(int index) {
    if (!d->current() || !d->validKind(index))
        return;
    d->kinds.removeAt(index);
    if (!d->store())
        return;
    d->readPieces();
    d->touch();
}

void Project::setChecklistName(int index, const QString &name) {
    if (!d->current() || !d->validChecklist(index))
        return;
    const QString cleaned = cleanName(name);
    const QString old = d->checklists.at(index).name;
    if (cleaned.isEmpty() || cleaned == old)
        return;
    // The key is where the ticks are kept, so it has to exist and be this
    // checklist's alone.
    const QString oldKey = checklistKey(old);
    const QString newKey = checklistKey(cleaned);
    if (newKey.isEmpty() || newKey == beatsKey) {
        d->say(tr("“%1” cannot be a checklist's name.").arg(cleaned));
        return;
    }
    for (int i = 0; i < d->checklists.size(); ++i) {
        if (i != index && checklistKey(d->checklists.at(i).name) == newKey) {
            d->say(tr("Another checklist is already called “%1”.").arg(d->checklists.at(i).name));
            return;
        }
    }
    // A key the notes already use for something of their own (status, tags)
    // is not this checklist's to take: its ticks would be poured into it,
    // and the next rename would carry the writer's own values away.
    d->readPieces();
    if (newKey != oldKey && d->keyHoldsOtherThings(newKey, d->checklists.at(index).items)) {
        d->say(tr("Your notes already keep something else under “%1”. Choose another name.").arg(newKey));
        return;
    }

    QList<Private::Rewrite> plan;
    if (!oldKey.isEmpty() && oldKey != newKey) {
        QStringList locked;
        plan = d->planRewrite([&](const QString &yaml) {
            const QString renamed = Frontmatter::renameKey(yaml, oldKey, newKey);
            if (renamed != yaml)
                return renamed;
            // A piece that already has the new key, left by a checklist
            // removed earlier, keeps one list with the ticks of both.
            const QStringList ticks = Frontmatter::list(yaml, oldKey);
            if (ticks.isEmpty())
                return yaml;
            QStringList merged = Frontmatter::list(yaml, newKey);
            for (const QString &tick : ticks) {
                if (!containsName(merged, tick))
                    merged.append(tick);
            }
            return Frontmatter::setList(Frontmatter::setList(yaml, newKey, merged), oldKey, {});
        }, &locked);
        if (!d->canRewrite(locked))
            return;
    }
    d->checklists[index].name = cleaned;
    if (!d->store())
        return;
    if (!plan.isEmpty()) {
        d->commitRewrite(plan);
        d->readPieces();
    }
    d->touch();
}

void Project::setChecklistItems(int index, const QString &commaSeparated) {
    if (!d->current() || !d->validChecklist(index))
        return;
    const QStringList items = splitItems(commaSeparated);
    const QStringList old = d->checklists.at(index).items;
    if (items == old)
        return;
    // One item respelled where it stands is a rename, and the pieces that
    // have it ticked follow, as they follow a renamed beat. Anything else
    // (items added, dropped, moved) leaves the pieces as they are.
    QList<Private::Rewrite> plan;
    const QString key = checklistKey(d->checklists.at(index).name);
    if (items.size() == old.size() && !key.isEmpty()) {
        int changed = -1;
        int differing = 0;
        for (int i = 0; i < items.size(); ++i) {
            if (items.at(i) != old.at(i)) {
                changed = i;
                ++differing;
            }
        }
        if (differing == 1 && !containsName(old, items.at(changed))) {
            const QString from = old.at(changed);
            const QString to = items.at(changed);
            QStringList locked;
            plan = d->planRewrite([&](const QString &yaml) {
                QStringList ticks = Frontmatter::list(yaml, key);
                bool renamed = false;
                for (QString &tick : ticks) {
                    if (sameName(tick, from)) {
                        tick = to;
                        renamed = true;
                    }
                }
                return renamed ? Frontmatter::setList(yaml, key, ticks) : yaml;
            }, &locked);
            if (!d->canRewrite(locked))
                return;
        }
    }
    d->checklists[index].items = items;
    if (!d->store())
        return;
    if (!plan.isEmpty()) {
        d->commitRewrite(plan);
        d->readPieces();
    }
    d->touch();
}

bool Project::addChecklistWith(const QString &name, const QString &commaSeparated) {
    if (!d->current())
        return false;
    const QString cleaned = cleanName(name);
    const QString key = checklistKey(cleaned);
    if (cleaned.isEmpty() || key.isEmpty() || key == beatsKey) {
        d->say(tr("“%1” cannot be a checklist's name.").arg(name.simplified()));
        return false;
    }
    for (const Private::Checklist &checklist : std::as_const(d->checklists)) {
        if (checklistKey(checklist.name) == key) {
            d->say(tr("Another checklist is already called “%1”.").arg(checklist.name));
            return false;
        }
    }
    const QStringList items = splitItems(commaSeparated);
    d->readPieces();
    if (d->keyHoldsOtherThings(key, items)) {
        d->say(tr("Your notes already keep something else under “%1”. Choose another name.").arg(key));
        return false;
    }
    d->checklists.append({cleaned, items});
    if (!d->store())
        return false;
    d->touch();
    return true;
}

void Project::addChecklist() {
    if (!d->current())
        return;
    const QString name = numbered(tr("New checklist"), [this](const QString &candidate) {
        const QString key = checklistKey(candidate);
        return std::any_of(d->checklists.cbegin(), d->checklists.cend(),
                           [&](const Private::Checklist &checklist) {
                               return checklistKey(checklist.name) == key;
                           });
    });
    d->checklists.append({name, {tr("one"), tr("two")}});
    if (d->store())
        d->touch();
}

void Project::removeChecklist(int index) {
    if (!d->current() || !d->validChecklist(index))
        return;
    d->checklists.removeAt(index);
    if (d->store())
        d->touch();
}

QVariantList Project::beats(const QString &structure) const {
    QVariantList list;
    if (const Structure *found = d->structure(structure)) {
        for (const Beat &beat : found->beats) {
            list.append(QVariantMap{{QStringLiteral("name"), beat.name},
                                    {QStringLiteral("ref"), beat.ref}});
        }
    }
    return list;
}

QStringList Project::beatNames(const QString &structure) const {
    QStringList names;
    if (const Structure *found = d->structure(structure)) {
        for (const Beat &beat : found->beats)
            names.append(beat.name);
    }
    return names;
}

void Project::renameBeats(const QString &structure, const QStringList &before,
                          const QStringList &after) {
    if (!enabled() || before.size() != after.size())
        return;
    // A heading is taken for a rename only when it can be nothing else:
    // the old name is gone, and the new one is new and stands once. A name
    // that was already a beat is not a rename onto it but another edit
    // (a beat deleted and one added, a list renumbered), and following it
    // would put two beats' pieces on one, with nothing left to tell them
    // apart. Those pieces wait in Unplaced instead.
    const auto times = [](const QStringList &names, const QString &name) {
        return std::count_if(names.cbegin(), names.cend(),
                             [&](const QString &other) { return sameName(other, name); });
    };
    QList<QPair<QString, QString>> renames;
    for (int i = 0; i < before.size(); ++i) {
        const QString from = before.at(i).trimmed();
        const QString to = after.at(i).trimmed();
        if (to.isEmpty() || sameName(from, to))
            continue;
        if (times(after, from) == 0 && times(before, to) == 0 && times(after, to) == 1
            && times(before, from) == 1)
            renames.append({from, to});
    }
    QStringList partNames;
    for (const Private::Part &part : d->parts) {
        if (sameName(part.structure, structure))
            partNames.append(part.name);
    }
    if (renames.isEmpty() || partNames.isEmpty())
        return;

    QStringList locked;
    const QList<Private::Rewrite> plan = d->planRewrite([&](const QString &yaml) {
        const QStringList placed = Frontmatter::list(yaml, beatsKey);
        QStringList moved = placed;
        for (QString &entry : moved) {
            const qsizetype cut = entry.indexOf(placementSeparator);
            if (cut < 0 || !containsName(partNames, entry.left(cut)))
                continue;
            const qsizetype beatStart = cut + placementSeparator.size();
            for (const auto &rename : renames) {
                if (sameName(entry.mid(beatStart), rename.first)) {
                    entry = entry.left(beatStart) + rename.second;
                    break;
                }
            }
        }
        return moved == placed ? yaml : Frontmatter::setList(yaml, beatsKey, moved);
    }, &locked);
    if (!d->canRewrite(locked))
        return;
    if (d->commitRewrite(plan) > 0)
        refresh();
}

QStringList Project::beatNamesIn(const QString &text) {
    QStringList names;
    const QList<Beat> beats = parseBeats(text);
    for (const Beat &beat : beats)
        names.append(beat.name);
    return names;
}

QStringList Project::noteFolders() const {
    QStringList folders;
    for (int kind = 0; kind < d->kinds.size(); ++kind) {
        if (insideProject(d->kinds.at(kind).folder))
            folders.append(QDir::cleanPath(d->kinds.at(kind).folder));
    }
    if (!folders.isEmpty())
        folders.append(structuresFolder);
    return folders;
}

QString Project::structurePath(const QString &structure) {
    if (!enabled())
        return {};
    const Structure *found = d->structure(structure);
    if (!found)
        return {};
    if (!found->builtin)
        return found->path;

    const QList<Builtin> builtins = builtinStructures();
    for (const Builtin &builtin : builtins) {
        if (builtin.name != found->name)
            continue;
        const QString folder = d->structuresPath();
        const QString path = QDir(folder).absoluteFilePath(found->name + QStringLiteral(".md"));
        // A file of that name this window has not seen (made by another
        // window, brought in by a sync) or could not read is the writer's
        // version already, and is opened as it is.
        if (!QFileInfo::exists(path)) {
            QFile file(path);
            if (!QDir().mkpath(folder) || !file.open(QIODevice::WriteOnly | QIODevice::NewOnly))
                return {};
            const QByteArray text = builtinText(builtin).toUtf8();
            if (file.write(text) != text.size())
                return {};
        }
        // It is the project's own structure from here on.
        d->readStructures();
        d->touch();
        return path;
    }
    return {};
}

QString Project::createStructure(const QString &name) {
    if (!enabled())
        return {};
    const QDir folder(d->structuresPath());
    const auto fileFor = [&](const QString &candidate) {
        return folder.absoluteFilePath(candidate + QStringLiteral(".md"));
    };

    QString cleaned = name.trimmed();
    if (cleaned.isEmpty()) {
        cleaned = numbered(tr("Untitled structure"), [&](const QString &candidate) {
            return d->structure(candidate) || QFileInfo::exists(fileFor(candidate));
        });
    } else {
        if (cleaned.endsWith(QLatin1String(".md"), Qt::CaseInsensitive))
            cleaned = cleaned.chopped(3).trimmed();
        cleaned = cleaned.simplified();
        if (cleaned.isEmpty() || cleaned.contains(QLatin1Char('/')) || cleaned.startsWith(QLatin1Char('.'))) {
            d->say(tr("“%1” cannot be a note's name.").arg(name.simplified()));
            return {};
        }
        // A built-in's name is not free to take either: the new note, with
        // its two placeholder beats, would stand in for the built-in in
        // every part that follows it. "edit" makes the project's own copy.
        const Structure *taken = d->structure(cleaned);
        if (taken || QFileInfo::exists(fileFor(cleaned))) {
            d->say(tr("There is already a structure called “%1”. Press edit beside it to change it.")
                       .arg(taken ? taken->name : cleaned));
            return {};
        }
    }

    const QString text = QStringLiteral("# %1\n\n## %2\n%4\n\n## %3\n%4\n")
                             .arg(cleaned, tr("First beat"), tr("Second beat"), tr("What belongs here."));
    if (!QDir().mkpath(folder.absolutePath()) || !writeFile(fileFor(cleaned), text.toUtf8())) {
        d->say(tr("Could not create %1.").arg(cleaned));
        return {};
    }
    d->readStructures();
    d->touch();
    return fileFor(cleaned);
}

QVariantList Project::pieces(int kind, int part) const {
    QVariantList list;
    if (kind < 0 || kind >= d->pieces.size())
        return list;
    for (const Private::Piece &piece : d->pieces.at(kind)) {
        list.append(QVariantMap{{QStringLiteral("path"), piece.path},
                                {QStringLiteral("title"), piece.title},
                                {QStringLiteral("beat"), d->beatOf(piece.beats, part)}});
    }
    return list;
}

QString Project::createPiece(int kind, const QString &name) {
    if (!d->validKind(kind))
        return {};
    // One line, whatever was pasted: a line break has no place in a file name.
    QString cleaned = name.simplified();
    if (cleaned.endsWith(QLatin1String(".md"), Qt::CaseInsensitive))
        cleaned = cleaned.chopped(3).trimmed();
    // And a name the kind would not list afterwards is no piece's name.
    if (cleaned.isEmpty() || cleaned.contains(QLatin1Char('/')) || cleaned.contains(QLatin1Char('\\'))
        || !isPieceName(cleaned + QStringLiteral(".md"))) {
        d->say(tr("“%1” cannot be a note's name.").arg(name.simplified()));
        return {};
    }
    const QString folder = d->kindPath(kind);
    if (folder.isEmpty() || !QDir().mkpath(folder)) {
        d->say(tr("Could not create %1.").arg(cleaned));
        return {};
    }
    const QString path = QDir(folder).absoluteFilePath(cleaned + QStringLiteral(".md"));
    // "a" beside "A" is two files here and one on the next disk or sync
    // service the folder meets.
    const QStringList there = QDir(folder).entryList(QDir::Files);
    for (const QString &other : there) {
        if (other.compare(cleaned + QStringLiteral(".md"), Qt::CaseInsensitive) == 0) {
            d->say(tr("There is already a piece called “%1”.").arg(other.chopped(3)));
            return {};
        }
    }
    QFile file(path);
    // NewOnly never empties a piece that appeared since the last refresh.
    if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
        d->say(QFileInfo::exists(path) ? tr("There is already a piece called “%1”.").arg(cleaned)
                                       : tr("Could not create %1.").arg(cleaned));
        return {};
    }
    file.close();
    refresh();
    return path;
}

int Project::kindOf(const QString &path) const {
    if (!enabled() || path.isEmpty())
        return -1;
    // Worked out from the path, not the pieces read so far, so a piece
    // saved a moment ago is one before the next refresh.
    const QFileInfo file(path);
    if (!isPieceName(file.fileName()) || file.absoluteFilePath() == d->settingsPath())
        return -1;
    const QString folder = QDir::cleanPath(file.absolutePath());
    for (int kind = 0; kind < d->kinds.size(); ++kind) {
        if (d->kindPath(kind) == folder)
            return kind;
    }
    return -1;
}

QString Project::checklistKey(const QString &name) {
    QString key;
    const QString lower = name.simplified().toLower();
    for (const QChar c : lower) {
        if (c == QLatin1Char(' '))
            key += QLatin1Char('_');
        else if (c.isLetterOrNumber() || c == QLatin1Char('_'))
            key += c;
    }
    return key;
}

int Project::beatOf(const QStringList &beatsValue, int part) const {
    return d->beatOf(beatsValue, part);
}

QStringList Project::withPlacement(const QStringList &beatsValue, int part, int beat) const {
    if (part < 0 || part >= d->parts.size())
        return beatsValue;
    const Private::Part &placed = d->parts.at(part);
    const Structure *followed = d->structure(placed.structure);
    const int count = followed ? static_cast<int>(followed->beats.size()) : 0;
    if (beat >= count)
        return beatsValue;

    QStringList value;
    for (const QString &entry : beatsValue) {
        const qsizetype cut = entry.indexOf(placementSeparator);
        if (cut < 0 || !sameName(entry.left(cut), placed.name))
            value.append(entry);
    }
    if (beat >= 0)
        value.append(placed.name + placementSeparator + followed->beats.at(beat).name);
    return value;
}

QVariantList Project::beatCounts(int part) const {
    QVariantList list;
    if (part < 0 || part >= d->parts.size())
        return list;
    const Structure *followed = d->structure(d->parts.at(part).structure);
    const int count = followed ? static_cast<int>(followed->beats.size()) : 0;
    for (int kind = 0; kind < d->kinds.size(); ++kind) {
        QList<int> counts(count, 0);
        for (const Private::Piece &piece : d->pieces.value(kind)) {
            const int beat = d->beatOf(piece.beats, part);
            if (beat >= 0)
                ++counts[beat];
        }
        QVariantList asVariants;
        for (const int n : counts)
            asVariants.append(n);
        list.append(QVariantMap{{QStringLiteral("name"), d->kinds.at(kind).name},
                                {QStringLiteral("counts"), asVariants}});
    }
    return list;
}

QVariantMap Project::placedCount(int part) const {
    int placed = 0;
    int total = 0;
    for (const QList<Private::Piece> &ofKind : d->pieces) {
        for (const Private::Piece &piece : ofKind) {
            ++total;
            if (d->beatOf(piece.beats, part) >= 0)
                ++placed;
        }
    }
    return {{QStringLiteral("placed"), placed}, {QStringLiteral("total"), total}};
}

QVariantList Project::checklistCounts() const {
    QVariantList list;
    for (const Private::Checklist &checklist : d->checklists) {
        QList<int> counts(checklist.items.size(), 0);
        int ticked = 0;
        int total = 0;
        for (const QList<Private::Piece> &ofKind : d->pieces) {
            for (const Private::Piece &piece : ofKind) {
                ++total;
                const QSet<int> found = d->ticked(piece, checklist);
                if (!found.isEmpty())
                    ++ticked;
                for (const int item : found)
                    ++counts[item];
            }
        }
        QVariantList items;
        for (int i = 0; i < checklist.items.size(); ++i) {
            items.append(QVariantMap{{QStringLiteral("name"), checklist.items.at(i)},
                                     {QStringLiteral("count"), counts.at(i)}});
        }
        list.append(QVariantMap{{QStringLiteral("name"), checklist.name},
                                {QStringLiteral("ticked"), ticked},
                                {QStringLiteral("total"), total},
                                {QStringLiteral("items"), items}});
    }
    return list;
}

QVariantList Project::wordCounts() const {
    QVariantList list;
    for (QList<Private::Piece> &ofKind : d->pieces) {
        for (Private::Piece &piece : ofKind) {
            if (piece.words < 0) {
                // Kept with what else is known of the file, so it is
                // counted once for as long as the file stays as it is.
                QByteArray bytes;
                piece.words = readFile(piece.path, &bytes)
                    ? Backend::countWords(Frontmatter::split(QString::fromUtf8(bytes)).body) : 0;
                const auto known = d->cache.find(piece.path);
                if (known != d->cache.end())
                    known->piece.words = piece.words;
            }
            list.append(QVariantMap{{QStringLiteral("title"), piece.title},
                                    {QStringLiteral("words"), piece.words}});
        }
    }
    return list;
}
