/* hct_lex.c — analyse lexicale de HyperTalk. Voir hct_lex.h pour les principes. */

#include "hct_lex.h"
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

/* ---------------------------------------------------------------- synonymes */

/* Annexe F du guide Apple. « in » pour « of » est volontairement absent :
 * voir hct_lex.h. « part » non plus — il vaut « button ou field » selon le
 * contexte, ce que seul le parseur peut trancher. */
static const struct { const char *court, *plein; } SYNONYMES[] = {
    { "abbr",      "abbreviated" }, { "abbrev",  "abbreviated" },
    { "bg",        "background"  }, { "bkgnd",   "background"  },
    { "bgs",       "backgrounds" }, { "bkgnds",  "backgrounds" },
    { "botright",  "bottomright" },
    { "btn",       "button"      }, { "btns",    "buttons"     },
    { "cd",        "card"        }, { "cds",     "cards"       },
    { "char",      "character"   }, { "chars",   "characters"  },
    { "fld",       "field"       }, { "flds",    "fields"      },
    { "grey",      "gray"        },
    { "hilite",    "highlight"   }, { "highlite","highlight"   },
    { "hilight",   "highlight"   },
    { "loc",       "location"    },
    { "mid",       "middle"      },
    { "msg",       "message"     },
    { "poly",      "polygon"     },
    { "prev",      "previous"    },
    { "rect",      "rectangle"   },
    { "reg",       "regular"     },
    { "sec",       "seconds"     }, { "secs",    "seconds"     },
    { "tick",      "ticks"       },
    { NULL, NULL }
};

static int egal_ci(const char *a, int alen, const char *b)
{
    int i;
    for (i = 0; i < alen; i++) {
        if (!b[i]) return 0;
        if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i])) return 0;
    }
    return b[alen] == '\0';
}

const char *hct_synonyme(const char *mot, int len)
{
    int i;
    for (i = 0; SYNONYMES[i].court; i++)
        if (egal_ci(mot, len, SYNONYMES[i].court)) return SYNONYMES[i].plein;
    return NULL;
}

/* ------------------------------------------------------------------ genres */

const char *hct_genre_nom(HctGenre g)
{
    switch (g) {
        case HCT_FIN:    return "fin";
        case HCT_EOL:    return "eol";
        case HCT_IDENT:  return "ident";
        case HCT_NOMBRE: return "nombre";
        case HCT_CHAINE: return "chaine";
        case HCT_OP:     return "op";
        case HCT_ERREUR: return "ERREUR";
    }
    return "?";
}

char *hct_texte(const HctJeton *j, char *out, size_t taille)
{
    size_t n = (size_t)j->len;
    if (n >= taille) n = taille ? taille - 1 : 0;
    if (n) memcpy(out, j->deb, n);
    if (taille) out[n] = '\0';
    return out;
}

/* Le mot [p, p+len[ a-t-il la forme d'une note de « play » ? Une lettre de
 * a à g, puis seulement des altérations (# ou b), des chiffres d'octave et
 * des lettres de durée (w h q e s t x) : « cw », « d5q », « a#2q », « g ».
 * Voir le point des notes pointées, dans la branche des mots. */
static int mot_de_note(const char *p, int len)
{
    if (len < 1) return 0;
    char c = (char)tolower((unsigned char)p[0]);
    if (c < 'a' || c > 'g') return 0;
    for (int i = 1; i < len; i++) {
        char k = (char)tolower((unsigned char)p[i]);
        if (!isdigit((unsigned char)k) && !strchr("#bwhqestx", k)) return 0;
    }
    return 1;
}

/* ------------------------------------------------- lettres accentuées
 *
 * HyperCard nommait ses variables et ses gestionnaires en Mac Roman, et les
 * piles d'époque s'en servent : HypoGraph écrit « on ayudar cómo », et son
 * texte d'aide espagnol passe par ce paramètre. Avec isalpha() seul, le « ó »
 * partait en « caractère inattendu » — deux fautes par ligne, et le script
 * entier refusé pour un accent.
 *
 * ON N'ACCEPTE QUE LES LETTRES, ET SUR DEUX OCTETS.
 *
 * La tentation serait de prendre tout octet ≥ 0x80. Ce serait un défaut
 * immédiat : « ≠ » (E2 89 A0) se collerait au mot qui le précède, et
 * « if y≠"NAN(037)" » — une ligne de la même pile — deviendrait un seul
 * identifiant « y≠ ». On se limite donc au supplément Latin-1 (C3 80..BF,
 * de À à ÿ) et aux trois lettres que Mac Roman ajoute (Œ œ Ÿ), en retirant
 * × et ÷ qui y sont des OPÉRATEURS, pas des lettres.
 *
 * Les symboles à trois octets — ≤ ≥ ≠ • π ∞ — gardent donc leur chemin,
 * celui des opérateurs ou celui de l'erreur franche, et ° ± µ (deux octets,
 * mais C2) ne sont pas des lettres non plus.
 *
 * Rend 1 si `p` ouvre une lettre accentuée, qui pèse alors exactement deux
 * octets. */
