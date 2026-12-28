/* palettes — LES PALETTES D'UNE PILE D'APPLE : PLTE ET PICT.
 *
 * Demandées par l'utilisatrice le 28 décembre pour « Qui suis-je ? »
 * (QSJ Découvertes, Fabienne Espagnol, 1993), dont le quizz se joue par la
 * sienne. La vraie pile n'est pas ici : elle a été lue à part, et ses treize
 * boutons, son image de 222 × 67 en 256 couleurs et ses « commands » sont
 * justes (docs/mesures/palettes.txt). Ce harnais MONTE les siennes.
 *
 *   1. une palette en noir et blanc s'ouvre : l'image, les boutons dans le
 *      repère de l'image, le script et ses accents ;
 *   2. ses propriétés, lues et posées ; openPalette et closePalette ;
 *   3. la surbrillance : passagère (-1), persistante (0), déjà posée (n) ;
 *      inversée en entier, ou par le bord ;
 *   4. un clic joue plusieurs lignes ; un script qui ferme sa palette ;
 *   5. une image indexée, une de 16 bits, une de 32 bits ;
 *   6. ce qui ne se lit pas est refusé en clair, et la pile garde tout ;
 *   7. l'aller-retour par le fichier, à l'octet près, et le fichier abîmé ;
 *   8. chaque troncature et chaque octet changé, sous ASan. */
#include "hc_core.h"
#include "hc_file.h"
#include "hc_palettes.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { unsigned char o[4096]; size_t n; } T;
static void m8(T *t, unsigned v) { t->o[t->n++] = (unsigned char)v; }
static void m16(T *t, int v) { m8(t, (unsigned)v >> 8 & 255); m8(t, (unsigned)v & 255); }
static void m32(T *t, unsigned v) { m16(t, (int)(v >> 16)); m16(t, (int)(v & 0xffff)); }
static void boite(T *t, int h, int g, int b, int d) { m16(t, h); m16(t, g); m16(t, b); m16(t, d); }

/* Une PLTE : deux boutons, dans un repère décalé de 100 et 200. */
static T plte(int type, int mode, const char *s1, const char *s2)
{
    T t = { {0}, 0 };
    m16(&t, 0); m16(&t, 2054); m16(&t, type); m16(&t, mode); m16(&t, 1234);
    m16(&t, 100); m16(&t, 200); m32(&t, 0); m32(&t, 0); m16(&t, 2);
    const char *s[2] = { s1, s2 };
    for (int i = 0; i < 2; i++) {
        boite(&t, 101, 201 + i * 8, 107, 208 + i * 8); m16(&t, 0);
        m8(&t, (unsigned)strlen(s[i]));
        for (const char *p = s[i]; *p; p++) m8(&t, (unsigned char)*p);
        if (t.n & 1) m8(&t, 3);                 /* un reste, comme chez Apple */
    }
    return t;
}
static void tete(T *t) { t->n = 0; m16(t, 0); boite(t, 0, 0, 8, 18); m16(t, 0x11); m16(t, 0x2ff);
                         m16(t, 0xc00); for (int i = 0; i < 24; i++) m8(t, 0); }

