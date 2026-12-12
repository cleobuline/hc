/* hct_bloc.c — structures de contrôle et gestionnaires.
 *
 * C'est ici que HyperTalk est le moins régulier, et les formes ci-dessous
 * viennent toutes de scripts réels, pas du guide seul.
 *
 * IF, trois formes attestées :
 *
 *   if C then I                       tout sur une ligne
 *   if C then I \n else I             le « else » d'une ligne suit
 *   if C then \n bloc \n end if       « then » seul en fin de ligne
 *   if C \n then \n bloc \n end if    « then » seul sur SA ligne
 *
 * La dernière surprend, mais elle est dans le script du calendrier :
 *
 *     if (length(x) - r) mod (w * 7) = 0
 *     then
 *       put return after x
 *     end if
 *
 * REPEAT, six formes :
 *
 *   repeat                            sans fin, sortie par « exit repeat »
 *   repeat forever
 *   repeat [for] N [times]
 *   repeat while C
 *   repeat until C
 *   repeat with v = D to F [by P]     « down to » pour décompter
 *
 * GESTIONNAIRES :
 *
 *   on NOM [p1, p2…] \n … \n end NOM
 *   function NOM [p1, p2…] \n … \n end NOM
 *
 * Le corps d'un bloc s'analyse jusqu'au mot qui le ferme. Un « end » manquant
 * n'interrompt pas : on pose la faute et on rend le bloc tel quel, pour que
 * le reste du script reste analysable et que toutes les erreurs sortent d'un
 * coup.
 */

#include "hct_bloc.h"
#include <string.h>
#include <ctype.h>

/* ------------------------------------------------------------ services */

static int mot(const HctJeton *j, const char *m)
{
    if (j->genre != HCT_IDENT) return 0;
    const char *t = j->norme ? j->norme : j->deb;
    int tl = j->norme ? (int)strlen(j->norme) : j->len;
    int ml = (int)strlen(m);
    if (tl != ml) return 0;
    for (int k = 0; k < ml; k++)
        if (tolower((unsigned char)t[k]) != tolower((unsigned char)m[k]))
            return 0;
    return 1;
}

static int mot_ici_b(HctAnalyseur *a, const char *m)
{
    return mot(hct_expr_jeton(a), m);
}

/* Le mot SUIVANT, sans avancer : « repeat for each » ne se distingue de
 * « repeat for 3 times » qu'au deuxième mot. */
static int mot_suivant_b(HctAnalyseur *a, const char *m)
{
    const HctJeton *j = hct_expr_jeton_apres(a, 1);
    return j && mot(j, m);
}

/* Passe les fins de ligne. Les lignes vides ont déjà été fondues par le
 * lexer, mais un bloc peut en commencer par une. */
static void saute_eol(HctAnalyseur *a)
{
    while (hct_expr_jeton(a)->genre == HCT_EOL) hct_expr_avance(a);
}

/* Le point-virgule sépare deux instructions sur une même ligne :
 *     put "a" ; put 1 into i
 * HyperTalk l'accepte partout où une fin de ligne conviendrait.
 *
 * L'analyseur ne connaissait que la fin de ligne et se plaignait de « texte
 * inattendu » dès le point-virgule. Comme une ligne refusée condamne le
 * GESTIONNAIRE entier à l'ancien interprète, la ligne d'à côté partait avec
 * elle — et l'ancien interprète ne le traitait pas mieux : il lisait
 * « put "i" ; put 1 into i » comme « put "i" » et rangeait la valeur dans
 * une variable nommée i, en avalant la suite sans un mot.
 *
 * On ne le traite PAS comme une fin de ligne au sens large : « if C then »
 * distingue sa forme à blocs de sa forme d'une ligne en regardant si la
 * ligne s'arrête là, et un point-virgule ne l'arrête pas. C'est un
 * séparateur d'instructions, rien de plus. */
