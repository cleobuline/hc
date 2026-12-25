/* LE SLIDER : la tirette dans la carte, la treizième pièce de HC, demandée
 * par l'utilisatrice le 25 décembre (docs/projets/supercollider.md).
 *
 * Un slider est un bouton de style « slider ». Ce harnais tient :
 *   · ses réglages dans Contents, « start », « end », « step », « scale » —
 *     décidé par elle —, et ce qu'on y écrit de travers, qui s'ignore ;
 *   · « the thumbPosition », bornée, calée sur le pas, en octaves aussi ;
 *   · le geste : la prise, le saut, le glisser hors du bouton, couché et
 *     DEBOUT (la forme décide : « ça dépend de la géométrie ») ;
 *   · « scrollbarDrag », avec la valeur, seulement quand elle change ;
 *   · l'enregistrement, la copie, et que rien ne change pour les autres
 *     boutons. */
#include "hc_core.h"
#include "hc_file.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

static void ligne(HcLineKind k, int d, const char *t)
{ (void)d;
  if      (k == HC_MSG) printf("      %s\n", t ? t : "");
  else if (k == HC_ERR) printf("      [ERR] %s\n", t ? t : ""); }

static Object *carte, *b;
static int maj;                          /* Majuscule tenue */
static const char *touche(const char *n)
{ return !strcmp(n, "shiftKey") ? (maj ? "down" : "up") : NULL; }

static void val(const char *quoi)
{ char v[64]; hc_slider_valeur(b, v, sizeof v); printf("   %-34s %s\n", quoi, v); }

static void geste(const char *quoi, int x, int y, int appui)
{ int r = hc_slider_geste(b, x, y, appui); char v[64]; hc_slider_valeur(b, v, sizeof v);
  printf("   %-34s %s%s\n", quoi, v, r ? "" : "   (rien n'a bougé)"); }

static void dessin(const char *quoi)
{ int r[4], t[4]; hc_slider_dessin(b, r, t);
  printf("   %-20s rainure %d,%d %dx%d   tirette %d,%d %dx%d\n", quoi, r[0], r[1], r[2], r[3], t[0], t[1], t[2], t[3]); }

