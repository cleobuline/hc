#include "hc_core.h"
#include <stdio.h>
int main(void)
{
    Object *stack = hc_new_stack("Test");
    Object *bg    = hc_new_background(stack, "Fond");
    Object *c1    = hc_new_card(stack, bg, "Une");
    Object *btn   = hc_new_button(c1, "B1");
    hc_set_current_card(c1);
    hc_set_script(c1,
      "on drawChart\n"
      "  put \"dedans\"\n"
      "  exit to HyperCard\n"
      "end drawChart\n");
    hc_set_script(btn,
      "on mouseUp\n"
      "debug raz\n"
      "  drawChart\n"
      "end mouseUp\n"
      "on bilan\n"
      "debug bilan\n"
      "end bilan\n");
    hc_send(btn, "mouseUp");
    /* À part : « exit to HyperCard » arrête aussi mouseUp, qui portait le
     * bilan (mesuré le 24 décembre, docs/mesures/exit_to_hypercard.txt). */
    hc_send(btn, "bilan");
    hc_free(stack);
    return 0;
}
