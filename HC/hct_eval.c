/* hct_eval.c — évaluation des expressions. Voir hct_eval.h pour l'hôte. */

#include "hct_eval.h"
#include "hct_chunk.h"
#include "hct_expr.h"
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <limits.h>     /* INT_MAX : la borne des longueurs d'une valeur */
#include <stdio.h>

void hct_ctx_init(HctContexte *ctx, HctHote hote)
{
    ctx->hote = hote;
    ctx->erreur = NULL;
    ctx->fautif = NULL;
    ctx->prof_valeur = 0;
}
 

/* ATTENTION : `msg` EST GARDÉ PAR POINTEUR, IL N'EST PAS COPIÉ.
 *
 * Il doit donc vivre au moins aussi longtemps que le contexte : un littéral,
 * ou ctx->message. Un tampon de pile ne convient PAS — le message n'est lu
 * qu'au vidage des erreurs, bien après le retour de l'appelant.
 *
 * Le contrat n'était écrit nulle part parce que tous les appelants passaient
 * un littéral, ce qui le rendait vrai par accident. Le premier à composer son
 * message dynamiquement — le rapport de boucle emballée — est tombé dedans
 * immédiatement, et asan l'a signalé d'un « stack-use-after-return ».
 *
 * Pour un message composé, voir hct_ctx_faute_nom juste en dessous, qui copie
 * dans ctx->message, ou faire de même. */
const char HCT_INTERROMPU[] = "stop requested";

int hct_ctx_interrompu(HctContexte *ctx)
{
    if (!ctx->hote.interrompu || !ctx->hote.interrompu(ctx->hote.donnees))
        return 0;
    if (!ctx->erreur) { ctx->erreur = HCT_INTERROMPU; ctx->fautif = NULL; }
    return 1;
}

void hct_ctx_faute(HctContexte *ctx, const HctNoeud *n, const char *msg)
{
    if (ctx->erreur) return;        /* on garde la PREMIÈRE faute */
    ctx->erreur = msg;
    ctx->fautif = n;
}

/* LES TEXTES D'HYPERCARD POUR UN OBJET ABSENT, mesurés DANS HYPERCARD
 * (Basilisk II) par l'utilisatrice le 27 novembre, dans la boîte de message :
 *
 *     put card field "zzz"     There is no card field "zzz".
 *     hide button "zzz"        There is no card button "zzz".
 *
 * Un bouton sans portée est un bouton de CARTE, mesuré par la seconde ligne.
 * NON MESURÉ, et déduit de la règle d'HyperTalk : un champ sans portée est
 * un champ de FOND (« bkgnd field ») ; la forme d'un rang (« card field
 * 3 ») et d'un id (« card field id 3 ») ; les cartes, fonds et piles, qui ne
 * passent pas par ici et gardent leur texte d'avant.
 *
 * Rend 1 si la phrase est écrite : un bouton ou un champ, désigné par un
 * nom, un rang ou un id écrits en clair dans le script. */
int hct_phrase_objet_absent(const HctNoeud *n, char *out, size_t taille)
{
    while (n && n->genre == HCTN_OF && n->nfils > 0) n = n->fils[n->nfils - 1];
    if (!n || n->genre != HCTN_OBJET || !out || taille == 0) return 0;
    if (n->typeobj != HCT_OBJ_BUTTON && n->typeobj != HCT_OBJ_FIELD) return 0;
    /* UN OBJET ÉCRIT SEUL, sans « of … ». « field "X" of card "Absente" »
     * peut manquer par sa CARTE : nommer le champ accuserait le mauvais
     * objet, avec assurance. Rejoué au réenregistrement des témoins, le 27
     * novembre. Ce cas-là garde l'ancien texte, en attendant la mesure. */
    if (n->nfils != 1 || !n->fils[0]) return 0;
    const HctNoeud *d = n->fils[0];
    if (d->genre != HCTN_CHAINE && d->genre != HCTN_NOMBRE) return 0;
    int bouton = n->typeobj == HCT_OBJ_BUTTON;
    const char *portee = n->portee == HCT_PORTEE_CARTE ? "card"
                       : n->portee == HCT_PORTEE_FOND  ? "bkgnd"
                       : bouton ? "card" : "bkgnd";
    const char *type = bouton ? "button" : "field";
    int l = d->jeton.len > 200 ? 200 : d->jeton.len;
    switch (n->designateur) {
    case HCT_DES_NOM:
        snprintf(out, taille, "There is no %s %s \"%.*s\".", portee, type, l, d->jeton.deb);
        return 1;
    case HCT_DES_RANG:
        snprintf(out, taille, "There is no %s %s %.*s.", portee, type, l, d->jeton.deb);
        return 1;
    case HCT_DES_ID:
        snprintf(out, taille, "There is no %s %s id %.*s.", portee, type, l, d->jeton.deb);
        return 1;
    default:
        return 0;
    }
}

/* La faute d'un objet absent : la phrase d'HyperCard quand on sait l'écrire,
 * l'ancien texte sinon. */
void hct_ctx_faute_objet(HctContexte *ctx, const HctNoeud *n)
{
    char t[300];
    if (hct_phrase_objet_absent(n, t, sizeof t))
        hct_ctx_faute_txt(ctx, n, "%s", t);
    else
        hct_ctx_faute(ctx, n, "no such object");
}

/* UNE PROPRIÉTÉ QUE PERSONNE NE CONNAÎT, sur un objet qui existe. HyperCard
 * accuse la COMMANDE qui la porte — mesuré DANS HYPERCARD (Basilisk II) le
 * 27 novembre : « put the zorglub of card 1 » dit « Can't understand
 * arguments of "put". ». C'est hct_exec qui connaît la commande : il
 * réécrit la faute en sortant de l'instruction (voir HCT_FAUTE_ARGUMENTS).
 * Hors d'une commande — dans la condition d'un « if » —, le texte reste
 * celui-ci : non mesuré. */
const char HCT_FAUTE_ARGUMENTS[] = "unknown property";

void hct_ctx_faute_nom(HctContexte *ctx, const HctNoeud *n,
                       const char *quoi, const char *nom)
{
    if (ctx->erreur) return;
    snprintf(ctx->message, sizeof ctx->message, "%s: %s", quoi, nom ? nom : "?");
    ctx->erreur = ctx->message;
    ctx->fautif = n;
}

/* LA MÊME, AVEC UN FORMAT, et elle est ici plutôt que chez l'appelant parce que
 * hct_ctx_faute garde le POINTEUR du message et non sa copie : composer dans un
 * tampon local rendrait une erreur qui pointe sur de la pile libérée, et
 * composer dans ctx->message SANS passer par ici écraserait le message d'une
 * faute déjà posée — les deux autres commencent par « si une faute est déjà
 * là, on garde la première », et une troisième voie qui l'oublierait perdrait
 * la cause première au profit de la conséquence. */
void hct_ctx_faute_txt(HctContexte *ctx, const HctNoeud *n, const char *fmt, ...)
{
    if (ctx->erreur) return;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(ctx->message, sizeof ctx->message, fmt, ap);
    va_end(ap);
    ctx->erreur = ctx->message;
    ctx->fautif = n;
}

/* ---------------------------------------------------------- constantes
 *
 * HyperTalk en compte une vingtaine. Elles ne sont pas des variables : on ne
 * peut pas leur affecter de valeur, et elles priment sur une variable de même
 * nom. `empty` vaut la chaîne vide, `return` le saut de ligne, etc. */
static const struct { const char *nom, *val; } CONSTANTES[] = {
    { "empty",    ""      },
    { "return",   "\n"    },
    { "space",    " "     },
    { "tab",      "\t"    },
    { "comma",    ","     },
    { "quote",    "\""    },
    { "colon",    ":"     },
    /* « linefeed » est le caractère 10, distinct de « return » (13) : MESURÉ
     * DANS HYPERCARD (Basilisk II) par l'utilisatrice le 13 novembre,
     * « charToNum(linefeed) » y rend 10. HC range « return » sous l'octet 10 ;
     * le caractère 10 d'HyperCard est donc ici l'octet 13, celui que rend
     * « numToChar(10) » (voir le croisement dans numToChar). */
    { "linefeed", "\r"    },
    { "formfeed", "\f"    },
    { "true",     "true"  },
    { "false",    "false" },
    { "up",       "up"    },
    { "down",     "down"  },
    { "zero",     "0"     }, { "one",   "1" }, { "two",   "2" },
    { "three",    "3"     }, { "four",  "4" }, { "five",  "5" },
    { "six",      "6"     }, { "seven", "7" }, { "eight", "8" },
    { "nine",     "9"     }, { "ten",   "10" },
    { NULL, NULL }
};

static const char *constante(const char *nom)
{
    for (int k = 0; CONSTANTES[k].nom; k++)
        if (!strcasecmp(nom, CONSTANTES[k].nom)) return CONSTANTES[k].val;
    return NULL;
}

/* « pi » a sa propre entrée : sa valeur est celle que HyperCard donne, à
 * vingt décimales, et non un M_PI tronqué. */
static const char *PI_HC = "3.14159265358979323846";

/* ------------------------------------------------------------ services */

static char *texte_du(const HctNoeud *n)
{
    char *s = malloc((size_t)n->jeton.len + 1);
    if (!s) return NULL;
    memcpy(s, n->jeton.deb, (size_t)n->jeton.len);
    s[n->jeton.len] = '\0';
    return s;
}

static HctValeur concat(HctValeur a, HctValeur b, const char *entre)
{
    /* LA SOMME EN size_t, ET BORNÉE AVANT D'ÊTRE UN int.
     *
     * « a.len + le + b.len » se calculait en int : au-delà d'INT_MAX, un
     * débordement signé — comportement indéfini —, puis un malloc d'une
     * taille absurde et des memcpy qui, eux, gardaient les vraies longueurs.
     * Le cast en size_t arrivait après l'addition, trop tard. Signalé par un
     * audit extérieur ; NON MESURÉ, il faut deux chaînes d'un gigaoctet. Même
     * contrat que hct_chunk_ecrit : au-delà de ce qu'un int décrit, échec. */
    size_t le = entre ? strlen(entre) : 0;
    size_t besoin = (size_t)a.len + le + (size_t)b.len;
    if (besoin > (size_t)INT_MAX) return hct_val_echec();
    int n = (int)besoin;
    HctValeur r;
    /* LA CONCATÉNATION REND DU TEXTE, jamais un nombre brut — et c'est
     * mesuré : sous le gabarit « 0.0 », « put sqrt(2) & "" » rend 1.4 chez
     * HyperCard comme ici. Le « & » est une conversion en texte, donc il met
     * en forme, à la différence de « * ». */
    r.a_brut = 0; r.brut = 0;
    r.txt = malloc((size_t)n + 1);
    if (!r.txt) return hct_val_echec();
    memcpy(r.txt, a.txt, (size_t)a.len);
    if (le) memcpy(r.txt + a.len, entre, le);
    memcpy(r.txt + a.len + le, b.txt, (size_t)b.len);
    r.txt[n] = '\0';
    r.len = n;
    return r;
}

/* --------------------------------------------------------- arithmétique */

/* Une chaine vide, ou faite de blancs, vaut-elle pour rien ? */
static int est_vide(const char *s)
{
    if (!s) return 1;
    while (*s) { if (!isspace((unsigned char)*s)) return 0; s++; }
    return 1;
}

