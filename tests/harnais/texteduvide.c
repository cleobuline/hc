/* Une pile relue puis réenregistrée doit donner LE MÊME FICHIER.
 *
 * Elle ne le donnait pas après « set the sharedText of bg field 1 » à true
 * puis à false : la carte gardait une entrée de texte de fond VIDE, que
 * l'écrivain posait seule (« bgtext N », sans bloc, put_block n'écrivant pas
 * un bloc vide), et que le lecteur, qui ne crée l'entrée qu'à « end
 * bgtextdata », laissait tomber. Le second fichier perdait donc une ligne.
 * Aucun texte n'était perdu — une entrée vide et une entrée absente disent la
 * même chose —, mais l'enregistrement n'était plus stable.
 *
 * Trouvé à l'audit du 20 décembre : des milliers de piles modifiées par des
 * scripts tirés au hasard, enregistrées, relues, réenregistrées, comparées.
 * Deux écarts sur 12 000 essais, tous deux sur ce chemin. */
#include "hc_core.h"
#include "hc_file.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define F1 "/tmp/hc_texteduvide_1.stack"
#define F2 "/tmp/hc_texteduvide_2.stack"

static void ma_ligne(HcLineKind k, int d, const char *t)
{ (void)d; if (k == HC_ERR) printf("   [ERR] %s\n", t); }

static long lis(const char *p, char **b)
{
    FILE *f = fopen(p, "rb");
    if (!f) return -1;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    *b = malloc((size_t)n + 1);
    if (!*b || fread(*b, 1, (size_t)n, f) != (size_t)n) n = -1;
    else (*b)[n] = '\0';                 /* strstr lit jusqu'au zéro */
    fclose(f);
    return n;
}

static int nb_bgtext(const char *t)
{
    int n = 0;
    for (const char *p = t; (p = strstr(p, "\nbgtext ")); p++) n++;
    return n;
}

int main(void)
{
    static HcHost h; memset(&h, 0, sizeof h); h.line = ma_ligne; hc_set_host(&h);
    Object *st = hc_new_stack("Vide"); hc_register_stack(st);
    Object *bg = hc_new_background(st, "Fond");
    Object *c1 = hc_new_card(st, bg, "Un"); hc_new_card(st, bg, "Deux");
    hc_set_current_card(c1);
    hc_new_field(bg, "bf");
    Object *b = hc_new_button(c1, "B");
    hc_set_script(b,
        "on mouseUp\n"
        "  set the sharedText of bg field 1 to true\n"
        "  set the sharedText of bg field 1 to false\n"
        "  put \"plein\" into bg field 1 of card 2\n"
        "end mouseUp\n");
    hc_send(b, "mouseUp");

    remove(F1); remove(F2);
    printf("premier enregistrement : %s\n", hc_save(st, F1) == 0 ? "fait" : "REFUSÉ");
    Object *re = hc_load(F1);
    printf("relecture : %s\n", re ? "faite" : "REFUSÉE");
    if (re) {
        hc_register_stack(re);
        printf("second enregistrement : %s\n", hc_save(re, F2) == 0 ? "fait" : "REFUSÉ");
        char *a = NULL, *z = NULL;
        long la = lis(F1, &a), lz = lis(F2, &z);
        printf("les deux fichiers : %s\n",
               la >= 0 && la == lz && !memcmp(a, z, (size_t)la) ? "identiques" : "DIFFÉRENTS");
        printf("textes de fond écrits : %d (le seul non vide, celui de la carte 2)\n",
               a ? nb_bgtext(a) : -1);
        /* Le texte de la carte 2 a survécu au voyage. */
        printf("le texte « plein » : %s\n", z && strstr(z, "| plein") ? "présent" : "PERDU");
        free(a); free(z);
        hc_unregister_stack(re); hc_free(re);
    }
    remove(F1); remove(F2);
    hc_unregister_stack(st); hc_free(st);
    return 0;
}