/* 18 × 8, un bit : un cadre autour de chaque bouton. */
static T pict_nb(void)
{
    T t; tete(&t);
    m16(&t, 0xa0); m16(&t, 130);                /* un commentaire */
    m16(&t, 0x98); m16(&t, 10); boite(&t, 0, 0, 8, 80);
    boite(&t, 0, 0, 8, 18); boite(&t, 0, 0, 8, 18); m16(&t, 0);
    for (int y = 0; y < 8; y++) {
        int bord = y == 1 || y == 6, vide = y == 0 || y == 7;
        unsigned a = vide ? 0 : bord ? 0x7f : 0x41, b = vide ? 0 : bord ? 0x7f : 0x41;
        m8(&t, 5); m8(&t, 1); m8(&t, a); m8(&t, b); m8(&t, 0xf9); m8(&t, 0); m8(&t, 0x80);
        t.o[t.n - 7] = 6;                       /* longueur de la ligne pliée */
    }
    if (t.n & 1) m8(&t, 0);
    m16(&t, 0xff);
    return t;
}
static void pixmap(T *t, int rb, int pack, int bits, int comp)
{
    m16(t, 0x8000 | rb); boite(t, 0, 0, 8, 18); m16(t, 0); m16(t, pack); m32(t, 0);
    m32(t, 0x480000); m32(t, 0x480000); m16(t, bits > 8 ? 16 : 0); m16(t, bits);
    m16(t, comp); m16(t, bits > 8 ? 8 : bits); m32(t, 0); m32(t, 0); m32(t, 0);
}
static T pict_couleur(int bits)
{
    T t; tete(&t);
    if (bits == 8) {
        m16(&t, 0x98); pixmap(&t, 18, 0, 8, 1);
        m32(&t, 0); m16(&t, 0); m16(&t, 2);
        static const int c[3][4] = { {0,0xffff,0xffff,0xffff}, {7,0xffff,0,0}, {9,0,0,0xffff} };
        for (int i = 0; i < 3; i++) for (int j = 0; j < 4; j++) m16(&t, c[i][j]);
    } else { m16(&t, 0x9a); m32(&t, 0xff); pixmap(&t, bits == 16 ? 36 : 72, bits == 16 ? 3 : 4, bits, 3); }
    boite(&t, 0, 0, 8, 18); boite(&t, 0, 0, 8, 18); m16(&t, 0);
    for (int y = 0; y < 8; y++) {               /* rouge à gauche, bleu à droite */
        if (bits == 8)       { m8(&t, 4); m8(&t, 0xf8); m8(&t, 7); m8(&t, 0xf8); m8(&t, 9); }
        else if (bits == 16) { m8(&t, 6); m8(&t, 0xf8); m16(&t, 0x7c00); m8(&t, 0xf8); m16(&t, 0x001f); }
        else { m8(&t, 12); for (int k = 0; k < 6; k++) { m8(&t, 0xf8); m8(&t, k == 0 || k == 5 ? 255 : 0); } }
    }
    if (t.n & 1) m8(&t, 0);
    m16(&t, 0xff);
    return t;
}

static int g_fen, g_bavard = 1;
static void ligne(HcLineKind k, int d, const char *s)
{ (void)d; if (g_bavard && (k == HC_MSG || k == HC_ERR)) printf("      %s%s\n", k == HC_ERR ? "[ERR]" : "", s ? s : ""); }
static void montre(int id, const char *nom, int titre, int x, int y, int l, int h, int v)
{ g_fen = id; if (g_bavard) printf("      hôte : « %s »%s en %d,%d, %d × %d%s\n", nom, titre ? ", avec titre" : "", x, y, l, h, v ? "" : ", cachée"); }
static void redessine(int id) { (void)id; if (g_bavard) puts("      hôte : redessine"); }
static void ferme(int id) { (void)id; if (g_bavard) puts("      hôte : ferme"); }
static const char *lit(const char *n) { return !strcmp(n, "card window topLeft") ? "30,40" : NULL; }

static void image(int presse)
{
    unsigned char rvb[18 * 8 * 3];
    if (!hc_palette_image(g_fen, presse, rvb)) { puts("      pas d'image"); return; }
    for (int y = 0; y < 8; y++) {
        printf("      ");
        for (int x = 0; x < 18; x++) {
            const unsigned char *q = rvb + (y * 18 + x) * 3;
            putchar(q[0] > 200 ? (q[1] > 200 ? '.' : 'R') : q[2] > 200 ? 'B' : '#');
        }
        putchar('\n');
    }
}
static Object *s, *c;
static void pose(const char *nom, T p, T i) { printf("   posée : %d\n", hc_palette_pose(s, nom, 7, p.o, p.n, i.n ? i.o : NULL, i.n)); }
static void fais(const char *l) { printf("   %s\n", l); hc_do(l); }

