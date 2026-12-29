/* piles.c — LES PILES DU SITE HC-WEB que HC fabrique lui-même.
 *
 *     piles Home.stack Dessins.stack dessin1.ht dessin2.ht …
 *
 * La Home : une carte, et un bouton à icône par pile du site — Pendu,
 * Tetris, Arka-prout, Dessins, et MAC•CAM —, dont le script fait « go to
 * stack ». La pile MAC•CAM n'est pas fabriquée ici : c'est celle de
 * l'utilisatrice, posée par elle sur son serveur, qui n'entre jamais dans le
 * dépôt (CLAUDE.md) ; la Home y mène, voulu par elle le 5 décembre. Les
 * icônes sont dessinées ici, en couleur, dans la table d'icônes de la pile
 * (hc_icons.c), comme l'éditeur d'icônes de HC les range.
 *
 * Dessins : une carte par script de dessin (outils/apercu/exemples), avec un
 * bouton « Draw » qui le lance, de quoi passer d'une carte à l'autre, et
 * revenir à la Home.
 *
 * Décidé par l'utilisatrice le 4 décembre (« on attaque 1 et 2 ») : la
 * peinture par script et la Home avec ses icônes. construit.sh le compile
 * avec Emscripten et le fait tourner sous Node : le même noyau que la page,
 * et rien à installer de plus. */
#include "hc_core.h"
#include "hc_file.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void ligne(HcLineKind k, int d, const char *t)
{
    (void)d;
    if (k == HC_ERR) fprintf(stderr, "[ERR] %s\n", t);
}

static char *lis(const char *chemin)
{
    FILE *f = fopen(chemin, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *s = n >= 0 ? malloc((size_t)n + 1) : NULL;
    if (s && fread(s, 1, (size_t)n, f) != (size_t)n) { free(s); s = NULL; }
    if (s) s[n] = 0;
    fclose(f);
    return s;
}

static Object *bouton(Object *c, const char *nom, const char *style,
                      int x, int y, int w, int h, const char *script)
{
    Object *b = hc_new_button(c, nom);
    b->x = x; b->y = y; b->w = w; b->h = h;
    b->showname = 1;
    free(b->style);
    b->style = strdup(style);
    hc_set_script(b, script);
    return b;
}

static Object *champ(Object *c, const char *nom, int x, int y, int w, int h,
                     int taille, int style, int align, const char *texte)
{
    Object *f = hc_new_field(c, nom);
    f->x = x; f->y = y; f->w = w; f->h = h;
    f->textsize = taille;
    f->textstyle = style;
    f->text_align = align;
    free(f->style);
    f->style = strdup("transparent");
    hc_set_field_text(f, texte);
    return f;
}

/* ---- un petit pinceau pour les icônes, 32 × 32 ---- */
static struct StackIcon *ic;

static int encre(int rvb)
{
    return hc_icon_palette_index(ic, (unsigned char)(rvb >> 16),
                                 (unsigned char)(rvb >> 8), (unsigned char)rvb);
}
static void pixel(int x, int y, int rvb) { hc_icon_pixel_pose(ic, x, y, encre(rvb)); }
static void pave(int x0, int y0, int x1, int y1, int rvb)
{
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) pixel(x, y, rvb);
}
/* Un carré de Tetris : la couleur, un liseré sombre. */
static void case_tetris(int x, int y, int rvb)
{
    pave(x, y, x + 6, y + 6, 0x202020);
    pave(x + 1, y + 1, x + 5, y + 5, rvb);
}
static void disque(int cx, int cy, int r, int rvb)
{
    for (int y = cy - r; y <= cy + r; y++)
        for (int x = cx - r; x <= cx + r; x++)
            if ((x - cx) * (x - cx) + (y - cy) * (y - cy) <= r * r) pixel(x, y, rvb);
}
static void segment(int x0, int y0, int x1, int y1, int rvb)
{
    int dx = abs(x1 - x0), dy = -abs(y1 - y0);
    int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, e = dx + dy;
    for (;;) {
        pixel(x0, y0, rvb);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * e;
        if (e2 >= dy) { e += dy; x0 += sx; }
        if (e2 <= dx) { e += dx; y0 += sy; }
    }
}

/* Un caractère en points, grossi de `k` : les X sont peints. */
static const char *const QUESTION[] = {
    ".XXXXX.", "XX...XX", ".....XX", "....XX.", "...XX..", "...XX..", ".......", "...XX..", NULL,
};
static void glyphe(int x0, int y0, const char *const *g, int k, int rvb)
{
    for (int r = 0; g[r]; r++)
        for (int c = 0; g[r][c]; c++)
            if (g[r][c] == 'X') pave(x0 + c * k, y0 + r * k, x0 + c * k + k - 1, y0 + r * k + k - 1, rvb);
}
/* Un cercle d'un point d'épaisseur. */
static void anneau(int cx, int cy, int r, int rvb)
{
    for (int y = cy - r - 1; y <= cy + r + 1; y++)
        for (int x = cx - r - 1; x <= cx + r + 1; x++) {
            int d2 = (x - cx) * (x - cx) + (y - cy) * (y - cy);
            if (x >= 0 && x < 32 && y >= 0 && y < 32 && d2 >= r * r - r && d2 <= r * r + r)
                pixel(x, y, rvb);
        }
}

static void nouvelle_icone(Object *st, int id, const char *nom)
{
    ic = hc_icon_add(st, id, nom);
    if (ic) hc_icon_couleur_cree(ic);
}

