# Audit du 4 décembre 2026 — Antigravity, puis nous

Un audit extérieur (Antigravity, sur le Mac de l'utilisatrice), puis notre
propre passe, demandée par elle (« on fait l'audit nous-mêmes »), quand le
quota d'Antigravity s'est épuisé. Règle suivie : ne rien croire sans avoir
suivi le chemin jusqu'aux appelants et aux contrats.

## Confirmés et corrigés

- **Les sons retenus par leur nom** (`hcv_son`, HCview.m) : le premier
  « boing » joué servait partout ; le boing.aiff d'une pile n'était plus
  cherché. Retenus par chemin depuis #254.
- **La recherche des sons sur la file audio** : elle lisait `gStackPath` et le
  dossier de travail, que le fil principal change. Faite sur le fil principal
  depuis #254.
- **`v3_message_palette`** ne regardait pas le NULL d'`arena_rows` (le seul de
  ses onze appelants). #254.
- **La perte du dessin non enregistré** d'une pile quand on en ferme une autre,
  ou quand on supprime une carte : `gPaintCache` (toutes les piles) était vidé
  sans `flushPaintToKernel`. MESURÉ DANS HC par l'utilisatrice, avant et
  après la correction. #255.

## Faux

- **« Fuite » dans `hc_origine_ressources`** : le contrat (hc_origine.h) dit
  de libérer même en cas de refus, et les deux appelants le font.
- **Fichiers résiduels** (`HCview copie.m`, `livrer2.sh`, `maccam-old.wasm`,
  `bouton_nu.txt`, `pile_nu.txt`, `HC/v3`) : absents du dépôt ; ils sont sur
  le Mac de l'utilisatrice, hors git.

## Relu sans rien trouver

- **Le lecteur du format d'Apple** (`hc_origine.c`) : chaque lecture passe par
  la Vue bornée (`u16`, `u32`, `debord`) ; la table des blocs valide taille et
  décalage (`reparee <= n - p`) ; le dessin vérifie
  `bloc + 0x40 + tm + ti <= fin` avant de décompresser ; MacBinary borne ses
  deux parties. Fuzzing du jour : 0 signalement sur 80 000 piles abîmées.
- **Les rappels du pont WebAssembly** (`hc_wasm.c`, `RAPPELS[]`) : chaînes
  « $ » et tampons « *~ » vérifiés par WAMR d'après la signature ; tailles
  contrôlées avant usage (`DrawXWindow` : `npx >= l*h`, `npal >= 768` ;
  `GetCardPicture` : `l` et `t` bornés avant leur produit).

## Plausible, pas encore suivi jusqu'au bout

- **La réentrance de `SendCardMessage`** : un script lancé par un module qui
  ferme la pile du module pendant que `servir()` tient encore son `HcModule`.
- **Les noms d'export de plus de 74 caractères** (tampons de 80 octets dans
  `hc_wasm.c`) : détectés puis introuvables ; un refus net serait plus clair.
- **WAMR compilé sans sanitizers** sous `--asan` et `make fuzz`.

## Vrai, mais du rangement

Découper `hc_core.c` et `HCview.m` ; `atoi` et `strcpy` restants ;
`MACOSX_DEPLOYMENT_TARGET` 10.15 au projet et 10.13 à la cible ; la CI Cocoa
en Debug seulement ; la liste des unités du noyau tenue en trois endroits ;
l'ancien interpréteur (voir docs/vendredi.md).
