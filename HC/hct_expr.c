/* hct_expr.c — expressions HyperTalk, descente récursive.
 * Voir hct_expr.h pour la table des priorités. */

#include "hct_expr.h"
#include "hct_cmd.h"
#include "hct_bloc.h"
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

/* ------------------------------------------------------- petits services */

static const HctJeton *ici(HctAnalyseur *a)
{
    return &a->lot->jetons[a->i];
}

/* UNE EXPRESSION S'ARRÊTE AUSSI DEVANT « else », ET PAS SEULEMENT EN FIN DE
 * LIGNE. C'est le mot qui sépare les deux branches d'un si écrit sur une ligne,
 * et il n'appartient à aucune expression de HyperTalk — on ne peut ni le
 * nommer, ni en faire une variable, ni le passer en argument.
 *
 * RELEVÉ DANS « Stack Templates », bouton « Log In » d'Apple :
 *
 *     if bg field "Log Name" then logIn else logOut
 *
 * refusé sur « texte inattendu en fin de ligne [logOut] ». Le si sur une ligne
 * était pourtant écrit et testé depuis longtemps ; ce qui manquait est un
 * niveau plus bas. « logIn » est un envoi de message, donc une commande à
 * argument FACULTATIF, et le motif décide d'attacher cet argument sur la seule
 * question « reste-t-il quelque chose sur la ligne ? ». Il restait « else » :
 * l'argument se collait, « else » devenait une variable, et c'est « logOut »
 * qui portait la faute — à un mot de la cause, ce qui est le plus cher.
 *
 * Deux mesures côte à côte le disent, et une seule ne l'aurait pas dit :
 *
 *     if x then put 1 into y else beep     ACCEPTÉ  (« into y » sature le motif)
 *     if x then beep else beep             REFUSÉ   (« beep » a un argument [e])
 *
 * La deuxième seule aurait fait chercher du côté du si ; les deux ensemble
 * nomment l'argument facultatif.
 *
 * Réparé ici plutôt que dans hct_cmd.c, et c'est le site qui compte : toute
 * commande à argument facultatif a le même défaut — « return else … », « exit
 * else … », un envoi de message quelconque. Corriger « beep » aurait laissé
 * cinquante portes jumelles ouvertes. Le bloc, lui, ne perd rien : il repère
 * son « else » par mot_ici_b, pas par cette fonction. */
static int mot_est(const HctJeton *j, const char *mot);

static int fini(HctAnalyseur *a)
{
    const HctJeton *j = ici(a);
    return j->genre == HCT_FIN || j->genre == HCT_EOL || mot_est(j, "else");
}

/* UN ARGUMENT ABSENT EST UNE CHAÎNE VIDE.
 *
 *     put PopUpMenu(list,,tp,lp) into it      -- Minkowski Stack 1, 1992
 *     monGestionnaire 1,,3
 *
 * HyperTalk admet la place vide entre deux virgules : le paramètre existe, et
 * il est vide. L'analyseur exigeait une expression à chaque place et levait
 * « expression attendue » — rapporté le 2 octobre. Seul « send », qui découpe
 * son TEXTE à part, s'en tirait déjà : « send "g 1,,3" » rendait trois
 * paramètres, le deuxième vide. Les deux autres chemins s'alignent sur lui.
 *
 * Le jeton est celui où l'on se trouve, réduit à zéro octet : la colonne d'une
 * faute éventuelle reste juste, et la reconstitution du texte source ne
 * s'étend pas. */
static HctNoeud *arg_vide(HctAnalyseur *a);

static void avance(HctAnalyseur *a)
{
    if (a->lot->jetons[a->i].genre != HCT_FIN) a->i++;
}

/* Le mot du jeton courant est-il `mot` ? Insensible à la casse, et l'on
 * regarde la forme normalisée quand le lexer en a trouvé une — ainsi « bg »
 * répond oui à « background ». */
static int mot_est(const HctJeton *j, const char *mot)
{
    if (j->genre != HCT_IDENT) return 0;
    if (j->norme) return !strcmp(j->norme, mot);
    int n = (int)strlen(mot);
    if (j->len != n) return 0;
    for (int k = 0; k < n; k++)
        if (tolower((unsigned char)j->deb[k]) != tolower((unsigned char)mot[k]))
            return 0;
    return 1;
}

static int mot_ici(HctAnalyseur *a, const char *mot)
{
    return mot_est(ici(a), mot);
}

/* Le jeton à `d` positions en avant est-il ce mot ? Sans dépasser la fin. */
static int mot_apres(HctAnalyseur *a, int d, const char *mot)
{
    int k = a->i + d;
    if (k >= a->lot->n) return 0;
    return mot_est(&a->lot->jetons[k], mot);
}

static int op_est(const HctJeton *j, const char *s)
{
    if (j->genre != HCT_OP) return 0;
    int n = (int)strlen(s);
    return j->len == n && !memcmp(j->deb, s, (size_t)n);
}

static int op_ici(HctAnalyseur *a, const char *s)
{
    return op_est(ici(a), s);
}

static HctNoeud *faute(HctAnalyseur *a, const char *msg)
{
    HctNoeud *n = hct_noeud(a->reserve, HCTN_ERREUR, *ici(a));
    if (n) n->msg = msg;
    a->nerreurs++;
    return n;
}

/* UNE EXPRESSION NE DÉPASSE PAS MILLE OPÉRATEURS.
 *
 * Les parenthèses et les « not » étaient bornés (HCT_PROF_MAX), pas les
 * CHAÎNES : « 1+1+1+… » se lit par une boucle, sans descendre, mais l'arbre
 * qu'elle bâtit penche à gauche et devient aussi profond que la chaîne est
 * longue. L'évaluateur, lui, y descend niveau par niveau.
 *
 * MESURÉ : un script qui fabrique « 1+1+…+1 » et le donne à value() passe à
 * 20 000 termes et PLANTE à 50 000 — débordement de la pile de 8 Mo,
 * l'application se ferme, et Cmd-. n'y peut rien. De même une longue suite
 * de « & ».
 *
 * MILLE, ET PAS CINQ MILLE : la première borne, cinq mille, tenait dans le
 * binaire optimisé et débordait encore sous ASan, dont les cadres de pile
 * sont plusieurs fois plus gros — le harnais chainelongue l'a montré à 4 000
 * termes. Un binaire de mise au point (Xcode, -O0) est entre les deux. Mille
 * opérateurs sur une ligne, c'est déjà plus de trois mille caractères : un
 * script d'HyperCard entier en tient 30 000. */
#define HCT_CHAINE_MAX 1000

static HctNoeud *binaire(HctAnalyseur *a, const char *op, HctJeton j,
                         HctNoeud *g, HctNoeud *d)
{
    if (++a->chaine > HCT_CHAINE_MAX)
        return faute(a, "expression too long");
    HctNoeud *n = hct_noeud(a->reserve, HCTN_BINAIRE, j);
    if (!n) return NULL;
    n->op = op;
    hct_ajoute_fils(a->reserve, n, g);
    hct_ajoute_fils(a->reserve, n, d);
    return n;
}

static HctNoeud *unaire(HctAnalyseur *a, const char *op, HctJeton j,
                        HctNoeud *f)
{
    HctNoeud *n = hct_noeud(a->reserve, HCTN_UNAIRE, j);
    if (!n) return NULL;
    n->op = op;
    hct_ajoute_fils(a->reserve, n, f);
    return n;
}

/* ------------------------------------------------ déclarations mutuelles */

static HctNoeud *rang_ou(HctAnalyseur *a);          /* 10, le plus faible */
static HctNoeud *rang_et(HctAnalyseur *a);          /* 9  */
static HctNoeud *rang_egalite(HctAnalyseur *a);     /* 8  */
static HctNoeud *rang_comparaison(HctAnalyseur *a); /* 7  */
static HctNoeud *rang_concat(HctAnalyseur *a);      /* 6  */
static HctNoeud *rang_somme(HctAnalyseur *a);       /* 5  */
static HctNoeud *rang_produit(HctAnalyseur *a);     /* 4  */
static HctNoeud *rang_puissance(HctAnalyseur *a);   /* 3  */
static HctNoeud *rang_unaire(HctAnalyseur *a);      /* 2  */
static HctNoeud *facteur(HctAnalyseur *a);          /* 1  */
static HctNoeud *chunk_ou_of(HctAnalyseur *a);
static HctNoeud *reference(HctAnalyseur *a);
static int reference_ici(HctAnalyseur *a);

/* ------------------------------------------- opérateurs en plusieurs mots
 *
 * Le lexer rend des IDENT séparés : « is not within » fait trois jetons. On
 * les assemble ici, en essayant les formes les plus longues d'abord — sans
 * quoi « is not in » serait pris pour « is not » suivi d'un « in » égaré.
 *
 * L'ordre de ce tableau est donc significatif.
 */
typedef struct { const char *m1, *m2, *m3; const char *op; } Compose;

