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
 *   hc_web_idle()          le message idle, quand rien ne tourne ;
 *   hc_web_do(ligne)       une ligne de la boîte de message.
 *
 * « go to stack "X" » demande X.stack au serveur, à côté de la page ; la
 * page s'ouvre sur Home.stack (piles.c la fabrique). La peinture par script
 * est décrite plus bas.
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
 * ENCORE : la saisie dans les champs, les effets visuels, les modules, et
 * l'enregistrement — rien de ce qu'on change ne survit à la page. */
#include "hc_core.h"
#include "hc_file.h"
#include "hc_origine.h"
#include "hc_palettes.h"
#include "hc_importe.h"
#include "hct_chunk.h"
#include <emscripten.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>

static void gele_si_verrou(void);   /* le verrou d'écran, plus bas */
#include <stdint.h>
#include <zlib.h>
#include "hc_wasm.h"
/* Les transformations du menu Paint, celles de l'appli Mac, en C pur. */
#include "hc_pixels.h"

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
static int nmessages;      /* combien de fois un script a écrit dans la boîte */

static void ligne(HcLineKind k, int d, const char *t)
{
    (void)d;
    if (k == HC_MSG) nmessages++;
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
        var n = UTF8ToString(nom);
        var a = new Audio("sounds/" + n.toLowerCase() + ".wav");
        /* « the sound » : ce son joue jusqu'à sa fin (ou son échec). */
        Module.hcSons = Module.hcSons || [];
        Module.hcSons.push(a); Module.hcSonNom = n;
        var fini = function () { var i = Module.hcSons.indexOf(a); if (i >= 0) Module.hcSons.splice(i, 1); };
        a.onended = fini; a.onerror = fini;
        var p = a.play(); if (p && p.catch) p.catch(fini);
    } catch (e) {}
});

/* LES NOTES DE « play », comme cocoa_play_notes dans HCview.m. Rapporté par
 * l'utilisatrice le 6 décembre : dans HC-Web, « play "piano" tempo 216 air »
 * ne jouait que la PREMIÈRE note. L'hôte web n'avait pas le crochet
 * play_notes, et le noyau retombait sur play_sound : l'échantillon, une
 * fois.
 *
 * La mélodie se rend ici par hc_notes_rends, le C même de l'appli Mac :
 * l'échantillon relu plus vite ou plus lentement pour chaque note (il est
 * tenu pour un do4, hc_notes.h), un court fondu entre deux notes. La page
 * ne fait que charger l'échantillon (web_echantillon, une fois par son) et
 * jouer le résultat (web_joue_pcm).
 *
 * Le chargement est asynchrone : le script attend, la première fois, le
 * temps de le décoder. Au milieu de l'appel d'un module, on ne peut pas
 * attendre (modules.c) : le son se joue alors une fois, comme avant. */
EM_ASYNC_JS(float *, web_echantillon, (const char *nom, int *lon, int *frequence), {
    var n = UTF8ToString(nom).toLowerCase();
    Module.hcEchantillons = Module.hcEchantillons || {};
    var e = Module.hcEchantillons[n];
    if (e === undefined) {
        try {
            var C = window.AudioContext || window.webkitAudioContext;
            Module.hcAudio = Module.hcAudio || new C();
            var r = await fetch("sounds/" + n + ".wav");
            e = r.ok ? await Module.hcAudio.decodeAudioData(await r.arrayBuffer()) : null;
        } catch (x) { e = null; }
        Module.hcEchantillons[n] = e;
    }
    if (!e) return 0;
    var c = e.getChannelData(0);
    var p = _malloc(c.length * 4);
    if (!p) return 0;
    HEAPF32.set(c, p >> 2);
    HEAP32[lon >> 2] = c.length;
    HEAP32[frequence >> 2] = e.sampleRate;
    return p;
});
EM_JS(void, web_joue_pcm, (const char *nom, const float *pcm, int n, int frequence), {
    var a = Module.hcAudio;
    if (!a || n <= 0) return;
    /* Avant tout geste de l'utilisateur, le navigateur garde le son
     * suspendu : la mélodie de l'openStack d'une pile qui s'ouvre au
     * chargement de la page. La laisser en attente la ferait partir d'un
     * coup au premier clic, hors de propos ; elle se perd, comme un son
     * que le navigateur refuse. Après un geste, la page a réveillé le son
     * (index.html) : s'il est encore suspendu, c'est que le réveil est en
     * route, et la mélodie part avec lui. */
    var geste = navigator.userActivation ? navigator.userActivation.hasBeenActive : Module.hcGeste;
    if (a.state !== "running" && !geste && !Module.hcGeste) return;
    if (a.state === "suspended") a.resume();
    var b = a.createBuffer(1, n, frequence);
    b.copyToChannel(HEAPF32.slice(pcm >> 2, (pcm >> 2) + n), 0);
    var s = a.createBufferSource();
    s.buffer = b; s.connect(a.destination);
    Module.hcSons = Module.hcSons || [];
    Module.hcSons.push(s); Module.hcSonNom = UTF8ToString(nom);
    s.onended = function () { var i = Module.hcSons.indexOf(s); if (i >= 0) Module.hcSons.splice(i, 1); };
    /* LES MÉLODIES SE METTENT EN FILE. MESURÉ DANS HYPERCARD (Basilisk II)
     * par l'utilisatrice le 18 décembre : deux « play » à notes de quatre
     * noires chacun, à tempo 120, puis « wait until the sound is "done" » :
     * 253 ticks, les deux à la suite (superposés, 124). HC-Web les lançait
     * l'un sur l'autre : un riff de bongo écrit coup par coup partait d'un
     * bloc, « bradadam ». Chaque mélodie part donc à la fin de la
     * précédente, et « the sound » reste celui-là tant que la file joue. */
    var t = Math.max(a.currentTime, Module.hcFinNotes || 0);
    Module.hcFinNotes = t + n / frequence;
    s.start(t);
});
/* « edit script of this card » : l'éditeur de la page, celui de Script… dans
 * les fiches Info. Le crochet manquait, et le noyau répondait « the host has no
 * script editor » (26 décembre). */
EM_JS(void, web_edite, (int cle), { if (Module.hcEdite) Module.hcEdite(cle); });
static void edite(Object *o) { web_edite((int)(intptr_t)o); }
/* LA TABLE D'ONDE : « play wave x at 220 » (hc_core.c, v3_joue_onde). Un
 * oscillateur du navigateur la relit sans fin. On ne lui donne pas les points
 * mais leurs HARMONIQUES (une transformée de Fourier de la table) : il écarte
 * de lui-même celles qui dépassent l'ouïe, au lieu de les replier en sons
 * parasites, et il change de table sans couper ni claquer. La moyenne des
 * points, qui ne s'entend pas, s'écarte aussi.
 *
 * 100 vaut les trois cinquièmes du plein volume : une onde continue porte bien plus
 * qu'un « boing ». « the sound » ne la compte pas — « wait until the sound is
 * "done" » attendrait toujours. */
EM_JS(void, web_onde, (const float *p, int n, double hz, double attaque, double chute), {
    try {
        var C = window.AudioContext || window.webkitAudioContext;
        var a = Module.hcAudio = Module.hcAudio || new C();
        var x = HEAPF32.slice(p >> 2, (p >> 2) + n);
        /* LES ONDES SE RETIENNENT, vingt-quatre au plus, reconnues à leurs
         * points : une boîte à rythmes rejoue toujours les mêmes, et recalculer
         * les harmoniques d'un bruit étalait un tambour de 9 ms, 20 sur un
         * processeur quatre fois ralenti (mesuré dans Chromium). Le jumeau de
         * hco_table (hc_onde.h). */
        var tables = Module.hcOndeTables = Module.hcOndeTables || [];
        var rang = tables.findIndex(function (m) {
            if (m.x.length !== n) return false;
            for (var i = 0; i < n; i++) if (m.x[i] !== x[i]) return false;
            return true;
        });
        var onde;
        if (rang >= 0) { var connue = tables.splice(rang, 1)[0]; tables.push(connue); onde = connue.onde; }
        else {
            var h = Math.min(n >> 1, 1024), re = new Float32Array(h + 1), im = new Float32Array(h + 1);
            var co = new Float64Array(n), si = new Float64Array(n);
            for (var i = 0; i < n; i++) { co[i] = Math.cos(2 * Math.PI * i / n); si[i] = Math.sin(2 * Math.PI * i / n); }
            for (var k = 1; k <= h; k++) {
                var r = 0, s = 0, j = 0, g = (2 * k === n ? 1 : 2) / n;
                for (i = 0; i < n; i++) { r += x[i] * co[j]; s += x[i] * si[j]; j += k; if (j >= n) j -= n; }
                re[k] = r * g; im[k] = s * g;
            }
            onde = a.createPeriodicWave(re, im, { disableNormalization: true });
            tables.push({ x: x, onde: onde });
            if (tables.length > 24) tables.shift();
        }
        var o = Module.hcOnde, t = a.currentTime, V = .6;
        /* Au bout, le son se tasse au-dessus de 0,7 au lieu de s'écrêter
         * (hco_doux, hc_onde.h). La courbe couvre de -4 à 4. */
        var fin = Module.hcOndeSortie;
        if (!fin) {
            fin = Module.hcOndeSortie = a.createGain(); fin.gain.value = .25;
            var doux = a.createWaveShaper(), c = new Float32Array(4097);
            for (var i = 0; i < 4097; i++) { var u = (i - 2048) / 512, v = Math.abs(u); c[i] = v <= .7 ? u : Math.sign(u) * (.7 + .3 * Math.tanh((v - .7) / .3)); }
            doux.curve = c; fin.connect(doux); doux.connect(a.destination);
        }
        attaque = Math.max(attaque, .002); chute = Math.max(chute, .02);
        /* Le volume d'une voix, calculé et non demandé : au milieu d'une
         * montée, chaque navigateur répond à sa façon, et ça claquerait. */
        var vol = function (o, t) {
            var m = V * Math.min(1, Math.max(0, (Math.min(o.fin || t, t) - o.debut) / o.attaque));
            return o.fin && t > o.fin ? m * Math.exp(-(t - o.fin) / o.tau) : m;
        };
        var eteins = function (o, t, chute) {
            var g = vol(o, t);
            o.vol.gain.cancelScheduledValues(t); o.vol.gain.setValueAtTime(g, t);
            o.vol.gain.setTargetAtTime(0, t, chute / 6.9);
            o.osc.stop(t + chute * 1.4);
        };
        if (!o) {
            o = Module.hcOnde = { osc: a.createOscillator(), vol: a.createGain(), debut: t, attaque: attaque };
            o.osc.connect(o.vol); o.vol.connect(fin);
            o.osc.setPeriodicWave(onde);
            o.osc.frequency.setValueAtTime(hz, t);
            o.vol.gain.setValueAtTime(0, t); o.vol.gain.linearRampToValueAtTime(V, t + attaque);
            o.osc.start();
            /* Une note lâchée résonne à côté de la suivante : douze au plus. */
            Module.hcOndeQueues = Module.hcOndeQueues || [];
            Module.hcOndeStop = function (net) {       /* la page l'appelle aussi, à ⌘-. */
                var o = Module.hcOnde, t = a.currentTime, q = Module.hcOndeQueues; Module.hcOnde = null;
                if (o) {
                    /* Le coup : une attaque brève s'achève, puis s'éteint. */
                    var pleine = o.debut + o.attaque;
                    if (!net && t < pleine && o.attaque <= .05) {
                        o.vol.gain.setTargetAtTime(0, pleine, o.chute / 6.9);
                        o.osc.stop(pleine + o.chute * 1.4); t = pleine;
                    } else eteins(o, t, o.chute);
                    o.fin = t; o.tau = o.chute / 6.9; q.push(o);
                    o.osc.onended = function () { var i = q.indexOf(o); if (i >= 0) q.splice(i, 1); };
                }
                while (q.length > (net ? 0 : 11)) eteins(q.shift(), a.currentTime, .02);
            };
        } else {
            o.osc.setPeriodicWave(onde);
            o.osc.frequency.setTargetAtTime(hz, t, .01);
        }
        o.chute = chute;
        if (a.state === "suspended") a.resume();
    } catch (e) {}
});
EM_JS(void, web_onde_stop, (void), {
    if (Module.hcOndeStop) Module.hcOndeStop(true);
});
/* Une onde ne s'arrête jamais d'elle-même : elle se tait quand on quitte sa
 * pile, et à ⌘-. */
static Object *pile_de_l_onde;
/* UNE FRAPPE NE SE COUPE PAS EN DEUX POUR UN DESSIN. Un tambour de MiniDrum
 * lance trois ou quatre ondes dans un « repeat », et la boucle laisse la page
 * se redessiner entre deux : « dadoom et pas doom », rapporté dans l'appli Mac
 * par l'utilisatrice le 31 décembre (cocoa_play_wave, HCview.m). MESURÉ ICI,
 * dans Chromium : un Kick s'étalait jusqu'à 29 ms, et 81 pour un rythme sur
 * un processeur quatre fois ralenti. L'image attend donc CALME ms après une
 * onde, et CALME_MAX en tout, pour qu'un script qui joue sans arrêt se voie
 * encore. souffle le lit. */
#define CALME      4.0
#define CALME_MAX 60.0
static double calme_debut, calme_fin;
static void joue_onde(const float *p, int n, double hz, double attaque, double chute)
{
    pile_de_l_onde = hc_current_card() ? hc_current_card()->owner : NULL;
    double t = emscripten_get_now();
    if (t >= calme_fin) calme_debut = t;             /* une frappe neuve */
    web_onde(p, n, hz, attaque, chute);
    calme_fin = emscripten_get_now() + CALME;
}
/* « play stop » : tout ce qui joue se tait — une onde, en sa chute. */
EM_JS(void, web_son_stop, (void), {
    if (Module.hcOndeStop) Module.hcOndeStop();
    Module.hcFinNotes = 0;              /* la file des mélodies se vide aussi */
    (Module.hcSons || []).splice(0).forEach(function (s) {
        try { if (s.stop) s.stop(); else { s.pause(); s.currentTime = 0; } } catch (e) {}
    });
});
/* « the sound » : le nom du son qui joue, ou rien (le noyau dit « done »). */
EM_JS(char *, web_son_en_cours, (void), {
    var l = Module.hcSons || [];
    return stringToNewUTF8(l.length ? (Module.hcSonNom || "") : "");
});
/* « speak » : la page choisit la voix (hcParle, index.html). */
EM_JS(void, web_parle, (const char *t, const char *voix), {
    if (Module.hcParle) Module.hcParle(UTF8ToString(t), voix ? UTF8ToString(voix) : "");
});
EM_JS(int, web_graine, (void), { return Math.floor(Math.random() * 2147483647); });

/* « ASK FILE » DANS UN NAVIGATEUR : il n'y a pas de panneau « Enregistrer
 * sous » à qui demander un chemin. Rapporté par l'utilisatrice le 19
 * décembre : « ask file "Enregistrer les programmes Forth sous :" with
 * "bestiaire.txt" » ne faisait rien dans HC-Web — le crochet ask_file
 * manquait, et le noyau rendait « Cancel ».
 *
 * L'invite demande le NOM, avec celui que propose le script. « it » reçoit
 * un chemin dans un dossier à part du système de fichiers en mémoire,
 * /ecrits ; il porte une barre oblique, si bien qu'« open file it » le crée
 * sans rien redemander (hc_core.c). Le script écrit, puis « close file » :
 * le fichier se DÉLIVRE alors au navigateur, qui le télécharge sous ce nom.
 * Un guetteur le voit refermé : plus aucun flux d'Emscripten ouvert dessus
 * (FS.streams). Un fichier rouvert après avoir été refermé repart en un
 * second téléchargement — NON ESSAYÉ, et rare dans les piles. */
EM_JS(char *, web_ask_file, (const char *q, const char *d), {
    var r = window.prompt(UTF8ToString(q), UTF8ToString(d));
    if (r === null) return 0;
    r = r.split("/").pop().split(":").pop().trim();
    if (!r) return 0;
    try { FS.mkdir("/ecrits"); } catch (e) {}
    var p = "/ecrits/" + r;
    try { FS.unlink(p); } catch (e) {}
    Module.hcEcrits = Module.hcEcrits || {};
    Module.hcEcrits[p] = r;
    if (!Module.hcLivreur) Module.hcLivreur = setInterval(function () {
        for (var c in Module.hcEcrits) {
            if (!FS.analyzePath(c).exists) continue;
            var ouvert = FS.streams.some(function (s) { return s && s.path === c; });
            if (ouvert) continue;
            var donnees = FS.readFile(c), nom = Module.hcEcrits[c];
            delete Module.hcEcrits[c];
            try { FS.unlink(c); } catch (e) {}
            var a = document.createElement("a");
            a.href = URL.createObjectURL(new Blob([donnees], { type: "text/plain" }));
            a.download = nom;
            document.body.appendChild(a); a.click(); a.remove();
            setTimeout(function (u) { return function () { URL.revokeObjectURL(u); }; }(a.href), 10000);
        }
    }, 400);
    return stringToNewUTF8(p);
});
/* « ANSWER FILE » : le chemin du retour, demandé le même jour (« faisons
 * answer »). Un navigateur n'ouvre son sélecteur de fichiers que dans la
 * foulée d'un geste de l'utilisateur ; le script, lui, a pu tourner
 * longtemps depuis le clic. La question passe donc d'abord par l'alerte de
 * la page (Module.hcDialogue), avec son invite : c'est le clic sur « Choose
 * File… » qui ouvre le sélecteur. Le fichier choisi est recopié à la racine
 * du système de fichiers en mémoire, et « it » reçoit son chemin : « open
 * file it » le lit, et une pile s'y ouvre aussi (ouvre_pile cherche à la
 * racine). Annuler l'un ou l'autre rend « Cancel », comme sur Mac. */
EM_ASYNC_JS(char *, web_answer_file, (const char *q), {
    if (!Module.hcDialogue) return 0;
    var ok = await Module.hcDialogue("Open", UTF8ToString(q), "Choose File" + String.fromCharCode(8230));
    if (!ok) return 0;
    var f = await new Promise(function (r) {
        var i = document.createElement("input");
        i.type = "file";
        i.onchange = function () { r(i.files && i.files[0] ? i.files[0] : null); };
        i.oncancel = function () { r(null); };
        i.click();
    });
    if (!f) return 0;
    try {
        var b = new Uint8Array(await f.arrayBuffer());
        var nom = f.name.split("/").pop();
        FS.writeFile("/" + nom, b);
        return stringToNewUTF8("/" + nom);
    } catch (e) { return 0; }
});
static char *chemin_lu;
static const char *repond_fichier(const char *q)
{
    free(chemin_lu);
    chemin_lu = web_answer_file(q ? q : "");
    return chemin_lu;
}

static char *chemin_ecrit;
static const char *demande_fichier(const char *q, const char *d)
{
    free(chemin_ecrit);
    chemin_ecrit = web_ask_file(q ? q : "", d ? d : "");
    return chemin_ecrit;
}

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

/* Une mélodie de plus de tant de secondes est coupée là, comme sur Mac
 * (HCV_MELODIE_MAX) : une borne de mémoire. */
#define MELODIE_MAX 120.0
static void joue_notes(const char *nom, const HcNote *notes, int n)
{
    if (!nom || !*nom) return;
    if (!notes || n <= 0 || hc_module_actif()) { joue(nom); return; }
    int lon = 0, fe = 0;
    float *src = web_echantillon(nom, &lon, &fe);
    if (!src) return;                   /* son introuvable : il se tait */
    double duree = hc_notes_duree(notes, n);
    if (duree > MELODIE_MAX) duree = MELODIE_MAX;
    long ndst = (long)(duree * fe + 0.5);
    float *dst = ndst > 0 ? malloc((size_t)ndst * sizeof *dst) : NULL;
    if (dst) {
        hc_notes_rends(src, lon, fe, notes, n, dst, ndst);
        web_joue_pcm(nom, dst, (int)ndst, fe);
    }
    free(dst);
    free(src);
}
/* LE LECTEUR VIDÉO d'un player : la page tient la balise <video> sous la
 * clé de l'objet (index.html, m.hcPlayer). « start », « stop »,
 * « currentTime », « duration », « setTime ». */
EM_JS(char *, web_player, (int cle, const char *op, const char *v), {
    var r = Module.hcPlayer ? Module.hcPlayer(cle, UTF8ToString(op), v ? UTF8ToString(v) : "") : null;
    return r === null || r === undefined ? 0 : stringToNewUTF8(String(r));
});
static int player(Object *o, const char *op, const char *v, char *out, int outlen)
{
    char *r = web_player((int)(intptr_t)o, op, v);
    if (!r) return 0;
    if (out && outlen > 0) snprintf(out, (size_t)outlen, "%s", r);
    free(r);
    return 1;
}
/* « flash » : la carte inversée (1), puis remise (0), comme
 * cocoa_flash_screen. Le noyau tient chaque état (v3_cmd_flash, attends) et
 * rend la main au navigateur entre les deux, qui peint l'inversion. Le
 * crochet manquait : « flash » ne faisait rien dans HC-Web (rapporté par
 * l'utilisatrice le 16 décembre). */
EM_JS(void, web_flash, (int inverse), {
    var c = document.getElementById('carte');
    if (c) c.classList.toggle('flash', !!inverse);
});
static void flash(int inverse) { web_flash(inverse); }

/* « beep » : un navigateur n'a pas de son d'alerte, en voici un à nous — une
 * note carrée, adoucie, d'un huitième de seconde. Les sons de System 7 sont à
 * Apple. Les bips se posent d'avance, l'un derrière l'autre, dans l'horloge du
 * lecteur : le script n'attend pas. Ils ne comptent pas dans « the sound ». */
EM_JS(void, web_beep, (int n, double ecart, int max), {
    try {
        var C = window.AudioContext || window.webkitAudioContext;
        var a = Module.hcAudio = Module.hcAudio || new C();
        if (a.state === "suspended") a.resume();
        var file = Module.hcBips = Module.hcBips || [], D = .13;
        for (; n > 0 && file.length < max; n--) {
            var t = Math.max(a.currentTime, Module.hcFinBip || 0);
            let o = a.createOscillator(), f = a.createBiquadFilter(), v = a.createGain();
            o.type = "square"; o.frequency.value = 880;
            f.type = "lowpass"; f.frequency.value = 3000;
            v.gain.setValueAtTime(0, t);
            v.gain.linearRampToValueAtTime(.22, t + .004);
            v.gain.setValueAtTime(.22, t + D - .04);
            v.gain.linearRampToValueAtTime(0, t + D);
            o.connect(f); f.connect(v); v.connect(a.destination);
            o.onended = function () { var i = file.indexOf(o); if (i >= 0) file.splice(i, 1); };
            o.start(t); o.stop(t + D + .01);
            file.push(o);
            Module.hcFinBip = t + ecart;
        }
        /* ⌘-. : la page l'appelle, comme hcOndeStop. */
        Module.hcBipsStop = function () { Module.hcFinBip = 0; file.splice(0).forEach(function (o) { try { o.stop(); } catch (e) {} }); };
    } catch (e) {}
});
static void bip(int n) { web_beep(n, HC_BIP_ECART, HC_BIPS_MAX); }
static void parle(const char *t, const char *voix, const char *genre)
{
    (void)genre;
    web_parle(t ? t : "", voix);
}


/* ---- LES FENÊTRES DES MODULES (NewXWindow), comme cocoa_xw_… ----
 *
 * Les modules eux-mêmes tournent dans le WebAssembly du navigateur
 * (modules.c). Leurs fenêtres — la fenêtre CAM de MAC•CAM — sont des
 * fenêtres flottantes de la page, avec une toile : le noyau les numérote et
 * les nomme, la page les montre. Le rectangle est le CONTENU, en
 * coordonnées d'écran comme sur Mac ; ici, celles de la page. */
