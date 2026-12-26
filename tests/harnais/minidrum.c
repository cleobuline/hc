/* minidrum — LA BOÎTE À RYTHMES, MONTÉE PAR LE CODE.
 *
 * Demandée le 25 décembre par « oliveeee », un batteur, sur l'IRC de
 * l'utilisatrice, devant MinSynth (« t'as pas une version avec des pad ? »),
 * et décidée par elle : « on fait miniDrum ? ». Dix pads, un séquenceur de
 * seize pas, quatre rotators. Aucun fichier de son : tout vient de « play
 * wave », les frappes de hc_onde.h. Le script est dans
 * donnees/minidrum_pile.txt.
 *
 *     minidrum pile.txt                  les essais
 *     minidrum pile.txt MiniDrum.stack   la pile du site et du DMG */
#include "hc_core.h"
#include "hc_file.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static Object *c;
static int g_ondes, g_ticks, g_fin;
static char g_dernieres[400];

static void ligne(HcLineKind k, int d, const char *t)
{ (void)d; if (k == HC_ERR) printf("   [ERR] %s\n", t ? t : ""); else if (k == HC_MSG) printf("   %s\n", t ? t : ""); }

static void coupe(void) {}
static void onde(const float *t, int n, double hz, double attaque, double chute)
{
    (void)t; (void)attaque;
    g_ondes++;
    size_t l = strlen(g_dernieres);
    snprintf(g_dernieres + l, sizeof g_dernieres - l, " %d@%.0f/%.0fms", n, hz, chute * 1000);
}

/* Une horloge à nous : chaque lecture avance d'un quart de tick. Au bout, le
 * bouton Stop est « cliqué ». */
static const char *lit(const char *nom)
{
    static char r[32];
    if (!strcasecmp(nom, "ticks")) { snprintf(r, sizeof r, "%d", ++g_ticks / 4); return r; }
    if (!strcasecmp(nom, "keysDown")) return "";
    if (!strcasecmp(nom, "mouse")) return "up";
    if (!strcasecmp(nom, "mouseClick")) return g_fin && g_ticks / 4 > g_fin ? "true" : "false";
    if (!strcasecmp(nom, "clickLoc") || !strcasecmp(nom, "mouseLoc")) return "60,330";
    return NULL;
}

static Object *bouton(const char *nom, const char *style, int x, int y, int w, int h,
                      const char *fond, const char *trait, const char *script)
{
    Object *b = hc_new_button(c, nom);
    char q[160];
    b->x = x; b->y = y; b->w = w; b->h = h;
    b->showname = 1;
    b->autohilite = 0;
    b->textsize = 13;
    free(b->style);
    b->style = strdup(style);
    if (script) hc_set_script(b, script);
    snprintf(q, sizeof q, "set the backColor of button \"%s\" to \"%s\"", nom, fond);
    hc_do(q);
    snprintf(q, sizeof q, "set the foreColor of button \"%s\" to \"%s\"", nom, trait);
    hc_do(q);
    return b;
}

static void champ(const char *nom, int y, int h, int taille, int style, const char *coul, const char *texte)
{
    Object *f = hc_new_field(c, nom);
    char q[160];
    f->x = 0; f->y = y; f->w = 640; f->h = h;
    f->textsize = taille; f->textstyle = style; f->text_align = 1;
    f->locktext = 1;
    free(f->style);
    f->style = strdup("transparent");
    hc_set_field_text(f, texte);
    snprintf(q, sizeof q, "set the textColor of line 1 to 2 of card field \"%s\" to \"%s\"", nom, coul);
    hc_do(q);
}

