/* « exit to HyperCard » quitte TOUT le script, appelants compris.
 *
 * MESURÉ DANS HYPERCARD (Basilisk II) par l'utilisatrice le 24 décembre : un
 * bouton appelle « quitte », qui fait « exit to HyperCard » ; le « answer »
 * placé après l'appel n'est pas exécuté. HC l'exécutait : l'exécuteur levait
 * un signal que personne ne lisait. Trouvé en écrivant une pile dont un clic
 * devait arrêter le spectacle.
 *
 * Les autres formes — boucle, fonction, « do », « send » — ne sont PAS
 * mesurées une à une ; elles suivent la même règle. */
#include "hc_core.h"
#include <stdio.h>

static void ligne(HcLineKind k, int d, const char *t)
{ (void)d;
  if      (k == HC_MSG) printf("      %s\n", t ? t : "");
  else if (k == HC_ERR) printf("      [ERR] %s\n", t ? t : ""); }

static Object *carte, *b;

static void joue(const char *titre, const char *script)
{
    printf("%s\n", titre);
    hc_set_script(b, script);
    hc_send(b, "mouseUp");
}

#define QUITTE "on quitte\n  put \"dans quitte\"\n  exit to HyperCard\n  put \"FAUX : après exit\"\nend quitte\n"

int main(void)
{
    static HcHost h;
    h.line = ligne;
    hc_set_host(&h);
    Object *s = hc_new_stack("S"), *f = hc_new_background(s, "");
    carte = hc_new_card(s, f, "");
    b = hc_new_button(carte, "B");
    hc_set_current_card(carte);
    hc_set_script(carte, "on mouseUp\n  put \"FAUX : le message est remonté\"\nend mouseUp\n");

    joue("1. le banc d'HyperCard", "on mouseUp\n  quitte\n  put \"FAUX : continued\"\nend mouseUp\n" QUITTE);
    joue("2. trois niveaux, dans une boucle",
         "on mouseUp\n  repeat with i = 1 to 3\n    put \"tour\" && i\n    milieu\n  end repeat\n  put \"FAUX : fin\"\nend mouseUp\n"
         "on milieu\n  quitte\n  put \"FAUX : milieu\"\nend milieu\n" QUITTE);
    joue("3. depuis une fonction : la variable garde sa valeur",
         "on mouseUp\n  global g\n  put \"avant\" into g\n  put f() into g\n  put \"FAUX : fin\"\nend mouseUp\n"
         "function f\n  exit to HyperCard\n  return \"FAUX\"\nend f\n");
    hc_do("put g");
    joue("4. par « do »", "on mouseUp\n  do \"exit to HyperCard\"\n  put \"FAUX : fin\"\nend mouseUp\n");
    joue("5. par « send »", "on mouseUp\n  send \"quitte\" to me\n  put \"FAUX : fin\"\n  pass mouseUp\nend mouseUp\n" QUITTE);
    joue("6. le script d'après tourne normalement",
         "on mouseUp\n  put \"un\"\n  sort1\n  put \"deux\"\nend mouseUp\non sort1\n  exit sort1\nend sort1\n");
    puts("7. la boîte de message aussi");
    hc_do("exit to HyperCard");
    hc_do("put 6*7");
    puts("8. l'écran n'est pas resté verrouillé");
    joue("", "on mouseUp\n  lock screen\n  quitte\nend mouseUp\n" QUITTE);
    hc_do("put the lockScreen");
    hc_free(s);
    return 0;
}
