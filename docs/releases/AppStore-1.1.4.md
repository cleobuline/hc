# Fiche App Store, HC 1.1.4 : « What's New »

Premier jet du 26 décembre, à relire par elle. L'App Store en est à la 1.1.2 :
ce texte couvre donc la 1.1.3 et la 1.1.4. Limite d'Apple : 4000 caractères.
Rien n'y est promis pour plus tard, et rien n'y parle de SuperCollider.

## Le slogan, voulu par elle le 28 décembre

« HC, c'est l'ergonomie et la puissance. » Pour la description et, si elle le
garde, le texte promotionnel (170 caractères au plus, modifiable sans nouvelle
version) :

> Easy on top, powerful underneath. Click a button and it works. Open its script and it's written in plain English: change a word, and it's yours.

En français : « Simple devant, puissant derrière. Cliquez sur un bouton, ça
marche. Ouvrez son script, c'est écrit en phrases : changez un mot, il est à
vous. »

## La description, à coller (anglais)

Traduite et remise à jour le 30 décembre de celle de la 1.1.2, relevée ce
jour-là sur la fiche en ligne, en français. À relire par elle.

HC brings the spirit of HyperCard to today's Mac.

Easy on top, powerful underneath. Click a button and it works. Open its script and it's written in plain English: change a word, and it's yours.

Build stacks of cards with buttons, fields and pictures, and bring them to life with HyperTalk, the scripting language that taught a generation to program. Or reopen the stacks you made in the 1980s and 90s: HC reads Apple's original format, and many of them run as they did, without changing a line of their scripts.

WHAT YOU CAN DO
• Create stacks, cards and backgrounds, with buttons, fields and pictures
• Script everything in HyperTalk: messages, handlers, functions, chunks of text, globals, visual effects
• Paint with the classic tools, patterns and FatBits, now in color, with smooth curves if you want them
• Give buttons, fields, text and icons their colors, and draw polygon buttons
• Add sliders and round knobs that tell your script their value as you drag
• Compute your own sounds and play them, or let HC speak with your Mac's voices
• Show a film inside a card
• Choose the size of your cards, from a postcard to A4 or US Letter
• Find mistakes with a real script debugger: breakpoints, step by step, and a window that shows your variables
• Make games: polygon buttons, held keys, and icons you draw in the built-in editor
• Run XCMDs and XFCNs rebuilt in WebAssembly, in a closed box: HC never loads native code from a stack
• Show help balloons, as in System 7
• Keep several stacks open, and start from your own Home stack

FAITHFUL BY DESIGN
HC is checked against HyperCard itself, running in an emulator: when HC imitates HyperCard, it aims to do exactly what HyperCard did, message after message. Its additions never change the meaning of an existing word, so old stacks behave as they always have.

STACKS TO START WITH
File > Load Demos… opens a page of free stacks: games written entirely in HyperTalk, cellular automata, drawings and quizzes. Open their scripts, see how they work, change them.

PRIVACY
HC collects no data. Your stacks stay on your Mac.

HC is an independent project by the Association Labynet. It is not affiliated with or endorsed by Apple Inc. HyperCard and HyperTalk are trademarks of Apple Inc.

## « What's New », à coller (anglais)

Sliders and knobs. Two new button styles: a slider, lying down or standing up, and a round knob. They tell your script their value as you drag.

Make your own sounds. "play wave" plays a sound your script computes, at the pitch you choose, with its own attack and decay. Enough to build a small synthesizer in HyperTalk.

Films in the card. A button of style "player" shows a video inside the card, among your other buttons and fields, and scripts can start it, stop it and move through it.

Cards of any size. New Stack offers postcards, greeting cards, flyers, A4, US Letter, or your own size. You can resize the window without touching the card, and the Scroll palette moves around a large one.

Better painting tools:
• Smooth Polygon draws a curve through the points you click
• Antialiasing gives lines and shapes smooth edges
• Flatten Colors turns a picture into 2 to 32 plain colors
• The pencil follows the line size, from 1 to 8 pixels

Closer to HyperCard:
• Stacks receive their opening and closing messages in HyperCard's order
• Setting an edge of a button moves it instead of stretching it
• Two melodies in a row play one after the other
• The curve tool stays open unless Filled is on
• A stack renamed in the Finder takes its new name
• Color palettes stored in HyperCard stacks open and work (from a .bin file)

And also:
• All messages are now in English
• The script editor keeps your quotes straight, on French and German Macs too
• Undo takes back all of a script's painting at once
• Text you delete in a field comes back with Undo
• Unsaved painting is kept when another stack closes
• Scripts that paint are much faster to watch
• Sorting a long list is much faster
• beep plays your Mac's alert sound

