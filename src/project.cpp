#include "project.h"

#include "backend.h"
#include "frontmatter.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QSet>
#include <QSettings>

#include <algorithm>
#include <functional>

namespace {
const QString folderSetting = QStringLiteral("project/folder");
const QString settingsNote = QStringLiteral("Scaletta.md");
const QString structuresFolder = QStringLiteral("Structures");
const QString beatsKey = QStringLiteral("beats");
const QString defaultStructure = QStringLiteral("Three acts");
// Between the part and the beat of a placement: "Demo / Catalyst".
const QString placementSeparator = QStringLiteral(" / ");

// The structures every project starts with, written as the structure notes
// a writer would keep, so copying one into a project gives a file to edit.
struct Builtin {
    const char *name;
    const char *text;
};
const Builtin builtins[] = {
    {"Hero's Journey", R"(# Hero's Journey

Leave home, face an ordeal, come back changed.

## Ordinary World
Life before anything changes.

## Call
Something disturbs the normal and asks for a response.

## Refusal
The hero hesitates. We learn what they fear losing.

## Mentor
A tool, advice or a reason to go.

## Threshold
The hero commits and enters the unfamiliar world.

## Tests and Allies
New rules. Who helps and who blocks.

## Approach
Preparing for the central danger.

## Ordeal
The biggest fear is met. Something dies.

## Reward
What the ordeal earned.

## Road Back
Leaving has a cost.

## Resurrection
A final test proves the change is real.

## Return
Home, or not, carrying what was won.
)"},
    {"Story Circle", R"(# Story Circle

Dan Harmon's eight steps, made to loop. For episodes and quests.

## You
A character in a zone of comfort.

## Need
They want something.

## Go
They enter an unfamiliar situation.

## Search
They adapt to it.

## Find
They get what they wanted.

## Take
They pay a heavy price for it.

## Return
They go back to where they started.

## Change
Having changed.
)"},
    {"Save the Cat", R"(# Save the Cat

Blake Snyder's fifteen film beats, with a midpoint and a low point.

## Opening Image
A snapshot of life before.

## Theme Stated
Someone says what the story is about.

## Set-Up
The world and what is missing in it.

## Catalyst
The event that changes everything.

## Debate
Should they go?

## Break into Two
They choose and enter the new world.

## B Story
A relationship that carries the theme.

## Fun and Games
The promise of the premise.

## Midpoint
A false win or a false loss. Stakes rise.

## Bad Guys Close In
Pressure from outside and inside.

## All Is Lost
The lowest point.

## Dark Night
Sitting with the loss.

## Break into Three
A new idea, from the B story.

## Finale
The lesson is applied.

## Final Image
The opposite of the opening.
)"},
    {"Kishōtenketsu", R"(# Kishōtenketsu

Four movements with a turn instead of a conflict.

## Ki
Introduce the people and the place.

## Shō
Develop them, without conflict.

## Ten
An unexpected turn that changes how we see it.

## Ketsu
Bring both together.
)"},
    {"Three acts", R"(# Three acts

Setup, confrontation, resolution. The simplest frame.

## Setup
Who, where, and what upsets it.

## Confrontation
Obstacles grow until the worst moment.

## Resolution
The climax and what it leaves behind.
)"},
    // Not a timeline but a set of bricks, after Ken Levine's "Narrative
    // Legos" talk (GDC 2014): stars with passions the player can see, and
    // what the player does to feed or starve them.
    {"Narrative Legos", R"(# Narrative Legos

Not a timeline: bricks the player's choices rearrange. After Ken Levine.

## Star
A character the player can sway. Few of them, each one memorable.

## Passion
One thing a star cares about, for or against. The player can see it.

## Deed
Something the player does that feeds or starves a passion.

## Friction
The same deed pleases one star and angers another.

## Regard
What a star now thinks of the player, all their passions together.

## Payoff
What a star gives or takes away once their regard tips.
)"},
};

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

// Names typed by hand rarely agree on case or stray spaces.
bool sameName(const QString &a, const QString &b) {
    return a.trimmed().compare(b.trimmed(), Qt::CaseInsensitive) == 0;
}

bool containsName(const QStringList &names, const QString &name) {
    return std::any_of(names.cbegin(), names.cend(),
                       [&](const QString &other) { return sameName(other, name); });
}

bool readFile(const QString &path, QByteArray *bytes) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    *bytes = file.readAll();
    return true;
}

