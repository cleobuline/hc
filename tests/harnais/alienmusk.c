/* alienmusk — UN SHOOT'EM UP HORIZONTAL EN HYPERTALK, MONTÉ PAR LE CODE,
 * pour HC-Web.
 *
 * Voulu par l'utilisatrice le 8 décembre, fait le 11 : « Alien Musk », son
 * nom. Elle l'avait écrit il y a plus de trente ans en assembleur 6502 sur
 * son Commodore 64. Une fusée à gauche, des aliens par la droite, qui ont la
 * tête d'Elon Musk — une caricature au point, jamais une photo, sans logo ni
 * marque, et une dédicace qui dit que c'est une parodie.
 *
 * Le script est dans donnees/alienmusk_pile.txt, les icônes dans
 * donnees/alienmusk_icones.txt (16 × 16, doublées, comme Boulder-Prout).
 *
 *     alienmusk pile.txt icones.txt                 les essais
 *     alienmusk pile.txt icones.txt AlienMusk.stack la pile du site
 *
 * Les essais jouent des tours un à un, sans hasard d'arrivée (« essai ») :
 * un tir abat un alien, un alien percute la fusée, un alien passe. */
#include "hc_core.h"
#include "hc_file.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static char g_dernier[512];
static void ma_ligne(HcLineKind k, int d, const char *t)
{
    (void)d;
    if (k == HC_MSG) { snprintf(g_dernier, sizeof g_dernier, "%s", t ? t : ""); }
    else if (k == HC_ERR) printf("   [ERR] %s\n", t);
}

/* Aucune touche tenue, aucun clic : les essais jouent les tours eux-mêmes. */
static const char *glob_lit(const char *nom)
{
    if (!strcmp(nom, "keysDown")) return "";
    if (!strcmp(nom, "mouseClick")) return "false";
    return NULL;
}

static char *lire(const char *chemin)
{
    FILE *f = fopen(chemin, "rb");
    if (!f) { perror(chemin); return NULL; }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    char *t = malloc((size_t)n + 1);
    if (!t) { fclose(f); return NULL; }
    if (fread(t, 1, (size_t)n, f) != (size_t)n) { free(t); fclose(f); return NULL; }
    t[n] = 0; fclose(f);
    return t;
}

/* La ligne suivante de *p, sans son retour ; NULL à la fin. */
static char *ligne_suivante(char **p)
{
    if (!*p || !**p) return NULL;
    char *l = *p, *fin = strchr(l, '\n');
    if (fin) { *fin = 0; *p = fin + 1; } else *p = l + strlen(l);
    size_t n = strlen(l);
    if (n && l[n - 1] == '\r') l[n - 1] = 0;
    return l;
}

/* ─── les icônes, comme dans boulder.c ───────────────────────────────── */

static struct { char k; unsigned char r, v, b; } g_pal[64];
static int g_npal = 0;

static int charge_icones(Object *st, const char *chemin)
{
    char *t = lire(chemin);
    if (!t) return -1;
    char *p = t, *l = NULL;
    int n = 0;
    while ((l = ligne_suivante(&p))) {
        if (!strncmp(l, "--", 2) || !*l) continue;
        if (!strncmp(l, "couleur ", 8)) {
            int r, v, b; char k;
            if (sscanf(l + 8, "%c %d %d %d", &k, &r, &v, &b) != 4 || g_npal >= 64) goto faute;
            g_pal[g_npal].k = k;
            g_pal[g_npal].r = (unsigned char)r; g_pal[g_npal].v = (unsigned char)v; g_pal[g_npal].b = (unsigned char)b;
            g_npal++;
            continue;
        }
        if (strncmp(l, "icone ", 6)) goto faute;
        int num; char nom[64] = "";
        if (sscanf(l + 6, "%d %63[^\n]", &num, nom) < 1) goto faute;
        struct StackIcon *ic = hc_icon_add(st, num, nom);
        if (!ic || !hc_icon_couleur_cree(ic)) goto faute;
        for (int y = 0; y < 16; y++) {
            char *a = ligne_suivante(&p);
            if (!a || strlen(a) != 16) { l = a; goto faute; }
            for (int x = 0; x < 16; x++) {
                int idx = 0;
                if (a[x] != ' ') {
                    int j = 0;
                    while (j < g_npal && g_pal[j].k != a[x]) j++;
                    if (j == g_npal) { l = a; goto faute; }
                    idx = hc_icon_palette_index(ic, g_pal[j].r, g_pal[j].v, g_pal[j].b);
                    if (!idx) { l = a; goto faute; }
                }
                for (int dy = 0; dy < 2; dy++)
                    for (int dx = 0; dx < 2; dx++)
                        hc_icon_pixel_pose(ic, 2 * x + dx, 2 * y + dy, idx);
            }
        }
        n++;
    }
    free(t);
    return n;
faute:
    fprintf(stderr, "icônes : ligne illisible « %s »\n", l ? l : "(fin)");
    free(t);
    return -1;
}

