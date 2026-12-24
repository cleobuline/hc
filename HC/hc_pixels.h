#ifndef hc_pixels_h
#define hc_pixels_h

/* ═══ LES TRANSFORMATIONS DU MENU PAINT, EN C PUR ═══════════════════════
 *
 * Invert, Darken, Lighten, Trace Edges, Flip, Rotate. Ce sont les articles
 * du menu Paint d'HyperCard qui ne font qu'une chose : relire des pixels et
 * en écrire d'autres.
 *
 * POURQUOI UN FICHIER À PART, ET INCLUS.
 *
 * graphics.m est de l'Objective-C : il importe AppKit, et rien de ce qui le
 * touche ne peut être compilé ni essayé ailleurs que sur un Mac. Or l'erreur
 * qui guette ici n'est pas une erreur d'interface — c'est un indice de
 * travers dans une rotation, un décalage d'une ligne dans un miroir. Ce sont
 * les bogues les plus faciles à écrire et les plus pénibles à voir.
 *
 * Le calcul est donc isolé dans du C99 qui ne connaît ni NSBitmapImageRep ni
 * NSPoint : rien qu'un tampon, son pas de ligne et son nombre de composantes.
 * graphics.m l'inclut et se contente de traduire. Les fonctions sont
 * `static` et le fichier n'a qu'un seul incluant réel ; un banc d'essai peut
 * l'inclure à son tour et vérifier chaque transformation sur des images de
 * quelques pixels, ce qu'aucun test à l'écran ne ferait aussi bien.
 *
 * LE MODÈLE DE PIXEL. Le calque est RVBA, transparent là où rien n'a été
 * peint. « Posé » veut donc dire alpha non nul, et c'est le seul test
 * d'encre : sur un calque en couleur, un pixel opaque est un pixel peint,
 * quelle que soit sa teinte.
 *
 * Le blanc du papier est ce qu'on voit à travers un pixel transparent. C'est
 * pourquoi Invert noircit ce qui est vide : inverser du blanc donne du noir,
 * et c'est bien ce que fait HyperCard sur une sélection vierge. */

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* Un pixel du tampon. */
#define HCP_PX(data, bpr, spp, x, y)  ((data) + (long)(y) * (bpr) + (long)(x) * (spp))

/* ═══ LE FOND : CE QUI N'EST PAS DE L'ENCRE ════════════════════════════
 *
 * Deux façons de ne pas porter d'encre : le VIDE — alpha nul —, et le FOND
 * OPAQUE, c'est-à-dire la couleur de fond posée franchement.
 *
 * LE SECOND CAS MANQUAIT, ET C'EST TOUT LE DÉFAUT DE TRACE EDGES.
 *
 * « posé » ne regardait que l'alpha. Sur un dessin noir posé sur du blanc
 * OPAQUE, tous les pixels sont donc « posés » : Trace Edges voyait un bloc
 * plein sans aucun bord, ne trouvait aucun contour, et vidait la sélection
 * entière. Sur du noir sur transparent, en revanche, il marchait — d'où un
 * symptôme qui dépendait de la façon dont l'image avait été faite.
 *
 * C'est le MÊME défaut que celui du crayon, corrigé la veille dans
 * paint_pixel_encre, et dont le jumeau est resté ici. Un chemin corrigé, son
 * jumeau oublié : la famille de tout le week-end, et cette fois de ma main.
 *
 * TOLÉRANCE ZÉRO sur la comparaison, comme le flot de remplissage et le
 * crayon : seul le fond EXACT compte pour du vide. Un blanc obtenu autrement
 * — un lavis, une trame éclaircie — reste de l'encre.
 *
 * L'appelant pose la couleur avant chaque transformation ; par défaut, blanc
 * et transparent, c'est-à-dire ce que faisait le code d'avant. */
static int           hcp_fond_opaque = 0;
static unsigned char hcp_fond_r = 255, hcp_fond_g = 255, hcp_fond_b = 255;

static void hcp_fond_pose(int opaque, unsigned char r, unsigned char g,
                          unsigned char b)
{
    hcp_fond_opaque = opaque;
    hcp_fond_r = r; hcp_fond_g = g; hcp_fond_b = b;
}

/* Ce pixel porte-t-il de l'ENCRE ? */
static int hcp_pose(const unsigned char *px, int spp)
{
    if (spp >= 4 && px[3] == 0) return 0;          /* rien du tout */
    if (px[0] == hcp_fond_r && px[1] == hcp_fond_g && px[2] == hcp_fond_b)
        return 0;                                   /* le fond n'est pas de l'encre */
    return 1;
}

static void hcp_encre(unsigned char *px, int spp)
{
    px[0] = 0; px[1] = 0; px[2] = 0;
    if (spp >= 4) px[3] = 255;
}

/* VIDER pour de bon : le résultat d'un calcul, pas un geste. */
static void hcp_vide(unsigned char *px, int spp)
{
    px[0] = 0; px[1] = 0; px[2] = 0;
    if (spp >= 4) px[3] = 0;
}

/* RETIRER L'ENCRE — ce que fait une transformation qui efface.
 *
 * Transparent, on retire et le calque du dessous réapparaît ; opaque, on
 * pose la couleur de fond, qui couvre. La même règle que le crayon et la
 * gomme, et elle est posée ici plutôt que recopiée chez chaque
 * transformation.
 *
 * hcp_vide subsiste pour le seul cas qui n'est PAS un geste : le résultat
 * d'un mélange dont l'opacité tombe à zéro. Là, le pixel n'a rien reçu ; il
 * n'a pas été effacé. */
