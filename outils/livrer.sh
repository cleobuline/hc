#!/bin/bash
# livrer.sh — TOUTE LA LIVRAISON D'UN COUP, depuis un dossier qui contient
# HC.app et les piles : signer l'app, la notariser, l'agrafer ; fabriquer le
# DMG, le signer, le notariser, l'agrafer ; vérifier comme un utilisateur.
#
# Les étapes sont celles de docs/livraison.md (3 à 7), avec outils/notarise.py
# à la place de notarytool. Écrit quand le Mac de l'utilisatrice était sous
# Catalina, avec Xcode 12.4, où notarytool n'existe pas. Depuis, elle est
# passée à Monterey et à Xcode 14.2 (dit par elle le 29 novembre), qui ont
# notarytool. Elle garde ce chemin, qui a livré la 1.1 : « ça marche bien
# livrer.sh ». Passer à notarytool attendra une livraison où l'essayer.
#
#     outils/livrer.sh                     le dossier ~/Desktop/HC
#     outils/livrer.sh ~/ailleurs/HC       un autre dossier
#     outils/livrer.sh --essai             tout vérifier, ne rien signer ni envoyer
#
# LES RÉGLAGES — la clé d'API, ses identifiants, le certificat — vivent HORS
# DU DÉPÔT, dans ~/notarisation/reglages, un petit fichier lu au départ :
#
#     CLE="$HOME/notarisation/AuthKey_XXXXXXXXXX.p8"
#     ID_CLE="XXXXXXXXXX"
#     EMETTEUR="xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx"
#     IDENTITE="Developer ID Application: … (TEAMID)"
#     ENTITLEMENTS="$HOME/…/hc/HC/HC.entitlements"     # facultatif
#     FOND="$HOME/…/une-autre-image.png"                # facultatif
#
# LE FOND DU DMG est outils/fond-dmg.png, l'oiseau de HC sur sa branche de
# pommier, sauf si FOND en désigne un autre. Le script le pose lui-même :
# rien à régler à la main dans le Finder (voir l'étape 3).
#
# ON PEUT LE RELANCER APRÈS UNE INTERRUPTION. Une app déjà signée par
# IDENTITE n'est pas resignée — la resigner changerait son empreinte et
# perdrait sa notarisation ; si son ticket existe déjà chez Apple, elle est
# agrafée sans être renvoyée. Un DMG déjà signé est repris de même, mais
# seulement s'il contient encore exactement le dossier : si une pile a changé,
# le script s'arrête et nomme ce qui diffère — supprimer l'ancien DMG, et
# relancer, le refait.
#
# MESURÉ SUR LE MAC DE L'UTILISATRICE le 13 octobre (Catalina, Xcode 12.4),
# du premier coup : HC 0.8.2 et vingt-trois piles. L'app resignée a retrouvé
# l'empreinte déjà notarisée — le ticket a été agrafé sans renvoi —, le DMG a
# été accepté en vingt secondes, et spctl dit « Notarized Developer ID » pour
# les deux. Chaque étape dit ce qu'elle fait, et le script s'arrête à la
# première erreur.
#
# LA COMPARAISON DU DMG AU DOSSIER est venue le soir même, sur un audit
# extérieur, et N'EST PAS ENCORE MESURÉE SUR UN MAC — seulement avec de faux
# outils. Deux inconnues : les fichiers cachés que porte le volume monté
# (écartés tous, d'où l'importance qu'il n'y en ait aucun d'utile), et si un
# second « stapler staple » réécrit le ticket de l'app à l'identique. S'il ne
# le faisait pas, l'ancien DMG serait refusé à tort : il faudrait le refaire,
# rien de pire.

set -eu

ICI="$(cd "$(dirname "$0")" && pwd)"
REGLAGES="$HOME/notarisation/reglages"
DOSSIER="$HOME/Desktop/HC"
ESSAI=0

for a in "$@"; do
    case "$a" in
        --essai) ESSAI=1 ;;
        -h|--help) sed -n '2,/^$/p' "$0"; exit 0 ;;   # l'en-tête, jusqu'à la ligne vide
        -*) echo "option inconnue : $a" >&2; exit 2 ;;
        *) DOSSIER="$a" ;;
    esac