static const Compose COMPOSES[] = {
    /* rang 7 */
    { "is", "not", "within", "is not within" },
    { "is", "not", "in",     "is not in"     },
    { "is", "not", "a",      "is not a"      },
    { "is", "not", "an",     "is not a"      },
    { "is", "within", NULL,  "is within"     },
    { "is", "in",     NULL,  "is in"         },
    { "is", "a",      NULL,  "is a"          },
    { "is", "an",     NULL,  "is a"          },
    { "contains", NULL, NULL, "contains"     },
    /* « does not contain » : de LiveCode et de SuperCard, PAS d'HyperCard —
     * mesuré le 26 octobre DANS HYPERCARD (Basilisk II), qui répond « Can't
     * understand this keyword ». Accepté ici à la demande de l'utilisatrice,
     * comme « chars » : une tolérance, voir docs/mesures/mots_absents.txt.
     * Aucun script d'HyperCard ne change de sens : trois mots qui suivent
     * un opérande n'y avaient aucune lecture. */
    { "does", "not", "contain", "does not contain" },
    /* rang 8 */
    { "is", "not",    NULL,  "is not"        },
    { "is", NULL,     NULL,  "is"            },
    { NULL, NULL, NULL, NULL }
};

/* Les types que « is a » peut tester. La liste vient de l'annexe I.
 *
 * Elle sert à lever une ambiguïté RÉELLE du langage : « x is a » compare x à
 * la variable nommée « a », alors que « x is a number » teste un type. Le
 * seul moyen de distinguer est de regarder si le mot qui suit « a » est un
 * type connu — c'est ce que fait HyperCard, et c'est pourquoi on ne peut pas
 * traiter « is a » comme un opérateur composé sans condition. */
static const char *TYPES_TESTES[] = {
    "number", "integer", "logical", "boolean", "point", "rect", "rectangle",
    "date", "string", NULL
};

static int type_teste_apres(HctAnalyseur *a, int d)
{
    int k = a->i + d;
    if (k >= a->lot->n) return 0;
    const HctJeton *j = &a->lot->jetons[k];
    if (j->genre != HCT_IDENT) return 0;
    for (int i = 0; TYPES_TESTES[i]; i++) {
        int n = (int)strlen(TYPES_TESTES[i]);
        if (j->len != n) continue;
        int egal = 1;
        for (int c = 0; c < n; c++)
            if (tolower((unsigned char)j->deb[c]) !=
                tolower((unsigned char)TYPES_TESTES[i][c])) { egal = 0; break; }
        if (egal) return 1;
    }
    return 0;
}

/* Si un opérateur composé commence ici, rend sa forme canonique et avance
 * d'autant. Sinon rend NULL sans rien consommer. `rang` filtre : 7 pour les
 * comparaisons, 8 pour les égalités — « is » seul ne doit pas être happé
 * par le rang 7. */
static const char *compose_ici(HctAnalyseur *a, int rang)
{
    for (int k = 0; COMPOSES[k].op; k++) {
        const Compose *c = &COMPOSES[k];
        int r = (!strcmp(c->op, "is") || !strcmp(c->op, "is not")) ? 8 : 7;
        if (r != rang) continue;
        if (!mot_ici(a, c->m1)) continue;
        if (c->m2 && !mot_apres(a, 1, c->m2)) continue;
        if (c->m3 && !mot_apres(a, 2, c->m3)) continue;
        int n = 1 + (c->m2 != NULL) + (c->m3 != NULL);

        /* « is a » / « is not a » : n'est l'opérateur de test de type que si
         * un type connu suit. Sinon « a » est une variable, et l'on ne prend
         * que « is » ou « is not ». */
        if (!strcmp(c->op, "is a") && !type_teste_apres(a, n)) continue;
        if (!strcmp(c->op, "is not a") && !type_teste_apres(a, n)) continue;
        for (int i = 0; i < n; i++) avance(a);
        return c->op;
    }
    return NULL;
}

/* ------------------------------------------------------- rangs 10 et 9 */

#define HCT_PROF_MAX 400

static HctNoeud *rang_ou(HctAnalyseur *a)
{
    if (a->prof == 0) a->chaine = 0;        /* une expression commence */
    if (++a->prof > HCT_PROF_MAX) {
        a->prof--;
        return faute(a, "expression nested too deeply");
    }
    HctNoeud *g = rang_et(a);
    while (!fini(a) && mot_ici(a, "or")) {
        HctJeton j = *ici(a); avance(a);
        g = binaire(a, "or", j, g, rang_et(a));
    }
    a->prof--;
    return g;
}

static HctNoeud *rang_et(HctAnalyseur *a)
{
    HctNoeud *g = rang_egalite(a);
    while (!fini(a) && mot_ici(a, "and")) {
        HctJeton j = *ici(a); avance(a);
        g = binaire(a, "and", j, g, rang_egalite(a));
    }
    return g;
}

/* ------------------------------------------------------------- rang 8 */

static HctNoeud *rang_egalite(HctAnalyseur *a)
{
    HctNoeud *g = rang_comparaison(a);
    for (;;) {
        if (fini(a)) break;
        HctJeton j = *ici(a);
        const char *op = NULL;

        if      (op_ici(a, "="))            { op = "=";  avance(a); }
        else if (op_ici(a, "<>"))           { op = "<>"; avance(a); }
        else if (op_ici(a, "\xE2\x89\xA0")) { op = "<>"; avance(a); }  /* ≠ */
        else                                 { op = compose_ici(a, 8); }

        if (!op) break;
        g = binaire(a, op, j, g, rang_comparaison(a));
    }
    return g;
}

/* ------------------------------------------------------------- rang 7 */

static HctNoeud *rang_comparaison(HctAnalyseur *a)
{
    HctNoeud *g = rang_concat(a);
    for (;;) {
        if (fini(a)) break;
        HctJeton j = *ici(a);
        const char *op = NULL;

        if      (op_ici(a, "<="))           { op = "<="; avance(a); }
        else if (op_ici(a, ">="))           { op = ">="; avance(a); }
        else if (op_ici(a, "\xE2\x89\xA4")) { op = "<="; avance(a); }  /* ≤ */
        else if (op_ici(a, "\xE2\x89\xA5")) { op = ">="; avance(a); }  /* ≥ */
        else if (op_ici(a, "<"))            { op = "<";  avance(a); }
        else if (op_ici(a, ">"))            { op = ">";  avance(a); }
        else                                 { op = compose_ici(a, 7); }

        if (!op) break;
        g = binaire(a, op, j, g, rang_concat(a));
    }
    return g;
}

/* ------------------------------------------------------------- rang 6 */

static HctNoeud *rang_concat(HctAnalyseur *a)
{
    HctNoeud *g = rang_somme(a);
    while (!fini(a) && (op_ici(a, "&&") || op_ici(a, "&"))) {
        const char *op = op_ici(a, "&&") ? "&&" : "&";
        HctJeton j = *ici(a); avance(a);
        g = binaire(a, op, j, g, rang_somme(a));
    }
    return g;
}

/* ------------------------------------------------------------- rang 5 */

static HctNoeud *rang_somme(HctAnalyseur *a)
{
    HctNoeud *g = rang_produit(a);
    while (!fini(a) && (op_ici(a, "+") || op_ici(a, "-"))) {
        const char *op = op_ici(a, "+") ? "+" : "-";
        HctJeton j = *ici(a); avance(a);
        g = binaire(a, op, j, g, rang_produit(a));
    }
    return g;
}

/* ------------------------------------------------------------- rang 4 */

static HctNoeud *rang_produit(HctAnalyseur *a)
{
    HctNoeud *g = rang_puissance(a);
    for (;;) {
        if (fini(a)) break;
        const char *op = NULL;
        if      (op_ici(a, "*"))     op = "*";
        else if (op_ici(a, "/"))     op = "/";
        else if (mot_ici(a, "div"))  op = "div";
        else if (mot_ici(a, "mod"))  op = "mod";
        if (!op) break;
        HctJeton j = *ici(a); avance(a);
        g = binaire(a, op, j, g, rang_puissance(a));
    }
    return g;
}

/* ------------------------------------------------------------- rang 3
 *
 * Associative à DROITE : 2^3^2 vaut 2^(3^2) = 512, et non (2^3)^2 = 64.
 * C'est la seule exception de tout le langage, et le guide la signale
 * explicitement. La récursion à droite suffit à l'obtenir. */

/* LE GARDE-FOU COMPTE ICI AUSSI, ET IL NE LE FAISAIT PAS.
 *
 * HCT_PROF_MAX n'était surveillé que par rang_ou, entré une fois par
 * expression — et une fois de plus par parenthèse ouvrante, ce qui explique
 * que « ((((((… » se fasse bien arrêter. Mais rang_puissance et rang_unaire
 * se rappellent DIRECTEMENT, sans toucher au compteur :
 *
 *     return binaire(a, "^", j, g, rang_puissance(a));
 *     return unaire(a, "not", j, rang_unaire(a));
 *
 * Un script n'avait donc qu'à empiler des « not », des moins unaires ou des
 * « ^ » pour creuser la pile C aussi profond qu'il voulait. Mesuré : 20 000
 * « not » passent, 60 000 font un SEGFAULT — sans jamais produire
 * « expression trop imbriquée ». L'application meurt sur un script, et c'est
 * ce que le garde-fou existait pour empêcher.
 *
 * UN SEUL COMPTEUR POUR LES TROIS, parce que c'est une seule pile C qu'on
 * protège. Le budget de 400 est donc partagé entre parenthèses et unaires ;
 * mesuré, une parenthèse en coûte maintenant deux, soit 200 niveaux
 * d'imbrication réels — très au-delà de ce qu'un script écrit à la main
 * atteint, et sans commune mesure avec les dizaines de milliers qu'il
 * fallait pour tuer le processus. */
