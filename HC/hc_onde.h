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
 * phase, la hauteur glisse, et le volume monte et descend. */

#include <math.h>
#include <string.h>

#define HCO_CYCLE     8192
#define HCO_HARMO     1024
#define HCO_FONDU     256         /* échantillons, d'une table à l'autre */
#define HCO_VOLUME    0.5         /* 100 = la moitié du plein, comme HC-Web */

typedef struct {
    float  vieille[HCO_CYCLE + 1], table[HCO_CYCLE + 1];
    int    fondu;                 /* ce qu'il reste à fondre */
    double phase;                 /* de 0 à 1, dans la table */
    double hz, hz_voulu;
    double gain, gain_voulu;
} HcOnde;

static inline double hco_lit(const float *t, double phase)
{
    double p = phase * HCO_CYCLE;
    int i = (int)p;
    if (i >= HCO_CYCLE) i = HCO_CYCLE - 1;
    return t[i] + (p - i) * (double)(t[i + 1] - t[i]);
}

/* Une table neuve (`n` points, de -1 à 1), relue `hz` fois par seconde sur
 * une sortie à `freq` échantillons. */
static inline void hco_pose(HcOnde *o, const float *pts, int n, double hz, double freq)
{
    if (n < 2 || !(hz > 0) || !(freq > 0)) return;
    double m = (double)o->fondu / HCO_FONDU;
    for (int i = 0; i <= HCO_CYCLE; i++)         /* où en est le fondu en cours */
        o->vieille[i] = (float)(o->table[i] + m * (double)(o->vieille[i] - o->table[i]));
    memset(o->table, 0, sizeof o->table);

    int h = n / 2 < HCO_HARMO ? n / 2 : HCO_HARMO;
    if (h > freq / 2 / hz) h = (int)(freq / 2 / hz);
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
            o->table[i] += (float)(re * c + im * s);
            double t = c * ca - s * sa; s = s * ca + c * sa; c = t;
        }
    }
    o->table[HCO_CYCLE] = o->table[0];

    if (o->gain == 0) {                          /* elle dormait : tout de suite */
        o->hz = hz;
        o->phase = 0;
        o->fondu = 0;
    } else o->fondu = HCO_FONDU;
    o->hz_voulu = hz;
    o->gain_voulu = HCO_VOLUME;
}

static inline void hco_tais(HcOnde *o) { o->gain_voulu = 0; }
static inline int  hco_muette(const HcOnde *o) { return o->gain == 0 && o->gain_voulu == 0; }

static inline void hco_rend(HcOnde *o, float *sortie, int n, double freq)
{
    double pas = HCO_VOLUME / (freq * 0.02), glisse = 1 - exp(-1 / (freq * 0.01));
    for (int i = 0; i < n; i++) {
        double v = hco_lit(o->table, o->phase);
        if (o->fondu > 0) {
            v += (double)o->fondu / HCO_FONDU * (hco_lit(o->vieille, o->phase) - v);
            o->fondu--;
        }
        if (o->gain < o->gain_voulu)      o->gain = fmin(o->gain + pas, o->gain_voulu);
        else if (o->gain > o->gain_voulu) o->gain = fmax(o->gain - pas, o->gain_voulu);
        o->hz += (o->hz_voulu - o->hz) * glisse;
        o->phase += o->hz / freq;
        o->phase -= floor(o->phase);
        sortie[i] = (float)(v * o->gain);
    }
}

#endif
