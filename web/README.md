# Building HC-Web yourself

*[Version française](LISEZMOI.md)*

HC-Web is HC's kernel — the same C code as the Mac app — compiled to
WebAssembly, with a web page acting as the user interface. The public site:
<https://hc-web.labynet.fr>.

This page explains how to build it, try it, and where to make changes.

## What you need

- **Linux or macOS**, with `sh`, `sed`, `git` and `python3`. Windows: through
  WSL, not tried.
- **Emscripten**, the C-to-WebAssembly compiler. Tried with version
  **7.0.1**.
- **Node.js**, which construit.sh uses to build the site's stacks.
  Emscripten ships its own. Tried with Node 22.
- **The zlib sources**, which construit.sh compiles along with the rest.
  Tried with the main branch of <https://github.com/madler/zlib>.

## Step by step

All three repositories side by side, in one folder:

```sh
git clone https://github.com/cleobuline/hc
git clone https://github.com/madler/zlib
git clone https://github.com/emscripten-core/emsdk

cd emsdk
./emsdk install 7.0.1
./emsdk activate 7.0.1
. ./emsdk_env.sh          # emcc and node on the PATH, for this terminal
cd ..

cd hc
web/construit.sh
```

The first build takes about twenty seconds on a recent machine; later
builds only recompile what changed. It ends with a line such as:

```
construit : …/hc/web/.travail/site/ (747409 octets de wasm)
```

If zlib is not next to `hc`, give its path:

```sh
ZLIB_SRC=/path/to/zlib web/construit.sh
```

## Trying it

A browser won't load a `.wasm` from `file://`, so you need a server, even a
tiny one:

```sh
python3 -m http.server -d web/.travail/site
```

then open <http://localhost:8000/>.

## What you get

Everything is in `web/.travail/site/`. Copy it as is to any static web
server:

| File | What it is |
|---|---|
| `index.html` | the page: menus, palette, drawing, dialogs |
| `hc.js`, `hc.wasm` | the kernel and its host |
| `Home.stack`, `Dessins.stack` | the Home and the drawings, built by `web/piles.c` |
| `Pendu.stack`, `Tetris.stack`, `Arkaprout.stack` | the games, built by their test harnesses |
| `sounds/` | HC's sounds |

The server must serve `.wasm` files as `application/wasm`. Most already
do.

The page carries the fingerprint of `hc.wasm` (`?v=…`), so after an update,
browsers load the new kernel without anyone clearing their cache.

**Three Home icons won't find their stack:** MAC•CAM, Surfaces and Pinball.
They are Patricia's stacks, placed by her on her server, and they are not
in the repository. A click then writes « pile introuvable » (stack not
found) to the log under the card.

Any other stack opens with **File ▸ Open Stack…**, or can be placed next to
`index.html`: `go to stack "Name"` asks the server for `Name.stack`, and the
case of the name matters.

## Where to make changes

| File | Its role |
|---|---|
| `web/hote.c` | the host: the bridge between the kernel and the page (clicks, keyboard, painting, menus, clipboard) |
| `web/index.html` | the page: what you see and touch |
| `web/modules.c` | XCMDs and XFCNs, run by the browser's WebAssembly |
| `web/piles.c` | the Home and the drawings stack |
| `web/construit.sh` | the build |
| `HC/*.c` | the kernel, **shared with the Mac app** |

A host function called by the page is declared `EMSCRIPTEN_KEEPALIVE` in
`hote.c`. It must also be added to the `-sEXPORTED_FUNCTIONS` list in
`construit.sh`, or the page won't find it.

Changing the kernel means changing the Mac app. Before proposing a change in
`HC/`, the regression suite and the gates must pass:

```sh
make verifie              # the kernel compiles
make avertissements       # zero warnings, gcc and clang
./tests/lance.sh          # the regression suite
./tests/lance.sh --asan   # the same under ASan and UBSan
```

The source comments are in French.

## Starting from scratch

```sh
rm -rf web/.travail
web/construit.sh
```
