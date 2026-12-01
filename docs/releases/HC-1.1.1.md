## HC-1.1.1 — Handles and voices

### Installing

This release is signed and notarised, like 1.1. Open the DMG, drag `HC.app`
into Applications, and open it. The latest DMG is always at
<https://github.com/cleobuline/hc/releases/latest/download/HC.dmg>.

---

**A pasted picture can now be resized.** Paste an image, or lift a piece of
a drawing with the selection tools: it floats with four handles at its
corners. Drag one to make it bigger or smaller, and hold Shift to keep its
proportions. HyperCard could not do this; it is an announced HC extension.

**HC speaks**, as HyperCard did: `speak "Hello"`, with the voice of your
choice.

### At a glance

| | 1.1 | 1.1.1 |
| -- | -- | -- |
| Floating paint selection | moves | moves, and **resizes** by its corner handles |
| `speak` | — | speaks, `with voice "<name>"` or `with female voice` |
| `edit script of <object>` | "doesn't know how" | opens the script editor |
| `the randomSeed` | — | sets and reads the random seed |
| `random` after a relaunch | the same numbers every time | a new seed at each launch |
| Closing or quitting with unsaved changes | changes lost, silently | **Save changes?** |
| Twelve common script errors | French sentences | HyperCard's own words |
| Line numbers in the script editor | could stop, or leave gaps | always complete |

---

### 1. Resizing a floating selection

A selection floats when you paste a picture, or when you start dragging a
part of the drawing selected with the rectangle or the lasso. It now shows
four small white handles at its corners.

- Drag a handle: the opposite corner stays where it is.
- Hold **Shift** to keep the proportions — what you want for a photo.
- The picture is always recomputed from the original, so shrinking it and
  enlarging it again does not blur it.
- A lasso selection keeps its outline at the new size.

This is the **seventh announced HC extension**. HyperCard cannot resize a
paint selection. Nothing changes in HyperTalk: it is a gesture of the paint
editor, and HyperCard stacks are not affected.

### 2. `speak`

```
speak "Hello"
speak "Hello" with voice "Zarvox"
speak "Bonjour" with voice "Aurelie"
speak "Hello" with female voice
```

All three forms were measured in HyperCard 2.4.1, where they speak. In HC
the voice is one of your Mac's voices, found by its name, without minding
capitals or accents (`"Aurelie"` finds Aurélie). `with female voice` and
`with male voice` pick a voice of that kind in the language of the system
voice. `with neuter voice` and `with robotic voice` are refused for now:
they are not measured.

### 3. `edit script of`

`edit script of button 1` and `edit the script of card field "notes"` open
the script editor on that object, as in HyperCard (measured). A missing
object is reported as elsewhere: `There is no card button "zzz".`

### 4. `the randomSeed`

```
set the randomSeed to 1990
put random(100)       -- always the same number after this seed
put the randomSeed    -- 1990
```

The seed of `random` and `any`, from 0 to 2147483647. HyperCard knows
neither `the randomSeed` nor `the randSeed` (measured): this is the **sixth
announced HC extension**, with the word LiveCode and SuperCard use.

And until now HC never seeded its random numbers: `random` replayed the same
sequence at each launch. HC now draws a new seed every time it starts.

### 5. Save changes?

HC does not save as you go, as HyperCard did. Closing a stack's window, or
quitting HC, threw away every change not written with Save a Copy, without
a word. HC now asks, as Mac applications do: **Save**, **Cancel**, **Don't
Save** (⌘D). Painting counts as a change too.

### 6. Script errors in HyperCard's words

Twelve frequent errors were still French sentences in the error dialog. They
now show HyperCard's text, word for word, each measured in HyperCard:

```
put card field "zzz"        There is no card field "zzz".
hide button "zzz"           There is no card button "zzz".
put zorglub(3)              Can't understand "zorglub".
put the zorglub of card 1   Can't understand arguments of "put".
put 1 into                  Can't understand arguments of "put".
put length(1, 2)            Can't understand arguments of "length".
if 3 then beep              Expected true or false here.
put char "a" of "xyz"       Expected integer here.
put "a" + 1                 Expected number here.
put 1 div 0                 can't div by zero
put 1 mod 0                 can't mod by 0
show window "zzz"           No such window.
```

### 7. Fixes

- **Script editor:** the line numbers in the margin could stop before the
  end of the script, or leave gaps, after the debugger scrolled to a line.
  The margin is now redrawn whole whenever the text moves.
- **MAC•CAM:** the `erase3` to `erase8` messages turn off a single plane,
  as `fill3` to `fill8` turn one on; and every `erase` now clears the whole
  grid, the edges of the torus included.

---

### Test status

- C kernel: **342 checks, all green**, including under AddressSanitizer,
  UndefinedBehaviorSanitizer and LeakSanitizer. New: `graine`
  (`the randomSeed`), `edition` (`edit script of`), `parole` (`speak`),
  `dessins` (nine pictures painted by script, gesture by gesture).
- **Zero warnings**: gcc at three optimisation levels, *and* clang with
  Xcode's warning families. **Zero** static-analyser warnings. The Cocoa
  application builds on macOS in continuous integration.
- Stack fuzzing: the campaign before this release is running (80,000
  damaged stacks, 60,000 in HC's format, 20,000 in Apple's); its result
  will be written here.
- Resizing, `speak` with a voice, `edit script of`, Save changes? and the
  script editor's margin were each tried inside HC itself before being
  merged.

### Not measured yet

- In HyperCard: `with male voice`, `with neuter voice`, `with robotic
  voice`, an unknown voice name, `the speech` and `the voices`.
- In HyperCard: the error text of `edit script of` a missing object, and
  whether the script goes on after the editor opens (in HC, it does).
- Everything listed in 1.1 under "Not measured yet".

### Known, and not fixed here

- Some error messages from the HyperTalk interpreter are still in French.
  They are translated one by one, each with the text HyperCard shows.
- Everything listed in 1.1 under "Known, and not fixed here", except the
  error messages above.

### Changes in this release

- [#220](https://github.com/cleobuline/hc/pull/220),
  [#223](https://github.com/cleobuline/hc/pull/223): Save changes? when
  closing or quitting
- [#222](https://github.com/cleobuline/hc/pull/222): twelve error texts in
  HyperCard's words
- [#226](https://github.com/cleobuline/hc/pull/226),
  [#227](https://github.com/cleobuline/hc/pull/227),
  [#228](https://github.com/cleobuline/hc/pull/228): MAC•CAM, `erase1` to
  `erase8`
- [#231](https://github.com/cleobuline/hc/pull/231): `the randomSeed`, and a
  new seed at each launch
- [#235](https://github.com/cleobuline/hc/pull/235): `edit script of`
- [#238](https://github.com/cleobuline/hc/pull/238): `speak`, with a voice
- [#241](https://github.com/cleobuline/hc/pull/241): the script editor's
  line numbers
- [#245](https://github.com/cleobuline/hc/pull/245): resize handles for a
  floating paint selection
