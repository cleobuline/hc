#ifndef hc_onde_h
#define hc_onde_h

/* ═══ LA TABLE D'ONDE, EN C PUR ═══════════════════════════════════════════
 *
 * « play wave x at 220 » : une table de nombres relue 220 fois par seconde,
 * jusqu'à « play stop » (hc_core.c, v3_joue_onde). Dans HC-Web, l'oscillateur
 * du navigateur fait le travail ; sur Mac, c'est ceci, que HCview.m inclut et
 * dont il ne fait que porter les échantillons au moteur audio.
 *
 * À part, et inclus, pour la raison de hc_pixels.h : un claquement ou une note
 * fausse se mesurent ici, dans le conteneur, et pas à l'œil dans HCview.m
 * (tests/harnais/ondeson.c).
 *
 * LES POINTS NE SE JOUENT PAS TELS QUELS. Relue vite, une table anguleuse
 * porte des harmoniques au-dessus de ce que la sortie sait rendre, et elles se
 * replient en sons parasites. On la décompose donc en harmoniques (Fourier),
 * on ne garde que celles qui tiennent, et on la recompose sur HCO_CYCLE points
 * lisses. La moyenne, qui ne s'entend pas, s'écarte.
 *
 * RIEN NE CLAQUE : une table neuve se fond dans l'ancienne en gardant la
 * phase, la hauteur glisse, et le volume monte et descend.
 *
 * L'ENVELOPPE : l'attaque monte en ligne droite ; la chute, après « play
 * stop », s'éteint comme une corde, d'un millième en `chute` secondes. PLUSIEURS
 * VOIX : une note lâchée finit de résonner pendant que la suivante commence.
 *
 * LE COUP : « play wave … » puis « play stop » aussitôt. La note n'a pas eu le
 * temps de monter, et rien ne sonnait. Une attaque brève s'achève donc, puis la
 * note s'éteint : c'est une frappe, et plusieurs partent au même instant. */

#include <math.h>
#include <string.h>

#define HCO_CYCLE     8192
#define HCO_HARMO     1024
#define HCO_FONDU     256         /* échantillons, d'une table à l'autre */
#define HCO_VOLUME    0.6         /* 100 = les trois cinquièmes du plein, comme HC-Web */
#define HCO_TABLES    24          /* tables retenues : MiniDrum en demande une douzaine */
#define HCO_RETENUS   1024        /* points ; une table plus longue se recalcule */
#define HCO_VOIX      12
#define HCO_VITE      0.02        /* secondes : rien ne coupe plus sec */
#define HCO_SEC       0.002       /* ni ne monte plus sec : un coup de baguette */
#define HCO_FRAPPE    0.05        /* une attaque plus brève s'achève toujours */

typedef struct {
    float  vieille[HCO_CYCLE + 1], table[HCO_CYCLE + 1];
    int    fondu;                 /* ce qu'il reste à fondre */
    double phase;                 /* de 0 à 1, dans la table */
    double hz, hz_voulu;
    double gain;
    int    tenue;                 /* 1 : elle monte, ou tient ; 0 : elle s'éteint */
    int    frappe;                /* lâchée avant d'avoir fini de monter */
    double attaque, chute;        /* secondes */
} HcOnde;

static inline double hco_lit(const float *t, double phase)
{
    double p = phase * HCO_CYCLE;
    int i = (int)p;
    if (i >= HCO_CYCLE) i = HCO_CYCLE - 1;
    return t[i] + (p - i) * (double)(t[i + 1] - t[i]);
}

/* Les `n` points recomposés sur un tour lisse, avec `h` harmoniques. C'est
 * LONG : une dizaine de millisecondes pour un bruit de 512 points. */