static void icones(Object *st)
{
    /* Le pendu : la potence, la corde, le bonhomme. */
    nouvelle_icone(st, 3001, "Pendu");
    if (ic) {
        pave(3, 28, 22, 29, 0x7a4a1c);
        pave(6, 3, 7, 28, 0x7a4a1c);
        pave(6, 3, 24, 4, 0x7a4a1c);
        segment(8, 9, 12, 5, 0x7a4a1c);
        pave(22, 5, 22, 9, 0x606060);
        disque(22, 12, 3, 0x000000);
        disque(22, 12, 2, 0xf0c090);
        pave(22, 15, 22, 22, 0x000000);
        segment(22, 17, 18, 20, 0x000000);
        segment(22, 17, 26, 20, 0x000000);
        segment(22, 22, 19, 27, 0x000000);
        segment(22, 22, 25, 27, 0x000000);
    }
    /* Tetris : un T, un L, un carré, qui s'empilent. */
    nouvelle_icone(st, 3002, "Tetris");
    if (ic) {
        case_tetris(9, 3, 0xa040c0);
        case_tetris(2, 10, 0xa040c0); case_tetris(9, 10, 0xa040c0); case_tetris(16, 10, 0xa040c0);
        case_tetris(2, 24, 0x3060e0); case_tetris(9, 24, 0x3060e0);
        case_tetris(2, 17, 0x3060e0); case_tetris(16, 24, 0xf0c020);
        case_tetris(23, 24, 0xf0c020); case_tetris(16, 17, 0xf0c020);
        case_tetris(23, 17, 0xf0c020);
    }
    /* Arka-prout : des briques, la balle, la raquette, sur le noir. */
    nouvelle_icone(st, 3003, "Arka-prout");
    if (ic) {
        pave(0, 0, 31, 31, 0x000000);
        static const int R[] = { 0xe05050, 0xf09030, 0xf0d040, 0x40c060, 0x40b0e0 };
        for (int r = 0; r < 5; r++)
            for (int c = 0; c < 4; c++)
                pave(1 + c * 8, 3 + r * 4, 6 + c * 8, 5 + r * 4, R[r]);
        disque(19, 22, 1, 0xffffff);
        pave(9, 28, 20, 29, 0xc0c0d0);
    }
    /* Dessins : une rosace. */
    nouvelle_icone(st, 3004, "Dessins");
    if (ic) {
        static const int P[] = { 0xe04060, 0xf09020, 0xf0d030, 0x40c060,
                                 0x3090e0, 0x8050d0 };
        for (int k = 0; k < 6; k++) {
            static const int DX[] = { 0, 8, 8, 0, -8, -8 };
            static const int DY[] = { -9, -5, 5, 9, 5, -5 };
            disque(16 + DX[k], 16 + DY[k], 5, P[k]);
        }
        disque(16, 16, 4, 0xffffff);
        disque(16, 16, 2, 0xf0c020);
    }
    /* MAC•CAM : la pluie, sa règle de Greenberg — des ronds qui
     * s'élargissent sur l'eau noire, en cyan et en blanc comme la palette du
     * moteur. */
    nouvelle_icone(st, 3005, "MAC•CAM");
    if (ic) {
        pave(0, 0, 31, 31, 0x000000);
        static const struct { int x, y, r, c; } R[] = {
            { 10, 11, 7, 0x40e0f0 }, { 10, 11, 3, 0xffffff },
            { 23, 22, 6, 0xffffff }, { 23, 22, 2, 0x40e0f0 },
            { 24, 6, 3, 0x40e0f0 },  { 6, 26, 3, 0xffffff },
        };
        for (unsigned k = 0; k < sizeof R / sizeof *R; k++)
            for (int y = R[k].y - R[k].r - 1; y <= R[k].y + R[k].r + 1; y++)
                for (int x = R[k].x - R[k].r - 1; x <= R[k].x + R[k].r + 1; x++) {
                    int d2 = (x - R[k].x) * (x - R[k].x) + (y - R[k].y) * (y - R[k].y);
                    if (x >= 0 && x < 32 && y >= 0 && y < 32
                        && d2 >= R[k].r * R[k].r - R[k].r && d2 <= R[k].r * R[k].r + R[k].r)
                        pixel(x, y, R[k].c);
                }
        pixel(17, 4, 0xffffff); pixel(4, 17, 0x40e0f0); pixel(29, 13, 0xffffff);
    }
    /* Surfaces : une nappe en fil de fer, ses lignes du bleu au rouge, comme
     * les surfaces que la pile trace en couleur. */
    nouvelle_icone(st, 3006, "Surfaces");
    if (ic) {
        static const int C[] = { 0x3050e0, 0x3090e0, 0x30b0a0, 0x40c060,
                                 0xa0c030, 0xf0b020, 0xf07020, 0xe03030 };
        for (int r = 0; r < 8; r++)
            for (int x = 1; x < 30; x++) {
                double t = (x - 15.5) / 9.0, u = (r - 3.5) / 3.0;
                int y = (int)(4 + r * 3 + 5.0 * (t * t - u * u) * 0.5 + 0.5);
                if (y >= 0 && y < 32) pixel(x, y, C[r]);
            }
    }
    /* Pinball : la table bleu nuit, deux champignons, la bille d'argent et
     * les deux batteurs rouges. */
    nouvelle_icone(st, 3007, "Pinball");
    if (ic) {
        pave(0, 0, 31, 31, 0x101848);
        disque(9, 8, 4, 0xf0c020);  disque(9, 8, 2, 0xe03030);
        disque(22, 11, 4, 0xf0c020); disque(22, 11, 2, 0xe03030);
        disque(17, 19, 2, 0xd0d0e0); pixel(16, 18, 0xffffff);
        for (int k = 0; k < 2; k++) {
            segment(3, 24 + k, 12, 28 + k, 0xe03030);
            segment(28, 24 + k, 19, 28 + k, 0xe03030);
        }
    }
    /* Alien Musk : sa tête en caricature, la mèche, le sourire en coin, et
     * deux antennes d'alien — comme l'icône du jeu (alienmusk_icones.txt),
     * jamais une photo. */
    nouvelle_icone(st, 3008, "Alien Musk");
    if (ic) {
        pave(0, 0, 31, 31, 0x080a1c);
        pixel(3, 4, 0xffffff); pixel(28, 26, 0xffffff); pixel(27, 6, 0xc8cee6);
        segment(10, 9, 7, 3, 0x5adc5a); segment(21, 9, 24, 3, 0x5adc5a);
        disque(7, 3, 1, 0xffe63c); disque(24, 3, 1, 0xffe63c);
        disque(16, 18, 10, 0xf4ccac);
        pave(7, 8, 25, 12, 0x5c3c28);
        pave(18, 8, 24, 10, 0x845c3e);
        pave(10, 16, 13, 16, 0x141414); pave(19, 16, 22, 16, 0x141414);
        pave(11, 18, 12, 18, 0x3c64be); pave(20, 18, 21, 18, 0x3c64be);
        pave(16, 19, 16, 21, 0xd6a484);
        segment(12, 24, 20, 24, 0xaa3c46); pixel(21, 23, 0xaa3c46);
    }
    /* La souris xylophoniste (Souris.stack, la pile de l'utilisatrice, faite
     * le 6 décembre sur une idée de son ami Yamael) : une souris grise sur
     * les lames de couleur. */
    nouvelle_icone(st, 3009, "Mouse");
    if (ic) {
        static const int L[] = { 0xe04040, 0xf09030, 0xf0d040, 0x40c060, 0x40a0e0, 0x8060d0 };
        for (int k = 0; k < 6; k++) pave(2 + k * 5, 20 + k / 2, 5 + k * 5, 30 - k, L[k]);
        disque(15, 12, 6, 0x9a9aa6);
        disque(10, 6, 3, 0x9a9aa6); disque(10, 6, 1, 0xf0a0b0);
        disque(20, 6, 3, 0x9a9aa6); disque(20, 6, 1, 0xf0a0b0);
        pixel(13, 11, 0x141414); pixel(17, 11, 0x141414);
        disque(15, 14, 1, 0xf07090);
        segment(21, 15, 28, 11, 0x7a7a86); segment(28, 11, 30, 13, 0x7a7a86);
    }
    /* La cheminée (cheminee.stack, la pile de l'utilisatrice, faite le 16
     * décembre pour montrer le player : un feu filmé, dans le fond, vu par
     * l'âtre découpé dans la carte) : un mur de briques, le manteau, l'âtre
     * noir, et des flammes. */
    nouvelle_icone(st, 3010, "Fireplace");
    if (ic) {
        pave(0, 0, 31, 31, 0xb05a3c);
        for (int y = 0; y < 32; y += 4) {
            segment(0, y, 31, y, 0xe8d8c8);
            for (int x = (y / 4) % 2 ? 0 : 4; x < 32; x += 8) segment(x, y, x, y + 3, 0xe8d8c8);
        }
        pave(3, 7, 28, 10, 0x5a3a2a);              /* le manteau */
        pave(6, 11, 25, 30, 0x5a3a2a);             /* les montants */
        pave(8, 12, 23, 30, 0x0a0a0a);             /* l'âtre */
        for (int k = 0; k < 4; k++) disque(10 + k * 4, 26, 3, 0xe04010);
        disque(12, 23, 3, 0xf08020); disque(19, 22, 3, 0xf08020);
        disque(15, 19, 2, 0xf0c030); disque(18, 25, 2, 0xffe060); disque(12, 26, 1, 0xffe060);
        pave(8, 29, 23, 30, 0x6a3a1a);             /* les bûches */
    }
    /* Graph Maker (Graph Maker.stack, sur le serveur de l'utilisatrice,
     * ajoutée à la Home le 17 décembre) : des barres de couleur qui
     * montent, sur leurs deux axes. */
    nouvelle_icone(st, 3011, "Graph Maker");
    if (ic) {
        pave(0, 0, 31, 31, 0xffffff);
        static const int H[] = { 8, 14, 11, 20, 25 };
        static const int C[] = { 0xe04040, 0xf09030, 0x40b060, 0x4080e0, 0x9050c0 };
        for (int k = 0; k < 5; k++) {
            pave(6 + k * 5, 28 - H[k], 9 + k * 5, 27, 0x202020);
            pave(7 + k * 5, 29 - H[k], 8 + k * 5, 27, C[k]);
        }
        pave(3, 2, 4, 29, 0x000000);               /* l'axe vertical */
        pave(3, 28, 30, 29, 0x000000);             /* l'axe horizontal */
    }
    /* Space Invaders (Space Invaders.stack, la pile de l'utilisatrice) :
     * un alien vert en gros pixels, dessiné ici, le canon et son tir. */
    nouvelle_icone(st, 3012, "Space Invaders");
    if (ic) {
        static const char *const A[] = {
            "...XXXXX...",
            ".XXXXXXXXX.",
            "XX.XX.XX.XX",
            "XXXXXXXXXXX",
            "..XX...XX..",
            ".XX.XXX.XX.",
            "XX.......XX",
        };
        pave(0, 0, 31, 31, 0x000000);
        for (int r = 0; r < 7; r++)
            for (int x = 0; x < 11; x++)
                if (A[r][x] == 'X') pave(5 + x * 2, 3 + r * 2, 6 + x * 2, 4 + r * 2, 0x40e060);
        pave(15, 19, 16, 22, 0xffffff);            /* le tir */
        pave(11, 28, 20, 30, 0x40c0f0);            /* le canon */
        pave(14, 26, 17, 27, 0x40c0f0);
        pave(15, 25, 16, 25, 0x40c0f0);
        pixel(2, 25, 0xffffff); pixel(29, 21, 0xffffff); pixel(27, 2, 0xc8cee6);
    }
    /* Gobe-Prout (Gobe-Prout.stack, la pile de l'utilisatrice : un glouton,
     * des pastilles, quatre fantômes) : le glouton jaune, la bouche
     * ouverte sur ses pastilles, et derrière lui le petit nuage vert. */
    nouvelle_icone(st, 3013, "Gobe-Prout");
    if (ic) {
        pave(0, 0, 31, 31, 0x000010);
        pave(0, 4, 31, 5, 0x2030c0); pave(0, 26, 31, 27, 0x2030c0);   /* les murs */
        disque(16, 16, 7, 0xf0d020);
        for (int y = 9; y <= 23; y++)              /* la bouche, vers la droite */
            for (int x = 16; x <= 23; x++)
                if (abs(y - 16) * 5 <= (x - 16) * 3) pixel(x, y, 0x000010);
        pixel(16, 12, 0x000000);                   /* l'œil */
        pave(25, 15, 26, 16, 0xf0e0c0); pave(29, 15, 30, 16, 0xf0e0c0);   /* les pastilles */
        disque(5, 18, 3, 0x70c040); disque(3, 14, 2, 0x90d060); disque(7, 13, 2, 0x70c040);
    }
    /* Boulder-Prout (Boulder-Prout.stack, la pile de l'utilisatrice : une
     * creuseuse, des rochers, des diamants) : la terre brune, un gros rocher
     * gris, un diamant cyan qui brille, et la creuseuse. */
    nouvelle_icone(st, 3014, "Boulder-Prout");
    if (ic) {
        pave(0, 0, 31, 31, 0x7a4a24);
        for (int y = 1; y < 32; y += 4)               /* le grain de la terre */
            for (int x = (y / 4) % 2 ? 1 : 3; x < 32; x += 4) pixel(x, y, 0x5a3418);
        pave(0, 0, 31, 2, 0x606878); pave(0, 29, 31, 31, 0x606878);   /* l'acier */
        disque(9, 10, 6, 0x303038); disque(9, 10, 5, 0x9098a0);       /* le rocher */
        disque(7, 8, 2, 0xc8d0d8);
        for (int k = 0; k <= 5; k++) {                /* le diamant */
            segment(23 - k, 6 + k, 23 + k, 6 + k, 0x60e8f8);
            segment(23 - k, 16 - k, 23 + k, 16 - k, 0x30a8d8);
        }
        pixel(21, 9, 0xffffff); pixel(26, 4, 0xffffff); pixel(28, 6, 0xffffff);
        pave(18, 17, 28, 28, 0x000000);               /* le tunnel creusé */
        disque(23, 20, 2, 0xf0c090);                  /* la creuseuse */
        pave(21, 23, 25, 26, 0xe03030);
        pave(21, 27, 22, 28, 0x303060); pave(24, 27, 25, 28, 0x303060);
    }
    /* Astro-Prout (Astro-Prout.stack, la pile de l'utilisatrice : un
     * vaisseau, des rochers, une soucoupe, au trait blanc) : l'espace noir,
     * le vaisseau triangulaire, deux rochers anguleux et un tir. */
    nouvelle_icone(st, 3015, "Astro-Prout");
    if (ic) {
        pave(0, 0, 31, 31, 0x000000);
        static const int R1[] = { 3,4, 9,2, 13,5, 12,10, 7,12, 2,9, 3,4 };
        static const int R2[] = { 20,18, 26,17, 29,22, 27,28, 21,29, 18,24, 20,18 };
        for (int k = 0; k + 3 < (int)(sizeof R1 / sizeof *R1); k += 2)
            segment(R1[k], R1[k + 1], R1[k + 2], R1[k + 3], 0xffffff);
        for (int k = 0; k + 3 < (int)(sizeof R2 / sizeof *R2); k += 2)
            segment(R2[k], R2[k + 1], R2[k + 2], R2[k + 3], 0xffffff);
        segment(10, 27, 15, 16, 0xffffff);            /* le vaisseau, vers le haut à droite */
        segment(15, 16, 16, 28, 0xffffff);
        segment(10, 27, 13, 25, 0xffffff);
        segment(13, 25, 16, 28, 0xffffff);
        pixel(18, 12, 0xffffff); pixel(20, 8, 0xffffff);   /* le tir */
        pixel(27, 4, 0x9090a0); pixel(4, 22, 0x9090a0); pixel(29, 12, 0x9090a0);
    }

    /* Mondrian (Mondrian.stack, la pile de l'utilisatrice, sur son serveur
     * seulement) : la toile blanche, les traits noirs, un grand rouge, un
     * bleu, un jaune — dans l'esprit du peintre. */
    nouvelle_icone(st, 3021, "Mondrian");
    if (ic) {
        pave(0, 0, 31, 31, 0xf4f0e6);
        pave(0, 0, 17, 17, 0xd02020);              /* le grand rouge */
        pave(20, 22, 31, 31, 0x1840a0);            /* le bleu */
        pave(0, 26, 8, 31, 0xf0c818);              /* le jaune */
        pave(18, 0, 19, 31, 0x101010);             /* les traits */
        pave(0, 18, 31, 19, 0x101010);
        pave(9, 20, 10, 31, 0x101010);
        pave(0, 24, 8, 25, 0x101010);
        pave(20, 8, 31, 9, 0x101010);
        pave(26, 10, 27, 17, 0x101010);
        pave(20, 20, 31, 21, 0x101010);
    }
    /* Pousse-Prout (Pousse-Prout.stack, la pile de l'utilisatrice, sur son
     * serveur seulement) : le pousseur de caisses — un mur de briques, une
     * caisse de bois, le petit bonhomme qui pousse, et la case d'arrivée. */
    nouvelle_icone(st, 3022, "Pousse-Prout");
    if (ic) {
        pave(0, 0, 31, 31, 0x303040);
        pave(0, 0, 31, 5, 0xa04830);               /* le mur du haut */
        for (int x = 0; x < 32; x += 6) pave(x, 0, x, 5, 0x602818);
        pave(0, 3, 31, 3, 0x602818);
        pave(23, 20, 30, 27, 0xe0d040);            /* la case d'arrivée */
        pave(25, 22, 28, 25, 0x303040);
        pave(11, 13, 22, 27, 0x6a4020);            /* la caisse */
        pave(12, 14, 21, 26, 0xc08040);
        segment(12, 14, 21, 26, 0x6a4020); segment(21, 14, 12, 26, 0x6a4020);
        disque(5, 13, 3, 0xf0c090);                /* le pousseur */
        pave(3, 17, 7, 23, 0x2070e0);
        segment(7, 18, 10, 19, 0xf0c090);          /* les bras tendus */
        segment(7, 20, 10, 21, 0xf0c090);
        pave(3, 24, 4, 27, 0x202020); pave(6, 24, 7, 27, 0x202020);
    }

    /* Music (Music.stack, faite ici le 20 décembre, voulue par
     * l'utilisatrice) : trois touches blanches, deux noires, et une croche. */
    nouvelle_icone(st, 3023, "Music");
    if (ic) {
        pave(1, 12, 30, 30, 0x000000);
        for (int k = 0; k < 4; k++) pave(2 + k * 7, 13, 7 + k * 7, 29, 0xffffff);
        pave(6, 13, 10, 22, 0x000000); pave(13, 13, 17, 22, 0x000000); pave(27, 13, 29, 22, 0x000000);
        disque(19, 8, 2, 0xd02060); pave(21, 1, 21, 8, 0xd02060);   /* la croche */
        segment(21, 1, 25, 4, 0xd02060);
    }

    /* ---- La deuxième carte : l'aide et les références (le 19 décembre) ---- */

    /* MAC•CAM Help : les ronds de la pluie de MAC•CAM, et la question. */
    nouvelle_icone(st, 3017, "MAC•CAM Help");
    if (ic) {
        pave(0, 0, 31, 31, 0x000000);
        anneau(16, 16, 14, 0x40e0f0);
        anneau(16, 16, 12, 0x207080);
        glyphe(9, 7, QUESTION, 2, 0xffffff);
    }
    /* HC Help (la pile d'aide de HC, bilingue) : un livre ouvert, ses
     * lignes, et le signet rouge. */
    nouvelle_icone(st, 3018, "HC Help");
    if (ic) {
        pave(1, 6, 30, 27, 0x5a3a2a);              /* la couverture */
        pave(2, 5, 15, 25, 0xffffff); pave(16, 5, 29, 25, 0xffffff);
        pave(15, 5, 16, 26, 0x404040);             /* la reliure */
        for (int y = 8; y <= 22; y += 3) {
            segment(4, y, 13, y, 0x9098a8);
            segment(18, y, y % 2 ? 24 : 27, y, 0x9098a8);
        }
        pave(24, 2, 26, 11, 0xd02020);             /* le signet */
        pixel(25, 12, 0xd02020);
    }
    /* MinSynth (tests/harnais/minsynth.c) : l'onde verte sur l'écran noir,
     * trois boutons ronds de couleur, et le clavier. */
    nouvelle_icone(st, 3024, "MinSynth");
    if (ic) {
        static const int C[] = { 0xf07828, 0xe62840, 0x28b446 };
        static const int Y[] = { 7, 5, 3, 2, 2, 3, 5, 7, 9, 11, 12, 12, 11, 9 };
        pave(0, 0, 31, 31, 0xd8d8d8);
        pave(1, 0, 30, 14, 0x14281e);
        for (int x = 2; x < 29; x++) segment(x, Y[(x - 2) % 14], x + 1, Y[(x - 1) % 14], 0x5aff8c);
        for (int k = 0; k < 3; k++) {
            disque(6 + k * 10, 18, 2, C[k]);
            pixel(6 + k * 10, 17, 0xffffff);
        }
        pave(1, 22, 30, 31, 0x000000);
        for (int k = 0; k < 7; k++) pave(2 + k * 4, 22, 4 + k * 4, 30, 0xffffff);
        for (int k = 0; k < 6; k++) if (k != 2) pave(4 + k * 4, 22, 6 + k * 4, 26, 0x000000);
    }
    /* MiniDrum (tests/harnais/minidrum.c) : le capot noir, six pads de
     * couleur, et la rangée de pas en dessous. */
    nouvelle_icone(st, 3025, "MiniDrum");
    if (ic) {
        static const int C[] = { 0x3c8caf, 0x7d5ac3, 0xc84b78, 0xc83c32, 0xe17828, 0x46a06e };
        static const int P[] = { 0xe1372d, 0x582624, 0xf08223, 0xf5cd32, 0x5c5024, 0xf0f0eb };
        pave(0, 0, 31, 31, 0x26282e);
        for (int k = 0; k < 6; k++)
            pave(2 + k % 3 * 10, 2 + k / 3 * 11, 9 + k % 3 * 10, 11 + k / 3 * 11, C[k]);
        for (int k = 0; k < 6; k++) pave(2 + k * 5, 25, 4 + k * 5, 29, P[k]);
    }
    /* Sound Lessons (tests/harnais/lecons.c), ajoutée à la Home le 29
     * décembre à la demande de l'utilisatrice : le tableau noir de l'école,
     * une vague à la craie, une croche jaune, et la craie sur le rebord. */
    nouvelle_icone(st, 3027, "Sound Lessons");
    if (ic) {
        static const int Y[] = { 13, 10, 8, 7, 7, 8, 10, 13, 16, 18, 19, 19, 18, 16 };
        pave(0, 2, 31, 26, 0x9a6232);              /* le cadre de bois */
        pave(2, 4, 29, 24, 0x1f5340);              /* le tableau */
        for (int x = 4; x < 18; x++) segment(x, Y[x - 4], x + 1, x < 17 ? Y[x - 3] : 13, 0xffffff);
        disque(21, 19, 2, 0xffd23c);               /* la croche */
        pave(23, 8, 23, 19, 0xffd23c);
        segment(23, 8, 27, 11, 0xffd23c); segment(23, 9, 27, 12, 0xffd23c);
        pave(0, 27, 31, 28, 0x6e4420);             /* le rebord, et sa craie */
        pave(5, 26, 10, 26, 0xffffff); pave(13, 26, 16, 26, 0xff8fa0);
        pave(4, 29, 5, 31, 0x6e4420); pave(26, 29, 27, 31, 0x6e4420);
    }
    /* Le calendrier révolutionnaire (Calendrier.stack, faite le 25 décembre,
     * sur le serveur de l'utilisatrice, ajoutée à la Home le 26) : un bonnet
     * phrygien et sa cocarde, sur une page tricolore. */
    nouvelle_icone(st, 3026, "Calendrier");
    if (ic) {
        pave(2, 3, 29, 30, 0x202020);
        pave(3, 4, 28, 29, 0xfffdf2);
        pave(3, 4, 11, 8, 0x2a4b9b); pave(12, 4, 19, 8, 0xffffff); pave(20, 4, 28, 8, 0xd8283c);
        segment(3, 9, 28, 9, 0x202020);
        for (int k = 0; k < 2; k++) pave(9 + k * 12, 1, 10 + k * 12, 5, 0x707070);
        disque(17, 19, 6, 0xd8283c);                /* le bonnet */
        disque(12, 15, 4, 0xd8283c);
        disque(9, 18, 2, 0xd8283c);                 /* sa pointe, qui retombe */
        pave(10, 22, 24, 25, 0xb01c30);             /* le revers */
        disque(20, 20, 3, 0xd8283c); disque(20, 20, 3, 0x2a4b9b);
        disque(20, 20, 2, 0xffffff); pixel(20, 20, 0xd8283c);
    }
    /* MAC•CAM FORTH : un écran de terminal, des lignes de FORTH en vert,
     * le deux-points du début, le point-virgule de la fin, le curseur. */
    nouvelle_icone(st, 3019, "MAC•CAM FORTH");
    if (ic) {
        pave(0, 0, 31, 31, 0x606878); pave(2, 2, 29, 29, 0x001408);
        static const int L[][2] = { { 4, 14 }, { 8, 24 }, { 8, 20 }, { 8, 26 }, { 4, 12 } };
        for (int k = 0; k < 5; k++) pave(L[k][0], 5 + k * 4, L[k][1], 6 + k * 4, 0x40e060);
        pave(4, 5, 5, 6, 0xb0ffb0);                /* « : » en tête */
        pave(13, 21, 14, 22, 0xb0ffb0);            /* « ; » à la fin */
        pave(4, 25, 7, 27, 0xb0ffb0);              /* le curseur */
    }
}

