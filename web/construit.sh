#!/bin/sh
# construit.sh — HC-Web : le noyau et son hôte web (voir hote.c).
#
#     web/construit.sh                      hc.js et hc.wasm, à côté de
#                                           index.html, dans .travail/site/
#
# Il faut Emscripten (emcc dans le PATH) et les sources de zlib, dont le
# chemin se donne par ZLIB_SRC (par défaut ../zlib à côté du dépôt) :
# Emscripten sait télécharger la sienne, mais pas derrière tous les
# pare-feu.
#
# Pour l'essayer : servir .travail/site/ par HTTP (un navigateur ne charge
# pas un .wasm depuis file://), par exemple
#     python3 -m http.server -d web/.travail/site
# puis ouvrir http://localhost:8000/.
#
# ASYNCIFY : un script qui boucle rend la main au navigateur à chaque tour
# (le rappel idle de hote.c, et « wait » dans hc_core.c) ; sans lui, une
# boucle de jeu figeait la page. La pile d'appels de l'interprète est mise
# de côté pendant ce temps : un mégaoctet, pour les gestionnaires imbriqués.
set -e

ICI=$(cd "$(dirname "$0")" && pwd)
HC="$ICI/../HC"
TRAVAIL="$ICI/.travail"
ZLIB_SRC=${ZLIB_SRC:-$ICI/../../zlib}

command -v emcc >/dev/null || { echo "construit : emcc introuvable (Emscripten)" >&2; exit 1; }
[ -f "$ZLIB_SRC/inflate.c" ] || { echo "construit : zlib introuvable dans $ZLIB_SRC (ZLIB_SRC=…)" >&2; exit 1; }

# La liste de tests/lance.sh, SANS hc_wasm : sur Mac, les modules (XCMD et
# XFCN en WebAssembly) passent par WAMR, dans un fil à part ; ici, c'est le
# WebAssembly du navigateur qui les fait tourner, et web/modules.c tient la
# même interface (hc_wasm.h). Un ancien hc_wasm.o de travail est retiré : il
# ferait doublon.
UNITES="hc_core hc_notes hc_script hc_presse_papiers hc_file hc_icons hc_origine hc_importe hc_palettes hct_arbre hct_bloc hct_chunk hct_cmd hct_eval hct_exec hct_expr hct_lex hct_val hct_verif"
CFLAGS="-std=gnu99 -O2 -I$HC -I$ZLIB_SRC -isystem $HC/tiers/wamr/core/iwasm/include"

mkdir -p "$TRAVAIL/obj" "$TRAVAIL/zlib" "$TRAVAIL/site"
rm -f "$TRAVAIL/obj/hc_wasm.o"
for u in $UNITES; do
  if [ ! -f "$TRAVAIL/obj/$u.o" ] || [ "$HC/$u.c" -nt "$TRAVAIL/obj/$u.o" ] \
     || [ -n "$(find "$HC" -maxdepth 1 -name '*.h' -newer "$TRAVAIL/obj/$u.o")" ]; then
    emcc $CFLAGS -c "$HC/$u.c" -o "$TRAVAIL/obj/$u.o"
  fi
done
# La compression aussi (deflate, trees, compress) : la peinture faite dans
# la page s'enregistre en HCP1, comme hcp_encode le fait sur Mac.
for z in adler32 crc32 inflate inftrees inffast zutil uncompr deflate trees compress; do
  [ -f "$TRAVAIL/zlib/$z.o" ] || emcc -O2 -c "$ZLIB_SRC/$z.c" -o "$TRAVAIL/zlib/$z.o"
done

# LES ICÔNES D'HYPERCARD, celles que l'appli Mac porte dans HCicons.m : un
# tableau en C pur, enfermé dans un fichier Objective-C. On le découpe ici,
# à chaque construction, dans un fichier de travail jamais commité : le web
# et le Mac partagent les mêmes dessins, sans copie dans le dépôt. Ce sont
# les seuls dessins d'Apple dans HC, hors de la licence MIT (LICENSE).
{
  echo '/* Découpé de HC/HCicons.m par web/construit.sh. Ne pas modifier. */'
  echo 'typedef struct { int id; const char *name; unsigned char bits[128]; void *couleur; } HCIcon;'
  sed -n '/^const HCIcon HCICONS\[\] = {/,/^const int NUM_HCICONS/p' "$HC/HCicons.m"
} > "$TRAVAIL/icones_hc.c"
grep -q '^const int NUM_HCICONS' "$TRAVAIL/icones_hc.c" || { echo "construit.sh : HCICONS introuvable dans HCicons.m" >&2; exit 1; }