static void hcp_retire(unsigned char *px, int spp)
{
    if (!hcp_fond_opaque) { hcp_vide(px, spp); return; }
    px[0] = hcp_fond_r; px[1] = hcp_fond_g; px[2] = hcp_fond_b;
    if (spp >= 4) px[3] = 255;
}

/* ═══ Composition d'une encre semi-opaque ═══════════════════════════════
 *
 * « set the paintColor to "255,0,0,128" » : du rouge à moitié transparent.
 *
 * HyperCard ne savait pas faire cela — il n'avait ni couleur ni canal alpha.
 * Le calque de HC, lui, est RVBA depuis toujours : il ne manquait qu'un
 * mélange, et le fait que la couleur d'encre porte son opacité.
 *
 * C'est la composition « source par-dessus » habituelle. Ce qui compte, et ce
 * qui la distingue d'une simple pose d'alpha, c'est que les passages
 * S'ACCUMULENT : repasser deux fois avec une encre à moitié opaque donne
 * trois quarts d'opacité, exactement comme un lavis. Poser l'alpha tel quel
 * donnerait toujours la moitié, et un pinceau qui ne charge jamais.
 *
 * Tout en entiers : le calcul se fait des millions de fois par tracé, et l'on
 * ne va pas convertir en flottant pour arrondir aussitôt. */
static void hcp_melange(unsigned char *px, int spp,
                        unsigned char r, unsigned char g, unsigned char b,
                        int sa)
{
    if (sa <= 0) return;                    /* rien à poser */
    if (sa >= 255 || spp < 4) {             /* opaque, ou sans canal alpha */
        px[0] = r; px[1] = g; px[2] = b;
        if (spp >= 4) px[3] = 255;
        return;
    }

    int da = px[3];
    int reste = da * (255 - sa) / 255;      /* ce que la destination garde */
    int oa = sa + reste;
    if (oa <= 0) { hcp_vide(px, spp); return; }

    px[0] = (unsigned char)((r * sa + px[0] * reste) / oa);
    px[1] = (unsigned char)((g * sa + px[1] * reste) / oa);
    px[2] = (unsigned char)((b * sa + px[2] * reste) / oa);
    px[3] = (unsigned char)oa;
}

/* Le point (x,y) est-il dans le polygone ? Lancer de rayon horizontal, comme
 * fill_freeform — même méthode, pour que le lasso délimite exactement la même
 * chose quel que soit l'outil qui s'en sert.
 *
 * Les sommets sont donnés à plat : px[2*i], px[2*i+1]. NSPoint ne franchit
 * pas cette frontière, c'est tout l'intérêt. */
static int hcp_dans_poly(const double *poly, int n, int x, int y)
{
    if (!poly || n < 3) return 1;              /* pas de lasso : tout compte */
    int dedans = 0;
    for (int i = 0, j = n - 1; i < n; j = i++) {
        double xi = poly[2*i], yi = poly[2*i+1];
        double xj = poly[2*j], yj = poly[2*j+1];
        if (((yi > y) != (yj > y)) &&
            (x < (xj - xi) * (y - yi) / (yj - yi) + xi))
            dedans = !dedans;
    }
    return dedans;
}

/* Ramener la zone dans l'image. Rend 0 s'il n'en reste rien. */
static int hcp_borne(int W, int H, int *x0, int *y0, int *x1, int *y1)
{
    if (*x0 > *x1) { int t = *x0; *x0 = *x1; *x1 = t; }
    if (*y0 > *y1) { int t = *y0; *y0 = *y1; *y1 = t; }
    if (*x0 < 0) *x0 = 0;
    if (*y0 < 0) *y0 = 0;
    if (*x1 > W - 1) *x1 = W - 1;
    if (*y1 > H - 1) *y1 = H - 1;
    return (*x1 >= *x0 && *y1 >= *y0);
}

/* ---- Invert : le blanc devient noir, et le vide aussi ---- */
static void hcp_invert(unsigned char *data, long bpr, int spp, int W, int H,
                       int x0, int y0, int x1, int y1,
                       const double *poly, int npoly)
{
    if (!data || !hcp_borne(W, H, &x0, &y0, &x1, &y1)) return;
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            if (!hcp_dans_poly(poly, npoly, x, y)) continue;
            unsigned char *px = HCP_PX(data, bpr, spp, x, y);
            if (!hcp_pose(px, spp)) { hcp_encre(px, spp); continue; }
            px[0] = 255 - px[0];
            px[1] = 255 - px[1];
            px[2] = 255 - px[2];
        }
}

/* ---- Darken / Lighten : le grain d'HyperCard ----
 *
 * Ce ne sont pas des filtres de luminosité : ils SÈMENT. Darken ajoute des
 * points d'encre au hasard, Lighten en retire. Repasser plusieurs fois
 * assombrit ou éclaircit progressivement, et c'est ce grain aléatoire qui
 * fait leur allure — un filtre régulier n'y ressemblerait pas du tout.
 *
 * Un pixel sur huit, ce qui demande huit passes pour couvrir une zone : la
 * même progression qu'à l'époque. */
