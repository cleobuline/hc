//
//  graphics.m — fonctions de dessin bitmap
//

#import "graphics.h"
#include "hc_pixels.h"   /* le calcul des transformations du menu Paint */
#import "HCpalettes.h"    // brush_bit
#import "HCpaint.h"
#import "HCview.h"     /* hcv_texte */
     // flushPaintToKernel : l'interface complete, la
                          // declaration anticipee de HCglobals.h ne suffit pas

static const unsigned char PATTERNS[38][8] = {
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00},   /* 19  blanc     */
    {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF},   /*  0  noir      */
    {0xDD,0xFF,0x77,0xFF,0xDD,0xFF,0x77,0xFF},   /*  1  87.5%     */
    {0xDD,0x77,0xDD,0x77,0xDD,0x77,0xDD,0x77},   /*  2  75%       */
    {0xAA,0x55,0xAA,0x55,0xAA,0x55,0xAA,0x55},   /*  3  50%       */
    {0x55,0xFF,0x55,0xFF,0x55,0xFF,0x55,0xFF},   /*  4            */
    {0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA},   /*  5  lignes V  */
    {0xEE,0xDD,0xBB,0x77,0xEE,0xDD,0xBB,0x77},   /*  6  diagonale */
    {0x88,0x88,0x88,0x88,0x88,0x88,0x88,0x88},   /*  7            */
    {0xB1,0x30,0x03,0x1B,0xD8,0xC0,0x0C,0x8D},   /*  8            */
    {0x80,0x10,0x02,0x20,0x01,0x08,0x40,0x04},   /*  9            */
    {0xFF,0x88,0x88,0x88,0xFF,0x88,0x88,0x88},   /* 10  grille    */
    {0xFF,0x80,0x80,0x80,0xFF,0x08,0x08,0x08},   /* 11  briques   */
    {0x80,0x00,0x00,0x00,0x00,0x00,0x00,0x00},   /* 12  1.5%      */
    {0x80,0x40,0x20,0x00,0x02,0x04,0x08,0x00},   /* 13            */
    {0x82,0x44,0x39,0x44,0x82,0x01,0x01,0x01},   /* 14            */
    {0xF8,0x74,0x22,0x47,0x8F,0x17,0x22,0x71},   /* 15  vannerie  */
    {0x55,0xA0,0x40,0x40,0x55,0x0A,0x04,0x04},   /* 16            */
    {0x20,0x50,0x88,0x88,0x88,0x88,0x05,0x02},   /* 17            */
    {0xBF,0x00,0xBF,0xBF,0xB0,0xB0,0xB0,0xB0},   /* 18            */
    {0x80,0x00,0x08,0x00,0x80,0x00,0x08,0x00},   /* 20  6%        */
    {0x88,0x00,0x22,0x00,0x88,0x00,0x22,0x00},   /* 21  12%       */
    {0x88,0x22,0x88,0x22,0x88,0x22,0x88,0x22},   /* 22  25%       */
    {0xAA,0x00,0xAA,0x00,0xAA,0x00,0xAA,0x00},   /* 23            */
    {0xFF,0x00,0xFF,0x00,0xFF,0x00,0xFF,0x00},   /* 24  lignes H  */
    {0x11,0x22,0x44,0x88,0x11,0x22,0x44,0x88},   /* 25  diagonale */
    {0xFF,0x00,0x00,0x00,0xFF,0x00,0x00,0x00},   /* 26            */
    {0x01,0x02,0x04,0x08,0x10,0x20,0x40,0x80},   /* 27  diagonale */
    {0xAA,0x00,0x80,0x00,0x88,0x00,0x80,0x00},   /* 28            */
    {0xFF,0x80,0x80,0x80,0x80,0x80,0x80,0x80},   /* 29            */
    {0x08,0x1C,0x22,0xC1,0x80,0x01,0x02,0x04},   /* 30            */
    {0x88,0x14,0x22,0x41,0x88,0x00,0xAA,0x00},   /* 31            */
    {0x40,0xA0,0x00,0x00,0x04,0x0A,0x00,0x00},   /* 32            */
    {0x03,0x84,0x48,0x30,0x0C,0x02,0x01,0x01},   /* 33            */
    {0x80,0x80,0x41,0x3E,0x08,0x08,0x14,0xE3},   /* 34  poisson   */
    {0x10,0x20,0x54,0xAA,0xFF,0x02,0x04,0x08},   /* 35  fleche    */
    {0x77,0x89,0x8F,0x8F,0x77,0x98,0xF8,0xF8},   /* 36  tissage   */
    {0x00,0x08,0x14,0x2A,0x55,0x2A,0x14,0x08},   /* 37  losanges  */
};

// modifié #define NUM_PATTERNS (int)(sizeof(PATTERNS)/sizeof(PATTERNS[0]))



int pattern_bit(int pat, int x, int y) {
    unsigned char row = PATTERNS[pat][y & 7];
    return (row >> (7 - (x & 7))) & 1;
}

/* ---- Couleur d'encre et de fond, pour les fonctions qui ecrivent le pixel ----
 *
 * Les fonctions a contexte (paint_stroke, paint_shape) posent simplement
 * [gInkColor setStroke]. Celles qui touchent le pixel directement ont besoin
 * des composantes, et il serait absurde de les recalculer a chaque point : on
 * les extrait une fois par appel, dans des variables locales.
 *
 * Le passage par sRGB est obligatoire : une couleur nommee ([NSColor
 * blackColor]) ou issue d'un catalogue n'a pas de composantes tant qu'on ne
 * l'a pas convertie, et getRed:… leve sur elle.
 *
 * Le repli sur noir et blanc couvre le cas ou hc_colors_init() n'a pas encore
 * tourne — le dessin retombe alors exactement sur le comportement d'avant. */
static void color_rgb(NSColor *c, NSColor *repli,
                      unsigned char *r, unsigned char *g, unsigned char *b,
                      int *a)
{
    if (a) *a = 255;
    if (!c) c = repli;
    NSColor *s = [c colorUsingColorSpace:[NSColorSpace sRGBColorSpace]];
    if (!s) s = [repli colorUsingColorSpace:[NSColorSpace sRGBColorSpace]];
    if (!s) { *r = *g = *b = 0; return; }
    CGFloat rr = 0, gg = 0, bb = 0, aa = 1;
    [s getRed:&rr green:&gg blue:&bb alpha:&aa];
    *r = (unsigned char)(rr * 255.0 + 0.5);
    *g = (unsigned char)(gg * 255.0 + 0.5);
    *b = (unsigned char)(bb * 255.0 + 0.5);
    /* L'OPACITÉ de l'encre, qui n'était pas lue jusqu'ici : « set the
     * paintColor to "255,0,0,128" » la pose dans gInkColor, et c'est PUT_INK
     * qui en fait un lavis. Le fond, lui, reste toujours opaque — un fond à
     * moitié transparent n'est pas un fond. */
    if (a) *a = (int)(aa * 255.0 + 0.5);
}

/* Les six composantes, a declarer en tete des fonctions a pixel. Un macro
 * plutot que six lignes recopiees cinq fois : la moindre divergence entre
 * deux copies donnerait un outil qui ne peint pas comme les autres. */
#define INK_RGB_LOCALS \
    unsigned char ir_, ig_, ib_, br_, bg_, bb_; \
    int ia_; \
    color_rgb(gInkColor,  [NSColor blackColor], &ir_, &ig_, &ib_, &ia_); \
    color_rgb(gBackColor, [NSColor whiteColor], &br_, &bg_, &bb_, NULL)

/* Poser l'encre. Franche si elle est opaque — le cas de toujours, et le
 * chemin rapide —, mélangée sinon : voir hcp_melange. C'est ce qui fait
 * qu'une encre à moitié transparente CHARGE quand on repasse dessus, au lieu
 * de rester à moitié. */
#define PUT_INK(px)  do {                                          \
    if (ia_ >= 255) { (px)[0]=ir_; (px)[1]=ig_; (px)[2]=ib_;        \
                      if (spp>=4) (px)[3]=255; }                    \
    else hcp_melange((px), (int)spp, ir_, ig_, ib_, ia_);           \
} while (0)
#define PUT_BACK(px) do { (px)[0]=br_; (px)[1]=bg_; (px)[2]=bb_; \
                          if (spp>=4) (px)[3]=255; } while (0)