static int point_virgule(const HctJeton *j)
{
    return j->genre == HCT_OP && j->len == 1 && *j->deb == ';';
}

/* Vrai là où une instruction a le droit de s'arrêter. */
static int fin_instruction(const HctJeton *j)
{
    return j->genre == HCT_EOL || j->genre == HCT_FIN || point_virgule(j);
}

/* Passe les séparateurs vides entre deux instructions. */
static void saute_separateurs(HctAnalyseur *a)
{
    while (hct_expr_jeton(a)->genre == HCT_EOL ||
           point_virgule(hct_expr_jeton(a)))
        hct_expr_avance(a);
}

static HctNoeud *ouvre(HctAnalyseur *a, HctGenreNoeud g, const char *op,
                       int nmots)
{
    HctJeton j = *hct_expr_jeton(a);
    for (int k = 0; k < nmots; k++) hct_expr_avance(a);
    HctNoeud *n = hct_noeud(a->reserve, g, j);
    if (n) n->op = op;
    return n;
}

/* Les expressions ont leur plafond (HCT_PROF_MAX, dans hct_expr.c) ; les
 * blocs n'en avaient pas. corps() rappelle hct_bloc_instruction, qui rappelle
 * l'analyse d'un if, qui rappelle corps() : rien n'arrêtait la descente, et la
 * pile C finissait par céder. Mesuré : 60 000 « if » imbriqués font segfaulter
 * l'analyse, 20 000 passent encore. Deux cent cinquante-six laissent une marge
 * de deux ordres de grandeur à ce qu'un humain écrit. */
#define HCT_BLOC_PROF_MAX 256

/* Un bloc d'instructions, jusqu'à l'un des mots de fin. `fins` est une liste
 * terminée par NULL ; le mot trouvé n'est PAS consommé. */
static HctNoeud *corps(HctAnalyseur *a, const char **fins)
{
    HctNoeud *bloc = hct_noeud(a->reserve, HCTN_BLOC, *hct_expr_jeton(a));
    if (!bloc) return NULL;

    if (++a->prof_bloc > HCT_BLOC_PROF_MAX) {
        a->prof_bloc--;
        hct_ajoute_fils(a->reserve, bloc,
                        hct_expr_faute(a, "blocks nested too deeply"));
        return bloc;
    }

    for (;;) {
        saute_separateurs(a);
        const HctJeton *j = hct_expr_jeton(a);
        if (j->genre == HCT_FIN) break;

        int stop = 0;
        for (int k = 0; fins[k]; k++)
            if (mot(j, fins[k])) { stop = 1; break; }
        if (stop) break;

        HctNoeud *i = hct_bloc_instruction(a);
        if (!i) break;
        hct_ajoute_fils(a->reserve, bloc, i);

        /* Une instruction doit se terminer avec sa ligne. Ce qui reste est
         * du texte que personne n'a su lire : on le signale et on saute la
         * ligne, plutôt que de boucler dessus. */
        if (!fin_instruction(hct_expr_jeton(a))) {
            hct_ajoute_fils(a->reserve, bloc,
                            hct_expr_faute(a, "unexpected text at end of line"));
            while (!fin_instruction(hct_expr_jeton(a)))
                hct_expr_avance(a);
        }
    }
    a->prof_bloc--;
    return bloc;
}

/* Consomme « end X », en vérifiant que X est bien attendu. */
static void ferme(HctAnalyseur *a, HctNoeud *n, const char *attendu)
{
    saute_eol(a);
    if (!mot_ici_b(a, "end")) {
        hct_ajoute_fils(a->reserve, n,
                        hct_expr_faute(a, "missing \"end\""));
        return;
    }
    hct_expr_avance(a);
    if (attendu && !mot_ici_b(a, attendu)) {
        hct_ajoute_fils(a->reserve, n,
                        hct_expr_faute(a, "\"end\" doesn't match"));
        return;
    }
    if (!hct_expr_fini(a)) hct_expr_avance(a);
}