static Object *home(void)
{
    Object *st = hc_new_stack("Home");
    Object *bg = hc_new_background(st, "Fond");
    Object *c = hc_new_card(st, bg, "Home");
    hc_set_current_card(c);      /* les « set » par hc_do visent cette carte */
    icones(st);
    champ(c, "Titre", 0, 8, 512, 36, 26, HC_BOLD, 1, "HC");
    champ(c, "Sous-titre", 0, 44, 512, 20, 12, HC_ITALIC, 1,
          "HyperCard stacks in your browser, on HC's real kernel");
    /* L'AVANT-PREMIÈRE d'Alien Musk, voulue par l'utilisatrice le 8
     * décembre, est retirée le 17 à sa demande : le jeu reste une icône
     * parmi les autres, et la grille remonte à sa place. */
    static const struct { const char *nom, *pile; int icone; } P[] = {
        { "Pendu",      "Pendu",     3001 },
        { "Tetris",     "Tetris",    3002 },
        { "Arka-prout", "Arkaprout", 3003 },
        { "Drawings",   "Dessins",   3004 },
        { "Mouse",      "Souris",    3009 },
        { "MAC•CAM",    "MACCAM",    3005 },
        { "Surfaces",   "surfaces",  3006 },
        { "Pinball",    "pinball",   3007 },
        { "Alien Musk", "AlienMusk", 3008 },
        { "Fireplace",  "cheminee",  3010 },
        { "Graph Maker", "Graph Maker", 3011 },
        { "Invaders",   "Space Invaders", 3012 },
        { "Gobe-Prout", "Gobe-Prout", 3013 },
        { "Boulder-Prout", "Boulder-Prout", 3014 },
        { "Astro-Prout", "Astro-Prout", 3015 },
        { "Mondrian",   "Mondrian",  3021 },
        { "Pousse-Prout", "Pousse-Prout", 3022 },
        /* À la place de Music, voulu par l'utilisatrice le 25 décembre. La
         * pile Music se fait toujours : son adresse directe reste bonne. */
        { "MinSynth",   "MinSynth",  3024 },
        /* Le manuel du synthé, juste après lui : voulu par elle le 29. */
        { "Sound Lessons", "SoundLessons", 3027 },
        { "MiniDrum",   "MiniDrum",  3025 },
        { "Calendrier", "Calendrier", 3026 },
    };
    /* Quinze icônes sur trois rangées de cinq, centrées : 72 de pas. Graph
     * Maker, Space Invaders et Gobe-Prout s'y sont ajoutées le 17 décembre,
     * Boulder-Prout et Astro-Prout le 18, à la demande de l'utilisatrice ;
     * leurs piles sont sur son serveur seulement. La
     * cheminée s'y est ajoutée le 16 décembre, à la demande de
     * l'utilisatrice ; sa pile, comme les quatre ci-dessous, est sur son
     * serveur seulement, et son film dans le dossier « videos ».
     * Les piles MAC•CAM, Surfaces, Pinball et Souris sont celles de
     * l'utilisatrice, posées par elle sur le serveur ; elles ne sont jamais
     * commises. Une Home sur plusieurs rangées, voulue par elle le
     * 8 décembre, avec la souris, qui n'y était pas. */
    for (int i = 0; i < (int)(sizeof P / sizeof *P); i++) {
        char script[160];
        snprintf(script, sizeof script, "on mouseUp\n  go to stack \"%s\"\nend mouseUp\n",
                 P[i].pile);
        int total = (int)(sizeof P / sizeof *P);
        /* SEPT COLONNES, au pas de 72, depuis MiniDrum, le 26 décembre ; six
         * depuis le 19, voulues par l'utilisatrice pour faire de la place. La
         * dernière rangée, incomplète, se centre. */
        int rang = i / 7, k = i % 7, n = total - rang * 7 < 7 ? total - rang * 7 : 7;
        int x0 = (512 - n * 72) / 2;
        /* 86 de large au pas de 72, centrés sur leur place : « Graph
         * Maker », puis « Boulder-Prout », passaient sur deux lignes. Les
         * voisins se chevauchent de quelques points, sur les bords vides. */
        Object *b = bouton(c, P[i].nom, "transparent", x0 - 7 + k * 72, 76 + rang * 68, 86, 60, script);
        b->textsize = 10;          /* les noms en 10 : « Boulder-Prout » touchait « Astro-Prout » */
        b->icon = P[i].icone;
    }
    champ(c, "Aide", 0, 280, 512, 56, 10, 0, 1,
          "Click an icon. The message box under the card takes HyperTalk:\n"
          "try  go next,  put the date,  play \"boing\",  answer \"Hello\".\n"
          "Made with HC, a clone of HyperCard for macOS — free on GitHub.");
    bouton(c, "Help →", "roundRect", 440, 308, 66, 24,
           "on mouseUp\n  go next card\nend mouseUp\n");

    /* LA DEUXIÈME CARTE : L'AIDE ET LES RÉFÉRENCES, voulue par
     * l'utilisatrice le 19 décembre. Ses cinq piles sont sur son serveur
     * seulement, jamais commises : la pile d'aide d'Apple et sa référence
     * d'HyperTalk, l'aide de
     * MAC•CAM, l'aide de HC (bilingue, hors du dépôt, CLAUDE.md) et le
     * FORTH de MAC•CAM. Les noms de fichiers sont ceux qu'elle a donnés ;
     * « go stack » les cherche aussi sans la casse. */
    Object *c2 = hc_new_card(st, bg, "Help");
    hc_set_current_card(c2);
    champ(c2, "Titre", 0, 8, 512, 36, 26, HC_BOLD, 1, "Help & references");
    champ(c2, "Sous-titre", 0, 44, 512, 20, 12, HC_ITALIC, 1,
          "How HyperCard, HC and MAC•CAM work, from the stacks themselves");
    static const struct { const char *nom, *pile; int icone; } A[] = {
        /* Les deux piles d'Apple prennent les icônes d'HyperCard, celles
         * de sa Home : « HC Help » (24694) et « HT Reference » (31885),
         * que HC porte déjà (HCicons.m) — « on a déjà HC Help ! », dit
         * l'utilisatrice le 19 décembre. */
        { "HyperCard Help", "HyperCard Help", 24694 },
        { "HyperTalk Reference", "HyperTalk Reference", 31885 },
        { "MAC•CAM Help", "Maccam Help.Stack", 3017 },
        { "HC Help",        "HC Help",        3018 },
        { "MAC•CAM FORTH", "MACCAM FORTH", 3019 },
    };
    /* 110 de large au pas de 96 : « HyperTalk Reference » tient sur une
     * ligne ; les voisins se chevauchent sur leurs bords vides. */
    int na = (int)(sizeof A / sizeof *A), xa = (512 - na * 96) / 2;
    for (int i = 0; i < na; i++) {
        char script[160];
        snprintf(script, sizeof script, "on mouseUp\n  go to stack \"%s\"\nend mouseUp\n", A[i].pile);
        Object *b = bouton(c2, A[i].nom, "transparent", xa - 7 + i * 96, 110, 110, 60, script);
        b->textsize = 10;
        b->icon = A[i].icone;
    }
    champ(c2, "Aide", 0, 200, 512, 56, 10, 0, 1,
          "HyperCard Help and HyperTalk Reference are Apple's own stacks.\n"
          "HC Help is in English and French.\n"
          "MAC•CAM Help and FORTH explain the cellular automata machine.");
    bouton(c2, "← Home", "roundRect", 6, 308, 66, 24,
           "on mouseUp\n  go first card\nend mouseUp\n");
    hc_set_current_card(c);
    return st;
}