/* ─── la carte ───────────────────────────────────────────────────────── */

static Object *g_carte;

static Object *pose_champ(const char *nom, int x, int y, int w, int h, int taille, int style)
{
    Object *f = hc_new_field(g_carte, nom);
    f->x = x; f->y = y; f->w = w; f->h = h;
    f->locktext = 1;
    if (taille) f->textsize = taille;
    f->textstyle = style;
    return f;
}

static Object *pose_bouton(const char *nom, const char *style, int x, int y, int w, int h)
{
    Object *b = hc_new_button(g_carte, nom);
    b->x = x; b->y = y; b->w = w; b->h = h;
    b->showname = 0;
    free(b->style); b->style = strdup(style);
    return b;
}

static void fais(const char *fmt, const char *a)
{
    char l[256];
    snprintf(l, sizeof l, fmt, a);
    hc_do(l);
}

/* La carte fait 512 × 342. L'espace, noir, de 12 à 370 et de 26 à 316 ; le
 * panneau à droite, comme Arka-prout. L'ordre de création est l'ordre des
 * calques : le ciel, les étoiles, les aliens, les tirs, l'explosion, la
 * fusée par-dessus. */
static Object *monte(const char *script)
{
    Object *st = hc_new_stack("Alien Musk");
    hc_register_stack(st);
    Object *bg = hc_new_background(st, "Fond");
    g_carte = hc_new_card(st, bg, "Alien Musk");
    hc_set_current_card(g_carte);

    pose_bouton("Ciel", "rectangle", 8, 22, 366, 298);
    fais("set the backColor of button \"%s\" to \"8,10,28\"", "Ciel");
    for (int i = 1; i <= 10; i++) {
        char nom[8];
        snprintf(nom, sizeof nom, "E%d", i);
        Object *e = pose_bouton(nom, "rectangle", 0, 0, 2, 2);
        e->visible = 0;
        fais("set the foreColor of button \"%s\" to \"200,206,230\"", nom);
        fais("set the backColor of button \"%s\" to \"200,206,230\"", nom);
    }
    for (int i = 1; i <= 6; i++) {
        char nom[8];
        snprintf(nom, sizeof nom, "A%d", i);
        Object *a = pose_bouton(nom, "transparent", 0, 0, 32, 32);
        a->icon = 4002; a->visible = 0;
    }
    for (int i = 1; i <= 3; i++) {
        char nom[8];
        snprintf(nom, sizeof nom, "T%d", i);
        Object *t = pose_bouton(nom, "rectangle", 0, 0, 12, 3);
        t->visible = 0;
        fais("set the foreColor of button \"%s\" to \"255,220,60\"", nom);
        fais("set the backColor of button \"%s\" to \"255,220,60\"", nom);
    }
    Object *b = pose_bouton("Boum", "transparent", 0, 0, 32, 32);
    b->icon = 4003; b->visible = 0;
    Object *f = pose_bouton("Fusee", "transparent", 24, 155, 32, 32);
    f->icon = 4001;

    hc_set_field_text(pose_champ("Titre", 382, 14, 124, 56, 18, HC_BOLD), "ALIEN\nMUSK");
    hc_set_field_text(pose_champ("LScore", 382, 76, 50, 20, 12, 0), "Score");
    pose_champ("Score", 434, 76, 72, 20, 12, HC_BOLD);
    hc_set_field_text(pose_champ("LVies", 382, 96, 50, 20, 12, 0), "Lives");
    pose_champ("Vies", 434, 96, 72, 20, 12, HC_BOLD);
    hc_set_field_text(pose_champ("LNiveau", 382, 116, 50, 20, 12, 0), "Level");
    pose_champ("Niveau", 434, 116, 72, 20, 12, HC_BOLD);
    pose_champ("Etat", 382, 140, 124, 36, 11, HC_ITALIC);
    hc_set_field_text(pose_champ("Aide", 382, 178, 124, 52, 10, 0),
        "Z, W or \xE2\x86\x91: up\nS or \xE2\x86\x93: down\nSpace: fire\nEsc: stop");
    hc_set_field_text(pose_champ("Dedicace", 382, 232, 124, 60, 9, HC_ITALIC),
        "To Elon Musk, with a grin: he wants Mars, so the Martians came to "
        "him. A parody, made without him.");
    Object *n = pose_bouton("New game", "roundRect", 382, 296, 124, 26);
    n->showname = 1;
    hc_set_script(n, "on mouseUp\n  nouvellePartie\nend mouseUp\n");

    hc_set_script(st, script);
    return st;
}