/* Consomme « end X » s'il y en a un, sans se plaindre s'il n'y en a pas.
 *
 * Sert aux formes de « if » qui se referment d'elles-mêmes — « else » suivi
 * d'une instruction — mais derrière lesquelles l'auteur a pu écrire « end if »
 * quand même. On regarde deux jetons en avant sans rien consommer, et l'on ne
 * mange la paire que si elle est bien là. */
static void ferme_si_present(HctAnalyseur *a, const char *attendu)
{
    /* Seulement s'il n'y a pas de « if » au-dessus.
     *
     * Le script du calendrier d'Apple l'a montré :
     *
     *     if (…) then
     *       …
     *     else
     *       if it is a number then get error()
     *       if it is a date then
     *         …
     *       else get error()      <- ce si-là est clos ici
     *     end if                  <- mais ce « end if » est au si du dessus
     *     end repeat
     *
     * Manger ce « end if » décalait tout : le « end repeat » arrivait là où le
     * si extérieur attendait son « end », et le gestionnaire entier partait en
     * morceaux. Sans englobant, en revanche, personne d'autre ne peut le
     * réclamer, et le prendre ne coûte rien. */
    if (a->prof_si > 1) return;

    int garde = a->i;
    saute_eol(a);
    if (mot_ici_b(a, "end")) {
        hct_expr_avance(a);
        if (mot_ici_b(a, attendu)) {
            if (!hct_expr_fini(a)) hct_expr_avance(a);
            return;
        }
    }
    a->i = garde;      /* ni « end », ni le bon : on rend la position */
}

/* ----------------------------------------------------------------- IF */

static HctNoeud *analyse_if_corps(HctAnalyseur *a)
{
    HctNoeud *n = ouvre(a, HCTN_SI, "if", 1);
    if (!n) return NULL;

    hct_ajoute_fils(a->reserve, n, hct_expression(a));   /* la condition */

    /* « then » peut être sur la ligne de la condition, ou sur la sienne. */
    saute_eol(a);
    if (!mot_ici_b(a, "then")) {
        hct_ajoute_fils(a->reserve, n, hct_expr_faute(a, "\"then\" expected"));
        return n;
    }
    hct_expr_avance(a);

    static const char *FINS[] = { "else", "end", NULL };

    if (hct_expr_jeton(a)->genre == HCT_EOL) {
        /* forme à blocs */
        HctNoeud *b = corps(a, FINS);
        hct_ajoute_fils(a->reserve, n, b);

        saute_eol(a);
        if (mot_ici_b(a, "else")) {
            hct_expr_avance(a);
            if (hct_expr_jeton(a)->genre == HCT_EOL) {
                static const char *F2[] = { "end", NULL };
                hct_ajoute_fils(a->reserve, n, corps(a, F2));
            } else {
                /* « else » suivi d'une instruction SUR LA MÊME LIGNE clôt le
                 * si : il n'y a pas de « end if ». Attesté dans le script du
                 * dé de MacCam :
                 *     if decay > 4 then
                 *       …
                 *     else add 2 to horz
                 *     repeat                 <- instruction suivante
                 *
                 * Mais un auteur peut TOUT DE MÊME écrire « end if » derrière,
                 * et HyperCard l'accepte. Le refuser était grave, pas seulement
                 * bruyant : le « end if » orphelin était pris pour la fin du
                 * GESTIONNAIRE, tout ce qui suivait sortait du corps, et le
                 * vrai « end <nom> » devenait un envoi de message. */
                HctNoeud *sinon = hct_noeud(a->reserve, HCTN_BLOC,
                                            *hct_expr_jeton(a));
                hct_ajoute_fils(a->reserve, sinon, hct_bloc_instruction(a));
                hct_ajoute_fils(a->reserve, n, sinon);
                ferme_si_present(a, "if");
                return n;
            }
        }
        ferme(a, n, "if");
        return n;
    }

    /* forme d'une ligne : « if C then I », avec « else I » possible ensuite */
    HctNoeud *alors = hct_noeud(a->reserve, HCTN_BLOC, *hct_expr_jeton(a));
    hct_ajoute_fils(a->reserve, alors, hct_bloc_instruction(a));
    hct_ajoute_fils(a->reserve, n, alors);

    /* Le « else » qui suit peut être sur la ligne suivante — c'est le cas
     * dans le calendrier :  if … then drawCalendar it  /  else … */
    int garde = a->i;
    saute_eol(a);
    if (mot_ici_b(a, "else")) {
        hct_expr_avance(a);
        if (hct_expr_jeton(a)->genre == HCT_EOL) {
            static const char *F2[] = { "end", NULL };
            hct_ajoute_fils(a->reserve, n, corps(a, F2));
            ferme(a, n, "if");
        } else {
            HctNoeud *sinon = hct_noeud(a->reserve, HCTN_BLOC,
                                        *hct_expr_jeton(a));
            hct_ajoute_fils(a->reserve, sinon, hct_bloc_instruction(a));
            hct_ajoute_fils(a->reserve, n, sinon);
            /* Pas de ferme_si_present ici : le « then » tenait sur une seule
             * ligne, donc le si est déjà clos et un « end if » qui suivrait
             * appartient au si ENGLOBANT. C'est la forme
             *     if a then
             *       if b then beep
             *       else beep
             *     end if          <- au si extérieur
             * et la manger ici cassait l'imbrication. */
        }
    } else {
        a->i = garde;    /* pas de « else » : on rend la fin de ligne */
    }
    return n;
}

