/* modules.c — LES MODULES D'UNE PILE DANS LE NAVIGATEUR : les XCMD et les
 * XFCN en WebAssembly, pour HC-Web.
 *
 * Le pendant de HC/hc_wasm.c, avec la même interface (hc_wasm.h) et les
 * mêmes règles. Ce qui est REPRIS d'hc_wasm.c, presque mot pour mot : le
 * rangement des modules dans la pile, la vérification de leurs imports et
 * exports, les fenêtres (NewXWindow) et leurs événements — xOpenEvt après
 * l'appel qui les ouvre, xCloseEvt, xSendEvt, xGetPropEvt, xSetPropEvt —,
 * la boîte aux paramètres et ce que l'externe rend. Une correction de l'un
 * se reporte dans l'autre : ce sont deux sites jumeaux.
 *
 * Ce qui CHANGE, c'est l'exécution. Sur Mac, WAMR interprète le module dans
 * un fil à part, pendant que le fil de HC respire et sert ses rappels. Ici,
 * c'est le WebAssembly du navigateur, bien plus rapide, sur le fil de la
 * page : le module est compilé et instancié en asynchrone (Asyncify — un
 * navigateur refuse de compiler en synchrone un module de plus de 4 Ko sur
 * ce fil), puis appelé en synchrone, et ses rappels entrent directement
 * dans le noyau.
 *
 * Ce que cela coûte, décidé par l'utilisatrice le 5 décembre (« on oublie
 * stepfast ») : un module ne peut pas boucler en attendant un clic — la
 * page ne vivrait plus pendant ce temps. Button répond donc toujours oui :
 * « stepfast » de MACCAM y fait un seul pas. Et Cmd-. n'arrête pas un
 * module qui boucle ; le navigateur, lui, propose d'arrêter la page.
 *
 * DRAGGRAYRGN (l'XFCN FullDrag) tient la main sur Mac tant que la souris
 * est enfoncée. Ici, un appel synchrone ne peut pas attendre la souris : au
 * premier passage, le rappel NOTE la demande et interrompt le module ; le
 * noyau, qui sait attendre (Asyncify), fait glisser le contour dans la page
 * jusqu'au relâchement ; puis il relance l'externe sur une instance neuve,
 * et le rappel rend aussitôt le déplacement mesuré. C'est juste pour un
 * module qui, avant DragGrayRgn, ne fait que lire — FullDrag : la souris,
 * le rect de la carte, la Majuscule. Un module qui écrirait avant le
 * referait deux fois.
 *
 * Pendant un appel, un rappel peut faire tourner du script
 * (SendCardMessage) ; celui-ci ne rend pas la main au navigateur — elle ne
 * peut pas repasser à travers le module : hc_web_peut_dormir le dit au
 * noyau, et l'hôte ne souffle pas (hote.c). */
#include "hc_wasm.h"
#include "hc_core.h"
#include <emscripten.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

struct HcModule {
    char          *nom;
    unsigned char *octets;
    size_t         n;
    int            compile;     /* 0 : pas encore ; 1 : prêt ; -1 : refusé */
    int            instancie;   /* l'instance existe, côté page */
    int            en_cours;
};

/* LE BLOC DE PARAMÈTRES (hc_xcmd.h), comme hc_wasm.c. */
enum {
    BLOC_TAILLE = 76, BLOC_PARAMS = 4, BLOC_RETOUR = 68, BLOC_PASSE = 72,
    EV_TAILLE = 48, EV_FENETRE = 4, EV_PARAMS = 8, EV_RESULTAT = 44,
    NIDS_MAX = 8
};
enum {
    X_OUVRE = 1000, X_FERME = 1001,
    X_ENVOIE = 1200, X_POSE = 1201, X_LIT = 1202
};

typedef struct {
    int         what;
    int         fenetre;
    const char *params[2];
    int         nparams;
} Evenement;

/* L'appel en cours, à chaque profondeur : ses rappels y trouvent leur
 * module, et la chaîne qu'ils ont rendue. */
typedef struct {
    struct HcModule *mo;
    const char      *nom_externe;
    char            *rendu;
} Appel;
static Appel g_appels[NIDS_MAX];
static int   g_profondeur;

static Appel *courant(void)
{
    return g_profondeur > 0 ? &g_appels[g_profondeur - 1] : NULL;
}

int hc_module_actif(void) { return g_profondeur > 0; }
void hc_module_delai(double secondes) { (void)secondes; }   /* rien ne s'arrête ici */

/* Le noyau demande s'il peut rendre la main au navigateur pendant un
 * « wait » (hc_core.c, attends) : pas au milieu d'un appel de module. */
EMSCRIPTEN_KEEPALIVE
int hc_web_peut_dormir(void) { return g_profondeur == 0; }

/* ---- côté page : WebAssembly ----
 *
 * Chaque module a sa fiche dans Module.hcMods, sous l'adresse de sa
 * struct : le module compilé, son instance, sa mémoire. Les rappels lisent
 * ses chaînes et ses tampons dans sa mémoire, en vérifient les bornes — ce
 * que WAMR fait sur Mac —, et les passent au noyau par les fonctions
 * hc_web_mod_…, plus bas. */
