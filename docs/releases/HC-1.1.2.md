## HC-1.1.2 — Sounds next to your stacks

### Installing

This release is signed and notarised, like 1.1.1. Open the DMG, drag `HC.app`
into Applications, and open it. The latest DMG is always at
<https://github.com/cleobuline/hc/releases/latest/download/HC.dmg>.

---

**Your stacks can play their own sounds again.** Put `rain.aiff`, or
`rain.mp3`, in a folder named `sounds` next to your stack, or in your working
folder, and `play "rain"` plays it. Rain in a forest, a dragon's roar, the
clips of a CD catalogue: a stack stays a light file, and its sounds live
beside it.

### At a glance

| | 1.1.1 | 1.1.2 |
| -- | -- | -- |
| `play "rain"` with `rain.aiff` next to the stack | system sounds only | plays it |
| `go to stack "X"` when X can't be found | an error | **Where is stack "X"?**, as in HyperCard |
| A stack opened by double-clicking it, HC not running | no `openStack` | `openStack` |
| Home, opened at launch | no `openStack` | `openStack` |

---

### 1. Sounds in files

HyperCard kept a stack's sounds inside the stack, in its resources. A modern
Mac drops those resources as soon as a file leaves it, and HC doesn't read
them: HC stacks stay plain, light files. Sounds now live next to them:

- `play "rain"` looks for `rain.aiff`, `.aif`, `.wav`, `.mp3`, `.m4a` or
  `.caf`;
- next to the open stack, then in its `sounds` folder, then in your working
  folder (**File ▸ Choose Working Folder…**), then in its `sounds` folder;
- before HC's own sounds and the system's, as a stack's sounds came before
  HyperCard's.

HC stays in your hands while a sound plays, and `play stop` stops it.

This is the **eighth announced HC extension**. Nothing changes for a
HyperCard stack: `play` still means play, it only looks in one more place.

### 2. Where is stack "X"?

`go to stack "CD Collection"`, when HC can find the stack neither open, nor
next to the current stack, nor in the working folder, now opens the file
panel and asks **Where is stack "CD Collection"?**, as HyperCard does
(measured in HyperCard 2.4.1). The stack you choose opens, and the script goes
on there. The same for `go to card 1 of stack "X"`.

Note that `go to stack` opens stacks in HC's format. A stack still in
HyperCard's original format opens through **File ▸ Open…**: open it once,
save it in your working folder under the same name, and `go to stack` will
find it from then on.

### 3. openStack, every time

A stack that HC opened at launch — double-clicked in the Finder while HC was
not running, or Home — never received `openStack`: it took the place of the
blank "Untitled" window by a path that skipped it. Everything a stack does as
it opens, setting its menus, its fields, its first card, now happens there
too. Found by Patrick Bores, HC's first outside contributor, with a debugger
on HC's message sending.

### 4. For contributors

The test suite runs on macOS too: a portable timeout, and two probes for what
Apple's toolchain lacks (`--wrap`, LeakSanitizer on Apple Silicon). Also by
Patrick Bores.

---

### Test status

- C kernel: **343 checks, all green**, including under AddressSanitizer,
  UndefinedBehaviorSanitizer and LeakSanitizer. New: `oupile` (Where is
  stack, at both sites, and the cancel).
- **Zero warnings**: gcc at three optimisation levels, *and* clang with
  Xcode's warning families. **Zero** static-analyser warnings. The Cocoa
  application builds on macOS in continuous integration.
- Stack fuzzing: **no reports on 80,000 damaged stacks** (60,000 in HC's
  format, 20,000 in Apple's), after the canary check caught its three
  planted faults.
- Sounds from a `sounds` folder, `play stop`, and Where is stack were each
  tried inside HC itself before being merged.

### Not measured yet

- What HyperCard does when you cancel the "Where is stack" panel. HC shows
  the error it showed before.
- The order of `startUp` and `openStack` at launch, in HyperCard and in HC.
- Everything listed in 1.1.1 under "Not measured yet".

### Known, and not fixed here

- `go to stack` doesn't open a stack in HyperCard's original format (see
  above).
- Some error messages are still in French, among them the one for a stack
  that can't be found, after the panel is cancelled.
- Everything listed in 1.1.1 under "Known, and not fixed here".

### Changes in this release

- [#221](https://github.com/cleobuline/hc/pull/221): the test suite runs on
  macOS (Patrick Bores)
- [#251](https://github.com/cleobuline/hc/pull/251): sounds in files,
  Where is stack, openStack at launch