Your existing stacks keep working: the new words exist only where HyperCard had nothing.

## La même chose en français, pour relire

Des tirettes et des boutons ronds. Deux nouveaux styles de bouton : la
tirette, couchée ou debout, et le bouton rond. Ils donnent leur valeur au
script pendant qu'on les tire.

Fabriquez vos sons. « play wave » joue un son calculé par votre script, à la
hauteur voulue, avec son attaque et sa chute. De quoi construire un petit
synthétiseur en HyperTalk.

Des films dans la carte. Un bouton de style « player » montre une vidéo dans
la carte, parmi les boutons et les champs ; un script la lance, l'arrête et
s'y déplace.

Des cartes de toutes les tailles. New Stack propose carte postale, carte de
vœux, prospectus, A4, US Letter, ou la vôtre. La fenêtre se redimensionne sans
toucher à la carte, et la palette Scroll parcourt une grande carte.

De meilleurs outils de peinture : la courbe qui passe par les points cliqués,
les bords lissés, les aplats de 2 à 32 couleurs, le crayon de 1 à 8 pixels.

Plus près d'HyperCard : l'ordre des messages à l'ouverture et à la fermeture ;
poser un bord d'un bouton le déplace au lieu de l'étirer ; deux mélodies
s'enchaînent ; la courbe reste ouverte sans Filled ; une pile renommée dans le
Finder prend son nouveau nom ; les palettes en couleur des piles HyperCard
s'ouvrent et marchent (depuis un .bin).

Et aussi : tous les messages en anglais ; les guillemets restent droits ;
Undo reprend toute la peinture d'un script, et le texte effacé d'un champ ; la
peinture non enregistrée survit à la fermeture d'une autre pile ; les scripts
qui peignent vont bien plus vite à l'écran.

Vos piles continuent de marcher : les mots nouveaux n'existent que là où
HyperCard n'avait rien.

## À vérifier avant la soumission

- Les films : l'application est la même, bac à sable compris, que celle du DMG
  (docs/livraison.md), où elle a essayé le player. Un dernier essai avec le
  paquet soumis suffit.
- Les captures d'écran : une seule sur la fiche de la 1.1.2 ; les siennes, en
  anglais.
- MinSynth n'est pas cité : ne le faire que s'il est livré avec l'application
  de l'App Store, ou proposé sur le site de HC.
- Les palettes sont dans main depuis le 28 décembre (PR #381) : la ligne qui les
  annonce ne vaut que pour une version compilée après.
- La description passe en anglais dans la même soumission : écrite ci-dessus.

## Le jour J, dans l'ordre

Après les fêtes, à la date qu'elle choisira (d'abord le 1er ou le 2 janvier,
repoussé par elle le 30 décembre).

1. FACULTATIF, à elle de voir : ôter de demo.dmg les piles d'Apple (HyperTalk
   Reference, HyperCard Help…). Les revues précédentes n'en ont rien dit, elles
   sont sur le site et non dans l'application ; au pire, Apple le demandera.
2. Récupérer `main`, et regarder General : version 1.1.4, build plus grand que
   tous ceux déjà envoyés à Apple (le projet est à 7).
3. Lancer HC une dernière fois : une pile à elle, un film, MinSynth, un quizz
   et sa palette, Load Demos….
4. Xcode 14.2 : destination « Any Mac », Product ▸ Archive, Validate App, puis
   Distribute App ▸ App Store Connect ▸ Upload.
5. Dans App Store Connect : la version 1.1.4, sa description, ses nouveautés, le
   texte promotionnel ; choisir le build ; les « Remarques » d'octobre, où les
   démos sont maintenant sur la page /download/.
6. Ajouter pour vérification, puis SOUMETTRE : ce sont deux boutons.
7. Le même build sur GitHub : le DMG refait depuis `main`, les notes de version.

## SOUMISE LE 2 JANVIER 2027

La 1.1.4, build 7, archivée par Xcode 14.2 sous Monterey, envoyée puis
soumise par l'utilisatrice l'après-midi du 2 janvier. App Store Connect a
répondu : « 1 élément envoyé. Le processus de vérification peut prendre
jusqu'à 48 heures. » Verdict : non encore reçu.

Rencontré en route : la page TestFlight d'abord blanche, et la bibliothèque de
ressources des captures en erreur, côté Apple. Dans une fenêtre étroite, la
colonne des versions est repliée : le « + » est sous la flèche, à côté de
« App macOS Version … ».
