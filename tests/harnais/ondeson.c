/* LE SON DE LA TABLE D'ONDE SUR MAC, MESURÉ (HC/hc_onde.h) : la note est-elle
 * juste, se replie-t-elle en sons parasites, claque-t-elle quand la table
 * change, se tait-elle. Le port jusqu'au moteur audio est dans HCview.m, et ne
 * se juge que DANS HC (l'application). */
#include "hc_onde.h"
#include <stdio.h>

#define F 44100
static HcOnde o;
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
    hco_pose(&o, la, 4, 440, F); hco_rend(&o, s, F, F);
    printf("   440 Hz : %.3f   880 : %.3f   1320 : %.3f   saut %.3f\n", force(440), force(880), force(1320), saut(0, F));

    puts("== un carré très haut : rien ne se replie ==");
    hco_pose(&o, carre, 8, 5000, F); hco_rend(&o, s, F, F); hco_rend(&o, s, F, F);
    printf("   5000 : %.3f   15000 : %.3f   repli de 25000 (19100) : %.3f\n", force(5000), force(15000), force(19100));

    puts("== la table change en pleine note : pas de claquement ==");
    hco_pose(&o, la, 4, 100, F); hco_rend(&o, s, F, F); hco_rend(&o, s, F, F);
    double calme = saut(0, F);
    static float inverse[] = { 0, -1, 0, 1 };
    hco_rend(&o, s, 1000, F);
    for (int k = 0; k < 5; k++) { hco_pose(&o, k & 1 ? la : inverse, 4, 100, F); hco_rend(&o, s + 1000 + 100 * k, 100, F); }
    hco_rend(&o, s + 1500, 2000, F);
    printf("   note tenue : saut %.4f ; retournée cinq fois : moins de %s\n", calme, saut(0, 3500) < 0.02 ? "0.02" : "TROP");

    puts("== la hauteur glisse ==");
    hco_pose(&o, la, 4, 660, F); hco_rend(&o, s, F, F);
    printf("   660 Hz : %.3f   saut %.3f\n", force(660), saut(0, F));

    puts("== elle se tait, puis repart ==");
    hco_tais(&o); hco_rend(&o, s, F, F);
    printf("   muette %d, dernier échantillon %s, saut %.3f\n", hco_muette(&o), fabs((double)s[F - 1]) < 1e-6 ? "nul" : "NON NUL", saut(0, F));
    hco_pose(&o, la, 4, 220, F); hco_rend(&o, s, F, F);
    printf("   220 Hz : %.3f   premier échantillon %s\n", force(220), fabs((double)s[0]) < 1e-6 ? "nul" : "NON NUL");

    puts("== une table entière d'écran, et ce qui se refuse ==");
    static float ecran[230];
    for (int i = 0; i < 230; i++) ecran[i] = (float)(.5 + .4 * sin(2 * M_PI * 8 * i / 230));
    hco_pose(&o, ecran, 230, 55, F); hco_rend(&o, s, F, F);
    printf("   440 Hz : %.3f   55 : %.3f   (la moyenne ne passe pas)\n", force(440), force(55));
    hco_pose(&o, ecran, 1, 55, F); hco_pose(&o, ecran, 230, 0, F);
    printf("   toujours %.0f tours\n", o.hz_voulu);
    return 0;
}
