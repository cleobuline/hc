/* PEINDRE NE SALIT PAS TOUT L'ÉCRAN.
 *
 * « drag » et « click at » marquaient l'écran entier à refaire
 * (g_visual_dirty), quel que soit l'outil. Avec un outil de peinture,
 * c'est l'hôte qui dessine ET qui marque la zone peinte : l'appli Mac
 * invalide le rectangle du trait, HC-Web peint droit dans sa toile. Le
 * marquage global du noyau faisait refaire la carte entière jusqu'à
 * soixante fois par seconde pendant un tracé. MESURÉ par l'utilisatrice
 * le 6 décembre sur le tore de surfaces.stack : DANS HC (l'application),
 * 33 ticks sous « lock screen » et 256 sans.
 *
 * Ce harnais vérifie la règle (outil_peint_en_main, hc_core.c) :
 *
 *   — un outil de peinture en main : ni drag ni click at ne salissent
 *     l'écran entier ; l'hôte, lui, reçoit bien chaque geste ;
 *   — Browse, Bouton, Champ : ils le salissent, comme avant — un clic y
 *     allume un bouton, un glissement y déplace un objet ;
 *   — les deux façons dont les hôtes nomment l'outil : « line » (l'appli
 *     Mac) et « line tool » (HC-Web) ;
 *   — un hôte qui ne dit pas son outil : on salit, comme avant. */
#include "hc_core.h"
#include <stdio.h>
#include <string.h>
#include <strings.h>

static char g_outil[32] = "browse";
static int g_reponds = 1;            /* l'hôte dit-il son outil ? */
static int g_drags, g_clics;

static const char *mon_global(const char *nom)
{
    if (g_reponds && nom && !strcasecmp(nom, "tool")) return g_outil;
    return NULL;
}
static void mon_drag(int x1, int y1, int x2, int y2, const char *m)
{ (void)x1; (void)y1; (void)x2; (void)y2; (void)m; g_drags++; }
static void mon_clic(int x, int y, const char *m)
{ (void)x; (void)y; (void)m; g_clics++; }
static void ma_ligne(HcLineKind k, int d, const char *t) { (void)k; (void)d; (void)t; }

static Object *b;
static void joue(const char *corps)
{
    char s[600];
    snprintf(s, sizeof s, "on t\n%s\nend t\n", corps);
    hc_set_script(b, s);
    hc_send(b, "t");
}

/* Un drag, puis un click at, avec l'outil donné : ce que l'écran devient. */
static void essai(const char *outil, int reponds)
{
    snprintf(g_outil, sizeof g_outil, "%s", outil);
    g_reponds = reponds;
    g_drags = g_clics = 0;

    (void)hc_take_visual_dirty();
    joue("  drag from 10,10 to 60,40");
    int sale_drag = hc_take_visual_dirty();

    joue("  click at 300,200");
    int sale_clic = hc_take_visual_dirty();

    printf("   %-12s %s : drag salit %d, click salit %d (gestes reçus : %d drag, %d clic)\n",
           reponds ? outil : "(muet)", reponds ? "        " : "sans outil",
           sale_drag, sale_clic, g_drags, g_clics);
}

int main(void)
{
    setbuf(stdout, NULL);
    static HcHost h;
    memset(&h, 0, sizeof h);
    h.line = ma_ligne;
    h.global_get = mon_global;
    h.drag = mon_drag;
    h.click_at = mon_clic;
    hc_set_host(&h);
    Object *st = hc_new_stack("T");
    hc_register_stack(st);
    Object *bg = hc_new_background(st, "F");
    Object *c = hc_new_card(st, bg, "U");
    b = hc_new_button(c, "B");
    hc_set_current_card(c);

    printf("── outils de peinture : l'écran n'est pas sali, l'hôte reçoit le geste\n");
    essai("line", 1);
    essai("line tool", 1);
    essai("brush", 1);
    essai("pencil", 1);
    essai("rectangle", 1);
    essai("select", 1);
    printf("   (attendu : 0 et 0, un drag et un clic reçus à chaque ligne)\n");

    printf("\n── outils d'objet et Browse : l'écran est sali, comme avant\n");
    essai("browse", 1);
    essai("browse tool", 1);
    essai("button", 1);
    essai("field", 1);
    printf("   (attendu : 1 et 1)\n");

    printf("\n── un hôte qui ne dit pas son outil : sali, comme avant\n");
    essai("", 0);
    essai("", 1);
    printf("   (attendu : 1 et 1)\n");

    hc_unregister_stack(st);
    hc_free(st);
    return 0;
}
