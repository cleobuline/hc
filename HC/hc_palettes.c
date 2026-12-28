/* hc_palettes.c — les palettes d'une pile HyperCard. Voir hc_palettes.h. */
#include "hc_palettes.h"
#include "hc_origine.h"          /* hc_origine_utf8 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static unsigned be16(const unsigned char *o) { return (unsigned)o[0] << 8 | o[1]; }
static int      se16(const unsigned char *o) { return (int)(short)be16(o); }

/* ═══ L'IMAGE ═════════════════════════════════════════════════════════════
 *
 * Une PICT est une suite d'ordres de QuickDraw. Celles d'une palette sont
 * une photographie : un seul ordre qui compte, « copie ces points ». On lit
 * celui-là, on saute les réglages sans effet sur lui, et l'on refuse le reste
 * EN LE DISANT : une image à moitié dessinée passerait pour juste.
 *
 * Inside Macintosh, « Imaging With QuickDraw », annexe A. Tout est borné :
 * c'est une entrée non fiable. */

typedef struct {
    const unsigned char *o;
    size_t n, i;
    int    faute;
} Lit;

static int reste(Lit *l, size_t k)
{
    if (l->faute || l->n - l->i < k) { l->faute = 1; return 0; }
    return 1;
}
static unsigned lit16(Lit *l)
{ unsigned v = 0; if (reste(l, 2)) { v = be16(l->o + l->i); l->i += 2; } return v; }
static unsigned lit8(Lit *l)
{ return reste(l, 1) ? l->o[l->i++] : 0; }
static void saute(Lit *l, size_t k) { if (reste(l, k)) l->i += k; }

/* PackBits. `mot` : l'unité est de deux octets (image de 16 bits par point).
 * Rend 0 si la ligne ne se déplie pas dans sa longueur. */
static int deplie(const unsigned char *s, size_t ns, unsigned char *d, size_t nd,
                  int mot)
{
    size_t u = mot ? 2 : 1, i = 0, k = 0;
    while (i < ns && k < nd) {
        unsigned c = s[i++];
        if (c == 128) continue;
        if (c < 128) {
            size_t q = (c + 1) * u;
            if (ns - i < q) return 0;
            for (size_t j = 0; j < q; j++) if (k < nd) d[k++] = s[i + j];
            i += q;
        } else {
            if (ns - i < u) return 0;
            for (unsigned r = 0; r < 257 - c; r++)
                for (size_t j = 0; j < u; j++) if (k < nd) d[k++] = s[i + j];
            i += u;
        }
    }
    return k == nd;
}

typedef struct { int h, g, b, d; } Boite;
static Boite lit_boite(Lit *l)
{
    Boite r;
    r.h = (short)lit16(l); r.g = (short)lit16(l);
    r.b = (short)lit16(l); r.d = (short)lit16(l);
    return r;
}
static int boite_bonne(Boite r)
{
    return r.b > r.h && r.d > r.g && r.b - r.h <= HC_PALETTE_COTE_MAX &&
           r.d - r.g <= HC_PALETTE_COTE_MAX;
}