/* Le compteur de « if » ouverts encadre l'analyse, quelle qu'en soit la
 * sortie — analyse_if_corps en a plusieurs. */
static HctNoeud *analyse_if(HctAnalyseur *a)
{
    a->prof_si++;
    HctNoeud *n = analyse_if_corps(a);
    a->prof_si--;
    return n;
}

/* ------------------------------------------------------------- REPEAT */

static HctNoeud *analyse_repeat(HctAnalyseur *a)
{
    HctNoeud *n = ouvre(a, HCTN_REPETE, "repeat", 1);
    if (!n) return NULL;

    /* Combien de fautes AVANT l'en-tête : voir le contrôle de fin de ligne,
     * plus bas, qui ne doit pas s'ajouter à une plainte déjà émise. */
    int fautes_avant = a->nerreurs;

    if (mot_ici_b(a, "forever")) {
        hct_expr_avance(a);
        n->op = "forever";
    } else if (mot_ici_b(a, "while") || mot_ici_b(a, "until")) {
        n->op = mot_ici_b(a, "while") ? "while" : "until";
        hct_expr_avance(a);
        hct_ajoute_fils(a->reserve, n, hct_expression(a));
    } else if (mot_ici_b(a, "with")) {
        /* repeat with v = D to F [by P], ou « down to » pour décompter */
        n->op = "with";
        hct_expr_avance(a);
        hct_ajoute_fils(a->reserve, n, hct_expr_avale_mot(a));   /* la variable */
        if (hct_expr_op_ici(a, "=")) hct_expr_avance(a);
        else hct_ajoute_fils(a->reserve, n, hct_expr_faute(a, "\"=\" expected"));
        hct_ajoute_fils(a->reserve, n, hct_expression(a));       /* départ */
        if (mot_ici_b(a, "down")) { hct_expr_avance(a); n->op = "with down"; }
        if (mot_ici_b(a, "to")) hct_expr_avance(a);
        else hct_ajoute_fils(a->reserve, n, hct_expr_faute(a, "\"to\" expected"));
        hct_ajoute_fils(a->reserve, n, hct_expression(a));       /* arrivée */
        /* Le pas, facultatif : « repeat with i = 1 to 10 by 2 ».
         *
         * Sans lui, le « by 2 » retombait dans le corps de la boucle et
         * devenait un envoi de message exécuté à chaque tour, pendant que le
         * pas restait à 1 : dix tours au lieu de cinq, sans le moindre
         * signalement. Le nœud du pas est le fils qui précède le corps ;
         * l'exécuteur le reconnaît à la forme « with pas ». */
        if (mot_ici_b(a, "by")) {
            hct_expr_avance(a);
            n->op = !strcmp(n->op, "with down") ? "with down pas" : "with pas";
            hct_ajoute_fils(a->reserve, n, hct_expression(a));
        }
    } else if (mot_ici_b(a, "for") && mot_suivant_b(a, "each")) {
        /* repeat for each <sorte> <var> in <expression>
         *
         * La forme la plus courante des piles d'époque pour parcourir un
         * texte : « repeat for each line L in field "data" ». Elle n'était
         * reconnue par AUCUN des deux interpréteurs et retombait sur
         * « repeat N times », où « for » s'évaluait comme une variable jamais
         * affectée — donc valant son propre nom, donc zéro tour. La boucle ne
         * s'exécutait pas une seule fois, sans le moindre message.
         *
         * On note la sorte dans le nœud, comme un chunk : l'exécuteur n'a
         * plus qu'à découper. */
        hct_expr_avance(a);                     /* for  */
        hct_expr_avance(a);                     /* each */
        n->op = "each";
        n->sorte = HCT_CH_ITEM;
        if      (mot_ici_b(a, "char")  || mot_ici_b(a, "chars") ||
                 mot_ici_b(a, "character") || mot_ici_b(a, "characters"))
            n->sorte = HCT_CH_CHAR;
        else if (mot_ici_b(a, "word")  || mot_ici_b(a, "words"))
            n->sorte = HCT_CH_WORD;
        else if (mot_ici_b(a, "line")  || mot_ici_b(a, "lines"))
            n->sorte = HCT_CH_LINE;
        else if (mot_ici_b(a, "item")  || mot_ici_b(a, "items"))
            n->sorte = HCT_CH_ITEM;
        else
            hct_ajoute_fils(a->reserve, n,
                            hct_expr_faute(a, "char, word, item or line expected"));
        hct_expr_avance(a);                     /* la sorte */
        hct_ajoute_fils(a->reserve, n, hct_expr_avale_mot(a));   /* la variable */
        if (mot_ici_b(a, "in")) hct_expr_avance(a);
        else hct_ajoute_fils(a->reserve, n, hct_expr_faute(a, "\"in\" expected"));
        hct_ajoute_fils(a->reserve, n, hct_expression(a));       /* la source */
    } else if (hct_expr_jeton(a)->genre != HCT_EOL) {
        /* repeat [for] N [times]
         *
         * LE « FOR » EST FACULTATIF CHEZ HYPERCARD, et il manquait ici. La
         * grammaire d'origine est « repeat [for] <nombre> [times] » : les
         * deux mots encadrants s'omettent séparément, si bien que
         * « repeat 3 », « repeat 3 times », « repeat for 3 » et
         * « repeat for 3 times » sont la même boucle. Nous n'en acceptions
         * que les deux premières.
         *
         * « for » n'arrive ici que s'il n'est PAS suivi de « each » — la
         * branche du dessus a déjà pris « repeat for each line L in … ». Le
         * mot ne peut donc rien désigner d'autre, et le consommer ne ferme
         * aucune porte.
         *
         * Ce que ça donnait : « instruction attendue » à la colonne du
         * nombre, puis « texte inattendu en fin de ligne », puis ZÉRO tour
         * de boucle. Un script d'époque parfaitement valide ne tournait pas,
         * et les deux messages parlaient de la ligne sans nommer le mot qui
         * gênait. */
        if (mot_ici_b(a, "for")) hct_expr_avance(a);
        n->op = "times";
        hct_ajoute_fils(a->reserve, n, hct_expression(a));
        if (mot_ici_b(a, "times") || mot_ici_b(a, "time")) hct_expr_avance(a);
    } else {
        n->op = "forever";       /* « repeat » nu : boucle sans fin */
    }

    /* L'EN-TÊTE DOIT FINIR AVEC SA LIGNE, comme toute autre instruction.
     *
     * corps() pose ce contrôle après CHAQUE instruction — mais pour un
     * repeat, « l'instruction » englobe le corps et le « end repeat », si
     * bien que le contrôle tombe après le « end » et que ce qui traînait sur
     * la ligne d'en-tête a déjà été avalé par le corps. Le mot en trop
     * devenait alors la PREMIÈRE INSTRUCTION DE LA BOUCLE, réexécutée à
     * chaque tour :
     *
     *     repeat with i = 1 to 10 step 3      -- « step » n'est pas d'HyperTalk
     *     -> « personne ne répond à "step 3" », dix fois, et dix tours
     *
     * Dix messages qui parlent d'un envoi imaginaire, là où un seul devait
     * dire que la ligne d'en-tête n'est pas correcte. On signale ici, et on
     * saute jusqu'au bout de la ligne — exactement ce que fait corps() — de
     * sorte que le corps commence là où il doit.
     *
     * MAIS PAS DEUX PLAINTES POUR UNE SEULE FAUTE. Quand l'en-tête a déjà
     * échoué, ce qui reste sur la ligne est le RESTE de cette faute-là, pas
     * une seconde :
     *
     *     repeat with i = 1 up to 5           -- « up to » n'est pas d'HyperTalk
     *     -> « to » attendu                    (la vraie cause)
     *     -> texte inattendu en fin de ligne   (la même, redite)
     *
     * L'auteur sait déjà quoi corriger après la première ligne ; la seconde
     * ne fait que désigner le même mot sous un autre nom. On ne la dit donc
     * que si l'en-tête s'est lu SANS faute — on saute quand même jusqu'au
     * bout de la ligne, sinon le mot en trop redeviendrait la première
     * instruction du corps, ce qu'on vient justement d'empêcher. */
    if (!fin_instruction(hct_expr_jeton(a))) {
        if (a->nerreurs == fautes_avant)
            hct_ajoute_fils(a->reserve, n,
                            hct_expr_faute(a, "unexpected text at end of line"));
        while (!fin_instruction(hct_expr_jeton(a)))
            hct_expr_avance(a);
    }

    static const char *FINS[] = { "end", NULL };
    hct_ajoute_fils(a->reserve, n, corps(a, FINS));
    ferme(a, n, "repeat");
    return n;
}

