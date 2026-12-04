# Le plan du vendredi 4 décembre

Noté le 3 décembre au soir, à la demande de l'utilisatrice, pour que la
session suivante reparte d'ici. Elle a dit : « demain on attaque fort un
audit sérieux et approfondi, et le HC-Web ».

## Le matin : l'audit

1. **L'ancien interpréteur (v1).** `./tests/releve.sh` le dit : la v3 fait
   presque tout, mais 24 harnais sur 345 essuient encore un refus repassé à
   l'ancien code, et 5 relisent du texte. Les formes connues : `request`,
   `reply`, `picture`, `import paint`, `tabKey`, `returnKey`, et des appels de
   fonctions inconnues ou mal formées. Le chemin, voulu par elle : les faire
   passer en v3, ou les refuser avec le texte MESURÉ d'HyperCard ; prouver que
   plus rien n'y passe ; supprimer morceau par morceau, tests, ASan et zéro
   avertissement après chaque morceau. Elle a dit : « si c'est trop
   dangereux, on laisse comme ça » — on mesure d'abord, on décide après.
   La raison qui compte pour elle : un fork qui ouvre `hc_core.c` trouve deux
   interpréteurs, et c'est déroutant.
2. **Le code neuf de la semaine**, et ses sites jumeaux : les sons en
   fichiers (`hcv_chemin_son`), « Where is stack » (`v3_pile_demandee`),
   `openStack` dans la fenêtre vierge (`AppDelegate.m`, deux sites), les
   poignées (`gFloatPoignee`), la PR #249 de Patrick (`Hcdocument.m`).
3. **Les messages encore en français** que HC affiche : en faire la liste,
   pour les mesurer dans HyperCard. Déjà connus : « go : pile introuvable »
   (après l'annulation du panneau), « Où est le fichier « … » ? » d'`open
   file`.
4. **Les piles de l'Internet Archive** (archive.org/details/hypercardstacks,
   donnée par EtherNet) : un échantillon, déballé dans le conteneur, JAMAIS
   commis ; ouverture, analyse des scripts, et la liste de ce qui coince. Le
   « 99,7 % » du README est à définir (la seule réserve de Chris Pirillo).

## L'après-midi : HC-Web

Sa maison : **hc-web.labynet.fr** (HTTPS, `application/wasm`). La preuve de
concept est dans `outils/navigateur/` (la boîte de message), et la peinture
par script tourne déjà sur hc.labynet.fr/peinture.html (l'hôte de l'aperçu
compilé en WebAssembly : le SVG de la rosace est identique, octet par octet,
à celui du noyau natif). Emscripten s'installe par emsdk ; zlib se compile
depuis ses sources (le port d'Emscripten se télécharge sur github.com/madler,
refusé par le proxy).

1. Ranger la partie web dans `web/`, à côté de `HC/`. Même dépôt : un seul
   noyau, les mêmes tests.
2. Afficher une vraie carte : fond, boutons, champs, dessin, en couleur.
3. La rendre cliquable : un clic, `mouseUp`, le script.
4. Plus tard : Home et ses icônes (`go to stack` va chercher la pile sur le
   serveur), les sons, MAC•CAM (ses modules sont déjà en WebAssembly ; il
   faut relier leurs rappels au noyau par JavaScript, au lieu de WAMR).

À corriger en passant, relevé le 2 décembre : la page de peinture additionne
le compteur de formes d'un dessin à l'autre (apercu.c ne le remet pas à zéro),
et dit « 0 shapes » au lieu de « script introuvable » quand un `.ht` manque.
Et dans HC-Web, chaque `speak` attendra la fin du précédent : deux paroles
mêlées ont fait planter Firefox.

## Pour les notes de la prochaine version

Citer **Patrick Bores** (#221, #249, et ce qui suivra) et **Frédéric
Rinaldi** (l'XFCN FullDrag, 1990-1992, refait dans `xcmd/exemples/`). Ils
sont dans le panneau « À propos » depuis le 3 décembre. Annoncer aussi la
PR #249 : suspendStack et resumeStack ne partent plus au changement
d'application, comme dans HyperCard (mesuré par Patrick).
