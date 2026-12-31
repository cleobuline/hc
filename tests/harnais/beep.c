/* beep — LE BIP, n fois.
 *
 * La commande était comprise et muette : ni son, ni nombre lu. Le harnais
 * tient la place de l'hôte, qui met les bips en file, et compte ce que le
 * noyau lui demande.
 *
 * MESURÉ DANS HYPERCARD (Basilisk II) par l'utilisatrice le 31 décembre :
 * « beep 3 » prend 0 tick, le script n'attend pas.
 *
 * NON MESURÉ : un nombre nul ou négatif (rien), un nombre qui n'en est pas un
 * (refusé), décimal (sa partie entière). docs/mesures/beep.txt. */
#include "hc_core.h"
#include <stdio.h>
#include <string.h>
#include <time.h>

static int g_bips;
static double heure(void)
{
    struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}
static void ligne(HcLineKind k, int d, const char *t)
{
    (void)d;
    if      (k == HC_ERR) printf("      [ERR] %s\n", t);
    else if (k == HC_MSG) printf("      = %s\n", t);
}
static void bip(int n) { g_bips += n; }
static double fais(const char *l)
{
    g_bips = 0;
    double t = heure();
    hc_do(l);
    t = heure() - t;
    printf("   %-22s %d bip(s)\n", l, g_bips);
    return t;
}

int main(void)
{
    static HcHost h; memset(&h, 0, sizeof h);
    h.line = ligne; h.beep = bip;
    hc_set_host(&h);
    Object *st = hc_new_stack("S"); hc_register_stack(st);
    Object *bg = hc_new_background(st, "F");
    Object *c = hc_new_card(st, bg, "C");
    hc_set_current_card(c);

    puts("== 1. il sonne et rend la main (mesuré dans HyperCard) ==");
    printf("      le script n'attend pas : %s\n", fais("beep") < 0.2 ? "oui" : "NON");
    printf("      ni pour trois : %s\n", fais("beep 3") < 0.2 ? "oui" : "NON");

    puts("\n== 2. un nombre, une expression, une variable ==");
    fais("beep 1 + 1");
    fais("put 2 into n");
    fais("beep n");

    puts("\n== 3. dans une boucle, après then et else ==");
    hc_set_script(c, "on tinte\n  repeat 3\n    beep\n  end repeat\nend tinte\n"
                     "on choix b\n  if b then beep\n  else beep 2\nend choix\n");
    fais("tinte");
    fais("choix true");
    fais("choix false");

    puts("\n== 4. les bornes (NON MESURÉ) ==");
    fais("beep 0");
    fais("beep -2");
    fais("beep 2.7");
    fais("beep \"zut\"");

    puts("\n== 5. mille : la file est bornée (HC_BIPS_MAX) ==");
    fais("beep 1000");

    puts("\n== 6. sans hôte qui sonne : pas d'erreur ==");
    h.beep = NULL;
    fais("beep 3");

    hc_unregister_stack(st);
    hc_free(st);
    return 0;
}