void dither_region(NSBitmapImageRep *rep, int x0, int y0, int x1, int y1,
                          NSPoint *poly, int npoly)
{
    if (!rep) return;
    if ([rep bitsPerSample] != 8 || [rep samplesPerPixel] < 3) return;
    int W = (int)[rep pixelsWide], H = (int)[rep pixelsHigh];
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 >= W) x1 = W-1;
    if (y1 >= H) y1 = H-1;
    int w = x1-x0+1, h = y1-y0+1;
    if (w < 1 || h < 1) return;

    unsigned char *data = [rep bitmapData];
    if (!data) return;
    NSInteger bpr = [rep bytesPerRow], spp = [rep samplesPerPixel];

    double *lum = calloc((size_t)w*h, sizeof(double));
    unsigned char *use = calloc((size_t)w*h, 1);
    if (!lum || !use) { free(lum); free(use); return; }

    // luminance des pixels concernes
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            int gx = x0+x, gy = y0+y;
            unsigned char *px = data + gy*bpr + gx*spp;
            unsigned char a = (spp>=4) ? px[3] : 255;
            if (a == 0) continue;                    // transparent : intact
            if (poly && npoly >= 3) {
                int inside = 0;
                for (int i=0, j=npoly-1; i<npoly; j=i++) {
                    double yi=poly[i].y, yj=poly[j].y, xi=poly[i].x, xj=poly[j].x;
                    if (((yi>gy)!=(yj>gy)) && (gx < (xj-xi)*(gy-yi)/(yj-yi)+xi))
                        inside = !inside;
                }
                if (!inside) continue;               // hors polygone : intact
            }
            use[(size_t)y*w+x] = 1;
            lum[(size_t)y*w+x] = 0.299*px[0] + 0.587*px[1] + 0.114*px[2];
        }
    }

    // diffusion d'erreur
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            if (!use[(size_t)y*w+x]) continue;
            double old = lum[(size_t)y*w+x];
            double nv  = (old < 128.0) ? 0.0 : 255.0;
            double err = old - nv;
            lum[(size_t)y*w+x] = nv;
            if (x+1 < w && use[(size_t)y*w+x+1])          lum[(size_t)y*w+x+1]     += err * 7.0/16.0;
            if (y+1 < h) {
                if (x > 0 && use[(size_t)(y+1)*w+x-1])    lum[(size_t)(y+1)*w+x-1] += err * 3.0/16.0;
                if (use[(size_t)(y+1)*w+x])               lum[(size_t)(y+1)*w+x]   += err * 5.0/16.0;
                if (x+1 < w && use[(size_t)(y+1)*w+x+1])  lum[(size_t)(y+1)*w+x+1] += err * 1.0/16.0;
            }
        }
    }

    // ecriture en noir ou blanc pur
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            if (!use[(size_t)y*w+x]) continue;
            unsigned char *px = data + (y0+y)*bpr + (x0+x)*spp;
            unsigned char v = (lum[(size_t)y*w+x] < 128.0) ? 0 : 255;
            px[0]=v; px[1]=v; px[2]=v;
            if (spp>=4) px[3]=255;
        }
    }
    free(lum); free(use);
}
// remplit l'intérieur d'une forme (rect ou ovale) avec le motif + encre courants

void fill_shape(NSBitmapImageRep *rep, HCTool tool, NSPoint a, NSPoint b) {
    if (!rep) return;

    /* Les formes polygonales passent par le remplissage de polygone, avec les
     * sommets qui ont servi au CONTOUR. Une seule définition de la forme, donc
     * pas de liseré entre le trait et l'intérieur. */
    {
        NSPoint som[HC_FORME_SOMMETS_MAX];
        int nsom = shape_sommets(tool, a, b, som, HC_FORME_SOMMETS_MAX);
        if (nsom >= 3) { fill_freeform(rep, som, nsom); return; }
    }

    int W = (int)[rep pixelsWide];
    int H = (int)[rep pixelsHigh];
    unsigned char *data = [rep bitmapData];
    if (!data) return;
    NSInteger bpr = [rep bytesPerRow];
    NSInteger spp = [rep samplesPerPixel];

    int x0 = (int)MIN(a.x, b.x), x1 = (int)MAX(a.x, b.x);
    int y0 = (int)MIN(a.y, b.y), y1 = (int)MAX(a.y, b.y);
    if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0;
    if (x1 >= W) x1 = W-1; if (y1 >= H) y1 = H-1;

    // centre et demi-axes pour l'ovale
    double cx = (x0 + x1) / 2.0, cy = (y0 + y1) / 2.0;
    double rx = (x1 - x0) / 2.0, ry = (y1 - y0) / 2.0;

    INK_RGB_LOCALS;

    for (int y = y0; y <= y1; y++) {
        for (int x = x0; x <= x1; x++) {
            // pour l'ovale, ne remplir que l'intérieur de l'ellipse
            if (tool == TOOL_OVAL) {
                if (rx < 1 || ry < 1) continue;
                double dx = (x - cx) / rx, dy = (y - cy) / ry;
                if (dx*dx + dy*dy > 1.0) continue;   // hors de l'ellipse
            }
            // (pour TOOL_RECT, tout le rectangle est rempli)

            unsigned char *px = data + y*bpr + x*spp;
            if (pattern_bit(gPattern, x, y)) {
                PUT_INK(px);                   // trait du motif : l'encre
            } else {
                if (gInk == INK_ERASE) {
                    px[0]=0; px[1]=0; px[2]=0;
                    if (spp>=4) px[3]=0;       // efface
                } else if (gTransparentBg) {
                    continue;                  // laisser intact
                } else {
                    PUT_BACK(px);              // fond opaque
                }
            }
        }
    }
}
// dessine une forme libre (contour fermé) à partir d'une liste de points

void paint_freeform(NSBitmapImageRep *rep, NSPoint *pts, int n, CGFloat width,
                    int ferme) {
    if (!rep || n < 2) return;
    if (width <= 0) return;   // épaisseur 0 : pas de contour

    NSGraphicsContext *ctx = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
    if (!ctx) return;
    [NSGraphicsContext saveGraphicsState];
    [NSGraphicsContext setCurrentContext:ctx];
    [ctx setShouldAntialias:gAntialias];   /* gAntialias : le menu Options */

    CGFloat H = [rep pixelsHigh];
    NSAffineTransform *flip = [NSAffineTransform transform];
    [flip translateXBy:0 yBy:H];
    [flip scaleXBy:1 yBy:-1];
    [flip concat];

    if (gInk == INK_ERASE) {
        CGContextSetBlendMode([ctx CGContext], kCGBlendModeClear);
        [[NSColor blackColor] setStroke];
    } else if (gInk == INK_WHITE) {
        [(gBackColor ? gBackColor : [NSColor whiteColor]) setStroke];
    } else {
        [(gInkColor ? gInkColor : [NSColor blackColor]) setStroke];
    }

    NSBezierPath *path = [NSBezierPath bezierPath];
    [path moveToPoint:pts[0]];
    for (int i = 1; i < n; i++)
        [path lineToPoint:pts[i]];
    if (ferme) [path closePath];   // relie au premier point : voir graphics.h
    [path setLineWidth:width];
    [path stroke];

    [NSGraphicsContext restoreGraphicsState];
}


/* LE RAYON DES COINS du rectangle arrondi, en pixels.
 *
 * HyperCard en avait un fixe, celui des boutons du Système 6. Huit est le
 * choix qui lui ressemble ; c'est une décision d'allure, pas une mesure, et
 * elle est écrite ici plutôt que dispersée dans le calcul. Il se rabat à la
 * moitié du plus petit côté, sans quoi un rectangle plat verrait ses coins
 * se croiser et la forme se retournerait. */
#define HC_COIN_RAYON 8

/* Combien de segments par quart de tour. Huit suffit : à l'échelle 1 les
 * marches sont d'un pixel, et FatBits montre de toute façon le pixel. */
#define HC_COIN_PAS   8

int poly_sommets(int cotes, NSPoint centre, NSPoint vers,
                 NSPoint *out, int max)
{
    if (!out || max < 3) return 0;
    int n = cotes;
    if (n < 3)   n = 3;
    if (n > 50)  n = 50;
    if (n > max) n = max;
    double dx = vers.x - centre.x, dy = vers.y - centre.y;
    double r  = sqrt(dx*dx + dy*dy);
    if (r < 1) return 0;
    double a0 = atan2(dy, dx);
    for (int i = 0; i < n; i++) {
        double t = a0 + 2.0 * M_PI * i / n;
        out[i] = NSMakePoint(centre.x + r * cos(t), centre.y + r * sin(t));
    }
    return n;
}