/* Un ordre de copie : 0x90, 0x91, 0x98, 0x99, 0x9A, 0x9B. */
static const char *copie_points(Lit *l, unsigned op, Boite cadre, unsigned char *rvb)
{
    int direct = op == 0x9a || op == 0x9b;
    if (direct) saute(l, 4);                          /* baseAddr */
    unsigned rb = lit16(l);
    int pixmap = (rb & 0x8000) != 0;
    size_t ligne = rb & 0x3fff;
    Boite bornes = lit_boite(l);
    int bits = 1, compresse = 0, composants = 1;
    unsigned char table[256][3];
    memset(table, 0, sizeof table);
    memset(table[0], 255, 3);                         /* bitmap : 0 blanc, 1 noir */
    if (direct && !pixmap) return "its picture is damaged";
    if (pixmap) {
        saute(l, 2);                                  /* version */
        compresse = (int)lit16(l);
        saute(l, 4 + 8 + 2);                          /* taille, résolutions, type */
        bits = (int)lit16(l);
        composants = (int)lit16(l);
        saute(l, 2 + 4 + 4 + 4);
    }
    if (l->faute || !boite_bonne(bornes)) return "its picture is damaged";
    int L = bornes.d - bornes.g, H = bornes.b - bornes.h;
    if (pixmap && !direct) {
        saute(l, 4);
        unsigned drapeaux = lit16(l), n = lit16(l);
        if (n > 255) return "its picture is damaged";
        for (unsigned k = 0; k <= n; k++) {
            unsigned v = lit16(l), c[3];
            for (int j = 0; j < 3; j++) c[j] = lit16(l);
            unsigned q = (drapeaux & 0x8000) ? k : (v & 255);
            for (int j = 0; j < 3; j++) table[q][j] = (unsigned char)(c[j] >> 8);
        }
        if (bits != 1 && bits != 2 && bits != 4 && bits != 8)
            return "its picture is damaged";
    } else if (direct) {
        if (bits != 16 && bits != 32) return "its picture is of an unknown kind";
        if (bits == 32 && composants != 3 && composants != 4)
            return "its picture is of an unknown kind";
        if (compresse > 4 || compresse == 2) return "its picture is of an unknown kind";
    }
    size_t utile = bits == 32 && compresse == 4 ? (size_t)L * (size_t)composants
                 : bits == 32                   ? (size_t)L * 4
                 : ((size_t)L * (size_t)bits + 7) / 8;
    /* La ligne d'un pixmap de 32 bits compte quatre octets par point ; pliée
     * par composants, elle n'en porte que trois. */
    size_t large = bits == 32 && compresse == 4 ? utile : ligne;
    if (large < utile || ligne == 0) return "its picture is damaged";

    Boite de = lit_boite(l), vers = lit_boite(l);
    saute(l, 2);                                      /* mode de transfert */
    if (op & 1) {                                     /* un masque : ignoré */
        unsigned k = lit16(l);
        if (k < 2) return "its picture is damaged";
        saute(l, k - 2);
    }
    if (l->faute || !boite_bonne(de) || !boite_bonne(vers))
        return "its picture is damaged";

    unsigned char *pts = malloc(large ? large : 1);
    if (!pts) return "out of memory";
    int cl = cadre.d - cadre.g, ch = cadre.b - cadre.h;
    int dl = de.d - de.g, dh = de.b - de.h, vl = vers.d - vers.g, vh = vers.b - vers.h;
    int plie = ligne >= 8 && compresse != 1 && !(op == 0x90 || op == 0x91);
    for (int y = 0; y < H; y++) {
        if (plie) {
            size_t k = ligne > 250 ? lit16(l) : lit8(l);
            if (!reste(l, k)) { free(pts); return "its picture stops short"; }
            int ok = deplie(l->o + l->i, k, pts, large, bits == 16);
            l->i += k;
            if (!ok) { free(pts); return "its picture is damaged"; }
        } else {
            if (!reste(l, ligne)) { free(pts); return "its picture stops short"; }
            memcpy(pts, l->o + l->i, large);
            l->i += ligne;
        }
        /* La ligne y de l'image sert toutes les lignes de l'arrivée dont le
         * point tombe sur elle : le plus proche voisin, comme CopyBits. */
        int sy = bornes.h + y;
        if (sy < de.h || sy >= de.b) continue;
        int y0 = (sy - de.h) * vh / dh, y1 = (sy - de.h + 1) * vh / dh;
        for (int ty = y0; ty < y1; ty++) {
            int py = vers.h + ty - cadre.h;
            if (py < 0 || py >= ch) continue;
            for (int tx = 0; tx < vl; tx++) {
                int px = vers.g + tx - cadre.g;
                if (px < 0 || px >= cl) continue;
                int sx = de.g + tx * dl / vl - bornes.g;
                if (sx < 0 || sx >= L) continue;
                unsigned char *q = rvb + ((size_t)py * (size_t)cl + (size_t)px) * 3;
                if (bits <= 8) {
                    int dec = 8 - bits - (sx * bits) % 8;
                    unsigned v = (pts[sx * bits / 8] >> dec) & ((1u << bits) - 1);
                    memcpy(q, table[v], 3);
                } else if (bits == 16) {
                    unsigned v = be16(pts + sx * 2);
                    for (int j = 0; j < 3; j++) {
                        unsigned c = (v >> (10 - 5 * j)) & 31;
                        q[j] = (unsigned char)(c << 3 | c >> 2);
                    }
                } else if (compresse == 4) {
                    for (int j = 0; j < 3; j++)
                        q[j] = pts[(size_t)(composants - 3 + j) * (size_t)L + (size_t)sx];
                } else memcpy(q, pts + sx * 4 + 1, 3);
            }
        }
    }
    free(pts);
    return NULL;
}

