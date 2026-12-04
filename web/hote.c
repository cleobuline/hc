/* hote.c — HC DANS LE NAVIGATEUR : l'hôte web, première étape.
 *
 * Décidé par l'utilisatrice le 3 décembre (« demain on attaque le HC-Web »),
 * pour hc-web.labynet.fr. Le noyau est le vrai, le même que sur Mac ; cet
 * hôte remplace Cocoa. La page (index.html) lui demande :
 *
 *   hc_web_ouvre(chemin)   ouvre une pile posée dans le système de fichiers
 *                          d'Emscripten, va à sa première carte, et envoie
 *                          openStack et openCard ;
 *   hc_web_carte()         la carte courante, en JSON : sa taille, ses deux
 *                          dessins (PNG en base64), et chaque part du fond
 *                          puis de la carte, dans l'ordre de l'empilement ;
 *   hc_web_clic(x, y)      un clic : la part la plus haute sous le point
 *                          reçoit mouseDown puis mouseUp, sinon la carte ;
 *   hc_web_journal()       ce que le script a écrit (boîte de message,
 *                          erreurs) depuis la dernière lecture ;
 *   hc_web_touche(m, p)    une frappe, traduite par la page ;
 *   hc_web_idle()          le message idle, quand rien ne tourne.
 *
 * LES BOUCLES DE JEU. Un script qui tourne garde le fil du navigateur : sans
 * rien de plus, un « repeat » de Tetris figeait la page. Le noyau appelle
 * déjà l'hôte à chaque tour de boucle (le rappel idle) et pendant « wait » ;
 * ici, ce rappel redessine la carte et REND LA MAIN au navigateur, par
 * Asyncify (construit.sh) : la pile wasm est mise de côté, la page vit, et le
 * script reprend où il était. La page appelle donc ces fonctions en
 * asynchrone, et pendant qu'un script tourne elle ne lui envoie RIEN : un
 * clic devient « the mouseClick », une touche ne fait que changer
 * « the keysDown » — comme dans l'appli Mac, où les événements attendent la
 * fin du script.
 *
 * Les sons (« play ») sont des fichiers du serveur, sounds/<nom>.wav, joués
 * par le navigateur. Les dialogues sont ceux du navigateur. CE QUI MANQUE
 * ENCORE, et n'est pas essayé : la peinture par script, la saisie dans les
 * champs, les effets visuels, les icônes et les modules. */
#include "hc_core.h"
#include "hc_file.h"
#include <emscripten.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

/* ---- un tampon qui grandit ---- */
typedef struct { char *s; size_t n, cap; } Tampon;

static void ajoute_n(Tampon *t, const char *s, size_t n)
{
    if (t->n + n + 1 > t->cap) {
        size_t cap = t->cap ? t->cap : 4096;
        while (cap < t->n + n + 1) cap *= 2;
        char *u = realloc(t->s, cap);
        if (!u) return;
        t->s = u;
        t->cap = cap;
    }
    memcpy(t->s + t->n, s, n);
    t->n += n;
    t->s[t->n] = 0;
}
static void ajoute(Tampon *t, const char *s) { ajoute_n(t, s, strlen(s)); }
static void ajoutef(Tampon *t, const char *fmt, int a)
{
    char b[64];
    snprintf(b, sizeof b, fmt, a);
    ajoute(t, b);
}
/* Une chaîne JSON, échappée. Les octets UTF-8 passent tels quels. */
static void ajoute_json(Tampon *t, const char *s)
{
    ajoute(t, "\"");
    for (const unsigned char *p = (const unsigned char *)(s ? s : ""); *p; p++) {
        char b[8];
        if (*p == '"' || *p == '\\') { b[0] = '\\'; b[1] = (char)*p; ajoute_n(t, b, 2); }
        else if (*p == '\n') ajoute(t, "\\n");
        else if (*p == '\r') ajoute(t, "\\r");
        else if (*p == '\t') ajoute(t, "\\t");
        else if (*p < 0x20) { snprintf(b, sizeof b, "\\u%04x", *p); ajoute(t, b); }
        else ajoute_n(t, (const char *)p, 1);
    }
    ajoute(t, "\"");
}

/* ---- le journal : la boîte de message et les erreurs ---- */
static Tampon journal;

static void ligne(HcLineKind k, int d, const char *t)
{
    (void)d;
    if (k == HC_ERR) {
        while (*t == ' ') t++;
        ajoute(&journal, t);
        ajoute(&journal, "\n");
    }
}