// Through a temporary file, so a crash halfway never leaves a truncated note.
bool writeFile(const QString &path, const QByteArray &bytes) {
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    file.write(bytes);
    return file.commit();
}

QFileInfoList markdownFiles(const QString &folder) {
    if (folder.isEmpty())
        return {};
    QFileInfoList files = QDir(folder).entryInfoList({QStringLiteral("*.md")}, QDir::Files);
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
        int words = 0;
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
    QString kindPath(int kind) const {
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

    void readSettings() {
        parts.clear();
        kinds.clear();
        checklists.clear();
        q->m_name.clear();
        if (!q->enabled())
            return;
        q->m_name = QDir(q->m_folder).dirName();

        QByteArray bytes;
        if (readFile(settingsPath(), &bytes)) {
            enum class Section { None, Parts, Pieces, Checklists };
            Section section = Section::None;
            bool named = false;
            const QString body = Frontmatter::split(QString::fromUtf8(bytes)).body;
            const QStringList lines = body.split(QLatin1Char('\n'));
            for (const QString &raw : lines) {
                const QString line = raw.trimmed();
                if (line.startsWith(QLatin1String("##"))) {
                    const QString title = line.mid(2).trimmed();
                    if (sameName(title, QStringLiteral("Parts")))
                        section = Section::Parts;
                    else if (sameName(title, QStringLiteral("Pieces")))
                        section = Section::Pieces;
                    else if (sameName(title, QStringLiteral("Checklists")))
                        section = Section::Checklists;
                    else
                        section = Section::None;
                    continue;
                }
                if (line.startsWith(QLatin1String("# "))) {
                    if (!named && !line.mid(2).trimmed().isEmpty()) {
                        q->m_name = line.mid(2).trimmed();
                        named = true;
                    }
                    continue;
                }
                if (section == Section::None || line.size() < 2
                    || !QStringLiteral("-*+").contains(line.at(0)) || !line.at(1).isSpace())
                    continue;

                const QString entry = line.mid(2).trimmed();
                QString name = entry;
                QString value;
                const qsizetype cut = entry.indexOf(QLatin1String(": "));
                if (cut >= 0) {
                    name = entry.left(cut).trimmed();
                    value = entry.mid(cut + 2).trimmed();
                } else if (entry.endsWith(QLatin1Char(':'))) {
                    // "- Senses:" is a checklist that has no items yet.
                    name = entry.chopped(1).trimmed();
                }
                if (name.isEmpty())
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
            parts.append({QStringLiteral("Story"), defaultStructure});
    }

    void writeSettings() const {
        QString text = QStringLiteral("# %1\n\n## Parts\n").arg(q->m_name);
        for (const Part &part : parts)
            text += QStringLiteral("- %1: %2\n").arg(part.name, part.structure);
        text += QStringLiteral("\n## Pieces\n");
        for (const Kind &kind : kinds)
            text += QStringLiteral("- %1: %2\n").arg(kind.name, kind.folder);
        text += QStringLiteral("\n## Checklists\n");
        for (const Checklist &checklist : checklists) {
            text += checklist.items.isEmpty()
                        ? QStringLiteral("- %1:\n").arg(checklist.name)
                        : QStringLiteral("- %1: %2\n").arg(checklist.name,
                                                           checklist.items.join(QStringLiteral(", ")));
        }
        writeFile(settingsPath(), text.toUtf8());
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
        for (const Builtin &builtin : builtins) {
            const QString name = QString::fromUtf8(builtin.name);
            const QString text = QString::fromUtf8(builtin.text);
            if (!structure(name))
                structures.append({name, parseBeats(text), true, QString(), parseAbout(text)});
        }
    }

    const Structure *structure(const QString &name) const {
        for (const Structure &candidate : structures) {
            if (sameName(candidate.name, name))
                return &candidate;
        }
        return nullptr;
    }

    QStringList pieceFiles(int kind) const {
        QStringList paths;
        const QString settings = settingsPath();
        const QFileInfoList files = markdownFiles(kindPath(kind));
        for (const QFileInfo &file : files) {
            // A kind may be kept in the project's top folder.
            if (isPieceName(file.fileName()) && file.absoluteFilePath() != settings)
                paths.append(file.absoluteFilePath());
        }
        return paths;
    }

    void readPieces() {
        pieces.clear();
        if (!q->enabled())
            return;
        for (int kind = 0; kind < kinds.size(); ++kind) {
            QList<Piece> found;
            const QStringList paths = pieceFiles(kind);
            for (const QString &path : paths) {
                QByteArray bytes;
                if (!readFile(path, &bytes))
                    continue;
                const Frontmatter::Parts text = Frontmatter::split(QString::fromUtf8(bytes));
                Piece piece;
                piece.path = path;
                piece.title = QFileInfo(path).completeBaseName();
                piece.yaml = text.yaml;
                piece.beats = Frontmatter::list(text.yaml, beatsKey);
                piece.words = Backend::countWords(text.body);
                found.append(piece);
            }
            pieces.append(found);
        }
    }

    // Passes the frontmatter of every piece on disk through `change` and
    // writes back the files it changed. Returns how many were written.
    int rewritePieces(const std::function<QString(const QString &)> &change) const {
        int written = 0;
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
                // Latin-1 gives one character per byte, so the block is
                // found at its byte offsets and the writing after it goes
                // back as the bytes it was, whatever its encoding.
                const Frontmatter::Parts raw = Frontmatter::split(QString::fromLatin1(bytes));
                if (!raw.has)
                    continue;
                const QByteArray yamlBytes = bytes.mid(raw.open.size(), raw.yaml.size());
                const QString yaml = QString::fromUtf8(yamlBytes);
                if (yaml.toUtf8() != yamlBytes)
                    continue; // Not UTF-8: rewriting it could only damage it.
                const QString changed = change(yaml);
                if (changed == yaml)
                    continue;
                if (writeFile(path, bytes.left(raw.open.size()) + changed.toUtf8()
                                        + bytes.mid(raw.open.size() + raw.yaml.size())))
                    ++written;
            }
        }
        return written;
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
    d->load();
}

Project::~Project() {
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
    if (!enabled() || cleaned.isEmpty() || cleaned == m_name)
        return;
    m_name = cleaned;
    d->writeSettings();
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

void Project::setPartName(int index, const QString &name) {
    if (!d->validPart(index))
        return;
    const QString cleaned = cleanPartName(name);
    const QString old = d->parts.at(index).name;
    if (cleaned.isEmpty() || cleaned == old)
        return;
    // Taking another part's name would merge their placements for good.
    for (int i = 0; i < d->parts.size(); ++i) {
        if (i != index && sameName(d->parts.at(i).name, cleaned))
            return;
    }
    d->parts[index].name = cleaned;
    d->writeSettings();

    d->rewritePieces([&](const QString &yaml) {
        const QStringList before = Frontmatter::list(yaml, beatsKey);
        QStringList after = before;
        for (QString &entry : after) {
            const qsizetype cut = entry.indexOf(placementSeparator);
            if (cut >= 0 && sameName(entry.left(cut), old))
                entry = cleaned + entry.mid(cut);
        }
        return after == before ? yaml : Frontmatter::setList(yaml, beatsKey, after);
    });
    d->readPieces();
    d->touch();
}

void Project::setPartStructure(int index, const QString &structure) {
    const QString cleaned = structure.simplified();
    if (!d->validPart(index) || cleaned.isEmpty() || cleaned == d->parts.at(index).structure)
        return;
    d->parts[index].structure = cleaned;
    d->writeSettings();
    d->touch();
}

void Project::addPart() {
    if (!enabled())
        return;
    const QString name = numbered(QStringLiteral("New part"), [this](const QString &candidate) {
        return std::any_of(d->parts.cbegin(), d->parts.cend(), [&](const Private::Part &part) {
            return sameName(part.name, candidate);
        });
    });
    d->parts.append({name, defaultStructure});
    d->writeSettings();
    d->touch();
}

void Project::removePart(int index) {
    // The board always has a part to show.
    if (!d->validPart(index) || d->parts.size() == 1)
        return;
    d->parts.removeAt(index);
    d->writeSettings();
    d->touch();
}

void Project::setKindName(int index, const QString &name) {
    const QString cleaned = cleanName(name);
    if (!d->validKind(index) || cleaned.isEmpty() || cleaned == d->kinds.at(index).name)
        return;
    d->kinds[index].name = cleaned;
    d->writeSettings();
    d->touch();
}

void Project::setKindFolder(int index, const QString &folder) {
    const QString cleaned = folder.simplified().isEmpty() ? QString()
                                                          : QDir::cleanPath(folder.trimmed());
    if (!d->validKind(index) || cleaned.isEmpty() || cleaned.contains(QLatin1Char('\n'))
        || cleaned == d->kinds.at(index).folder)
        return;
    d->kinds[index].folder = cleaned;
    d->writeSettings();
    d->readPieces();
    d->touch();
}

void Project::addKind() {
    if (!enabled())
        return;
    const QString name = numbered(QStringLiteral("New kind"), [this](const QString &candidate) {
        return std::any_of(d->kinds.cbegin(), d->kinds.cend(), [&](const Private::Kind &kind) {
            return sameName(kind.name, candidate);
        });
    });
    d->kinds.append({name, name});
    d->writeSettings();
    d->readPieces();
    d->touch();
}

void Project::removeKind(int index) {
    if (!d->validKind(index))
        return;
    d->kinds.removeAt(index);
    d->writeSettings();
    d->readPieces();
    d->touch();
}

void Project::setChecklistName(int index, const QString &name) {
    if (!d->validChecklist(index))
        return;
    const QString cleaned = cleanName(name);
    const QString old = d->checklists.at(index).name;
    if (cleaned.isEmpty() || cleaned == old)
        return;
    // The key is where the ticks are kept, so it has to exist and be this
    // checklist's alone.
    const QString oldKey = checklistKey(old);
    const QString newKey = checklistKey(cleaned);
    if (newKey.isEmpty() || newKey == beatsKey)
        return;
    for (int i = 0; i < d->checklists.size(); ++i) {
        if (i != index && checklistKey(d->checklists.at(i).name) == newKey)
            return;
    }
    d->checklists[index].name = cleaned;
    d->writeSettings();

    if (!oldKey.isEmpty() && oldKey != newKey) {
        d->rewritePieces([&](const QString &yaml) {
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
        });
        d->readPieces();
    }
    d->touch();
}

void Project::setChecklistItems(int index, const QString &commaSeparated) {
    if (!d->validChecklist(index))
        return;
    const QStringList items = splitItems(commaSeparated);
    if (items == d->checklists.at(index).items)
        return;
    d->checklists[index].items = items;
    d->writeSettings();
    d->touch();
}

void Project::addChecklist() {
    if (!enabled())
        return;
    const QString name = numbered(QStringLiteral("New checklist"), [this](const QString &candidate) {
        const QString key = checklistKey(candidate);
        return std::any_of(d->checklists.cbegin(), d->checklists.cend(),
                           [&](const Private::Checklist &checklist) {
                               return checklistKey(checklist.name) == key;
                           });
    });
    d->checklists.append({name, {QStringLiteral("one"), QStringLiteral("two")}});
    d->writeSettings();
    d->touch();
}

void Project::removeChecklist(int index) {
    if (!d->validChecklist(index))
        return;
    d->checklists.removeAt(index);
    d->writeSettings();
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
    // A name that is still somewhere in the list was moved, not renamed.
    QList<QPair<QString, QString>> renames;
    for (int i = 0; i < before.size(); ++i) {
        if (!sameName(before.at(i), after.at(i)) && !after.at(i).trimmed().isEmpty()
            && !containsName(after, before.at(i)))
            renames.append({before.at(i).trimmed(), after.at(i).trimmed()});
    }
    QStringList partNames;
    for (const Private::Part &part : d->parts) {
        if (sameName(part.structure, structure))
            partNames.append(part.name);
    }
    if (renames.isEmpty() || partNames.isEmpty())
        return;

    const int written = d->rewritePieces([&](const QString &yaml) {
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
    });
    if (written > 0)
        refresh();
}

QString Project::structurePath(const QString &structure) {
    if (!enabled())
        return {};
    const Structure *found = d->structure(structure);
    if (!found)
        return {};
    if (!found->builtin)
        return found->path;

    for (const Builtin &builtin : builtins) {
        if (QString::fromUtf8(builtin.name) != found->name)
            continue;
        const QString folder = d->structuresPath();
        const QString path = QDir(folder).absoluteFilePath(found->name + QStringLiteral(".md"));
        if (!QDir().mkpath(folder) || !writeFile(path, QByteArray(builtin.text)))
            return {};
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
        cleaned = numbered(QStringLiteral("Untitled structure"), [&](const QString &candidate) {
            return d->structure(candidate) || QFileInfo::exists(fileFor(candidate));
        });
    } else {
        if (cleaned.endsWith(QLatin1String(".md"), Qt::CaseInsensitive))
            cleaned = cleaned.chopped(3).trimmed();
        if (cleaned.isEmpty() || cleaned.contains(QLatin1Char('/')) || cleaned.startsWith(QLatin1Char('.')))
            return {};
        // A built-in's name is free to take: the new file is then the
        // project's version of it.
        const Structure *taken = d->structure(cleaned);
        if ((taken && !taken->builtin) || QFileInfo::exists(fileFor(cleaned)))
            return {};
    }

    const QString text = QStringLiteral("# %1\n\n## First beat\nWhat belongs here.\n\n"
                                        "## Second beat\nWhat belongs here.\n").arg(cleaned);
    if (!QDir().mkpath(folder.absolutePath()) || !writeFile(fileFor(cleaned), text.toUtf8()))
        return {};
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
    QString cleaned = name.trimmed();
    if (cleaned.endsWith(QLatin1String(".md"), Qt::CaseInsensitive))
        cleaned = cleaned.chopped(3).trimmed();
    if (cleaned.isEmpty() || cleaned.contains(QLatin1Char('/')) || cleaned.startsWith(QLatin1Char('.')))
        return {};
    const QString folder = d->kindPath(kind);
    if (!QDir().mkpath(folder))
        return {};
    const QString path = QDir(folder).absoluteFilePath(cleaned + QStringLiteral(".md"));
    QFile file(path);
    // NewOnly never empties a piece that appeared since the last refresh.
    if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly))
        return {};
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
    for (const QList<Private::Piece> &ofKind : d->pieces) {
        for (const Private::Piece &piece : ofKind) {
            list.append(QVariantMap{{QStringLiteral("title"), piece.title},
                                    {QStringLiteral("words"), piece.words}});
        }
    }
    return list;
}
