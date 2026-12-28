#!/bin/sh
# Suite de non-régression de HC — sans interface, donc exécutable partout.
#
# Chaque harnais est un programme C autonome qui construit une pile en
# mémoire, y fait tourner du HyperTalk, et écrit ce qu'il observe. Sa sortie
# est comparée octet pour octet à un fichier de référence rangé dans attendu/.
#
#   ./lance.sh              compare à attendu/
#   ./lance.sh --enregistre remplit attendu/ depuis l'état courant
#   ./lance.sh --asan       recompile sous les sanitizers et signale
#   ./lance.sh <motif>      ne traite que les harnais dont le nom contient <motif>
#   ./lance.sh --complet    montre les écarts EN ENTIER, pas leurs huit premières lignes
#
# L'HORLOGE EST GELÉE (HC_HORLOGE) et le fuseau fixé (TZ=UTC) : sans cela un
# test qui affiche une date passerait aujourd'hui et échouerait demain, ce qui
# revient à ne pas pouvoir le versionner.
set -u
ICI=$(cd "$(dirname "$0")" && pwd)
HC="$ICI/../HC"
TRAVAIL="${HC_TESTS_TRAVAIL:-$ICI/.travail}"

export HC_HORLOGE=1757606400      # 11 septembre 2025, 16:00 UTC
export TZ=UTC
export LC_ALL=C
# LeakSanitizer ALLUMÉ. Il était éteint depuis que la suite est entrée dans le
# dépôt — un réglage par défaut, pas une décision — et cet angle mort a coûté :
# une correction posée il y a deux jours fuyait 87 octets par appel refusé, et
# le harnais qui exerçait précisément ce cas ne pouvait pas le voir.
#
# Mesuré avant de l'allumer : les 159 harnais ne fuient pas une seule fois. Ça
# ne coûte donc rien, et ça ferme la seule famille de défauts mémoire que les
# sanitizers laissaient passer — ils voyaient déjà les débordements et les
# lectures après libération.
export ASAN_OPTIONS=detect_leaks=1:abort_on_error=0
export UBSAN_OPTIONS=print_stacktrace=1

