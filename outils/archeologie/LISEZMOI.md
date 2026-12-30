# L'archéologie numérique

Ressusciter un dossier de piles HyperCard, en deux commandes. Écrit le 30
décembre d'après ce qui a servi pour les quinze quizz « Qui suis-je ? » de
Fabienne Espagnol, à la demande de l'utilisatrice : « si je trouve des piles
dignes d'intérêt dans les archives, on fera la même opération ».

    python3 -I outils/archeologie/zip_vers_bin.py piles.zip sortie/
    outils/archeologie/bin_vers_stack.sh sortie/ sortie/*.bin

1. **Le zip** : dans le Finder, clic droit sur le dossier, Compresser. Depuis
   Basilisk II, glisser d'abord le dossier dans le dossier partagé. La commande
   `zip` du Terminal peut perdre les ressources.
2. `zip_vers_bin.py` recolle chaque pile et ses ressources en un `.bin`, sort ses
   sons en `.wav`, et dit ce qu'elle emporte.
3. `bin_vers_stack.sh` en fait des `.stack` pour HC, puis les relit et compte
   leurs objets. « à regarder » : une pile refusée, ou qui a perdu quelque chose.

Puis, à la main : ouvrir chaque pile dans HC-Web, jouer un peu, lire les erreurs ;
chercher ce que l'auteur dit de ses droits ; garder les originaux intacts à côté,
un Lisez-moi, et le nom de l'auteur en premier.

**Les piles n'entrent jamais dans le dépôt**, ni leurs sons.