static HctNoeud *rang_puissance_corps(HctAnalyseur *a);
static HctNoeud *rang_unaire_corps(HctAnalyseur *a);

static HctNoeud *rang_puissance(HctAnalyseur *a)
{
    if (++a->prof > HCT_PROF_MAX) {
        a->prof--;
        return faute(a, "expression nested too deeply");
    }
    HctNoeud *n = rang_puissance_corps(a);
    a->prof--;
    return n;
}

static HctNoeud *rang_unaire(HctAnalyseur *a)
{
    if (++a->prof > HCT_PROF_MAX) {
        a->prof--;
        return faute(a, "expression nested too deeply");
    }
    HctNoeud *n = rang_unaire_corps(a);
    a->prof--;
    return n;
}

static HctNoeud *rang_puissance_corps(HctAnalyseur *a)
{
    HctNoeud *g = rang_unaire(a);
    if (!fini(a) && op_ici(a, "^")) {
        HctJeton j = *ici(a); avance(a);
        return binaire(a, "^", j, g, rang_puissance(a));
    }
    return g;
}

/* ------------------------------------------------------------- rang 2
 *
 * Attention : « not » est ici, donc PLUS prioritaire que les comparaisons.
 * « not x = y » vaut donc « (not x) = y ». C'est contre-intuitif mais c'est
 * bien ce que dit l'annexe E, et HyperCard se comporte ainsi. */

static HctNoeud *rang_unaire_corps(HctAnalyseur *a)
{
    if (fini(a)) return faute(a, "expression expected");

    if (mot_ici(a, "not")) {
        HctJeton j = *ici(a); avance(a);
        return unaire(a, "not", j, rang_unaire(a));
    }
    if (op_ici(a, "-")) {
        HctJeton j = *ici(a); avance(a);
        return unaire(a, "neg", j, rang_unaire(a));
    }
    /* « there is a X » et ses variantes : unaire, rang 2 dans le guide. */
    if (mot_ici(a, "there") && mot_apres(a, 1, "is")) {
        HctJeton j = *ici(a);
        int d = 2;
        const char *op = "there is a";
        if (mot_apres(a, 2, "no"))                          { d = 3; op = "there is no"; }
        else if (mot_apres(a, 2, "not") &&
                 (mot_apres(a, 3, "a") || mot_apres(a, 3, "an"))) { d = 4; op = "there is no"; }
        else if (mot_apres(a, 2, "a") || mot_apres(a, 2, "an"))    { d = 3; }
        for (int k = 0; k < d; k++) avance(a);
        return unaire(a, op, j, rang_unaire(a));
    }
    return facteur(a);
}

/* ------------------------------------------------------------- rang 1 */

static HctNoeud *facteur(HctAnalyseur *a)
{
    if (fini(a)) return faute(a, "expression expected");

    HctJeton j = *ici(a);

    if (j.genre == HCT_NOMBRE) {
        avance(a);
        return hct_noeud(a->reserve, HCTN_NOMBRE, j);
    }
    if (j.genre == HCT_CHAINE) {
        avance(a);
        return hct_noeud(a->reserve, HCTN_CHAINE, j);
    }
    if (op_est(&j, "(")) {
        avance(a);
        int garde = a->sans_of, garde_in = a->sans_in;
        a->sans_of = 0; a->sans_in = 0;
        HctNoeud *dedans = rang_ou(a);
        a->sans_of = garde; a->sans_in = garde_in;
        if (!op_ici(a, ")")) return faute(a, "closing parenthesis expected");
        avance(a);
        return dedans;
    }
    if (j.genre == HCT_IDENT)
        return chunk_ou_of(a);

    if (j.genre == HCT_ERREUR) {
        avance(a);
        HctNoeud *n = hct_noeud(a->reserve, HCTN_ERREUR, j);
        if (n) n->msg = j.msg;
        a->nerreurs++;
        return n;
    }
    return faute(a, "expression expected");
}

/* --------------------------------------------------------- chunks et of
 *
 * Trois formes se ressemblent et commencent toutes par un IDENT :
 *
 *   char 3 of x            un chunk
 *   item 1 to 2 of x       un chunk avec bornes
 *   last word of x         un chunk avec ordinal
 *   the name of bg 3       une propriété
 *   random(6)              un appel
 *   x                      une simple variable
 *
 * On les distingue au fur et à mesure, sans revenir en arrière.
 */

static const struct { const char *mot; HctSorteChunk sorte; } SORTES[] = {
    { "character", HCT_CH_CHAR }, { "characters", HCT_CH_CHAR },
    { "word",      HCT_CH_WORD }, { "words",      HCT_CH_WORD },
    { "item",      HCT_CH_ITEM }, { "items",      HCT_CH_ITEM },
    { "line",      HCT_CH_LINE }, { "lines",      HCT_CH_LINE },
    { NULL, 0 }
};

static const struct { const char *mot; HctOrdinal ord; } ORDINAUX[] = {
    { "first", HCT_ORD_PREMIER }, { "second", HCT_ORD_DEUXIEME },
    { "third", HCT_ORD_TROISIEME }, { "fourth", HCT_ORD_QUATRIEME },
    { "fifth", HCT_ORD_CINQUIEME }, { "sixth", HCT_ORD_SIXIEME },
    { "seventh", HCT_ORD_SEPTIEME }, { "eighth", HCT_ORD_HUITIEME },
    { "ninth", HCT_ORD_NEUVIEME }, { "tenth", HCT_ORD_DIXIEME },
    { "middle", HCT_ORD_MILIEU }, { "last", HCT_ORD_DERNIER },
    { "any", HCT_ORD_QUELCONQUE },
    { NULL, 0 }
};

static int sorte_ici(HctAnalyseur *a, HctSorteChunk *s)
{
    for (int k = 0; SORTES[k].mot; k++)
        if (mot_ici(a, SORTES[k].mot)) { *s = SORTES[k].sorte; return 1; }
    return 0;
}

static int ordinal_ici(HctAnalyseur *a, HctOrdinal *o)
{
    for (int k = 0; ORDINAUX[k].mot; k++)
        if (mot_ici(a, ORDINAUX[k].mot)) { *o = ORDINAUX[k].ord; return 1; }
    return 0;
}

/* Un chunk complet : [ordinal] sorte [expr [to expr]] of <cible>.
 * Les chunks s'emboîtent — « word 2 of line 3 of me » — ce qu'on obtient
 * naturellement en analysant la cible par un appel récursif. */
static HctNoeud *chunk(HctAnalyseur *a, HctOrdinal ord)
{
    HctSorteChunk sorte;
    HctJeton j = *ici(a);
    if (!sorte_ici(a, &sorte)) return faute(a, "kind of chunk expected");
    avance(a);

    HctNoeud *n = hct_noeud(a->reserve, HCTN_CHUNK, j);
    if (!n) return NULL;
    n->sorte = sorte;
    n->ordinal = ord;

    /* Bornes, sauf si un ordinal les remplace. « the » est facultatif. */
    if (!ord && !mot_ici(a, "of") && !mot_ici(a, "in") && !fini(a)) {
        a->sans_of++;
        hct_ajoute_fils(a->reserve, n, rang_concat(a));
        if (mot_ici(a, "to")) {
            avance(a);
            hct_ajoute_fils(a->reserve, n, rang_concat(a));
        }
        a->sans_of--;
    }

    if (mot_ici(a, "of") || mot_ici(a, "in")) {
        avance(a);
        hct_ajoute_fils(a->reserve, n, chunk_ou_of(a));
    } else {
        HctNoeud *e = faute(a, "\"of\" expected after a chunk");
        hct_ajoute_fils(a->reserve, n, e);
    }
    return n;
}


/* ------------------------------------------------- références d'objets
 *
 * La grammaire complète est :
 *
 *   [the] [card|bg] <type> [id <expr> | <nom> | <rang> | <ordinal>]
 *                                                  [of <référence>]
 *   me | the target | this|next|previous card|background|stack
 *
 * Trois choses la rendent délicate, et ce sont les trois qui comptent pour
 * la greffe dans hc_core.c :
 *
 *  - « card field 1 » et « bg field 1 » sont deux objets différents. La
 *    portée doit être retenue, pas devinée.
 *  - « part 3 » compte boutons et champs mêlés, « field 3 » non.
 *  - « second » peut être un ordinal OU le nom d'un objet. On n'en décide
 *    qu'en regardant le mot suivant, et l'on revient en arrière sinon.
 */