/* ------------------------------------------------------ GESTIONNAIRES */

static HctNoeud *analyse_gestionnaire(HctAnalyseur *a, int fonction)
{
    HctNoeud *n = ouvre(a, HCTN_GESTIONNAIRE,
                        fonction ? "function" : "on", 1);
    if (!n) return NULL;

    if (hct_expr_jeton(a)->genre != HCT_IDENT) {
        hct_ajoute_fils(a->reserve, n, hct_expr_faute(a, "name expected"));
        return n;
    }
    HctJeton nom = *hct_expr_jeton(a);
    hct_ajoute_fils(a->reserve, n, hct_expr_avale_mot(a));

    /* Paramètres, séparés par des virgules :
     *   on markToday theNewDay,theOldDay
     *   function FindHandler HandlerName, HandlerType, TheScript */
    HctNoeud *params = hct_noeud(a->reserve, HCTN_LISTE, *hct_expr_jeton(a));
    while (hct_expr_jeton(a)->genre == HCT_IDENT) {
        hct_ajoute_fils(a->reserve, params, hct_expr_avale_mot(a));
        if (hct_expr_virgule(a)) continue;
        break;
    }
    hct_ajoute_fils(a->reserve, n, params);

    static const char *FINS[] = { "end", NULL };
    hct_ajoute_fils(a->reserve, n, corps(a, FINS));

    /* Le « end » doit reprendre le nom du gestionnaire. */
    saute_eol(a);
    if (!mot_ici_b(a, "end")) {
        hct_ajoute_fils(a->reserve, n, hct_expr_faute(a, "missing \"end\""));
        return n;
    }
    hct_expr_avance(a);

    /* LE NOM SE COMPARE SOUS SA FORME NORMALISÉE, DES DEUX CÔTÉS.
     *
     * mot() compare le jeton par sa forme normalisée quand il en a une :
     * « end sec » y arrive comme « seconds », puisque le lexer déplie les
     * synonymes de l'annexe F partout, sans regarder la position.
     *
     * Or on lui présentait ici le texte BRUT du nom d'ouverture — « sec ».
     * « seconds » ≠ « sec », et « function sec x … end sec » se faisait
     * refuser d'un « end ne reprend pas le nom » parfaitement faux : le nom
     * était bien repris, c'est la comparaison qui lisait les deux côtés dans
     * deux formes différentes.
     *
     * Dix-sept noms étaient inutilisables comme gestionnaire ou fonction —
     * sec, secs, abbr, abbrev, bg, bkgnd, btn, cd, char, fld, grey, hilite,
     * loc, mid, msg, poly, prev, rect, reg, tick — et une seule d'entre elles
     * suffisait à faire tomber TOUT le script : HypoGraph définit
     * « function sec x » pour la sécante, si bien que ses dix autres
     * gestionnaires, openStack compris, n'existaient plus.
     *
     * On normalise donc le nom attendu comme mot() normalise le jeton : une
     * seule forme, comparée à elle-même. */
    char attendu[128];
    if (nom.norme) {
        size_t l = strlen(nom.norme);
        if (l >= sizeof attendu) l = sizeof attendu - 1;
        memcpy(attendu, nom.norme, l);
        attendu[l] = '\0';
    } else hct_texte(&nom, attendu, sizeof attendu);
    if (!mot_ici_b(a, attendu))
        hct_ajoute_fils(a->reserve, n,
                        hct_expr_faute(a, "\"end\" doesn't repeat the name"));
    else hct_expr_avance(a);
    return n;
}

