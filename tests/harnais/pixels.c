/* LES TRANSFORMATIONS DU MENU PAINT, MESURÉES.
 *
 * hc_pixels.h le demandait depuis le premier jour, dans son propre en-tête :
 * « un banc d'essai peut l'inclure à son tour et vérifier chaque
 * transformation sur des images de quelques pixels, ce qu'aucun test à
 * l'écran ne ferait aussi bien ». L'invitation était écrite ; personne ne
 * l'avait acceptée, et c'est un défaut de Trace Edges qui l'a fait ouvrir.
 *
 * SIGNALÉ : « si le trait est noir sur transparent, Trace Edges trace les
 * bords ; mais si c'est une trace noire sur du peint en blanc, Trace Edges
 * rend la sélection transparente ».
 *
 * La cause : « posé » ne regardait que l'alpha. Sur du blanc OPAQUE, tous
 * les pixels sont posés — bloc plein, aucun bord, tout se vide. Le même
 * défaut que celui du crayon, corrigé la veille, dont le jumeau était resté
 * ici.
 *
 * Les images font quelques pixels et se lisent à l'œil : c'est le seul
 * format où une erreur d'un pixel se VOIT.
 */
#include "hc_pixels.h"
#include <stdio.h>

#define W 8
#define H 6
#define SPP 4
#define BPR (W * SPP)

static unsigned char img[H * BPR];

static void efface(void)        { memset(img, 0, sizeof img); }
static unsigned char *px(int x, int y) { return HCP_PX(img, BPR, SPP, x, y); }

static void pose(int x, int y, unsigned char r, unsigned char g,
                 unsigned char b, unsigned char a)
{ unsigned char *p = px(x, y); p[0]=r; p[1]=g; p[2]=b; p[3]=a; }

/* '#' encre, '.' vide, 'o' fond opaque (blanc), '?' autre chose */
static void montre(const char *titre)
{
    printf("   %s\n", titre);
    for (int y = 0; y < H; y++) {
        printf("      ");
        for (int x = 0; x < W; x++) {
            unsigned char *p = px(x, y);
            char c;
            if (p[3] == 0)                              c = '.';
            else if (p[0]==0   && p[1]==0   && p[2]==0) c = '#';
            else if (p[0]==255 && p[1]==255 && p[2]==255) c = 'o';
            else                                        c = '?';
            putchar(c);
        }
        putchar('\n');
    }
}

/* Un carré plein de 4x4, en (2,1). */
static void carre_sur_vide(void)
{
    efface();
    for (int y = 1; y <= 4; y++)
        for (int x = 2; x <= 5; x++) pose(x, y, 0, 0, 0, 255);
}

/* Le même carré, mais posé sur un fond BLANC OPAQUE partout. */
static void carre_sur_blanc(void)
{
    efface();
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) pose(x, y, 255, 255, 255, 255);
    for (int y = 1; y <= 4; y++)
        for (int x = 2; x <= 5; x++) pose(x, y, 0, 0, 0, 255);
}

/* Le crayon : on compte combien de fois chaque pixel est posé. */
enum { CV_L = 24, CV_H = 13 };
static int crayon_vu[CV_H][CV_L];
static void crayon_note(void *ctx, int x, int y)
{
    (void)ctx;
    if (x >= 0 && x < CV_L && y >= 0 && y < CV_H) crayon_vu[y][x]++;
}