static const struct { const char *mot; HctTypeObjet type; } TYPES_OBJ[] = {
    { "stack",      HCT_OBJ_STACK      },
    { "background", HCT_OBJ_BACKGROUND },
    { "backgrounds",HCT_OBJ_BACKGROUND },
    { "card",       HCT_OBJ_CARD       },
    { "cards",      HCT_OBJ_CARD       },
    { "button",     HCT_OBJ_BUTTON     },
    { "buttons",    HCT_OBJ_BUTTON     },
    { "field",      HCT_OBJ_FIELD      },
    { "fields",     HCT_OBJ_FIELD      },
    { "part",       HCT_OBJ_PART       },
    { "parts",      HCT_OBJ_PART       },
    /* Les menus de la barre. Pas de PLURIEL ici : « the menus » est une
     * fonction d'HyperCard, pas une référence d'objet, et « menuItems » est
     * un nom de fonction que les piles emploient réellement. */
    { "menuitem",   HCT_OBJ_MENUITEM   },
    { "menu",       HCT_OBJ_MENU       },
    /* Pas de pluriel : « the families » n'existe pas, et « family » seul n'a
     * aucun sens — une famille est toujours DÉSIGNÉE par son numéro. Le
     * garde de menu_designe_ici s'applique donc à elle aussi. */
    { "family",     HCT_OBJ_FAMILY     },
    /* Pas de pluriel : « the windows » est une FONCTION d'HyperCard. Et le
     * garde de menu s'applique : « window » n'est un objet que si un
     * désignateur le suit. « card window » et « message window » sont lus
     * avant d'arriver ici. */
    { "window",     HCT_OBJ_WINDOW     },
    /* Pas de pluriel, et un garde plus STRICT que celui des menus : voir
     * designateur_strict. « players » resterait une variable. */
    { "player",     HCT_OBJ_PLAYER     },
    { NULL, 0 }
};

/* Un menu n'est un OBJET que s'il est DÉSIGNÉ.
 *
 * « menu "Outils" », « menuItem 4 » : oui. Mais « menuItems() » — une
 * fonction que la pile des surfaces 3D définit vraiment — n'est pas un
 * objet, et sans cette prudence l'analyseur en faisait une référence de menu
 * suivie d'une parenthèse égarée : erreur de syntaxe sur une ligne
 * parfaitement légale, et tout le gestionnaire retombait à l'ancien
 * interpréteur.
 *
 * Les autres types n'ont pas besoin de ce garde : personne n'appelle sa
 * fonction « card » ou « background ». « menu », si. */
/* Mots qui ne peuvent pas être un désignateur : ils appartiennent à la
 * commande ou à l'expression qui entoure la référence. Sans cette liste,
 * « set rect of card c to X » verrait « to » pris pour le nom de la carte.
 *
 * Elle est remontée ici parce que designateur_suit, juste en dessous, la
 * consulte aussi : c'est elle qui empêche « put menu into x » de devenir un
 * menu nommé « into ». Une seule liste pour les deux, sans quoi l'une des
 * deux dériverait. */
static const char *STRUCTURELS[] = {
    "of", "in", "to", "into", "from", "before", "after", "by", "with", "at",
    "then", "else", "end", "is", "and", "or", "not", "contains", "while",
    "until", "down", "times", "time", "for", "as", "using", "the", "there",
    "div", "mod", "up", "repeat", NULL
};

/* « the <propriété> of » commence-t-il ici ? Un, deux ou trois mots entre
 * « the » et « of » : « the name of », « the short name of », « the number
 * of ». Voir son emploi, au désignateur d'une référence. */
static int propriete_designe(HctAnalyseur *a)
{
    if (!mot_ici(a, "the")) return 0;
    for (int k = a->i + 1; k < a->lot->n && k <= a->i + 4; k++) {
        const HctJeton *j = &a->lot->jetons[k];
        if (mot_est(j, "of")) return k > a->i + 1;
        if (j->genre != HCT_IDENT) return 0;
    }
    return 0;
}

static int designateur_suit(HctAnalyseur *a)
{
    int k = a->i + 1;
    if (k >= a->lot->n) return 0;
    const HctJeton *j = &a->lot->jetons[k];
    if (j->genre == HCT_CHAINE || j->genre == HCT_NOMBRE) return 1;
    if (mot_est(j, "id")) return 1;
    /* Une parenthèse DÉTACHÉE désigne encore : « menu (i) ». Collée au mot,
     * c'est un appel de fonction — le cas de menuItems() —, et seul l'écart
     * dans le source les distingue. */
    if (op_est(j, "(")) return j->deb != ici(a)->deb + ici(a)->len;

    /* UN MOT NU DÉSIGNE AUSSI, S'IL N'EST PAS STRUCTUREL.
     *
     * Ce commentaire disait le contraire : « on s'arrête là ; "menu
     * maVariable" serait légal en HyperTalk, mais l'accepter ferait de
     * "put menu into x" un menu nommé into ». L'objection était juste et le
     * remède trop large — il suffit d'exclure les mots qui STRUCTURENT une
     * phrase, ce que la liste STRUCTURELS fait déjà pour les autres types
     * d'objets depuis toujours.
     *
     * Les deux formes qu'il fallait protéger le sont par cette liste :
     *
     *     put menu into x            « into » est structurel   -> pas un menu
     *     the family of button "X"   « of »   est structurel   -> pas une famille
     *
     * et la seconde comptait double, « family » étant aussi un nom de
     * propriété : sans ce garde, « family of » se lirait comme une famille
     * désignée par une variable nommée « of ».
     *
     * Ce qui s'ouvre, en revanche, est ce que la référence HyperTalk promet
     * — un intExpr, une EXPRESSION entière :
     *
     *     put 6 into n
     *     put the selectedButton of family n
     *
     * qui rendait jusqu'ici un ÉCHO suivi d'une faute de syntaxe. Même chose
     * pour « the name of menu i ». */
    if (j->genre == HCT_IDENT) {
        for (int s = 0; STRUCTURELS[s]; s++)
            if (mot_est(j, STRUCTURELS[s])) return 0;
        return 1;
    }
    return 0;
}

/* UN ORDINAL DEVANT LE TYPE DÉSIGNE DÉJÀ, et le garde de menu ne doit pas s'y
 * appliquer. Le garde est là pour que « put menu into x » ne devienne pas un
 * menu nommé « into » : il exige qu'un désignateur SUIVE le mot de type. Mais
 * « last menuItem of menu "Templates" » met son désignateur DEVANT — et ce qui
 * suit est « of », qui est structurel. Le garde refusait donc le type, l'ordinal
 * était rendu, et la faute tombait sur « menuItem » : « texte inattendu en fin
 * de ligne ».
 *
 * Relevé sept fois dans « Stack Templates » d'Apple, sous quatre formes :
 *
 *     disable last menuItem of menu "Templates"
 *     enable  last menuItem of menu "Templates"
 *     set name of last menuItem of menu "Templates" to "Show Palette"
 *
 * « menuItem "A" of menu "T" » passait déjà, et c'est ce qui rendait le défaut
 * invisible : le désignateur cité satisfait le garde. Deux mesures côte à côte
 * le nomment — le nom cité passe, l'ordinal non — là où la seule forme fautive
 * aurait fait chercher du côté de « disable ».
 *
 * L'argument dit donc au garde qu'un désignateur a DÉJÀ été lu. Il n'est vrai
 * qu'aux deux appels qui suivent un ordinal ; partout ailleurs il vaut zéro, et
 * le garde travaille comme avant. */
/* LE GARDE DU PLAYER, plus strict que celui des menus : seuls une chaîne,
 * un nombre, « id » ou une parenthèse détachée le désignent. Un mot nu, non :
 * « put player into x », « add 1 to player », « put player score into … »
 * sont des VARIABLES dans les piles de jeux, et elles ne doivent pas changer
 * de sens. « player n » (le rang dans une variable) s'écrit donc
 * « player (n) ». */
static int designateur_strict(HctAnalyseur *a)
{
    int k = a->i + 1;
    if (k >= a->lot->n) return 0;
    const HctJeton *j = &a->lot->jetons[k];
    if (j->genre == HCT_CHAINE || j->genre == HCT_NOMBRE) return 1;
    if (mot_est(j, "id")) return 1;
    if (op_est(j, "(")) return j->deb != ici(a)->deb + ici(a)->len;
    return 0;
}

static int type_obj_ici_d(HctAnalyseur *a, HctTypeObjet *t, int deja_designe)
{
    for (int k = 0; TYPES_OBJ[k].mot; k++)
        if (mot_ici(a, TYPES_OBJ[k].mot)) {
            if (TYPES_OBJ[k].type == HCT_OBJ_PLAYER && !deja_designe && !designateur_strict(a))
                return 0;                 /* une variable, pas un player */
            if ((TYPES_OBJ[k].type == HCT_OBJ_MENU ||
                 TYPES_OBJ[k].type == HCT_OBJ_MENUITEM ||
                 TYPES_OBJ[k].type == HCT_OBJ_FAMILY ||
                 TYPES_OBJ[k].type == HCT_OBJ_WINDOW) &&
                !deja_designe && !designateur_suit(a))
                return 0;                 /* un simple mot, pas un objet */
            *t = TYPES_OBJ[k].type;
            return 1;
        }
    return 0;
}

static int type_obj_ici(HctAnalyseur *a, HctTypeObjet *t)
{
    return type_obj_ici_d(a, t, 0);
}

