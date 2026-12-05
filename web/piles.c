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
}

static Object *home(void)
{
    Object *st = hc_new_stack("Home");
    Object *bg = hc_new_background(st, "Fond");
    Object *c = hc_new_card(st, bg, "Home");
    icones(st);
    champ(c, "Titre", 0, 30, 512, 40, 30, HC_BOLD, 1, "HC");
    champ(c, "Sous-titre", 0, 74, 512, 22, 12, HC_ITALIC, 1,
          "HyperCard stacks in your browser, on HC's real kernel");
    static const struct { const char *nom, *pile; int icone; } P[] = {
        { "Pendu",      "Pendu",     3001 },
        { "Tetris",     "Tetris",    3002 },
        { "Arka-prout", "Arkaprout", 3003 },
        { "Drawings",   "Dessins",   3004 },
        { "MAC•CAM",    "MACCAM",    3005 },
        { "Surfaces",   "surfaces",  3006 },
        { "Pinball",    "pinball",   3007 },
    };
    /* Sept icônes sur 512 points : 72 de pas, 4 de marge. Les piles
     * Surfaces et Pinball sont celles de l'utilisatrice, posées par elle
     * sur le serveur (surfaces.stack, pinball.stack) ; elles ne sont
     * jamais commises. */
    for (int i = 0; i < (int)(sizeof P / sizeof *P); i++) {
        char script[160];
        snprintf(script, sizeof script, "on mouseUp\n  go to stack \"%s\"\nend mouseUp\n",
                 P[i].pile);
        Object *b = bouton(c, P[i].nom, "transparent", 4 + i * 72, 140, 70, 60, script);
        b->icon = P[i].icone;
    }
    champ(c, "Aide", 0, 250, 512, 60, 10, 0, 1,
          "Click an icon. The message box under the card takes HyperTalk:\n"
          "try  go next,  put the date,  play \"boing\",  answer \"Hello\".\n"
          "Made with HC, a clone of HyperCard for macOS — free on GitHub.");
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
    hc_free(a);
    hc_free(d);
    return 0;
}
