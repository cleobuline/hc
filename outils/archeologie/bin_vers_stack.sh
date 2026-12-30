#!/bin/sh
# Compile bin_vers_stack.c avec le noyau, puis convertit.
#   outils/archeologie/bin_vers_stack.sh <dossier de sortie> <pile.bin>...
set -eu
ICI=$(cd "$(dirname "$0")" && pwd)
HC="$ICI/../../HC"
P=$(mktemp -d)
trap 'rm -rf "$P"' EXIT
SOURCES=$(ls "$HC"/*.c | grep -v '/hc_wasm\.c$')
# shellcheck disable=SC2086
cc -std=gnu99 -O1 -w -I"$HC" "$ICI/bin_vers_stack.c" $SOURCES -lz -lm -o "$P/conv"
"$P/conv" "$@"
