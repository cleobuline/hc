/* formesduguide.c — Quatre formes du « HyperCard Script Language Guide » que
 * le vérificateur refusait, relevées sur un lot de 23 piles réelles de
 * 1988-1993 (freewares d'un même auteur, et « Audio Help » d'Apple, livrée
 * avec HyperCard Player 2.2). Toutes quatre sont écrites au guide :
 *
 *   1. les notes POINTÉES de « play » : « play diala cw. cw. » — chapitre 10,
 *      « Play » : « You can use a period ( . ) or numeral 3 following
 *      duration to specify a dotted or triplet note » ;
 *   2. « unlock screen with visual effect zoom in » — « zoom in » et « zoom
 *      out » sont dans la liste des effets ;
 *   3. « scroll window » — « The Scroll window is referred to as scroll
 *      window or window "Scroll" » ;
 *   4. « answer file … & quote of type painting » — « quote of type » se
 *      lisait « la propriété quote de l'objet type ».
 *
 * Chaque section imprime le VERDICT du vérificateur, puis ce que l'hôte
 * reçoit quand la ligne s'exécute : une forme acceptée mais mal exécutée ne
 * vaudrait pas mieux qu'une forme refusée. La section 5 garde les refus qui
 * doivent rester des refus. */
#include "hc_core.h"
#include "hct_verif.h"
#include <stdio.h>
#include <string.h>
#include <strings.h>

/* ------------------------------------------------------------ le vérificateur */

static void verdict(const char *ligne)
{
    char src[512];
    snprintf(src, sizeof src, "on t\n  %s\nend t\n", ligne);
    HctRapport r;
    memset(&r, 0, sizeof r);
    hct_verifie(src, &r, 0);
    printf("   %-7s %s\n", r.nerreurs ? "REFUSE" : "accepte", ligne);
    if (r.nerreurs) printf("           (%s)\n", r.liste[0].message);
    hct_rapport_libere(&r);
}

/* ------------------------------------------------------------ le faux hôte */

static void ma_ligne(HcLineKind k, int d, const char *t)
{
    (void)d;
    if (k == HC_ERR)      printf("      [ERR] %s\n", t);
    else if (k == HC_MSG) printf("      msg : %s\n", t);
}

static void mes_notes(const char *nom, const HcNote *n, int nn)
{
    printf("      -> hôte : play « %s », %d note(s) :", nom, nn);
    for (int i = 0; i < nn; i++)
        printf(" %d/%.3fs", n[i].hauteur, n[i].duree);
    printf("\n");
}

static void mon_son(const char *nom)
{
    printf("      -> hôte : play « %s », sans notes\n", nom);
}

static void mon_effet(const char *e, const char *v, const char *i)
{
    printf("      -> hôte : effet « %s » vitesse « %s » vers « %s »\n", e, v, i);
}

static const char *mon_fichier(const char *prompt)
{
    printf("      -> hôte : answer file « %s »\n", prompt);
    return "";
}

/* La fenêtre « Scroll » telle que l'application la tient : acceptée, sans
 * rien afficher, et rendant ce qu'on lui a posé. Les autres sont inconnues. */
static int g_scroll_visible = 0;
static char g_scroll_loc[32] = "0,0";
static int ma_fenetre(const char *nom, const char *quoi, const char *prop,
                      const char *val, char *out, int outlen)
{
    printf("      -> hôte : %s %s%s%s%s%s\n", quoi, nom ? nom : "?",
           prop ? " " : "", prop ? prop : "", val ? " = " : "", val ? val : "");
    if (!nom || strcasecmp(nom, "Scroll")) return 0;
    if (!strcmp(quoi, "existe")) return 1;
    if (!strcmp(quoi, "montre")) { g_scroll_visible = 1; return 1; }
    if (!strcmp(quoi, "cache") || !strcmp(quoi, "ferme")) { g_scroll_visible = 0; return 1; }
    if (!prop) return -1;
    if (!strcmp(quoi, "lit")) {
        if (!strcasecmp(prop, "visible"))
            snprintf(out, (size_t)outlen, "%s", g_scroll_visible ? "true" : "false");
        else if (!strcasecmp(prop, "loc"))
            snprintf(out, (size_t)outlen, "%s", g_scroll_loc);
        else return -1;
        return 1;
    }
    if (!strcmp(quoi, "pose")) {
        if (!strcasecmp(prop, "visible")) g_scroll_visible = !strcasecmp(val, "true");
        else if (!strcasecmp(prop, "loc"))
            snprintf(g_scroll_loc, sizeof g_scroll_loc, "%s", val);
        else return -1;
        return 1;
    }
    return -1;
}

