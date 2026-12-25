/* LA TABLE D'ONDE : « play wave x at 220 », demandée par
 * l'utilisatrice le 25 décembre (hc_core.c, v3_joue_onde).
 *
 * Ce harnais tient ce que le noyau lit et donne à l'hôte : la table, le
 * nombre de tours par seconde, ce qui se refuse. Et que rien ne change pour
 * les piles d'HyperCard : sans « at », « wave » reste le nom d'un son. */
#include "hc_core.h"
#include <stdio.h>
#include <string.h>

static void ligne(HcLineKind k, int d, const char *t)
{ (void)d;
  if      (k == HC_MSG) printf("      %s\n", t ? t : "");
  else if (k == HC_ERR) printf("      [ERR] %s\n", t ? t : ""); }
static void joue(const char *n) { printf("      hôte : play_sound(%s)\n", n); }
static void notes(const char *n, const HcNote *t, int k) { (void)t; printf("      hôte : play_notes(%s), %d\n", n, k); }
static void coupe(void) { puts("      hôte : stop_sound"); }
static void onde(const float *t, int n, double hz, double attaque, double chute)
{ printf("      hôte : play_wave, %d points à %g, %g s / %g s :", n, hz, attaque, chute);
  for (int i = 0; i < n && i < 6; i++) printf(" %.3g", (double)t[i]);
  puts(n > 6 ? " …" : ""); }

static void essai(const char *l) { printf("   %s\n", l); hc_do(l); }

int main(void)
{
    static HcHost h;
    h.line = ligne; h.play_sound = joue; h.play_notes = notes; h.stop_sound = coupe; h.play_wave = onde;
    hc_set_host(&h);
    Object *s = hc_new_stack("S"), *f = hc_new_background(s, ""), *c = hc_new_card(s, f, "");
    hc_set_current_card(c);

    puts("== une table, et ses séparateurs ==");
    essai("play wave \"0,100,0,-100\" at 220");
    essai("put \"0 50\" & return & \"100, -250,\" & return into x");
    essai("play wave x at 440 / 2");
    essai("put 3 into g");
    essai("PLAY WAVE x AT g + .5");
    essai("play wave item 1 to 2 of \"1,2,3\" at g");

    puts("\n== attack et decay, en millisecondes ==");
    essai("play wave x at 220 attack 50 decay 800");
    essai("play wave x at 220 DECAY g * 100");
    essai("play wave x at 220 attack 0");
    essai("play wave x at 220 attack -1");
    essai("play wave x at 220 decay \"long\"");
    essai("play wave x at 220 sustain 5");

    puts("\n== depuis un script, une variable nommée wave ou at ==");
    hc_set_script(c, "on essai\n  put \"boing\" into wave\n  put 7 into at\n  put \"0,10,20\" into o\n"
                     "  play wave o at at\n  play wave\nend essai\n");
    hc_send(c, "essai");

    puts("\n== ce qui se refuse ==");
    essai("play wave \"\" at 220");
    essai("play wave \"12\" at 220");
    essai("play wave \"1,deux,3\" at 220");
    essai("play wave x at 0");
    essai("play wave x at \"vite\"");
    hc_set_script(c, "on long\n  repeat with i = 1 to 4097\n    put \"1,\" after t\n  end repeat\n"
                     "  play wave t at 1\n  put \"non\"\nend long\n");
    hc_send(c, "long");

    puts("\n== les sons d'HyperCard ne changent pas ==");
    essai("play \"wave\"");
    essai("play wave");
    essai("play wave \"c4 e4\"");
    essai("play wave tempo 200 \"c4 e4\"");
    essai("play \"wave\" x at 220");
    essai("play stop");

    puts("\n== un hôte qui ne sait pas ==");
    h.play_wave = NULL;
    hc_set_script(c, "on essai\n  play wave \"0,1\" at 2\n  put the result\nend essai\n");
    hc_send(c, "essai");
    hc_free(s);
    return 0;
}