int hc_pict_lit(const unsigned char *o, size_t n, int *pl, int *ph,
                unsigned char **sortie, char *pourquoi, size_t np)
{
    *sortie = NULL;
    const char *mot = "its picture is damaged";
    unsigned char *rvb = NULL;
    Lit l = { o, n, 2, 0 };
    if (!o || n < 12) { mot = "its picture is missing"; goto refus; }
    Boite cadre = lit_boite(&l);
    if (!boite_bonne(cadre)) { mot = "its picture is empty, or too large"; goto refus; }
    size_t taille = (size_t)(cadre.d - cadre.g) * (size_t)(cadre.b - cadre.h) * 3;
    rvb = malloc(taille);
    if (!rvb) { mot = "out of memory"; goto refus; }
    memset(rvb, 255, taille);

    int v2 = 0, copies = 0;
    if (n >= 14 && be16(o + 10) == 0x0011 && be16(o + 12) == 0x02ff) { v2 = 1; l.i = 14; }
    else if (o[10] == 0x11 && o[11] == 0x01) l.i = 12;
    else goto refus;

    for (;;) {
        if (v2 && (l.i & 1)) l.i++;
        unsigned op = v2 ? lit16(&l) : lit8(&l);
        if (l.faute) { mot = "its picture stops short"; goto refus; }
        if (op == 0xff) break;
        switch (op) {
        case 0x00: case 0x1c: case 0x1e: case 0x17: case 0x18: case 0x19: break;
        case 0x01: { unsigned k = lit16(&l); if (k < 2) goto refus; saute(&l, k - 2); break; }
        case 0x04: saute(&l, 1); break;
        case 0x03: case 0x05: case 0x08: case 0x0d: case 0x15: case 0x16: case 0xa0:
                   saute(&l, 2); break;
        case 0x06: case 0x07: case 0x0b: case 0x0c: case 0x0e: case 0x0f: saute(&l, 4); break;
        case 0x02: case 0x09: case 0x0a: case 0x10: saute(&l, 8); break;
        case 0x1a: case 0x1b: case 0x1d: case 0x1f: saute(&l, 6); break;
        case 0xa1: { lit16(&l); unsigned k = lit16(&l); saute(&l, k); break; }
        case 0x90: case 0x91: case 0x98: case 0x99: case 0x9a: case 0x9b: {
            const char *f = copie_points(&l, op, cadre, rvb);
            if (f) { mot = f; goto refus; }
            copies++;
            break;
        }
        case 0x0c00: if (!v2) goto refus; saute(&l, 24); break;
        default: mot = "its picture draws shapes, which HC does not read"; goto refus;
        }
        if (l.faute) { mot = "its picture stops short"; goto refus; }
        if (copies > 64) goto refus;
    }
    if (!copies) { mot = "its picture holds no image"; goto refus; }
    *pl = cadre.d - cadre.g;
    *ph = cadre.b - cadre.h;
    *sortie = rvb;
    return 0;
refus:
    free(rvb);
    if (pourquoi && np) snprintf(pourquoi, np, "%s", mot);
    return -1;
}