static HctValeur arith(HctContexte *ctx, const HctNoeud *n, const char *op,
                       HctValeur a, HctValeur b)
{
    /* Le VIDE vaut zero en arithmetique, comme dans HyperCard ou « empty + 1 »
     * donne 1.
     *
     * Ce n'est pas une commodite : des piles entieres en dependent. Graph Maker
     * boucle « repeat with slice = 1 to dataCount + 1 », un tour de plus que le
     * nombre de lignes pour refermer le camembert, et son dernier passage
     * calcule « pi * (line slice of pieData) / total » sur une ligne qui
     * n'existe pas. Refuser le vide y arretait le trace.
     *
     * Un texte non vide et non numerique reste une faute : c'est la difference
     * entre une case laissee blanche et une donnee erronee. */
    if (!est_vide(a.txt) && !hct_est_nombre(a.txt)) {
        hct_ctx_faute(ctx, n, "Expected number here.");
        return hct_val_vide();
    }
    if (!est_vide(b.txt) && !hct_est_nombre(b.txt)) {
        hct_ctx_faute(ctx, n, "Expected number here.");
        return hct_val_vide();
    }
    /* LE SEUL ENDROIT QUI REGARDE LE NOMBRE BRUT.
     *
     * Quand l'opérande sort d'une fonction, son texte a déjà été mis en forme
     * — c'est ce que fait HyperCard aussi dès qu'on l'affiche ou qu'on le
     * range — mais l'ARITHMÉTIQUE, elle, doit travailler sur la valeur non
     * arrondie. Mesuré : « put 10*sqrt(2) » rend 14.1 sous le gabarit « 0.0 »,
     * et « put 1000*sin(z) » rend 21.8 ; HC rendait 14.0 et 0.0, parce qu'il
     * relisait le texte arrondi de son propre retour.
     *
     * Le 0.0 était le plus parlant : mille fois un sinus arrondi à zéro font
     * zéro. Ce n'était plus un arrondi, c'était la valeur entière perdue.
     *
     * Le résultat, lui, repart en hct_val_calcul : les opérateurs mettent en
     * forme. C'est ce qui fait « put 1/3*3 » -> 0.9, mesuré, et qui serait
     * faux si l'on propageait le brut. */
    double x = a.a_brut ? a.brut : (est_vide(a.txt) ? 0 : hct_vers_nombre(a.txt));
    double y = b.a_brut ? b.brut : (est_vide(b.txt) ? 0 : hct_vers_nombre(b.txt));
    double r = 0;

    if      (!strcmp(op, "+")) r = x + y;
    else if (!strcmp(op, "-")) r = x - y;
    /* ZÉRO FOIS L'INFINI est le produit invalide de SANE, et il porte son
     * propre code — mesuré : « put 0*(1/0) » rend NAN(008). Le C rend là
     * aussi un NaN sans charge. */
    else if (!strcmp(op, "*"))
        r = ((x == 0 && isinf(y)) || (isinf(x) && y == 0))
            ? hct_nan_code(8) : x * y;
    /* DIVISER PAR ZÉRO REND UNE VALEUR, PAS UNE ERREUR.
     *
     * C'est l'arithmétique SANE du Macintosh, celle dont HyperCard se sert :
     * « 1/0 » vaut INF, « 0/0 » vaut NAN(004). Mesuré sur une pile d'époque —
     * HypoGraph 0.91 — dont le traceur affiche « -.500,NAN(004) » là où la
     * courbe traverse sa singularité. HC y ouvrait un dialogue « division par
     * zéro », et c'était doublement faux : l'erreur n'existe pas chez
     * HyperCard, et la pile avait justement écrit le code qui traite ces
     * valeurs — « if y contains "NAN" or y is "INF" then … » — code qui ne
     * pouvait donc jamais s'exécuter.
     *
     * L'équation en cause vaut la peine d'être citée, parce qu'elle explique
     * pourquoi ce n'est pas un cas tordu :
     *
     *     y = (x+2)*(x-3/2)^2*(x+1/2)/(x+1/2)/5
     *
     * Le facteur (x+1/2) est au numérateur ET au dénominateur. La courbe est
     * lisse partout, y compris en -1/2 où elle a une valeur limite
     * parfaitement définie — seul le CALCUL y passe par 0/0. Avec theScale à
     * 64, la souris avance par pas de 1/64 et frappe -0.5 exactement. La
     * courbe était donc intraçable, pour un point sur mille.
     *
     * Le C fait déjà le bon travail pour x≠0 : x/0 rend ±INF en respectant le
     * signe. On ne s'occupe donc que de 0/0, dont le NaN naturel ne porte
     * aucun code — on y met le 4 de SANE.
     *
     * SEULE « / » REND UNE VALEUR. « div » ET « mod » REFUSENT.
     *
     * Mesuré sous HyperCard, les trois cas séparément :
     *
     *     put 1/0      ->  INF          une valeur
     *     put 7 div 0  ->  dialogue « can't div by zero »
     *     put 0 div 0  ->  dialogue « can't div by zero »
     *     put 5 mod 0  ->  dialogue « can't mod by 0 »
     *
     * Et il a fallu les mesurer un par un. Ayant établi que « / » rendait une
     * valeur, j'ai étendu la règle aux deux autres — en notant que je n'étais
     * pas sûr de leur CODE SANE, et pas du tout que je n'étais pas sûr de la
     * NATURE de la réponse. J'ai douté du chiffre et pas de la forme.
     *
     * La cohérence est pourtant lisible une fois qu'on la voit : « div » et
     * « mod » sont des opérations ENTIÈRES. L'arithmétique SANE, qui fabrique
     * INF et les NaN, est celle des flottants ; elle ne s'applique pas, et
     * HyperCard vérifie explicitement avant de diviser.
     *
     * Reste « divide … by 0 », la COMMANDE, dans hct_exec.c : elle suit la
     * règle de « / » puisqu'elle en est la forme impérative, et ce n'est pas
     * encore mesuré. C'est écrit là-bas. */
    else if (!strcmp(op, "/")) {
        r = (x == 0 && y == 0) ? hct_nan_code(4) : x / y;
    }
    else if (!strcmp(op, "div")) {
        if (y == 0) {
            hct_ctx_faute(ctx, n, "can't div by zero");
            return hct_val_vide();
        }
        r = trunc(x / y);
    }
    else if (!strcmp(op, "mod")) {
        if (y == 0) {
            hct_ctx_faute(ctx, n, "can't mod by 0");
            return hct_val_vide();
        }
        r = fmod(x, y);
    }
    else if (!strcmp(op, "^")) r = pow(x, y);

    return hct_val_calcul(r);
}

/* ------------------------------------------------------- appartenance */

/* « a is in b » : recherche de sous-chaîne, casse ignorée comme partout
 * ailleurs en HyperTalk. */
static int contient(const char *grand, const char *petit)
{
    if (!*petit) return 1;
    size_t lg = strlen(grand), lp = strlen(petit);
    if (lp > lg) return 0;
    for (size_t i = 0; i + lp <= lg; i++)
        if (!strncasecmp(grand + i, petit, lp)) return 1;
    return 0;
}

/* « x is within r » : le point x est-il dans le rectangle r ?
 * Les deux sont des listes de nombres séparés par des virgules. */
static int dans_rect(const char *pt, const char *rect)
{
    double p[2], r[4];
    if (sscanf(pt, "%lf,%lf", &p[0], &p[1]) != 2) return 0;
    if (sscanf(rect, "%lf,%lf,%lf,%lf", &r[0], &r[1], &r[2], &r[3]) != 4) return 0;
    return p[0] >= r[0] && p[0] <= r[2] && p[1] >= r[1] && p[1] <= r[3];
}

/* Le calendrier, POUR LA BIBLIOTHÈQUE SEULE.
 *
 * Ce qui suit n'est pas un second analyseur de dates : c'est le sous-ensemble
 * que hct_eval sait vérifier sans rien connaître du monde — la forme
 * « m/j/a », celle que HyperTalk écrit. Dès qu'un hôte est branché, c'est LUI
 * qui répond (voir plus bas), avec la définition dont `convert` se sert, et ce
 * chemin-ci ne sert plus. Il existe pour que la bibliothèque employée seule
 * réponde juste plutôt que de répondre toujours non.
 *
 * Ce qu'il corrige dans les deux cas : « sscanf(v, "%d/%d/%d") == 3 » ne
 * regardait ni la QUEUE de la chaîne — « 12/25/96patate » passait — ni le
 * CALENDRIER — « 99/99/99 » passait aussi, alors qu'il n'y a pas de 99e mois. */
static int date_courte(const char *v)
{
    if (!v) return 0;
    static const int t[12] = { 31,28,31,30,31,30,31,31,30,31,30,31 };
    int n[3], i = 0;
    const char *p = v;
    while (*p == ' ' || *p == '\t') p++;
    for (i = 0; i < 3; i++) {
        if (!isdigit((unsigned char)*p)) return 0;
        int val = 0, chiffres = 0;
        while (isdigit((unsigned char)*p) && chiffres < 9) { val = val*10 + (*p++ - '0'); chiffres++; }
        if (isdigit((unsigned char)*p)) return 0;      /* un nombre démesuré */
        n[i] = val;
        if (i < 2) { if (*p != '/') return 0; p++; }
    }
    while (*p == ' ' || *p == '\t') p++;
    if (*p) return 0;                                   /* « 12/25/96patate » */

    int mois = n[0], jour = n[1], an = n[2];
    if (an < 100) an += (an < 70) ? 2000 : 1900;        /* comme le Macintosh */
    if (mois < 1 || mois > 12) return 0;
    int max = t[mois - 1];
    if (mois == 2 && an % 4 == 0 && (an % 100 != 0 || an % 400 == 0)) max = 29;
    return jour >= 1 && jour <= max;
}

/* « x is a number », « is an integer », « is a rect »… */
static int est_de_type(HctContexte *ctx, const char *v, const char *type)
{
    if (!strcasecmp(type, "number"))  return hct_est_nombre(v);
    if (!strcasecmp(type, "integer")) {
        if (!hct_est_nombre(v)) return 0;
        double x = hct_vers_nombre(v);
        return x == floor(x);
    }
    if (!strcasecmp(type, "logical") || !strcasecmp(type, "boolean")) {
        int ok; hct_vers_bool(v, &ok); return ok;
    }
    if (!strcasecmp(type, "point")) {
        double a, b; char reste;
        return sscanf(v, "%lf,%lf%c", &a, &b, &reste) == 2;
    }
    if (!strcasecmp(type, "rect") || !strcasecmp(type, "rectangle")) {
        double a, b, c, d; char reste;
        return sscanf(v, "%lf,%lf,%lf,%lf%c", &a, &b, &c, &d, &reste) == 4;
    }
    if (!strcasecmp(type, "date")) {
        /* L'hôte a la définition complète — noms de mois, dateItems, secondes
         * du Macintosh — et c'est la MÊME que celle de `convert`. Sans cela
         * « if d is a date then convert d to seconds » refusait des dates que
         * convert accepte : deux définitions qui se contredisent.
         *
         * Le nom du rappel contient des espaces : aucun identifiant HyperTalk
         * n'en contient, un script ne peut donc pas le capter. */
        if (ctx && ctx->hote.fonction) {
            HctValeur arg = hct_val_texte(v ? v : ""), out;
            int servi = ctx->hote.fonction(ctx->hote.donnees, "is a date",
                                           &arg, 1, &out);
            hct_val_libere(&arg);
            if (servi) {
                int vrai = out.txt && !strcmp(out.txt, "true");
                hct_val_libere(&out);
                return vrai;
            }
        }
        return date_courte(v);
    }
    return 0;
}

