## HC-1.1.4 — Films in the card, and smooth curves

### Installing

This release is signed and notarised, like 1.1.3. Open the DMG, drag `HC.app`
into Applications, and open it. The latest DMG is always at
<https://github.com/cleobuline/hc/releases/latest/download/HC.dmg>.

*Updated on 31 December. The DMG is still build 7: if you downloaded 1.1.4
before that day, download it again to get stack palettes, a `beep` that beeps,
a much faster `sort`, and drums that keep time in MiniDrum. Not sure which one
you have? Tap the Kick in `MiniDrum.stack`: the right one says "doom", not
"da-doom".*

---

**A card can now play a film.** A button of style **player** shows a video
inside the card, in the Mac app and in [HC-Web](https://hc-web.labynet.fr),
with the words of LiveCode's player object. It takes its place among the
other layers like any part: paint a card over a background player, erase a
hole in the paint, and the film plays through the hole.

**Cards of any size.** New Stack offers a list of formats, from the classic
HyperCard card to postcards, greeting cards and flyers. The window can now be
resized without touching the card, and the **Scroll** palette moves around a
card larger than its window.

**Sliders.** A button of style **slider** has a thumb you drag, lying down or
standing up, and tells its script the value as it moves. The style
**rotator** is the same control as a round knob. And `play wave` plays a
sound your script computes: HC has a pocket synthesizer, a drum machine, and
ten lessons to learn how they work.

**The paint tools grow up.** The polygon tool can draw a smooth curve through
the points you click, lines can be antialiased, and a colour picture can be
flattened into a few plain colours. HC-Web also learns to open a stack dropped
on the page, to draw icons and to undo; and every message HC shows is now in
English.

### At a glance

| | 1.1.3 | 1.1.4 |
| -- | -- | -- |
| Video | none | `player` buttons, in the Mac app and HC-Web |
| New Stack | a name | a name and a card size: postcards, greeting cards, flyers, A4, US Letter, or your own |
| Sliders and knobs | none | `slider` buttons, horizontal or vertical, and `rotator` buttons, in the Mac app and HC-Web |
| `play` | sounds and melodies | also a wave computed by a script: `play wave` |
| Stack window | fixed, the size of the card | resizable, with the Scroll palette to move around the card |
| Polygon tool | straight sides | also smooth curves: Options ▸ Smooth Polygon |
| Painted lines | hard pixels | hard pixels, or smooth: Options ▸ Antialiasing |
| Colour pictures | Dither Selection | also Paint ▸ Flatten Colors…, 2 to 32 colours |
| Pencil | uneven above one pixel | exact, 1 to 8 pixels, following the line size |
| `set the right of` a button | stretched it | moves it, as in HyperCard |
| Error messages | some still in French | all in English |
| Name of a stack renamed in the Finder | its old name, from inside the file | its file's name, as in HyperCard |
| Script editor on a French or German Mac | `"` could turn into `«` or `„` | straight quotes stay straight |
| Undo after a script that paints | one copy of the card per stroke | one copy per script |
| HC-Web: opening a stack | File ▸ Open Stack | also by dropping the file on the page |
| HC-Web: button icons | a number to type | the Icons panel, to choose and draw |
| HC-Web: Undo | none | ⌘Z, for paint and for text |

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

### 2. Card sizes, the window, and the Scroll palette

**New Stack** asks for a card size, in the Mac app and in HC-Web: the classic
512 × 342 by default, postcards, greeting cards, flyers, A4 and US Letter, or
any width and height. **Landscape** turns the card on its side, and the window
gives the size on paper: 72 pixels make an inch. `print card` prints a card at
that size when it fits on the page, and shrinks it when it does not.

**The window can be resized**, in the Mac app. Only the window changes: the
card and its painting keep their size. A window larger than the card shows
grey around it, and the green button shows the whole card again.

**Go ▸ Scroll** opens the Scroll palette, as in HyperCard. The palette is the
whole card, and the rectangle in it is the part you see: drag it to move
around. Two fingers on the trackpad work too, and the card scrolls by itself
when a paint tool reaches the edge. A card larger than the screen opens in a
window that fits the screen. `show scroll window` and `hide scroll window`,
which HC accepted without showing anything, now work.

### 3. Sliders, rotators, and a pocket synthesizer

A button of style **slider**, in the Mac app and in HC-Web. Wider than tall,
it lies down; taller than wide, it stands up, with the highest value at the
top. Its settings are lines in **Contents…**, in Button Info:

    start 20
    end 2000
    step 10

A fourth line, `scale octaves`, spaces the values the way the ear hears
frequencies. By script, with the vocabulary of LiveCode:

    on scrollbarDrag v
      put v into card field "Hz"
    end scrollbarDrag

    set the thumbPosition of button "Pitch" to 440

`scrollbarDrag` arrives each time the value changes under the mouse, and
`mouseUp` when you let go, wherever the mouse is. The Fore, Back and Hilite
colours paint the lines, the thumb, and the part of the track already
travelled.

The style **rotator** is the same control as a round knob: the same Contents,
the same `thumbPosition`, the same `scrollbarDrag`. Drag up or to the right to
turn it up, down or to the left to turn it down; hold **Shift** for a finer
move.

**`play wave`** plays a wave your script computes. Give it a list of numbers
from -100 to 100, and how many times per second to read it:

    play wave "0,50,0,-50" at 440
    play stop

The list can hold up to 4096 numbers, in a variable or a field, separated by
commas, spaces or returns. The wave plays until `play stop`, ⌘-. or another
stack comes forward. Play another wave while it sounds and it changes without
a break or a click, so a rotator can shape the sound as you turn it. Two
optional times, in milliseconds, shape each note: how long it takes to rise,
and how long it rings after `play stop`, while the next note may already play:

    play wave x at 220 attack 5 decay 3000

Three stacks are made this way, with no sound file at all:

- **`MinSynth.stack`**, a pocket synthesizer: seven rotators, three sliders,
  four waveforms, six ready sounds, a harpsichord among them, and a two-octave
  keyboard you play with the mouse, a finger or the computer's keys. Two arrows
  move it up and down by octaves. What you see on its screen is what you hear.
  The **Bach** button plays the Prelude in C, and you can turn every knob while
  it plays.
- **`MiniDrum.stack`**, a drum machine: ten pads, sixteen steps, tempo, swing,
  and a few rhythms to start from.
- **`SoundLessons.stack`**, ten cards in English and in French, for beginners
  and children: what a wave is, what makes a sound high, soft, bright or
  metallic. Each card has a short script to change and to listen to.

All three are in the DMG. MinSynth and MiniDrum also play on
[HC-Web](https://hc-web.labynet.fr).

`play "wave"` still plays a sound named wave, as in HyperCard.

### 4. The paint tools

All of this works in the Mac app and in HC-Web. The three commands are new
extensions; both check marks are off when HC starts, so painting stays as
HyperCard does it until you ask otherwise.

**Smooth Polygon**, in the Options menu. The polygon tool draws a curve that
passes through every point you click. Hold **Shift** on a click to make a
sharp corner there. Finish on the first point and the shape closes without a
seam. With **Filled** on, it fills. By script:

    set the polySmooth to true
    choose polygon tool
    click at 100,200
    click at 160,120
    click at 220,200 with shiftKey
    click twice at 100,200

`Chameau.stack`, in the DMG, draws a camel this way, in one click.

**Antialiasing**, in the Options menu, or `set the antialiasing to true`:
lines, shapes and the round brushes get smooth edges.

**Flatten Colors…**, in the Paint menu next to Dither Selection, turns a
colour picture into plain areas of 2 to 32 colours. A window shows the result
as you choose, and stray dots are cleaned away.

**The pencil** draws exact squares of 1 to 8 pixels, following the line size.
By script it always draws one pixel, as in HyperCard. The line size is now 1
when HC starts.

### 5. HC-Web

- **Drop a stack on the page** to open it: HC's own stacks, HyperCard's, and
  MacBinary files, with or without an extension.
- **The Icons panel**, as in the Mac app: **Icon…** in Button Info opens the
  catalogue of the stack and of HyperCard, with fat bits, colour, New,
  Duplicate, Erase, Delete, Rotate and Paste.
- **On a phone or a tablet**, a button whose script has a `mouseDown` handler
  answers as soon as the finger touches it, not when it lifts.
- **Undo**: ⌘Z takes back the last painting, or the last typing in a field.
- **More of the Mac app**: FatBits with its grid, Grid, New Background, the
  Brushes palette, Draw Multiple, Keep and Revert, `the cursor`, `flash`,
  `start using`, visual effects, `ask file` and `answer file`.
- **A second Home card** holds the help and the references. The first one gains
  games, a fireplace that burns on a film, a music keyboard, and 3D surfaces
  drawn as shaded facets.
- **Painting is much faster**, in Firefox, Chrome, Safari and Brave.
- **`speak` uses the system's voice**, instead of whichever one the browser
  listed first.
- **Touch screens**: `the mouse is down` sees a finger, anywhere on the page,
  and the tap that starts a script no longer stops it at once. The on-screen
  keyboard gains an **⌥** key.
- **`edit script of`** opens the page's script editor.
- `the rect of card window` gives where the card really is on the page, and
  `type numtochar(8)` clears a paint selection, as on the Mac.

### 6. Fixes in the Mac app and the kernel

- **A stack takes its file's name** when it opens, as in HyperCard: renamed
  in the Finder, it no longer comes back under its old name.
- **The script editor keeps straight quotes.** macOS's smart quotes turned
  `put "hello"` into `put « hello »` on a French Mac, and `„hello“` on a
  German one — reported by Jörg Kantel, typing the Hello World of his 1996
  HyperCard tutorial. Dashes and text replacements are off too.
- **Painting by script keeps one undo copy**, not one per stroke. A script
  that paints a thousand facets copied the whole card a thousand times;
  **Undo** now removes all of a script's painting at once.
- **Setting an edge or a corner moves the object**, and setting its width or
  height keeps its centre, as measured in HyperCard. HC used to stretch it.
  Apple's HyperTalk Reference and HyperCard Help rely on this.
- **`beep` beeps.** It was understood, but silent. It now plays the Mac's alert
  sound, and `beep 3` plays it three times; the script does not wait, as
  measured in HyperCard. HC-Web has a small beep of its own.
- **Computed drums sound as one.** In MiniDrum, HC could redraw the window
  between two waves of the same drum, and worked every wave out again at each
  stroke: beats came doubled, or late. HC-Web had the same trouble, less often.
- **Two melodies in a row play one after the other**, as in HyperCard; HC
  played them on top of each other.
- **⌘Z brings back text deleted in a field**, and **Select All** switches to
  the Select tool, so Cut, Copy and Clear work at once.
- **`exit to HyperCard` stops the whole script**, the handlers that called it
  included, as measured in HyperCard. HC used to stop only the current handler.
- **`the mouseClick` no longer counts a `click at` made by a script**, so
  stacks that let you click to cancel a drawing, like Graph Maker, no longer
  cancel themselves.
- **Outline text is white inside**, so it can be read on black.
- **Sorting long lists is much faster.** `sort lines of` took about two seconds
  on 8,000 lines, and four times longer each time the list doubled; it now takes
  a few hundredths of a second. The order is the same.
- **Stack palettes work.** `palette "Name"` opens the small color window a
  HyperCard stack kept in its PLTE and PICT resources, when the stack is opened
  from a MacBinary (`.bin`) file. HC keeps the palette when it saves the stack.
  Also in HC-Web.
- **File ▸ Load Demos…** opens a page of stacks to download, instead of a single
  disk image.
- **The parser accepts more of HyperTalk**: dotted notes without quotes
  (`play harpsichord cw. eq`), `unlock screen with zoom in`, `scroll window`, and `set the style of
  field 1 to transparent` without quotes.
- **A system message that nobody handles passes silently**, as in HyperCard:
  `send "openCard" to this card` no longer stops a script.
- **No more false "ID already taken"** when a stack opened after another one
  whose numbers ended just below its own.
- **`word 2 to 99`** stops at the last word.
- **About HC** credits TheJimmyJames, author of the popup button code, along
  with mkculp and Yamael.
- **All error messages are in English**, the kernel's last French ones
  included. They follow HyperCard's tone, not always its exact words.

---

### Test status

- C kernel: **361 checks, all green**, including under AddressSanitizer,
  UndefinedBehaviorSanitizer and LeakSanitizer. New: `player` (the player's
  words, its hooks, saving and reading it back), `nomfichier` (a stack's
  name from its file), `beep`, `geometrie` (edges, corners
  and sizes), `slider` (sliders and rotators), `onde` and `ondeson` (the words
  of `play wave`, and the sound itself: pitch, clicks, envelope).
- HC-Web now has its own tests, real clicks and keys in a browser, run before
  every update of the site.
- **Zero warnings**: gcc at three optimisation levels, *and* clang with
  Xcode's warning families. **Zero** static-analyser warnings. The Cocoa
  application builds on macOS in continuous integration.
- Stack fuzzing: **no reports on 80,000 damaged files** (40,000 stacks in HC's
  format, 20,000 in Apple's, 20,000 palettes), after the canary check caught its
  three planted faults.
- The player was tried by the author in the Mac app and in HC-Web, in
  Firefox, Safari, Chrome and Opera; Smooth Polygon, in both as well. The pocket
  synthesizer was played in the Mac app, in HC-Web and on an Android phone, and
  Graph Maker draws in the Mac app.
- No memory leak: thousands of notes, knobs and redraws leave the memory of the
  kernel, of HC-Web and of the Mac app where it was.

### Not measured yet

- Plugging in headphones while a wave plays.
- What HyperCard's own Scroll palette looked like, and which card sizes its
  New Stack offered.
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
- [#311](https://github.com/cleobuline/hc/pull/311), [#313](https://github.com/cleobuline/hc/pull/313): more HyperTalk accepted by the parser
- [#314](https://github.com/cleobuline/hc/pull/314): melodies queue, as in HyperCard
- [#318](https://github.com/cleobuline/hc/pull/318): HC-Web's second Home card
- [#320](https://github.com/cleobuline/hc/pull/320), [#324](https://github.com/cleobuline/hc/pull/324): system messages, windows, word ranges
- [#331](https://github.com/cleobuline/hc/pull/331), [#332](https://github.com/cleobuline/hc/pull/332): HC-Web's brushes, and Draw Multiple
- [#335](https://github.com/cleobuline/hc/pull/335): HC-Web's FatBits
- [#333](https://github.com/cleobuline/hc/pull/333), [#342](https://github.com/cleobuline/hc/pull/342), [#349](https://github.com/cleobuline/hc/pull/349): antialiasing
- [#338](https://github.com/cleobuline/hc/pull/338), [#341](https://github.com/cleobuline/hc/pull/341): Flatten Colors
- [#347](https://github.com/cleobuline/hc/pull/347), [#348](https://github.com/cleobuline/hc/pull/348), [#351](https://github.com/cleobuline/hc/pull/351): Undo in HC-Web, and in fields
- [#356](https://github.com/cleobuline/hc/pull/356): outline text, and `transparent` without quotes
- [#357](https://github.com/cleobuline/hc/pull/357): edges, corners and sizes
- [#359](https://github.com/cleobuline/hc/pull/359): the pencil
- [#362](https://github.com/cleobuline/hc/pull/362): credits
- [#363](https://github.com/cleobuline/hc/pull/363): faster fills in HC-Web
- [#364](https://github.com/cleobuline/hc/pull/364): Smooth Polygon
- [#365](https://github.com/cleobuline/hc/pull/365): HC-Web's voice
- [#366](https://github.com/cleobuline/hc/pull/366): card sizes in New Stack, the Scroll palette, the resizable window
- [#371](https://github.com/cleobuline/hc/pull/371): sliders and rotators
- [#372](https://github.com/cleobuline/hc/pull/372), [#373](https://github.com/cleobuline/hc/pull/373): `play wave`, and MinSynth
- [#374](https://github.com/cleobuline/hc/pull/374) to [#376](https://github.com/cleobuline/hc/pull/376): MiniDrum, more sounds in MinSynth, `edit script of` in HC-Web
- [#377](https://github.com/cleobuline/hc/pull/377): `the mouseClick`, Bach in MinSynth, and Sound Lessons
- [#379](https://github.com/cleobuline/hc/pull/379), [#383](https://github.com/cleobuline/hc/pull/383): MinSynth's help balloons, Organ, and Bell and Siren in tune
- [#381](https://github.com/cleobuline/hc/pull/381): stack palettes, and the page of stacks
- [#391](https://github.com/cleobuline/hc/pull/391): `beep`
- [#393](https://github.com/cleobuline/hc/pull/393) to [#395](https://github.com/cleobuline/hc/pull/395): MiniDrum keeps time, in the Mac app and in HC-Web