static inline void hco_calcule(float *table, const float *pts, int n, int h)
{
    memset(table, 0, sizeof *table * (HCO_CYCLE + 1));
    for (int k = 1; k <= h; k++) {
        /* Une rotation plutôt qu'un sinus par point. */
        double a = 2 * M_PI * k / n, ca = cos(a), sa = sin(a), c = 1, s = 0, re = 0, im = 0;
        for (int i = 0; i < n; i++) {
            re += (double)pts[i] * c; im += (double)pts[i] * s;
            double t = c * ca - s * sa; s = s * ca + c * sa; c = t;
        }
        double g = (2 * k == n ? 1.0 : 2.0) / n;
        re *= g; im *= g;
        if (fabs(re) + fabs(im) < 1e-6) continue;
        a = 2 * M_PI * k / HCO_CYCLE; ca = cos(a); sa = sin(a); c = 1; s = 0;
        for (int i = 0; i < HCO_CYCLE; i++) {
            table[i] += (float)(re * c + im * s);
            double t = c * ca - s * sa; s = s * ca + c * sa; c = t;
        }
    }
    table[HCO_CYCLE] = table[0];
}

/* LES TABLES SE RETIENNENT. Chaque frappe recalculait la sienne, sur la file
 * même qui alimente la sortie, et une caisse claire avec un charleston y
 * passait 39 millisecondes (mesuré dans le conteneur ; 69 sans optimisation),
 * quand l'application Mac n'a que 70 millisecondes d'avance : « sur hc desktop
 * miniDrum a plutot le hoquet », rapporté par l'utilisatrice le 31 décembre.
 * Or une boîte à rythmes rejoue toujours les mêmes ondes.
 *
 * Reconnues aux points EUX-MÊMES, comparés un à un, et au nombre
 * d'harmoniques. La plus anciennement servie laisse sa place. */
typedef struct {
    int           n, h;           /* n = 0 : place libre */
    unsigned long servie;
    float         pts[HCO_RETENUS];
    float         table[HCO_CYCLE + 1];
} HcOndeTable;
typedef struct {
    HcOndeTable   t[HCO_TABLES];
    unsigned long temps, calculs;
} HcOndeMemoire;

static inline void hco_table(HcOndeMemoire *m, float *table, const float *pts, int n, int h)
{
    if (!m || n > HCO_RETENUS) { hco_calcule(table, pts, n, h); return; }
    HcOndeTable *t = NULL;
    for (int i = 0; i < HCO_TABLES && !t; i++)
        if (m->t[i].n == n && m->t[i].h == h
            && !memcmp(m->t[i].pts, pts, sizeof *pts * (size_t)n)) t = &m->t[i];
    if (!t) {
        t = &m->t[0];
        for (int i = 1; i < HCO_TABLES; i++) if (m->t[i].servie < t->servie) t = &m->t[i];
        t->n = n; t->h = h;
        memcpy(t->pts, pts, sizeof *pts * (size_t)n);
        hco_calcule(t->table, pts, n, h);
        m->calculs++;
    }
    t->servie = ++m->temps;
    memcpy(table, t->table, sizeof t->table);
}

/* Une table neuve (`n` points, de -1 à 1), relue `hz` fois par seconde sur
 * une sortie à `freq` échantillons. `m` retient les tables ; il peut manquer. */
static inline void hco_pose(HcOnde *o, HcOndeMemoire *m, const float *pts, int n,
                            double hz, double freq)
{
    if (n < 2 || !(hz > 0) || !(freq > 0)) return;
    double part = (double)o->fondu / HCO_FONDU;
    for (int i = 0; i <= HCO_CYCLE; i++)         /* où en est le fondu en cours */
        o->vieille[i] = (float)(o->table[i] + part * (double)(o->vieille[i] - o->table[i]));

    int h = n / 2 < HCO_HARMO ? n / 2 : HCO_HARMO;
    if (h > freq / 2 / hz) h = (int)(freq / 2 / hz);
    hco_table(m, o->table, pts, n, h);
    if (o->gain == 0 && !o->tenue && !o->frappe) {   /* elle dormait : tout de suite */
        o->hz = hz;
        o->phase = 0;
        o->fondu = 0;
    } else o->fondu = HCO_FONDU;
    o->hz_voulu = hz;
    o->tenue = 1;
}

