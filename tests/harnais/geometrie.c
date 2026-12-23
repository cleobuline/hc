/* Poser un bord ou un coin DÉPLACE l'objet ; poser la largeur ou la hauteur
 * garde son CENTRE. Les six premières lignes sont mesurées DANS HYPERCARD
 * (Basilisk II) par l'utilisatrice, le 23 décembre : docs/mesures/geometrie.txt.
 * HC étirait l'objet dans les six cas. */
#include "hc_core.h"
#include <stdio.h>
#include <string.h>

static int faux;
static Object *b, *f;

static void ma_ligne(HcLineKind k, int d, const char *t)
{ (void)d; if (k == HC_ERR) printf("   %s\n", t); }

static void essai(Object *o, const char *qui, const char *prop, const char *val,
                  int g, int h, int d, int bas)
{
    char s[200];
    snprintf(s, sizeof s, "set the rect of %s to \"100,100,200,150\"", qui);
    hc_do(s);
    snprintf(s, sizeof s, "set the %s of %s to \"%s\"", prop, qui, val);
    hc_do(s);
    int ok = o->x == g && o->y == h && o->x + o->w == d && o->y + o->h == bas;
    if (!ok) faux++;
    printf("   %-12s %-8s → %d,%d,%d,%d%s\n", prop, val,
           o->x, o->y, o->x + o->w, o->y + o->h, ok ? "" : "   FAUX");
}

static void tous(Object *o, const char *qui)
{
    essai(o, qui, "bottom",      "300",     100, 250, 200, 300);
    essai(o, qui, "right",       "300",     200, 100, 300, 150);
    essai(o, qui, "topLeft",     "50,60",    50,  60, 150, 110);
    essai(o, qui, "bottomRight", "300,280", 200, 230, 300, 280);
    essai(o, qui, "width",       "40",      130, 100, 170, 150);
    essai(o, qui, "height",      "20",      100, 115, 200, 135);
}

int main(void)
{
    setbuf(stdout, NULL);
    static HcHost h; memset(&h, 0, sizeof h); h.line = ma_ligne; hc_set_host(&h);
    Object *st = hc_new_stack("P");
    Object *bg = hc_new_background(st, "F");
    Object *c  = hc_new_card(st, bg, "A");
    hc_set_current_card(c);
    b = hc_new_button(c, "T");
    f = hc_new_field(c, "C");

    puts("== un bouton, mesuré dans HyperCard ==");
    tous(b, "card button \"T\"");
    puts("== un champ : même règle, NON MESURÉ ==");
    tous(f, "card field \"C\"");
    puts("== les voisins ==");
    essai(b, "card button \"T\"", "botRight", "300,280", 200, 230, 300, 280);
    essai(b, "card button \"T\"", "top",      "50",      100,  50, 200, 100);
    essai(b, "card button \"T\"", "left",     "50",       50, 100, 150, 150);
    essai(b, "card button \"T\"", "width",    "-5",      150, 100, 150, 150);
    essai(b, "card button \"T\"", "bottom",   "patate",  100, 100, 200, 150);

    puts("== une carte garde l'ancienne règle : c'est la pile qu'on taille ==");
    hc_do("set the rect of this card to \"0,0,512,342\"");
    hc_do("set the width of this card to 640");
    hc_do("set the height of this card to 400");
    printf("   largeur, hauteur   → %d,%d,%d,%d\n", st->x, st->y, st->w, st->h);
    if (st->x || st->y || st->w != 640 || st->h != 400) faux++;
    hc_do("set the bottomRight of this card to \"512,342\"");
    printf("   bottomRight        → %d,%d,%d,%d\n", st->x, st->y, st->w, st->h);
    if (st->x || st->y || st->w != 512 || st->h != 342) faux++;

    printf("\n%s\n", faux ? "IL Y A DES FAUX" : "tout est juste");
    hc_free(st);
    return faux != 0;
}
