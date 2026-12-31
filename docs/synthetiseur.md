# Le synthétiseur de HC

Tout ce qui a été fait les 25 et 26 décembre 2026 pour que HC fabrique ses
sons : les mots nouveaux, le moteur, les piles, les réglages de touche, les
mesures, et ce qui reste à essayer. Écrit à la demande de l'utilisatrice, le
26 décembre, depuis les sources et l'historique du dépôt.

Un chiffre de ce document vient d'un harnais, d'un essai dans un navigateur
ou de son oreille à elle ; ce qui n'a pas été mesuré est dit non mesuré.

1. [Comment c'est arrivé](#1-comment-cest-arrivé)
2. [Vue d'ensemble](#2-vue-densemble)
3. [La tirette et le bouton rond](#3-la-tirette-et-le-bouton-rond)
4. [« play wave »](#4--play-wave-)
5. [Le moteur, sur Mac](#5-le-moteur-sur-mac)
6. [Le moteur, dans HC-Web](#6-le-moteur-dans-hc-web)
7. [MinSynth](#7-minsynth)
8. [MiniDrum](#8-minidrum)
9. [Les autres piles qui en sont nées](#9-les-autres-piles-qui-en-sont-nées)
10. [Jouer au doigt](#10-jouer-au-doigt)
11. [Ce qui a été essayé et retiré](#11-ce-qui-a-été-essayé-et-retiré)
12. [Les vérifications](#12-les-vérifications)
13. [Non mesuré, et limites connues](#13-non-mesuré-et-limites-connues)
14. [Où sont les choses](#14-où-sont-les-choses)
15. [Quatre exemples à copier](#15-quatre-exemples-à-copier)
16. [La suite](#16-la-suite)

---

## 1. Comment c'est arrivé

Rien de tout cela n'était prévu. Les heures sont celles des commits, en temps
universel : une heure de plus à Paris.

| Quand | Ce qu'elle a demandé, ou dit | Ce qui en est sorti |
|---|---|---|
| 24 déc., 22 h 41 | un slider, pour la future pile SuperCollider | une note de projet, pour la 1.1.5 |
| 25 déc., 13 h 54 | « on met le slider dans la 1.1.4 » | le bouton de style **slider** |
| 14 h 09 | « après on fera rotator avec le même contents » | le bouton de style **rotator** |
| 14 h 50 | « ya pas un moyen d'envoyer ça sur le son du mac en table d'onde ? » | **`play wave`**, à l'essai dans HC-Web |
| 15 h 05 | « ça sonne » | `play wave` dans l'appli Mac |
| 15 h 22 | « ça sonne super bien pas de crachotis du tout » | la première mesure à l'oreille, dans HC |
| 15 h 36 | « il manque plus que deux sliders attack et decay » | l'**enveloppe**, six voix, et la pile **MinSynth** |
| 15 h 54 à 16 h 11 | les touches muettes sur son Galaxy, puis « un très bref instant », puis le texte qui se sélectionne | le jeu **au doigt** |
| 16 h 13 | « c'est le doigt qui déborde » | une carte de 640 × 510, des touches deux fois plus hautes |
| 18 h 18 et 18 h 24 | « un peu faible, et ton xylophone ressemble plus à une flûte » | la **frappe**, douze voix, plus de volume |
| 20 h 51 à 21 h 07 | le geste en rond : « c'est saccadé » | essayé, puis retiré |
| 23 h 22 | « on fait miniDrum ? », pour un batteur de son IRC | la pile **MiniDrum** |
| 23 h 37 | « les petits pads couleurs se mettent pas à jour » | chaque pad montre ses seize pas |
| 26 déc., 8 h 08 | « on ajoute sinus triangle carré ? » | trois **formes d'onde** dans MinSynth |
| 13 h 35 | « ok on ajoute la dent de scie » | la quatrième, **Saw** |
| 13 h 41 | « j'ai trouvé un clavecin !!! » | le préréglage **Harpsichord**, le sien |
| 13 h 50 | « deux flèches à droite et à gauche pour transposer d'une octave » | les **flèches d'octave** |
| 14 h 10 | « t'as plus qu'à nous faire un bouton séquence de prélude de Bach, t'avais qu'à pas en parler !!! » | le bouton **Bach** |

Son résumé : « je suis partie juste de l'idée d'un slider, ça a fini en mini
Moog :) ».

---

## 2. Vue d'ensemble

```
   un script HyperTalk
        │   calcule une liste de nombres, de -100 à 100
        ▼
   play wave liste at 220 attack 5 decay 800
        │
        ▼
   le NOYAU (hc_core.c) lit et vérifie la ligne
        │   appelle play_wave(table, n, hz, attaque, chute)
        ├──────────────────────────┐
        ▼                          ▼
   l'appli Mac                 HC-Web
   hc_onde.h, du C pur         l'oscillateur du navigateur
   puis AVAudioPlayerNode      (PeriodicWave, Web Audio)
```

Trois idées tiennent l'ensemble :

- **HC ne connaît aucun instrument.** Il lit des nombres, en boucle. Le
  timbre, c'est le script qui le calcule, et il reste ouvert à qui veut le
  changer.
- **Aucun fichier son.** MinSynth et MiniDrum n'en livrent pas un seul.
- **Aucune pile d'HyperCard ne change.** Les mots nouveaux n'existent que là
  où HyperCard n'avait rien.

---

## 3. La tirette et le bouton rond

Deux styles de bouton, `slider` et `rotator`, dans l'appli Mac et dans
HC-Web. Pour le noyau, c'est le même objet : mêmes réglages, mêmes mots, un
autre dessin et un autre geste.

### Les réglages, dans Contents

Voulu par elle : une ligne chacun, dans n'importe quel ordre.

| Ligne | Effet | Sans elle |
|---|---|---|
| `start 20` | la valeur de départ, à gauche ou en bas | 0 |
| `end 2000` | la valeur d'arrivée, à droite ou en haut | 100 |
| `step 10` | le pas | un nombre rond, d'environ un centième de l'étendue |
| `scale octaves` | les valeurs s'espacent comme l'oreille entend les fréquences ; les deux bornes doivent dépasser zéro | une échelle ordinaire |

Un bouton qui devient slider avec un Contents vide reçoit `start 0`,
`end 100`, `step 1`, pour montrer quoi écrire. `start` peut être plus grand que
`end`. Une ligne qui ne se comprend pas s'ignore.

### Les mots

Ce sont ceux de LiveCode.

- **`the thumbPosition of button "x"`** se lit et se pose. La valeur posée est
  bornée et calée sur le pas, et n'envoie pas de message.
- **`scrollbarDrag valeur`** arrive au script chaque fois que la valeur change
  sous la main.
- **`mouseUp`** arrive au lâcher, où que soit la souris.

### Le dessin et le geste

- **Le slider : la forme décide du sens**, dit par elle. Plus large que haut,
  il est couché ; plus haut que large, il est debout, le maximum en haut. Un
  clic sur la tirette la prend sans la bouger ; un clic à côté la fait venir.
- **Le rotator** tourne sur 270 degrés. On ne le tourne pas en rond : on tire
  vers le **haut** ou la **droite** pour monter, sur 150 points pour toute la
  course. Rien ne saute à l'appui. **Majuscule** affine cinq fois.
- **Les couleurs** existantes servent : `foreColor` pour les traits,
  `backColor` pour la tirette, `hiliteColor` pour la part déjà parcourue.

Le calcul est écrit une seule fois, dans le noyau (`hc_slider_geste`,
`hc_slider_dessin`, `hc_rotator_dessin`), pour que la tirette soit au même
endroit sur Mac et dans le navigateur.

---

## 4. « play wave »

```
play wave <liste> at <tours par seconde> [attack <ms>] [decay <ms>]
play stop
```

| Partie | Ce qu'elle accepte |
|---|---|
| la liste | de 2 à 4096 nombres, séparés par des virgules, des espaces ou des retours ; au-delà de ±100, ils sont ramenés à ±100 |
| `at` | combien de fois par seconde la liste est relue : plus de 0, jusqu'à 20 000 |
| `attack` | le temps de montée, en millisecondes, de 0 à 60 000 ; 20 si l'on n'en dit rien |
| `decay` | le temps d'extinction **après** `play stop`, mêmes bornes ; 20 si l'on n'en dit rien |

`attack` et `decay` se donnent dans n'importe quel ordre. Tout accepte des
variables et des expressions : `play wave x at 440 / 2`.

### Comment elle se comporte

- **Elle dure jusqu'à `play stop`.** Elle se tait aussi à ⌘-., et quand on
  quitte sa pile.
- **Un second `play wave` pendant qu'elle sonne** change la table et glisse
  vers la nouvelle hauteur, sans couper ni claquer. C'est ce qui permet de
  déformer un son en tirant un bouton.
- **Après `play stop`**, la note s'éteint en `decay` millisecondes pendant que
  la suivante commence. Il y a **douze voix**.
- **La frappe** : `play wave` suivi aussitôt de `play stop`. Si l'attaque ne
  dépasse pas 50 ms, elle s'achève, puis la note s'éteint. Sans cette règle,
  la note était coupée avant d'avoir sonné. Plusieurs frappes partent au même
  instant, donc on peut empiler des sons : c'est ainsi que MiniDrum fait une
  caisse claire.
- **`the sound` n'en parle pas**, sinon `wait until the sound is "done"`
  attendrait toujours.

### Ce qui ne change pas

Il faut le mot nu `wave`, une expression, **et** le mot `at`. Tout le reste
garde le sens d'HyperCard :

| Ligne | Ce qu'elle fait |
|---|---|
| `play "wave"` | joue le son nommé wave |
| `play wave` | idem |
| `play wave "c4 e4"` | joue la mélodie avec le son wave |
| `play "wave" x at 220` | une mélodie, comme avant |

### Les messages d'erreur

- `a wave is a list of 2 to 4096 numbers, from -100 to 100`
- `expected a number of times per second, up to 20000`
- `expected milliseconds, from 0 to 60000`

Un hôte sans moteur d'onde met `Can't play a wave here` dans `the result`.

### Un piège

Écrire `attack (a + b)`, avec une parenthèse juste après le mot, se lit comme
un appel de fonction. Mettre le calcul dans une variable d'abord.

---

## 5. Le moteur, sur Mac

`HC/hc_onde.h` : 186 lignes de C pur, incluses par `HCview.m`. Elles sont à
part pour une raison : un claquement ou une note fausse se mesurent dans un
harnais, pas à l'œil dans une interface.

**Les nombres ne se jouent pas tels quels.** Relue vite, une courbe anguleuse
contient des sons trop aigus pour la sortie, et ils se replient en bruits
parasites. Le moteur décompose donc la table en harmoniques (Fourier), ne
garde que celles qui tiennent sous la moitié de la fréquence de sortie, et la
recompose sur 8192 points lisses.

| Réglage | Valeur |
|---|---|
| points de la table recomposée | 8192 |
| harmoniques, au plus | 1024, et jamais plus que la moitié des points |
| fondu d'une table à la suivante | 256 échantillons, en gardant la phase |
| glissement de la hauteur | constante de temps de 10 ms |
| attaque la plus brève | 2 ms |
| chute la plus brève | 20 ms |
| forme de la chute | exponentielle : un millième du volume au bout de `decay` |
| attaque qui s'achève toujours (la frappe) | 50 ms ou moins |
| volume d'une voix à 100 | 0,6 du plein |
| voix | 12 |
| au-dessus de 0,7 | le son se tasse (`tanh`) au lieu de s'écrêter |

Quand les douze voix sont prises, la nouvelle note prend la plus éteinte.

**Le port à la sortie** (`HCview.m`, `cocoa_play_wave`) ne calcule rien. Il
remplit trois tampons d'avance de 1024 échantillons, à 44 100 par seconde :
un réglage s'entend donc avec 70 millisecondes de retard au plus.
`AVAudioSourceNode` ferait mieux, mais il demande macOS 10.15, et HC va
jusqu'à 10.13. Quand on tire un bouton, les réglages arrivent plus vite que
la file ne les sert : seul le dernier compte, sauf si un `play stop` est passé
entre les deux, car c'était alors une vraie note.

**Au réveil, il attend les autres.** Rapporté par elle dans HC, le 26
décembre : « pourquoi le son Kick fait boudoum en 2 coups ». Quand rien ne
sonnait, les 70 millisecondes d'avance se remplissaient dès la première onde,
et les trois autres du tambour arrivaient après. Il laisse maintenant 15
millisecondes aux ondes lancées ensemble pour arriver, puis il démarre. Le
DMG du 25 décembre porte encore le défaut ; HC-Web ne l'a jamais eu.

---

## 6. Le moteur, dans HC-Web

`web/hote.c`, `web_onde`. Le navigateur fait le travail : la table devient des
harmoniques, puis une `PeriodicWave` donnée à un `OscillatorNode`. Les mêmes
nombres qu'au-dessus sont repris : volume 0,6, frappe à 50 ms, douze voix,
2 et 20 ms au plus court, le tassement au-dessus de 0,7 (`WaveShaperNode`).

Deux précautions :

- le volume d'une voix au milieu de sa montée est **calculé**, et non demandé
  au navigateur, car chacun répond à sa façon et le son claquait ;
- un navigateur refuse tout son avant un geste. Une pile qui joue en s'ouvrant
  depuis un lien direct demande donc un clic.

---

## 7. MinSynth

![MinSynth](../web/partage/minsynth.png)

Le synthétiseur de poche. Son nom est d'elle. La pile est fabriquée par
`tests/harnais/minsynth.c`, livrée dans le DMG de la 1.1.4 (sans les formes
d'onde, ajoutées le lendemain) et en ligne sur
<https://hc-web.labynet.fr/minsynth.html>.

**L'onde verte qu'on voit est celle qu'on entend.** Le même calcul remplit la
liste donnée à `play wave` et les points du polygone vert.

### Les commandes

| Commande | Étendue | Au départ | Ce qu'elle fait |
|---|---|---|---|
| **Sine, Triangle, Square, Saw** | l'un des quatre | Sine | la forme de base |
| **Sound** | allumé ou éteint | éteint | la note tient sans qu'on touche au clavier |
| **Speed** | 5 à 440, en octaves | 55 | tours par seconde, hors clavier |
| **Attack** | 5 à 2000 ms, en octaves | 20 | la montée |
| **Release** | 20 à 5000 ms, en octaves | 200 | la résonance après le lâcher |
| **Harmonic** | 1 à 40 | 8 | combien de périodes tiennent dans l'écran |
| **Volume** | 0 à 100 | 85 | l'amplitude |
| **Phase** | 0 à 360 | 0 | le décalage de départ |
| **Tone** | 0 à 100 | 0 | ajoute les harmoniques 3 et 5 |
| **LFO** | 1 à 8 | 1 | combien d'ondulations lentes dans l'écran |
| **Tremolo** | 0 à 100 | 60 | l'ondulation creuse le volume |
| **FM** | 0 à 100 | 30 | l'ondulation tord la fréquence |

### Le calcul

L'écran compte 231 points ; `u` va de 0 à 1 d'un bord à l'autre. Le dernier
point se dessine sans se jouer, puisqu'il répète le premier.

```
lent = sin(2π · LFO · u)
t    = 2π · (Harmonic · u + Phase/360) + (FM/10) · lent
y    = forme(t) + (Tone/100) · (sin(3t)/3 + sin(5t)/5)
y    = y · 0,8 · Volume · (1 − Tremolo/200 · (1 + lent))
```

La **forme** se calcule sur la place `p` dans la période, de 0 à 1 :

- **Sine** : `sin(t)` ;
- **Triangle** : `4 · |((p + 0,75) mod 1) − 0,5| − 1` ;
- **Square** : `0,7` puis `−0,7`. À hauteur égale, un carré est bien plus fort
  qu'un sinus : il est joué un peu moins haut ;
- **Saw**, la dent de scie : `0,8 · (2 · ((p + 0,5) mod 1) − 1)`, qui monte en
  pente et retombe d'un coup. Elle porte toutes les harmoniques, paires
  comprises : le son des cuivres et des basses de synthétiseur.

**L'astuce de Harmonic.** La table contient plusieurs périodes, et tout l'écran
est relu en boucle. La note entendue vaut donc `Harmonic × tours par seconde`,
et l'ondulation lente `LFO × tours par seconde`. Quand on joue au clavier,
la pile divise la note par Harmonic pour rester juste. Avec beaucoup de cycles,
l'ondulation est lente et s'entend comme un vibrato ; avec peu, elle devient
elle-même un son, et l'on obtient des cloches et des robots.

### Les préréglages

| | Harmonic | Tone | LFO | Tremolo | FM | Attack | Release |
|---|---|---|---|---|---|---|---|
| **Whistle** | 1 | 0 | 1 | 0 | 0 | 60 | 150 |
| **Reed** | 1 | 100 | 1 | 0 | 0 | 30 | 100 |
| **Bell** | 8 | 0 | 2 | 40 | 22 | 5 | 3000 |
| **Robot** | 4 | 80 | 1 | 100 | 60 | 5 | 60 |
| **Siren** | 16 | 20 | 3 | 0 | 100 | 800 | 1200 |
| **Harpsichord** | 8 | 82 | 6 | 85 | 71 | 9,63 | 1850 |
| **Organ** | 1 | 100 | 1 | 0 | 13 | 30 | 100 |

**Harpsichord est d'elle**, trouvé à l'oreille le 26 décembre en tournant les
boutons (« j'ai trouvé un clavecin !!! »). Il part de la dent de scie, avec la
Phase à 150. Une attaque brève, une foule d'harmoniques et une longue chute :
c'est une corde pincée.

**Organ est d'elle aussi**, trouvé le lendemain (« je l'ai, l'orgue ») : c'est
Reed, la FM poussée à 13. Il ne tremble pas et tient tant qu'on tient la touche.

Les cinq autres reviennent au sinus, dont ils sont faits, et à la Phase 0,
comme Organ. On peut cliquer sur une autre forme juste après.

**Harmonic y est toujours 1, 2, 4, 8 ou 16.** Entendu par elle le 29 décembre :
« entre les différents presets les gammes ne sont pas les mêmes ». Dès que la
FM ou le LFO s'en mêle, l'oreille ne suit plus la note du bouton mais le tour
entier de la table, Harmonic fois plus grave. À 8, c'est trois octaves : la même
note. Bell était à 7 et Siren à 20 : un la y sonnait entre si et do, et fa. Les
intervalles restaient justes, tout l'air était décalé. Mesuré par le spectre de
la table ; Robot et Harpsichord sonnent deux octaves plus bas, gardés ainsi.

### Le clavier

Deux octaves, de do3 à do5 (C3 = 130,81 Hz), une note à la fois, avec les
notes lâchées qui résonnent.

- **À la souris ou au doigt**, on glisse d'une touche à l'autre sans lâcher.
- **Au clavier de l'ordinateur**, de do3 à mi4 : `Q S D F G H J K L M` pour les
  blanches, `Z E`, `T Y U`, `O P` pour les noires. Sur un QWERTY, `A`, `W` et
  `;` prennent la place de `Q`, `Z` et `M`.
- **Les deux flèches**, à gauche et à droite du piano, déplacent tout le clavier
  d'une octave, de −2 à +2 : de do1 à do7. Les flèches du clavier de
  l'ordinateur font de même. L'octave se lit sous les boutons ronds, et une
  flèche pâlit quand elle est au bout. Voulues par elle le 26 décembre ; la
  carte est passée de 640 à 680 points pour leur faire place.
- `the keysDown` dit quand une touche est vraiment lâchée, ce qu'HyperCard ne
  savait pas dire.
- Une touche lâchée hors du piano se tait aussi.

### Bach

Le bouton **Bach** joue le *Prélude en do* du premier livre du *Clavier bien
tempéré* (BWV 846) en entier : 35 mesures, 549 notes, deux minutes environ.
Les touches s'allument toutes seules, comme sur un piano mécanique ; celles qui
sortent des deux octaves n'en allument aucune.

Il commence toujours au clavecin, voulu par elle (« au clavecin c'est une
tuerie !!! »), et tout reste vivant pendant ce temps : les
boutons ronds, Attack, Release, les formes, les préréglages, et les flèches, qui
transposent Bach. Un clic ailleurs, ou sur Bach, l'arrête. Une seule boucle
HyperTalk tient le temps et lit les clics, comme dans MiniDrum. Dans Chromium,
une note tombe toutes les 217 ms, à 12 ms près au pire.

La partition est au bout du script de la carte, une ligne par mesure, en
numéros de notes : on peut y écrire autre chose.

### Claude : « H, C »

Demandé par elle le 27 décembre : « et si tu nous faisais une composition à
toi, qu'on ajouterait à côté du bouton Bach ? ». Bach signait ses œuvres B, A,
C, H ; en notation allemande H est le si, et C le do. HC a donc sa signature :
**si, do**. Le motif est à la voix du haut presque partout ; le si frotte
contre la basse et se résout sur le do. Six notes par mesure, trente mesures
en la mineur et do majeur, 186 notes, 55 secondes, sur les cloches (Bell) au
départ. Les deux dernières notes, seules, signent. Tout ce qui est vivant
pendant Bach l'est aussi pendant Claude.

### Ce qu'un musicien a fait changer

Elle l'a montré à un musicien, qui a répondu le 27 décembre. Quatre de ses
remarques sont dans la pile, choisies avec elle :

- **les noms** : Cycles est devenu Harmonic, et Decay, Release. Il agit quand
  on lâche la note : le mot « decay » de « play wave » n'a pas changé ;
- pendant un air, une note **hors du piano** n'allume plus la même note dans
  une autre octave ;
- **Bach, Claude et Sound s'excluent** : un clic sur l'un arrête l'autre et
  joue ;
- une ligne sous le piano dit que **le clavier de l'ordinateur** joue, et que
  les flèches changent l'octave. Il ne les avait pas trouvés.

Le reste, dont un vrai LFO, est dans docs/projets/supercollider.md.

### Les bulles d'aide

Le même soir, elle demande à quoi sert Harmonic, puis trouve la réponse
elle-même : « on a les ballons ! ». La pile emporte l'XCMD **Ballons** de
MAC•CAM (`xcmd/exemples/ballons.c`), refait en WebAssembly en octobre : **Help ▸
Show Balloons**, et chaque bouton dit en une phrase ce qu'il fait. Un seul
gestionnaire `mouseEnter`, dans la carte, et une liste de vingt-sept phrases,
« nom:texte », qu'on peut récrire. Pendant un air, un script tourne : pas de
bulle.

### La taille des touches

Les touches blanches font 41 points sur 112, à la taille d'un doigt.

---

## 8. MiniDrum

![MiniDrum](../web/partage/minidrum.png)

Une boîte à rythmes : dix pads, seize pas, quatre rythmes. Née d'une question
sur son IRC, d'un batteur : « t'as pas une version avec des pad ? ». Rien de
neuf dans HC pour elle, tout est en `play wave`. En ligne sur
<https://hc-web.labynet.fr/minidrum.html>. Elle n'est pas dans le DMG du
25 décembre.

### Les sons

Chaque frappe empile deux à quatre ondes, qui partent ensemble. Les
ingrédients : un sinus de 32 points (fort ou doux), un bruit de 512 nombres au
hasard (fort ou doux), un bruit **brillant**, qui est la différence entre un
nombre et le suivant, un petit carré de 16 points, et le **métal** (fort ou
doux), qui saute d'un bord à l'autre trois fois sur quatre : toujours à pleine
hauteur, il porte mieux qu'un bruit ordinaire.

Dans le tableau, le premier nombre est `at`, le second `decay` en
millisecondes. Pour un bruit de 512 points relu 40 fois par seconde, il n'y a
pas de hauteur : `at` règle sa couleur, du sourd au clair.

| Pad | Ce qu'il empile |
|---|---|
| **Kick** | sinus 52/420, sinus doux 104/120 et 190/45, bruit doux 12/25 |
| **Snare** | bruit 40/150, sinus doux 185/130 et 330/70, bruit brillant doux 47/110 |
| **Clap** | bruit 17/150 et 11/60, bruit brillant doux 29/40 |
| **Closed Hat** | métal 26/80, métal doux 43/90 |
| **Open Hat** | métal doux 26/500 et 43/650 |
| **Low Tom** | sinus 98/380, sinus doux 150/90, bruit doux 20/25 |
| **High Tom** | sinus 165/300, sinus doux 250/80, bruit doux 20/20 |
| **Cowbell** | carré 540/260 et 800/240 |
| **Rim** | sinus 1700/70 et 820/60, bruit 30/45 |
| **Crash** | métal doux 17/1500, 26/2100 et 43/2600 |

Les charleys, le Rim et le Crash ont été refaits le 26 décembre. Le défaut du
réveil, sur Mac, tenait chaque son 70 ms de trop ; une fois corrigé, elle les a
trouvés « très très discrets ». Mesuré avec la pondération de l'oreille (A, sur
50 ms) : Closed Hat avait perdu 10 dB, Rim 8, Open Hat 2, Crash presque rien,
mais ces cymbales étaient surtout au-dessus de 6 kHz.

Le bruit est tiré au hasard à l'ouverture de la pile : une caisse claire n'est
jamais tout à fait la même d'un jour à l'autre.

### Les réglages et les rythmes

**Tempo**, **Swing** (retarde un pas sur deux), **Tune** (en demi-tons, pour
tous les sons), **Decay** (allonge ou raccourcit tout). Rock est à 112, Disco
à 120, Hip-hop à 90 avec 34 de swing, Samba à 104 avec 12. **Clear** vide tout.

Chaque pad porte sous son nom ses propres seize pas, dessinés en un polygone :
on voit le rythme entier. Le pad choisi a un cadre clair, et la rangée du bas
modifie ses pas.

Au clavier : `W X C V B` pour la rangée du bas, `Q S D F G` pour celle du
haut (`Z` et `A` sur un QWERTY), espace pour lancer et arrêter.

### Le séquenceur

Pendant qu'un rythme tourne, **une seule boucle HyperTalk fait tout** : elle
tient le temps, frappe les sons, et lit elle-même les clics, les touches et
les boutons ronds. Le temps se compte depuis le départ de chaque pas, et non
depuis la fin du précédent : un retard ne s'accumule pas. Au-delà d'une
demi-seconde de blocage, elle repart sans rattraper.

---

## 8 bis. Sound Lessons, le manuel

Voulu par elle le 26 décembre, en relisant le script de MinSynth : « soit une
pile avec des samples, soit un manuel détaillé ». C'est les deux : une pile de
dix cartes, en français et en anglais, avec des mots pour un enfant de dix ans.
Sur chaque carte, trois phrases, la courbe, et un petit script qu'on change et
qu'on écoute ; **Remettre** répare tout.

| | |
|---|---|
| 1 | Un son, c'est une courbe : huit points jaunes à tirer du doigt |
| 2 | Grave et aigu : un curseur, et le nom de la note |
| 3 | Fort et doux |
| 4 | Quatre formes, quatre voix |
| 5 | La couleur d'un son : le carré naît de cinq ondes rondes |
| 6 | Naître et s'éteindre : attack et decay |
| 7 | Ça bouge : trémolo, vibrato, robot |
| 8 | Fabrique un clavecin : le sien, en quatre étapes |
| 9 | Une batterie sans tambour |
| 10 | Joue un air, puis va dans MinSynth |

Les textes et les scripts sont dans `tests/donnees/lecons_pile.txt`, montés et
essayés par `tests/harnais/lecons.c`. Quatre mots servent aux scripts, écrits
dans la pile : `ripple(tours, hauteur)`, `mix(a, b)`, `noise(hauteur)` et
`hertz(touche)`.

---

## 9. Les autres piles qui en sont nées

Elles vivent hors du dépôt.

- **Souris**, la souris xylophoniste, une idée de son ami Yamael, a reçu cinq
  instruments calculés : xylophone, marimba, verres, boîte à musique, piano.
  C'est elle qui a fait inventer la frappe. Au passage, la souris a gagné un
  sourire, deux petites dents, des moustaches et un regard.
- **Un thérémine** dans un seul bouton : la main règle la hauteur et le volume.
- **Rotators** et **Sliders**, les deux piles d'essai. C'est devant la
  première, qui dessinait des courbes sans bruit, qu'elle a demandé le son.

---

## 10. Jouer au doigt

Rapporté par elle sur son Galaxy, et réparé dans HC-Web pas à pas :

| Ce qu'elle voyait | La cause | Le remède |
|---|---|---|
| les touches muettes | au doigt, le navigateur n'envoie l'appui qu'au **lever** | un bouton dont le script nomme `mouseDown` ou `mouseStillDown` répond dès le toucher |
| une touche verte « un très bref instant » | probablement : la touche se redessine sous le doigt, et l'élément touché quitte la page. **Non mesuré** sur l'appareil | le doigt s'accroche à la carte entière |
| du texte sélectionné en tenant le doigt | Android prend un mot de la carte | le texte de la carte ne se sélectionne plus, sauf dans un champ ouvert |
| « c'est le doigt qui déborde » | des touches de 32 × 54 | une carte plus grande, des touches de 41 × 112 |
| dans MiniDrum, un pad qui attend la fin du rythme | un toucher attendait la fin du script | pendant un script, il devient `the mouseClick` |

`?gestes` au bout de l'adresse écrit ce que le navigateur envoie, pour
chercher un défaut du même genre.

---

## 11. Ce qui a été essayé et retiré

**Tourner le rotator en rond.** Un visiteur, devant MinSynth : « on les
change, ça change rien ». Peut-être une blague, mais qui tourne la main autour
du bouton n'arrivait nulle part. Le geste circulaire a été écrit, essayé et
refusé par elle le même soir : « c'est pas précis, c'est saccadé, ça gâche la
fluidité d'avant ». Défait en entier. Ne pas y revenir.

---

## 12. Les vérifications

### Dans le noyau, sous AddressSanitizer et ses cousins

| Harnais | Ce qu'il surveille |
|---|---|
| `slider.c` | les bornes, le pas, les octaves, les deux gestes, le dessin, les messages |
| `onde.c` | les mots de `play wave`, ce qui se refuse, et les sons d'HyperCard qui ne changent pas |
| `ondeson.c` | le son lui-même, échantillon par échantillon |
| `minsynth.c` | la pile : clavier, préréglages, les quatre formes, Sound |
| `minidrum.c` | les dix sons, les rythmes, deux mesures à 120 |

Quelques relevés de `ondeson.c` et de `minsynth.c` :

- un sinus de quatre points à 440 tours : 440 Hz à 0,600, rien à 880 ni à 1320 ;
- un carré à 5000 Hz : rien ne se replie à 19 100 Hz ;
- une table retournée en pleine note : aucun saut de plus de 0,02 ;
- MinSynth avec Volume et Tone à fond : crête à 0,95 pour le carré, 0,96 pour
  la dent de scie, sous 1.

### Dans le navigateur

`web/essais/gestes.js` : « Le slider se tire », « Le rotator se tire vers le
haut », « play wave sonne juste, et se tait », « Au doigt, mouseDown part dès
le toucher ». Ils passent avant chaque livraison.

MiniDrum, dans Chromium : 2 ms environ du toucher au son côté logiciel ; un
pas tombe à 15 ms près, au pire.

### Par elle

- **Dans HC, l'application** : « ça sonne super bien pas de crachotis du
  tout », puis l'attaque et la chute.
- **Dans HC-Web** : sur son Mac et au doigt sur son Galaxy.
- **MiniDrum**, dans HC-Web : « les sons sont très bien ».

### La mémoire

Des milliers de notes et de réglages laissent la mémoire du noyau, de HC-Web
et de l'appli Mac où elle était.

---

## 13. Non mesuré, et limites connues

- **MiniDrum dans l'application Mac** : « a plutot le hoquet », rapporté le 31
  décembre. Chaque frappe recalculait son onde, 39 ms pour une caisse claire et
  un charleston, sur la file qui alimente la sortie, laquelle n'a que 70 ms
  d'avance. Les tables se retiennent maintenant (`hco_table`) : 0,1 ms. Réentendue
  le même soir : « les sons sont dédoublés […] badoum et pas doum ». Le banc
  de l'utilisatrice : trois ondes sans boucle, « doom ». Dans un « repeat », HC
  pouvait redessiner entre deux ondes d'un même tambour ; l'image attend
  maintenant que la frappe soit partie. Entendu par elle : « ca fait plus dadoom
  ca fait doom ». Et le soir, une fois les deux corrections
  essayées : « minidrum marche beaucoup mieux depuis les corrections ! ». Le retard y reste de 70 ms au plus, et une frappe ne part
  qu'au début d'une tranche : jusqu'à 23 ms d'irrégularité.
- **MiniDrum dans HC-Web** avait les deux mêmes défauts, en plus discret :
  mesuré dans Chromium le 31 décembre, un Kick s'étalait jusqu'à 29 ms, et un
  Rock jusqu'à 81 sur un processeur quatre fois ralenti. L'image y attend aussi
  la fin d'une frappe, et les ondes s'y retiennent : 0 ms en médiane, sauf à la
  première frappe de chaque son. Pas encore réentendu ; Firefox et Safari non
  mesurés.
- **Le triangle, le carré et la dent de scie** : mesurés en chiffres, pas encore jugés à
  l'oreille.
- **Pendant qu'un son résonne, sur Mac**, deux ondes d'une même frappe peuvent
  encore tomber dans deux tranches voisines, à 23 ms d'écart. Le script lance
  ses ondes en 0,4 ms au plus (mesuré dans le conteneur) : une frappe sur
  cinquante, à peu près. Vu dans le code, pas rapporté à l'oreille.
- **Un casque branché** pendant qu'une onde joue.
- **La cause exacte** de la touche verte « un bref instant » sur le Galaxy.
- **Une seule note tenue à la fois** : `play wave` pendant une note la
  transforme au lieu d'en ajouter une. Un accord se fait avec des frappes.
- **Pas de filtre ni de niveau de maintien** (le « sustain » d'un vrai synthé).
- **MiniDrum compte en ticks**, au soixantième de seconde.

---

## 14. Où sont les choses

| Fichier | Contenu |
|---|---|
| `HC/hc_core.c`, `HC/hc_core.h` | slider et rotator ; `v3_est_onde`, `v3_joue_onde` ; le crochet `play_wave` |
| `HC/hc_onde.h` | le moteur du son, en C pur |
| `HC/HCview.m` | le dessin des boutons, et le port au moteur audio du Mac |
| `web/hote.c` | `web_onde`, `web_onde_stop`, les gestes |
| `web/index.html` | le dessin des boutons, le toucher |
| `tests/harnais/minsynth.c` | fabrique MinSynth, et l'essaie |
| `tests/harnais/minidrum.c`, `tests/donnees/minidrum_pile.txt` | fabrique MiniDrum ; son script |
| `web/construit.sh` | en fait les deux piles du site |
| `docs/releases/HC-1.1.4.md` | l'annonce, en anglais |

Les fusions dans main : [#371](https://github.com/cleobuline/hc/pull/371)
(slider et rotator), [#372](https://github.com/cleobuline/hc/pull/372)
(`play wave` et MinSynth), [#373](https://github.com/cleobuline/hc/pull/373)
(la frappe, les douze voix), [#374](https://github.com/cleobuline/hc/pull/374)
(MiniDrum et les pages du site), [#375](https://github.com/cleobuline/hc/pull/375)
(le réveil du moteur sur Mac, les cymbales, sinus, triangle et carré).

---

## 15. Quatre exemples à copier

Essayés tous les quatre dans HC-Web avant d'être écrits ici.

**Une cloche toute simple**, dans un bouton :

```
on mouseUp
  put empty into x
  repeat with i = 0 to 63
    put round(100 * sin(2 * pi * i / 64)) & "," after x
  end repeat
  play wave x at 440 attack 5 decay 1500
  play stop
end mouseUp
```

**Un accord**, en trois frappes :

```
on mouseUp
  repeat with i = 1 to 3
    play wave "0,50,100,50,0,-50,-100,-50" at item i of "262,330,392" attack 5 decay 2000
    play stop
  end repeat
end mouseUp
```

**Un petit thérémine** : appuyer sur le bouton et promener la souris.

```
on mouseDown
  repeat until the mouse is up
    play wave "0,70,100,70,0,-70,-100,-70" at 110 * 2 ^ (the mouseH / 170)
    wait 1 tick
  end repeat
  play stop
end mouseDown
```

**Une tirette qui chante**, dans un bouton de style slider dont le Contents
dit `start 100`, `end 800`, `scale octaves` :

```
on scrollbarDrag v
  play wave "0,100,0,-100" at v
end scrollbarDrag

on mouseUp
  play stop
end mouseUp
```

---

## 16. La suite

- **MAC•CAM mis en musique**, le nombre de cellules allumées donnant la
  hauteur : une idée qui lui a plu.
- **Pour la 1.1.5**, après la soumission de la 1.1.4 : le **MIDI**, d'abord en
  sortie, et **SuperCollider**. Voir
  [projets/supercollider.md](projets/supercollider.md).

## Où il a été entendu

| | Qui | Verdict |
|---|---|---|
| macOS, Firefox et Chrome | elle | juste |
| macOS, Safari | elle, dit le 30 décembre | « ça fonctionne » |
| Android (son Galaxy) | elle | juste, au doigt |
| Linux | Gentil_Gnou, de l'IRC, le 30 décembre | « ça sonne vintage comme mon ordi », le Bach « joli en Sine » |
| Windows | personne | NON MESURÉ |
| iPhone, iPad | personne | NON MESURÉ ; le bouton silencieux coupe souvent le son des pages |