/* La portée n'a de sens que devant un bouton, un champ, une part — ou une
 * FAMILLE : « card » seul est un type, « card field » une portée. On ne
 * consomme donc le mot que si un type le suit.
 *
 * « card family 6 » et « bg family 6 » sont deux groupes DISTINCTS, exactement
 * comme « card field 1 » et « bg field 1 » sont deux objets distincts. Sans la
 * portée, on ne saurait pas lequel interroger. */
static int portee_ici(HctAnalyseur *a, HctPortee *p)
{
    const char *m = NULL;
    if      (mot_ici(a, "card"))       { *p = HCT_PORTEE_CARTE; m = "card"; }
    else if (mot_ici(a, "background")) { *p = HCT_PORTEE_FOND;  m = "background"; }
    if (!m) return 0;

    int garde = a->i;
    a->i++;
    HctTypeObjet t;
    if (type_obj_ici(a, &t) &&
        (t == HCT_OBJ_BUTTON || t == HCT_OBJ_FIELD || t == HCT_OBJ_PART ||
         t == HCT_OBJ_FAMILY || t == HCT_OBJ_PLAYER))
        return 1;                 /* le type suivant sera lu par l'appelant */
    a->i = garde;
    *p = HCT_PORTEE_AUCUNE;
    return 0;
}

static int mot_structurel(HctAnalyseur *a)
{
    for (int k = 0; STRUCTURELS[k]; k++)
        if (mot_ici(a, STRUCTURELS[k])) return 1;
    return 0;
}

/* Le « of <cible> » facultatif, commun à toutes les formes. */
static void attache_cible(HctAnalyseur *a, HctNoeud *n)
{
    if (!a->sans_of && (mot_ici(a, "of") || (mot_ici(a, "in") && !a->sans_in))) {
        avance(a);
        hct_ajoute_fils(a->reserve, n, chunk_ou_of(a));
    }
}

/* La boîte de messages, écrite « msg », « message box » ou « message window ».
 *
 * On ne prend PAS « message » tout seul : c'est un nom trop ordinaire — le
 * paramètre d'un gestionnaire, une variable — et l'en priver casserait des
 * scripts qui marchent. L'abréviation « msg », elle, ne désigne rien d'autre ;
 * on la reconnaît à ce que le lexer lui a posé une forme normalisée, ce que
 * le mot plein n'a pas.
 *
 * Sans cette reconnaissance, « put x into the message box » n'était pas
 * analysable : « box » restait sur la ligne et donnait « texte inattendu en
 * fin de ligne ». La faute suffisait à faire refuser le script ENTIER par
 * script_arbre(), donc à renvoyer tous ses gestionnaires à l'ancien
 * exécuteur — une ligne perdue en désactivait des centaines. */
static int boite_message_ici(HctAnalyseur *a)
{
    if (!mot_ici(a, "message")) return 0;
    if (ici(a)->norme) return 1;                  /* « msg » */
    return mot_apres(a, 1, "box") || mot_apres(a, 1, "window");
}

/* « tool window », « pattern window » : les palettes d'HyperCard, que la
 * démonstration « Run the Script » de « HyperTalk Reference » montre, cache
 * et déplace. Elles ont un nom chez HyperCard — « Tools », « Patterns » —, et
 * c'est ce nom que l'hôte reçoit, comme pour « window "Navigator" ».
 *
 * Deux mots, et le second est obligatoire : « tool » seul reste un mot
 * ordinaire, « choose tool 3 » ou une variable de ce nom. */
static const char *palette_fenetre_ici(HctAnalyseur *a)
{
    if (!mot_apres(a, 1, "window")) return NULL;
    if (mot_ici(a, "tool"))    return "Tools";
    if (mot_ici(a, "pattern")) return "Patterns";
    /* « scroll window » : la troisième palette du guide (« The Scroll window
     * is referred to as scroll window or window "Scroll" »). Relevé sur
     * « HyperEnvelope » et « HyperPatterns » (1992-1993) : « set loc of scroll
     * window to 0,240 ». « scroll » seul reste un mot ordinaire. */
    if (mot_ici(a, "scroll"))  return "Scroll";
    return NULL;
}

/* Analyse une référence d'objet à partir du jeton courant, en supposant que
 * l'appelant a déjà reconnu qu'il s'agit d'une. */