/* ------------------------------------------------------------ binaires */

/* COMPARER DEUX VALEURS, EN PRÉFÉRANT LE NOMBRE AU TEXTE.
 *
 * MESURÉ : sous le gabarit « 0.0 », « put sqrt(2) into x » puis « x = 1.4 »
 * rend FAUX chez HyperCard. La variable contient le nombre entier, pas son
 * affichage arrondi. HC rendait VRAI, parce qu'il comparait « 1.4 » à
 * « 1.4 » — le texte mis en forme des deux côtés.
 *
 * On lit donc le nombre non arrondi dès qu'il est là. Deux réserves :
 *
 *   — il faut que les DEUX en aient un. Comparer le double de l'un au texte
 *     de l'autre remettrait la dissymétrie qu'on chasse : « x = 1.4 »
 *     changerait de sens selon l'ordre des opérandes.
 *
 *   — jamais pour un NaN. La règle du NaN est énoncée dans hct_compare et
 *     elle passe par le TEXTE, parce que c'est ce que la pile d'époque
 *     attend de son test de bornes. Un NaN qui reviendrait à l'ordre IEEE
 *     ferait retomber le garde, et la barre infinie reviendrait avec.
 *
 * Hors de ces deux cas, on retombe exactement sur l'ancien chemin. */
static int vals_ont_nombres(HctValeur a, HctValeur b)
{
    return a.a_brut && b.a_brut &&
           !isnan(a.brut) && !isnan(b.brut);
}

static int vals_egales(HctValeur a, HctValeur b)
{
    if (vals_ont_nombres(a, b)) return a.brut == b.brut;
    return hct_egal(a.txt, b.txt);
}

static int vals_compare(HctValeur a, HctValeur b)
{
    if (vals_ont_nombres(a, b))
        return a.brut < b.brut ? -1 : (a.brut > b.brut ? 1 : 0);
    return hct_compare(a.txt, b.txt, NULL);
}

/* LIRE UNE VALEUR COMME NOMBRE, en préférant le non-arrondi.
 *
 * MESURÉ : « cos(3*t) » sous le gabarit « 0.0 » recevait 0.1 au lieu de
 * 0.065451, parce que l'argument était relu dans son TEXTE mis en forme.
 * Corriger les opérateurs sans corriger l'entrée des fonctions ne servait à
 * rien : la précision se reperdait au premier appel. C'est le même défaut
 * que celui du rangement, un cran plus loin — et c'est la troisième fois
 * dans ce chantier qu'une frontière oubliée annule les autres. */
static double nombre_de(HctValeur v)
{
    return v.a_brut ? v.brut : hct_vers_nombre(v.txt);
}

static HctValeur binaire(HctContexte *ctx, const HctNoeud *n)
{
    const char *op = n->op ? n->op : "";

    /* Un arbre amputé par une panne de mémoire (hct_arbre.c) : on ne lit pas
     * un opérande qui n'y est pas. */
    if (n->nfils < 2 || !n->fils[0] || !n->fils[1]) {
        hct_ctx_faute(ctx, n, "out of memory");
        return hct_val_vide();
    }

    /* « and » et « or » évaluent à la demande : le second opérande n'est pas
     * calculé si le premier suffit. C'est ce que fait HyperCard, et ça compte
     * quand le second a des effets — un appel de fonction, par exemple. */
    if (!strcmp(op, "and") || !strcmp(op, "or")) {
        HctValeur a = hct_evalue(ctx, n->fils[0]);
        if (ctx->erreur) return a;
        int valide, va = hct_vers_bool(a.txt, &valide);
        if (!valide) {
            hct_ctx_faute(ctx, n->fils[0], "Expected true or false here.");
            hct_val_libere(&a);
            return hct_val_vide();
        }
        hct_val_libere(&a);
        if (!strcmp(op, "and") && !va) return hct_val_bool(0);
        if (!strcmp(op, "or")  &&  va) return hct_val_bool(1);

        HctValeur b = hct_evalue(ctx, n->fils[1]);
        if (ctx->erreur) return b;
        int vb = hct_vers_bool(b.txt, &valide);
        if (!valide) {
            hct_ctx_faute(ctx, n->fils[1], "Expected true or false here.");
            hct_val_libere(&b);
            return hct_val_vide();
        }
        hct_val_libere(&b);
        return hct_val_bool(vb);
    }
    /* « is a <type> » : le second opérande est un MOT-CLÉ, pas une valeur.
     *
     * L'évaluer était une faute : « date » est aussi une fonction, et
     * l'évaluation rendait la date du jour au lieu du mot « date ».
     * est_de_type recevait « 26/8/26 » et ne reconnaissait évidemment rien —
     * « x is a date » était donc toujours faux. Même piège pour « point »,
     * si un script définit une fonction de ce nom. */
    if (!strcmp(op, "is a") || !strcmp(op, "is not a")) {
        HctValeur g = hct_evalue(ctx, n->fils[0]);
        if (ctx->erreur) return g;

        char type[32];
        int l = n->fils[1]->jeton.len;
        if (l > (int)sizeof type - 1) l = (int)sizeof type - 1;
        memcpy(type, n->fils[1]->jeton.deb, (size_t)l);
        type[l] = '\0';

        int vrai = est_de_type(ctx, g.txt, type);
        hct_val_libere(&g);
        return hct_val_bool(!strcmp(op, "is a") ? vrai : !vrai);
    }
    HctValeur a = hct_evalue(ctx, n->fils[0]);
    if (ctx->erreur) return a;
    HctValeur b = hct_evalue(ctx, n->fils[1]);
    if (ctx->erreur) { hct_val_libere(&a); return b; }

    HctValeur r;

    if (!strcmp(op, "&"))       r = concat(a, b, NULL);
    else if (!strcmp(op, "&&")) r = concat(a, b, " ");
    else if (!strcmp(op, "+") || !strcmp(op, "-") || !strcmp(op, "*") ||
             !strcmp(op, "/") || !strcmp(op, "div") || !strcmp(op, "mod") ||
             !strcmp(op, "^"))
        r = arith(ctx, n, op, a, b);
    else if (!strcmp(op, "=") || !strcmp(op, "is"))
        r = hct_val_bool(vals_egales(a, b));
    else if (!strcmp(op, "<>") || !strcmp(op, "is not"))
        r = hct_val_bool(!vals_egales(a, b));
    /* L'ordre passe par hct_compare, qui traite un NaN comme du TEXTE. Voir la
     * note qui y est : c'est ce que la pile d'époque attend, et c'est elle qui
     * l'a tranché. Le nombre non arrondi prime quand les deux en ont un et
     * qu'aucun n'est un NaN — voir vals_egales juste au-dessus. */
    else if (!strcmp(op, "<"))  r = hct_val_bool(vals_compare(a, b) <  0);
    else if (!strcmp(op, ">"))  r = hct_val_bool(vals_compare(a, b) >  0);
    else if (!strcmp(op, "<=")) r = hct_val_bool(vals_compare(a, b) <= 0);
    else if (!strcmp(op, ">=")) r = hct_val_bool(vals_compare(a, b) >= 0);
    else if (!strcmp(op, "contains"))   r = hct_val_bool(contient(a.txt, b.txt));
    else if (!strcmp(op, "does not contain")) r = hct_val_bool(!contient(a.txt, b.txt));
    else if (!strcmp(op, "is in"))      r = hct_val_bool(contient(b.txt, a.txt));
    else if (!strcmp(op, "is not in"))  r = hct_val_bool(!contient(b.txt, a.txt));
    else if (!strcmp(op, "is within"))  r = hct_val_bool(dans_rect(a.txt, b.txt));
    else if (!strcmp(op, "is not within")) r = hct_val_bool(!dans_rect(a.txt, b.txt));
    else if (!strcmp(op, "is a"))       r = hct_val_bool(est_de_type(ctx, a.txt, b.txt));
    else if (!strcmp(op, "is not a"))   r = hct_val_bool(!est_de_type(ctx, a.txt, b.txt));
    else {
        hct_ctx_faute(ctx, n, "unknown operator");
        r = hct_val_vide();
    }

    hct_val_libere(&a);
    hct_val_libere(&b);
    return r;
}

/* ------------------------------------------------------------- unaires */

static HctValeur unaire(HctContexte *ctx, const HctNoeud *n)
{
    const char *op = n->op ? n->op : "";

    if (n->nfils < 1 || !n->fils[0]) {          /* arbre amputé, comme binaire */
        hct_ctx_faute(ctx, n, "out of memory");
        return hct_val_vide();
    }

    /* « there is a X » se traite AVANT d'évaluer son fils.
     *
     * Le fils est justement l'objet dont on demande l'existence : l'évaluer
     * pose une erreur quand il n'existe pas, et l'on sortait alors sans
     * jamais atteindre le recours. Or « there is a bg btn "absent" » doit
     * rendre false, pas échouer — c'est tout son intérêt. */
    if (strcmp(op, "not") && strcmp(op, "neg")) {
        /* L'objet se cherche par l'ARBRE quand l'hôte sait le résoudre.
         *
         * Le recours reconstitue le texte source et le confie à l'ancien
         * interpréteur, dont l'analyse de référence est moins complète :
         * « there is a button (nomDansUneVariable) » y rendait false, alors
         * que « the short name of button (nomDansUneVariable) » — qui passe
         * par le même désignateur entre parenthèses, mais par l'arbre —
         * trouvait le bouton. Résoudre ici règle l'incohérence et supprime
         * un aller-retour.
         *
         * On ne s'en charge que pour un nœud d'OBJET : « there is a
         * <expression> » a d'autres formes, que le recours garde. */
        if (n->nfils >= 1 && n->fils[0] &&
            n->fils[0]->genre == HCTN_OBJET &&
            /* Sauf un menu : il n'a pas d'objet derrière lui, resout rendrait
             * toujours NULL et « there is a menu "X" » serait toujours faux.
             * Le recours, lui, sait interroger la barre de menus. */
            n->fils[0]->typeobj != HCT_OBJ_MENU &&
            n->fils[0]->typeobj != HCT_OBJ_MENUITEM &&
            n->fils[0]->typeobj != HCT_OBJ_WINDOW &&
            ctx->hote.resout) {
            int existe = ctx->hote.resout(ctx->hote.donnees, n->fils[0], ctx) != NULL;
            if (!strcmp(op, "there is no")) existe = !existe;
            return hct_val_bool(existe);
        }

        HctValeur vr;
        if (ctx->hote.recours &&
            ctx->hote.recours(ctx->hote.donnees, n, &vr, ctx)) return vr;
        return hct_val_bool(0);
    }

    HctValeur a = hct_evalue(ctx, n->fils[0]);
    if (ctx->erreur) return a;

    HctValeur r;
    if (!strcmp(op, "not")) {
        int valide, v = hct_vers_bool(a.txt, &valide);
        if (!valide) {
            hct_ctx_faute(ctx, n->fils[0], "Expected true or false here.");
            r = hct_val_vide();
        } else r = hct_val_bool(!v);
    } else if (!strcmp(op, "neg")) {
        if (!hct_est_nombre(a.txt)) {
            hct_ctx_faute(ctx, n->fils[0], "Expected number here.");
            r = hct_val_vide();
        } else r = hct_val_calcul(-nombre_de(a));
    } else {
        if (!hct_est_nombre(a.txt)) {
            hct_ctx_faute(ctx, n->fils[0], "Expected number here.");
            r = hct_val_vide();
        } else r = hct_val_calcul(-nombre_de(a));
    }
    hct_val_libere(&a);
    return r;

}

