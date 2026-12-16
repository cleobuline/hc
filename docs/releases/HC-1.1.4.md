## HC-1.1.4 — Films in the card

### Installing

This release is signed and notarised, like 1.1.3. Open the DMG, drag `HC.app`
into Applications, and open it. The latest DMG is always at
<https://github.com/cleobuline/hc/releases/latest/download/HC.dmg>.

---

**A card can now play a film.** A button of style **player** shows a video
inside the card, in the Mac app and in [HC-Web](https://hc-web.labynet.fr),
with the words of LiveCode's player object. It takes its place among the
other layers like any part: paint a card over a background player, erase a
hole in the paint, and the film plays through the hole. HC-Web also learns to
open a stack dropped on the page, and to draw icons; and every message HC
shows is now in English.

### At a glance

| | 1.1.3 | 1.1.4 |
| -- | -- | -- |
| Video | none | `player` buttons, in the Mac app and HC-Web |
| Error messages | some still in French | all in English |
| Name of a stack renamed in the Finder | its old name, from inside the file | its file's name, as in HyperCard |
| Script editor on a French or German Mac | `"` could turn into `«` or `„` | straight quotes stay straight |
| Undo after a script that paints | one copy of the card per stroke | one copy per script |
| HC-Web: opening a stack | File ▸ Open Stack | also by dropping the file on the page |
| HC-Web: button icons | a number to type | the Icons panel, to choose and draw |

---

### 1. The player: a film inside the card

A new extension, the ninth, after the polygon buttons, `the keysDown`, field
colours, the XCMDs, `click twice at`, `the randomSeed`, the handles of a
floating selection and sound files. Nothing changes for HyperCard's stacks:
the words below exist only where HyperCard had nothing.

Choose the style **player** in **Button Info**, then name the video file,
and tick **Show Controller** and **Looping** if you want them. Or by script,
with the vocabulary of LiveCode:

    set the filename of player "fire" to "fire.mp4"
    set the looping of player "fire" to true
    set the showController of player "fire" to false
    start player "fire"
    put the duration of player "fire" into total
    set the currentTime of player "fire" to 0
    stop player "fire"

A player is a button, so `player 1`, `player id 12` and `the contents` work
too, and `player` stays an ordinary variable name in your scripts.

**Where films live.** Next to the stack, in a folder called **videos**. A
sub-folder is named in the file name (`"westerns/Rio Bravo.mp4"`). The Mac
app also takes a file next to the stack, or a full path. In HC-Web, films sit
in the `videos` folder of the site. The Mac app plays what AVFoundation
reads (`.mov`, `.mp4`, `.m4v`…); HC-Web plays what the browser reads.

**Layers.** A player sits in the stacking order like any button. On the Mac,
where a video is a separate view, a mask hides it wherever the card's paint
or a later part covers it, and follows the eraser as you paint.

At the Browse tool, the film takes your clicks (play, pause, the controller);
at the other tools, a click selects the player to edit it.

Not done: QuickTime Tools' `Movie` XCMD, which opened a film in a separate
window. Old films in QuickTime formats of the 1990s may not play on a modern
Mac.

### 2. HC-Web

- **Drop a stack on the page** to open it: HC's own stacks, HyperCard's, and
  MacBinary files, with or without an extension.
- **The Icons panel**, as in the Mac app: **Icon…** in Button Info opens the
  catalogue of the stack and of HyperCard, with fat bits, colour, New,
  Duplicate, Erase, Delete, Rotate and Paste.
- **The Home has ten stacks**, among them a fireplace that burns on a film,
  and 3D surfaces now drawn as shaded facets.
- **Touch screens**: `the mouse is down` sees a finger, anywhere on the page,
  and the tap that starts a script no longer stops it at once. The on-screen
  keyboard gains an **⌥** key.
- `the rect of card window` gives where the card really is on the page, and
  `type numtochar(8)` clears a paint selection, as on the Mac.

### 3. Fixes in the Mac app and the kernel

- **A stack takes its file's name** when it opens, as in HyperCard: renamed
  in the Finder, it no longer comes back under its old name.
- **The script editor keeps straight quotes.** macOS's smart quotes turned
  `put "hello"` into `put « hello »` on a French Mac, and `„hello“` on a
  German one — reported by Jörg Kantel, typing the Hello World of his 1996
  HyperCard tutorial. Dashes and text replacements are off too.
- **Painting by script keeps one undo copy**, not one per stroke. A script
  that paints a thousand facets copied the whole card a thousand times;
  **Undo** now removes all of a script's painting at once.
- **All error messages are in English**, the kernel's last French ones
  included. They follow HyperCard's tone, not always its exact words.

---

### Test status

- C kernel: **347 checks, all green**, including under AddressSanitizer,
  UndefinedBehaviorSanitizer and LeakSanitizer. New: `player` (the player's
  words, its hooks, saving and reading it back) and `nomfichier` (a stack's
  name from its file).
- **Zero warnings**: gcc at three optimisation levels, *and* clang with
  Xcode's warning families. **Zero** static-analyser warnings. The Cocoa
  application builds on macOS in continuous integration.
- Stack fuzzing: **no reports on 80,000 damaged stacks** (60,000 in HC's
  format, 20,000 in Apple's), after the canary check caught its three
  planted faults.
- The player was tried by the author in the Mac app and in HC-Web, in
  Firefox, Safari, Chrome and Opera.

### Not measured yet

- The speed of painting by script in the Mac app since the undo change.
- Opening real HyperCard stacks in HC-Web was tried on a few stacks only.
- Everything listed in 1.1.3 under "Not measured yet".

### Known, and not fixed here

- In Brave, with its Shields up, a film started by script does not play:
  Brave blocks videos that start on their own. Lowering the Shields for the
  site lets it play.
- HC-Web needs a recent browser; SeaMonkey stays on "Loading HC…".
- Everything listed in 1.1.2 under "Known, and not fixed here".

### Changes in this release

- [#294](https://github.com/cleobuline/hc/pull/294): straight quotes in the script editor
- [#295](https://github.com/cleobuline/hc/pull/295) and this release: error messages in English
- [#296](https://github.com/cleobuline/hc/pull/296): HC-Web's Icons panel
- [#297](https://github.com/cleobuline/hc/pull/297): a stack takes its file's name
- [#298](https://github.com/cleobuline/hc/pull/298): one undo copy per painting script
- [#299](https://github.com/cleobuline/hc/pull/299): HC-Web on touch screens, ⌥, the card window, the eraser
- [#301](https://github.com/cleobuline/hc/pull/301): dropping a stack on HC-Web
- [#302](https://github.com/cleobuline/hc/pull/302) to [#304](https://github.com/cleobuline/hc/pull/304): the player, in HC-Web and the Mac app
- [#305](https://github.com/cleobuline/hc/pull/305): the fireplace on HC-Web's Home