static HctNoeud *reference(HctAnalyseur *a)
{
    HctJeton j = *ici(a);

    /* tool window, pattern window : une fenêtre de l'hôte, sans désignateur ;
     * son nom est porté par `op`. */
    const char *palette = palette_fenetre_ici(a);
    if (palette) {
        avance(a);
        const HctJeton *jw = ici(a);
        avance(a);
        HctNoeud *n = hct_noeud(a->reserve, HCTN_OBJET, j);
        if (!n) return NULL;
        n->jeton.len = (int)((jw->deb + jw->len) - j.deb);
        n->typeobj = HCT_OBJ_WINDOW;
        n->designateur = HCT_DES_AUCUN;
        n->op = palette;
        return n;
    }

    /* me, the target, the message box */
    if (mot_ici(a, "me") || mot_ici(a, "target") || boite_message_ici(a)) {
        HctTypeObjet t = mot_ici(a, "me")     ? HCT_OBJ_ME
                       : mot_ici(a, "target") ? HCT_OBJ_TARGET
                                              : HCT_OBJ_MESSAGE;
        avance(a);
        if (t == HCT_OBJ_MESSAGE &&
            (mot_ici(a, "box") || mot_ici(a, "window"))) avance(a);
        HctNoeud *n = hct_noeud(a->reserve, HCTN_OBJET, j);
        if (!n) return NULL;
        n->typeobj = t;
        n->designateur = HCT_DES_AUCUN;
        return n;
    }

    /* this / next / previous <type> */
    HctRelatif rel = HCT_REL_AUCUN;
    if      (mot_ici(a, "this"))     rel = HCT_REL_CE;
    else if (mot_ici(a, "next"))     rel = HCT_REL_SUIVANT;
    else if (mot_ici(a, "previous")) rel = HCT_REL_PRECEDENT;
    if (rel) {
        int garde = a->i;
        a->i++;
        HctTypeObjet t;
        if (type_obj_ici(a, &t)) {
            /* Le jeton couvre « this background », pas le seul « this » :
             * la reconstitution du texte source doit rendre la référence
             * entière. Sans cela le pont envoyait « cards of this » à
             * l'ancien term_value, qui ne reconnaissait rien et retombait
             * sur le total de la pile. */
            const HctJeton *jtype = ici(a);
            avance(a);
            HctNoeud *n = hct_noeud(a->reserve, HCTN_OBJET, j);
            if (!n) return NULL;
            n->jeton.len = (int)((jtype->deb + jtype->len) - j.deb);
            n->typeobj = t;
            n->designateur = HCT_DES_RELATIF;
            n->relatif = rel;
            attache_cible(a, n);
            return n;
        }
        a->i = garde;
    }

    /* [ordinal] [portée] <type> [désignateur] */
    HctOrdinal ord = HCT_ORD_AUCUN;
    if (ordinal_ici(a, &ord)) {
        int garde = a->i;
        a->i++;
        HctPortee p2 = HCT_PORTEE_AUCUNE;
        HctTypeObjet t2;
        portee_ici(a, &p2);
        if (!type_obj_ici_d(a, &t2, 1)) { a->i = garde; ord = HCT_ORD_AUCUN; }
        else a->i = garde + 1;    /* on garde l'ordinal, on relit la suite */
    }

    HctPortee portee = HCT_PORTEE_AUCUNE;
    portee_ici(a, &portee);

    HctTypeObjet type;
    if (!type_obj_ici_d(a, &type, ord != HCT_ORD_AUCUN))
        return faute(a, "object type expected");
    /* LE JETON DU NŒUD COUVRE JUSQU'AU TYPE, et pas seulement le premier mot.
     *
     * Même remède que pour « this background », dix lignes plus haut, et il
     * n'avait jamais été appliqué ici. v3_source reconstitue le texte d'un
     * sous-arbre en prenant les bornes des jetons qu'il contient : quand un
     * DÉSIGNATEUR suit le type — « card field 1 » —, le jeton de l'enfant
     * pousse la borne au-delà du mot « field » et la reconstitution est
     * juste par accident. Un ordinal n'a pas d'enfant : le nœud ne couvrait
     * donc que « second », et le pont envoyait « second » tout court à
     * l'ancien moteur.
     *
     * Mesuré, et c'est une MAUVAISE RÉPONSE, pas une erreur :
     *
     *     put the name of second button   ->  card "Deux"
     *     put the name of third button    ->  card "Trois"
     *
     * L'ordinal survivait, le type disparaissait, et l'ancien moteur lisait
     * « second » comme la deuxième CARTE. On étend donc les bornes du jeton
     * au mot de type, ce qui rend la reconstitution exacte quel que soit le
     * désignateur — et, au passage, nomme la référence entière dans les
     * messages d'erreur. */
    const HctJeton *jtype = ici(a);
    avance(a);

    HctNoeud *n = hct_noeud(a->reserve, HCTN_OBJET, j);
    if (!n) return NULL;
    if (jtype && jtype->deb && j.deb && jtype->deb >= j.deb)
        n->jeton.len = (int)((jtype->deb + jtype->len) - j.deb);
    n->typeobj = type;
    n->portee = portee;

    if (ord) {
        n->designateur = HCT_DES_ORDINAL;
        n->ordinal = ord;
    } else if (mot_ici(a, "id")) {
        avance(a);
        n->designateur = HCT_DES_ID;
        a->sans_of++;
        /* rang_somme, pas rang_concat : voir le commentaire sous le
         * désignateur numérique, deux blocs plus bas — même raison, même
         * remède, ici pour « card id n ». */
        hct_ajoute_fils(a->reserve, n, rang_somme(a));
        a->sans_of--;
    } else if (ici(a)->genre == HCT_CHAINE) {
        n->designateur = HCT_DES_NOM;
        a->sans_of++;
        /* UN NOM CITÉ NE PREND AUCUN OPÉRATEUR, ET C'EST LA DIFFÉRENCE AVEC LE
         * RANG. C'était rang_somme (5), qui laisse passer l'arithmétique :
         *
         *     updateCalendar bg field "Year" + 1,"scroll left"
         *
         * devenait « le champ dont le NOM est "Year" + 1 », et l'on obtenait
         * « un nombre est attendu ici » — une faute qui ne nomme pas sa cause,
         * sur une ligne où rien n'a l'air d'un nombre.
         *
         * LE RANG GARDE SON DROIT À L'ARITHMÉTIQUE, lui, et c'est voulu : « card
         * i + 1 » désigne la carte suivante, et le bloc d'en dessous le dit. La
         * différence n'est pas un caprice : un RANG est un nombre, donc calculer
         * dessus a un sens ; un nom CITÉ est un littéral, et « "Year" + 1 » n'en
         * est pas un. Rien ne peut le prolonger.
         *
         * MESURÉ SUR LE CORPUS avant d'y toucher — 4369 lignes de HyperTalk
         * d'Apple, quatre piles. Un désignateur cité suivi d'un opérateur
         * arithmétique y paraît TROIS fois, et les trois veulent « la valeur de
         * la chose, puis l'opération » :
         *
         *     updateCalendar bg field "Year" + 1,"scroll left"
         *     updateCalendar bg field "Year" - 1,"scroll right"
         *     put round(height of bg field "Monday" / textHeight of bg field "Monday")
         *
         * ZÉRO contre-exemple : pas une ligne du corpus ne nomme un objet par une
         * expression arithmétique. Et la troisième est celle que je n'aurais pas
         * cherchée — une DIVISION entre deux propriétés — dont la faute était
         * encore plus trompeuse : « propriété ou fonction inconnue : textHeight »,
         * parce que le nom avait avalé tout le reste de la ligne.
         *
         * Ces trois lignes sont dans le gabarit « Month Calendar » d'Apple, sur
         * les boutons d'année suivante et précédente. Elles tournent à chaque
         * clic : une pile livrée ne les porterait pas si HyperCard les refusait. */
        hct_ajoute_fils(a->reserve, n, facteur(a));
        a->sans_of--;
    } else if (ici(a)->genre == HCT_NOMBRE || op_ici(a, "(")) {
        n->designateur = HCT_DES_RANG;
        a->sans_of++;
        /* rang_somme (5), pas rang_concat (6) : le désignateur numérique
         * garde le droit à l'arithmétique — « card i + 1 » — mais s'arrête
         * avant « & »/« && ». Avec rang_concat, « card 1 && x » lisait « 1
         * && x » comme LE RANG, avalait tout le « && x » dans la référence,
         * et ne laissait rien à l'opérateur de concaténation qui l'entoure :
         * « the name of card 1 && the name of card 2 » perdait le second
         * terme en entier, sans le moindre message d'erreur. */
        hct_ajoute_fils(a->reserve, n, rang_somme(a));
        a->sans_of--;
    } else if (type == HCT_OBJ_CARD && mot_ici(a, "window")) {
        /* « CARD WINDOW » S'ARRÊTE AU MOT « window ».
         *
         * La fenêtre de la pile n'a pas de type à elle : elle se lit comme
         * la carte de rang <window>, et v3_est_fenetre (hc_core.c) reconnaît
         * cette forme. Mais le rang se lit par rang_somme, qui prend
         * l'arithmétique — « card i + 1 » est la carte suivante —, si bien
         * que
         *
         *     put (bottom of target + top of card window + 1) into tp
         *
         * cherchait la carte de rang « window + 1 », et levait « un nombre
         * est attendu ici ». Rapporté le 2 octobre sur une vraie pile ; déjà
         * vrai de l'ancien moteur. Un mot, et rien d'autre : le « + 1 » est
         * à l'expression qui entoure. */
        n->designateur = HCT_DES_RANG;
        a->sans_of++;
        hct_ajoute_fils(a->reserve, n, facteur(a));
        a->sans_of--;
    } else if (propriete_designe(a)) {
        /* « GO TO STACK THE SHORT NAME OF ME » : une propriété désigne.
         *
         * « the » est structurel (STRUCTURELS), et la référence s'arrêtait
         * donc au mot « stack » : « cette pile ». La propriété restait à
         * côté, et « go » allait à la pile où l'on était déjà — sans un mot,
         * ni erreur ni the result. Relevé DANS HC (l'application) par
         * l'utilisatrice le 27 octobre, sur le bouton d'un lanceur de piles ;
         * « go to stack (the short name of me) » marchait. Ce qu'en fait
         * HyperCard sans parenthèses : NON MESURÉ — au pire, une tolérance de
         * plus.
         *
         * Seule la forme « the <propriété> of » désigne, et c'est voulu :
         * « the » reste structurel partout ailleurs. La propriété se lit
         * comme un facteur, « of » compris — d'où l'absence de sans_of. */
        n->designateur = HCT_DES_RANG;
        hct_ajoute_fils(a->reserve, n, facteur(a));
    } else if (ici(a)->genre == HCT_IDENT && !mot_structurel(a)) {
        /* Désignateur pris dans une variable : « card whichCard »,
         * « bg field "x" of card theCard ». Le nom ou le rang n'est connu
         * qu'à l'exécution, d'où un désignateur qui porte une expression.
         * La liste des mots structurels évite d'avaler « to » dans
         * « set rect of ... of card c to ... ». */
        n->designateur = HCT_DES_RANG;
        a->sans_of++;
        hct_ajoute_fils(a->reserve, n, rang_somme(a));
        a->sans_of--;
    } else {
        n->designateur = HCT_DES_AUCUN;   /* « the name of stack » */
    }

    attache_cible(a, n);
    return n;
}

/* Une référence commence-t-elle ici ? On regarde sans consommer. */
static int reference_ici(HctAnalyseur *a)
{
    if (mot_ici(a, "me") || mot_ici(a, "target")) return 1;
    /* Sans cette ligne, la branche « boîte de messages » de reference() était
     * inatteignable : c'est ici que l'on décide d'y aller. */
    if (boite_message_ici(a)) return 1;
    if (palette_fenetre_ici(a)) return 1;
    HctTypeObjet t;
    if (type_obj_ici(a, &t)) return 1;
    if (mot_ici(a, "this") || mot_ici(a, "next") || mot_ici(a, "previous")) {
        int k = a->i + 1;
        if (k < a->lot->n) {
            HctAnalyseur b = *a; b.i = k;
            if (type_obj_ici(&b, &t)) return 1;
        }
        return 0;
    }
    HctOrdinal o;
    if (ordinal_ici(a, &o)) {
        HctAnalyseur b = *a; b.i = a->i + 1;
        HctPortee p;
        portee_ici(&b, &p);
        /* L'ordinal DÉSIGNE : même argument qu'à type_obj_ici_d, et il fallait
         * le porter ici AUSSI. Sans lui, « last menuItem of menu "T" » était
         * écarté avant même d'être lu — ce guichet décide si l'on entre dans
         * reference(), et corriger la lecture sans corriger le guichet ne
         * changeait rien. Le site jumeau est ce que ce projet rate le plus
         * souvent. */
        if (type_obj_ici_d(&b, &t, 1)) return 1;
    }
    return 0;
}

/* Adjectifs de propriété, annexe I du guide : « the long name of me »,
 * « the abbreviated date », « the short id of this card ». Ils qualifient la
 * propriété qui suit et ne sont pas des noms en eux-mêmes. */
static const char *ADJECTIFS[] = {
    "long", "short", "abbreviated", "english", "plain", "numeric", NULL
};

static int adjectif_ici(HctAnalyseur *a)
{
    for (int k = 0; ADJECTIFS[k]; k++)
        if (mot_ici(a, ADJECTIFS[k])) return 1;
    return 0;
}

static HctNoeud *chunk_ou_of_corps(HctAnalyseur *a);

/* Les fonctions d'agrégat, seules à prendre une liste derrière « of » :
 * « the average of 1,2,3 ». Ce sont exactement celles que l'évaluateur sait
 * calculer sur un nombre quelconque d'arguments. */