static const char *global_txt(const char *nom)
{
    static char b[4096];
    char s[128];
    snprintf(s, sizeof s, "global %s\nput %s", nom, nom);
    g_dernier[0] = 0;
    hc_do(s);
    snprintf(b, sizeof b, "%s", g_dernier);
    return b;
}

static const char *champ(const char *nom)
{
    static char b[512];
    char s[128];
    snprintf(s, sizeof s, "put card field \"%s\"", nom);
    g_dernier[0] = 0;
    hc_do(s);
    snprintf(b, sizeof b, "%s", g_dernier);
    return b;
}

/* Une valeur par printf : global_txt rend toujours le même tampon. */
static void rapport(void)
{
    printf("   score %s", global_txt("gScore"));
    printf(" · vies %s", global_txt("gVies"));
    printf(" · niveau %s", global_txt("gNiveau"));
    printf(" · abattus %s\n", global_txt("gTues"));
    printf("   aliens %s", global_txt("gAvie"));
    printf(" · tirs %s", global_txt("gTvie"));
    printf(" · état « %s »\n", champ("Etat"));
}

/* Des tours, jusqu'à `n`, ou dès que la variable change. */
static int tours_jusqu_a(int n, const char *var)
{
    char avant[256];
    snprintf(avant, sizeof avant, "%s", global_txt(var));
    for (int i = 1; i <= n; i++) {
        hc_do("tour");
        if (strcmp(avant, global_txt(var))) return i;
    }
    return -1;
}

int main(int argc, char **argv)
{
    if (argc < 3) { fprintf(stderr, "usage: %s pile.txt icones.txt [AlienMusk.stack]\n", argv[0]); return 2; }
    char *script = lire(argv[1]);
    if (!script) return 2;
    static HcHost h; memset(&h, 0, sizeof h); h.line = ma_ligne; h.global_get = glob_lit;
    hc_set_host(&h);
    Object *st = monte(script);
    int ni = charge_icones(st, argv[2]);
    if (ni < 0) return 1;
    hc_do("set the randomSeed to 1990");

    if (argc > 3) {
        hc_send(g_carte, "openCard");
        if (hc_save(st, argv[3]) != 0) { fprintf(stderr, "impossible d'écrire %s\n", argv[3]); return 1; }
        printf("pile écrite : %s (%d icônes)\n", argv[3], ni);
        hc_free(st); free(script);
        return 0;
    }

    printf("== 0. les icônes : %d ==\n", ni);
    puts("== 1. à l'ouverture ==");
    hc_send(g_carte, "openCard");
    hc_do("preparePartie true");
    rapport();

    puts("== 2. un alien à la hauteur de la fusée, un tir : abattu ==");
    hc_do("global gY\nnouvelAlien gY");
    hc_do("tire");
    printf("   score changé au tour %d\n", tours_jusqu_a(60, "gScore"));
    rapport();

    puts("== 3. un alien percute la fusée : une vie de moins ==");
    hc_do("global gY, gRepos\nput 99 into gRepos\nnouvelAlien gY");
    printf("   vies changées au tour %d\n", tours_jusqu_a(200, "gVies"));
    rapport();

    puts("== 4. un alien loin de la fusée passe : cinquante points de moins ==");
    hc_do("nouvelAlien 60");
    printf("   score changé au tour %d\n", tours_jusqu_a(400, "gScore"));
    rapport();

    puts("== 5. trois percutes : la partie est finie ==");
    for (int k = 0; k < 2; k++) {
        hc_do("global gY\nnouvelAlien gY");
        tours_jusqu_a(200, "gVies");
    }
    rapport();
    printf("   fini : %s\n", global_txt("gFini"));

    hc_free(st); free(script);
    return 0;
}