EM_ASYNC_JS(int, js_compile, (int cle, const unsigned char *o, int n, char *pourquoi, int np), {
    const dis = t => { stringToUTF8(t, pourquoi, np); return 0; };
    Module.hcMods = Module.hcMods || {};
    let mod;
    try { mod = await WebAssembly.compile(HEAPU8.slice(o, o + n)); }
    catch (e) { return dis("ce n'est pas un module WebAssembly lisible (" + e.message + ")"); }
    const RAPPELS = ['SendCardMessage', 'EvalExpr', 'GetGlobal', 'SetGlobal', 'GetFieldByName',
                     'GetFieldByNum', 'GetFieldByID', 'SetFieldByName', 'SetFieldByNum', 'SetFieldByID',
                     'hc_rendu', 'NewXWindow', 'CloseXWindow', 'DrawXWindow', 'CopyXWindow', 'Button',
                     'GetCardPicture', 'HMGetBalloons', 'HMShowBalloon', 'DragGrayRgn'];
    for (const im of WebAssembly.Module.imports(mod))
        if (im.kind !== 'function' || im.module !== 'hc' || !RAPPELS.includes(im.name))
            return dis("le module demande « " + im.module + "." + im.name + " », que HC ne fournit pas");
    let externes = 0, boite = 0, memoire = 0;
    for (const ex of WebAssembly.Module.exports(mod)) {
        if (ex.kind === 'memory' && ex.name === 'memory') memoire = 1;
        else if (ex.kind === 'function' && ex.name === 'hc_boite') boite = 1;
        else if (ex.kind === 'function' && /^(XCMD|XFCN) ./.test(ex.name)) externes++;
    }
    if (!externes) return dis("le module n'apporte aucun XCMD ni XFCN");
    if (!memoire) return dis("le module n'exporte pas sa mémoire");
    if (!boite) return dis("le module n'a pas de boîte aux paramètres (hc_boite) : est-il compilé avec le kit de HC ?");
    Module.hcMods[cle] = { mod, inst: null, mem: null, faute: "" };
    return 1;
});

/* Les noms de ses externes, une ligne chacun. Rend leur nombre. */
EM_JS(int, js_externes, (int cle, char *out, int n), {
    const r = Module.hcMods && Module.hcMods[cle];
    if (!r) return -1;
    const noms = WebAssembly.Module.exports(r.mod)
        .filter(e => e.kind === 'function' && /^(XCMD|XFCN) ./.test(e.name)).map(e => e.name);
    stringToUTF8(noms.join('\n'), out, n);
    return noms.length;
});

EM_ASYNC_JS(int, js_instancie, (int cle, char *pourquoi, int np), {
    const r = Module.hcMods && Module.hcMods[cle];
    if (!r) { stringToUTF8("le module n'est pas chargé", pourquoi, np); return 0; }
    const octets = () => new Uint8Array(r.mem.buffer);
    const faute = m => { throw new WebAssembly.RuntimeError(m); };
    const borne = (p, n) => { if (p < 0 || n < 0 || p + n > r.mem.buffer.byteLength) faute('out of bounds memory access'); };
    const chaine = p => {
        const u = octets(); let e = p;
        if (p <= 0 || p >= u.length) faute('out of bounds memory access');
        while (e < u.length && u[e]) e++;
        if (e >= u.length) faute('out of bounds memory access');
        return new TextDecoder().decode(u.subarray(p, e));
    };
    // Une chaîne du module, recopiée dans le noyau le temps d'un appel.
    const avec = (texts, f) => {
        const ps = texts.map(t => t === null ? 0 : stringToNewUTF8(t));
        try { return f(...ps); } finally { for (const p of ps) if (p) _free(p); }
    };
    // Un tampon du module, recopié dans le noyau.
    const tampon = (p, n) => { borne(p, n); const k = _malloc(n || 1); HEAPU8.set(octets().subarray(p, p + n), k); return k; };
    const hc = {
        SendCardMessage: p => avec([chaine(p)], a => Module._hc_web_mod_ligne(a)),
        EvalExpr:        p => avec([chaine(p)], a => Module._hc_web_mod_evalue(a)),
        GetGlobal:       p => avec([chaine(p)], a => Module._hc_web_mod_globale(a)),
        SetGlobal:       (p, q) => avec([chaine(p), chaine(q)], (a, b) => Module._hc_web_mod_pose_globale(a, b)),
        GetFieldByName:  (c, p) => avec([chaine(p)], a => Module._hc_web_mod_champ(c, a, 0, 0)),
        GetFieldByNum:   (c, n) => Module._hc_web_mod_champ(c, 0, n, 0),
        GetFieldByID:    (c, n) => Module._hc_web_mod_champ(c, 0, n, 1),
        SetFieldByName:  (c, p, v) => avec([chaine(p), chaine(v)], (a, b) => Module._hc_web_mod_pose_champ(c, a, 0, 0, b)),
        SetFieldByNum:   (c, n, v) => avec([chaine(v)], b => Module._hc_web_mod_pose_champ(c, 0, n, 0, b)),
        SetFieldByID:    (c, n, v) => avec([chaine(v)], b => Module._hc_web_mod_pose_champ(c, 0, n, 1, b)),
        // hc_rendu(tampon, taille) : la dernière chaîne rendue, coupée à la
        // taille, zéro final compris. Elle ne sert qu'une fois.
        hc_rendu: (dst, n) => {
            if (n <= 0) return;
            borne(dst, n);
            const p = Module._hc_web_mod_rendu();
            const s = p ? HEAPU8.subarray(p, p + Module._hc_web_mod_rendu_long()) : new Uint8Array(0);
            const l = Math.min(s.length, n - 1);
            const u = octets(); u.set(s.subarray(0, l), dst); u[dst + l] = 0;
            Module._hc_web_mod_rendu_oublie();
        },
        NewXWindow: (g, h, d, b, t, vis, st, fl) => avec([chaine(t)], a => Module._hc_web_mod_ouvre(g, h, d, b, a, vis, st, fl)),
        CloseXWindow: w => Module._hc_web_mod_ferme(w),
        // Les tailles se vérifient ici, comme rappel_draw_xwindow : la
        // mémoire doit tenir l'image annoncée, et la palette ses 256
        // couleurs. L'échelle est bornée.
        DrawXWindow: (w, px, npx, l, h, pal, npal, e) => {
            if (l <= 0 || h <= 0 || l * h > npx || npal < 768) return;
            const a = tampon(px, l * h), b = tampon(pal, 768);
            try { Module._hc_web_mod_dessine(w, a, l, h, b, e < 1 ? 1 : e > 64 ? 64 : e); }
            finally { _free(a); _free(b); }
        },
        CopyXWindow: w => Module._hc_web_mod_copie(w),
        Button: () => Module._hc_web_mod_bouton(),
        GetCardPicture: (g, h, d, b, p, n) => {
            const l = d - g, t = b - h;
            if (n <= 0 || l <= 0 || t <= 0 || l > n || t > n || l * t > n) return 0;
            borne(p, l * t);
            const k = _malloc(l * t);
            try {
                const r2 = Module._hc_web_mod_peinture(g, h, d, b, k);
                octets().set(HEAPU8.subarray(k, k + l * t), p);
                return r2;
            } finally { _free(k); }
        },
        HMGetBalloons: () => Module._hc_web_mod_bulles(),
        HMShowBalloon: (p, g, h, d, b) => avec([chaine(p)], a => Module._hc_web_mod_bulle(a, g, h, d, b)),
        // Le glisser se fait HORS de l'appel (voir en tête) : la demande
        // notée, le module interrompu ; à la relance, le déplacement mesuré.
        DragGrayRgn: (p, taille, dh, dv, lg, lh, ld, lb, mg, mh, md, mb, axe) => {
            if (Module.hcGlisserRendu !== undefined) {
                const r = Module.hcGlisserRendu;
                delete Module.hcGlisserRendu;
                return r;
            }
            const n = taille / 16 | 0;
            if (n <= 0 || n > 64) return 0;
            borne(p, n * 16);
            const v = new DataView(r.mem.buffer, p, n * 16), rects = [];
            for (let i = 0; i < n * 4; i++) rects.push(v.getInt32(4 * i, true));
            Module.hcGlisserDemande = { rects, n, depart: [dh, dv], limite: [lg, lh, ld, lb],
                                        marge: [mg, mh, md, mb], axe };
            throw new Error('hc-glisser');
        },
    };
    try {
        r.inst = await WebAssembly.instantiate(r.mod, { hc });
        r.mem = r.inst.exports.memory;
        return 1;
    } catch (e) {
        stringToUTF8(e.message, pourquoi, np);
        r.inst = null;
        return 0;
    }
});

