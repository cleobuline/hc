/* apercu.c — VOIR UN SCRIPT DE DESSIN SANS HC.
 *
 * Le conteneur où l'on écrit les scripts de dessin n'a pas de Cocoa : on y
 * écrivait la rosace, le paysage, la vache, à l'aveugle, et l'utilisatrice
 * montrait le résultat. Le 28 novembre, pour le dragon, on s'est fabriqué
 * des yeux : un HÔTE qui reçoit chaque geste du script — choose, drag,
 * click at, click twice at, les couleurs, le lineSize — et le redessine en
 * SVG. Le noyau est le vrai : c'est lui qui lit le script, calcule, tire au
 * hasard ; seul le pinceau est faux.
 *
 * L'aperçu montre aussitôt une aile informe ou un feu en triangle, et il a
 * servi à les corriger avant de les donner. Mais CE N'EST PAS HC : la vérité
 * du rendu se voit DANS HC (l'application). Ce que l'aperçu imite, et d'où
 * il le tient :
 *
 *   · le REMPLISSAGE d'une forme pleine : la foreColor, avec son opacité,
 *     motif noir (« set the pattern to 2 ») ; la backColor sous le motif
 *     blanc. Mesuré DANS HC (l'application) par l'utilisatrice le 24
 *     novembre, docs/mesures/polygone.txt ;
 *   · le CADRE d'une forme pleine : la backColor, toujours opaque — même
 *     mesure, et HCview.m, qui rend le fond opaque quoi qu'on demande ;
 *   · une forme VIDE et un TRAIT de l'outil ligne : la foreColor — lu dans
 *     graphics.m (paint_shape), et vu sur les arbres morts du dragon ;
 *   · le lineSize, de 1 à 8, comme HCview.m le borne ;
 *   · un rectangle ou un ovale tracé à l'envers se remet dans l'ordre —
 *     lu dans HCview.m, et vu sur la vache retournée ;
 *   · « drag » avec l'outil polygone trace un segment (HCview.m).
 *
 * Ce qu'il ne fait pas, et le dit sur la sortie d'erreur : les autres
 * outils (pinceau, aérographe, gomme, seau, texte, polygone régulier…), les
 * motifs autres que blanc et noir, les encres, la sélection. Une forme
 * qu'il ne sait pas peindre n'apparaît pas : son absence ne prouve rien.
 *
 * Il se construit et se lance par apercu.sh, à côté. */
#include "hc_core.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define LARGEUR 512
#define HAUTEUR 342
#define MAX_SOMMETS 4096

static FILE *svg;
static char outil[32] = "browse";
static int encre = 0x000000, encre_alpha = 255;   /* foreColor */
static int fond = 0xFFFFFF;                        /* backColor, opaque */
static int epaisseur = 1;                          /* lineSize */
static int motif = 1;                              /* pattern */
static int plein = 0;                              /* filled */
static int sommets[MAX_SOMMETS][2], nb_sommets = 0;
static int nb_formes = 0, nb_ignores = 0;

static void ligne(HcLineKind k, int d, const char *t)
{
    (void)d;
    if (k == HC_ERR) fprintf(stderr, "[ERR] %s\n", t);
}

static void couleur(const char *v, int *rgb, int *alpha)
{
    int a = 255;
    int c = hc_color_from_name_alpha(v, &a);
    if (c == HC_COLOR_INHERIT) {
        fprintf(stderr, "apercu : couleur incomprise « %s », ignorée\n", v);
        return;
    }
    *rgb = c;
    if (alpha) *alpha = a;
}

static int vrai(const char *v) { return v && strcasecmp(v, "true") == 0; }

static void pose_globale(const char *nom, const char *v)
{
    if (!v) return;
    if (!strcasecmp(nom, "foreColor") || !strcasecmp(nom, "paintColor"))
        couleur(v, &encre, &encre_alpha);
    else if (!strcasecmp(nom, "backColor") || !strcasecmp(nom, "paintBackColor"))
        couleur(v, &fond, NULL);
    else if (!strcasecmp(nom, "lineSize")) {
        epaisseur = atoi(v);
        if (epaisseur < 1) epaisseur = 1;
        if (epaisseur > 8) epaisseur = 8;
    }
    else if (!strcasecmp(nom, "pattern")) motif = atoi(v);
    else if (!strcasecmp(nom, "filled"))  plein = vrai(v);
}

static const char *lis_globale(const char *nom)
{
    static char tampon[32];
    if (!strcasecmp(nom, "lineSize")) {
        snprintf(tampon, sizeof tampon, "%d", epaisseur);
        return tampon;
    }
    if (!strcasecmp(nom, "filled")) return plein ? "true" : "false";
    return NULL;
}

static void choisis(const char *nom)
{
    snprintf(outil, sizeof outil, "%s", nom ? nom : "");
    nb_sommets = 0;
}

static void rgba(int c, int a)
{
    fprintf(svg, "rgba(%d,%d,%d,%.3f)", (c >> 16) & 0xFF, (c >> 8) & 0xFF,
            c & 0xFF, a / 255.0);
}

