# HC et SuperCollider — le projet de la 1.1.5

Noté le 21 décembre, à la demande de l'utilisatrice : « on attaquera ce
projet ambitieux après la soumission de la 1.1.4, rien ne presse, ce sera
la 1.1.5 ; laissons-nous le temps de faire une pile superbe que les
musiciens vont adorer ».

## L'idée

Des cartes d'interface dans HC, qui pilotent SuperCollider : un clavier,
des curseurs, des boutons de sons. L'idée de départ venait de moi (une
interface pour SuperCollider) ; la forme est la sienne : **un jeu d'XCMD et
des cartes d'interface en HC** (« une idée de toon »). Les XCMD étaient la
manière d'HyperCard de s'étendre sans toucher au langage : aucun mot
nouveau en HyperTalk, la fidélité reste entière.

SuperCollider : https://github.com/supercollider/supercollider (logiciel
libre, James McCartney, 1996). L'utilisatrice l'a sur son Mac et
« bricole avec de temps en temps » ; pas la dernière version, ce qui ne
gêne pas : le format OSC du serveur ne bouge plus.

## Comment

SuperCollider écoute des messages **OSC** (Open Sound Control) en UDP.
Trois pièces :

1. **Une seule porte nouvelle dans HC** (ce serait la douzième pièce) : un
   rappel `SendOSC(octets, n, port, délai_ms)` prêté aux modules, qui envoie
   un datagramme UDP **à 127.0.0.1 par défaut** — un module ne parle
   qu'aux logiciels de la machine, ou du réseau local si on le règle
   (voir plus bas, décidé le 21 décembre), jamais à Internet. Le délai laisse une
   note s'arrêter seule après sa durée. Le même chemin que les bulles
   d'aide : le kit (`xcmd/hc_xcmd.c`, `HC_RAPPEL`), WAMR (`HC/hc_wasm.c`,
   une `Demande` D_OSC, la signature `"(*~ii)i"`), le noyau
   (`hc_module_osc`, bornes vérifiées une fois), l'hôte (`HcHost.osc`).
2. **Le module `supercollider.wasm`**, écrit avec le kit :
   - `SCNote 440, 0.2, 1` — une note (fréquence ou nom « A4 », volume,
     durée en secondes) avec le synthé « default » : `/s_new`, puis
     `/n_set gate 0` après la durée ;
   - `SCStart "default", "freq", 220`, `SCSet "freq", 330`, `SCStop` — un
     son tenu, réglé en jouant (les curseurs) ;
   - `SCStopAll` — `/n_set 1 gate 0`, tout le groupe relâché en douceur ;
   - `SCSend "/s_new", …` — le message OSC brut, pour les connaisseurs ;
   - `SCPort 57110` ; les XFCN `SCNoteNum("A4")` (69) et `SCFreq("A4")`
     (440) ;
   - si l'envoi échoue (HC-Web), le dire dans « the result ».
   Le module fabrique lui-même les octets OSC : un cœur en C pur
   (`osc_coeur.c`), vérifié octet par octet par un harnais natif, et le
   module de bout en bout dans `tests/harnais/xcmd.c`, avec un faux hôte.
3. **La pile d'instruments**, en HyperTalk, à nous : un clavier, des
   curseurs (fréquence, volume, durée, filtre), des sons, une carte
   « Read me » pour démarrer. Le cœur du projet : prendre le temps.

## Côté Mac et App Store

- L'hôte Cocoa : un `sendto` UDP vers 127.0.0.1, `dispatch_after` pour le
  délai. Quelques lignes.
- Le bac à sable : la permission `com.apple.security.network.client` dans
  `HC/HC.entitlements`, qui ne passe qu'avec une version soumise à Apple —
  la 1.1.5. Demandé par elle le 21 décembre : « si on cause sur le réseau
  local, on n'a pas besoin de l'autorisation d'Apple ? » — à ma
  connaissance si : le bac à sable bloque toute connexion sortante sans ce
  droit, même vers 127.0.0.1 (NON MESURÉ ; à vérifier sur son Mac, un
  premier essai sans le droit le dira). C'est une case dans Xcode
  (Signing & Capabilities ▸ App Sandbox ▸ Outgoing Connections), un droit
  courant, qu'il faut justifier en une phrase à l'examen d'Apple. Parler à
  d'AUTRES machines du réseau local demanderait en plus la permission
  « Réseau local » de macOS, demandée à l'utilisateur : le projet s'en
  passe, il ne parle qu'au Mac lui-même.