emcc $CFLAGS -o "$TRAVAIL/site/hc.js" "$ICI/hote.c" "$ICI/modules.c" "$TRAVAIL/icones_hc.c" \
     "$TRAVAIL"/obj/*.o "$TRAVAIL"/zlib/*.o \
     -sMODULARIZE=1 -sEXPORT_NAME=HC -sALLOW_MEMORY_GROWTH=1 \
     -sERROR_ON_UNDEFINED_SYMBOLS=0 -sWARN_ON_UNDEFINED_SYMBOLS=0 \
     -sASYNCIFY=1 -sASYNCIFY_STACK_SIZE=1048576 \
     -sDEFAULT_LIBRARY_FUNCS_TO_INCLUDE='$stringToNewUTF8','$stringToUTF8','$UTF8ToString' \
     -sEXPORTED_FUNCTIONS=_hc_web_ouvre,_hc_web_carte,_hc_web_clic,_hc_web_journal,_hc_web_message,_hc_web_touche,_hc_web_idle,_hc_web_do,_hc_web_couche,_hc_web_couche_l,_hc_web_couche_h,_hc_web_defile,_hc_web_popup,_hc_web_menu,_hc_web_menu_choisi,_hc_web_menus,_hc_web_geste,_hc_web_tape,_hc_web_outil,_hc_web_reglage,_hc_web_reglages,_hc_web_objet_choisi,_hc_web_objet_rect,_hc_web_objet_neuf,_hc_web_objet_supprime,_hc_web_info,_hc_web_info_pose,_hc_web_sommets,_hc_web_sommet,_hc_web_import_mot,_hc_web_script,_hc_web_script_pose,_hc_web_enregistre,_hc_web_champ_ferme,_hc_web_champ_retour,_hc_web_champ_tab,_hc_web_appui,_hc_web_nouvelle,_hc_web_pose_peinture,_hc_web_relache,_hc_web_tire,_hc_web_clic_champ,_hc_web_presse,_hc_web_presse_image,_malloc,_free,_hc_web_xw_fermee,_hc_web_pal_image,_hc_web_pal_sous,_hc_web_pal_clic,_hc_web_pal_bouge,_hc_web_pal_case,_hc_web_mod_ligne,_hc_web_mod_evalue,_hc_web_mod_globale,_hc_web_mod_pose_globale,_hc_web_mod_champ,_hc_web_mod_pose_champ,_hc_web_mod_rendu,_hc_web_mod_rendu_long,_hc_web_mod_rendu_oublie,_hc_web_mod_ouvre,_hc_web_mod_ferme,_hc_web_mod_dessine,_hc_web_mod_copie,_hc_web_mod_bouton,_hc_web_mod_peinture,_hc_web_mod_bulles,_hc_web_mod_bulle,_hc_web_mod_contour,_hc_web_icones,_hc_web_icone_pose,_hc_web_icone_libre,_hc_web_icone_usages,_hc_web_icone_ote,_hc_web_icone_colle,_hc_web_aplats -sEXPORTED_RUNTIME_METHODS=ccall,cwrap,FS,HEAPU8 -sFORCE_FILESYSTEM=1
# La page porte la version du noyau qu'elle charge (voir index.html, @VERSION@) :
# l'empreinte de hc.wasm, qui change dès que le noyau ou l'hôte change.
VERSION=$( (sha1sum "$TRAVAIL/site/hc.wasm" "$TRAVAIL/site/hc.js" 2>/dev/null || shasum "$TRAVAIL/site/hc.wasm" "$TRAVAIL/site/hc.js") | sha1sum | cut -c1-10)
sed "s/@VERSION@/$VERSION/g" "$ICI/index.html" > "$TRAVAIL/site/index.html"

# LES PILES DU SITE, fabriquées par le même noyau, compilé pour Node : la
# Home et les Dessins (piles.c), et trois jeux montés par leurs harnais.
DONNEES="$ICI/../tests/donnees"
# modules.c y est aussi : enregistrer une pile écrit ses modules.
emcc $CFLAGS -o "$TRAVAIL/piles.js" "$ICI/piles.c" "$ICI/modules.c" "$TRAVAIL"/obj/*.o "$TRAVAIL"/zlib/*.o \
     -sASYNCIFY=1 -sNODERAWFS=1 -sALLOW_MEMORY_GROWTH=1 -sERROR_ON_UNDEFINED_SYMBOLS=0 -sWARN_ON_UNDEFINED_SYMBOLS=0
node "$TRAVAIL/piles.js" "$TRAVAIL/site/Home.stack" "$TRAVAIL/site/Dessins.stack" \
     "$ICI"/../outils/apercu/exemples/*.ht
for jeu in pendu:Pendu tetris:Tetris arkaprout:Arkaprout; do
  h=${jeu%%:*}; nom=${jeu#*:}
  emcc $CFLAGS -o "$TRAVAIL/$h.js" "$ICI/../tests/harnais/$h.c" "$ICI/modules.c" "$TRAVAIL"/obj/*.o "$TRAVAIL"/zlib/*.o \
       -sASYNCIFY=1 -sNODERAWFS=1 -sALLOW_MEMORY_GROWTH=1 -sERROR_ON_UNDEFINED_SYMBOLS=0 -sWARN_ON_UNDEFINED_SYMBOLS=0
  node "$TRAVAIL/$h.js" "$DONNEES/${h}_pile.txt" "$TRAVAIL/site/$nom.stack" > "$TRAVAIL/$h.log"
done
# ALIEN MUSK, voulu par l'utilisatrice le 8 décembre : son harnais prend aussi
# ses icônes, dessinées au point (tests/donnees/alienmusk_icones.txt).
emcc $CFLAGS -o "$TRAVAIL/alienmusk.js" "$ICI/../tests/harnais/alienmusk.c" "$ICI/modules.c" "$TRAVAIL"/obj/*.o "$TRAVAIL"/zlib/*.o \
     -sASYNCIFY=1 -sNODERAWFS=1 -sALLOW_MEMORY_GROWTH=1 -sERROR_ON_UNDEFINED_SYMBOLS=0 -sWARN_ON_UNDEFINED_SYMBOLS=0
node "$TRAVAIL/alienmusk.js" "$DONNEES/alienmusk_pile.txt" "$DONNEES/alienmusk_icones.txt" \
     "$TRAVAIL/site/AlienMusk.stack" > "$TRAVAIL/alienmusk.log"
# MINSYNTH, le synthétiseur de poche, voulu par l'utilisatrice le 25 décembre.
emcc $CFLAGS -o "$TRAVAIL/minsynth.js" "$ICI/../tests/harnais/minsynth.c" "$ICI/modules.c" "$TRAVAIL"/obj/*.o "$TRAVAIL"/zlib/*.o \
     -sASYNCIFY=1 -sNODERAWFS=1 -sALLOW_MEMORY_GROWTH=1 -sERROR_ON_UNDEFINED_SYMBOLS=0 -sWARN_ON_UNDEFINED_SYMBOLS=0
node "$TRAVAIL/minsynth.js" "$DONNEES/modules/ballons.wasm" "$TRAVAIL/site/MinSynth.stack" > "$TRAVAIL/minsynth.log"
# MINIDRUM, la boîte à rythmes, voulue par elle le même soir.
emcc $CFLAGS -o "$TRAVAIL/minidrum.js" "$ICI/../tests/harnais/minidrum.c" "$ICI/modules.c" "$TRAVAIL"/obj/*.o "$TRAVAIL"/zlib/*.o \
     -sASYNCIFY=1 -sNODERAWFS=1 -sALLOW_MEMORY_GROWTH=1 -sERROR_ON_UNDEFINED_SYMBOLS=0 -sWARN_ON_UNDEFINED_SYMBOLS=0
node "$TRAVAIL/minidrum.js" "$DONNEES/minidrum_pile.txt" "$TRAVAIL/site/MiniDrum.stack" > "$TRAVAIL/minidrum.log"
# Le manuel du synthétiseur, une carte par leçon.
emcc $CFLAGS -o "$TRAVAIL/lecons.js" "$ICI/../tests/harnais/lecons.c" "$ICI/modules.c" "$TRAVAIL"/obj/*.o "$TRAVAIL"/zlib/*.o \
     -sASYNCIFY=1 -sNODERAWFS=1 -sALLOW_MEMORY_GROWTH=1 -sERROR_ON_UNDEFINED_SYMBOLS=0 -sWARN_ON_UNDEFINED_SYMBOLS=0
node "$TRAVAIL/lecons.js" "$DONNEES/lecons_pile.txt" "$TRAVAIL/site/SoundLessons.stack" > "$TRAVAIL/lecons.log"
mkdir -p "$TRAVAIL/site/sounds" && cp "$HC"/sounds/*.wav "$TRAVAIL/site/sounds/"
# Les pages de partage : vignettes, icônes, minsynth.html et ses sœurs,
# robots.txt, sitemap.xml.
node "$ICI/partage/pages.js" "$TRAVAIL/site"
echo "construit : $TRAVAIL/site/ ($(wc -c < "$TRAVAIL/site/hc.wasm") octets de wasm)" >&2