int shape_sommets(HCTool tool, NSPoint a, NSPoint b, NSPoint *out, int max)
{
    if (!out || max < 3) return 0;

    if (tool == TOOL_REGPOLY) {
        /* CENTRE AU POINT DE DÉPART, rayon jusqu'au point courant, et le
         * premier sommet pointe VERS le curseur : le polygone tourne donc
         * avec le geste. C'est notre choix — je ne sais pas reproduire de
         * mémoire ce que faisait exactement HyperCard, et une fidélité
         * inventée vaut moins qu'une décision assumée. */
        return poly_sommets(gPolySides, a, b, out, max);
    }

    if (tool == TOOL_ROUNDRECT) {
        double x0 = MIN(a.x, b.x), x1 = MAX(a.x, b.x);
        double y0 = MIN(a.y, b.y), y1 = MAX(a.y, b.y);
        double w = x1 - x0, h = y1 - y0;
        if (w < 1 || h < 1) return 0;
        double r = HC_COIN_RAYON;
        if (r > w / 2) r = w / 2;
        if (r > h / 2) r = h / 2;

        /* LES QUATRE ARCS, chacun balayant +90°, dans un ordre tel que
         * chaque arc FINISSE là où le suivant commence.
         *
         * La première version les faisait tourner à l'envers : les arcs se
         * croisaient et la forme sortait en nœud papillon. Trouvé en
         * rastérisant la même construction pour en faire l'icône de la
         * palette — un dessin de 32×32 qu'on REGARDE dit en une seconde ce
         * qu'aucune relecture ne m'avait dit. C'est le seul test que cette
         * géométrie pouvait recevoir ici, et il a servi. */
        const double cx[4] = { x1 - r, x1 - r, x0 + r, x0 + r };
        const double cy[4] = { y0 + r, y1 - r, y1 - r, y0 + r };
        const double a0[4] = { -M_PI_2, 0.0, M_PI_2, M_PI };

        int n = 0;
        for (int c = 0; c < 4; c++) {
            for (int i = 0; i <= HC_COIN_PAS && n < max; i++) {
                double t = a0[c] + M_PI_2 * i / HC_COIN_PAS;
                out[n++] = NSMakePoint(cx[c] + r * cos(t), cy[c] + r * sin(t));
            }
        }
        return n;
    }

    return 0;
}

void paint_shape(NSBitmapImageRep *rep, HCTool tool, NSPoint a, NSPoint b, NSColor *color, CGFloat width) {
    if (!rep) return;
    if (width <= 0 && tool != TOOL_LINE) return;   // épaisseur 0 : pas de contour (sauf ligne)
    if (width <= 0) width = 1;                       // une ligne garde au moins 1

    NSGraphicsContext *ctx = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
    if (!ctx) return;
    [NSGraphicsContext saveGraphicsState];
    [NSGraphicsContext setCurrentContext:ctx];
    [ctx setShouldAntialias:gAntialias];   /* gAntialias : le menu Options */

    CGFloat H = [rep pixelsHigh];
    NSAffineTransform *flip = [NSAffineTransform transform];
    [flip translateXBy:0 yBy:H];
    [flip scaleXBy:1 yBy:-1];
    [flip concat];

    // encre : voir paint_stroke, meme logique
    if (gInk == INK_ERASE) {
        CGContextSetBlendMode([ctx CGContext], kCGBlendModeClear);
        [[NSColor blackColor] setStroke];
    } else if (gInk == INK_WHITE) {
        [(gBackColor ? gBackColor : [NSColor whiteColor]) setStroke];
    } else {
        [(gInkColor ? gInkColor : [NSColor blackColor]) setStroke];
    }
    (void)color;   /* le parametre reste pour la signature ; ce sont les
                    * globales qui gouvernent, comme pour l'outil texte */

    NSBezierPath *path = [NSBezierPath bezierPath];
    NSRect box = NSMakeRect(MIN(a.x,b.x), MIN(a.y,b.y), fabs(b.x-a.x), fabs(b.y-a.y));
    NSPoint som[HC_FORME_SOMMETS_MAX];
    int nsom = shape_sommets(tool, a, b, som, HC_FORME_SOMMETS_MAX);
    if (nsom >= 3) {
        [path moveToPoint:som[0]];
        for (int i = 1; i < nsom; i++) [path lineToPoint:som[i]];
        [path closePath];
    } else if (tool == TOOL_LINE) {
        [path moveToPoint:a];
        [path lineToPoint:b];
    } else if (tool == TOOL_RECT) {
        path = [NSBezierPath bezierPathWithRect:box];
    } else if (tool == TOOL_OVAL) {
        path = [NSBezierPath bezierPathWithOvalInRect:box];
    }
    [path setLineWidth:width];
    [path stroke];

    [NSGraphicsContext restoreGraphicsState];
}
// remplit la zone connexe autour de (sx,sy) avec du noir.
// Approche itérative avec une pile explicite (pas de récursion : robuste sur grandes zones).

void flood_fill(NSBitmapImageRep *rep, int sx, int sy) {
    if (!rep) return;
    int W = (int)[rep pixelsWide];
    int H = (int)[rep pixelsHigh];
    if (sx < 0 || sx >= W || sy < 0 || sy >= H) return;

    unsigned char *data = [rep bitmapData];
    if (!data) return;
    NSInteger bpr = [rep bytesPerRow];
    NSInteger spp = [rep samplesPerPixel];

    #define PIX(x,y) (data + (y)*bpr + (x)*spp)

    unsigned char *sp = PIX(sx, sy);
    unsigned char sr = sp[0], sg = sp[1], sb = sp[2];
    unsigned char sa = (spp >= 4) ? sp[3] : 255;

    unsigned char *done = calloc((size_t)W * H, 1);
    if (!done) return;

    /* La pile du flot. Deux allocations qui n'étaient pas vérifiées, et un
     * realloc qui s'assignait à lui-même : en cas d'échec, l'ancien bloc
     * était perdu ET le pointeur devenait nul, si bien que la ligne suivante
     * — « xs[top]=… » — écrivait à l'adresse zéro. Un remplissage de grande
     * surface est précisément le moment où l'allocation peut refuser.
     *
     * Trouvé à l'audit, jamais déclenché : 4 096 points font 16 Ko, et il
     * faut une zone très découpée pour dépasser. Ce qui ne le rend pas moins
     * faux. */
    int cap = 4096, top = 0;
    int *xs = malloc(sizeof(int)*cap);
    int *ys = malloc(sizeof(int)*cap);
    if (!xs || !ys) { free(xs); free(ys); free(done); return; }
    xs[top]=sx; ys[top]=sy; top++;

    INK_RGB_LOCALS;

    while (top > 0) {
        top--;
        int x = xs[top], y = ys[top];
        if (x < 0 || x >= W || y < 0 || y >= H) continue;
        if (done[y*W + x]) continue;
        done[y*W + x] = 1;

        unsigned char *px = PIX(x, y);
        unsigned char a = (spp >= 4) ? px[3] : 255;

        /* Tolérance ZÉRO : seuls les pixels strictement identiques au point
         * de départ sont remplis.
         *
         * La tolérance de 40 laissait le flot traverser les motifs déjà
         * posés — une part remplie a des pixels de fond identiques au vide
         * des parts voisines, donc le seau franchissait les traits et le
         * camembert entier virait au gris. HyperCard travaillait en 1 bit,
         * où la question ne se posait pas : un pixel est noir ou blanc. */
        if (px[0] != sr || px[1] != sg || px[2] != sb || a != sa)
            continue;   // frontière : tout ce qui diffère arrête le flot

        if (pattern_bit(gPattern, x, y)) {
            PUT_INK(px);                          // trait du motif : l'encre
        } else {
            if (gInk == INK_ERASE) {
                px[0]=0; px[1]=0; px[2]=0;
                if (spp>=4) px[3]=0;              // efface tout
            } else if (gTransparentBg) {
                /* fond : laisser intact */
            } else {
                PUT_BACK(px);                     // fond opaque
            }
        }

        if (top + 4 >= cap) {
            /* Par une variable intermédiaire : un realloc qui échoue rend
             * NULL sans libérer l'ancien bloc. S'assigner à soi-même perdait
             * donc la mémoire et le moyen de la rendre. En cas de refus on
             * s'arrête là : la zone est partiellement remplie, ce qui est
             * visible et rattrapable — contrairement à un plantage. */
            int nc = cap * 2;
            int *nxs = realloc(xs, sizeof(int)*(size_t)nc);
            int *nys = nxs ? realloc(ys, sizeof(int)*(size_t)nc) : NULL;
            if (!nxs || !nys) { if (nxs) xs = nxs; if (nys) ys = nys; break; }
            xs = nxs; ys = nys; cap = nc;
        }
        xs[top]=x+1; ys[top]=y; top++;
        xs[top]=x-1; ys[top]=y; top++;
        xs[top]=x; ys[top]=y+1; top++;
        xs[top]=x; ys[top]=y-1; top++;
    }
    #undef PIX

    free(done);
    free(xs);
    free(ys);
}
// applique la brosse en un point (coin haut-gauche centre sur cx,cy)

void brush_stamp(NSBitmapImageRep *rep, int cx, int cy) {
    int W = (int)[rep pixelsWide], H = (int)[rep pixelsHigh];
    unsigned char *data = [rep bitmapData];
    if (!data) return;
    NSInteger bpr = [rep bytesPerRow], spp = [rep samplesPerPixel];
    INK_RGB_LOCALS;
    for (int by = 0; by < 16; by++) {
        for (int bx = 0; bx < 16; bx++) {
            if (!brush_bit(gBrush, bx, by)) continue;
            int x = cx - 8 + bx, y = cy - 8 + by;
            if (x < 0 || x >= W || y < 0 || y >= H) continue;
            unsigned char *px = data + y*bpr + x*spp;
            if (gInk == INK_ERASE) {
                px[0]=0; px[1]=0; px[2]=0;
                if (spp>=4) px[3]=0;
            } else if (pattern_bit(gPattern, x, y)) {
                PUT_INK(px);                     // trait du motif : l'encre
            } else if (gTransparentBg) {
                continue;                        // fond : laisser intact
            } else {
                PUT_BACK(px);                    // fond opaque
            }
        }
    }
}

