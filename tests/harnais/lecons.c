/* lecons — LE MANUEL DU SYNTHÉTISEUR, EN PILE, UNE CARTE PAR IDÉE.
 *
 * Voulu par l'utilisatrice le 26 décembre, en relisant le script de MinSynth :
 * « soit une pile avec des samples, soit un manuel détaillé ». Les deux : on
 * lit trois phrases, on écoute, on change un nombre du petit script de la
 * carte. En français et en anglais, avec des mots pour un enfant de dix ans.
 *
 *     lecons pile.txt                       les essais
 *     lecons pile.txt SoundLessons.stack    la pile
 *
 * pile.txt : #script, puis pour chaque carte #card, #extra, #title.en,
 * #title.fr, #text.en, #text.fr, #code. */
#include "hc_core.h"
#include "hc_file.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static Object *c;
static int g_bruit = 1;
static const char *g_ou = "0,0";

static void ligne(HcLineKind k, int d, const char *t)
{ (void)d; if (k == HC_ERR) printf("   [ERR] %s\n", t ? t : ""); }
static const char *lit(const char *n)
{
    if (!strcmp(n, "clickLoc") || !strcmp(n, "mouseLoc")) return g_ou;
    if (!strcmp(n, "mouseV")) return strchr(g_ou, ',') + 1;
    return NULL;
}
static void coupe(void) { if (g_bruit) puts("      hôte : play stop"); }
static void onde(const float *t, int n, double hz, double attaque, double chute)
{
    printf("      hôte : %d points à %g, %g s / %g s :", n, hz, attaque, chute);
    for (int i = 0; i < 8; i++) printf(" %.0f", 100 * (double)t[i * n / 8]);
    puts("");
}

static void fais(const char *f, ...)
{
    char q[600];
    va_list a;
    va_start(a, f);
    vsnprintf(q, sizeof q, f, a);
    va_end(a);
    hc_do(q);
}

static Object *bouton(const char *nom, const char *style, int x, int y, int w, int h,
                      int montre, const char *script)
{
    Object *b = hc_new_button(c, nom);
    b->x = x; b->y = y; b->w = w; b->h = h;
    b->showname = montre;
    b->autohilite = 0;
    free(b->style);
    b->style = strdup(style);
    if (script) hc_set_script(b, script);
    return b;
}

static Object *champ(const char *nom, int x, int y, int w, int h, int taille, int gras, const char *texte)
{
    Object *f = hc_new_field(c, nom);
    f->x = x; f->y = y; f->w = w; f->h = h;
    f->textsize = taille; f->textstyle = gras ? HC_BOLD : 0;
    f->locktext = 1;
    free(f->style);
    f->style = strdup("transparent");
    hc_set_field_text(f, texte ? texte : "");
    return f;
}

static void cache(const char *nom, const char *texte)
{ champ(nom, 0, 0, 20, 20, 12, 0, texte)->visible = 0; }

static const char TIRE[] = "on mouseDown\n  grabDot\nend mouseDown\n\n"
    "on mouseStillDown\n  pullDot\nend mouseStillDown\n\non mouseUp\n  play stop\nend mouseUp\n";

/* Une carte. `p` : ses morceaux, dans l'ordre de NOMS. */
enum { EXTRA, TITRE_EN, TITRE_FR, TEXTE_EN, TEXTE_FR, CODE, NP };
static const char *const NOMS[NP] = { "extra", "title.en", "title.fr", "text.en", "text.fr", "code" };

static void carte(Object *s, Object *fond, char p[NP][2000], int k, int n)
{
    c = hc_new_card(s, fond, "");
    hc_set_current_card(c);
    champ("Title", 20, 10, 500, 32, 22, 1, "");
    champ("Text", 20, 44, 600, 88, 14, 0, "");
    for (int i = TITRE_EN; i <= TEXTE_FR; i++) cache(NOMS[i], p[i]);
    cache("original", p[CODE]);

    int dots = !strcmp(p[EXTRA], "dots");
    bouton("Screen", "roundRect", 20, 136, 600, 122, 0, dots ? TIRE : NULL);
    bouton("Wave", "polygon", 30, 140, 580, 114, 0, dots ? TIRE : NULL);
    fais("set the backColor of card button \"Screen\" to \"20,40,30\"");
    fais("set the backColor of card button \"Wave\" to \"90,255,140\"");
    fais("set the foreColor of card button \"Wave\" to \"90,255,140\"");
    if (dots)
        for (int i = 1; i <= 8; i++) {
            char nom[16];
            snprintf(nom, sizeof nom, "dot%d", i);
            bouton(nom, "oval", 0, 0, 18, 18, 0, TIRE);
            fais("set the backColor of card button \"%s\" to \"255,215,40\"", nom);
        }
    if (!strcmp(p[EXTRA], "speed")) {
        Object *b = bouton("Speed", "slider", 20, 262, 290, 34, 0,
                           "on scrollbarDrag v\n  speed v\nend scrollbarDrag\n\non mouseUp\n  play stop\nend mouseUp\n");
        hc_set_field_text(b, "start 55\nend 1760\nscale octaves");
        fais("set the hiliteColor of card button \"Speed\" to \"255,120,40\"");
        fais("set the thumbPosition of card button \"Speed\" to 440");
        champ("Says", 322, 270, 300, 20, 12, 0, "");
    }

    Object *f = champ("Script", 20, 302, 600, 82, 14, 0, p[CODE]);
    f->locktext = 0;
    free(f->style);
    f->style = strdup("rectangle");
    fais("set the textFont of card field \"Script\" to \"Courier\"");

    Object *e = bouton("Listen", "roundRect", 20, 394, 190, 42, 1,
        "on mouseDown\n  set the hilite of me to true\n  listen\nend mouseDown\n\n"
        "on mouseUp\n  set the hilite of me to false\n  play stop\nend mouseUp\n");
    e->textsize = 16; e->textstyle = HC_BOLD;
    Object *r = bouton("Put back", "roundRect", 222, 401, 90, 28, 1, "on mouseUp\n  putBack\nend mouseUp\n");
    Object *l = bouton("Language", "roundRect", 535, 10, 85, 26, 1, "on mouseUp\n  otherLanguage\nend mouseUp\n");
    r->autohilite = l->autohilite = 1;
    bouton("<", "roundRect", 440, 394, 56, 42, 1, "on mouseUp\n  go to previous card\nend mouseUp\n")->autohilite = 1;
    bouton(">", "roundRect", 564, 394, 56, 42, 1, "on mouseUp\n  go to next card\nend mouseUp\n")->autohilite = 1;
    char t[60];
    snprintf(t, sizeof t, "%d / %d", k, n);
    champ("Page", 498, 406, 64, 20, 14, 0, t)->text_align = 1;
    snprintf(t, sizeof t, "%d %d %d", e->id, r->id, l->id);
    cache("ids", t);
    hc_send(c, "openCard");
}