# -w A DISPARU, ET LES ERREURS DE TYPE SONT FATALES.
#
# La suite compilait avec -w, qui éteint TOUS les avertissements. C'était
# confortable et ça coûtait cher : le passage du délimiteur d'items de char à
# const char* a laissé des appels qui passaient encore un caractère. gcc l'a
# signalé, -w l'a tu, et le premier « delete item 2 of … » a déréférencé la
# virgule comme une adresse. Segfault, découvert à l'exécution.
#
# -Werror=… seul n'aurait rien changé : -w supprime l'avertissement AVANT que
# -Werror puisse le promouvoir, et l'un annule l'autre selon l'ordre. Il
# fallait retirer -w.
#
# Mesuré avant de le faire : sans -w, les 176 harnais et le noyau n'émettaient
# que sept avertissements, dont quatre étaient de vrais défauts —
# « \xe2\x80\x9cDepth » où le D de Depth est un chiffre hexadécimal, si bien
# que l'échappement dévorait la lettre et que le harnais ne testait pas les
# guillemets qu'il croyait. Ils sont corrigés ; il ne reste plus RIEN à taire.
#
# -Wno-format-truncation est parti lui aussi. Il couvrait « deux cas connus et
# bénins » — c'est ce que disait ce commentaire, et c'était faux pour l'un des
# deux : le nom d'un menu était amputé à 64 octets EN SILENCE, après quoi
# « menu "NomComplet" » ne le retrouvait plus, menu_index comparant le nom
# entier. Un script pouvait créer un menu et ne plus pouvoir le désigner.
#
# La leçon est sur le drapeau, pas sur le défaut : on avait jugé la famille
# bénigne sans l'examiner cas par cas. Un avertissement qu'on éteint est un
# avertissement qu'on ne relit plus.
#
# Les trois -Werror ne sont jamais du style : ce sont des bugs, toujours.
CFLAGS="-std=gnu99 -O1 -I$HC -isystem $HC/tiers/wamr/core/iwasm/include"
CFLAGS="$CFLAGS -Werror=int-conversion -Werror=incompatible-pointer-types"
CFLAGS="$CFLAGS -Werror=implicit-function-declaration"
ENREGISTRE=0
COMPLET=0
MOTIF=""
for a in "$@"; do
  case "$a" in
    --enregistre) ENREGISTRE=1 ;;
    # --complet : LES HUIT LIGNES SONT UN RÉSUMÉ, PAS UNE MESURE. En coupant
    # l'ancien moteur pour voir ce qu'il servait encore, je n'ai lu que les
    # deux premiers écarts de « sansargument », et annoncé trois pertes : le
    # harnais en montrait cinq, dont les deux témoins qu'il croyait servis
    # par la v3.
    --complet)    COMPLET=1 ;;
    # float-cast-overflow EST A PART, et ce n'est pas un detail.
    #
    # « -fsanitize=undefined » ne l'active PAS avec ce gcc — verifie sur un
    # programme de trois lignes : « (long long)1e300 » passe sans un mot sous
    # -fsanitize=undefined seul, et se fait prendre des qu'on nomme
    # float-cast-overflow. Toute une famille de comportements indefinis
    # echappait donc a « --asan », qui annonce pourtant « memoire et
    # comportement indefini ».
    #
    # Trouve en cherchant a reproduire un defaut signale par un audit : les
    # conversions double -> long long de l'ancien moteur. Elles n'ont pas pu
    # etre atteintes, mais le trou dans l'instrument, lui, etait bien reel —
    # et c'est le genre de chose qu'on ne decouvre qu'en cherchant autre
    # chose.
    --asan)       CFLAGS="$CFLAGS -fsanitize=address,undefined,float-cast-overflow"
                  CFLAGS="$CFLAGS -fno-omit-frame-pointer -g" ;;
    --*)          echo "option inconnue : $a" >&2; exit 2 ;;
    *)            MOTIF="$a" ;;
  esac
done

# CETTE LISTE EST ÉCRITE À LA MAIN, ET LE Makefile PREND LES SIENNES AU
# WILDCARD. C'est donc un site jumeau : un fichier neuf dans HC/ est couvert par
# « make verifie » et « make avertissements » sans qu'on fasse rien, et ne se
# LIE dans aucun harnais tant qu'il n'est pas nommé ici. L'oubli ne se voit pas
# comme un oubli — il se voit comme un harnais qui « NE COMPILE PAS », ce qui
# envoie chercher le défaut dans le harnais.
UNITES="hc_core hc_notes hc_script hc_presse_papiers hc_file hc_icons hc_origine hc_importe hc_palettes hc_wasm hct_arbre hct_bloc hct_chunk hct_cmd hct_eval hct_exec hct_expr hct_lex hct_val hct_verif"

mkdir -p "$TRAVAIL/obj" "$TRAVAIL/bin" "$TRAVAIL/sortie" "$ICI/attendu"