static void hcp_darken(unsigned char *data, long bpr, int spp, int W, int H,
                       int x0, int y0, int x1, int y1,
                       const double *poly, int npoly)
{
    if (!data || !hcp_borne(W, H, &x0, &y0, &x1, &y1)) return;
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            if (rand() % 8) continue;
            if (!hcp_dans_poly(poly, npoly, x, y)) continue;
            hcp_encre(HCP_PX(data, bpr, spp, x, y), spp);
        }
}

static void hcp_lighten(unsigned char *data, long bpr, int spp, int W, int H,
                        int x0, int y0, int x1, int y1,
                        const double *poly, int npoly)
{
    if (!data || !hcp_borne(W, H, &x0, &y0, &x1, &y1)) return;
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            if (rand() % 8) continue;
            if (!hcp_dans_poly(poly, npoly, x, y)) continue;
            hcp_retire(HCP_PX(data, bpr, spp, x, y), spp);
        }
}

/* ---- Trace Edges : le contour, et rien d'autre ----
 *
 * Un pixel VIDE qui touche un pixel posé devient de l'encre ; tout ce qui
 * était posé s'efface. Il reste le liseré extérieur des formes — ce que fait
 * HyperCard, et la raison pour laquelle un trait fin passé à Trace Edges
 * devient deux traits.
 *
 * Deux passes obligatoires : décider d'après l'image d'ORIGINE. En un seul
 * parcours, les pixels déjà transformés serviraient de voisinage aux
 * suivants, et le contour s'épaissirait en avançant vers la droite. Le
 * voisinage est lu dans toute l'image, pas seulement dans la zone : une forme
 * qui déborde de la sélection garde un contour juste au bord. */
static void hcp_trace_edges(unsigned char *data, long bpr, int spp, int W, int H,
                            int x0, int y0, int x1, int y1,
                            const double *poly, int npoly)
{
    if (!data || !hcp_borne(W, H, &x0, &y0, &x1, &y1)) return;
    int w = x1 - x0 + 1, h = y1 - y0 + 1;
    unsigned char *neuf = calloc((size_t)w * h, 1);   /* 1 encre, 2 vide */
    if (!neuf) return;

    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            if (!hcp_dans_poly(poly, npoly, x, y)) continue;
            unsigned char *px = HCP_PX(data, bpr, spp, x, y);
            if (hcp_pose(px, spp)) { neuf[(size_t)(y-y0)*w + (x-x0)] = 2; continue; }

            int touche = 0;
            static const int dx[4] = { -1, 1, 0, 0 };
            static const int dy[4] = { 0, 0, -1, 1 };
            for (int k = 0; k < 4 && !touche; k++) {
                int vx = x + dx[k], vy = y + dy[k];
                if (vx < 0 || vy < 0 || vx >= W || vy >= H) continue;
                if (hcp_pose(HCP_PX(data, bpr, spp, vx, vy), spp)) touche = 1;
            }
            if (touche) neuf[(size_t)(y-y0)*w + (x-x0)] = 1;
        }

    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            unsigned char q = neuf[(size_t)(y-y0)*w + (x-x0)];
            if (q == 1) hcp_encre(HCP_PX(data, bpr, spp, x, y), spp);
            else if (q == 2) hcp_retire(HCP_PX(data, bpr, spp, x, y), spp);
        }
    free(neuf);
}

/* ---- Flip : miroir dans le rectangle ----
 *
 * Sur la boîte englobante, pas sur le polygone du lasso. Retourner une forme
 * quelconque « sur elle-même » n'a pas de sens géométrique, et HyperCard ne
 * le prétend pas non plus : il retourne le rectangle de la sélection.
 *
 * Échange sur place, sans tampon : une colonne (ou une ligne) contre son
 * symétrique, en s'arrêtant au milieu. */
static void hcp_flip(unsigned char *data, long bpr, int spp, int W, int H,
                     int x0, int y0, int x1, int y1, int horizontal)
{
    if (!data || !hcp_borne(W, H, &x0, &y0, &x1, &y1)) return;

    if (horizontal) {
        for (int y = y0; y <= y1; y++)
            for (int xa = x0, xb = x1; xa < xb; xa++, xb--) {
                unsigned char *pa = HCP_PX(data, bpr, spp, xa, y);
                unsigned char *pb = HCP_PX(data, bpr, spp, xb, y);
                for (int k = 0; k < spp; k++) {
                    unsigned char t = pa[k]; pa[k] = pb[k]; pb[k] = t;
                }
            }
        return;
    }
    for (int x = x0; x <= x1; x++)
        for (int ya = y0, yb = y1; ya < yb; ya++, yb--) {
            unsigned char *pa = HCP_PX(data, bpr, spp, x, ya);
            unsigned char *pb = HCP_PX(data, bpr, spp, x, yb);
            for (int k = 0; k < spp; k++) {
                unsigned char t = pa[k]; pa[k] = pb[k]; pb[k] = t;
            }
        }
}

/* ---- Rotate : un quart de tour, autour du centre ----
 *
 * `sens` vaut +1 pour la droite (sens des aiguilles), -1 pour la gauche.
 *
 * Une sélection qui n'est pas carrée change de forme : ses côtés
 * s'échangent. Le nouveau rectangle est donc centré au même endroit, mais
 * large de ce qui était haut. `nx0..ny1` le rendent à l'appelant, qui doit
 * déplacer la sélection en conséquence — sans quoi les fourmis entoureraient
 * une zone qui n'a plus rien à voir avec l'image.
 *
 * Le bloc d'origine est copié AVANT que quoi que ce soit ne bouge : ancien et
 * nouveau rectangles se recouvrent, et écrire dans le second en lisant le
 * premier donnerait une bouillie. */
