/* LES DESSINS PAR SCRIPT, PEINTS GESTE PAR GESTE.
 *
 * Les exemples d'outils/apercu/exemples — la rosace, le paysage au
 * troupeau, le dragon, la rue en briques, la forêt à la fée, écrits le
 * 28 novembre ; la dragonne et ses petits, la chambre du roi la nuit, et
 * au matin, et le dragon du château attendri par son petit, écrits le 29
 * pour son jeu d'aventure — avec l'utilisatrice, et
 * vus DANS HC (l'application). Mine de rien, dit-elle, ce sont de bons bancs
 * d'essai : des handlers à paramètres facultatifs, une récursion (les
 * arbres morts), des globales, l'itemDelimiter changé dans une boucle, des
 * morceaux écrits (« put 1 into item i of rangee »), sin, cos, round,
 * random, max, pi, et quatre outils de peinture avec « click twice at ».
 *
 * Ce harnais les joue avec un hôte qui NOTE chaque geste au lieu de
 * peindre : outil choisi, propriété posée, glissement, clic, double-clic.
 * Le témoin est la liste entière. Un seul clic du dragon qui change, et la
 * suite le dit.
 *
 * LE HASARD a sa graine, posée ici : srand(1990) avant chaque dessin. Le
 * noyau tire par rand() ; sans graine fixée, le témoin dépendrait de ce
 * qu'auraient tiré les dessins d'avant. La suite est celle de la glibc du
 * conteneur — un autre système tirerait d'autres étoiles.
 *
 * Ce que l'application fait de ces gestes (le rendu) ne se vérifie pas ici :
 * c'est le travail d'outils/apercu, et en vrai, DANS HC (l'application). */
#include "hc_core.h"
#include <stdio.h>
#include <stdlib.h>

static long gestes;

static void ligne(HcLineKind k, int d, const char *t)
{
    (void)d;
    if (k == HC_ERR) printf("  [ERR] %s\n", t);
}
static void pose(const char *nom, const char *v)
{
    printf("  set %s %s\n", nom, v ? v : "(null)");
    gestes++;
}
static void outil(const char *nom)
{
    printf("  choose %s\n", nom ? nom : "(null)");
    gestes++;
}
static void glisse(int x1, int y1, int x2, int y2, const char *m)
{
    printf("  drag %d,%d %d,%d%s%s\n", x1, y1, x2, y2, (m && *m) ? " " : "", (m && *m) ? m : "");
    gestes++;
}
static void clic(int x, int y, const char *m)
{
    printf("  click %d,%d%s%s\n", x, y, (m && *m) ? " " : "", (m && *m) ? m : "");
    gestes++;
}
static void double_clic(int x, int y, const char *m)
{
    printf("  twice %d,%d%s%s\n", x, y, (m && *m) ? " " : "", (m && *m) ? m : "");
    gestes++;
}

static char *lis(const char *chemin)
{
    FILE *f = fopen(chemin, "rb");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    long n = ftell(f);
    if (n < 0 || fseek(f, 0, SEEK_SET) != 0) { fclose(f); return NULL; }
    char *s = malloc((size_t)n + 1);
    if (s) {
        size_t lu = fread(s, 1, (size_t)n, f);
        s[lu] = 0;
    }
    fclose(f);
    return s;
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        printf("usage : dessins script.ht…\n");
        return 2;
    }
    static HcHost h;
    h.line = ligne;
    h.global_set = pose;
    h.choose_tool = outil;
    h.drag = glisse;
    h.click_at = clic;
    h.click_twice_at = double_clic;
    hc_set_host(&h);

    for (int a = 1; a < argc; a++) {
        /* Le nom seul, pas le chemin : le témoin ne dépend pas de l'endroit
         * d'où l'on lance. */
        const char *nom = argv[a];
        for (const char *p = argv[a]; *p; p++)
            if (*p == '/') nom = p + 1;
        printf("== %s ==\n", nom);

        char *script = lis(argv[a]);
        if (!script) {
            printf("  introuvable\n");
            continue;
        }
        Object *pile = hc_new_stack("Dessins");
        Object *bg = hc_new_background(pile, "Fond");
        Object *carte = hc_new_card(pile, bg, "Carte");
        Object *bouton = hc_new_button(carte, "Dessin");
        hc_set_current_card(carte);
        hc_set_script(bouton, script);

        srand(1990);
        gestes = 0;
        hc_send(bouton, "mouseUp");
        printf("  -- %ld gestes\n\n", gestes);

        hc_free(pile);
        free(script);
    }
    return 0;
}