static Object *pile(char *texte)
{
    Object *s = hc_new_stack("Sound Lessons"), *fond = hc_new_background(s, "");
    s->w = 640; s->h = 448;
    char *q = strstr(texte, "\n#card");
    if (strncmp(texte, "#script\n", 8) || !q) { puts("pile.txt : #script, puis #card"); exit(1); }
    int n = 0;
    for (char *t = q; t; t = strstr(t + 1, "\n#card")) n++;
    *q = '\0';
    hc_set_script(s, texte + 8);
    static char p[NP][2000];
    for (int k = 1; k <= n; k++) {
        char *suite = strstr(q + 1, "\n#card");
        if (suite) *suite = '\0';
        memset(p, 0, sizeof p);
        for (char *t = strstr(q + 1, "\n#"); t; ) {
            char *mot = t + 2;
            t = strstr(mot, "\n#");
            if (t) *t = '\0';
            for (int i = 0; i < NP; i++) {
                size_t l = strlen(NOMS[i]);
                if (strncmp(mot, NOMS[i], l) || (mot[l] != '\n' && mot[l] != ' ')) continue;
                snprintf(p[i], sizeof p[i], "%s", mot + l + 1);
                size_t z = strlen(p[i]);
                while (z && p[i][z - 1] == '\n') p[i][--z] = '\0';
            }
        }
        carte(s, fond, p, k, n);
        q = suite;
    }
    hc_do("go to first card");
    c = hc_current_card();
    return s;
}

static void montre(const char *quoi)
{
    for (int i = 0; i < c->nparts; i++)
        if (!strcmp(c->parts[i]->name, quoi)) { printf("   %s : %s\n", quoi, hc_field_text(c->parts[i])); return; }
    printf("   %s : ABSENT\n", quoi);
}

int main(int argc, char **argv)
{
    static HcHost h;
    static char texte[60000];
    if (argc < 2) { puts("lecons pile.txt [SoundLessons.stack]"); return 1; }
    FILE *f = fopen(argv[1], "rb");
    if (!f) return 1;
    texte[fread(texte, 1, sizeof texte - 1, f)] = '\0';
    fclose(f);
    h.line = ligne;
    h.global_get = lit;
    hc_set_host(&h);
    if (argc > 2) return hc_save(pile(texte), argv[2]) != 0;

    h.play_wave = onde;
    h.stop_sound = coupe;
    g_bruit = 0;
    Object *s = pile(texte);
    g_bruit = 1;
    puts("== chaque carte : on écoute ==");
    Object *premiere = c;
    do {
        montre("Title");
        for (int i = 0; i < c->nparts; i++)
            if (!strcmp(c->parts[i]->name, "Listen")) { hc_send(c->parts[i], "mouseDown"); hc_send(c->parts[i], "mouseUp"); break; }
        g_bruit = 0;
        hc_do("go to next card");
        g_bruit = 1;
        c = hc_current_card();
    } while (c != premiere);

    puts("== le point jaune : on le tire, le script suit ==");
    g_ou = "175,196";
    fais("send mouseDown to card button \"dot3\"");
    g_ou = "178,236";
    fais("send mouseStillDown to card button \"dot3\"");
    fais("send mouseUp to card button \"dot3\"");
    montre("Script");
    fais("send putBack to this card");
    montre("Script");

    puts("== le curseur, et l'autre langue ==");
    hc_do("go to next card");
    c = hc_current_card();
    fais("send \"scrollbarDrag 880\" to card button \"Speed\"");
    montre("Script");
    montre("Says");
    fais("send otherLanguage to this card");
    montre("Title");
    montre("Says");
    hc_free(s);
    return 0;
}