// trace un segment au pinceau

/* Réglages courants de l'aérographe, modifiés par son panneau de réglage. */
int gSprayRadius  = 8;
int gSprayDensity = 30;

/* ---- aérographe ----
 * Le spray ne pose pas une forme pleine comme le pinceau : il sème des points
 * isolés dans un disque, avec une densité faible. Repasser au même endroit
 * assombrit progressivement — c'est ce qui fait tout le caractère de l'outil,
 * et pourquoi il doit continuer à pulvériser quand la souris ne bouge PAS.
 *
 * La densité est volontairement basse (une trentaine de points par passe pour
 * un rayon de 8) : à forte densité on obtient un rond plein, c'est-à-dire un
 * pinceau, et l'effet de nuage disparaît.
 *
 * Le tirage est uniforme dans le DISQUE, pas dans le carré : tirer x et y
 * indépendamment concentrerait les points aux quatre coins. On tire donc un
 * angle et un rayon, ce dernier en racine pour que la surface soit couverte
 * uniformément — sans la racine, le centre serait bien plus dense que le bord. */
void spray_stamp(NSBitmapImageRep *rep, int cx, int cy, int radius, int density) {
    if (!rep) return;
    int W = (int)[rep pixelsWide], H = (int)[rep pixelsHigh];
    unsigned char *data = [rep bitmapData];
    if (!data) return;
    NSInteger bpr = [rep bytesPerRow], spp = [rep samplesPerPixel];
    if (radius < 1) radius = 1;

    /* L'aerographe ne peint jamais le fond (voir plus bas) : seule l'encre
     * lui sert. Le macro en declare deux, le compilateur ecarte l'inutile. */
    INK_RGB_LOCALS;

    for (int i = 0; i < density; i++) {
        double ang = ((double)arc4random_uniform(100000) / 100000.0) * 2.0 * M_PI;
        double rr  = sqrt((double)arc4random_uniform(100000) / 100000.0) * radius;
        int x = cx + (int)lround(cos(ang) * rr);
        int y = cy + (int)lround(sin(ang) * rr);
        if (x < 0 || x >= W || y < 0 || y >= H) continue;

        unsigned char *px = data + y*bpr + x*spp;
        if (gInk == INK_ERASE) {
            px[0]=0; px[1]=0; px[2]=0;
            if (spp>=4) px[3]=0;
        } else if (pattern_bit(gPattern, x, y)) {
            PUT_INK(px);
        }
        /* Hors motif on ne pose RIEN : contrairement au pinceau, l'aérographe
         * ne peint jamais le fond. Un nuage doit laisser voir ce qu'il y a
         * dessous, sinon repasser dessus effacerait le dessin au lieu de
         * l'assombrir. */
    }
}

/* Pulvérise le long d'un segment. Le pas de 2 pixels évite de recalculer un
 * nuage complet à chaque pixel d'une diagonale, ce qui saturerait le trait. */
void spray_stroke(NSBitmapImageRep *rep, NSPoint from, NSPoint to,
                  int radius, int density) {
    if (!rep) return;
    double dx = to.x - from.x, dy = to.y - from.y;
    double len = sqrt(dx*dx + dy*dy);
    int steps = (int)(len / 2.0);
    if (steps < 1) {
        spray_stamp(rep, (int)lround(from.x), (int)lround(from.y), radius, density);
        return;
    }
    for (int i = 0; i <= steps; i++) {
        double t = (double)i / steps;
        spray_stamp(rep, (int)lround(from.x + dx*t),
                         (int)lround(from.y + dy*t), radius, density);
    }
}

void brush_stroke(NSBitmapImageRep *rep, NSPoint from, NSPoint to) {
    if (!rep) return;
    int x0=(int)from.x, y0=(int)from.y, x1=(int)to.x, y1=(int)to.y;
    /* SOUS ANTIALIASING, les brosses rondes et obliques glissent en vraies
     * formes, aux bords lissés (hcp_brosse_lisse, hc_pixels.h) : voulu par
     * l'utilisatrice le 21 décembre. Les autres brosses, la gomme, et la
     * coche décochée gardent le tampon d'HyperCard ci-dessous. */
    if (gAntialias && gInk != INK_ERASE && [rep bitsPerSample] == 8
        && [rep samplesPerPixel] >= 3 && [rep bitmapData]) {
        INK_RGB_LOCALS;
        if (hcp_brosse_lisse([rep bitmapData], (long)[rep bytesPerRow], (int)[rep samplesPerPixel],
                             (int)[rep pixelsWide], (int)[rep pixelsHigh],
                             x0, y0, x1, y1, gBrush, PATTERNS[gPattern],
                             ir_, ig_, ib_, ia_, br_, bg_, bb_, gTransparentBg ? 1 : 0))
            return;
    }
    int dx = abs(x1-x0), dy = abs(y1-y0);
    int sx = x0<x1 ? 1 : -1, sy = y0<y1 ? 1 : -1;
    int err = dx-dy;
    while (1) {
        brush_stamp(rep, x0, y0);
        if (x0==x1 && y0==y1) break;
        int e2 = 2*err;
        if (e2 > -dy) { err -= dy; x0 += sx; }
        if (e2 <  dx) { err += dx; y0 += sy; }
    }
}

void paint_stroke(NSBitmapImageRep *rep, NSPoint from, NSPoint to, NSColor *color, CGFloat width) {
    if (!rep) return;
    NSGraphicsContext *ctx = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
    if (!ctx) return;
    [NSGraphicsContext saveGraphicsState];
    [NSGraphicsContext setCurrentContext:ctx];
    [ctx setShouldAntialias:gAntialias];   /* gAntialias : le menu Options */

    CGFloat H = [rep pixelsHigh];
    NSAffineTransform *flip = [NSAffineTransform transform];
    [flip translateXBy:0 yBy:H];
    [flip scaleXBy:1 yBy:-1];
    [flip concat];

    /* gInk reste un MODE — peindre, peindre en fond, effacer. Les deux couleurs
     * disent seulement AVEC QUOI. En noir et blanc elles valent noir et blanc,
     * et le comportement d'origine est alors le cas particulier, sans branche
     * supplementaire nulle part. */
    if (gInk == INK_ERASE) {
        CGContextSetBlendMode([ctx CGContext], kCGBlendModeClear);
        [[NSColor blackColor] setStroke];   // couleur ignorée en mode clear
    } else if (gInk == INK_WHITE) {
        [(gBackColor ? gBackColor : [NSColor whiteColor]) setStroke];
    } else {
        [(gInkColor ? gInkColor : [NSColor blackColor]) setStroke];
    }

    NSBezierPath *path = [NSBezierPath bezierPath];
    [path moveToPoint:from];
    [path lineToPoint:to];
    [path setLineWidth:width > 0 ? width : 1];
    [path setLineCapStyle:NSLineCapStyleRound];
    [path stroke];

    [NSGraphicsContext restoreGraphicsState];
}
int paint_pixel_encre(NSBitmapImageRep *rep, int x, int y)
{
    if (!rep) return 0;
    int W = (int)[rep pixelsWide], H = (int)[rep pixelsHigh];
    if (x < 0 || x >= W || y < 0 || y >= H) return 0;
    unsigned char *data = [rep bitmapData];
    if (!data) return 0;
    NSInteger bpr = [rep bytesPerRow], spp = [rep samplesPerPixel];
    unsigned char *px = data + y*bpr + x*spp;

    if (((spp >= 4) ? px[3] : 255) == 0) return 0;   /* rien du tout */

    /* LE FOND OPAQUE N'EST PAS DE L'ENCRE. Sans ce second test, un pixel que
     * le crayon vient de blanchir en mode opaque resterait « encré » : le
     * clic suivant voudrait l'effacer encore, et le crayon ne pourrait plus
     * jamais repeindre là où il a effacé. La bascule se serait coincée d'un
     * seul côté.
     *
     * Tolérance ZÉRO, comme le flot de remplissage juste au-dessus : seul le
     * fond EXACT compte pour du vide. Un blanc obtenu autrement — un lavis,
     * une trame éclaircie — reste de l'encre, et c'est le bon choix : le
     * crayon ne doit pas décider que ce qui est clair n'existe pas. */
    unsigned char br, bg, bb;
    color_rgb(gBackColor, [NSColor whiteColor], &br, &bg, &bb, NULL);
    if (px[0] == br && px[1] == bg && px[2] == bb) return 0;

    return 1;
}

/* LE CRAYON, PIXEL PAR PIXEL (graphics.h).
 *
 * « click at » passait par paint_stroke, d'un point au point voisin : un
 * trait d'un pixel de long, qui en couvrait DEUX, x et x + 1, et toujours
 * en noir. Mesuré le 4 novembre sur la capture de l'utilisatrice : les côtés
 * d'un anneau de Wireworld dessiné par script sortaient sur deux cellules de
 * large, et la ligne du haut d'un pixel trop longue refermait le coin coupé.
 * On écrit donc les pixels eux-mêmes, comme spray_stamp. */