static void hcp_rotate(unsigned char *data, long bpr, int spp, int W, int H,
                       int x0, int y0, int x1, int y1, int sens,
                       int *nx0, int *ny0, int *nx1, int *ny1)
{
    if (nx0) { *nx0 = x0; *ny0 = y0; *nx1 = x1; *ny1 = y1; }
    if (!data || !hcp_borne(W, H, &x0, &y0, &x1, &y1)) return;

    int w = x1 - x0 + 1, h = y1 - y0 + 1;
    unsigned char *src = malloc((size_t)w * h * spp);
    if (!src) return;
    for (int y = 0; y < h; y++)
        memcpy(src + (size_t)y * w * spp,
               HCP_PX(data, bpr, spp, x0, y0 + y), (size_t)w * spp);

    /* Le rectangle d'arrivée : côtés échangés, même centre. Les centres se
     * calculent en doubles de pixel pour que les tailles impaires ne se
     * décalent pas d'un demi-pixel à chaque rotation. */
    int cx2 = x0 + x1, cy2 = y0 + y1;          /* deux fois le centre */
    int nw = h, nh = w;
    int dx0 = (cx2 - (nw - 1)) / 2;
    int dy0 = (cy2 - (nh - 1)) / 2;

    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++)
            hcp_retire(HCP_PX(data, bpr, spp, x, y), spp);

    for (int dy = 0; dy < nh; dy++)
        for (int dx = 0; dx < nw; dx++) {
            /* D(dx,dy) vient de S(sx,sy).
             * Droite  : dx = h-1-sy, dy = sx   →  sx = dy,      sy = h-1-dx
             * Gauche  : dx = sy,     dy = w-1-sx →  sx = w-1-dy, sy = dx   */
            int sx = (sens >= 0) ? dy : (w - 1 - dy);
            int sy = (sens >= 0) ? (h - 1 - dx) : dx;
            if (sx < 0 || sy < 0 || sx >= w || sy >= h) continue;

            int gx = dx0 + dx, gy = dy0 + dy;
            if (gx < 0 || gy < 0 || gx >= W || gy >= H) continue;

            memcpy(HCP_PX(data, bpr, spp, gx, gy),
                   src + ((size_t)sy * w + sx) * spp, (size_t)spp);
        }
    free(src);

    if (nx0) { *nx0 = dx0; *ny0 = dy0; *nx1 = dx0 + nw - 1; *ny1 = dy0 + nh - 1; }
}

/* ---- Fill : la zone, remplie de la trame courante ----
 *
 * Le septième article, et le seul qui PEINT au lieu de transformer ce qui
 * est déjà là. Il tient quand même ici, pour la même raison que les six
 * autres : c'est du calcul par pixel, et un décalage d'une colonne dans la
 * trame ne se voit pas à l'œil sur un écran.
 *
 * La trame arrive en huit octets — une ligne par octet, bit de poids fort à
 * gauche —, pas en numéro : hc_pixels.h ne connaît pas le catalogue des
 * trames, qui vit dans graphics.m avec le reste de l'habillage. Les huit
 * octets sont tout ce dont le calcul a besoin.
 *
 * L'encre porte son opacité, comme partout ailleurs : `ia` < 255 donne un
 * lavis qui charge si l'on remplit deux fois. Le fond, lui, est franc — un
 * fond à demi transparent n'est pas un fond.
 *
 * `fond_transparent` laisse intact ce que la trame ne couvre pas, au lieu
 * d'y poser le fond. C'est le même réglage que pour les formes pleines, et
 * il doit s'y comporter pareil : remplir en trame 25 % par-dessus un dessin
 * doit le voiler, pas l'effacer. */
static void hcp_remplit(unsigned char *data, long bpr, int spp, int W, int H,
                        int x0, int y0, int x1, int y1,
                        const double *poly, int npoly,
                        const unsigned char motif[8],
                        unsigned char ir, unsigned char ig, unsigned char ib,
                        int ia,
                        unsigned char br, unsigned char bg, unsigned char bb,
                        int fond_transparent)
{
    if (!data || !motif) return;
    if (!hcp_borne(W, H, &x0, &y0, &x1, &y1)) return;

    for (int y = y0; y <= y1; y++) {
        unsigned char ligne = motif[y & 7];
        for (int x = x0; x <= x1; x++) {
            if (!hcp_dans_poly(poly, npoly, x, y)) continue;
            unsigned char *px = HCP_PX(data, bpr, spp, x, y);

            if ((ligne >> (7 - (x & 7))) & 1) {
                if (ia >= 255) {
                    px[0] = ir; px[1] = ig; px[2] = ib;
                    if (spp >= 4) px[3] = 255;
                } else {
                    hcp_melange(px, spp, ir, ig, ib, ia);
                }
            } else if (!fond_transparent) {
                px[0] = br; px[1] = bg; px[2] = bb;
                if (spp >= 4) px[3] = 255;
            }
        }
    }
}