static Object *b;

static void joue(const char *corps)
{
    char s[1024];
    printf("   %s\n", corps);
    snprintf(s, sizeof s, "on mouseUp\n  %s\nend mouseUp\n", corps);
    hc_set_script(b, s);
    hc_send(b, "mouseUp");
}

int main(void)
{
    static HcHost h;
    memset(&h, 0, sizeof h);
    h.line = ma_ligne;
    h.play_notes = mes_notes;
    h.play_sound = mon_son;
    h.visual_effect = mon_effet;
    h.answer_file = mon_fichier;
    h.fenetre = ma_fenetre;
    hc_set_host(&h);

    Object *st = hc_new_stack("Guide");
    hc_register_stack(st);
    Object *bg = hc_new_background(st, "Fond");
    Object *c = hc_new_card(st, bg, "Une");
    hc_set_current_card(c);
    b = hc_new_button(c, "Essai");

    puts("== 1. les notes pointées de play ==");
    verdict("play diala cw. cw. cw. cw.");
    verdict("play \"train whistle\" cw.");
    verdict("play chord2 a4 c5 d5q. a4q c5q d#5e d5h");
    verdict("play harpsichord c4q.. d");
    /* Une noire au tempo par défaut, puis la même pointée : une fois et
     * demie plus longue. Et la chaîne, qui passait déjà, donne la même
     * chose que les mots nus. */
    joue("play harpsichord c4q c4q.");
    joue("play harpsichord \"c4q c4q.\"");
    joue("play harpsichord tempo 75 a4 c5 d5q. a4q");

    puts("\n== 2. unlock screen with visual effect zoom in ==");
    verdict("unlock screen with visual effect zoom in");
    verdict("unlock screen with visual effect zoom out slowly");
    verdict("unlock screen with zoom in");
    verdict("unlock screen with visual effect zoom in fast to black");
    joue("lock screen\n  unlock screen with visual effect zoom in");
    joue("lock screen\n  unlock screen with zoom in very fast");
    joue("lock screen\n  unlock screen with visual effect zoom out slowly to black");
    /* Les autres formes d'unlock ne bougent pas. */
    verdict("unlock screen");
    verdict("unlock messages");
    verdict("unlock recent");
    verdict("unlock error dialogs");
    verdict("unlock screen with visual effect theEffect");
    verdict("unlock screen with visual \"iris open\"");

    puts("\n== 3. scroll window ==");
    verdict("set loc of scroll window to 0,240");
    verdict("set the loc of scroll window to 430,223");
    verdict("get the visible of scroll window");
    joue("set loc of scroll window to 0,240");
    joue("put the loc of scroll window");
    joue("show scroll window");
    joue("put the visible of scroll window");
    joue("hide scroll window");
    joue("put the visible of scroll window");
    joue("put the visible of window \"Scroll\"");

    puts("\n== 4. une constante ne prend pas « of » ==");
    verdict("answer file \"Find \" & quote & \"HyperPatterns Template\" & quote of type painting");
    verdict("answer file \"x\" & quote of type text");
    verdict("answer file \"x\" of type painting");
    joue("answer file \"Find \" & quote & \"HyperPatterns Template\" & quote of type painting");
    /* Les constantes elles-mêmes, inchangées. */
    joue("put quote & \"a\" & quote & space & empty & \"b\"");
    joue("put char 2 of (\"x\" & return & \"y\") is return");
    joue("put one + ten");

    puts("\n== 5. ce qui doit rester refusé ==");
    verdict("put x.y into z");          /* le point ne colle qu'à une note... */
    verdict("put x. into y");           /* ... et « x » n'en a pas la forme */
    verdict("play diala cw.x");         /* ni suivi d'une lettre */
    verdict("put 1.2.3 into x");
    verdict("put # into x");

    hc_unregister_stack(st);
    hc_free(st);
    return 0;
}