/* LA PILE « MUSIC », voulue par l'utilisatrice le 20 décembre (« va zy
 * fait la pile musique met les instruments dans un popup ») : un popup
 * d'instruments, un clavier d'une octave, une mélodie qu'on tape et qu'on
 * joue. Les sons viennent du dossier « sounds » : le piano, le boing, le
 * canard, le coq et le sous-marin sont ceux de HC ; le clavecin, la flûte et
 * les deux bongos, faits le 18 décembre, vivent dans le dossier « sounds »
 * de son serveur. Chaque instrument est tenu pour un do4 (hc_notes.h). */
static Object *musique(void)
{
    Object *st = hc_new_stack("Music");
    Object *bg = hc_new_background(st, "Fond");
    Object *c = hc_new_card(st, bg, "Music");
    hc_set_current_card(c);
    hc_set_script(c,
        "-- Une touche : l'instrument du popup, à la hauteur de la touche.\n"
        "-- « play stop » d'abord : la touche répond tout de suite.\n"
        "on joue note\n"
        "  play stop\n"
        "  play instrument() tempo 200 note & \"q\"\n"
        "end joue\n"
        "\n"
        "-- Le nom du son de l'article choisi (le fichier, dans sounds).\n"
        "function instrument\n"
        "  put the selectedText of button \"Instrument\" into i\n"
        "  if i is \"Big bongo\" then return \"grandbongo\"\n"
        "  if i is \"Duck\" then return \"canard\"\n"
        "  if i is \"Rooster\" then return \"coq\"\n"
        "  if i is empty then return \"piano\"\n"
        "  return i\n"
        "end instrument\n");
    champ(c, "Titre", 0, 4, 512, 32, 24, HC_BOLD, 1, "Music");
    champ(c, "Sous-titre", 0, 36, 512, 18, 11, HC_ITALIC, 1,
          "Pick an instrument, then play the keys, or a melody");
    Object *pop = bouton(c, "Instrument", "popup", 131, 60, 250, 22, "");
    free(pop->contents);
    pop->contents = strdup("Piano\nHarpsichord\nFlute\nBongo\nBig bongo\nBoing\nDuck\nRooster\nSubmarine");
    pop->selectedline = 1;
    pop->titlewidth = 86;

    /* Le clavier : huit touches blanches, de do4 à do5, puis les cinq noires
     * par-dessus (créées après, elles passent devant). Le nom de chaque
     * touche est sa note ; il ne s'affiche pas. */
    static const char *const BLANCHES[] = { "c4", "d4", "e4", "f4", "g4", "a4", "b4", "c5" };
    static const struct { int apres; const char *note; } NOIRES[] = {
        { 0, "c#4" }, { 1, "d#4" }, { 3, "f#4" }, { 4, "g#4" }, { 5, "a#4" },
    };
    int x0 = (512 - 8 * 44) / 2;
    char script[160];
    for (int k = 0; k < 8; k++) {
        snprintf(script, sizeof script, "on mouseDown\n  joue \"%s\"\nend mouseDown\n", BLANCHES[k]);
        Object *t = bouton(c, BLANCHES[k], "rectangle", x0 + k * 44, 92, 45, 130, script);
        t->showname = 0;
    }
    for (int k = 0; k < 5; k++) {
        snprintf(script, sizeof script, "on mouseDown\n  joue \"%s\"\nend mouseDown\n", NOIRES[k].note);
        Object *t = bouton(c, NOIRES[k].note, "rectangle", x0 + (NOIRES[k].apres + 1) * 44 - 13, 92, 27, 80, script);
        t->showname = 0;
    }
    for (int k = 0; k < 8; k++) {
        char l[80]; snprintf(l, sizeof l, "set the backColor of button \"%s\" to white", BLANCHES[k]); hc_do(l);
    }
    for (int k = 0; k < 5; k++) {
        char l[80]; snprintf(l, sizeof l, "set the backColor of button \"%s\" to black", NOIRES[k].note); hc_do(l);
    }

    /* La mélodie : des notes d'HyperCard, qu'on peut taper soi-même. */
    Object *m = champ(c, "Melody", x0, 232, 8 * 44 + 1, 24, 11, 0, 0,
                      "c4q c4 c4 d4 e4h d4h c4q e4 d4 d4 c4w");
    free(m->style); m->style = strdup("rectangle");
    m->locktext = 0;
    bouton(c, "Play", "roundRect", x0, 264, 64, 22,
           "on mouseUp\n"
           "  put field \"Melody\" into notes\n"
           "  play stop\n"
           "  play instrument() tempo 160 notes\n"
           "end mouseUp\n");
    bouton(c, "Stop", "roundRect", x0 + 70, 264, 56, 22, "on mouseUp\n  play stop\nend mouseUp\n");
    bouton(c, "Fr\xC3\xA8re Jacques", "roundRect", x0 + 132, 264, 108, 22,
           "on mouseUp\n"
           "  put \"c4q d4 e4 c4 c4 d4 e4 c4 e4 f4 g4h e4q f4 g4h g4e a4 g4 f4 e4q c4 g4e a4 g4 f4 e4q c4 c4 g3 c4h c4q g3 c4h\" into field \"Melody\"\n"
           "end mouseUp\n");
    bouton(c, "Clair de lune", "roundRect", x0 + 246, 264, 107, 22,
           "on mouseUp\n"
           "  put \"c4q c4 c4 d4 e4h d4h c4q e4 d4 d4 c4w\" into field \"Melody\"\n"
           "end mouseUp\n");
    champ(c, "Aide", 0, 292, 512, 18, 10, 0, 1,
          "Each instrument is a sound in the sounds folder, played at the pitch of each note.");
    bouton(c, "Home", "roundRect", 6, 314, 60, 22, "on mouseUp\n  go home\nend mouseUp\n");
    hc_set_current_card(c);
    return st;
}