EM_JS(void, js_desinstancie, (int cle), {
    const r = Module.hcMods && Module.hcMods[cle];
    if (r) { r.inst = null; r.mem = null; }
});
EM_JS(void, js_oublie, (int cle), {
    if (Module.hcMods) delete Module.hcMods[cle];
});

/* L'adresse que hc_boite rend pour `taille` octets, ou 0 (une faute la note). */
EM_JS(int, js_boite, (int cle, int taille), {
    const r = Module.hcMods[cle];
    try {
        const b = r.inst.exports.hc_boite(taille) >>> 0;
        if (!b || b + taille > r.mem.buffer.byteLength) return 0;
        return b;
    } catch (e) { r.faute = e.message; return -1; }
});
EM_JS(int, js_ecris, (int cle, int adr, const unsigned char *src, int n), {
    const r = Module.hcMods[cle];
    if (adr < 0 || adr + n > r.mem.buffer.byteLength) return 0;
    new Uint8Array(r.mem.buffer).set(HEAPU8.subarray(src, src + n), adr);
    return 1;
});
EM_JS(int, js_lis, (int cle, int adr, unsigned char *dst, int n), {
    const r = Module.hcMods[cle];
    if (adr < 0 || adr + n > r.mem.buffer.byteLength) return 0;
    HEAPU8.set(new Uint8Array(r.mem.buffer, adr, n), dst);
    return 1;
});
/* Une chaîne du module à l'adresse `adr`, dans `out` ; -1 si elle sort de
 * sa mémoire. */
EM_JS(int, js_chaine, (int cle, int adr, char *out, int n), {
    const r = Module.hcMods[cle], u = new Uint8Array(r.mem.buffer);
    if (adr <= 0 || adr >= u.length) return -1;
    let e = adr;
    while (e < u.length && u[e]) e++;
    if (e >= u.length) return -1;
    stringToUTF8(new TextDecoder().decode(u.subarray(adr, e)), out, n);
    return 1;
});
/* L'externe, sur le bloc `b`. Rend 1, ou 0 sur une faute, notée. */
EM_JS(int, js_appelle, (int cle, const char *nom, int b), {
    const r = Module.hcMods[cle];
    try { r.inst.exports[UTF8ToString(nom)](b); return 1; }
    catch (e) {
        if (e && e.message === 'hc-glisser') return 2;     /* DragGrayRgn : voir en tête */
        r.faute = e.message || String(e); return 0;
    }
});
/* Le glisser noté par DragGrayRgn, fait dans la page (Module.hcGlisse),
 * jusqu'au relâchement ; son résultat attend la relance, à la façon du
 * Toolbox : le vertical en haut, l'horizontal en bas, 0x80008000 hors de la
 * marge. Sans page ou sans demande : un déplacement nul. */
EM_ASYNC_JS(void, js_glisse, (int peut_attendre), {
    const d = Module.hcGlisserDemande;
    delete Module.hcGlisserDemande;
    let r = 0;
    if (d && peut_attendre && Module.hcGlisse) r = await Module.hcGlisse(d);
    Module.hcGlisserRendu = r | 0;
});
EM_JS(void, js_faute, (int cle, char *out, int n), {
    const r = Module.hcMods && Module.hcMods[cle];
    stringToUTF8(r && r.faute ? r.faute : 'faute inconnue', out, n);
});