int main(void)
{
    printf("=== 1. Trace Edges sur du NOIR SUR TRANSPARENT ===\n");
    printf("   (le cas qui marchait déjà)\n");
    hcp_fond_pose(0, 255, 255, 255);
    carre_sur_vide();
    montre("avant :");
    hcp_trace_edges(img, BPR, SPP, W, H, 0, 0, W-1, H-1, NULL, 0);
    montre("après : un contour creux");

    printf("=== 2. Trace Edges sur du NOIR SUR BLANC OPAQUE ===\n");
    printf("   (le cas signalé : tout devenait transparent)\n");
    hcp_fond_pose(1, 255, 255, 255);
    carre_sur_blanc();
    montre("avant :");
    hcp_trace_edges(img, BPR, SPP, W, H, 0, 0, W-1, H-1, NULL, 0);
    montre("après : le même contour, et l'intérieur repeint en fond");

    printf("=== 3. ce que « retirer » laisse, selon le mode ===\n");
    hcp_fond_pose(0, 255, 255, 255);
    carre_sur_vide();
    hcp_trace_edges(img, BPR, SPP, W, H, 0, 0, W-1, H-1, NULL, 0);
    montre("transparent : l'intérieur redevient vide");

    printf("=== 4. Invert : le vide noircit, l'encre s'efface ===\n");
    printf("   (inverser du blanc donne du noir, comme chez HyperCard)\n");
    hcp_fond_pose(0, 255, 255, 255);
    carre_sur_vide();
    hcp_invert(img, BPR, SPP, W, H, 2, 1, 5, 4, NULL, 0);
    montre("le carré inversé sur lui-même :");

    printf("=== 5. Flip horizontal : un coin marqué doit changer de côté ===\n");
    efface();
    pose(1, 1, 0, 0, 0, 255);
    hcp_flip(img, BPR, SPP, W, H, 0, 0, W-1, H-1, 1);
    montre("le point est passé à droite :");

    printf("=== 6. Flip vertical ===\n");
    efface();
    pose(1, 1, 0, 0, 0, 255);
    hcp_flip(img, BPR, SPP, W, H, 0, 0, W-1, H-1, 0);
    montre("le point est passé en bas :");

    printf("=== 7. Rotation : un rectangle 4x2 devient 2x4, même centre ===\n");
    efface();
    for (int y = 2; y <= 3; y++)
        for (int x = 2; x <= 5; x++) pose(x, y, 0, 0, 0, 255);
    montre("avant :");
    {
        int nx0, ny0, nx1, ny1;
        hcp_rotate(img, BPR, SPP, W, H, 2, 2, 5, 3, 1, &nx0, &ny0, &nx1, &ny1);
        montre("après :");
        printf("      la sélection devient %d,%d - %d,%d\n", nx0, ny0, nx1, ny1);
    }

    printf("=== 8. Darken et Lighten sont ALÉATOIRES ===\n");
    printf("   (un pixel sur huit, tiré au sort : on ne mesure donc que le\n");
    printf("    SENS — darken ajoute de l'encre, lighten en retire — et non\n");
    printf("    quels pixels. Un golden sur un tirage serait un golden sur\n");
    printf("    l'implémentation de rand, pas sur la nôtre.)\n");
    srand(1);
    efface();
    int avant = 0, apres = 0;
    hcp_darken(img, BPR, SPP, W, H, 0, 0, W-1, H-1, NULL, 0);
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++)
        if (hcp_pose(px(x, y), SPP)) apres++;
    printf("   darken sur une image vide : %d posés au départ, %d après\n",
           avant, apres);

    hcp_fond_pose(0, 255, 255, 255);
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++)
        pose(x, y, 0, 0, 0, 255);
    avant = W * H; apres = 0;
    hcp_lighten(img, BPR, SPP, W, H, 0, 0, W-1, H-1, NULL, 0);
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++)
        if (hcp_pose(px(x, y), SPP)) apres++;
    printf("   lighten sur une image pleine : %d posés au départ, %d après\n",
           avant, apres);

    printf("=== 9. « posé » : les trois réponses ===\n");
    hcp_fond_pose(1, 255, 255, 255);
    efface();
    pose(0, 0, 0, 0, 0, 255);          /* encre    */
    pose(1, 0, 255, 255, 255, 255);    /* fond     */
    pose(2, 0, 128, 0, 0, 255);        /* couleur  */
    printf("   noir opaque      : %d\n", hcp_pose(px(0,0), SPP));
    printf("   blanc opaque     : %d   (le fond n'est pas de l'encre)\n",
           hcp_pose(px(1,0), SPP));
    printf("   rouge sombre     : %d   (une couleur EST de l'encre)\n",
           hcp_pose(px(2,0), SPP));
    printf("   transparent      : %d\n", hcp_pose(px(3,0), SPP));

    printf("=== 10. le remplissage au motif ===\n");
    printf("   (touché ici parce que ce harnais inclut tout hc_pixels.h :\n");
    printf("    une fonction jamais appelée est une fonction jamais vue)\n");
    {
        static const unsigned char damier[8] =
            { 0xAA, 0x55, 0xAA, 0x55, 0xAA, 0x55, 0xAA, 0x55 };
        hcp_fond_pose(0, 255, 255, 255);
        efface();
        hcp_remplit(img, BPR, SPP, W, H, 1, 1, 6, 4, NULL, 0,
                    damier, 0, 0, 0, 255, 255, 255, 255, 1);
        montre("un damier, fond transparent :");
    }

    printf("=== 11. Flatten Colors : des aplats ===\n");
    printf("   (A, B… : une couleur par lettre, dans l'ordre où elle paraît ;\n");
    printf("    '.' le vide)\n");
    {
        efface();
        /* À gauche des rouges voisins, à droite des verts voisins, un point
         * bleu égaré dans les rouges, et un trou transparent en (7,5). */
        for (int y = 0; y < H; y++)
            for (int x = 0; x < W; x++) {
                int k = (x * 7 + y * 13) % 20;
                if (x < 4) pose(x, y, (unsigned char)(200 + k), (unsigned char)(20 + k), 30, 255);
                else       pose(x, y, 30, (unsigned char)(180 + k), (unsigned char)(40 + k), 255);
            }
        pose(1, 2, 20, 30, 230, 255);          /* le point égaré */
        pose(7, 5, 0, 0, 0, 0);                /* le vide */
        pose(6, 0, 30, 190, 50, 128);          /* un pixel à moitié transparent */
        /* Trois aplats : le bleu aurait le sien, et le nettoyage le rend
         * aux rouges qui l'entourent. */
        hcp_aplats(img, BPR, SPP, W, H, 0, 0, W-1, H-1, NULL, 0, 3);
        unsigned char vus[16][3]; int nv = 0;
        for (int y = 0; y < H; y++) {
            printf("      ");
            for (int x = 0; x < W; x++) {
                unsigned char *p = px(x, y);
                if (p[3] == 0) { putchar('.'); continue; }
                int i = 0;
                while (i < nv && memcmp(vus[i], p, 3)) i++;
                if (i == nv && nv < 16) { memcpy(vus[nv], p, 3); nv++; }
                putchar('A' + i);
            }
            putchar('\n');
        }
        printf("   %d couleurs ; A = %d,%d,%d ; B = %d,%d,%d\n", nv,
               vus[0][0], vus[0][1], vus[0][2], vus[1][0], vus[1][1], vus[1][2]);
        printf("   l'alpha du pixel à moitié transparent : %d (128 attendu)\n", px(6, 0)[3]);
    }

    printf("=== 12. la brosse lisse, sous Antialiasing ===\n");
    printf("   ('#' plein, '+' bord partiel, '.' vide ; encre noire opaque, motif plein)\n");
    {
        enum { LW = 16, LH = 12 };
        static unsigned char grand[LH * LW * 4];
        static const unsigned char plein[8] = { 255, 255, 255, 255, 255, 255, 255, 255 };
        const char *titres[3] = { "la ronde 8 posée en (8,6), sans bouger :",
                                  "la ronde 4 tirée de (3,3) à (12,8) :",
                                  "le point (brosse 0) : pas de forme lisse" };
        for (int k = 0; k < 3; k++) {
            memset(grand, 0, sizeof grand);
            int r = k == 0 ? hcp_brosse_lisse(grand, LW * 4, 4, LW, LH, 8, 6, 8, 6, 5, plein, 0, 0, 0, 255, 255, 255, 255, 1)
                  : k == 1 ? hcp_brosse_lisse(grand, LW * 4, 4, LW, LH, 3, 3, 12, 8, 4, plein, 0, 0, 0, 255, 255, 255, 255, 1)
                           : hcp_brosse_lisse(grand, LW * 4, 4, LW, LH, 8, 6, 8, 6, 0, plein, 0, 0, 0, 255, 255, 255, 255, 1);
            printf("   %s (rend %d)\n", titres[k], r);
            if (k == 2) continue;
            for (int y = 0; y < LH; y++) {
                printf("      ");
                for (int x = 0; x < LW; x++) {
                    int a = grand[(y * LW + x) * 4 + 3];
                    putchar(a == 255 ? '#' : a ? '+' : '.');
                }
                putchar('\n');
            }
        }
    }

    printf("=== 13. le crayon à la taille de trait ===\n");
    printf("   (le nombre de fois que chaque pixel est posé : jamais plus d'une)\n");
    for (int n = 1; n <= 4; n++) {
        memset(crayon_vu, 0, sizeof crayon_vu);
        hcp_crayon(3, 2, 3, 2, n, 0, crayon_note, NULL);          /* le clic */
        hcp_crayon(3, 2, 12, 2, n, 1, crayon_note, NULL);         /* puis il glisse */
        hcp_crayon(12, 2, 18, 8, n, 1, crayon_note, NULL);
        printf("   taille %d :\n", n);
        for (int y = 0; y < CV_H; y++) {
            printf("      ");
            for (int x = 0; x < CV_L; x++) putchar(crayon_vu[y][x] ? '0' + crayon_vu[y][x] : '.');
            putchar('\n');
        }
    }

    printf("=== 14. la courbe souple par les points (Smooth Polygon) ===\n");
    {
        static const double X[] = { 60, 120, 180, 240, 300 }, Y[] = { 150, 60, 150, 60, 150 };
        static const double LX[] = { 50, 100, 50, 0, 52 }, LY[] = { 0, 50, 100, 50, 1 };
        static double sx[8192], sy[8192];
        unsigned char coin[5] = { 0 }, tous[5] = { 1, 1, 1, 1, 1 };
        for (int k = 0; k < 5; k++) {
            int ferme = k == 1;
            const char *titre[] = { "ouverte", "fermée", "tout en coins", "un losange qui revient au départ",
                                    "la même, en vingt points au plus" };
            const double *x = k >= 3 ? LX : X, *y = k >= 3 ? LY : Y;
            int n = hcp_souple(x, y, k == 2 ? tous : coin, 5, &ferme, sx, sy, k == 4 ? 20 : 8192);
            int passe = 0;
            for (int i = 0; i < 5; i++)
                for (int j = 0; j < n; j++)
                    if (hypot(sx[j] - x[i], sy[j] - y[i]) < 1e-6) { passe++; break; }
            printf("   %s : %d points, fermée %d, passe par %d sommets sur 5\n", titre[k], n, ferme, passe);
            printf("      au quart (%.2f,%.2f), à la fin (%.2f,%.2f)\n", sx[n/4], sy[n/4], sx[n-1], sy[n-1]);
        }
        int ferme = 0;
        double ax[] = { 5, 9, 5 }, ay[] = { 5, 9, 5 };      /* pleine, le dernier sur le premier */
        int plein = 1, n3 = hcp_souple(ax, ay, NULL, 3, &plein, sx, sy, 8192);
        printf("   un aller-retour fermé : %d points, aucun hors des nombres : %d\n", n3, sx[n3-1] == sx[n3-1]);
        double dx[2] = { 3, 9 }, dy[2] = { 4, 9 };
        printf("   deux points : %d ; un seul : %d\n", hcp_souple(dx, dy, NULL, 2, &ferme, sx, sy, 10),
               hcp_souple(dx, dy, NULL, 1, &ferme, sx, sy, 10));
    }
    return 0;
}