done

etape() { printf '\n== %s\n' "$*"; }
ok()    { printf '   ok : %s\n' "$*"; }
stop()  { printf '\n!! %s\n' "$*" >&2; exit 1; }

# ------------------------------------------------------------ les réglages

etape "réglages"
[ -f "$REGLAGES" ] || stop "pas de fichier $REGLAGES — voir l'en-tête de ce script"
# shellcheck disable=SC1090
. "$REGLAGES"
for v in CLE ID_CLE EMETTEUR IDENTITE; do
    eval "val=\${$v:-}"
    [ -n "$val" ] || stop "$v n'est pas défini dans $REGLAGES"
done
[ -f "$CLE" ] || stop "clé d'API introuvable : $CLE"
if [ -z "${ENTITLEMENTS:-}" ]; then
    ENTITLEMENTS="$ICI/../HC/HC.entitlements"
fi
[ -f "$ENTITLEMENTS" ] || stop "entitlements introuvables : $ENTITLEMENTS (ENTITLEMENTS dans $REGLAGES)"
FOND="${FOND:-$ICI/fond-dmg.png}"      # l'image de fond du DMG (voir l'étape 3)
[ -f "$FOND" ] || stop "image de fond du DMG introuvable : $FOND (FOND dans $REGLAGES)"
NOTARISE="$ICI/notarise.py"
[ -f "$NOTARISE" ] || stop "notarise.py introuvable à côté de ce script : $NOTARISE"
security find-identity -v -p codesigning | grep -qF "\"$IDENTITE\"" ||
    stop "le certificat « $IDENTITE » n'est pas dans le trousseau"
ok "clé, certificat, entitlements, notarise.py"

notariser() {   # notariser <fichier> <nom à afficher> — rend la main seulement si Apple accepte
    python3 "$NOTARISE" "$1" --cle "$CLE" --id-cle "$ID_CLE" --emetteur "$EMETTEUR" ||
        stop "notarisation refusée ou interrompue pour $2 (le journal est au-dessus)"
}

signe_par_nous() {   # signe_par_nous <chemin> — 0 si signé par IDENTITE
    codesign -dv --verbose=4 "$1" 2>&1 | grep -qF "Authority=$IDENTITE"
}

# ------------------------------------------------------------ l'app

etape "le dossier $DOSSIER"
APP="$DOSSIER/HC.app"
[ -d "$APP" ] || stop "pas de HC.app dans $DOSSIER"
VERSION="$(/usr/libexec/PlistBuddy -c 'Print :CFBundleShortVersionString' "$APP/Contents/Info.plist")"
ARCHS="$(lipo -archs "$APP/Contents/MacOS/HC")"
for arch in x86_64 arm64; do          # chacune pour soi, dans n'importe quel ordre
    case " $ARCHS " in
        *" $arch "*) ;;
        *) stop "HC.app n'est pas universelle ($ARCHS) : construire en Release" ;;
    esac
done
DMG="$(dirname "$DOSSIER")/HC-$VERSION.dmg"
ok "HC $VERSION, $ARCHS"
echo "   contenu du DMG :"
ls -1 "$DOSSIER" | sed 's/^/     /'
echo "   DMG : $DMG"

if [ "$ESSAI" = 1 ]; then
    etape "essai de la clé d'API"
    # « || stop », pas « && ok » : sous set -e, une commande qui échoue AVANT
    # un && n'arrête rien, et l'essai sortait avec 0 sur une clé refusée.
    python3 "$NOTARISE" "$APP/Contents/Info.plist" --cle "$CLE" --id-cle "$ID_CLE" \
        --emetteur "$EMETTEUR" --essai >/dev/null ||
        stop "la clé d'API ne signe pas de jeton (l'erreur est au-dessus)"
    ok "jeton signé"
    printf "\n--essai : rien n'a été signé ni envoyé.\n"
    exit 0
fi