/* ---- charger ---- */

static int est_externe(const char *nom)
{
    return (!strncmp(nom, "XCMD ", 5) || !strncmp(nom, "XFCN ", 5)) && nom[5];
}

static int charge(struct HcModule *mo, char *pourquoi, size_t np)
{
    if (mo->compile > 0) return 0;
    if (mo->n == 0) { snprintf(pourquoi, np, "le module est vide"); return -1; }
    if (mo->n > HC_MODULE_OCTETS_MAX) {
        snprintf(pourquoi, np, "le module fait %zu octets, %d au plus", mo->n,
                 HC_MODULE_OCTETS_MAX);
        return -1;
    }
    if (!js_compile((int)(intptr_t)mo, mo->octets, (int)mo->n, pourquoi, (int)np)) {
        mo->compile = -1;
        return -1;
    }
    mo->compile = 1;
    return 0;
}

/* ---- les fenêtres des modules, comme hc_wasm.c ---- */
typedef struct {
    int              id;
    char             nom[256];
    struct HcModule *mo;
    char             externe[80];
    int              a_ouvrir;
} Fenetre;

enum { FENETRES_MAX = 32 };
static Fenetre g_fenetres[FENETRES_MAX];
static int     g_dernier_id;

static Fenetre *fenetre_d_id(int id)
{
    if (id <= 0) return NULL;
    for (int i = 0; i < FENETRES_MAX; i++)
        if (g_fenetres[i].id == id) return &g_fenetres[i];
    return NULL;
}

static Fenetre *fenetre_de_nom(const char *nom)
{
    Fenetre *f = NULL;
    for (int i = 0; i < FENETRES_MAX; i++)
        if (g_fenetres[i].id && !strcasecmp(g_fenetres[i].nom, nom)
            && (!f || g_fenetres[i].id > f->id))
            f = &g_fenetres[i];
    return f;
}

static void oublie(Fenetre *f)
{
    int id = f->id;
    memset(f, 0, sizeof *f);
    hc_xw_ferme(id);
}

static void fenetres_fermees_avec(const struct HcModule *mo)
{
    for (int i = 0; i < FENETRES_MAX; i++)
        if (g_fenetres[i].id && g_fenetres[i].mo == mo) oublie(&g_fenetres[i]);
}

static void desinstancie(struct HcModule *mo)
{
    fenetres_fermees_avec(mo);
    if (mo->instancie) js_desinstancie((int)(intptr_t)mo);
    mo->instancie = 0;
}

static void decharge(struct HcModule *mo)
{
    desinstancie(mo);
    js_oublie((int)(intptr_t)mo);
    mo->compile = 0;
}

/* ---- les modules d'une pile, comme hc_wasm.c ---- */

static struct HcModule *cherche(const Object *pile, const char *nom, int *rang)
{
    if (!pile || !nom) return NULL;
    for (int i = 0; i < pile->nmodules; i++)
        if (!strcasecmp(pile->modules[i]->nom, nom)) {
            if (rang) *rang = i;
            return pile->modules[i];
        }
    return NULL;
}

static struct HcModule *range(Object *pile, const char *nom,
                              const unsigned char *octets, size_t n)
{
    struct HcModule *mo = cherche(pile, nom, NULL);
    unsigned char *o = malloc(n ? n : 1);
    char *nm = mo ? NULL : strdup(nom);
    if (!o || (!mo && !nm)) { free(o); free(nm); return NULL; }
    memcpy(o, octets, n);
    if (!mo) {
        if (pile->nmodules == pile->capmodules) {
            int cap = pile->capmodules ? pile->capmodules * 2 : 4;
            struct HcModule **v = realloc(pile->modules, (size_t)cap * sizeof *v);
            if (!v) { free(o); free(nm); return NULL; }
            pile->modules = v;
            pile->capmodules = cap;
        }
        mo = calloc(1, sizeof *mo);
        if (!mo) { free(o); free(nm); return NULL; }
        mo->nom = nm;
        pile->modules[pile->nmodules++] = mo;
    } else {
        decharge(mo);
        free(mo->octets);
    }
    mo->octets = o;
    mo->n = n;
    return mo;
}

int hc_module_ajoute(Object *pile, const char *nom,
                     const unsigned char *octets, size_t n,
                     char *pourquoi, size_t npourquoi)
{
    if (!pile || !nom || !*nom || !octets) {
        snprintf(pourquoi, npourquoi, "il manque la pile, le nom ou le module");
        return -1;
    }
    struct HcModule *ancien = cherche(pile, nom, NULL);
    if (ancien && ancien->en_cours) {
        snprintf(pourquoi, npourquoi, "le module « %s » est en cours", nom);
        return -1;
    }
    /* Vérifié AVANT d'être rangé, comme hc_wasm.c : un module refusé ne
     * remplace pas celui qui marchait. */
    struct HcModule essai = { .octets = (unsigned char *)octets, .n = n };
    if (charge(&essai, pourquoi, npourquoi) < 0) return -1;
    js_oublie((int)(intptr_t)&essai);
    if (!range(pile, nom, octets, n)) {
        snprintf(pourquoi, npourquoi, "mémoire insuffisante");
        return -1;
    }
    return 0;
}

int hc_module_pose(Object *pile, const char *nom,
                   const unsigned char *octets, size_t n)
{
    if (!pile || !nom || !*nom || !octets) return -1;
    struct HcModule *ancien = cherche(pile, nom, NULL);
    if (ancien && ancien->en_cours) return -1;
    return range(pile, nom, octets, n) ? 0 : -1;
}

