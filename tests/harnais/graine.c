/* « the randomSeed » — la graine du hasard, décidée par l'utilisatrice le
 * 28 novembre. Le mot est celui de LiveCode et de SuperCard ; HyperCard ne
 * connaît ni « the randomSeed » ni « the randSeed » (mesuré par elle DANS
 * HYPERCARD, le même soir) : c'est une extension de HC, annoncée.
 *
 * Ce que le noyau doit faire, et que ce harnais tient :
 *   1. non posée, elle se lit 1 — la graine de rand() quand personne
 *      n'appelle srand ;
 *   2. la même graine redonne les mêmes tirages, par random comme par any ;
 *   3. relue, elle rend la dernière graine posée, même après des tirages ;
 *   4. hors de son domaine, ou pas un nombre, elle se refuse et ne change
 *      rien ;
 *   5. hc_graine_hasard, la porte de l'hôte, pose la même chose. */
#include "hc_core.h"
#include <stdio.h>

static void ligne(HcLineKind k, int d, const char *t)
{
    (void)d;
    if (k == HC_ERR || k == HC_MSG) printf("      %s%s\n",
                                              k == HC_ERR ? "[ERR] " : "", t);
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
    hc_set_host(&h);

    Object *st = hc_new_stack("T");
    Object *bg = hc_new_background(st, "F");
    Object *c  = hc_new_card(st, bg, "C");
    B = hc_new_button(c, "script");
    hc_set_current_card(c);

    puts("== 1. non posée ==");
    joue("put the randomSeed");

    puts("\n== 2. la même graine, les mêmes tirages ==");
    joue("set the randomSeed to 1990\n"
         "put random(1000) && random(1000) && random(1000) into a\n"
         "put any item of \"a,b,c,d,e,f,g\" after a\n"
         "set the randomSeed to 1990\n"
         "put random(1000) && random(1000) && random(1000) into b\n"
         "put any item of \"a,b,c,d,e,f,g\" after b\n"
         "put (a = b) && a");
    joue("set the randomSeed to 7\n"
         "put random(1000) into a\n"
         "set the randomSeed to 8\n"
         "put random(1000) into b\n"
         "put a = b");

    puts("\n== 3. relue après des tirages ==");
    joue("set the randomSeed to 42\nget random(10)\nget random(10)\n"
         "put the randomSeed");

    puts("\n== 4. refusée hors de son domaine ==");
    joue("set the randomSeed to 42\nset the randomSeed to -1\nput the randomSeed");
    joue("set the randomSeed to 3000000000\nput the randomSeed");
    joue("set the randomSeed to \"zorglub\"\nput the randomSeed");
    joue("set the randomSeed to 0\nput the randomSeed");

    puts("\n== 5. posée par l'hôte ==");
    hc_graine_hasard(1990);
    joue("put the randomSeed && random(1000)");
    joue("set the randomSeed to 1990\nput random(1000)");
    hc_graine_hasard(-5);
    joue("put the randomSeed");

    hc_free(st);
    return 0;
}