static int lettre_accentuee(const char *p)
{
    unsigned char a = (unsigned char)p[0];
    if (a != 0xC3 && a != 0xC5) return 0;

    /* p[1] ne se lit QU'APRÈS avoir reconnu un premier octet valide.
     *
     * La première version lisait les deux d'un coup. Sur le dernier octet du
     * source, p[1] est alors un octet au-delà du tampon : asan l'a signalé
     * sur dix-neuf harnais d'un coup, et c'est précisément ce qu'on lui
     * demande. Le terminateur n'est ni C3 ni C5, donc le test ci-dessus suffit
     * à s'arrêter à temps — mais il doit venir AVANT la lecture, pas après. */
    unsigned char b = (unsigned char)p[1];
    if (a == 0xC3) {                     /* À-ÿ, sauf × et ÷ */
        if (b < 0x80 || b > 0xBF) return 0;
        return !(b == 0x97 || b == 0xB7);
    }
    return b == 0x92 || b == 0x93 || b == 0xB8;   /* Œ œ Ÿ */
}

/* ------------------------------------------------------------- accumulation */

static int pousse(HctLot *lot, HctGenre genre, const char *deb, int len,
                  int ligne, int col, const char *norme, const char *msg)
{
    if (lot->n == lot->cap) {
        int cap = lot->cap ? lot->cap * 2 : 256;
        HctJeton *p = realloc(lot->jetons, (size_t)cap * sizeof *p);
        if (!p) return 0;
        lot->jetons = p;
        lot->cap = cap;
    }
    HctJeton *j = &lot->jetons[lot->n++];
    j->genre = genre; j->deb = deb; j->len = len;
    j->ligne = ligne; j->col = col;
    j->norme = norme; j->msg = msg;
    if (genre == HCT_ERREUR) lot->nerr++;
    return 1;
}

/* Opérateurs à deux caractères, à tester avant ceux d'un seul.
 * Les formes « is not », « there is a » etc. sont des SUITES de mots : elles
 * relèvent du parseur, pas du lexer, qui n'a aucun moyen de savoir si « is »
 * commence un opérateur composé ou termine une phrase. */
static const char *OPS2[] = { "<=", ">=", "<>", "&&", NULL };

/* Un caractère : les opérateurs, la ponctuation, les parenthèses.
 * Le point-virgule sépare deux instructions sur une même ligne. */
static const char *OPS1 = "+-*/^&<>=(),;";

/* ------------------------------------------------------------------- lexage */

/* LE LOT DE SECOURS : une faute, puis la fin.
 *
 * Quand la mémoire manque, le lexeur rendait 0 sur un lot SANS jeton de fin,
 * voire sans jetons du tout. Or 0 veut aussi dire « une faute de lexique »,
 * et plusieurs appelants analysent quand même : le premier « jeton courant »
 * lisait alors un tableau nul. Mesuré en faisant échouer une allocation à la
 * fois : un plantage dans hct_bloc_script.
 *
 * Le lot en panne devient donc ce petit tableau STATIQUE, lisible par tout
 * le monde, que hct_lot_libere reconnaît et ne libère pas — la sentinelle
 * des valeurs (hct_val.c), pour la même raison. */
static HctJeton g_secours[2] = {
    { HCT_ERREUR, "", 0, 1, 1, NULL, "out of memory" },
    { HCT_FIN,    "", 0, 1, 1, NULL, NULL },
};

static int lot_en_panne(HctLot *lot)
{
    free(lot->jetons);
    lot->jetons = g_secours;
    lot->n = 2;
    lot->cap = 0;
    lot->nerr = 1;
    return 0;
}

static int lexe(const char *src, HctLot *lot);

