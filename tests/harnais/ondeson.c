/* LE SON DE LA TABLE D'ONDE SUR MAC, MESURÉ (HC/hc_onde.h) : la note est-elle
 * juste, se replie-t-elle en sons parasites, claque-t-elle quand la table
 * change, se tait-elle. Le port jusqu'au moteur audio est dans HCview.m, et ne
 * se juge que DANS HC (l'application). */
#include "hc_onde.h"
#include <stdio.h>

#define F 44100
static HcOndes o;
#define JOUE(t, n, hz)       hco_joue(&o, t, n, hz, F, 0, 0)
#define REND(s, n)           hco_melange(&o, s, n, F)
static float s[F];

/* L'amplitude à `f` hertz, sur une demi-seconde au milieu (fenêtre de Hann). */
static double force(double f)
{ double a = 0, b = 0; int n = F / 2;
  for (int i = 0; i < n; i++) { double w = 1 - cos(2 * M_PI * i / n), x = (double)s[i + F / 4];
    a += w * x * cos(2 * M_PI * f * i / F); b += w * x * sin(2 * M_PI * f * i / F); }
  return 2 * sqrt(a * a + b * b) / n; }

static double saut(int de, int a)
{ double m = 0; for (int i = de + 1; i < a; i++) m = fmax(m, fabs((double)(s[i] - s[i - 1]))); return m; }