/* Le nom d'un dessin : le fichier sans son dossier ni son « .ht ». */
static void nom_de(const char *chemin, char *nom, size_t n)
{
    const char *b = strrchr(chemin, '/');
    b = b ? b + 1 : chemin;
    snprintf(nom, n, "%s", b);
    char *p = strrchr(nom, '.');
    if (p) *p = 0;
    if (nom[0] >= 'a' && nom[0] <= 'z') nom[0] = (char)(nom[0] - 'a' + 'A');
}

static Object *dessins(int n, char **scripts)
{
    Object *st = hc_new_stack("Dessins");
    Object *bg = hc_new_background(st, "Fond");
    /* Les boutons de passage sont au FOND : les mêmes sur chaque carte, et
     * au-dessus du dessin de la carte. */
    bouton(bg, "Home", "roundRect", 6, 314, 60, 22, "on mouseUp\n  go home\nend mouseUp\n");
    bouton(bg, "<", "roundRect", 380, 314, 36, 22, "on mouseUp\n  go prev\nend mouseUp\n");
    bouton(bg, ">", "roundRect", 420, 314, 36, 22, "on mouseUp\n  go next\nend mouseUp\n");
    Object *premiere = NULL;
    for (int i = 0; i < n; i++) {
        char *s = lis(scripts[i]);
        if (!s) { perror(scripts[i]); continue; }
        char nom[64];
        nom_de(scripts[i], nom, sizeof nom);
        Object *c = hc_new_card(st, bg, nom);
        if (!premiere) premiere = c;
        champ(c, "Nom", 70, 316, 300, 18, 12, HC_BOLD, 1, nom);
        bouton(c, "Draw", "roundRect", 460, 314, 46, 22, s);
        free(s);
    }
    if (premiere) hc_set_current_card(premiere);
    return st;
}

int main(int argc, char **argv)
{
    if (argc < 3) {
        fprintf(stderr, "usage : piles Home.stack Dessins.stack dessin.ht…\n");
        return 2;
    }
    static HcHost h;
    h.line = ligne;
    hc_set_host(&h);
    Object *a = home();
    if (hc_save(a, argv[1]) != 0) { fprintf(stderr, "piles : %s refusé\n", argv[1]); return 1; }
    Object *d = dessins(argc - 3, argv + 3);
    if (hc_save(d, argv[2]) != 0) { fprintf(stderr, "piles : %s refusé\n", argv[2]); return 1; }
    /* Music.stack, à côté de la Home. */
    {
        char chemin[1024];
        snprintf(chemin, sizeof chemin, "%s", argv[1]);
        char *bout = strrchr(chemin, '/');
        snprintf(bout ? bout + 1 : chemin, sizeof chemin - (size_t)(bout ? bout + 1 - chemin : 0), "Music.stack");
        Object *mu = musique();
        if (hc_save(mu, chemin) != 0) { fprintf(stderr, "piles : %s refusé\n", chemin); return 1; }
    }
    hc_free(a);
    hc_free(d);
    return 0;
}
