## HC-1.1.3 — HC in your browser, and the messages of HyperCard

### Installing

This release is signed and notarised, like 1.1.2. Open the DMG, drag `HC.app`
into Applications, and open it. The latest DMG is always at
<https://github.com/cleobuline/hc/releases/latest/download/HC.dmg>.

---

**HC now runs in your browser.** [HC-Web](https://hc-web.labynet.fr) is HC's
own C kernel, compiled to WebAssembly: the same HyperTalk, the same stacks,
games, painting, button and field editing, even MAC•CAM Workshop and its
cellular automata, with nothing to install. And the Mac app learns more of
HyperCard's manners: the messages a stack receives as it opens and closes,
measured one by one in HyperCard 2.4.1.

### At a glance

| | 1.1.2 | 1.1.3 |
| -- | -- | -- |
| Opening a stack | `openStack` only | `openStack`, `openBackground`, `openCard`, as in HyperCard |
| Closing a stack | `closeStack` only | `closeCard`, `closeBackground`, `closeStack` |
| At launch | `openStack`, `startUp`, `resume` | `startUp`, then `openStack` |
| Switching to another application | `suspend` and `resume` | nothing, as in HyperCard |
| Closing one stack while another has unsaved painting | that painting was lost | kept |
| Painting by script, screen unlocked | whole card redrawn every frame | only what was painted |
| Field text while editing | 1 to 2 pixels taller per line | same as displayed |
| Curve tool | always closed | closed and filled only with **Filled**, as in HyperCard |

---

### 1. HC-Web: HC in the browser

<https://hc-web.labynet.fr> opens a Home with nine stacks — a hangman, a
Tetris, a brick breaker, script drawings, a xylophone-playing mouse, MAC•CAM,
3D surfaces, a pinball, and **Alien Musk**, a horizontal shoot'em up written in
HyperTalk. Under the card, a message box takes HyperTalk.

It is the real kernel, not a lookalike: the stacks are the same files the Mac
app opens, and the browser keeps them in a sandbox. HC-Web has the tool
palette, painting with colours, button and field editing, the script editor,
Save a Copy, an on-screen keyboard for tablets, and **File ▸ Open Stack**,
which opens stacks in HC's format *and* in HyperCard's original format —
a MacBinary (`.bin`) keeps a stack's icons, since a browser only sends the
data fork of a classic Mac file.

The Mac app goes further; HC-Web is the way to try HC without installing it.

### 2. The messages of HyperCard, at opening and closing

Measured in HyperCard 2.4.1 under Basilisk II, with a probe stack logging
every message, then made the same in HC — by Patrick Bores:

- opening a stack sends `openStack`, `openBackground`, `openCard`; leaving it
  sends `closeCard`, `closeBackground`, `closeStack`;
- at launch, `startUp` comes before `openStack`;
- switching to the Finder and back sends nothing; `suspendStack` and
  `resumeStack` only go from one stack window to another.

### 3. Fixes in the Mac app

- **Painting kept when another stack closes.** Closing a window, or Delete
  Card, could drop the unsaved painting of the other open stacks.
- **Painting by script is fast when you watch it.** A script that paints no
  longer has the whole card redrawn every frame: the 3D torus of the Surfaces
  stack drew in 256 ticks with the screen unlocked, eight times slower than
  under `lock screen` (33 ticks).
- **Fields edit as they display.** In edit mode each line was 1 pixel taller
  in Helvetica and 2 in Times. **Show Lines** draws its dotted lines under
  each line of text, and **Fixed Line Height** follows the largest font when
  Show Lines is on, after HyperCard's screenshots.
- **The curve tool, as in HyperCard**: with **Filled**, it closes and fills
  when you release; without, it stays open. And a small gesture of ours: a
  double-click closes the last open curve with a stroke, unfilled.
- **Sounds** are remembered by path: a stack's own `boing.aiff` is no longer
  shadowed by HC's after the first `play "boing"`.
- **Tetris** uses G, J, Y, H, N and Space, at the same places on AZERTY and
  QWERTY keyboards, and speaks English. A double-click on the text tool opens
  the fonts and styles of painted text, as in HyperCard.
- **About** names HC's contributors: Patrick Bores, and Frédéric Rinaldi for
  FullDrag.

---

### Test status

- C kernel: **345 checks, all green**, including under AddressSanitizer,
  UndefinedBehaviorSanitizer and LeakSanitizer. New: `alienmusk` (Alien Musk,
  played turn by turn: a shot, a crash, an alien that gets through, game over).
- **Zero warnings**: gcc at three optimisation levels, *and* clang with
  Xcode's warning families. **Zero** static-analyser warnings. The Cocoa
  application builds on macOS in continuous integration.
- Stack fuzzing: **no reports on 80,000 damaged stacks** (60,000 in HC's
  format, 20,000 in Apple's), after the canary check caught its three
  planted faults.
- HC-Web was tried in Chromium with real keys and clicks, and by the author
  in her own browsers.

### Not measured yet

- What HyperCard draws for the border of a filled shape in colour: HC-Web
  uses the ink, the Mac app the background colour.
- Opening real HyperCard stacks in HC-Web was tried on a few stacks only.
- Everything listed in 1.1.2 under "Not measured yet".

### Known, and not fixed here

- Some error messages are still in French.
- Everything listed in 1.1.2 under "Known, and not fixed here".

### Changes in this release

- [#249](https://github.com/cleobuline/hc/pull/249), [#252](https://github.com/cleobuline/hc/pull/252), [#253](https://github.com/cleobuline/hc/pull/253), [#258](https://github.com/cleobuline/hc/pull/258):
  suspend and resume, startUp before openStack, the open and close messages
  (Patrick Bores)
- [#254](https://github.com/cleobuline/hc/pull/254): sounds by path, About's contributors
- [#255](https://github.com/cleobuline/hc/pull/255): painting kept when a stack closes
- [#262](https://github.com/cleobuline/hc/pull/262): Tetris keys, fonts of painted text
- [#278](https://github.com/cleobuline/hc/pull/278): painting by script redraws only what changed
- [#285](https://github.com/cleobuline/hc/pull/285): fields, Show Lines, Fixed Line Height
- [#289](https://github.com/cleobuline/hc/pull/289): the curve tool
- [#257](https://github.com/cleobuline/hc/pull/257) to [#291](https://github.com/cleobuline/hc/pull/291): HC-Web