int hc_module_retire(Object *pile, const char *nom)
{
    int i = 0;
    struct HcModule *mo = cherche(pile, nom, &i);
    if (!mo || mo->en_cours) return 0;
    decharge(mo);
    free(mo->nom);
    free(mo->octets);
    free(mo);
    memmove(&pile->modules[i], &pile->modules[i + 1],
            (size_t)(pile->nmodules - i - 1) * sizeof *pile->modules);
    pile->nmodules--;
    return 1;
}

int hc_module_nombre(const Object *pile) { return pile ? pile->nmodules : 0; }

const char *hc_module_nom(const Object *pile, int i)
{
    if (!pile || i < 0 || i >= pile->nmodules) return NULL;
    return pile->modules[i]->nom;
}

const unsigned char *hc_module_octets(const Object *pile, int i, size_t *n)
{
    if (!pile || i < 0 || i >= pile->nmodules) { if (n) *n = 0; return NULL; }
    if (n) *n = pile->modules[i]->n;
    return pile->modules[i]->octets;
}

/* Comme hc_wasm.c : des noms entiers, puis « … » s'il en manque. */
int hc_module_externes(const Object *pile, int i, char *liste, size_t taille)
{
    if (taille) liste[0] = '\0';
    if (!pile || i < 0 || i >= pile->nmodules) return -1;
    struct HcModule *mo = pile->modules[i];
    char pourquoi[200];
    if (charge(mo, pourquoi, sizeof pourquoi) < 0) return -1;
    static char tous[8192];
    int k = js_externes((int)(intptr_t)mo, tous, (int)sizeof tous);
    if (k <= 0) return k;
    size_t pos = 0;
    int premier = 1;
    for (char *nom = strtok(tous, "\n"); nom; nom = strtok(NULL, "\n")) {
        const char *sep = premier ? "" : "\n";
        premier = 0;
        if (pos + strlen(sep) + strlen(nom) < taille) {
            int w = snprintf(liste + pos, taille - pos, "%s%s", sep, nom);
            if (w > 0) pos += (size_t)w;
        } else {
            if (pos + strlen(sep) + strlen("…") < taille)
                snprintf(liste + pos, taille - pos, "%s…", sep);
            break;
        }
    }
    return k;
}

void hc_modules_libere(Object *pile)
{
    if (!pile) return;
    for (int i = 0; i < pile->nmodules; i++) {
        struct HcModule *mo = pile->modules[i];
        decharge(mo);
        free(mo->nom);
        free(mo->octets);
        free(mo);
    }
    free(pile->modules);
    pile->modules = NULL;
    pile->nmodules = pile->capmodules = 0;
}

/* ---- l'appel ---- */

static void pose32(unsigned char *p, uint32_t v)
{
    p[0] = (unsigned char)v; p[1] = (unsigned char)(v >> 8);
    p[2] = (unsigned char)(v >> 16); p[3] = (unsigned char)(v >> 24);
}

static uint32_t lis32(const unsigned char *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16
         | (uint32_t)p[3] << 24;
}

/* Le nom d'export exact de cet externe : HyperTalk ne distingue pas les
 * capitales, un export si. */
static int export_de(struct HcModule *mo, const char *genre, const char *nom,
                     char *exact, size_t nexact)
{
    static char tous[8192];
    if (js_externes((int)(intptr_t)mo, tous, (int)sizeof tous) <= 0) return 0;
    for (char *e = strtok(tous, "\n"); e; e = strtok(NULL, "\n")) {
        if (strncmp(e, genre, 4) != 0 || e[4] != ' ') continue;
        if (strcasecmp(e + 5, nom) != 0) continue;
        snprintf(exact, nexact, "%s", e);
        return 1;
    }
    return 0;
}

static void depose(unsigned char *q, uint32_t b, uint32_t *o,
                   const char *s, unsigned char *ou)
{
    size_t l = strlen(s) + 1;
    memcpy(q + (*o - b), s, l);
    pose32(ou, *o);
    *o += (uint32_t)l;
}

static int instancie(struct HcModule *mo, char *faute, size_t nf)
{
    if (mo->instancie) return 0;
    char pourquoi[200];
    if (charge(mo, pourquoi, sizeof pourquoi) < 0) {
        snprintf(faute, nf, "le module « %s » ne se charge pas : %s", mo->nom, pourquoi);
        return -1;
    }
    if (!js_instancie((int)(intptr_t)mo, pourquoi, (int)sizeof pourquoi)) {
        snprintf(faute, nf, "le module « %s » ne démarre pas (%s)", mo->nom, pourquoi);
        return -1;
    }
    mo->instancie = 1;
    return 0;
}

/* L'EXTERNE `exact` de `mo` : un appel ordinaire (argv, argc), ou un
 * événement de ses fenêtres (ev). Comme lance() dans hc_wasm.c, sans fil. */