typedef struct {
    unsigned char *data;
    NSInteger bpr, spp;
    int W, H, vide, fond;
    unsigned char e[4], f[3];        /* l'encre et son opacité ; le fond */
} Crayon;

static void crayon_pose(void *ctx, int x, int y)
{
    Crayon *c = ctx;
    if (x < 0 || x >= c->W || y < 0 || y >= c->H) return;
    unsigned char *px = c->data + y*c->bpr + x*c->spp;
    if (c->vide) {
        px[0] = 0; px[1] = 0; px[2] = 0;
        if (c->spp >= 4) px[3] = 0;
    } else if (c->fond) {
        px[0] = c->f[0]; px[1] = c->f[1]; px[2] = c->f[2];
        if (c->spp >= 4) px[3] = 255;
    } else if (c->e[3] >= 255) {
        px[0] = c->e[0]; px[1] = c->e[1]; px[2] = c->e[2];
        if (c->spp >= 4) px[3] = 255;
    } else {
        hcp_melange(px, (int)c->spp, c->e[0], c->e[1], c->e[2], c->e[3]);
    }
}

/* Le trait de crayon, au pixel juste : hcp_crayon (hc_pixels.h) dit où,
 * et l'encre, le fond ou le vide se posent ici. */
void pencil_line(NSBitmapImageRep *rep, NSPoint a, NSPoint z, int n, int suite, int efface)
{
    if (!rep) return;
    if ([rep bitsPerSample] != 8 || [rep samplesPerPixel] < 3) return;
    unsigned char *data = [rep bitmapData];
    if (!data) return;
    INK_RGB_LOCALS;
    Crayon c = { data, [rep bytesPerRow], [rep samplesPerPixel],
                 (int)[rep pixelsWide], (int)[rep pixelsHigh], 0, 0,
                 { ir_, ig_, ib_, ia_ }, { br_, bg_, bb_ } };
    /* Le vide : un pixel qu'on retire en mode transparent, ou l'encre
     * « effacer » de paint_stroke. */
    c.vide = efface ? (gTransparentBg ? 1 : 0) : (gInk == INK_ERASE ? 1 : 0);
    c.fond = !c.vide && (efface || gInk == INK_WHITE);
    hcp_crayon((int)floor(a.x), (int)floor(a.y), (int)floor(z.x), (int)floor(z.y),
               n, suite, crayon_pose, &c);
}

void unink_stroke(NSBitmapImageRep *rep, NSPoint from, NSPoint to, CGFloat width)
{
    /* TRANSPARENT : on retire pour de bon, et le calque du dessous
     * réapparaît — c'est ce que fait la gomme, et ce que faisait le crayon
     * jusqu'ici. */
    if (gTransparentBg) { erase_stroke(rep, from, to, width); return; }

    /* OPAQUE : on pose la couleur de FOND, qui couvre. C'est le blanc
     * d'HyperCard, dont les images n'ont pas de calque en dessous.
     *
     * Le mode ne dit pas autre chose ailleurs : pour les motifs, « opaque »
     * veut déjà dire que la partie non-encre couvre au lieu de laisser
     * passer. Le crayon ne fait donc qu'appliquer une question déjà posée,
     * au lieu d'en poser une nouvelle. */
    if (!rep) return;
    NSGraphicsContext *ctx = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
    if (!ctx) return;
    [NSGraphicsContext saveGraphicsState];
    [NSGraphicsContext setCurrentContext:ctx];
    [ctx setShouldAntialias:NO];

    CGFloat H = [rep pixelsHigh];
    NSAffineTransform *flip = [NSAffineTransform transform];
    [flip translateXBy:0 yBy:H];
    [flip scaleXBy:1 yBy:-1];
    [flip concat];

    [(gBackColor ? gBackColor : [NSColor whiteColor]) setStroke];
    NSBezierPath *path = [NSBezierPath bezierPath];
    [path moveToPoint:from];
    [path lineToPoint:to];
    [path setLineWidth:width > 0 ? width : 1];
    [path setLineCapStyle:NSLineCapStyleRound];
    [path stroke];

    [NSGraphicsContext restoreGraphicsState];
}

// efface un segment (remet à transparent) au lieu de peindre

void erase_stroke(NSBitmapImageRep *rep, NSPoint from, NSPoint to, CGFloat width) {
    if (!rep) return;

    NSGraphicsContext *ctx = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
    if (!ctx) return;
    [NSGraphicsContext saveGraphicsState];
    [NSGraphicsContext setCurrentContext:ctx];
    [ctx setShouldAntialias:NO];
    CGFloat H = [rep pixelsHigh];
    NSAffineTransform *flip = [NSAffineTransform transform];
    [flip translateXBy:0 yBy:H];
    [flip scaleXBy:1 yBy:-1];
    [flip concat];

    CGContextSetBlendMode([ctx CGContext], kCGBlendModeClear);
    NSBezierPath *path = [NSBezierPath bezierPath];
    [path moveToPoint:from];
    [path lineToPoint:to];
    [path setLineWidth:width];
    [path setLineCapStyle:NSLineCapStyleRound];
    [path stroke];

    [NSGraphicsContext restoreGraphicsState];
}
// récupère (ou crée) le bitmap de peinture d'une carte/fond


