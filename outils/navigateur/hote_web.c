/* hote_web.c — LE NOYAU DE HC DANS UN NAVIGATEUR : la preuve de concept.
 *
 * Le 1er décembre, l'utilisatrice a voulu essayer « la version
 * WebAssembly » : HC dans une page web, un jour sur labynet.fr. Avant les
 * cartes, le dessin et les champs, une seule question : le noyau, tel
 * quel, compile-t-il pour le navigateur, et y répond-il ? Cet hôte ne fait
 * que la BOÎTE DE MESSAGE : la page lui passe une ligne, il la joue par
 * hc_do(), et rend ce que la boîte affiche, plus les erreurs.
 *
 * Le noyau est le vrai, sans une ligne changée. Ce qui manque encore, et
 * qui n'est PAS essayé : les cartes à l'écran, la peinture, les champs,
 * les menus, le son, les modules (WAMR n'est pas compilé ici : un XCMD
 * appelé échoue), et les boucles longues, qui figent la page tant qu'elles
 * tournent.
 *
 * Il se construit par construit.sh, à côté. */
#include "hc_core.h"
#include <emscripten.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Ce que la dernière ligne a produit : les messages, les erreurs. */
static char  *sortie;
static size_t sortie_n, sortie_cap;

static void ajoute(const char *pre, const char *t)
{
    size_t n = strlen(pre) + strlen(t) + 1;
    if (sortie_n + n + 1 > sortie_cap) {
        size_t cap = (sortie_cap ? sortie_cap : 256);
        while (cap < sortie_n + n + 1) cap *= 2;
        char *s = realloc(sortie, cap);
        if (!s) return;
        sortie = s;
        sortie_cap = cap;
    }
    sortie_n += (size_t)sprintf(sortie + sortie_n, "%s%s\n", pre, t);
}

static void ligne(HcLineKind k, int d, const char *t)
{
    (void)d;
    if (k == HC_ERR) { while (*t == ' ') t++; ajoute("", t); }
}

/* Les dialogues. La page peut fournir les siens (Module.hcAsk,
 * Module.hcAnswer) : certaines pages, intégrées ailleurs, n'ont pas le
 * droit d'ouvrir ceux du navigateur. Sinon : prompt, alert, confirm. Tous
 * sont SYNCHRONES, comme le noyau les attend ; un dialogue dessiné dans la
 * page ne peut donc pas bloquer le script — pas encore. */
EM_JS(char *, web_prompt, (const char *q, const char *d), {
    var r = Module.hcAsk ? Module.hcAsk(UTF8ToString(q), UTF8ToString(d))
                         : window.prompt(UTF8ToString(q), UTF8ToString(d));
    if (r === null || r === undefined) return 0;
    return stringToNewUTF8(String(r));
});
EM_JS(char *, web_answer, (const char *q, const char *b1, const char *b2,
                           const char *b3), {
    var bs = [b1, b2, b3].filter(function (b) { return b; })
             .map(function (b) { return UTF8ToString(b); });
    var r;
    if (Module.hcAnswer) r = Module.hcAnswer(UTF8ToString(q), bs);
    else if (bs.length < 2) { window.alert(UTF8ToString(q)); r = bs[0]; }
    else r = window.confirm(UTF8ToString(q) + "\n\nOK = " + bs[0]
                            + "    Cancel = " + bs[1]) ? bs[0] : bs[1];
    return stringToNewUTF8(String(r || bs[0] || "OK"));
});
EM_JS(void, web_parle, (const char *t, const char *voix, const char *genre), {
    if (!window.speechSynthesis) return;
    var u = new SpeechSynthesisUtterance(UTF8ToString(t));
    var v = voix ? UTF8ToString(voix).toLowerCase() : "";
    if (v) {
        var l = speechSynthesis.getVoices();
        for (var i = 0; i < l.length; i++)
            if (l[i].name.toLowerCase().indexOf(v) >= 0) { u.voice = l[i]; break; }
    }
    speechSynthesis.speak(u);
});

static char *reponse;

static const char *demande(const char *q, const char *d)
{
    free(reponse);
    reponse = web_prompt(q ? q : "", d ? d : "");
    return reponse;
}

static char *bouton;

static const char *repond(const char *q, const char *b1, const char *b2,
                          const char *b3)
{
    free(bouton);
    bouton = web_answer(q ? q : "", b1 ? b1 : "OK", b2, b3);
    return bouton ? bouton : (b1 ? b1 : "OK");
}

static void parle(const char *t, const char *voix, const char *genre)
{
    web_parle(t ? t : "", voix, genre);
}

/* Une graine neuve à chaque ouverture de la page, comme l'application en
 * reçoit une à chaque lancement (AppDelegate.m). */
EM_JS(int, web_graine, (void), { return Math.floor(Math.random() * 2147483647); });

static Object *pile;

EMSCRIPTEN_KEEPALIVE
void hc_web_init(void)
{
    static HcHost h;
    h.line = ligne;
    h.ask = demande;
    h.answer = repond;
    h.parle = parle;
    hc_set_host(&h);
    hc_graine_hasard(web_graine());

    pile = hc_new_stack("Navigateur");
    Object *bg = hc_new_background(pile, "Fond");
    Object *carte = hc_new_card(pile, bg, "Carte");
    hc_set_current_card(carte);
}

/* Joue une ligne comme la boîte de message, et rend ce qu'on doit voir :
 * le contenu de la boîte, puis les erreurs éventuelles, une par ligne. */
EMSCRIPTEN_KEEPALIVE
const char *hc_web_do(const char *l)
{
    sortie_n = 0;
    if (sortie) sortie[0] = 0;
    hc_do(l);
    static char *tout;
    free(tout);
    const char *m = hc_message_lu();
    size_t n = strlen(m) + 2 + (sortie ? sortie_n : 0);
    tout = malloc(n);
    if (!tout) return "";
    snprintf(tout, n, "%s\n%s", m, sortie ? sortie : "");
    return tout;
}