static int lance(struct HcModule *mo, const char *exact,
                 const char *const *argv, int argc, const Evenement *ev,
                 int *passe, char *res, size_t nres, char *faute, size_t nf)
{
    *passe = 0;
    if (res && nres) res[0] = '\0';
    if (mo->en_cours) {
        snprintf(faute, nf, "le module « %s » est déjà en cours : il ne "
                 "peut pas s'appeler lui-même", mo->nom);
        return -1;
    }
    if (g_profondeur >= NIDS_MAX) {
        snprintf(faute, nf, "trop de modules appelés les uns dans les "
                 "autres (%d au plus)", NIDS_MAX);
        return -1;
    }
    if (instancie(mo, faute, nf) < 0) return -1;

    /* LA BOÎTE : le bloc, l'événement s'il y en a un, puis les chaînes. Le
     * tout est préparé ici, puis recopié d'un coup dans le module. */
    size_t taille = BLOC_TAILLE;
    if (ev) {
        taille += EV_TAILLE;
        for (int k = 0; k < ev->nparams; k++) taille += strlen(ev->params[k]) + 1;
    }
    for (int k = 0; k < argc; k++) taille += strlen(argv[k]) + 1;
    if (taille > (size_t)HC_MODULE_PAGES_MAX * 65536) {
        snprintf(faute, nf, "%s : des paramètres trop longs", exact);
        return -1;
    }
    int cle = (int)(intptr_t)mo;
    int b = js_boite(cle, (int)taille);
    if (b <= 0) {
        if (b < 0) {
            char f[200];
            js_faute(cle, f, (int)sizeof f);
            snprintf(faute, nf, "le module « %s » s'est arrêté sur une faute : %s", mo->nom, f);
        } else
            snprintf(faute, nf, "le module « %s » n'a pas fait de place pour ses paramètres", mo->nom);
        desinstancie(mo);
        return -1;
    }
    unsigned char *q = calloc(1, taille);
    if (!q) { snprintf(faute, nf, "mémoire insuffisante"); return -1; }
    uint32_t o = (uint32_t)b + BLOC_TAILLE;
    if (ev) {
        unsigned char *e = q + BLOC_TAILLE;
        q[0] = q[1] = 0xff;                      /* paramCount = -1 */
        pose32(q + BLOC_PARAMS, o);
        e[0] = (unsigned char)ev->what;
        e[1] = (unsigned char)(ev->what >> 8);
        pose32(e + EV_FENETRE, (uint32_t)ev->fenetre);
        o += EV_TAILLE;
        for (int k = 0; k < ev->nparams; k++)
            depose(q, (uint32_t)b, &o, ev->params[k], e + EV_PARAMS + 4 * k);
    } else {
        q[0] = (unsigned char)argc;              /* paramCount, un short */
        for (int k = 0; k < argc; k++)
            depose(q, (uint32_t)b, &o, argv[k], q + BLOC_PARAMS + 4 * k);
    }
    int ecrit = js_ecris(cle, b, q, (int)taille);
    free(q);
    if (!ecrit) {
        snprintf(faute, nf, "le module « %s » n'a pas fait de place pour ses paramètres", mo->nom);
        desinstancie(mo);
        return -1;
    }

    Appel *a = &g_appels[g_profondeur++];
    a->mo = mo;
    a->nom_externe = exact;
    a->rendu = NULL;
    mo->en_cours = 1;
    int ok = js_appelle(cle, exact, b);
    mo->en_cours = 0;
    free(a->rendu);
    a->rendu = NULL;
    g_profondeur--;

    if (ok == 2) {
        /* DragGrayRgn a interrompu le module (voir en tête) : son instance
         * est jetée — la pile du module est restée en plan —, le glisser se
         * fait dans la page, et l'externe repart sur une instance neuve.
         * On n'attend la souris qu'au premier niveau : imbriqué dans
         * l'appel d'un autre module, rien ne peut attendre, et le
         * déplacement est nul. */
        desinstancie(mo);
        js_glisse(g_profondeur == 0);
        return lance(mo, exact, argv, argc, ev, passe, res, nres, faute, nf);
    }

    if (!ok) {
        char f[200];
        js_faute(cle, f, (int)sizeof f);
        snprintf(faute, nf, "le module « %s » s'est arrêté sur une faute : %s", mo->nom, f);
        desinstancie(mo);
        return -1;
    }
    /* Ce qu'il rend : une chaîne de SA mémoire, à vérifier. Une adresse
     * fausse ne désinstancie pas le module (hc_wasm.c dit pourquoi). */
    unsigned char bloc[BLOC_TAILLE + EV_TAILLE];
    if (!js_lis(cle, b, bloc, ev ? BLOC_TAILLE + EV_TAILLE : BLOC_TAILLE)) {
        snprintf(faute, nf, "le module « %s » rend une valeur hors de sa mémoire", mo->nom);
        return -1;
    }
    uint32_t rv = ev ? lis32(bloc + BLOC_TAILLE + EV_RESULTAT) : lis32(bloc + BLOC_RETOUR);
    *passe = bloc[BLOC_PASSE] != 0;
    if (rv && res && nres && js_chaine(cle, (int)rv, res, (int)nres) < 0) {
        res[0] = '\0';
        snprintf(faute, nf, "le module « %s » rend une valeur hors de sa mémoire", mo->nom);
        return -1;
    }
    return 1;
}

static int ouvertures(char *faute, size_t nf);

static int evenement(int id, int what, const char *p0, const char *p1,
                     int *passe, char *res, size_t nres,
                     char *faute, size_t nf)
{
    *passe = 0;
    Fenetre *f = fenetre_d_id(id);
    if (!f) return 0;
    Evenement ev = { .what = what, .fenetre = id, .params = { p0, p1 },
                     .nparams = p1 ? 2 : p0 ? 1 : 0 };
    char externe[sizeof f->externe];
    snprintf(externe, sizeof externe, "%s", f->externe);
    if (lance(f->mo, externe, NULL, 0, &ev, passe, res, nres, faute, nf) < 0)
        return -1;
    return ouvertures(faute, nf) < 0 ? -1 : 1;
}

/* xOpenEvt, aux fenêtres qui viennent de s'ouvrir, quand l'appel qui les a
 * ouvertes est fini — comme hc_wasm.c. */
