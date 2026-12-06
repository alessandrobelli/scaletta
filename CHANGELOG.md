# Changelog

What changed in Scaletta, newest first. Scaletta has no numbered release yet, so the changes are grouped by date.

## 2026-12-06

The work of a review of three things: that nothing you wrote can be lost or altered, that the app stays quick in a large project, and that every page can be used without surprises. With it come keys for working on a piece without the pointer.

### Your files are handled with more care

- `Scaletta.md` keeps every line that is not one of its three lists (parts, pieces, checklists). Notes, headings and comments you add to it are no longer dropped when a setting changes.
- Nothing is rewritten when a file could not be read or written. A rename across many pieces is planned first and only started if it can reach every piece; the status line names a file that could not be updated.
- A piece keeps its byte-order mark and its Windows line endings when it is saved.
- Frontmatter in a form that cannot be changed safely (a list that holds another list or a comment, for example) is left exactly as it is, and the status line says so, instead of being rewritten.
- Renaming a beat in a structure note is followed in the pieces only when it is unmistakably one rename. A beat rename interrupted by a crash or a power cut is finished at the next start.
- A rename made in Settings no longer collides with unsaved words in the piece you have open.
- A kind's folder cannot point outside the project. Pipes, devices and files over 16 MiB in a kind's folder are skipped.
- A new piece cannot take a name that differs from an existing one only in capitals, and a piece name is one line.

### Changed

- `Ctrl+O` lists the notes of the story: the pieces of each kind, the structures, and the notes directly in the project folder. In a folder with no kinds it lists every note, as before.
- The row under the strip gives the room to the pieces of the beat. `+` now sits right after the beat's name, long names are cut with an ellipsis, `‹` and `›` page through a beat with many pieces, and in a narrow window the part's and the structure's names step aside.
- With many kinds of piece, or long names, the tabs scroll and Dashboard and Settings stay in view. With more than nine views, `Alt+8` and `Alt+9` go to Dashboard and Settings.
- A new structure is given to the part at once when the part has nothing placed. A structure cannot take the name of one that already exists, built-in ones included: press `edit` beside it instead.
- Changes made outside the app show when the window gets the focus again, not only when a page is opened.
- Respelling one item of a checklist takes its ticks along in every piece.
- The built-in structures say what each beat is for in Italian as well. Their names and beat names stay the same in every language, because placements are stored by name.
- New parts, kinds, checklists and structures get their first name in the app's language.

### Added

- Keys for working on a piece without the pointer, on a kind's tab: `Alt+←` and `Alt+→` move it one beat back or forward along the strip (past the last beat it is off the structure), `Alt+↑` and `Alt+↓` go to the previous or next piece, `Alt+N` starts a new piece on the same beat, `Alt+C` goes to the checklists (arrows walk them, `Space` ticks, `Escape` returns to the text), `Alt+S` opens the list of structures and `Alt+F` shows or hides the fields.
- A *Shortcuts* section in Settings where each of those keys is changed by pressing the new one, removed with `Backspace`, or put back with `reset`. A key you write with, a key that belongs to the text, a key the app already uses or one another action has is refused, and the reason shows in red under that action. A key a desktop tends to keep for itself, such as anything with Super, is accepted with a note that it may never reach the app.
- `F1` lists these keys as they are set.
- The words on the settings, guide and dashboard pages can be reached with `Tab` and pressed with `Enter` or `Space`.
- In the list of structures, the name field has the keyboard as soon as the list opens, `↓` and `↑` walk the structures and `Enter` chooses.
- A page taller than the window says `↓ more below`, and pressing it pages down.
- The dashboard says why when a structure has no beats to place pieces on.

### Fixed

- Keys typed on the dashboard, the settings, the guide or an empty kind tab no longer reach a document that is not on screen.
- Settings fields: `Escape` undoes what was typed, `Tab` moves on, clicking the next field keeps the keyboard, text typed in one field survives `+` and `×`, and a refused name springs back with the reason in the status line.
- Strip: `Escape` and a refused name give the keyboard back to the text. A new piece goes on the beat whose `+` was pressed, also with `fields` on.
- `edit` in the list of structures only opens the note; it no longer also chooses the structure.
- A note whose folder becomes a kind is shown as a piece without reopening it. Opening a note from another page shows it.
- Removing a kind no longer leaves a tab on nothing. Removing a part above the one shown keeps you on the part you were looking at.
- Two kinds set to one folder by hand in `Scaletta.md` no longer count the pieces twice. Settings refuse a folder another kind already reads.
- The guide on a story that is already set up: unticking and ticking a folder keeps the tab's own name, the structure answer sets the part you were on, the starter checklists are recognised in any language, and a double press counts once.
- The status line no longer runs under the word count.
- Italian: three file-chooser texts and the guide's starter kinds were missing.

### Faster

- A hidden page no longer recomputes on every save. In a project of 3,000 pieces a save went from about 78 ms to 26 ms of project work.
- Pieces are read again only when their size or time changed, and their words are counted only when the dashboard asks.
- The pieces of a large folder are read in the background at start, so the window is there first.
- A rename that touches many pieces writes them as one job with one wait for the disk. Renaming a part across 1,000 pieces went from 2 to 5 seconds to about 0.2 seconds on the test machine.
- The note list for `Ctrl+O` is built when it is first asked for, not at start.

### Tests

- Two new suites, `project_safety_tests` and `piece_safety_tests`, hold the review's cases. `./bin/test` now runs five suites.
- The tests never reach the desktop's file chooser: CMake points them at no session bus.
- A test holds the window's own shortcuts against the list of keys that cannot be given to an action, so a shortcut added to `Main.qml` and not to that list fails.

## 2026-12-05

First public version: Omawrite with a structure to hang a story on.

- Parts, each with a structure, shown as a strip above the text.
- Kinds of piece, each with its own tab and folder.
- Checklists under a piece's title.
- A dashboard of pieces per beat, ticks per checklist item and words per piece.
- Six built-in structures: Hero's Journey, Story Circle, Save the Cat, Kishōtenketsu, Three acts, Narrative Legos.
- A first-run guide that sets up a story in three answers.
- English and Italian.