/* ═══ LA PALETTE ══════════════════════════════════════════════════════════ */

static void oublie_lecture(HcPalette *p)
{
    for (int i = 0; p->boutons && i < p->nboutons; i++) free(p->boutons[i].script);
    free(p->boutons);
    free(p->rvb);
    p->boutons = NULL;
    p->rvb = NULL;
    p->nboutons = 0;
    p->lue = 0;
}

static int lis(HcPalette *p)
{
    if (p->lue) return p->lue;
    p->lue = -1;
#define NON(m) do { snprintf(p->pourquoi, sizeof p->pourquoi, "%s", m); return -1; } while (0)
    const unsigned char *o = p->plte;
    size_t n = p->nplte;
    if (!o || n < 24) NON("it is damaged");
    if (be16(o) != 0) NON("it is of an unknown version");
    p->wdef = se16(o + 2);
    p->type = se16(o + 4);
    p->mode = se16(o + 6);
    int dv = se16(o + 10), dh = se16(o + 12);
    unsigned nb = be16(o + 22);
    if (nb > HC_PALETTE_BOUTONS_MAX) NON("it is damaged");
    if (hc_pict_lit(p->pict, p->npict, &p->l, &p->haut, &p->rvb,
                    p->pourquoi, sizeof p->pourquoi) < 0) return -1;
    p->boutons = calloc(nb ? nb : 1, sizeof *p->boutons);
    if (!p->boutons) { oublie_lecture(p); p->lue = -1; NON("out of memory"); }
    size_t i = 24;
    for (unsigned k = 0; k < nb; k++) {
        if (n - i < 11 || n - i - 11 < o[i + 10]) {
            oublie_lecture(p); p->lue = -1; NON("it is damaged");
        }
        HcPaletteBouton *b = &p->boutons[k];
        b->h = se16(o + i) - dv;     b->g = se16(o + i + 2) - dh;
        b->b = se16(o + i + 4) - dv; b->d = se16(o + i + 6) - dh;
        size_t ls = o[i + 10];
        b->script = hc_origine_utf8(o + i + 11, ls);
        p->nboutons++;
        if (!b->script) { oublie_lecture(p); p->lue = -1; NON("out of memory"); }
        for (char *s = b->script; *s; s++) if (*s == '\r') *s = '\n';
        i += 11 + ls;
        if (i & 1) i++;
        if (i > n) i = n;
    }
#undef NON
    return p->lue = 1;
}

/* --- la pile --- */

static HcPalette *cherche(Object *pile, const char *nom)
{
    for (int i = 0; pile && i < pile->npalettes; i++)
        if (!strcasecmp(pile->palettes[i]->nom, nom)) return pile->palettes[i];
    return NULL;
}

static void ferme(HcPalette *p)
{
    if (!p->ouverte) return;
    p->ouverte = p->montree = 0;
    const HcHost *h = hc_host();
    if (h && h->pal_ferme) h->pal_ferme(p->fenetre);
}

static void raye(HcPalette *p);

static void libere(HcPalette *p)
{
    ferme(p);
    raye(p);
    oublie_lecture(p);
    free(p->nom);
    free(p->plte);
    free(p->pict);
    free(p);
}