/* ------------------------------------------------------------- entrées */

HctNoeud *hct_bloc_instruction(HctAnalyseur *a)
{
    saute_eol(a);
    if (hct_expr_fini(a)) return NULL;

    /* Même garde-fou que pour les expressions : des « if » ou des « repeat »
     * imbriqués sans fin feraient déborder la pile. */
    if (a->prof > 400) return hct_expr_faute(a, "structure nested too deeply");

    if (mot_ici_b(a, "if"))       return analyse_if(a);
    if (mot_ici_b(a, "repeat"))   return analyse_repeat(a);
    if (mot_ici_b(a, "on"))       return analyse_gestionnaire(a, 0);
    if (mot_ici_b(a, "function")) return analyse_gestionnaire(a, 1);

    return hct_instruction(a);
}

HctNoeud *hct_bloc_script(HctAnalyseur *a)
{
    HctNoeud *s = hct_noeud(a->reserve, HCTN_BLOC, *hct_expr_jeton(a));
    if (!s) return NULL;
    for (;;) {
        saute_separateurs(a);
        if (hct_expr_fini(a)) break;
        HctNoeud *i = hct_bloc_instruction(a);
        if (!i) break;
        hct_ajoute_fils(a->reserve, s, i);
        if (!fin_instruction(hct_expr_jeton(a))) {
            hct_ajoute_fils(a->reserve, s,
                            hct_expr_faute(a, "unexpected text at end of line"));
            while (!fin_instruction(hct_expr_jeton(a)))
                hct_expr_avance(a);
        }
    }
    return s;
}