int main(void)
{
    static const float la[] = { 0, 1, 0, -1 }, carre[] = { 1, 1, 1, 1, -1, -1, -1, -1 };
    puts("== un sinus de quatre points, 440 tours ==");
    JOUE(la, 4, 440); REND(s, F);
    printf("   440 Hz : %.3f   880 : %.3f   1320 : %.3f   saut %.3f\n", force(440), force(880), force(1320), saut(0, F));

    puts("== un carré très haut : rien ne se replie ==");
    JOUE(carre, 8, 5000); REND(s, F); REND(s, F);
    printf("   5000 : %.3f   15000 : %.3f   repli de 25000 (19100) : %.3f\n", force(5000), force(15000), force(19100));

    puts("== la table change en pleine note : pas de claquement ==");
    JOUE(la, 4, 100); REND(s, F); REND(s, F);
    double calme = saut(0, F);
    static float inverse[] = { 0, -1, 0, 1 };
    REND(s, 1000);
    for (int k = 0; k < 5; k++) { JOUE(k & 1 ? la : inverse, 4, 100); REND(s + 1000 + 100 * k, 100); }
    REND(s + 1500, 2000);
    printf("   note tenue : saut %.4f ; retournée cinq fois : moins de %s\n", calme, saut(0, 3500) < 0.02 ? "0.02" : "TROP");

    puts("== la hauteur glisse ==");
    JOUE(la, 4, 660); REND(s, F);
    printf("   660 Hz : %.3f   saut %.3f\n", force(660), saut(0, F));

    puts("== elle se tait, puis repart ==");
    hco_tais(&o, 0); REND(s, F);
    printf("   muette %d, dernier échantillon %s, saut %.3f\n", hco_silence(&o), fabs((double)s[F - 1]) < 1e-6 ? "nul" : "NON NUL", saut(0, F));
    JOUE(la, 4, 220); REND(s, F);
    printf("   220 Hz : %.3f   premier échantillon %s\n", force(220), fabs((double)s[0]) < 1e-6 ? "nul" : "NON NUL");

    puts("== une table entière d'écran, et ce qui se refuse ==");
    static float ecran[230];
    for (int i = 0; i < 230; i++) ecran[i] = (float)(.5 + .4 * sin(2 * M_PI * 8 * i / 230));
    JOUE(ecran, 230, 55); REND(s, F);
    printf("   440 Hz : %.3f   55 : %.3f   (la moyenne ne passe pas)\n", force(440), force(55));
    JOUE(ecran, 1, 55); JOUE(ecran, 230, 0);
    printf("   toujours %.0f tours\n", o.v[o.cour].hz_voulu);

    puts("== l'enveloppe : l'attaque monte, la chute s'éteint, et deux notes se mêlent ==");
    hco_tais(&o, 1); REND(s, F);
    printf("   ⌘-. : silence %d\n", hco_silence(&o));
    hco_joue(&o, la, 4, 200, F, .5, 1); REND(s, F);
    double c[4] = { 0, 0, 0, 0 };
    for (int i = 0; i < F; i++) { int k = i / (F / 4); if (k < 4) c[k] = fmax(c[k], fabs((double)s[i])); }
    printf("   attaque d'une demi-seconde, crêtes par quart : %.2f %.2f %.2f %.2f\n", c[0], c[1], c[2], c[3]);
    hco_tais(&o, 0); hco_joue(&o, la, 4, 300, F, 0, 0); REND(s, F);
    printf("   une seconde de chute pendant la suivante : 200 Hz %.3f, 300 Hz %.3f, saut %.3f\n", force(200), force(300), saut(0, F));
    REND(s, F); printf("   la seconde d'après : 200 Hz %.3f, 300 Hz %.3f\n", force(200), force(300));
    for (int k = 0; k < 9; k++) { hco_tais(&o, 0); hco_joue(&o, la, 4, 100 + 10 * k, F, 0, 5); REND(s, 2000); }
    double m = 0; REND(s, F); for (int i = 0; i < F; i++) m = fmax(m, fabs((double)s[i]));
    printf("   neuf notes d'affilée : crête %s\n", m <= 1 ? "sous le plein" : "TROP");
    hco_tais(&o, 1); REND(s, F); hco_joue(&o, la, 4, 440, F, 0, .5); hco_tais(&o, 0);
    hco_joue(&o, la, 4, 660, F, 0, .5); hco_tais(&o, 0); REND(s, F);
    m = 0; for (int i = 0; i < F / 50; i++) m = fmax(m, fabs((double)s[i]));
    printf("   deux coups au même instant : crête %.1f, 440 Hz %s, 660 Hz %s\n", m,
           force(440) > 0.001 ? "oui" : "NON", force(660) > 0.001 ? "oui" : "NON");
    hco_tais(&o, 1); REND(s, F / 10); printf("   ⌘-. : silence %d\n", hco_silence(&o));

    /* Le Kick de MiniDrum, que l'utilisatrice entendait « boudoum » sur Mac :
     * HCview.m versait 70 ms de son entre la première onde et les autres. Le
     * moteur, lui, ne fait qu'un coup, pourvu qu'on l'attende — ce que fait
     * HCV_ONDE_REVEIL. Ici, les deux façons, en crêtes par 10 ms. */
    puts("== un tambour de trois ondes : un coup, ou deux si l'on verse trop tôt ==");
    for (int tot = 0; tot < 2; tot++) {
        static const double hz[] = { 52, 104, 190 }, ms[] = { .42, .12, .045 };
        int fait = 0, pas = F / 100, avance = tot ? 7 * pas : 0;
        memset(&o, 0, sizeof o);
        for (int k = 0; k < 3; k++) {
            hco_joue(&o, la, 4, hz[k], F, .002, ms[k]);
            if (!k) { hco_melange(&o, s, avance, F); fait = avance; }
            hco_tais(&o, 0);
        }
        hco_melange(&o, s + fait, F - fait, F);
        int fort = 0; double haut = 0;
        for (int k = 0; k < 20; k++) {
            double h = 0;
            for (int i = k * pas; i < (k + 1) * pas; i++) h = fmax(h, fabs((double)s[i]));
            if (h > haut + 1e-3) { haut = h; fort = k; }
        }
        printf("   %s : le plus fort à %d ms\n", tot ? "versé trop tôt " : "toutes ensemble", 10 * fort);
    }
    /* Le hoquet de MiniDrum, rapporté DANS HC le 31 décembre : chaque frappe
     * recalculait sa table, plus longtemps que l'avance de la sortie. */
    puts("\n== les tables se retiennent ==");
    {
        static HcOndes m;
        static float pts[2][512], direct[HCO_CYCLE + 1], tr[1024];
        unsigned g = 1;
        for (int k = 0; k < 2; k++) for (int i = 0; i < 512; i++) {
            g = g * 1103515245u + 12345u;
            pts[k][i] = (float)((double)(g >> 16 & 1023) / 512.0 - 1.0);
        }
        for (int r = 0; r < 200; r++) {
            hco_joue(&m, pts[r % 2], 512, r % 3 ? 40 : 17, 44100, 0.002, 0.1);
            hco_tais(&m, 0);
            hco_melange(&m, tr, 1024, 44100);
        }
        printf("   200 frappes de deux bruits : %lu calculs\n", m.memoire.calculs);
        hco_calcule(direct, pts[1], 512, 256);
        printf("   la table retenue est la bonne : %s\n",
               memcmp(direct, m.v[m.cour].table, sizeof direct) ? "NON" : "oui");
        pts[1][511] = -pts[1][511];
        hco_joue(&m, pts[1], 512, 40, 44100, 0.002, 0.1);
        printf("   un seul point change : %lu calculs\n", m.memoire.calculs);
        for (int r = 0; r < 100; r++) {
            pts[0][0] = (float)(r / 100.0);
            hco_joue(&m, pts[0], 512, 40, 44100, 0.002, 0.1);
        }
        printf("   cent ondes neuves : %lu calculs, %d places\n", m.memoire.calculs, HCO_TABLES);
    }
    return 0;
}
