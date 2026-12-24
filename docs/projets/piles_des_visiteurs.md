# Les piles des visiteurs, sur HC-Web

Idée de l'utilisatrice, le 24 décembre, pour la rentrée : « on fera un truc
pour que les gens puissent uploader leurs créations sur hc-web peut-être ».
Rien n'est décidé, rien n'est commencé.

Ce qui y a mené, le même soir : `?stack=demo.stack` ouvre une pile par son
adresse. Chacun pourrait donc montrer la sienne par un simple lien.

## Ce qu'elle a dit

- « On pourra examiner la pile pour voir si c'est vraiment une pile. »

## Ce que je propose, à décider par elle

- **Rien ne paraît sans son accord.** La pile envoyée attend dans un dossier
  hors du site, qu'elle seule voit ; elle l'ouvre, et dit oui ou non.
- **Commencer sans formulaire** : une adresse où envoyer sa pile, et elle pose
  les plus jolies elle-même. La vraie porte se construit s'il en vient beaucoup.

## Examiner la pile

Le noyau sait déjà le faire, et il est éprouvé pour cela : `hc_load` pour
notre format, `hc_origine_reconnait` et `hc_macbinaire` pour celui d'Apple,
80 000 piles abîmées sans un signalement avant chaque version. Un petit
programme sur le serveur pourrait :

- refuser ce qui n'est pas une pile, quel que soit son nom de fichier ;
- refuser ce qui dépasse une taille à fixer ;
- dire ce qu'elle contient : cartes, boutons, images, modules WebAssembly ;
- montrer ses scripts, pour les lire avant de dire oui ;
- la réenregistrer au propre, et ne publier que cette copie, sous un nom
  choisi par nous.

Une vraie pile n'est pas forcément une pile qu'on veut montrer : l'examen dit
ce qu'est le fichier, pas s'il est à celui qui l'envoie, ni s'il convient.
Cela reste à ses yeux à elle.

## À vérifier avant d'ouvrir la porte

- Ce qu'une pile peut faire DANS LA PAGE du visiteur : elle tourne enfermée
  dans WebAssembly, jamais sur le serveur, mais ses textes et ses noms passent
  dans la page. NON EXAMINÉ à ce jour.
- Les modules WebAssembly qu'une pile peut porter : les accepter ou non.
- Les robots, le nombre d'envois, la place sur le disque.
- Ce que doit dire la page à qui envoie : c'est sa création, il accepte
  qu'elle soit montrée, et il peut la faire retirer.
- Les piles d'Apple, et celles des autres : refusées sans l'accord de l'auteur.