/* ---- Flatten Colors : des APLATS d'une image en couleur ----
 *
 * Voulu par l'utilisatrice le 21 décembre, « à côté de Dither » : Dither
 * tramé en noir et blanc, ceci en aplats de couleur, façon affiche ou bande
 * dessinée. Une extension, décidée par elle ; HyperCard n'avait pas la
 * couleur.
 *
 * DEUX TEMPS.
 *
 * 1. LA PALETTE, par COUPE MÉDIANE : les pixels de la zone forment une boîte
 *    dans le cube RVB ; on coupe en deux, à la médiane, la boîte la plus
 *    étendue sur son axe le plus long, jusqu'à en avoir `n`. Chaque boîte
 *    donne sa couleur moyenne. Déterministe, sans hasard : la même image
 *    donne toujours les mêmes aplats.
 * 2. LE NETTOYAGE, voulu par elle : chaque pixel prend la couleur MAJORITAIRE
 *    de ses huit voisins et de lui-même, quand elle y est au moins cinq fois
 *    — deux passes. Les points isolés disparaissent, les bords francs
 *    restent.
 *
 * Le vide (alpha nul) n'est pas touché, et l'alpha d'un pixel ne change
 * pas : seule sa teinte devient celle de son aplat. Hors du lasso, rien. */
#define HCP_APLATS_MAX 64

typedef struct { long debut, fin; } HcpBoite;   /* des indices dans ordre[] */

/* Trier ordre[debut, fin) sur la composante c, par comptage : 256 valeurs. */
static void hcp_aplats_trie(long *ordre, long *tampon, const unsigned char *rvb,
                            long debut, long fin, int c)
{
    long compte[257];
    memset(compte, 0, sizeof compte);
    for (long i = debut; i < fin; i++) compte[rvb[ordre[i] * 3 + c] + 1]++;
    for (int v = 0; v < 256; v++) compte[v + 1] += compte[v];
    for (long i = debut; i < fin; i++) {
        long k = ordre[i];
        tampon[debut + compte[rvb[k * 3 + c]]++] = k;
    }
    memcpy(ordre + debut, tampon + debut, (size_t)(fin - debut) * sizeof *ordre);
}

/* L'axe le plus étendu d'une boîte, et son étendue. */
static int hcp_aplats_axe(const long *ordre, const unsigned char *rvb,
                          long debut, long fin, int *etendue)
{
    int lo[3] = { 255, 255, 255 }, hi[3] = { 0, 0, 0 };
    for (long i = debut; i < fin; i++)
        for (int c = 0; c < 3; c++) {
            int v = rvb[ordre[i] * 3 + c];
            if (v < lo[c]) lo[c] = v;
            if (v > hi[c]) hi[c] = v;
        }
    int axe = 0;
    for (int c = 1; c < 3; c++) if (hi[c] - lo[c] > hi[axe] - lo[axe]) axe = c;
    *etendue = hi[axe] - lo[axe];
    return axe;
}