EM_JS(int, web_xw_ouvre, (int id, const char *titre, int g, int h, int d, int b, int visible), {
    return Module.hcXwOuvre ? Module.hcXwOuvre(id, UTF8ToString(titre), g, h, d, b, visible) : 0;
});
EM_JS(void, web_xw_ferme, (int id), { if (Module.hcXwFerme) Module.hcXwFerme(id); });
EM_JS(void, web_xw_image, (int id, const unsigned char *px, int l, int h,
                           const unsigned char *pal, int e), {
    if (Module.hcXwImage) Module.hcXwImage(id, HEAPU8.subarray(px, px + l * h), l, h,
                                           HEAPU8.subarray(pal, pal + 768), e);
});
EM_JS(char *, web_xw_fenetre, (int id, const char *quoi, const char *prop, const char *valeur), {
    if (!Module.hcXwFenetre) return 0;
    const r = Module.hcXwFenetre(id, UTF8ToString(quoi), prop ? UTF8ToString(prop) : null,
                                 valeur ? UTF8ToString(valeur) : null);
    return r === null || r === undefined ? 0 : stringToNewUTF8(String(r));
});

static int xw_ouvre(int id, const char *titre, const int r[4], int visible,
                    int style, int flottante)
{
    (void)style; (void)flottante;
    return web_xw_ouvre(id, titre ? titre : "", r[0], r[1], r[2], r[3], visible);
}
static void xw_ferme(int id) { web_xw_ferme(id); }
static void xw_image(int id, const unsigned char *px, int l, int h,
                     const unsigned char *pal, int e)
{
    if (px && pal && l > 0 && h > 0) web_xw_image(id, px, l, h, pal, e);
}
/* Les propriétés de fenêtre, comme cocoa_xw_fenetre : la page répond par
 * une chaîne — « 1 » fait, « 0 » introuvable, « -1 » inconnue —, suivie,
 * pour « lit », d'une tabulation et de la valeur. */
static int xw_fenetre(int id, const char *quoi, const char *prop,
                      const char *valeur, char *out, int outlen)
{
    if (out && outlen > 0) out[0] = 0;
    char *r = web_xw_fenetre(id, quoi ? quoi : "", prop, valeur);
    if (!r) return 0;
    int code = atoi(r);
    char *tab = strchr(r, '\t');
    if (tab && out && outlen > 0) snprintf(out, (size_t)outlen, "%s", tab + 1);
    free(r);
    return code;
}

/* LA PEINTURE D'UNE COUCHE pour GetCardPicture d'un module — les carrés
 * de dessin que MAC•CAM charge dans sa fenêtre CAM (« set the image7 of
 * window "CAM" to the rect of bg btn "pln7" »). Comme cocoa_peinture : dans
 * `rect`, un octet par point, 1 où l'encre est opaque et sombre, 0 ailleurs
 * et hors de la carte. La page a la peinture — la toile où l'on a peint,
 * l'image HCP1 décodée, ou le PNG affiché. Elle manquait : le module
 * recevait « rien », et le carré restait vide (vu par l'utilisatrice le 5
 * décembre). */
EM_JS(int, web_noir, (int cle, int g, int h, int d, int b, unsigned char *noir), {
    return Module.hcNoir ? Module.hcNoir(cle, g, h, d, b, noir) : 0;
});
static int peinture_couche(Object *couche, const int r[4], unsigned char *noir)
{
    if (!couche || r[2] <= r[0] || r[3] <= r[1]) return 0;
    memset(noir, 0, (size_t)(r[2] - r[0]) * (size_t)(r[3] - r[1]));
    web_noir((int)(intptr_t)couche, r[0], r[1], r[2], r[3], noir);
    return 1;
}

/* LES BULLES D'AIDE (HMGetBalloons, HMShowBalloon), comme cocoa_bulles et
 * cocoa_bulle : allumées ou non par « Show Balloons », au menu Help ; la
 * bulle pointe sur la souris, et la page l'efface quand la souris sort de
 * la zone. L'XCMD Ballons de MAC•CAM s'en sert sur mouseEnter. */
EM_JS(int, web_bulles, (void), { return Module.hcBulles ? Module.hcBulles() : 0; });
EM_JS(int, web_bulle, (const char *texte, int g, int h, int d, int b), {
    return Module.hcBulle ? Module.hcBulle(UTF8ToString(texte), g, h, d, b) : 0;
});
static int bulles(void) { return web_bulles(); }
static int bulle(const char *texte, const int r[4])
{
    return web_bulle(texte ? texte : "", r[0], r[1], r[2], r[3]);
}

/* La case de fermeture : le module en reçoit xCloseEvt, puis le noyau fait
 * fermer la fenêtre (hc_xw_fermee), comme HCModuleDelegue sur Mac. */
EMSCRIPTEN_KEEPALIVE
void hc_web_xw_fermee(int id) { hc_xw_fermee(id); }

/* ---- LES PALETTES DES PILES (hc_palettes.h) ----
 *
 * « palette "QSJColor" » : la page montre la fenêtre, le noyau tient tout le
 * reste. L'image se demande avec le bouton sous le doigt, s'il y en a un. */
EM_JS(void, web_pal_montre, (int id, const char *nom, int titre, int x, int y, int l, int h, int visible), {
    if (Module.hcPalMontre) Module.hcPalMontre(id, UTF8ToString(nom), titre, x, y, l, h, visible);
});
EM_JS(void, web_pal_redessine, (int id), { if (Module.hcPalRedessine) Module.hcPalRedessine(id); });
EM_JS(void, web_pal_ferme, (int id), { if (Module.hcPalFerme) Module.hcPalFerme(id); });
static void pal_montre(int id, const char *nom, int titre, int x, int y, int l, int h, int visible)
{ web_pal_montre(id, nom ? nom : "", titre, x, y, l, h, visible); }
static void pal_redessine(int id) { web_pal_redessine(id); }
static void pal_ferme(int id) { web_pal_ferme(id); }

/* Le tampon est à la page, d'un appel à l'autre : RVB, l × h. */
EMSCRIPTEN_KEEPALIVE
unsigned char *hc_web_pal_image(int id, int presse)
{
    static unsigned char *rvb;
    if (!rvb) rvb = malloc((size_t)HC_PALETTE_COTE_MAX * HC_PALETTE_COTE_MAX * 3);
    return rvb && hc_palette_image(id, presse, rvb) ? rvb : NULL;
}
EMSCRIPTEN_KEEPALIVE
int hc_web_pal_sous(int id, int x, int y) { return hc_palette_sous(id, x, y); }
EMSCRIPTEN_KEEPALIVE
void hc_web_pal_clic(int id, int bouton) { hc_palette_clic(id, bouton); }
EMSCRIPTEN_KEEPALIVE
void hc_web_pal_bouge(int id, int x, int y) { hc_palette_bouge(id, x, y); }
EMSCRIPTEN_KEEPALIVE
void hc_web_pal_case(int id) { hc_palette_case(id); }

/* ---- le dessin d'une couche : PNG ou HCP1 ----
 *
 * Le paint d'une carte ou d'un fond est du base64. Les piles anciennes y
 * mettent un PNG, que le navigateur lit seul. Depuis le 21 août, l'appli Mac
 * écrit HCP1 (HCpaint.m, hcp_encode) : « HCP1 », la largeur et la hauteur
 * sur quatre octets gros-boutistes, puis le RVBA compressé par zlib, en
 * alpha PRÉMULTIPLIÉ. Le navigateur ne le connaît pas : sans ce lecteur, le
 * fond de demo.stack ne s'affichait pas, et Surfaces montrait une image
 * cassée — vu DANS HC-WEB par l'utilisatrice le 4 décembre. */
static int val64(int c)
{
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}
/* Rend un tampon alloué et sa longueur ; ignore ce qui n'est pas du base64. */
static unsigned char *debase64(const char *s, size_t *n)
{
    size_t lg = strlen(s);
    unsigned char *o = malloc(lg / 4 * 3 + 3);
    if (!o) return NULL;
    size_t k = 0;
    unsigned v = 0;
    int bits = 0;
    for (const char *p = s; *p; p++) {
        int d = val64((unsigned char)*p);
        if (d < 0) continue;
        v = (v << 6) | (unsigned)d;
        bits += 6;
        if (bits >= 8) { bits -= 8; o[k++] = (unsigned char)(v >> bits); }
    }
    *n = k;
    return o;
}

enum { PEINT_RIEN, PEINT_PNG, PEINT_HCP };
static int format_peinture(const char *b64)
{
    if (!b64 || !*b64) return PEINT_RIEN;
    if (!strncmp(b64, "SENQMQ", 6)) return PEINT_HCP;   /* « HCP1 » en base64 */
    return PEINT_PNG;
}

/* Le dessin d'une couche, en RVBA non prémultiplié, pour un ImageData. */
static unsigned char *pixels;
static int pixels_l, pixels_h;

static int decode_hcp(const char *b64)
{
    size_t n = 0;
    unsigned char *d = debase64(b64, &n);
    if (!d) return 0;
    int ok = 0;
    if (n >= 12 && !memcmp(d, "HCP1", 4)) {
        long l = ((long)d[4] << 24) | ((long)d[5] << 16) | ((long)d[6] << 8) | d[7];
        long h = ((long)d[8] << 24) | ((long)d[9] << 16) | ((long)d[10] << 8) | d[11];
        /* Le plafond de hcp_decode est 20 000 ; une carte du navigateur n'a
         * pas besoin de plus de 4 096 de côté (64 Mo de pixels). */
        if (l > 0 && h > 0 && l <= 4096 && h <= 4096) {
            size_t taille = (size_t)l * (size_t)h * 4;
            unsigned char *px = malloc(taille);
            uLongf obtenu = (uLongf)taille;
            if (px && uncompress(px, &obtenu, d + 12, (uLong)(n - 12)) == Z_OK
                && obtenu == taille) {
                for (size_t i = 0; i < taille; i += 4) {
                    unsigned a = px[i + 3];
                    if (a && a < 255)
                        for (int c = 0; c < 3; c++) {
                            unsigned v = (px[i + c] * 255u + a / 2) / a;
                            px[i + c] = (unsigned char)(v > 255 ? 255 : v);
                        }
                }
                free(pixels);
                pixels = px;
                pixels_l = (int)l;
                pixels_h = (int)h;
                px = NULL;
                ok = 1;
            }
            free(px);
        }
    }
    free(d);
    return ok;
}

/* Le dessin de la couche `cle` (une adresse que hc_web_carte ou un geste de
 * peinture vient de donner), décodé : rend l'adresse des pixels, ou 0. La
 * clé n'est crue que si elle désigne la carte courante ou son fond. */
EMSCRIPTEN_KEEPALIVE
int hc_web_couche(int cle)
{
    Object *c = hc_current_card();
    if (!c || !cle) return 0;
    Object *o = (Object *)(intptr_t)cle;
    if (o != c && o != c->bg) return 0;
    const char *b64 = hc_paint_of(o);
    if (format_peinture(b64) != PEINT_HCP || !decode_hcp(b64)) return 0;
    return (int)(intptr_t)pixels;
}
EMSCRIPTEN_KEEPALIVE int hc_web_couche_l(void) { return pixels_l; }
EMSCRIPTEN_KEEPALIVE int hc_web_couche_h(void) { return pixels_h; }

/* Le dessin d'une couche dans le JSON : le PNG tel quel, ou, pour HCP1,
 * sa clé et l'identité de son texte — la page décode une fois, et redécode
 * quand le dessin change. */
static void ajoute_peinture(Tampon *t, const char *nom, Object *o)
{
    const char *b64 = o ? hc_paint_of(o) : NULL;
    ajoute(t, ",\"");
    ajoute(t, nom);
    ajoute(t, "\":");
    if (format_peinture(b64) == PEINT_HCP) {
        ajoutef(t, "{\"key\":%d", (int)(intptr_t)o);
        ajoutef(t, ",\"id\":%d}", (int)(intptr_t)b64);
    } else ajoute_json(t, b64 ? b64 : "");
}

/* ---- la peinture par script ----
 *
 * Le noyau lit « choose brush tool », « drag from … to … », « click at »,
 * « click twice at », « type », et les réglages (« set the lineSize »,
 * « set the pattern », « set the foreColor »…) ; il les passe à l'hôte. Ici,
 * l'hôte garde les RÉGLAGES — c'est lui qui traduit les noms de couleur, par
 * le noyau — et la page fait le DESSIN, sur un canevas par couche (carte ou
 * fond), posé à la place du PNG de la couche dans l'empilement.
 *
 * Les règles sont celles de l'appli Mac (graphics.m, HCview.m) :
 *   · « set the pattern to N » prend le N-ième motif de la palette de HC ;
 *     le 1 est blanc, le 2 noir, et le défaut est celui de HCglobals.m ;
 *   · une forme pleine se remplit du motif — l'encre (foreColor, avec son
 *     opacité) sur ses points, la backColor opaque ailleurs — et son cadre
 *     prend la backColor, mesuré DANS HC (l'application) par l'utilisatrice
 *     le 24 novembre (docs/mesures/polygone.txt) ; une forme vide, l'encre.
 *     Épaisseur : lineSize, de 1 à 8 ;
 *   · le rectangle arrondi a des coins de 8 ; le polygone régulier va du
 *     centre au point d'arrivée, polySides côtés ;
 *   · « drag » avec l'outil polygone trace un segment ; « click at » en pose
 *     un sommet, et « click twice at » termine — plein si filled ;
 *   · le pinceau (la forme de la brosse, tamponnée et mélangée comme
 *     brush_stamp), la gomme (16 pixels), l'aérographe (rayon 8), le crayon,
 *     le seau, l'outil texte.
 * Ce que la page ne fait pas encore : les encres, la sélection, le lasso,
 * et Maj qui
 * contraint le trait. CE N'EST PAS HC : le rendu se juge à côté de HC
 * (l'application). Le canevas est lissé, la peinture d'HyperCard ne l'était
 * pas. */
typedef struct { const char *nom; char val[96]; } Reglage;
static Reglage reglages[] = {
    { "tool", "browse" }, { "lineSize", "1" }, { "pattern", "20" },
    { "filled", "false" }, { "centered", "false" }, { "polySides", "4" },
    { "brush", "6" }, { "textFont", "Geneva" }, { "textSize", "16" },
    { "textStyle", "plain" }, { "textAlign", "left" },
    { "foreColor", "black" }, { "backColor", "white" },
    { "editBkgnd", "false" }, { "grid", "false" }, { "multiple", "false" },
    { "multiSpace", "1" }, { "transparent", "false" }, { "antialiasing", "false" },
    { "polySmooth", "false" },     /* Smooth Polygon, « the polySmooth » (24 décembre) */
    /* L'interligne du texte peint : vide, la taille plus 3, comme gTextHeight
     * dans HCview.m. Graph Maker lit « the textHeight » pour placer sa
     * légende ; la page ne le connaissait pas (le 11 décembre). */
    { "textHeight", "" },
};
#define NB_REGLAGES (int)(sizeof reglages / sizeof *reglages)

/* Les synonymes de l'appli Mac (hcv_quelle_couleur). */
static const char *nom_reglage(const char *n)
{
    if (!strcasecmp(n, "foregroundColor") || !strcasecmp(n, "paintColor")
        || !strcasecmp(n, "inkColor")) return "foreColor";
    if (!strcasecmp(n, "backgroundColor") || !strcasecmp(n, "paintBackColor"))
        return "backColor";
    return n;
}
static Reglage *reglage(const char *n)
{
    n = nom_reglage(n);
    for (int i = 0; i < NB_REGLAGES; i++)
        if (!strcasecmp(reglages[i].nom, n)) return &reglages[i];
    return NULL;
}
static const char *val(const char *n) { Reglage *r = reglage(n); return r ? r->val : ""; }
static int entier(const char *n, int lo, int hi)
{
    int v = atoi(val(n));
    return v < lo ? lo : v > hi ? hi : v;
}
static int vrai(const char *n) { return !strcasecmp(val(n), "true"); }

static void pose_reglage(const char *nom, const char *v)
{
    Reglage *r = reglage(nom);
    if (!r || !v) return;
    if (!strcmp(r->nom, "foreColor") || !strcmp(r->nom, "backColor")) {
        int a = 255;
        if (hc_color_from_name_alpha(v, &a) == HC_COLOR_INHERIT) return;
    }
    snprintf(r->val, sizeof r->val, "%s", v);
}

/* Ce que le noyau pose chez l'hôte : le verrou d'écran (plus bas), ou un
 * réglage de peinture. */
static void verrou_ecran(int ferme);
static void pose_curseur(const char *v);   /* plus bas, avec choisis */
static void global_pose(const char *nom, const char *v)
{
    if (nom && !strcasecmp(nom, "cursor")) { pose_curseur(v); return; }
    if (nom && !strcasecmp(nom, "lockScreen")) {
        verrou_ecran(v && (!strcasecmp(v, "true") || !strcmp(v, "1")));
        return;
    }
    pose_reglage(nom, v);
}

/* Une couleur de peinture, pour la page. */
static void ajoute_rgba(Tampon *t, const char *cle, const char *nom, int opaque)
{
    int a = 255;
    int c = hc_color_from_name_alpha(nom, &a);
    if (c == HC_COLOR_INHERIT) c = 0;
    char b[96];
    snprintf(b, sizeof b, ",\"%s\":[%d,%d,%d,%d]", cle, (c >> 16) & 255,
             (c >> 8) & 255, c & 255, opaque ? 255 : a);
    ajoute(t, b);
}

/* EN ÉDITION DE FOND (Edit ▸ Background, ou « set editBkgnd to true »), les
 * objets de la carte ne se voient ni ne s'attrapent — sauf aux outils
 * Bouton et Champ, qui travaillent sur les deux calques et doivent donc les
 * montrer : couche_carte_visible de HCview.m, une seule réponse aux deux
 * questions. La peinture de la carte, elle, disparaît toujours (la page). */
static int couche_carte_visible(void)
{
    const char *t = val("tool");
    Object *c = hc_current_card();
    return !vrai("editBkgnd") || !c || !c->bg || !strcmp(t, "button") || !strcmp(t, "field");
}

/* La couche où l'on peint : la carte, ou son fond sous editBkgnd. */
static Object *couche(void)
{
    Object *c = hc_current_card();
    if (!c) return NULL;
    return vrai("editBkgnd") && c->bg ? c->bg : c;
}

EM_JS(void, web_peint, (const char *json), {
    if (Module.hcPeint) Module.hcPeint(JSON.parse(UTF8ToString(json)));
});
EM_JS(void, web_oublie, (int cle), {
    if (Module.hcOublie) Module.hcOublie(cle);
});

static Tampon geste;
/* Une toile vient de naître, et la carte affichée ne la porte pas encore.
 * Une toile déjà posée, elle, se montre seule à chaque trait : la page n'a
 * rien à refaire. */
static int peint_change;

/* Les couches dont la page a déjà la toile : leur PNG ne part qu'une fois,
 * et non à chaque trait — un dessin en compte des milliers. */
static Object *toiles[256];
static int nb_toiles;
static int toile_connue(Object *l)
{
    for (int i = 0; i < nb_toiles; i++) if (toiles[i] == l) return 1;
    if (nb_toiles < (int)(sizeof toiles / sizeof *toiles)) toiles[nb_toiles++] = l;
    else return 1;   /* plus de place : la page garde la sienne */
    return 0;
}

/* La sélection soulevée par un script (voir glisse), qui flotte dans la
 * page jusqu'au geste suivant. */
static int sel_flotte;

/* Un APERÇU : la forme qu'on étire à la souris, dessinée sur le calque
 * d'aperçu de la page et non sur la toile. */
static int apercu;

/* Le geste vient de la souris (hc_web_geste), et non d'un « drag » de
 * script : la page a déjà semé ses copies de Draw Multiple, et le crayon
 * suit la taille de trait (docs/mesures/crayon.txt). */
static int geste_souris;

static void peint(const char *op, int x1, int y1, int x2, int y2,
                  const char *mods, const char *texte)
{
    Object *l = couche();
    Object *st = hc_current_card() ? hc_current_card()->owner : NULL;
    if (!l) return;
    /* Tout autre geste pose, dans la page, la sélection qui flottait. */
    if (strcmp(op, "lift") && strcmp(op, "move") && strcmp(op, "preview")) sel_flotte = 0;
    geste.n = 0;
    if (geste.s) geste.s[0] = 0;
    ajoute(&geste, "{\"op\":");
    ajoute_json(&geste, op);
    ajoute(&geste, ",\"tool\":");
    ajoute_json(&geste, val("tool"));
    ajoutef(&geste, ",\"layer\":%d", (int)(intptr_t)l);
    if (!toile_connue(l)) {
        peint_change = 1;     /* une toile neuve : la carte doit la poser */
        ajoute_peinture(&geste, "png", l);
    }
    ajoutef(&geste, ",\"w\":%d", st && st->w > 0 ? st->w : 512);
    ajoutef(&geste, ",\"h\":%d", st && st->h > 0 ? st->h : 342);
    ajoutef(&geste, ",\"x1\":%d", x1);
    ajoutef(&geste, ",\"y1\":%d", y1);
    ajoutef(&geste, ",\"x2\":%d", x2);
    ajoutef(&geste, ",\"y2\":%d", y2);
    ajoutef(&geste, ",\"line\":%d", entier("lineSize", 0, 8));
    ajoutef(&geste, ",\"main\":%d", geste_souris);
    ajoutef(&geste, ",\"pattern\":%d", entier("pattern", 1, 38) - 1);
    ajoutef(&geste, ",\"brush\":%d", entier("brush", 1, 12) - 1);
    ajoutef(&geste, ",\"filled\":%d", vrai("filled"));
    ajoutef(&geste, ",\"transparent\":%d", vrai("transparent"));
    ajoutef(&geste, ",\"centered\":%d", vrai("centered"));
    ajoutef(&geste, ",\"antialiasing\":%d", vrai("antialiasing"));
    ajoutef(&geste, ",\"souple\":%d", vrai("polySmooth"));
    ajoutef(&geste, ",\"sides\":%d", entier("polySides", 3, 50));
    ajoutef(&geste, ",\"textSize\":%d", entier("textSize", 4, 96));
    ajoute(&geste, ",\"textFont\":");
    ajoute_json(&geste, val("textFont"));
    ajoute(&geste, ",\"textStyle\":");
    ajoute_json(&geste, val("textStyle"));
    /* L'alignement du texte peint, comme stamp_text sur Mac : centré sur
     * le point cliqué, ou fini à lui. Graph Maker tape ses étiquettes en
     * « right », juste à gauche de l'axe (le 17 décembre). */
    ajoute(&geste, ",\"textAlign\":");
    ajoute_json(&geste, val("textAlign"));
    ajoute(&geste, ",\"mods\":");
    ajoute_json(&geste, mods ? mods : "");
    ajoute(&geste, ",\"text\":");
    ajoute_json(&geste, texte ? texte : "");
    ajoute_rgba(&geste, "fore", val("foreColor"), 0);
    ajoute_rgba(&geste, "back", val("backColor"), 1);
    if (apercu) ajoute(&geste, ",\"preview\":1");
    ajoute(&geste, "}");
    gele_si_verrou();         /* avant le premier coup de pinceau sous verrou */
    web_peint(geste.s);
}

/* LA SÉLECTION RECTANGULAIRE, comme gSelStart/gSelEnd dans HCview.m : un
 * glissement à l'outil select ne dessine pas, il sélectionne ; « Select
 * All » prend la carte entière ; « Clear Picture » efface la sélection, ou
 * tout le calque s'il n'y en a pas. Tirer depuis la sélection la soulève
 * et la déplace (voir glisse). */
