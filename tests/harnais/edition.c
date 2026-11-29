/* « edit [the] script of <objet> » — l'éditeur de script, par une commande.
 *
 * MESURÉ DANS HYPERCARD (Basilisk II) par l'utilisatrice le 29 novembre :
 * « edit script of cd btn 1 » y ouvre l'éditeur du bouton. HC répondait
 * « ne sait pas faire », et la forme avec « the » « Can't understand
 * "edit" ». Trouvé en relisant la grammaire de WyldCard.
 *
 * Ce que le noyau doit faire, et que ce harnais tient :
 *   1. les deux formes, avec et sans « the », appellent edite_script de
 *      l'hôte, une fois, avec le bon objet ;
 *   2. toutes les sortes d'objets : bouton, champ, carte, fond, pile, me ;
 *   3. un objet absent se dit, et l'hôte n'est pas appelé ;
 *   4. le script continue après l'ouverture (NON MESURÉ dans HyperCard) ;
 *   5. un hôte sans éditeur le dit.
 *
 * Ce que l'application fait de l'appel — ouvrir la fenêtre — se compile
 * dans le job « interface Cocoa » et se voit DANS HC (l'application). */
#include "hc_core.h"
#include <stdio.h>

static void ligne(HcLineKind k, int d, const char *t)
{
    (void)d;
    if (k == HC_ERR || k == HC_MSG) printf("      %s%s\n",
                                           k == HC_ERR ? "[ERR] " : "", t);
}
static void edite(Object *o)
{
    static const char *SORTES[] = { "pile", "fond", "carte", "bouton", "champ" };
    int t = (int)o->type;
    printf("      [HÔTE] edite_script %s « %s »\n",
           t >= 0 && t < 5 ? SORTES[t] : "?", o->name ? o->name : "");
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
    h.edite_script = edite;
    hc_set_host(&h);

    Object *st = hc_new_stack("Pile");
    Object *bg = hc_new_background(st, "Fond");
    Object *c  = hc_new_card(st, bg, "Carte");
    B = hc_new_button(c, "Lanceur");
    hc_new_button(c, "Cible");
    hc_new_field(c, "Notes");
    hc_set_current_card(c);

    puts("== 1. les deux formes ==");
    joue("edit script of cd btn 2");
    joue("edit the script of card button \"Cible\"");

    puts("\n== 2. les sortes d'objets ==");
    joue("edit script of card field \"Notes\"");
    joue("edit script of this card");
    joue("edit script of this background");
    joue("edit script of this stack");
    joue("edit script of me");

    puts("\n== 3. un objet absent ==");
    joue("edit script of card button \"Absent\"");

    puts("\n== 4. le script continue ==");
    joue("edit script of cd btn 2\nput \"après\"");

    puts("\n== 5. un hôte sans éditeur ==");
    h.edite_script = NULL;
    joue("edit script of cd btn 2");

    hc_free(st);
    return 0;
}
