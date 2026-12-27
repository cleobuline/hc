# Les harnais qui attendent un fichier en argument, et lequel.
#
# CE FICHIER EST PARTAGÉ, ET C'EST TOUT SON INTÉRÊT. lance.sh portait cette
# table ; releve.sh lançait les mêmes binaires SANS argument. Les harnais
# concernés sortaient aussitôt — « fichier introuvable » — sans rien exécuter,
# tout en étant comptés dans les « 197 harnais » du relevé. Mesuré : cinq
# programmes muets, dont test_exercice, le seul du corpus à exercer des
# fonctions utilisateur à un argument. Les sondes « aplat » et « carre »
# étaient visibles dans sa RÉFÉRENCE et absentes de l'AGRÉGAT.
#
# C'est la troisième fois que cet instrument mesure autre chose que ce qu'il
# annonce : l'armement depuis hc_set_host qui ne couvrait que 136 programmes
# sur 192, les binaires de harnais supprimés qui tournaient encore, et
# maintenant les arguments manquants. Chaque fois, le chiffre publié était
# trop flatteur. D'où une seule table, à un seul endroit.
arguments() {
  case "$1" in
    calreel)            echo "donnees/calendrier.txt" ;;
    navharn|navharn2|navharn3) echo "donnees/navtest.txt" ;;
    tortureh)           echo "donnees/torture_bouton.txt donnees/torture_pile.txt" ;;
    torture2|torturecasse) echo "donnees/torture2_bouton.txt donnees/torture2_pile.txt" ;;
    torture3)           echo "donnees/torture3_bouton.txt donnees/torture3_pile.txt donnees/torture3_essais.txt" ;;
    pendu)              echo "donnees/pendu_pile.txt" ;;
    tetris)             echo "donnees/tetris_pile.txt" ;;
    invaders)           echo "donnees/invaders_pile.txt" ;;
    briques)            echo "donnees/briques_pile.txt" ;;
    arkaprout)          echo "donnees/arkaprout_pile.txt" ;;
    alienmusk)          echo "donnees/alienmusk_pile.txt donnees/alienmusk_icones.txt" ;;
    minsynth)           echo "donnees/modules/ballons.wasm" ;;
    minidrum)           echo "donnees/minidrum_pile.txt" ;;
    lecons)             echo "donnees/lecons_pile.txt" ;;
    boulder)            echo "donnees/boulder_pile.txt donnees/boulder_icones.txt donnees/boulder_niveaux.txt" ;;
    glouton)            echo "donnees/glouton_pile.txt donnees/glouton_icones.txt donnees/glouton_labyrinthe.txt" ;;
    astro)              echo "donnees/astro_pile.txt" ;;
    xcmd)               echo "donnees/modules" ;;
    quelgest|analyse)   echo "donnees/rawchart.txt" ;;
    profond)            echo "donnees/endmanquant.txt" ;;
    # Trois harnais cherchaient leur donnée dans le répertoire courant : elle
    # est dans donnees/. Ils ne testaient donc plus rien — ils affichaient
    # « fichier introuvable », et leur fichier de référence enregistrait ce
    # message, si bien qu'ils passaient pour conformes.
    test_exercice|test_exercice2) echo "donnees/exercice.txt" ;;
    rendu)              echo "donnees/arcenciel.txt" ;;
    # Les deux bancs attendaient « draw.txt » depuis toujours, et il n'était
    # nulle part dans le dépôt : ils ne tournaient pas du tout.
    banc|banc_rom)      echo "donnees/draw.txt" ;;
    # Les dessins par script du 28 novembre, rangés avec l'outil d'aperçu.
    dessins)            echo "../outils/apercu/exemples/rosace.ht ../outils/apercu/exemples/paysage.ht ../outils/apercu/exemples/dragon.ht ../outils/apercu/exemples/rue.ht ../outils/apercu/exemples/foret.ht ../outils/apercu/exemples/dragonne.ht ../outils/apercu/exemples/chambre.ht ../outils/apercu/exemples/guerison.ht ../outils/apercu/exemples/attendri.ht" ;;
    *)                  echo "" ;;
  esac
}
