/* Le numéro de la PILE cède devant ceux de son fichier.
 *
 * Rapporté par l'utilisatrice le 24 décembre, DANS HC (l'application), en
 * ouvrant la pile de la cheminée : « ID 122985 already taken in this stack:
 * card id 122992 holds 122992 ». Le fichier n'a pas de doublon. Le numéro de
 * la pile, que le fichier n'écrit pas, sortait du compteur ; une autre pile
 * ouverte avant l'avait amené juste sur celui de la carte.
 *
 * On ouvre donc la même pile après une autre, à chaque numéro voisin. Et un
 * VRAI doublon dans le fichier doit toujours se dire. */
#include "hc_core.h"
#include "hc_file.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define F "/tmp/hc_idpilecede.stack"

static void ma_ligne(HcLineKind k, int d, const char *t)
{ (void)d; if (k == HC_ERR) printf("   [ERR] %s\n", t); }

static void ecris(int fond, int bouton, int c1, int c2)
{
    FILE *f = fopen(F, "w");
    if (!f) { puts("fichier refusé"); exit(1); }
    fprintf(f, "-- pile HyperCard (format maison)\nformat 2\n\nstack \"S\"\nsize 512,342\nend stack\n\n"
               "background \"\"\nid %d\nbutton \"B\"\nrect 10,10,90,30\nstyle \"player\"\nid %d\nend button\nend background\n\n"
               "card \"\" background \"\" backgroundid %d\nid %d\nend card\n\n"
               "card \"\" background \"\" backgroundid %d\nid %d\nend card\n\nend hc-file\n",
            fond, bouton, fond, c1, fond, c2);
    fclose(f);
}

static void ouvre(void)
{
    Object *s = hc_load(F);
    if (!s) { puts("   illisible"); return; }
    int doublon = 0;
    printf("   couches :");
    for (int i = 0; i < s->nparts; i++) {
        printf(" %d", s->parts[i]->id);
        if (s->parts[i]->id == s->id) doublon = 1;
    }
    printf("%s\n", doublon ? "   LA PILE PORTE LE NUMÉRO D'UNE COUCHE" : "");
    hc_free(s);
}

int main(void)
{
    static HcHost h;
    h.line = ma_ligne;
    hc_set_host(&h);
    int base = 1000;
    ecris(base, base + 7, base + 1, base + 2);
    for (int avant = base - 3; avant <= base + 3; avant++) {
        /* une autre pile, dont le plus grand numéro est `avant` */
        Object *a = hc_new_stack("autre");
        Object *fond = hc_new_background(a, "");
        Object *c = hc_new_card(a, fond, "");
        hc_set_id(c, avant);
        printf("après une pile qui va jusqu'à %d\n", avant - base);
        ouvre();
        hc_free(a);
        base += 1000;                       /* le compteur ne redescend pas */
        avant += 1000;
        ecris(base, base + 7, base + 1, base + 2);
    }
    puts("un vrai doublon dans le fichier");
    ecris(50001, 50007, 50002, 50002);
    ouvre();
    remove(F);
    return 0;
}