etape "1. signer HC.app"
# Une app copiée par le Finder porte des attributs étendus, que codesign
# refuse : « resource fork, Finder information, or similar detritus not
# allowed ». Ils ne font pas partie de l'app — ni de sa signature, ni de son
# ticket, rangé dans Contents/CodeResources — ; on les efface.
#
# AVANT LE TEST, pas seulement avant de signer. Ils n'étaient effacés que
# sur le chemin qui signe ; sur celui de la reprise, l'app déjà signée allait
# droit à la vérification stricte. MESURÉ SUR LE MAC DE L'UTILISATRICE le
# 13 octobre : une livraison complète de 0.8.3, puis la relance, refusée là
# — « detritus not allowed » ; HC.app portait, sur le paquet lui-même,
# com.apple.FinderInfo et com.apple.metadata:_kMDItemUserTags, posés entre
# les deux lancements. Par le Finder, selon toute vraisemblance : non mesuré.
xattr -cr "$APP"
if signe_par_nous "$APP"; then
    ok "déjà signée par $IDENTITE : on ne la resigne pas"
else
    codesign --force --deep --options runtime --timestamp \
        --entitlements "$ENTITLEMENTS" --sign "$IDENTITE" "$APP"
    ok "signée"
fi
codesign --verify --deep --strict "$APP" || stop "la signature de HC.app ne se vérifie pas"
codesign -dv "$APP" 2>&1 | grep -q "flags=.*runtime" ||
    stop "HC.app est signée sans Hardened Runtime : la notarisation la refuserait"
ok "signature vérifiée, Hardened Runtime présent"

etape "2. notariser et agrafer HC.app"
if xcrun stapler staple "$APP" >/dev/null 2>&1; then
    ok "déjà notarisée : ticket agrafé sans renvoi"
else
    ZIP="$(mktemp -d)/HC.zip"
    ditto -c -k --keepParent "$APP" "$ZIP"
    notariser "$ZIP" "HC.app"
    rm -f "$ZIP"
    xcrun stapler staple "$APP"
fi
xcrun stapler validate "$APP" >/dev/null || stop "le ticket de HC.app ne se valide pas"
ok "HC.app notarisée et agrafée"

# ------------------------------------------------------------ le DMG

etape "3. fabriquer et signer le DMG"
if [ -e "$DMG" ]; then
    signe_par_nous "$DMG" ||
        stop "$DMG existe déjà sans notre signature : le supprimer ou le renommer"
    # SIGNÉ NE VEUT PAS DIRE À JOUR. Le nom du DMG ne porte que la version ;
    # une pile changée sans changer de version retombait sur l'ancien DMG,
    # repris sur sa seule signature, et livré « PRÊT » avec les anciennes
    # piles. On l'ouvre donc, en lecture seule, et on le compare au dossier.
    # Les fichiers cachés ne comptent pas : .DS_Store du Finder, .fseventsd
    # et ce que le système pose sur un volume monté.
    MONTAGE="$(mktemp -d)"
    hdiutil attach -readonly -nobrowse -noautoopen -mountpoint "$MONTAGE" "$DMG" >/dev/null ||
        { rmdir "$MONTAGE"; stop "$DMG ne s'ouvre pas : le supprimer pour le refaire"; }
    # Un montage vide ne prouve rien. Déjà ouvert dans le Finder, le DMG
    # pourrait être rendu là où il est monté plutôt qu'ici — non mesuré —, et
    # la comparaison dirait que tout diffère.
    if [ -z "$(ls -A "$MONTAGE")" ]; then
        rmdir "$MONTAGE" 2>/dev/null || true
        stop "$DMG s'est ouvert vide — déjà monté ? L'éjecter dans le Finder, et relancer"
    fi
    ECARTS="$(diff -rq -x '.*' "$DOSSIER" "$MONTAGE" 2>&1 || true)"
    hdiutil detach "$MONTAGE" >/dev/null || hdiutil detach -force "$MONTAGE" >/dev/null
    rmdir "$MONTAGE" 2>/dev/null || true
    if [ -n "$ECARTS" ]; then
        echo "   le DMG et le dossier diffèrent :"
        printf '%s\n' "$ECARTS" | sed \
            -e "s|^Files $DOSSIER/\(.*\) and $MONTAGE/.* differ\$|diffère : \1|" \
            -e "s|^Only in $DOSSIER: |seulement dans le dossier : |" \
            -e "s|^Only in $DOSSIER/\(.*\): |seulement dans le dossier : \1/|" \
            -e "s|^Only in $MONTAGE: |seulement dans le DMG : |" \
            -e "s|^Only in $MONTAGE/\(.*\): |seulement dans le DMG : \1/|" |
            head -10 | sed 's/^/     /'
        N="$(printf '%s\n' "$ECARTS" | wc -l | tr -d ' ')"
        [ "$N" -le 10 ] || echo "     … et $((N - 10)) de plus"
        stop "$DMG ne correspond plus au dossier : le supprimer pour le refaire"
    fi
    ok "DMG déjà fait, signé, et identique au dossier : on le reprend"