static Object *pile(const char *script)
{
    Object *s = hc_new_stack("MiniDrum"), *f = hc_new_background(s, "");
    s->w = 640; s->h = 510;
    c = hc_new_card(s, f, "Drums");
    hc_set_current_card(c);
    hc_set_script(c, script);
    bouton("Panel", "rectangle", 0, 0, 640, 510, "38,40,46", "38,40,46", NULL)->showname = 0;
    champ("Title", 6, 30, 20, HC_BOLD, "240,240,235", "MiniDrum");

    static const struct { const char *nom, *coul; } P[] = {
        { "Kick", "200,60,50" }, { "Snare", "225,120,40" }, { "Clap", "225,180,50" },
        { "Closed Hat", "120,170,70" }, { "Open Hat", "70,160,110" }, { "Low Tom", "60,140,175" },
        { "High Tom", "75,110,200" }, { "Cowbell", "125,90,195" }, { "Rim", "175,80,170" },
        { "Crash", "200,75,120" } };
    for (int i = 0; i < 10; i++) {
        char t[80];
        snprintf(t, sizeof t, "on mouseDown\n  tap\nend mouseDown\n");
        bouton(P[i].nom, "roundRect", 20 + i % 5 * 121, i < 5 ? 142 : 40, 116, 94,
               P[i].coul, "20,20,24", t);
        char q[160];
        snprintf(q, sizeof q, "set the hiliteColor of button \"%s\" to \"255,255,235\"", P[i].nom);
        hc_do(q);
    }
    for (int i = 0; i < 10; i++) {             /* le rythme de chaque pad, sous son nom */
        char nom[8];
        snprintf(nom, sizeof nom, "strip%d", i + 1);
        bouton(nom, "polygon", 28 + i % 5 * 121, i < 5 ? 216 : 114, 100, 12,
               "255,255,250", "255,255,250", "on mouseDown\n  tap\nend mouseDown\n")->showname = 0;
    }
    for (int i = 0; i < 16; i++) {
        char nom[8], q[160];
        snprintf(nom, sizeof nom, "s%d", i + 1);
        bouton(nom, "roundRect", 20 + (int)(i * 37.6), 252, 34, 50, "88,38,36", "20,20,24",
               "on mouseDown\n  tap\nend mouseDown\n")->showname = 0;
        snprintf(q, sizeof q, "set the hiliteColor of button \"%s\" to \"110,255,150\"", nom);
        hc_do(q);
    }
    bouton("Play", "roundRect", 20, 314, 110, 34, "70,170,90", "250,250,245",
           "on mouseDown\n  playStop\nend mouseDown\n");
    static const char *const R[] = { "Rock", "Disco", "Hip-hop", "Samba", "Clear" };
    for (int i = 0; i < 5; i++)
        bouton(R[i], "roundRect", 140 + i * 97, 314, 92, 34, "75,78,88", "235,235,230",
               "on mouseDown\n  tap\nend mouseDown\n");
    champ("Says", 354, 18, 12, 0, "215,215,210", "");
    static const struct { const char *nom, *bornes, *coul; int v; } K[] = {
        { "Tempo", "start 60\nend 200\nstep 1", "240,130,35", 112 },
        { "Swing", "start 0\nend 60\nstep 1", "245,205,50", 0 },
        { "Tune", "start -12\nend 12\nstep 1", "90,170,240", 0 },
        { "Decay", "start 30\nend 300\nstep 5", "120,210,120", 100 } };
    for (int i = 0; i < 4; i++) {
        char q[160];
        Object *b = bouton(K[i].nom, "rotator", 147 + i * 92, 376, 78, 88, "62,65,74", "225,225,220",
                           "on scrollbarDrag v\n  readKnobs\nend scrollbarDrag\n");
        b->textsize = 11;
        hc_set_field_text(b, K[i].bornes);
        snprintf(q, sizeof q, "set the hiliteColor of button \"%s\" to \"%s\"", K[i].nom, K[i].coul);
        hc_do(q);
        snprintf(q, sizeof q, "set the thumbPosition of button \"%s\" to %d", K[i].nom, K[i].v);
        hc_do(q);
    }
    champ("Keys", 472, 34, 11, HC_ITALIC, "165,165,160",
          "Computer keys: W X C V B for the bottom row (Z on a QWERTY keyboard),\n"
          "Q S D F G for the top one (A on QWERTY), space to play and stop.");
    hc_send(c, "openCard");
    return s;
}

int main(int argc, char **argv)
{
    static HcHost h;
    static char script[40000];
    if (argc < 2) { puts("minidrum pile.txt [MiniDrum.stack]"); return 1; }
    FILE *f = fopen(argv[1], "rb");
    if (!f) return 1;
    script[fread(script, 1, sizeof script - 1, f)] = '\0';
    fclose(f);
    h.line = ligne;
    hc_set_host(&h);
    if (argc > 2) return hc_save(pile(script), argv[2]) != 0;

    h.global_get = lit;
    h.play_wave = onde;
    h.stop_sound = coupe;
    puts("== les dix pads : ce que chacun joue ==");
    Object *s = pile(script);
    static const char *const N[] = { "Kick", "Snare", "Clap", "Closed Hat", "Open Hat", "Low Tom", "High Tom", "Cowbell", "Rim", "Crash" };
    for (int i = 0; i < 10; i++) {
        char q[64];
        g_dernieres[0] = '\0';
        snprintf(q, sizeof q, "send \"pad %d\" to this card", i + 1);
        hc_do(q);
        printf("   %-11s%s\n", N[i], g_dernieres);
    }
    puts("== les rythmes, et une case qu'on touche ==");
    hc_do("global gPats, gSel");
    hc_do("send \"preset Disco\" to this card");
    hc_do("put the number of lines of the points of button \"strip1\" && the number of lines of the points of button \"strip2\"");
    hc_do("put line 5 of gPats");
    hc_do("send \"pad 5\" to this card");
    hc_do("send \"toggle 1\" to this card");
    hc_do("put line 5 of gPats");
    hc_send_arg(c, "touched", "40,270");
    hc_do("put line 5 of gPats");
    hc_send_arg(c, "touched", "619,270");
    hc_do("put line 5 of gPats");

    puts("== le séquenceur : deux mesures à 120, puis Stop ==");
    g_ondes = 0;
    int t0 = g_ticks / 4;
    g_fin = t0 + 235;                         /* 32 pas de 7,5 ticks : 240 */
    hc_do("send playStop to this card");
    printf("   %d ondes, attendu 2 fois 56 ; arrêté après %d ticks ou presque\n",
           g_ondes, (g_ticks / 4 - t0) / 10 * 10);
    g_fin = 0;
    hc_do("put (there is a button \"Play\") && the hilite of button \"s1\" && the hilite of button \"s16\"");
    hc_free(s);
    return 0;
}