static void hcp_aplats(unsigned char *data, long bpr, int spp, int W, int H,
                       int x0, int y0, int x1, int y1,
                       const double *poly, int npoly, int n)
{
    if (!data || spp < 3 || !hcp_borne(W, H, &x0, &y0, &x1, &y1)) return;
    if (n < 2) n = 2;
    if (n > HCP_APLATS_MAX) n = HCP_APLATS_MAX;
    int w = x1 - x0 + 1, h = y1 - y0 + 1;
    long N = (long)w * h;

    /* idx : le rang de l'aplat de chaque pixel de la zone, -1 hors jeu. */
    int *idx = malloc((size_t)N * sizeof *idx);
    int *idx2 = malloc((size_t)N * sizeof *idx2);
    unsigned char *rvb = malloc((size_t)N * 3);
    long *ordre = malloc((size_t)N * sizeof *ordre);
    long *tampon = malloc((size_t)N * sizeof *tampon);
    if (!idx || !idx2 || !rvb || !ordre || !tampon) goto fin;

    long m = 0;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            long k = (long)y * w + x;
            idx[k] = -1;
            const unsigned char *px = HCP_PX(data, bpr, spp, x0 + x, y0 + y);
            if (spp >= 4 && px[3] == 0) continue;               /* le vide */
            if (!hcp_dans_poly(poly, npoly, x0 + x, y0 + y)) continue;
            rvb[k * 3] = px[0]; rvb[k * 3 + 1] = px[1]; rvb[k * 3 + 2] = px[2];
            idx[k] = 0;
            ordre[m++] = k;
        }
    if (m == 0) goto fin;

    /* 1. La coupe médiane. */
    HcpBoite boites[HCP_APLATS_MAX];
    int nb = 1;
    boites[0].debut = 0; boites[0].fin = m;
    while (nb < n) {
        int choix = -1, axe_choix = 0, plus = 0;
        for (int b = 0; b < nb; b++) {
            if (boites[b].fin - boites[b].debut < 2) continue;
            int etendue = 0;
            int axe = hcp_aplats_axe(ordre, rvb, boites[b].debut, boites[b].fin, &etendue);
            if (etendue > plus) { plus = etendue; choix = b; axe_choix = axe; }
        }
        if (choix < 0) break;                  /* plus rien à couper */
        long d = boites[choix].debut, f = boites[choix].fin;
        hcp_aplats_trie(ordre, tampon, rvb, d, f, axe_choix);
        long milieu = d + (f - d) / 2;
        boites[nb].debut = milieu; boites[nb].fin = f;
        boites[choix].fin = milieu;
        nb++;
    }
    unsigned char pal[HCP_APLATS_MAX][3];
    for (int b = 0; b < nb; b++) {
        long somme[3] = { 0, 0, 0 }, c = boites[b].fin - boites[b].debut;
        for (long i = boites[b].debut; i < boites[b].fin; i++)
            for (int j = 0; j < 3; j++) somme[j] += rvb[ordre[i] * 3 + j];
        for (int j = 0; j < 3; j++) pal[b][j] = (unsigned char)((somme[j] + c / 2) / c);
    }

    /* Chaque pixel prend l'aplat le plus PROCHE, et non sa boîte : deux
     * pixels identiques coupés à la médiane tomberaient sinon dans deux
     * aplats. */
    for (long i = 0; i < m; i++) {
        long k = ordre[i];
        int meilleur = 0;
        long dmin = -1;
        for (int b = 0; b < nb; b++) {
            long dr = (long)rvb[k * 3] - pal[b][0], dg = (long)rvb[k * 3 + 1] - pal[b][1];
            long db = (long)rvb[k * 3 + 2] - pal[b][2];
            long dist = dr * dr + dg * dg + db * db;
            if (dmin < 0 || dist < dmin) { dmin = dist; meilleur = b; }
        }
        idx[k] = meilleur;
    }

    /* 2. Le nettoyage : la majorité du voisinage, cinq voix sur neuf. */
    for (int passe = 0; passe < 2; passe++) {
        memcpy(idx2, idx, (size_t)N * sizeof *idx);
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                long k = (long)y * w + x;
                if (idx[k] < 0) continue;
                int voix[HCP_APLATS_MAX];
                memset(voix, 0, sizeof(int) * (size_t)nb);
                for (int dy = -1; dy <= 1; dy++)
                    for (int dx = -1; dx <= 1; dx++) {
                        int xx = x + dx, yy = y + dy;
                        if (xx < 0 || yy < 0 || xx >= w || yy >= h) continue;
                        int v = idx[(long)yy * w + xx];
                        if (v >= 0) voix[v]++;
                    }
                int gagnant = idx[k];
                for (int b = 0; b < nb; b++) if (voix[b] > voix[gagnant]) gagnant = b;
                if (voix[gagnant] >= 5) idx2[k] = gagnant;
            }
        memcpy(idx, idx2, (size_t)N * sizeof *idx);
    }

    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            int v = idx[(long)y * w + x];
            if (v < 0) continue;
            unsigned char *px = HCP_PX(data, bpr, spp, x0 + x, y0 + y);
            px[0] = pal[v][0]; px[1] = pal[v][1]; px[2] = pal[v][2];
        }
fin:
    free(idx); free(idx2); free(rvb); free(ordre); free(tampon);
}

/* ---- La BROSSE LISSE, sous la coche Antialiasing ----
 *
 * Voulu par l'utilisatrice le 21 décembre, la dixième pièce étendue au
 * pinceau. Les brosses sont des dessins de 16 x 16 pixels (BRUSHES,
 * HCpalettes.m), qu'on ne peut pas lisser tels quels : agrandir un escalier
 * donne un escalier. Les RONDES et les OBLIQUES sont donc redessinées en
 * vraies formes — choix de l'utilisatrice ; les carrées, les barres, la
 * croix et le point suivent déjà la grille des pixels, rien à lisser :
 *
 *   rondes 4, 8, 12 (brosses 4, 5, 6)   un disque de diamètre 4, 8, 12,
 *                                        centré là où le tampon l'était ;
 *   obliques \ et / (brosses 9, 10)     un trait penché de (-7,-7) à (7,7),
 *                                        ou de (7,-7) à (-7,7), d'un rayon 1.
 *
 * La forme GLISSE de A à B : le pixel est couvert là où il est à moins du
 * rayon du parallélogramme balayé par le trait (pour un disque, le segment
 * AB). La part couverte se compte sur seize points par pixel, et l'encre se
 * pose UNE fois, à proportion — un pixel couvert à moitié reçoit la moitié
 * de l'opacité. Le motif décide, comme pour brush_stamp, entre l'encre et le
 * fond. Rend 0 pour une brosse qui n'a pas de forme lisse : l'appelant
 * tamponne alors comme avant. */
static int hcp_brosse_forme(int brosse, double *e0x, double *e0y,
                            double *e1x, double *e1y, double *r)
{
    *e0x = *e0y = *e1x = *e1y = 0;
    switch (brosse) {
    case 4: *r = 2; return 1;
    case 5: *r = 4; return 1;
    case 6: *r = 6; return 1;
    case 9:  *e0x = -7; *e0y = -7; *e1x = 7; *e1y = 7; *r = 1; return 1;
    case 10: *e0x = 7; *e0y = -7; *e1x = -7; *e1y = 7; *r = 1; return 1;
    default: return 0;
    }
}

static double hcp_dist_seg(double px, double py, double ax, double ay,
                           double bx, double by)
{
    double vx = bx - ax, vy = by - ay, l2 = vx * vx + vy * vy;
    double t = l2 > 0 ? ((px - ax) * vx + (py - ay) * vy) / l2 : 0;
    if (t < 0) t = 0;
    if (t > 1) t = 1;
    double dx = px - (ax + t * vx), dy = py - (ay + t * vy);
    return dx * dx + dy * dy;                    /* au carré */
}