NSBitmapImageRep *paint_bitmap(Object *o, int w, int h) {
 
    if (!gPaintCache) gPaintCache = [NSMutableDictionary dictionary];
    NSValue *key = [NSValue valueWithPointer:o];
    NSBitmapImageRep *rep = [gPaintCache objectForKey:key];

    /* Le calque ne RETRECIT jamais.
     *
     * On le recreait des que les dimensions demandees changeaient, et il
     * repartait du PNG enregistre : tout ce qui avait ete peint depuis la
     * derniere sauvegarde disparaissait. Pire, reduire la carte amputait le
     * dessin pour de bon — repasser a la taille d'avant ne retrouvait rien,
     * l'information n'existait plus.
     *
     * Reduire ne doit que MASQUER. Le calque garde donc la plus grande taille
     * jamais atteinte, et l'on ne le recree que pour l'AGRANDIR, en recopiant
     * le contenu vivant plutot qu'en relisant le PNG. Un bitmap parfois plus
     * grand que la carte ne coute qu'un peu de memoire ; le dessin perdu, lui,
     * pouvait representer une heure de travail. */
    NSBitmapImageRep *ancien = nil;
    if (rep) {
        int ow = (int)[rep pixelsWide], oh = (int)[rep pixelsHigh];
        if (ow >= w && oh >= h) return rep;    /* assez grand : rien a faire */
        /* Agrandir dans la seule dimension qui manque retrecirait l'autre :
         * on prend le maximum des deux, cote par cote. */
        w = MAX(w, ow);
        h = MAX(h, oh);
        ancien = rep;
    }

    /* Le calque de peinture vit en sRGB, point.
     *
     * Il naissait en NSCalibratedRGBColorSpace, c'est-a-dire le Generic RGB
     * d'Apple, de gamma 1.8. Le PNG relu, lui, est en sRGB, de gamma 2.2. Y
     * dessiner le PNG declenchait donc une VRAIE conversion colorimetrique a
     * chaque chargement — le mode « copy » evite la composition, pas la
     * conversion. L'aller et le retour n'etant pas symetriques, chaque cycle
     * enregistrer/relire appliquait un v^(2.2/1.8) de plus : les tons moyens
     * descendaient, les ombres se creusaient, les couleurs se saturaient.
     *
     * Un seul espace de bout en bout, et l'aller-retour redevient l'identite
     * au bit pres. Le retag a lieu AVANT toute ecriture de pixel, la methode
     * renvoyant une nouvelle rep. */
    NSBitmapImageRep *canvas = [[NSBitmapImageRep alloc]
            initWithBitmapDataPlanes:NULL
                          pixelsWide:w pixelsHigh:h
                       bitsPerSample:8 samplesPerPixel:4
                            hasAlpha:YES isPlanar:NO
                      colorSpaceName:NSCalibratedRGBColorSpace
                         bytesPerRow:0 bitsPerPixel:0];
    {
        NSBitmapImageRep *srgb = [canvas bitmapImageRepByRetaggingWithColorSpace:
                                            [NSColorSpace sRGBColorSpace]];
        if (srgb) canvas = srgb;
    }

    // effacer explicitement vers le transparent
    {
        NSGraphicsContext *cctx = [NSGraphicsContext graphicsContextWithBitmapImageRep:canvas];
        [NSGraphicsContext saveGraphicsState];
        [NSGraphicsContext setCurrentContext:cctx];
        CGContextClearRect([cctx CGContext], CGRectMake(0, 0, w, h));
        [NSGraphicsContext restoreGraphicsState];
    }

    /* Agrandissement : le contenu vivant prime sur le PNG enregistre, qui peut
     * dater d'avant les derniers coups de crayon. Ancrage en HAUT-gauche, le
     * meme que pour la relecture ci-dessous. */
    if (ancien) {
        NSGraphicsContext *ctx = [NSGraphicsContext graphicsContextWithBitmapImageRep:canvas];
        [NSGraphicsContext saveGraphicsState];
        [NSGraphicsContext setCurrentContext:ctx];
        [ctx setShouldAntialias:NO];
        CGFloat ah = [ancien pixelsHigh];
        [ancien drawAtPoint:NSMakePoint(0, h - ah)];
        [NSGraphicsContext restoreGraphicsState];
         
        [gPaintCache setObject:canvas forKey:key];
        return canvas;
    }

    const char *b64 = hc_paint_of(o);
    if (b64 && *b64) {
        NSBitmapImageRep *loaded = hcp_decode(hcv_texte(b64));
        if (loaded) {
            /* Le PNG peut porter n'importe quel profil (fichier ancien, image
             * collee depuis une autre application, absence de profil...). On le
             * ramene une bonne fois en sRGB par une CONVERSION — la seule du
             * pipeline, et elle est idempotente : une fois tout le monde en
             * sRGB, elle ne touche plus aucun pixel. */
            NSBitmapImageRep *conv = [loaded bitmapImageRepByConvertingToColorSpace:
                                                 [NSColorSpace sRGBColorSpace]
                                          renderingIntent:NSColorRenderingIntentDefault];
            if (conv) loaded = conv;

            NSGraphicsContext *ctx = [NSGraphicsContext graphicsContextWithBitmapImageRep:canvas];
            [NSGraphicsContext saveGraphicsState];
            [NSGraphicsContext setCurrentContext:ctx];
            [ctx setShouldAntialias:NO];

            /* COPIE, pas composition.
             *
             * drawAtPoint: emploie sourceOver par défaut : l'image se mélange
             * au fond au lieu de le remplacer. À chaque enregistrement-
             * relecture, les pixels semi-transparents se superposaient un peu
             * plus, et les images en couleur s'assombrissaient cycle après
             * cycle. Le mode « copy » écrase, ce qui est ce qu'on veut pour
             * restaurer un calque tel qu'il a été enregistré. */
            CGFloat lh = [loaded pixelsHigh];
            [loaded drawInRect:NSMakeRect(0, h - lh,
                                          [loaded pixelsWide], lh)
                      fromRect:NSZeroRect
                     operation:NSCompositingOperationCopy
                      fraction:1.0
                respectFlipped:YES hints:nil];

            [NSGraphicsContext restoreGraphicsState];
        }
    }

    [gPaintCache setObject:canvas forKey:key];
    return canvas;
}
void erase_freeform(NSBitmapImageRep *rep, NSPoint *pts, int n) {
    if (!rep || n < 3) return;
    int W = (int)[rep pixelsWide];
    int H = (int)[rep pixelsHigh];
    unsigned char *data = [rep bitmapData];
    if (!data) return;
    NSInteger bpr = [rep bytesPerRow];
    NSInteger spp = [rep samplesPerPixel];

    double minx=pts[0].x,maxx=pts[0].x,miny=pts[0].y,maxy=pts[0].y;
    for (int i=1;i<n;i++){
        if(pts[i].x<minx)minx=pts[i].x; if(pts[i].x>maxx)maxx=pts[i].x;
        if(pts[i].y<miny)miny=pts[i].y; if(pts[i].y>maxy)maxy=pts[i].y;
    }
    int y0=(int)floor(miny),y1=(int)ceil(maxy),x0=(int)floor(minx),x1=(int)ceil(maxx);
    if(y0<0)y0=0; if(x0<0)x0=0; if(y1>=H)y1=H-1; if(x1>=W)x1=W-1;

    for (int y=y0;y<=y1;y++){
        for (int x=x0;x<=x1;x++){
            int inside=0;
            for (int i=0,j=n-1;i<n;j=i++){
                double yi=pts[i].y,yj=pts[j].y,xi=pts[i].x,xj=pts[j].x;
                if(((yi>y)!=(yj>y)) && (x < (xj-xi)*(y-yi)/(yj-yi)+xi)) inside=!inside;
            }
            if(!inside) continue;
            unsigned char *px = data + y*bpr + x*spp;
            px[0]=0; px[1]=0; px[2]=0;
            if(spp>=4) px[3]=0;   // transparent
        }
    }
}
// scotche le presse-papier dans le bitmap à la position (haut-gauche) donnée

void stamp_clipboard(NSBitmapImageRep *rep, NSPoint pos) {
    if (!rep || !gClipboard) return;
    int W = (int)[rep pixelsWide], H = (int)[rep pixelsHigh];
    int px0 = (int)pos.x, py0 = (int)pos.y;

    unsigned char *dst = [rep bitmapData];
    unsigned char *src = [gClipboard bitmapData];
    NSInteger dbpr = [rep bytesPerRow], dspp = [rep samplesPerPixel];
    NSInteger sbpr = [gClipboard bytesPerRow], sspp = [gClipboard samplesPerPixel];
    /* Trois composantes de 8 bits au moins, des deux côtés : le collage les
     * canonise (hcp_canonique), ceci n'est que la ceinture. */
    if (!dst || !src || sspp < 3 || dspp < 3 || [gClipboard isPlanar] ||
        [gClipboard bitsPerSample] != 8 || [rep bitsPerSample] != 8)
        return;

    for (int y = 0; y < gClipH; y++) {
        for (int x = 0; x < gClipW; x++) {
            int dx = px0 + x, dy = py0 + y;
            if (dx < 0 || dx >= W || dy < 0 || dy >= H) continue;
            unsigned char *sp = src + y*sbpr + x*sspp;
            unsigned char sa = (sspp>=4) ? sp[3] : 255;
            if (sa == 0) continue;   // pixel transparent du presse-papier : ne pas écraser
            unsigned char *dp = dst + dy*dbpr + dx*dspp;
            dp[0]=sp[0]; dp[1]=sp[1]; dp[2]=sp[2];
            if (dspp>=4) dp[3]=sa;
        }
    }
}
// copie une zone rectangulaire du bitmap dans le presse-papier

void copy_rect(NSBitmapImageRep *rep, NSPoint a, NSPoint b) {
    if (!rep) return;
    
    int W = (int)[rep pixelsWide], H = (int)[rep pixelsHigh];
    int x0 = (int)MIN(a.x,b.x), x1 = (int)MAX(a.x,b.x);
    int y0 = (int)MIN(a.y,b.y), y1 = (int)MAX(a.y,b.y);
    if (x0<0)x0=0; if(y0<0)y0=0; if(x1>=W)x1=W-1; if(y1>=H)y1=H-1;
    int w = x1-x0+1, h = y1-y0+1;
    if (w < 1 || h < 1) return;

    // créer le bitmap presse-papier
    NSBitmapImageRep *clip = [[NSBitmapImageRep alloc]
        initWithBitmapDataPlanes:NULL pixelsWide:w pixelsHigh:h
        bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES isPlanar:NO
        colorSpaceName:NSCalibratedRGBColorSpace bytesPerRow:0 bitsPerPixel:0];

    unsigned char *src = [rep bitmapData];
    unsigned char *dst = [clip bitmapData];
    NSInteger sbpr = [rep bytesPerRow], sspp = [rep samplesPerPixel];
    NSInteger dbpr = [clip bytesPerRow], dspp = [clip samplesPerPixel];

    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            unsigned char *sp = src + (y0+y)*sbpr + (x0+x)*sspp;
            unsigned char *dp = dst + y*dbpr + x*dspp;
            dp[0]=sp[0]; dp[1]=sp[1]; dp[2]=sp[2];
            dp[3] = (sspp>=4) ? sp[3] : 255;
        }
    }

    gClipboard = clip;
        gClipW = w; gClipH = h;
        gClipPtsCount = 0;        // selection rectangulaire : pas de contour libre
    /* PAS DE PRESSE-PAPIERS DU SYSTÈME ICI. Cette fonction sert aussi à
     * SOULEVER le morceau qu'on déplace (mouseDown) : l'écrire là faisait de
     * chaque déplacement une copie, qui écrasait un bouton copié juste avant.
     * C'est Copier et Couper, et eux seuls, qui l'écrivent (HCview.m,
     * hcv_presse_image_retient). Même chose dans copy_freeform. */
}
// copie l'interieur d'un polygone dans le presse-papier (hors polygone = transparent)

