/* « speak "hello" » — la voix du Mac.
 *
 * MESURÉ DANS HYPERCARD (Basilisk II) par l'utilisatrice le 29 novembre :
 * « speak "hello" », « speak "hello" with female voice » et « speak "hello"
 * with voice "zarvox" » y parlent. HC répondait « Can't understand
 * "speak" ». Trouvé en relisant la grammaire de WyldCard.
 *
 * Ce que le noyau doit faire, et que ce harnais tient :
 *   1. le texte est ÉVALUÉ : une chaîne, une expression, une variable, un
 *      champ — et l'hôte reçoit le texte, une fois ;
 *   2. le script continue après (il n'attend pas la fin de la phrase) ;
 *   3. « with voice <nom> » : le nom, évalué (une chaîne, une variable),
 *      arrive à l'hôte ; « with female voice » et « with male voice » (ce
 *      dernier NON MESURÉ, jumeau du premier) donnent le genre ;
 *   4. « with neuter voice » et « with robotic voice », NON MESURÉS,
 *      restent refusés, et « with voice » sans nom aussi ;
 *   5. un hôte qui ne parle pas le dit.
 *
 * La voix elle-même — AVSpeechSynthesizer, dans HCview.m — se compile dans
 * le job « interface Cocoa » et s'entend DANS HC (l'application). */
#include "hc_core.h"
#include <stdio.h>

static void ligne(HcLineKind k, int d, const char *t)
{
    (void)d;
    if (k == HC_ERR || k == HC_MSG) printf("      %s%s\n",
                                           k == HC_ERR ? "[ERR] " : "", t);
}
static void parle(const char *t, const char *voix, const char *genre)
{
    printf("      [HÔTE] parle « %s »", t);
    if (voix)  printf(" voix « %s »", voix);
    if (genre) printf(" genre %s", genre);
    printf("\n");
}

static Object *B;
static void joue(const char *l)
{
    char s[1024];
    printf("   %s\n", l);
    snprintf(s, sizeof s, "on t\n%s\nend t\n", l);
    hc_set_script(B, s);
    hc_send(B, "t");
}

int main(void)
{
    static HcHost h;
    h.line = ligne;
    h.parle = parle;
    hc_set_host(&h);

    Object *st = hc_new_stack("T");
    Object *bg = hc_new_background(st, "F");
    Object *c  = hc_new_card(st, bg, "C");
    B = hc_new_button(c, "Fée");
    hc_new_field(c, "Texte");
    hc_set_current_card(c);

    puts("== 1. le texte, évalué ==");
    joue("speak \"hello\"");
    joue("speak \"You are the son of \" & \"the king.\"");
    joue("put \"Bring me a mushroom.\" into dire\nspeak dire");
    joue("put \"Once upon a time\" into card field \"Texte\"\n"
         "speak card field \"Texte\"");
    joue("speak 2 + 3");

    puts("\n== 2. le script continue ==");
    joue("speak \"hello\"\nput \"après\"");

    puts("\n== 3. la voix, par son nom ou son genre ==");
    joue("speak \"hello\" with voice \"zarvox\"");
    joue("put \"Aurelie\" into fee\nspeak \"Bonjour\" with voice fee");
    joue("speak \"hello\" with female voice");
    joue("speak \"hello\" with male voice");
    joue("speak \"hello\" with female voice\nput \"après\"");

    puts("\n== 4. les formes non mesurées, refusées ==");
    joue("speak \"hello\" with neuter voice");
    joue("speak \"hello\" with robotic voice");
    joue("speak \"hello\" with voice");

    puts("\n== 5. un hôte qui ne parle pas ==");
    h.parle = NULL;
    joue("speak \"hello\"");

    hc_free(st);
    return 0;
}