static int nom_agregat(const HctJeton *j)
{
    static const char *N[] = { "min", "max", "sum", "average", "avg", NULL };
    for (int k = 0; N[k]; k++) if (mot_est(j, N[k])) return 1;
    return 0;
}

/* Les CONSTANTES de HyperTalk — la liste de CONSTANTES, dans hct_eval.c.
 * Aucune n'est une propriété : « quote of type » ne veut rien dire, et un
 * nom de constante ne prend donc jamais « of » derrière lui.
 *
 * Relevé sur « HyperPatterns » (1992) :
 *
 *     answer file "Find " & quote & "HyperPatterns Template" & quote of type painting
 *
 * « quote of type » se lisait « la propriété quote de l'objet type », le motif
 * de « answer file » (« e [of type e] ») ne trouvait plus son « of type », et
 * « painting » restait en fin de ligne. Toute ligne qui colle ici était
 * refusée : aucune ne change de sens. */
static int nom_constante(const HctJeton *j)
{
    static const char *N[] = {
        "empty", "return", "space", "tab", "comma", "quote", "colon",
        "linefeed", "formfeed", "true", "false", "up", "down",
        "zero", "one", "two", "three", "four", "five", "six", "seven",
        "eight", "nine", "ten", NULL
    };
    for (int k = 0; N[k]; k++) if (mot_est(j, N[k])) return 1;
    return 0;
}

/* « the » facultatif devant une propriété, une fonction ou un ordinal.
 *
 * On le CONSOMME comme avant, mais on en garde la trace sur le nœud produit.
 * Sans elle, « the date » et « date » donnaient le même arbre, et
 * l'évaluateur ne pouvait plus faire la différence entre un nom de propriété
 * et un mot ordinaire — voir feuille() dans hct_eval.c, qui s'en sert pour
 * refuser « the zorglub » tout en continuant d'accepter « go card canard ».
 *
 * Le drapeau se pose sur ce que le corps rend, quel que soit son genre : la
 * question « y avait-il un article ? » ne dépend pas de ce qui suit. */
static HctNoeud *chunk_ou_of(HctAnalyseur *a)
{
    /* LES CHAÎNES DE « of » SE COMPTENT AUSSI. « char 1 of char 1 of … » et
     * « the length of the length of … » descendent par ici sans passer par
     * rang_ou : cinquante mille d'affilée débordaient la pile de
     * l'ANALYSEUR lui-même. Mesuré, même plantage que les longues chaînes
     * d'opérateurs (HCT_CHAINE_MAX). */
    if (++a->prof > HCT_PROF_MAX) {
        a->prof--;
        return faute(a, "expression nested too deeply");
    }
    int article = 0;
    if (mot_ici(a, "the")) { avance(a); article = 1; }

    HctNoeud *n = chunk_ou_of_corps(a);
    if (n && article) n->article = 1;
    a->prof--;
    return n;
}

static HctNoeud *chunk_ou_of_corps(HctAnalyseur *a)
{
    /* « the recent cards » et « the recent names » : deux mots pour un seul
     * nom de propriété. Avant les adjectifs et avant les types d'objet, parce
     * que « cards » EST un type d'objet : traité plus bas, « recent » aurait
     * été jeté et « the recent cards » aurait rendu la carte courante.
     *
     * Sans cette règle l'analyseur refusait la ligne — et une ligne refusée
     * condamne le gestionnaire ENTIER à l'ancien interprète, pour un mot. */
    if (mot_ici(a, "recent")) {
        if (mot_apres(a, 1, "cards") || mot_apres(a, 1, "names")) {
            const HctJeton *suiv = &a->lot->jetons[a->i + 1];
            HctJeton j = *ici(a);
            j.len = (int)((suiv->deb + suiv->len) - j.deb);
            j.norme = NULL;         /* « recent cards », pas le synonyme de cards */
            a->i += 2;
            return hct_noeud(a->reserve, HCTN_IDENT, j);
        }
    }

    /* « marked cards » : « marked » qualifie le TYPE D'OBJET, pas la propriété
     * qui suit. Même piège que « recent cards » ci-dessus, pour la même
     * raison — « cards » est un type d'objet, donc la mécanique des adjectifs
     * (qui ne s'applique qu'au chemin des noms nus) aurait laissé tomber le
     * mot, et « the number of marked cards » aurait compté TOUTES les cartes.
     *
     * En pratique l'analyseur refusait carrément la ligne : « texte inattendu
     * en fin de ligne ». Un marquage qu'on peut poser et lire mais pas
     * compter ne sert à rien.
     *
     * On analyse la référence normalement, puis on pose son drapeau « marque ».
     * Le nœud reste un HCTN_OBJET au pluriel nu, donc « the number of … »
     * prend bien le chemin du comptage — lequel lit le drapeau et ne retient
     * que les cartes marquées. */
    if (mot_ici(a, "marked")) {
        HctAnalyseur b = *a; b.i = a->i + 1;
        if (reference_ici(&b)) {
            HctJeton jm = *ici(a);
            avance(a);
            HctNoeud *r = reference(a);
            if (r) {
                r->marque = 1;
                /* Le jeton s'étend aussi d'un mot vers la gauche, pour que les
                 * messages d'erreur et la reconstitution du texte source
                 * nomment « marked cards » et non « cards ». */
                const char *fin = r->jeton.deb + r->jeton.len;
                r->jeton.deb = jm.deb;
                r->jeton.len = (int)(fin - jm.deb);
                r->jeton.col = jm.col;
            }
            return r;
        }
    }

    /* Un adjectif ne vaut que s'il qualifie quelque chose.
     *
     * On retient son JETON, pas son texte : le nœud qui suivra étendra ses
     * bornes pour couvrir « long time » et non le seul « time ». Sans cela
     * l'adjectif disparaissait de l'arbre, et le pont — qui reconstitue le
     * texte source à partir des jetons — demandait « the time » au lieu de
     * « the long time », rendant l'heure sans les secondes. */
    const HctJeton *jadj = NULL;
    if (adjectif_ici(a)) {
        const HctJeton *suiv = (a->i + 1 < a->lot->n) ? &a->lot->jetons[a->i+1]
                                                      : NULL;
        if (suiv && suiv->genre == HCT_IDENT) {
            jadj = ici(a);
            avance(a);
        }
    }

    /* Un moins unaire comme cible : « line 5 of -24 ». Rare à la main, mais
     * parfaitement légal, et le générateur aléatoire le produit vite. */
    if (op_ici(a, "-")) return rang_unaire(a);

    /* Une chaîne ou un nombre comme cible : « char 2 of "abcde" ». Le cas
     * paraît artificiel mais il vient vite dans les tests, et HyperTalk
     * l'autorise partout où une expression est attendue. */
    if (ici(a)->genre == HCT_CHAINE || ici(a)->genre == HCT_NOMBRE) {
        HctJeton jl = *ici(a);
        avance(a);
        return hct_noeud(a->reserve,
                         jl.genre == HCT_CHAINE ? HCTN_CHAINE : HCTN_NOMBRE, jl);
    }

    /* Une parenthèse comme cible : « the number of lines of (char 1 to n of x) ». */
    if (op_ici(a, "(")) {
        HctJeton jp = *ici(a);
        avance(a);
        int garde = a->sans_of, garde_in = a->sans_in;
        a->sans_of = 0; a->sans_in = 0;
        HctNoeud *dedans = rang_ou(a);
        a->sans_of = garde; a->sans_in = garde_in;
        if (!op_ici(a, ")")) return faute(a, "closing parenthesis expected");
        avance(a);
        (void)jp;
        return dedans;
    }

    HctOrdinal ord = HCT_ORD_AUCUN;
    if (ordinal_ici(a, &ord)) {
        /* « last word of x » : ordinal puis sorte. Sinon l'ordinal était en
         * fait un nom ordinaire — « second » peut nommer un fond. */
        HctSorteChunk s;
        int j = a->i;
        a->i++;
        if (sorte_ici(a, &s)) return chunk(a, ord);
        a->i = j;
        ord = HCT_ORD_AUCUN;
    }

    HctSorteChunk s;
    if (sorte_ici(a, &s)) return chunk(a, HCT_ORD_AUCUN);

    /* Une référence d'objet ? */
    if (reference_ici(a)) return reference(a);

    /* Sinon un nom : variable, propriété, constante, ou appel de fonction. */
    HctJeton j = *ici(a);
    if (j.genre != HCT_IDENT) return faute(a, "name expected");
    avance(a);

    HctNoeud *n = hct_noeud(a->reserve, HCTN_IDENT, j);
    if (!n) return NULL;
    if (jadj) {
        /* Le jeton s'étend de l'adjectif à la fin du nom, pour que la
         * reconstitution du texte source rende « long time ». */
        n->jeton.deb = jadj->deb;
        n->jeton.len = (int)((j.deb + j.len) - jadj->deb);
        n->jeton.col = jadj->col;
    }
    if (op_ici(a, "(")) {                       /* appel : f(a, b) */
        avance(a);
        HctNoeud *appel = hct_noeud(a->reserve, HCTN_APPEL, j);
        if (!appel) return NULL;
        hct_ajoute_fils(a->reserve, appel, n);
        int garde = a->sans_of, garde_in = a->sans_in;
        a->sans_of = 0; a->sans_in = 0;
        if (!op_ici(a, ")")) {
            for (;;) {
                if (op_ici(a, ",") || op_ici(a, ")"))
                    hct_ajoute_fils(a->reserve, appel, arg_vide(a));
                else
                    hct_ajoute_fils(a->reserve, appel, rang_ou(a));
                if (op_ici(a, ",")) { avance(a); continue; }
                break;
            }
        }
        a->sans_of = garde; a->sans_in = garde_in;
        if (!op_ici(a, ")"))
            hct_ajoute_fils(a->reserve, appel,
                            faute(a, "closing parenthesis expected"));
        else avance(a);
        n = appel;
    }

    /* « X of Y » : propriété, ou appartenance. Jamais derrière une constante
     * (voir nom_constante). */
    while (!a->sans_of && (mot_ici(a, "of") || (mot_ici(a, "in") && !a->sans_in))
           && !(n && n->genre == HCTN_IDENT && nom_constante(&n->jeton))) {

        /* « the average of 1,2,3 » : les fonctions d'agrégat acceptent une
         * LISTE derrière « of ». On en fait un APPEL — average(1,2,3) —, forme
         * que l'évaluateur sait déjà calculer, plutôt qu'un second chemin à
         * tenir d'accord avec le premier.
         *
         * Sans cela la virgule restait sur le carreau : « texte inattendu en
         * fin de ligne ». Et une ligne refusée coûtait naguère le gestionnaire
         * entier. */
        if (n && n->genre == HCTN_IDENT && nom_agregat(&n->jeton)) {
            avance(a);
            HctNoeud *appel = hct_noeud(a->reserve, HCTN_APPEL, n->jeton);
            if (!appel) return n;
            hct_ajoute_fils(a->reserve, appel, n);
            int garde = a->sans_of; a->sans_of = 0;
            for (;;) {
                /* rang_somme et non rang_ou : la liste s'arrête AVANT la
                 * concaténation. « "[" & the average of 1,2 & "]" » doit se
                 * lire « … & average(1,2) & … », pas « average(1, 2 & "]") » —
                 * la liste happait tout ce qui suivait, et la moyenne portait
                 * sur un texte. Les éléments restent des expressions
                 * arithmétiques complètes, ce qui est tout ce qu'une moyenne
                 * peut vouloir. */
                hct_ajoute_fils(a->reserve, appel, rang_somme(a));
                if (op_ici(a, ",")) { avance(a); continue; }
                break;
            }
            a->sans_of = garde;
            n = appel;
            continue;
        }

        HctJeton jof = *ici(a);
        avance(a);
        HctNoeud *of = hct_noeud(a->reserve, HCTN_OF, jof);
        if (!of) return n;
        hct_ajoute_fils(a->reserve, of, n);
        hct_ajoute_fils(a->reserve, of, chunk_ou_of(a));
        n = of;
    }
    return n;
}