static int sel_active, sel_x1, sel_y1, sel_x2, sel_y2;

/* L'objet choisi aux outils Bouton ou Champ (voir plus bas, l'édition). */
static Object *objet_choisi;
/* Le champ en saisie (voir plus bas, la saisie dans un champ), et la
 * sélection à poser à l'ouverture, en caractères ; -1 : là où l'on a
 * cliqué. */
static Object *champ_edite;
static int edit_sel_debut = -1, edit_sel_long;
static void selection_change(Object *f, int debut, int len);
/* Le clic dans un champ (voir plus bas, hc_web_clic_champ). */
static Object *clic_champ;
static int clic_car;

/* « set the cursor » : le pointeur au-dessus de la carte, comme
 * cocoa_global_set sur Mac. Trouvé par l'utilisatrice le 20 décembre, sur sa
 * carte « torture 4 » : « the cursor » disait « unknown property or
 * function » dans HC-Web. Le vocabulaire d'HyperCard (arrow, busy, cross,
 * hand, iBeam, none, plus, watch) devient celui du navigateur ; un mot
 * inconnu pose la flèche, et « the cursor » rend le curseur RÉELLEMENT posé,
 * comme sur Mac. Il tient jusqu'au prochain changement d'outil. */
static char curseur[16] = "arrow";
EM_JS(void, web_curseur, (const char *css), {
    Module.hcCurseur = UTF8ToString(css);       /* relu par reglagesLus (index.html) */
    var c = document.getElementById("carte");
    /* Le dessin du Mac classique, si la page en a un (CURSEURS, index.html). */
    if (c && Module.hcCurseur) c.style.cursor = (Module.hcCurseurs || {})[Module.hcCurseur] || Module.hcCurseur;
});
static void pose_curseur(const char *v)
{
    static const char *const C[][3] = {
        { "arrow", "arrow", "default" }, { "busy", "watch", "progress" }, { "watch", "watch", "wait" },
        { "cross", "cross", "crosshair" }, { "hand", "hand", "pointer" }, { "ibeam", "iBeam", "text" },
        { "none", "none", "none" }, { "plus", "plus", "cell" },
    };
    int k = 0;
    for (int i = 0; i < (int)(sizeof C / sizeof *C); i++)
        if (v && !strcasecmp(v, C[i][0])) { k = i; break; }
    snprintf(curseur, sizeof curseur, "%s", C[k][1]);
    web_curseur(k ? C[k][2] : "");
}

static void choisis(const char *nom)
{
    if (!nom) return;
    if (strcmp(curseur, "arrow")) pose_curseur("arrow");   /* l'outil reprend le pointeur */
    /* Les noms de l'appli Mac (cocoa_choose_tool), ramenés à un seul. */
    static const char *const T[][2] = {
        { "spray can", "spray" }, { "rect", "rectangle" },
        { "round rectangle", "round rect" }, { "roundrect", "round rect" },
        { "regular poly", "regular polygon" }, { "regpoly", "regular polygon" },
        { "poly", "polygon" },
    };
    const char *n = nom;
    for (unsigned i = 0; i < sizeof T / sizeof *T; i++)
        if (!strcasecmp(nom, T[i][0])) n = T[i][1];
    snprintf(reglage("tool")->val, sizeof reglage("tool")->val, "%s", n);
    for (char *p = reglage("tool")->val; *p; p++)
        if (*p >= 'A' && *p <= 'Z') *p = (char)(*p - 'A' + 'a');
    /* Changer d'outil abandonne un polygone commencé, pose le texte, et
     * lâche la sélection. */
    sel_active = 0;
    sel_flotte = 0;
    objet_choisi = NULL;
    web_peint("{\"op\":\"choose\"}");
}

/* Les outils de Draw Multiple, comme hcv_outil_forme (HCglobals.h). */
static int forme_multiple(void)
{
    const char *t = val("tool");
    return !strcmp(t, "line") || !strcmp(t, "rectangle") || !strcmp(t, "oval")
        || !strcmp(t, "round rect") || !strcmp(t, "regular polygon");
}

static void glisse(int x1, int y1, int x2, int y2, const char *mods)
{
    if (!strcmp(val("tool"), "browse")) return;
    if (!strcmp(val("tool"), "select")) {
        /* Tiré DEPUIS la sélection, comme à la main (hc_web_geste, « lift ») :
         * elle se soulève — Option : une copie —, suit le geste, et se pose
         * au geste suivant. Ce que fait MAC•CAM pour copier un dessin d'un
         * carré à l'autre : « drag from the loc of the target to the loc of
         * bg btn bt with optionkey ». Rapporté par l'utilisatrice le
         * 8 décembre : « le contour gris est là, mais ça dépose rien ». */
        int g = sel_x1 < sel_x2 ? sel_x1 : sel_x2, d = sel_x1 < sel_x2 ? sel_x2 : sel_x1;
        int h = sel_y1 < sel_y2 ? sel_y1 : sel_y2, b = sel_y1 < sel_y2 ? sel_y2 : sel_y1;
        if (sel_active && x1 >= g && x1 < d && y1 >= h && y1 < b) {
            if (!sel_flotte) peint("lift", sel_x1, sel_y1, sel_x2, sel_y2, mods, NULL);
            sel_flotte = 1;
            peint("move", x1, y1, x2, y2, NULL, NULL);
            sel_x1 += x2 - x1; sel_x2 += x2 - x1;
            sel_y1 += y2 - y1; sel_y2 += y2 - y1;
            return;
        }
        sel_x1 = x1; sel_y1 = y1; sel_x2 = x2; sel_y2 = y2;
        sel_active = 1;
        peint("select", x1, y1, x2, y2, NULL, NULL);   /* les fourmis */
        return;
    }
    /* DRAW MULTIPLE PAR SCRIPT, comme cocoa_drag dans HCview.m : la souris
     * du script glisse de 1 à 2, et une copie de la forme tombe sur le
     * chemin tous les « the multiSpace » pixels ; la dernière est 2. Le
     * même écart qu'à la main : le plus grand des deux déplacements.
     * Demandé par l'utilisatrice le 20 décembre : l'article manquait.
     * PAS POUR LA SOURIS : la page pose déjà une copie à chaque pas, et
     * chacune ressemait ici toutes les petites depuis le coin de départ —
     * « ça redessine des ronds derrière », vu par elle le même soir. */
    if (vrai("multiple") && forme_multiple() && !geste_souris) {
        int dx = x2 - x1, dy = y2 - y1;
        int ecart = abs(dx) > abs(dy) ? abs(dx) : abs(dy);
        int pas = entier("multiSpace", 1, 100);
        for (int d = pas; d < ecart; d += pas)
            peint("drag", x1, y1, x1 + (int)lround((double)dx * d / ecart),
                  y1 + (int)lround((double)dy * d / ecart), mods, NULL);
    }
    peint("drag", x1, y1, x2, y2, mods, NULL);
}

static void clic_web(int x, int y, int depuis_script);

static void clique(int x, int y, const char *mods)
{
    if (!strcmp(val("tool"), "browse")) { clic_web(x, y, 1); return; }
    peint("click", x, y, x, y, mods, NULL);
}
static void double_clique(int x, int y, const char *mods)
{
    if (!strcmp(val("tool"), "browse")) { clic_web(x, y, 1); clic_web(x, y, 1); return; }
    peint("twice", x, y, x, y, mods, NULL);
}
/* « type » SUR UNE SÉLECTION DE PEINTURE : la touche Effacement (8, ou
 * 127) l'efface, comme au clavier et comme dans l'appli Mac
 * (cocoa_type_text, corrigé là le 17 octobre, docs/mesures/xcmd.txt). Le
 * site jumeau manquait ici : le bouton gomme de MAC•CAM Workshop, qui
 * sélectionne son carré puis fait « type numtochar(8) », n'effaçait rien
 * dans HC-Web — rapporté par l'utilisatrice le 14 décembre. Les autres
 * caractères ne font rien sur une sélection, comme sur Mac. */
int web_image(const char *op, int cle, int x1, int y1, int x2, int y2);   /* plus bas */
static int efface_selection(void)
{
    if (web_image("drop", 0, 0, 0, 0, 0)) { sel_active = 0; return 1; }   /* ce qui flotte */
    if (!strcmp(val("tool"), "select") && sel_active) {
        peint("clear", sel_x1, sel_y1, sel_x2, sel_y2, NULL, NULL);
        sel_active = 0;
        return 1;
    }
    return 0;
}

static void tape(const char *texte, const char *mods)
{
    const char *outil = val("tool");
    if (!strcmp(outil, "text")) { peint("type", 0, 0, 0, 0, mods, texte); return; }
    if (!texte || (strcmp(outil, "select") && strcmp(outil, "lasso"))) return;
    for (const char *c = texte; *c; c++)
        if (*c == 8 || *c == 127) efface_selection();
}

/* Un objet qui meurt : sa toile aussi, sans quoi une carte neuve posée à la
 * même adresse hériterait du dessin. */
/* L'objet sous la souris, et la carte où on l'a vu (voir survol, plus bas). */
static Object *survole, *survole_carte;
/* L'objet pressé, et la carte du clic (voir hc_web_appui). */
static Object *presse, *presse_carte;

static void disparu(Object *o)
{
    if (!o) return;
    /* Un objet qui meurt n'est plus survolé : lui envoyer mouseLeave serait
     * parler à un mort (cocoa_object_gone). On compare, sans déréférencer. */
    if (o == survole) survole = NULL;
    if (o == presse) presse = NULL;
    if (o == presse_carte) presse_carte = NULL;
    if (o == survole_carte) survole_carte = NULL;
    if (o == objet_choisi) objet_choisi = NULL;
    if (o == champ_edite) champ_edite = NULL;
    if (o == clic_champ) { clic_champ = NULL; clic_car = -1; }
    if (o->type != OBJ_CARD && o->type != OBJ_BACKGROUND) return;
    for (int i = 0; i < nb_toiles; i++)
        if (toiles[i] == o) { toiles[i] = toiles[--nb_toiles]; break; }
    web_oublie((int)(intptr_t)o);
}

/* ---- « go to stack » : la pile se demande au serveur ----
 *
 * HC sur Mac la cherche dans les dossiers de travail ; ici, c'est un fichier
 * du site, <nom>.stack, à côté de la page. Il se charge une fois : la
 * seconde demande retrouve la pile déjà ouverte, même si son nom n'est pas
 * celui du fichier (« Arka-prout » dans Arkaprout.stack). */
/*
 * LA CASSE NE COMPTE PAS, comme dans HyperCard. Le serveur, sous Linux, la
 * regarde : « go stack maccam » ne trouvait pas MACCAM.stack (pof, sur
 * #linux, le 18 décembre). Faute de pouvoir lire le dossier du serveur, on
 * essaie le nom tel quel, puis en minuscules, en MAJUSCULES, et avec une
 * capitale à chaque mot (« gobe-prout » → Gobe-Prout, « graph maker » →
 * Graph Maker). « AlienMusk » et « MinSynth », avec leur capitale au milieu,
 * ne se devinent pas : on les cherche dans la HOME, qui nomme ses piles
 * (« go to stack "MinSynth" »). Rapporté par l'utilisatrice le 25 décembre,
 * « ?stack=minsynth.stack ça marche pas ». Une pile absente de la Home, avec
 * une casse pareille, reste introuvable en minuscules.
 * Le fichier est rangé sous le nom DEMANDÉ, et la pile prend le nom du
 * fichier TROUVÉ (« Tetris », pas « tetris »), comme HyperCard. Rend ce nom
 * (à libérer), ou 0.
 *
 * ET LA MONTRE PENDANT LE CHARGEMENT : MACCAM pèse plusieurs centaines de
 * kilo-octets, et rien ne disait qu'il venait ; pof cliquait une dizaine
 * de fois. Le curseur d'attente, comme la montre d'HyperCard. */
EM_ASYNC_JS(char *, web_va_chercher, (const char *fichier), {
    var f = UTF8ToString(fichier);
    /* Sans barre oblique inverse : EM_JS les perd en route. */
    var p = f.toLowerCase().endsWith(".stack") ? f.slice(0, -6) : f;
    var cap = "", debut = true;
    for (var k = 0; k < p.length; k++) {
        var c = p.charAt(k);
        cap += debut ? c.toUpperCase() : c.toLowerCase();
        debut = (c === " " || c === "-" || c === "_");
    }
    var essais = [f, p.toLowerCase() + ".stack", p.toUpperCase() + ".stack", cap + ".stack",
                  cap.split(" ").join("") + ".stack"]
        .filter(function (x, i, t) { return t.indexOf(x) === i; });
    document.documentElement.classList.add("charge");
    try {
        for (var i = 0; i < essais.length; i++) {
            if (i === 1) {
                var h = await fetch("Home.stack");
                var noms = h.ok ? (await h.text()).split('go to stack "').slice(1) : [];
                for (var j = 0; j < noms.length; j++) {
                    var nom = noms[j].split('"')[0];
                    if (nom.toLowerCase().endsWith(".stack")) nom = nom.slice(0, -6);
                    if (nom.toLowerCase() !== p.toLowerCase()) continue;
                    if (essais.indexOf(nom + ".stack") < 0) essais.splice(1, 0, nom + ".stack");
                    break;
                }
            }
            var r = await fetch(encodeURIComponent(essais[i]));
            if (!r.ok) continue;
            var b = new Uint8Array(await r.arrayBuffer());
            FS.writeFile("/" + f, b);
            return stringToNewUTF8(essais[i]);    /* le nom trouvé, à libérer */
        }
        return 0;
    } catch (e) { return 0; }
    finally { document.documentElement.classList.remove("charge"); }
});

/* LES PILES AU FORMAT D'APPLE, comme importeAuFormatHyperCard: dans
 * AppDelegate.m : une pile HyperCard nue, ou un MacBinary (.bin) qui porte
 * aussi sa ressource, donc ses icônes. Le format se RECONNAÎT
 * (hc_origine_reconnait, hc_macbinaire), il ne se demande pas. Un
 * navigateur n'envoie que la fourche de DONNÉES d'un fichier du Mac : sans
 * .bin, les icônes manquent, et on le dit. Le motif d'un refus, ou ce qu'il
 * faut savoir d'une pile lue, attend la page dans `import_mot`
 * (hc_web_import_mot), en anglais comme tout ce que HC affiche. */
static char import_mot[400];

EMSCRIPTEN_KEEPALIVE
const char *hc_web_import_mot(void) { return import_mot; }

static unsigned char *lis_tout(const char *chemin, size_t *n)
{
    FILE *f = fopen(chemin, "rb");
    if (!f) return NULL;
    size_t cap = 1 << 16, k = 0;
    unsigned char *b = malloc(cap);
    for (size_t r; b && (r = fread(b + k, 1, cap - k, f)) > 0;) {
        k += r;
        if (k == cap) { unsigned char *nb = realloc(b, cap *= 2); if (!nb) { free(b); b = NULL; } else b = nb; }
    }
    fclose(f);
    *n = k;
    return b;
}

/* Rend la pile importée ; NULL si ce n'est pas une pile d'Apple (*refus
 * reste 0 : le lecteur de HC essaiera), ou si elle ne se lit pas (*refus
 * vaut 1, et import_mot dit pourquoi). */
static Object *importe_apple(const char *chemin, const char *fichier, int *refus)
{
    *refus = 0;
    size_t n = 0;
    unsigned char *tout = lis_tout(chemin, &n);
    if (!tout) return NULL;
    const unsigned char *octets = tout, *ressource = NULL;
    size_t noctets = n, nressource = 0;
    char nom[128];
    snprintf(nom, sizeof nom, "%s", fichier);
    char *point = strrchr(nom, '.');
    if (point && point != nom) *point = '\0';
    HcMacBinaire mb;
    if (!hc_origine_reconnait(octets, noctets)) {
        if (!(n >= 128 && tout[0] == 0 && tout[1] >= 1 && tout[1] <= 63 && hc_macbinaire(tout, n, &mb))) {
            free(tout);
            return NULL;
        }
        if (!hc_origine_reconnait(mb.donnees, mb.ndonnees)) {
            snprintf(import_mot, sizeof import_mot, "This MacBinary file does not hold a stack: "
                     "its type is \"%s\", and a HyperCard stack is of type \"STAK\".", mb.type);
            *refus = 1;
            free(tout);
            return NULL;
        }
        octets = mb.donnees;       noctets = mb.ndonnees;
        ressource = mb.ressources; nressource = mb.nressources;
        char *u = hc_origine_utf8((const unsigned char *)mb.nom, strlen(mb.nom));
        if (u && *u) {
            snprintf(nom, sizeof nom, "%s", u);
            point = strrchr(nom, '.');
            if (point && point != nom && !strcasecmp(point, ".stack")) *point = '\0';
        }
        free(u);
    }
    HcOrigPile orig;
    char pourquoi[200];
    if (hc_origine_lit(octets, noctets, &orig, pourquoi, sizeof pourquoi) != 0) {
        snprintf(import_mot, sizeof import_mot, "This HyperCard stack cannot be read: %s", pourquoi);
        *refus = 1;
        free(tout);
        return NULL;
    }
    Object *st = hc_importe_pile(&orig, nom);
    int anomalies = orig.anomalies, perdus = orig.perdus, ordre_lu = orig.ordre_lu;
    hc_origine_libere(&orig);
    if (!st) {
        snprintf(import_mot, sizeof import_mot, "The stack could not be converted.");
        *refus = 1;
        free(tout);
        return NULL;
    }
    int icones = 0, palettes = 0;
    char pourquoi_r[200] = "";
    if (ressource) {
        HcOrigRessources res;
        if (hc_origine_ressources(ressource, nressource, &res, pourquoi_r, sizeof pourquoi_r) == 0) {
            if (hc_importe_icones(&res, st) < 0) snprintf(pourquoi_r, sizeof pourquoi_r, "out of memory");
            else icones = res.nicones;
            palettes = hc_importe_palettes(&res, st);
            if (palettes < 0) snprintf(pourquoi_r, sizeof pourquoi_r, "out of memory");
        }
        hc_origine_ressources_libere(&res);
    }
    free(tout);
    /* On ne parle que s'il y a quelque chose à dire, comme l'appli Mac ; plus
     * l'absence de ressource, propre au navigateur. */
    import_mot[0] = '\0';
    size_t k = 0;
    #define DIS(...) do { if (k < sizeof import_mot) k += (size_t)snprintf(import_mot + k, sizeof import_mot - k, __VA_ARGS__); } while (0)
    if (!ordre_lu) DIS("The order of the cards could not be checked: they are in the order of the file. ");
    if (perdus > 0) DIS("%d part%s could not be read and %s left out. ", perdus, perdus == 1 ? "" : "s", perdus == 1 ? "was" : "were");
    if (pourquoi_r[0]) DIS("Its icons could not be read: %s. ", pourquoi_r);
    else if (!ressource) DIS("Opened without its resources: icons, sounds and XCMDs live there, and a browser sends "
                             "only the data fork. A MacBinary (.bin) of the stack keeps them. ");
    else if (icones) DIS("%d icon%s read from its resources. ", icones, icones == 1 ? "" : "s");
    if (palettes > 0) DIS("%d palette%s read from its resources. ", palettes, palettes == 1 ? "" : "s");
    #undef DIS
    (void)anomalies;
    return st;
}

typedef struct { char fichier[128]; Object *pile; } PileOuverte;
static PileOuverte ouvertes[32];
static int nb_ouvertes;

static Object *charge(const char *fichier)
{
    for (int i = 0; i < nb_ouvertes; i++)
        if (!strcasecmp(ouvertes[i].fichier, fichier) && hc_object_is_live(ouvertes[i].pile))
            return ouvertes[i].pile;
    char chemin[160];
    snprintf(chemin, sizeof chemin, "/%s", fichier);
    FILE *f = fopen(chemin, "rb");
    char trouve[128];
    snprintf(trouve, sizeof trouve, "%s", fichier);
    if (f) fclose(f);
    else {
        char *t = web_va_chercher(fichier);
        if (!t) return NULL;
        snprintf(trouve, sizeof trouve, "%s", t);
        free(t);
    }
    import_mot[0] = '\0';
    int refus = 0;
    Object *p = importe_apple(chemin, trouve, &refus);
    if (!p && refus) return NULL;
    if (!p) {
        p = hc_load(chemin);
        if (p) hc_stack_nom_du_fichier(p, trouve);    /* le nom du fichier, comme HyperCard */
    }
    if (!p) return NULL;
    hc_register_stack(p);
    if (nb_ouvertes < (int)(sizeof ouvertes / sizeof *ouvertes)) {
        snprintf(ouvertes[nb_ouvertes].fichier, sizeof ouvertes[0].fichier, "%s", fichier);
        ouvertes[nb_ouvertes++].pile = p;
    }
    return p;
}

