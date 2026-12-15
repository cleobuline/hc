/* LE PLAYER : le lecteur vidéo incrusté dans la carte, la neuvième pièce de
 * HC (CLAUDE.md, docs/mesures/quicktime.txt), avec les mots de LiveCode —
 * « player "x" », « the filename », « the showController », « the
 * looping », « start player », « stop player », « the currentTime ».
 * Décidé par l'utilisatrice le 14 décembre, commencé le 16.
 *
 * Un player est un bouton de style « player ». Le harnais vérifie :
 *   · les propriétés, leur défaut, et qu'elles n'existent que sur un player ;
 *   · « player "x" », « player 1 », « player id n », la couche ;
 *   · que « player » reste une VARIABLE quand rien ne le désigne — les piles
 *     de jeux s'en servent, et ne doivent pas changer ;
 *   · start et stop, par le crochet de l'hôte ; currentTime sans hôte ;
 *   · l'enregistrement et la relecture. */
#include "hc_core.h"
#include "hc_file.h"
#include <stdio.h>
#include <string.h>

static void ma_ligne(HcLineKind k, int d, const char *t)
{ (void)d; if (k == HC_MSG) printf("   %s\n", t ? t : "");
  else if (k == HC_ERR) printf("   [ERR] %s\n", t ? t : ""); }

static int mon_player(Object *o, const char *op, const char *v, char *out, int outlen)
{
    printf("   [hôte] %s %s%s%s\n", op, o->name ? o->name : "?", v ? " " : "", v ? v : "");
    if (out && outlen > 0) snprintf(out, (size_t)outlen, "%s", !strcmp(op, "duration") ? "93.5" : "12.25");
    return 1;
}

static void lance(Object *b, const char *script)
{
    hc_set_script(b, script);
    hc_send(b, "mouseUp");
}

int main(void)
{
    static HcHost h;
    memset(&h, 0, sizeof h);
    h.line = ma_ligne;
    hc_set_host(&h);

    Object *st = hc_new_stack("Films");
    Object *bg = hc_new_background(st, "F");
    Object *c = hc_new_card(st, bg, "Rio Bravo");
    Object *pl = hc_new_button(c, "Bande");
    Object *ordinaire = hc_new_button(c, "OK");
    Object *b = hc_new_button(c, "Essai");
    hc_register_stack(st);
    hc_set_current_card(c);

    puts("== un bouton devient un player ==");
    lance(b, "on mouseUp\n"
             "  set the style of button \"Bande\" to \"player\"\n"
             "  put the showController of player \"Bande\" && the looping of player \"Bande\"\n"
             "  set the filename of player \"Bande\" to \"westerns/Rio Bravo.mp4\"\n"
             "  put the filename of player 1\n"
             "  set the looping of player \"Bande\" to true\n"
             "  set the showController of player \"Bande\" to false\n"
             "  put the showController of player 1 && the looping of player 1\n"
             "  put the name of player 1\n"
             "  put the number of buttons\n"
             "end mouseUp\n");

    puts("\n== les propriétés n'existent que sur un player ==");
    lance(b, "on mouseUp\n  put the filename of button \"OK\"\nend mouseUp\n");

    puts("\n== « player » reste une variable quand rien ne le désigne ==");
    lance(b, "on mouseUp\n"
             "  put 5 into player\n"
             "  add 1 to player\n"
             "  put player * 2 into score\n"
             "  put player && score\n"
             "  put \"Alice\" into player\n"
             "  put player into joueur\n"
             "  put joueur\n"
             "end mouseUp\n");

    puts("\n== un player introuvable ==");
    lance(b, "on mouseUp\n  put the filename of player \"Absent\"\nend mouseUp\n");

    puts("\n== start et stop, sans hôte qui lise les films ==");
    lance(b, "on mouseUp\n  start player \"Bande\"\n  put the currentTime of player 1\nend mouseUp\n");

    puts("\n== start, stop, currentTime et duration, par l'hôte ==");
    h.player = mon_player;
    lance(b, "on mouseUp\n"
             "  start player \"Bande\"\n"
             "  put the currentTime of player \"Bande\" && the duration of player 1\n"
             "  set the currentTime of player 1 to 30\n"
             "  stop player 1\n"
             "end mouseUp\n");

    puts("\n== start sur ce qui n'est pas un player ==");
    lance(b, "on mouseUp\n  start button \"OK\"\nend mouseUp\n");

    puts("\n== enregistré puis relu ==");
    const char *F = "/tmp/hc_player.stack";
    hc_unregister_stack(st);
    if (hc_save(st, F) != 0) { puts("   écriture impossible"); return 1; }
    hc_free(st);
    Object *rl = hc_load(F);
    if (!rl) { printf("   %s\n", hc_load_erreur()); return 1; }
    Object *rc = NULL;
    for (int i = 0; i < rl->nparts; i++) if (rl->parts[i]->type == OBJ_CARD) { rc = rl->parts[i]; break; }
    Object *rp = rc && rc->nparts ? rc->parts[0] : NULL;
    printf("   player : %s, fichier « %s », barre %s, boucle %s\n",
           hc_est_player(rp) ? "oui" : "NON", rp && rp->contents ? rp->contents : "",
           rp && rp->player_sans_barre ? "cachée" : "montrée",
           rp && rp->player_boucle ? "oui" : "non");
    printf("   le bouton ordinaire est un player : %s\n",
           rc && rc->nparts > 1 && hc_est_player(rc->parts[1]) ? "OUI, à tort" : "non");
    (void)ordinaire; (void)pl;
    hc_free(rl);
    remove(F);
    return 0;
}