/* ------------------------------------------------------------ feuilles */

static HctValeur feuille(HctContexte *ctx, const HctNoeud *n)
{
    if (n->genre == HCTN_NOMBRE) {
        /* Un littéral numérique écrit dans le script EST un nombre : il porte
         * sa valeur exacte à côté de son texte. Sans cela « 0.34 » n'était
         * qu'un texte, et « (0.34*1 = 0.34) » comparait le texte arrondi par
         * le numberFormat au lieu des deux nombres. Le texte, lui, reste celui
         * de la source : c'est ce que HyperCard affiche. */
        HctValeur v = hct_val_texte_n(n->jeton.deb, n->jeton.len);
        if (v.txt && hct_est_nombre(v.txt)) {
            v.a_brut = 1;
            v.brut   = hct_vers_nombre(v.txt);
        }
        return v;
    }
    if (n->genre == HCTN_CHAINE)
        return hct_val_texte_n(n->jeton.deb, n->jeton.len);

    /* HCTN_IDENT : constante, variable, ou son propre nom.
     *
     * UNE COPIE MANQUÉE N'EST PAS UNE VARIABLE VIDE. On rendait
     * hct_val_vide() : « put v into r » rangeait alors la chaîne vide dans r,
     * sans un mot, alors que v valait « abcxyz ». hct_val_echec lève le
     * drapeau collant que hct_exec lit après chaque instruction, et la
     * pénurie se dit. Trouvé par le harnais penurie_atomique, en balayant les
     * pénuries d'un « put … after » ; les deux sites jumeaux plus bas avaient
     * la même ligne. */
    char *nom = texte_du(n);
    if (!nom) return hct_val_echec();

    const char *c = constante(nom);
    if (c) { HctValeur v = hct_val_texte(c); free(nom); return v; }
    if (!strcasecmp(nom, "pi")) {
        HctValeur v = hct_val_texte(PI_HC); free(nom); return v;
    }

    HctValeur v;
    if (ctx->hote.lit_var && ctx->hote.lit_var(ctx->hote.donnees, nom, &v)) {
        free(nom);
        return v;
    }

    /* « TRANSPARENT » TOUT NU EST UN MOT, pas notre réglage de peinture :
     * « set the style of card field 1 to transparent » rangeait « false »,
     * la valeur de « the transparent », dans le style du champ. HyperCard n'a
     * pas de propriété de ce nom — c'est une porte de HC sur le menu Paint —,
     * il n'y avait donc rien à y lire sans « the ». Trouvé le 23 décembre.
     * « filled », « grid » et les autres, eux, sont des propriétés
     * d'HyperCard, et se lisent nus. */
    int mot_seul = !n->article && !strcasecmp(nom, "transparent");

    /* Une fonction sans parenthèses : « the ticks », « the mouse ». */
    if (!mot_seul && ctx->hote.fonction &&
        ctx->hote.fonction(ctx->hote.donnees, nom, NULL, 0, &v)) {
        free(nom);
        return v;
    }

    /* Rien de tout cela.
     *
     * SANS ARTICLE : en HyperTalk, une variable jamais affectée vaut son
     * propre nom. C'est ce qui fait marcher « go card canard » sans
     * guillemets, et il ne faut donc PAS en faire une erreur.
     *
     * AVEC « the » : c'est une autre phrase. « the » annonce une propriété,
     * une fonction ou une constante — jamais un mot ordinaire. Lui appliquer
     * la règle des littéraux nus faisait rendre « userLevl » à « put the
     * userLevl », et « numberFormat » à « put the numberFormat » : une faute
     * de frappe et une propriété absente donnaient toutes deux une réponse
     * d'apparence normale. Rien ne les signalait, et c'est ainsi qu'une
     * vingtaine de trous ont pu rester invisibles.
     *
     * On refuse donc. Le message NOMME le mot : c'est la seule chose que
     * l'utilisateur ait besoin de lire pour savoir s'il s'est trompé de
     * lettre ou si la propriété n'existe pas encore ici. */
    if (n->article) {
        hct_ctx_faute_nom(ctx, n, "unknown property or function", nom);
        free(nom);
        return hct_val_vide();
    }

    v = hct_val_texte(nom);
    free(nom);
    return v;
}

/* -------------------------------------------------------------- appels */

/* Définie plus bas, avec « the value of » dont elle est le moteur. */
int hct_evalue_texte(HctContexte *ctx, const char *src,
                     const HctNoeud *origine, HctValeur *out);

/* Les fonctions de calcul à un argument.
 *
 * Extraites parce qu'HyperTalk les écrit de DEUX façons — « sqrt(2) » et
 * « the sqrt of 2 » — qui arrivent ici par deux chemins différents, appel()
 * et noeud_of(). Elles étaient traitées dans le seul premier ; le second
 * renvoyait tout à l'ancien interpréteur, qui les calculait sans passer par
 * le numberFormat. « set the numberFormat to "0.000" » mettait donc en forme
 * sqrt(2) mais pas « the sqrt of 2 » — deux écritures de la même chose, deux
 * résultats.
 *
 * Rend 0 si le nom n'en est pas une. */
/* LES CODES SANE DES DOMAINES INVALIDES, MESURÉS SOUS HYPERCARD.
 *
 * Le C ne les donne pas : sur cette machine log(-1), sqrt(-1) et 0*INF
 * rendent tous un NaN de charge NULLE. Il faut donc poser le code, et le
 * SIGNE, à la main — et les trois relevés ne se ressemblent pas :
 *
 *     put ln(-1)    -> NAN(036)
 *     put sqrt(-1)  -> -NAN(001)     <- avec le moins
 *     put 0*(1/0)   -> NAN(008)
 *
 * Relevés dans la boîte de message de HyperCard sous Basilisk II, pas
 * déduits d'une table : je m'étais trompé en pensant 022 pour le logarithme.
 * Les autres codes de SANE restent absents tant qu'on ne les a pas vus. */
static int math_un_arg(const char *nom, double x, double *y)
{
    if      (!strcasecmp(nom, "abs"))   *y = fabs(x);
    else if (!strcasecmp(nom, "sqrt"))
        *y = (x < 0) ? hct_nan_signe(1, 1) : sqrt(x);
    else if (!strcasecmp(nom, "trunc")) *y = trunc(x);
    /* AU PAIR, comme SANE : « round(2.5) » vaut 2 et « round(-2.5) »
     * vaut -2. Mesuré DANS HYPERCARD (Basilisk II) le 1er octobre, pile
     * Torture3. round() du C arrondit en s'éloignant de zéro — 3 et -3 — ;
     * nearbyint suit le mode d'arrondi courant, qui est au pair tant que
     * personne n'y touche, et rien n'y touche dans HC. */
    else if (!strcasecmp(nom, "round")) *y = nearbyint(x);
    else if (!strcasecmp(nom, "sin"))   *y = sin(x);
    else if (!strcasecmp(nom, "cos"))   *y = cos(x);
    else if (!strcasecmp(nom, "tan"))   *y = tan(x);
    else if (!strcasecmp(nom, "atan"))  *y = atan(x);
    else if (!strcasecmp(nom, "exp"))   *y = exp(x);
    else if (!strcasecmp(nom, "exp1"))  *y = expm1(x);
    else if (!strcasecmp(nom, "exp2"))  *y = exp2(x);
    /* ln(0) vaut -INF et non un NaN : c'est une limite, pas un domaine
     * invalide, et le C la donne déjà. Seul l'argument NÉGATIF est fautif. */
    else if (!strcasecmp(nom, "ln"))    *y = (x < 0) ? hct_nan_code(36) : log(x);
    else if (!strcasecmp(nom, "ln1"))   *y = (x < -1) ? hct_nan_code(36) : log1p(x);
    else if (!strcasecmp(nom, "log2"))  *y = (x < 0) ? hct_nan_code(36) : log2(x);
    else return 0;
    return 1;
}

/* LE NOMBRE D'ARGUMENTS D'UNE FONCTION DU NOYAU, et 0 pour les autres.
 *
 * min, max, sum et average n'y sont pas : ils prennent une liste de longueur
 * quelconque. Les fonctions de la pile non plus — c'est leur gestionnaire qui
 * décide de ce qu'il lit. */
static int arite_integree(const char *nom)
{
    double y;
    if (math_un_arg(nom, 0.0, &y)) return 1;
    if (!strcasecmp(nom, "numtochar") || !strcasecmp(nom, "chartonum") ||
        !strcasecmp(nom, "length")    || !strcasecmp(nom, "random")    ||
        !strcasecmp(nom, "value"))
        return 1;
    if (!strcasecmp(nom, "offset") || !strcasecmp(nom, "annuity") ||
        !strcasecmp(nom, "compound"))
        return 2;
    return 0;
}

/* Celles dont les arguments sont des NOMBRES, et suivent donc la règle de
 * l'arithmétique — voir arith : le vide vaut zéro, un texte est une faute.
 * random n'y est pas : il a sa propre règle, plus bas, et elle ne s'est
 * jamais appuyée sur l'ancien moteur. */
static int arguments_nombres(const char *nom)
{
    double y;
    return math_un_arg(nom, 0.0, &y) || !strcasecmp(nom, "numtochar") ||
           !strcasecmp(nom, "annuity") || !strcasecmp(nom, "compound");
}

static HctValeur appel_valeurs(HctContexte *ctx, const HctNoeud *n,
                               char *nom, HctValeur *args, int nargs);

static HctValeur appel(HctContexte *ctx, const HctNoeud *n)
{
    if (n->nfils < 1) return hct_val_vide();

    char *nom = texte_du(n->fils[0]);
    if (!nom) return hct_val_echec();     /* voir feuille : une pénurie se dit */

    int nargs = n->nfils - 1;
    HctValeur *args = nargs ? calloc((size_t)nargs, sizeof *args) : NULL;
    if (nargs && !args) {
        hct_ctx_faute(ctx, n, "out of memory");
        free(nom);
        return hct_val_vide();
    }
    /* intersect() et within() — l'extension de HC — veulent l'OBJET, pas sa
     * valeur : « button "bille" » évalué rendrait son nom, et deux boutons
     * peuvent porter le même. L'hôte rend alors un descripteur par
     * identifiant, sous une propriété qu'aucun script ne peut nommer. */
    int veut_objets = !strcasecmp(nom, "intersect") || !strcasecmp(nom, "within");
    for (int i = 0; i < nargs; i++) {
        const HctNoeud *a = n->fils[i + 1];
        if (veut_objets && a && a->genre == HCTN_OBJET &&
            ctx->hote.resout && ctx->hote.lit_prop) {
            void *o = ctx->hote.resout(ctx->hote.donnees, a, ctx);
            if (o && ctx->hote.lit_prop(ctx->hote.donnees, o, "hc forme", &args[i]))
                continue;
        }
        args[i] = hct_evalue(ctx, n->fils[i + 1]);
        if (ctx->erreur) {
            for (int k = 0; k <= i; k++) hct_val_libere(&args[k]);
            free(args); free(nom);
            return hct_val_vide();
        }
    }
    return appel_valeurs(ctx, n, nom, args, nargs);
}