/* ---- les dialogues et les sons, par le navigateur ---- */
EM_JS(char *, web_prompt, (const char *q, const char *d), {
    var r = window.prompt(UTF8ToString(q), UTF8ToString(d));
    if (r === null) return 0;
    return stringToNewUTF8(r);
});
EM_JS(char *, web_answer, (const char *q, const char *b1, const char *b2,
                           const char *b3), {
    var bs = [b1, b2, b3].filter(function (b) { return b; })
             .map(function (b) { return UTF8ToString(b); });
    var r;
    if (bs.length < 2) { window.alert(UTF8ToString(q)); r = bs[0]; }
    else r = window.confirm(UTF8ToString(q) + "\n\nOK = " + bs[0]
                            + "    Cancel = " + bs[1]) ? bs[0] : bs[1];
    return stringToNewUTF8(String(r || bs[0] || "OK"));
});
EM_JS(void, web_son, (const char *nom), {
    /* En minuscules : les noms de sons ne regardent pas la casse, et ceux
     * du serveur sont ceux de HC/sounds. Un son absent (« Basso », un son
     * du système macOS) se tait, sans erreur dans la page. */
    try {
        var a = new Audio("sounds/" + UTF8ToString(nom).toLowerCase() + ".wav");
        var p = a.play(); if (p && p.catch) p.catch(function () {});
    } catch (e) {}
});
EM_JS(void, web_parle, (const char *t, const char *voix), {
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
EM_JS(int, web_graine, (void), { return Math.floor(Math.random() * 2147483647); });

static char *reponse, *bouton;
static const char *demande(const char *q, const char *d)
{
    free(reponse);
    reponse = web_prompt(q ? q : "", d ? d : "");
    return reponse;
}
static const char *repond(const char *q, const char *b1, const char *b2,
                          const char *b3)
{
    free(bouton);
    bouton = web_answer(q ? q : "", b1 ? b1 : "OK", b2, b3);
    return bouton ? bouton : (b1 ? b1 : "OK");
}
static void joue(const char *nom) { if (nom && *nom) web_son(nom); }
static void parle(const char *t, const char *voix, const char *genre)
{
    (void)genre;
    web_parle(t ? t : "", voix);
}


/* ---- les boucles de jeu : rendre la main ----
 *
 * La page tient l'état du monde dans Module.hcEtat (index.html) : touches
 * tenues, bouton et position de la souris, clic en attente, Cmd-. demandé.
 * Le noyau le lit par global_get ; ce sont les mêmes mots et les mêmes codes
 * que HCview.m (« the keysDown » : charToNum du caractère en minuscule, et
 * les codes X11 de LiveCode pour les flèches, Retour, Échap…). */
EM_JS(char *, web_etat, (const char *nom), {
    var e = Module.hcEtat; if (!e) return 0;
    var n = UTF8ToString(nom).toLowerCase(), r = null;
    if (n === "keysdown") r = Array.from(e.tenues).sort(function (a, b) { return a - b; }).join(",");
    else if (n === "mouse") r = e.bouton ? "down" : "up";
    else if (n === "mouseloc") r = e.x + "," + e.y;
    else if (n === "mouseh") r = String(e.x);
    else if (n === "mousev") r = String(e.y);
    else if (n === "shiftkey") r = e.maj ? "down" : "up";
    else if (n === "optionkey") r = e.option ? "down" : "up";
    else if (n === "commandkey" || n === "cmdkey") r = e.cmd ? "down" : "up";
    if (r === null) return 0;
    return stringToNewUTF8(r);
});
/* Le clic arrivé pendant le script : 1 s'il y en a un, et où. Lu une fois. */
EM_JS(int, web_prend_clic, (int *xy), {
    var e = Module.hcEtat; if (!e || !e.clic) return 0;
    HEAP32[xy >> 2] = e.clic[0]; HEAP32[(xy >> 2) + 1] = e.clic[1];
    e.clic = null;
    return 1;
});
EM_JS(int, web_stop_demande, (void), {
    var e = Module.hcEtat; if (!e || !e.stop) return 0;
    e.stop = false; return 1;
});
/* Redessiner la carte, puis attendre l'image suivante de l'écran. */
EM_ASYNC_JS(void, web_image, (const char *json), {
    if (Module.hcDessine) Module.hcDessine(UTF8ToString(json));
    await new Promise(function (r) { requestAnimationFrame(function () { r(); }); });
});
/* Rien à montrer : souffler un instant, le temps que la page traite ses
 * événements. Un MessageChannel plutôt que setTimeout(0), que les
 * navigateurs étirent à quatre millisecondes. */
EM_ASYNC_JS(void, web_souffle, (void), {
    await new Promise(function (r) {
        var c = new MessageChannel(); c.port1.onmessage = function () { r(); };
        c.port2.postMessage(0);
    });
});

static int clic_x, clic_y, clic_eu;
static char glob[512];

const char *hc_web_carte(void);

static const char *monde(const char *nom)
{
    if (!nom) return NULL;
    if (strcasecmp(nom, "mouseClick") == 0) {
        int xy[2];
        if (web_prend_clic(xy)) { clic_x = xy[0]; clic_y = xy[1]; clic_eu = 1; }
        int eu = clic_eu;
        clic_eu = 0;
        return eu ? "true" : "false";
    }
    if (strcasecmp(nom, "clickLoc") == 0) {
        snprintf(glob, sizeof glob, "%d,%d", clic_x, clic_y); return glob;
    }
    if (strcasecmp(nom, "clickH") == 0) { snprintf(glob, sizeof glob, "%d", clic_x); return glob; }
    if (strcasecmp(nom, "clickV") == 0) { snprintf(glob, sizeof glob, "%d", clic_y); return glob; }
    char *r = web_etat(nom);
    if (!r) return NULL;
    snprintf(glob, sizeof glob, "%s", r);
    free(r);
    return glob;
}

static void souffle(void)
{
    if (web_stop_demande()) hc_interrompre();
    /* Le clic arrivé pendant le script est pris ici, pour que clickLoc le
     * garde même si le script ne demande the mouseClick que plus tard. */
    int xy[2];
    if (web_prend_clic(xy)) { clic_x = xy[0]; clic_y = xy[1]; clic_eu = 1; }
    if (hc_take_visual_dirty()) web_image(hc_web_carte());
    else web_souffle();
}

/* ---- ouvrir une pile ---- */
static Object *pile;

EMSCRIPTEN_KEEPALIVE
int hc_web_ouvre(const char *chemin)
{
    static HcHost h;
    static int pret = 0;
    if (!pret) {
        h.line = ligne;
        h.ask = demande;
        h.answer = repond;
        h.play_sound = joue;
        h.parle = parle;
        h.idle = souffle;
        h.global_get = monde;
        hc_set_host(&h);
        hc_graine_hasard(web_graine());
        pret = 1;
    }
    pile = hc_load(chemin);
    if (!pile) return 0;
    hc_register_stack(pile);
    Object *premiere = NULL;
    for (int i = 0; i < pile->nparts; i++)
        if (pile->parts[i]->type == OBJ_CARD) { premiere = pile->parts[i]; break; }
    if (!premiere) return 0;
    hc_set_current_card(premiere);
    hc_send(premiere, "openStack");
    hc_send(hc_current_card(), "openCard");
    return 1;
}

/* ---- décrire la carte ---- */
static void ajoute_couleur(Tampon *t, const char *nom, int c, int a)
{
    /* HC_COUL_POSEE | 0xRRGGBB, ou zéro : rien de posé (hc_core.h). */
    if (!(c & HC_COUL_POSEE)) return;
    int rvb = HC_COUL_RVB(c);
    char b[96];
    snprintf(b, sizeof b, ",\"%s\":\"rgba(%d,%d,%d,%.3f)\"", nom,
             (rvb >> 16) & 255, (rvb >> 8) & 255, rvb & 255, HC_ALPHA(a) / 255.0);
    ajoute(t, b);
}

static void ajoute_part(Tampon *t, Object *o, int du_fond, int *premier)
{
    if (!*premier) ajoute(t, ",");
    *premier = 0;
    ajoute(t, "{\"type\":");
    ajoute(t, o->type == OBJ_BUTTON ? "\"button\"" : "\"field\"");
    ajoutef(t, ",\"id\":%d", o->id);
    ajoutef(t, ",\"bg\":%d", du_fond);
    ajoutef(t, ",\"x\":%d", o->x);
    ajoutef(t, ",\"y\":%d", o->y);
    ajoutef(t, ",\"w\":%d", o->w);
    ajoutef(t, ",\"h\":%d", o->h);
    ajoutef(t, ",\"visible\":%d", o->visible);
    ajoutef(t, ",\"hilite\":%d", o->hilite);
    ajoutef(t, ",\"showName\":%d", o->showname);
    ajoutef(t, ",\"textSize\":%d", o->textsize);
    ajoutef(t, ",\"textStyle\":%d", o->textstyle);
    ajoutef(t, ",\"textAlign\":%d", o->text_align);
    ajoute(t, ",\"name\":");
    ajoute_json(t, o->name);
    ajoute(t, ",\"style\":");
    ajoute_json(t, o->style ? o->style : "");
    ajoute(t, ",\"textFont\":");
    ajoute_json(t, o->textfont ? o->textfont : "");
    ajoute_couleur(t, "backColor", o->backcolor, o->backalpha);
    ajoute_couleur(t, "foreColor", o->forecolor, o->forealpha);
    ajoute_couleur(t, "hiliteColor", o->hilitecolor, o->hilitealpha);
    if (o->points && o->npoints > 0) {
        ajoute(t, ",\"points\":[");
        for (int i = 0; i < o->npoints * 2; i++) {
            if (i) ajoute(t, ",");
            ajoutef(t, "%d", o->points[i]);
        }
        ajoute(t, "]");
    }
    if (o->type == OBJ_FIELD) {
        ajoute(t, ",\"text\":");
        ajoute_json(t, hc_field_text(o));
    }
    ajoute(t, "}");
}

static Tampon carte_json;

EMSCRIPTEN_KEEPALIVE
const char *hc_web_carte(void)
{
    carte_json.n = 0;
    if (carte_json.s) carte_json.s[0] = 0;
    Object *c = hc_current_card();
    if (!c) return "{}";
    Object *st = c->owner;
    Object *bg = c->bg;
    ajoutef(&carte_json, "{\"width\":%d", st && st->w > 0 ? st->w : 512);
    ajoutef(&carte_json, ",\"height\":%d", st && st->h > 0 ? st->h : 342);
    ajoute(&carte_json, ",\"stack\":");
    ajoute_json(&carte_json, st ? st->name : "");
    ajoute(&carte_json, ",\"card\":");
    ajoute_json(&carte_json, c->name);
    ajoute(&carte_json, ",\"bgPaint\":");
    ajoute_json(&carte_json, bg ? hc_paint_of(bg) : "");
    ajoute(&carte_json, ",\"cardPaint\":");
    ajoute_json(&carte_json, hc_paint_of(c));
    ajoute(&carte_json, ",\"parts\":[");
    int premier = 1;
    if (bg)
        for (int i = 0; i < bg->nparts; i++)
            ajoute_part(&carte_json, bg->parts[i], 1, &premier);
    for (int i = 0; i < c->nparts; i++)
        ajoute_part(&carte_json, c->parts[i], 0, &premier);
    ajoute(&carte_json, "]}");
    return carte_json.s ? carte_json.s : "{}";
}

/* ---- un clic ---- */
static int dedans(Object *o, int x, int y)
{
    return o->visible && x >= o->x && x < o->x + o->w && y >= o->y && y < o->y + o->h;
}

EMSCRIPTEN_KEEPALIVE
void hc_web_clic(int x, int y)
{
    Object *c = hc_current_card();
    if (!c) return;
    Object *cible = NULL;
    /* La carte est au-dessus du fond ; dans chaque couche, la dernière part
     * est la plus haute. */
    for (int i = c->nparts - 1; i >= 0 && !cible; i--)
        if (dedans(c->parts[i], x, y)) cible = c->parts[i];
    if (c->bg)
        for (int i = c->bg->nparts - 1; i >= 0 && !cible; i--)
            if (dedans(c->bg->parts[i], x, y)) cible = c->bg->parts[i];
    if (!cible) cible = c;
    clic_x = x;
    clic_y = y;
    hc_send(cible, "mouseDown");
    /* mouseDown a pu supprimer la part (« delete me ») : on ne lui envoie
     * mouseUp que si elle vit encore. */
    if (hc_object_is_live(cible)) hc_send(cible, "mouseUp");
}

/* ---- le journal, lu par la page ---- */
static Tampon lu;

EMSCRIPTEN_KEEPALIVE
const char *hc_web_journal(void)
{
    lu.n = 0;
    if (lu.s) lu.s[0] = 0;
    ajoute(&lu, journal.s ? journal.s : "");
    journal.n = 0;
    if (journal.s) journal.s[0] = 0;
    return lu.s ? lu.s : "";
}

EMSCRIPTEN_KEEPALIVE
const char *hc_web_message(void) { return hc_message_lu(); }

/* ---- le clavier ----
 *
 * Comme HCview.m (performKeyEquivalent:… keyDown:) : la touche part à la
 * carte courante, sous la forme d'un message et de son paramètre —
 * keyDown "a", arrowKey "left", returnKey, enterKey, tabKey. La page fait
 * la traduction des touches du navigateur. Pas encore de champ en saisie :
 * tout va donc à la carte. */
EMSCRIPTEN_KEEPALIVE
int hc_web_touche(const char *message, const char *param)
{
    Object *c = hc_current_card();
    if (!c || !message || !*message) return 0;
    return hc_send_arg(c, message, param && *param ? param : NULL);
}

/* ---- idle, quand rien ne tourne ----
 * Comme l'appli Mac (HCview.m), la page l'envoie à la carte une dizaine de
 * fois par seconde. Rend 1 si quelque chose de visible a changé. */
EMSCRIPTEN_KEEPALIVE
int hc_web_idle(void)
{
    Object *c = hc_current_card();
    if (c && !hc_is_running()) hc_send(c, "idle");
    return hc_take_visual_dirty();
}