- **DÉCIDÉ PAR ELLE LE 21 DÉCEMBRE : les deux, au choix.** Elle testera
  avec SuperCollider sur son AUTRE MacBook. Donc : par défaut ce Mac
  (127.0.0.1), et une adresse du réseau local qu'on règle par un XCMD
  (`SCHost "192.168.1.20"`), LIMITÉE AUX ADRESSES PRIVÉES (10/8,
  172.16/12, 192.168/16, et 127/8) — jamais Internet. Ce qui change :
  le rappel prend une adresse en plus du port, et vérifie la plage dans
  HC (hc_module_osc), pas dans le module ; la permission « Réseau local »
  de macOS (NSLocalNetworkUsageDescription dans Info.plist, une phrase
  montrée à l'utilisateur la première fois) ; et côté SuperCollider,
  accepter les messages venus d'ailleurs — `s.options.bindAddress =
  "0.0.0.0";` avant `s.boot;` (de mémoire, NON MESURÉ ; par défaut le
  serveur n'écouterait que sa propre machine). Le brouillon du 21 ne
  connaît que 127.0.0.1 : à reprendre sur ce point.
- HC-Web : PAS DE SUPERCOLLIDER, décidé par elle le 21 décembre : « ça
  n'a pas de sens d'imaginer HC-Web piloter SuperCollider, faudrait que les
  gens téléchargent et fassent tourner le logiciel ». Le projet est pour
  l'appli seule. (Un navigateur n'envoie d'ailleurs pas d'UDP.)

- **UN DMG SPÉCIAL**, idée d'elle le 24 décembre : « une dmg spéciale avec
  SuperCollider dedans et notre jeu de stacks, ça va faciliter les choses ».
  Un seul téléchargement, à côté du DMG ordinaire ; pas pour l'App Store. À
  vérifier avant, rien n'est fait :
  - la licence : SuperCollider est sous GPL, HC sous MIT. Livrés côte à côte,
    en deux applications qui se parlent, SuperCollider intact, avec sa licence
    et l'adresse de ses sources : c'est l'usage, à relire dans la GPL ;
  - prendre leur application telle qu'ils la publient et la signent, sans la
    modifier ; la notarisation du DMG avec elle dedans n'est pas essayée ;
  - la version pour Intel et pour Apple Silicon, le macOS minimum, le poids ;
  - prévenir l'équipe de SuperCollider, par politesse ;
  - le premier lancement : qui démarre le serveur de son, et comment HC sait
    qu'il tourne.

## Ce que dit la référence du serveur

Lu dans `HelpSource/Reference/Server-Command-Reference.schelp` du dépôt de
SuperCollider, le 21 décembre :

- `/s_new` : nom du synthé, numéro (-1 : le serveur le choisit, mais on ne
  peut plus l'adresser ensuite), action d'ajout (0 en tête du groupe, 1 en
  queue, 2 avant, 3 après, 4 remplace), cible, puis des paires nom-valeur ;
- `/n_set` : numéro, puis des paires ; sur un groupe, s'applique à tous ses
  nœuds ;
- `/n_free` : arrête net, au risque d'un clic.

NON MESURÉ, de mémoire, à confirmer au premier essai chez l'utilisatrice :
le port du serveur démarré depuis sclang (57110 ; sclang lui-même 57120),
le groupe 1 par défaut, et le synthé « default » (contrôles `out`, `freq`,
`amp`, `pan`, `gate` ; il se libère quand `gate` passe à 0). Le serveur
doit être démarré (`s.boot;` dans l'éditeur de SuperCollider) pour que
« default » soit chargé.

## Le brouillon

Le 21 décembre, avant que l'utilisatrice ne remette le projet à la 1.1.5,
une première passe avait été écrite : la porte dans HC (crochet de l'hôte,
`hc_module_osc`, le rappel WAMR, le kit) et le cœur du module
(`osc_coeur.c` : l'encodage OSC, les nombres, les notes, la fréquence sans
`pow`). Le code de HC a été remis comme avant ; le brouillon est gardé tel
quel dans `supercollider_brouillon.patch` (`git apply` depuis la racine).
Il n'est ni compilé en module, ni testé, ni relu : un point de départ, pas
un acquis.

## La méthode, voulue par elle

Dite le 21 décembre : « faut pas se précipiter, faire comme avec HC, pas à
pas, des petits pas, des tests, des trucs simples au départ, genre
connecter quelques oscillateurs, jouer une séquence, ensuite brancher un
LFO sur les oscillateurs, etc. ; de proche en proche monter un système
propre et bien pensé ». Et la veille de cette note : « la pile
SuperCollider, c'est un gros projet qui doit être mûrement pensé ».

Donc, dans l'ordre, chaque marche essayée et entendue par elle avant la
suivante :

1. un oscillateur qui sonne, depuis un bouton ;
2. quelques oscillateurs ensemble ;
3. une séquence jouée ;
4. un LFO branché sur les oscillateurs ;
5. de proche en proche, le reste — ce que la pile doit être se décide en
   chemin, avec elle, et pas d'avance.

## Idées, au fil du remue-méninges

Quinze jours de remue-méninges devant nous, dit par elle le 21 décembre.

- **Les formes d'onde dessinées à la souris** : « ce sera l'étape plus loin,
  quand on maîtrisera les oscillateurs, les notes, le LFO » (le 21
  décembre). Pas avant.
- **Le rêve, dit par elle le même soir** : « si on réussit la pile
  SuperCollider, on aura des tas de musicos qui vont s'y intéresser ; s'ils
  peuvent construire des instruments à la souris, les brancher ensemble,
  séquencer, HC va se retrouver vite sur les ordis de DJ ». Construire,
  brancher, séquencer : l'horizon, à atteindre marche par marche.
- **Une base de données d'instruments dans la pile**, dit par elle le même
  soir : « si les musicos peuvent se créer des bases de données
  d'instruments dans la pile, c'est déjà super ». Le métier d'HyperCard :
  une carte par instrument, ses réglages dans des champs, qu'on feuillette,
  qu'on retrouve par « find », qu'on copie et qu'on partage avec la pile.
- **Le but, dit par elle le même soir** : « on prépare ça pour le prochain
  festival SuperCollider ; on ira en Angleterre ou ailleurs faire une démo
  live ». La rencontre de la communauté s'appelle le SuperCollider
  Symposium ; sa prochaine date et son lieu : NON VÉRIFIÉS.
- **Des morceaux algorithmiques, pondus par des scripts HyperTalk** : « vers
  la fin du projet », dit par elle le même soir. Le script compose — le
  hasard (the randomSeed, sixième pièce, pour rejouer un morceau à
  l'identique), des règles, des automates cellulaires — et SuperCollider
  joue. La dernière marche, pas la première.
- **Pour la démo du festival, un avatar animé de Claude**, dit par elle le
  même soir (« on te fera un avatar animé ») : un personnage à nous,
  inventé, dessiné au pixel en icônes et animé dans une pile, comme les
  aliens d'Alien Musk — sans logo ni marque. Il pourrait battre la mesure
  sur le morceau. Et elle a proposé le mode vocal de l'interface de Claude,
  pour parler au public pendant la démo.

- **Un slider**, le 24 décembre : « on fera un xcmd slider ça manque à HC ».
  DÉCIDÉ PAR ELLE le même soir, pour la rentrée : le deuxième des trois
  chemins ci-dessous, « un type de bouton slider avec une tirette pour
  faciliter les réglages ». Dans l'appli et dans HC-Web, comme le player.
  1. l'XCMD : aujourd'hui, un module de HC dessine dans SA fenêtre, qui flotte
     à côté de la carte, pas dans la carte ;
  2. un bouton de style nouveau, comme le « player » : posé dans la carte, il
     s'enregistre avec elle et parle à son script pendant qu'on le tire.
     LiveCode a cet objet, sous le nom de scrollbar, et ses mots ;
  3. sans rien ajouter à HC : deux boutons et « on mouseStillDown ». Assez pour
     le premier jour, et pour savoir ce qu'il faut vraiment.
  À quoi il servira, dit par elle : « modifier la fréquence, le mixage, changer
  un filtre sur la bande passante, élargir ou rétrécir un filtre ». D'où deux
  échelles à prévoir : droite pour le mixage, et par octaves (exponentielle)
  pour les fréquences, où l'oreille compte en rapports et non en hertz.
  Puis, le même soir : « et pourquoi pas un type de bouton potentiomètre ».
  Proposé : le même objet sous deux allures, la tirette et le bouton rond,
  avec les mêmes réglages (minimum, maximum, valeur, échelle) et les mêmes
  messages. Un script passerait de l'un à l'autre sans changer. À décider.
  LE SLIDER EST FAIT le 25 décembre, et il entre dans la 1.1.4, décidé par
  elle. Bornes et pas dans Contents (« start », « end », « step »), « scale
  octaves » pour les fréquences, et la forme du bouton décide du sens. Puis,
  le même jour : « après on fera rotator avec le même contents » — FAIT aussi :
  le bouton rond, un style « rotator », les mêmes réglages, thumbPosition et
  scrollbarDrag.
  « On va commencer comme HC, un simple bouton, et ça va finir avec des tas
  d'oscillateurs, de LFO, de filtres », dit par elle le même soir.

## Les premières mesures, DANS SUPERCOLLIDER, sur son Mac

Le 21 décembre, la dernière version de SuperCollider téléchargée par elle
(numéro : non relevé). `x = { SinOsc.ar(440, 0, 0.2) }.play;` sonne —
« ça fait un la, on se croirait au téléphone » : une sinusoïde pure.
`Synth(\default, [\freq, 440])` est resté muet au premier essai, la cause
non établie (le serveur pas encore prêt, le plus probable). Le port, le
bindAddress et les réglages du synthé « default » : pas encore relevés.
La carte « Read me » devra dire : démarrer le serveur, attendre « server
ready », puis jouer.
- **Envoyer les instruments depuis HC**, demandé par elle le 21 décembre
  (« on peut pas uploader la définition d'un instrument depuis HC ? »),
  après l'exemple « Acid309 » d'otophilia (une boîte à rythmes et une basse
  acide, ses SynthDef et une grille de 16 pas, ~dseq). OUI, compilée : le
  serveur reçoit une définition déjà COMPILÉE par `/d_recv` (les octets
  d'un fichier .scsyndef) ou la charge d'un chemin par `/d_load`. Compiler
  le TEXTE d'un SynthDef est le métier de sclang, pas du serveur : on la
  compile une fois dans SuperCollider (`SynthDef(...).writeDefFile`), et
  HC envoie le fichier — rangé à côté de la pile, comme les sons en
  fichiers (huitième pièce), par exemple dans un dossier « synthdefs ».
  `/d_recv` marche aussi vers l'autre MacBook ; `/d_load`, sur le même Mac
  seulement. Un datagramme UDP plafonne à 65 507 octets, une définition en
  fait quelques kilo-octets. Le format .scsyndef, le comportement de
  `/d_recv` : NON MESURÉS, à vérifier dans la référence et chez elle.
  Et la grille ~dseq est une carte rêvée : 16 colonnes × 5 lignes de
  boutons. Les sons d'otophilia ne s'emploient qu'avec sa licence ou son
  accord.

## Le MIDI, dans le même chantier (décidé le 26 décembre)

Décidé par elle (« oui on fera ça après la soumission de la v 1.1.4 »). Elle
n'a pas de clavier MIDI : l'idée retenue est d'abord de faire SORTIR des
notes de HC, pour jouer d'un autre logiciel (GarageBand, une batterie), et
non d'en recevoir. MiniDrum, la souris xylophoniste et MAC•CAM en seraient
les premiers musiciens.

Rien n'est essayé ni mesuré. À vérifier le jour venu :

- sur Mac, le gestionnaire IAC (« Configuration audio et MIDI ») comme câble
  virtuel, pour essayer sans matériel ;
- un téléphone Android branché en USB comme clavier d'entrée ;
- dans HC-Web, Web MIDI : quels navigateurs, et avec quelle permission ;
- les mots HyperTalk : regarder d'abord ce que faisaient les XCMD de
  l'époque (HyperMIDI) avant d'inventer. Le vocabulaire se décide avec elle.

Le dessin d'une ENTRÉE MIDI sur Mac, exposé le 26 décembre à sa question
(« comment tu comptes t'y prendre pour le pooling des octets midi ? »), et non
décidé : CoreMIDI appelle, sur son fil, avec l'heure de chaque note ; l'appel
ne fait que ranger dans un tampon circulaire, sans verrou ; HyperTalk le vide,
par un message au repos, ou à la demande dans une boucle, comme « the
mouseClick » et « the keysDown ». C'est la mécanique d'Olivier Koechlin pour
le Musicologue : une interruption à la milliseconde et un tampon circulaire.
À surveiller : le retard entre le doigt et le son, notre moteur versant
environ 70 ms d'avance.

LE PREMIER ESSAI, le 27 décembre, par elle : un Galaxy en clavier MIDI, par
USB, sur son Mac (Monterey), avec l'appli « MIDI Keyboard » de Mobileer.
- Le téléphone doit être en mode USB « MIDI » (Product ID 0x686c, et non
  0x6860), écran déverrouillé ; débranché, il repart en transfert.
- Lu par un petit programme CoreMIDI en C (MIDIPortConnectSource), et par une
  page Web MIDI dans Chrome, qui joue l'orgue et le clavecin de MinSynth.
  Firefox et Chrome, seuls, voyaient le port et ne recevaient rien ; les deux
  jouent quand le programme C écoute en même temps. Cause NON TROUVÉE : le
  programme réveille une liaison que les navigateurs laissent dormir. À
  essayer avec un vrai clavier USB, qui n'a peut-être pas ce caprice.
  ÉCLAIRCI le 28, par elle : Firefox joue avec ou sans le programme C, à
  condition d'être OUVERT APRÈS le branchement. Il ne cherche les claviers
  qu'à son démarrage. La règle : brancher, mettre l'USB sur MIDI, puis ouvrir
  le navigateur. Chrome n'a pas été refait seul.
- Un paquet peut porter PLUSIEURS messages (« 90 37 40 80 35 40 »).
- La force de frappe est toujours 64 : l'écran ne la sent pas.

L'ORDRE, convenu avec elle le 27 décembre (« soyons sage alors, attendons le
5 janvier ») :
1. soumettre la 1.1.4 à Apple ;
2. MinSynth en MIDI, d'abord dans HC-Web, puis dans HC ;
3. SuperCollider ensuite.

Pour MinSynth en MIDI, il faut : un mot HyperTalk pour lire les notes (À
DÉCIDER AVEC ELLE : un message à la carte, une fonction qu'une boucle
interroge, ou les deux) ; plusieurs notes tenues à la fois dans « play wave » ;
la force de frappe ; et, dans la pile, une touche qui appelle ce qu'appelle le
piano. Les outils de l'essai sont dans docs/projets/midi/ : midi.c, qui écoute
dans le Terminal, et essai-midi.html, qui joue Organ et Harpsichord en accords.
Son oreille, avec Chrome : « ya pas de retard audible ».

MINSYNTH, LES REMARQUES D'UN MUSICIEN à qui elle l'a montré, le 27 décembre.
Rien n'est décidé ; à trier avec elle après la soumission de la 1.1.4.
- (FAIT, sauf Speed) Les noms : Cycles -> Harmonic, Speed -> Frequency, Decay -> Release. (Decay
  agit après « play stop » : c'est bien un release. Speed n'est pas la hauteur
  entendue : elle vaut Cycles x Speed.)
- Tone, LFO, Tremolo et FM se comprennent mal. « LFO » n'en est pas un : c'est
  un sinus dessiné DANS la table, donc accordé à la note. Un vrai LFO, dans le
  temps, ferait le tremolo (volume) et le vibrato (hauteur).
- Un ADSR complet.
- (FAIT) Bach n'allume plus une autre octave quand la note sort du clavier.
- (FAIT, sans le cadre) Bach et Sound s'excluent : un cadre « Autoplay », Off, Drone, Bach.
- Les boutons de forme ne restent pas noirs quand un réglage change l'onde.
- Le clavier de l'ordinateur et les flèches existent déjà : il ne les a pas
  trouvés, rien ne les annonce.
- Le dessin : une carte plus large, un fond, un cadre « Presets », un logo, un
  clavier avec du relief et plus de touches.

LA BOUSSOLE, dite par elle le 28 décembre au soir : « je veux faire une belle
pile pour initier les jeunes à la synthèse, simple à utiliser, qui fait des
beaux sons ». Et « entièrement scriptable, avec un beau manuel interactif »,
sur tablette, ChromeOS, iOS, Android, Mac, Linux et Windows (NON MESURÉ : le
son sur iPhone, iPad et Windows ; entendu ailleurs, docs/synthetiseur.md). Quand deux idées se disputent la place, c'est cette
phrase qui tranche.
UNE CARTE PAR MODULE, dit par elle devant Surge XT et ses cent curseurs :
« nous on a l'avantage des cartes, on peut diviser l'interface en modules
clairs et simples à comprendre ». L'onde, le volume dans le temps, le LFO, la
FM : chacun sa carte, le même son qui passe de l'une à l'autre.
LA COBAYE EST UNE MAMIE : « je veux qu'une mamie comme moi puisse faire une
musique originale sans se prendre le chou au milieu d'une centaine de boutons
microscopiques ». Un bouton dont elle doit demander le rôle est un bouton raté.
LE FILTRE, noté avec son accord, sur une remarque de Pody (« ça s'apprend, la
synthèse soustractive, tu devrais commencer par ça ») : un seul gros bouton,
sourd d'un côté, brillant de l'autre, qu'on tourne pendant que la note sonne.
MinSynth n'en a pas ; il est à écrire dans le moteur. L'ordre des cartes :
l'onde, le filtre, le volume dans le temps, le tremblement, la FM, le clavier.
LE MODÈLE À REGARDER : le Korg MS-10 (fin des années 70), montré par Pody le 29
décembre. Un oscillateur, un filtre, un ampli, une enveloppe, un générateur de
modulation, un clavier : ce sont nos cartes, dans le même ordre. Et sur sa
façade, le TRAJET DU SON est dessiné, boîte après boîte, avec des flèches. À lui
prendre : ce petit plan, en haut de chaque carte, la boîte où l'on est allumée.
Sa baie de câbles, version mamie : trois boutons qui disent ce que le LFO fait
trembler, « volume », « hauteur », « brillant ». La vraie baie, avec des fils à
tirer, irait dans supercollider.stack. Rien de tout cela n'est décidé.
PLUSIEURS SYNTHÉS DANS LA PILE, décidé par elle le même soir, devant le Minimoog
(1970), autre photo de Pody : « on pourra faire des cartes différentes avec
différents modèles plus ou moins basiques, c'est la force de HC ». Du plus simple
au plus riche, sur le MÊME moteur : MinSynth, puis un petit à la MS-10 (un
oscillateur, le trajet dessiné), un à la Minimoog (trois oscillateurs, un
mélangeur, le filtre ; un panneau qui se lit de gauche à droite), un FM à deux
opérateurs. Le moteur doit donc savoir PLUSIEURS OSCILLATEURS PAR NOTE : à
prévoir dès la polyphonie. Des noms et des dessins à nous, « à la manière de » :
ni les marques, ni les logos, ni la façade copiée.
L'INSPIRATION, trouvée par elle le 29 (« c'est inspirant ça ») : le synthé à la
Minimoog de Jasper Bernaers, dans le navigateur,
https://jasperbernaers.com/virtual-minimoog-style-analog-monosynth/ : trois
oscillateurs, le filtre, deux enveloppes, le MIDI. À lui prendre, en IDÉES
seulement : une phrase sous chaque préréglage (« a triangle with a little breath
noise »), la courbe du filtre dessinée et vivante, un « Play demo », un guide en
cinq gestes. Ce qu'on fait autrement : vingt-cinq boutons sur un écran chez lui,
six au plus par carte chez nous, et le script à lire derrière.
POUR COMPOSER, proposé, à essayer avec elle : un réglage « facile » à cinq notes
(pentatonique), où rien ne sonne faux ; une boucle sur laquelle on rejoue ; un
bouton pour garder sa musique.

LA LISTE DE JANVIER, telle qu'arrêtée avec elle le 27 décembre au soir. Pas
avant le 5, et sans se presser : la 1.1.5 est pour le début de l'été.
(LA TRÊVE FINIT LE 3 JANVIER, et non le 5 : avancée par elle le 29 décembre.)
1. La 1.1.4 chez Apple. Rien dans HC avant cela.
2. LE MIDI : lire les notes (le mot HyperTalk se décide avec elle), en tenir
   plusieurs à la fois, sentir la force de frappe. midi.c est le point de
   départ.
   Proposés le 29 décembre, à percoler, RIEN N'EST DÉCIDÉ : les messages
   « midiNoteOn note, force » et « midiNoteOff note », comme mouseDown ; « the
   midiKeys », les notes tenues, pour les boucles ; et nommer une voix, « play
   wave w at hz as note », puis « play stop note ». Sans « as », rien ne change.
   Le moteur mêle déjà douze voix (les notes lâchées) : il ne sait seulement
   pas en TENIR plus d'une. La page d'essai y arrive parce que chaque touche y a
   son oscillateur.
3. LE SON, dans le même coin du moteur, donc dans le même élan :
   - un ADSR. « play wave » n'a que l'attaque et le relâcher : tenue, une note
     reste à fond, et le clavecin sonne comme un orgue. Il manque Decay et
     Sustain. ATTENTION : le mot « decay » de « play wave » est aujourd'hui le
     relâcher ; choisir les mots avec elle, sans casser les piles qui
     l'emploient (MinSynth, MiniDrum, Sound Lessons, la souris) ;
   - un vrai LFO, dans le temps : tremolo sur le volume, vibrato sur la
     hauteur, et la molette de modulation d'un clavier.
4. MINSYNTH EN GRAND : la carte plus large, un cadre pour les préréglages, un
   clavier avec du relief et plus de touches. Redit par elle le 28 : « on
   agrandira la page pour loger un plus grand clavier, faire varier la
   fréquence FM et trémolo ». Donc un bouton de vitesse pour le trémolo et un
   pour la FM, à côté de leur dose.
   Et le même soir : « on va faire un mini DX7 ». Deux opérateurs pour
   commencer : le rapport entre les deux (juste ou bancal, pour les cloches),
   la dose, et une enveloppe SUR LA DOSE, le « ding » d'un piano électrique.
   ATTENTION : « play wave » relit une table à la note, et ne sait donc faire
   que des rapports justes ; un rapport bancal demande de calculer dans le
   temps, comme le vrai LFO. À faire dans le même élan. Le nom « MiniDX »
   n'est que proposé.
5. SUPERCOLLIDER, sur le MacBook sous High Sierra (3.13.0 « legacy »), par le
   réseau de la maison. Le 28 au soir, elle se demande s'il en faudra un :
   « on aura carrément pas besoin de SuperCollider, partis comme on est ». Puis,
   une heure plus tard : « ensuite on fera supercollider.stack pour les
   initiés ». Donc APRÈS la pile des jeunes, et pour un autre public.

## Les boutons de la FM et du trémolo (2 janvier 2027)

Voulu par elle : « il faudra pour la fm faire un bouton frequnce et un bouton
profondeur ainsi que pour le tremolo ». Deux rotators par module, les mêmes
deux gestes : la fréquence, la profondeur.

Proposé, pas décidé : pour la FM, compter la fréquence en RAPPORT de la note
(1, 2, 3…) et non en hertz, pour que le son reste le même d'un bout à l'autre
du clavier (la leçon de Bell et Siren) ; pour le trémolo, en hertz, de 0,1 à
20 environ, le même à toutes les notes.

## MINSYNTH NE CHANGE PAS (2 janvier 2027)

Décidé par elle : « je tient a ce qu'on garde minsynth inchangé , on fera une
autre pile plus grande pour loger l'ADSR et les boutons ». L'ADSR, le filtre,
la FM et le trémolo vont donc dans une NOUVELLE pile, plus grande, qu'elle a
nommée le même jour : LABYSYNTH (« va pour LabySynth »). Ni la pile MinSynth ni sa recette
(tests/harnais/minsynth.c) ne bougent, et ce qu'on ajoute au moteur ne doit
pas changer son son : ses essais le diront.
