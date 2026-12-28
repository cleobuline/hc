#!/bin/sh
# apercu.sh — l'aperçu d'un script de dessin, sans HC (voir apercu.c).
#
#     outils/apercu/apercu.sh dessin.ht            dessin.svg, et dessin.png
#                                                  si Chromium est là
#     outils/apercu/apercu.sh dessin.ht sortie     sortie.svg, sortie.png
#
# Le script est celui d'un bouton : l'aperçu lui envoie mouseUp, sur une
# carte de 512 sur 342. Le noyau se compile une fois, dans
# outils/apercu/.travail/, puis seulement quand un de ses sources change.
#
# LE PNG passe par la Playwright et le Chromium du conteneur de travail ;
# ailleurs, le SVG s'ouvre dans n'importe quel navigateur.
#
# CE N'EST PAS HC : la vérité du rendu se voit DANS HC (l'application).
set -e

ICI=$(cd "$(dirname "$0")" && pwd)
HC="$ICI/../../HC"
TRAVAIL="$ICI/.travail"

[ $# -ge 1 ] || { echo "usage : $0 script.ht [sortie]" >&2; exit 2; }
SCRIPT=$1
SORTIE=${2:-${SCRIPT%.*}}

# La liste de tests/lance.sh : un fichier neuf du noyau s'ajoute aux deux.
UNITES="hc_core hc_notes hc_script hc_presse_papiers hc_file hc_icons hc_origine hc_importe hc_palettes hc_wasm hct_arbre hct_bloc hct_chunk hct_cmd hct_eval hct_exec hct_expr hct_lex hct_val hct_verif"

# Les drapeaux de tests/lance.sh, sans les sanitizers.
CFLAGS="-std=gnu99 -O1 -I$HC -isystem $HC/tiers/wamr/core/iwasm/include"

mkdir -p "$TRAVAIL/obj"
for u in $UNITES; do
  if [ ! -f "$TRAVAIL/obj/$u.o" ] || [ "$HC/$u.c" -nt "$TRAVAIL/obj/$u.o" ] \
     || [ -n "$(find "$HC" -maxdepth 1 -name '*.h' -newer "$TRAVAIL/obj/$u.o")" ]; then
    cc $CFLAGS -c "$HC/$u.c" -o "$TRAVAIL/obj/$u.o"
  fi
done
sh "$HC/tiers/wamr_compile.sh" "$TRAVAIL/obj_wamr" >/dev/null

if [ ! -x "$TRAVAIL/apercu" ] || [ "$ICI/apercu.c" -nt "$TRAVAIL/apercu" ] \
   || [ -n "$(find "$TRAVAIL/obj" -name '*.o' -newer "$TRAVAIL/apercu")" ]; then
  cc $CFLAGS -o "$TRAVAIL/apercu" "$ICI/apercu.c" "$TRAVAIL"/obj/*.o \
     "$TRAVAIL"/obj_wamr/*.o -lm -lz -lpthread
fi

"$TRAVAIL/apercu" "$SCRIPT" "$SORTIE.svg" 2>&1 | grep -v '^\[v3\] HC_V3' >&2 || true

if command -v node >/dev/null 2>&1 && node -e "require('playwright')" 2>/dev/null; then
  SVG=$(cd "$(dirname "$SORTIE.svg")" && pwd)/$(basename "$SORTIE.svg")
  node -e "
    const { chromium } = require('playwright');
    (async () => {
      const b = await chromium.launch();
      const p = await b.newPage({ viewport: { width: 512, height: 342 }, deviceScaleFactor: 2 });
      await p.goto('file://' + process.argv[1]);
      await p.screenshot({ path: process.argv[2] });
      await b.close();
    })();" "$SVG" "$SORTIE.png"
  echo "apercu : $SORTIE.png" >&2
fi