int hc_palette_pose(Object *pile, const char *nom, int id,
                    const unsigned char *plte, size_t nplte,
                    const unsigned char *pict, size_t npict)
{
    if (!pile || pile->type != OBJ_STACK || !nom || !plte || !nplte ||
        nplte > HC_PALETTE_OCTETS_MAX || npict > HC_PALETTE_OCTETS_MAX) return -1;
    HcPalette *p = calloc(1, sizeof *p);
    if (!p) return -1;
    p->id = id;
    p->nom = strdup(nom);
    p->plte = malloc(nplte);
    p->pict = malloc(npict ? npict : 1);
    if (!p->nom || !p->plte || !p->pict) { libere(p); return -1; }
    memcpy(p->plte, plte, nplte);
    if (npict) memcpy(p->pict, pict, npict);
    p->nplte = nplte;
    p->npict = npict;
    for (int i = 0; i < pile->npalettes; i++)
        if (!strcasecmp(pile->palettes[i]->nom, nom)) {
            libere(pile->palettes[i]);
            pile->palettes[i] = p;
            return 0;
        }
    struct HcPalette **v = realloc(pile->palettes,
                                   (size_t)(pile->npalettes + 1) * sizeof *v);
    if (!v) { libere(p); return -1; }
    pile->palettes = v;
    v[pile->npalettes++] = p;
    return 0;
}

int hc_palettes_nombre(const Object *pile) { return pile ? pile->npalettes : 0; }

const HcPalette *hc_palette_de(const Object *pile, int i)
{
    return pile && i >= 0 && i < pile->npalettes ? pile->palettes[i] : NULL;
}

/* LES PALETTES OUVERTES, pour que l'hôte les nomme par un numéro. Un tableau
 * à part, et non un parcours des piles : celle qui l'a ouverte peut ne plus
 * être celle de devant. */
enum { OUVERTES_MAX = 16 };
static HcPalette *g_ouvertes[OUVERTES_MAX];
static int        g_numero = 7000;       /* loin des numéros de macOS */

static HcPalette *par_fenetre(int f)
{
    for (int i = 0; i < OUVERTES_MAX; i++)
        if (g_ouvertes[i] && g_ouvertes[i]->fenetre == f && g_ouvertes[i]->ouverte)
            return g_ouvertes[i];
    return NULL;
}

static void raye(HcPalette *p)
{
    for (int i = 0; i < OUVERTES_MAX; i++) if (g_ouvertes[i] == p) g_ouvertes[i] = NULL;
}

void hc_palettes_libere(Object *pile)
{
    if (!pile) return;
    for (int i = 0; i < pile->npalettes; i++) libere(pile->palettes[i]);
    free(pile->palettes);
    pile->palettes = NULL;
    pile->npalettes = 0;
}

static void redessine(HcPalette *p)
{
    const HcHost *h = hc_host();
    if (p->ouverte && h && h->pal_redessine) h->pal_redessine(p->fenetre);
}

static void place(HcPalette *p)
{
    const HcHost *h = hc_host();
    if (p->ouverte && h && h->pal_montre)
        h->pal_montre(p->fenetre, p->nom, (p->wdef >> 1) & 1, p->x, p->y,
                      p->l, p->haut, p->montree);
}

/* « the hilitedButton » : 0 si aucun, et toujours -1 quand la surbrillance ne
 * dure que le temps du clic (Jeanne DeVoto). */
static int hilite_dit(const HcPalette *p) { return p->type < 0 ? -1 : p->hilite; }