# LEAKSANITIZER TOURNE-T-IL ICI ? Sondé une fois, et seulement sous --asan.
#
# ASAN_OPTIONS, plus haut, demande detect_leaks=1. Là où LSan n'est pas pris
# en charge — la chaîne d'Apple sur macOS arm64 —, ASan n'ignore pas la
# demande : il écrit « detect_leaks is not supported on this platform » et
# sort avec 1 avant main. Chaque harnais rendait alors « CODE 1 », et la suite
# annonçait « 332 en échec » sur un arbre où la version ASan de chaque harnais
# rend exactement son témoin.
#
# Là où LSan ne peut pas tourner, il est donc coupé, et le passage le DIT, en
# grand : un passage aux sanitizers sans détection de fuites est une porte
# plus faible, et ne doit pas passer pour la porte complète. Là où LSan tourne
# (Linux, la CI), rien ne change.
case "$CFLAGS" in
  *-fsanitize=address*)
    sonde="$TRAVAIL/.sonde_lsan"
    if printf 'int main(void){return 0;}\n' |
       cc -fsanitize=address -x c - -o "$sonde" 2>/dev/null &&
       ! ASAN_OPTIONS=detect_leaks=1 "$sonde" 2>&1 | grep -q 'detect_leaks is not supported'; then
      :
    else
      export ASAN_OPTIONS=detect_leaks=0:abort_on_error=0
      echo "ATTENTION : LeakSanitizer n'est pas pris en charge ici — les fuites NE SONT PAS vérifiées"
      echo "            (ASan et UBSan le sont ; les fuites, seulement sous Linux et en CI)"
    fi
    rm -f "$sonde"
    ;;
esac

printf 'compilation du noyau'
for u in $UNITES; do
  cc $CFLAGS -c "$HC/$u.c" -o "$TRAVAIL/obj/$u.o" || { echo " — ÉCHEC sur $u"; exit 1; }
  printf '.'
done
echo ' fait'

# WAMR, L'INTERPRÈTE DES MODULES (hc_wasm.c), compilé à part : c'est du code
# tiers, sans nos avertissements ni nos sanitizers — ils sont une porte pour
# NOTRE code, et ses trente-six fichiers ne changent pas d'un lancement à
# l'autre, si bien qu'ils ne se recompilent qu'une fois.
printf 'compilation de WAMR'
sh "$HC/tiers/wamr_compile.sh" "$TRAVAIL/obj_wamr" || { echo " — ÉCHEC"; exit 1; }
echo ' fait'

. "$ICI/arguments.sh"   # la table des arguments, partagée avec releve.sh
. "$ICI/delai.sh"       # $DELAI, le délai portable, partagé avec releve.sh

# L'ÉDITEUR DE LIENS CONNAÎT-IL --wrap ? Sondé une fois, parce que la réponse
# décide si un harnais qui en a besoin est un ÉCHEC ou un ÉCART.
#
# `--wrap` est du ld de GNU ; celui d'Apple le refuse net (« unknown options:
# --wrap=malloc »). oomcopie intercepte ainsi malloc, calloc et realloc pour
# refuser une allocation choisie : sur macOS, il ne peut donc pas se lier du
# tout. Laissé tel quel, il rendait « NE COMPILE PAS » et rougissait toute la
# suite, ce qui dit « quelque chose est cassé ici » d'une limite de la
# plateforme — le même mensonge que le `timeout` absent. Là où --wrap MARCHE,
# l'échec reste un échec : un harnais qui cesse sans bruit de se construire
# sous Linux doit encore se faire entendre.
WRAP=non
if printf 'int main(void){return 0;}\n' |
   cc -Wl,--wrap=malloc -x c - -o "$TRAVAIL/.sonde_wrap" 2>/dev/null; then
  WRAP=oui
fi
rm -f "$TRAVAIL/.sonde_wrap"