void copy_freeform(NSBitmapImageRep *rep, NSPoint *pts, int n) {
    if (!rep || n < 3) return;
    int W = (int)[rep pixelsWide], H = (int)[rep pixelsHigh];
    unsigned char *src = [rep bitmapData];
    if (!src) return;
    NSInteger sbpr = [rep bytesPerRow], sspp = [rep samplesPerPixel];

    // boite englobante
    double minx=pts[0].x, maxx=pts[0].x, miny=pts[0].y, maxy=pts[0].y;
    for (int i=1;i<n;i++){
        if(pts[i].x<minx)minx=pts[i].x; if(pts[i].x>maxx)maxx=pts[i].x;
        if(pts[i].y<miny)miny=pts[i].y; if(pts[i].y>maxy)maxy=pts[i].y;
    }
    int x0=(int)floor(minx), x1=(int)ceil(maxx);
    int y0=(int)floor(miny), y1=(int)ceil(maxy);
    if(x0<0)x0=0; if(y0<0)y0=0; if(x1>=W)x1=W-1; if(y1>=H)y1=H-1;
    int w = x1-x0+1, h = y1-y0+1;
    if (w < 1 || h < 1) return;
    gClipPtsCount = (n > 4096) ? 4096 : n;
     for (int i = 0; i < gClipPtsCount; i++)
         gClipPts[i] = NSMakePoint(pts[i].x - x0, pts[i].y - y0);
    NSBitmapImageRep *clip = [[NSBitmapImageRep alloc]
        initWithBitmapDataPlanes:NULL pixelsWide:w pixelsHigh:h
        bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES isPlanar:NO
        colorSpaceName:NSCalibratedRGBColorSpace bytesPerRow:0 bitsPerPixel:0];
    unsigned char *dst = [clip bitmapData];
    NSInteger dbpr = [clip bytesPerRow], dspp = [clip samplesPerPixel];

    for (int y = y0; y <= y1; y++) {
        for (int x = x0; x <= x1; x++) {
            unsigned char *dp = dst + (y-y0)*dbpr + (x-x0)*dspp;
            // dedans ou dehors du polygone ?
            int inside = 0;
            for (int i=0, j=n-1; i<n; j=i++) {
                double yi=pts[i].y, yj=pts[j].y, xi=pts[i].x, xj=pts[j].x;
                if (((yi>y)!=(yj>y)) && (x < (xj-xi)*(y-yi)/(yj-yi)+xi))
                    inside = !inside;
            }
            if (!inside) {                       // dehors : transparent
                dp[0]=0; dp[1]=0; dp[2]=0; dp[3]=0;
                continue;
            }
            unsigned char *sp = src + y*sbpr + x*sspp;
            dp[0]=sp[0]; dp[1]=sp[1]; dp[2]=sp[2];
            dp[3] = (sspp>=4) ? sp[3] : 255;
        }
    }

    gClipboard = clip;
    gClipW = w; gClipH = h;
    /* Pas de presse-papiers du système : voir copy_rect. */
}

void erase_rect(NSBitmapImageRep *rep, NSPoint a, NSPoint b) {
   
if (!rep) return;
int W = (int)[rep pixelsWide], H = (int)[rep pixelsHigh];
unsigned char *data = [rep bitmapData];
if (!data) return;
NSInteger bpr = [rep bytesPerRow], spp = [rep samplesPerPixel];
int x0 = (int)MIN(a.x,b.x), x1 = (int)MAX(a.x,b.x);
int y0 = (int)MIN(a.y,b.y), y1 = (int)MAX(a.y,b.y);
if (x0<0)x0=0; if(y0<0)y0=0; if(x1>=W)x1=W-1; if(y1>=H)y1=H-1;
for (int y=y0;y<=y1;y++)
    for (int x=x0;x<=x1;x++){
        unsigned char *px = data + y*bpr + x*spp;
        px[0]=0; px[1]=0; px[2]=0;
        if(spp>=4) px[3]=0;
    }
}
// dessine un objet (bouton ou champ) à son rectangle
/* ---- dessine le nom d'un bouton, centre dans le rect ---- */

int poly_souple(const NSPoint *pts, const unsigned char *coins, int n, int *ferme,
                NSPoint *sortie, int max)
{
    if (n < 1 || max < 2) return 0;
    double *px = malloc((size_t)n * 2 * sizeof *px), *sx = malloc((size_t)max * 2 * sizeof *sx);
    int k = 0;
    if (px && sx) {
        for (int i = 0; i < n; i++) { px[i] = pts[i].x; px[n + i] = pts[i].y; }
        k = hcp_souple(px, px + n, coins, n, ferme, sx, sx + max, max);
        for (int i = 0; i < k; i++) sortie[i] = NSMakePoint(sx[i], sx[max + i]);
    }
    free(px); free(sx);
    return k;
}

void fill_freeform(NSBitmapImageRep *rep, NSPoint *pts, int n) {
    if (!rep || n < 3) return;
    int W = (int)[rep pixelsWide];
    int H = (int)[rep pixelsHigh];
    unsigned char *data = [rep bitmapData];
    if (!data) return;
    NSInteger bpr = [rep bytesPerRow];
    NSInteger spp = [rep samplesPerPixel];

    // boîte englobante du polygone
    double minx = pts[0].x, maxx = pts[0].x, miny = pts[0].y, maxy = pts[0].y;
    for (int i = 1; i < n; i++) {
        if (pts[i].x < minx) minx = pts[i].x;
        if (pts[i].x > maxx) maxx = pts[i].x;
        if (pts[i].y < miny) miny = pts[i].y;
        if (pts[i].y > maxy) maxy = pts[i].y;
    }
    int y0 = (int)floor(miny), y1 = (int)ceil(maxy);
    int x0 = (int)floor(minx), x1 = (int)ceil(maxx);
    if (y0 < 0) y0 = 0; if (x0 < 0) x0 = 0;
    if (y1 >= H) y1 = H-1; if (x1 >= W) x1 = W-1;

    INK_RGB_LOCALS;

    for (int y = y0; y <= y1; y++) {
        for (int x = x0; x <= x1; x++) {
            // test point-dans-polygone (ray casting horizontal)
            int inside = 0;
            for (int i = 0, j = n-1; i < n; j = i++) {
                double yi = pts[i].y, yj = pts[j].y;
                double xi = pts[i].x, xj = pts[j].x;
                if (((yi > y) != (yj > y)) &&
                    (x < (xj - xi) * (y - yi) / (yj - yi) + xi))
                    inside = !inside;
            }
            if (!inside) continue;

            unsigned char *px = data + y*bpr + x*spp;
            if (pattern_bit(gPattern, x, y)) {
                PUT_INK(px);                   // trait du motif : l'encre
            } else {
                if (gInk == INK_ERASE) {
                    px[0]=0; px[1]=0; px[2]=0;
                    if (spp>=4) px[3]=0;       // efface
                } else if (gTransparentBg) {
                    continue;                  // laisser intact
                } else {
                    PUT_BACK(px);              // fond opaque
                }
            }
        }
    }
}
/* ═══ LE MENU PAINT ═════════════════════════════════════════════════════
 *
 * Six transformations, dont le calcul vit dans hc_pixels.h — du C99 qui ne
 * connaît ni AppKit ni NSPoint, et qui se vérifie donc sur des images de six
 * pixels de large plutôt qu'à l'œil sur un écran. Voir l'en-tête de ce
 * fichier pour la raison.
 *
 * Ici, rien que la traduction : le tampon et son pas de ligne d'un côté, les
 * sommets du lasso mis à plat de l'autre. */

/* Les sommets du lasso, de NSPoint vers des doubles à plat. Rend NULL s'il
 * n'y a pas de polygone — ce que hc_pixels lit comme « toute la zone ». */
static double *poly_a_plat(NSPoint *pts, int n)
{
    if (!pts || n < 3) return NULL;
    double *d = malloc((size_t)n * 2 * sizeof *d);
    if (!d) return NULL;
    for (int i = 0; i < n; i++) { d[2*i] = pts[i].x; d[2*i+1] = pts[i].y; }
    return d;
}

#define PAINT_PROLOGUE                                              \
    if (!rep) return;                                               \
    if ([rep bitsPerSample] != 8 || [rep samplesPerPixel] < 3) return; \
    unsigned char *data = [rep bitmapData];                         \
    if (!data) return;                                              \
    int W = (int)[rep pixelsWide], H = (int)[rep pixelsHigh];       \
    long bpr = (long)[rep bytesPerRow];                             \
    int spp = (int)[rep samplesPerPixel];                           \
    /* LE FOND, AVANT TOUTE TRANSFORMATION.                          \
     *                                                               \
     * hc_pixels.h est du C pur : il ne connaît ni gBackColor ni     \
     * gTransparentBg, et c'est exprès. On les lui passe donc ici —  \
     * dans le prologue, qui est le seul point par lequel passent    \
     * TOUTES les transformations. Le poser chez chacune aurait      \
     * donné six copies, dont l'une aurait fini par être oubliée.    \
     *                                                               \
     * Il sert à deux choses : savoir ce qui n'est PAS de l'encre    \
     * (un blanc opaque n'en est pas), et savoir ce qu'on laisse en  \
     * retirant. */                                                  \
    { unsigned char br_, bg_, bb_;                                   \
      color_rgb(gBackColor, [NSColor whiteColor], &br_, &bg_, &bb_, NULL); \
      hcp_fond_pose(gTransparentBg ? 0 : 1, br_, bg_, bb_); }        \
    (void)0