int hct_lex(const char *src, HctLot *lot)
{
    memset(lot, 0, sizeof *lot);
    if (!src) {
        if (!pousse(lot, HCT_FIN, "", 0, 1, 1, NULL, NULL)) return lot_en_panne(lot);
        return 1;
    }
    /* lexe rend -1 sur une panne de mémoire, sinon ce que hct_lex rend. */
    int r = lexe(src, lot);
    return r < 0 ? lot_en_panne(lot) : r;
}

static int lexe(const char *src, HctLot *lot)
{

    const char *p = src;
    int ligne = 1;
    const char *deb_ligne = src;   /* pour calculer la colonne */

    #define COL(q)  ((int)((q) - deb_ligne) + 1)

    while (*p) {

        /* --- espaces horizontaux ------------------------------------- */
        if (*p == ' ' || *p == '\t') { p++; continue; }

        /* --- continuation de ligne -----------------------------------
         * Le caractère « soft return » du Mac classique, ¬ — l'octet 0xC2 en
         * MacRoman, qui vaut U+00AC, donc "\xC2\xAC" une fois converti en UTF-8.
         * (L'octet 0xAC de MacRoman est le tréma « ¨ », pas celui-là ; c'est le
         * commentaire d'avant qui se trompait, pas le code.) La ligne logique se
         * poursuit : on avale le saut de ligne qui suit et on n'émet aucun EOL.
         *
         * ET UN COMMENTAIRE PEUT S'INTERCALER ENTRE LE ¬ ET LE SAUT DE LIGNE.
         * Relevé dans « Stack Templates », bouton « Find… » d'Apple :
         *
         *     answer "Sorry, but I was unable to find any cards containing" && ¬ -- ∆
         *     "“" & it & "”."
         *
         * MESURÉ DANS HYPERCARD (Basilisk II) avant d'y toucher, parce que
         * « Apple l'a livré » ne prouve rien — HyperCard ne compile un
         * gestionnaire qu'à l'exécution, et ce bouton n'a peut-être jamais été
         * cliqué. Le banc joué là-bas affiche « un deux » sans un mot : le
         * commentaire est toléré et la ligne continue.
         *
         * Le défaut qu'on corrige était le pire des deux mondes : le ¬ était
         * avalé, la ligne N'ÉTAIT PAS continuée, et rien ne le disait. Le
         * gestionnaire se refusait trois lignes plus loin, sur « expression
         * attendue », à un endroit qui ne nomme pas la cause. */
        if (((unsigned char)p[0] == 0xC2 && (unsigned char)p[1] == 0xAC)
            || (unsigned char)p[0] == 0xAC) {       /* 0xAC seul : Latin-1 non converti */
            p += ((unsigned char)p[0] == 0xC2) ? 2 : 1;
            while (*p == ' ' || *p == '\t') p++;
            if (p[0] == '-' && p[1] == '-')
                while (*p && *p != '\n' && *p != '\r') p++;
            if (*p == '\r') p++;
            if (*p == '\n') { p++; ligne++; deb_ligne = p; }
            continue;
        }

        /* --- commentaire : « -- » jusqu'au bout de la ligne ----------- */
        if (p[0] == '-' && p[1] == '-') {
            while (*p && *p != '\n' && *p != '\r') p++;
            continue;
        }

        /* --- fin de ligne --------------------------------------------
         * HyperTalk est sensible aux lignes : une instruction par ligne.
         * On émet un EOL, mais jamais deux de suite — les lignes vides et
         * les lignes de commentaire ne doivent pas encombrer le parseur. */
        if (*p == '\n' || *p == '\r') {
            const char *q = p;
            int lg = ligne, cl = COL(q);   /* AVANT de déplacer deb_ligne */
            if (p[0] == '\r' && p[1] == '\n') p += 2; else p++;
            ligne++; deb_ligne = p;
            if (lot->n && lot->jetons[lot->n-1].genre != HCT_EOL)
                if (!pousse(lot, HCT_EOL, q, 1, lg, cl, NULL, NULL))
                    return -1;
            continue;
        }

        /* --- chaîne littérale ----------------------------------------
         * HyperTalk n'a pas d'échappement : une chaîne ne peut pas contenir
         * de guillemet, et ne peut pas franchir une fin de ligne. */
        if (*p == '"') {
            const char *q = p + 1;
            int col = COL(p);
            while (*q && *q != '"' && *q != '\n' && *q != '\r') q++;
            if (*q != '"') {
                if (!pousse(lot, HCT_ERREUR, p, (int)(q - p), ligne, col, NULL,
                            "missing closing quote")) return -1;
                p = q;
                continue;
            }
            if (!pousse(lot, HCT_CHAINE, p + 1, (int)(q - p - 1), ligne, col,
                        NULL, NULL)) return -1;
            p = q + 1;
            continue;
        }

        /* --- nombre --------------------------------------------------
         * Un point n'est un séparateur décimal que s'il est suivi d'un
         * chiffre : « 3.5 » est un nombre, « card 3.name » ne l'est pas. */
        /* Un nombre commence par un chiffre, ou par un POINT suivi d'un
         * chiffre : « .02 » est du HyperTalk parfaitement valide, et les
         * scripts d'époque l'écrivent volontiers — Graph Maker teste
         * « if change > .02 » avant de remplir chaque part de son camembert.
         *
         * Sans ce cas, le point partait en « caractère inattendu », la
         * comparaison échouait, et le remplissage était sauté en silence. */
        if (isdigit((unsigned char)*p) ||
            (*p == '.' && isdigit((unsigned char)p[1]))) {
            const char *q = p;
            int col = COL(p), points = 0;
            if (*q == '.') { q++; points++;
                             while (isdigit((unsigned char)*q)) q++; }
            while (isdigit((unsigned char)*q) ||
                   (*q == '.' && isdigit((unsigned char)q[1]))) {
                if (*q == '.') points++;
                q++;
            }
            /* EXPOSANT : « 1e3 », « 2.5E-7 », « 1e+9 ».
             *
             * HyperCard ne les connaissait pas, mais le reste du noyau si :
             * hct_est_nombre et hct_vers_nombre passent par strtod, qui les
             * accepte. D'où trois réponses pour le même texte —
             * « "1e3" is a number » rendait true, « "1e3" + 0 » rendait 1000,
             * et value("1e3") rendait 1 parce qu'il repasse par ce lexeur, qui
             * s'arrêtait au « e ». Un littéral « put 1e3 » ne s'analysait pas
             * du tout.
             *
             * On l'accepte donc ici aussi, et les quatre s'accordent. Rien ne
             * peut en dépendre : c'était une erreur d'analyse jusqu'ici.
             *
             * Le « e » n'est avalé QUE s'il est suivi d'au moins un chiffre,
             * signe optionnel. Sans cette exigence, « 1e » deviendrait un
             * nombre mal formé là où c'est aujourd'hui le nombre 1 suivi de la
             * variable e — et « put 2 into e » est parfaitement légal. */
            if (points <= 1 && (*q == 'e' || *q == 'E')) {
                const char *r = q + 1;
                if (*r == '+' || *r == '-') r++;
                if (isdigit((unsigned char)*r)) {
                    while (isdigit((unsigned char)*r)) r++;
                    q = r;
                }
            }

            if (points > 1) {
                if (!pousse(lot, HCT_ERREUR, p, (int)(q - p), ligne, col, NULL,
                            "malformed number")) return -1;
            } else if (!pousse(lot, HCT_NOMBRE, p, (int)(q - p), ligne, col,
                               NULL, NULL)) return -1;
            p = q;
            continue;
        }

        /* --- mot -----------------------------------------------------
         * Lettres, chiffres, souligné et DIÈSE. HyperTalk autorise le chiffre à
         * l'intérieur d'un nom, mais pas en tête — ce cas est déjà pris par
         * la branche des nombres.
         *
         * LE DIÈSE EST UN BÉMOL DE MUSICIEN, ET IL VIENT D'UNE VRAIE PILE.
         *
         * « play » prend des notes, et une note altérée s'écrit avec un dièse :
         *
         *     play harpsichord tempo 300 a#2q c3w
         *
         * C'est la ligne exacte d'un bouton de « Découvrir HyperCard », la pile
         * d'initiation d'Apple. Le lexer s'arrêtait dessus — « caractère
         * inattendu », colonne 31 — AVANT que v3_cmd_play puisse voir quoi que
         * ce soit : mesuré, le son ne jouait pas et l'utilisateur voyait un
         * dialogue d'erreur. Le premier vrai trou de v3 trouvé par du HyperTalk
         * réel, et non par une pile de torture écrite par nous.
         *
         * IL EST ACCEPTÉ À L'INTÉRIEUR D'UN MOT SEULEMENT, jamais en tête : un
         * « # » nu reste donc une faute, ce qu'un témoin vérifie. Le dièse n'a
         * aucun autre rôle en HyperTalk — ce n'est pas un opérateur, et dans une
         * chaîne il passait déjà — si bien qu'aucune expression ne change de
         * sens. */
        if (isalpha((unsigned char)*p) || *p == '_' || lettre_accentuee(p)) {
            const char *q = p;
            int col = COL(p);
            for (;;) {
                if (isalnum((unsigned char)*q) || *q == '_' || *q == '#') { q++; continue; }
                if (lettre_accentuee(q)) { q += 2; continue; }
                break;
            }
            /* LE POINT D'UNE NOTE POINTÉE, MÊME RAISON QUE LE DIÈSE.
             *
             * Le guide (« Play », chapitre 10) : « You can use a period ( . )
             * or numeral 3 following duration to specify a dotted or triplet
             * note ». Le 3 passait déjà, c'est un chiffre ; le point partait
             * en « caractère inattendu » avant que v3_cmd_play ne voie la
             * note, alors que hc_notes.c sait la lire. Relevé sur de vraies
             * piles de 1989-1993 : « play diala cw. cw. cw. cw. », « play
             * chord2 a4 c5 d5q. a4q », « play "train whistle" cw. ».
             *
             * LE POINT N'EST PRIS QUE DERRIÈRE UN MOT QUI A LA FORME D'UNE
             * NOTE — une lettre de a à g, puis des altérations, des chiffres
             * d'octave et des lettres de durée — et seulement s'il n'est pas
             * suivi d'une lettre ou d'un chiffre : « x.y » reste une faute.
             * HyperTalk ne donne au point aucun autre rôle hors d'un nombre,
             * si bien qu'aucune ligne valide ne change de sens : celles qui
             * collent ici étaient toutes refusées. */
            if (*q == '.' && mot_de_note(p, (int)(q - p))) {
                const char *r = q;
                while (*r == '.') r++;
                if (!isalnum((unsigned char)*r) && *r != '_' && !lettre_accentuee(r))
                    q = r;
            }
            int len = (int)(q - p);
            if (!pousse(lot, HCT_IDENT, p, len, ligne, col,
                        hct_synonyme(p, len), NULL)) return -1;
            p = q;
            continue;
        }

        /* --- opérateurs à deux caractères ----------------------------- */
        {
            int i, pris = 0;
            for (i = 0; OPS2[i]; i++)
                if (p[0] == OPS2[i][0] && p[1] == OPS2[i][1]) {
                    if (!pousse(lot, HCT_OP, p, 2, ligne, COL(p), NULL, NULL))
                        return -1;
                    p += 2; pris = 1; break;
                }
            if (pris) continue;
        }

        /* --- opérateurs à un caractère -------------------------------- */
        if (strchr(OPS1, *p)) {
            if (!pousse(lot, HCT_OP, p, 1, ligne, COL(p), NULL, NULL)) return -1;
            p++;
            continue;
        }

        /* --- les trois symboles hérités du Mac ------------------------
         * ≤ ≥ ≠ , en UTF-8 sur trois octets. Le guide les documente au même
         * rang que <= >= <> (annexe E). */
        if ((unsigned char)p[0] == 0xE2 && (unsigned char)p[1] == 0x89) {
            unsigned char c = (unsigned char)p[2];
            if (c == 0xA4 || c == 0xA5 || c == 0xA0) {
                if (!pousse(lot, HCT_OP, p, 3, ligne, COL(p), NULL, NULL))
                    return -1;
                p += 3;
                continue;
            }
        }

        /* --- caractère inattendu --------------------------------------
         * On avale la séquence UTF-8 entière : sans cela un « ∞ », qui pèse
         * trois octets, produirait trois erreurs, et une ligne de bannière en
         * donnerait des centaines. Une erreur par CARACTÈRE, pas par octet. */
        {
            unsigned char c0 = (unsigned char)p[0];
            int n = 1;
            if      ((c0 & 0xE0) == 0xC0) n = 2;
            else if ((c0 & 0xF0) == 0xE0) n = 3;
            else if ((c0 & 0xF8) == 0xF0) n = 4;
            for (int k = 1; k < n; k++)
                if (((unsigned char)p[k] & 0xC0) != 0x80) { n = k; break; }
            if (!pousse(lot, HCT_ERREUR, p, n, ligne, COL(p), NULL,
                        "unexpected character")) return -1;
            p += n;
        }
    }

    if (!pousse(lot, HCT_FIN, p, 0, ligne, COL(p), NULL, NULL)) return -1;
    return lot->nerr == 0;

    #undef COL
}

void hct_lot_libere(HctLot *lot)
{
    if (lot->jetons != g_secours) free(lot->jetons);
    memset(lot, 0, sizeof *lot);
}