/* Le calcul d'un appel dont les arguments sont DÉJÀ évalués. Prend possession
 * de `nom` et de `args`, qu'il libère.
 *
 * Séparé d'appel() pour que « the sqrt of x » et « sqrt(x) » passent par le
 * MÊME code : deux écritures de la même chose, une seule réponse. */
static HctValeur appel_valeurs(HctContexte *ctx, const HctNoeud *n,
                               char *nom, HctValeur *args, int nargs)
{
    /* UN MAUVAIS NOMBRE D'ARGUMENTS EST UNE ERREUR.
     *
     * Mesuré DANS HYPERCARD (Basilisk II) le 1er octobre, pile Torture3 :
     *
     *     length()       Can't understand arguments of "length".
     *     sqrt(4, 9)     Can't understand arguments of "sqrt".
     *
     * HC suivait jusqu'ici la règle de l'ancien moteur — un argument absent
     * valait le vide, un argument de trop était ignoré —, reprise telle
     * quelle en le coupant et inscrite « non mesurée ». Elle rendait 0 pour
     * « length() » et 2 pour « sqrt(4, 9) » : des valeurs plausibles qui
     * cachent une faute de script, exactement le genre de résultat qui
     * part ensuite dans un champ sans que personne s'en aperçoive.
     *
     * Deux fonctions mesurées ; la règle vaut pour toutes celles du noyau
     * à arguments fixes, qu'HyperCard vérifie à l'analyse et non une à
     * une. */
    int arite = arite_integree(nom);
    if (arite && nargs != arite) {
        hct_ctx_faute_txt(ctx, n, "Can't understand arguments of \"%s\".", nom);
        for (int i = 0; i < nargs; i++) hct_val_libere(&args[i]);
        free(args); free(nom);
        return hct_val_vide();
    }

    /* LES ARGUMENTS NUMÉRIQUES SUIVENT LA RÈGLE DE L'ARITHMÉTIQUE : le vide
     * vaut zéro, comme dans « empty + 1 », et un texte qui n'est pas un
     * nombre est une faute.
     *
     * Le premier cas était servi par l'ancien moteur, et pour cause : un
     * argument vide n'est pas un nombre, et le calcul plus bas l'écartait. Le
     * second rendait ZÉRO chez lui — « sqrt("abc") » valait 0, « exp2("x") »
     * valait 1 —, et « fonction inconnue » sans lui. Ni l'un ni l'autre
     * n'était juste : « "abc" + 1 » est déjà refusé ici, et une fonction de
     * calcul ne peut pas être plus indulgente que l'addition. */
    if (arguments_nombres(nom)) {
        for (int i = 0; i < nargs; i++) {
            if (hct_est_nombre(args[i].txt)) continue;
            if (est_vide(args[i].txt)) {
                hct_val_libere(&args[i]);
                args[i] = hct_val_nombre(0);
                continue;
            }
            hct_ctx_faute(ctx, n, "Expected number here.");
            for (int k = 0; k < nargs; k++) hct_val_libere(&args[k]);
            free(args); free(nom);
            return hct_val_vide();
        }
    }

    /* r EST INITIALISÉE, ET CE N'EST PAS POUR FAIRE TAIRE LE COMPILATEUR.
     *
     * Tous les chemins qui posent `fait` posent `r` sur la même ligne — sauf
     * UN : l'hôte, qui l'écrit PAR POINTEUR (« fait = ctx->hote.fonction(…,
     * &r) »). Le contrat « qui rend 1 écrit *out » tient aujourd'hui, vérifié
     * sur les onze retours de v3_fonction et les deux de v3_fonction_globale,
     * mais RIEN NE L'IMPOSE : un hôte qui rendrait 1 sans écrire ferait rendre
     * ici une HctValeur non initialisée, donc un pointeur de texte quelconque
     * que l'appelant lirait ou libérerait.
     *
     * clang le signalait — « variable 'r' may be uninitialized when used here »
     * — et c'est un faux positif sur le code d'aujourd'hui qui garde un vrai
     * piège pour demain. Une valeur vide coûte deux champs à zéro. */
    HctValeur r = hct_val_vide();
    int fait = 0;

    /* Fonctions purement calculatoires : l'exécuteur les fait lui-même, sans
     * déranger l'hôte. Celles qui dépendent du monde — the ticks, the mouse —
     * lui reviennent. */
    if (nargs == 1 && hct_est_nombre(args[0].txt)) {
        double y;
        if (math_un_arg(nom, nombre_de(args[0]), &y)) {
            /* LE RETOUR GARDE SON NOMBRE NON ARRONDI À CÔTÉ DU TEXTE. Le
             * texte reste celui d'avant — mis en forme —, si bien qu'un
             * affichage, une concaténation ou un rangement ne changent pas
             * d'un caractère. Seul l'opérateur arithmétique lira le brut.
             * Voir la note sur HctValeur dans hct_val.h. */
            r = hct_val_fonction(y); fait = 1;
        } else if (!strcasecmp(nom, "numtochar")) {
            /* numToChar : le code passe par un entier BORNÉ. « numToChar(10^300) »
             * convertissait un double hors bornes, ce qui est indéfini.
             *
             * Et le résultat est encodé en UTF-8. Poser l'octet brut, comme
             * on le faisait, rendait une chaîne INVALIDE dès 128 :
             * « numToChar(233) » donnait l'octet 0xE9 seul, qui n'est un
             * caractère dans aucun encodage que l'application sache lire, et
             * que « the number of chars » recomptait ensuite n'importe
             * comment. La borne monte donc à 0x10FFFF, le dernier point de
             * code d'Unicode, et les demi-codets (D800-DFFF), qui n'encodent
             * rien, sont refusés. */
            double d = nombre_de(args[0]);
            long code = (d >= 0 && d <= 0x10FFFF) ? (long)d : 0;
            if (code >= 0xD800 && code <= 0xDFFF) code = 0;
            /* « return » EST LE CARACTÈRE 13. HC range ses lignes avec
             * l'octet 10, et rendait donc 10 pour « charToNum(return) » ;
             * « numToChar(13) » donnait un caractère qui n'était pas
             * « return », et un texte bâti avec lui ne comptait qu'une
             * ligne. MESURÉ DANS HYPERCARD (Basilisk II) par l'utilisatrice
             * le 13 novembre : « charToNum(return) » y rend 13. Les deux
             * codes se croisent ici et dans charToNum, pour que l'aller-
             * retour tienne ; le texte rangé ne change pas. « linefeed »
             * rend 10, mesuré le même jour : voir CONSTANTES. */
            if (code == 13) code = 10; else if (code == 10) code = 13;
            char c[5]; int k = 0;
            if (code < 0x80) {
                c[k++] = (char)code;
            } else if (code < 0x800) {
                c[k++] = (char)(0xC0 | (code >> 6));
                c[k++] = (char)(0x80 | (code & 0x3F));
            } else if (code < 0x10000) {
                c[k++] = (char)(0xE0 | (code >> 12));
                c[k++] = (char)(0x80 | ((code >> 6) & 0x3F));
                c[k++] = (char)(0x80 | (code & 0x3F));
            } else {
                c[k++] = (char)(0xF0 | (code >> 18));
                c[k++] = (char)(0x80 | ((code >> 12) & 0x3F));
                c[k++] = (char)(0x80 | ((code >> 6) & 0x3F));
                c[k++] = (char)(0x80 | (code & 0x3F));
            }
            c[k] = 0;
            r = hct_val_texte(c); fait = 1;
        }
    }
    if (!fait && nargs == 1 && !strcasecmp(nom, "length")) {
        /* .len est un nombre d'OCTETS : « length("été") » rendait cinq. */
        r = hct_val_nombre(hct_utf8_compte(args[0].txt)); fait = 1;
    }
    if (!fait && nargs == 1 && !strcasecmp(nom, "chartonum")) {
        /* Le POINT DE CODE, pas le premier octet : « charToNum("é") » rendait
         * 195, c'est-à-dire la première moitié de la séquence UTF-8 — un
         * nombre qui ne désigne aucun caractère, et que numToChar ne savait
         * pas renvoyer vers « é ». Les deux font maintenant l'aller-retour. */
        const char *t = args[0].txt ? args[0].txt : "";
        int len = (int)strlen(t);
        long cp = 0;
        if (len > 0) {
            int nb = hct_utf8_octets(t, 0, len);
            unsigned char c0 = (unsigned char)t[0];
            if (nb == 1)      cp = c0;
            else if (nb == 2) cp = c0 & 0x1F;
            else if (nb == 3) cp = c0 & 0x0F;
            else              cp = c0 & 0x07;
            for (int i = 1; i < nb; i++)
                cp = (cp << 6) | ((unsigned char)t[i] & 0x3F);
        }
        /* Le croisement de numToChar, dans l'autre sens. */
        if (cp == 10) cp = 13; else if (cp == 13) cp = 10;
        r = hct_val_nombre((double)cp); fait = 1;
    }
    if (!fait && nargs == 1 && !strcasecmp(nom, "random")) {
        /* « random(10^300) » convertissait un double hors bornes en long :
         * comportement indéfini, exactement celui qu'on vient de bannir des
         * rangs de morceaux. Le test porte sur le DOUBLE, avant conversion —
         * après, il ne veut plus rien dire. NaN échoue les deux comparaisons
         * et tombe donc dans le refus.
         *
         * Le plafond est celui de hct_vers_rang plutôt que LONG_MAX : « rand()
         * % m » ne tire de toute façon qu'au plus RAND_MAX, donc un m plus
         * grand ne rend pas la fonction plus riche, seulement moins honnête. */
        double m = nombre_de(args[0]);
        if (!(m >= 1 && m <= (double)HCT_RANG_MAX)) {
            if (m >= 1) {
                /* Marquer la faute et LAISSER LA FONCTION SE TERMINER, au lieu
                 * de rendre ici. Un « return » à cet endroit sautait le
                 * nettoyage de la fin — les valeurs des arguments, le tableau
                 * qui les porte, le nom de la fonction — et fuyait donc à
                 * chaque appel refusé. Je l'avais introduit en bornant la
                 * conversion, et le harnais qui teste random(10^300) ne
                 * pouvait pas le voir : la suite tourne avec
                 * detect_leaks=0. */
                hct_ctx_faute(ctx, n, "random: bound out of range");
                r = hct_val_vide(); fait = 1;
                m = 0;                   /* ne pas tirer au sort en plus */
            } else {
                m = 1;                   /* « random(0) » vaut 1, comme avant */
            }
        }
        if (!fait) { r = hct_val_nombre((double)(rand() % (long)m + 1)); fait = 1; }
    }
    if (!fait && nargs == 2 && !strcasecmp(nom, "offset")) {
        const char *g = args[1].txt, *p = args[0].txt;
        size_t lp = strlen(p), lg = strlen(g);
        long pos = 0;
        /* La position est comptée en CARACTÈRES, pour que « char offset(…) of
         * s » retrouve bien ce qu'on a cherché. Elle était en octets :
         * « offset("t", "été") » rendait 3 là où le t est le deuxième
         * caractère, et le char 3 d'« été » est autre chose. */
        if (lp && lp <= lg)
            for (size_t i = 0, k = 0; i + lp <= lg;
                 i += (size_t)hct_utf8_octets(g, (int)i, (int)lg), k++)
                if (!strncasecmp(g + i, p, lp)) { pos = (long)k + 1; break; }
        r = hct_val_nombre((double)pos); fait = 1;
    }
    /* value(x) : le pendant en forme d'appel de « the value of x ». Même
     * moteur, donc même règle — evalue_texte refuse ce qui n'est pas une
     * expression complète et propre, et l'on garde alors le recours, où
     * l'ancien évaluateur est plus tolérant. */
    if (!fait && nargs == 1 && !strcasecmp(nom, "value"))
        fait = hct_evalue_texte(ctx, args[0].txt, n, &r);

    /* Fonctions financières d'HyperCard. Deux formules, rien de plus, et
     * aucun besoin du monde extérieur :
     *   annuity(taux, n)  = (1 − (1+taux)^−n) / taux
     *   compound(taux, n) = (1+taux)^n
     * Le taux nul est un cas limite légitime : l'annuité vaut alors le
     * nombre de périodes, et la division ferait une erreur. */
    if (!fait && nargs == 2 &&
        hct_est_nombre(args[0].txt) && hct_est_nombre(args[1].txt) &&
        (!strcasecmp(nom, "annuity") || !strcasecmp(nom, "compound"))) {
        double taux = nombre_de(args[0]);
        double per  = nombre_de(args[1]);
        double y;
        if (!strcasecmp(nom, "compound")) y = pow(1.0 + taux, per);
        else y = (taux == 0) ? per : (1.0 - pow(1.0 + taux, -per)) / taux;
        r = hct_val_calcul(y); fait = 1;
    }

    if (!fait && (!strcasecmp(nom, "min") || !strcasecmp(nom, "max") ||
                  !strcasecmp(nom, "sum") || !strcasecmp(nom, "average") ||
                  !strcasecmp(nom, "avg"))) {
        /* Ces quatre acceptent une liste de longueur quelconque — et, comme
         * dans HyperCard, un SEUL argument qui EST une liste : « the average
         * of card field "notes" », où le champ contient « 10,20,30 ». On
         * découpe alors sur les virgules et les retours à la ligne, les deux
         * séparateurs qu'un conteneur emploie. */
        double acc = 0; int compte = 0, premier = 1;
        for (int i = 0; i < nargs; i++) {
            const char *t = args[i].txt ? args[i].txt : "";
            if (!hct_est_nombre(t) && (strchr(t, ',') || strchr(t, '\n'))) {
                const char *p = t;
                while (*p) {
                    const char *q = p;
                    while (*q && *q != ',' && *q != '\n') q++;
                    /* UN ÉLÉMENT PLUS LONG QUE LE TAMPON N'EST PLUS COUPÉ.
                     *
                     * Il l'était à soixante-trois caractères, en silence, et
                     * les deux conséquences étaient fausses chacune à sa
                     * façon : un nombre de soixante-dix chiffres entrait dans
                     * la somme amputé de ses sept derniers, et « 123…(63
                     * chiffres)…abc », qui n'est pas un nombre, passait pour
                     * un nombre une fois sa queue coupée. La moyenne d'une
                     * colonne de champ changeait donc selon la longueur des
                     * lignes VOISINES du nombre.
                     *
                     * Le tampon de pile reste pour le cas courant ; au-delà
                     * on emprunte au tas, le temps d'un élément. */
                    char pile[64];
                    char *morceau = pile;
                    size_t l = (size_t)(q - p);
                    if (l >= sizeof pile) {
                        morceau = malloc(l + 1);
                        if (!morceau) {
                            hct_ctx_faute(ctx, n, "out of memory");
                            for (int k = 0; k < nargs; k++) hct_val_libere(&args[k]);
                            free(args); free(nom);
                            return hct_val_vide();
                        }
                    }
                    memcpy(morceau, p, l); morceau[l] = '\0';
                    if (hct_est_nombre(morceau)) {
                        double x = hct_vers_nombre(morceau);
                        compte++;
                        if (premier) { acc = x; premier = 0; }
                        else if (!strcasecmp(nom, "min")) { if (x < acc) acc = x; }
                        else if (!strcasecmp(nom, "max")) { if (x > acc) acc = x; }
                        else acc += x;
                    }
                    if (morceau != pile) free(morceau);
                    p = *q ? q + 1 : q;
                }
                continue;
            }
            if (!hct_est_nombre(t)) continue;
            double x = hct_vers_nombre(t);
            compte++;
            if (premier) { acc = x; premier = 0; }
            else if (!strcasecmp(nom, "min")) { if (x < acc) acc = x; }
            else if (!strcasecmp(nom, "max")) { if (x > acc) acc = x; }
            else acc += x;
        }
        if (!strcasecmp(nom, "average") || !strcasecmp(nom, "avg"))
            acc = compte ? acc / compte : 0;
        r = hct_val_calcul(acc); fait = 1;
    }

    /* Un argument que l'hôte couperait : on le refuse ici, où l'on peut le
     * dire (voir arg_max, hct_eval.h). */
    if (!fait && ctx->hote.fonction && ctx->hote.arg_max > 0)
        for (int i = 0; i < nargs; i++)
            if (args[i].len > ctx->hote.arg_max) {
                hct_ctx_faute_txt(ctx, n, "parameter too long: %d bytes, "
                                  "%d at most", args[i].len, ctx->hote.arg_max);
                fait = 1;
                break;
            }

    if (!fait && ctx->hote.fonction)
        fait = ctx->hote.fonction(ctx->hote.donnees, nom, args, nargs, &r);

    /* Dernier recours : l'appel ENTIER, sous sa forme d'origine.
     *
     * C'est indispensable pour les fonctions écrites en HyperTalk par
     * l'utilisateur — « clickLine(me) » — que l'évaluateur ne peut pas
     * calculer et dont les arguments ne se reconstituent pas depuis leurs
     * valeurs : « me » désigne un OBJET, pas le texte de cet objet.
     *
     * L'hôte reçoit le nœud et retrouve le texte source exact. */
    if (!fait && ctx->hote.recours)
        fait = ctx->hote.recours(ctx->hote.donnees, n, &r, ctx);

    /* ARRÊTÉE PENDANT L'APPEL : sa valeur n'en est pas une.
     *
     * Une fonction écrite en HyperTalk rend la main VIDE quand on l'arrête
     * en chemin. Sans ce test, « put total() into field "Somme" » finissait
     * sa ligne avec ce vide, et l'arrêt EFFAÇAIT le champ. */
    if (fait && hct_ctx_interrompu(ctx)) {
        hct_val_libere(&r);
        r = hct_val_vide();
    }
    else if (!fait) {
        /* LE NOM, PAS SEULEMENT LA CATÉGORIE.
         *
         * « fonction inconnue (v3, ligne 4 de …) » dit où chercher, mais pas
         * QUOI chercher — et une ligne peut porter deux appels. Or ce refus
         * naît neuf fois sur dix d'une faute de frappe : c'est justement le
         * nom qu'on veut lire. Toutes les autres fautes de nom de ce fichier
         * l'indiquent déjà ; celle-ci était la dernière à s'en passer. */
        /* Mesuré DANS HYPERCARD (Basilisk II) le 27 novembre : « put zorglub(3) »
         * dit « Can't understand "zorglub". ». */
        hct_ctx_faute_txt(ctx, n, "Can't understand \"%s\".", nom);
        r = hct_val_vide();
    }

    for (int i = 0; i < nargs; i++) hct_val_libere(&args[i]);
    free(args);
    free(nom);
    return r;
}