/* La distance (au carré) d'un point au quadrilatère convexe q[8] ; 0 dedans. */
static double hcp_dist_quad(double px, double py, const double *q)
{
    int pos = 0, neg = 0;
    double d = -1;
    for (int i = 0; i < 4; i++) {
        int j = (i + 1) & 3;
        double c = (q[2*j] - q[2*i]) * (py - q[2*i+1]) - (q[2*j+1] - q[2*i+1]) * (px - q[2*i]);
        if (c > 0) pos++;
        else if (c < 0) neg++;
        double e = hcp_dist_seg(px, py, q[2*i], q[2*i+1], q[2*j], q[2*j+1]);
        if (d < 0 || e < d) d = e;
    }
    if ((pos == 0 || neg == 0) && pos + neg >= 3) return 0;   /* dedans */
    return d;
}

static int hcp_brosse_lisse(unsigned char *data, long bpr, int spp, int W, int H,
                            int ax, int ay, int bx, int by, int brosse,
                            const unsigned char *motif,
                            unsigned char ir, unsigned char ig, unsigned char ib, int ia,
                            unsigned char br, unsigned char bg, unsigned char bb,
                            int fond_transparent)
{
    double e0x, e0y, e1x, e1y, r;
    if (!data || !motif || !hcp_brosse_forme(brosse, &e0x, &e0y, &e1x, &e1y, &r)) return 0;
    double q[8] = { ax + e0x, ay + e0y, ax + e1x, ay + e1y,
                    bx + e1x, by + e1y, bx + e0x, by + e0y };
    double mnx = q[0], mxx = q[0], mny = q[1], mxy = q[1];
    for (int i = 1; i < 4; i++) {
        if (q[2*i] < mnx) mnx = q[2*i];
        if (q[2*i] > mxx) mxx = q[2*i];
        if (q[2*i+1] < mny) mny = q[2*i+1];
        if (q[2*i+1] > mxy) mxy = q[2*i+1];
    }
    int x0 = (int)(mnx - r) - 1, x1 = (int)(mxx + r) + 1;
    int y0 = (int)(mny - r) - 1, y1 = (int)(mxy + r) + 1;
    if (!hcp_borne(W, H, &x0, &y0, &x1, &y1)) return 1;
    double r2 = r * r;
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            int n = 0;
            for (int j = 0; j < 4; j++)
                for (int i = 0; i < 4; i++)
                    if (hcp_dist_quad(x + (i + 0.5) / 4, y + (j + 0.5) / 4, q) <= r2) n++;
            if (!n) continue;
            unsigned char *px = HCP_PX(data, bpr, spp, x, y);
            if ((motif[y & 7] >> (7 - (x & 7))) & 1)
                hcp_melange(px, spp, ir, ig, ib, ia * n / 16);
            else if (!fond_transparent)
                hcp_melange(px, spp, br, bg, bb, 255 * n / 16);
        }
    return 1;
}

/* ═══ LE CRAYON À LA TAILLE DE TRAIT ═══════════════════════════════════
 *
 * Décidé par l'utilisatrice le 23 décembre : à la main, le crayon suit la
 * taille de trait, 1, 2, 3… Celui d'HyperCard fait toujours un pixel (mesuré
 * par elle DANS HYPERCARD, Basilisk II, le même jour), et un SCRIPT garde
 * cette règle : aucune pile ne change.
 *
 * Il passait par un trait vectoriel aux bouts ronds, tiré à l'endroit exact
 * de la souris : la taille 2, à cheval sur les pixels, en couvrait trois
 * (docs/mesures/crayon.txt). Ici, un carré de `n` pixels de côté suit la
 * ligne de Bresenham. Le pixel de la souris en est le milieu, ou, quand n est
 * pair, celui du haut à gauche du milieu.
 *
 * CHAQUE PIXEL N'EST POSÉ QU'UNE FOIS PAR PAS : seuls partent ceux que le
 * carré d'avant ne couvrait pas, sinon une encre à moitié transparente se
 * chargerait à chaque pas. `suite` : le premier carré est déjà peint, par le
 * segment d'avant. */
typedef void (*HcpPose)(void *ctx, int x, int y);

static void hcp_crayon(int x0, int y0, int x1, int y1, int n, int suite,
                       HcpPose pose, void *ctx)
{
    if (n < 1) n = 1;
    int m = (n - 1) / 2;
    int dx = abs(x1 - x0), dy = abs(y1 - y0);
    int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, err = dx - dy;
    int px = x0, py = y0, avant = suite;      /* le carré d'avant, s'il compte */
    for (;;) {
        for (int j = 0; j < n; j++)
            for (int i = 0; i < n; i++) {
                int x = x0 - m + i, y = y0 - m + j;
                if (avant && x >= px - m && x < px - m + n
                          && y >= py - m && y < py - m + n) continue;
                pose(ctx, x, y);
            }
        if (x0 == x1 && y0 == y1) break;
        px = x0; py = y0; avant = 1;
        int e2 = 2 * err;
        if (e2 > -dy) { err -= dy; x0 += sx; }
        if (e2 <  dx) { err += dx; y0 += sy; }
    }
}