static int ouvertures(char *faute, size_t nf)
{
    static int dedans;
    if (dedans) return 0;
    dedans = 1;
    int r = 0;
    for (int n = 0; n < 4 * FENETRES_MAX && r == 0; n++) {
        Fenetre *f = NULL;
        for (int i = 0; i < FENETRES_MAX && !f; i++)
            if (g_fenetres[i].id && g_fenetres[i].a_ouvrir && !g_fenetres[i].mo->en_cours)
                f = &g_fenetres[i];
        if (!f) break;
        f->a_ouvrir = 0;
        int passe;
        char rien[8];
        if (evenement(f->id, X_OUVRE, NULL, NULL, &passe, rien, sizeof rien, faute, nf) < 0)
            r = -1;
    }
    dedans = 0;
    return r;
}

static int appelle(Object *pile, const char *genre, const char *nom,
                   const char *const *argv, int argc, int *passe,
                   char *res, size_t nres, char *faute, size_t nf)
{
    *passe = 0;
    if (res && nres) res[0] = '\0';
    if (nf) faute[0] = '\0';
    if (!pile || !pile->nmodules || !nom || !*nom) return 0;
    for (int i = 0; i < pile->nmodules; i++) {
        struct HcModule *mo = pile->modules[i];
        char pourquoi[200];
        /* Un module illisible ne masque pas les suivants. */
        if (charge(mo, pourquoi, sizeof pourquoi) < 0) continue;
        char exact[80];
        if (!export_de(mo, genre, nom, exact, sizeof exact)) continue;
        if (argc > HC_MODULE_PARAMS_MAX) {
            snprintf(faute, nf, "%s %s : %d paramètres, %d au plus",
                     genre, nom, argc, HC_MODULE_PARAMS_MAX);
            return -1;
        }
        if (lance(mo, exact, argv, argc, NULL, passe, res, nres, faute, nf) < 0)
            return -1;
        return ouvertures(faute, nf) < 0 ? -1 : 1;
    }
    return 0;
}

int hc_module_xcmd(Object *pile, const char *nom,
                   const char *const *argv, int argc, int *passe,
                   char *res, size_t nres, char *faute, size_t nfaute)
{
    return appelle(pile, "XCMD", nom, argv, argc, passe, res, nres, faute, nfaute);
}

int hc_module_xfcn(Object *pile, const char *nom,
                   const char *const *argv, int argc, int *passe,
                   char *res, size_t nres, char *faute, size_t nfaute)
{
    return appelle(pile, "XFCN", nom, argv, argc, passe, res, nres, faute, nfaute);
}

/* ---- les fenêtres, vues des scripts : comme hc_wasm.c ---- */

static int standard(int id, const char *quoi, const char *prop,
                    const char *valeur, char *out, int outlen)
{
    Fenetre *f = fenetre_d_id(id);
    if (!f) return 0;
    if (!strcmp(quoi, "lit") && prop && !strcasecmp(prop, "name")) {
        if (out && outlen > 0) snprintf(out, (size_t)outlen, "%s", f->nom);
        return 1;
    }
    int r = hc_xw_hote(id, quoi, prop, valeur, out, outlen);
    if (r == 1 && !strcmp(quoi, "pose") && prop && !strcasecmp(prop, "name"))
        snprintf(f->nom, sizeof f->nom, "%s", valeur ? valeur : "");
    return r;
}

int hc_module_fenetre(const char *nom, const char *quoi, const char *prop,
                      const char *valeur, char *out, int outlen,
                      char *faute, size_t nfaute)
{
    if (out && outlen > 0) out[0] = '\0';
    if (nfaute) faute[0] = '\0';
    Fenetre *f = nom && quoi ? fenetre_de_nom(nom) : NULL;
    if (!f || !strcmp(quoi, "palette")) return -2;
    if (!strcmp(quoi, "existe")) return 1;

    int id = f->id, passe = 0;
    struct HcModule *mo = f->mo;
    int libre = !mo->en_cours;

    if (!strcmp(quoi, "ferme")) {
        char rien[8];
        if (libre && evenement(id, X_FERME, NULL, NULL, &passe, rien,
                               sizeof rien, faute, nfaute) < 0)
            return -3;
        f = fenetre_d_id(id);
        if (f) oublie(f);
        return 1;
    }
    if (!strcmp(quoi, "envoie")) {
        if (!libre) {
            snprintf(faute, nfaute, "le module « %s » est déjà en cours : sa "
                     "fenêtre « %s » ne peut pas recevoir « %s »", mo->nom,
                     f->nom, valeur ? valeur : "");
            return -3;
        }
        char rien[8];
        return evenement(id, X_ENVOIE, valeur ? valeur : "", NULL, &passe,
                         rien, sizeof rien, faute, nfaute) < 0 ? -3 : 1;
    }
    int lit = !strcmp(quoi, "lit");
    if (lit || !strcmp(quoi, "pose")) {
        if (!prop) return -1;
        if (libre) {
            int r = lit ? evenement(id, X_LIT, prop, NULL, &passe, out,
                                    out && outlen > 0 ? (size_t)outlen : 0,
                                    faute, nfaute)
                        : evenement(id, X_POSE, prop, valeur ? valeur : "",
                                    &passe, NULL, 0, faute, nfaute);
            if (r < 0) return -3;
            if (!passe) return 1;
        }
        return standard(id, quoi, prop, valeur, out, outlen);
    }
    return hc_xw_hote(id, quoi, prop, valeur, out, outlen);
}

int hc_module_fenetre_fermee(int id, char *faute, size_t nfaute)
{
    if (nfaute) faute[0] = '\0';
    Fenetre *f = fenetre_d_id(id);
    if (!f) { hc_xw_ferme(id); return 0; }
    int passe, r = 0;
    char rien[8];
    if (!f->mo->en_cours
        && evenement(id, X_FERME, NULL, NULL, &passe, rien, sizeof rien, faute, nfaute) < 0)
        r = -1;
    f = fenetre_d_id(id);
    if (f) oublie(f);
    return r;
}

