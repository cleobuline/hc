/* LE NOM D'UNE PILE EST CELUI DE SON FICHIER (hc_stack_nom_du_fichier).
 *
 * Rapporté par l'utilisatrice le 13 décembre, DANS HC (l'application), sur
 * main : surfaces-facettes.stack, renommée « surfaces » dans le Finder,
 * reprenait à l'ouverture son ancien nom — dans le titre de la fenêtre, et
 * « the name of this stack » rendait « stack "surfaces-facettes" ». Le
 * fichier porte son nom à l'intérieur, et hc_load le reprend. Dans
 * HyperCard, le nom d'une pile est celui de son fichier.
 *
 * Le harnais écrit une pile « Ancien » sous un autre nom de fichier, la
 * relit, et regarde ce que la fonction en fait, cas limites compris. */
#include "hc_core.h"
#include "hc_file.h"
#include <stdio.h>
#include <string.h>

static void ma_ligne(HcLineKind k, int d, const char *t)
{ (void)d; if (k == HC_MSG) printf("   %s\n", t ? t : "");
  else if (k == HC_ERR) printf("   [ERR] %s\n", t ? t : ""); }

static void cas(Object *st, const char *chemin)
{
    int r = hc_stack_nom_du_fichier(st, chemin);
    printf("   %-34s → %d, nom « %s »\n", chemin, r, st->name ? st->name : "(aucun)");
}

int main(void)
{
    static HcHost h;
    memset(&h, 0, sizeof h);
    h.line = ma_ligne;
    hc_set_host(&h);

    const char *F = "/tmp/hc_nomfichier_Nouveau.stack";
    Object *st = hc_new_stack("Ancien");
    Object *bg = hc_new_background(st, "F");
    hc_new_card(st, bg, "U");
    if (hc_save(st, F) != 0) { puts("écriture impossible"); return 1; }
    hc_free(st);

    puts("== relue, la pile garde le nom écrit DANS le fichier ==");
    Object *rl = hc_load(F);
    if (!rl) { printf("   %s\n", hc_load_erreur()); return 1; }
    printf("   nom « %s »\n", rl->name);

    puts("\n== le nom du fichier ==");
    cas(rl, F);
    cas(rl, F);                                   /* déjà le bon : rien ne change */
    cas(rl, "/un/dossier/Home");                  /* sans extension */
    cas(rl, "Pile.STACK");                        /* l'extension, en capitales */
    cas(rl, "/a/b/surfaces.stack.stack");         /* une seule extension ôtée */
    cas(rl, "/a/b/.stack");                       /* rien que l'extension : gardée */
    cas(rl, "/a/b/");                             /* pas de nom : inchangé */
    cas(rl, "Été à Châteaumeillant.stack");       /* accents */

    puts("\n== ce que voit un script ==");
    cas(rl, "/Users/elle/surfaces.stack");
    hc_register_stack(rl);
    Object *carte = NULL;
    for (int i = 0; i < rl->nparts; i++)
        if (rl->parts[i]->type == OBJ_CARD) { carte = rl->parts[i]; break; }
    hc_set_current_card(carte);
    Object *b = hc_new_button(carte, "B");
    hc_set_script(b, "on mouseUp\n  put the name of this stack\n  put the short name of this stack\nend mouseUp\n");
    hc_send(b, "mouseUp");
    hc_unregister_stack(rl);
    hc_free(rl);
    remove(F);
    return 0;
}