else
    # LE DMG A SON FOND : l'oiseau de HC sur sa branche de pommier, voulu
    # par l'utilisatrice le 1er décembre. Le Finder ne règle le fond et la
    # place des icônes que sur un volume qu'il peut ÉCRIRE, et il range ce
    # réglage dans le .DS_Store du volume. D'où quatre temps : un DMG
    # modifiable, fait d'une copie du dossier où l'on a glissé l'image dans
    # .background ; le Finder le règle, par AppleScript ; on vérifie qu'il a
    # bien ÉCRIT son .DS_Store ; on compresse.
    #
    # MESURÉ À LA MAIN par l'utilisatrice le même jour, et c'est de là que
    # vient la vérification : le Finder écrit son .DS_Store quand ça
    # l'arrange. Son premier DMG, éjecté trop tôt, portait un .DS_Store
    # plus ANCIEN que l'image : pas d'oiseau. Fermer puis rouvrir la fenêtre,
    # et « update », le forcent à écrire. Ce script-ci, écrit dans le
    # conteneur, a marché du premier coup sur son Mac le soir même.
    #
    # La première fois, macOS demande d'autoriser le Terminal à piloter le
    # Finder (Réglages ▸ Confidentialité ▸ Automatisation).
    [ ! -e "/Volumes/HC $VERSION" ] ||
        stop "un volume « HC $VERSION » est déjà monté : l'éjecter, et relancer"
    TRAVAIL="$(mktemp -d)"
    PREP="$TRAVAIL/HC"
    RW="$TRAVAIL/HC-rw.dmg"
    ditto "$DOSSIER" "$PREP"
    mkdir -p "$PREP/.background"
    cp "$FOND" "$PREP/.background/fond.png"
    rm -f "$PREP/.DS_Store"
    # LES PILES N'EMPORTENT PAS LEUR PROVENANCE. macOS colle à un fichier
    # téléchargé l'adresse d'où il vient (« Provenance », dans Lire les
    # informations) et sa quarantaine ; copiés, ils partaient dans le DMG. Vu
    # le 26 décembre, en ouvrant celui de la 1.1.4. On les efface sur la COPIE
    # seulement, et eux seuls : le contenu, l'icône et le dossier du Bureau ne
    # bougent pas. HC.app est déjà nettoyée (étape 1).
    # MESURÉ SUR LE MAC DE L'UTILISATRICE le soir même : le DMG refait, relu
    # dans le conteneur, n'en porte plus une seule.
    for a in com.apple.metadata:kMDItemWhereFroms com.apple.quarantine; do
        find "$PREP" -path "$PREP/HC.app" -prune -o -exec xattr -d "$a" {} \; 2>/dev/null || true
    done
    RESTE="$(find "$PREP" -path "$PREP/HC.app" -prune -o -exec xattr -l {} \; 2>/dev/null |
        grep -c 'kMDItemWhereFroms' || true)"
    [ "$RESTE" = 0 ] || stop "des piles portent encore leur adresse de téléchargement"
    ok "provenance effacée des piles"
    # Vingt méga de marge : le Finder doit pouvoir écrire son .DS_Store.
    TAILLE=$(( $(du -sm "$PREP" | cut -f1) + 20 ))
    hdiutil create -volname "HC $VERSION" -fs HFS+ -size "${TAILLE}m" \
        -srcfolder "$PREP" -format UDRW -ov "$RW" >/dev/null
    hdiutil attach -readwrite -noverify -noautoopen "$RW" >/dev/null ||
        stop "le DMG modifiable ne s'ouvre pas"
    VOL="/Volumes/HC $VERSION"
    [ -d "$VOL" ] || stop "le DMG modifiable n'est pas monté sur $VOL"
    touch "$TRAVAIL/avant"
    sleep 1

    # L'ordre des icônes : HC.app d'abord, en haut à gauche, puis le reste
    # par ordre alphabétique, six par rangée. La fenêtre a la taille de
    # l'image (1024 × 684) ; ce qui dépasse se fait défiler.
    NOMS=("HC.app")
    while IFS= read -r n; do
        [ "$n" = "HC.app" ] || NOMS+=("$n")
    done < <(ls -1 "$DOSSIER")
    osascript - "HC $VERSION" "${NOMS[@]}" <<'FIN' || stop "le Finder n'a pas réglé le DMG (Automatisation refusée ?)"