static inline int hco_muette(const HcOnde *o) { return o->gain == 0 && !o->tenue && !o->frappe; }

/* AJOUTE `n` échantillons à `sortie`. */
static inline void hco_rend(HcOnde *o, float *sortie, int n, double freq)
{
    double pas = HCO_VOLUME / (freq * fmax(o->attaque, HCO_SEC));
    double baisse = exp(log(1e-3) / (freq * fmax(o->chute, HCO_VITE)));
    double glisse = 1 - exp(-1 / (freq * 0.01));
    if (hco_muette(o)) return;
    for (int i = 0; i < n; i++) {
        double v = hco_lit(o->table, o->phase);
        if (o->fondu > 0) {
            v += (double)o->fondu / HCO_FONDU * (hco_lit(o->vieille, o->phase) - v);
            o->fondu--;
        }
        if (o->tenue || o->frappe) {
            o->gain = fmin(o->gain + pas, HCO_VOLUME);
            if (o->gain == HCO_VOLUME) o->frappe = 0;
        }
        else if ((o->gain *= baisse) < HCO_VOLUME * 1e-3) o->gain = 0;
        o->hz += (o->hz_voulu - o->hz) * glisse;
        o->phase += o->hz / freq;
        o->phase -= floor(o->phase);
        sortie[i] += (float)(v * o->gain);
    }
}

/* ─── les voix ─── */

typedef struct { HcOnde v[HCO_VOIX]; int cour; HcOndeMemoire memoire; } HcOndes;

static inline double hco_presence(const HcOnde *v) { return v->gain + v->frappe; }

/* « play wave » : la note tenue change de table et de hauteur ; s'il n'y en a
 * pas, une voix neuve se lève — une qui dort, ou la plus éteinte. */
static inline void hco_joue(HcOndes *o, const float *pts, int n, double hz, double freq,
                            double attaque, double chute)
{
    HcOnde *v = &o->v[o->cour];
    if (!v->tenue) {
        int k = 0;
        for (int i = 1; i < HCO_VOIX; i++) if (hco_presence(&o->v[i]) < hco_presence(&o->v[k])) k = i;
        o->cour = k;
        v = &o->v[k];
        v->gain = 0;
        v->fondu = 0;
        v->frappe = 0;
    }
    v->attaque = attaque;
    v->chute = chute;
    hco_pose(v, &o->memoire, pts, n, hz, freq);
}

/* « play stop » : la note tenue s'éteint, à sa façon. `net` : toutes, vite. */
static inline void hco_tais(HcOndes *o, int net)
{
    HcOnde *v = &o->v[o->cour];
    if (v->tenue && v->gain < HCO_VOLUME && v->attaque <= HCO_FRAPPE) v->frappe = 1;
    v->tenue = 0;
    if (!net) return;
    for (int i = 0; i < HCO_VOIX; i++) o->v[i].chute = o->v[i].frappe = 0;
}

static inline int hco_silence(const HcOndes *o)
{
    for (int i = 0; i < HCO_VOIX; i++) if (!hco_muette(&o->v[i])) return 0;
    return 1;
}

/* Douze voix ensemble dépassent le plein : au-dessus de 0,7, le son se tasse au
 * lieu de s'écrêter. En dessous, il n'est pas touché. */
static inline double hco_doux(double x)
{
    double a = fabs(x);
    return a <= 0.7 ? x : copysign(0.7 + 0.3 * tanh((a - 0.7) / 0.3), x);
}

static inline void hco_melange(HcOndes *o, float *sortie, int n, double freq)
{
    memset(sortie, 0, sizeof *sortie * (size_t)n);
    for (int i = 0; i < HCO_VOIX; i++) hco_rend(&o->v[i], sortie, n, freq);
    for (int i = 0; i < n; i++) sortie[i] = (float)hco_doux((double)sortie[i]);
}

#endif