static Object *ouvre_pile(const char *nom)
{
    if (!nom || !*nom) return NULL;
    /* Le dernier élément d'un chemin ; « .stack » ajouté s'il manque. */
    const char *b = strrchr(nom, '/');
    b = b ? b + 1 : nom;
    const char *d = strrchr(b, ':');
    if (d) b = d + 1;
    if (!*b || strlen(b) > 100) return NULL;
    char fichier[128];
    size_t n = strlen(b);
    if (n > 6 && !strcasecmp(b + n - 6, ".stack")) snprintf(fichier, sizeof fichier, "%s", b);
    else snprintf(fichier, sizeof fichier, "%s.stack", b);
    return charge(fichier);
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
    else if (n === "mouse") { r = e.bouton || e.appuiScript ? "down" : "up"; e.appuiScript = false; }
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
/* « the mouseClick » a rendu ce clic au script : la page ne le resservira pas
 * après (index.html, « LE DOIGT QUI TIENT »). */
EM_JS(void, web_clic_servi, (void), {
    var e = Module.hcEtat; if (e) e.clicServi = e.clicPris || 0;
});
EM_JS(int, web_prend_clic, (int *xy), {
    var e = Module.hcEtat; if (!e || !e.clic) return 0;
    HEAP32[xy >> 2] = e.clic[0]; HEAP32[(xy >> 2) + 1] = e.clic[1];
    e.clicPris = e.clicNo || 0; e.clic = null;
    return 1;
});
EM_JS(int, web_stop_demande, (void), {
    var e = Module.hcEtat; if (!e || !e.stop) return 0;
    e.stop = false; return 1;
});
/* Redessiner la carte. */
EM_JS(void, web_montre, (const char *json), {
    if (Module.hcDessine) Module.hcDessine(UTF8ToString(json));
});
/* Souffler un instant, le temps que la page traite ses événements et
 * peigne l'écran. Un MessageChannel plutôt que setTimeout(0), que les
 * navigateurs étirent à quatre millisecondes.
 *
 * UN SEUL CANAL, CRÉÉ UNE FOIS. On en créait un neuf à chaque souffle, sans
 * jamais le fermer ; un port ouvert qui porte un onmessage ne se ramasse pas.
 * Trouvé à l'audit d'endurance du 20 décembre : dans Tetris, les écouteurs
 * de la page passaient de 640 à 1 650 en vingt secondes de jeu, sans un
 * geste — des dizaines de milliers de canaux sur une longue partie. Le
 * canal unique sert chaque souffle à son tour. */
EM_ASYNC_JS(void, web_souffle, (void), {
    var s = Module.hcSouffle;
    if (!s) {
        s = Module.hcSouffle = { c: new MessageChannel(), attente: [] };
        s.c.port1.onmessage = function () { var f = s.attente.shift(); if (f) f(); };
    }
    await new Promise(function (r) { s.attente.push(r); s.c.port2.postMessage(0); });
});

static int clic_x, clic_y, clic_eu;
static char glob[512];

const char *hc_web_carte(void);

/* LE CLIC DANS UN CHAMP : le champ, et le caractère sous le point, que la
 * page trouve (caretPositionFromPoint) et passe par hc_web_clic_champ avant
 * l'appui. C'est gClickField et click_char_index de HCview.m. Il sert à
 * « the clickLine », « the clickChunk », « the clickText », et à la ligne
 * qu'un champ autoSelect choisit. Rapporté par l'utilisatrice le 7
 * décembre : la liste des sujets de HyperCard Help ne répondait pas au
 * clic — HC-Web ne savait ni choisir la ligne, ni dire laquelle. */
static Object *clic_champ;
static int clic_car = -1;            /* en caractères ; -1 : aucun */

/* L'octet du caractère `car` dans `tx` (UTF-8), borné à sa fin. */
static int octet_de(const char *tx, int car)
{
    int o = 0;
    while (car > 0 && tx[o]) {
        o++;
        while (tx[o] && ((unsigned char)tx[o] & 0xC0) == 0x80) o++;
        car--;
    }
    return o;
}

/* Le clic courant dans un champ vivant de la carte : son texte, et l'octet
 * cliqué. 0 s'il n'y en a pas. */
static int clic_dans_champ(const char **tx, int *octet)
{
    if (!clic_champ || !hc_object_is_live(clic_champ) || clic_car < 0) return 0;
    *tx = hc_field_text(clic_champ);
    *octet = octet_de(*tx, clic_car);
    return 1;
}

/* « line 3 of card field "Liste" », ou « bg field » : la forme de HCview.m. */
static void decrit_champ(Object *f, char *buf, int n)
{
    char d[96];
    hc_describe(f, d, sizeof d);
    snprintf(buf, (size_t)n, "%s%s", hc_owner_is_bg(f) ? "bg " : "card ", d);
}

/* La ligne (à partir de 1) qui contient l'octet `o` : les sauts de ligne qui
 * le précèdent, comme click_line_number. */
static int ligne_de(const char *tx, int o)
{
    int l = 1;
    for (int i = 0; i < o && tx[i]; i++) if (tx[i] == '\n') l++;
    return l;
}

/* Le mot sous l'octet `o` : les caractères qui ne sont pas des blancs.
 * NON FAIT : la plage de style « group », que click_word_range préfère au
 * mot quand le clic tombe dedans. */
static int mot_de(const char *tx, int o, int *deb, int *fin)
{
    int n = (int)strlen(tx);
    if (o >= n || strchr(" \t\r\n", tx[o])) return 0;
    int a = o, z = o;
    while (a > 0 && !strchr(" \t\r\n", tx[a - 1])) a--;
    while (z < n && !strchr(" \t\r\n", tx[z])) z++;
    *deb = a; *fin = z;
    return 1;
}

EMSCRIPTEN_KEEPALIVE
void hc_web_clic_champ(int cle, int car)
{
    Object *o = (Object *)(intptr_t)cle;
    clic_champ = (cle && hc_object_is_live(o) && o->type == OBJ_FIELD) ? o : NULL;
    clic_car = clic_champ ? car : -1;
}

/* « the diskSpace », comme cocoa_global_get sur Mac : une VRAIE réponse ou
 * aucune (hc_core.c, V3_GLOBALES_HOTE). Dans un navigateur, l'espace où la
 * page peut écrire est celui que le navigateur lui accorde : son quota moins
 * ce qu'elle occupe déjà (navigator.storage.estimate), relevé par la page au
 * chargement puis chaque minute. Inconnu : -1, et le noyau dit qu'il ne sait
 * pas. Rapporté par l'utilisatrice le 7 décembre : la pile HyperCard Help
 * s'arrêtait dans son checkDiskSpace. */
EM_JS(double, web_disque, (void), {
    return typeof Module.hcDisque === "number" ? Module.hcDisque : -1;
});

/* LE COIN HAUT-GAUCHE DE LA CARTE dans la page, dans le repère où la page
 * donne aussi le rectangle des fenêtres de module (hcXwFenetre,
 * getBoundingClientRect) : « the rect of card window » s'en sert. Sans
 * lui, le noyau prenait 0,0, et MAC•CAM, qui retire ce coin du rectangle
 * de la fenêtre CAM pour le comparer à the mouseLoc, ne voyait jamais un
 * carré lâché sur la fenêtre — rapporté par l'utilisatrice le 14 décembre.
 * L'appli Mac le donne (HCview.m, « card window topLeft »). */
EM_JS(int, web_coin_carte, (int *xy), {
    var c = document.getElementById('carte'); if (!c) return 0;
    var r = c.getBoundingClientRect();
    HEAP32[xy >> 2] = Math.round(r.left); HEAP32[(xy >> 2) + 1] = Math.round(r.top);
    return 1;
});

/* « the screenRect » : l'écran du visiteur, comme NSScreen sur Mac
 * (cocoa_global_get). Trouvé à l'audit du 20 décembre : HC-Web disait
 * « unknown property or function », et une pile qui centre sa fenêtre
 * sur l'écran s'arrêtait là. */
EM_JS(int, web_ecran, (int *wh), {
    HEAP32[wh >> 2] = (screen && screen.width) || window.innerWidth || 0;
    HEAP32[(wh >> 2) + 1] = (screen && screen.height) || window.innerHeight || 0;
    return HEAP32[wh >> 2] > 0 ? 1 : 0;
});

/* « the windows » : les fenêtres de la page, une par ligne, la carte d'abord
 * (son titre est le nom de la pile), comme la liste des titres sur Mac. */
EM_JS(char *, web_fenetres, (void), {
    var l = [], t = document.getElementById("nom");
    if (t && t.textContent) l.push(t.textContent);
    l.push("Message");
    var p = document.getElementById("palette");
    if (p && !p.hidden) l.push("Tools");
    return stringToNewUTF8(l.join(String.fromCharCode(10)));
});

static const char *monde(const char *nom)
{
    if (!nom) return NULL;
    if (!strcasecmp(nom, "cursor")) return curseur;
    if (!strcasecmp(nom, "windows")) {
        char *l = web_fenetres();
        snprintf(glob, sizeof glob, "%s", l ? l : "");
        free(l);
        return glob;
    }
    if (!strcasecmp(nom, "screenRect")) {
        int wh[2];
        if (!web_ecran(wh)) return NULL;
        snprintf(glob, sizeof glob, "0,0,%d,%d", wh[0], wh[1]);
        return glob;
    }
    if (!strcasecmp(nom, "card window topLeft")) {
        int xy[2];
        if (!web_coin_carte(xy)) return NULL;
        snprintf(glob, sizeof glob, "%d,%d", xy[0], xy[1]);
        return glob;
    }
    if (!strcasecmp(nom, "textHeight") && !*val("textHeight")) {
        snprintf(glob, sizeof glob, "%d", entier("textSize", 1, 4096) + 3);
        return glob;
    }
    if (!strcasecmp(nom, "clickLine")) {
        const char *tx; int o;
        if (!clic_dans_champ(&tx, &o)) return "";
        char d[128];
        decrit_champ(clic_champ, d, sizeof d);
        snprintf(glob, sizeof glob, "line %d of %s", ligne_de(tx, o), d);
        return glob;
    }
    if (!strcasecmp(nom, "clickChunk") || !strcasecmp(nom, "clickText")) {
        const char *tx; int o, a, z;
        if (!clic_dans_champ(&tx, &o) || !mot_de(tx, o, &a, &z)) return "";
        if (!strcasecmp(nom, "clickText")) {
            snprintf(glob, sizeof glob, "%.*s", z - a, tx + a);
            return glob;
        }
        char d[128];
        decrit_champ(clic_champ, d, sizeof d);
        snprintf(glob, sizeof glob, "char %d to %d of %s",
                 hct_utf8_compte_prefixe(tx, a) + 1, hct_utf8_compte_prefixe(tx, z), d);
        return glob;
    }
    if (!strcasecmp(nom, "diskSpace")) {
        double d = web_disque();
        if (d < 0) return NULL;
        snprintf(glob, sizeof glob, "%.0f", d);
        return glob;
    }
    if (strcasecmp(nom, "mouseClick") == 0) {
        int xy[2];
        if (web_prend_clic(xy)) { clic_x = xy[0]; clic_y = xy[1]; clic_eu = 1; }
        int eu = clic_eu;
        clic_eu = 0;
        if (eu) web_clic_servi();
        return eu ? "true" : "false";
    }
    if (!strcasecmp(nom, "sound")) {
        char *r = web_son_en_cours();
        snprintf(glob, sizeof glob, "%s", r ? r : "");
        free(r);
        return glob;
    }
    if (strcasecmp(nom, "clickLoc") == 0) {
        snprintf(glob, sizeof glob, "%d,%d", clic_x, clic_y); return glob;
    }
    if (strcasecmp(nom, "clickH") == 0) { snprintf(glob, sizeof glob, "%d", clic_x); return glob; }
    if (strcasecmp(nom, "clickV") == 0) { snprintf(glob, sizeof glob, "%d", clic_y); return glob; }
    /* « the ticks », au soixantième de seconde, depuis le chargement de la
     * page. Sans réponse de l'hôte, le noyau retombe sur son repli, qui
     * avance par SECONDES entières (0, 60, 120…) : un double-clic mesuré en
     * ticks — le menu de demo.stack, « if t - lastclick < 30 » — ne se
     * distinguait plus d'un clic simple. */
    if (!strcasecmp(nom, "ticks")) {
        snprintf(glob, sizeof glob, "%ld", (long)(emscripten_get_now() * 60.0 / 1000.0));
        return glob;
    }
    if (!strcasecmp(nom, "tool")) {
        snprintf(glob, sizeof glob, "%s tool", val("tool")); return glob;
    }
    Reglage *rg = reglage(nom);
    if (rg) return rg->val;
    char *r = web_etat(nom);
    if (!r) return NULL;
    snprintf(glob, sizeof glob, "%s", r);
    free(r);
    return glob;
}

/* COMME L'APPLI MAC (cocoa_idle_corps) : ce qui a changé se note à chaque
 * appel, mais la carte ne se refait et la page ne reprend la main qu'au plus
 * soixante fois par seconde, sans jamais attendre l'écran. La première
 * écriture attendait l'image suivante (requestAnimationFrame) à chaque
 * appel où quelque chose avait changé : chaque forme d'un dessin coûtait
 * une image, et la rue — mille trente-neuf formes, quarante millisecondes
 * dans l'aperçu natif — prenait quatorze secondes. */
/* Un changement noté par souffle et pas encore montré. Il doit pouvoir
 * sortir AUSSI par hc_web_idle : souffle retire le drapeau du noyau pour le
 * garder jusqu'à son prochain tour, et un script court — l'horloge de
 * demo.stack, « put the long time into card field "compteur" » à chaque
 * idle — n'en refait jamais : le changement restait en attente, hc_web_idle
 * répondait « rien », et l'horloge ne bougeait qu'au premier geste dans la
 * boîte de message. */
static int a_montrer;

/* LE TEXTE D'UN CHAMP qui change ne lève PAS le drapeau visuel du noyau : il
 * le dit à l'hôte par field_changed (notify_field, hc_core.c). L'hôte web ne
 * l'écoutait pas : l'horloge de demo.stack, mise à jour à chaque idle,
 * restait figée, et ne bougeait qu'au geste suivant, qui redessinait tout. */
static void champ_change(Object *f)
{
    (void)f;
    a_montrer = 1;
}

/* LE VERROU D'ÉCRAN, comme hcv_verrou_ecran dans HCview.m. Rapporté par
 * l'utilisatrice le 5 décembre : « lockscreen n'a pas l'air de
 * fonctionner », sur surfaces.stack. Le noyau prévient bien l'hôte
 * (global_set « lockScreen »), mais l'hôte web le rangeait avec les
 * réglages de peinture, où il n'existe pas : rien n'était retenu, et la
 * carte se montrait soixante fois par seconde pendant le tracé.
 *
 * Verrouillé, l'hôte ne montre plus la carte : le changement attend le
 * déverrouillage. Mais la peinture va droit aux toiles de la page, qui se
 * voient dès que le navigateur reprend la main. Au premier coup de pinceau sous
 * verrou, la page pose donc une PHOTOGRAPHIE de la carte par-dessus
 * (Module.hcGel), et la retire au déverrouillage. Seulement alors (gele_si_verrou) :
 * un jeu qui verrouille pour bouger ses boutons, sans peindre, ne
 * paie rien. Le noyau déverrouille de lui-même en fin de message. */
/* LES EFFETS VISUELS, comme cocoa_visual_effect (HCvisual.m). Le noyau
 * appelle juste AVANT de changer de carte — ou juste avant de déverrouiller,
 * pour « unlock screen with visual » : la page photographie l'écran de
 * départ (ou reprend la photographie du verrou), la pose par-dessus, et la
 * dévoile à la forme de l'effet dès que la carte d'arrivée est dessinée
 * dessous (Module.hcVisuel). Le crochet manquait : « visual effect » ne
 * faisait rien dans HC-Web (inventaire des crochets, le 17 décembre). */
EM_JS(void, web_visuel, (const char *effet, const char *vitesse, const char *image), {
    if (Module.hcVisuel) Module.hcVisuel(UTF8ToString(effet), UTF8ToString(vitesse), UTF8ToString(image));
});
/* LES FENÊTRES DE L'HÔTE : le crochet « fenetre », que HC-Web n'avait pas.
 * Trouvé à l'audit du 20 décembre : « hide message box », « show tool
 * window », « set the loc of msg to … » disaient « No such window. » — et
 * ce message arrêtait le script, si bien que l'openStack d'une pile
 * d'époque, qui commence souvent par « hide msg », s'interrompait là.
 * L'appli Mac répond par hcv_palette_fenetre (HCview.m) ; voici le site
 * jumeau, à la mesure de la page :
 *
 *   « Tools » et « Patterns » : la palette d'outils de la page (#palette),
 *     qui porte aussi les motifs, se montre et se cache pour de vrai ;
 *   « Message » : la boîte de messages reste sous la carte — c'est la porte
 *     d'entrée des visiteurs de la vitrine — mais la fenêtre tient son
 *     état, visible et loc, et le rend ;
 *   « Scroll » : sans fenêtre, la page défile d'elle-même.
 *
 * Leur loc se pose et se relit sans bouger quoi que ce soit : la page n'a
 * pas d'écran où les placer. NON MESURÉ : ce qu'un script en attend au-delà
 * de ne pas s'arrêter. */
EM_JS(int, web_palette, (int op), {
    var p = document.getElementById("palette");
    if (!p) return 0;
    if (op === 1) p.hidden = false;
    else if (op === 0) p.hidden = true;
    return p.hidden ? 0 : 1;
});
static int fenetre(const char *nom, const char *quoi, const char *prop,
                   const char *val, char *out, int outlen)
{
    static const char *const NOMS[] = { "Tools", "Patterns", "Message", "Scroll" };
    static int visible[4] = { 0, 0, 1, 0 };
    static char loc[4][32] = { "0,0", "0,0", "0,0", "0,0" };
    int k = -1;
    for (int i = 0; i < 4 && nom; i++) if (!strcasecmp(nom, NOMS[i])) k = i;
    if (k < 0 || !quoi) return 0;
    int palette = k < 2;
    if (!strcmp(quoi, "existe")) return 1;
    if (!strcmp(quoi, "palette")) return 0;          /* pas « palette Tools », comme sur Mac */
    if (!strcmp(quoi, "envoie")) return -1;          /* elles ne reçoivent pas de message */
    if (!strcmp(quoi, "montre")) { if (palette) web_palette(1); visible[k] = 1; return 1; }
    if (!strcmp(quoi, "cache") || !strcmp(quoi, "ferme")) { if (palette) web_palette(0); visible[k] = 0; return 1; }
    if (!prop) return -1;
    if (palette) visible[k] = web_palette(-1);
    if (!strcmp(quoi, "lit")) {
        if (!out || outlen <= 0) return -1;
        if (!strcasecmp(prop, "visible")) snprintf(out, (size_t)outlen, "%s", visible[k] ? "true" : "false");
        else if (!strcasecmp(prop, "name")) snprintf(out, (size_t)outlen, "%s", NOMS[k]);
        else if (!strcasecmp(prop, "loc") || !strcasecmp(prop, "location") || !strcasecmp(prop, "topLeft"))
            snprintf(out, (size_t)outlen, "%s", loc[k]);
        else return -1;
        return 1;
    }
    if (!strcmp(quoi, "pose")) {
        const char *v = val ? val : "";
        if (!strcasecmp(prop, "visible")) {
            visible[k] = !strcasecmp(v, "true");
            if (palette) web_palette(visible[k]);
            return 1;
        }
        if (!strcasecmp(prop, "loc") || !strcasecmp(prop, "location") || !strcasecmp(prop, "topLeft")) {
            int g, h;
            if (sscanf(v, "%d , %d", &g, &h) != 2) return -1;
            snprintf(loc[k], sizeof loc[k], "%d,%d", g, h);
            return 1;
        }
        return -1;
    }
    return -1;
}

static void visuel(const char *effet, const char *vitesse, const char *image)
{
    web_visuel(effet ? effet : "", vitesse ? vitesse : "", image ? image : "");
}
EM_JS(void, web_gel, (int pose), {
    if (Module.hcGel) Module.hcGel(pose);
});
static int ecran_verrouille, gel_pose;
/* LA PHOTOGRAPHIE AU PREMIER COUP DE PINCEAU, et non plus au premier
 * souffle sous verrou. Seule la peinture d'un script touche la page pendant
 * un verrou (les toiles) ; les boutons et les champs n'y bougent qu'au
 * déverrouillage. Posée au souffle, la photographie tombait au hasard dans
 * les verrous d'un jeu qui ne peint pas : Gobe-Prout verrouille à chaque
 * image pour bouger son glouton, et ses 609 objets étaient photographiés,
 * posés, retirés — « je vois de temps en temps la page se redessiner »
 * (l'utilisatrice, le 17 décembre, dans Firefox). */
static void gele_si_verrou(void)
{
    if (ecran_verrouille && !gel_pose) { gel_pose = 1; web_gel(1); }
}

/* NE PAS REFAIRE UNE CARTE QUI N'A PAS CHANGÉ. Le noyau marque l'écran
 * sale à chaque « drag », « click at » ou « set » : sur Mac, ce n'est
 * qu'une invalidation. Ici, c'était la carte entière reconstruite dans la
 * page jusqu'à soixante fois par seconde pendant un tracé, alors que seule
 * la toile change — et elle est déjà dans la page. Mesuré DANS HC-Web par
 * l'utilisatrice le 5 décembre, sur le tore de surfaces.stack : 69 et 400
 * ticks selon le verrou, contre 14 à 23 dans le Chromium du conteneur.
 *
 * La description de la carte se compare donc à la dernière envoyée : même
 * texte, rien à refaire. Une toile NEUVE oblige pourtant (montre_force) :
 * la page doit la poser dans l'empilement, et la description, qui ne
 * nomme la peinture que par sa clé, n'aurait pas changé. */
static int montre_force;
/* La dernière description servie à la page, PAR QUELQUE CHEMIN QUE CE
 * SOIT : hc_web_carte la retient elle-même, et la page l'appelle pour
 * chacun de ses redessins (fin d'un script, repos, geste). Comparer avec ce
 * que l'hôte seul avait envoyé aurait pu croire la page à jour alors
 * qu'elle montrait autre chose. */
static char *derniere_carte;
static void montre_si_change(void)
{
    char *avant = derniere_carte;
    derniere_carte = NULL;
    const char *json = hc_web_carte();          /* retient la nouvelle */
    int pareil = avant && !strcmp(json, avant);
    free(avant);
    if (pareil && !montre_force) return;
    montre_force = 0;
    web_montre(json);
}

static void verrou_ecran(int ferme)
{
    ecran_verrouille = ferme;
    if (!ferme) {
        if (gel_pose) { gel_pose = 0; web_gel(0); }
        a_montrer = 1;
        montre_force = 1;
    }
}

static void souffle(void)
{
    static double prochaine;
    if (web_stop_demande()) { hc_interrompre(); web_onde_stop(); }
    /* Le clic arrivé pendant le script est pris ici, pour que clickLoc le
     * garde même si le script ne demande the mouseClick que plus tard. */
    int xy[2];
    if (web_prend_clic(xy)) { clic_x = xy[0]; clic_y = xy[1]; clic_eu = 1; }
    if (hc_take_visual_dirty()) a_montrer = 1;
    if (peint_change) { a_montrer = 1; montre_force = 1; peint_change = 0; }

    double t = emscripten_get_now();
    if (t < prochaine) return;
    if (t < calme_fin && t < calme_debut + CALME_MAX) return;   /* une frappe part */
    prochaine += 1000.0 / 60.0;
    if (prochaine < t) prochaine = t + 1000.0 / 60.0;

    if (!ecran_verrouille && a_montrer) { a_montrer = 0; montre_si_change(); }
    /* Pas au milieu de l'appel d'un module : la main ne peut pas repasser
     * à travers lui (modules.c). On dessine, sans plus. */
    if (!hc_module_actif()) web_souffle();
}

/* ---- les menus ----
 *
 * Demandé par l'utilisatrice le 4 décembre (« on attaque les menus de
 * l'appli »). La page dessine une barre de menus ; tout article passe par
 * hc_do_menu, comme dans l'appli Mac : la pile reçoit « doMenu », et un
 * « on doMenu » peut le prendre ; sinon le noyau exécute Back, Home, First,
 * Prev, Next, Last et le menu Style, et rend le reste à l'hôte (do_menu).
 * Les menus créés par une pile (« create menu ») vivent dans le noyau ; la
 * page les relit quand menus_changed a parlé (le compteur ci-dessous). */
EM_JS(void, web_article, (const char *item), {
    if (Module.hcArticle) Module.hcArticle(UTF8ToString(item));
});
static int version_menus = 1;
static void menus_change(void) { version_menus++; }

/* LE MENU STYLE À L'OUTIL TEXTE. Dans l'appli Mac, c'est le menu Format
 * (changeFont dans HCview.m) qui change la police du texte peint, y compris
 * celui qu'on est en train de taper ; HC-Web n'a pas de menu Format, son menu
 * Style en tient lieu quand l'outil texte est choisi. Un style BASCULE, comme
 * dans un champ ; Plain les ôte tous ; un corps se pose. Le texte en cours
 * se redessine (op « type » sans lettre). Sans l'outil texte, rend 0 : le
 * noyau applique l'article à la sélection d'un champ. */
/* « mot » figure-t-il dans « liste », sans égard à la casse ? */
static int contient(const char *liste, const char *mot)
{
    size_t n = strlen(mot);
    for (const char *p = liste; *p; p++)
        if (!strncasecmp(p, mot, n)) return 1;
    return 0;
}

static int style_peinture(const char *item)
{
    if (!item || strcmp(val("tool"), "text")) return 0;
    static const char *const MOTS[] = { "bold", "italic", "underline", "outline",
                                        "shadow", "condense", "extend" };
    Reglage *r = reglage("textStyle");
    if (!strcasecmp(item, "Plain")) {
        snprintf(r->val, sizeof r->val, "plain");
    } else if (atoi(item) > 0) {
        snprintf(reglage("textSize")->val, sizeof reglage("textSize")->val, "%d", atoi(item));
    } else {
        int bits = 0, voulu = -1;
        for (int i = 0; i < (int)(sizeof MOTS / sizeof *MOTS); i++) {
            if (!strcasecmp(item, MOTS[i])) voulu = i;
            if (contient(r->val, MOTS[i])) bits |= 1 << i;
        }
        if (voulu < 0) return 0;
        bits ^= 1 << voulu;
        char neuf[96] = "";
        for (int i = 0; i < (int)(sizeof MOTS / sizeof *MOTS); i++)
            if (bits & (1 << i)) {
                if (*neuf) strncat(neuf, ",", sizeof neuf - strlen(neuf) - 1);
                strncat(neuf, MOTS[i], sizeof neuf - strlen(neuf) - 1);
            }
        snprintf(r->val, sizeof r->val, "%s", *neuf ? neuf : "plain");
    }
    peint("type", 0, 0, 0, 0, NULL, "");
    return 1;
}

/* ---- L'ÉDITION DES BOUTONS ET DES CHAMPS ----
 *
 * Comme l'appli Mac (HCview.m) : l'objet choisi aux outils Bouton ou Champ
 * (gSelected), un objet neuf qui naît au milieu de la carte — 120 × 24 ou
 * 200 × 100, « rectangle », le champ en Geneva 12 — sur la carte, ou sur le
 * fond sous editBkgnd (hcv_part_neuve), et qui reçoit newButton ou
 * newField. Taille, style et message : NON MESURÉS DANS HYPERCARD, comme
 * sur Mac ; le Geneva 12, lui, l'est (11 octobre). */
static int est_objet(Object *o)
{
    return o && hc_object_is_live(o);
}

static Object *part_neuve(int bouton, int x, int y, int w, int h)
{
    Object *c = hc_current_card();
    if (!c) return NULL;
    Object *owner = vrai("editBkgnd") && c->bg ? c->bg : c;
    Object *o = bouton ? hc_new_button(owner, "New Button") : hc_new_field(owner, "New Field");
    if (!o) return NULL;
    if (!bouton) {
        free(o->textfont);
        o->textfont = strdup("Geneva");
        o->textsize = 12;
    }
    Object *st = c->owner;
    int cw = st && st->w > 0 ? st->w : 512, ch = st && st->h > 0 ? st->h : 342;
    if (w > 0 && h > 0) { o->x = x; o->y = y; o->w = w; o->h = h; }
    else { o->x = (cw - o->w) / 2; o->y = (ch - o->h) / 2; }
    objet_choisi = o;
    hc_send(o, bouton ? "newButton" : "newField");
    return o;
}

static int article_objet(const char *item)
{
    if (!strcasecmp(item, "New Button") || !strcasecmp(item, "New Field")) {
        int bouton = !strcasecmp(item, "New Button");
        choisis(bouton ? "button" : "field");   /* avant : choisir défait la sélection */
        part_neuve(bouton, 0, 0, 0, 0);
        return 1;
    }
    if (!strcasecmp(item, "Bring Closer") || !strcasecmp(item, "Send Farther")) {
        if (!est_objet(objet_choisi)) return 1;
        int r = hc_part_number(objet_choisi);
        if (r > 0) hc_set_part_number(objet_choisi, r + (strcasecmp(item, "Bring Closer") ? -1 : 1));
        a_montrer = 1;
        return 1;
    }
    return 0;
}

/* LES TRANSFORMATIONS DU MENU PAINT, comme paintOpTag: dans HCview.m :
 * Fill, Invert, Darken, Lighten, Trace Edges, Rotate, Flip, sur la
 * sélection — sans sélection, rien (l'appli Mac bipe). Les pixels de la
 * toile descendent dans un tampon, hc_pixels.h les travaille, et ils
 * remontent. La toile du navigateur est en RVBA non prémultiplié, le modèle
 * même de hc_pixels.h. */
EM_JS(int, web_pixels, (int cle, unsigned char *tampon, int w, int h, int ecris), {
    return Module.hcPixels ? Module.hcPixels(cle, tampon, w, h, ecris) : 0;
});
EM_JS(void, web_motif, (int i, unsigned char *huit), {
    if (Module.hcMotif) Module.hcMotif(i, huit);
});

static int transforme(const char *item)
{
    static const char *const OPS[] = {
        "Fill", "Invert", "Darken", "Lighten", "Trace Edges",
        "Rotate Left", "Rotate Right", "Flip Vertical", "Flip Horizontal",
    };
    int op = -1;
    for (int i = 0; i < (int)(sizeof OPS / sizeof *OPS); i++)
        if (!strcasecmp(item, OPS[i])) op = i;
    if (op < 0) return 0;
    if (!sel_active) return 1;
    Object *l = couche();
    Object *c = hc_current_card();
    Object *st = c ? c->owner : NULL;
    if (!l) return 1;
    int W = st && st->w > 0 ? st->w : 512, H = st && st->h > 0 ? st->h : 342;
    peint("toile", 0, 0, 0, 0, NULL, NULL);      /* la toile existe, au besoin */
    unsigned char *px = malloc((size_t)W * H * 4);
    if (!px) return 1;
    if (!web_pixels((int)(intptr_t)l, px, W, H, 0)) { free(px); return 1; }
    int x0 = sel_x1 < sel_x2 ? sel_x1 : sel_x2, x1 = sel_x1 < sel_x2 ? sel_x2 : sel_x1;
    int y0 = sel_y1 < sel_y2 ? sel_y1 : sel_y2, y1 = sel_y1 < sel_y2 ? sel_y2 : sel_y1;
    int a = 255;
    int fond = hc_color_from_name_alpha(val("backColor"), &a);
    if (fond == HC_COLOR_INHERIT) fond = 0xffffff;
    hcp_fond_pose(!vrai("transparent"), (unsigned char)(fond >> 16),
                  (unsigned char)(fond >> 8), (unsigned char)fond);
    long bpr = (long)W * 4;
    switch (op) {
    case 0: {
        unsigned char motif[8];
        int ia = 255;
        int encre = hc_color_from_name_alpha(val("foreColor"), &ia);
        if (encre == HC_COLOR_INHERIT) encre = 0;
        web_motif(entier("pattern", 1, 38) - 1, motif);
        hcp_remplit(px, bpr, 4, W, H, x0, y0, x1, y1, NULL, 0, motif,
                    (unsigned char)(encre >> 16), (unsigned char)(encre >> 8),
                    (unsigned char)encre, ia, (unsigned char)(fond >> 16),
                    (unsigned char)(fond >> 8), (unsigned char)fond,
                    vrai("transparent"));
        break;
    }
    case 1: hcp_invert(px, bpr, 4, W, H, x0, y0, x1, y1, NULL, 0); break;
    case 2: hcp_darken(px, bpr, 4, W, H, x0, y0, x1, y1, NULL, 0); break;
    case 3: hcp_lighten(px, bpr, 4, W, H, x0, y0, x1, y1, NULL, 0); break;
    case 4: hcp_trace_edges(px, bpr, 4, W, H, x0, y0, x1, y1, NULL, 0); break;
    case 5: case 6: {
        /* La sélection tourne avec l'image, ses côtés échangés. */
        hcp_rotate(px, bpr, 4, W, H, x0, y0, x1, y1, op == 6 ? +1 : -1,
                   &sel_x1, &sel_y1, &sel_x2, &sel_y2);
        break;
    }
    case 7: hcp_flip(px, bpr, 4, W, H, x0, y0, x1, y1, 0); break;
    case 8: hcp_flip(px, bpr, 4, W, H, x0, y0, x1, y1, 1); break;
    }
    web_pixels((int)(intptr_t)l, px, W, H, 1);
    free(px);
    if (op == 5 || op == 6) peint("select", sel_x1, sel_y1, sel_x2, sel_y2, NULL, NULL);
    return 1;
}

/* Ce que le noyau rend à l'hôte. Find… et Message ouvrent la boîte de
 * message, comme dans HyperCard ; le reste n'existe pas encore ici, et le
 * journal le dit, en anglais comme tout ce que HC affiche. */
/* ---- LE MENU EDIT : couper, copier, coller, les cartes ----
 *
 * Demandé par l'utilisatrice le 5 décembre (« le copier coller dans
 * hc-web »). Les mêmes règles que l'appli Mac (copy:, cut:, paste:,
 * copyCard:, cutCard: dans HCview.m) :
 *
 *   · un BOUTON ou un CHAMP choisi aux outils d'objet se copie entier, par
 *     le presse-papiers du noyau (hc_presse_papiers.c) ;
 *   · une SÉLECTION de peinture se copie en pixels, dans la page — la
 *     toile est là-bas (Module.hcImage) ; collée, elle FLOTTE au milieu de
 *     la carte, se déplace à la souris, et se pose au geste suivant ;
 *   · Copy Card et Cut Card, articles DISTINCTS, comme dans HyperCard ;
 *   · Paste pose ce que le presse-papiers porte : la dernière copie
 *     l'emporte, carte, objet ou image (gPresseDerniere sur Mac). Un objet
 *     copié en dernier se colle quel que soit l'outil, et l'outil Bouton ou
 *     Champ est choisi — MESURÉ DANS HYPERCARD (Basilisk II) le 5 octobre
 *     pour le bouton, par symétrie pour le champ (NON MESURÉ).
 *
 * Le texte d'un champ en saisie, lui, est celui du navigateur : la page
 * ne passe pas par ici. */
enum { PRESSE_RIEN, PRESSE_IMAGE, PRESSE_OBJET };
static int presse_derniere = PRESSE_RIEN;

/* La page : copier les pixels d'un rectangle de la couche (« copy »), ou
 * faire flotter l'image copiée (« paste »). Rend 1 si c'est fait. */
EM_JS(int, web_image, (const char *op, int cle, int x1, int y1, int x2, int y2), {
    return Module.hcImage ? Module.hcImage(UTF8ToString(op), cle, x1, y1, x2, y2) : 0;
});
/* Un morceau flotte-t-il, collé ou déplacé, ou un lasso est-il posé ? La
 * page seule le sait (Module.hcFlotte). */
EM_JS(int, web_flotte, (void), {
    return Module.hcFlotte ? Module.hcFlotte() : 0;
});
/* Les toiles de la page redescendent dans le noyau : copier ou couper une
 * carte doit emporter ce qu'on voit, et non le dessin du dernier
 * enregistrement (le flushPaintToKernel de l'appli Mac). */
EM_JS(void, web_rend_peintures, (void), {
    if (Module.hcRendPeintures) Module.hcRendPeintures();
});
/* Une alerte, pour ce qu'on ne peut pas faire. */
EM_JS(void, web_alerte, (const char *titre, const char *texte), {
    if (Module.hcAlerte) Module.hcAlerte(UTF8ToString(titre), UTF8ToString(texte));
});

static Object *pile_courante(void)
{
    Object *c = hc_current_card();
    Object *st = c ? c->owner : NULL;
    while (st && st->type != OBJ_STACK) st = st->owner;
    return st;
}

static int objet_en_main(void)
{
    const char *t = val("tool");
    return est_objet(objet_choisi) && (!strcmp(t, "button") || !strcmp(t, "field"));
}

static void colle_carte(void)
{
    Object *st = pile_courante();
    Object *neuve = st ? hc_paste_card(st) : NULL;
    if (!neuve) {
        /* Le seul échec : le fond de la carte copiée n'existe pas ici. */
        web_alerte("This card cannot be pasted",
                   "Its background does not exist in this stack.");
        return;
    }
    hc_set_current_card(neuve);
    objet_choisi = NULL;
    hc_send(neuve, "newCard");
    a_montrer = 1;
}

static int article_edition(const char *item)
{
    int couper = !strcasecmp(item, "Cut");
    if (couper || !strcasecmp(item, "Copy")) {
        if (objet_en_main()) {
            Object *o = objet_choisi;
            if (couper) objet_choisi = NULL;
            if (couper ? hc_cut_part(o) : hc_copy_part(o)) presse_derniere = PRESSE_OBJET;
            a_montrer = 1;
            return 1;
        }
        Object *l = couche();
        const char *outil = val("tool");
        /* web_flotte : ce qui flotte, ou le lasso posé (la page). */
        if (l && ((!strcmp(outil, "select") && (sel_active || web_flotte())) ||
                  (!strcmp(outil, "lasso") && web_flotte()))) {
            peint("toile", 0, 0, 0, 0, NULL, NULL);     /* la toile existe, au besoin */
            if (web_image(couper ? "cut" : "copy", (int)(intptr_t)l,
                          sel_x1, sel_y1, sel_x2, sel_y2))
                presse_derniere = PRESSE_IMAGE;
            if (couper && sel_active) {
                peint("clear", sel_x1, sel_y1, sel_x2, sel_y2, NULL, NULL);
                sel_active = 0;
            }
        }
        /* Rien de choisi : rien à copier (l'appli Mac grise l'article). */
        return 1;
    }
    if (!strcasecmp(item, "Paste")) {
        if (hc_clipboard_has_card() && presse_derniere != PRESSE_IMAGE) {
            colle_carte();
            return 1;
        }
        const char *t = val("tool");
        int outil_objet = !strcmp(t, "button") || !strcmp(t, "field");
        if (hc_clipboard_has_part() && (outil_objet || presse_derniere == PRESSE_OBJET)) {
            Object *cp = hc_clipboard_part();
            if (!outil_objet) choisis(cp && cp->type == OBJ_FIELD ? "field" : "button");
            Object *c = hc_current_card();
            Object *owner = c ? (vrai("editBkgnd") && c->bg ? c->bg : c) : NULL;
            Object *p = owner ? hc_paste_part(owner) : NULL;
            if (p) {
                objet_choisi = p;
                hc_send(p, p->type == OBJ_BUTTON ? "newButton" : "newField");
                a_montrer = 1;
            }
            return 1;
        }
        if (presse_derniere == PRESSE_IMAGE && couche()) {
            /* L'image flotte à l'outil Select, comme sur Mac. choisis lâche
             * la sélection et pose ce qui flottait encore. */
            if (strcmp(val("tool"), "select")) choisis("select");
            else { sel_active = 0; web_peint("{\"op\":\"choose\"}"); }
            peint("paste", 0, 0, 0, 0, NULL, NULL);
        }
        return 1;
    }
    if (!strcasecmp(item, "Clear") && objet_en_main()) {
        /* Comme Retour arrière : un polygone ne disparaît pas ainsi. */
        Object *o = objet_choisi;
        if (!hc_est_polygone(o)) {
            objet_choisi = NULL;
            hc_delete_part(o);
            a_montrer = 1;
        }
        return 1;
    }
    /* NEW BACKGROUND, comme newBackground: dans HCview.m : le noyau crée le
     * fond et sa carte juste après la courante, avec les six messages
     * d'HyperCard. Manquait à HC-Web (audit du 20 décembre). */
    if (!strcasecmp(item, "New Card") || !strcasecmp(item, "New Background")) {
        objet_choisi = NULL;
        hc_nouvelle_carte(!strcasecmp(item, "New Background"));
        a_montrer = 1;
        return 1;
    }
    if (!strcasecmp(item, "Delete Card") || !strcasecmp(item, "Cut Card")) {
        Object *c = hc_current_card();
        if (!c) return 1;
        int coupe = !strcasecmp(item, "Cut Card");
        if (hc_card_count(pile_courante()) <= 1) {
            web_alerte("Last card", "A stack has at least one card.");
            return 1;
        }
        web_rend_peintures();
        objet_choisi = NULL;
        champ_edite = NULL;
        if (coupe ? hc_cut_card(c) : hc_delete_card(c)) {
            if (coupe) presse_derniere = PRESSE_OBJET;
        } else {
            /* « Can't Delete Card » coché, ou un gestionnaire en cours. */
            web_alerte("This card cannot be deleted",
                       "Its Card Info says Can't Delete Card, or a script is using it.");
        }
        a_montrer = 1;
        return 1;
    }
    if (!strcasecmp(item, "Background")) {
        /* toggleBackground: dans HCview.m : l'objet choisi se lâche, la
         * sélection de peinture aussi (elle portait sur l'autre couche). */
        snprintf(reglage("editBkgnd")->val, sizeof reglage("editBkgnd")->val,
                 "%s", vrai("editBkgnd") ? "false" : "true");
        objet_choisi = NULL;
        sel_active = 0;
        web_peint("{\"op\":\"choose\"}");
        a_montrer = 1;
        return 1;
    }
    if (!strcasecmp(item, "Copy Card")) {
        Object *c = hc_current_card();
        if (!c) return 1;
        web_rend_peintures();
        if (hc_copy_card(c)) presse_derniere = PRESSE_OBJET;
        return 1;
    }
    if (!strcasecmp(item, "Paste Card")) {
        if (hc_clipboard_has_card()) colle_carte();
        return 1;
    }
    return 0;
}

/* Une image arrive d'ailleurs (Ctrl-V d'une image du système) : la page l'a
 * gardée, c'est elle la dernière copie. */
EMSCRIPTEN_KEEPALIVE
void hc_web_presse_image(void) { presse_derniere = PRESSE_IMAGE; }

/* Ce que porte le presse-papiers, pour griser les articles : 1 objet,
 * 2 carte, 4 la dernière copie est une image, 8 un objet ou une carte. */
EMSCRIPTEN_KEEPALIVE
int hc_web_presse(void)
{
    int r = 0;
    if (hc_clipboard_has_part()) r |= 1;
    if (hc_clipboard_has_card()) r |= 2;
    if (presse_derniere == PRESSE_IMAGE) r |= 4;
    if (presse_derniere == PRESSE_OBJET) r |= 8;
    return r;
}

/* Un article que la page seule sait faire — ouvrir une de ses fenêtres, ou
 * FatBits, dont elle tient l'état —, avec ou sans ses points de suspension. */
static int article_fenetre(const char *item)
{
    static const char *const N[] = { "Polygon Sides", "Brush Shape", "Card Info",
                                     "Bkgnd Info", "Stack Info", "FatBits" };
    for (unsigned i = 0; i < sizeof N / sizeof *N; i++) {
        size_t n = strlen(N[i]);
        if (strncasecmp(item, N[i], n)) continue;
        const char *reste = item + n;
        if (!*reste || !strcmp(reste, "…") || !strcmp(reste, "...")) return 1;
    }
    return 0;
}

static void article_hote(const char *item)
{
    if (!item) return;
    if (article_edition(item)) return;
    if (!strncasecmp(item, "Find", 4) || !strcasecmp(item, "Message")
        || !strncasecmp(item, "New Stack", 9)) {
        web_article(item);
        return;
    }
    /* Le menu Paint, ce que HCview.m (paintOpTag:) en fait. */
    if (!strcasecmp(item, "Select All")) {
        Object *c = hc_current_card();
        Object *st = c ? c->owner : NULL;
        /* L'outil Select vient avec : Cut, Copy et Clear n'agissent sur une
         * sélection qu'avec lui. Le pinceau en main, Select All entourait la
         * carte et les laissait gris (rapporté par l'utilisatrice le 22
         * décembre). HyperCard : NON MESURÉ. */
        if (strcmp(val("tool"), "select")) choisis("select");
        sel_x1 = 0; sel_y1 = 0;
        sel_x2 = st && st->w > 0 ? st->w : 512;
        sel_y2 = st && st->h > 0 ? st->h : 342;
        sel_active = 1;
        peint("select", sel_x1, sel_y1, sel_x2, sel_y2, NULL, NULL);
        return;
    }
    if (!strcasecmp(item, "Clear Picture") || !strcasecmp(item, "Clear")) {
        /* Ce qui flotte s'efface seul, comme sur Mac : rien dessous. */
        if (web_image("drop", 0, 0, 0, 0, 0)) return;
        if (!strcmp(val("tool"), "select") && sel_active)
            peint("clear", sel_x1, sel_y1, sel_x2, sel_y2, NULL, NULL);
        else
            peint("clear", 0, 0, 1 << 15, 1 << 15, NULL, NULL);
        sel_active = 0;
        return;
    }
    /* Opaque et Transparent posent le mode du fond des motifs
     * (gTransparentBg) : en Opaque, les trous du motif prennent la couleur
     * de fond ; en Transparent, ils laissent voir le dessous. La page le
     * rend (motif et seau, index.html), les transformations aussi
     * (hcp_fond_pose, plus haut). */
    if (!strcasecmp(item, "Opaque") || !strcasecmp(item, "Transparent")) {
        snprintf(reglage("transparent")->val, sizeof reglage("transparent")->val,
                 "%s", strcasecmp(item, "Opaque") ? "true" : "false");
        return;
    }
    /* DITHER SELECTION, comme ditherSelection: dans HCview.m : ce qui
     * flotte, sinon la sélection, sinon toute la couche. La page trame
     * (dither_region de HC/graphics.m, recopiée). */
    if (!strcasecmp(item, "Dither Selection")) {
        Object *l = couche();
        if (!l) return;
        if (web_image("dither", 0, 0, 0, 0, 0)) return;   /* ce qui flotte */
        peint("toile", 0, 0, 0, 0, NULL, NULL);            /* la toile existe, au besoin */
        if (sel_active)
            web_image("dither", (int)(intptr_t)l, sel_x1, sel_y1, sel_x2, sel_y2);
        else
            web_image("dither", (int)(intptr_t)l, 0, 0, 1 << 15, 1 << 15);
        return;
    }
    /* FLATTEN COLORS, des aplats de couleur (hcp_aplats, HC/hc_pixels.h) :
     * ce qui flotte, sinon le lasso, sinon la sélection, sinon toute la
     * couche, comme Dither. La page ouvre sa fenêtre — le nombre de
     * couleurs, l'aperçu — et calcule par hc_web_aplats. Voulu par
     * l'utilisatrice le 21 décembre. */
    if (!strncasecmp(item, "Flatten Colors", 14)
        && (!item[14] || !strcmp(item + 14, "…") || !strcmp(item + 14, "..."))) {
        Object *l = couche();
        if (!l) return;
        if (web_image("aplats", 0, 0, 0, 0, 0)) return;   /* ce qui flotte, le lasso */
        peint("toile", 0, 0, 0, 0, NULL, NULL);            /* la toile existe, au besoin */
        if (sel_active)
            web_image("aplats", (int)(intptr_t)l, sel_x1, sel_y1, sel_x2, sel_y2);
        else
            web_image("aplats", (int)(intptr_t)l, 0, 0, 1 << 15, 1 << 15);
        return;
    }
    /* LES COCHES DU MENU OPTIONS, comme paintOpTag: dans HCview.m :
     * « doMenu "Draw Centered" » fait ce que fait le clic, il bascule ;
     * « set the centered » reste la porte pour poser une valeur. */
    if (!strcasecmp(item, "Draw Centered") || !strcasecmp(item, "Draw Multiple")
        || !strcasecmp(item, "Grid") || !strcasecmp(item, "Antialiasing")
        || !strcasecmp(item, "Smooth Polygon")) {
        Reglage *r = reglage(!strcasecmp(item, "Grid") ? "grid"
                             : !strcasecmp(item, "Antialiasing") ? "antialiasing"
                             : !strcasecmp(item, "Smooth Polygon") ? "polySmooth"
                             : strcasecmp(item, "Draw Centered") ? "multiple" : "centered");
        snprintf(r->val, sizeof r->val, "%s", strcasecmp(r->val, "true") ? "true" : "false");
        return;
    }
    /* Les articles qui OUVRENT une fenêtre de la page : Polygon Sides,
     * Brush Shape, les trois Info. Le clic les ouvrait ; « doMenu » les
     * disait absents de HC-Web (audit du 20 décembre). */
    if (article_fenetre(item)) { web_article(item); return; }
    /* UNDO, comme undo: dans HCview.m : le dernier geste de peinture, ou tout
     * ce qu'un script vient de peindre ; un second Undo rétablit. La page
     * tient la copie (gardeUndo et defait, index.html). */
    if (!strcasecmp(item, "Undo")) {
        if (web_image("undo", 0, 0, 0, 0, 0)) sel_active = 0;
        return;
    }
    /* KEEP ET REVERT, comme keepPaint et revertPaint dans HCview.m : Keep
     * prend un instantané de la couche, Revert y revient — autant de fois
     * qu'on veut —, et quitter la carte l'oublie. La page tient l'instantané
     * (Module.hcImage, « keep » et « revert »). */
    if (!strcasecmp(item, "Keep") || !strcasecmp(item, "Revert")) {
        Object *l = couche();
        if (!l) return;
        peint("toile", 0, 0, 0, 0, NULL, NULL);   /* la toile existe, au besoin */
        web_image(strcasecmp(item, "Keep") ? "revert" : "keep", (int)(intptr_t)l, 0, 0, 0, 0);
        return;
    }
    if (transforme(item)) return;
    if (article_objet(item)) return;
    /* Un article d'un menu créé par la pile, que personne n'a pris : rien.
     * Ce n'est pas un manque d'HC-Web. Ce que fait HyperCard d'un article
     * de script sans gestionnaire : NON MESURÉ. */
    for (int i = 0; i < hc_menu_nombre(); i++)
        for (int j = 0; j < hc_menu_nb_articles(i); j++)
            if (hc_menu_article(i, j) && !strcasecmp(hc_menu_article(i, j), item)) return;
    ajoute(&journal, "This menu item is not available in HC-Web yet: ");
    ajoute(&journal, item);
    ajoute(&journal, "\n");
}

/* ---- LA SOURIS ET LA PALETTE : peindre à la main ----
 *
 * La page traduit la souris (ou le doigt) en gestes, les mêmes que ceux des
 * scripts : « drag » d'un point à l'autre — un bout de trait au crayon, la
 * forme entière au lâcher —, « click » et « twice » pour le seau, le texte
 * et les sommets du polygone. « preview » dessine la forme qu'on étire, sur
 * le calque d'aperçu. Rend 1 si une toile vient de naître : la page doit
 * alors refaire la carte pour la poser. */
EMSCRIPTEN_KEEPALIVE
int hc_web_geste(const char *op, int x1, int y1, int x2, int y2, const char *mods)
{
    if (!op || !hc_current_card()) return 0;
    if (!strcmp(op, "drag")) { geste_souris = 1; glisse(x1, y1, x2, y2, mods); geste_souris = 0; }
    else if (!strcmp(op, "click")) clique(x1, y1, mods);
    else if (!strcmp(op, "twice")) double_clique(x1, y1, mods);
    else if (!strcmp(op, "eraseall")) {
        /* Le double-clic sur la gomme : toute la couche, comme eraseAll dans
         * HCview.m — sans doMenu, ce n'est pas un article de menu. */
        sel_active = 0;
        peint("clear", 0, 0, 1 << 15, 1 << 15, NULL, NULL);
    }
    else if (!strcmp(op, "lasso")) {
        /* Un lasso commence (la page trace et retient ses points, comme
         * gLassoPts) : sa couche, et sa toile au besoin. */
        if (!strcmp(val("tool"), "lasso")) peint("lasso", x1, y1, x2, y2, mods, NULL);
    }
    else if (!strcmp(op, "lift")) {
        /* Tirer DANS la sélection la soulève : elle flotte et suit la
         * souris, comme sur Mac ; Option la copie au lieu de la déplacer.
         * La page fait le reste, et la pose au geste suivant. */
        if (sel_active && !strcmp(val("tool"), "select")) {
            sel_active = 0;
            peint("lift", sel_x1, sel_y1, sel_x2, sel_y2, mods, NULL);
        }
    }
    else if (!strcmp(op, "preview")) {
        apercu = 1;
        peint("preview", x1, y1, x2, y2, mods, NULL);
        apercu = 0;
    }
    int r = peint_change;
    peint_change = 0;
    return r;
}

/* Les aplats d'une image RVBA de la page (Flatten Colors) : le calcul de
 * hc_pixels.h, le même que dans l'appli Mac. Le vide n'est pas touché. */
EMSCRIPTEN_KEEPALIVE
void hc_web_aplats(unsigned char *px, int w, int h, int n)
{
    hcp_aplats(px, (long)w * 4, 4, w, h, 0, 0, w - 1, h - 1, NULL, 0, n);
}

/* Un caractère tapé à l'outil texte. */
EMSCRIPTEN_KEEPALIVE
void hc_web_tape(const char *texte) { tape(texte, ""); }

/* La palette : un outil, un réglage (pattern, lineSize, filled, transparent,
 * foreColor, backColor…). Les mêmes portes que « choose » et « set ». */
EMSCRIPTEN_KEEPALIVE
void hc_web_outil(const char *nom) { choisis(nom); }

EMSCRIPTEN_KEEPALIVE
void hc_web_reglage(const char *nom, const char *v) { pose_reglage(nom, v); }

/* Les réglages, pour que la palette montre ce qu'un script a choisi. */
static Tampon reglages_json;
EMSCRIPTEN_KEEPALIVE
const char *hc_web_reglages(void)
{
    Tampon *t = &reglages_json;
    t->n = 0;
    if (t->s) t->s[0] = 0;
    ajoute(t, "{\"tool\":");
    ajoute_json(t, val("tool"));
    ajoutef(t, ",\"pattern\":%d", entier("pattern", 1, 38));
    ajoutef(t, ",\"lineSize\":%d", entier("lineSize", 0, 8));
    ajoutef(t, ",\"filled\":%d", vrai("filled"));
    ajoutef(t, ",\"centered\":%d", vrai("centered"));
    ajoutef(t, ",\"antialiasing\":%d", vrai("antialiasing"));
    ajoutef(t, ",\"polySmooth\":%d", vrai("polySmooth"));
    ajoutef(t, ",\"transparent\":%d", vrai("transparent"));
    ajoutef(t, ",\"polySides\":%d", entier("polySides", 3, 50));
    ajoutef(t, ",\"brush\":%d", entier("brush", 1, 12));
    ajoutef(t, ",\"multiple\":%d", vrai("multiple"));
    ajoutef(t, ",\"grid\":%d", vrai("grid"));
    ajoutef(t, ",\"multiSpace\":%d", entier("multiSpace", 1, 100));
    ajoute(t, ",\"textFont\":");
    ajoute_json(t, val("textFont"));
    ajoutef(t, ",\"textSize\":%d", entier("textSize", 4, 96));
    ajoute(t, ",\"textStyle\":");
    ajoute_json(t, val("textStyle"));
    ajoutef(t, ",\"selection\":%d", sel_active);
    ajoute_rgba(t, "fore", val("foreColor"), 0);
    ajoute_rgba(t, "back", val("backColor"), 1);
    ajoute(t, "}");
    return t->s;
}

/* ---- l'édition, côté page ----
 *
 * La page fait le geste (choisir, tirer, étirer, tracer un objet neuf), et
 * l'hôte le pose dans le noyau. Les clés sont les adresses des objets, que
 * la carte publie (« key ») ; une clé morte ne fait rien. */
static Object *objet_de(int cle)
{
    Object *o = (Object *)(intptr_t)cle;
    return est_objet(o) ? o : NULL;
}

EMSCRIPTEN_KEEPALIVE
void hc_web_objet_choisi(int cle)
{
    Object *o = objet_de(cle);
    objet_choisi = o && (o->type == OBJ_BUTTON || o->type == OBJ_FIELD) ? o : NULL;
}

/* Le rectangle d'un objet tiré ou étiré ; jamais moins de huit pixels de
 * côté, comme sur Mac. */
EMSCRIPTEN_KEEPALIVE
void hc_web_objet_rect(int cle, int x, int y, int w, int h)
{
    Object *o = objet_de(cle);
    if (!o || (o->type != OBJ_BUTTON && o->type != OBJ_FIELD)) return;
    o->x = x; o->y = y;
    o->w = w < 8 ? 8 : w;
    o->h = h < 8 ? 8 : h;
}

/* L'ÉDITEUR DE POLYGONE, comme HCview.m (docs/mesures/polygone.txt) : les
 * sommets d'un bouton polygone en coordonnées de carte, et les gestes sur
 * eux, par les fonctions du noyau. Rapporté par l'utilisatrice le 7
 * décembre : HC-Web créait des polygones sans pouvoir éditer leurs points. */
static Tampon sommets_json;
EMSCRIPTEN_KEEPALIVE
const char *hc_web_sommets(int cle)
{
    Object *o = objet_de(cle);
    sommets_json.n = 0;
    ajoute(&sommets_json, "[");
    if (o && o->type == OBJ_BUTTON && hc_est_polygone(o) && o->npoints > 0) {
        static int xy[2 * HC_SOMMETS_MAX];
        int n = hc_bouton_sommets(o, xy, HC_SOMMETS_MAX);
        for (int i = 0; i < 2 * n; i++) ajoutef(&sommets_json, i ? ",%d" : "%d", xy[i]);
    }
    ajoute(&sommets_json, "]");
    return sommets_json.s;
}
/* op 0 : le sommet sous (x, y), ou un sommet neuf sur le côté sous (x, y),
 *        -1 sinon (mouseDown: de HCview.m) ;
 * op 1 : pose le sommet i en (x, y) ;
 * op 2 : ôte le sommet i, refusé (0) sous le triangle. */
EMSCRIPTEN_KEEPALIVE
int hc_web_sommet(int cle, int op, int i, int x, int y)
{
    Object *o = objet_de(cle);
    if (!o || o->type != OBJ_BUTTON || !hc_est_polygone(o)) return -1;
    int r = -1;
    if (op == 0) {
        r = hc_sommet_proche(o, x, y, 5);
        if (r < 0) {
            int c = hc_cote_proche(o, x, y, 4);
            if (c >= 0) r = hc_sommet_insere(o, c, x, y);
        }
    } else if (op == 1) r = hc_sommet_deplace(o, i, x, y);
    else if (op == 2) r = hc_sommet_ote(o, i);
    a_montrer = 1;
    return r;
}

/* Un objet tracé à la souris : il reçoit newButton ou newField (NON MESURÉ
 * DANS HYPERCARD pour le tracé, comme sur Mac). Rend sa clé. */
EMSCRIPTEN_KEEPALIVE
int hc_web_objet_neuf(int bouton, int x, int y, int w, int h)
{
    if (w < 8 || h < 8) return 0;
    Object *o = part_neuve(bouton, x, y, w, h);
    return est_objet(o) ? (int)(intptr_t)o : 0;
}

/* Retour arrière sur l'objet choisi : le noyau envoie deleteButton ou
 * deleteField, puis le retire. */
EMSCRIPTEN_KEEPALIVE
int hc_web_objet_supprime(int cle)
{
    Object *o = objet_de(cle);
    if (!o || (o->type != OBJ_BUTTON && o->type != OBJ_FIELD)) return 0;
    /* UN POLYGONE NE DISPARAÎT JAMAIS PAR DELETE, voulu par l'utilisatrice
     * (« faudra pas faire disparaître tout le bouton avec la touche
     * Delete ! », HCview.m) : sur Mac, Delete y ôte un sommet. HC-Web n'édite
     * pas encore les sommets : Delete n'y fait rien. */
    if (hc_est_polygone(o)) return 0;
    if (o == objet_choisi) objet_choisi = NULL;
    return hc_delete_part(o);
}

/* LA FICHE INFO, en JSON : ce que montrent les panneaux de HCdialogs.m. */
static Tampon info_json;
static void info_bool(const char *nom, int v)
{
    char b[64];
    snprintf(b, sizeof b, ",\"%s\":%s", nom, v ? "true" : "false");
    ajoute(&info_json, b);
}
/* Une couleur de la fiche, comme les puits de HCdialogs.m : « #rrggbb,a »,
 * l'opacité de 0 à 255, ou "" si rien n'est posé (HC_COUL_POSEE absent). */
static void info_couleur(const char *nom, int c, int a)
{
    char b[80];
    if (!(c & HC_COUL_POSEE)) snprintf(b, sizeof b, ",\"%s\":\"\"", nom);
    else snprintf(b, sizeof b, ",\"%s\":\"#%06x,%d\"", nom, HC_COUL_RVB(c),
                  (a & HC_ALPHA_POSE) ? (a & 0xFF) : 255);
    ajoute(&info_json, b);
}
/* Et l'inverse, pour hc_web_info_pose : "" efface, « #rrggbb,a » pose. */
static void pose_couleur(const char *v, int *c, int *a)
{
    unsigned rvb = 0;
    int al = 255;
    if (!*v || *v != '#' || sscanf(v + 1, "%6x,%d", &rvb, &al) < 1) { *c = 0; *a = 0; return; }
    if (al < 0) al = 0;
    if (al > 255) al = 255;
    *c = HC_COUL_POSEE | (int)(rvb & 0xFFFFFF);
    *a = al < 255 ? (HC_ALPHA_POSE | al) : 0;
}
EMSCRIPTEN_KEEPALIVE
const char *hc_web_info(int cle)
{
    Object *o = objet_de(cle);
    Tampon *t = &info_json;
    t->n = 0;
    if (t->s) t->s[0] = 0;
    if (!o) return "{}";
    static const char *const TYPES[] = { [OBJ_STACK] = "stack", [OBJ_BACKGROUND] = "background",
                                         [OBJ_CARD] = "card", [OBJ_BUTTON] = "button",
                                         [OBJ_FIELD] = "field" };
    ajoute(t, "{\"type\":");
    ajoute_json(t, (unsigned)o->type < sizeof TYPES / sizeof *TYPES && TYPES[o->type] ? TYPES[o->type] : "");
    ajoute(t, ",\"name\":");
    ajoute_json(t, o->name ? o->name : "");
    ajoutef(t, ",\"id\":%d", o->id);
    if (o->type == OBJ_BUTTON || o->type == OBJ_FIELD) {
        ajoute(t, ",\"style\":");
        ajoute_json(t, o->style ? o->style : "");
        ajoutef(t, ",\"number\":%d", hc_part_number(o));
        info_bool("background", hc_owner_is_bg(o));
    }
    if (o->type == OBJ_BUTTON) {
        info_bool("showName", o->showname);
        info_bool("autoHilite", o->autohilite);
        info_bool("enabled", o->enabled);
        info_bool("sharedHilite", o->shared_hilite);
        ajoutef(t, ",\"icon\":%d", o->icon);
        /* Le contenu, les lignes d'un popup : « Contents… » de HCdialogs.m. */
        ajoute(t, ",\"contents\":");
        ajoute_json(t, hc_field_text(o) ? hc_field_text(o) : "");
        /* Le player : son fichier (le contenu), sa barre, sa boucle. */
        ajoute(t, ",\"filename\":");
        ajoute_json(t, o->contents ? o->contents : "");
        info_bool("showController", !o->player_sans_barre);
        info_bool("looping", o->player_boucle);
        info_couleur("backColor", o->backcolor, o->backalpha);
        info_couleur("foreColor", o->forecolor, o->forealpha);
        info_couleur("hiliteColor", o->hilitecolor, o->hilitealpha);
    } else if (o->type == OBJ_FIELD) {
        info_bool("lockText", o->locktext);
        info_bool("dontWrap", o->dont_wrap);
        info_bool("autoTab", o->auto_tab);
        info_bool("fixedLineHeight", o->fixed_lh);
        info_bool("showLines", o->show_lines);
        info_bool("wideMargins", o->wide_margins);
        info_bool("autoSelect", o->auto_select);
        info_bool("multipleLines", o->multiple_lines);
        info_bool("dontSearch", o->dont_search);
        info_bool("sharedText", o->shared_text);
        info_couleur("backColor", o->backcolor, o->backalpha);
        info_couleur("foreColor", o->forecolor, o->forealpha);
    }
    ajoute(t, "}");
    return t->s;
}

/* Une case ou une zone de la fiche, posée comme infoOK: et fldOK: le font
 * (HCdialogs.m) : en direct, sauf ce qui a sa fonction dans le noyau —
 * sharedText, qui déménage le texte, et le polygone neuf. */
EMSCRIPTEN_KEEPALIVE
void hc_web_info_pose(int cle, const char *nom, const char *v)
{
    Object *o = objet_de(cle);
    if (!o || !nom || !v) return;
    int b = !strcasecmp(v, "true");
    if (!strcasecmp(nom, "name")) { free(o->name); o->name = strdup(v); }
    else if (o->type != OBJ_BUTTON && o->type != OBJ_FIELD) return;
    else if (!strcasecmp(nom, "style")) {
        free(o->style); o->style = strdup(v);
        if (o->type == OBJ_BUTTON) hc_polygone_par_defaut(o);
    }
    /* Les couleurs (l'extension de HC, CLAUDE.md) : celles d'un bouton, et
     * le fond et le cadre d'un champ, comme les puits de HCdialogs.m. */
    else if (!strcasecmp(nom, "backColor")) pose_couleur(v, &o->backcolor, &o->backalpha);
    else if (!strcasecmp(nom, "foreColor")) pose_couleur(v, &o->forecolor, &o->forealpha);
    else if (!strcasecmp(nom, "hiliteColor") && o->type == OBJ_BUTTON)
        pose_couleur(v, &o->hilitecolor, &o->hilitealpha);
    else if (o->type == OBJ_BUTTON) {
        if (!strcasecmp(nom, "showName")) o->showname = b;
        else if (!strcasecmp(nom, "autoHilite")) o->autohilite = b;
        else if (!strcasecmp(nom, "enabled")) o->enabled = b;
        else if (!strcasecmp(nom, "sharedHilite")) o->shared_hilite = b;
        else if (!strcasecmp(nom, "icon")) o->icon = atoi(v);
        else if (!strcasecmp(nom, "contents")) hc_set_field_text(o, v);
        else if (!strcasecmp(nom, "filename")) { free(o->contents); o->contents = strdup(v); }
        else if (!strcasecmp(nom, "showController")) o->player_sans_barre = !b;
        else if (!strcasecmp(nom, "looping")) o->player_boucle = b;
    } else {
        if (!strcasecmp(nom, "lockText")) o->locktext = b;
        else if (!strcasecmp(nom, "dontWrap")) o->dont_wrap = b;
        else if (!strcasecmp(nom, "autoTab")) o->auto_tab = b;
        else if (!strcasecmp(nom, "fixedLineHeight")) o->fixed_lh = b;
        else if (!strcasecmp(nom, "showLines")) o->show_lines = b;
        else if (!strcasecmp(nom, "wideMargins")) o->wide_margins = b;
        else if (!strcasecmp(nom, "autoSelect")) { o->auto_select = b; if (b) o->locktext = 1; }
        else if (!strcasecmp(nom, "multipleLines")) o->multiple_lines = b;
        else if (!strcasecmp(nom, "dontSearch")) o->dont_search = b;
        else if (!strcasecmp(nom, "sharedText") && hc_owner_is_bg(o)) hc_set_shared_text(o, b);
    }
    a_montrer = 1;
}

/* LE SCRIPT d'un objet, et l'écriture par l'éditeur : hc_set_script jette
 * l'arbre analysé, qui décrirait sinon l'ancien texte. */
EMSCRIPTEN_KEEPALIVE
const char *hc_web_script(int cle)
{
    Object *o = objet_de(cle);
    const char *s = o ? hc_script_of(o) : NULL;
    return s ? s : "";
}
EMSCRIPTEN_KEEPALIVE
void hc_web_script_pose(int cle, const char *texte)
{
    Object *o = objet_de(cle);
    if (o && texte) hc_set_script(o, texte);
}

/* LA PEINTURE FAITE DANS LA PAGE, rendue au noyau. Elle vit sur les
 * toiles de la page ; sans ceci, Save a Copy enregistrait la pile SANS elle
 * — un carré peint sur une carte neuve n'y était plus à la réouverture,
 * rapporté par l'utilisatrice le 5 décembre. La page la rend avant
 * d'enregistrer, et l'hôte l'encode en HCP1 comme hcp_encode (HCpaint.m) :
 * « HCP1 », largeur et hauteur sur quatre octets gros-boutistes, puis le
 * RVBA PRÉMULTIPLIÉ — celui d'une NSBitmapImageRep — compressé par zlib, le
 * tout en base64. Une toile vide efface la peinture. */
static char *base64(const unsigned char *o, size_t n)
{
    static const char T[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    char *s = malloc((n + 2) / 3 * 4 + 1), *q = s;
    if (!s) return NULL;
    for (size_t i = 0; i < n; i += 3) {
        unsigned v = (unsigned)o[i] << 16 | (i + 1 < n ? (unsigned)o[i + 1] << 8 : 0)
                   | (i + 2 < n ? o[i + 2] : 0);
        *q++ = T[v >> 18 & 63];
        *q++ = T[v >> 12 & 63];
        *q++ = i + 1 < n ? T[v >> 6 & 63] : '=';
        *q++ = i + 2 < n ? T[v & 63] : '=';
    }
    *q = 0;
    return s;
}

EMSCRIPTEN_KEEPALIVE
int hc_web_pose_peinture(int cle, unsigned char *rgba, int w, int h)
{
    Object *o = objet_de(cle);
    if (!o || (o->type != OBJ_CARD && o->type != OBJ_BACKGROUND) || w <= 0 || h <= 0)
        return 0;
    size_t n = (size_t)w * (size_t)h;
    int vide = 1;
    for (size_t i = 0; i < n; i++) {
        unsigned char *p = rgba + 4 * i, a = p[3];
        if (a) vide = 0;
        if (a != 255) {                     /* prémultiplié, comme sur Mac */
            p[0] = (unsigned char)(p[0] * a / 255);
            p[1] = (unsigned char)(p[1] * a / 255);
            p[2] = (unsigned char)(p[2] * a / 255);
        }
    }
    if (vide) return hc_set_paint(o, "");
    uLongf place = compressBound((uLong)(n * 4));
    unsigned char *hcp = malloc((size_t)place + 12);
    if (!hcp) return 0;
    memcpy(hcp, "HCP1", 4);
    unsigned long lw = (unsigned long)w, lh = (unsigned long)h;
    hcp[4] = (unsigned char)(lw >> 24); hcp[5] = (unsigned char)(lw >> 16);
    hcp[6] = (unsigned char)(lw >> 8);  hcp[7] = (unsigned char)lw;
    hcp[8] = (unsigned char)(lh >> 24); hcp[9] = (unsigned char)(lh >> 16);
    hcp[10] = (unsigned char)(lh >> 8); hcp[11] = (unsigned char)lh;
    if (compress2(hcp + 12, &place, rgba, (uLong)(n * 4), 9) != Z_OK) { free(hcp); return 0; }
    char *b64 = base64(hcp, (size_t)place + 12);
    free(hcp);
    if (!b64) return 0;
    int ok = hc_set_paint(o, b64);
    free(b64);
    return ok;
}

/* SAVE A COPY : la pile écrite dans le système de fichiers d'Emscripten, que
 * la page fait télécharger. Une copie : la pile garde son adresse
 * (hc_save_copie). Rend le chemin, ou "" si l'écriture a échoué. */
EMSCRIPTEN_KEEPALIVE
const char *hc_web_enregistre(void)
{
    Object *c = hc_current_card();
    Object *st = c ? c->owner : NULL;
    if (!st) return "";
    static const char chemin[] = "/copie.stack";
    return hc_save_copie(st, chemin) == 0 ? chemin : "";
}

EMSCRIPTEN_KEEPALIVE
void hc_web_menu(const char *item)
{
    if (item && *item && hc_current_card()) hc_do_menu(item);
}

/* Un article d'un menu créé par la pile : le noyau envoie son message, ou
 * « doMenu ». Indices à base 0. */
EMSCRIPTEN_KEEPALIVE
void hc_web_menu_choisi(int i, int j)
{
    if (i >= 0 && i < hc_menu_nombre() && j >= 0 && j < hc_menu_nb_articles(i))
        hc_menu_choisi(i, j);
}

/* Les menus de la pile, en JSON : nom, actif, et leurs articles. */
static Tampon menus_json;
EMSCRIPTEN_KEEPALIVE
const char *hc_web_menus(void)
{
    menus_json.n = 0;
    if (menus_json.s) menus_json.s[0] = 0;
    ajoute(&menus_json, "[");
    for (int i = 0; i < hc_menu_nombre(); i++) {
        if (i) ajoute(&menus_json, ",");
        ajoute(&menus_json, "{\"name\":");
        ajoute_json(&menus_json, hc_menu_nom(i));
        ajoutef(&menus_json, ",\"enabled\":%d,\"items\":[", hc_menu_est_actif(i));
        for (int j = 0; j < hc_menu_nb_articles(i); j++) {
            if (j) ajoute(&menus_json, ",");
            ajoute(&menus_json, "{\"text\":");
            ajoute_json(&menus_json, hc_menu_article(i, j));
            ajoutef(&menus_json, ",\"enabled\":%d", hc_menu_article_actif(i, j));
            ajoutef(&menus_json, ",\"checked\":%d", hc_menu_article_coche(i, j));
            int k = hc_menu_article_touche(i, j);
            char b[8] = { 0 };
            if (k > 32 && k < 127) b[0] = (char)k;
            ajoute(&menus_json, ",\"key\":");
            ajoute_json(&menus_json, b);
            ajoute(&menus_json, "}");
        }
        ajoute(&menus_json, "]}");
    }
    ajoute(&menus_json, "]");
    return menus_json.s;
}

/* ---- ouvrir une pile ---- */

/* Ouvrir une pile sur sa carte : openStack, openBackground, openCard,
 * chacun à la carte — l'ordre d'HyperCard 2.4.1, mesuré par Patrick Bores
 * sous Basilisk II (docs/mesures/ouverture_fermeture.txt), et celui de
 * l'appli Mac depuis #253 —, chacun seulement si la carte courante est
 * encore à cette pile : un gestionnaire peut être allé ailleurs. */
static Object *pile;
static void ouvre_sur(Object *premiere)
{
    Object *st = premiere->owner;
    hc_set_current_card(premiere);
    hc_send(premiere, "openStack");
    static const char *const SUITE[] = { "openBackground", "openCard" };
    for (int i = 0; i < 2; i++) {
        Object *c = hc_current_card();
        if (!c || c->owner != st) break;
        hc_send(c, SUITE[i]);
    }
}

/* UNE PILE QUI JOUE EN S'OUVRANT, ouverte par son adresse, était muette :
 * « openstack n'est pas évalué dans ce cas », rapporté par l'utilisatrice le
 * 24 décembre sur ?stack=demo.stack, dont l'openStack joue la Cinquième. Il
 * l'était, mais un navigateur refuse le son, les films et la voix tant que
 * le visiteur n'a rien touché ; depuis la Home, son clic suffisait. La page
 * demande donc ce clic (hcInvite), et seulement pour ces piles-là : celles
 * dont openStack, openBackground ou openCard dit play, speak ou start. */
EM_ASYNC_JS(void, web_invite, (const char *nom), {
    if (Module.hcInvite) await Module.hcInvite(UTF8ToString(nom));
});

static int mot_a(const char *l, const char *mot)
{
    size_t n = strlen(mot);
    return !strncasecmp(l, mot, n) && (l[n] == ' ' || l[n] == '\t' || l[n] == '"');
}

static int joue_en_ouvrant(const Object *o)
{
    int dedans = 0;
    for (const char *l = o && o->script ? o->script : ""; *l;) {
        while (*l == ' ' || *l == '\t') l++;
        if (!strncasecmp(l, "on openStack", 12) || !strncasecmp(l, "on openCard", 11) ||
            !strncasecmp(l, "on openBackground", 17)) dedans = 1;
        else if (!strncasecmp(l, "end open", 8)) dedans = 0;
        else if (dedans && (mot_a(l, "play") || mot_a(l, "speak") || mot_a(l, "start"))) return 1;
        l += strcspn(l, "\n");
        if (*l) l++;
    }
    return 0;
}

static int icone_par_texte(const char *s);   /* plus bas, avec les icônes */
static int icone_d_origine(int id);

EMSCRIPTEN_KEEPALIVE
int hc_web_ouvre(const char *fichier)
{
    static HcHost h;
    static int pret = 0;
    if (!pret) {
        h.line = ligne;
        h.ask = demande;
        h.ask_file = demande_fichier;
        h.answer_file = repond_fichier;
        h.answer = repond;
        h.play_sound = joue;
        h.play_notes = joue_notes;
        h.play_wave = joue_onde;
        h.edite_script = edite;
        h.player = player;
        h.flash_screen = flash;
        h.beep = bip;
        h.visual_effect = visuel;
        h.fenetre = fenetre;
        hc_set_icon_resolver(icone_par_texte);
        hc_set_icon_builtin_check(icone_d_origine);
        h.stop_sound = web_son_stop;
        h.parle = parle;
        h.idle = souffle;
        h.global_get = monde;
        h.global_set = global_pose;
        h.choose_tool = choisis;
        h.drag = glisse;
        h.click_at = clique;
        h.click_twice_at = double_clique;
        h.type_text = tape;
        h.object_gone = disparu;
        h.open_stack = ouvre_pile;
        /* « start using » : la pile chargée SANS être montrée (charge ne
         * change pas de carte), comme le load_stack de Cocoa. Le crochet
         * manquait : « start using » d'une pile pas encore ouverte disait
         * « using: no such stack » (rapporté par l'utilisatrice le 16
         * décembre). */
        h.load_stack = ouvre_pile;
        h.do_menu = article_hote;
        h.style_menu = style_peinture;
        h.field_changed = champ_change;
        h.xw_ouvre = xw_ouvre;
        h.xw_ferme = xw_ferme;
        h.xw_image = xw_image;
        h.xw_fenetre = xw_fenetre;
        h.pal_montre = pal_montre;
        h.pal_redessine = pal_redessine;
        h.pal_ferme = pal_ferme;
        h.bulles = bulles;
        h.peinture = peinture_couche;
        h.bulle = bulle;
        h.selection_changed = selection_change;
        h.menus_changed = menus_change;
        hc_set_host(&h);
        hc_graine_hasard(web_graine());
        pret = 1;
    }
    pile = charge(fichier);
    if (!pile) return 0;
    Object *premiere = NULL;
    for (int i = 0; i < pile->nparts; i++)
        if (pile->parts[i]->type == OBJ_CARD) { premiere = pile->parts[i]; break; }
    if (!premiere) return 0;
    if (joue_en_ouvrant(pile) || joue_en_ouvrant(premiere->bg) || joue_en_ouvrant(premiere))
        web_invite(pile->name ? pile->name : "");
    ouvre_sur(premiere);
    return 1;
}

/* NEW STACK, comme newStack: dans AppDelegate.m : une pile neuve du nom
 * donné (« Untitled » à défaut), à la taille choisie (0 : celle du noyau,
 * 512 × 342), un fond et une carte, ouverte, puis le message newStack. La pile d'avant reste chargée dans la page : « go »
 * y ramène. */
EMSCRIPTEN_KEEPALIVE
int hc_web_nouvelle(const char *nom, int l, int h)
{
    while (nom && *nom == ' ') nom++;
    Object *st = hc_new_stack(nom && *nom ? nom : "Untitled");
    if (!st) return 0;
    if (l >= 64 && h >= 64 && l <= 4096 && h <= 4096) { st->w = l; st->h = h; }
    Object *bg = hc_new_background(st, "");
    Object *c = bg ? hc_new_card(st, bg, "") : NULL;
    if (!c) { hc_free(st); return 0; }
    hc_register_stack(st);
    pile = st;
    ouvre_sur(c);
    if (hc_object_is_live(st)) hc_send(st, "newStack");
    return 1;
}

/* (ouvre_sur est plus haut.) */
/* Une ligne de la boîte de message : « go home », « put 1+1 ». */
EMSCRIPTEN_KEEPALIVE
int hc_web_do(const char *l)
{
    if (!l || !*l || !hc_current_card()) return 0;
    hc_do(l);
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

/* L'icône d'un bouton, prise dans la table de SA pile (hc_icons.c) : en
 * noir et blanc, les 128 octets en hexadécimal ; en couleur, la palette et
 * un index par pixel (0 transparent). La page en fait une image, et la garde
 * sous sa clé. */
static Object *pile_de(Object *o)
{
    while (o && o->type != OBJ_STACK) o = o->owner;
    return o;
}
/* Les icônes d'HyperCard, découpées de HC/HCicons.m par construit.sh
 * (icones_hc.c, jamais commité). Le même type que HCicons.h, sans Cocoa. */
typedef struct { int id; const char *name; unsigned char bits[128]; void *couleur; } HCIcon;
extern const HCIcon HCICONS[];
extern const int NUM_HCICONS;

/* UN NOM D'ICÔNE, comme hcicon_id_for_text (HCicons.m) : « set the icon of
 * me to "Grow Box" » doit marcher comme par numéro. Le noyau le demande par
 * hc_set_icon_resolver, que HC-Web ne posait pas : il se rabattait sur atoi,
 * les numéros marchaient, les noms non — le bouton grow de Graph Maker
 * perdait son icône après un glisser (rapporté par l'utilisatrice le 17
 * décembre). Un nombre ; sinon la pile courante, puis HyperCard ; casse et
 * espaces de bord ignorés. */
static int icone_meme_nom(const char *a, const char *b)
{
    if (!a || !b) return 0;
    while (*a == ' ' || *a == '\t') a++;
    while (*b == ' ' || *b == '\t') b++;
    const char *ea = a + strlen(a), *eb = b + strlen(b);
    while (ea > a && (ea[-1] == ' ' || ea[-1] == '\t')) ea--;
    while (eb > b && (eb[-1] == ' ' || eb[-1] == '\t')) eb--;
    if (ea - a != eb - b) return 0;
    for (; a < ea; a++, b++)
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
    return 1;
}
static int icone_par_texte(const char *s)
{
    if (!s) return 0;
    while (*s == ' ' || *s == '\t') s++;
    if (!*s) return 0;
    if (*s == '-' || (*s >= '0' && *s <= '9')) {
        char *fin = NULL;
        long v = strtol(s, &fin, 10);
        while (fin && (*fin == ' ' || *fin == '\t')) fin++;
        if (fin && !*fin) return (int)v;
    }
    Object *c = hc_current_card(), *st = c ? c->owner : NULL;
    while (st && st->type != OBJ_STACK) st = st->owner;
    if (st) {
        int n = hc_icon_count(st);
        for (int i = 0; i < n; i++) {
            struct StackIcon *ic = hc_icon_at(st, i);
            if (ic && icone_meme_nom(ic->name, s)) return ic->id;
        }
    }
    for (int i = 0; i < NUM_HCICONS; i++)
        if (icone_meme_nom(HCICONS[i].name, s)) return HCICONS[i].id;
    return 0;
}
/* Et le numéro pris par une icône d'origine, comme hcicon_builtin_has. */
static int icone_d_origine(int id)
{
    for (int i = 0; i < NUM_HCICONS; i++)
        if (HCICONS[i].id == id) return 1;
    return 0;
}

/* LA PILE D'ABORD, puis HyperCard : l'ordre de hcicon_find (HCicons.m), qui
 * permet à une pile de redessiner une icône d'origine sous le même numéro.
 * Sans la seconde table, les boutons des piles d'époque — les flèches
 * précédent et suivant, la maison — restaient vides. */
/* Le dessin d'une icône, en JSON : "bits" (les 128 octets du noir et
 * blanc, en hexadécimal), et s'il y a de la couleur "pal" et "px" (un index
 * par pixel, 0 transparent). Commun aux boutons et au catalogue de
 * l'éditeur d'icônes. */
static void ajoute_dessin(Tampon *t, const unsigned char *bits, struct HcIconCouleur *c)
{
    static const char HEX[] = "0123456789abcdef";
    char b[24];
    ajoute(t, ",\"bits\":\"");
    for (int i = 0; i < HC_ICON_BYTES; i++) {
        b[0] = HEX[bits[i] >> 4]; b[1] = HEX[bits[i] & 15];
        ajoute_n(t, b, 2);
    }
    ajoute(t, "\"");
    if (!c) return;
    ajoute(t, ",\"pal\":[");
    for (int i = 0; i < c->ncouleurs && i < HC_ICON_COULEURS_MAX; i++) {
        snprintf(b, sizeof b, "%s[%d,%d,%d]", i ? "," : "", c->palette[i][0],
                 c->palette[i][1], c->palette[i][2]);
        ajoute(t, b);
    }
    ajoute(t, "],\"px\":\"");
    for (int i = 0; i < HC_ICON_PIXELS; i++) {
        b[0] = HEX[c->pixels[i] >> 4]; b[1] = HEX[c->pixels[i] & 15];
        ajoute_n(t, b, 2);
    }
    ajoute(t, "\"");
}

/* LA RÉVISION DES ICÔNES DE LA PILE, dans la clé que la page garde en
 * cache : sans elle, une icône redessinée dans l'éditeur gardait son
 * ancienne image sur les boutons, la clé (pile, numéro) n'ayant pas changé. */
static int icones_rev = 0;

static void ajoute_icone(Tampon *t, Object *o)
{
    Object *st = pile_de(o);
    struct StackIcon *ic = hc_icon_get(st, o->icon);
    if (!ic) {
        for (int i = 0; i < NUM_HCICONS; i++) {
            if (HCICONS[i].id != o->icon) continue;
            ajoutef(t, ",\"icon\":{\"key\":\"hc:%d\"", o->icon);
            ajoute_dessin(t, HCICONS[i].bits, NULL);
            ajoute(t, "}");
            return;
        }
        /* Numérotée, mais introuvable : une pile d'Apple sans sa ressource.
         * La page doit le savoir, un bouton À ICÔNE ne s'allume pas pareil. */
        ajoute(t, ",\"iconeAbsente\":1");
        return;
    }
    char cle[64];
    snprintf(cle, sizeof cle, ",\"icon\":{\"key\":\"%d:%d:%d\"", (int)(intptr_t)st, o->icon, icones_rev);
    ajoute(t, cle);
    ajoute_dessin(t, ic->bits, hc_icon_couleur(ic));
    ajoute(t, "}");
}

/* ===== L'ÉDITEUR D'ICÔNES, comme le panneau Icons de l'appli Mac =====
 * (infoIcon:, HCdialogs.m ; Hciconedit.m). La page tient la copie de
 * travail et dessine les gros bits ; ici, le catalogue et l'écriture dans
 * la pile. Rapporté manquant par l'utilisatrice le 12 décembre : HC-Web
 * n'avait qu'un numéro à taper. */
static const HCIcon *icone_hc(int id)
{
    for (int i = 0; i < NUM_HCICONS; i++)
        if (HCICONS[i].id == id) return &HCICONS[i];
    return NULL;
}

/* Le catalogue, dans l'ordre de hcicon_find : celles de la pile d'abord,
 * puis celles d'HyperCard qu'elle ne redessine pas. */
static Tampon icones_json;
EMSCRIPTEN_KEEPALIVE
const char *hc_web_icones(void)
{
    Tampon *t = &icones_json;
    t->n = 0;
    if (t->s) t->s[0] = 0;
    Object *st = pile_courante();
    ajoute(t, "[");
    int premier = 1;
    for (int i = 0; st && i < hc_icon_count(st); i++) {
        struct StackIcon *ic = hc_icon_at(st, i);
        if (!ic) continue;
        if (!premier) ajoute(t, ",");
        ajoutef(t, "{\"id\":%d,\"pile\":1,\"name\":", ic->id);
        ajoute_json(t, ic->name ? ic->name : "");
        ajoute_dessin(t, ic->bits, hc_icon_couleur(ic));
        ajoute(t, "}");
        premier = 0;
    }
    for (int i = 0; i < NUM_HCICONS; i++) {
        if (st && hc_icon_get(st, HCICONS[i].id)) continue;
        if (!premier) ajoute(t, ",");
        ajoutef(t, "{\"id\":%d,\"pile\":0,\"name\":", HCICONS[i].id);
        ajoute_json(t, HCICONS[i].name ? HCICONS[i].name : "");
        ajoute_dessin(t, HCICONS[i].bits, NULL);
        ajoute(t, "}");
        premier = 0;
    }
    ajoute(t, "]");
    return t->s;
}

static int hexa(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

/* n octets lus en hexadécimal ; 0 si la chaîne est trop courte ou fausse. */
static int lis_hexa(const char *s, unsigned char *dst, int n)
{
    if (!s || (int)strlen(s) < 2 * n) return 0;
    for (int i = 0; i < n; i++) {
        int h = hexa(s[2 * i]), l = hexa(s[2 * i + 1]);
        if (h < 0 || l < 0) return 0;
        dst[i] = (unsigned char)(h << 4 | l);
    }
    return 1;
}

/* Pose une icône dans la pile, sous ce numéro : une icône d'HyperCard s'y
 * recopie (hcicon_edit_editable), et masque alors l'originale dans cette
 * pile seulement. `pal` : les couleurs en hexadécimal, six chiffres
 * chacune, l'index 0 compris ; vide, l'icône est en noir et blanc et `bits`
 * fait foi. Sinon `px` fait foi et la silhouette s'en redérive. Rend 1 si
 * c'est posé. */
EMSCRIPTEN_KEEPALIVE
int hc_web_icone_pose(int id, const char *nom, const char *bits, const char *pal, const char *px)
{
    Object *st = pile_courante();
    if (!st || id <= 0) return 0;
    unsigned char b[HC_ICON_BYTES];
    if (!lis_hexa(bits, b, HC_ICON_BYTES)) return 0;
    int ncoul = pal ? (int)strlen(pal) / 6 : 0;
    if (ncoul > HC_ICON_COULEURS_MAX) ncoul = HC_ICON_COULEURS_MAX;
    unsigned char pixels[HC_ICON_PIXELS];
    if (ncoul && !lis_hexa(px, pixels, HC_ICON_PIXELS)) return 0;

    struct StackIcon *ic = hc_icon_get(st, id);
    if (!ic) {
        const HCIcon *h = icone_hc(id);
        ic = hc_icon_add(st, id, nom && *nom ? nom : h ? h->name : "");
        if (!ic) return 0;
    } else if (nom && strcmp(nom, ic->name ? ic->name : "")) {
        ic = hc_icon_add(st, id, nom);          /* même numéro : le nom change */
        if (!ic) return 0;
    }
    if (!ncoul) {
        hc_icon_couleur_ote(ic);
        memcpy(ic->bits, b, HC_ICON_BYTES);
    } else {
        struct HcIconCouleur *c = hc_icon_couleur_cree(ic);
        if (!c) return 0;
        c->ncouleurs = ncoul;
        for (int i = 0; i < ncoul; i++) {
            unsigned char rvb[3];
            if (!lis_hexa(pal + 6 * i, rvb, 3)) memset(rvb, 0, 3);
            memcpy(c->palette[i], rvb, 3);
        }
        for (int i = 0; i < HC_ICON_PIXELS; i++)
            c->pixels[i] = pixels[i] < ncoul ? pixels[i] : 0;
        hc_icon_silhouette(ic);
    }
    icones_rev++;
    return 1;
}

/* Le premier numéro libre dans les deux tables, à partir de 1000, comme
 * hcicon_edit_free_id. */
EMSCRIPTEN_KEEPALIVE
int hc_web_icone_libre(void)
{
    Object *st = pile_courante();
    for (int id = 1000; id < 100000; id++)
        if (!(st && hc_icon_get(st, id)) && !icone_hc(id)) return id;
    return 0;
}

/* Les boutons de la pile qui portent cette icône (hcicon_edit_users). */
EMSCRIPTEN_KEEPALIVE
int hc_web_icone_usages(int id)
{
    Object *st = pile_courante();
    if (!st || id == 0) return 0;
    int n = 0;
    for (int i = 0; i < st->nparts; i++) {
        Object *couche = st->parts[i];
        for (int j = 0; j < couche->nparts; j++)
            if (couche->parts[j]->type == OBJ_BUTTON && couche->parts[j]->icon == id) n++;
    }
    return n;
}

/* On ne supprime que celles de la pile ; une icône d'HyperCard redessinée
 * retrouve alors son dessin d'origine. */
EMSCRIPTEN_KEEPALIVE
void hc_web_icone_ote(int id)
{
    Object *st = pile_courante();
    if (!st || !hc_icon_get(st, id)) return;
    hc_icon_remove(st, id);
    icones_rev++;
}

/* Coller une image : `rvba`, 32×32×4 octets mis à l'échelle par la page ;
 * la palette se construit dans le noyau (hc_icon_colle_rvba). L'icône doit
 * déjà être dans la pile : la page la pose d'abord. Rend le nombre de
 * couleurs, 0 en cas d'échec. */
EMSCRIPTEN_KEEPALIVE
int hc_web_icone_colle(int id, const unsigned char *rvba)
{
    Object *st = pile_courante();
    struct StackIcon *ic = st ? hc_icon_get(st, id) : NULL;
    if (!ic || !rvba) return 0;
    int n = hc_icon_colle_rvba(ic, rvba);
    icones_rev++;
    return n;
}

static int contient_mot(const char *texte, const char *mot)
{
    size_t n = strlen(mot);
    for (; *texte; texte++) if (!strncasecmp(texte, mot, n)) return 1;
    return 0;
}

static void ajoute_part(Tampon *t, Object *o, int du_fond, int *premier)
{
    if (!*premier) ajoute(t, ",");
    *premier = 0;
    ajoute(t, "{\"type\":");
    ajoute(t, o->type == OBJ_BUTTON ? "\"button\"" : "\"field\"");
    ajoutef(t, ",\"id\":%d", o->id);
    ajoutef(t, ",\"key\":%d", (int)(intptr_t)o);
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
    /* Son script veut l'appui lui-même : au doigt, la page le lui donne dès
     * que l'écran est touché (index.html, « LE DOIGT QUI TIENT »). */
    if (o->type == OBJ_BUTTON && o->script &&
        (contient_mot(o->script, "mouseDown") || contient_mot(o->script, "mouseStillDown")))
        ajoute(t, ",\"tenu\":1");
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
        /* La taille qu'avait le bouton quand on a posé ses sommets : ils
         * s'étirent avec lui (hc_bouton_sommets). Sans elle, la page les
         * plaçait en proportion de la taille ACTUELLE, et un polygone
         * étiré ne tombait plus sous ses poignées (vu par l'utilisatrice
         * le 8 décembre). */
        ajoutef(t, ",\"pointsw\":%d", o->pointsw);
        ajoutef(t, ",\"pointsh\":%d", o->pointsh);
    }
    if (o->type == OBJ_BUTTON && o->icon) ajoute_icone(t, o);
    if (o->type == OBJ_BUTTON && o->style && !strcmp(o->style, "popup")) {
        /* Le popup : ses articles (une ligne chacun) et celui qui est
         * choisi, comme HCview.m les lit pour dessiner et ouvrir le menu. */
        ajoute(t, ",\"contents\":");
        ajoute_json(t, o->contents ? o->contents : "");
        ajoutef(t, ",\"selectedLine\":%d", o->selectedline);
    }
    /* LE PLAYER (la neuvième pièce) : son fichier, sa barre, sa boucle. La
     * page en fait une balise <video>, gardée d'un redessin à l'autre. */
    /* LE SLIDER : sa rainure et sa tirette, calculées par le noyau. */
    if (hc_est_slider(o)) {
        int r[4], ti[4];
        hc_slider_dessin(o, r, ti);
        if (hc_est_rotator(o)) {
            double g[5];
            char rond[120];
            hc_rotator_dessin(o, g);
            snprintf(rond, sizeof rond, ",\"rond\":[%.2f,%.2f,%.2f,%.2f,%.2f]", g[0], g[1], g[2], g[3], g[4]);
            ajoute(t, rond);
        }
        ajoutef(t, ",\"debout\":%d", hc_slider_debout(o));
        ajoutef(t, ",\"eteint\":%d", !o->enabled);
        char b[160];
        snprintf(b, sizeof b, ",\"rainure\":[%d,%d,%d,%d],\"tirette\":[%d,%d,%d,%d]",
                 r[0], r[1], r[2], r[3], ti[0], ti[1], ti[2], ti[3]);
        ajoute(t, b);
    }
    if (hc_est_player(o)) {
        ajoute(t, ",\"filename\":");
        ajoute_json(t, o->contents ? o->contents : "");
        ajoutef(t, ",\"controls\":%d", !o->player_sans_barre);
        ajoutef(t, ",\"loop\":%d", o->player_boucle);
    }
    if (o->type == OBJ_FIELD) {
        ajoute(t, ",\"text\":");
        ajoute_json(t, hc_field_text(o));
        /* L'interligne de « the textHeight » (hc_text_height : la même
         * définition pour le script et pour le dessin), le défilement d'un
         * champ scrolling, et la sélection. Le menu de
         * demo.stack calcule la ligne cliquée sur les trois — vu DANS
         * HC-WEB par l'utilisatrice le 4 décembre : rien ne s'allumait. */
        ajoutef(t, ",\"lineHeight\":%d", hc_text_height(o));
        ajoutef(t, ",\"fixedLineHeight\":%d", o->fixed_lh ? 1 : 0);
        ajoutef(t, ",\"showLines\":%d", o->show_lines ? 1 : 0);
        ajoutef(t, ",\"scroll\":%d", o->scroll);
        Object *sf = NULL;
        int sd = 0, sl = 0;
        if (hc_get_selection(&sf, &sd, &sl) && sf == o) {
            /* Le noyau la range en OCTETS — selection_text, et HCtext.m qui
             * convertit avant de dessiner —, malgré le commentaire de
             * hc_core.h qui dit « en caractères ». La page compte en
             * caractères : sans conversion, chaque « é » avant la sélection
             * la décalait d'un cran (vu sur le menu de demo.stack). */
            const char *tx = hc_field_text(o);
            int n = (int)strlen(tx);
            if (sd > n) sd = n;
            if (sd + sl > n) sl = n - sd;
            int c0 = hct_utf8_compte_prefixe(tx, sd);
            int c1 = hct_utf8_compte_prefixe(tx, sd + sl);
            ajoutef(t, ",\"sel\":[%d", c0);
            ajoutef(t, ",%d]", c1 - c0);
        }
        /* LES PLAGES DE STYLE, comme field_attr_string_construit dans
         * HCtext.m : début et longueur — en OCTETS dans le noyau, en
         * caractères pour la page —, style, corps, police, et la couleur
         * (-1 : celle du champ). Les sentinelles du style, du corps et de la
         * police sont déjà résolues par le noyau. */
        int nr = hc_run_count(o);
        if (nr > 0) {
            const char *tx = hc_field_text(o);
            int n = (int)strlen(tx);
            ajoute(t, ",\"runs\":[");
            int premier = 1;
            for (int i = 0; i < nr; i++) {
                int a = 0, l = 0, st = 0, sz = 0, co = HC_COLOR_INHERIT;
                const char *fn = NULL;
                if (!hc_run_attrs_color(o, i, &a, &l, &st, &sz, &fn, &co) || l <= 0) continue;
                if (a >= n) continue;
                if (a + l > n) l = n - a;
                int c0 = hct_utf8_compte_prefixe(tx, a);
                int c1 = hct_utf8_compte_prefixe(tx, a + l);
                if (c1 <= c0) continue;
                char b[96];
                snprintf(b, sizeof b, "%s[%d,%d,%d,%d,", premier ? "" : ",", c0, c1 - c0, st, sz);
                ajoute(t, b);
                ajoute_json(t, fn ? fn : "");
                ajoutef(t, ",%d]", co == HC_COLOR_INHERIT ? -1 : co);
                premier = 0;
            }
            ajoute(t, "]");
        }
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
    if (pile_de_l_onde && st != pile_de_l_onde) { pile_de_l_onde = NULL; web_onde_stop(); }
    Object *bg = c->bg;
    ajoutef(&carte_json, "{\"width\":%d", st && st->w > 0 ? st->w : 512);
    ajoutef(&carte_json, ",\"height\":%d", st && st->h > 0 ? st->h : 342);
    ajoute(&carte_json, ",\"stack\":");
    ajoute_json(&carte_json, st ? st->name : "");
    ajoute(&carte_json, ",\"card\":");
    ajoute_json(&carte_json, c->name);
    ajoutef(&carte_json, ",\"bgKey\":%d", (int)(intptr_t)bg);
    ajoutef(&carte_json, ",\"cardKey\":%d", (int)(intptr_t)c);
    ajoutef(&carte_json, ",\"stackKey\":%d", (int)(intptr_t)st);
    if (champ_edite && hc_object_is_live(champ_edite)) {
        ajoutef(&carte_json, ",\"editing\":%d", (int)(intptr_t)champ_edite);
        if (edit_sel_debut >= 0) {
            ajoutef(&carte_json, ",\"editSel\":[%d", edit_sel_debut);
            ajoutef(&carte_json, ",%d]", edit_sel_long);
        }
    }
    if (est_objet(objet_choisi) && (!strcmp(val("tool"), "button") || !strcmp(val("tool"), "field")))
        ajoutef(&carte_json, ",\"edit\":%d", (int)(intptr_t)objet_choisi);
    ajoutef(&carte_json, ",\"menus\":%d", version_menus);
    if (vrai("editBkgnd") && bg) ajoute(&carte_json, ",\"editBkgnd\":1");
    ajoute_peinture(&carte_json, "bgPaint", bg);
    ajoute_peinture(&carte_json, "cardPaint", c);
    ajoute(&carte_json, ",\"parts\":[");
    int premier = 1;
    if (bg)
        for (int i = 0; i < bg->nparts; i++)
            ajoute_part(&carte_json, bg->parts[i], 1, &premier);
    if (couche_carte_visible())
        for (int i = 0; i < c->nparts; i++)
            ajoute_part(&carte_json, c->parts[i], 0, &premier);
    ajoute(&carte_json, "]}");
    free(derniere_carte);                       /* voir montre_si_change */
    derniere_carte = carte_json.s ? strdup(carte_json.s) : NULL;
    return carte_json.s ? carte_json.s : "{}";
}

/* ---- un clic ---- */
/* Un polygone ne se clique que dans sa FORME, comme part_at_layer à
 * l'outil Browse dans HCview.m : rapporté par l'utilisatrice le 8 décembre,
 * HC-Web prenait le rectangle englobant, et un clic à côté de la forme
 * allumait le bouton. À l'outil Bouton, la page choisit elle-même par le
 * rectangle, comme l'appli Mac, pour qu'une forme mince s'attrape. */
static int dedans(Object *o, int x, int y)
{
    if (!(o->visible && x >= o->x && x < o->x + o->w && y >= o->y && y < o->y + o->h))
        return 0;
    if (o->type == OBJ_BUTTON && hc_est_polygone(o) && !hc_dans_forme(o, x, y)) return 0;
    return 1;
}

/* ---- LA SAISIE DANS UN CHAMP ----
 *
 * Comme beginFieldEdit: et endFieldEdit dans HCview.m. Un clic à l'outil
 * browse sur un champ déverrouillé n'envoie pas mouseDown : il ouvre
 * l'édition, et le champ reçoit openField. Pendant la frappe, c'est la page
 * qui tient le texte et ses styles — comme la NSTextView sur Mac — ; à la
 * fermeture, elle les rend, l'hôte les pose dans le noyau (texte, puis
 * plages), et le champ reçoit closeField si le texte a changé depuis
 * l'ouverture, exitField sinon. */
static char *texte_ouverture;

static void ouvre_edition(Object *f)
{
    champ_edite = f;
    free(texte_ouverture);
    texte_ouverture = strdup(hc_field_text(f));
    a_montrer = 1;
    /* openField en dernier, l'éditeur en place (HCview.m). */
    hc_send(f, "openField");
}

static void clic_web(int x, int y, int depuis_script)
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
    clic_x = x;
    clic_y = y;
    /* « click at » d'un script : comme l'appli Mac, la part seule reçoit le
     * clic, pas la carte nue (cocoa_click_at). */
    if (!cible) { if (depuis_script) return; cible = c; }
    /* Un clic de la souris sur un popup ouvre son menu, et c'est la page
     * qui le fait (hc_web_popup) : comme HCview.m, ni mouseDown ni mouseUp
     * avant qu'on ait choisi. */
    if (!depuis_script && cible->type == OBJ_BUTTON && cible->style
        && !strcmp(cible->style, "popup")) return;
    if (!depuis_script && cible->type == OBJ_FIELD && !cible->locktext
        && !strcmp(val("tool"), "browse")) {
        edit_sel_debut = -1;
        ouvre_edition(cible);
        return;
    }
    hc_send(cible, "mouseDown");
    /* mouseDown a pu supprimer la part (« delete me ») : on ne lui envoie
     * mouseUp que si elle vit encore. */
    if (hc_object_is_live(cible)) hc_send(cible, "mouseUp");
    /* LA FIN DU CLIC, comme mouseUp: dans HCview.m : la case bascule, le
     * bouton radio s'allume et éteint sa famille, un bouton autoHilite
     * s'éteint — la règle est dans le noyau. À la souris seulement : le
     * « click at » d'un script ne la fait pas sur Mac (cocoa_click_at). Elle
     * manquait : cases et boutons radio ne répondaient pas au clic. */
    if (!depuis_script) hc_fin_de_clic(cible, c);
}

EMSCRIPTEN_KEEPALIVE
void hc_web_clic(int x, int y) { clic_web(x, y, 0); }

/* ---- L'APPUI ET LE RELÂCHEMENT, séparés, comme mouseDown: et mouseUp:
 * dans HCview.m ----
 *
 * L'appui envoie mouseDown, et allume un bouton autoHilite (ni case ni
 * bouton radio) ; tant que le bouton de la souris reste enfoncé,
 * mouseStillDown part au rythme de l'idle ; au relâchement, mouseUp part
 * si l'on est encore sur l'objet pressé, puis hc_fin_de_clic éteint le
 * bouton, fait basculer la case, allume le radio. Le clic d'un seul tenant
 * (hc_web_clic) envoyait mouseDown et mouseUp à l'appui : un bouton
 * autoHilite ne s'allumait jamais, et mouseStillDown ne partait pas —
 * rapporté par l'utilisatrice le 5 décembre. L'objet pressé est déclaré
 * plus haut, avec le survolé. */

static Object *objet_sous(Object *c, int x, int y)
{
    if (couche_carte_visible())
        for (int i = c->nparts - 1; i >= 0; i--)
            if (dedans(c->parts[i], x, y)) return c->parts[i];
    if (c->bg)
        for (int i = c->bg->nparts - 1; i >= 0; i--)
            if (dedans(c->bg->parts[i], x, y)) return c->bg->parts[i];
    return NULL;
}

static int est_style(const Object *o, const char *a, const char *b)
{
    return o->style && (!strcasecmp(o->style, a) || (b && !strcasecmp(o->style, b)));
}

EMSCRIPTEN_KEEPALIVE
void hc_web_appui(int x, int y)
{
    Object *c = hc_current_card();
    presse = presse_carte = NULL;
    if (!c) return;
    Object *cible = objet_sous(c, x, y);
    clic_x = x;
    clic_y = y;
    if (!cible) cible = c;
    /* Le popup s'ouvre dans la page ; le champ déverrouillé s'édite. */
    if (cible->type == OBJ_BUTTON && est_style(cible, "popup", NULL)) return;
    if (cible->type == OBJ_FIELD && !cible->locktext && !strcmp(val("tool"), "browse")) {
        edit_sel_debut = -1;
        ouvre_edition(cible);
        return;
    }
    /* Un champ verrouillé en autoSelect choisit la ligne cliquée, avant
     * mouseDown, comme mouseDown: dans HCview.m. */
    if (cible->type == OBJ_FIELD && cible->locktext && cible->auto_select && cible == clic_champ) {
        const char *tx; int o;
        if (clic_dans_champ(&tx, &o)) {
            int deb = o;
            while (deb > 0 && tx[deb - 1] != '\n') deb--;
            int fin = o;
            while (tx[fin] && tx[fin] != '\n') fin++;
            hc_set_selection(cible, deb, fin - deb);
            a_montrer = 1;
        }
    }
    presse = cible;
    presse_carte = c;
    if (cible->type == OBJ_BUTTON && cible->autohilite
        && !est_style(cible, "checkBox", NULL) && !est_style(cible, "radioButton", NULL))
        hc_set_hilite(cible, c, 1);
    hc_send(cible, "mouseDown");
    /* Un slider se prend à l'appui, et se tire ensuite (hc_web_tire). */
    if (presse == cible && hc_object_is_live(cible) && hc_est_slider(cible) &&
        hc_slider_geste(cible, x, y, 1)) a_montrer = 1;
}

/* LE SLIDER QU'ON TIRE (hc_core.h, hc_slider_geste) : la page n'appelle que
 * pendant que le bouton de la souris est tenu, le dernier point seulement.
 * Rend 1 si l'objet pressé est un slider : elle continue alors. */
EMSCRIPTEN_KEEPALIVE
int hc_web_tire(int x, int y)
{
    if (!presse || !hc_object_is_live(presse) || !hc_est_slider(presse)) return 0;
    clic_x = x;
    clic_y = y;
    if (hc_slider_geste(presse, x, y, 0)) a_montrer = 1;
    return 1;
}

EMSCRIPTEN_KEEPALIVE
void hc_web_relache(int x, int y)
{
    Object *p = presse, *carte = presse_carte;
    presse = presse_carte = NULL;
    if (!p || !hc_object_is_live(p)) return;
    Object *c = hc_current_card();
    Object *sous = c ? objet_sous(c, x, y) : NULL;
    /* Un slider lâché loin de lui a quand même été réglé : son mouseUp part. */
    if (sous == p || (!sous && p == c) || hc_est_slider(p)) hc_send(p, "mouseUp");
    if (!hc_object_is_live(p)) return;
    hc_fin_de_clic(p, carte);
}

/* Ce que la page rend : le texte, et ses plages, une par ligne —
 * « début longueur style corps couleur police », en OCTETS (la page les
 * compte par TextEncoder), corps 0 et couleur -1 pour « comme le champ »,
 * police vide de même. Les plages se posent comme endFieldEdit le fait. */
/* La sélection de la page, posée dans le noyau sans rouvrir l'édition :
 * hc_set_selection prévient l'hôte, qui ne doit pas y répondre (hc_core.h,
 * et gApplyingSelection sur Mac). */
static int pose_selection_en_cours;
static void pose_selection(Object *f, int debut, int len)
{
    if (debut < 0) return;
    pose_selection_en_cours = 1;
    hc_set_selection(f, debut, len < 0 ? 0 : len);
    pose_selection_en_cours = 0;
}

static void pose_texte(Object *f, const char *texte, const char *plages)
{
    hc_set_field_text(f, texte ? texte : "");
    hc_runs_clear(f);
    const char *p = plages ? plages : "";
    while (*p) {
        char *fin;
        long a = strtol(p, &fin, 10); p = fin;
        long l = strtol(p, &fin, 10); p = fin;
        long st = strtol(p, &fin, 10); p = fin;
        long sz = strtol(p, &fin, 10); p = fin;
        long co = strtol(p, &fin, 10); p = fin;
        if (*p == ' ') p++;
        const char *nl = strchr(p, '\n');
        size_t n = nl ? (size_t)(nl - p) : strlen(p);
        char police[128];
        if (n >= sizeof police) n = sizeof police - 1;
        memcpy(police, p, n);
        police[n] = 0;
        if (l > 0)
            hc_run_add_color(f, (int)a, (int)l, (int)st, (int)sz, police[0] ? police : NULL,
                             co < 0 ? HC_COLOR_INHERIT : (int)co);
        if (!nl) break;
        p = nl + 1;
    }
}

/* Fermer l'édition : texte et plages au noyau, puis closeField ou
 * exitField, une fois l'état rendu (un gestionnaire qui changerait de carte
 * ne trouve plus rien à fermer). */
EMSCRIPTEN_KEEPALIVE
int hc_web_champ_ferme(int cle, const char *texte, const char *plages, int sel, int sel_long)
{
    Object *f = objet_de(cle);
    if (!f || f != champ_edite) { champ_edite = NULL; return 0; }
    pose_texte(f, texte, plages);
    /* Comme textViewDidChangeSelection : le noyau garde la sélection de
     * l'éditeur, en octets — sinon l'ancienne restait affichée en noir sur
     * des lettres qu'on venait de taper. */
    pose_selection(f, sel, sel_long);
    edit_sel_debut = -1;
    int change = !texte_ouverture || strcmp(texte_ouverture, hc_field_text(f)) != 0;
    champ_edite = NULL;
    free(texte_ouverture);
    texte_ouverture = NULL;
    a_montrer = 1;
    hc_send(f, change ? "closeField" : "exitField");
    return 1;
}

/* Retour dans le champ : returnInField, le texte du moment déjà posé pour
 * que le gestionnaire le lise. Rend 1 si un gestionnaire l'a pris — la page
 * n'insère alors pas de saut de ligne —, 2 s'il a aussi changé le texte ou
 * fermé l'édition : la page reprend alors ce que dit le noyau. */
EMSCRIPTEN_KEEPALIVE
int hc_web_champ_retour(int cle, const char *texte, const char *plages, int sel, int sel_long)
{
    Object *f = objet_de(cle);
    if (!f || f != champ_edite) return 0;
    pose_texte(f, texte, plages);
    pose_selection(f, sel, sel_long);
    char *avant = strdup(hc_field_text(f));
    int pris = hc_send(f, "returnInField") ? 1 : 0;
    if (pris && (champ_edite != f || !hc_object_is_live(f) || !avant
                 || strcmp(avant, hc_field_text(f)))) pris = 2;
    free(avant);
    return pris;
}

/* Tab dans un champ : tabKey à la carte, comme HCview.m ; sans preneur, la
 * page insère la tabulation. */
EMSCRIPTEN_KEEPALIVE
int hc_web_champ_tab(void)
{
    Object *c = hc_current_card();
    return c && hc_send_arg(c, "tabKey", NULL) ? 1 : 0;
}

/* « select » d'un script dans un champ déverrouillé ouvre l'édition, la
 * sélection posée (cocoa_selection_changed, HCview.m). Les bornes du noyau
 * sont en octets. */
static void selection_change(Object *f, int debut, int len)
{
    if (pose_selection_en_cours) return;
    if (!f || f->type != OBJ_FIELD || f->locktext || strcmp(val("tool"), "browse")) return;
    const char *tx = hc_field_text(f);
    int n = (int)strlen(tx);
    if (debut < 0) debut = 0;
    if (debut > n) debut = n;
    if (len < 0) len = 0;
    if (debut + len > n) len = n - debut;
    edit_sel_debut = hct_utf8_compte_prefixe(tx, debut);
    edit_sel_long = hct_utf8_compte_prefixe(tx, debut + len) - edit_sel_debut;
    if (champ_edite != f) ouvre_edition(f);
    a_montrer = 1;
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
EMSCRIPTEN_KEEPALIVE int hc_web_messages(void) { return nmessages; }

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
/* LE SURVOL : mouseEnter, mouseWithin, mouseLeave, comme hcv_survol dans
 * HCview.m — au temps mort, avec idle, dix fois par seconde, et non à
 * chaque pixel parcouru. À l'outil browse seulement (aux outils d'objet, on
 * auteure, on ne se sert pas), jamais bouton de souris tenu, et seulement
 * quand la page a le focus. À un changement de carte, l'objet survolé est
 * oublié sans mouseLeave : il appartenait à l'autre carte. Ils manquaient :
 * « mouseWithin n'est pas géré », rapporté par l'utilisatrice. */
static void survol(Object *carte, int x, int y, int dedans_page, int bouton)
{
    if (strcmp(val("tool"), "browse") || bouton) {
        survole = NULL;
        survole_carte = carte;
        return;
    }
    if (carte != survole_carte) { survole = NULL; survole_carte = carte; }
    Object *sous = NULL;
    if (dedans_page) {
        for (int i = carte->nparts - 1; i >= 0 && !sous; i--)
            if (dedans(carte->parts[i], x, y)) sous = carte->parts[i];
        if (carte->bg)
            for (int i = carte->bg->nparts - 1; i >= 0 && !sous; i--)
                if (dedans(carte->bg->parts[i], x, y)) sous = carte->bg->parts[i];
    }
    if (sous == survole) {
        if (sous) hc_send(sous, "mouseWithin");
        return;
    }
    Object *ancien = survole;
    survole = sous;
    if (ancien) hc_send(ancien, "mouseLeave");
    /* survole relu : mouseLeave a pu supprimer l'objet qu'on allait saluer
     * (disparu le remet alors à NULL), ou changer de carte. */
    if (survole && hc_current_card() == carte) hc_send(survole, "mouseEnter");
}

EMSCRIPTEN_KEEPALIVE
int hc_web_idle(int x, int y, int dedans_page, int bouton)
{
    Object *c = hc_current_card();
    if (c && !hc_is_running()) {
        /* Bouton de souris tenu sur un objet : mouseStillDown, comme le
         * minuteur de HCview.m (startStillDownTimer). */
        if (bouton && presse && hc_object_is_live(presse))
            hc_send(presse, "mouseStillDown");
        survol(c, x, y, dedans_page, bouton);
        /* La carte a pu mourir ou changer dans un gestionnaire du survol. */
        if (hc_object_is_live(c) && c == hc_current_card()) hc_send(c, "idle");
    }
    int r = hc_take_visual_dirty() || a_montrer || peint_change;
    a_montrer = 0;
    peint_change = 0;
    return r;
}

/* ---- le défilement d'un champ, à la molette ou au doigt ----
 * La page le rend au noyau, pour que « the scroll of field » dise ce qu'on
 * voit. La clé n'est crue que pour un champ de la carte courante ou de son
 * fond. */
EMSCRIPTEN_KEEPALIVE
void hc_web_defile(int cle, int px)
{
    Object *c = hc_current_card();
    if (!c || !cle) return;
    Object *o = (Object *)(intptr_t)cle;
    for (int couche_ = 0; couche_ < 2; couche_++) {
        Object *l = couche_ ? c->bg : c;
        if (!l) continue;
        for (int i = 0; i < l->nparts; i++)
            if (l->parts[i] == o && o->type == OBJ_FIELD) { o->scroll = px < 0 ? 0 : px; return; }
    }
}

/* ---- le menu d'un bouton popup ----
 * Comme HCview.m (choose_popup_row) : l'article choisi devient la
 * selectedLine du bouton, et le bouton reçoit mouseUp. Le menu lui-même est
 * dessiné par la page. La clé n'est crue que pour un bouton popup de la
 * carte courante ou de son fond. */
EMSCRIPTEN_KEEPALIVE
int hc_web_popup(int cle, int ligne)
{
    Object *c = hc_current_card();
    if (!c || !cle || ligne < 1) return 0;
    Object *o = (Object *)(intptr_t)cle;
    for (int k = 0; k < 2; k++) {
        Object *l = k ? c->bg : c;
        if (!l) continue;
        for (int i = 0; i < l->nparts; i++)
            if (l->parts[i] == o && o->type == OBJ_BUTTON && o->style
                && !strcmp(o->style, "popup")) {
                o->selectedline = ligne;
                hc_send(o, "mouseUp");
                return 1;
            }
    }
    return 0;
}