/* ------------------------------------------------------------- entrées */

void hct_analyseur_init(HctAnalyseur *a, const HctLot *lot, HctReserve *r)
{
    a->lot = lot;
    a->i = 0;
    a->reserve = r;
    a->nerreurs = 0;
    a->sans_of = 0;
    a->sans_in = 0;
    a->prof = 0;
    a->prof_si = 0;
    a->prof_bloc = 0;
    a->chaine = 0;
}

HctNoeud *hct_expression(HctAnalyseur *a)
{
    return rang_ou(a);
}

/* Analyse une expression en s'arrêtant sous le rang du « or ». Sert aux
 * commandes où « or » est un séparateur et non un opérateur — les boutons
 * d'« answer ». */
HctNoeud *hct_expression_sans_ou(HctAnalyseur *a)
{
    if (a->prof == 0) a->chaine = 0;
    return rang_et(a);
}

HctNoeud *hct_analyse_texte(const char *src, HctLot *lot, HctReserve *r,
                            int *nerr)
{
    hct_lex(src, lot);
    HctAnalyseur a;
    hct_analyseur_init(&a, lot, r);
    HctNoeud *n = hct_expression(&a);
    if (!fini(&a)) {
        a.nerreurs++;
        HctNoeud *e = hct_noeud(r, HCTN_ERREUR, *ici(&a));
        if (e) {
            e->msg = "unexpected text after the expression";
            HctNoeud *pere = hct_noeud(r, HCTN_LISTE, *ici(&a));
            if (pere) {
                hct_ajoute_fils(r, pere, n);
                hct_ajoute_fils(r, pere, e);
                n = pere;
            }
        }
    }
    if (nerr) *nerr = a.nerreurs + lot->nerr;
    return n;
}

/* ------------------------------------------ services offerts à hct_cmd.c
 *
 * hct_cmd.c pilote l'analyse par une table de motifs, mais n'a pas accès aux
 * fonctions statiques d'ici. Ces quelques passe-plats lui suffisent, et
 * gardent le reste de l'analyseur privé. */

int hct_expr_fini(HctAnalyseur *a) { return fini(a); }

const HctJeton *hct_expr_jeton(HctAnalyseur *a) { return ici(a); }

const HctJeton *hct_expr_jeton_apres(HctAnalyseur *a, int d)
{
    int k = a->i + d;
    return (k < a->lot->n) ? &a->lot->jetons[k] : NULL;
}

int hct_expr_virgule(HctAnalyseur *a)
{
    if (!op_ici(a, ",")) return 0;
    avance(a);
    return 1;
}

HctNoeud *hct_expr_faute(HctAnalyseur *a, const char *msg)
{
    return faute(a, msg);
}

HctNoeud *hct_expr_ouvre_commande(HctAnalyseur *a, const char *verbe, int nmots)
{
    HctJeton j = *ici(a);
    for (int k = 0; k < nmots; k++) avance(a);
    HctNoeud *n = hct_noeud(a->reserve, HCTN_COMMANDE, j);
    if (n) n->op = verbe;
    return n;
}

/* Consomme le mot imposé par un motif et en fait un HCTN_MOTCLE. L'arbre le
 * garde : « put x into y » et « put x after y » ne diffèrent que par lui. */
HctNoeud *hct_expr_avale_motcle(HctAnalyseur *a, const char *el, int len,
                                int alternative)
{
    HctJeton j = *ici(a);
    avance(a);
    HctNoeud *n = hct_noeud(a->reserve, HCTN_MOTCLE, j);
    if (!n) return NULL;
    /* Retrouver l'alternative retenue et la copier dans la réserve.
     *
     * Une copie est nécessaire : `el` pointe dans un littéral de la table des
     * motifs, où les alternatives sont séparées par « | » et non terminées
     * par un zéro. Un tampon tournant, lui, se faisait recycler au bout de
     * seize mots-clés — « set cursor to watch » s'affichait alors avec le
     * « into » d'une commande antérieure. */
    int k = 0, deb = 0;
    for (int i = 0; i <= len; i++) {
        if (i == len || el[i] == '|') {
            if (k == alternative) {
                n->op = hct_reserve_texte(a->reserve, el + deb, i - deb);
                return n;
            }
            deb = i + 1; k++;
        }
    }
    return n;
}

void hct_expr_avance(HctAnalyseur *a) { avance(a); }

int hct_expr_op_ici(HctAnalyseur *a, const char *s) { return op_ici(a, s); }

/* Consomme un mot brut, sans l'analyser comme expression. */
HctNoeud *hct_expr_avale_mot(HctAnalyseur *a)
{
    HctJeton j = *ici(a);
    avance(a);
    return hct_noeud(a->reserve, HCTN_IDENT, j);
}

/* --------------------------------------------------------- instruction */

HctNoeud *hct_instruction(HctAnalyseur *a)
{
    if (fini(a)) return NULL;

    HctNoeud *c = hct_commande(a);
    if (c) return c;

    /* Filet : un nom suivi d'arguments est un message envoyé dans la
     * hiérarchie d'objets. C'est ainsi que « dieFall » ou
     * « markToday newDay,oldDay » s'exécutent, et c'est pour cela qu'un
     * verbe inconnu ne doit JAMAIS produire une erreur de syntaxe. */
    HctJeton j = *ici(a);
    if (j.genre != HCT_IDENT) {
        HctNoeud *e = faute(a, "command expected");
        avance(a);
        return e;
    }
    avance(a);
    HctNoeud *m = hct_noeud(a->reserve, HCTN_MESSAGE, j);
    if (!m) return NULL;
    m->op = "message";
    while (!fini(a)) {
        if (op_ici(a, ","))
            hct_ajoute_fils(a->reserve, m, arg_vide(a));
        else
            hct_ajoute_fils(a->reserve, m, rang_ou(a));
        if (op_ici(a, ",")) {
            avance(a);
            /* « g 1, » : la virgule finale annonce une place, vide. */
            if (fini(a)) hct_ajoute_fils(a->reserve, m, arg_vide(a));
            continue;
        }
        break;
    }
    return m;
}

static HctNoeud *arg_vide(HctAnalyseur *a)
{
    HctJeton j = *ici(a);
    j.genre = HCT_CHAINE;
    j.len = 0;
    return hct_noeud(a->reserve, HCTN_CHAINE, j);
}