ok=0; rate=0; neuf=0; saute=0; chrono=0
cd "$ICI"
for src in harnais/*.c; do
  n=$(basename "$src" .c)
  [ -n "$MOTIF" ] && case "$n" in *"$MOTIF"*) ;; *) continue ;; esac

  # DES OPTIONS DE LIEN PROPRES À UN HARNAIS, écrites dans son source sur une
  # ligne « lance-lien : … ». Né pour oomcopie, qui intercepte malloc, calloc
  # et realloc par --wrap afin de refuser une allocation choisie : le noyau
  # n'en sait rien, aucune ligne de production ne porte la sonde.
  LIEN=$(sed -n 's|^/\* lance-lien : \(.*\) \*/$|\1|p' "$src" | head -n 1)
  if [ "$WRAP" = non ]; then
    case "$LIEN" in
      *--wrap*) echo "  ÉCARTÉ (pas de --wrap)  $n"; saute=$((saute+1)); continue ;;
    esac
  fi
  if ! cc $CFLAGS -o "$TRAVAIL/bin/$n" "$src" "$TRAVAIL"/obj/*.o "$TRAVAIL"/obj_wamr/*.o -lm -lz -lpthread $LIEN 2>/dev/null; then
    echo "  NE COMPILE PAS  $n"; rate=$((rate+1)); continue
  fi

  ARGS=$(arguments "$n")
  # Un harnais qui exige un argument qu'on ne sait pas lui donner est écarté,
  # plutôt que compté en échec : il n'a pas de sens hors de son contexte.
  if grep -q 'argc *< *[0-9]' "$src" && [ -z "$ARGS" ]; then
    saute=$((saute+1)); continue
  fi

  # L'ENTRÉE STANDARD VIENT DE /dev/null, ET CE N'EST PAS UN DÉTAIL.
  #
  # « answer » et « ask » retombent sur la console quand l'hôte ne sait pas
  # ouvrir de dialogue, et la console lit stdin par fgets. Un harnais lancé
  # avec une entrée standard encore OUVERTE — un terminal, un tuyau que
  # personne ne ferme — s'y bloque donc pour de bon : test_v3 et test_v3c,
  # qui tournent en huit millisecondes, se faisaient tuer au bout de deux
  # minutes, selon la façon dont la suite avait été lancée. Le même dépôt
  # rendait « 167 conformes » ou « 2 en échec » sans qu'une ligne ait changé.
  #
  # Ces deux harnais annoncent d'ailleurs « stdin vide -> defaut » dans leur
  # propre titre. Cette ligne rend cette phrase VRAIE, au lieu de l'espérer
  # de l'environnement.
  # LE DÉLAI EST À 300 SECONDES, ET IL ÉTAIT À 120, CE QUI ÉTAIT TROP JUSTE.
  #
  # Mesuré sur `groschamp` — un champ de 200 000 octets et 20 000 lignes qu'on
  # trie — dans le conteneur d'intégration, sous ASan, UBSan et
  # LeakSanitizer : 124 secondes, machine au repos. Quatre de plus que le
  # budget. Le même test était passé le matin même, et avait été mis sur le
  # compte de la charge ; il a retimé out machine vide, ce qui a tranché.
  #
  # Sa sortie est IDENTIQUE au témoin quand on le laisse finir : il
  # n'échouait pas, il se faisait tuer. Une porte qui dépend de l'humeur de la
  # machine est pire qu'une porte lente — elle apprend à ne plus lire les
  # échecs, et c'est exactement ce qu'on ne veut pas d'un garde-fou.
  #
  # 300 laisse de la marge sans rien cacher : une vraie boucle infinie se fait
  # toujours prendre, et les 248 autres harnais tournent en moins d'une
  # seconde chacun — le délai ne coûte donc rien tant que rien ne se bloque.
  $DELAI 300 "$TRAVAIL/bin/$n" $ARGS > "$TRAVAIL/sortie/$n" 2>&1 < /dev/null
  code=$?
  # UN PLANTAGE N'EST PAS UN DÉPASSEMENT DE DÉLAI.
  #
  # Tout code >= 124 était annoncé « DÉLAI DÉPASSÉ ». Or 124 est celui que
  # `timeout` rend quand IL tue le programme ; 128+N est celui d'un programme
  # tué par le signal N — 139 pour un segfault, 134 pour un abort. Les trois
  # se ressemblent en nombre et n'ont rien à voir en cause.
  #
  # Mesuré à mes dépens : un segfault que je venais d'introduire s'est annoncé
  # « DÉLAI DÉPASSÉ », et j'ai cherché une boucle infinie pendant cinq minutes
  # avant de regarder le vrai code de sortie.
  #
  # Et un code entre 1 et 123 — un exit(1) du noyau, par exemple — ne disait
  # rien du tout : le harnais était simplement comparé à sa référence, et si sa
  # sortie partielle correspondait, il passait pour conforme.
  if [ $code -eq 124 ]; then
    echo "  DÉLAI DÉPASSÉ  $n"; rate=$((rate+1)); continue
  fi
  if [ $code -gt 128 ]; then
    sig=$((code - 128))
    nom_sig=$(kill -l $sig 2>/dev/null || echo "signal $sig")
    echo "  TUÉ PAR $nom_sig  $n"; rate=$((rate+1)); continue
  fi
  if [ $code -ne 0 ]; then
    # Un chronomètre dont la donnée manque ne peut pas tourner, et ce n'est pas
    # une régression : sa sortie n'est de toute façon pas comparée. On le DIT —
    # un chronomètre muet depuis des mois est un chronomètre inutile — sans
    # rougir la suite pour autant.
    case "$n" in
      bench*) echo "  NE TOURNE PAS  $n (code $code)"; chrono=$((chrono+1)); continue ;;
    esac
    echo "  CODE $code        $n"; rate=$((rate+1)); continue
  fi

  if grep -qE 'AddressSanitizer|runtime error:|LeakSanitizer' "$TRAVAIL/sortie/$n"; then
    echo "  SANITIZER      $n"
    grep -hE 'ERROR:|runtime error:' "$TRAVAIL/sortie/$n" | sed 's/^/                 /' | head -2
    rate=$((rate+1)); continue
  fi

  # Un CHRONOMÈTRE n'est pas un test de non-régression : sa sortie porte des
  # millisecondes, qui ne sont jamais deux fois les mêmes. On le fait tourner
  # — il doit au moins finir sans planter — mais on ne compare pas.
  #
  # LA RÈGLE EST LE PRÉFIXE, ET ELLE EST VRAIE : « bench » mesure du TEMPS,
  # « banc » mesure un COMPORTEMENT. banc_lignes a donc été renommé
  # bench_lignes — il affichait des millisecondes sous un nom qui promettait
  # l'inverse, et une règle par préfixe qui traîne une liste d'exceptions
  # finit toujours par être fausse quelque part.
  #
  # « banc » et « banc_rom » N'EN SONT PLUS. Ils portaient ce nom, mais leur
  # sortie ne compte que des clics et des tracés : avec l'horloge gelée, elle
  # est identique d'un passage à l'autre — vérifié. Les exempter revenait à
  # jeter le test le plus exigeant de la suite : deux mille tracés produits par
  # un vrai script de 1987, dont le moindre écart d'évaluation se verrait. Le
  # relevé v3/v1 y figure aussi, si bien qu'un retour vers l'ancien moteur qui
  # réapparaîtrait se signalerait tout seul.
  case "$n" in
    bench*) chrono=$((chrono+1)); continue ;;
  esac

  ref="attendu/$n.txt"
  if [ "$ENREGISTRE" = 1 ]; then
    cp "$TRAVAIL/sortie/$n" "$ref"; neuf=$((neuf+1)); continue
  fi
  if [ ! -f "$ref" ]; then
    echo "  SANS RÉFÉRENCE $n   (lancez ./lance.sh --enregistre)"; saute=$((saute+1)); continue
  fi
  if cmp -s "$TRAVAIL/sortie/$n" "$ref"; then
    ok=$((ok+1))
  else
    echo "  DIFFÉRENT      $n"
    if [ "$COMPLET" = 1 ]; then
      diff "$ref" "$TRAVAIL/sortie/$n" | sed 's/^/                 /'
    else
      diff "$ref" "$TRAVAIL/sortie/$n" | head -8 | sed 's/^/                 /'
    fi
    rate=$((rate+1))
  fi
done

echo
if [ "$ENREGISTRE" = 1 ]; then
  echo "références enregistrées : $neuf"
  exit 0
fi
echo "conformes : $ok    en échec : $rate    écartés : $saute    chronomètres : $chrono"
[ "$rate" -eq 0 ]