void paint_invert(NSBitmapImageRep *rep, int x0, int y0, int x1, int y1,
                  NSPoint *poly, int npoly)
{
    PAINT_PROLOGUE;
    double *p = poly_a_plat(poly, npoly);
    hcp_invert(data, bpr, spp, W, H, x0, y0, x1, y1, p, p ? npoly : 0);
    free(p);
}

void paint_darken(NSBitmapImageRep *rep, int x0, int y0, int x1, int y1,
                  NSPoint *poly, int npoly)
{
    PAINT_PROLOGUE;
    double *p = poly_a_plat(poly, npoly);
    hcp_darken(data, bpr, spp, W, H, x0, y0, x1, y1, p, p ? npoly : 0);
    free(p);
}

void paint_lighten(NSBitmapImageRep *rep, int x0, int y0, int x1, int y1,
                   NSPoint *poly, int npoly)
{
    PAINT_PROLOGUE;
    double *p = poly_a_plat(poly, npoly);
    hcp_lighten(data, bpr, spp, W, H, x0, y0, x1, y1, p, p ? npoly : 0);
    free(p);
}

void paint_trace_edges(NSBitmapImageRep *rep, int x0, int y0, int x1, int y1,
                       NSPoint *poly, int npoly)
{
    PAINT_PROLOGUE;
    double *p = poly_a_plat(poly, npoly);
    hcp_trace_edges(data, bpr, spp, W, H, x0, y0, x1, y1, p, p ? npoly : 0);
    free(p);
}

/* Flatten Colors : le calcul de hc_pixels.h, le même que dans HC-Web. */
void paint_aplats(NSBitmapImageRep *rep, int x0, int y0, int x1, int y1,
                  NSPoint *poly, int npoly, int n)
{
    PAINT_PROLOGUE;
    double *p = poly_a_plat(poly, npoly);
    hcp_aplats(data, bpr, spp, W, H, x0, y0, x1, y1, p, p ? npoly : 0, n);
    free(p);
}

void paint_flip(NSBitmapImageRep *rep, int x0, int y0, int x1, int y1,
                int horizontal)
{
    PAINT_PROLOGUE;
    hcp_flip(data, bpr, spp, W, H, x0, y0, x1, y1, horizontal);
}

/* `sens` : +1 à droite, -1 à gauche. `nouveau` reçoit le rectangle d'arrivée,
 * qui n'est pas celui de départ dès que la sélection n'est pas carrée —
 * l'appelant doit y déplacer la sélection. */
void paint_rotate(NSBitmapImageRep *rep, int x0, int y0, int x1, int y1,
                  int sens, NSRect *nouveau)
{
    if (nouveau) *nouveau = NSMakeRect(x0, y0, x1 - x0, y1 - y0);
    PAINT_PROLOGUE;
    int a, b, c, d;
    hcp_rotate(data, bpr, spp, W, H, x0, y0, x1, y1, sens, &a, &b, &c, &d);
    if (nouveau) *nouveau = NSMakeRect(a, b, c - a, d - b);
}

/* Fill : la zone remplie de la trame courante.
 *
 * Elle est la seule des sept à lire les réglages de peinture — trame, encre,
 * fond, fond transparent —, ce qui est justement la part qui ne peut pas
 * vivre dans hc_pixels.h. Les huit octets de la trame y descendent ; le
 * catalogue reste ici.
 *
 * L'encre EFFACE se traite en amont, dans paintOpTag : remplir à l'encre
 * « effacer » n'a pas de sens, c'est eraseAll qu'on veut alors. */
void paint_fill_zone(NSBitmapImageRep *rep, int x0, int y0, int x1, int y1,
                     NSPoint *poly, int npoly)
{
    PAINT_PROLOGUE;
    if (gPattern < 0 || gPattern >= NUM_PATTERNS) return;
    INK_RGB_LOCALS;
    double *p = poly_a_plat(poly, npoly);
    hcp_remplit(data, bpr, spp, W, H, x0, y0, x1, y1,
                p, p ? npoly : 0,
                PATTERNS[gPattern],
                ir_, ig_, ib_, ia_,
                br_, bg_, bb_,
                gTransparentBg ? 1 : 0);
    free(p);
}

#undef PAINT_PROLOGUE

/* Copie independante d'un calque, pour l'annulation. */
/* LA COPIE GARDE LA FORME DE L'ORIGINAL, ET SE FAIT LIGNE À LIGNE.
 *
 * Elle recopiait d'un seul bloc, comme si l'original et la copie avaient le
 * même pas de ligne et quatre composantes. Mais AppKit choisit le bourrage de
 * fin de ligne, et une photo collée peut n'en avoir que trois : chaque ligne
 * de la copie glissait alors d'un cran, et l'image revenait en stries
 * obliques. Vu par l'utilisatrice le 21 décembre, dans Flatten Colors, qui
 * repart de cette copie à chaque mouvement du curseur, sur une photo collée
 * dans une carte agrandie ; Keep et l'annulation en dépendent aussi. Le même
 * remède que paint_restore, son voisin : le même nombre de composantes que
 * l'original, et la copie ligne par ligne. */
NSBitmapImageRep *paint_copy(NSBitmapImageRep *src) {
    if (!src) return nil;
    NSInteger w = [src pixelsWide], h = [src pixelsHigh];
    NSInteger spp = [src samplesPerPixel];
    NSBitmapImageRep *dst = [[NSBitmapImageRep alloc]
        initWithBitmapDataPlanes:NULL pixelsWide:w pixelsHigh:h
                   bitsPerSample:8 samplesPerPixel:spp hasAlpha:[src hasAlpha] isPlanar:NO
                  colorSpaceName:NSCalibratedRGBColorSpace
                     bytesPerRow:0 bitsPerPixel:0];
    if (!dst) return nil;
    unsigned char *s = [src bitmapData], *d = [dst bitmapData];
    if (!s || !d) return dst;
    NSInteger sb = [src bytesPerRow], db = [dst bytesPerRow];
    NSInteger n = MIN(sb, db);
    for (NSInteger y = 0; y < h; y++)
        memcpy(d + y * db, s + y * sb, (size_t)n);
    return dst;
}

/* Recopie b dans a, sans rien changer à b.
 *
 * paint_swap ne convient pas à Revert : l'échange mettrait l'image ABANDONNÉE
 * dans l'instantané, et le Revert suivant la ramènerait. Or l'instantané de
 * Keep est un point de repère, pas une pile — on doit pouvoir y revenir
 * autant de fois qu'on veut, et repeindre entre deux. */
void paint_restore(NSBitmapImageRep *a, NSBitmapImageRep *b) {
    if (!a || !b) return;
    if ([a pixelsWide] != [b pixelsWide] || [a pixelsHigh] != [b pixelsHigh]) return;
    if ([a samplesPerPixel] != [b samplesPerPixel]) return;
    unsigned char *da = [a bitmapData], *db = [b bitmapData];
    if (!da || !db) return;

    NSInteger ba = [a bytesPerRow], bb = [b bytesPerRow];
    NSInteger h  = [a pixelsHigh];
    /* Ligne à ligne quand les pas diffèrent. AppKit choisit le bourrage de fin
     * de ligne ; deux reps de même taille n'ont donc pas forcément le même pas,
     * et un memcpy en bloc décalerait tout d'un cran à partir de la 2e ligne.
     * Renoncer aurait été pire : un Revert qui ne fait rien, sans le dire. */
    if (ba == bb) {
        memcpy(da, db, (size_t)ba * h);
        return;
    }
    NSInteger n = MIN(ba, bb);
    for (NSInteger y = 0; y < h; y++)
        memcpy(da + y * ba, db + y * bb, (size_t)n);
}

/* Echange le contenu de deux calques de meme taille.
 *
 * Echanger plutot que recopier rend l'annulation reversible : un second
 * Cmd-Z retablit, comme dans HyperCard ou le menu alternait « Annuler » et
 * « Retablir ». On echange le CONTENU et non les pointeurs, car le cache et
 * les appelants retiennent le rep vivant. */
void paint_swap(NSBitmapImageRep *a, NSBitmapImageRep *b) {
    if (!a || !b) return;
    if ([a pixelsWide] != [b pixelsWide] || [a pixelsHigh] != [b pixelsHigh]) return;
    if ([a samplesPerPixel] != [b samplesPerPixel]) return;
    unsigned char *da = [a bitmapData], *db = [b bitmapData];
    if (!da || !db) return;
    /* LIGNE À LIGNE, le site jumeau de paint_copy (le 21 décembre) : les
     * deux reps n'ont pas forcément le même pas de ligne, et l'échange d'un
     * seul bloc glissait chaque ligne d'un cran — ou débordait de la plus
     * petite. */
    NSInteger ba = [a bytesPerRow], bb = [b bytesPerRow], h = [a pixelsHigh];
    size_t n = (size_t)MIN(ba, bb);
    unsigned char *tmp = malloc(n);
    if (!tmp) return;
    for (NSInteger y = 0; y < h; y++) {
        memcpy(tmp, da + y * ba, n);
        memcpy(da + y * ba, db + y * bb, n);
        memcpy(db + y * bb, tmp, n);
    }
    free(tmp);
}