int main(void)
{
    static HcHost h;
    h.line = ligne; h.global_get = lit;
    h.pal_montre = montre; h.pal_redessine = redessine; h.pal_ferme = ferme;
    hc_set_host(&h);
    s = hc_new_stack("P");
    c = hc_new_card(s, hc_new_background(s, ""), "Une");
    hc_new_card(s, s->parts[0], "Deux");
    hc_set_current_card(c);
    hc_set_script(c, "on openPalette n, i\n  put \"openPalette\" && n && (i is a number)\nend openPalette\n"
                     "on closePalette n, i\n  put \"closePalette\" && n && (i is a number)\nend closePalette\n"
                     "function R\303\251ponse x\n  return \"r\303\251ponse\" && x\nend R\303\251ponse\n");
    T vide = { {0}, 0 };

    puts("== noir et blanc, surbrillance persistante et inversée ==");
    pose("Outils", plte(0, 0, "get R\216ponse(1)\rput it", "go last card"), pict_nb());
    fais("palette \"Absente\"");
    fais("palette outils");
    image(0);
    fais("put the commands of window \"Outils\"");
    fais("put the name of window \"Outils\" && the buttonCount of window \"Outils\" && the hilitedButton of window \"Outils\"");
    fais("put the rect of window \"Outils\" && the visible of window \"Outils\" && the number of cards");
    printf("   sous 1,1 : %d ; sous 9,1 : %d ; sous 0,0 : %d ; sous 99,3 : %d\n",
           hc_palette_sous(g_fen, 1, 1), hc_palette_sous(g_fen, 9, 1), hc_palette_sous(g_fen, 0, 0), hc_palette_sous(g_fen, 99, 3));
    puts("   le doigt sur le premier, puis le clic : deux lignes jouées");
    image(1);
    hc_palette_clic(g_fen, 1);
    image(0);
    fais("put the hilitedButton of window \"Outils\"");
    fais("set the hilitedButton of window \"Outils\" to 0");
    fais("set the loc of window \"Outils\" to 200,100");
    fais("palette \"Outils\"");
    fais("palette \"Outils\", \"5,6\"");
    hc_palette_bouge(g_fen, 77, 88);
    fais("put the loc of window \"Outils\"");
    fais("hide window \"Outils\"");
    fais("put the visible of window \"Outils\" && there is a window \"Outils\"");
    fais("show window \"Outils\"");
    fais("close window \"Outils\"");
    fais("put there is a window \"Outils\"");
    fais("palette \"Outils\"");
    puts("   sa case de fermeture");
    hc_palette_case(g_fen);
    hc_palette_clic(g_fen, 1);                  /* fermée : rien */

    puts("== surbrillance passagère : toujours -1 ; par le bord ; un script qui la ferme ==");
    pose("Actions", plte(-1, 1, "close window \"Actions\"", "put 6 * 7"), pict_nb());
    fais("palette \"Actions\"");
    image(2);
    hc_palette_clic(g_fen, 2);
    fais("put the hilitedButton of window \"Actions\"");
    hc_palette_clic(g_fen, 1);
    puts("== le deuxième bouton allumé dès l'ouverture ==");
    pose("Modes", plte(2, 0, "", ""), pict_nb());
    fais("palette \"Modes\"");
    fais("put the hilitedButton of window \"Modes\"");
    fais("close window \"Modes\"");

    puts("== en couleur : 8, 16 et 32 bits ==");
    static const int B[] = { 8, 16, 32 };
    for (int i = 0; i < 3; i++) {
        pose("Couleur", plte(0, 0, "", ""), pict_couleur(B[i]));
        g_bavard = 0; hc_do("palette \"Couleur\""); g_bavard = 1;
        unsigned char rvb[18 * 8 * 3];
        int ok = hc_palette_image(g_fen, 0, rvb);
        printf("   %d bits : %d, gauche %d,%d,%d, droite %d,%d,%d\n", B[i], ok, rvb[0], rvb[1], rvb[2],
               rvb[18 * 8 * 3 - 3], rvb[18 * 8 * 3 - 2], rvb[18 * 8 * 3 - 1]);
    }
    fais("close window \"Couleur\"");

    puts("== ce qui ne se lit pas, refusé en clair ==");
    pose("Sans image", plte(0, 0, "", ""), vide);
    fais("palette \"Sans image\"");
    T d = pict_nb(); d.o[40] = 0; d.o[41] = 0x30;      /* « dessine un rectangle » */
    pose("Dessin", plte(0, 0, "", ""), d);
    fais("palette \"Dessin\"");
    T v = plte(0, 0, "", ""); v.o[1] = 9;
    pose("Version", v, pict_nb());
    fais("palette \"Version\"");
    fais("put the result");

    puts("== l'aller-retour par le fichier ==");
    const char *f = "/tmp/hc_palettes_essai.stack";
    int avant = hc_palettes_nombre(s);
    printf("   enregistrée : %d\n", hc_save(s, f));
    Object *r = hc_load(f);
    int pareilles = r != NULL;
    for (int i = 0; r && i < avant; i++) {
        const HcPalette *a = hc_palette_de(s, i), *b = hc_palette_de(r, i);
        if (!b || strcmp(a->nom, b->nom) || a->id != b->id || a->nplte != b->nplte || a->npict != b->npict ||
            memcmp(a->plte, b->plte, a->nplte) || memcmp(a->pict, b->pict, a->npict)) pareilles = 0;
    }
    printf("   %d palettes, relues à l'octet près : %s\n", avant, pareilles ? "oui" : "NON");
    if (r) hc_free(r);
    /* un chiffre hexadécimal abîmé, puis une PLTE sans sa PICT */
    static char tout[200000];
    FILE *g = fopen(f, "rb"); size_t n = fread(tout, 1, sizeof tout - 1, g); fclose(g); tout[n] = 0;
    for (int k = 0; k < 2; k++) {
        static char x[200000]; memcpy(x, tout, n + 1);
        size_t nx = n;
        if (k == 0) *(strstr(x, "plteres") + 25) = 'Z';
        else { char *p = strstr(x, "end plteres") + 12, *q = strstr(p, "end stack"); memmove(p, q, strlen(q) + 1); nx = strlen(x); }
        g = fopen(f, "wb"); fwrite(x, 1, nx, g); fclose(g);
        r = hc_load(f);
        printf("   abîmé : %s\n", r ? "ACCEPTÉ" : hc_load_erreur());
        if (r) hc_free(r);
    }
    remove(f);

    puts("== chaque troncature, chaque octet changé ==");
    g_bavard = 0;
    int bonnes = 0, refus = 0;
    for (int q = 0; q < 4; q++) {
        T i0 = q ? pict_couleur(B[q - 1]) : pict_nb();
        for (size_t k = 0; k < i0.n * 4; k++) {
            T x = i0;
            size_t coupe = i0.n;
            if (k < i0.n) coupe = k; else x.o[k % i0.n] = (unsigned char)(k / i0.n == 1 ? 255 : k / i0.n == 2 ? 0 : x.o[k % i0.n] ^ 0x41);
            unsigned char *serre = malloc(coupe ? coupe : 1), *rvb;      /* au plus juste, pour ASan */
            memcpy(serre, x.o, coupe);
            int l, ht; char w[100];
            if (hc_pict_lit(serre, coupe, &l, &ht, &rvb, w, sizeof w) == 0) bonnes++; else refus++;
            free(rvb); free(serre);
        }
    }
    printf("   images : %d lues, %d refusées\n", bonnes, refus);
    T p0 = plte(0, 1, "put 1", "put 2"), i1 = pict_nb();
    bonnes = refus = 0;
    for (size_t k = 0; k < p0.n * 3; k++) {
        T x = p0; size_t coupe = p0.n;
        if (k < p0.n) coupe = k; else x.o[k % p0.n] = k / p0.n == 1 ? 255 : (unsigned char)(x.o[k % p0.n] ^ 0x81);
        if (hc_palette_pose(s, "X", 1, x.o, coupe, i1.o, i1.n)) { refus++; continue; }
        g_fen = 0;
        hc_do("palette \"X\"");
        if (g_fen) {
            bonnes++;
            unsigned char rvb[18 * 8 * 3];
            for (int b = 0; b < 4; b++) { hc_palette_sous(g_fen, b * 5, 3); hc_palette_image(g_fen, b, rvb); }
            hc_palette_clic(g_fen, 2);
        } else refus++;
    }
    printf("   palettes : %d ouvertes, %d refusées\n", bonnes, refus);
    g_bavard = 1;
    puts("== libérer la pile ferme ce qui restait ouvert ==");
    fais("palette \"Outils\"");
    hc_free(s);
    printf("   sous : %d\n", hc_palette_sous(g_fen, 1, 1));
    return 0;
}
