# HC-Web : le construire soi-même

*[English version](README.md)*

HC-Web, c'est le noyau de HC — le même code C que l'application Mac —
compilé en WebAssembly, avec une page qui joue le rôle de l'interface. Le
site public : <https://hc-web.labynet.fr>.

Ce texte dit comment le construire chez soi, l'essayer, et où toucher.

## Ce qu'il faut

- **Linux ou macOS**, avec `sh`, `sed`, `git` et `python3`. Windows : par
  WSL, non essayé.
- **Emscripten**, le compilateur C vers WebAssembly. Essayé avec la
  version **7.0.1**.
- **Node.js**, que construit.sh utilise pour fabriquer les piles du site.
  Emscripten apporte le sien. Essayé avec Node 22.
- **Les sources de zlib**, que construit.sh compile avec le reste. Essayé
  avec la branche principale de <https://github.com/madler/zlib>.

## Pas à pas

Les trois dépôts côte à côte, dans un même dossier :

```sh
git clone https://github.com/cleobuline/hc
git clone https://github.com/madler/zlib
git clone https://github.com/emscripten-core/emsdk

cd emsdk
./emsdk install 7.0.1
./emsdk activate 7.0.1
. ./emsdk_env.sh          # emcc et node dans le PATH, pour ce terminal
cd ..

cd hc
web/construit.sh
```

La première construction prend une vingtaine de secondes sur une machine
récente, et les suivantes ne recompilent que ce qui a changé. Elle finit par une ligne comme :

```
construit : …/hc/web/.travail/site/ (747409 octets de wasm)
```

Si zlib n'est pas à côté de `hc`, donner son chemin :

```sh
ZLIB_SRC=/chemin/vers/zlib web/construit.sh
```

## L'essayer

Un navigateur ne charge pas un `.wasm` depuis `file://` : il faut un
serveur, même minuscule.

```sh
python3 -m http.server -d web/.travail/site
```

puis ouvrir <http://localhost:8000/>.

## Ce qu'on obtient

Tout est dans `web/.travail/site/`, à copier tel quel sur n'importe quel
serveur web statique :

| Fichier | Ce que c'est |
|---|---|
| `index.html` | la page : menus, palette, dessin, dialogues |
| `hc.js`, `hc.wasm` | le noyau et son hôte |
| `Home.stack`, `Dessins.stack` | la Home et les dessins, fabriqués par `web/piles.c` |
| `Pendu.stack`, `Tetris.stack`, `Arkaprout.stack` | les jeux, fabriqués par leurs harnais de test |
| `sounds/` | les sons de HC |

Le serveur doit servir les `.wasm` avec le type `application/wasm`. La
plupart le font déjà.

La page porte l'empreinte de `hc.wasm` (`?v=…`) : après une mise à jour, les
navigateurs chargent le nouveau noyau sans qu'on vide leur cache.

**Trois icônes de la Home ne trouveront pas leur pile :** MAC•CAM, Surfaces
et Pinball. Ce sont des piles de Patricia, posées par elle sur son serveur,
et elles ne sont pas dans le dépôt. Le clic écrit alors « pile
introuvable » au journal, sous la carte.

Toute autre pile s'ouvre par **File ▸ Open Stack…**, ou se pose à côté de
`index.html` : `go to stack "Nom"` demande `Nom.stack` au serveur, et la
casse du nom compte.

## Où toucher

| Fichier | Son rôle |
|---|---|
| `web/hote.c` | l'hôte : le pont entre le noyau et la page (clics, clavier, peinture, menus, presse-papiers) |
| `web/index.html` | la page : ce qu'on voit et ce qu'on touche |
| `web/modules.c` | les XCMD et XFCN, que le WebAssembly du navigateur fait tourner |
| `web/piles.c` | la Home et la pile des dessins |
| `web/construit.sh` | la construction |
| `HC/*.c` | le noyau, **partagé avec l'application Mac** |

Une fonction de l'hôte appelée par la page se déclare
`EMSCRIPTEN_KEEPALIVE` dans `hote.c`. Elle s'ajoute aussi à la liste
`-sEXPORTED_FUNCTIONS` de `construit.sh` : sans cela, la page ne la trouve
pas.

Toucher au noyau, c'est toucher à l'application Mac. Avant de proposer un
changement dans `HC/`, la suite de non-régression doit passer, et les
portes avec :

```sh
make verifie              # le noyau compile
make avertissements       # zéro avertissement, gcc et clang
./tests/lance.sh          # la suite de non-régression
./tests/lance.sh --asan   # la même sous ASan et UBSan
```

## Recommencer de zéro

```sh
rm -rf web/.travail
web/construit.sh
```