static int lit(HcPalette *p, const char *prop, char *out, int outlen)
{
    if (!prop || !out || outlen <= 0) return -1;
    size_t n = (size_t)outlen;
    int g = p->x, h = p->y, d = p->x + p->l, b = p->y + p->haut;
#define EST(x) (!strcasecmp(prop, x))
    if (EST("name"))               snprintf(out, n, "%s", p->nom);
    else if (EST("id"))            snprintf(out, n, "%d", p->fenetre);
    else if (EST("buttonCount"))   snprintf(out, n, "%d", p->nboutons);
    else if (EST("hilitedButton")) snprintf(out, n, "%d", hilite_dit(p));
    else if (EST("visible"))       snprintf(out, n, "%s", p->montree ? "true" : "false");
    else if (EST("commands")) {
        size_t k = 0;
        out[0] = '\0';
        for (int i = 0; i < p->nboutons && k < n; i++)
            k += (size_t)snprintf(out + k, n - k, "%s%s", i ? "\n" : "", p->boutons[i].script);
    }
    else if (EST("loc") || EST("location") || EST("topLeft")) snprintf(out, n, "%d,%d", g, h);
    else if (EST("bottomRight") || EST("botRight")) snprintf(out, n, "%d,%d", d, b);
    else if (EST("rect") || EST("rectangle")) snprintf(out, n, "%d,%d,%d,%d", g, h, d, b);
    else if (EST("left"))   snprintf(out, n, "%d", g);
    else if (EST("top"))    snprintf(out, n, "%d", h);
    else if (EST("right"))  snprintf(out, n, "%d", d);
    else if (EST("bottom")) snprintf(out, n, "%d", b);
    else if (EST("width"))  snprintf(out, n, "%d", p->l);
    else if (EST("height")) snprintf(out, n, "%d", p->haut);
    else return -1;
    return 1;
}

static int pose(HcPalette *p, const char *prop, const char *val)
{
    if (!prop) return -1;
    if (!val) val = "";
    int g, h, v = atoi(val);
    if (EST("hilitedButton")) {
        p->hilite = v >= 0 && v <= p->nboutons ? v : 0;
        redessine(p);
        return 1;
    }
    if (EST("visible")) { p->montree = !strcasecmp(val, "true"); place(p); return 1; }
    if (EST("loc") || EST("location") || EST("topLeft")) {
        if (sscanf(val, "%d , %d", &g, &h) != 2) return -1;
        p->x = g; p->y = h;
    }
    else if (EST("left"))   p->x = v;
    else if (EST("top"))    p->y = v;
    else if (EST("right"))  p->x = v - p->l;
    else if (EST("bottom")) p->y = v - p->haut;
    else return -1;
    place(p);
    return 1;
#undef EST
}

static int ouvre(HcPalette *p, const char *point, char *out, int outlen)
{
    const HcHost *h = hc_host();
    if (!h || !h->pal_montre) return -2;
    if (lis(p) < 0) {
        if (out && outlen > 0) snprintf(out, (size_t)outlen, "%s", p->pourquoi);
        return -3;
    }
    /* Compté depuis le coin de la CARTE ; sans point, 10,20. Une palette déjà
     * ouverte ne bouge que si l'on en donne un. HyperCard en ouvrait une
     * SECONDE du même nom (Jeanne DeVoto) : non servi. */
    int px = 10, py = 20;
    int donne = point && sscanf(point, "%d , %d", &px, &py) == 2;
    if (!p->ouverte) {
        int k = 0;
        while (k < OUVERTES_MAX && g_ouvertes[k] && g_ouvertes[k]->ouverte) k++;
        if (k == OUVERTES_MAX) {
            if (out && outlen > 0) snprintf(out, (size_t)outlen, "too many palettes are open");
            return -3;
        }
        g_ouvertes[k] = p;
        p->fenetre = ++g_numero;
        p->hilite = p->type > 0 && p->type <= p->nboutons ? p->type : 0;
        donne = 1;
    }
    if (donne) {
        int cg = 0, ch = 0;
        const char *coin = h->global_get ? h->global_get("card window topLeft") : NULL;
        if (!coin || sscanf(coin, "%d , %d", &cg, &ch) != 2) cg = ch = 0;
        p->x = cg + px;
        p->y = ch + py;
    }
    p->ouverte = p->montree = 1;
    place(p);
    if (out && outlen > 0) snprintf(out, (size_t)outlen, "%d", p->fenetre);
    return 1;
}

