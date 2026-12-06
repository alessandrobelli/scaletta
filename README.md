<p align="center">
  <img src="pkgbuild/scaletta.svg" width="96" alt="Scaletta: a small staircase of four steps">
</p>

<h1 align="center">Scaletta</h1>

<p align="center">
  A quiet Markdown writing app that knows where each piece of your story sits.<br>
  For game writers, novelists and anyone who outlines: quests, chapters, scenes, notes.
</p>

![A quest open in Scaletta, with the story structure as one thin strip above the text](docs/strip.png)

*Scaletta* is the Italian word for a story outline, and for a small staircase.

It is built on [Omawrite](https://github.com/omacom/omawrite), the minimal Markdown editor that ships with [Omarchy](https://omarchy.org), and it keeps what makes Omawrite good: one column of text, nothing else on screen, your files as plain Markdown. On top of that it adds the one thing a long story needs, which is a structure to hang the writing on.

## What it does

**1. Plain writing first.** The `Write` tab is Omawrite: a page, a cursor, auto-save, and `Ctrl+O` to jump to a note. In a plain notes folder that is any note in it; once the folder is a story, it is the story's notes.

![The Write tab: a single column of text](docs/write.png)

**2. Structured writing.** Split your story into *parts* and give each part a *structure*: Hero's Journey, Story Circle, Save the Cat, Kishōtenketsu, Three acts, Narrative Legos, or one you write yourself. The structure shows as a thin strip of segments above the text. The piece you are writing stands taller on its beat. Point at the strip and it names the part, the structure, the beat and the pieces already there; press `move … here` to place the piece, or `+` to start a new one on that beat. When a beat holds more pieces than fit, `‹` and `›` page through them.

**3. The same for every kind of piece.** Quests, letters found in the world, chapters, scenes: each kind gets its own tab and its own folder. You decide the kinds, and how many: when the tabs no longer fit the window they scroll, and Dashboard and Settings stay in view.

**4. Checklists under the title.** Things you want to keep an eye on in every piece, such as which senses a scene uses or which ending a quest pushes towards. They are toggles that only show when you point at the title or press `Alt+C`; away from it, the ticked ones stay as faint words.

**5. A dashboard that builds itself.** How many pieces sit on each beat, how often each checklist item is ticked, how many words each piece has. One number and one chart per panel.

![The dashboard: pieces per beat, checklist counts, words per piece](docs/dashboard.png)

**6. Settings you type in place.** Parts, kinds of piece, checklists, font, size, the colour of the strip and the keys for working on a piece, all on one page that looks like a note.

![The settings page](docs/settings.png)

## Your files stay yours

Scaletta has no database and no project file format. Everything is Markdown in a folder you choose, so the same folder still works in Obsidian, in git, or in any editor.

| What | Where it lives |
| --- | --- |
| Project settings | `Scaletta.md` in the project folder |
| A structure | `Structures/<Name>.md`, one `##` heading per beat, the text under it says what belongs there |
| A piece | any `.md` file directly in the folder of its kind; subfolders, files starting with `_` and index notes are left out |
| Where a piece sits, what is ticked | the piece's own frontmatter |

```markdown
---
status: draft
beats:
  - Act one / Call
senses:
  - sound
ending:
  - Leave
---
Someone knocks at the door that only opens at low tide.
```

While you write a piece, its frontmatter is kept out of sight. Scaletta only ever rewrites the lines of the key it sets; every other line of your frontmatter, and all of your text, is saved back byte for byte. Press `fields` next to the title to see and edit the frontmatter as text.

The same care goes for the rest. `Scaletta.md` keeps every line of yours that is not one of its three lists. A file's byte-order mark and Windows line endings are kept. Frontmatter written in a form Scaletta cannot change safely is left as it is, and the status line says so. Nothing is rewritten when a file could not be read. Changes made outside, in another editor or by git, show when you come back to the window.

A placement is stored as `Part / Beat name`, so swapping a part's structure never loses anything: pieces that do not match a beat of the new structure wait in the dashed *Unplaced* bin, and come back if you switch back. Renaming a beat, a part or a checklist updates the pieces that use it, and so does respelling one item of a checklist.

## Built-in structures

| Structure | Beats |
| --- | --- |
| Hero's Journey | 12 |
| Story Circle | 8 |
| Save the Cat | 15 |
| Kishōtenketsu | 4 |
| Three acts | 3 |
| Narrative Legos | 6 |

Structures are there to consult, never to fill in for you. Press the beat's name under the strip to read what belongs on it. The names of the built-in structures and of their beats are the same in every language, because a placement is stored by name; what each beat is for is translated.

*Narrative Legos* is not a timeline but a set of bricks, after Ken Levine's GDC 2014 talk: stars, their passions, the deeds that feed or starve them, the friction between stars, a star's regard for the player, and the payoff. The brick names past "star" and "passion" are this app's own shorthand for the talk's ideas.

To make your own, press a structure's name, type a new name and press `Enter`: the note opens with two beats to write over. A part with nothing placed yet takes the new structure at once; otherwise you choose it for the part when its beats are written. In the same list `↓` and `↑` walk the structures and `Enter` chooses. Press `edit` on any structure, built-in ones included, to change it; your copy is saved in the project's `Structures` folder.

## Install

Scaletta installs beside Omawrite and keeps its own settings, so you can have both.

```sh
git clone https://github.com/alessandrobelli/scaletta
cd scaletta
./bin/install
```

This builds the app and installs it for your user under `~/.local`, with no `sudo`. `./bin/install --uninstall` removes it again.

Requirements: Qt 6 (`qt6-base`, `qt6-declarative`), `xdg-desktop-portal` with a portal backend, and to build: a C++17 compiler, `cmake` and `make`. It is made for Omarchy and follows its theme and language.

## Getting started

The first time Scaletta opens it shows a short guide: just write, or set up a story.

![The guide: choose your pieces, a structure, and what to watch](docs/guide.png)

To set up a story, choose its folder. It can be new or already full of notes. The guide then asks three things, and each answer is a press:

1. **What are your pieces?** It lists the folders that already hold notes, so an existing project is set up by ticking, not typing. Each ticked folder becomes a tab.
2. **What shape does the story have?** Pick one structure to start with. A story in several parts, each with its own structure, is set in Settings; opened again on such a story, the guide sets the part you were on.
3. **Anything to watch in every piece?** Optional checklists, such as the senses a piece speaks to.

Then open a tab, point at the strip, and press `+` on a beat to start a piece there, or `move … here` to place the piece you have open. A line under the strip says so until the first piece is placed.

The guide is always in **Settings**, next to the folder's name.

## Shortcuts

Everything from Omawrite, plus:

| Key | What |
| --- | --- |
| `Alt+1` … `Alt+9` | Go to a view: Write, each kind of piece, Dashboard, Settings. With more than nine views, `Alt+8` and `Alt+9` are Dashboard and Settings |
| `Escape` | Back to the text from the dashboard, the settings or the guide; in a settings field, undo what was typed |
| `Tab`, then `Enter` | Reach and press the words on the settings, guide and dashboard pages |
| `Alt+←` / `Alt+→` | Move the open piece one beat back or forward along the strip; past the last beat it is off the structure. The words under the strip show for a moment, to say where it is now |
| `Alt+↑` / `Alt+↓` | Previous or next piece of the kind |
| `Alt+N` | New piece on the open piece's beat: type its name, then `Enter` |
| `Alt+C` | Go to the checklists: arrows walk them, `Space` ticks, `Escape` goes back to the text |
| `Alt+S` | Choose the part's structure |
| `Alt+F` | Show or hide the piece's fields |
| `Ctrl+O` | Find a note of the project: its pieces, its structures and the notes directly in its folder |
| `Ctrl+T` | New note in a tab |
| `Ctrl+=` / `Ctrl+-` | Text size |
| `F1` | All shortcuts |

The eight `Alt` keys with arrows and letters act on a kind's tab, where the strip is, and are yours to change. **Settings** has a *Shortcuts* section: press an action's keys, then the new ones. `Backspace` leaves an action without keys, and `reset` gives it back the ones it came with.

Some keys are refused, and the reason shows in red under that action: a key you write with (a letter, a digit, an arrow on its own), a key that belongs to the text (copy, paste, moving by word), a key the app already uses, and a key another action has. A key a desktop tends to keep for itself, such as anything with Super, is accepted with a note that it may never reach the app.

## Build and test

```sh
./bin/test          # builds, then runs the five test suites offscreen
./build/scaletta    # run the local build
```

What changed and when is in [CHANGELOG.md](CHANGELOG.md).

English and Italian are complete. Other languages use Omawrite's translations for what the two apps share and English for the rest; the texts live in `src/i18n/`, one JSON file per language.

## Credits and licence

Scaletta is built on [Omawrite](https://github.com/omacom/omawrite) by David Heinemeier Hansson and its contributors, and stays under the same MIT licence. IBM Plex Mono is bundled under the SIL Open Font License 1.1 (`fonts/OFL.txt`), copyright IBM Corp.
