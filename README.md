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

It is a fork of [Omawrite](https://github.com/omacom/omawrite), the minimal Markdown editor that ships with [Omarchy](https://omarchy.org), and it keeps what makes Omawrite good: one column of text, nothing else on screen, your files as plain Markdown. On top of that it adds the one thing a long story needs, which is a structure to hang the writing on.

## What it does

**1. Plain writing first.** The `Write` tab is Omawrite: a page, a cursor, auto-save, and `Ctrl+O` to jump to any note in your folder.

![The Write tab: a single column of text](docs/write.png)

**2. Structured writing.** Split your story into *parts* and give each part a *structure*: Hero's Journey, Story Circle, Save the Cat, Kishōtenketsu, Three Acts, Narrative Legos, or one you write yourself. The structure shows as a thin strip of segments above the text. The piece you are writing stands taller on its beat. Point at the strip and it names the part, the structure, the beat and the pieces already there; press `move … here` to place the piece.

**3. The same for every kind of piece.** Quests, letters found in the world, chapters, scenes: each kind gets its own tab and its own folder. You decide the kinds.

**4. Checklists under the title.** Things you want to keep an eye on in every piece, such as which senses a scene uses or which ending a quest pushes towards. They are toggles that only show when you point at the title.

**5. A dashboard that builds itself.** How many pieces sit on each beat, how often each checklist item is ticked, how many words each piece has. One number and one chart per panel.

![The dashboard: pieces per beat, checklist counts, words per piece](docs/dashboard.png)

**6. Settings you type in place.** Parts, kinds of piece, checklists, font, size and the colour of the strip, all on one page that looks like a note.

![The settings page](docs/settings.png)

## Your files stay yours

Scaletta has no database and no project file format. Everything is Markdown in a folder you choose, so the same folder still works in Obsidian, in git, or in any editor.

| What | Where it lives |
| --- | --- |
| Project settings | `Scaletta.md` in the project folder |
| A structure | `Structures/<Name>.md`, one `##` heading per beat, the text under it says what belongs there |
| A piece | any `.md` file in the folder of its kind |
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

A placement is stored as `Part / Beat name`, so swapping a part's structure never loses anything: pieces that do not match a beat of the new structure wait in the dashed *Unplaced* bin, and come back if you switch back. Renaming a beat, a part or a checklist updates the pieces that use it.

## Built-in structures

| Structure | Beats |
| --- | --- |
| Hero's Journey | 12 |
| Story Circle | 8 |
| Save the Cat | 15 |
| Kishōtenketsu | 4 |
| Three acts | 3 |
| Narrative Legos | 6 |

Structures are there to consult, never to fill in for you. Press the beat's name under the strip to read what belongs on it.

*Narrative Legos* is not a timeline but a set of bricks, after Ken Levine's GDC 2014 talk: stars, their passions, the deeds that feed or starve them, the friction between stars, a star's regard for the player, and the payoff. The brick names past "star" and "passion" are this app's own shorthand for the talk's ideas.

To make your own, press a structure's name, type a name at the bottom of the list and press `Enter`. Press `edit` on any structure, built-in ones included, to change it; your copy is saved in the project's `Structures` folder.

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
2. **What shape does the story have?** Pick one structure to start with. A story in several parts, each with its own structure, is set in Settings.
3. **Anything to watch in every piece?** Optional checklists, such as the senses a piece speaks to.

Then open a tab, point at the strip, and press `+` on a beat to start a piece there, or `move … here` to place the piece you have open. A line under the strip says so until the first piece is placed.

The guide is always in **Settings**, next to the folder's name.

## Shortcuts

Everything from Omawrite, plus:

| Key | What |
| --- | --- |
| `Alt+1` … `Alt+9` | Go to a view: Write, each kind of piece, Dashboard, Settings |
| `Escape` | Leave the dashboard or the settings |
| `Ctrl+O` | Find a note in the project folder |
| `Ctrl+T` | New note in a tab |
| `Ctrl+=` / `Ctrl+-` | Text size |
| `F1` | All shortcuts |

## Build and test

```sh
./bin/test          # builds, then runs the three test suites offscreen
./build/scaletta    # run the local build
```

English and Italian are complete. Other languages use Omawrite's translations for what the two apps share and English for the rest; the texts live in `src/i18n/`, one JSON file per language.

## Credits and licence

Scaletta is built on [Omawrite](https://github.com/omacom/omawrite) by David Heinemeier Hansson and its contributors, and stays under the same MIT licence. IBM Plex Mono is bundled under the SIL Open Font License 1.1 (`fonts/OFL.txt`), copyright IBM Corp.
