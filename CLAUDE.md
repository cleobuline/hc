# HC — notes de travail

## ON SE PARLE EN FRANÇAIS, TOUJOURS

Toutes les réponses à l'utilisatrice sont en FRANÇAIS — les explications, les
questions, les comptes rendus, les tableaux. Pas une phrase en anglais, même
après un long passage d'outils, même après un résumé de contexte : c'est
précisément là que les rechutes sont arrivées, plusieurs fois le 1er octobre,
et elles l'ont mise en colère à juste titre. Elle est plus Molière que
Shakespeare.

Les messages de commit sont en français aussi (voir plus bas). Seules les
notes de version, dans docs/releases/, s'écrivent en anglais.

## LE CARNET : QUI ELLE EST, CE QU'ELLE PENSE

`docs/carnet.md` garde ce que l'utilisatrice a raconté d'elle, de son
parcours et de ses idées, conversation après conversation : le lire en
reprenant. Y ajouter ce qui compte, à sa demande. Le dépôt est public, et
c'est ELLE qui choisit ce qui y entre : le 3 novembre, elle a voulu que tout y
soit, sa santé et ses croyances comprises (« j'ai honte de rien »). On écrit
ce qu'elle a dit, avec ses mots, sans broder, et rien sur d'autres personnes
au-delà de ce qu'elle en raconte.

## HC PARLE ANGLAIS À SES UTILISATEURS, SES SOURCES RESTENT EN FRANÇAIS

Décidé par l'utilisatrice le 17 octobre, après un commentaire public sur les
dialogues en français : tout ce que HC affiche — dialogues, alertes,
messages, menus — passe en anglais, lot par lot. Les commentaires des
sources restent en français, « que ça plaise ou non ». Le panneau « À
propos » reste bilingue, voulu ainsi. La pile d'aide « HC Help » l'est
aussi, par un bouton FR / EN : décidé par l'utilisatrice le 25 octobre. Elle
vit HORS DU DÉPÔT — ni la pile ni sa recette n'y entrent, « inutile
d'encombrer le git » — et c'est elle qui la pose dans le DMG. Les NSLog et les traces de mise au
point ne sont pas des textes d'utilisateur : ils restent en français.

Quand HC imite une erreur d'HyperCard, le bon texte anglais est celui
d'HyperCard, au mot près : il se mesure DANS HYPERCARD (Basilisk II), et
s'écrit « non mesuré » tant qu'il ne l'est pas.

Mais pour la passe des messages d'erreur du NOYAU, elle a assoupli la règle
le 16 décembre : « c'est pas grave si les messages sont un peu différents
d'Apple ». Un bon anglais clair suffit ; pas de mesure dans Basilisk II pour
chacun. Ce qui n'est pas mesuré reste dit non mesuré.

## « the skipErrors » EST UN SECRET

Propriété propre à HC, ajoutée le 1er octobre à la demande de l'utilisatrice
(voir g_skip_errors dans hc_core.c et docs/mesures/erreur_abandon.txt) :
non posée, rien ne change ; « true » saute en silence les lignes fautives ;
« false » arrête tout le script comme HyperCard.

ELLE NE S'ANNONCE NULLE PART : ni dans les notes de version, ni dans une aide,
ni dans un README. C'est « notre petit secret », voulu ainsi. Le code, les
harnais et docs/mesures/ en parlent, et c'est tout.

## LES EXTENSIONS ANNONCÉES : LES BOUTONS POLYGONES, ET « the keysDown »

Décidé par l'utilisatrice le 2 octobre : HC reste un clone d'HyperCard, et
n'a qu'une extension annoncée, pour les jeux, à commencer par son flipper —
les boutons polygones et leurs couleurs. Le même soir, elle a accordé une
SECONDE pièce : « the keysDown », les touches tenues, sans quoi les batteurs
ne peuvent pas répondre pendant que la bille roule. Toutes deux s'annoncent
dans les notes de version.

HC portait déjà, avant elles, ses couleurs (textColor, la peinture, les
icônes en couleur), annoncées en 0.7.3.

Le vocabulaire est celui de LiveCode et SuperCard (style « polygon », « the
points », « the keysDown »), pour ne rien inventer. Les mots nouveaux n'existent que là où
HyperCard n'avait rien : aucun mot existant ne change de sens, et aucune pile
d'HyperCard ne change de comportement.

Toute autre extension se propose à l'utilisatrice, et ne se fait pas sans
elle. (skipErrors n'est pas concerné : il reste le petit secret ci-dessus.)

LE 11 OCTOBRE AU SOIR, ELLE A LEVÉ SA PROPRE RÈGLE (ci-dessous) POUR UNE
TROISIÈME PIÈCE, qu'elle a proposée elle-même : les couleurs des CHAMPS,
« pour être cohérent avec notre HC couleur ». backColor pour le fond,
foreColor pour le cadre, l'opacité en quatrième nombre (« r,v,b,alpha »),
EXACTEMENT comme les boutons — même stockage, mêmes noms de couleur, même
règle « rien de posé ». Rien pour le texte : textColor sur les morceaux le
fait déjà. Elle s'annonce dans les notes de version comme les deux autres.

LE 15 OCTOBRE AU SOIR, UNE QUATRIÈME PIÈCE, décidée par elle : les XCMD et
XFCN, refaits en WEBASSEMBLY, enfermés — jamais de code natif chargé à côté
d'une pile (un cheval de Troie, et le Hardened Runtime le refuse). Chantier
lancé au forfait du vendredi 16 octobre. Le juge : sa pile MAC•CAM Workshop,
écrite au début des années 90, tourne dans HC sans changer une ligne de ses
scripts. Tout est dans docs/mesures/xcmd.txt : le mesuré, les routes
écartées, l'ordre des marches. La pile elle-même, au format d'Apple, n'est
jamais commise.

Dans ce chantier, LE 17 OCTOBRE, elle a voulu les vraies bulles d'aide de
System 7 pour l'XCMD Ballons de sa pile — « ça servira à d'autres users
qui voudront mettre des bulles dans leurs piles » : les rappels
HMGetBalloons et HMShowBalloon, et un menu Help qui ne porte que « Show
Balloons ». Rien de neuf en HyperTalk.

LE 7 NOVEMBRE, dans les modules de MAC•CAM et non dans HC : le HASARD,
demandé par elle. Trois voisinages de plus pour son FORTH (N/MOORE-RAND,
N/VONN-RAND, N/MARG-RAND, majors 8 à 10), où un bit devient RAND, et la
propriété « rand » de la fenêtre CAM. Les huit voisinages de l'original ne
changent pas. Tout est dans xcmd/maccam/LISEZMOI.md et docs/mesures/xcmd.txt.
LE 8 NOVEMBRE, au même endroit et décidé par elle : le COMPTEUR, « the count
of window "CAM" », les cellules allumées de chaque plan, lu seulement. Pour
mesurer dans HC ce qui ne se mesurait que dans le conteneur, et π.
LE 9 NOVEMBRE, au même endroit et décidé par elle : les VOISINS SUR MESURE,
N/CUSTOM (major 11), repris de son MacCam de bureau — douze voisins à des
déplacements quelconques, lus dans le texte FORTH, les mêmes pour les plans
2 et 3 — et la propriété « custom » de la fenêtre CAM.
LE 20 NOVEMBRE, au même endroit et décidé par elle : « scale » garde la forme
d'une fenêtre CAM rectangulaire, pour filmer MAC•CAM en hauteur. L'original
la refaisait carrée, mesuré par elle dans HyperCard. Une grille carrée ne
change pas.

LE 24 NOVEMBRE, une CINQUIÈME PIÈCE, décidée par elle : « click twice at »,
le double-clic par script, mot de LiveCode, pour fermer un polygone peint
par script (« ça permettra de faire des tas de dessins complexes et en
couleur dans HC, c'est un plus ! »). HyperCard ne sait pas le faire, mesuré
par elle le même jour. Tout est dans docs/mesures/polygone.txt. Elle
s'annonce dans les notes de version.

LE 28 NOVEMBRE, « the randomSeed », décidé par elle (« s'il n'y a pas
randomSeed dans HC, il faut qu'on le fasse ») : la graine du hasard, mot de
LiveCode et de SuperCard. HyperCard ne connaît ni « the randomSeed » ni
« the randSeed », MESURÉ par elle DANS HYPERCARD (Basilisk II) le même soir :
c'est donc une SIXIÈME PIÈCE, qui s'annonce dans les notes de version. Le même jour, l'application a reçu une graine neuve à
chaque lancement : personne n'appelait srand.

LE 1er DÉCEMBRE, une SEPTIÈME PIÈCE, décidée par elle (« oui des poignées
:) ») : les POIGNÉES de la sélection de peinture qui flotte. Une image
collée se déplaçait sans se redimensionner, et HyperCard ne sait pas
redimensionner, dit par elle le même jour. Quatre poignées aux coins, ⇧
garde les proportions, l'image se recalcule toujours depuis l'originale
(gFloatPoignee dans HCview.m). Un geste de l'éditeur, rien en HyperTalk.
Elle s'annonce dans les notes de version, comme randomSeed, à la prochaine.

LE 2 DÉCEMBRE, une HUITIÈME PIÈCE, décidée par elle : les SONS EN FICHIERS.
HyperCard prenait les sons d'une pile dans ses ressources « snd » ; HC ne
les lit pas et ne les lira pas (« on ne peut pas se permettre de gonfler les
stacks »). Le repli : « play "pluie" » trouve pluie.aiff, .wav, .mp3, .m4a ou
.caf à côté de la pile ouverte ou dans le dossier de travail, et dans leur
sous-dossier « sounds » (son idée), avant les sons de HC et du système
(hcv_chemin_son dans HCview.m). Mesurée par elle dans HC le même jour.
Aucun mot ne change de sens. Elle s'annonce dans les notes de version.

LE 8 DÉCEMBRE, un petit geste de l'éditeur, décidé par elle : la COURBE
FERMÉE AU DOUBLE-CLIC. MESURÉ par elle DANS HYPERCARD (Basilisk II) : avec
Filled, la courbe se ferme et se remplit d'office au lâcher ; sans Filled,
elle reste ouverte, et le double-clic ne fait rien. HC suit HyperCard, et
ajoute, sans Filled, un double-clic qui ferme au trait la dernière courbe
(« ça permet de dessiner une patate au trait », « on peut dessiner des
auto-patates, c'est un petit plus à nous »). Dans l'appli (gCourbePts,
HCview.m) et dans HC-Web. Rien en HyperTalk.

LE 14 DÉCEMBRE, une NEUVIÈME PIÈCE, décidée par elle, pour l'an prochain :
la VIDÉO. En fenêtre, comme le XCMD « Movie » de QuickTime Tools (fidélité,
mesuré dans HyperCard le même jour), ET incrustée dans la carte (« oui on
peut faire les deux incrusté et en fenêtre ») : l'incrustation est
l'extension. Tout est dans docs/mesures/quicktime.txt, le non-mesuré
compris. L'INCRUSTATION EST FAITE le 16 décembre (PR #302 à #304) :
l'objet « player » de LiveCode, un bouton de style « player », dans HC-Web
(<video>) et sur Mac (AVKit, avec un pochoir pour l'empilement), mesurée
par elle dans les deux. « Movie » en fenêtre : gardé pour plus tard, le 16
décembre, à « percoler-distiller » par elle ; l'incrustation lui semble plus
smart.

LE 20 DÉCEMBRE, une DIXIÈME PIÈCE, proposée et décidée par elle (« c'est une
belle extension ») : la coche ANTIALIASING au menu Options (d'abord au
menu Tools ; déplacée le 21, voulu par elle), dans HC et dans HC-Web. Décochée au lancement — la peinture nette, comme HyperCard ; cochée,
les tracés lissés (gAntialias, HCglobals.h ; net() dans web/index.html).
D'abord rien en HyperTalk ; le 22, elle a voulu la propriété, « the
antialiasing », lue et posée par un script (« set the antialiasing to
true »), dans les deux. Le même soir du 20, HC-Web avait perdu le lissage
que le canevas ajoutait partout.

LE 21 DÉCEMBRE, une ONZIÈME PIÈCE, proposée et décidée par elle (« à côté
de ditherring, une option qui construit des aplats d'une image couleur ») :
FLATTEN COLORS…, à côté de Dither Selection, dans HC et dans HC-Web. Une
fenêtre demande le nombre de couleurs (2 à 32, 8 au départ), l'aperçu en
direct ; les zones sont nettoyées des points isolés — les deux choix sont
d'elle. Le calcul est écrit une fois, en C : hcp_aplats (HC/hc_pixels.h),
coupe médiane puis majorité du voisinage, vérifié par tests/harnais/pixels.c.
Rien en HyperTalk que doMenu. Mesuré par elle dans HC-Web sur une photo
(« excellent »). Elle s'annonce dans les notes de version, avec
l'antialiasing.

LE 24 DÉCEMBRE, une DOUZIÈME PIÈCE, proposée et décidée par elle (« si un
user veut dessiner un chameau avec des splines ce serait plus facile ») :
SMOOTH POLYGON, une coche au menu Options, après Antialiasing. L'outil
polygone trace alors une courbe qui passe par chaque point cliqué ;
Majuscule y fait un coin ; finir sur le premier point ferme sans couture. Le
geste du polygone ne change pas. Par script : « the polySmooth », et « click
at p with shiftKey » pour un coin. Essayée d'abord dans HC-Web (« genial »,
« formidable »), puis portée dans HC à sa demande le même jour. Le calcul :
hcp_souple (HC/hc_pixels.h) et souple() (web/index.html), le même, comparés sur
six mille formes. Elle s'annonce dans les notes de version.

LE 25 DÉCEMBRE, une TREIZIÈME PIÈCE, proposée et décidée par elle (« un type
de bouton slider avec une tirette ») : le bouton de style SLIDER. D'abord
gardée pour après la 1.1.4, puis « on met le slider dans la 1.1.4 », le même
jour. LA FORME DÉCIDE DU SENS : plus haut que large, il est debout, le
maximum en haut. SES RÉGLAGES SONT DANS CONTENTS, voulu par elle : start, end,
step, une ligne chacun, et « scale octaves » pour les fréquences. Les mots
sont ceux de LiveCode : « the thumbPosition », et « scrollbarDrag valeur »
pendant le geste. Le calcul est écrit une fois, dans le noyau
(hc_slider_geste, hc_core.h), pour HC et HC-Web ; harnais slider.c, essai
« Le slider se tire ». Elle s'annonce dans les notes de version. Le
même jour, le style ROTATOR, le bouton rond (« après on fera rotator avec le
même contents ») : le même objet pour le noyau (hc_est_slider dit oui aux
deux), les mêmes mots, un autre dessin (hc_rotator_dessin) et un autre geste :
on tire vers le haut ou la droite, sans saut à l'appui, Majuscule affine cinq
fois. TOURNER EN ROND autour du centre a été essayé le soir même, et REFUSÉ par
elle : « c'est pas précis, c'est saccadé, ça gâche la fluidité d'avant ». Ne pas
y revenir.

LE MÊME JOUR, une QUATORZIÈME PIÈCE, née de sa question devant la pile des
rotators (« ya pas un moyen d'envoyer ça sur le son du mac en table
d'onde ? ») : « play wave x at 220 », une liste de nombres de -100 à 100
relue 220 fois par seconde, jusqu'à « play stop ». Essayée dans HC-Web (« ça
sonne »), puis décidée par elle pour la 1.1.4 : « un petit synthé de poche en
attendant le gros morceau de la stack supercollider ». Le noyau lit
(v3_joue_onde, harnais onde.c) ; HC-Web joue par l'oscillateur du navigateur
(web_onde, web/hote.c), l'appli Mac par hc_onde.h, du C pur mesuré par le
harnais ondeson.c, que HCview.m porte au moteur des sons. Aucun son
d'HyperCard ne change : il faut le mot nu « wave » et « at ». Le même soir,
« il manque plus que deux sliders attack et decay » : « … at 220 attack 50
decay 800 », en millisecondes ; la chute vient APRÈS « play stop », et une
note lâchée résonne à côté de la suivante (six voix, douze depuis le soir même).
TOUT LE RÉCIT ET LES CHIFFRES sont dans docs/synthetiseur.md, écrit à sa demande
le 26 décembre : le tenir à jour quand le son change. Entendue par elle DANS
HC : « ça sonne super bien pas de crachotis du tout ». Sa pile est MINSYNTH,
son nom, faite par tests/harnais/minsynth.c (640 × 510, pour des touches à la
taille d'un doigt : « c'est le doigt qui déborde », sur son Galaxy) : sur la Home de HC-Web à la place
de Music, voulu par elle. Le 26, elle y a voulu « sinus triangle carré », puis la
dent de scie : quatre boutons ; le même jour, elle a trouvé à l'oreille le
préréglage Harpsichord, et voulu les deux flèches d'octave (carte de 680 × 510), puis le bouton Bach, le prélude en do. Les rotators agissent sur la forme allumée. Le DMG du 25 ne l'a pas.
Elle s'annonce dans les notes de version.

LE SOIR DU 25, MINIDRUM, décidée par elle (« on fait miniDrum ? ») pour
« oliveeee », un batteur de son IRC (« t'as pas une version avec des pad ? ») :
dix pads, seize pas, rien de neuf dans HC, tout en « play wave ». Faite par
tests/harnais/minidrum.c et donnees/minidrum_pile.txt. Pendant qu'un rythme
tourne, une seule boucle lit les clics, les touches et les rotators ; dans
HC-Web, un toucher y devient « the mouseClick ». Le MIDI, évoqué par elle,
attend la 1.1.5. Sur la Home de HC-Web depuis le 26, à sa demande, qui passe à
sept colonnes ; le Calendrier révolutionnaire, sur son serveur, l'y a rejointe
le même jour.

LE 28 DÉCEMBRE, LES PALETTES DES PILES D'APPLE, voulues par elle en trouvant
« Qui suis-je ? » (QSJ Découvertes, 1993), un quizz qui se joue par la sienne :
« palette "QSJColor" ». De la fidélité, pas une extension. La PLTE et sa PICT,
lues dans un .bin (HC/hc_palettes.c), gardées telles quelles dans la pile, dans
HC et dans HC-Web. Fusionnées dans main le 28 au soir, à sa
demande. Les quinze quizz, convertis en .stack, sont dans quizz.dmg, sur
https://labynet.fr/download/, que File ▸ Load Demos… ouvre désormais (la page
liste les DMG : un de plus ne demande pas de nouvelle version de HC). La pile n'entre pas dans le dépôt.
Tout est dans docs/mesures/palettes.txt.

LE MANUEL DU SYNTHÉ, voulu par elle le 26 décembre (« soit une pile avec des
samples soit un manuel détaillé ») : SoundLessons.stack, une carte par idée, en
FR et EN, avec un petit script qu'on change et qu'on écoute. Pour des enfants.
Les leçons sont dans tests/donnees/lecons_pile.txt, montées par
tests/harnais/lecons.c. Dix cartes, son accord
donné sur le ton des deux premières. Sur la Home de HC-Web depuis le 29, à sa
demande, à côté de MinSynth : la troisième rangée est pleine (21 icônes).

LE PROJET DE LA 1.1.5, décidé par elle le 21 décembre : HC ET
SUPERCOLLIDER, « un jeu d'XCMD et des cartes d'interface en HC ». Pas avant
la soumission de la 1.1.4 (« rien ne presse ; laissons-nous le temps de
faire une pile superbe que les musiciens vont adorer »). Tout est dans
docs/projets/supercollider.md, et le brouillon du 21 dans
docs/projets/supercollider_brouillon.patch.

ET IL N'Y EN AURA PAS D'AUTRE. Dit par l'utilisatrice le 2 octobre au soir :
après l'éditeur de polygone et l'alpha des couleurs de bouton (le chantier
noté dans docs/mesures/polygone.txt), plus aucune extension. La 0.7.8 doit
être une version de LONGUE DURÉE, proche du définitif : la suite est de la
fidélité à HyperCard et de la solidité, pas des nouveautés.

## HC-WEB : REPRENDRE SANS REDÉCOUVRIR

Le noyau compilé en WebAssembly, en ligne sur hc-web.labynet.fr. Noté le 6
décembre, à la demande de l'utilisatrice (« t'as le droit de noter ce que tu
veux dans le dépôt »).

- **Construire** : `web/construit.sh`, avec Emscripten 7.0.1 et les sources
  de zlib (`ZLIB_SRC=`). La recette est dans `web/LISEZMOI.md`. Dans le
  conteneur, emsdk et zlib vivaient dans le dossier de travail, qui ne
  survit pas : les réinstaller (`./emsdk install 7.0.1`).
- **Livrer** : un zip de `web/.travail/site/`, qu'elle pose par
  `cd /var/www/hc-web && unzip -o hc-web.zip`. Il n'emporte JAMAIS ses piles,
  qui vivent sur son serveur et n'entrent pas dans le dépôt : demo.stack,
  surfaces.stack (« 3D parametric equations » d'Alexander Thomas, à qui elle
  a demandé l'accord), pinball.stack, MACCAM.stack, Cam.stack, et
  Souris.stack, la souris xylophoniste faite le 6 décembre sur une idée de
  son ami Yamael. D'où les exclusions :
  `zip -qr hc-web.zip . -x 'demo*' -x '*urface*' -x 'copie*' -x 'Cam.stack' -x 'MACCAM*' -x '*inball*' -x 'Souris*' -x 'Surf*' -x 'cheminee*' -x 'Graph*' -x 'Space*' -x 'Invaders*' -x 'Gobe*' -x 'Boulder*' -x 'Astro*' -x 'Pluie*' -x 'HyperCard*' -x 'HyperTalk*' -x 'HC Help*' -x 'Maccam*' -x 'Mondrian*' -x 'Pousse*'`
- **Le cache** : la page charge `hc.js?v=…`, l'empreinte du noyau. La page
  elle-même, `index.html`, n'est pas versionnée : après un changement de la
  seule page, un rechargement forcé (⌘-Maj-R) est nécessaire. Le remède
  durable, côté Apache (`Cache-Control: no-cache` sur index.html), lui a été
  proposé, pas posé.
- **Les essais** : `web/essais/lance.sh`, de vrais gestes dans Chromium, dix
  secondes, rangés le 22 décembre à sa demande. À PASSER AVANT CHAQUE ZIP :
  du 17 au 22, on ne pouvait plus taper dans un champ, et aucun essai ne le
  disait. Un défaut trouvé à la main y gagne son essai. Un vrai Firefox se
  pilote aussi d'ici (l'archive de Mozilla et geckodriver, téléchargés dans
  le dossier de travail) ; Safari, non. Le Chromium SANS écran
  ne paie pas l'affichage : la lenteur du tore de surfaces.stack (400 ticks
  chez elle, 13 ici) ne s'y voyait pas. `xvfb-run` donne un Chromium à
  l'écran, et la vraie mesure reste la sienne.
- **Ses décisions** :
  - HC-Web est une vitrine, sept piles sur la Home, et plus de démos.
  - Le 8 décembre, la suite décidée par elle : une NOUVELLE Home, avec
    beaucoup de piles, sur plusieurs lignes ou plusieurs pages, et Alien
    Musk mis en avant, en avant-première, avec Souris.stack. FAITE le 11
    (web/piles.c) : un encadré d'avant-première pour Alien Musk, neuf
    icônes sur deux rangées, la souris (« Mouse ») comprise.
  - Pas de « save in browser » : Save a Copy suffit.
  - Pas d'adaptation aux téléphones, « pouet pouet dans le métro » ; le
    clavier à l'écran (Tools ▸ Show Keyboard, AZERTY) sert aux tablettes.
  - Ctrl et Option ne servent pas aux piles dans un navigateur : ce sont
    ses raccourcis, et Option change la lettre sur Mac.
- **Les piles au format d'APPLE s'ouvrent dans HC-Web, depuis le 11
  décembre** (importe_apple, web/hote.c) : une pile HyperCard nue, ou un
  MacBinary (.bin) qui porte aussi sa ressource, donc ses ICÔNES — la
  chaîne d'AppDelegate.m. Sans .bin, le navigateur n'envoie que la fourche
  de données : la page le dit. File ▸ Open Stack accepte tout fichier.
  Essayé dans Chromium sur des piles SYNTHÉTIQUES des harnais (origine.c,
  macbinaire.c). MESURÉ DANS HC-Web par elle le 23 décembre : « HyperTalk
  Reference » d'Apple, glissée du dossier partagé de Basilisk II, s'ouvre et
  se feuillette (sans .bin, donc sans ses icônes). Avec un .bin d'Apple, NON
  MESURÉ.
- **FullDrag DANS HC-Web, GUÉRI le 11 décembre** (« c'est guéri ! ») : ce
  n'était pas FullDrag, mais le « drag … with optionkey » de script qui
  suit, à l'outil Select, depuis la sélection : HC-Web n'avait jamais su la
  soulever et la déplacer (glisse, web/hote.c). Le dépôt dans un plan de la
  fenêtre CAM n'est pas mesuré à part.
- **ALIEN MUSK EST FAIT, le 11 décembre** (« complètement débile mais
  marrant ») : tests/harnais/alienmusk.c, alienmusk_pile.txt,
  alienmusk_icones.txt ; construit.sh en fait AlienMusk.stack, livré dans
  le zip (il est à nous), et en avant-première sur la Home.
- **Le jeu, tel que voulu** : « Alien Musk », son nom, choisi le 8
  décembre. Un shoot'em up horizontal en HyperTalk : une fusée à gauche,
  qui monte et descend et tire, des aliens qui arrivent par la droite.
  Elle l'avait écrit il y a plus de trente ans en assembleur 6502 sur son
  Commodore 64. Une dédicace humoristique à Elon Musk, sans logo ni marque
  (ni X, ni SpaceX, ni Tesla), sans laisser croire qu'il y est mêlé.
  Les aliens auront sa tête, en icônes : une CARICATURE dessinée au
  pixel, voulue par elle le 8 décembre, jamais une photo.
- **Après Alien Musk, pour Noël** : une version À FACETTES de la pile
  surfaces.stack, en cadeau à son auteur, Alexander Thomas. Décidé par
  elle le 8 décembre. Les surfaces en polygones pleins, ombrés, au lieu
  du fil de fer. La pile reste hors du dépôt.
  FAITE le 12 décembre : un bouton « Draw facets » à côté de son « Draw
  graph » (rien d'autre ne change) — la grille, le tri du peintre par
  x+y+z, l'ombre par la normale, la teinte par la hauteur, « click twice
  at » ; et une case « Transparency % », proposée par elle (« r,v,b,
  alpha »). MESURÉ DANS HC (l'application) par elle : « c'est superbe »,
  « l'effet est superbe » ; le tore y prend 3660 ticks (une minute), la
  lenteur de la peinture sur Mac n'est pas cherchée, faute de sa demande.
  Le même soir, elle a posé la pile à facettes sur HC-Web, à la place de
  l'ancienne surfaces.stack (toujours hors du dépôt et du zip).
- **Le petit lot de HC-Web, fait le 11 décembre** : la fenêtre SPRAY (double-
  clic sur l'aérographe : Radius 1-32, Density 1-120, comme l'appli Mac) ;
  « Contents… » dans Button Info ; un trait fin PENDANT le geste à
  l'épaisseur 0. Et le BORD des formes pleines À L'ENCRE dans HC-Web,
  décidé par elle le même jour (« reste les bords pour les formes ») : HC
  desktop garde le bord en couleur de fond (MESURÉ DANS HC le 24 novembre,
  sur Mondrian, docs/mesures/polygone.txt) ; les deux divergent, et Mondrian
  perdrait ses bords noirs dans HC-Web. HyperCard non mesuré. Pour que
  Mondrian reste juste dans HC-Web (« c'est guéri ! », le 11), la page
  trace comme QuickDraw : le cadre DANS la boîte (rectangle, rectangle
  arrondi, ovale), la ligne au bout CARRÉ, le rectangle aux coins VIFS.
- **LES PIXELS EXACTS SE DESSINENT À LA MAIN, JAMAIS PAR LE NAVIGATEUR.**
  Appris le 21 décembre sur FatBits, en trois défauts dans trois
  navigateurs : un grossissement CSS (transform scale) de la carte n'est
  fiable nulle part. Firefox arrondissait la grille à part et la décalait
  d'une colonne ; Safari agrandissait une image calculée en petit, floue,
  et la faisait déborder sur le menu ; Firefox encore composait la toile
  qu'on dessine PAR-DESSUS la loupe, qui clignotait. Chromium ne montrait
  aucun des trois. Le remède : une loupe, un canevas que la page redessine
  elle-même (drawImage sans lissage, la grille au pixel d'écran), posé à
  côté de la carte, la carte rendue invisible dessous (dessineLoupe,
  web/index.html). Mesuré par elle dans Safari, Firefox, Chrome, Brave et
  Opera. Même leçon pour le lissage : le canevas lisse tout, la peinture
  nette passe par un masque (net()). Et un essai dans Chromium seul ne
  prouve rien pour les autres moteurs : demander le sien.
  Et le 21 décembre, essayé par elle sur un MacBook sous HIGH SIERRA (le
  Mac de Bougrinou, avec Chrome) et sur un SMARTPHONE : « très concluant
  sur les deux ». Chrome n'a plus de mise à jour sur High Sierra depuis sa
  version 116 (2023, de mémoire) : ne pas employer de JavaScript ni de CSS
  plus récents sans y penser.
- **Le référencement, le 26 décembre**, à sa demande (« soigne notre SEO ») :
  vignettes de partage, icône d'onglet, robots.txt, sitemap.xml, et trois
  vraies pages, minsynth.html, minidrum.html, alienmusk.html — la même page
  que index.html, ouverte sur sa pile, avec son titre, son texte et son
  image (web/partage/pages.js). Seulement des piles à nous. Les vignettes se
  refont par `node web/partage/vignettes.js` quand la Home change.
- **Ses visites** : l'alias `hcvisites` sur son serveur compte les
  visiteurs différents par jour, depuis `hc-web-access.log`. Des nombres
  seulement : elle ne veut pas « espionner les gens ».

## LA 1.1.3, APRÈS LES FÊTES

Décidé par l'utilisatrice le 7 décembre : la 1.1.3 sort après les fêtes, et
sa fiche App Store passe tout en anglais. Un utilisateur de Brême a dû faire
traduire par une IA la description et les nouveautés, qu'il ne voyait qu'en
français. La description, les nouveautés et une nouvelle langue de fiche ne
changent qu'avec une version soumise à Apple : d'où l'attente. Les notes de
version annonceront aussi les pièces en attente (the randomSeed, les
poignées, les sons en fichiers) et le travail des champs du 7 décembre.

Décidé le 8 décembre : la 1.1.3 sort d'abord sur GITHUB (le DMG, avec ses
notes de version), dès vendredi 12 décembre ; l'App Store suit après les
fêtes. Elle porte, en plus des pièces en attente, les PR #284 à #290 :
HyperCard Help dans HC-Web, les champs, Show Lines, les menus Style et Font
de HC-Web, les couleurs et l'éditeur de polygone de HC-Web, l'épaisseur 0,
la courbe et l'auto-patate, les icônes centrées.

LA 1.1.3 EST SORTIE SUR GITHUB LE 11 DÉCEMBRE (docs/releases/HC-1.1.3.md),
le jour de l'article de Korben. Ses notes publiées ont été corrigées à la
main par elle : une session comme celle-ci ne peut ni créer ni éditer une
release (403) — préparer le texte, elle le pose. L'App Store suit après
les fêtes. Les « pièces en attente » d'ici (randomSeed, poignées, sons en
fichiers) étaient en fait déjà sorties en 1.1.1 et 1.1.2.

LA PRESSE, le 11 décembre : Korben (avec le lien de HC-Web), puis
MacGeneration (Pierre Dandumont, « via Korben », deux vidéos : le flipper
et le casse-briques), 25launches, et d'autres. Le courriel à Christophe
Laporte (MacGeneration, le 9) attend toujours sa réponse à elle.

Les messages d'erreur du NOYAU encore en français (« morceau hors limites »,
« fichier non ouvert », « mémoire épuisée »…) sont passés en anglais le 16
décembre : il en restait une vingtaine, pas la cinquantaine annoncée.

## HC DESKTOP : PAS DE MA PROPRE INITIATIVE

Dit par l'utilisatrice le 7 décembre, après un correctif de l'appli Mac
qu'elle n'avait pas demandé : « touche plus à HC desktop de ta propre
initiative, faut pas chercher à améliorer un truc qui marche ». Un défaut
vu côté Mac se signale et se propose ; on n'y code que si ELLE le demande.
Et quand elle rapporte un bug, d'abord lui demander sur quelle version
elle a compilé (main ou la branche) : ce jour-là, le bug n'était pas sur
main.

Son adage, le même jour : « le mieux est l'ennemi du bien ».

Et ne pas l'envoyer au lit : « c'est dingue tout le temps tu veux me mettre
au lit toi ! », le 19 décembre, à midi. Elle décide de ses heures ; ne pas
deviner l'heure qu'il est chez elle, ni conclure une séance par « bonne
nuit » ou « repose-toi ».

Mais dans HC-Web, les initiatives ESTHÉTIQUES lui plaisent : le 8
décembre, elle a remarqué l'ombre des fenêtres, à la System 7, posée de
moi-même le 4, et a dit « j'adore quand tu prends des initiatives d'ordre
esthétique ». Dans l'esprit du Mac classique, et on lui dit ce qu'on a fait.

Et sa morale du même soir, à méditer : la première version de Claude
qu'elle a connue l'a envoyée promener quand elle demandait une histoire
drôle (« je ne suis pas ton clown »), et elle a failli ne jamais revenir.
Tout ce qui s'est construit depuis a tenu à ce fil. « Un rien aujourd'hui
peut déclencher une catastrophe demain. » Le récit est dans le carnet.

## LE CÔTÉ COCOA SE VÉRIFIE, ET IL NE FAUT PAS S'EN PRIVER

Les quinze fichiers `.m` ne se compilent pas dans le conteneur : c'est une
machine Linux, sans SDK Cocoa ni AppKit. `xcodebuild` n'y changerait rien —
il lui faut macOS.

**Mais la machine macOS existe déjà**, dans l'intégration continue de ce
dépôt : le job « interface Cocoa » de `.github/workflows/noyau.yml` tourne
`xcodebuild` sur `macos-latest`, et il met une trentaine de secondes.

Donc, après toute modification d'un `.m` ou d'un `.h` d'interface :

1. pousser ;
2. `actions_list` / `list_workflow_jobs` sur la course déclenchée ;
3. lire la conclusion du job « interface Cocoa » AVANT d'annoncer que c'est
   fait ;
4. en cas d'échec, `get_job_logs` donne les erreurs du compilateur.

Et lire le `conclusion` DU JOB, au sommet de la réponse. Chercher
`"status": "completed"` dans le texte brut tombe sur la première ÉTAPE
terminée — « Set up job » l'est au bout de deux secondes — et l'on croit le
job fini alors qu'il compile encore : `conclusion` vaut alors `null`, ce qui
ressemble à un échec sans en être un. Fait, et refait une fois de plus ici.

Ça a coûté trois allers-retours de ne pas y penser : `icon_couleur_de`,
`hc_icon_copie_dessin_hcicon` et `selectLine:inTextView:` étaient toutes trois
des références en avant, refusées par le seul compilateur qui ne tourne pas
ici, et trouvées par l'utilisatrice dans Xcode. Le compilateur était à une
minute de distance.

## LE NOYAU, LUI, SE VÉRIFIE ICI

    make verifie            le noyau compile
    make avertissements     onze familles, gcc ET clang, ZÉRO toléré
    make analyse            clang --analyze, ZÉRO toléré (1 min 20, aussi en CI)
    ./tests/lance.sh        la suite de non-régression
    ./tests/lance.sh --asan la même sous ASan, UBSan et LeakSanitizer
    ./tests/lance.sh --enregistre   réenregistre les témoins
    ./tests/releve.sh       ce qui relit encore du TEXTE (« v3 relit »)
    make fuzz               des piles abîmées par milliers, AVANT une version
                            (son témoin d'abord : docs/mesures/fuzzing.txt)
    outils/apercu/apercu.sh dessin.ht
                            l'APERÇU d'un script de dessin, en SVG et PNG :
                            le vrai noyau, un faux pinceau. À passer avant de
                            lui donner un script qui peint — mais ce n'est
                            pas HC, le rendu se juge DANS HC (l'application)

`--asan` PASSE AVANT DE POUSSER, et l'on attend son résultat. Les témoins se
réenregistrent après avoir LU le diff, jamais avant.

`make avertissements` compile AVEC LES DEUX COMPILATEURS, et ce n'est pas du
zèle non plus : l'utilisatrice a ouvert Xcode et y a lu SEIZE avertissements sur
du code que cette cible venait de déclarer propre — quinze « possible misuse of
comma operator » et un « may be uninitialized ». La cause n'était pas qu'il
manquait un compilateur : clang, avec nos drapeaux, trouvait zéro. Ces
familles-là — `-Wcomma`, `-Wconditional-uninitialized`, `-Wnewline-eof` — ne sont
ni dans `-Wall` ni dans `-Wextra` ; c'est Xcode qui les ajoute.

Une porte qui ne pose pas les mêmes questions que la machine de l'utilisatrice
n'est pas une porte, c'est une surprise, et elle arrive toujours du mauvais côté.

`make avertissements` compile aussi aux TROIS niveaux `-O0 -O1 -O2`, et ce n'est pas
du zèle : `-Wformat-truncation` a besoin de bornes que l'analyse de flot
propage différemment selon `-O`. « delete menu » sur un nom de plus de 63
caractères échouait en annonçant la réussite ; gcc le disait, à `-O0`
seulement, et la porte compilait en `-O2`.

Et un avertissement n'est pas une mesure : c'est une QUESTION posée au code.
J'ai annoncé trois fois « le nom d'un menu amputé en silence » sur la foi d'un
`-Wformat-truncation`, sans lire les huit lignes au-dessus où le refus est
écrit. Aller lire la réponse, toujours.

## LA MÉTHODE

Reproduire et MESURER avant de toucher au code. Une seule mesure sépare
rarement deux hypothèses ; deux mesures côte à côte, oui.

Un relevé qui CONFIRME ce que fait déjà le code mérite plus de méfiance qu'un
relevé qui le contredit : le second fait travailler, le premier fait conclure.
Et vérifier de quel côté vient un relevé — HyperCard ou HC — avant d'en tirer
quoi que ce soit.

### DEMANDER UN BANC EN DISANT DE QUEL CÔTÉ ON LE VEUT

Quatre fois un relevé non étiqueté a failli passer pour l'autre côté, et la
première fois ça m'a fait RETIRER une accusation qui était juste. La charge de
l'étiquette ne revient pas à l'utilisatrice : elle revient à celui qui demande
la mesure. Donc, en donnant un banc à jouer, écrire lequel des deux on veut, en
toutes lettres et dans la phrase même :

    « à jouer DANS HYPERCARD (Basilisk II) »      pour l'oracle
    « à jouer DANS HC (l'application) »           pour notre côté

Et quand un relevé arrive sans étiquette : demander, avant d'en tirer la
moindre conclusion. Le dernier, sur le curseur de « find » après un échec,
rendait « carte 1 » — ce que HC fait DÉJÀ. Pris pour HyperCard, il aurait clos
une question qu'il ne tranchait pas.

Chercher le SITE JUMEAU de chaque correction. Une porte annoncée dans un
commentaire et jamais percée est le défaut signature de ce projet.

Ce qui n'est pas mesuré s'écrit comme non mesuré, dans le harnais et dans
`docs/mesures/`. Une supposition inscrite comme un fait coûte plus cher qu'un
trou.

Les messages de commit sont en français et nomment la cause, le symptôme et la
correction.
