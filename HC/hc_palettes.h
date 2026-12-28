#ifndef hc_palettes_h
#define hc_palettes_h

/* hc_palettes — LES PALETTES D'UNE PILE HYPERCARD.
 *
 * « palette "QSJColor" » : une petite fenêtre flottante, une image et des
 * boutons invisibles, chacun avec son rectangle et jusqu'à 255 caractères de
 * HyperTalk. C'est un XCMD intégré à HyperCard 2.0. Demandées par
 * l'utilisatrice le 28 décembre, pour « Qui suis-je ? » (QSJ Découvertes, 1993),
 * un quizz qui se joue tout entier par la sienne.
 *
 * Dans une pile d'Apple, une palette tient en DEUX RESSOURCES : une PLTE (le
 * style et les boutons) et une PICT (l'image). HC garde leurs octets TELS
 * QUELS dans la pile, et les relit à l'ouverture : un seul lecteur, celui des
 * vraies ressources, et rien ne se perd. Une palette n'est pas une carte :
 * « the number of cards » ne bouge pas.
 *
 * LE FORMAT DE LA PLTE vient de la page de Jeanne DeVoto, « Innermost Secrets
 * of HyperCard Palettes » (jaedworks.com), pour le sens des champs, et des
 * octets de QSJ Découvertes pour leur place :
 *
 *      0  version (0)              12  décalage horizontal (non employé)
 *      2  WDEF : 2052, 2054…       14  huit octets, nuls ici, sens inconnu
 *      4  type de surbrillance     22  nombre de boutons
 *      6  façon de la montrer      24  les boutons, l'un après l'autre :
 *      8  numéro de la PICT             rectangle (haut, gauche, bas, droite),
 *     10  décalage vertical             deux octets, puis la chaîne Pascal du
 *                                       script, complétée à un nombre pair
 *
 * ATTENTION, les rectangles sont dans le repère du Palette Maker : on en
 * retire le décalage pour les avoir dans l'image.
 *
 * L'ÉTAT DE LA FENÊTRE EST ICI, dans le noyau, et l'hôte ne fait que la
 * montrer (rappels pal_ de hc_core.h) : ce qui se calcule se vérifie dans un
 * harnais, sous Linux. */

#include "hc_core.h"
#include <stddef.h>

#define HC_PALETTE_COTE_MAX   1024     /* image : un côté, en points */
#define HC_PALETTE_BOUTONS_MAX 256
#define HC_PALETTE_OCTETS_MAX (4u << 20)

typedef struct {
    int   g, h, d, b;        /* dans l'image ; d et b exclus */
    char *script;            /* UTF-8, lignes séparées par des \n */
} HcPaletteBouton;

typedef struct HcPalette {
    char          *nom;                     /* UTF-8 */
    int            id;                      /* numéro de la PLTE */
    unsigned char *plte, *pict;             /* les octets d'origine */
    size_t         nplte, npict;

    /* ce qu'on en a lu ; `lue` : 0 pas encore, 1 oui, -1 illisible */
    int              lue;
    char             pourquoi[120];
    int              wdef, type, mode;
    int              l, haut;               /* l'image */
    unsigned char   *rvb;                   /* l × haut × 3 */
    HcPaletteBouton *boutons;
    int              nboutons;

    /* la fenêtre */
    int ouverte, montree, x, y, hilite, fenetre;
} HcPalette;

/* Ajoute (ou remplace, sous le même nom) une palette. Les octets sont
 * recopiés. Rend 0, ou -1 si la mémoire manque ou si c'est trop gros. Rien
 * n'est vérifié : la pile garde sa palette, et l'ouvrir dira ce qui cloche. */
int hc_palette_pose(Object *pile, const char *nom, int id,
                    const unsigned char *plte, size_t nplte,
                    const unsigned char *pict, size_t npict);
int              hc_palettes_nombre(const Object *pile);
const HcPalette *hc_palette_de(const Object *pile, int i);
void             hc_palettes_libere(Object *pile);     /* ferme et libère */

/* Lit une PICT : sa taille, et ses points en RVB (à libérer). Les images en
 * points — noir et blanc, indexées, 16 et 32 bits — sont servies ; une PICT
 * qui DESSINE (traits, texte) est refusée en clair. */
int hc_pict_lit(const unsigned char *o, size_t n, int *l, int *h,
                unsigned char **rvb, char *pourquoi, size_t npourquoi);

/* --- pour le noyau --- */
/* Comme le rappel `fenetre` de l'hôte, et avec ses mots ; -2 si ce nom n'est
 * pas celui d'une palette de ces piles. Pour "palette", `val` est le point
 * demandé, ou NULL. Une palette illisible rend -3, son motif dans `out`. */
int hc_palette_fenetre(Object *piles[], int npiles, const char *nom,
                       const char *quoi, const char *prop, const char *val,
                       char *out, int outlen);

/* --- pour l'hôte, sur une palette ouverte, par le numéro de sa fenêtre --- */
int  hc_palette_sous(int fenetre, int x, int y);     /* 1 à n, 0 : aucun */
/* L'image à montrer, l × h × 3 octets, surbrillance comprise ; `presse` est
 * le bouton sous le doigt, ou 0. Rend 0 si la fenêtre n'existe pas. */
int  hc_palette_image(int fenetre, int presse, unsigned char *rvb);
void hc_palette_clic(int fenetre, int bouton);       /* relâché dedans */
void hc_palette_bouge(int fenetre, int x, int y);    /* déplacée à la main */
void hc_palette_case(int fenetre);                   /* sa case de fermeture */

#endif