/* ------------------------------------------------------------ morceaux
 *
 * Un nœud HCTN_CHUNK porte sa sorte, un ordinal éventuel, ses bornes en
 * enfants 0 et 1, et sa cible en dernier enfant. L'ordinal remplace les
 * bornes : « last word of x » n'a pas de rang écrit.
 */

int hct_rang_ordinal(HctOrdinal o, int total)
{
    switch (o) {
        case HCT_ORD_PREMIER:   return 1;
        case HCT_ORD_DEUXIEME:  return 2;
        case HCT_ORD_TROISIEME: return 3;
        case HCT_ORD_QUATRIEME: return 4;
        case HCT_ORD_CINQUIEME: return 5;
        case HCT_ORD_SIXIEME:   return 6;
        case HCT_ORD_SEPTIEME:  return 7;
        case HCT_ORD_HUITIEME:  return 8;
        case HCT_ORD_NEUVIEME:  return 9;
        case HCT_ORD_DIXIEME:   return 10;
        case HCT_ORD_MILIEU:
            /* total/2 + 1, et non (total+1)/2 : en arithmétique entière la
             * seconde forme donne 2 pour quatre éléments, alors que
             * HyperCard rend le TROISIÈME — vérifié : « middle item of
             * "a,b,c,d" » vaut « c ». Les deux formules coïncident sur un
             * nombre impair, ce qui masquait l'erreur. */
            return total > 0 ? total / 2 + 1 : 0;
        case HCT_ORD_DERNIER:   return total;
        case HCT_ORD_QUELCONQUE:return total > 0 ? (rand() % total) + 1 : 0;
        default:                return 0;
    }
}

/* Le séparateur d'items vient de l'hôte : « the itemDelimiter » est une
 * propriété globale, et un script peut la changer en cours de route. */
/* LE DÉLIMITEUR EST UNE CHAÎNE, ET IL SE RECOPIE.
 *
 * Il ne retenait que le PREMIER OCTET de la valeur rendue par l'hôte : un
 * délimiteur accentué y perdait sa seconde moitié, et le découpage coupait au
 * milieu d'une séquence UTF-8.
 *
 * On remplit un tampon de l'appelant plutôt que de rendre un pointeur : la
 * valeur de l'hôte est libérée en sortant, et en rendre l'adresse laisserait
 * l'appelant lire de la mémoire rendue. */
static char *delimiteur(HctContexte *ctx)
{
    /* RIEN DE FIXE ICI NON PLUS.
     *
     * Ce tampon faisait huit octets, comme celui du noyau, et pour la même
     * raison apparente : « cinq octets suffisent à un point de code ». Mais le
     * délimiteur peut faire plusieurs CARACTÈRES — hct_chunk_* travaille sur
     * une chaîne et avance de sa longueur —, et « éééé » en fait huit. Il en
     * ressortait sept, coupés au milieu du dernier « é » : le découpage
     * rendait alors « \xc3b » au lieu de « b ». Mesuré.
     *
     * On reprend donc la propriété de la chaîne rendue par l'hôte, que
     * l'appelant libère. NULL vaut la virgule. */
    HctValeur v;
    if (ctx->hote.fonction &&
        ctx->hote.fonction(ctx->hote.donnees, "itemDelimiter", NULL, 0, &v)) {
        if (v.txt && v.txt[0]) return hct_val_prend(&v);   /* propriété reprise */
        hct_val_libere(&v);
    }
    return NULL;
}

