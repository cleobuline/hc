# Les essais de HC-Web

De vrais gestes dans un vrai navigateur : cliquer, tirer, taper, ⌘Z. Rangés
ici le 22 décembre, à la demande de l'utilisatrice : « ça nous fera un
historique pour les générations futures ».

    web/construit.sh          la page à essayer
    web/essais/lance.sh       tout, en une dizaine de secondes

`HC_SITE=/un/autre/site web/essais/lance.sh` essaie une autre page. Il faut
Node et Playwright avec son Chromium.

- `banc.js` : le serveur, le navigateur, et les gestes de la main.
- `defaire.js` : ⌘Z, dans la peinture et dans les champs.
- `gestes.js` : taper dans un champ, le seau, l'antialiasing, Select All,
  copier et coller, Flatten Colors.

## L'histoire de cette journée

L'utilisatrice jouait avec HC-Web, et elle a trouvé, l'un après l'autre :

- ⌘Z, qui n'existait pas ;
- « j'efface un, pomme Z le remet, si je retape pomme Z ça efface tout » ;
- les camemberts de Graph Maker qui coloriaient toute la carte : « oui, le
  rond a des trous, c'est sûr » ;
- Select All, qui laissait Cut et Copy gris ;
- la tirette de Flatten Colors, mieux « strictement au relâchement ».

Et en essayant ⌘Z, un pire encore est sorti : depuis cinq jours, on ne
pouvait plus taper dans un champ. Aucun essai ne tapait dans un champ.

Passée sur la page du matin (c813619), la suite compte 52 fautes. Sur celle
du soir, aucune.

## Ce que ces essais ne disent pas

Ils tournent dans Chromium. Firefox et Safari ont leurs propres surprises, et
c'est l'utilisatrice qui les juge. Le rendu, la vitesse et le plaisir aussi.

Un défaut trouvé à la main gagne son essai ici, avec la date et ses mots.