/* ═══ LA COURBE SOUPLE QUI PASSE PAR LES POINTS ════════════════════════
 *
 * « Smooth Polygon », la coche du menu Options, et « the polySmooth » : la
 * DOUZIÈME pièce, voulue par l'utilisatrice le 24 décembre (« si un user veut
 * dessiner un chameau avec des splines ce serait plus facile »). L'outil
 * polygone trace alors une courbe qui passe PAR chaque point cliqué.
 *
 * Catmull-Rom centripète : elle passe par chaque point, et ne fait ni boucle
 * ni pointe là où deux points sont proches. Rend une suite de points serrés
 * (trois pixels environ), que le polygone trace et remplit comme les siens. Le
 * même calcul que souple(), dans web/index.html.
 *
 * UN COIN : coin[i] vrai, un point cliqué avec Majuscule. La courbe y arrive et
 * en repart droit devant elle, sans rien savoir de l'autre côté.
 *
 * *ferme : en entrée, fermer ou non ; en sortie, vrai aussi quand le dernier
 * point retombe sur le premier (à moins de cinq pixels), et la couture ne se
 * voit pas. Un dernier point à moins de cinq pixels du précédent est celui
 * d'un double-clic : il s'ôte.
 *
 * Rend le nombre de points écrits dans sx, sy (max au plus ; le pas s'allonge
 * s'il le faut), ou 0 sans mémoire. Moins de trois points : rendus tels
 * quels. */
static void hcp_souple_mele(const double *u, const double *v, double x, double y,
                            double t, double *o)
{
    for (int j = 0; j < 2; j++)
        o[j] = (u[j] * (y - t) + v[j] * (t - x)) / (y - x);
}

static int hcp_souple(const double *px, const double *py, const unsigned char *coin,
                      int n, int *ferme, double *sx, double *sy, int max)
{
    if (n < 1 || max < 2) return 0;
    double (*q)[2] = malloc((size_t)n * sizeof *q);
    unsigned char *c = malloc((size_t)n);
    if (!q || !c) { free(q); free(c); return 0; }
    int m = 0;
    for (int i = 0; i < n; i++) {
        if (i && px[i] == px[i-1] && py[i] == py[i-1]) continue;
        q[m][0] = px[i]; q[m][1] = py[i]; c[m] = coin ? coin[i] : 0; m++;
    }
#define HCP_LOIN(a, b) hypot((a)[0] - (b)[0], (a)[1] - (b)[1])
    if (m > 2 && HCP_LOIN(q[m-1], q[m-2]) < 5) { m--; if (c[m]) c[m-1] = 1; }
    if (m > 3 && HCP_LOIN(q[0], q[m-1]) < 5)   { m--; if (c[m]) c[0] = 1; *ferme = 1; }
    /* Fermée, le côté du dernier au premier ne doit pas être nul : on y
     * diviserait par zéro. */
    while (*ferme && m > 1 && HCP_LOIN(q[0], q[m-1]) == 0) { m--; if (c[m]) c[0] = 1; }

    int k = 0;
    if (m < 3) {
        for (; k < m && k < max; k++) { sx[k] = q[k][0]; sy[k] = q[k][1]; }
        free(q); free(c);
        return k;
    }
    int seg = *ferme ? m : m - 1;
    double maille = 3;
    for (;;) {                               /* le pas qui tient dans max */
        long total = 1;
        for (int i = 0; i < seg; i++) {
            double p = ceil(HCP_LOIN(q[i], q[(i + 1) % m]) / maille);
            total += p < 4 ? 4 : p > 80 ? 80 : (long)p;
        }
        if (total <= max || maille > 1e6) break;
        maille *= 2;
    }
    sx[0] = q[0][0]; sy[0] = q[0][1]; k = 1;
    for (int i = 0; i < seg; i++) {
        const double *b = q[i], *d = q[(i + 1) % m];
        double a[2], e[2];
        for (int j = 0; j < 2; j++) {
            a[j] = (c[i] || (!*ferme && i == 0)) ? 2 * b[j] - d[j] : q[(i - 1 + m) % m][j];
            e[j] = (c[(i + 1) % m] || (!*ferme && i == m - 2)) ? 2 * d[j] - b[j]
                                                              : q[(i + 2) % m][j];
        }
        double t1 = sqrt(HCP_LOIN(a, b)), t2 = t1 + sqrt(HCP_LOIN(b, d)),
               t3 = t2 + sqrt(HCP_LOIN(d, e));
        double p = ceil(HCP_LOIN(b, d) / maille);
        int pas = p < 4 ? 4 : p > 80 ? 80 : (int)p;
        for (int s = 1; s <= pas && k < max; s++) {
            double t = t1 + (t2 - t1) * s / pas, A[2], B[2], C[2], D[2], E[2], o[2];
            hcp_souple_mele(a, b, 0, t1, t, A);
            hcp_souple_mele(b, d, t1, t2, t, B);
            hcp_souple_mele(d, e, t2, t3, t, C);
            hcp_souple_mele(A, B, 0, t2, t, D);
            hcp_souple_mele(B, C, t1, t3, t, E);
            hcp_souple_mele(D, E, t1, t2, t, o);
            sx[k] = o[0]; sy[k] = o[1]; k++;
        }
    }
#undef HCP_LOIN
    free(q); free(c);
    return k;
}

#endif /* hc_pixels_h */