static int rang_de(HctContexte *ctx, const HctNoeud *n, int *ok)
{
    HctValeur v = hct_evalue(ctx, n);
    *ok = 0;
    int r = 0;
    if (!ctx->erreur) {
        if (!hct_est_nombre(v.txt))
            hct_ctx_faute(ctx, n, "Expected integer here.");
        else {
            int hors;
            r = hct_vers_rang(v.txt, &hors);
            if (hors) hct_ctx_faute(ctx, n, "chunk number out of range");
            else *ok = 1;
        }
    }
    hct_val_libere(&v);
    return r;
}

static HctValeur chunk(HctContexte *ctx, const HctNoeud *n)
{
    if (n->nfils < 1) return hct_val_vide();

    /* La cible est toujours le dernier enfant. */
    HctValeur cible = hct_evalue(ctx, n->fils[n->nfils - 1]);
    if (ctx->erreur) return cible;

    char *dd = delimiteur(ctx); const char *d = dd ? dd : ",";
    int n1 = 0, n2 = 0;

    if (n->ordinal) {
        int total = hct_chunk_compte(cible.txt, n->sorte, d);
        n1 = hct_rang_ordinal(n->ordinal, total);
        if (n1 < 1) { free(dd); hct_val_libere(&cible); return hct_val_vide(); }
    } else {
        int ok = 0;
        if (n->nfils >= 2) n1 = rang_de(ctx, n->fils[0], &ok);
        if (!ok) { free(dd); hct_val_libere(&cible); return hct_val_vide(); }
        if (n->nfils >= 3) {
            n2 = rang_de(ctx, n->fils[1], &ok);
            if (!ok) { free(dd); hct_val_libere(&cible); return hct_val_vide(); }
            n2 = hct_chunk_fin(n->sorte, n2);     /* « char 1 to 0 » est vide */
        }
    }

    HctValeur r = hct_chunk_lit(cible.txt, n->sorte, n1, n2, d);
    free(dd);
    hct_val_libere(&cible);
    return r;
}

/* --------------------------------------------------- références d'objets
 *
 * « put bg field "Data" into x » : la référence désigne un objet, et sa
 * valeur est son CONTENU — le texte d'un champ, le nom d'un bouton. Seul
 * l'hôte sait résoudre et lire ; l'évaluateur ne fait que transmettre. */
static HctValeur objet(HctContexte *ctx, const HctNoeud *n)
{
    /* LA BOÎTE DE MESSAGES N'EST PAS UN OBJET DE LA PILE, et c'est pour cela
     * qu'elle se lisait « objet introuvable ». Elle n'a ni propriétaire ni
     * rang ; resout() n'a rien à quoi la rattacher. Elle a donc son propre
     * rappel, exactement comme du côté de l'écriture — où ecrit_dans() la
     * détourne avant d'appeler resout, dans hct_exec.c.
     *
     * L'asymétrie était là depuis toujours : on savait y écrire, pas la
     * lire. C'est ce qui rend ce défaut discret — un script qui ne fait
     * qu'afficher marche parfaitement. */
    if (n->typeobj == HCT_OBJ_MESSAGE && ctx->hote.lit_message) {
        HctValeur m;
        if (ctx->hote.lit_message(ctx->hote.donnees, &m)) return m;
    }

    /* L'ARBRE d'abord, le texte ensuite.
     *
     * L'ordre inverse — recours en tête — rendait resout et lit_objet
     * INATTEIGNABLES chez tout hôte dont le recours est un fourre-tout : il
     * reconstitue le texte source de n'importe quel nœud et ne refuse que si
     * ce texte est vide, donc il répond toujours, donc les lignes suivantes
     * n'étaient jamais atteintes. Toute la résolution depuis l'arbre était
     * écrite et ne tournait pas, et les références repassaient par la
     * reconstitution avec les pertes qui vont avec — le « the » avalé, les
     * parenthèses d'un appel, le guillemet fermant d'une chaîne.
     *
     * Le recours reste en filet, pour deux cas : l'hôte qui ne sait pas
     * résoudre CE nœud, et celui qui préfère tout traiter lui-même et ne
     * fournit ni resout ni lit_objet. */
    HctValeur v;

    if (ctx->hote.resout && ctx->hote.lit_objet) {
        void *o = ctx->hote.resout(ctx->hote.donnees, n, ctx);
        if (o) {
            /* « THE TARGET » RÉPOND UN DESCRIPTEUR ; « TARGET » RÉPOND LE
             * CONTENU. HyperTalk fait cette distinction exprès, et elle est
             * réelle : « target » est un CONTENEUR — on peut y lire et y
             * écrire comme dans un champ —, tandis que « the target » NOMME
             * l'objet qui a reçu le message d'origine.
             *
             * Sans cette règle, les deux rendaient la même chose, et dans un
             * gestionnaire de champ « put the target » donnait le texte du
             * champ au lieu de « card field "Champ" ». Mesuré :
             *
             *   the target             -> contenu du champ      (faux)
             *   target                 -> contenu du champ      (juste)
             *   the name of the target -> card field "Champ"    (juste)
             *
             * Le contournement existait, mais un script écrit pour HyperCard
             * ne l'emploie pas : il écrit « the target » et attend un nom.
             *
             * L'ANALYSEUR GARDAIT DÉJÀ LA DISTINCTION — n->article vaut 1 si
             * « the » était là. Seule l'évaluation la perdait. On ne touche
             * donc ni à la grammaire ni au modèle : on lit un drapeau qui
             * était posé et qu'on ignorait.
             *
             * `me` n'a pas d'équivalent : il s'écrit toujours nu, et « the
             * me » n'existe pas. La règle ne vaut donc que pour target. */
            if (n->typeobj == HCT_OBJ_TARGET && n->article &&
                ctx->hote.lit_prop &&
                ctx->hote.lit_prop(ctx->hote.donnees, o, "name", &v))
                return v;
            if (ctx->hote.lit_objet(ctx->hote.donnees, o, &v)) return v;
        }
    }

    if (ctx->hote.recours &&
        ctx->hote.recours(ctx->hote.donnees, n, &v, ctx)) return v;

    if (!ctx->hote.resout || !ctx->hote.lit_objet) {
        hct_ctx_faute(ctx, n, "no host to resolve this object");
    } else {
        hct_ctx_faute_objet(ctx, n);
    }
    return hct_val_vide();
}

/* Relit un TEXTE comme une expression, et l'évalue dans le contexte courant.
 *
 * C'est ce que demande « the value of X » : évaluer X, puis considérer son
 * contenu comme du HyperTalk. Si x contient « card field 3 », la valeur est
 * le texte du champ, pas la chaîne « card field 3 ».
 *
 * Ce travail partait jusqu'ici au recours, qui reconstituait le texte source
 * et le confiait à l'ancien interpréteur — treize mille fois sur une seule
 * session de dessin. La bibliothèque sait désormais le faire : elle a le
 * lexer et l'analyseur qui lui manquaient quand ce chemin a été écrit.
 *
 * Rend 0 si le texte n'est PAS une expression complète et propre ; l'appelant
 * garde alors l'ancien chemin. Ce refus est délibéré : « a,b,c » s'analyse
 * sans faute jusqu'à la virgule et rendrait « a », alors que HyperCard rend
 * la chaîne entière. On exige donc que l'analyse ait consommé toute la ligne.
 */
int hct_evalue_texte(HctContexte *ctx, const char *src,
                     const HctNoeud *origine, HctValeur *out)
{
    if (!src)  return 0;
    if (!*src) { *out = hct_val_vide(); return 1; }

    if (ctx->prof_valeur >= 32) {
        hct_ctx_faute(ctx, origine, "\"the value of\" nested too deeply");
        *out = hct_val_vide();
        return 1;
    }

    HctLot lot;
    if (!hct_lex(src, &lot)) { hct_lot_libere(&lot); return 0; }

    HctReserve res;
    memset(&res, 0, sizeof res);

    HctAnalyseur a;
    hct_analyseur_init(&a, &lot, &res);
    int manque_avant = hct_val_manque();
    HctNoeud *arbre = hct_expression(&a);
    if (!manque_avant && hct_val_manque()) {     /* arbre amputé : on le dit */
        hct_val_manque_efface();
        hct_reserve_libere(&res);
        hct_lot_libere(&lot);
        hct_ctx_faute(ctx, origine, "out of memory");
        *out = hct_val_vide();
        return 1;
    }

    /* Tout le texte doit avoir été consommé, et sans faute. */
    const HctJeton *reste = &lot.jetons[a.i];
    if (!arbre || a.nerreurs ||
        (reste->genre != HCT_FIN && reste->genre != HCT_EOL)) {
        hct_reserve_libere(&res);
        hct_lot_libere(&lot);
        return 0;
    }

    int deja = ctx->erreur != NULL;

    ctx->prof_valeur++;
    HctValeur v = hct_evalue(ctx, arbre);
    ctx->prof_valeur--;

    /* Le nœud fautif pointerait dans une réserve qu'on libère à l'instant :
     * on le ramène sur le nœud d'origine, qui vit dans le script et porte
     * donc une ligne et une colonne que l'utilisateur peut voir. */
    if (!deja && ctx->erreur) ctx->fautif = origine;

    hct_reserve_libere(&res);
    hct_lot_libere(&lot);

    *out = v;
    return 1;
}
/* ---------------------------------------------------- « X of Y »
 *
 * Trois choses très différentes prennent cette forme :
 *
 *   the number of words of X    un comptage, que l'exécuteur sait faire
 *   the name of card 3          une propriété, que seul l'hôte connaît
 *   the value of X              une évaluation du contenu
 */
