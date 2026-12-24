#!/bin/sh
# Les essais de HC-Web, sur la page construite (web/construit.sh d'abord).
# Une dizaine de secondes. Rend 1 si un essai est faux.
cd "$(dirname "$0")" || exit 1
[ -f "${HC_SITE:-../.travail/site}/index.html" ] || { echo "rien à essayer : web/construit.sh d'abord"; exit 1; }
node defaire.js & a=$!
node gestes.js & b=$!
node adresses.js & c=$!
r=0
wait $a || r=1
wait $b || r=1
wait $c || r=1
[ $r = 0 ] && echo "HC-Web : tout est juste" || echo "HC-Web : AU MOINS UN ESSAI EST FAUX"
exit $r
