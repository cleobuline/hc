/* Une plage dont la fin dépasse le dernier morceau.
 *
 * MESURÉ DANS HYPERCARD (Basilisk II) par l'utilisatrice le 20 décembre :
 *
 *     item 1 to 4 of "a,b,"               [a,b,]      la virgule reste
 *     word 1 to 5 of "x y "               [x y]       l'espace, NON
 *     line 1 to 9 of "l1⏎l2⏎"             [l1⏎l2⏎]    le retour reste
 *
 * HC rendait « x y␣ » pour les mots. Trouvé à l'audit du même jour, contre un
 * modèle de référence : sur 16 000 chaînes, les seuls écarts étaient ces
 * plages-là. Le reste du harnais garde ce qui ne doit pas bouger. */
#include "hc_core.h"
#include <stdio.h>
#include <string.h>
static void ma_ligne(HcLineKind k, int d, const char *t)
{
    (void)d;
    if (k == HC_MSG) {
        printf("   [");
        for (const char *p = t; *p; p++) {
            if (*p == '\n') printf("⏎"); else if (*p == ' ') printf("␣"); else putchar(*p);
        }
        printf("]\n");
    } else if (k == HC_ERR) printf("   [ERR] %s\n", t);
}
static Object *b;
static void essai(const char *corps)
{
    char s[1024];
    printf("%s\n", corps);
    snprintf(s, sizeof s, "on mouseUp\n  %s\nend mouseUp\n", corps);
    hc_set_script(b, s);
    hc_send(b, "mouseUp");
}
int main(void)
{
    static HcHost h; memset(&h, 0, sizeof h); h.line = ma_ligne; hc_set_host(&h);
    Object *st = hc_new_stack("P"); hc_register_stack(st);
    Object *bg = hc_new_background(st, "F"); Object *c = hc_new_card(st, bg, "U");
    hc_set_current_card(c); b = hc_new_button(c, "B");
    puts("== le banc d'HyperCard ==");
    essai("put item 1 to 4 of \"a,b,\"");
    essai("put word 1 to 5 of \"x y \"");
    essai("put line 1 to 9 of (\"l1\" & return & \"l2\" & return)");
    puts("\n== les mots : la fin s'arrête au dernier mot ==");
    essai("put word 2 to 9 of \"a  b c  \"");
    essai("put word 1 to 3 of (\"a\" & return & \"b\" & return & return)");
    essai("put word 1 to 2 of \"a b \"");                 /* dans les limites : la même */
    essai("put word 2 to 2 of \"a b \"");
    essai("put word 3 to 9 of \"a b \"");                 /* le début n'existe pas : rien */
    puts("\n== ce qui ne bouge pas ==");
    essai("put word 1 to 2 of \"a b c\"");
    essai("put char 3 to 99 of \"abcde\"");
    essai("put item 2 to 7 of \"a,b,,\"");
    essai("put word 1 of \"x \"");
    hc_unregister_stack(st); hc_free(st);
    return 0;
}