/* ---- les rappels d'un module, servis par le noyau ----
 *
 * Appelés par la page (js_instancie, plus haut) avec des chaînes et des
 * tampons déjà recopiés hors du module. Ce que fait sers() dans hc_wasm.c,
 * mais en direct : il n'y a pas d'autre fil à attendre. */

static int32_t garde(char *s)
{
    Appel *a = courant();
    if (!a) { free(s); return -1; }
    free(a->rendu);
    a->rendu = s;
    if (!s) return -1;
    size_t n = strlen(s);
    return n > INT32_MAX - 1 ? INT32_MAX - 1 : (int32_t)n;
}

EMSCRIPTEN_KEEPALIVE void hc_web_mod_ligne(const char *t) { hc_ligne_de_module(t); }
EMSCRIPTEN_KEEPALIVE int hc_web_mod_evalue(const char *t) { return garde(hc_module_evalue(t)); }
EMSCRIPTEN_KEEPALIVE int hc_web_mod_globale(const char *t) { return garde(hc_module_globale(t)); }
EMSCRIPTEN_KEEPALIVE void hc_web_mod_pose_globale(const char *t, const char *v) { hc_module_pose_globale(t, v); }
EMSCRIPTEN_KEEPALIVE int hc_web_mod_champ(int carte, const char *nom, int n, int par_id)
{
    return garde(hc_module_champ(carte != 0, nom, n, par_id));
}
EMSCRIPTEN_KEEPALIVE int hc_web_mod_pose_champ(int carte, const char *nom, int n, int par_id,
                                               const char *v)
{
    return hc_module_pose_champ(carte != 0, nom, n, par_id, v);
}
EMSCRIPTEN_KEEPALIVE const char *hc_web_mod_rendu(void)
{
    Appel *a = courant();
    return a ? a->rendu : NULL;
}
EMSCRIPTEN_KEEPALIVE int hc_web_mod_rendu_long(void)
{
    Appel *a = courant();
    return a && a->rendu ? (int)strlen(a->rendu) : 0;
}
EMSCRIPTEN_KEEPALIVE void hc_web_mod_rendu_oublie(void)
{
    Appel *a = courant();
    if (a) { free(a->rendu); a->rendu = NULL; }
}

/* NewXWindow : la fenêtre est à son module, et à l'externe en cours. */
EMSCRIPTEN_KEEPALIVE
int hc_web_mod_ouvre(int g, int h, int d, int b, const char *titre, int visible,
                     int style, int flottante)
{
    Appel *a = courant();
    if (!a || !a->nom_externe) return 0;
    Fenetre *f = NULL;
    for (int i = 0; i < FENETRES_MAX && !f; i++)
        if (!g_fenetres[i].id) f = &g_fenetres[i];
    if (!f) return 0;
    int id;
    do {
        g_dernier_id = g_dernier_id < INT32_MAX ? g_dernier_id + 1 : 1;
        id = g_dernier_id;
    } while (fenetre_d_id(id));
    const int rect[4] = { g, h, d, b };
    if (!hc_xw_ouvre(id, titre ? titre : "", rect, visible != 0, style, flottante != 0))
        return 0;
    f->id = id;
    snprintf(f->nom, sizeof f->nom, "%s", titre ? titre : "");
    f->mo = a->mo;
    snprintf(f->externe, sizeof f->externe, "%s", a->nom_externe);
    f->a_ouvrir = 1;
    return id;
}

/* Un module ne touche qu'à SES fenêtres. */
static Fenetre *sienne(int id)
{
    Appel *a = courant();
    Fenetre *f = fenetre_d_id(id);
    return a && f && f->mo == a->mo ? f : NULL;
}
EMSCRIPTEN_KEEPALIVE void hc_web_mod_ferme(int id)
{
    Fenetre *f = sienne(id);
    if (f) oublie(f);
}
EMSCRIPTEN_KEEPALIVE void hc_web_mod_dessine(int id, const unsigned char *px, int l, int h,
                                             const unsigned char *pal, int e)
{
    Fenetre *f = sienne(id);
    if (f) hc_xw_image(f->id, px, l, h, pal, e);
}
EMSCRIPTEN_KEEPALIVE int hc_web_mod_copie(int id)
{
    Fenetre *f = sienne(id);
    return f && hc_xw_hote(f->id, "copie", NULL, NULL, NULL, 0) == 1;
}
/* Button : toujours oui ici (voir en tête) — une boucle qui le guette en
 * sort au premier tour, au lieu de figer la page. */
EMSCRIPTEN_KEEPALIVE int hc_web_mod_bouton(void) { return 1; }
EMSCRIPTEN_KEEPALIVE int hc_web_mod_peinture(int g, int h, int d, int b, unsigned char *noir)
{
    const int r[4] = { g, h, d, b };
    return hc_module_peinture(r, noir);
}
EMSCRIPTEN_KEEPALIVE int hc_web_mod_bulles(void) { return hc_module_bulles(); }
EMSCRIPTEN_KEEPALIVE int hc_web_mod_bulle(const char *t, int g, int h, int d, int b)
{
    const int r[4] = { g, h, d, b };
    return hc_module_bulle(t, r);
}
EMSCRIPTEN_KEEPALIVE int hc_web_mod_contour(const int *rects, int n, int dh, int dv,
                                            int lg, int lh, int ld, int lb,
                                            int mg, int mh, int md, int mb, int axe)
{
    const int depart[2] = { dh, dv }, limite[4] = { lg, lh, ld, lb }, marge[4] = { mg, mh, md, mb };
    return hc_module_contour(rects, n, depart, limite, marge, axe);
}