/* Le style d'une forme : plein ou vide, et son cadre. */
static void style(void)
{
    fprintf(svg, " fill='");
    if (!plein)          fprintf(svg, "none");
    else if (motif == 1) rgba(fond, 255);
    else                 rgba(encre, encre_alpha);
    fprintf(svg, "' stroke='");
    if (plein) rgba(fond, 255);
    else       rgba(encre, encre_alpha);
    fprintf(svg, "' stroke-width='%d' stroke-linejoin='round'/>\n", epaisseur);
    nb_formes++;
}

static void trait(int x1, int y1, int x2, int y2)
{
    fprintf(svg, "<line x1='%d' y1='%d' x2='%d' y2='%d' stroke='",
            x1, y1, x2, y2);
    rgba(encre, encre_alpha);
    fprintf(svg, "' stroke-width='%d' stroke-linecap='round'/>\n", epaisseur);
    nb_formes++;
}

static void ignore(const char *geste)
{
    if (nb_ignores++ < 5)
        fprintf(stderr, "apercu : %s avec l'outil « %s », non rendu\n",
                geste, outil);
}

static void glisse(int x1, int y1, int x2, int y2, const char *mods)
{
    (void)mods;
    int x = x1 < x2 ? x1 : x2, y = y1 < y2 ? y1 : y2;
    int l = abs(x2 - x1), h = abs(y2 - y1);
    if (!strcmp(outil, "rectangle")) {
        fprintf(svg, "<rect x='%d' y='%d' width='%d' height='%d'", x, y, l, h);
        style();
    } else if (!strcmp(outil, "oval")) {
        fprintf(svg, "<ellipse cx='%g' cy='%g' rx='%g' ry='%g'",
                x + l / 2.0, y + h / 2.0, l / 2.0, h / 2.0);
        style();
    } else if (!strcmp(outil, "line") || !strcmp(outil, "polygon")) {
        trait(x1, y1, x2, y2);
    } else {
        ignore("drag");
    }
}

static void clic(int x, int y, const char *mods)
{
    (void)mods;
    if (strcmp(outil, "polygon") != 0) { ignore("click at"); return; }
    if (nb_sommets < MAX_SOMMETS) {
        sommets[nb_sommets][0] = x;
        sommets[nb_sommets][1] = y;
        nb_sommets++;
    }
}

static void double_clic(int x, int y, const char *mods)
{
    if (strcmp(outil, "polygon") != 0) { ignore("click twice at"); return; }
    clic(x, y, mods);
    fprintf(svg, plein ? "<polygon points='" : "<polyline points='");
    for (int i = 0; i < nb_sommets; i++)
        fprintf(svg, "%d,%d ", sommets[i][0], sommets[i][1]);
    fprintf(svg, "'");
    style();
    nb_sommets = 0;
}

static char *lis_fichier(const char *chemin)
{
    FILE *f = fopen(chemin, "rb");
    if (!f) return NULL;
    size_t cap = 4096, n = 0;
    char *s = malloc(cap);
    size_t lu;
    while (s && (lu = fread(s + n, 1, cap - n - 1, f)) > 0) {
        n += lu;
        if (n + 1 >= cap) {
            char *t = realloc(s, cap *= 2);
            if (!t) { free(s); s = NULL; }
            else s = t;
        }
    }
    fclose(f);
    if (s) s[n] = 0;
    return s;
}

int main(int argc, char **argv)
{
    if (argc != 3) {
        fprintf(stderr, "usage : apercu script.ht sortie.svg\n");
        return 2;
    }
    char *script = lis_fichier(argv[1]);
    if (!script) { perror(argv[1]); return 1; }
    svg = fopen(argv[2], "w");
    if (!svg) { perror(argv[2]); free(script); return 1; }
    fprintf(svg, "<svg xmlns='http://www.w3.org/2000/svg' width='%d' "
            "height='%d' viewBox='0 0 %d %d'>\n<rect width='%d' height='%d' "
            "fill='white'/>\n", LARGEUR, HAUTEUR, LARGEUR, HAUTEUR,
            LARGEUR, HAUTEUR);

    static HcHost h;
    h.line = ligne;
    h.global_set = pose_globale;
    h.global_get = lis_globale;
    h.choose_tool = choisis;
    h.drag = glisse;
    h.click_at = clic;
    h.click_twice_at = double_clic;
    hc_set_host(&h);

    Object *pile = hc_new_stack("Apercu");
    Object *bg = hc_new_background(pile, "Fond");
    Object *carte = hc_new_card(pile, bg, "Carte");
    Object *bouton = hc_new_button(carte, "Dessin");
    hc_set_current_card(carte);
    hc_set_script(bouton, script);
    hc_send(bouton, "mouseUp");

    fprintf(svg, "</svg>\n");
    fclose(svg);
    fprintf(stderr, "apercu : %d formes", nb_formes);
    if (nb_ignores) fprintf(stderr, ", %d gestes non rendus", nb_ignores);
    fprintf(stderr, " -> %s\n", argv[2]);
    hc_free(pile);
    free(script);
    return 0;
}