static HctValeur noeud_of(HctContexte *ctx, const HctNoeud *n)
{
    if (n->nfils < 2) return hct_val_vide();
    const HctNoeud *quoi = n->fils[0];
    const HctNoeud *sur  = n->fils[1];

    if (quoi->genre == HCTN_IDENT) {
        char *nom = texte_du(quoi);
        if (!nom) return hct_val_echec(); /* voir feuille : une pénurie se dit */

        /* « the number of <morceaux> of X » : le fils est un CHUNK sans
         * bornes, dont le dernier enfant porte la cible. */
        if (!strcasecmp(nom, "number") && sur->genre == HCTN_CHUNK &&
            sur->nfils >= 1) {
            HctValeur cible = hct_evalue(ctx, sur->fils[sur->nfils - 1]);
            if (!ctx->erreur) {
                char *dd = delimiteur(ctx); const char *d = dd ? dd : ",";
                int c = hct_chunk_compte(cible.txt, sur->sorte, d);
                free(dd);
                hct_val_libere(&cible);
                free(nom);
                return hct_val_nombre(c);
            }
            hct_val_libere(&cible);
            free(nom);
            return hct_val_vide();
        }
        /* « the number of cards of <fond> » : un comptage d'OBJETS.
         *
         * Le bloc précédent ne couvre que les morceaux — char, word, item,
         * line. Ici la cible est une référence d'objet, et rien ne la
         * traitait : on tombait dans le chemin des propriétés, qui résolvait
         * « cards of this background » en la carte courante et lisait sa
         * propriété « number ». D'où le total de la pile au lieu du compte
         * par fond.
         *
         * On confie donc le nœud entier à l'hôte, qui seul connaît les objets
         * et compte dans la cible — v3_nombre_objets dans hc_core.c. Il le
         * confiait jusqu'ici à l'ancien moteur, par le texte.
         *
         * Seulement le PLURIEL, cependant : « cards », « card buttons »,
         * « cards of bg 2 », qui n'ont pas de désignateur. Dès qu'il y en a un — « the number of
         * this card », « the number of card field "x" » —, ce n'est plus un
         * comptage mais le RANG de cet objet-là, et le chemin des propriétés
         * est exactement le bon : il résout l'objet, puis lit sa propriété
         * « number ». Y envoyer aussi le rang évite un aller-retour par le
         * texte pour la forme la plus courante de toutes, celle par laquelle
         * un script sait où il se trouve. */
        if (!strcasecmp(nom, "number") && sur->genre == HCTN_OBJET &&
            sur->designateur == HCT_DES_AUCUN &&
            sur->typeobj != HCT_OBJ_ME && sur->typeobj != HCT_OBJ_TARGET) {
            HctValeur vr;
            if (ctx->hote.recours &&
                ctx->hote.recours(ctx->hote.donnees, n, &vr, ctx)) {
                free(nom);
                return vr;
            }
            /* L'hôte a REFUSÉ le comptage, faute posée : sa cible manque. Le
             * chemin des propriétés, plus bas, résoudrait « cards of card 1 »
             * en la carte 1 et rendrait son rang — une réponse, fausse, par
             * dessus une erreur. */
            if (ctx->erreur) { free(nom); return hct_val_vide(); }
        }
        /* « the length of X » s'écrit aussi bien que « length(X) ». */
        if (!strcasecmp(nom, "length")) {
            HctValeur v = hct_evalue(ctx, sur);
            if (ctx->erreur) { free(nom); return v; }
            /* Des caractères, pas des octets — comme length(x) juste
             * au-dessus ; les deux formes doivent s'accorder. */
            HctValeur r = hct_val_nombre(hct_utf8_compte(v.txt));
            hct_val_libere(&v);
            free(nom);
            return r;
        }

        /* « the value of X » : on évalue X, puis on RÉÉVALUE son contenu
         * comme une expression.
         *
         * C'est là toute la différence : si x contient « card field 3 »,
         * « the value of x » rend le TEXTE du champ, pas la chaîne
         * « card field 3 ». Rendre simplement la valeur de x cassait tout
         * script qui range un nom d'objet dans une variable — un motif très
         * courant.
         *
         * La bibliothèque s'en charge seule depuis qu'elle a son analyseur.
         * Le recours ne garde que ce que celui-ci refuse : un texte qui n'est
         * pas une expression complète, où l'ancien évaluateur reste plus
         * tolérant. */
        if (!strcasecmp(nom, "value")) {
            HctValeur v = hct_evalue(ctx, sur);
            if (ctx->erreur) { free(nom); return v; }

            HctValeur r;
            if (hct_evalue_texte(ctx, v.txt, n, &r)) {
                hct_val_libere(&v);
                free(nom);
                return r;
            }
            /* CE N'EST PAS UNE EXPRESSION : LE TEXTE LUI-MÊME, et X N'EST PAS
             * RÉÉVALUÉ.
             *
             * On passait la main au recours, qui réévaluait X : dans « the
             * value of f() », f était appelée DEUX fois — mesuré avec un
             * compteur dans f — et le résultat valait « value of f », le
             * source de la ligne, qui n'est la valeur de rien. Avec un
             * littéral c'était une erreur, avec une variable ce même texte
             * fabriqué : trois réponses pour une question.
             *
             * MESURÉ DANS HYPERCARD (Basilisk II) par l'utilisatrice le 10
             * novembre : « put the value of "bonjour le monde" » rend
             * « bonjour le monde », le texte tel quel. */
            free(nom);
            return v;
        }
        /* « the sqrt of 2 », « the round of 1.5 » : la forme « of » des
         * fonctions de calcul. Même chose que « sqrt(2) », et le même code
         * la calcule — voir math_un_arg. Sans cette branche, elles partaient
         * à l'hôte, qui les rendait hors numberFormat.
         *
         * Après les comptages, qui ont leur propre sens de « of », et avant
         * les propriétés : aucun objet ne s'appelle « sqrt ». */
        {
            /* Le NOM d'abord, la cible ensuite. L'ordre inverse évaluait
             * « card (i + 1) » comme une valeur avant de savoir qu'on avait
             * affaire à une propriété, et la référence d'objet, qui n'est pas
             * une expression, se cassait en chemin. Une garde qui coûte une
             * comparaison de nom évite d'évaluer ce qu'on n'a pas à évaluer.
             *
             * TOUTE FONCTION DU NOYAU À ARGUMENTS FIXES, et plus seulement
             * celles de calcul. « the charToNum of "a" », « the numToChar of 65 »,
             * « the random of 6 » partaient à l'hôte, qui les confiait à
             * l'ancien moteur ; sans lui, « objet introuvable ». length et
             * value ont leur branche plus haut. Celles à deux arguments —
             * « the offset of "a" » — lèvent, comme « offset("a") » : un
             * mauvais nombre d'arguments est une erreur (voir
             * appel_valeurs).
             *
             * LE JUMEAU de l'appel à parenthèses : « the sqrt of 2 » et
             * « sqrt(2) » passent par appel_valeurs, et ne peuvent donc plus
             * diverger — ni sur le résultat, ni sur un argument qui n'est pas
             * un nombre, que la forme « the » laissait jusqu'ici à l'ancien
             * moteur, et qu'il comptait pour zéro. */
            if (arite_integree(nom) >= 1) {
                HctValeur *a = malloc(sizeof *a);
                if (!a) {
                    hct_ctx_faute(ctx, n, "out of memory");
                    free(nom); return hct_val_vide();
                }
                a[0] = hct_evalue(ctx, sur);
                if (ctx->erreur) {
                    hct_val_libere(&a[0]); free(a); free(nom);
                    return hct_val_vide();
                }
                return appel_valeurs(ctx, n, nom, a, 1);
            }
        }

        /* Sinon c'est une propriété : seul l'hôte sait la lire.
         *
         * lit_prop AVANT le recours, pour la même raison que dans objet() :
         * un recours fourre-tout accepte tout, donc lit_prop ne serait jamais
         * appelée. Et le chemin par le texte perd ici précisément ce dont la
         * propriété a besoin — l'analyseur consomme « the » sans le ranger
         * dans aucun nœud, si bien que la reconstitution rend « name of card
         * field "x" » et non « the name of… ».
         *
         * Le recours garde tout ce que lit_prop refuse : les propriétés
         * globales, celles que l'hôte ne connaît que par son propre
         * évaluateur, et le cas où la cible ne se résout pas. */
        HctValeur vr;
        void *objet = NULL;

        /* UN MORCEAU N'EST PAS UN OBJET, et resout rend NULL dessus.
         *
         * « the textStyle of word 3 of field "cal" » partait donc entièrement
         * au recours, c'est-à-dire à l'ancien évaluateur — trois fois la même
         * expression, et trois messages identiques quand elle échoue.
         * lit_prop_morceau reçoit le nœud du morceau et le résout lui-même.
         *
         * AVANT lit_prop, comme lit_prop l'est avant le recours, et pour la
         * même raison : le plus précis d'abord. resout ne saurait de toute
         * façon rien faire de ce nœud-là. */
        /* UN NOM aussi : « the textStyle of theChunk », où theChunk vaut
         * « char 13 to 17 of bg field 2 ». L'hôte évalue le nom et décide si
         * c'est un morceau ; sinon il rend 0, et l'on continue ici. */
        if (ctx->hote.lit_prop_morceau &&
            (sur->genre == HCTN_CHUNK || sur->genre == HCTN_IDENT)) {
            /* INITIALISÉE, et ce n'est pas de la prudence décorative : un
             * rappel qui rend 1 en posant une FAUTE n'a rien à écrire dans
             * `out`, et la valeur repartait alors avec un pointeur de pile.
             * Segfault à -O1 ; rien sous AddressSanitizer à -O0, où la pile
             * se trouvait à zéro. L'appelant ne doit pas dépendre de ce que
             * le rappel a bien voulu remplir. */
            HctValeur rm = hct_val_vide();
            if (ctx->hote.lit_prop_morceau(ctx->hote.donnees, sur, nom,
                                           ctx, &rm)) {
                free(nom);
                return rm;
            }
        }

        if (ctx->hote.resout && ctx->hote.lit_prop) {
            objet = ctx->hote.resout(ctx->hote.donnees, sur, ctx);
            if (objet) {
                HctValeur r;
                if (ctx->hote.lit_prop(ctx->hote.donnees, objet, nom, &r)) {
                    free(nom);
                    return r;
                }
            }
        }

        if (ctx->hote.recours &&
            ctx->hote.recours(ctx->hote.donnees, n, &vr, ctx)) {
            free(nom);
            return vr;
        }

        /* Deux échecs bien différents sous le même « of ». Quand la CIBLE ne
         * s'est pas résolue, ce n'est pas la propriété qui manque, c'est
         * l'objet — et c'est cela qu'il faut dire. Le recours vient de
         * renoncer, donc l'hôte n'en savait pas plus : « the width of card
         * window », qu'il sait traiter, n'arrive jamais jusqu'ici.
         *
         * Le test portait sur le GENRE de la cible — HCTN_OBJET —, et laissait
         * donc de côté celles qui se CALCULENT :
         *
         *     the short name of ("card button " & quote & "Absent" & quote)
         *
         * L'hôte de HC vient de refuser cette cible-là précisément parce
         * qu'elle s'écrivait comme un objet et n'en désignait aucun ; le
         * message annonçait pourtant « propriété inconnue », en accusant
         * « short name », qui n'y était pour rien.
         *
         * C'est le fait que la cible ne se soit PAS RÉSOLUE qui décide, et
         * non la façon dont elle est écrite. Un hôte qui sert lui-même une
         * cible non résolue le dit en rendant 1 depuis recours, et n'arrive
         * jamais ici. */
        if (!objet)
            hct_ctx_faute_objet(ctx, sur);
        else
            hct_ctx_faute(ctx, n, HCT_FAUTE_ARGUMENTS);
        free(nom);
        return hct_val_vide();
    }

    hct_ctx_faute(ctx, n, "\"of\" form not handled");
    return hct_val_vide();
}

/* ------------------------------------------------------------- entrée */

HctValeur hct_evalue(HctContexte *ctx, const HctNoeud *n)
{
    if (!n) return hct_val_vide();
    if (ctx->erreur) return hct_val_vide();

    switch (n->genre) {
        case HCTN_NOMBRE:
        case HCTN_CHAINE:
        case HCTN_IDENT:
            return feuille(ctx, n);

        case HCTN_BINAIRE: return binaire(ctx, n);
        case HCTN_UNAIRE:  return unaire(ctx, n);
        case HCTN_APPEL:   return appel(ctx, n);
        case HCTN_CHUNK:   return chunk(ctx, n);
        case HCTN_OF:      return noeud_of(ctx, n);
        case HCTN_OBJET:   return objet(ctx, n);

        case HCTN_ERREUR:
            hct_ctx_faute(ctx, n, n->msg ? n->msg : "invalid expression");
            return hct_val_vide();

        default:
            /* Les chunks, les références d'objets et les propriétés viendront
             * dans les modules suivants ; ici on signale plutôt que de rendre
             * une valeur fausse en silence. */
            hct_ctx_faute(ctx, n, "form not evaluable yet");
            return hct_val_vide();
    }
}