int hc_palette_fenetre(Object *piles[], int npiles, const char *nom,
                       const char *quoi, const char *prop, const char *val,
                       char *out, int outlen)
{
    if (!nom || !quoi) return -2;
    HcPalette *p = NULL;
    for (int i = 0; i < OUVERTES_MAX && !p; i++)
        if (g_ouvertes[i] && g_ouvertes[i]->ouverte && !strcasecmp(g_ouvertes[i]->nom, nom))
            p = g_ouvertes[i];
    if (!strcmp(quoi, "palette")) {
        for (int i = 0; i < npiles && !p; i++) p = cherche(piles[i], nom);
        return p ? ouvre(p, val, out, outlen) : -2;
    }
    if (!p) return -2;                     /* fermée : la fenêtre n'existe pas */
    if (!strcmp(quoi, "existe")) return 1;
    if (!strcmp(quoi, "montre")) return pose(p, "visible", "true");
    if (!strcmp(quoi, "cache"))  return pose(p, "visible", "false");
    if (!strcmp(quoi, "ferme")) {
        int f = p->fenetre;
        ferme(p);
        raye(p);
        if (out && outlen > 0) snprintf(out, (size_t)outlen, "palette %d", f);
        return 1;
    }
    if (!strcmp(quoi, "lit"))  return lit(p, prop, out, outlen);
    if (!strcmp(quoi, "pose")) return pose(p, prop, val);
    return -1;
}

/* ═══ POUR L'HÔTE ═════════════════════════════════════════════════════════ */

int hc_palette_sous(int f, int x, int y)
{
    HcPalette *p = par_fenetre(f);
    for (int i = 0; p && i < p->nboutons; i++) {
        const HcPaletteBouton *b = &p->boutons[i];
        if (x >= b->g && x < b->d && y >= b->h && y < b->b) return i + 1;
    }
    return 0;
}

/* Mode 0 : le bouton s'inverse. Mode 1 : son bord seul. NON MESURÉ :
 * l'épaisseur de ce bord (deux points ici), et la couleur exacte d'une
 * inversion, que HyperCard faisait dans la palette du système. */
static void inverse(const HcPalette *p, int k, unsigned char *rvb)
{
    if (k < 1 || k > p->nboutons) return;
    const HcPaletteBouton *b = &p->boutons[k - 1];
    for (int y = b->h; y < b->b; y++)
        for (int x = b->g; x < b->d; x++) {
            if (x < 0 || y < 0 || x >= p->l || y >= p->haut) continue;
            if (p->mode == 1 && x >= b->g + 2 && x < b->d - 2 &&
                y >= b->h + 2 && y < b->b - 2) continue;
            unsigned char *q = rvb + ((size_t)y * (size_t)p->l + (size_t)x) * 3;
            for (int j = 0; j < 3; j++) q[j] = (unsigned char)(255 - q[j]);
        }
}

int hc_palette_image(int f, int presse, unsigned char *rvb)
{
    HcPalette *p = par_fenetre(f);
    if (!p || !rvb) return 0;
    memcpy(rvb, p->rvb, (size_t)p->l * (size_t)p->haut * 3);
    if (p->type >= 0 && p->hilite != presse) inverse(p, p->hilite, rvb);
    inverse(p, presse, rvb);
    return 1;
}

void hc_palette_clic(int f, int bouton)
{
    HcPalette *p = par_fenetre(f);
    if (!p || bouton < 1 || bouton > p->nboutons) return;
    if (p->type >= 0) p->hilite = bouton;
    redessine(p);
    /* Le script peut fermer la palette, et même la pile : on le recopie. */
    char *s = strdup(p->boutons[bouton - 1].script);
    if (!s) return;
    if (s[strspn(s, " \t\n")]) hc_do(s);
    free(s);
}

void hc_palette_bouge(int f, int x, int y)
{
    HcPalette *p = par_fenetre(f);
    if (p) { p->x = x; p->y = y; }
}

void hc_palette_case(int f)
{
    HcPalette *p = par_fenetre(f);
    if (!p) return;
    char nom[256];
    snprintf(nom, sizeof nom, "%s", p->nom);
    ferme(p);
    raye(p);
    hc_palette_fermee(nom, f);
}