int main(void)
{
    static HcHost h;
    h.line = ligne;
    h.global_get = touche;
    hc_set_host(&h);
    Object *s = hc_new_stack("S"), *f = hc_new_background(s, "");
    carte = hc_new_card(s, f, "");
    b = hc_new_button(carte, "Volume");
    hc_set_current_card(carte);
    b->x = 100; b->y = 50; b->w = 212; b->h = 20; b->showname = 0;

    puts("== un bouton devient un slider : Contents se remplit ==");
    hc_do("put the thumbPosition of button \"Volume\"");
    hc_do("set the style of button \"Volume\" to \"slider\"");
    hc_do("put the contents of button \"Volume\"");
    hc_do("put the thumbPosition of button \"Volume\"");

    puts("\n== poser une valeur : bornée, calée, et sans message ==");
    hc_set_script(b, "on scrollbarDrag v\n  put \"tirée à\" && v && the thumbPosition of me\nend scrollbarDrag\n");
    hc_do("set the thumbPosition of button 1 to 42.4"); val("42.4, step 1");
    hc_do("set the thumbPosition of button 1 to 500");  val("500");
    hc_do("set the thumbPosition of button 1 to -3");   val("-3");
    hc_do("set the thumbPosition of button 1 to \"fort\"");
    hc_do("add 7 to x");
    hc_do("put 3 into line 1 of button 1");

    puts("\n== Contents, dans tous les sens ==");
    static const char *const C[] = {
        "start 20\nend 2000\nstep 10", "end 1\nstart 0", "START: 5\r\nEnd = 10\r\nstep .5",
        "start 10\nend -10\nstep 4", "start 0\nend 0", "bla\nstart\nend x\nstep 0", "",
        "start 20\nend 20000\nscale octaves", "start 0\nend 100\nscale octaves" };
    for (unsigned i = 0; i < sizeof C / sizeof *C; i++) {
        hc_set_field_text(b, C[i]);
        printf(" %u.\n", i + 1);
        geste("   tout au début", 100, 60, 1);  geste("   tout au bout", 400, 60, 0);
        geste("   au milieu", 206, 60, 0);      geste("   au quart", 156, 60, 0);
        geste("   un point plus loin", 157, 60, 0);
    }

    puts("\n== la prise : la tirette ne saute pas sous le doigt ==");
    hc_set_field_text(b, "start 0\nend 200\nstep 1");
    hc_slider_pose(b, 100); dessin("à 100");
    geste("pris sur son bord", 201, 60, 1);
    geste("tiré de 10 points", 211, 60, 0);
    geste("ailleurs : elle y va", 120, 60, 1);

    puts("\n== debout : le maximum en haut ==");
    b->w = 24; b->h = 126; b->showname = 1; dessin("avec son nom");
    b->showname = 0; b->h = 112; dessin("sans");
    geste("en haut", 110, 40, 1);
    geste("en bas", 110, 400, 0);
    geste("au milieu", 110, 106, 0);

    puts("\n== minuscule, et désactivé ==");
    b->w = 3; b->h = 2; dessin("3 x 2");
    b->w = 212; b->h = 20; b->enabled = 0;
    geste("désactivé", 300, 60, 1);
    b->enabled = 1;

    puts("\n== enregistré, relu, copié ==");
    hc_set_field_text(b, "start 0\nend 1\nstep .05"); hc_slider_pose(b, .35);
    Object *autre = hc_new_button(carte, "Ordinaire");
    (void)autre;
    const char *F = "/tmp/hc_slider.stack";
    hc_save(s, F);
    FILE *fi = fopen(F, "r"); char l[256];
    while (fi && fgets(l, sizeof l, fi)) if (!strncmp(l, "slider", 6)) printf("   fichier : %s", l);
    if (fi) fclose(fi);
    Object *r = hc_load(F), *rb = NULL;
    for (int i = 0; r && i < r->nparts; i++) if (r->parts[i]->type == OBJ_CARD) rb = r->parts[i]->parts[0];
    char v[64] = "?"; if (rb) hc_slider_valeur(rb, v, sizeof v);
    printf("   relu : %s, slider %s\n", v, rb && hc_est_slider(rb) ? "oui" : "NON");
    hc_free(r); remove(F);
    hc_copy_part(b);
    Object *c = hc_paste_part(carte); hc_slider_valeur(c, v, sizeof v); printf("   copié : %s\n", v);

    puts("\n== le rotator : le même Contents, en rond ==");
    hc_do("set the style of button \"Volume\" to rotator");
    hc_do("put the style of button \"Volume\" && the thumbPosition of button \"Volume\"");
    b->x = 100; b->y = 50; b->w = 60; b->h = 74;
    hc_set_field_text(b, "start 0\nend 100\nstep 1");
    for (int n = 0; n < 2; n++) for (int t = 0; t <= 100; t += 50) {
        double g[5];
        b->showname = n; hc_slider_pose(b, t); hc_rotator_dessin(b, g);
        printf("   nom %d, à %3d : centre %.1f,%.1f anneau %.1f bouton %.1f angle %.0f\n", n, t, g[0], g[1], g[2], g[3], g[4]);
    }
    hc_slider_pose(b, 50);
    geste("l'appui ne saute pas", 105, 55, 1);
    geste("30 points plus haut", 105, 25, 0);
    geste("30 points à droite", 135, 25, 0);
    maj = 1; geste("Majuscule : 30 de moins, fin", 105, 25, 0);
    geste("et retour", 135, 25, 0); maj = 0;
    geste("bien trop bas", 135, 900, 0);
    geste("et il remonte aussitôt", 135, 885, 0);
    hc_set_field_text(b, "start 0\nend 100\nstep 25"); hc_slider_pose(b, 0);
    hc_slider_geste(b, 100, 100, 1);
    for (int y = 99; y >= 60; y--) hc_slider_geste(b, 100, y, 0);
    val("40 petits gestes, step 25");
    puts("   -- tourner en rond, step 1, le centre en 130,80 --");
    b->x = 100; b->y = 50; b->w = 60; b->h = 60; b->showname = 0;
    hc_set_field_text(b, "start 0\nend 270\nstep 1");
    hc_set_script(b, "");
    static const struct { const char *nom; int depart, tour, r, v; } T[] = {
        { "d'en haut, un demi-tour en horloge", 0, 180, 22, 0 },   { "de droite, un quart, en horloge", 90, 90, 22, 0 },
        { "de droite, un quart, à l'envers", 90, -90, 22, 200 },   { "d'en bas, un tour, en horloge", 180, 360, 30, 0 },
        { "un petit cercle, au doigt", 45, 200, 12, 20 },          { "un large, hors du bouton", 0, 180, 55, 0 } };
    for (unsigned i = 0; i < sizeof T / sizeof *T; i++) {
        hc_slider_pose(b, T[i].v);
        for (int k = 0; k <= 30; k++) {
            double a = (T[i].depart + T[i].tour * k / 30.0) * 3.14159265358979 / 180;
            hc_slider_geste(b, (int)floor(130 + T[i].r * sin(a) + .5), (int)floor(80 - T[i].r * cos(a) + .5), !k);
        }
        char v[64]; hc_slider_valeur(b, v, sizeof v);
        printf("   %-36s %3d + %4d : %s\n", T[i].nom, T[i].v, T[i].tour, v);
    }
    puts("   -- et tout droit, rien n'a changé --");
    static const struct { const char *nom; int x0, y0, x1, y1; } D[] = {
        { "de droite, vers le haut", 150, 90, 150, 15 },  { "de gauche, vers le haut", 110, 90, 110, 15 },
        { "devant le centre, vers le haut", 134, 140, 134, 65 }, { "en travers", 100, 110, 150, 85 } };
    for (unsigned i = 0; i < sizeof D / sizeof *D; i++) {
        hc_slider_pose(b, 0);
        for (int k = 0; k <= 15; k++)                       /* une main un peu tremblante */
            hc_slider_geste(b, D[i].x0 + (D[i].x1 - D[i].x0) * k / 15 + (k % 3 - 1) * (k < 15 && k), D[i].y0 + (D[i].y1 - D[i].y0) * k / 15, !k);
        char v[64]; hc_slider_valeur(b, v, sizeof v);
        printf("   %-36s 75 points, 135 : %s\n", D[i].nom, v);
    }
    { double g[5]; b->w = 3; b->h = 2; hc_rotator_dessin(b, g); printf("   3 x 2 : anneau %.1f bouton %.1f\n", g[2], g[3]); }
    b->w = 212; b->h = 20; b->showname = 0;
    hc_do("set the style of button \"Volume\" to slider");
    hc_set_field_text(b, "start 0\nend 1\nstep .05"); hc_slider_pose(b, .35);

    puts("\n== un script qui se corrige pendant le geste ==");
    hc_set_script(b, "on scrollbarDrag v\n  if v > .5 then set the thumbPosition of me to .5\n  put the thumbPosition of me\nend scrollbarDrag\n");
    geste("tiré à fond", 400, 60, 1);

    puts("\n== un script qui supprime son slider ==");
    hc_set_script(b, "on scrollbarDrag v\n  put \"adieu\"\n  delete me\nend scrollbarDrag\n");
    hc_slider_geste(b, 100, 60, 1);
    hc_free(s);
    return 0;
}