on run argv
    set nomDisque to item 1 of argv
    tell application "Finder"
        tell disk nomDisque
            open
            set current view of container window to icon view
            set toolbar visible of container window to false
            set statusbar visible of container window to false
            set the bounds of container window to {100, 100, 1124, 806}
            set opts to the icon view options of container window
            set arrangement of opts to not arranged
            set icon size of opts to 48
            set text size of opts to 12
            set background picture of opts to file ".background:fond.png"
            set k to 0
            repeat with i from 2 to count of argv
                set x to 90 + (k mod 6) * 165
                set y to 80 + (k div 6) * 125
                try
                    set position of item (item i of argv) of container window to {x, y}
                end try
                set k to k + 1
            end repeat
            close
            open
            update without registering applications
            delay 3
            close
        end tell
    end tell
end run
FIN
    sync
    [ -f "$VOL/.DS_Store" ] && [ "$VOL/.DS_Store" -nt "$TRAVAIL/avant" ] || {
        hdiutil detach "$VOL" >/dev/null 2>&1 || true
        stop "le Finder n'a pas écrit son réglage (.DS_Store) : relancer"
    }
    hdiutil detach "$VOL" >/dev/null || hdiutil detach -force "$VOL" >/dev/null
    hdiutil convert "$RW" -format UDZO -o "$DMG" >/dev/null
    rm -rf "$TRAVAIL"
    codesign --force --timestamp --sign "$IDENTITE" "$DMG"
    ok "fabriqué, avec l'oiseau en fond, et signé"
fi

etape "4. notariser et agrafer le DMG"
if xcrun stapler staple "$DMG" >/dev/null 2>&1; then
    ok "déjà notarisé : ticket agrafé sans renvoi"
else
    notariser "$DMG" "$(basename "$DMG")"
    xcrun stapler staple "$DMG"
fi
xcrun stapler validate "$DMG" >/dev/null || stop "le ticket du DMG ne se valide pas"
ok "DMG notarisé et agrafé"

# ------------------------------------------------------------ comme un utilisateur

etape "5. vérifier comme un utilisateur"
spctl -a -vvv -t install "$DMG" 2>&1 | sed 's/^/   /'
spctl -a -vvv -t install "$DMG" 2>&1 | grep -q "accepted" ||
    stop "Gatekeeper refuse le DMG"
spctl -a -vvv "$APP" 2>&1 | sed 's/^/   /'
spctl -a -vvv "$APP" 2>&1 | grep -q "accepted" ||
    stop "Gatekeeper refuse HC.app"

printf '\nPRÊT : %s\n' "$DMG"
printf "Signé, notarisé, agrafé. Il ne reste qu'à le joindre à la release,\n"
printf "SOUS LE NOM HC.dmg : le lien releases/latest/download/HC.dmg en dépend.\n"
printf "Le renommer ne touche ni à la signature ni au ticket.\n"
