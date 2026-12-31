#import "HCview.h"
#import "hc_core.h"
#import <objc/runtime.h>   // pour associer un bitmap à un Object
#include <stdlib.h>        // getenv, pour la trace HC_RUNS_DEBUG
#include <errno.h>         // ERANGE, pour hcv_entier_strict
#include <strings.h>       // strcasecmp, pour les noms de proprietes globales
#include <float.h>         // FLT_MAX, pour la taille libre de l'editeur de champ
#include <mach/mach.h>     // host_statistics64, pour « the heapSpace »
#import <QuartzCore/QuartzCore.h>  // CATransaction, pour pousser les pixels a l ecran
#include "hc_onde.h"                    // la table d'onde, « play wave »
#import <AVFoundation/AVFoundation.h>  // AVAudioEngine, pour « play » (cocoa_play)
#import <AVKit/AVKit.h>                // AVPlayerView, pour les players (hcv_lecteurs_synchronise)
#include <os/lock.h>       // os_unfair_lock, pour « the sound » (gSonVerrou)
#import "icons.h"
#import "HCglobals.h"
#import "HCtext.h"
#import "HCvisual.h"
#import "HCprint.h"
#import "HCpalettes.h"
#import "HCicons.h"
#import "Hciconedit.h"
#import "graphics.h"
#import "hc_file.h"   /* hc_save, pour « save stack ... as ... » */
#import "HCdialogs.h"
#import "HCpaint.h"
#import "hct_verif.h"
#import "hct_chunk.h"   /* hct_utf8_compte_prefixe : octets -> caractères */
#import "Hcdocument.h"   /* allDocuments : oublier un objet mort partout */

extern void hc_sync_size_field(Object *o);  // definie dans HCdialogs.m
extern Object *cocoa_open_stack(const char *nom);      // definies dans AppDelegate.m
extern Object *cocoa_load_stack(const char *nom);
extern void    cocoa_stack_changed(Object *stack);
static NSFont *text_font(void);

typedef struct {
    /* édition d'un champ */
    Object       *editingField;
    NSTextView   *fieldEditor;
    NSScrollView *fieldScroll;

    /* sélection et interaction */

    /* L'OBJET SÉLECTIONNÉ, PAR DOCUMENT — et il a mis du temps à arriver ici.
     *
     * Il est resté un global de processus pendant que tout ce qui l'entoure
     * déménageait dans cette structure. gTool étant global lui aussi, passer
     * de la pile A à la pile B avec l'outil Bouton en main laissait
     * object_selection_active() vrai sur un objet de A : Couper le supprimait
     * dans la fenêtre du dessous, Bring Closer y changeait l'ordre de
     * superposition, et drawRect peignait son cadre rouge par-dessus la carte
     * de B, aux coordonnées d'un objet absent.
     *
     * Le premier correctif l'ABANDONNAIT au changement de fenêtre, comme la
     * sélection de peinture. Le ranger ici vaut mieux et coûte moins : il n'y
     * a plus rien à effacer, puisque chaque fenêtre a la sienne. Revenir sur
     * la pile A y retrouve sa sélection, et la question « à qui appartient
     * l'objet sélectionné ? » n'a plus qu'une réponse possible. */
    Object       *selected;

    /* LA SÉLECTION DE PEINTURE, PAR DOCUMENT — le jumeau que j'avais laissé.
     *
     * Le commentaire ci-dessus disait déjà « le premier correctif
     * l'ABANDONNAIT au changement de fenêtre, comme la sélection de
     * peinture ». Celle-ci ne l'abandonnait même pas : elle était un GLOBAL
     * DE PROCESSUS, donc partagée par toutes les fenêtres à la fois.
     *
     * Signalé à l'usage : ouvrir HC, ouvrir une seconde pile, « Select All »
     * — et deux rectangles de fourmis apparaissaient, un par fenêtre, tous
     * deux à la taille de la PREMIÈRE carte. Couper ou transformer en aurait
     * appliqué l'effet à un calque et dessiné la marque sur l'autre.
     *
     * Le lasso voyage avec, pour la même raison : ses points sont l'autre
     * forme de la même sélection, et n'en déménager qu'une aurait laissé la
     * moitié du défaut. */
    NSPoint       lassoPts[4096];
    int           lassoCount;
    BOOL          lassoDrawing;
    BOOL          lassoActive;
    NSPoint       selStart, selEnd;
    BOOL          selRectDrawing;
    BOOL          selRectActive;

    Object       *pressed;        /* objet sous le bouton de la souris */
    /* LA CARTE SUR LAQUELLE LE CLIC A EU LIEU.
     *
     * `pressed` était retenu avant l'envoi du message, son contexte de carte
     * ne l'était pas : la fin automatique du clic lisait la carte COURANTE
     * après le gestionnaire, qu'un simple « go next card » avait déjà changée.
     * Les deux voyagent maintenant ensemble. */
    Object       *pressedCard;
    /* LE MINUTEUR APPARTIENT AU GESTE, DONC AU DOCUMENT.
     *
     * Il était un global de processus alors que `pressed` est par document :
     * deux fenêtres ne pouvaient pas avoir un geste chacune, et surtout
     * startStillDownTimer arrêtait celui de l'autre fenêtre en passant. */
    NSTimer      *stillDownTimer;
    Object       *popupTarget;    /* menu popup ouvert */
    NSArray<NSString *> *popupItems;
    NSArray<NSNumber *> *popupItemLines; /* lignes HC, base 1 */
    NSRect        popupRect;
    CGFloat       popupRowHeight;
    NSInteger     popupKeyboardRow;
    NSInteger     popupChosenRow;
    BOOL          popupFlashInverted;
    NSInteger     popupFlashToggles;
    NSTimer      *popupFlashTimer;
    NSTimeInterval popupOpenedAt;
    Object       *scrollField;    /* champ dont on glisse la poignée */
    Object       *clickField;     /* champ du dernier clic */
    NSPoint       clickPoint;

    /* couche affichée */
    BOOL          editBackground; /* NO = carte, YES = fond */

    /* collage de peinture en attente de dépôt */
    BOOL          floating;
    NSPoint       floatPos;

    /* saisie de l'outil texte */
    BOOL             textActive;
    NSPoint          textPos;
    NSMutableString *textBuf;
    NSBitmapImageRep *paintUndo;
    Object           *paintUndoLayer;

    /* Le point de repère de Revert : l'état du calque avant le premier coup
     * de pinceau donné dessus. Distinct de paintUndo, qui ne remonte que d'un
     * pas — Revert défait toute la séance de peinture d'un coup. */
    NSBitmapImageRep *keepSnap;
    Object           *keepLayer;

    Object       *card;
} HCDoc;

static HCDoc  gDoc0;
static HCDoc *gDoc = &gDoc0;
void hc_set_active_doc(void *d) { gDoc = d ? (HCDoc *)d : &gDoc0; }

#define gEditingField    (gDoc->editingField)
#define gFieldEditor     (gDoc->fieldEditor)
#define gFieldScroll     (gDoc->fieldScroll)
#define gSelected        (gDoc->selected)
#define gPressed         (gDoc->pressed)
#define gPressedCard     (gDoc->pressedCard)
#define gPopupTarget     (gDoc->popupTarget)
#define gPopupItems      (gDoc->popupItems)
#define gPopupItemLines  (gDoc->popupItemLines)
#define gPopupRect       (gDoc->popupRect)
#define gPopupRowHeight  (gDoc->popupRowHeight)
#define gPopupKeyboardRow (gDoc->popupKeyboardRow)
#define gPopupChosenRow  (gDoc->popupChosenRow)
#define gPopupFlashInverted (gDoc->popupFlashInverted)
#define gPopupFlashToggles (gDoc->popupFlashToggles)
#define gPopupFlashTimer (gDoc->popupFlashTimer)
#define gPopupOpenedAt   (gDoc->popupOpenedAt)
#define gScrollField     (gDoc->scrollField)
#define gClickField      (gDoc->clickField)
#define gClickPoint      (gDoc->clickPoint)
#define gEditBackground  (gDoc->editBackground)
#define gFloating        (gDoc->floating)
#define gFloatPos        (gDoc->floatPos)
#define gTextActive      (gDoc->textActive)
#define gTextPos         (gDoc->textPos)
#define gTextBuf         (gDoc->textBuf)
#define gDocCard         (gDoc->card)
#define gPaintUndo       (gDoc->paintUndo)
#define gPaintUndoLayer  (gDoc->paintUndoLayer)
#define gKeepSnap        (gDoc->keepSnap)
#define gKeepLayer       (gDoc->keepLayer)
#define gLassoPts        (gDoc->lassoPts)
#define gLassoCount      (gDoc->lassoCount)
#define gLassoDrawing    (gDoc->lassoDrawing)
#define gLassoActive     (gDoc->lassoActive)
#define gSelStart        (gDoc->selStart)
#define gSelEnd          (gDoc->selEnd)
#define gSelRectDrawing  (gDoc->selRectDrawing)
#define gSelRectActive   (gDoc->selRectActive)

static NSTextField *gMsgBox = nil;
static NSPanel *gMsgPanel = nil;

/* L'ÉDITEUR DE POLYGONE (docs/mesures/polygone.txt) : le sommet qu'on tire,
 * et celui qu'on a choisi — celui que Delete ôterait. Ils ne valent que pour
 * gPolyEdite : sélectionner un autre objet les rend sans effet. -1 : aucun. */
static Object *gPolyEdite = NULL;
static int     gPolySommetTire = -1;
static int     gPolySommetChoisi = -1;

static NSPoint gDragStart;
static NSRect  gDragRect;
static BOOL    gDragging = NO;
static BOOL    gMoving = NO;
static NSPoint gMoveStart;
static int     gObjStartX, gObjStartY;
static int     gResizeHandle = 0;
static int     gObjStartW, gObjStartH;

static NSPoint gPenLast;
static BOOL    gPenDrawing = NO;

/* LE CRAYON BASCULE, IL NE NOIRCIT PAS.
 *
 * Chez HyperCard, un crayon posé sur un pixel déjà noir EFFACE, et continue
 * d'effacer tant qu'on ne relâche pas. C'est ce qui permet de retoucher un
 * dessin sans changer d'outil, et c'est le geste que tout le monde connaît.
 *
 * LA RÈGLE ÉTAIT DÉJÀ DANS LE PROGRAMME : l'éditeur d'icônes la tient depuis
 * toujours, dans son _drawValue. Le crayon de la carte ne l'appliquait pas —
 * il noircissait, toujours. Deux crayons dans le même logiciel, deux
 * comportements, et celui de la carte était le faux.
 *
 * Le sens est décidé au PREMIER point et vaut pour tout le trait. Le
 * redécider à chaque segment ferait clignoter le crayon le long de son
 * propre tracé : il effacerait ce qu'il vient de poser dès qu'il repasse
 * dessus, ce qui est exactement ce qu'on ne veut pas. C'est aussi ce que
 * fait l'éditeur d'icônes, qui pose _drawValue une fois.
 *
 * CE QU'« EFFACER » VEUT DIRE dépend du mode de fond, et la question est
 * posée dans unink_stroke, pas ici : transparent, le calque du dessous
 * réapparaît ; opaque, on pose du blanc qui couvre — la bascule est alors
 * noir/blanc, comme chez HyperCard. */
static BOOL    gPenEfface = NO;

typedef enum { AXIS_NONE, AXIS_HORIZONTAL, AXIS_VERTICAL } HCAxisLock;
static HCAxisLock gLockedAxis = AXIS_NONE;

static NSPoint gShapeStart;
static NSPoint gShapeEnd;
static BOOL    gShapeDrawing = NO;
/* Où la traînée de Draw Multiple a gravé sa dernière copie. */
static NSPoint gMultiDernier;
static int       gTextHeight = 0;
static NSString *gTextStyleName = nil;
static NSString *gTextAlign = nil;
 
/* La sélection de peinture vit dans HCDoc : voir la structure. Elle était
 * ici, en globaux de processus, et toutes les fenêtres la partageaient. */

static NSPanel *gPatternPanel = nil;
static NSPanel *gToolPanel = nil;
static NSPanel *gWidthPanel = nil;
static NSPanel *gPolySidesPanel = nil;
static NSPanel *gBrushPanel = nil;
static NSPanel *gScrollPanel = nil;       /* la palette Scroll, plus bas */

/* Ce que la fenêtre montre de la carte, en coordonnées de carte : toute la
 * vue, sauf quand la fenêtre est plus petite (applyStackSize). */
static NSRect hcv_visible(HCView *v)
{
    NSScrollView *d = [v enclosingScrollView];
    return d ? NSIntersectionRect([[d contentView] bounds], [v bounds]) : [v bounds];
}

/* Montrer la carte à partir de ce point. Le bornage est celui de la vue
 * défilante : jamais au-delà de la carte, et au milieu si elle tient. */
static void hcv_defile_a(HCView *v, CGFloat x, CGFloat y)
{
    NSScrollView *d = [v enclosingScrollView];
    if (!d) return;
    NSRect r = [[d contentView] bounds];
    r.origin = NSMakePoint(round(x), round(y));
    r = [[d contentView] constrainBoundsRect:r];
    [[d contentView] scrollToPoint:r.origin];
    [d reflectScrolledClipView:[d contentView]];
}

/* La carte plus petite que la fenêtre se tient au milieu, dans le gris. */
@interface HCClip : NSClipView
@end

@implementation HCClip
- (NSRect)constrainBoundsRect:(NSRect)voulu {
    NSRect r = [super constrainBoundsRect:voulu];
    NSSize c = [[self documentView] frame].size;
    if (NSWidth(r)  > c.width)  r.origin.x = -floor((NSWidth(r)  - c.width)  / 2);
    if (NSHeight(r) > c.height) r.origin.y = -floor((NSHeight(r) - c.height) / 2);
    return r;
}
@end

/* Pour quelle pile, et à quelle taille de carte, la fenêtre s'est taillée. */
@interface HCView () {
    Object *_pileTaillee;
    NSSize  _carteTaillee;
}
@end

/* ═══ Prévenir une palette qu'un script vient de changer son réglage ═════
 *
 * « set the pattern to 12 » posait bien le motif, mais la palette des motifs
 * continuait d'entourer l'ancien : l'écran disait une chose, le programme en
 * faisait une autre. Un état montré faux est pire qu'un état non montré —
 * l'utilisateur clique là où il croit être.
 *
 * Le clic de l'utilisateur, lui, redessinait sa palette depuis toujours : il
 * ne manquait que le chemin des scripts. On invalide plutôt qu'on force le
 * dessin — cent « set the pattern » dans une boucle ne doivent pas faire cent
 * redessins, mais un par image.
 *
 * Rien si la palette est fermée : elle se redessinera en s'ouvrant. */
static void hcv_palette_maj(NSPanel *p)
{
    if (p && [p isVisible]) [(NSView *)[p contentView] setNeedsDisplay:YES];
}

void hcv_palette_outils_maj(void) { hcv_palette_maj(gToolPanel); }

static BOOL gTextUnderline = NO;

static CGFloat gScrollGrab, gScrollGH, gScrollKH, gScrollGY, gScrollMax;

#define NUM_PATTERNS 38

static NSPoint gFreePts[4096];
static int gFreeCount = 0;
static BOOL gFreeDrawing = NO;
/* LA COURBE (TOOL_FREEFORM), le 8 décembre. MESURÉ par l'utilisatrice DANS
 * HYPERCARD (Basilisk II) : avec Filled, la courbe se ferme et se remplit
 * d'office au lâcher ; sans Filled, elle reste ouverte, et le double-clic
 * ne la ferme pas. HC la refermait à chaque lâcher, Filled ou pas.
 * Décidé par elle : comme HyperCard, PLUS un double-clic qui ferme au
 * trait la dernière courbe ouverte, sans la remplir, « pour dessiner une
 * patate au trait ». Celle-ci est gardée ici jusqu'à ce double-clic. */
static NSPoint gCourbePts[4096];
static int gCourbeCount = 0;

/* ═══ LA LIGNE BRISÉE ══════════════════════════════════════════════════
 *
 * Le polygone irrégulier d'HyperCard. Un clic pose un sommet, le double-clic
 * termine — et c'est « filled » qui décide s'il FERME :
 *
 *     filled éteint  ->  une ligne brisée, ouverte, sans intérieur
 *     filled allumé  ->  la figure se referme et se remplit
 *
 * Relevé par l'utilisatrice sur la vraie HyperCard, où elle l'appelle « une
 * curiosité ». C'en est une à l'usage, mais elle se déduit : un chemin
 * ouvert ne peut pas être rempli, donc remplir oblige à fermer. Le tracé
 * libre fait exactement pareil trois cents lignes plus bas — la règle
 * existait déjà dans HC, elle attendait son second outil.
 *
 * Un clic pose un sommet, le double-clic termine. C'est le seul outil de
 * peinture de HC dont l'état DURE entre deux gestes — tous les autres
 * naissent au mouseDown et meurent au mouseUp. D'où des variables à part
 * plutôt qu'un réemploi de gFreePts : le tracé libre accumule pendant un
 * glissement et grave au relâchement, ce qui n'est ni le même cycle de vie
 * ni la même fin. Partager le tableau aurait mis deux lignes de vie
 * différentes dans un seul état, et l'un des deux outils aurait fini par
 * trouver les restes de l'autre.
 *
 * gPolyVise est la position courante de la souris, pour l'élastique — le
 * segment en pointillé qui va du dernier sommet au curseur. Sans lui on
 * poserait des sommets à l'aveugle.
 *
 * MILLE VINGT-QUATRE SOMMETS : une ligne brisée de mille clics est déjà
 * absurde, et le plafond est là pour qu'un script emballé ne déborde pas le
 * tableau, pas pour brider qui que ce soit. */
#define HCV_POLY_MAX 1024
static NSPoint gPolyPts[HCV_POLY_MAX];
static unsigned char gPolyCoins[HCV_POLY_MAX];   /* cliqué avec Majuscule : voir gPolySouple */
static int     gPolyCount   = 0;
static BOOL    gPolyDrawing = NO;
static NSPoint gPolyVise    = {0, 0};
static BOOL    gPolyViseCoin = NO;               /* Majuscule tenue, pour l'aperçu */
/* La courbe souple calculée : assez pour un dessin entier, le pas s'allonge
 * au-delà (hcp_souple, hc_pixels.h). */
#define HCV_SOUPLE_MAX 8192
static NSPoint gPolySoupleTmp[HCV_SOUPLE_MAX];

/* FAIRE SUIVRE — OU NON — LES DÉPLACEMENTS DE SOURIS À LA FENÊTRE.
 *
 * HC ne les fait PAS suivre par défaut, et c'est une décision d'architecture
 * assumée : le survol des boutons se traite au temps mort, dix fois par
 * seconde, au lieu d'une fois par pixel parcouru. Le commentaire de
 * hcv_survol l'explique, et sur une carte à cent boutons la différence est
 * celle qu'on a passé du temps à obtenir.
 *
 * L'élastique de la ligne brisée, lui, a besoin de savoir où va la souris
 * ENTRE deux clics — c'est la seule chose dans HC qui en ait besoin en
 * dehors des menus surgissants. On l'allume donc pour la durée du tracé, et
 * on l'éteint après : ce qui coûte est borné à un geste rare et délibéré,
 * et l'état par défaut reste celui que l'architecture veut.
 *
 * LE GARDE SUR gPopupTarget n'est pas une coquetterie : le menu surgissant
 * allume le même drapeau et ne l'éteint jamais. Sans ce test, terminer une
 * ligne brisée pendant qu'un menu est ouvert aurait coupé les déplacements
 * sous les pieds du menu — le tracé aurait réparé son propre état en
 * cassant celui du voisin. */
static void hcv_suivi_souris(int veut)
{
    if (!gView) return;
    if (!veut && gPopupTarget) return;
    [[gView window] setAcceptsMouseMovedEvents:veut ? YES : NO];
}

/* Graver la ligne et repartir à zéro. Appelée par le double-clic. */
static void hcv_ligne_brisee_termine(void)
{
    if (!gPolyDrawing) return;
    gPolyDrawing = NO;
    hcv_suivi_souris(0);

    /* DEUX SOMMETS AU MOINS. Un seul clic suivi d'un double-clic ne trace
     * rien : c'est un geste annulé, pas un point à poser. Le crayon est là
     * pour poser un point. */
    /* DEUX sommets suffisent pour une ligne ; il en faut TROIS pour enfermer
     * une surface. fill_freeform le sait déjà et refuse en dessous ; on le
     * redit ici seulement parce que le contour, lui, se fermerait quand même
     * sur deux points — un aller-retour sur le même segment, tracé deux
     * fois, plus épais par endroits. */
    if (gPolyCount >= 2 && gView) {
        Object *card = hc_current_card();
        Object *layer = card ? (gEditBackground ? card->bg : card) : NULL;
        if (!layer) layer = card;
        if (layer) {
            NSBitmapImageRep *rep =
                paint_bitmap(layer, (int)[gView bounds].size.width,
                                    (int)[gView bounds].size.height);
            hcv_peinture_touchee();   /* voir hcv_peinture_touchee */
            /* La fermeture SUIT « filled », et le remplissage vient avant le
             * contour pour que le trait couvre la frange du remplissage —
             * l'ordre qu'emploie déjà le tracé libre, et les formes. */
            int ferme = (gShapeFilled && gPolyCount >= 3);
            if (rep) {
                NSPoint *pts = gPolyPts;
                int n = gPolyCount, plein = ferme;
                if (gPolySouple) {
                    int k = poly_souple(gPolyPts, gPolyCoins, gPolyCount, &ferme,
                                        gPolySoupleTmp, HCV_SOUPLE_MAX);
                    if (k >= 2) { pts = gPolySoupleTmp; n = k; }
                }
                if (plein) fill_freeform(rep, pts, n);
                paint_freeform(rep, pts, n, gLineWidth, ferme);
            }
        }
    }
    gPolyCount = 0;
    [gView setNeedsDisplay:YES];
}

static BOOL gFloatDragging = NO;
static NSPoint gFloatGrab;
static NSFont *gTextFont = nil;

/* LES POIGNÉES DE LA SÉLECTION QUI FLOTTE — une SEPTIÈME extension, décidée
 * par l'utilisatrice le 1er décembre : une image collée se déplaçait, mais
 * ne se redimensionnait pas, et HyperCard ne sait pas le faire (dit par
 * elle le même jour). Quatre poignées aux coins ; on en tire une, le coin
 * opposé reste en place ; ⇧ garde les proportions. Rien de HyperTalk ne
 * change : c'est un geste de l'éditeur de peinture, et un « drag » de
 * script n'y passe pas (il a son propre chemin, plus haut).
 *
 * L'image se recalcule TOUJOURS depuis l'originale (gFloatOrig), jamais
 * depuis la dernière taille : réduite puis agrandie, elle ne devient pas
 * floue. L'originale vaut pour la sélection qui flotte tant que gClipboard
 * est l'image qu'on a soi-même étirée (gFloatEtiree) : une sélection neuve,
 * un collage, un soulèvement changent gClipboard, et l'originale se
 * reprend au premier coin tiré. Dither, qui modifie l'image SUR PLACE,
 * l'oublie lui-même. */
#define HCV_POIGNEE 6
static int gFloatPoignee = 0;      /* 1 haut-gauche, 2 haut-droite, 3 bas-droite, 4 bas-gauche */
static NSPoint gFloatAncre;        /* le coin opposé, qui ne bouge pas */
static NSBitmapImageRep *gFloatOrig = nil, *gFloatEtiree = nil;
static int gFloatOrigW, gFloatOrigH, gFloatOrigPtsCount;
static NSPoint gFloatOrigPts[4096];

static NSPoint poignee_coin(int k)
{
    CGFloat x0 = gFloatPos.x, y0 = gFloatPos.y;
    CGFloat x1 = x0 + gClipW, y1 = y0 + gClipH;
    switch (k) {
    case 1:  return NSMakePoint(x0, y0);
    case 2:  return NSMakePoint(x1, y0);
    case 3:  return NSMakePoint(x1, y1);
    default: return NSMakePoint(x0, y1);
    }
}

static NSRect poignee_rect(int k)
{
    NSPoint c = poignee_coin(k);
    return NSMakeRect(c.x - HCV_POIGNEE / 2.0, c.y - HCV_POIGNEE / 2.0,
                      HCV_POIGNEE, HCV_POIGNEE);
}

/* La poignée sous le point, ou 0. Deux points de marge autour du carré :
 * six points de côté se manquent facilement. */
static int poignee_touchee(NSPoint p)
{
    if (!gFloating || !gClipboard) return 0;
    for (int k = 1; k <= 4; k++)
        if (NSPointInRect(p, NSInsetRect(poignee_rect(k), -2, -2))) return k;
    return 0;
}

/* L'image src redessinée à w × h, dans le format de copy_rect (RVBA, 8
 * bits, non planaire) : celui que stamp_clipboard sait poser. */
static NSBitmapImageRep *image_etiree(NSBitmapImageRep *src, int w, int h)
{
    if (!src || w < 1 || h < 1) return nil;
    NSBitmapImageRep *dst = [[NSBitmapImageRep alloc]
        initWithBitmapDataPlanes:NULL pixelsWide:w pixelsHigh:h
        bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES isPlanar:NO
        colorSpaceName:NSCalibratedRGBColorSpace bytesPerRow:0 bitsPerPixel:0];
    NSGraphicsContext *ctx = dst ? [NSGraphicsContext graphicsContextWithBitmapImageRep:dst] : nil;
    if (!ctx) return nil;
    [NSGraphicsContext saveGraphicsState];
    [NSGraphicsContext setCurrentContext:ctx];
    [ctx setImageInterpolation:NSImageInterpolationHigh];
    [src drawInRect:NSMakeRect(0, 0, w, h) fromRect:NSZeroRect
          operation:NSCompositingOperationCopy fraction:1.0
     respectFlipped:NO hints:nil];
    [NSGraphicsContext restoreGraphicsState];
    return dst;
}

/* Commence à tirer la poignée k : retient l'originale si elle a changé, et
 * le coin opposé. */
static void poignee_commence(int k)
{
    if (!gFloatOrig || gFloatEtiree != gClipboard) {
        gFloatOrig = gClipboard;
        gFloatOrigW = gClipW;
        gFloatOrigH = gClipH;
        gFloatOrigPtsCount = gClipPtsCount;
        memcpy(gFloatOrigPts, gClipPts, sizeof gClipPts[0] * (size_t)gClipPtsCount);
    }
    gFloatAncre = poignee_coin(((k + 1) % 4) + 1);   /* 1↔3, 2↔4 */
    gFloatPoignee = k;
}

/* La poignée tirée jusqu'en p. Le côté tiré ne passe pas de l'autre côté
 * du coin opposé : la taille s'arrête à un point. Bornée à 8 192 points de
 * côté, qui tiennent déjà 256 Mo. */
static void poignee_tire(NSPoint p, BOOL proportions)
{
    int k = gFloatPoignee;
    int sx = (k == 2 || k == 3) ? 1 : -1;     /* poignée à droite */
    int sy = (k == 3 || k == 4) ? 1 : -1;     /* poignée en bas (vue retournée) */
    double w = (p.x - gFloatAncre.x) * sx, h = (p.y - gFloatAncre.y) * sy;
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    if (proportions && gFloatOrigW > 0 && gFloatOrigH > 0) {
        double s = MAX(w / gFloatOrigW, h / gFloatOrigH);
        w = gFloatOrigW * s;
        h = gFloatOrigH * s;
    }
    int W = (int)lround(MIN(MAX(w, 1), 8192)), H = (int)lround(MIN(MAX(h, 1), 8192));
    if (W != gClipW || H != gClipH) {
        NSBitmapImageRep *n = image_etiree(gFloatOrig, W, H);
        if (!n) return;
        gClipboard = n;
        gFloatEtiree = n;
        gClipW = W;
        gClipH = H;
        gClipPtsCount = gFloatOrigPtsCount;
        for (int i = 0; i < gClipPtsCount; i++)
            gClipPts[i] = NSMakePoint(gFloatOrigPts[i].x * W / gFloatOrigW,
                                      gFloatOrigPts[i].y * H / gFloatOrigH);
    }
    gFloatPos = NSMakePoint(sx > 0 ? gFloatAncre.x : gFloatAncre.x - gClipW,
                            sy > 0 ? gFloatAncre.y : gFloatAncre.y - gClipH);
}

/* Fourmis de feu */
static NSTimer *gAntsTimer = nil;
static CGFloat  gAntsPhase = 0.0;

@interface HCView ()
@property (nonatomic) BOOL lecteursEnAttente;   /* voir drawRect: et les players */
- (void)popupFlashTick:(NSTimer *)timer;
- (void)startAntsTimer;
- (void)stopAntsTimer;
@end

/* ABANDONNER LA SÉLECTION DE PEINTURE, EN UN SEUL ENDROIT.
 *
 * Ce nettoyage existait, écrit à la main dans « choose … tool ». Le CLIC dans
 * la palette d'outils, lui, ne le faisait pas : prendre la main en cliquant
 * laissait les fourmis en place et la sélection vivante. Et un changement de
 * carte ne le faisait pas davantage — la sélection suivait d'une carte à
 * l'autre, portant sur des pixels qui n'étaient plus là.
 *
 * Deux chemins pour un même geste, dont un seul complet : c'est exactement la
 * divergence qui s'installe quand on recopie au lieu d'appeler. Une fonction,
 * et les trois chemins la partagent.
 *
 * La minuterie des fourmis s'arrête avec : sans elle, elle continuerait de
 * redessiner un cadre qui n'entoure plus rien, quinze fois par seconde. */
/* LA SÉLECTION D'OBJET, VUE DU DEHORS.
 *
 * gSelected est un champ de HCDoc depuis qu'il est par document, et gDoc est
 * privé à ce fichier. La palette des outils et le dialogue Infos en ont
 * pourtant besoin : deux verbes plutôt qu'une variable partagée, et le
 * document actif reste le seul à décider de quoi on parle.
 *
 * C'est la même raison qui avait fait de hc_pp_oublie un verbe plutôt que
 * deux globales sorties de leur fichier. */
Object *hcv_selection(void)          { return gSelected; }
void    hcv_selectionne(Object *o)   { gSelected = o; }

void hcv_abandonne_selection(void)
{
    gSelRectActive  = NO;
    gSelRectDrawing = NO;
    gLassoActive    = NO;
    gLassoDrawing   = NO;
    gLassoCount     = 0;
    gFreeDrawing    = NO;
    gFreeCount      = 0;
    /* La ligne brisée en cours est JETÉE, pas gravée, comme le tracé libre
     * juste au-dessus. C'est la convention de cette fonction — elle laisse
     * tomber ce qui n'est pas terminé — et l'aperçu est en bleu, la couleur
     * que ce fichier emploie pour ce qui n'est pas encore inscrit.
     *
     * Graver à l'abandon aurait été défendable, et c'est même ce que
     * j'allais faire ; la convention qui existait déjà a tranché mieux que
     * mon intuition. */
    gPolyDrawing    = NO;
    gPolyCount      = 0;
    hcv_suivi_souris(0);
    [gView stopAntsTimer];
}

/* Une partie mérite-t-elle d'être redessinée ? La marge couvre le cadre
 * d'édition et le liseré de sélection, qui débordent un peu. */
static inline BOOL part_touche(Object *o, NSRect sale) {
    if (!o) return NO;
    return NSIntersectsRect(sale, NSMakeRect(o->x - 8, o->y - 8,
                                             o->w + 16, o->h + 16));
}
static NSPoint constrain_to_axis(NSPoint start, NSPoint current) {
    CGFloat dx = fabs(current.x - start.x);
    CGFloat dy = fabs(current.y - start.y);
    if (dx > dy) {
        return NSMakePoint(current.x, start.y);
    } else {
        return NSMakePoint(start.x, current.y);
    }
}

/* ═══ LA GRILLE ════════════════════════════════════════════════════════
 *
 * Huit pixels, le pas d'HyperCard. Ce n'est pas un chiffre rond gratuit :
 * c'est le côté d'une trame, si bien qu'une forme calée tombe sur les bords
 * du motif qui la remplit.
 *
 * CE QUI SE CALE, ET CE QUI NE SE CALE PAS. Les outils de FORME — ligne,
 * rectangle, ovale —, le rectangle de sélection, et les objets qu'on
 * déplace, redimensionne ou crée. PAS le crayon, le pinceau, l'aérographe,
 * la gomme, le tracé libre ni le lasso : caler une main levée sur huit
 * pixels ne la contraint pas, elle la rend inutilisable — on ne dessinerait
 * plus que des pointillés. La règle est donc « ce qui a des COINS se cale »,
 * et elle se tient sans exception à retenir.
 *
 * LES OBJETS SONT UNE EXTENSION À NOUS. Chez HyperCard la grille ne touche
 * que la peinture ; les boutons se traînent au pixel. Mais aligner deux
 * boutons est justement ce pour quoi on allume une grille, et s'en priver
 * par fidélité aurait été fidèle à la lettre contre l'usage. C'est écrit ici
 * pour qu'on sache lequel des deux on a choisi, et pourquoi.
 *
 * On cale le RÉSULTAT et non la souris : deux boutons posés grille allumée
 * ont exactement le même x, ce qui est le service rendu. Caler l'écart de
 * la souris n'aurait aligné que les gestes, pas les objets.
 *
 * Grille éteinte, les deux fonctions sont l'identité — les appelants n'ont
 * donc aucun test à faire, et aucun ne peut oublier d'en faire un. */
#define HCV_GRILLE 8

static int hcv_cale(int v)
{
    if (!gGrid) return v;
    return (int)lround((double)v / HCV_GRILLE) * HCV_GRILLE;
}

static NSPoint hcv_cale_pt(NSPoint p)
{
    if (!gGrid) return p;
    return NSMakePoint((CGFloat)hcv_cale((int)lround(p.x)),
                       (CGFloat)hcv_cale((int)lround(p.y)));
}

/* ═══ FATBITS ══════════════════════════════════════════════════════════
 *
 * Le calque grossi huit fois, pour poser les pixels un par un.
 *
 * TOUT TIENT DANS UNE TRANSFORMATION, ET C'EST LE SEUL MOYEN QUE CE SOIT SÛR.
 *
 * Le chemin de peinture traite quatre-vingt-six points comme des coordonnées
 * de calque — le crayon, les formes, le lasso, la sélection, le texte, la
 * sélection flottante. Les convertir un à un aurait demandé de tous les
 * trouver, et celui qu'on aurait oublié aurait dessiné à côté : une écriture
 * qui se pose ailleurs que là où on l'envoie, exactement la famille de défaut
 * qu'on passe ses soirées à traquer.
 *
 * Mais ces quatre-vingt-six points viennent tous de DEUX lignes — la
 * conversion en tête de mouseDown: et de mouseDragged:. Les cinq autres
 * conversions du fichier servent aux menus surgissants, au survol, à la
 * molette et au clic de l'outil main : toutes sous l'outil BROWSE, donc hors
 * de FatBits par construction. Transformer à la frontière laisse donc les
 * quatre-vingt-six sites inchangés, et il n'y a rien à oublier.
 *
 * Le dessin, lui, passe par une seule NSAffineTransform posée autour du
 * corps de drawRect:. D'où la séparation en drawCardContent: — le corps a
 * plusieurs `return`, et un état graphique sauvé avant eux se serait perdu
 * sur l'un des chemins. Le wrapper restaure toujours, quel que soit le
 * chemin qu'a pris le corps.
 *
 * FATBITS N'EST ACTIF QU'AVEC UN OUTIL DE PEINTURE, et cela règle trois
 * choses d'un coup : l'éditeur de champ est une vraie sous-vue d'AppKit et
 * ne suivrait pas la transformation ; les menus surgissants et le survol
 * gardent leurs coordonnées ; et choisir la main fait sortir de FatBits sans
 * qu'on ait à le débrancher — l'état reste, et revient avec le crayon.
 *
 * OPTION-GLISSER DÉPLACE LA FENÊTRE GROSSIE, COMME DANS HYPERCARD : relevé
 * DANS HYPERCARD (Basilisk II) par l'utilisatrice le 27 octobre, « dans
 * hyper card option scroll fonctionne ». Sous FatBits, Option ne veut donc
 * plus dire que cela, quel que soit l'outil de peinture : ni copie d'une
 * sélection qu'on glisse, ni forme centrée. Hors de FatBits, Option garde
 * ses deux sens. Ce que fait HyperCard d'une sélection Option-glissée SOUS
 * FatBits, et si son curseur devient une main dès qu'Option est tenue :
 * NON MESURÉ.
 *
 * CE QUI EST DE NOUS : le ⌘-glisser, qui fait la même chose — écrit avant la
 * mesure, quand Option paraissait pris, et gardé : aucun outil de peinture
 * ne se sert de ⌘. Le défilement automatique quand on dessine près du bord,
 * qu'HyperCard ferait selon un souvenir : NON MESURÉ, donc pas fait. */
#define HCV_FATBITS 8

static NSPoint gFatOrigine  = {0, 0};  /* coin du calque montré, en pixels de calque */
static NSPoint gFatDernier  = {0, 0};  /* dernier point peint : on centre dessus */
/* LE DÉPLACEMENT SE MESURE CONTRE CE QUI NE BOUGE PAS.
 *
 * On garde le point de la VUE et l'origine, tous deux pris À LA SAISIE. La
 * première version soustrayait le point de CALQUE courant — lequel se
 * calcule à partir de l'origine, qui venait justement de changer : chaque
 * mouvement se mesurait contre une référence qu'il avait lui-même déplacée,
 * et le glissement s'emballait. Le point de vue, lui, ne dépend de rien. */
static BOOL    gFatGlisse   = NO;      /* ⌘-glisser en cours */
static NSPoint gFatSaisiVue = {0, 0};  /* le point de la VUE à la saisie */
static NSPoint gFatSaisiOrg = {0, 0};  /* l'origine à la saisie */

/* Un outil qui DESSINE, par opposition à ceux qui manipulent des objets.
 *
 * Écrit une fois, parce que la question se pose à trois endroits — le
 * dessin, la souris, la coche du menu — et que trois copies du même « tout
 * sauf BROWSE, BUTTON et FIELD » auraient divergé au premier outil ajouté. */
static BOOL hcv_outil_peint(void)
{
    return gTool != TOOL_BROWSE && gTool != TOOL_BUTTON && gTool != TOOL_FIELD;
}

/* FatBits est-il EN VIGUEUR ? Allumé ne suffit pas : il faut aussi un outil
 * qui peigne. Les deux questions sont ici, une fois. */
static BOOL hcv_fat(void)
{
    return gFatBits && hcv_outil_peint();
}

/* Le point de la vue → le point du calque. L'identité hors FatBits, donc les
 * appelants n'ont aucun test à faire — la même règle que hcv_cale_pt. */
static NSPoint hcv_vue_vers_calque(NSPoint p)
{
    if (!hcv_fat()) return p;
    return NSMakePoint(gFatOrigine.x + p.x / HCV_FATBITS,
                       gFatOrigine.y + p.y / HCV_FATBITS);
}

/* Le morceau de calque que la vue montre. En dehors de FatBits, la vue
 * entière — ce qui est exactement ce que le dessin attendait déjà. */
static NSRect hcv_fat_zone(NSRect vue)
{
    if (!hcv_fat()) return vue;
    return NSMakeRect(gFatOrigine.x, gFatOrigine.y,
                      vue.size.width  / HCV_FATBITS,
                      vue.size.height / HCV_FATBITS);
}

/* Centrer la fenêtre grossie sur un point du calque, sans sortir du calque.
 * Appelé quand on ALLUME FatBits : sans cela on tomberait sur le coin
 * supérieur gauche, qui n'est presque jamais ce qu'on regardait. */
static void hcv_fat_centre(NSPoint sur, NSRect vue, NSRect visible)
{
    CGFloat w = vue.size.width  / HCV_FATBITS;
    CGFloat h = vue.size.height / HCV_FATBITS;
    /* Au milieu de ce qui se VOIT : la vue entière, sauf carte qui défile. */
    CGFloat x = sur.x - NSMidX(visible) / HCV_FATBITS;
    CGFloat y = sur.y - NSMidY(visible) / HCV_FATBITS;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x > vue.size.width  - w) x = vue.size.width  - w;
    if (y > vue.size.height - h) y = vue.size.height - h;

    /* L'ORIGINE EST UN NOMBRE ENTIER DE PIXELS DE CALQUE, et c'est ce qui
     * fait tenir la grille sur le dessin.
     *
     * Elle ne l'était pas : « sur − moitié de la vue » tombe sur un demi, un
     * quart, ce qu'on veut. Un pixel de calque L s'affiche en (L − origine)
     * × 8 ; avec une origine fractionnaire il tombe entre deux multiples de
     * huit, alors que les traits de la grille, eux, sont posés SUR les
     * multiples de huit. Les deux glissaient donc l'un par rapport à l'autre,
     * d'une fraction de case — visible à l'œil dès qu'on dessine.
     *
     * Arrondir ici et pas au moment de tracer : c'est l'origine qui doit être
     * entière, puisque c'est elle que partagent le dessin et la grille.
     * Arrondir à l'affichage aurait recalé les traits sur eux-mêmes et laissé
     * le décalage où il était.
     *
     * Après l'arrondi les bornes tiennent encore : les deux extrémités du
     * domaine, 0 et (taille − w), sont des multiples de huit dès que la carte
     * l'est, et floor ne fait que rapprocher de zéro. */
    gFatOrigine = NSMakePoint(floor(x), floor(y));
}

/* LE CENTRAGE EST-IL ACTIF EN CE MOMENT ?
 *
 * Deux sources, et elles ne sont pas de même nature : gCentered est un MODE —
 * l'article de menu, « set the centered to true » —, la touche Option est un
 * GESTE, le temps d'un tracé.
 *
 * Elles se combinent par OU EXCLUSIF, et non par OU : quand le mode est
 * allumé, Option rend l'autre comportement — coin à coin — au lieu de ne
 * plus rien faire. Une touche morte la moitié du temps se lit comme une
 * panne, et un modificateur qui INVERSE le réglage est la convention qu'on
 * attend partout ailleurs.
 *
 * Une seule fonction pour les deux appels — l'aperçu bleu pendant le glissé
 * et la gravure au relâchement. Ils lisaient chacun leur propre
 * « optionDown » : deux copies d'une même règle, dont l'une aurait fini par
 * ignorer gCentered et montrer autre chose que ce qu'elle grave. */
static BOOL hcv_centre_actif(NSEventModifierFlags flags)
{
    BOOL option = (flags & NSEventModifierFlagOption) != 0;
    return gCentered ? !option : option;
}

static NSRect compute_shape_rect(NSPoint start, NSPoint end, BOOL centered) {
    if (centered) {
        CGFloat dx = fabs(end.x - start.x);
        CGFloat dy = fabs(end.y - start.y);
        return NSMakeRect(start.x - dx, start.y - dy, dx * 2, dy * 2);
    } else {
        return NSMakeRect(MIN(start.x, end.x), MIN(start.y, end.y),
                          fabs(end.x - start.x), fabs(end.y - start.y));
    }
}

/* GRAVER UNE FORME TIRÉE de start à end — le relâchement de la souris, et
 * chaque copie de la traînée de Draw Multiple. Une seule fonction pour les
 * deux : la traînée qui graverait autrement que le relâchement laisserait des
 * copies qui ne ressemblent pas à la dernière. */
static void hcv_grave_forme(NSBitmapImageRep *rep, NSPoint start, NSPoint end,
                            BOOL centre)
{
    NSRect box = compute_shape_rect(start, end, centre);
    NSPoint finalStart = box.origin;
    NSPoint finalEnd = NSMakePoint(box.origin.x + box.size.width, box.origin.y + box.size.height);

    if (gTool == TOOL_LINE) {
        if (centre) {
            NSPoint opposite = NSMakePoint(2 * start.x - end.x,
                                           2 * start.y - end.y);
            paint_shape(rep, TOOL_LINE, opposite, end, [NSColor blackColor], gLineWidth);
        } else {
            paint_shape(rep, TOOL_LINE, start, end, [NSColor blackColor], gLineWidth);
        }
    } else if (gTool == TOOL_REGPOLY) {
        /* CENTRE → RAYON, sans passer par la boîte : finalStart et
         * finalEnd sont les coins du rectangle englobant, et s'en servir
         * ici aurait placé le polygone dans un coin, plus petit, et sans
         * l'angle du geste. L'aperçu, lui, montrait la bonne forme — on
         * aurait donc eu un outil qui grave autre chose que ce qu'il
         * annonce, ce qui est la pire des deux erreurs. */
        if (gShapeFilled)
            fill_shape(rep, gTool, start, end);
        paint_shape(rep, gTool, start, end, [NSColor blackColor], gLineWidth);
    } else {
        if (gShapeFilled)
            fill_shape(rep, gTool, finalStart, finalEnd);
        paint_shape(rep, gTool, finalStart, finalEnd, [NSColor blackColor], gLineWidth);
    }
}

/* L'ÉCART DE DRAW MULTIPLE : le plus grand des deux déplacements, en pixels.
 * Le bord d'une forme qui suit la souris avance d'autant — c'est l'espace
 * entre deux copies que « the multiSpace » borne par en dessous. */
static CGFloat hcv_multi_ecart(NSPoint a, NSPoint b)
{
    return MAX(fabs(b.x - a.x), fabs(b.y - a.y));
}


/* La couleur du nom d'un bouton.
 *
 * Un bouton désactivé écrit en gris, comme les contrôles grisés du Toolbox que
 * HyperCard a repris : c'est le seul signe visible qu'il est inerte, puisqu'il
 * garde sa place et son cadre. Le gris l'emporte sur l'allumage — un bouton
 * désactivé n'a de toute façon aucune raison d'être allumé. */
static NSColor *btn_label_color(Object *o, NSColor *normale) {
    if (o->type == OBJ_BUTTON && !o->enabled)
        return [NSColor colorWithWhite:0.55 alpha:1.0];
    return normale;
}

/* LES COULEURS D'UN BOUTON — l'extension (hc_core.h, champs backcolor…).
 * Rien de posé, rien de changé : les couleurs par défaut sont le blanc et le
 * noir qu'HyperCard employait, et que ce fichier écrivait en dur. */
static NSColor *hcv_couleur_posee(int c, int alpha, NSColor *defaut)
{
    if (!c) return defaut;
    int rvb = HC_COUL_RVB(c);
    return [NSColor colorWithDeviceRed:((rvb >> 16) & 255) / 255.0
                                 green:((rvb >> 8) & 255) / 255.0
                                  blue:(rvb & 255) / 255.0
                                 alpha:HC_ALPHA(alpha) / 255.0];
}

/* REMPLIR EN MÉLANGEANT. NSRectFill RECOPIE la couleur, alpha compris : un
 * bouton à moitié transparent aurait EFFACÉ la trame derrière lui au lieu de
 * la laisser voir — l'inverse de ce que l'utilisatrice demandait. Pour une
 * couleur opaque, recopier et mélanger donnent le même pixel : rien ne
 * change pour les boutons d'avant. */
static void hcv_remplit(NSRect r)
{
    NSRectFillUsingOperation(r, NSCompositingOperationSourceOver);
}

/* L'intérieur : backColor, ou hiliteColor quand le bouton est allumé. */
static NSColor *btn_fond(Object *o, BOOL on)
{
    return on ? hcv_couleur_posee(o->hilitecolor, o->hilitealpha, [NSColor blackColor])
              : hcv_couleur_posee(o->backcolor,   o->backalpha,   [NSColor whiteColor]);
}

/* Le contour et le titre : foreColor. */
static NSColor *btn_trait(Object *o)
{
    return hcv_couleur_posee(o->forecolor, o->forealpha, [NSColor blackColor]);
}

/* LA MARQUE D'UNE CASE OU D'UN RADIO — la croix, le point. C'est ce qui
 * « s'allume » sur eux : leur intérieur ne noircit pas, comme celui d'un
 * bouton ordinaire. hiliteColor la teinte donc si elle est posée ; sinon
 * elle suit foreColor, comme le cadre — noire quand rien n'est posé. */
static NSColor *btn_marque(Object *o)
{
    return o->hilitecolor ? btn_fond(o, YES) : btn_trait(o);
}

/* LES COULEURS D'UN CHAMP — son fond et son cadre, l'extension accordée le
 * 11 octobre au soir (couleur_objet, hc_core.c). Mêmes défauts que le dessin
 * d'avant, le blanc et le noir : un champ sans couleur posée se dessine
 * exactement comme avant. */
static NSColor *champ_fond(Object *o)
{
    return hcv_couleur_posee(o->backcolor, o->backalpha, [NSColor whiteColor]);
}

static NSColor *champ_trait(Object *o)
{
    return hcv_couleur_posee(o->forecolor, o->forealpha, [NSColor blackColor]);
}

/* Un CADRE qui mélange, comme hcv_remplit : NSFrameRect recopie la couleur, et
 * un cadre à moitié transparent effacerait ce qu'il borde. */
static void hcv_cadre(NSRect r)
{
    NSFrameRectWithWidthUsingOperation(r, 1.0, NSCompositingOperationSourceOver);
}

/* L'OMBRE PORTÉE du style « shadow » : trois points en bas et à droite de r,
 * le rectangle entier, ombre comprise. On ne peint que les deux bandes qui
 * dépassent du corps, et RIEN DESSOUS.
 *
 * Avant, on remplissait tout le rectangle décalé, puis le corps par-dessus :
 * juste tant que le corps était opaque, il recouvrait l'ombre. Avec un fond à
 * moitié transparent, l'ombre — foreColor, noire si rien n'est posé — se
 * voyait à travers tout le corps : « la transparence fait tout le champ noir
 * avec la couleur du foreColor », vu par l'utilisatrice le 12 octobre. Sous
 * un corps opaque, les deux dessins donnent le même pixel. */
static void hcv_ombre(NSRect r)
{
    CGFloat w = r.size.width, h = r.size.height;
    if (w <= 3 || h <= 3) return;
    hcv_remplit(NSMakeRect(r.origin.x + w - 3, r.origin.y + 3, 3, h - 3));
    if (w > 6)
        hcv_remplit(NSMakeRect(r.origin.x + 3, r.origin.y + h - 3, w - 6, 3));
}

static void draw_btn_label(Object *o, NSString *s, NSRect r, BOOL on, CGFloat defSize) {
    if (!o->showname) return;
    CGFloat fs = o->textsize > 0 ? o->textsize : defSize;
    NSMutableParagraphStyle *ps = [[NSMutableParagraphStyle alloc] init];
    [ps setAlignment:NSTextAlignmentCenter];

    NSMutableDictionary *attrs =
        [obj_attrs(o, defSize, btn_label_color(o, (on && !o->hilitecolor)
                                                     ? [NSColor whiteColor]
                                                     : btn_trait(o))) mutableCopy];
    attrs[NSParagraphStyleAttributeName] = ps;

    NSRect tr = NSInsetRect(r, 4, 0);
    tr.origin.y += (r.size.height - fs * 1.2) / 2;
    hcv_dessine_texte(s, tr, attrs);
}

static void draw_edit_outline(NSRect r) {
    if (gTool != TOOL_BUTTON && gTool != TOOL_FIELD) return;
    [[NSColor colorWithWhite:0.6 alpha:1.0] setStroke];
    NSBezierPath *outline = [NSBezierPath bezierPathWithRect:r];
    [outline setLineWidth:1];
    CGFloat dash[] = {3, 2};
    [outline setLineDash:dash count:2 phase:0];
    [outline stroke];
}

static void draw_btn_frame(Object *o, NSRect r, BOOL on) {
    const char *st = o->style ? o->style : "rectangle";

    /* LE POLYGONE — l'extension. Sa forme vient du noyau (hc_bouton_sommets),
     * la même que voient within() et intersect() : ce qu'on voit est ce qui
     * touche. Les coordonnées de carte sont celles de la vue. */
    if (hc_est_polygone(o)) {
        static int xy[2 * HC_SOMMETS_MAX];
        int n = hc_bouton_sommets(o, xy, HC_SOMMETS_MAX);
        if (n < 2) return;
        NSBezierPath *p = [NSBezierPath bezierPath];
        [p moveToPoint:NSMakePoint(xy[0] + 0.5, xy[1] + 0.5)];
        for (int i = 1; i < n; i++)
            [p lineToPoint:NSMakePoint(xy[2 * i] + 0.5, xy[2 * i + 1] + 0.5)];
        if (n >= 3) {
            [p closePath];
            /* PAIR-IMPAIR, comme le clic, within() et intersect() — voir
             * dans_sommets, hc_core.c. AppKit remplit par défaut selon la
             * règle « non nulle » : pour une forme dont les côtés se
             * croisent, une zone aurait été peinte sans être cliquable. Ce
             * qu'on voit doit être ce qui touche. Rien ne change pour une
             * forme simple. */
            [p setWindingRule:NSWindingRuleEvenOdd];
            [btn_fond(o, on) setFill];
            [p fill];
        }
        [btn_trait(o) setStroke];
        [p setLineWidth:1];
        [p stroke];
        return;
    }

    if (strcmp(st, "transparent") == 0) {
        /* INVERSER, ET NON NOIRCIR — et le commentaire qui était ici disait déjà
         * la bonne règle : « HyperCard INVERSAIT la zone d'un bouton transparent
         * allumé ». Il l'annonçait, et la ligne d'en dessous remplissait la zone
         * de noir franc. Une porte annoncée et jamais percée, encore.
         *
         * Ça ne se voyait pas tant qu'une carte était blanche : inverser du
         * blanc ou le noircir donne le même rectangle noir. Le dessin importé l'a
         * rendu flagrant. « Découvrir HyperCard » peint les libellés de ses
         * quatorze boutons de menu DANS l'image du fond ; le bouton de la carte
         * courante, allumé, effaçait donc le sien sous un pavé noir — relevé à
         * l'usage, sur la capture d'écran de la pile convertie.
         *
         * La différence avec du blanc est l'inversion : 255 - D par composante.
         * Elle ne touche pas l'alpha, la destination étant opaque.
         *
         * Un bouton à ICÔNE ne s'inverse toujours pas par son fond : seule
         * l'encre de l'icône passe au blanc, ce dont draw_part se charge, et
         * c'est une décision prise à l'usage — « ni carré noir, ni icône qui
         * disparaît sur fond blanc ». On n'y touche pas. */
        if (on && o->icon == 0 && o->hilitecolor) {
            /* L'extension : une hiliteColor posée remplace l'inversion. */
            [btn_fond(o, on) setFill];
            hcv_remplit(r);
        } else if (on && o->icon == 0) {
            [[NSColor whiteColor] setFill];
            NSRectFillUsingOperation(r, NSCompositingOperationDifference);
        }
        return;
    }
    if (strcmp(st, "shadow") == 0) {
        NSRect body = NSMakeRect(r.origin.x, r.origin.y,
                                 r.size.width - 3, r.size.height - 3);
        [btn_trait(o) setFill];
        hcv_ombre(r);
        [btn_fond(o, on) setFill];
        hcv_remplit(body);
        [btn_trait(o) setStroke];
        NSBezierPath *bp = [NSBezierPath bezierPathWithRect:NSInsetRect(body, 0.5, 0.5)];
        [bp setLineWidth:1];
        [bp stroke];
        return;
    }
    if (strcmp(st, "roundRect") == 0 || strcmp(st, "roundrect") == 0) {
        NSBezierPath *p = [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(r, 0.5, 0.5)
                                                          xRadius:8 yRadius:8];
        [btn_fond(o, on) setFill];
        [p fill];
        [btn_trait(o) setStroke];
        [p setLineWidth:1];
        [p stroke];
        return;
    }
    if (strcmp(st, "oval") == 0) {
        NSBezierPath *p = [NSBezierPath bezierPathWithOvalInRect:NSInsetRect(r, 0.5, 0.5)];
        [btn_fond(o, on) setFill];
        [p fill];
        [btn_trait(o) setStroke];
        [p setLineWidth:1];
        [p stroke];
        return;
    }
    if (strcmp(st, "standard") == 0 || strcmp(st, "default") == 0) {
        NSBezierPath *p = [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(r, 2.5, 2.5)
                                                          xRadius:6 yRadius:6];
        [btn_fond(o, on) setFill];
        [p fill];
        [btn_trait(o) setStroke];
        [p setLineWidth:1];
        [p stroke];
        if (strcmp(st, "default") == 0) {
            NSBezierPath *o2 = [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(r, 1.5, 1.5)
                                                               xRadius:9 yRadius:9];
            [o2 setLineWidth:3];
            [o2 stroke];
        }
        return;
    }
    if (strcmp(st, "opaque") == 0) {
        [btn_fond(o, on) setFill];
        hcv_remplit(r);
        return;
    }
    [btn_fond(o, on) setFill];
    hcv_remplit(r);
    [btn_trait(o) setFill];
    NSFrameRectWithWidthUsingOperation(r, 1.0, NSCompositingOperationSourceOver);
}

/* Le code des boutons popup vient de TheJimmyJames (Macintosh Repository), dit
 * par l'utilisatrice le 24 décembre ; il est nommé dans « About ». */
static void close_popup_menu(void) {
    [gPopupFlashTimer invalidate];
    gPopupFlashTimer = nil;
    gPopupTarget = NULL;
    gPopupItems = nil;
    gPopupItemLines = nil;
    gPopupRect = NSZeroRect;
    gPopupRowHeight = 0;
    gPopupKeyboardRow = -1;
    gPopupChosenRow = -1;
    gPopupFlashInverted = NO;
    gPopupFlashToggles = 0;
}

static BOOL popup_row_is_enabled(NSInteger row) {
    return row >= 0 && row < (NSInteger)gPopupItems.count;
}

static NSInteger popup_row_at_point(NSPoint p) {
    if (!NSPointInRect(p, gPopupRect) || gPopupRowHeight <= 0) return -1;
    NSInteger row = (NSInteger)floor((p.y - gPopupRect.origin.y - 1) /
                                     gPopupRowHeight);
    return popup_row_is_enabled(row) ? row : -1;
}

/* LARGEUR DE LA ZONE DE TITRE D'UN BOUTON POPUP.
 *
 * HyperCard écrit le titre d'un popup HORS du cadre, à gauche, et la boîte
 * encadrée n'occupe que le reste de la largeur ; c'est ce partage que sa
 * propriété « titleWidth » règle. Ici, le titre est le NOM du bouton et son
 * apparition suit « showName » — le réglage existait déjà et ne servait à
 * rien sur un popup, puisque le nom ne s'affichait jamais.
 *
 * La largeur se MESURE sur le texte plutôt que de se stocker. Une valeur
 * stockée serait une seconde source de vérité que le dessin devrait obéir, et
 * il faudrait la persister, la régler à la main, et la reprendre à chaque
 * changement de police. Mesurer ne coûte rien et ne peut pas se désaccorder.
 *
 * Ce calcul est partagé par le dessin et par la position du menu déroulant :
 * les deux doivent tomber au même endroit, sinon le menu s'ouvre décalé de la
 * boîte qu'on vient de cliquer. */
static CGFloat popup_title_width(Object *o)
{
    if (!o || o->type != OBJ_BUTTON) return 0;
    const char *st = o->style ? o->style : "rectangle";
    if (strcmp(st, "popup") != 0) return 0;
    if (!o->showname || !o->name || !*o->name) return 0;

    NSDictionary *attrs = obj_attrs(o, 12, nil);
    NSString *nom = hcv_texte(o->name);
    CGFloat w = ceil([nom sizeWithAttributes:attrs].width) + 10;

    /* Il doit RESTER de quoi voir l'article choisi et la flèche : un nom plus
     * long que le bouton mangerait la boîte entière, et l'on cliquerait sur un
     * popup dont on ne voit plus la sélection. Quarante-quatre points, c'est
     * la flèche plus de quoi lire deux ou trois caractères. */
    CGFloat place = o->w - 44;
    if (place < 0) place = 0;
    return w > place ? place : w;
}

static void open_popup_menu(Object *o, HCView *view) {
    if (!o->contents || !*o->contents) return;
    NSArray<NSString *> *raw = [hcv_texte(o->contents)
                                componentsSeparatedByString:@"\n"];
    NSMutableArray<NSString *> *items = [NSMutableArray array];
    NSMutableArray<NSNumber *> *lines = [NSMutableArray array];
    for (NSUInteger i = 0; i < raw.count; i++) {
        if (raw[i].length == 0) continue;
        [items addObject:raw[i]];
        [lines addObject:@(i + 1)];
    }
    if (items.count == 0) return;

    NSDictionary *attrs = obj_attrs(o, 12, nil);
    /* Le menu s'ouvre sous la BOÎTE, pas sous le rectangle entier : quand un
     * titre occupe la gauche, s'aligner sur o->x ouvrirait le menu décalé de
     * la boîte qu'on vient de cliquer. */
    CGFloat tw = popup_title_width(o);
    CGFloat width = o->w - tw;
    for (NSString *item in items)
        width = MAX(width, ceil([item sizeWithAttributes:attrs].width) + 24);
    gPopupRowHeight = MAX(16, ceil([@"Ag" sizeWithAttributes:attrs].height) + 4);
    CGFloat height = gPopupRowHeight * items.count;
    NSRect bounds = view.bounds;
    CGFloat x = MIN(MAX(0, o->x + tw), MAX(0, bounds.size.width - width - 3));
    CGFloat y = o->y + o->h;
    if (y + height + 3 > bounds.size.height) y = MAX(0, o->y - height);

    gPopupTarget = o;
    gPopupItems = items.copy;
    gPopupItemLines = lines.copy;
    gPopupRect = NSMakeRect(x, y, width, height);
    gPopupOpenedAt = [NSDate timeIntervalSinceReferenceDate];
    NSUInteger selected = [gPopupItemLines indexOfObject:@(o->selectedline)];
    gPopupKeyboardRow = selected == NSNotFound ? 0 : (NSInteger)selected;
    [view.window makeFirstResponder:view];
    [view.window setAcceptsMouseMovedEvents:YES];
    [view setNeedsDisplay:YES];
}

static void draw_popup_menu(void) {
    if (!gPopupTarget || gPopupItems.count == 0) return;
    [[NSColor blackColor] setFill];
    NSRectFill(NSOffsetRect(gPopupRect, 3, 3));
    [[NSColor whiteColor] setFill];
    NSRectFill(gPopupRect);
    [[NSColor blackColor] setStroke];
    [[NSBezierPath bezierPathWithRect:NSInsetRect(gPopupRect, .5, .5)] stroke];

    NSDictionary *attrs = obj_attrs(gPopupTarget, 12, nil);
    for (NSUInteger i = 0; i < gPopupItems.count; i++) {
        NSRect row = NSMakeRect(gPopupRect.origin.x + 1,
                                gPopupRect.origin.y + i * gPopupRowHeight + 1,
                                gPopupRect.size.width - 2, gPopupRowHeight);
        BOOL selected = (NSInteger)i == gPopupKeyboardRow && !gPopupFlashInverted;
        if (selected) { [[NSColor blackColor] setFill]; NSRectFill(row); }
        NSMutableDictionary *rowAttrs = attrs.mutableCopy;
        rowAttrs[NSForegroundColorAttributeName] = selected ? NSColor.whiteColor : NSColor.blackColor;
        NSString *title = gPopupItems[i];
        CGFloat textHeight = [title sizeWithAttributes:rowAttrs].height;
        [title drawAtPoint:NSMakePoint(row.origin.x + 14, row.origin.y + floor((row.size.height - textHeight) / 2))
            withAttributes:rowAttrs];
        if (gPopupItemLines[i].integerValue == gPopupTarget->selectedline) {
            [(selected ? NSColor.whiteColor : NSColor.blackColor) setStroke];
            NSBezierPath *check = NSBezierPath.bezierPath;
            CGFloat cx = row.origin.x + 2, cy = row.origin.y + row.size.height / 2;
            [check moveToPoint:NSMakePoint(cx, cy)];
            [check lineToPoint:NSMakePoint(cx + 2, cy + 3)];
            [check lineToPoint:NSMakePoint(cx + 6, cy - 3)];
            check.lineWidth = 1.5;
            [check stroke];
        }
    }
}

static void choose_popup_row(HCView *view, NSInteger row) {
    if (!gPopupTarget || !popup_row_is_enabled(row)) return;
    gPopupTarget->selectedline = gPopupItemLines[row].intValue;
    hc_send(gPopupTarget, "mouseUp");
    close_popup_menu();
    [view setNeedsDisplay:YES];
}

static void flash_popup_selection(HCView *view, NSInteger row) {
    if (!gPopupTarget || !popup_row_is_enabled(row)) return;
    gPopupKeyboardRow = row;
    gPopupChosenRow = row;
    gPopupFlashInverted = NO;
    gPopupFlashToggles = 6;
    [gPopupFlashTimer invalidate];
    gPopupFlashTimer = [NSTimer scheduledTimerWithTimeInterval:1.0 / 15.0
                                                         target:view
                                                       selector:@selector(popupFlashTick:)
                                                       userInfo:nil repeats:YES];
    [view setNeedsDisplay:YES];
}

/* UNE CHAÎNE POUR APPKIT, JAMAIS NIL.
 *
 * +stringWithUTF8String: rend NIL dès que les octets ne sont pas de l'UTF-8
 * valide. Passé tel quel à -setStringValue:, AppKit lève une assertion et
 * l'application S'ARRÊTE :
 *
 *     Invalid parameter not satisfying: aString != nil
 *     -[NSCell setStringValue:] ... -[HCView(Dialogs) iconRefresh]
 *
 * Relevé à l'usage, dans l'éditeur d'icônes. La cause était ailleurs — un
 * pointeur pendant, corrigé dans Hciconedit.m — mais la trace a montré une
 * famille : HUIT endroits passaient le résultat de +stringWithUTF8String:
 * directement à -setStringValue:, pour un nom de bouton, de champ, de carte,
 * de fond, de pile, d'icône, ou pour la boîte de message. Tous ces noms
 * viennent du FICHIER, et un .stack édité à la main ou tronqué peut porter
 * n'importe quels octets. Un seul suffit pour arrêter l'application.
 *
 * ON SE RABAT SUR LATIN-1, qui ne peut PAS échouer : chacun de ses 256 octets
 * a un caractère. Ce n'est pas deviner l'encodage — c'est montrer ce qu'il y a
 * plutôt que de s'arrêter. Un nom qui s'affiche de travers se répare ; une
 * application qui plante, non.
 *
 * LE PREMIER PASSAGE N'AVAIT CORRIGÉ QUE -setStringValue:. Un audit en a
 * trouvé une quarantaine d'autres, et parmi eux des plantages du même ordre :
 *
 *   HCtext.m        @{ @"police" : nil } — un littéral de dictionnaire qui
 *                   reçoit nil lève une exception. Un champ dont la police
 *                   n'était pas de l'UTF-8 arrêtait l'application AU DESSIN.
 *   HCview.m        -initWithString:nil dans field_attr_string : un champ dont
 *                   le TEXTE portait un seul octet invalide, pareil.
 *   HCview.m        -setTitle:nil sur la fenêtre (nom de pile), -setString:nil
 *                   dans l'éditeur de script, -initWithTitle:nil pour un
 *                   article de menu, -addButtonWithTitle:nil pour « answer ».
 *   HCview.m        la boîte de message, rafraîchie en DEUX endroits dont un
 *                   seul passait par ici : le site jumeau classique.
 *
 * Il suffit d'un .stack retouché dans un éditeur réglé en Latin-1
 * (« Occidental ») : le lecteur n'impose pas l'UTF-8, et chaque accent devient
 * alors un octet invalide.
 *
 * Pour le texte d'un champ, le repli est cohérent avec utf16_from_byte, qui se
 * rabat déjà sur « un octet, une unité » quand l'UTF-8 ne se décode pas : les
 * plages et la sélection tombent donc là où Latin-1 les met, et restent
 * bornées à la longueur de la chaîne.
 *
 * Restent en +stringWithUTF8String: les tables de constantes du programme, et
 * les deux sites qui testent déjà nil et savent y renoncer. */
NSString *hcv_texte(const char *s)
{
    if (!s) return @"";
    NSString *t = [NSString stringWithUTF8String:s];
    if (t) return t;
    t = [NSString stringWithCString:s encoding:NSISOLatin1StringEncoding];
    return t ? t : @"";
}

/* UN ENTIER TAPÉ À LA MAIN, ET RIEN D'AUTRE.
 *
 * strtol sans pointeur de fin, ou -[NSString intValue], lisent le début et
 * jettent le reste : « 12abc », « 12.5 », « 18 toto » passaient pour 12, 12
 * et 18. Relevé par un audit des sources le 11 octobre dans « Other… » du
 * menu Style ; le dialogue de style de l'Info lisait son corps et son
 * interligne de la même façon. Ici, des blancs autour, un entier entre eux,
 * et c'est tout. Rend NO pour une chaîne vide, illisible ou hors des long. */
/* « ON A PEINT SUR CETTE PILE » : la marque que la question « Save
 * changes? » consulte à la fermeture (voir HCDocument). Demandée par
 * l'utilisatrice le 27 novembre, après une carte perdue en fermant une pile.
 *
 * Le noyau sait dire si une pile a changé, par son empreinte (hc_empreinte),
 * mais SANS le dessin : celui-ci vit ici, dans des calques, et ne lui revient
 * qu'à l'enregistrement. Version simple, choisie par elle : tout coup de
 * pinceau marque la pile de la carte courante, sans vérifier que l'image a
 * vraiment changé. Au pire, une question de trop ; jamais un dessin perdu.
 *
 * Posée là où le dessin s'écrit : beginPaintUndo (le passage des outils et du
 * menu Paint), Undo, Revert, et chaque paint_bitmap qui écrit hors de lui —
 * la peinture par script, le texte peint, le tramage, Couper, Coller,
 * l'aérographe. */
static NSMutableSet<NSValue *> *gPilesPeintes = nil;

void hcv_peinture_touchee(void)
{
    Object *o = hc_current_card();
    while (o && o->type != OBJ_STACK) o = o->owner;
    if (!o) return;
    if (!gPilesPeintes) gPilesPeintes = [NSMutableSet set];
    [gPilesPeintes addObject:[NSValue valueWithPointer:o]];
}

BOOL hcv_pile_peinte(Object *pile)
{
    return pile && [gPilesPeintes containsObject:[NSValue valueWithPointer:pile]];
}

/* Enregistrée, ou fermée : la marque s'efface. Fermée surtout, sans quoi une
 * pile neuve rendue à la même adresse hériterait d'un dessin qu'elle n'a pas. */
void hcv_pile_peinte_oublie(Object *pile)
{
    if (pile) [gPilesPeintes removeObject:[NSValue valueWithPointer:pile]];
}

BOOL hcv_entier_strict(const char *s, long *out)
{
    if (!s) return NO;
    while (*s == ' ' || *s == '\t') s++;
    if (!*s) return NO;
    char *fin = NULL;
    errno = 0;
    long v = strtol(s, &fin, 10);
    if (fin == s || errno == ERANGE) return NO;
    while (*fin == ' ' || *fin == '\t') fin++;
    if (*fin) return NO;
    if (out) *out = v;
    return YES;
}

static NSColor *slider_trait(Object *o)
{
    return o->enabled ? btn_trait(o) : [NSColor colorWithCalibratedWhite:0.6 alpha:1];
}

static NSColor *slider_plein(Object *o)
{
    return !o->enabled ? [NSColor colorWithCalibratedWhite:0.8 alpha:1]
        : hcv_couleur_posee(o->hilitecolor, o->hilitealpha,
                            [NSColor colorWithCalibratedWhite:0.47 alpha:1]);
}

static void slider_nom(Object *o, CGFloat y)
{
    if (!o->showname || !o->name || !o->name[0]) return;
    NSMutableParagraphStyle *ps = [[NSMutableParagraphStyle alloc] init];
    [ps setAlignment:NSTextAlignmentCenter];
    [ps setLineBreakMode:NSLineBreakByClipping];
    NSMutableDictionary *at = [obj_attrs(o, 10, btn_label_color(o, slider_trait(o))) mutableCopy];
    at[NSParagraphStyleAttributeName] = ps;
    [hcv_texte(o->name) drawInRect:NSMakeRect(o->x, y, o->w, 14) withAttributes:at];
}

/* LE ROTATOR : le même réglage, en rond (hc_core.h, hc_rotator_dessin). Les
 * points se calculent ici, plutôt que par bezierPathWithArc : la vue est
 * retournée, et le sens des angles s'y lit à l'envers. */
static NSPoint rond_point(NSPoint c, double rayon, double degres)
{
    double a = degres * M_PI / 180;
    return NSMakePoint(c.x + rayon * sin(a), c.y - rayon * cos(a));
}

static void rond_arc(NSPoint c, double rayon, double de, double vers, CGFloat w, NSColor *coul)
{
    if (vers - de < 0.5) return;
    NSBezierPath *p = [NSBezierPath bezierPath];
    int n = (int)ceil((vers - de) / 3);
    [p moveToPoint:rond_point(c, rayon, de)];
    for (int i = 1; i <= n; i++)
        [p lineToPoint:rond_point(c, rayon, de + (vers - de) * i / n)];
    [p setLineWidth:w];
    [p setLineJoinStyle:NSLineJoinStyleRound];
    [coul setStroke];
    [p stroke];
}

static NSBezierPath *rond_disque(NSPoint c, double rayon)
{
    return [NSBezierPath bezierPathWithOvalInRect:
            NSMakeRect(c.x - rayon, c.y - rayon, 2 * rayon, 2 * rayon)];
}

static void draw_rotator(Object *o, NSRect r)
{
    double g[5];
    hc_rotator_dessin(o, g);
    NSPoint c = NSMakePoint(o->x + g[0], o->y + g[1]);
    NSColor *trait = slider_trait(o);

    rond_arc(c, g[2], -136, 136, 4, trait);
    rond_arc(c, g[2], -134, 134, 2, [NSColor whiteColor]);
    rond_arc(c, g[2], -134, MIN(g[4], 134), 2, slider_plein(o));
    if (o->enabled) {
        [trait setFill];
        [rond_disque(NSMakePoint(c.x + 1, c.y + 1), g[3]) fill];
    }
    NSBezierPath *corps = rond_disque(c, g[3] - 0.5);
    [[NSColor whiteColor] setFill];
    [corps fill];
    [btn_fond(o, NO) setFill];
    [corps fill];
    [trait setStroke];
    [corps stroke];
    NSBezierPath *repere = [NSBezierPath bezierPath];
    [repere moveToPoint:rond_point(c, g[3] * 0.35, g[4])];
    [repere lineToPoint:rond_point(c, g[3] - 2, g[4])];
    [repere setLineWidth:2];
    [repere stroke];

    if (o->h >= 30) slider_nom(o, NSMaxY(r) - 14);
    draw_edit_outline(r);
}

/* UN SLIDER — la treizième pièce (hc_core.h, hc_slider_dessin) : le noyau dit
 * où sont la rainure et la tirette, ici on les peint, comme `habille` dans
 * web/index.html. Fore fait les traits, Back la tirette, Hilite la part déjà
 * parcourue. Plus haut que large, il est debout. */
static void draw_slider(Object *o, NSRect r)
{
    if (hc_est_rotator(o)) { draw_rotator(o, r); return; }
    int g[4], t[4];
    hc_slider_dessin(o, g, t);
    BOOL debout = hc_slider_debout(o), eteint = !o->enabled;
    NSColor *trait = slider_trait(o), *plein = slider_plein(o);
    NSRect rr = NSMakeRect(o->x + g[0], o->y + g[1], g[2], g[3]);
    NSRect tr = NSMakeRect(o->x + t[0], o->y + t[1], t[2], t[3]);

    [[NSColor whiteColor] setFill];
    NSRectFill(rr);
    NSRect fait = NSInsetRect(rr, 1, 1);
    if (debout) {
        CGFloat bas = NSMaxY(fait), haut = NSMidY(tr);
        fait.origin.y = haut;
        fait.size.height = bas > haut ? bas - haut : 0;
    } else {
        CGFloat l = NSMidX(tr) - NSMinX(fait);
        fait.size.width = l > 0 ? l : 0;
    }
    [plein setFill];
    NSRectFillUsingOperation(fait, NSCompositingOperationSourceOver);
    [trait setStroke];
    [[NSBezierPath bezierPathWithRoundedRect:NSInsetRect(rr, 0.5, 0.5)
                                     xRadius:2 yRadius:2] stroke];

    /* La tirette, avec l'ombre d'un point des boutons classiques. */
    if (!eteint) {
        [trait setFill];
        [[NSBezierPath bezierPathWithRoundedRect:NSOffsetRect(tr, 1, 1)
                                         xRadius:3 yRadius:3] fill];
    }
    NSBezierPath *corps = [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(tr, 0.5, 0.5)
                                                          xRadius:3 yRadius:3];
    [[NSColor whiteColor] setFill];
    [corps fill];
    [btn_fond(o, NO) setFill];
    [corps fill];
    [corps stroke];
    [trait setFill];
    NSRectFillUsingOperation(debout
        ? NSMakeRect(NSMinX(tr) + 4, NSMinY(tr) + floor(t[3] / 2.0), MAX(1, t[2] - 8), 1)
        : NSMakeRect(NSMinX(tr) + floor(t[2] / 2.0), NSMinY(tr) + 4, 1, MAX(1, t[3] - 8)),
        NSCompositingOperationSourceOver);

    /* La bande du nom : 14 points, en bas debout, en haut couché. */
    slider_nom(o, debout ? NSMaxY(r) - 14 : o->y);
    draw_edit_outline(r);
}

static void draw_part(Object *o) {
    if (!o->visible) return;

    NSRect r = NSMakeRect(o->x, o->y, o->w, o->h);

    /* Un player : du noir sous son film (la vue vidéo se pose par-dessus,
     * hcv_lecteurs_synchronise), visible tant qu'aucun film n'est chargé. */
    if (hc_est_player(o)) {
        [[NSColor blackColor] setFill];
        NSRectFill(r);
        return;
    }
    if (hc_est_slider(o)) {
        draw_slider(o, r);
        return;
    }

    if (o->type == OBJ_BUTTON) {
        const char *st = o->style ? o->style : "rectangle";
        BOOL isCheck  = (strcmp(st, "checkBox") == 0    || strcmp(st, "checkbox") == 0);
        BOOL isRadio  = (strcmp(st, "radioButton") == 0 || strcmp(st, "radiobutton") == 0);
        BOOL isTransp = (strcmp(st, "transparent") == 0);
        BOOL isPopup  = (strcmp(st, "popup") == 0);

        const char *nm = o->name ? o->name : "";
        NSString *s = hcv_texte(nm);
        /* Pour un bouton de fond non partagé, l'allumage vit dans la carte :
         * lire o->hilite donnerait le même état sur toutes les cartes du fond. */
        BOOL on = hc_hilite_of(o, hc_current_card());

        const HCIcon *ic = (o->icon ? hcicon_find(o->icon) : NULL);

        if (ic) {
            /* L'icône se centre dans la place qui lui revient.
             *
             * Quand le nom s'affiche, il occupe la bande du bas : l'icône se
             * centre alors dans les 36 points du haut, ce qui la remet à
             * o->y + 2. Sans nom, elle se centre dans TOUT le bouton — la
             * caler à o->y + 2 la décalait de deux points vers le bas sur un
             * bouton de 32 ou 34 de haut, soit la taille habituelle d'un
             * bouton à icône. */
            BOOL withName = (o->showname && o->h > 36);
            CGFloat iarea = withName ? 36 : o->h;
            CGFloat iy    = o->y + floor((iarea - 32) / 2.0);
            NSRect ir = NSMakeRect(floor(o->x + (o->w - 32)/2.0), floor(iy), 32, 32);

            draw_btn_frame(o, r, on);

            /* Bouton transparent allumé : l'inversion se limite à la FORME de
             * l'icône — l'encre passe au blanc, le blanc enclos passe au noir,
             * et la carte autour n'est pas touchée. Ni carré noir, ni icône
             * qui disparaît sur fond blanc. */
            if (on && isTransp) {
                hcicon_draw_inverted(ic, ir, 1.0);
            } else {
                [(on ? [NSColor whiteColor] : [NSColor blackColor]) setFill];
                hcicon_draw(ic, ir, 1.0);
            }
            draw_edit_outline(r);

            if (withName) {
                NSMutableParagraphStyle *ps = [[NSMutableParagraphStyle alloc] init];
                [ps setAlignment:NSTextAlignmentCenter];
                NSMutableDictionary *bat = [obj_attrs(o, 11,
                    btn_label_color(o, on ? [NSColor whiteColor]
                                          : [NSColor blackColor])) mutableCopy];
                bat[NSParagraphStyleAttributeName] = ps;
                /* Le texte ne suit plus iy : la bande du bas est fixe, elle
                 * commence sous les 36 points réservés à l'icône. */
                NSRect btr = NSMakeRect(o->x, o->y + 36, o->w, o->h - 36);

                /* Bouton transparent allumé : le nom s'inverse lui aussi.
                 *
                 * Pour du texte, inverser ne peut vouloir dire qu'une chose —
                 * fond noir, lettres blanches. On noircit donc DERRIÈRE, mais
                 * serré sur le texte plutôt qu'en bande large sur toute la
                 * largeur du bouton, dans le même esprit que l'icône dont
                 * l'inversion épouse la forme.
                 *
                 * Les autres styles ont déjà noirci tout leur corps dans
                 * draw_btn_frame : il n'y a rien à poser sous le texte. */
                if (on && isTransp) {
                    NSSize sz = [s sizeWithAttributes:bat];
                    NSRect tb = NSMakeRect(
                        floor(btr.origin.x + (btr.size.width - sz.width) / 2.0) - 1,
                        btr.origin.y,
                        ceil(sz.width) + 2,
                        ceil(sz.height));
                    [[NSColor blackColor] setFill];
                    NSRectFill(tb);
                }

                hcv_dessine_texte(s, btr, bat);
            }
        }
        else if (isCheck || isRadio) {
            CGFloat box = 14;
            CGFloat cy = o->y + o->h/2.0 - box/2.0;
            NSRect mark = NSMakeRect(o->x + 2, cy, box, box);

            /* LES COULEURS DE L'EXTENSION, comme sur les autres boutons :
             * backColor l'intérieur de la case, foreColor le cadre et le
             * titre, hiliteColor la marque (btn_marque). Rien de posé : le
             * blanc et le noir d'avant, au pixel près. */
            [btn_fond(o, NO) setFill];
            [btn_trait(o) setStroke];

            if (isRadio) {
                NSBezierPath *circle = [NSBezierPath bezierPathWithOvalInRect:mark];
                [circle fill];
                [circle stroke];
                if (on) {
                    NSRect dot = NSInsetRect(mark, 4, 4);
                    [btn_marque(o) setFill];
                    [[NSBezierPath bezierPathWithOvalInRect:dot] fill];
                }
            } else {
                [btn_fond(o, NO) setFill];
                hcv_remplit(mark);
                [btn_trait(o) setStroke];
                NSBezierPath *bp = [NSBezierPath bezierPathWithRect:mark];
                [bp setLineWidth:1];
                [bp stroke];
                if (on) {
                    NSBezierPath *x = [NSBezierPath bezierPath];
                    [x moveToPoint:NSMakePoint(mark.origin.x+2, mark.origin.y+2)];
                    [x lineToPoint:NSMakePoint(mark.origin.x+box-2, mark.origin.y+box-2)];
                    [x moveToPoint:NSMakePoint(mark.origin.x+box-2, mark.origin.y+2)];
                    [x lineToPoint:NSMakePoint(mark.origin.x+2, mark.origin.y+box-2)];
                    [x setLineWidth:1.5];
                    [btn_marque(o) setStroke];
                    [x stroke];
                }
            }

            if (o->showname) {
                CGFloat fs = o->textsize > 0 ? o->textsize : 13;
                [s drawAtPoint:NSMakePoint(o->x + box + 8, o->y + o->h/2 - fs*0.6)
                withAttributes:obj_attrs(o, 13, btn_label_color(o, btn_trait(o)))];
            }
        }
        else if (isTransp) {
            /* LE NOM D'ABORD, L'INVERSION ENSUITE, et l'ordre est tout.
             *
             * Il était inverse, et le nom se dessinait en NOIR par-dessus le pavé
             * noir que posait draw_btn_frame : un bouton transparent allumé
             * perdait purement et simplement son libellé. La branche voisine, celle
             * des boutons à icône, prenait bien soin d'écrire en blanc quand
             * `on` — celle-ci l'avait oublié. Deux chemins, un seul corrigé : le
             * défaut signature de ce dépôt.
             *
             * En inversant APRÈS, il n'y a plus de couleur à choisir : le nom est
             * écrit en noir, l'inversion le rend blanc, et le dessin qui est
             * dessous s'inverse avec lui. C'est exactement ce que faisait
             * HyperCard, dont l'allumage retourne la zone entière du bouton.
             *
             * Le liseré de l'outil Bouton reste EN DERNIER : il repère un objet
             * pour qui édite, il n'appartient pas au dessin et ne s'inverse pas. */
            if (o->showname) {
                CGFloat fs = o->textsize > 0 ? o->textsize : 16;
                NSMutableParagraphStyle *ps = [[NSMutableParagraphStyle alloc] init];
                [ps setAlignment:NSTextAlignmentCenter];
                NSMutableDictionary *bat = [obj_attrs(o, 16,
                    btn_label_color(o, [NSColor blackColor])) mutableCopy];
                bat[NSParagraphStyleAttributeName] = ps;
                NSRect btr = NSInsetRect(r, 2, 0);
                btr.origin.y += (r.size.height - fs * 1.2) / 2;
                hcv_dessine_texte(s, btr, bat);
            }
            draw_btn_frame(o, r, on);
            draw_edit_outline(r);
        }
        else if (isPopup) {
            /* LE TITRE, À GAUCHE ET HORS DU CADRE.
             *
             * C'est la disposition d'HyperCard : le nom du bouton s'écrit sur
             * le fond de la carte, et la boîte encadrée n'occupe que le reste.
             * Il apparaît quand « showName » est allumé — le réglage existait
             * déjà et ne servait à rien sur un popup, puisque le nom ne
             * s'affichait jamais, ni à droite ni à gauche.
             *
             * Sans titre (tw = 0), la boîte reprend toute la largeur : le
             * bouton est alors dessiné exactement comme avant. */
            CGFloat tw = popup_title_width(o);
            NSRect boite = NSMakeRect(r.origin.x + tw, r.origin.y,
                                      r.size.width - tw, r.size.height);
            NSRect body = NSMakeRect(boite.origin.x, boite.origin.y,
                                     boite.size.width - 3, boite.size.height - 3);
            /* Les couleurs de l'extension : backColor l'intérieur de la
             * boîte, foreColor l'ombre, le cadre, la flèche et le texte —
             * comme le style « shadow ». Un popup ne s'allume pas :
             * hiliteColor n'y a rien à teindre. */
            [btn_trait(o) setFill];
            hcv_ombre(boite);
            [btn_fond(o, NO) setFill];
            hcv_remplit(body);
            [btn_trait(o) setStroke];
            NSBezierPath *bp = [NSBezierPath bezierPathWithRect:NSInsetRect(body, 0.5, 0.5)];
            [bp setLineWidth:1];
            [bp stroke];

            CGFloat cx = body.origin.x + body.size.width - 12;
            CGFloat cy = body.origin.y + body.size.height/2.0;
            [btn_trait(o) setFill];
            NSBezierPath *ar = [NSBezierPath bezierPath];
            [ar moveToPoint:NSMakePoint(cx - 4, cy - 2)];
            [ar lineToPoint:NSMakePoint(cx + 4, cy - 2)];
            [ar lineToPoint:NSMakePoint(cx,     cy + 3)];
            [ar closePath];
            [ar fill];

            /* Sans contenu, l'étiquette de la boîte retombe sur le nom du
             * bouton. Avec un titre, ce nom serait alors écrit DEUX FOIS —
             * une fois à gauche, une fois dans la boîte. Le titre le porte
             * déjà : la boîte reste vide en attendant un menu. */
            NSString *label = (tw > 0) ? @"" : s;
            if (o->contents && *o->contents) {
                NSArray *lines = [hcv_texte(o->contents)
                                  componentsSeparatedByString:@"\n"];
                int sel = o->selectedline > 0 ? o->selectedline : 1;
                if (sel <= (int)[lines count] && [lines[sel-1] length] > 0)
                    label = lines[sel-1];
            }
            CGFloat fs = o->textsize > 0 ? o->textsize : 12;
            NSDictionary *pat = obj_attrs(o, 12, btn_label_color(o, btn_trait(o)));
            CGFloat ligne = body.origin.y + (body.size.height - fs*1.3)/2;

            if (tw > 0) {
                /* Le titre lui-même, sur le fond de la carte. Il garde la
                 * police et la taille du bouton : c'est le même objet, il
                 * n'aurait pas de raison de changer d'écriture en passant du
                 * cadre au fond. */
                [s drawAtPoint:NSMakePoint(r.origin.x + 2, ligne)
                withAttributes:pat];
            }

            /* L'ARTICLE CHOISI EST DÉTOURÉ. Il était écrit sans limite et
             * passait sous la flèche quand il était long — deux traits noirs
             * qui se chevauchent, et l'on ne lit plus ni l'un ni l'autre. La
             * boîte moins la flèche, c'est la place qui lui revient. */
            [NSGraphicsContext saveGraphicsState];
            NSRectClip(NSMakeRect(body.origin.x + 4, body.origin.y,
                                  body.size.width - 22, body.size.height));
            [label drawAtPoint:NSMakePoint(body.origin.x + 6, ligne)
                withAttributes:pat];
            [NSGraphicsContext restoreGraphicsState];
        }
        else {
            draw_btn_frame(o, r, on);
            NSRect lr = r;
            if (strcmp(st, "shadow") == 0)
                lr = NSMakeRect(r.origin.x, r.origin.y,
                                r.size.width - 3, r.size.height - 3);
            draw_btn_label(o, s, lr, on, 13);
        }

        if (gTool == TOOL_BUTTON) {
            draw_edit_outline(r);
        }
    }
    else if (o->type == OBJ_FIELD) {
        const char *st = o->style ? o->style : "rectangle";
        BOOL isTransp = (strcmp(st, "transparent") == 0);
        BOOL isOpaque = (strcmp(st, "opaque") == 0);
        BOOL isShadow = (strcmp(st, "shadow") == 0);
        BOOL isScroll = (strcmp(st, "scrolling") == 0);

        NSRect body = r;

        /* LES COULEURS : backColor le fond, foreColor le cadre — et l'ombre
         * du style « shadow », la barre de défilement et ses flèches, comme
         * pour un bouton popup. Le remplissage MÉLANGE (hcv_remplit,
         * hcv_cadre) : un fond à moitié transparent laisse voir la carte.
         * Sans couleur posée, blanc et noir : le dessin d'avant, au pixel
         * près. Un champ « transparent » ne peint rien, comme un bouton
         * transparent : sa couleur posée ne s'y voit pas.
         *
         * Pendant l'édition, ce fond reste dessiné ICI, sous l'éditeur, qui
         * n'en peint aucun (setDrawsBackground:NO) : la transparence tient
         * pendant qu'on tape. NON VÉRIFIÉ ICI : il faut l'écran. */
        if (isTransp) {
        }
        else if (isOpaque) {
            [champ_fond(o) setFill];
            hcv_remplit(r);
        }
        else if (isShadow) {
            body = NSMakeRect(r.origin.x, r.origin.y,
                              r.size.width - 3, r.size.height - 3);
            [champ_trait(o) setFill];
            hcv_ombre(r);
            [champ_fond(o) setFill];
            hcv_remplit(body);
            [champ_trait(o) setStroke];
            NSBezierPath *bp = [NSBezierPath bezierPathWithRect:NSInsetRect(body, 0.5, 0.5)];
            [bp setLineWidth:1];
            [bp stroke];
        }
        else if (isScroll) {
            field_clamp_scroll(o);

            [champ_fond(o) setFill];
            hcv_remplit(r);
            [champ_trait(o) setFill];
            hcv_cadre(r);

            CGFloat bw = 16;
            NSRect bar = NSMakeRect(r.origin.x + r.size.width - bw, r.origin.y,
                                    bw, r.size.height);
            [[NSColor colorWithWhite:0.9 alpha:1.0] setFill];
            NSRectFill(bar);
            [champ_trait(o) setFill];
            hcv_cadre(bar);

            [champ_trait(o) setFill];
            CGFloat cx = bar.origin.x + bw/2;
            NSBezierPath *up = [NSBezierPath bezierPath];
            [up moveToPoint:NSMakePoint(cx - 4, bar.origin.y + 11)];
            [up lineToPoint:NSMakePoint(cx + 4, bar.origin.y + 11)];
            [up lineToPoint:NSMakePoint(cx,     bar.origin.y + 5)];
            [up closePath]; [up fill];
            NSBezierPath *dn = [NSBezierPath bezierPath];
            CGFloat by = bar.origin.y + bar.size.height;
            [dn moveToPoint:NSMakePoint(cx - 4, by - 11)];
            [dn lineToPoint:NSMakePoint(cx + 4, by - 11)];
            [dn lineToPoint:NSMakePoint(cx,     by - 5)];
            [dn closePath]; [dn fill];

            NSRect tr0 = field_text_rect(o);
            CGFloat th = field_text_height(o, tr0);
            CGFloat vh = tr0.size.height;
            CGFloat gy = bar.origin.y + 16;
            CGFloat gh = bar.size.height - 32;
            if (th > vh && gh > 8) {
                CGFloat kh = gh * (vh / th);
                if (kh < 12) kh = 12;
                if (kh > gh) kh = gh;
                CGFloat maxs = th - vh;
                CGFloat pos = (maxs > 0) ? (o->scroll / maxs) : 0;
                if (pos < 0) pos = 0;
                if (pos > 1) pos = 1;
                NSRect knob = NSMakeRect(bar.origin.x + 1, gy + pos * (gh - kh),
                                         bw - 2, kh);
                [[NSColor colorWithWhite:0.75 alpha:1.0] setFill];
                NSRectFill(knob);
                [champ_trait(o) setFill];
                hcv_cadre(knob);
            }

            body = NSMakeRect(r.origin.x, r.origin.y, r.size.width - bw, r.size.height);
        }
        else {
            [champ_fond(o) setFill];
            hcv_remplit(r);
            [champ_trait(o) setFill];
            hcv_cadre(r);
        }

        NSDictionary *at = obj_attrs(o, 12, [NSColor blackColor]);
        NSRect tr = field_text_rect(o);

        if (o->show_lines) {
            /* LES POINTILLÉS DE « showLines », sous les lignes DU TEXTE.
             *
             * Ils allaient à pas régulier, calculé une fois sur la police du
             * champ : dès qu'une ligne était plus grande, texte et pointillés
             * se croisaient. Décidé par l'utilisatrice le 7 décembre, sur deux
             * captures DANS HYPERCARD (Basilisk II) : un pointillé sous chaque
             * ligne, à sa hauteur à elle, comme HyperCard les montre pendant
             * la frappe — et non au pas fixe, où HyperCard fait chevaucher
             * tout. Le bas de chaque ligne vient de la mise en page du champ,
             * celle du dessin et des clics (field_layout) ; avec un interligne
             * fixe, ses lignes vont toutes au pas du champ (champ_pose_pas).
             * Sous la dernière ligne, les pointillés continuent au pas d'une
             * ligne du champ jusqu'en bas. */
            const char *tx0 = hc_field_text(o);
            NSString *s0 = hcv_texte(tx0 ? tx0 : "");
            NSTextContainer *tc0 = nil;
            NSLayoutManager *lm0 = field_layout(o, s0, at, tr.size.width, &tc0);

            CGFloat lh = champ_pas_fixe(o, [lm0 textStorage]);
            if (lh <= 0) {
                NSFont *fb = obj_base_font(o, 12);
                lh = fb ? [lm0 defaultLineHeightForFont:fb] : 12;
            }
            if (lh < 4) lh = 12;

            CGFloat haut = tr.origin.y - o->scroll;   /* le haut du texte */
            CGFloat bas_ecran = body.origin.y + body.size.height - 2;
            [[NSColor colorWithWhite:0.6 alpha:1.0] setStroke];
            void (^trait)(CGFloat) = ^(CGFloat y) {
                if (y < body.origin.y || y >= bas_ecran) return;
                NSBezierPath *ln = [NSBezierPath bezierPath];
                [ln moveToPoint:NSMakePoint(tr.origin.x, floor(y) + 0.5)];
                [ln lineToPoint:NSMakePoint(tr.origin.x + tr.size.width, floor(y) + 0.5)];
                [ln setLineWidth:1];
                [ln stroke];
            };

            /* Les lignes du texte visibles, et elles seules : la mise en page
             * reste paresseuse. */
            __block CGFloat dernier = 0;     /* bas de la dernière ligne vue */
            if ([s0 length] > 0) {
                NSRect vu = NSMakeRect(0, o->scroll, tr.size.width,
                                       bas_ecran - haut - o->scroll);
                NSRange g = [lm0 glyphRangeForBoundingRect:vu inTextContainer:tc0];
                if (g.length > 0)
                    [lm0 enumerateLineFragmentsForGlyphRange:g
                                                  usingBlock:^(NSRect r, NSRect u,
                                                               NSTextContainer *c,
                                                               NSRange gr, BOOL *stop) {
                        (void)u; (void)c; (void)gr;
                        CGFloat b = r.origin.y + r.size.height;
                        trait(haut + b);
                        if (b > dernier) dernier = b;
                        if (haut + b >= bas_ecran) *stop = YES;
                    }];
                /* Le texte entier au-dessus de ce qu'on voit : on part de son
                 * bas. Une dernière ligne vide (un retour final) compte. */
                if (dernier == 0 || NSMaxRange(g) >= [lm0 numberOfGlyphs]) {
                    NSRect u = [lm0 usedRectForTextContainer:tc0];
                    NSRect x = [lm0 extraLineFragmentRect];
                    CGFloat fin = u.origin.y + u.size.height;
                    if (!NSIsEmptyRect(x)) {
                        trait(haut + x.origin.y + x.size.height);
                        fin = x.origin.y + x.size.height;
                    }
                    if (fin > dernier) dernier = fin;
                }
            }
            for (CGFloat y = haut + dernier + lh; y < bas_ecran; y += lh)
                trait(y);
        }

        const char *tx = hc_field_text(o);
        NSString *s = hcv_texte(tx);

        NSAttributedString *as = field_attr_string(o, s, at);

        if (o != gEditingField) {
            /* On ne trace QUE la plage visible.
             *
             * -drawInRect: mettait en page tout le texte, quarante-huit
             * kilo-octets pour une vingtaine de lignes affichées : mesuré à
             * plus de quatre cents millisecondes par image sur un champ
             * chargé. NSLayoutManager, lui, compose paresseusement — en ne
             * lui demandant que les glyphes du rectangle visible, il ne
             * touchera jamais aux lignes du dessous. La mise en page est en
             * plus conservée d'une image à l'autre par field_layout.
             *
             * Le décalage vertical porte le défilement : le conteneur a son
             * origine au début du texte, et l'on pose cette origine plus haut
             * que le cadre pour montrer le passage voulu. */
            NSTextContainer *tc = nil;
            NSLayoutManager *lm = field_layout(o, s, at, tr.size.width, &tc);

            CGFloat dy = isScroll ? o->scroll : 0;
            NSRect visible = NSMakeRect(0, dy, tr.size.width, tr.size.height);
            NSRange plage = [lm glyphRangeForBoundingRect:visible
                                          inTextContainer:tc];
            NSPoint origine = NSMakePoint(tr.origin.x, tr.origin.y - dy);

            [NSGraphicsContext saveGraphicsState];
            NSRectClip(tr);
            [lm drawBackgroundForGlyphRange:plage atPoint:origine];
            [lm drawGlyphsForGlyphRange:plage atPoint:origine];
            contour_remplit(lm, plage, origine);
            [NSGraphicsContext restoreGraphicsState];
        }

        int fstart = 0, flen = 0;
        NSUInteger fdeb = 0, flg = 0;
        if (o != gEditingField &&
            hc_found_range(o, &fstart, &flen) && flen > 0) {
            /* OCTETS -> UTF-16, comme pour la sélection.
             *
             * hc_found_range rend le décalage du motif EN OCTETS — c'est ce
             * que le noyau calcule, « hit - tx ». On le passait tel quel à
             * glyphRangeForCharacterRange:, qui compte en unités UTF-16 : la
             * boîte noire glissait d'un cran par octet supplémentaire, donc
             * d'autant que le champ contient d'accents, de guillemets « » ou
             * de tirets longs AVANT le motif. Elle coupait les mots.
             *
             * Mesuré sur un texte français ordinaire : le motif commençait à
             * l'octet 52 et au caractère 47 — cinq de décalage, et cinq
             * lettres avalées au début du surlignage.
             *
             * La conversion existait déjà, six cents lignes plus haut, pour
             * « select char N of field X », avec un commentaire décrivant le
             * même défaut. Ce chemin-ci ne l'avait jamais reçue : un jumeau
             * corrigé, l'autre oublié. Le noyau, lui, est juste — « the
             * foundChunk » rend bien un rang de CARACTÈRE.
             *
             * Le bornage se fait APRÈS la conversion : comparer un décalage
             * en octets à [s length], qui est en UTF-16, laissait passer des
             * plages hors du texte sur un champ très accentué. */
            const char *tx = hc_field_text(o);
            NSUInteger u0 = utf16_from_byte(tx, fstart);
            NSUInteger u1 = utf16_from_byte(tx, fstart + flen);
            NSUInteger n  = [s length];
            if (u0 > n) u0 = n;
            if (u1 > n) u1 = n;
            fdeb = u0;
            flg  = u1 > u0 ? u1 - u0 : 0;
        }
        if (flg > 0) {

            /* La mise en page du TRACÉ, comme pour le test de clic.
             *
             * Celle qu'on montait ici gardait l'interligne de police par
             * défaut, alors que le tracé l'a désactivé : la boîte noire du
             * texte trouvé se décalait donc vers le bas à mesure qu'on
             * descendait dans le champ. Personne ne l'avait encore signalé,
             * mais c'est le même défaut que celui de la ligne surlignée, et
             * il se corrige au même endroit. */
            NSTextContainer *tc = nil;
            NSLayoutManager *lm = field_layout(o, s, at, tr.size.width, &tc);

            NSRange glyphs = [lm glyphRangeForCharacterRange:NSMakeRange(fdeb, flg)
                                       actualCharacterRange:NULL];
            NSRect box = [lm boundingRectForGlyphRange:glyphs inTextContainer:tc];
            box.origin.x += tr.origin.x;
            box.origin.y += tr.origin.y - (isScroll ? o->scroll : 0);

            [NSGraphicsContext saveGraphicsState];
            NSRectClip(tr);
            [[NSColor blackColor] setFill];
            NSRectFill(box);

            NSMutableAttributedString *sub =
                [[as attributedSubstringFromRange:NSMakeRange(fdeb, flg)] mutableCopy];
            [sub addAttribute:NSForegroundColorAttributeName
                        value:[NSColor whiteColor]
                        range:NSMakeRange(0, [sub length])];
            [sub drawAtPoint:box.origin];
            [NSGraphicsContext restoreGraphicsState];
        }

        if (gTool == TOOL_FIELD || isTransp) draw_edit_outline(r);
    }
}

static int handle_at(Object *o, NSPoint p) {
    if (!o) return 0;
    CGFloat s = 8;
    NSPoint corners[4] = {
        {o->x, o->y},
        {o->x + o->w, o->y},
        {o->x, o->y + o->h},
        {o->x + o->w, o->y + o->h}
    };
    for (int i = 0; i < 4; i++)
        if (fabs(p.x - corners[i].x) <= s && fabs(p.y - corners[i].y) <= s)
            return i + 1;
    return 0;
}

/* Un bouton désactivé est-il transparent au clic ?
 *
 * Seulement en mode Browse. Avec l'outil Bouton on doit pouvoir le
 * sélectionner, le déplacer et rouvrir son Info — sans quoi on ne pourrait
 * plus jamais le réactiver autrement que par script. */
static BOOL part_inerte(Object *o) {
    return (gTool == TOOL_BROWSE && o->type == OBJ_BUTTON && !o->enabled);
}

/* Le part le plus haut d'un calque sous le point, ou NULL. */
static Object *part_at_layer(Object *layer, NSPoint p) {
    if (!layer) return NULL;
    for (int i = layer->nparts - 1; i >= 0; i--) {
        Object *o = layer->parts[i];
        if (o->visible && !part_inerte(o) &&
            p.x >= o->x && p.x <= o->x + o->w &&
            p.y >= o->y && p.y <= o->y + o->h) {
            /* Un POLYGONE ne se clique que dans sa forme — l'extension. Avec
             * l'outil Bouton, son rectangle suffit : une forme mince doit
             * pouvoir s'attraper pour être déplacée. Les autres styles ne
             * changent pas. */
            if (gTool == TOOL_BROWSE && hc_est_polygone(o) &&
                !hc_dans_forme(o, (int)floor(p.x), (int)floor(p.y)))
                continue;
            return o;
        }
    }
    return NULL;
}

/* ═══ Ce qu'on peut attraper, et depuis où ═════════════════════════════
 *
 * Les outils Bouton et Champ atteignent LES DEUX CALQUES, que l'on soit en
 * édition de carte ou de fond. C'est ce que faisait la version précédente
 * pour le seul outil Browse ; les outils d'objet, eux, ne voyaient que le
 * calque courant.
 *
 * Ce n'était pas tenable, parce que le DESSIN, lui, ne faisait pas cette
 * différence : draw_edit_outline entoure de pointillés tous les boutons
 * visibles dès que l'outil Bouton est choisi, ceux du fond compris. On
 * montrait donc une poignée d'objets présentés comme modifiables, dont la
 * moitié ne répondait ni au clic ni au double-clic. Un état montré faux est
 * pire qu'un état non montré : l'utilisateur cherche l'erreur chez lui.
 *
 * L'ordre reste celui de l'affichage — la carte d'abord, le fond ensuite : un
 * bouton de carte posé par-dessus un bouton de fond garde la priorité, comme
 * au clic en mode Browse. Ce qui change, c'est qu'on ne s'arrête plus là.
 *
 * ET DANS L'AUTRE SENS AUSSI. En édition de fond, les mêmes outils atteignent
 * les objets de la CARTE. C'est ce que faisait HyperCard : ⌘B commande le
 * calque de PEINTURE et l'endroit où atterrissent les objets neufs, pas ce
 * que les outils d'objet ont le droit de toucher.
 *
 * Ce qui oblige à dessiner ce qu'on attrape — voir couche_carte_visible(),
 * qui répond pour les deux et que drawRect: consulte aussi. Une réponse par
 * fonction aurait donné, un jour ou l'autre, un bouton cliquable et invisible
 * ou l'inverse, sans que rien ne le signale.
 *
 * Le calque du part attrapé reste visible : la sélection change de couleur
 * (voir drawRect:), et l'Info dit « Background Button ». Déplacer un bouton
 * de fond le déplace sur TOUTES les cartes de ce fond — l'action est la même
 * qu'avant, il fallait seulement qu'on puisse la voir venir. */

/* Le calque CARTE participe-t-il — au dessin comme au clic ?
 *
 * Non en édition de fond : c'est tout le sens de ⌘B, on veut voir le fond
 * seul. Sauf avec les outils d'objet, qui travaillent sur les deux calques à
 * la fois et doivent donc les montrer tous les deux.
 *
 * Une seule fonction pour les deux questions, parce que ce sont les deux
 * moitiés d'une seule : on n'attrape que ce qui est dessiné, et on dessine
 * tout ce qu'on peut attraper. Les séparer, c'était se réserver un bouton
 * fantôme. */
static BOOL couche_carte_visible(void) {
    return !gEditBackground || gTool == TOOL_BUTTON || gTool == TOOL_FIELD;
}

static Object *part_at(Object *card, NSPoint p) {
    if (!card) return NULL;

    if (couche_carte_visible()) {
        Object *o = part_at_layer(card, p);
        if (o) return o;
    }
    return part_at_layer(card->bg, p);
}

/* LE REGARD DE ⌘⌥ : CE QU'ON MONTRE, ET CE QU'ON ATTRAPE.
 *
 * MESURÉ DANS HYPERCARD par l'utilisatrice, le 9 octobre :
 *
 *     ⌘⌥ tenues          les boutons s'entourent ; ⌘⌥-clic ouvre le script
 *                        du bouton
 *     ⇧⌘⌥ tenues         les champs s'entourent ; ⇧⌘⌥-clic ouvre le script
 *                        du champ
 *
 * HC n'avait ni l'un ni l'autre : il fallait choisir l'outil et
 * double-cliquer. Réclamé sur Reddit par jon23, qui écrit ses scripts dans
 * Mini vMac : « Cmd-Option-Click to get to button and field scripts
 * directly ».
 *
 * UNE SEULE RÈGLE POUR LE TRACÉ ET LE CLIC, comme partout ici : on n'attrape
 * que ce qui est entouré. Sous ⌘⌥ on regarde donc À TRAVERS les champs — un
 * champ posé sur un bouton ne le cache pas —, sous ⇧⌘⌥ à travers les
 * boutons. Un bouton désactivé, transparent au clic en Browse
 * (part_inerte), a toujours un script et s'entoure aussi. La carte avant le
 * fond, seulement si la carte est montrée, comme part_at ; les pièces cachées
 * ne comptent pas ; un polygone ne se clique que dans sa forme.
 *
 * NON MESURÉ : si ⇧⌘⌥ entoure AUSSI les boutons ; le dessin exact du contour
 * d'HyperCard (on reprend le pointillé gris de l'outil Bouton) ; ce que fait
 * HyperCard d'une pièce cachée. */
typedef enum { HCV_REGARD_RIEN = 0, HCV_REGARD_BOUTONS, HCV_REGARD_CHAMPS } HcvRegard;

static HcvRegard hcv_regard_de(NSEventModifierFlags m) {
    if (!(m & NSEventModifierFlagCommand) || !(m & NSEventModifierFlagOption))
        return HCV_REGARD_RIEN;
    return (m & NSEventModifierFlagShift) ? HCV_REGARD_CHAMPS : HCV_REGARD_BOUTONS;
}

static BOOL hcv_regard_voit(Object *o, HcvRegard r) {
    if (!o->visible) return NO;
    return (r == HCV_REGARD_BOUTONS && o->type == OBJ_BUTTON) ||
           (r == HCV_REGARD_CHAMPS  && o->type == OBJ_FIELD);
}

static Object *part_pour_script_calque(Object *layer, NSPoint p, HcvRegard r) {
    if (!layer) return NULL;
    for (int i = layer->nparts - 1; i >= 0; i--) {
        Object *o = layer->parts[i];
        if (!hcv_regard_voit(o, r)) continue;
        if (p.x < o->x || p.x > o->x + o->w || p.y < o->y || p.y > o->y + o->h)
            continue;
        if (hc_est_polygone(o) &&
            !hc_dans_forme(o, (int)floor(p.x), (int)floor(p.y)))
            continue;
        return o;
    }
    return NULL;
}

static Object *part_pour_script(Object *card, NSPoint p, HcvRegard r) {
    if (!card || r == HCV_REGARD_RIEN) return NULL;
    if (couche_carte_visible()) {
        Object *o = part_pour_script_calque(card, p, r);
        if (o) return o;
    }
    return part_pour_script_calque(card->bg, p, r);
}

/* Le contour, par-dessus la carte déjà dessinée. Le fond d'abord, la carte
 * ensuite : c'est l'ordre du dessin, et un contour de carte reste au-dessus
 * d'un contour de fond qu'il chevauche. */
static void hcv_regard_calque(Object *layer, HcvRegard r) {
    if (!layer) return;
    for (int i = 0; i < layer->nparts; i++) {
        Object *o = layer->parts[i];
        if (!hcv_regard_voit(o, r)) continue;
        [[NSColor colorWithWhite:0.4 alpha:1.0] setStroke];
        NSBezierPath *c = [NSBezierPath bezierPathWithRect:
                              NSMakeRect(o->x + 0.5, o->y + 0.5, o->w - 1, o->h - 1)];
        [c setLineWidth:1];
        CGFloat tirets[] = {3, 2};
        [c setLineDash:tirets count:2 phase:0];
        [c stroke];
    }
}

static void hcv_dessine_regard(void) {
    HcvRegard r = hcv_regard_de([NSEvent modifierFlags]);
    Object *card = hc_current_card();
    if (r == HCV_REGARD_RIEN || !card) return;
    hcv_regard_calque(card->bg, r);
    if (couche_carte_visible()) hcv_regard_calque(card, r);
}

/* Redessiner quand le regard CHANGE — et seulement alors : une touche Maj
 * frappée seule ne doit pas repeindre la carte. Une fois, à l'installation
 * de l'hôte. Quitter l'application touches tenues redessine aussi :
 * drawRect: relit l'état réel des touches, qui sont alors relâchées pour
 * nous. */
static void hcv_regard_installe(void) {
    static BOOL fait = NO;
    if (fait) return;
    fait = YES;
    static HcvRegard dernier = HCV_REGARD_RIEN;
    [NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskFlagsChanged
                                          handler:^NSEvent *(NSEvent *e) {
        HcvRegard r = hcv_regard_de([e modifierFlags]);
        if (r != dernier) { dernier = r; [gView setNeedsDisplay:YES]; }
        return e;
    }];
    [[NSNotificationCenter defaultCenter]
        addObserverForName:NSApplicationDidResignActiveNotification
                    object:nil queue:nil usingBlock:^(NSNotification *n) {
        (void)n;
        if (dernier != HCV_REGARD_RIEN) {
            dernier = HCV_REGARD_RIEN;
            [gView setNeedsDisplay:YES];
        }
    }];
}
static char gDlgBuf[512];
static char gFileBuf[2048];

/* Le rappel de « save stack "X" as "Y" ». Une COPIE, comme le dit le contrat
 * dans hc_core.h : la pile en mémoire garde son adresse, et « the long name of
 * this stack » répond la même chose avant et après. */
static int cocoa_save_stack(Object *stack, const char *path) {
    if (!stack || !path || !*path) return 0;
    if (![gView flushPaintToKernel]) return 0;   /* un dessin manquerait */
    return hc_save_copie(stack, path) == 0;
}

static const char *cocoa_answer_file(const char *prompt) {
    NSOpenPanel *p = [NSOpenPanel openPanel];
    [p setCanChooseFiles:YES];
    [p setCanChooseDirectories:NO];
    [p setAllowsMultipleSelection:NO];
    if (prompt && *prompt)
        [p setMessage:hcv_texte(prompt)];
    if ([p runModal] != NSModalResponseOK) return NULL;
    NSString *chemin = [[p URL] path];
    if (!chemin) return NULL;
    snprintf(gFileBuf, sizeof gFileBuf, "%s", [chemin UTF8String]);
    return gFileBuf;
}

static const char *cocoa_ask_file(const char *prompt, const char *deflt) {
    NSSavePanel *p = [NSSavePanel savePanel];
    if (prompt && *prompt)
        [p setMessage:hcv_texte(prompt)];
    if (deflt && *deflt)
        [p setNameFieldStringValue:hcv_texte(deflt)];
    if ([p runModal] != NSModalResponseOK) return NULL;
    NSString *chemin = [[p URL] path];
    if (!chemin) return NULL;
    snprintf(gFileBuf, sizeof gFileBuf, "%s", [chemin UTF8String]);
    return gFileBuf;
}

static const char *cocoa_ask(const char *prompt, const char *deflt) {
    NSAlert *a = [[NSAlert alloc] init];
    [a setMessageText:hcv_texte(prompt ? prompt : "")];
    [a addButtonWithTitle:@"OK"];
    [a addButtonWithTitle:@"Cancel"];               /* comme le « ask » de HyperCard */

    NSTextField *tf = [[NSTextField alloc] initWithFrame:NSMakeRect(0, 0, 260, 24)];
    [tf setStringValue:hcv_texte(deflt)];
    [a setAccessoryView:tf];
    [[a window] setInitialFirstResponder:tf];

    if ([a runModal] != NSAlertFirstButtonReturn) return NULL;
    snprintf(gDlgBuf, sizeof gDlgBuf, "%s", [[tf stringValue] UTF8String]);
    return gDlgBuf;
}

static const char *cocoa_answer(const char *prompt, const char *b1,
                                const char *b2, const char *b3) {
    NSAlert *a = [[NSAlert alloc] init];
    [a setMessageText:hcv_texte(prompt ? prompt : "")];
    const char *order[3] = { b3, b2, b1 };
    for (int i = 0; i < 3; i++)
        if (order[i]) [a addButtonWithTitle:hcv_texte(order[i])];

    NSModalResponse rep = [a runModal];
    int idx = (int)(rep - NSAlertFirstButtonReturn);
    const char *chosen = b1;
    int k = 0;
    for (int i = 0; i < 3; i++)
        if (order[i]) { if (k == idx) { chosen = order[i]; break; } k++; }
    snprintf(gDlgBuf, sizeof gDlgBuf, "%s", chosen ? chosen : "OK");
    return gDlgBuf;
}

static void cocoa_line(HcLineKind kind, int depth, const char *text) {
    (void)depth;
    if (kind == HC_MSG && gMsgBox) {
        if (gMsgPanel && ![gMsgPanel isVisible])
            [gMsgPanel orderFront:nil];
        [gMsgBox setStringValue:hcv_texte(text)];
        return;
    }
    /* Le journal reste : il garde la trace ligne par ligne, avec le contexte,
     * et c'est ce qu'on veut sous le débogueur. Ce qui manquait n'était pas
     * une trace mais un AVERTISSEMENT — voir cocoa_erreur juste dessous. */
    if (kind == HC_ERR || getenv("HC_TRACE")) NSLog(@"%s", text);
}

/* UNE ERREUR DE SCRIPT S'ANNONCE À L'UTILISATEUR, COMME DANS HYPERCARD.
 *
 * Avant : NSLog, et rien d'autre. Toutes les erreurs de script étaient
 * invisibles pour qui n'avait pas lancé l'application depuis Xcode — pas
 * seulement les nouvelles : la syntaxe, l'objet introuvable, le verbe
 * inconnu. Depuis toujours. Un script qui échouait ne faisait rien, et rien
 * ne le disait.
 *
 * Le noyau appelle ce rappel UNE FOIS, à la fin du gestionnaire le plus
 * extérieur, avec toutes les lignes d'erreur accumulées : une erreur arrête
 * le gestionnaire, donc il y a au plus un dialogue par clic. C'est ce qui
 * rend le modal supportable — brancher NSAlert sur `line` en aurait ouvert
 * trois pour une seule erreur de syntaxe.
 *
 * « Script » ouvre l'éditeur sur l'objet fautif ET SUR SA LIGNE, qu'il
 * ENCADRE — le rectangle d'HyperCard, voir HCScriptView —, comme le bouton du
 * même nom dans HyperCard. Le noyau nous donne les deux ; l'objet
 * peut être NULL, et le bouton n'apparaît alors pas plutôt que de ne rien
 * faire. La ligne peut valoir 0 — l'éditeur s'ouvre alors en haut, comme
 * avant.
 *
 * LE TROISIÈME BOUTON, « Debug », ROUVERT LE 26 NOVEMBRE.
 *
 * Écarté le 27/09/2026 : « oublie le bouton debug ça ferait double emploi »
 * — il n'aurait fait qu'encadrer la ligne, comme « Script ». Le commentaire
 * d'alors disait que la question se rouvrirait le jour où le débogueur
 * existerait. Il existe, et l'utilisatrice a rouvert la question avec une
 * capture DANS HYPERCARD (Basilisk II) : Debug / Script / Cancel, et après
 * « Debug », le Variable Watcher montre encore les variables du gestionnaire
 * arrêté, Step et Go grisés, Abort actif. Voir hc_debug_erreur_variables.
 *
 * « Debug » montre donc ce que « Script » ne montre pas : les valeurs au
 * moment de la faute. Et « OK » devient « Cancel », le mot d'HyperCard.
 *
 * NON MESURÉ : l'ordre des trois boutons dans le dialogue d'HyperCard, et
 * lequel est le bouton par défaut. Ici Cancel est le premier, celui de
 * Retour, comme l'ancien OK. */
static int hcv_debogueur_montre(Object *o, const char *message, int ligne,
                                BOOL erreur);

static void cocoa_erreur(const char *texte, Object *objet, int ligne) {
    if (!texte || !*texte) return;

    NSAlert *a = [[NSAlert alloc] init];
    [a setAlertStyle:NSAlertStyleWarning];

    /* La PREMIÈRE ligne en titre, le reste en détail. Les messages du noyau
     * commencent par le fait — « objet introuvable » — et poursuivent par le
     * contexte : l'extrait du script, la ligne, l'objet. C'est exactement la
     * division que demande une alerte. */
    /* LE TITRE DIT LA FAUTE, LE DÉTAIL DIT OÙ — ET MONTRE LA LIGNE.
     *
     * Le titre était la première ligne du journal telle quelle : « propriété
     * inconnue (v3, ligne 3 de button "B".mouseUp) ». « v3 » est un mot de
     * l'atelier, pas de l'utilisateur, et l'endroit se lisait mal au milieu
     * d'une parenthèse. Le noyau met maintenant la ligne SOURCE à la fin du
     * texte (« ligne 3 :  put the zorglub of me ») : on la sort pour la
     * montrer à part, sous le nom de l'objet, et le reste — une seconde
     * faute, un compte de répétitions — suit après une ligne blanche. */
    NSString *tout = hcv_texte(texte);
    NSMutableArray<NSString *> *lignes = [NSMutableArray array];
    for (NSString *l in [tout componentsSeparatedByString:@"\n"]) {
        NSString *t = [l stringByTrimmingCharactersInSet:
                       [NSCharacterSet whitespaceCharacterSet]];
        /* Les « !! » du noyau sont une marque de journal, pas de dialogue. */
        if ([t hasPrefix:@"!! "]) t = [t substringFromIndex:3];
        if ([t length]) [lignes addObject:t];
    }
    NSString *source = nil;
    NSString *derniere = [lignes lastObject];
    /* « line 3:  … » depuis que le noyau parle anglais (le 12 décembre) ;
     * « ligne 3 :  … » avant : « :  » reconnaît les deux. */
    NSRange deux = derniere ? [derniere rangeOfString:@":  "] : NSMakeRange(NSNotFound, 0);
    if (ligne > 0 && [lignes count] > 1 &&
        ([derniere hasPrefix:@"ligne "] || [derniere hasPrefix:@"line "]) &&
        deux.location != NSNotFound) {
        source = [derniere substringFromIndex:NSMaxRange(deux)];
        [lignes removeLastObject];
    }
    NSString *titre = [lignes count] ? lignes[0] : tout;
    NSRange v3 = [titre rangeOfString:@" (v3, "];
    if (v3.location == NSNotFound) v3 = [titre rangeOfString:@" (line "];
    if (v3.location != NSNotFound) titre = [titre substringToIndex:v3.location];
    if ([lignes count]) [lignes removeObjectAtIndex:0];

    NSMutableString *detail = [NSMutableString string];
    if (objet && ligne > 0) {
        char qui[128];
        hc_describe(objet, qui, sizeof qui);
        [detail appendFormat:@"%@, line %d", hcv_texte(qui), ligne];
        if (source) [detail appendFormat:@" :\n\n    %@", source];
    }
    if ([lignes count]) {
        if ([detail length]) [detail appendString:@"\n\n"];
        [detail appendString:[lignes componentsJoinedByString:@"\n"]];
    }

    [a setMessageText:titre];
    if ([detail length]) [a setInformativeText:detail];

    [a addButtonWithTitle:@"Cancel"];
    if (objet && gView) {
        [a addButtonWithTitle:@"Script"];
        /* Debug n'a rien à montrer sans ligne : une faute hors gestionnaire. */
        if (ligne > 0) [a addButtonWithTitle:@"Debug"];
    }

    NSModalResponse rep = [a runModal];
    if (objet && gView && rep == NSAlertSecondButtonReturn)
        [gView editScriptOf:objet atLine:ligne];
    else if (objet && gView && ligne > 0 && rep == NSAlertThirdButtonReturn)
        hcv_debogueur_montre(objet, NULL, ligne, YES);
}

static BOOL gMouseClicked = NO;
/* L'horodatage du dernier clic que « the mouseClick » a compté : voir
 * hcv_guette_cmd_point, qui revoit le même clic à chaque tour. */
static NSTimeInterval gClicCompte = -1;

/* Le dernier curseur posé, pour que « the cursor » se relise. Une propriété
 * qu'on peut poser et pas relire est une propriété à moitié — le même défaut
 * que hcv_quelle_couleur a supprimé pour les couleurs. */
static NSString *gCursorNom = @"arrow";

/* Le pointeur est-il caché ? « set the cursor to none » le cache, et il faut
 * bien que quelqu'un sache le remontrer. Cet état vivait deux mille lignes
 * plus bas, hors de portée du changement d'outil qui doit le lever. */
static BOOL gCursorHidden = NO;

/* « set the cursor » l'emporte sur le curseur de l'outil, jusqu'au prochain
 * changement d'outil.
 *
 * Les deux se disputent le même pointeur. Sans ce drapeau, les zones de
 * curseur de la vue reposeraient le curseur de l'outil au premier mouvement
 * de souris, et « set the cursor to watch » ne durerait pas le temps d'un
 * battement de cils — alors que « the cursor » continuerait de répondre
 * « watch ». La propriété décrirait un état qui n'existe plus. */
static BOOL gCursorScripte = NO;

/* ET LE CURSEUR QU'IL A DEMANDÉ.
 *
 * Le garder ne relevait pas de l'élégance : sans lui, resetCursorRects ne
 * posait AUCUNE zone tant qu'un script tenait le curseur, et AppKit retombait
 * alors sur la flèche par défaut de la vue. Comme « set the cursor » fait
 * rebâtir les zones juste après avoir posé le curseur, la montre était
 * détruite dans l'instant même où on la posait : « set cursor to watch » ne
 * montrait jamais rien. */
static NSCursor *gCursorScripteObj = nil;

/* Pose le bon curseur sur la vue de carte.
 *
 * On passe par les ZONES DE CURSEUR d'AppKit plutôt que par un [c set] : le
 * système les réapplique tout seul quand la souris entre dans la vue, et les
 * laisse tomber quand elle passe au-dessus d'une palette ou d'une autre
 * fenêtre. Un [c set] posé au changement d'outil, lui, serait écrasé par la
 * première palette survolée et ne reviendrait jamais. */
void hcv_curseur_maj(void)
{
    if (gView) [[gView window] invalidateCursorRectsForView:gView];
}

static void cocoa_choose_tool(const char *name) {
    if (!name) return;
    struct { const char *nom; HCTool t; } table[] = {
        { "browse",         TOOL_BROWSE   },
        { "button",         TOOL_BUTTON   },
        { "field",          TOOL_FIELD    },
        { "select",         TOOL_SELRECT  },
        { "lasso",          TOOL_LASSO    },
        { "pencil",         TOOL_PENCIL   },
        { "brush",          TOOL_BRUSH    },
        { "eraser",         TOOL_ERASER   },
        { "line",           TOOL_LINE     },
        { "spray",          TOOL_SPRAY    },
        { "spray can",      TOOL_SPRAY    },
        { "rectangle",      TOOL_RECT     },
        { "rect",           TOOL_RECT     },
        { "bucket",         TOOL_FILL     },
        { "oval",           TOOL_OVAL     },
        /* Plusieurs orthographes acceptées EN ENTRÉE, une seule rendue en
         * sortie. Les piles d'époque écrivent « round rect » ; je ne sais pas
         * de mémoire si HyperCard acceptait aussi « round rectangle », et
         * refuser une forme plausible coûte plus cher que d'en accepter une
         * de trop — un script qui ne choisit pas son outil dessine avec le
         * précédent, sans rien dire. */
        { "round rect",     TOOL_ROUNDRECT },
        { "round rectangle",TOOL_ROUNDRECT },
        { "roundrect",      TOOL_ROUNDRECT },
        { "regular polygon",TOOL_REGPOLY  },
        { "regular poly",   TOOL_REGPOLY  },
        { "regpoly",        TOOL_REGPOLY  },
        /* Le polygone TOUT COURT est l'irrégulier, chez HyperCard comme ici :
         * c'est le régulier qui porte un adjectif. */
        { "polygon",        TOOL_POLY     },
        { "poly",           TOOL_POLY     },
        { "curve",          TOOL_FREEFORM },
        { "text",           TOOL_TEXT     },
        { "polygon",        TOOL_FREEFORM },
    };
    for (unsigned i = 0; i < sizeof table / sizeof *table; i++) {
        if (strcasecmp(name, table[i].nom) == 0) {
            [gView dropFloating];

            /* Sortie immédiate du mode édition et retrait du focus de l'éditeur Cocoa */
            if (gEditingField) {
                [gView endFieldEdit];
                [[gView window] makeFirstResponder:gView];
            }
            /* Changer pour un outil qui ne sélectionne pas abandonne la
             * sélection de peinture, comme dans HyperCard : on ne garde pas
             * son lasso en prenant la main ou le crayon.
             *
             * gSelected, juste en dessous, est la sélection d'un OBJET —
             * bouton ou champ. Ce sont deux choses distinctes, et seule la
             * première était remise à zéro : le rectangle en pointillés
             * survivait au changement d'outil, fourmis comprises. */
            HCTool neuf = table[i].t;
            if (neuf != TOOL_SELRECT && neuf != TOOL_LASSO)
                hcv_abandonne_selection();

            gTool = neuf;
            gSelected = NULL;
            [gView stopSprayTimer];
            /* Le pointeur suit l'outil. Et un script qui avait posé son propre
             * curseur — ou CACHÉ le pointeur — rend la main ici : choisir un
             * outil est un geste de l'utilisateur, qui doit toujours pouvoir
             * reprendre le contrôle de ce qu'il a sous le bras. */
            gCursorScripte = NO;
            gCursorScripteObj = nil;
            if (gCursorHidden) { [NSCursor unhide]; gCursorHidden = NO; }
            hcv_curseur_maj();
            /* La palette entoure l'outil courant : « choose brush tool »
             * depuis un script doit déplacer ce cadre, sinon la palette
             * désigne un outil dont on ne se sert plus. */
            hcv_palette_maj(gToolPanel);
            [gView setNeedsDisplay:YES];
            return;
        }
    }
    NSLog(@"choose : outil inconnu « %s »", name);
}

static BOOL mods_has(const char *mods, const char *k) {
    if (!mods || !k || !*k) return NO;
    size_t n = strlen(k);
    for (const char *p = mods; *p; p++)
        if (strncasecmp(p, k, n) == 0) return YES;
    return NO;
}
/* ═══ VERROU D'ÉCRAN, CÔTÉ PEINTURE ═════════════════════════════════════
 *
 * « lock screen » ne verrouillait rien du tout pour le dessin. Le noyau
 * prévient pourtant l'hôte par host_global_set("lockScreen", …), mais
 * personne ici n'écoutait : chaque segment tracé invalidait sa zone, et un
 * tracé de surface en produit plus de deux mille. Entre un « lock screen »
 * et son « unlock screen », l'écran se recomposait donc deux mille fois —
 * exactement ce que la commande existe pour empêcher.
 *
 * Le noyau fait déjà cela pour les CHAMPS : notify_field met de côté ceux
 * qui changent pendant le verrou, et verrou_reveille les réveille au
 * déverrouillage. Il manquait le pendant pour la peinture, qui ne passe pas
 * par le noyau mais va droit à l'hôte.
 *
 * On accumule donc l'union des zones sales et l'on n'invalide qu'une fois,
 * au déverrouillage. Le noyau déverrouille de lui-même en retombant au
 * repos, si bien qu'un script qui oublie son « unlock screen » ne laisse pas
 * l'écran figé.
 *
 * Première version : les deux fonctions ci-dessous testaient elles-mêmes le
 * verrou, et les sites de peinture les appelaient. C'était trop étroit — le
 * dessin n'est pas la seule chose qui salit la vue pendant un script :
 *
 *   - antsTick: fait marcher les fourmis d'une sélection QUINZE FOIS PAR
 *     SECONDE, et invalidait toute la vue à chaque pas. Il suffisait qu'une
 *     sélection reste active — un « doMenu Select All » non suivi d'un
 *     changement d'outil — pour que le tracé apparaisse au fur et à mesure,
 *     verrou ou pas ;
 *   - une douzaine de rappels de l'hôte (choose, doMenu, type, les propriétés
 *     de peinture, le changement de champ ou de sélection) marquaient la vue
 *     sale directement ;
 *   - eraseAll et les autres méthodes de la vue également.
 *
 * Recenser ces chemins un par un, c'est en oublier un. On intercepte donc au
 * seul endroit par lequel ils passent TOUS : setNeedsDisplay: et
 * setNeedsDisplayInRect: de la vue elle-même, redéfinies plus bas. Le verrou
 * y accumule, et ne relâche qu'une fois. */
static BOOL   gLockScreen = NO;
/* La vue que le verrou retient : la vue ACTIVE au « lock screen », et elle
 * seule jusqu'à « unlock ». Le garde était « self == gView » — mais gView
 * suit la fenêtre active, et si elle change pendant le verrou, la vue gelée
 * se remettait à se redessiner tandis qu'une autre, qui n'avait rien
 * demandé, gardait ses invalidations pour elle. */
static __weak HCView *gVueVerrou = nil;
static BOOL   gSaleTout   = NO;   /* une invalidation totale est en attente */
static BOOL   gSaleUnPeu  = NO;   /* gSaleRect porte une zone en attente    */
static NSRect gSaleRect;

/* Ces deux-la ne testent plus rien : la vue s'en charge. Elles restent parce
 * qu'elles disent l'intention au lieu du moyen. */
static void hcv_invalide(NSRect r)   { [gView setNeedsDisplayInRect:r]; }
static void hcv_invalide_tout(void)  { [gView setNeedsDisplay:YES]; }

/* L'ÉCRAN GELÉ EST PHOTOGRAPHIÉ, ET C'EST LE DÉPART DE L'EFFET.
 *
 * « unlock screen with visual effect scroll left » a besoin de DEUX images :
 * l'écran tel qu'il était au verrouillage, et ce que le script a peint
 * dessous. Ce verrou-ci ne retenait que les invalidations ; il n'avait
 * aucune image du départ, et snapshot_view, qui recompose la carte depuis le
 * modèle, ne peut rendre à ce moment que l'ARRIVÉE. La photographie était
 * pourtant écrite, dans HCvisual.m — hcv_lock_screen et hcv_unlock_screen —,
 * mais personne ne les appelait : c'est ce verrou-ci qui tourne. Signalé à
 * l'usage sur le calendrier de Stack Templates : « il n'y a aucun effet de
 * scroll ».
 *
 * Coût : une photographie de la vue à chaque « lock screen », qu'un effet
 * suive ou non — on ne peut pas savoir à l'avance. Non mesuré. */
static void hcv_verrou_ecran(BOOL ferme)
{
    if (ferme == gLockScreen) return;
    gLockScreen = ferme;
    if (ferme) {
        gVueVerrou = gView;
        gSaleTout = NO;
        gSaleUnPeu = NO;
        hcv_lock_screen(gView);
        return;
    }

    HCView *vue = gVueVerrou;
    gVueVerrou = nil;
    BOOL tout = gSaleTout, unPeu = gSaleUnPeu;
    NSRect zone = gSaleRect;
    gSaleTout = NO;
    gSaleUnPeu = NO;

    /* L'effet que le noyau vient d'armer se joue ici, DANS la commande — le
     * script attend sa fin, comme dans HyperCard. S'il n'y en a pas, on
     * relâche les invalidations retenues. */
    if (hcv_unlock_screen()) return;
    if (tout)       [vue setNeedsDisplay:YES];
    else if (unPeu) [vue setNeedsDisplayInRect:zone];
}

/* UN TRAIT PAR SCRIPT VISE LE CENTRE DES PIXELS.
 *
 * Un script donne des points ENTIERS. Pour le moteur vectoriel, l'entier N
 * n'est pas le pixel N mais la FRONTIÈRE entre N - 1 et N : un trait d'un
 * pixel posé dessus déborde d'un demi-pixel de chaque côté, et le moteur,
 * sans anticrénelage, choisit la rangée du DESSUS. « drag from 90,100 to
 * 110,100 » à l'outil ligne traçait donc la rangée 99. Mesuré le 4 novembre
 * sur une capture de l'utilisatrice : la sortie d'une porte de Wireworld,
 * tirée ainsi, s'accrochait une rangée trop haut, et la porte laissait
 * passer ce qu'elle devait annuler (docs/mesures/crayon.txt).
 *
 * Le stylo de QuickDraw, lui, pend SOUS le point et à sa DROITE : le pixel
 * (x, y) est le carré [x, x + 1) × [y, y + 1). Décaler le trait de la moitié
 * de son épaisseur le pose là, et les bouts arrondis de paint_stroke
 * couvrent les deux extrémités, comprises. À la souris, les coordonnées ne
 * tombent presque jamais sur un entier, et rien ne change.
 *
 * Seuls les TRAITS — ligne, segment du polygone — passent par ici (le crayon a
 * son chemin à lui, hcv_crayon) :
 * les rectangles et les ovales ont leur propre géométrie, non mesurée. */
static NSPoint hcv_centre_trait(NSPoint p)
{
    CGFloat d = (gLineWidth > 0 ? gLineWidth : 1) / 2.0;
    return NSMakePoint(p.x + d, p.y + d);
}

static void hcv_trait_script(NSBitmapImageRep *rep, NSPoint a, NSPoint z)
{
    paint_stroke(rep, hcv_centre_trait(a), hcv_centre_trait(z),
                 [NSColor blackColor], gLineWidth);
}

/* Une forme tirée par « drag », de a à z.
 *
 * PLEINE, ELLE GARDE SON CADRE, comme à la main (hcv_grave_forme) : on
 * remplit, PUIS on trace le contour par-dessus. Le chemin du script ne
 * faisait que remplir — un rectangle plein peint par « drag » sortait sans
 * bord, alors que le même geste à la souris en avait un. Mesuré DANS HC
 * (l'application) par l'utilisatrice le 24 novembre, sur sa pile Mondrian :
 * « ça marche en manuel mais pas avec le script, qui fait des rectangles
 * sans bords ». Le site jumeau que la correction de la souris avait laissé
 * derrière elle. */
static void hcv_drag_forme(NSBitmapImageRep *rep, NSPoint a, NSPoint z)
{
    if (gTool == TOOL_LINE) { hcv_trait_script(rep, a, z); return; }
    if (gShapeFilled) fill_shape(rep, gTool, a, z);
    paint_shape(rep, gTool, a, z, [NSColor blackColor], gLineWidth);
}

/* LE CRAYON, de a à z, d'une largeur de n pixels. Net, il se pose au pixel
 * juste (pencil_line) ; sous Antialiasing, il reste le trait lissé d'avant.
 * L'effacement est toujours au pixel juste. Voir docs/mesures/crayon.txt. */
static void hcv_crayon(NSBitmapImageRep *rep, NSPoint a, NSPoint z, int n,
                       int suite, int efface)
{
    if (gAntialias && !efface)
        paint_stroke(rep, NSMakePoint(floor(a.x) + 0.5, floor(a.y) + 0.5),
                     NSMakePoint(floor(z.x) + 0.5, floor(z.y) + 0.5),
                     [NSColor blackColor], n);
    else
        pencil_line(rep, a, z, n, suite, efface);
}

static void cocoa_drag(int x1, int y1, int x2, int y2, const char *mods) {
    Object *card = hc_current_card();
    if (!card || !gView) return;
    Object *layer = gEditBackground ? card->bg : card;
    if (!layer) layer = card;
    NSRect b = [gView bounds];
    NSBitmapImageRep *rep = paint_bitmap(layer, (int)b.size.width, (int)b.size.height);
    hcv_peinture_touchee();   /* voir hcv_peinture_touchee */
    NSPoint a = NSMakePoint(x1, y1), z = NSMakePoint(x2, y2);
    if (mods_has(mods, "shift")) {
        z = constrain_to_axis(a, z);
    }
    switch (gTool) {
        /* LA MÊME RÈGLE PAR SCRIPT. « drag from x,y to x,y » avec le crayon
         * doit faire ce que ferait la souris, sans quoi un script et un
         * geste donneraient deux résultats — et c'est le script qui aurait
         * tort sans qu'on puisse le voir. Le sens se décide sur le point de
         * DÉPART, comme au mouseDown. */
        case TOOL_PENCIL:
            /* floor, pour la même raison qu'au mouseDown : le pixel N couvre
             * [N, N+1). Corriger un seul des deux chemins aurait donné au
             * script et au geste deux décisions différentes sur le même
             * pixel — le défaut qu'on venait justement d'éviter en traitant
             * les trois sites ensemble. */
            /* UN PIXEL, quelle que soit la taille de trait : c'est le crayon
             * d'HyperCard, mesuré par l'utilisatrice le 23 décembre. La
             * taille ne vaut qu'à la main (hcv_crayon) ; une pile qui pose
             * « lineSize » pour ses lignes dessine ici comme là-bas. */
            hcv_crayon(rep, a, z, 1, 0,
                       paint_pixel_encre(rep, (int)floor(a.x), (int)floor(a.y)));
            break;
        /* Par script, « drag from a to b » avec le polygone trace UN segment.
         * C'est la seule lecture qui ait un sens : la commande donne deux
         * points, et l'outil en attend une suite indéfinie que seul le
         * double-clic termine. Un script qui veut une ligne brisée enchaîne
         * les drags, ou passe par « choose line tool ». */
        case TOOL_POLY:   hcv_trait_script(rep, a, z); break;
        case TOOL_BRUSH:  brush_stroke(rep, a, z); break;
        case TOOL_ERASER: unink_stroke(rep, a, z, HC_GOMME_LARGEUR); break;
        case TOOL_SPRAY:  spray_stroke(rep, a, z, gSprayRadius, gSprayDensity); break;
        /* Le polygone régulier se lit CENTRE → RAYON : a est son centre, z
         * donne le rayon et l'angle. Il n'a donc pas de boîte à normaliser,
         * et c'est justement pour cela qu'il est dans le même cas que les
         * autres ici — « drag from a to b » lui passe déjà les deux points
         * tels quels.
         *
         * DRAW MULTIPLE PAR SCRIPT : la souris du script glisse de a à z, et
         * les copies tombent sur le chemin tous les « the multiSpace »
         * pixels, comme sous la main. La dernière est z. */
        case TOOL_LINE:
        case TOOL_RECT: case TOOL_OVAL: case TOOL_FREEFORM:
        case TOOL_ROUNDRECT: case TOOL_REGPOLY:
            if (gDrawMultiple && hcv_outil_forme(gTool)) {
                CGFloat ecart = hcv_multi_ecart(a, z);
                int copies = (int)ceil(ecart / gMultiSpace) - 1;
                for (int k = 1; k <= copies; k++) {
                    CGFloat d = (CGFloat)k * gMultiSpace;
                    hcv_drag_forme(rep, a, NSMakePoint(a.x + (z.x - a.x) * d / ecart,
                                                       a.y + (z.y - a.y) * d / ecart));
                }
            }
            hcv_drag_forme(rep, a, z);
            break;

        case TOOL_SELRECT:
            /* UN GLISSEMENT QUI PART DANS LA SÉLECTION LA DÉPLACE — et la
             * COPIE, Option tenue —, comme à la souris (mouseDown, section 5).
             * Ce cas manquait : le glissement refaisait une sélection neuve,
             * et rien ne bougeait. Signalé DANS HC (l'application) le 17
             * octobre, sur MAC•CAM Workshop, dont le gestionnaire movepict
             * copie un carré de dessin sur un autre par
             *
             *     choose select tool
             *     drag from the topleft of the target to the bottomright of the target
             *     click at the loc of the target
             *     drag from the loc of the target to the loc of bg btn bt with optionkey
             *     choose browse tool
             *
             * La sélection soulevée flotte ; le changement d'outil la pose
             * (dropFloating), comme à la souris. Un glissement qui part dans
             * une sélection qui flotte déjà la déplace encore — ce que font
             * les segments d'un « drag » ralenti par dragSpeed. Le lasso n'a
             * pas ce cas : un script ne sait pas en tracer un. */
            if (gFloating) {
                NSRect fr = NSMakeRect(gFloatPos.x, gFloatPos.y, gClipW, gClipH);
                if (NSPointInRect(a, fr)) {
                    gFloatPos = NSMakePoint(gFloatPos.x + z.x - a.x,
                                            gFloatPos.y + z.y - a.y);
                    break;
                }
                [gView dropFloating];
            }
            if (gSelRectActive) {
                NSRect sel = NSMakeRect(MIN(gSelStart.x, gSelEnd.x),
                                        MIN(gSelStart.y, gSelEnd.y),
                                        fabs(gSelEnd.x - gSelStart.x),
                                        fabs(gSelEnd.y - gSelStart.y));
                if (NSPointInRect(a, sel)) {
                    [gView beginPaintUndo];
                    copy_rect(rep, gSelStart, gSelEnd);
                    if (!mods_has(mods, "option")) erase_rect(rep, gSelStart, gSelEnd);
                    gFloating = YES;
                    gFloatDragging = NO;
                    gFloatPos = NSMakePoint(sel.origin.x + z.x - a.x,
                                            sel.origin.y + z.y - a.y);
                    gSelRectActive = NO;
                    [gView startAntsTimer];
                    break;
                }
            }
            /* Au lasso rectangulaire, un glissement ne dessine pas : il
             * SÉLECTIONNE. On pose directement l'état d'arrivée d'une
             * sélection faite à la souris, sans passer par gSelRectDrawing.
             *
             * Sans ce cas, le « drag from 0,0 to 169,341 » des scripts tombait
             * dans default, aucune sélection n'était établie, et le
             * « doMenu "Clear Picture" » qui suit effaçait TOUT le calque au
             * lieu de la seule bande visée — la courbe qu'on venait de tracer
             * disparaissait avec. */
            gSelStart = a;
            gSelEnd   = z;
            gSelRectDrawing = NO;
            gSelRectActive  = YES;
            [gView startAntsTimer];
            break;

        default:
            if (gSelected) {
                gSelected->x += x2 - x1;
                gSelected->y += y2 - y1;
            }
            break;
    }

    /* Ne rafraîchir que la zone touchée.
     *
     * Un tracé de script appelle cette fonction une fois par segment, et
     * v3_respire rend la main à AppKit à chaque tour de boucle : marquer TOUTE
     * la vue sale, c'était recomposer la carte entière — calque, champs,
     * boutons — une fois par segment. Sur une courbe de deux mille points, ça
     * se voit. HyperCard ne rafraîchissait que les pixels touchés, et c'est
     * pour cela que la pile d'origine paraît plus vive sous Basilisk.
     *
     * Deux exceptions gardent le rafraîchissement complet : la sélection, dont
     * le rectangle en pointillés bouge sur toute sa surface, et le déplacement
     * d'un objet, qui laisse un trou à son ancienne place. */
    if (gTool == TOOL_SELRECT || (gSelected && gTool != TOOL_BROWSE)) {
        hcv_invalide_tout();
        return;
    }

    NSRect sale = NSMakeRect(MIN(a.x, z.x), MIN(a.y, z.y),
                             fabs(z.x - a.x), fabs(z.y - a.y));
    /* Le polygone régulier rayonne AUTOUR de a : sa boîte n'est pas celle
     * des deux points, et la moitié du dessin restait à rafraîchir. */
    if (gTool == TOOL_REGPOLY) {
        CGFloat r = hypot(z.x - a.x, z.y - a.y);
        sale = NSMakeRect(a.x - r, a.y - r, 2 * r, 2 * r);
    }

    /* De quoi couvrir l'épaisseur du trait, la largeur du pinceau et la
     * dispersion de l'aérographe. Large plutôt que juste : une marge de trop
     * ne coûte que quelques pixels, une marge manquante laisse une traînée. */
    CGFloat marge = gLineWidth + 2;
    if (gTool == TOOL_BRUSH)  marge = 24;
    if (gTool == TOOL_ERASER) marge = 20;
    if (gTool == TOOL_SPRAY)  marge = gSprayRadius + 4;

    hcv_invalide(NSInsetRect(sale, -marge, -marge));
}


/* UN SOMMET DE LA LIGNE BRISÉE, posé par la souris OU par un script.
 *
 * C'était écrit dans mouseDown seul, et un « click at » de script avec
 * l'outil polygone ne faisait RIEN : il ne tombait dans aucun des cas de
 * cocoa_click_at. Une seule fonction pour les deux chemins, pour qu'ils ne
 * divergent plus — le défaut du crayon, corrigé à la souris et oublié par
 * script (docs/mesures/crayon.txt), était déjà celui-là. */
static void hcv_ligne_brisee_sommet(HCView *v, NSPoint p, BOOL coin)
{
    if (!v) return;
    if (!gPolyDrawing) {
        [v beginPaintUndo];     /* une seule fois, avant le premier trait */
        gPolyDrawing = YES;
        gPolyCount   = 0;
        /* mouseMoved: ne part qu'au PREMIER RÉPONDANT, et la fenêtre ne
         * fait suivre les déplacements que si on le lui demande. Les deux,
         * donc, sinon l'élastique reste d'une longueur nulle — invisible, ce
         * qui ressemble à « il n'y a pas de ligne bleue » et non à « les
         * événements n'arrivent pas ». C'est exactement ce que fait le menu
         * surgissant, pour la même raison. */
        [[v window] makeFirstResponder:v];
        hcv_suivi_souris(1);
        gPolyVise = p;
    }
    /* Le plafond atteint, on TERMINE au lieu d'ignorer le clic : une ligne
     * qui cesse de répondre sans rien dire est pire qu'une ligne qui
     * s'achève. */
    if (gPolyCount >= HCV_POLY_MAX) { hcv_ligne_brisee_termine(); return; }

    gPolyCoins[gPolyCount] = coin ? 1 : 0;
    gPolyPts[gPolyCount++] = p;
    gPolyVise = p;
    gPolyViseCoin = coin;
    [v setNeedsDisplay:YES];
}

static void cocoa_click_at(int x, int y, const char *mods) {
    if (!gView) return;
    NSPoint p = NSMakePoint(x, y);

    /* L'outil polygone : un clic de script pose un sommet, comme la souris.
     * NON MESURÉ dans HyperCard : ce qu'y fait un « click at » de script avec
     * cet outil ; on y suit le geste de la main, que le clic simule. */
    if (gTool == TOOL_POLY) { hcv_ligne_brisee_sommet(gView, p, mods_has(mods, "shift")); return; }

    Object *hit = part_at(hc_current_card(), p);
    gClickPoint = p;
    gClickField = (hit && hit->type == OBJ_FIELD) ? hit : NULL;
    /* « the mouseClick » NE COMPTE PAS UN CLIC DE SCRIPT. Il le comptait :
     * « Graph Maker » pose ses textes par « click at », puis demande « if the
     * mouseClick then exit to hyperCard », pour qui clique pendant le tracé.
     * Depuis que « exit to HyperCard » quitte tout le script (24 décembre),
     * plus rien ne se dessinait. Rapporté DANS HC (l'application) le 26.
     * HC-Web ne l'a jamais compté. HyperCard : NON MESURÉ à part, mais cette
     * pile ne s'y dessinerait pas autrement. */

    if (gTool == TOOL_TEXT) {
        [gView commitText];
        gTextPos = p;
        gTextBuf = [NSMutableString string];
        gTextActive = YES;
        [gView setNeedsDisplay:YES];
        return;
    }

    if (gTool == TOOL_FILL) {
        Object *card = hc_current_card();
        Object *layer = gEditBackground ? card->bg : card;
        if (!layer) layer = card;
        NSBitmapImageRep *rep = paint_bitmap(layer,
                                    (int)[gView bounds].size.width,
                                    (int)[gView bounds].size.height);
        hcv_peinture_touchee();   /* voir hcv_peinture_touchee */
        flood_fill(rep, (int)p.x, (int)p.y);
        hcv_invalide_tout();           /* le remplissage peut aller partout */
        return;
    }

    /* Un clic avec un outil de peinture POSE UN POINT.
     *
     * C'est la primitive de tracé point par point d'HyperCard : les scripts
     * qui dessinent sans relier leurs points — case « Connect » décochée dans
     * la pile des équations paramétriques — n'emploient que « click at ».
     * Sans ce cas, ils ne dessinaient rien du tout, en silence. */
    if (gTool == TOOL_PENCIL || gTool == TOOL_BRUSH  ||
        gTool == TOOL_ERASER || gTool == TOOL_SPRAY  ||
        gTool == TOOL_FREEFORM || hcv_outil_forme(gTool)) {

        Object *card = hc_current_card();
        if (!card) return;
        Object *layer = gEditBackground ? card->bg : card;
        if (!layer) layer = card;
        NSBitmapImageRep *rep = paint_bitmap(layer,
                                    (int)[gView bounds].size.width,
                                    (int)[gView bounds].size.height);
        hcv_peinture_touchee();   /* voir hcv_peinture_touchee */

        CGFloat marge;
        switch (gTool) {
            case TOOL_BRUSH:
                brush_stroke(rep, p, p);
                marge = 24;
                break;
            case TOOL_ERASER:
                unink_stroke(rep, p, p, HC_GOMME_LARGEUR);
                marge = 20;
                break;
            case TOOL_SPRAY:
                spray_stroke(rep, p, p, gSprayRadius, gSprayDensity);
                marge = gSprayRadius + 4;
                break;
            case TOOL_PENCIL: {
                /* LE CRAYON : CE QUE FAIT LA SOURIS. Un clic pose UN pixel,
                 * et l'efface s'il portait déjà de l'encre — un second clic
                 * au même endroit le retire, comme dans HyperCard (dit par
                 * l'utilisatrice ; non mesuré dans Basilisk II). Le sens se
                 * décide sur le pixel floor(p), comme au mouseDown.
                 *
                 * Ce cas passait par le paint_stroke de « default » : un trait
                 * de p à p + 1, qui peignait deux pixels côte à côte et
                 * n'effaçait jamais. Le mouseDown avait été corrigé, pas son
                 * jumeau par script (docs/mesures/crayon.txt). */
                int px = (int)floor(p.x), py = (int)floor(p.y);
                pencil_line(rep, p, p, 1, 0, paint_pixel_encre(rep, px, py));
                marge = 2;
                break;
            }
            default:
                /* Ligne et formes. On passe par paint_stroke plutôt
                 * que de peindre à la main : elle travaille dans le repère de
                 * la CARTE, y vers le bas, alors qu'un contexte bitmap a son
                 * origine en bas à gauche — un NSRectFill direct posait le
                 * point à la hauteur inverse.
                 *
                 * Un trait d'un pixel de long tient lieu de point, et évite le
                 * cas dégénéré d'un segment de longueur nulle, dont le rendu
                 * dépend du moteur. */
                paint_stroke(rep, p, NSMakePoint(p.x + 1, p.y),
                             [NSColor blackColor], gLineWidth);
                marge = gLineWidth + 2;
                break;
        }

        /* Ne rafraîchir que le point posé. Marquer toute la vue sale
         * recomposait la carte entière — calque, champs, boutons — une fois
         * par point, et un maillage de surface en compte des milliers. */
        hcv_invalide(NSMakeRect(p.x - marge, p.y - marge, 2 * marge, 2 * marge));
        return;
    }

    if (hit && gTool == TOOL_BROWSE) {
        hc_send(hit, "mouseDown");
        /* `hit` est une variable locale : object_gone ne peut pas la mettre à
         * NULL. Si mouseDown a supprimé l'objet, le deuxième envoi lirait de
         * la mémoire rendue — on demande donc au noyau s'il est encore là. */
        if (hc_object_is_live(hit)) hc_send(hit, "mouseUp");
    }
    [gView setNeedsDisplay:YES];
}

/* « click twice at » : le double-clic, mot de LiveCode et extension de HC
 * (décidée par l'utilisatrice le 24 novembre). Avec l'outil polygone, il fait
 * ce que fait la main : le premier clic pose le dernier sommet, le second
 * TERMINE — et « filled » décide si la figure se ferme et se remplit
 * (hcv_ligne_brisee_termine). Ailleurs, deux clics de suite. */
static void cocoa_click_twice_at(int x, int y, const char *mods) {
    if (!gView) return;
    if (gTool == TOOL_POLY) {
        hcv_ligne_brisee_sommet(gView, NSMakePoint(x, y), mods_has(mods, "shift"));
        hcv_ligne_brisee_termine();
        return;
    }
    cocoa_click_at(x, y, mods);
    cocoa_click_at(x, y, mods);
}

/* « edit script of cd btn 1 » : l'éditeur de script de cet objet, le même
 * que celui du menu Objects. MESURÉ DANS HYPERCARD (Basilisk II) par
 * l'utilisatrice le 29 novembre : la commande y ouvre l'éditeur. Voir
 * v3_cmd_edit dans hc_core.c. */
static void cocoa_edite_script(Object *o) {
    if (!gView || !o) return;
    [gView editScriptOf:o];
}

/* « speak "hello" » : la voix du Mac. MESURÉ DANS HYPERCARD (Basilisk II)
 * par l'utilisatrice le 29 novembre : « speak "hello" », « … with female
 * voice » et « … with voice "zarvox" » y parlent. Voir v3_cmd_speak dans
 * hc_core.c.
 *
 * NSSPEECHSYNTHESIZER, À TOUTES LES VERSIONS. La première écriture prenait
 * AVSpeechSynthesizer à partir de 10.14 : MESURÉ DANS HC (l'application) par
 * l'utilisatrice le 29 novembre, sous Monterey, « speak "bonjour ici" » n'y
 * disait rien, sans erreur ; avec NSSpeechSynthesizer, il parle (mesuré
 * le même jour). C'est celui du menu Edit ▸ Speech de toute application
 * Mac. Les SDK récents le déclarent déprécié : l'avertissement est éteint
 * pour ces seuls appels.
 *
 * LA VOIX. Un nom se cherche parmi les voix du Mac d'aujourd'hui, sans
 * tenir compte des majuscules ni des accents : « Aurelie » trouve
 * « Aurélie ». Un genre prend la première voix de ce genre dans la LANGUE de
 * la voix du système — une Française demande « female voice », elle doit
 * entendre une Française. Rien de demandé : la voix du système, à chaque
 * fois. Une voix introuvable : la voix du système, et la Console le dit —
 * NON MESURÉ : ce que fait HyperCard d'un nom qu'il ne connaît pas.
 *
 * Le synthétiseur est GARDÉ : relâché aussitôt, il se tairait au premier
 * mot. Un nouveau « speak » pendant le premier l'interrompt — NON MESURÉ :
 * ce que fait HyperCard. */
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
static NSString *hcv_voix_cherche(const char *nom, const char *genre) {
    NSString *voulu = nom ? [NSString stringWithUTF8String:nom] : nil;
    NSString *g = nil;
    if (genre && strcmp(genre, "female") == 0) g = NSVoiceGenderFemale;
    if (genre && strcmp(genre, "male") == 0)   g = NSVoiceGenderMale;
    if (![voulu length] && !g) return nil;

    NSString *langue = nil;
    NSDictionary *defaut =
        [NSSpeechSynthesizer attributesForVoice:[NSSpeechSynthesizer defaultVoice]];
    NSString *loc = defaut[NSVoiceLocaleIdentifier];
    if ([loc length] >= 2) langue = [loc substringToIndex:2];

    NSString *autreLangue = nil;
    for (NSString *v in [NSSpeechSynthesizer availableVoices]) {
        NSDictionary *a = [NSSpeechSynthesizer attributesForVoice:v];
        if ([voulu length]) {
            NSString *n = a[NSVoiceName];
            if (n && [n compare:voulu options:NSCaseInsensitiveSearch |
                                              NSDiacriticInsensitiveSearch]
                         == NSOrderedSame)
                return v;
            continue;
        }
        if (![a[NSVoiceGender] isEqualToString:g]) continue;
        NSString *l = a[NSVoiceLocaleIdentifier];
        if (langue && [l hasPrefix:langue]) return v;
        if (!autreLangue) autreLangue = v;
    }
    return [voulu length] ? nil : autreLangue;
}

static void cocoa_parle(const char *texte, const char *nom, const char *genre) {
    if (!texte) return;
    NSString *s = [NSString stringWithUTF8String:texte];
    if (![s length]) return;
    static NSSpeechSynthesizer *voix = nil;
    if (!voix) voix = [[NSSpeechSynthesizer alloc] initWithVoice:nil];
    if (!voix) { NSLog(@"speak : pas de synthèse vocale"); return; }

    NSString *v = hcv_voix_cherche(nom, genre);
    if (!v && ((nom && *nom) || genre))
        NSLog(@"speak : voix introuvable (%s%s), voix du système",
              nom ? nom : "", genre ? genre : "");
    if ([voix isSpeaking]) [voix stopSpeaking];
    [voix setVoice:v ? v : [NSSpeechSynthesizer defaultVoice]];
    if (![voix startSpeakingString:s])
        NSLog(@"speak : la synthèse vocale refuse de dire « %@ »", s);
}
#pragma clang diagnostic pop

/* ═══ Les articles de menu d'HyperCard ══════════════════════════════════
 *
 * Une pile d'époque écrit « doMenu "New Card" ». Jusqu'ici cet article
 * partait dans cocoa_do_menu, qui ne connaissait que « Clear Picture » et
 * « Select All », et n'en faisait rien. Sans un mot : c'est le pire des cas,
 * la pile croit avoir agi.
 *
 * Les articles de HC portent maintenant leurs noms d'HyperCard, si bien que
 * cette table ne traduit plus rien — elle dit quelle ACTION déclenche un
 * article donné. On pourrait la remplacer par une recherche du même titre
 * dans la barre de menus ; c'est justement ce qu'on ne veut pas, parce qu'il
 * y a des articles à ne PAS rendre atteignables depuis un script (voir plus
 * bas). Une table explicite dit lesquels, une recherche générique les
 * attraperait tous.
 *
 * L'action part par la chaîne des répondeurs, ces méthodes étant réparties
 * entre AppDelegate, HCView et sa catégorie Dialogs : les nommer une par une
 * supposerait de savoir où chacune habite, ce qui serait faux au premier
 * déménagement.
 *
 * DEUX ABSENTS VOLONTAIRES : « Delete Card » et « Cut Card ». Ils appellent
 * hc_delete_card, qui libère la carte. Si le script qui les demande tourne sur
 * un bouton DE CETTE CARTE — le cas le plus courant —, on libère l'objet dont
 * le gestionnaire est en cours d'exécution. Il faut d'abord différer la
 * libération jusqu'à la fin du gestionnaire ; tant que ce n'est pas fait, ces
 * deux articles restent hors de portée d'un script, et c'est un moindre mal
 * comparé à un plantage. */
/* ═══ Offrir un article à la pile avant de l'exécuter ═══════════════════
 *
 * HyperCard envoie doMenu pour TOUT choix de menu, celui de l'utilisateur
 * compris ; l'action native n'a lieu que si personne ne l'intercepte. Les
 * actions de HC savent déjà agir : il ne leur manquait que de demander
 * d'abord. D'où une ligne en tête de chacune :
 *
 *     if (hcv_menu_trappe("New Card")) return;
 *
 * Plutôt que de détourner les articles en leur réécrivant cible et action au
 * démarrage : validateMenuItem: se règle sur l'action d'un article, et la lui
 * changer sous les pieds griserait ou dégriserait les menus au hasard.
 *
 * gDansDoMenu ferme la boucle. Un script qui fait « doMenu "New Card" » passe
 * par hc_do_menu — message d'abord, puis cocoa_menu_hypercard, qui appelle
 * newCard:. Sans ce drapeau, newCard: reproposerait l'article à la pile, le
 * même « on doMenu » se déclencherait une seconde fois et la carte ne serait
 * jamais créée. Le drapeau dit : on est DÉJÀ dans le traitement d'un article,
 * la question a été posée. */
static BOOL gDansDoMenu = NO;

BOOL hcv_menu_trappe(const char *article)
{
    if (gDansDoMenu) return NO;
    return hc_menu_trappe(article) ? YES : NO;
}

static NSString *menu_normalise(NSString *s)
{
    /* Un script écrit aussi bien « Find… » que « Find... » ou « Find » : les
     * trois désignent le même article, et la casse n'y est pour rien. */
    NSCharacterSet *fin =
        [NSCharacterSet characterSetWithCharactersInString:@". …"];
    return [[s stringByTrimmingCharactersInSet:fin] lowercaseString];
}

/* ═══ TROIS ARTICLES DU MENU GO, POUR « doMenu » ═══════════════════════
 *
 * La palette Navigator d'HyperCard, mesurée le 2 octobre — « the commands of
 * window "Navigator" » —, n'envoie que des doMenu : Back, Home, Help, Recent,
 * First, Prev, Next, Last, Find…, Message, Next window. Le noyau sert les
 * flèches, Back et Home (MENUS_NOYAU) ; Find… était déjà dans la table
 * ci-dessous. Ces trois-là n'étaient servis nulle part, et des piles
 * d'époque les écrivent aussi dans leurs scripts, palette ou pas.
 *
 * Help reste sans réponse : HC n'a pas de pile d'aide, et ouvrir autre chose
 * à la place serait décider seul de ce qu'HyperCard aurait montré. */

/* « Message » : montrer ou cacher la boîte de message, comme Cmd-M — la
 * même action, par le même chemin. */
static BOOL cocoa_menu_message(void)
{
    NSMenuItem *m = [[NSMenuItem alloc] initWithTitle:@"Message" action:nil
                                        keyEquivalent:@""];
    [m setTag:5];
    [gView togglePalette:m];
    return YES;
}

/* « Scroll » : la palette qui fait défiler la carte, au menu Go. */
static BOOL cocoa_menu_scroll(void)
{
    NSMenuItem *m = [[NSMenuItem alloc] initWithTitle:@"Scroll" action:nil
                                        keyEquivalent:@""];
    [m setTag:7];
    [gView togglePalette:m];
    return YES;
}

/* « Recent » : les cartes récentes. HyperCard ouvrait une boîte de vignettes ;
 * HC tient la même liste dans le sous-menu Recent du menu Go, et c'est lui
 * qu'on déroule, là où est la souris. Son délégué le reconstruit à
 * l'ouverture. */
static BOOL cocoa_menu_recent(void)
{
    for (NSMenuItem *haut in [[NSApp mainMenu] itemArray]) {
        for (NSMenuItem *it in [[haut submenu] itemArray]) {
            if (![[it title] isEqualToString:@"Recent"] || ![it submenu]) continue;
            [[it submenu] popUpMenuPositioningItem:nil
                                        atLocation:[NSEvent mouseLocation]
                                            inView:nil];
            return YES;
        }
    }
    return NO;
}

/* « Next window » : la pile ouverte suivante — précisé par l'utilisatrice,
 * qui l'a essayé dans HyperCard. La fenêtre de devant passe derrière toutes
 * les autres, et la suivante vient devant : trois piles ouvertes défilent
 * donc toutes, au lieu de s'échanger deux à deux. Les palettes (NSPanel) ne
 * comptent pas : ce sont des outils, pas des piles. */
static BOOL cocoa_menu_fenetre_suivante(void)
{
    NSMutableArray<NSWindow *> *piles = [NSMutableArray array];
    for (NSWindow *w in [NSApp orderedWindows])
        if ([w isVisible] && ![w isKindOfClass:[NSPanel class]] &&
            [w canBecomeMainWindow])
            [piles addObject:w];
    if ([piles count] < 2) return YES;      /* une seule pile : rien à faire */
    [piles[0] orderBack:nil];
    [piles[1] makeKeyAndOrderFront:nil];
    return YES;
}

static void cocoa_menu_hypercard(const char *item)
{
    {
        NSString *v = menu_normalise(hcv_texte(item));
        if ([v isEqualToString:@"message"]     && cocoa_menu_message())          return;
        /* « doMenu "Undo" » ne menait nulle part, alors que HC-Web le sert :
         * rapporté par l'utilisatrice le 24 décembre, DANS HC
         * (l'application). Droit à la vue de la carte, et non par la chaîne
         * des répondeurs : elle part de la boîte de message quand la ligne y
         * est tapée, et c'est elle qui déferait sa frappe. */
        if ([v isEqualToString:@"undo"]) { [gView undo:nil]; return; }
        /* Cut, Copy et Paste, le même trou et la même route, à sa demande :
         * l'objet choisi, ou le morceau de peinture, comme par le menu. Un
         * champ en saisie garde les siens, ceux de son texte. */
        if ([v isEqualToString:@"cut"] || [v isEqualToString:@"copy"] ||
            [v isEqualToString:@"paste"]) {
            BOOL texte = gEditingField && gFieldEditor;
            if ([v isEqualToString:@"cut"]) {
                if (texte) [gFieldEditor cut:nil];   else [gView cut:nil];
            } else if ([v isEqualToString:@"copy"]) {
                if (texte) [gFieldEditor copy:nil];  else [gView copy:nil];
            } else {
                if (texte) [gFieldEditor paste:nil]; else [gView paste:nil];
            }
            return;
        }
        if ([v isEqualToString:@"scroll"]      && cocoa_menu_scroll())           return;
        if ([v isEqualToString:@"recent"]      && cocoa_menu_recent())           return;
        if ([v isEqualToString:@"next window"] && cocoa_menu_fenetre_suivante()) return;
    }

    static const struct { const char *article; const char *selecteur; } TABLE[] = {
        { "New Card",       "newCard:"           },
        { "Copy Card",      "copyCard:"          },
        { "Paste Card",     "paste:"             },
        { "New Button",     "newButton:"         },
        { "New Field",      "newField:"          },
        { "New Background", "newBackground:"     },
        { "Background",     "toggleBackground:"  },
        /* L'ordre de superposition, atteignable par script comme par menu.
         * « Send Farther » est l'orthographe de HyperCard ; on n'invente pas
         * d'alias faute de pile d'époque qui en emploie un autre. */
        { "Bring Closer",   "bringCloser:"       },
        { "Send Farther",   "sendFarther:"       },
        { "Card Info",      "showCardInfo"       },
        { "Bkgnd Info",     "showBackgroundInfo" },
        { "Stack Info",     "showStackInfo"      },
        { "Modules",        "showModules"        },
        { "Find",           "findInStack:"       },
        { "New Stack",      "newStack:"          },
        { "Open Stack",     "openStack:"         },
        { "Save a Copy",    "saveStack:"         },
        /* « doMenu "Antialiasing" » bascule la coche comme le clic, comme
         * dans HC-Web. Voulu par l'utilisatrice le 21 décembre. */
        { "Antialiasing",   "toggleAntialias:"   },
        { "Smooth Polygon", "togglePolySouple:"  },
        { "Flatten Colors", "flattenColors:"     },
        { NULL, NULL }
    };

    NSString *voulu = menu_normalise(hcv_texte(item));
    for (int i = 0; TABLE[i].article; i++) {
        NSString *nom = [NSString stringWithUTF8String:TABLE[i].article];
        if (![menu_normalise(nom) isEqualToString:voulu]) continue;
        SEL sel = NSSelectorFromString(
                      [NSString stringWithUTF8String:TABLE[i].selecteur]);
        if (sel) {
            /* La pile a déjà eu son mot à dire, dans hc_do_menu : que l'action
             * ne le lui redemande pas. Voir gDansDoMenu. */
            BOOL avant = gDansDoMenu;
            gDansDoMenu = YES;
            [NSApp sendAction:sel to:nil from:gView];
            gDansDoMenu = avant;
        }
        return;
    }
    NSLog(@"doMenu : article inconnu « %s »", item);
}

/* ═══ Le reflet Cocoa des menus de pile ═════════════════════════════════
 *
 * Le noyau tient le modèle ; on n'en construit ici que l'image. À chaque
 * menus_changed on refait toute la barre plutôt que de suivre des
 * modifications au coup par coup : le modèle est petit, et reconstruire est
 * la seule façon d'être sûr que l'écran dit la vérité.
 *
 * Les menus de pile se reconnaissent à leur ÉTIQUETTE. Sans marque, il
 * faudrait les distinguer des menus de l'application par leur titre, et une
 * pile qui s'appellerait « Edit » emporterait le menu Édition avec elle.
 *
 * L'étiquette d'un article encode ses deux indices — menu et rang — parce que
 * c'est tout ce dont hc_menu_choisi a besoin, et que la ranger là évite de
 * tenir un tableau parallèle qui se désaccorderait au premier oubli. */
#define HCV_MENU_SCRIPT   0x48435F4D     /* « HC_M », improbable ailleurs */

static void cocoa_menus_changed(void)
{
    NSMenu *barre = [NSApp mainMenu];
    if (!barre) return;

    /* D'abord retirer les anciens, en descendant : chaque retrait décale ce
     * qui suit. */
    for (NSInteger k = [barre numberOfItems] - 1; k >= 0; k--)
        if ([[barre itemAtIndex:k] tag] == HCV_MENU_SCRIPT)
            [barre removeItemAtIndex:k];

    for (int i = 0; i < hc_menu_nombre(); i++) {
        const char *nom = hc_menu_nom(i);
        if (!nom) continue;

        NSMenuItem *tete = [[NSMenuItem alloc] init];
        [tete setTag:HCV_MENU_SCRIPT];
        NSMenu *m = [[NSMenu alloc] initWithTitle:
                        hcv_texte(nom)];

        /* Sans cela AppKit décide seul de ce qui est actif, en cherchant un
         * répondeur pour chaque action — et « disable menuItem 4 » n'aurait
         * aucun effet visible. */
        [m setAutoenablesItems:NO];

        for (int j = 0; j < hc_menu_nb_articles(i); j++) {
            const char *art = hc_menu_article(i, j);
            if (!art) continue;

            if (!strcmp(art, "-")) {
                [m addItem:[NSMenuItem separatorItem]];
                continue;
            }
            NSMenuItem *mi = [[NSMenuItem alloc]
                initWithTitle:hcv_texte(art)
                       action:@selector(hcMenuScriptItem:)
                keyEquivalent:@""];
            [mi setTarget:gView];
            [mi setTag:(NSInteger)(i * 1000 + j)];
            /* Un menu désactivé grise TOUS ses articles.
             *
             * setEnabled: sur l'article de tête ne suffit pas : la barre de
             * menus, elle, décide seule de ce qui est actif, et l'on ne va pas
             * lui retirer ce pouvoir pour les menus de l'application. Griser
             * le contenu donne le même résultat visible, sans y toucher. */
            [mi setEnabled:(hc_menu_est_actif(i) && hc_menu_article_actif(i, j))
                            ? YES : NO];
            /* La marque à gauche du nom : « set the checkMark of menuItem 2
             * of menu "X" to true ». C'est l'état d'un article de menu au
             * sens d'AppKit, pas un caractère à ajouter au titre. */
            [mi setState:hc_menu_article_coche(i, j) ? NSControlStateValueOn
                                                     : NSControlStateValueOff];
            /* « set the cmdChar of menuItem … to "?" » : le raccourci, avec
             * Commande. AppKit veut la touche en minuscule pour une lettre ;
             * une majuscule ajouterait Majuscule au raccourci. */
            {
                int t = hc_menu_article_touche(i, j);
                if (t > ' ' && t < 0x7F) {
                    char k[2] = { (char)((t >= 'A' && t <= 'Z') ? t + 32 : t), 0 };
                    [mi setKeyEquivalent:[NSString stringWithUTF8String:k]];
                    [mi setKeyEquivalentModifierMask:NSEventModifierFlagCommand];
                }
            }
            [m addItem:mi];
        }

        [tete setSubmenu:m];
        [tete setEnabled:hc_menu_est_actif(i) ? YES : NO];
        [barre addItem:tete];
    }
}

/* « commandKeyDown "V" » ÉCRIT DANS UN SCRIPT, QUAND PERSONNE NE LE PREND :
 * le raccourci ⌘V de la barre de menus, comme si on l'avait tapé — voir
 * v3_cmd_commandkeydown dans le noyau, et la carte commandKeyDown de
 * « HyperTalk Reference ».
 *
 * DIRECTEMENT À LA BARRE DE MENUS, et non à la fenêtre : la fenêtre le
 * proposerait d'abord à la vue (performKeyEquivalent:), qui renverrait un
 * second commandKeyDown à la pile — le message est déjà parti, et l'on
 * vient justement de voir que personne n'en voulait.
 *
 * Une lettre se joue en MINUSCULE : nos raccourcis sont posés en minuscules,
 * et une majuscule voudrait dire ⇧ en plus. « commandKeyDown "B" » est ⌘B,
 * l'édition du fond, comme l'écrit Apple. Qu'HyperCard distingue la casse :
 * NON MESURÉ. Un raccourci que le menu ne connaît pas ne fait rien. */
static void cocoa_raccourci_menu(const char *touche) {
    if (!touche || !*touche) return;
    NSString *t = hcv_texte(touche);
    if ([t length] == 0) return;
    NSString *k = [[t substringWithRange:
                       [t rangeOfComposedCharacterSequenceAtIndex:0]]
                      lowercaseString];
    NSEvent *ev = [NSEvent keyEventWithType:NSEventTypeKeyDown
                                   location:NSZeroPoint
                              modifierFlags:NSEventModifierFlagCommand
                                  timestamp:[[NSProcessInfo processInfo] systemUptime]
                               windowNumber:[[gView window] windowNumber]
                                    context:nil
                                 characters:k
                charactersIgnoringModifiers:k
                                  isARepeat:NO
                                    keyCode:0];
    if (ev) [[NSApp mainMenu] performKeyEquivalent:ev];
}

static void cocoa_do_menu(const char *item) {
    if (!item || !gView) return;
 
    /* « Clear Picture », « Select All », « Opaque » et « Transparent » ne
     * sont plus traités ici : leur corps est remonté dans paintOpTag:, avec
     * les autres articles du menu Paint, et la table ci-dessous les y
     * envoie.
     *
     * Ce n'était pas un rangement. Ces corps ne vivaient QUE dans cette
     * fonction, appelée par le seul « doMenu » : les scripts avaient Select
     * All et Clear Picture, la SOURIS ne les avait pas — aucun article de
     * menu ne les servait. Une mise en œuvre, trois portes, plus rien qui
     * puisse diverger. */

    /* Les articles du menu Paint, atteignables par script :
     * « doMenu "Invert" ». Avant la table des articles d'interface, qui
     * enverrait une action à gView — laquelle n'a pas d'étiquette à lire. */
    {
        static const struct { const char *nom; NSInteger tag; } PEINTURE[] = {
            { "Invert",          HCV_PAINT_INVERT  },
            { "Darken",          HCV_PAINT_DARKEN  },
            { "Lighten",         HCV_PAINT_LIGHTEN },
            { "Trace Edges",     HCV_PAINT_TRACE   },
            { "Flip Horizontal", HCV_PAINT_FLIPH   },
            { "Flip Vertical",   HCV_PAINT_FLIPV   },
            { "Rotate Left",     HCV_PAINT_ROTL    },
            { "Rotate Right",    HCV_PAINT_ROTR    },
            { "Fill",            HCV_PAINT_FILL    },
            { "Keep",            HCV_PAINT_KEEP    },
            { "Revert",          HCV_PAINT_REVERT  },
            { "Select All",      HCV_PAINT_SELECTALL   },
            { "Clear Picture",   HCV_PAINT_CLEAR       },
            /* « Clear » tout court : l'abréviation que des piles d'époque
             * emploient, et que l'ancien code acceptait déjà. La retirer
             * casserait des scripts qui marchent. */
            { "Clear",           HCV_PAINT_CLEAR       },
            { "Opaque",          HCV_PAINT_OPAQUE      },
            { "Transparent",     HCV_PAINT_TRANSPARENT },
            { "Grid",            HCV_PAINT_GRID        },
            /* Le titre exact d'HyperCard, et lui seul. « Centered » tout
             * court serait un alias INVENTÉ : « Clear », deux lignes plus
             * haut, n'en est pas un — des piles d'époque l'emploient, et
             * l'ancien code l'acceptait déjà. La règle est écrite au même
             * endroit pour « Send Farther » ; elle vaut ici. */
            { "Draw Centered",   HCV_PAINT_CENTERED    },
            { "Draw Multiple",   HCV_PAINT_MULTIPLE    },
            { "FatBits",         HCV_PAINT_FATBITS     },
            { "Polygon Sides",   HCV_PAINT_POLYSIDES   },
            { "Polygon Sides…",  HCV_PAINT_POLYSIDES   },
            { NULL, 0 }
        };
        for (int i = 0; PEINTURE[i].nom; i++)
            if (strcasecmp(PEINTURE[i].nom, item) == 0) {
                [gView paintOpTag:PEINTURE[i].tag];
                return;
            }
    }

    cocoa_menu_hypercard(item);
}

/* « doMenu "Bold" » — et les autres articles du menu Style — QUAND UN ÉDITEUR
 * DE CHAMP EST OUVERT. Le noyau le demande ici d'abord (style_menu) : c'est
 * la NSTextView qui tient le texte stylé pendant l'édition, et des plages
 * posées dans le noyau seraient écrasées par endFieldEdit à la fermeture.
 * C'est le cas après « select word 2 of card field 1 » sur un champ
 * déverrouillé, le banc mesuré dans HyperCard le 11 octobre : on passe alors
 * par l'article même du menu, comme un clic — même bascule, même ⌘Z.
 * gDansDoMenu empêche styleMenu: de reproposer l'article à la pile, qui l'a
 * déjà eu. Sans éditeur, rend 0 : le noyau s'en charge sur sa sélection. */
static int cocoa_style_menu(const char *article)
{
    if (!gEditingField || !gFieldEditor || !article || !gView) return 0;
    NSString *voulu = menu_normalise(hcv_texte(article));
    for (NSMenuItem *tete in [[NSApp mainMenu] itemArray]) {
        for (NSMenuItem *it in [[tete submenu] itemArray]) {
            if ([it action] != @selector(styleMenu:)) continue;
            if (![menu_normalise([it title]) isEqualToString:voulu]) continue;
            BOOL avant = gDansDoMenu;
            gDansDoMenu = YES;
            [gView styleMenu:it];
            gDansDoMenu = avant;
            return 1;
        }
    }
    return 0;
}

/* LA TOUCHE EFFACEMENT SUR UNE SÉLECTION DE PEINTURE : la zone flottante
 * abandonnée, le lasso ou le rectangle effacés. Commune à la touche
 * (keyDown) et à « type numToChar(8) » d'un script : rend YES si elle a
 * effacé quelque chose. */
static BOOL hcv_efface_peinture_choisie(void)
{
    if (!gView) return NO;
    if (gFloating) {
        gFloating = NO;
        gFloatDragging = NO;
        [gView stopAntsTimer];
        [gView setNeedsDisplay:YES];
        return YES;
    }
    BOOL lasso = gTool == TOOL_LASSO && gLassoActive;
    BOOL rect  = gTool == TOOL_SELRECT && gSelRectActive;
    if (!lasso && !rect) return NO;
    Object *card = hc_current_card();
    if (!card) return NO;
    Object *layer = gEditBackground ? card->bg : card;
    if (!layer) layer = card;
    NSBitmapImageRep *rep = paint_bitmap(layer, (int)[gView bounds].size.width,
                                                (int)[gView bounds].size.height);
    hcv_peinture_touchee();   /* voir hcv_peinture_touchee */
    if (lasso) {
        erase_freeform(rep, gLassoPts, gLassoCount);
        gLassoActive = NO;
        gLassoCount = 0;
    } else {
        erase_rect(rep, gSelStart, gSelEnd);
        gSelRectActive = NO;
    }
    [gView stopAntsTimer];
    [gView setNeedsDisplay:YES];
    return YES;
}

/* La touche Effacement du Mac d'alors, numToChar(8), et Suppr, 127. */
static BOOL est_effacement(unichar c) { return c == 8 || c == 127; }

/* « type » : ce que ferait une main sur le clavier.
 *
 * L'EFFACEMENT S'Y TAPAIT COMME UNE LETTRE. « type numToChar(8) » insérait
 * un caractère 8 brut dans un champ ou la boîte de messages, au lieu
 * d'effacer ; et sur une sélection de peinture, il ne faisait rien du tout.
 * Relevé DANS HC (l'application) le 17 octobre sur MAC•CAM Workshop, dont
 * le petit bouton gomme efface son carré par
 *
 *     choose select tool
 *     drag from item 1 of r, item 2 of r to item 3 of r, item 4 of r
 *     type numtochar(8)
 *
 * Il fait maintenant ce que fait la touche : effacer la sélection de
 * peinture (hcv_efface_peinture_choisie, comme keyDown), le caractère
 * avant le curseur dans un champ, le dernier de la boîte de messages ou du
 * texte en cours de l'outil Texte. NON COUVERT : un objet choisi à l'outil
 * bouton ou champ, que la touche, elle, supprime. */
static void cocoa_type_text(const char *text, const char *mods) {
    (void)mods;
    if (!text || !gView) return;
    NSString *s = [NSString stringWithUTF8String:text];
    if (!s) return;
    NSUInteger n = [s length];

    if (gTool == TOOL_TEXT && gTextActive) {
        if (!gTextBuf) gTextBuf = [NSMutableString string];
        for (NSUInteger i = 0; i < n; i++) {
            unichar c = [s characterAtIndex:i];
            if (!est_effacement(c)) {
                [gTextBuf appendString:[NSString stringWithCharacters:&c length:1]];
            } else if ([gTextBuf length] > 0) {
                [gTextBuf deleteCharactersInRange:NSMakeRange([gTextBuf length] - 1, 1)];
            }
        }
        [gView commitText];
        gView.needsDisplay = YES;
        return;
    }

    /* Le texte, coupé à chaque Effacement. */
    for (NSUInteger i = 0; i <= n; ) {
        NSUInteger j = i;
        while (j < n && !est_effacement([s characterAtIndex:j])) j++;
        NSString *morceau = j > i ? [s substringWithRange:NSMakeRange(i, j - i)] : nil;
        BOOL efface = j < n;

        if (gEditingField && gFieldEditor) {
            if (morceau)
                [gFieldEditor insertText:morceau
                        replacementRange:[gFieldEditor selectedRange]];
            if (efface) [gFieldEditor deleteBackward:nil];
        } else if (efface && !morceau && hcv_efface_peinture_choisie()) {
            /* la sélection de peinture est effacée */
        } else if (gMsgBox) {
            NSString *v = [gMsgBox stringValue];
            if (morceau) v = [v stringByAppendingString:morceau];
            if (efface && [v length] > 0) v = [v substringToIndex:[v length] - 1];
            [gMsgBox setStringValue:v];
            /* « type » écrit dans la boîte comme le ferait une main : le noyau
             * doit l'apprendre, sans quoi « type "x" » suivi de « put msg »
             * rendrait l'état d'avant. Le délégué ne se déclenche pas ici —
             * setStringValue: n'est pas une frappe. */
            hc_message_ecrit([v UTF8String]);
        }
        i = j + 1;
    }
    [gView setNeedsDisplay:YES];
}

static void cocoa_field_changed(Object *field)
{
    /* UN CHAMP QU'ON CACHE DOIT PERDRE SON ÉDITEUR, et il ne le perdait pas.
     *
     * gFieldEditor est une vraie NSTextView posée PAR-DESSUS le champ pendant
     * l'édition. draw_part, lui, saute les objets invisibles — le dessin était
     * donc correct, et le champ restait pourtant à l'écran : c'est la
     * NSTextView qu'on voyait, présente et tapable, alors que « the visible »
     * répondait déjà « false ».
     *
     * Le noyau cache, l'écran non.
     *
     * CE DÉFAUT N'EST PAS OBSERVÉ, IL EST LU. Il a été trouvé en cherchant
     * autre chose — « hide ch », où ch porte un désignateur, ne cachait rien,
     * et c'était le désignateur calculé du noyau, corrigé ailleurs. En suivant
     * le chemin Cocoa on est tombé sur celui-ci, qui est d'une autre nature et
     * que personne n'a encore vu à l'écran.
     *
     * Il est corrigé quand même, parce qu'il ne demande aucun arbitrage : un
     * champ dont « the visible » répond « false » et dans lequel on peut
     * encore taper est incohérent avec lui-même, quoi que fasse HyperCard. Ce
     * n'est pas une question de fidélité, c'est une contradiction interne.
     *
     * LA VÉRIFICATION, à faire dans l'application, tient en trois gestes :
     * cliquer DANS un champ, puis depuis un bouton « hide card field 1 », et
     * regarder si le champ disparaît. S'il reste, ce commentaire décrit ce qui
     * s'est passé ; s'il disparaît, c'est qu'un autre chemin éteignait déjà
     * l'éditeur et cette garde ne coûte rien.
     *
     * Invisible pour la suite de non-régression de toute façon : elle ne voit
     * que o->visible, qui était juste.
     *
     * DOUZE ENDROITS appelaient endFieldEdit — changement d'outil, clic
     * ailleurs, fermeture de carte — et aucun n'était lié à la VISIBILITÉ.
     * C'est le défaut signature de ce dépôt : une porte annoncée ailleurs et
     * jamais percée ici.
     *
     * endFieldEdit recopie d'abord le texte de l'éditeur dans le champ : ce
     * qu'on venait de taper n'est pas perdu, il est seulement rangé. */
    if (field && field == gEditingField && !field->visible) {
        [gView endFieldEdit];
        [gView setNeedsDisplay:YES];
        return;
    }

    if (field && field == gEditingField && gFieldEditor) {
        const char *tx  = hc_field_text(field);
        NSString *noyau = hcv_texte(tx ? tx : "");

        if (![noyau isEqualToString:[gFieldEditor string]]) {
            NSRange sel = [gFieldEditor selectedRange];
            NSPoint org = [[gFieldScroll contentView] bounds].origin;

            NSDictionary *base = obj_attrs(field, 12, [NSColor blackColor]);
            gForEditor = YES;
            [[gFieldEditor textStorage]
                setAttributedString:field_attr_string(field, noyau, base)];
            gForEditor = NO;
            champ_pose_pas([gFieldEditor layoutManager], field,
                           [gFieldEditor textStorage]);

            NSUInteger n = [[gFieldEditor string] length];
            if (sel.location > n) sel.location = n;
            if (sel.location + sel.length > n) sel.length = n - sel.location;
            [gFieldEditor setSelectedRange:sel];

            [[gFieldScroll contentView] scrollToPoint:org];
            [gFieldScroll reflectScrolledClipView:[gFieldScroll contentView]];
        }
    }
    [gView setNeedsDisplay:YES];
}

static BOOL gApplyingSelection = NO;

static void cocoa_selection_changed(Object *field, int start, int len) {
    if (gApplyingSelection) return;
    if (!gView) return;

    if (!field) {
        [gView setNeedsDisplay:YES];
        return;
    }

    gApplyingSelection = YES;

    if (field->locktext) {
        if (gEditingField && gEditingField != field) [gView endFieldEdit];
        gApplyingSelection = NO;
        [gView setNeedsDisplay:YES];
        return;
    }

    if (gEditingField != field) {
        [gView endFieldEdit];
        [gView beginFieldEdit:field];
    }

    if (gFieldEditor) {
        /* OCTETS -> UTF-16. Le noyau donne des décalages en octets ; les
         * passer tels quels à setSelectedRange: surlignait à côté dès le
         * premier accent. « select char 1 of card field "x" » sur « été »
         * demande les deux premiers octets, ce que Cocoa comprenait comme
         * les deux premiers CARACTÈRES. */
        const char *tx = hc_field_text(field);
        NSUInteger n = [[gFieldEditor string] length];
        NSUInteger s = utf16_from_byte(tx, start < 0 ? 0 : start);
        NSUInteger f = utf16_from_byte(tx, (start < 0 ? 0 : start) +
                                           (len   < 0 ? 0 : len));
        NSUInteger l = f > s ? f - s : 0;
        if (s > n)     s = n;
        if (s + l > n) l = n - s;
        [gFieldEditor setSelectedRange:NSMakeRange(s, l)];
        [gFieldEditor scrollRangeToVisible:NSMakeRange(s, l)];
    }

    gApplyingSelection = NO;
    [gView setNeedsDisplay:YES];
}

static char gGlobBuf[64];

static BOOL gSyncingEditorScroll = NO;

static CGFloat editor_course(void) {
    if (!gFieldScroll) return 0;
    CGFloat c = NSHeight([[gFieldScroll documentView] frame])
              - NSHeight([[gFieldScroll contentView] bounds]);
    return c > 0 ? c : 0;
}

static CGFloat editor_fraction(void) {
    CGFloat c = editor_course();
    if (c <= 0) return 0;
    CGFloat f = [[gFieldScroll contentView] bounds].origin.y / c;
    return f < 0 ? 0 : (f > 1 ? 1 : f);
}

static void sync_editor_scroll(Object *o) {
    if (!o || o != gEditingField || !gFieldScroll) return;

    NSView *doc = [gFieldScroll documentView];
    NSRect df = [doc frame];
    if (df.origin.y != 0 || df.origin.x != 0) {
        df.origin.x = 0;
        df.origin.y = 0;
        [doc setFrame:df];
    }

    CGFloat maxs = field_max_scroll(o);
    CGFloat pos  = maxs > 0 ? o->scroll / maxs : 0;
    if (pos < 0) pos = 0;
    if (pos > 1) pos = 1;

    gSyncingEditorScroll = YES;
    [[gFieldScroll contentView]
        scrollToPoint:NSMakePoint(0, floor(pos * editor_course()))];
    [gFieldScroll reflectScrolledClipView:[gFieldScroll contentView]];
    gSyncingEditorScroll = NO;
}

/* ═══ LE CARACTÈRE SOUS LE POINT DU CLIC ════════════════════════════════
 *
 * UNE SEULE FONCTION POUR LES DEUX, ET C'EST TOUT L'OBJET. click_word_range et
 * click_line_number faisaient les MÊMES opérations DANS UN ORDRE DIFFÉRENT, et
 * l'une des deux ne marchait qu'à moitié.
 *
 * LE DÉFAUT, relevé à l'usage sur le calendrier annuel d'Apple. L'ordre était :
 *
 *   click_word_range   usedRectForTextContainer:  PUIS  glyphIndexForPoint:
 *   click_line_number  glyphIndexForPoint:        PUIS  usedRectForTextContainer:
 *
 * Or NSLayoutManager compose PARESSEUSEMENT — c'est ce que field_layout existe
 * pour exploiter, et son commentaire le dit. Sur une mise en page qui vient
 * d'être construite, rien n'est encore composé : usedRectForTextContainer: rend
 * un rectangle qui ne couvre pas le texte, le test « le point est-il sous la fin
 * du texte ? » répond OUI à tort, et la fonction renonce. glyphIndexForPoint:,
 * lui, DOIT composer pour répondre — c'est pourquoi la jumelle, qui l'appelle en
 * premier, ne s'en apercevait pas.
 *
 * CE SONT DEUX RELEVÉS DE L'UTILISATRICE, CÔTE À CÔTE, QUI L'ONT DIT, et ni l'un
 * ni l'autre seul ne l'aurait dit :
 *
 *   answer the clickChunk                        -> « chunk <> », toujours vide
 *   answer the clickLine & the clickChunk        -> « ligne <line 2 …>
 *                                                    chunk <char 31 to 32 …> »
 *
 * La seconde sonde lit la LIGNE d'abord : elle compose la mise en page, la range
 * dans la mémoire de field_layout, et le chunk trouve alors un rectangle juste.
 * Le gestionnaire d'Apple, lui, lit le chunk EN PREMIER — d'où un dialogue vide
 * et « un rang numérique est attendu ici » à chaque clic.
 *
 * Réordonner click_word_range aurait suffi et aurait laissé les deux fonctions
 * libres de rediverger. Une seule les tient : le troisième appelant ne pourra
 * pas se tromper d'ordre, puisqu'il n'y a plus d'ordre à choisir.
 *
 * Rend -1 si le point ne tombe sur aucun caractère. `sortie` reçoit la chaîne
 * mise en page, dont l'indice rendu est un indice d'UTF-16 : les deux vont
 * ensemble, et rendre l'un sans l'autre obligerait l'appelant à refabriquer la
 * chaîne — donc à risquer d'en fabriquer une autre. */
static NSInteger click_char_index(Object *f, NSPoint p, NSString **sortie)
{
    if (sortie) *sortie = nil;
    if (!f || f->type != OBJ_FIELD) return -1;
    const char *tx = hc_field_text(f);
    if (!tx || !*tx) return -1;
    NSString *s = [NSString stringWithUTF8String:tx];
    if (!s) return -1;

    NSRect tr  = field_text_rect(f);
    NSRect off = field_text_draw_rect(f);

    /* La MÊME mise en page que le tracé, et non une seconde montée pour
     * l'occasion : le tracé et le clic doivent s'accorder au pixel près, et deux
     * mises en page montées séparément finissent toujours par diverger. */
    NSTextContainer *tc = nil;
    NSLayoutManager *lm = field_layout(f, s,
                                       obj_attrs(f, 12, [NSColor blackColor]),
                                       tr.size.width, &tc);

    NSPoint q = NSMakePoint(p.x - NSMinX(off), p.y - NSMinY(off));
    if (q.y < 0) return -1;

    /* L'INDICE D'ABORD, LE RECTANGLE ENSUITE, et l'ordre est la correction :
     * glyphIndexForPoint: compose ce qu'il faut pour répondre, si bien que le
     * rectangle lu après lui couvre le texte. Lu avant, il ne couvre rien. */
    CGFloat frac = 0;
    NSUInteger gi = [lm glyphIndexForPoint:q inTextContainer:tc
                    fractionOfDistanceThroughGlyph:&frac];
    NSUInteger ci = [lm characterIndexForGlyphAtIndex:gi];

    NSRect used = [lm usedRectForTextContainer:tc];
    if (q.y > NSMaxY(used)) return -1;

    /* L'INDICE EST BORNÉ À LA LONGUEUR, ET NON À LA LONGUEUR MOINS UN, parce
     * que les deux appelants n'en veulent pas la même chose et que les écraser
     * sur une seule borne aurait changé un comportement sans le mesurer :
     *
     *   le compte de LIGNES tolère l'indice de fin — un texte qui finit par un
     *     saut de ligne a une dernière ligne VIDE, et un clic dedans est bien
     *     sur cette ligne-là ;
     *   la recherche du MOT, elle, doit indexer un caractère qui existe, et
     *     resserre donc elle-même.
     *
     * C'est la seule chose que ces deux fonctions ne partagent pas, et elle est
     * écrite ici pour qu'on ne la confonde pas avec un oubli. */
    NSUInteger n = [s length];
    if (n == 0) return -1;
    if (ci > n) ci = n;

    if (sortie) *sortie = s;
    return (NSInteger)ci;
}

/* Le style effectif de l'octet `b` du texte d'un champ porte-t-il HC_GROUP ?
 * Ce qu'aucune plage ne couvre prend le style du champ (hc_core.h). */
static BOOL click_octet_groupe(Object *f, int b)
{
    int n = hc_run_count(f);
    for (int i = 0; i < n; i++) {
        int st = 0, ln = 0, style = 0;
        if (!hc_run_at(f, i, &st, &ln, &style)) continue;
        if (b >= st && b < st + ln) return (style & HC_GROUP) != 0;
    }
    return (f->textstyle & HC_GROUP) != 0;
}

/* LE MOT CLIQUÉ, OU LA PLAGE « GROUP » QUI L'ENTOURE — en octets du texte.
 *
 * La référence d'HyperTalk d'Apple le dit pour les deux fonctions : « the
 * word the user clicked or the longest range of characters with the text
 * style Group around the character that the user clicked ». C'est ce qui fait
 * répondre une phrase entière — un nom de gabarit de « Stack Templates », un
 * sujet de « HyperTalk Reference » — à un clic sur l'un de ses mots. HC ne
 * rendait que le mot. Un espace À L'INTÉRIEUR d'un groupe y appartient : le
 * clic dessus rend le groupe, là où un espace ordinaire ne rend rien. */
static int click_word_range(Object *f, NSPoint p, int *start, int *end) {
    NSString *s = nil;
    NSInteger ci = click_char_index(f, p, &s);
    if (ci < 0 || !s) return 0;

    NSUInteger n = [s length];
    /* Le mot doit indexer un caractère qui existe : voir click_char_index. */
    NSUInteger k = (NSUInteger)ci;
    if (k >= n) k = n - 1;

    const char *tx = hc_field_text(f);
    int lt = (int)strlen(tx);
    int kb = byte_from_utf16(s, k);
    if (kb >= 0 && kb < lt && click_octet_groupe(f, kb)) {
        int a = kb, b = kb + 1;
        while (a > 0 && click_octet_groupe(f, a - 1)) a--;
        while (b < lt && click_octet_groupe(f, b)) b++;
        *start = a;
        *end   = b;
        return 1;
    }

    NSCharacterSet *blancs = [NSCharacterSet whitespaceAndNewlineCharacterSet];
    if ([blancs characterIsMember:[s characterAtIndex:k]]) return 0;

    NSUInteger a = k, b = k;
    while (a > 0 && ![blancs characterIsMember:[s characterAtIndex:a - 1]]) a--;
    while (b + 1 < n && ![blancs characterIsMember:[s characterAtIndex:b + 1]]) b++;

    *start = (int)[[s substringToIndex:a] lengthOfBytesUsingEncoding:NSUTF8StringEncoding];
    *end   = (int)[[s substringToIndex:b + 1] lengthOfBytesUsingEncoding:NSUTF8StringEncoding];
    return 1;
}

static int click_line_number(Object *f, NSPoint p) {
    /* MÊME CHEMIN QUE click_word_range, au caractère près. Cette fonction avait
     * le bon ordre par chance et l'autre le mauvais ; les deux passent désormais
     * par click_char_index, qui n'en laisse plus qu'un. */
    NSString *s = nil;
    NSInteger ci = click_char_index(f, p, &s);
    if (ci < 0 || !s) return 0;

    /* La LIGNE se compte sur les sauts de ligne qui précèdent le caractère
     * trouvé — et non sur la hauteur, qui dépendrait de l'interligne. */
    NSUInteger n = [s length];
    NSUInteger k = (NSUInteger)ci;
    if (k > n) k = n;
    int line = 1;
    for (NSUInteger i = 0; i < k; i++)
        if ([s characterAtIndex:i] == '\n') line++;
    return line;
}

/* ═══ Les deux couleurs de peinture, et leurs noms ══════════════════════
 *
 * « foreColor » et « backColor » sont les noms naturels, ceux qu'emploient
 * les descendants d'HyperCard. « paintColor » et « paintBackColor » ont été
 * écrits les premiers ici ; ils restent acceptés, parce qu'un nom qui a servi
 * une fois se retrouve dans une pile, et qu'une pile ne se corrige pas à
 * distance. « inkColor » suit, puisque c'est le nom de la variable.
 *
 * Une seule table, lue par la lecture ET par l'écriture : les faire diverger
 * donnerait une propriété qu'on peut poser et pas relire, ou l'inverse.
 *
 * Rend +1 pour l'encre, -1 pour le fond, 0 si ce n'est aucune des deux. */
static int hcv_quelle_couleur(const char *nom)
{
    static const char *ENCRE[] = { "foreColor", "foregroundColor",
                                   "paintColor", "inkColor", NULL };
    static const char *FOND[]  = { "backColor", "backgroundColor",
                                   "paintBackColor", NULL };
    for (int i = 0; ENCRE[i]; i++) if (!strcasecmp(nom, ENCRE[i])) return  1;
    for (int i = 0; FOND[i];  i++) if (!strcasecmp(nom, FOND[i]))  return -1;
    return 0;
}

/* ═══ « the keysDown » : LES TOUCHES TENUES ════════════════════════════════
 *
 * La seconde extension de HC (CLAUDE.md), accordée le 2 octobre pour les
 * batteurs du flipper. Le mot et ses valeurs sont ceux de LiveCode : une
 * touche par item, un caractère par son code — « w » vaut 119, comme
 * charToNum("w") —, les flèches et quelques touches par leur code X11
 * (65361 à 65364 pour gauche, haut, droite, bas).
 *
 * POURQUOI UN SUIVI, ET PAS UNE QUESTION AU CLAVIER : interroger le matériel
 * (CGEventSourceKeyState) peut demander l'autorisation « Surveillance de
 * l'entrée » sur les macOS récents. Les événements de l'application, eux,
 * nous appartiennent. On tient donc la liste à jour à chaque appui et à
 * chaque relâché, par deux chemins :
 *
 *   - hors script, un moniteur local voit passer toutes les frappes, quel
 *     que soit le premier répondant ;
 *   - pendant un script, AppKit ne distribue rien — mesuré, voir
 *     hcv_guette_cmd_point — mais le guetteur de Cmd-. parcourt la file à
 *     chaque image : il nous les montre au passage.
 *
 * Une même frappe peut donc être vue plusieurs fois — le guetteur la remet
 * en file, et elle repasse. C'est sans danger : appuyer deux fois, c'est
 * appuyer ; c'est le DERNIER événement de chaque touche qui fait son état,
 * et la file garde l'ordre.
 *
 * La liste est vidée quand l'application passe derrière : un relâché qui
 * arrive à une autre application ne nous parvient jamais, et la touche
 * resterait tenue pour toujours.
 *
 * Indexée par le code MATÉRIEL de la touche : le relâché porte le même que
 * l'appui, ce que le caractère ne garantit pas — Maj relâchée entre les deux
 * changerait « W » en « w ». */
static NSMutableDictionary<NSNumber *, NSNumber *> *gTouchesTenues = nil;

/* QUAND UN SCRIPT INTERROGE keysDown, SES FRAPPES NE SE GARDENT PAS EN FILE.
 *
 * Écrit d'abord pour les seules répétitions, ci-dessous ; étendu le même soir
 * à toutes les frappes, mesure de l'utilisatrice à l'appui — voir le
 * guetteur, hcv_guette_cmd_point.
 *
 * Une touche tenue fait répéter macOS — une trentaine de frappes par seconde.
 * Pendant un script, chacune reste en file, et le guetteur les relit TOUTES à
 * chaque image : dix secondes de batteur levé, trois cents frappes à
 * parcourir à chaque passage, et toutes livrées d'un coup à la fin de la
 * partie. Un script qui demande keysDown suit la touche lui-même ; ses
 * répétitions ne servent à personne. On les jette donc, ELLES SEULES, et
 * seulement tant qu'un script interroge keysDown — la dernière demande a
 * moins d'une demi-seconde. Un vrai appui reste en file, comme avant, et un
 * script qui n'emploie pas keysDown ne voit aucune différence. */
static CFTimeInterval gTouchesInterrogees = 0;

static int hcv_code_touche(NSEvent *e)
{
    switch ([e keyCode]) {
        case 123: return 65361;     /* gauche */
        case 126: return 65362;     /* haut   */
        case 124: return 65363;     /* droite */
        case 125: return 65364;     /* bas    */
        case 36:  return 65293;     /* retour */
        case 76:  return 65421;     /* entrée */
        case 48:  return 65289;     /* tabulation */
        case 53:  return 65307;     /* échappement */
        case 51:  return 65288;     /* effacement arrière */
        case 117: return 65535;     /* suppression */
        default:  break;
    }
    NSString *c = [[e charactersIgnoringModifiers] lowercaseString];
    if ([c length] != 1) return 0;
    unichar u = [c characterAtIndex:0];
    if (u < 32 || u >= 0xF700) return 0;   /* touches de fonction d'AppKit */
    return (int)u;
}

/* UNE FRAPPE, ET RIEN D'AUTRE. Le guetteur (hcv_guette_cmd_point) passe ici
 * TOUT ce qu'il sort de la file pendant un script, clics et glissés compris ;
 * or -keyCode n'est permis que sur une frappe, et AppKit lève une exception
 * sur un événement de souris. Elle remontait à travers le tour d'idle et
 * cassait la boucle du script. Rapporté DANS HC (l'application) par
 * l'utilisatrice le 3 octobre, console d'Xcode à l'appui : « Invalid message
 * sent to event NSEvent: type=LMouseDragged », sous hcv_touche_suit, pendant
 * le « repeat while the mouse is down » du menu de la pile demo — la
 * sélection ne suivait plus la souris. Présent depuis « the keysDown »
 * (0.7.7). Le type se vérifie donc AVANT de lire quoi que ce soit. */
static void hcv_touche_suit(NSEvent *e)
{
    if ([e type] != NSEventTypeKeyDown && [e type] != NSEventTypeKeyUp) return;
    if (!gTouchesTenues) gTouchesTenues = [NSMutableDictionary dictionary];
    NSNumber *cle = @([e keyCode]);
    if ([e type] == NSEventTypeKeyDown) {
        int code = hcv_code_touche(e);
        if (code > 0) gTouchesTenues[cle] = @(code);
    } else if ([e type] == NSEventTypeKeyUp) {
        [gTouchesTenues removeObjectForKey:cle];
    }
}

/* Une fois, à l'installation de l'hôte. */
static void hcv_touches_installe(void)
{
    static BOOL fait = NO;
    if (fait) return;
    fait = YES;
    [NSEvent addLocalMonitorForEventsMatchingMask:(NSEventMaskKeyDown | NSEventMaskKeyUp)
                                          handler:^NSEvent *(NSEvent *e) {
        hcv_touche_suit(e);
        return e;
    }];
    [[NSNotificationCenter defaultCenter]
        addObserverForName:NSApplicationDidResignActiveNotification
                    object:nil queue:nil usingBlock:^(NSNotification *n) {
        (void)n;
        [gTouchesTenues removeAllObjects];
    }];
}

/* La réponse : les codes, sans doublon, du plus petit au plus grand. */
static const char *hcv_touches_tenues(void)
{
    static char buf[512];
    buf[0] = '\0';
    if (hc_is_running()) gTouchesInterrogees = CACurrentMediaTime();
    /* Deux appels par image dans un flipper : leurs listes temporaires
     * meurent ici, et non à la fin de la partie (voir cocoa_idle). */
    @autoreleasepool {
        NSArray *codes = [[[NSSet setWithArray:[gTouchesTenues allValues]] allObjects]
                             sortedArrayUsingSelector:@selector(compare:)];
        size_t pos = 0;
        for (NSNumber *c in codes) {
            int k = snprintf(buf + pos, sizeof buf - pos, "%s%d", pos ? "," : "",
                             [c intValue]);
            if (k < 0 || (size_t)k >= sizeof buf - pos) break;
            pos += (size_t)k;
        }
    }
    return buf;
}

/* Plus bas, avec le lecteur de sons. */
static const char *cocoa_son_en_cours(void);

static NSPoint hcv_souris_carte(void);    /* plus bas, avec le glisser */

static const char *cocoa_global_get(const char *name) {
    /* « the version » : UNE SEULE SOURCE DE VÉRITÉ, le bundle.
     *
     * Le noyau demande d'abord à l'hôte et retombe sur HC_VERSION, son
     * #define, si l'hôte ne répond pas. Or aucun .m ne répondait à
     * « version » : le #define gagnait toujours, et il était resté à 0.6.6
     * quand l'application annonçait 0.6.9.4. Un script d'époque qui teste
     * « the version » pour décider quoi faire se trompait donc de trois
     * versions.
     *
     * C'est le défaut de MARKETING_VERSION une deuxième fois, sous un autre
     * nom : une version recopiée à la main finit toujours par dater. Ici on
     * ne la recopie plus — on lit CFBundleShortVersionString, qui vaut
     * $(MARKETING_VERSION), donc le même numéro que le Finder et la fenêtre
     * « À propos ». HC_VERSION ne sert plus que de repli aux harnais, qui
     * n'ont pas de bundle.
     *
     * ET LE NOM A CHANGÉ : c'est « hcVersion », pas « version ». « the version »
     * rend désormais la dernière version d'HYPERCARD, sans passer par l'hôte —
     * voir hc_core.h, et la pile d'initiation d'Apple qui refusait de tourner en
     * lisant notre numéro. Notre version garde son propre nom, et c'est lui que
     * l'hôte sert ici. */
    if (strcasecmp(name, "hcversion") == 0) {
        static char v[64];
        if (!v[0]) {
            NSString *s = [[NSBundle mainBundle]
                              objectForInfoDictionaryKey:@"CFBundleShortVersionString"];
            if (![s length]) return NULL;   /* pas de bundle : le noyau reprend */
            snprintf(v, sizeof v, "%s", [s UTF8String]);
        }
        return v;
    }
    if (strcasecmp(name, "sound") == 0)
        return cocoa_son_en_cours();

    if (strcasecmp(name, "mouse") == 0)
        return ([NSEvent pressedMouseButtons] & 1) ? "down" : "up";

    if (strcasecmp(name, "optionKey") == 0)
        return ([NSEvent modifierFlags] & NSEventModifierFlagOption) ? "down" : "up";
    /* « cmdKey » est le synonyme que l'annexe I donne à « commandKey », et
     * V3_GLOBALES_HOTE le déclare depuis toujours à côté de lui. Mais cette
     * branche ne connaissait que le nom long : l'hôte rendait NULL, le noyau
     * reprenait son chemin normal, et « put the cmdKey » répondait
     * « propriété ou fonction inconnue ».
     *
     * Le défaut de famille, une fois de plus : le noyau annonce une porte
     * que l'interface n'a pas percée. Relevé en croisant les deux listes du
     * noyau contre tous les strcasecmp de ce fichier — cmdKey était le seul
     * des quarante-trois noms à manquer. */
    if (strcasecmp(name, "commandKey") == 0 || strcasecmp(name, "cmdKey") == 0)
        return ([NSEvent modifierFlags] & NSEventModifierFlagCommand) ? "down" : "up";
    if (strcasecmp(name, "shiftKey") == 0)
        return ([NSEvent modifierFlags] & NSEventModifierFlagShift) ? "down" : "up";
    if (strcasecmp(name, "keysDown") == 0)
        return hcv_touches_tenues();

    if (strcasecmp(name, "mouseH") == 0 || strcasecmp(name, "mouseV") == 0) {
        NSPoint s = [NSEvent mouseLocation];
        NSRect  w = [[gView window] convertRectFromScreen:
                        NSMakeRect(s.x, s.y, 0, 0)];
        NSPoint v = [gView convertPoint:w.origin fromView:nil];
        snprintf(gGlobBuf, sizeof gGlobBuf, "%d",
                 (name[5] == 'H' || name[5] == 'h') ? (int)v.x : (int)v.y);
        return gGlobBuf;
    }

    /* L'état de la machine. Le noyau ne peut pas le connaître ; nous, si.
     *
     * On ne répond QUE ce qu'on sait vraiment — un chiffre décoratif serait
     * pire que pas de réponse, puisqu'un script s'en servirait pour décider
     * quelque chose. Les trois dernières (heapSpace, windows, programs)
     * restaient sans réponse faute d'équivalent ÉVIDENT sur macOS ; elles en
     * ont un, chacune expliquée à sa place. */
    if (strcasecmp(name, "diskSpace") == 0) {
        NSDictionary *a = [[NSFileManager defaultManager]
                            attributesOfFileSystemForPath:NSHomeDirectory()
                                                    error:nil];
        NSNumber *libre = a[NSFileSystemFreeSize];
        if (!libre) return NULL;
        snprintf(gGlobBuf, sizeof gGlobBuf, "%llu",
                 (unsigned long long)[libre unsignedLongLongValue]);
        return gGlobBuf;
    }

    if (strcasecmp(name, "systemVersion") == 0) {
        NSOperatingSystemVersion v =
            [[NSProcessInfo processInfo] operatingSystemVersion];
        snprintf(gGlobBuf, sizeof gGlobBuf, "%ld.%ld.%ld",
                 (long)v.majorVersion, (long)v.minorVersion,
                 (long)v.patchVersion);
        return gGlobBuf;
    }

    /* « the heapSpace » : sur le Macintosh d'origine, la place restante dans
     * le tas de l'application — un chiffre que les scripts consultaient avant
     * d'importer une grosse image ou d'ouvrir une pile.
     *
     * macOS n'a plus de tas borné par application, donc la question littérale
     * n'a pas de réponse. Ce qui répond à l'INTENTION, c'est la mémoire
     * physique encore disponible : pages libres plus pages inactives, que le
     * noyau rendra sans échanger sur disque. C'est le même chiffre qu'affiche
     * le Moniteur d'activité sous « mémoire disponible ». */
    if (strcasecmp(name, "heapSpace") == 0) {
        mach_port_t hote = mach_host_self();
        vm_statistics64_data_t st;
        mach_msg_type_number_t n = HOST_VM_INFO64_COUNT;
        if (host_statistics64(hote, HOST_VM_INFO64,
                              (host_info64_t)&st, &n) != KERN_SUCCESS)
            return NULL;
        vm_size_t page = 0;
        if (host_page_size(hote, &page) != KERN_SUCCESS || page == 0)
            return NULL;
        unsigned long long libre =
            ((unsigned long long)st.free_count +
             (unsigned long long)st.inactive_count) * (unsigned long long)page;
        snprintf(gGlobBuf, sizeof gGlobBuf, "%llu", libre);
        return gGlobBuf;
    }

    /* « the windows » : les fenêtres ouvertes, une par ligne. HyperCard y
     * comptait la pile, la boîte de messages, les palettes — exactement ce
     * que [NSApp windows] énumère chez nous.
     *
     * On saute celles qui n'ont pas de titre : ce sont les fenêtres de
     * service que Cocoa crée pour son compte (ombres, panneaux d'aide), et
     * une ligne vide dans la liste ne désignerait rien.
     *
     * Tampon PROPRE, pas gGlobBuf : celui-ci fait soixante-quatre octets, et
     * une liste de fenêtres les dépasse dès la troisième. */
    if (strcasecmp(name, "windows") == 0) {
        static char buf[4096];
        buf[0] = '\0';
        size_t len = 0;
        for (NSWindow *w in [NSApp windows]) {
            const char *t = [[w title] UTF8String];
            if (!t || !*t) continue;
            size_t besoin = strlen(t) + (len ? 1 : 0);
            if (len + besoin + 1 > sizeof buf) break;   /* tronqué proprement */
            if (len) buf[len++] = '\n';
            memcpy(buf + len, t, strlen(t));
            len += strlen(t);
            buf[len] = '\0';
        }
        return buf;
    }

    /* « the programs » : les applications en cours, une par ligne. C'était la
     * liste du menu Pomme sous MultiFinder ; c'est aujourd'hui celle de
     * NSWorkspace.
     *
     * On ne garde que les applications à interface — runningApplications
     * énumère aussi les agents et les démons, que HyperCard n'aurait jamais
     * listés et qui noieraient le résultat sous des dizaines de lignes. */
    if (strcasecmp(name, "programs") == 0) {
        static char buf[4096];
        buf[0] = '\0';
        size_t len = 0;
        for (NSRunningApplication *a in
                 [[NSWorkspace sharedWorkspace] runningApplications]) {
            if ([a activationPolicy] != NSApplicationActivationPolicyRegular)
                continue;
            const char *t = [[a localizedName] UTF8String];
            if (!t || !*t) continue;
            size_t besoin = strlen(t) + (len ? 1 : 0);
            if (len + besoin + 1 > sizeof buf) break;
            if (len) buf[len++] = '\n';
            memcpy(buf + len, t, strlen(t));
            len += strlen(t);
            buf[len] = '\0';
        }
        return buf;
    }

    if (strcasecmp(name, "screenRect") == 0) {
        NSRect r = [[NSScreen mainScreen] frame];
        snprintf(gGlobBuf, sizeof gGlobBuf, "0,0,%d,%d",
                 (int)r.size.width, (int)r.size.height);
        return gGlobBuf;
    }

    /* Le coin haut-gauche de la CARTE sur l'écran, pour « the top of card
     * window » et ses voisines (v3_fenetre_prop, hc_core.c). HyperCard les
     * mesure depuis le coin haut-gauche de l'écran qui porte la barre de
     * menus : c'est le premier de [NSScreen screens], et non mainScreen, qui
     * est celui de la fenêtre active. AppKit compte ses y vers le HAUT
     * depuis le bas de cet écran ; on retourne l'axe.
     *
     * La carte occupe l'origine de la vue — mouseLoc fait la même
     * hypothèse. Quand elle défile, c'est le coin de la FENÊTRE, donc de ce
     * qui se voit. Le nom porte des espaces : aucun script ne peut poser la
     * question lui-même. */
    if (strcasecmp(name, "card window topLeft") == 0) {
        NSWindow *fen = [gView window];
        NSArray<NSScreen *> *ecrans = [NSScreen screens];
        if (!gView || !fen || [ecrans count] == 0) return NULL;
        NSPoint coin = hcv_visible(gView).origin;
        NSRect dansFen  = [gView convertRect:NSMakeRect(coin.x, coin.y, 1, 1)
                                      toView:nil];
        NSRect surEcran = [fen convertRectToScreen:dansFen];
        NSRect principal = [ecrans[0] frame];
        int gauche = (int)lround(NSMinX(surEcran) - NSMinX(principal));
        int haut   = (int)lround(NSMaxY(principal) - NSMaxY(surEcran));
        snprintf(gGlobBuf, sizeof gGlobBuf, "%d,%d", gauche, haut);
        return gGlobBuf;
    }

    if (strcasecmp(name, "mouseClick") == 0) {
        BOOL eu = gMouseClicked;
        gMouseClicked = NO;
        return eu ? "true" : "false";
    }

    if (strcasecmp(name, "clickChunk") == 0) {
        static char buf[192];
        buf[0] = '\0';
        if (gClickField) {
            int s = 0, e = 0;
            if (click_word_range(gClickField, gClickPoint, &s, &e) && e > s) {
                char d[96];
                hc_describe(gClickField, d, sizeof d);
                /* EN CARACTÈRES, comme tout « char » du noyau : click_word_range
                 * rend des OCTETS. Chaque caractère de plus d'un octet placé
                 * avant le clic — le « ¬ » des scripts d'Apple — décalait la
                 * sélection d'un cran vers la droite. Vu le 5 octobre DANS HC
                 * (l'application), sur la démonstration de clickText.
                 * selectedChunk et foundChunk convertissaient déjà ainsi. */
                const char *tx = hc_field_text(gClickField);
                snprintf(buf, sizeof buf, "char %d to %d of %s%s",
                         hct_utf8_compte_prefixe(tx, s) + 1,
                         hct_utf8_compte_prefixe(tx, e),
                         hc_owner_is_bg(gClickField) ? "bg " : "card ", d);
            }
        }
        return buf;
    }

    if (strcasecmp(name, "mouseLoc") == 0) {
        NSPoint v = hcv_souris_carte();
        snprintf(gGlobBuf, sizeof gGlobBuf, "%d,%d", (int)v.x, (int)v.y);
        return gGlobBuf;
    }

    if (strcasecmp(name, "ticks") == 0) {
        static NSTimeInterval t0 = 0;
        NSTimeInterval now = [NSDate timeIntervalSinceReferenceDate];
        if (t0 == 0) t0 = now;
        snprintf(gGlobBuf, sizeof gGlobBuf, "%ld", (long)((now - t0) * 60.0));
        return gGlobBuf;
    }

    if (strcasecmp(name, "textHeight") == 0) {
        snprintf(gGlobBuf, sizeof gGlobBuf, "%d",
                 gTextHeight > 0 ? gTextHeight
                                 : (int)[text_font() pointSize] + 3);
        return gGlobBuf;
    }
    if (strcasecmp(name, "textSize") == 0) {
        snprintf(gGlobBuf, sizeof gGlobBuf, "%d", (int)[text_font() pointSize]);
        return gGlobBuf;
    }
    if (strcasecmp(name, "textFont") == 0) {
        snprintf(gGlobBuf, sizeof gGlobBuf, "%s",
                 [[text_font() familyName] UTF8String]);
        return gGlobBuf;
    }
    if (strcasecmp(name, "textStyle") == 0)
        return gTextStyleName ? [gTextStyleName UTF8String] : "plain";
    if (strcasecmp(name, "textAlign") == 0)
        return gTextAlign ? [gTextAlign UTF8String] : "left";
    if (strcasecmp(name, "cursor") == 0)
        return gCursorNom ? [gCursorNom UTF8String] : "arrow";
    if (strcasecmp(name, "editBkgnd") == 0)
        return gEditBackground ? "true" : "false";

    /* Rendues en « r,v,b », le format que rend déjà « the textColor » : un
     * script qui relit une couleur pour la recalculer trouve trois nombres,
     * pas un nom qu'il faudrait retraduire. */
    if (hcv_quelle_couleur(name)) {
        NSColor *c = (hcv_quelle_couleur(name) < 0) ? gBackColor : gInkColor;
        NSColor *sr = [c colorUsingColorSpace:[NSColorSpace sRGBColorSpace]];
        if (!sr) return "0,0,0";
        CGFloat r = 0, v = 0, b = 0, a = 1;
        [sr getRed:&r green:&v blue:&b alpha:&a];
        int ia = (int)lround(a * 255);
        /* Trois nombres quand l'encre est opaque, quatre sinon. Rendre
         * toujours quatre casserait les scripts qui font « item 3 of the
         * paintColor » ou qui relisent pour réécrire ; n'en rendre que trois
         * perdrait l'opacité qu'on vient de poser. Le format dit donc ce
         * qu'il y a à dire, et pas davantage. */
        if (ia >= 255)
            snprintf(gGlobBuf, sizeof gGlobBuf, "%d,%d,%d",
                     (int)lround(r * 255), (int)lround(v * 255), (int)lround(b * 255));
        else
            snprintf(gGlobBuf, sizeof gGlobBuf, "%d,%d,%d,%d",
                     (int)lround(r * 255), (int)lround(v * 255),
                     (int)lround(b * 255), ia);
        return gGlobBuf;
    }

    if (strcasecmp(name, "filled") == 0)
        return gShapeFilled ? "true" : "false";
    if (strcasecmp(name, "transparent") == 0)
        return gTransparentBg ? "true" : "false";
    if (strcasecmp(name, "grid") == 0)
        return gGrid ? "true" : "false";
    if (strcasecmp(name, "centered") == 0)
        return gCentered ? "true" : "false";
    if (strcasecmp(name, "antialiasing") == 0)
        return gAntialias ? "true" : "false";
    if (strcasecmp(name, "polySmooth") == 0)
        return gPolySouple ? "true" : "false";
    if (strcasecmp(name, "polySides") == 0) {
        snprintf(gGlobBuf, sizeof gGlobBuf, "%d", gPolySides);
        return gGlobBuf;
    }
    if (strcasecmp(name, "multiple") == 0)
        return gDrawMultiple ? "true" : "false";
    if (strcasecmp(name, "multiSpace") == 0) {
        snprintf(gGlobBuf, sizeof gGlobBuf, "%d", gMultiSpace);
        return gGlobBuf;
    }
    if (strcasecmp(name, "lineSize") == 0) {
        snprintf(gGlobBuf, sizeof gGlobBuf, "%d", gLineWidth);
        return gGlobBuf;
    }
    if (strcasecmp(name, "pattern") == 0) {
        snprintf(gGlobBuf, sizeof gGlobBuf, "%d", gPattern + 1);
        return gGlobBuf;
    }
    if (strcasecmp(name, "brush") == 0) {
        snprintf(gGlobBuf, sizeof gGlobBuf, "%d", gBrush + 1);
        return gGlobBuf;
    }

    if (strcasecmp(name, "tool") == 0) {
        const char *n = "browse";
        switch (gTool) {
            case TOOL_BROWSE:   n = "browse";    break;
            case TOOL_BUTTON:   n = "button";    break;
            case TOOL_FIELD:    n = "field";     break;
            case TOOL_SELRECT:  n = "select";    break;
            case TOOL_LASSO:    n = "lasso";     break;
            case TOOL_PENCIL:   n = "pencil";    break;
            case TOOL_BRUSH:    n = "brush";     break;
            case TOOL_ERASER:   n = "eraser";    break;
            case TOOL_LINE:     n = "line";      break;
            case TOOL_SPRAY:    n = "spray";     break;
            case TOOL_RECT:     n = "rectangle"; break;
            case TOOL_FILL:     n = "bucket";    break;
            case TOOL_OVAL:     n = "oval";      break;
            case TOOL_ROUNDRECT: n = "round rect";       break;
            case TOOL_REGPOLY:   n = "regular polygon";  break;
            case TOOL_POLY:      n = "polygon";          break;
            case TOOL_FREEFORM: n = "curve";     break;
            case TOOL_TEXT:     n = "text";      break;
                
            default: break;
        }
        snprintf(gGlobBuf, sizeof gGlobBuf, "%s tool", n);
        return gGlobBuf;
    }

    if (strcasecmp(name, "clickLoc") == 0) {
        snprintf(gGlobBuf, sizeof gGlobBuf, "%d,%d",
                 (int)gClickPoint.x, (int)gClickPoint.y);
        return gGlobBuf;
    }
    if (strcasecmp(name, "clickH") == 0) {
        snprintf(gGlobBuf, sizeof gGlobBuf, "%d", (int)gClickPoint.x);
        return gGlobBuf;
    }
    if (strcasecmp(name, "clickV") == 0) {
        snprintf(gGlobBuf, sizeof gGlobBuf, "%d", (int)gClickPoint.y);
        return gGlobBuf;
    }
    if (strcasecmp(name, "clickLine") == 0) {
        static char buf[160];
        buf[0] = '\0';
        int line = click_line_number(gClickField, gClickPoint);
        if (gClickField && line > 0) {
            char desc[96];
            hc_describe(gClickField, desc, sizeof desc);
            snprintf(buf, sizeof buf, "line %d of %s%s", line,
                     hc_owner_is_bg(gClickField) ? "bg " : "card ", desc);
        }
        return buf;
    }
    if (strcasecmp(name, "mouseLine") == 0) {
        static char buf[160];
        buf[0] = '\0';
        NSPoint w = [[gView window] mouseLocationOutsideOfEventStream];
        NSPoint p = [gView convertPoint:w fromView:nil];
        Object *f = part_at(hc_current_card(), p);
        if (f && f->type == OBJ_FIELD) {
            int line = click_line_number(f, p);
            if (line > 0) {
                char desc[96];
                hc_describe(f, desc, sizeof desc);
                snprintf(buf, sizeof buf, "line %d of %s%s", line,
                         hc_owner_is_bg(f) ? "bg " : "card ", desc);
            }
        }
        return buf;
    }

    /* LE TEXTE DU CLICKCHUNK, ET NON LA LIGNE.
     *
     * HC rendait la ligne entière. La référence d'Apple dit « the word the
     * user clicked or the longest contiguous string of characters with the
     * text style Group » — la même plage que the clickChunk, à qui l'on
     * emprunte donc son calcul. Le sommaire de « Stack Templates », un nom
     * groupé par ligne, répondait juste par hasard ; il répond juste
     * maintenant par le groupe. */
    if (strcasecmp(name, "clickText") == 0) {
        static char buf[1024];
        buf[0] = '\0';
        int s = 0, e = 0;
        if (gClickField && click_word_range(gClickField, gClickPoint, &s, &e) && e > s) {
            const char *t = hc_field_text(gClickField);
            int len = e - s;
            if (len > (int)sizeof buf - 1) len = (int)sizeof buf - 1;
            snprintf(buf, sizeof buf, "%.*s", len, t + s);
        }
        return buf;
    }
    return NULL;
}

static void cocoa_global_set(const char *name, const char *value) {
    int vrai = (strcasecmp(value, "true") == 0 || strcmp(value, "1") == 0);

    /* Le verrou d'écran du noyau. Sans cette ligne, « lock screen » ne
     * retenait rien du dessin — voir hcv_verrou_ecran. */
    if (strcasecmp(name, "lockScreen") == 0) {
        hcv_verrou_ecran(vrai ? YES : NO);
        return;
    }

    /* « show menuBar » / « hide menuBar ». Cacher la barre des menus de
     * macOS n'est permis qu'avec le Dock : AppKit refuse — par une exception
     * — la barre cachée seule. On prend la forme DOUCE, qui cache les deux et
     * les rend au passage de la souris en haut de l'écran : une pile qui
     * cache la barre ne doit pas pouvoir enfermer l'utilisateur. HyperCard
     * la cachait pour de bon ; cette différence est voulue, et le rendu n'est
     * pas mesuré. */
    if (strcasecmp(name, "menuBar") == 0) {
        @try {
            [NSApp setPresentationOptions:vrai
                ? NSApplicationPresentationDefault
                : (NSApplicationPresentationAutoHideMenuBar |
                   NSApplicationPresentationAutoHideDock)];
        } @catch (NSException *e) {
            NSLog(@"hide menuBar : refusé par AppKit — %@", [e reason]);
        }
        return;
    }

    /* « show groups » / « hide groups » : voir gGroupsShown, HCtext.m. */
    if (strcasecmp(name, "showGroups") == 0) {
        gGroupsShown = vrai ? YES : NO;
        [gView setNeedsDisplay:YES];
        return;
    }

    /* ═══ La couleur de peinture, depuis un script ═══════════════════════
     *
     * « set the paintColor to "vert" », « set the paintColor to "64,255,30" ».
     *
     * HyperCard n'avait pas cela : il peignait en noir sur blanc. Mais HC a
     * déjà de la couleur — le panneau des couleurs pose gInkColor, et
     * « set the textColor » colore le texte —, et un script qui ne peut pas
     * atteindre ce que la souris atteint est un manque plutôt qu'une
     * fidélité. On se contente donc d'ouvrir une porte déjà construite : les
     * fonctions de dessin lisent gInkColor depuis toujours.
     *
     * Le vocabulaire est celui du noyau, hc_color_from_name — le même que
     * « set the textColor ». Deux tables de couleurs dans le même programme,
     * ce serait la garantie qu'un jour l'une saura dire « turquoise » et pas
     * l'autre.
     *
     * Une valeur incomprise ne change rien et se signale : peindre en noir
     * parce qu'on a mal orthographié « magenta » se remarque trop tard. */
    if (hcv_quelle_couleur(name)) {
        int alpha = 255;
        int rgb = hc_color_from_name_alpha(value, &alpha);
        if (rgb == HC_COLOR_INHERIT) {
            NSLog(@"set the %s : couleur incomprise « %s »", name, value);
            return;
        }
        /* Le fond reste opaque quoi qu'on demande : un fond à moitié
         * transparent n'est pas un fond, et l'admettre rendrait « Opaque »
         * et « Transparent » du menu Paint incompréhensibles le jour où on
         * les écrira. */
        BOOL estFond = (hcv_quelle_couleur(name) < 0);
        NSColor *c = [NSColor colorWithSRGBRed:((rgb >> 16) & 0xFF) / 255.0
                                         green:((rgb >>  8) & 0xFF) / 255.0
                                          blue:( rgb        & 0xFF) / 255.0
                                         alpha:estFond ? 1.0 : alpha / 255.0];
        if (estFond) gBackColor = c;
        else         gInkColor  = c;

        /* La palette d'outils montre les deux couleurs : sans ce rafraîchis-
         * sement, elle continuerait d'afficher les anciennes. */
        hcv_palette_maj(gToolPanel);
        [gView setNeedsDisplay:YES];
        return;
    }

    if (strcasecmp(name, "filled") == 0) {
        gShapeFilled = vrai ? YES : NO;
        hcv_palette_maj(gToolPanel);
        [gView setNeedsDisplay:YES];
        return;
    }
    /* LE MODE DE FOND, écrit exactement comme « filled » juste au-dessus.
     *
     * Les deux sont des cases VOISINES de la palette d'outils, et un seul des
     * deux se posait par script : « set the filled to true » marchait, « set
     * the transparent to true » disait « propriété inconnue ». Signalé à
     * l'usage, et c'est notre motif de toujours — une règle appliquée à un
     * endroit et pas à son voisin immédiat.
     *
     * Il gouverne aujourd'hui quatre choses : le fond des trames, celui du
     * pinceau, et ce que « retirer l'encre » veut dire pour le crayon et la
     * gomme. Un script qui ne pouvait pas le poser ne pouvait donc pas régler
     * la moitié du comportement des outils.
     *
     * PAS DE PROPRIÉTÉ HYPERTALK DE CE NOM : la référence connaît filled,
     * centered, grid, multiple, polySides, lineSize — pas transparent. Celle-ci
     * est à nous, comme l'est déjà le choix opaque/transparent sur le crayon.
     * Aucune collision avec « the style of button X », qui vaut parfois
     * « transparent » : l'une est une globale de dessin, l'autre une propriété
     * d'objet, et elles ne passent pas par le même chemin.
     *
     * hcv_palette_maj pour la même raison que filled : la palette porte la
     * case, et sans rafraîchissement elle montrerait l'ancien état. */
    if (strcasecmp(name, "transparent") == 0) {
        gTransparentBg = vrai ? YES : NO;
        hcv_palette_maj(gToolPanel);
        [gView setNeedsDisplay:YES];
        return;
    }
    if (strcasecmp(name, "grid") == 0) {
        gGrid = vrai ? YES : NO;
        return;
    }
    /* LE DESSIN CENTRÉ, une vraie propriété d'HyperTalk celle-là — à la
     * différence de « transparent », qui est à nous.
     *
     * Elle manquait parce que la touche Option faisait déjà le geste, et le
     * raisonnement s'arrêtait là. Il oubliait qu'une touche ne se lit pas
     * depuis un script : une pile qui fait « if not the centered then set the
     * centered to false » à chaque idle n'avait aucun moyen d'y arriver, et
     * tombait en erreur à chaque battement du gestionnaire.
     *
     * Pas de rafraîchissement de palette : aucune case ne la porte. Mais
     * setNeedsDisplay tout de même — si une forme est en cours de tracé,
     * l'aperçu bleu doit changer de centre à l'instant où la valeur change,
     * sans quoi il montrerait autre chose que ce qu'il grave. */
    if (strcasecmp(name, "centered") == 0) {
        gCentered = vrai ? YES : NO;
        [gView setNeedsDisplay:YES];
        return;
    }
    if (strcasecmp(name, "polySides") == 0) {
        /* Les bornes sont ici ET dans shape_sommets, et ce n'est pas un
         * doublon : celle-ci REFUSE une valeur qui n'a pas de sens, celle-là
         * protège le tableau de sommets contre tout ce qui arriverait par un
         * autre chemin. La première parle à l'utilisateur, la seconde au
         * programme. */
        int v = hc_coord(value, gPolySides);
        if (v < 3)  v = 3;
        if (v > 50) v = 50;
        gPolySides = v;
        [gView setNeedsDisplay:YES];
        return;
    }
    /* DRAW MULTIPLE, l'article du menu Options, et son écart : de 1 à 100
     * pixels, 1 par défaut, comme le dit la référence d'HyperTalk. Hors de
     * ces bornes, ramené dedans, comme polySides. */
    /* « the antialiasing », la coche du menu Options (gAntialias, HCglobals.h). */
    if (strcasecmp(name, "antialiasing") == 0) {
        gAntialias = vrai ? YES : NO;
        return;
    }
    /* « the polySmooth », la coche Smooth Polygon (gPolySouple). */
    if (strcasecmp(name, "polySmooth") == 0) {
        gPolySouple = vrai ? YES : NO;
        return;
    }
    if (strcasecmp(name, "multiple") == 0) {
        gDrawMultiple = vrai ? YES : NO;
        return;
    }
    if (strcasecmp(name, "multiSpace") == 0) {
        int v = hc_coord(value, gMultiSpace);
        if (v < 1)   v = 1;
        if (v > 100) v = 100;
        gMultiSpace = v;
        return;
    }
    if (strcasecmp(name, "lineSize") == 0) {
        int v = hc_coord(value, gLineWidth);
        if (v < 1) v = 1;
        if (v > 8) v = 8;
        gLineWidth = v;
        hcv_palette_maj(gWidthPanel);
        [gView setNeedsDisplay:YES];
        return;
    }
    if (strcasecmp(name, "pattern") == 0) {
        int v = hc_coord(value, gPattern + 1);
        if (v < 1) v = 1;
        if (v > NUM_PATTERNS) v = NUM_PATTERNS;
        gPattern = v - 1;
        hcv_palette_maj(gPatternPanel);
        [gView setNeedsDisplay:YES];
        return;
    }
    if (strcasecmp(name, "brush") == 0) {
        int v = hc_coord(value, gBrush + 1);
        if (v < 1) v = 1;
        if (v > NUM_BRUSHES) v = NUM_BRUSHES;
        gBrush = v - 1;
        /* Même raison qu'au clic dans la palette des brosses : le curseur du
         * pinceau porte la forme de la brosse, il est périmé dès qu'elle
         * change. « set the brush to 10 » doit changer ce qu'on a sous la
         * souris, pas seulement ce qui sortira du trait. */
        hcv_curseur_pinceau_perime();
        hcv_curseur_maj();
        hcv_palette_maj(gBrushPanel);
        [gView setNeedsDisplay:YES];
        return;
    }
    if (strcasecmp(name, "textFont") == 0) {
        NSString *nom = hcv_texte(value);
        NSFont *f = [NSFont fontWithName:nom size:gTextSize];
        if (f) gTextFont = f;
        return;
    }
    if (strcasecmp(name, "textSize") == 0) {
        int v = hc_coord(value, gTextSize);
        if (v < 4)  v = 4;
        if (v > 96) v = 96;
        gTextSize = v;
        NSFont *f = [NSFont fontWithName:[text_font() fontName] size:v];
        gTextFont = f ? f : [NSFont systemFontOfSize:v];
        return;
    }
    if (strcasecmp(name, "textHeight") == 0) {
        int v = hc_entier(value, 1, HC_TEXTE_MAX, 0);
        if (v > 0) gTextHeight = v;
        return;
    }
    if (strcasecmp(name, "textStyle") == 0) {
        gTextStyleName = hcv_texte(value);
        return;
    }
    if (strcasecmp(name, "textAlign") == 0) {
        gTextAlign = hcv_texte(value);
        return;
    }
    if (strcasecmp(name, "cursor") == 0) {
        /* On retient le curseur RÉELLEMENT POSÉ, pas le mot demandé : « set
         * the cursor to zorglub » donne la flèche, et « the cursor » doit
         * alors rendre « arrow ». Rendre « zorglub » décrirait un état qui
         * n'existe pas.
         *
         * LE VOCABULAIRE ÉTAIT INCOMPLET. HyperCard connaît arrow, busy,
         * cross, hand, iBeam, none, plus et watch ; il en manquait trois, et
         * « set the cursor to cross » — la forme la plus courante dans les
         * piles d'époque, juste avant un tracé — donnait la flèche.
         *
         * Le drapeau gCursorScripte dit aux zones de curseur de la vue de se
         * taire : sans lui, le premier mouvement de souris au-dessus de la
         * carte reposerait le curseur de l'outil, et la demande du script
         * n'aurait vécu qu'un instant. */
        if (strcasecmp(value, "none") == 0) {
            if (!gCursorHidden) { [NSCursor hide]; gCursorHidden = YES; }
            gCursorNom = @"none";
            gCursorScripte = YES;
            gCursorScripteObj = nil;      /* caché : rien à poser */
        } else {
            if (gCursorHidden) { [NSCursor unhide]; gCursorHidden = NO; }
            gCursorScripte = YES;
            if (strcasecmp(value, "watch") == 0 || strcasecmp(value, "busy") == 0) {
                /* PAS operationNotAllowedCursor : c'est le 🚫 d'interdiction.
                 * Le script disait « je travaille », l'utilisateur lisait
                 * « c'est interdit » — deux messages opposés.
                 *
                 * macOS n'expose ni montre ni sablier public : ses curseurs
                 * d'attente sont privés. La flèche, posée ici en attendant, ne
                 * mentait sur rien mais ne disait rien non plus. On dessine
                 * donc la montre, comme le Macintosh d'origine. */
                gCursorScripteObj = hcv_curseur_montre();
                [gCursorScripteObj set];
                gCursorNom = @"watch";
            } else if (strcasecmp(value, "ibeam") == 0) {
                gCursorScripteObj = [NSCursor IBeamCursor];
                [gCursorScripteObj set];
                gCursorNom = @"ibeam";
            } else if (strcasecmp(value, "cross") == 0 ||
                       strcasecmp(value, "plus")  == 0) {
                /* HyperCard distingue la croix fine (plus) de la grande
                 * croix (cross). macOS n'a qu'un réticule, et inventer une
                 * différence que le système ne rend pas tromperait plus
                 * qu'elle n'aiderait : on rend donc le mot demandé. */
                gCursorScripteObj = [NSCursor crosshairCursor];
                [gCursorScripteObj set];
                gCursorNom = (strcasecmp(value, "plus") == 0) ? @"plus" : @"cross";
            } else if (strcasecmp(value, "hand")   == 0 ||
                       strcasecmp(value, "browse") == 0) {
                /* « browse » N'EST PAS UN NOM DE CURSEUR D'HYPERCARD : c'est
                 * un nom d'OUTIL. Le curseur, lui, s'appelle « hand », et
                 * c'est le même objet. On accepte les deux mots — celui qu'on
                 * a sous la main quand on écrit un script de navigation est
                 * rarement le bon — et « the cursor » rend « hand », le nom du
                 * curseur RÉELLEMENT posé.
                 *
                 * C'est l'inverse de cross/plus, quelques lignes plus haut, et
                 * la différence se raisonne : là, HyperCard a DEUX curseurs
                 * distincts que macOS confond, et rendre le mot demandé garde
                 * l'intention du script. Ici il n'y en a qu'un, avec un nom,
                 * et l'inventer en second n'apporterait rien.
                 *
                 * Il passe par hcv_curseur_outil plutôt que par
                 * pointingHandCursor en dur : le curseur de l'outil browse et
                 * celui de « set the cursor to browse » sont la même chose, et
                 * doivent le rester si l'un des deux change un jour. */
                gCursorScripteObj = hcv_curseur_outil(TOOL_BROWSE);
                [gCursorScripteObj set];
                gCursorNom = @"hand";
            } else {
                [[NSCursor arrowCursor] set];
                gCursorNom = @"arrow";
                /* Un mot inconnu n'est pas une demande : on rend la flèche ET
                 * la main aux zones de curseur, sinon « set the cursor to
                 * zorglub » gèlerait le pointeur sur la flèche pour de bon. */
                gCursorScripte = NO;
                gCursorScripteObj = nil;
            }
        }
        hcv_curseur_maj();
        return;
    }

    /* editBkgnd : le pendant scriptable de ⌘B. HyperCard l'avait, et une pile
     * qui pose ses objets de fond en s'ouvrant en a besoin. Le passage par
     * gEditBackground est le même que celui de l'article de menu — un seul
     * chemin pour entrer dans le fond, quelle qu'en soit la demande. */
    if (strcasecmp(name, "editBkgnd") == 0) {
        BOOL v = (strcasecmp(value, "true") == 0 || strcmp(value, "1") == 0);
        if (v != gEditBackground) {
            gEditBackground = v;
            gSelected = NULL;
            [gView endFieldEdit];
            [gView setNeedsDisplay:YES];
        }
        return;
    }
}

void hc_restore_cursor(void) {
    if (gCursorHidden) { [NSCursor unhide]; gCursorHidden = NO; }
}

/* ═══ play : UNE SORTIE AUDIO TENUE OUVERTE ═════════════════════════════════
 *
 * Rapporté le 9 octobre par l'utilisatrice, DANS HC (l'application) : la
 * balle du casse-briques « s'arrête un instant » sur la raquette et sur
 * chaque brique. Les deux « play » mis en commentaire, l'arrêt disparaît —
 * mesuré par elle, côte à côte. Le rebond sur la raquette ne fait presque
 * rien d'autre que « play "cling" » : c'était bien le son.
 *
 * Chaque « play » copiait un NSSound et le jouait : un lecteur NEUF à chaque
 * coup, monté sur le fil principal — celui qui fait tourner le script.
 * HyperCard, lui, rend la main tout de suite. Trois essais, le même jour,
 * chacun rejoué DANS HC par l'utilisatrice :
 *
 *   1. des lecteurs AVAudioPlayer gardés et réutilisés, sur le fil
 *      principal — « ça se fixe encore » : relancer un lecteur qui a fini
 *      coûte encore, sans doute parce qu'il a rendu la sortie audio en
 *      arrivant au bout (non mesuré) ;
 *   2. les mêmes, sur une file à part — « la balle ne s'arrête plus, le son
 *      est un peu désynchronisé » : le coût avait changé de fil, et le son
 *      partait en retard d'autant ;
 *   3. ceci, demandé par elle : la sortie n'est plus rendue entre deux sons
 *      — « la balle rebondit sans s'arrêter et le son est bien
 *      synchronisé ».
 *
 * Un AVAudioEngine tourne, et des voix — des AVAudioPlayerNode — y restent
 * branchées et lancées, à jouer du silence. Chaque son est lu UNE fois dans
 * un tampon en mémoire ; un « play » ne fait plus que poser ce tampon sur
 * une voix, qui le joue aussitôt. Rien n'est plus préparé ni repris au
 * moment du coup.
 *
 * LA FILE À PART RESTE : le fil du script n'attend toujours rien de l'audio.
 * Tout ce qui touche au moteur, aux voix et aux tampons passe par gFileSons,
 * et par elle seule ; « play » n'y dépose qu'une demande. La file garde
 * l'ordre des sons.
 *
 * LES VOIX : HCV_VOIX par format de fichier (fréquence et nombre de canaux —
 * une voix ne joue que le format avec lequel elle est branchée), prises à
 * tour de rôle. Les sons se superposent donc, comme avant ; quand toutes les
 * voix d'un format jouent, la plus ancienne est coupée par le nouveau son.
 * NON MESURÉ : ce que fait HyperCard d'un « play » SANS notes donné pendant
 * qu'un son joue encore. Deux MÉLODIES, elles, se mettent en file : mesuré,
 * voir gFinNotes.
 *
 * UN SON LONG — plus de HCV_TAMPON_MAX secondes — n'est pas chargé en
 * mémoire : il est lu depuis son fichier, ouvert à chaque « play ».
 *
 * « EN PERMANENCE », SAUF AU REPOS. Une sortie audio ouverte peut empêcher
 * le Mac de se mettre en veille (non mesuré : c'est ce que fait une sortie
 * qui joue). Le moteur se met donc en pause après HCV_SILENCE secondes sans
 * aucun son ; le « play » suivant le relance, sur la file — le script n'en
 * voit rien, seul ce son-là part un peu plus tard. Une partie qui fait
 * du bruit toutes les quelques secondes ne le rencontre jamais. */
#define HCV_VOIX         8
#define HCV_SILENCE     20.0
#define HCV_TAMPON_MAX  30.0

/* Tout ceci ne se touche QUE depuis gFileSons. */
static dispatch_queue_t gFileSons = nil;
static AVAudioEngine *gMoteur = nil;
static NSMutableDictionary<NSString *, NSString *> *gCheminsSons = nil;
static NSMutableDictionary<NSString *, id> *gSons = nil;   /* tampon, ou URL d'un son long */
static NSMutableDictionary<NSString *, NSMutableArray<AVAudioPlayerNode *> *> *gVoix = nil;
static NSMutableDictionary<NSString *, NSNumber *> *gVoixSuivante = nil;
static CFTimeInterval gSilenceDes = 0;      /* quand le dernier son lancé finit */
static BOOL gVeillePrevue = NO;

/* « the sound » : LE NOM DU SON QUI JOUE, « done » quand rien ne joue.
 *
 * Le noyau le demandait (host_global("sound"), hc_core.c), et personne ne
 * répondait : « the sound » valait toujours « done », si bien que « wait
 * until the sound is "done" » n'attendait rien. Une porte annoncée dans un
 * commentaire et jamais percée. MESURÉ DANS HYPERCARD 2.4.1 (Basilisk II) le
 * 12 octobre : pendant une mélodie de clavecin, « the sound » répond
 * « harpsichord ».
 *
 * Le script et la file des sons s'en partagent l'état, d'où le verrou. Chaque
 * « play » prend un numéro ; « play stop » retient le dernier numéro donné, et
 * tout son de numéro inférieur ou égal est coupé — joué ou encore en file.
 * Un son joue tant que sa demande n'est pas servie, puis jusqu'à sa fin
 * calculée. Un son INTROUVABLE ne joue pas : servi, il ne pose aucune fin.
 *
 * HC NE JOUE PAS LES NOTES (v3_cmd_play) : « play "harpsichord" "c d e f" »
 * joue l'échantillon une fois, et « the sound » ne dure que lui — HyperCard,
 * lui, le garde jusqu'à la dernière note. */
static os_unfair_lock gSonVerrou = OS_UNFAIR_LOCK_INIT;
static char gSonNom[256];
static unsigned long gSonDemandes = 0;      /* le numéro du dernier « play » */
static unsigned long gSonServis   = 0;      /* le dernier que la file a servi */
static unsigned long gSonCoupeA   = 0;      /* « play stop » : tout ce qui précède */
static CFTimeInterval gSonFin     = 0;      /* fin du dernier son posé */

/* Le fichier d'un son, cherché comme avant : le bundle, puis les dossiers
 * de sons de l'utilisateur et du système, sans égard à la casse — « Basso »
 * est /System/Library/Sounds/Basso.aiff. Retenu une fois trouvé : la
 * recherche lit des dossiers entiers. */
static NSString *hcv_chemin_son(NSString *n)
{
    /* LES SONS D'UNE PILE, RANGÉS EN FICHIERS À CÔTÉ D'ELLE — décidé par
     * l'utilisatrice le 2 décembre. HyperCard prenait les sons dans les
     * ressources « snd » de la pile ; HC ne les lit pas, et ne les lira pas
     * (« on ne peut pas se permettre de gonfler les stacks »). Le repli :
     * un fichier « boing.aiff », « Carmen.wav »… à côté de la pile ouverte
     * ou dans le dossier de travail, ou dans leur sous-dossier « sounds »,
     * et « play "Carmen" » le trouve. AVANT
     * les sons de HC et du système, comme les ressources d'une pile
     * passaient avant celles d'HyperCard. Venu d'un utilisateur de
     * TinkerDifferent, dont le catalogue de disques jouait des extraits.
     *
     * Des chemins exacts, pas une lecture du dossier : « play » sonne dans
     * des boucles de jeu, et un dossier de travail peut tenir des centaines
     * de piles. Pas de mémoire non plus : la pile ouverte change.
     *
     * MESURÉ DANS HC (l'application) par l'utilisatrice le 2 décembre :
     * « play "pluie" », le fichier dans le sous-dossier « sounds » du
     * dossier de travail, joue ; HC reste à la main pendant ce temps, et
     * « play stop » le coupe. */
    NSFileManager *fmp = [NSFileManager defaultManager];
    NSMutableArray<NSString *> *ou = [NSMutableArray array];
    for (NSString *d in hc_dossiers_des_piles()) {
        [ou addObject:d];
        /* Et son sous-dossier « sounds », pour ranger les sons à part —
         * l'idée de l'utilisatrice, le même jour. */
        [ou addObject:[d stringByAppendingPathComponent:@"sounds"]];
    }
    for (NSString *d in ou)
        for (NSString *e in @[@"aiff", @"aif", @"wav", @"mp3", @"m4a", @"caf"]) {
            NSString *p = [d stringByAppendingPathComponent:
                              [n stringByAppendingPathExtension:e]];
            if ([fmp isReadableFileAtPath:p]) return p;
        }

    NSString *cle = [n lowercaseString];
    NSString *connu = gCheminsSons[cle];
    if (connu) return connu;

    NSString *trouve = nil;
    for (NSString *e in @[@"aiff", @"aif", @"wav"]) {
        trouve = [[NSBundle mainBundle] pathForResource:n ofType:e];
        if (trouve) break;
    }
    if (!trouve) {
        NSFileManager *fm = [NSFileManager defaultManager];
        NSString *ressources = [[NSBundle mainBundle] resourcePath];
        NSArray *dirs = @[ressources ? ressources : @"",
                          [NSHomeDirectory() stringByAppendingPathComponent:@"Library/Sounds"],
                          @"/Library/Sounds",
                          @"/System/Library/Sounds"];
        for (NSString *d in dirs) {
            if (![d length]) continue;
            for (NSString *f in [fm contentsOfDirectoryAtPath:d error:NULL]) {
                if ([[f stringByDeletingPathExtension] caseInsensitiveCompare:n] != NSOrderedSame)
                    continue;
                trouve = [d stringByAppendingPathComponent:f];
                break;
            }
            if (trouve) break;
        }
    }
    if (!trouve) return nil;
    if (!gCheminsSons) gCheminsSons = [NSMutableDictionary dictionary];
    gCheminsSons[cle] = trouve;
    return trouve;
}

/* Le moteur, démarré — ou redémarré : il s'arrête de lui-même quand la
 * sortie change (un casque branché), et se met en pause au repos. Une voix
 * ne se lance que sur un moteur qui tourne : AVFoundation lève une exception
 * sinon. Les voix sont donc relancées ici, à chaque redémarrage.
 *
 * NON ESSAYÉ : le changement de sortie. Lu dans la documentation d'Apple —
 * le moteur s'arrête, garde ses branchements, et repart au son suivant. */
static BOOL hcv_moteur_pret(void)
{
    if (!gMoteur) {
        gMoteur = [[AVAudioEngine alloc] init];
        (void)[gMoteur mainMixerNode];       /* branche le mélangeur à la sortie */
    }
    if ([gMoteur isRunning]) return YES;
    if (![gMoteur startAndReturnError:NULL]) return NO;
    for (NSArray<AVAudioPlayerNode *> *l in [gVoix allValues])
        for (AVAudioPlayerNode *v in l) {
            [v stop];
            [v play];
        }
    return YES;
}

/* Une voix pour ce format, à tour de rôle. Les HCV_VOIX d'un format sont
 * branchées et lancées toutes ensemble, au premier son de ce format. */
static AVAudioPlayerNode *hcv_voix_pour(AVAudioFormat *f)
{
    NSString *cle = [NSString stringWithFormat:@"%.0f/%u",
                        [f sampleRate], (unsigned)[f channelCount]];
    if (!gVoix) {
        gVoix = [NSMutableDictionary dictionary];
        gVoixSuivante = [NSMutableDictionary dictionary];
    }
    NSMutableArray<AVAudioPlayerNode *> *l = gVoix[cle];
    if (!l) {
        l = [NSMutableArray array];
        for (int i = 0; i < HCV_VOIX; i++) {
            AVAudioPlayerNode *v = [[AVAudioPlayerNode alloc] init];
            [gMoteur attachNode:v];
            [gMoteur connect:v to:[gMoteur mainMixerNode] format:f];
            [v play];
            [l addObject:v];
        }
        gVoix[cle] = l;
    }
    NSUInteger k = [gVoixSuivante[cle] unsignedIntegerValue] % [l count];
    gVoixSuivante[cle] = @((k + 1) % [l count]);
    return l[k];
}

/* Le son d'un nom : son tampon, lu une fois, ou l'URL d'un son long. */
/* Le son d'un FICHIER, lu une fois puis retenu sous son chemin.
 *
 * Retenu sous son NOM, comme avant le 4 décembre, le premier « boing »
 * trouvé servait ensuite à toutes les piles : le boing.aiff d'une pile
 * n'était plus cherché dès que celui de HC avait joué, et la « pluie » d'une
 * pile jouait dans une autre. Relevé par un audit extérieur (Antigravity),
 * vérifié à la lecture. Le chemin, lui, se cherche sur le fil principal
 * (hcv_demande_son) : hcv_chemin_son lit les dossiers des piles, que le fil
 * principal change, et ne doit pas tourner sur la file des sons. */
static id hcv_son(NSString *chemin)
{
    if (!chemin) return nil;
    NSString *cle = chemin;
    id connu = gSons[cle];
    if (connu) return connu;
    NSURL *url = [NSURL fileURLWithPath:chemin];
    AVAudioFile *f = [[AVAudioFile alloc] initForReading:url error:NULL];
    if (!f) return nil;
    AVAudioFramePosition trames = [f length];
    double frequence = [[f processingFormat] sampleRate];
    if (trames <= 0 || frequence <= 0) return nil;

    id son = url;
    if ((double)trames / frequence <= HCV_TAMPON_MAX) {
        AVAudioPCMBuffer *b = [[AVAudioPCMBuffer alloc]
            initWithPCMFormat:[f processingFormat] frameCapacity:(AVAudioFrameCount)trames];
        if (!b || ![f readIntoBuffer:b error:NULL]) return nil;
        son = b;
    }
    if (!gSons) gSons = [NSMutableDictionary dictionary];
    gSons[cle] = son;
    return son;
}

/* La pause au repos : vérifiée quand le silence devrait être assez long,
 * et remise à plus tard si un son est venu entre-temps. Une seule à la
 * fois en attente. */
static void hcv_veille_dans(double secondes)
{
    if (gVeillePrevue) return;
    gVeillePrevue = YES;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(secondes * NSEC_PER_SEC)),
                   gFileSons, ^{
        gVeillePrevue = NO;
        double reste = gSilenceDes + HCV_SILENCE - CACurrentMediaTime();
        if (reste > 0.05) { hcv_veille_dans(reste); return; }
        if ([gMoteur isRunning]) [gMoteur pause];
    });
}

/* Jusqu'à quand sonne le dernier son posé sur une voix : voir
 * cocoa_stop_sound. */
static CFTimeInterval gVoixFin = 0;

/* Sur gFileSons : un tampon posé sur une voix, qui le joue aussitôt. Rend
 * sa durée. */
static double hcv_pose_tampon(AVAudioPCMBuffer *b)
{
    if (!hcv_moteur_pret()) return 0;    /* pas de sortie audio : rien à jouer */
    AVAudioPlayerNode *v = hcv_voix_pour([b format]);
    [v scheduleBuffer:b atTime:nil options:AVAudioPlayerNodeBufferInterrupts
        completionHandler:nil];
    if (![v isPlaying]) [v play];
    double duree = (double)[b frameLength] / [[b format] sampleRate];
    double fin = CACurrentMediaTime() + duree;
    if (fin > gVoixFin) gVoixFin = fin;
    if (fin > gSilenceDes) gSilenceDes = fin;
    hcv_veille_dans(gSilenceDes + HCV_SILENCE - CACurrentMediaTime());
    return duree;
}

/* Sur gFileSons seulement : le vrai travail d'un « play ». Rend la durée du
 * son posé, 0 s'il n'a pas joué. */
static double hcv_joue_son(NSString *chemin)
{
    id son = hcv_son(chemin);
    if (!son) {
        /* Le bip est d'AppKit : il retourne au fil principal, qui le sert
         * au prochain tour de boucle — pendant un script aussi, cocoa_idle
         * en fait un à chaque image. */
        dispatch_async(dispatch_get_main_queue(), ^{ NSBeep(); });
        return 0;
    }
    if ([son isKindOfClass:[AVAudioPCMBuffer class]])
        return hcv_pose_tampon(son);
    if (!hcv_moteur_pret()) return 0;    /* pas de sortie audio : rien à jouer */

    /* Un son long : lu depuis son fichier. */
    AVAudioFile *f = [[AVAudioFile alloc] initForReading:son error:NULL];
    if (!f) return 0;
    AVAudioPlayerNode *v = hcv_voix_pour([f processingFormat]);
    [v stop];
    [v scheduleFile:f atTime:nil completionHandler:nil];
    [v play];
    double duree = (double)[f length] / [[f processingFormat] sampleRate];

    double fin = CACurrentMediaTime() + duree;
    if (fin > gVoixFin) gVoixFin = fin;
    if (fin > gSilenceDes) gSilenceDes = fin;
    hcv_veille_dans(gSilenceDes + HCV_SILENCE - CACurrentMediaTime());
    return duree;
}

/* LA MÉLODIE : « play "boing" tempo 120 "c4q e g" ». Le noyau a lu les notes
 * (hc_notes.c) ; on relit ici l'échantillon du son à la hauteur de chacune,
 * canal par canal, dans un tampon neuf, joué comme un son — « play stop » et
 * « the sound » le prennent donc comme les autres. L'échantillon est tenu
 * pour un do4 (hc_notes.h).
 *
 * Un son LONG, lu depuis son fichier (HCV_TAMPON_MAX), n'a pas de tampon à
 * relire : il joue une fois, comme avant. Une mélodie de plus de
 * HCV_MELODIE_MAX secondes est coupée là — une borne de mémoire. */
#define HCV_MELODIE_MAX 120.0

/* LES MÉLODIES SE METTENT EN FILE. MESURÉ DANS HYPERCARD (Basilisk II) par
 * l'utilisatrice le 18 décembre : deux « play » à notes de quatre noires, à
 * tempo 120, puis « wait until the sound is "done" » : 253 ticks — à la
 * suite (superposés : 124). HC les posait l'un sur l'autre : un riff de
 * bongo écrit coup par coup, un « play » par frappe, partait d'un bloc.
 * Chaque mélodie part donc à la fin de la précédente : gFinNotes. « play
 * stop » vide la file en changeant de génération, et les départs prévus
 * d'avant se taisent. Les sons SANS notes partent toujours aussitôt (non
 * mesuré, et les jeux comptent sur un son immédiat). Comme HC-Web,
 * web_joue_pcm. docs/mesures/notes.txt. Tout ceci ne se touche que depuis
 * gFileSons. */
static CFTimeInterval gFinNotes = 0;
static unsigned long gGenerationNotes = 0;

static double hcv_joue_notes(NSString *chemin, NSData *donnees)
{
    id son = hcv_son(chemin);
    if (![son isKindOfClass:[AVAudioPCMBuffer class]])
        return hcv_joue_son(chemin);              /* introuvable (bip) ou long */
    AVAudioPCMBuffer *b = son;
    const HcNote *notes = [donnees bytes];
    int k = (int)([donnees length] / sizeof(HcNote));
    double fe = [[b format] sampleRate];
    double duree = hc_notes_duree(notes, k);
    if (duree > HCV_MELODIE_MAX) duree = HCV_MELODIE_MAX;
    AVAudioFrameCount trames = (AVAudioFrameCount)(duree * fe + 0.5);
    if (trames == 0 || ![b floatChannelData]) return 0;
    AVAudioPCMBuffer *m = [[AVAudioPCMBuffer alloc] initWithPCMFormat:[b format]
                                                        frameCapacity:trames];
    if (!m || ![m floatChannelData]) return 0;
    for (AVAudioChannelCount c = 0; c < [[b format] channelCount]; c++)
        hc_notes_rends([b floatChannelData][c], (long)[b frameLength], fe,
                       notes, k, [m floatChannelData][c], (long)trames);
    [m setFrameLength:trames];
    CFTimeInterval maintenant = CACurrentMediaTime();
    CFTimeInterval depart = MAX(maintenant, gFinNotes);
    double longueur = (double)trames / fe;
    gFinNotes = depart + longueur;
    if (depart - maintenant < 0.002) return hcv_pose_tampon(m);
    /* Derrière une mélodie qui joue : posée à son tour. La durée rendue
     * compte l'attente, pour que « the sound » tienne jusqu'au bout. */
    unsigned long generation = gGenerationNotes;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW,
                                 (int64_t)((depart - maintenant) * NSEC_PER_SEC)),
                   gFileSons, ^{
        if (generation == gGenerationNotes) (void)hcv_pose_tampon(m);
    });
    return (depart - maintenant) + longueur;
}

/* Sur gFileSons : la demande numéro j — un son, ou une mélodie si `notes`
 * en porte. Coupée avant d'être servie, elle ne joue pas ; servie, elle dit à
 * « the sound » quand elle finit — sauf si « play stop » est passé pendant
 * qu'on la posait : la coupure, derrière elle dans la file, va la faire
 * taire. */
static void hcv_sert_son(NSString *chemin, NSData *notes, unsigned long j)
{
    os_unfair_lock_lock(&gSonVerrou);
    BOOL coupee = (j <= gSonCoupeA);
    os_unfair_lock_unlock(&gSonVerrou);

    double duree = coupee ? 0 : notes ? hcv_joue_notes(chemin, notes) : hcv_joue_son(chemin);
    CFTimeInterval fin = CACurrentMediaTime() + duree;

    os_unfair_lock_lock(&gSonVerrou);
    gSonServis = j;
    if (duree > 0 && j > gSonCoupeA && fin > gSonFin) gSonFin = fin;
    os_unfair_lock_unlock(&gSonVerrou);
}

/* La demande part sur la file, et le script repart. */
static void hcv_demande_son(const char *name, NSData *notes) {
    NSString *n = hcv_texte(name ? name : "");
    if (!gFileSons)
        gFileSons = dispatch_queue_create("fr.labynet.hc.sons", DISPATCH_QUEUE_SERIAL);
    os_unfair_lock_lock(&gSonVerrou);
    unsigned long j = ++gSonDemandes;
    snprintf(gSonNom, sizeof gSonNom, "%s", name ? name : "");
    os_unfair_lock_unlock(&gSonVerrou);
    /* Le chemin se cherche ICI, sur le fil principal : voir hcv_son. nil
     * (introuvable) fera biper la file. */
    NSString *chemin = hcv_chemin_son(n);
    dispatch_async(gFileSons, ^{
        @autoreleasepool { hcv_sert_son(chemin, notes, j); }
    });
}

/* Les crochets de l'hôte. Les notes n'appartiennent qu'à l'appel : on les
 * recopie avant de partir sur la file. */
static void cocoa_play(const char *name) { hcv_demande_son(name, nil); }

/* ═══ LE PLAYER : UN FILM INCRUSTÉ DANS LA CARTE ═══════════════════════════
 *
 * La neuvième pièce de HC, décidée par l'utilisatrice le 14 décembre
 * (CLAUDE.md, docs/mesures/quicktime.txt), faite dans HC-Web le 16 puis ici
 * le même jour, à sa demande : un bouton de style « player » montre un film
 * dans son rectangle, avec les mots de LiveCode (the filename, the
 * showController, the looping, start / stop player, the currentTime).
 *
 * Le noyau ne sait que l'objet ; ici, une AVPlayerView par player de la
 * carte affichée, posée par-dessus la vue de la carte. Elle passe DEVANT
 * les boutons et les champs que HC dessine lui-même : une vue ne peut pas
 * se glisser entre deux dessins. Elle ne prend les clics qu'à l'outil
 * Browse ; aux autres, ils passent à la carte, qui choisit et édite le
 * player comme un bouton (le même défaut, rapporté dans HC-Web le 16).
 *
 * Le film se cherche comme les sons (hcv_chemin_son) : un chemin absolu, ou
 * dans le dossier « videos » à côté des piles ouvertes et du dossier de
 * travail, sous-dossier nommé explicitement (« westerns/Rio Bravo.mp4 »,
 * décidé par elle le 14), puis à côté des piles elles-mêmes.
 *
 * COMPILÉ PAR LA CI ; NON EXÉCUTÉ ici (Linux). À jouer DANS HC (l'application). */
@interface HCLecteurVue : AVPlayerView
@property (nonatomic) BOOL boucle;
@property (nonatomic, copy) NSString *chemin;
@property (nonatomic) NSUInteger empreinteMasque;   /* le pochoir posé, voir hcv_lecteur_masque */
@end
@implementation HCLecteurVue
- (NSView *)hitTest:(NSPoint)p {
    if (gTool != TOOL_BROWSE) return nil;    /* les clics vont à la carte */
    return [super hitTest:p];
}
- (void)finDuFilm:(NSNotification *)n {
    (void)n;
    if (!self.boucle || !self.player) return;
    [self.player seekToTime:kCMTimeZero];
    [self.player play];
}
- (void)dealloc { [[NSNotificationCenter defaultCenter] removeObserver:self]; }
@end

/* Les vues des players, par adresse d'objet. */
static NSMutableDictionary<NSValue *, HCLecteurVue *> *gLecteurs;
/* LES DÉPARTS EN ATTENTE : « start player » dans un openCard arrive AVANT
 * la vue du lecteur, qui ne naît qu'au dessin de la carte (la
 * synchronisation, après drawRect). La demande se perdait, et le film
 * restait arrêté — la pile de la pluie dans la flaque, rapporté par
 * l'utilisatrice le 17 décembre, DANS HC (l'application). Elle attend
 * maintenant la vue ; stop l'annule. Le même correctif que HC-Web
 * (index.html, departsEnAttente). */
static NSMutableSet<NSValue *> *gDepartsEnAttente;

static NSString *hcv_chemin_video(NSString *f)
{
    if (![f length]) return nil;
    NSFileManager *fm = [NSFileManager defaultManager];
    if ([f isAbsolutePath]) return [fm isReadableFileAtPath:f] ? f : nil;
    for (NSString *d in hc_dossiers_des_piles()) {
        NSString *p = [[d stringByAppendingPathComponent:@"videos"] stringByAppendingPathComponent:f];
        if ([fm isReadableFileAtPath:p]) return p;
    }
    for (NSString *d in hc_dossiers_des_piles()) {
        NSString *p = [d stringByAppendingPathComponent:f];
        if ([fm isReadableFileAtPath:p]) return p;
    }
    return nil;
}

static void hcv_lecteur_oublie(Object *o)
{
    if (o) [gDepartsEnAttente removeObject:[NSValue valueWithPointer:o]];
    if (!gLecteurs || !o) return;
    NSValue *cle = [NSValue valueWithPointer:o];
    HCLecteurVue *v = gLecteurs[cle];
    if (!v) return;
    [v.player pause];
    [v removeFromSuperview];
    [gLecteurs removeObjectForKey:cle];
}


/* LE POCHOIR D'UN PLAYER — pour qu'il se range dans l'empilement d'HyperCard
 * comme dans HC-Web, alors que sa vue est posée PAR-DESSUS la carte.
 * Demandé par l'utilisatrice le 16 décembre : dans HC-Web, un player du FOND
 * se voyait à travers un TROU découpé dans le dessin de la carte ; ici, la
 * vue passait devant tout.
 *
 * Le pochoir cache la vidéo là où quelque chose est dessiné APRÈS le player
 * dans l'ordre d'HyperCard (fond, objets du fond, dessin de la carte, objets
 * de la carte) :
 *   · pour un player du fond : le dessin de la carte (ses pixels non
 *     transparents — un trou laisse voir le film), les objets de la carte,
 *     et les objets du fond venus après lui ;
 *   · pour un player de la carte : les objets de la carte venus après lui.
 * Un objet invisible ou de style « transparent » ne cache rien.
 * Le pochoir ne se repose que s'il a changé (son empreinte), et pas à chaque
 * image du film : il ne dépend que du dessin et des objets.
 *
 * COMPILÉ PAR LA CI, NON EXÉCUTÉ ici. L'orientation de l'image dans la
 * couche (la première ligne en haut) est supposée, non mesurée. */
static BOOL hcv_cache_le_film(Object *p)
{
    if (!p || !p->visible) return NO;
    return !(p->style && strcasecmp(p->style, "transparent") == 0);
}

static void hcv_lecteur_masque(HCLecteurVue *v, NSView *vue, Object *card, Object *o)
{
    int w = o->w, h = o->h;
    if (w <= 0 || h <= 0) return;
    BOOL du_fond = (o->owner == card->bg);
    BOOL carte_vue = couche_carte_visible();

    NSMutableData *alpha = [NSMutableData dataWithLength:(NSUInteger)w * (NSUInteger)h];
    unsigned char *a = [alpha mutableBytes];
    memset(a, 255, (size_t)w * (size_t)h);
    BOOL cache = NO;

    /* les objets d'une couche venus après `depuis` (ou tous si depuis < 0) */
    void (^objets)(Object *, int) = ^(Object *couche, int depuis) {
        for (int i = depuis + 1; couche && i < couche->nparts; i++) {
            Object *p = couche->parts[i];
            if (p == o || !hcv_cache_le_film(p)) continue;
            int x0 = MAX(p->x - o->x, 0), y0 = MAX(p->y - o->y, 0);
            int x1 = MIN(p->x + p->w - o->x, w), y1 = MIN(p->y + p->h - o->y, h);
            for (int y = y0; y < y1; y++) { memset(a + (size_t)y * w + x0, 0, (size_t)MAX(x1 - x0, 0)); }
        }
    };
    int rang = -1;
    for (int i = 0; i < o->owner->nparts; i++) if (o->owner->parts[i] == o) { rang = i; break; }

    if (du_fond) {
        objets(card->bg, rang);
        /* le dessin de la carte, s'il se voit */
        if (!gEditBackground && card->show_pict) {
            NSRect b = [vue bounds];
            NSBitmapImageRep *rep = paint_bitmap(card, (int)b.size.width, (int)b.size.height);
            unsigned char *px = [rep bitmapData];
            NSInteger bpr = [rep bytesPerRow], spp = [rep samplesPerPixel];
            NSInteger pw = [rep pixelsWide], ph = [rep pixelsHigh];
            NSInteger ia = ([rep bitmapFormat] & NSBitmapFormatAlphaFirst) ? 0 : spp - 1;
            if (px && [rep hasAlpha] && ![rep isPlanar] && [rep bitsPerSample] == 8) {
                for (int y = 0; y < h; y++) {
                    NSInteger sy = o->y + y;
                    if (sy < 0 || sy >= ph) continue;
                    for (int x = 0; x < w; x++) {
                        NSInteger sx = o->x + x;
                        if (sx < 0 || sx >= pw) continue;
                        if (px[sy * bpr + sx * spp + ia]) a[(size_t)y * w + x] = 0;
                    }
                }
            }
        }
        if (carte_vue) objets(card, -1);
    } else {
        objets(card, rang);
    }
    for (size_t k = 0; k < (size_t)w * (size_t)h; k++) if (!a[k]) { cache = YES; break; }

    /* L'EMPREINTE SUR TOUT LE POCHOIR. La première version prenait
     * [NSData hash], qui ne lit que les premiers octets : un coup de gomme
     * plus bas ne changeait rien, et le trou ne s'ouvrait pas (relevé DANS HC
     * par l'utilisatrice le 16 décembre). FNV-1a, sur chaque octet. */
    NSUInteger emp = 0;
    if (cache) {
        uint64_t f = 1469598103934665603ULL;
        for (size_t k = 0; k < (size_t)w * (size_t)h; k++) { f ^= a[k]; f *= 1099511628211ULL; }
        f ^= ((uint64_t)w << 32) ^ (uint64_t)h;
        emp = (NSUInteger)f;
    }
    if (cache && emp == 0) emp = 1;
    if (emp == v.empreinteMasque) return;
    v.empreinteMasque = emp;
    [v setWantsLayer:YES];
    if (!cache) { v.layer.mask = nil; return; }

    /* UNE IMAGE RVBA, et non « transparence seule » : la première version
     * demandait kCGImageAlphaOnly dans un espace GRIS, mélange que
     * CGImageCreate refuse — il rendait NULL, le pochoir tombait, et le film
     * restait devant la trame (relevé DANS HC par l'utilisatrice le 16
     * décembre). Ici, du noir dont seule l'opacité compte, prémultiplié. */
    NSMutableData *rvba = [NSMutableData dataWithLength:(NSUInteger)w * (NSUInteger)h * 4];
    unsigned char *q = [rvba mutableBytes];
    for (size_t k = 0; k < (size_t)w * (size_t)h; k++) q[k * 4 + 3] = a[k];
    CGColorSpaceRef rvb = CGColorSpaceCreateDeviceRGB();
    CGDataProviderRef fournisseur = CGDataProviderCreateWithCFData((__bridge CFDataRef)rvba);
    CGImageRef image = CGImageCreate((size_t)w, (size_t)h, 8, 32, (size_t)w * 4, rvb,
                                     (CGBitmapInfo)kCGImageAlphaPremultipliedLast, fournisseur,
                                     NULL, false, kCGRenderingIntentDefault);
    CGDataProviderRelease(fournisseur);
    CGColorSpaceRelease(rvb);
    if (!image) NSLog(@"[player] le pochoir n'a pas pu se faire (%d x %d)", w, h);
    if (!image) { v.layer.mask = nil; return; }
    CALayer *masque = [CALayer layer];
    masque.frame = v.layer.bounds;
    masque.contents = (__bridge id)image;
    masque.contentsGravity = kCAGravityResize;
    masque.magnificationFilter = kCAFilterNearest;
    CGImageRelease(image);
    v.layer.mask = masque;
}

/* Les players de la carte montrée par `vue`, et rien d'autre : une vue par
 * player visible, à sa place, avec son fichier, sa barre et sa boucle. Ceux
 * d'une autre carte de cette vue s'en vont (le film reprendra au début). */
static void hcv_lecteurs_synchronise(NSView *vue, Object *card)
{
    if (!gLecteurs) gLecteurs = [NSMutableDictionary dictionary];
    NSMutableSet<NSValue *> *vus = [NSMutableSet set];
    Object *couches[2] = { card ? card->bg : NULL, card };
    for (int k = 0; k < 2; k++) {
        Object *c = couches[k];
        for (int i = 0; c && i < c->nparts; i++) {
            Object *o = c->parts[i];
            if (!hc_est_player(o) || !o->visible) continue;
            NSValue *cle = [NSValue valueWithPointer:o];
            [vus addObject:cle];
            NSString *chemin = hcv_chemin_video(o->contents ? hcv_texte(o->contents) : @"");
            HCLecteurVue *v = gLecteurs[cle];
            if (v && !((chemin == nil && v.chemin == nil) || [chemin isEqualToString:v.chemin])) {
                hcv_lecteur_oublie(o); v = nil;
            }
            if (!v) {
                v = [[HCLecteurVue alloc] initWithFrame:NSMakeRect(o->x, o->y, o->w, o->h)];
                v.chemin = chemin;
                if (chemin) {
                    AVPlayer *pl = [AVPlayer playerWithURL:[NSURL fileURLWithPath:chemin]];
                    pl.actionAtItemEnd = AVPlayerActionAtItemEndPause;
                    v.player = pl;
                    [[NSNotificationCenter defaultCenter] addObserver:v selector:@selector(finDuFilm:)
                        name:AVPlayerItemDidPlayToEndTimeNotification object:pl.currentItem];
                }
                v.videoGravity = AVLayerVideoGravityResizeAspect;
                v.controlsStyle = o->player_sans_barre ? AVPlayerViewControlsStyleNone
                                                       : AVPlayerViewControlsStyleInline;
                gLecteurs[cle] = v;
                if ([gDepartsEnAttente containsObject:cle]) {
                    [gDepartsEnAttente removeObject:cle];
                    [v.player play];
                }
            }
            /* RIEN NE SE REPOSE SANS AVOIR CHANGÉ. Cette synchronisation
             * suit chaque dessin de la carte ; reposer la barre ou la place
             * d'une vue fait redessiner la carte, qui la rappelle : une
             * boucle sans fin. Relevé DANS HC par l'utilisatrice le 16
             * décembre, la toupie « à l'infini » — cause présumée, non
             * mesurée ; le garde est sans risque. */
            if ([v superview] != vue) { [v removeFromSuperview]; [vue addSubview:v]; }
            NSRect r = NSMakeRect(o->x, o->y, o->w, o->h);
            if (!NSEqualRects([v frame], r)) [v setFrame:r];
            AVPlayerViewControlsStyle barre = o->player_sans_barre ? AVPlayerViewControlsStyleNone
                                                                   : AVPlayerViewControlsStyleInline;
            if (v.controlsStyle != barre) v.controlsStyle = barre;
            v.boucle = o->player_boucle != 0;
            hcv_lecteur_masque(v, vue, card, o);
        }
    }
    for (NSValue *cle in [gLecteurs allKeys]) {
        HCLecteurVue *v = gLecteurs[cle];
        if ([v superview] == vue && ![vus containsObject:cle]) {
            [v.player pause];
            [v removeFromSuperview];
            [gLecteurs removeObjectForKey:cle];
        }
    }
}

/* Le crochet du noyau : start, stop, currentTime, duration, setTime. */
static int cocoa_player(Object *o, const char *op, const char *val, char *out, int outlen)
{
    HCLecteurVue *v = gLecteurs ? gLecteurs[[NSValue valueWithPointer:o]] : nil;
    AVPlayer *pl = v.player;
    if (!v && o && op && (!strcmp(op, "start") || !strcmp(op, "stop"))) {
        if (!gDepartsEnAttente) gDepartsEnAttente = [NSMutableSet set];
        NSValue *cle = [NSValue valueWithPointer:o];
        if (!strcmp(op, "start")) [gDepartsEnAttente addObject:cle];
        else [gDepartsEnAttente removeObject:cle];
        return 1;
    }
    if (!pl || !op) return 0;
    if (!strcmp(op, "start")) { [pl play]; return 1; }
    if (!strcmp(op, "stop"))  { [pl pause]; return 1; }
    if (!strcmp(op, "setTime")) {
        double t = val ? atof(val) : 0;
        [pl seekToTime:CMTimeMakeWithSeconds(t < 0 ? 0 : t, 600)];
        return 1;
    }
    double s = 0;
    if (!strcmp(op, "currentTime")) s = CMTimeGetSeconds([pl currentTime]);
    else if (!strcmp(op, "duration")) s = CMTimeGetSeconds(pl.currentItem.asset.duration);
    else return 0;
    if (!isfinite(s)) s = 0;
    if (out && outlen > 0) snprintf(out, (size_t)outlen, "%g", round(s * 1000) / 1000);
    return 1;
}

static void cocoa_play_notes(const char *name, const HcNote *notes, int n) {
    if (!notes || n <= 0) { hcv_demande_son(name, nil); return; }
    hcv_demande_son(name, [NSData dataWithBytes:notes length:sizeof *notes * (NSUInteger)n]);
}

/* LA TABLE D'ONDE : « play wave x at 220 », décidée par l'utilisatrice le 25
 * décembre pour la 1.1.4, après l'avoir entendue dans HC-Web. Le calcul est
 * dans hc_onde.h, mesuré par tests/harnais/ondeson.c ; ici, on ne fait que
 * porter les échantillons au moteur qui joue déjà les sons.
 *
 * Par TRANCHES : trois tampons de HCV_ONDE_TRANCHE échantillons en avance,
 * chacun appelant le suivant quand il a joué. Un réglage s'entend donc avec
 * 70 millisecondes de retard au plus. AVAudioSourceNode aurait fait mieux,
 * mais il lui faut macOS 10.15, et HC va jusqu'à 10.13.
 *
 * Tout passe par gFileSons, comme le reste ; seul gOndeVoulue se partage,
 * sous gSonVerrou : quand on tire un rotator, les réglages arrivent plus vite
 * que la file ne les sert, et seul le dernier compte. « the sound » ne dit
 * rien de l'onde : « wait until the sound is "done" » attendrait toujours.
 *
 * Elle se tait à « play stop », à ⌘-., et quand sa pile se ferme ou cède la
 * place à une autre.
 *
 * MESURÉ DANS HC (l'application) par l'utilisatrice, le même jour, sur la pile
 * Pocket Synth : « ça sonne super bien, pas de crachotis du tout », puis « le
 * attack decay fonctionne bien ». NON
 * ESSAYÉ : un casque branché pendant que l'onde joue. */
#define HCV_ONDE_TRANCHE  1024
#define HCV_ONDE_FREQ     44100.0
/* AU RÉVEIL, ON ATTEND LES AUTRES. Un tambour est fait de plusieurs ondes
 * lancées ensemble. Les trois tranches d'avance se versaient dès la première,
 * et le reste arrivait 70 millisecondes plus tard : « pourquoi le son Kick
 * fait boudoum en 2 coups », rapporté par l'utilisatrice DANS HC le 26
 * décembre. On verse donc un peu après, quand toutes sont là. */
#define HCV_ONDE_REVEIL   0.015
static HcOndes gOnde;
static AVAudioPlayerNode *gOndeVoix = nil;
static AVAudioFormat *gOndeFormat = nil;
static BOOL gOndeTourne = NO;
static unsigned long gOndeChaine = 0;       /* la chaîne de tranches en cours */
static unsigned long gOndeVoulue = 0;       /* la dernière demande */
static unsigned long gOndeArrets = 0;       /* les « play stop » donnés */
static Object *gOndePile = NULL;            /* fil principal ; comparée, jamais lue */

static void hcv_onde_verse(unsigned long chaine)
{
    if (chaine != gOndeChaine) return;
    if (hco_silence(&gOnde)) { gOndeTourne = NO; gOndeChaine++; return; }
    AVAudioPCMBuffer *b = [[AVAudioPCMBuffer alloc] initWithPCMFormat:gOndeFormat
                                                       frameCapacity:HCV_ONDE_TRANCHE];
    if (!b) { gOndeTourne = NO; gOndeChaine++; return; }
    [b setFrameLength:HCV_ONDE_TRANCHE];
    hco_melange(&gOnde, [b floatChannelData][0], HCV_ONDE_TRANCHE, HCV_ONDE_FREQ);
    [gOndeVoix scheduleBuffer:b completionHandler:^{
        dispatch_async(gFileSons, ^{ @autoreleasepool { hcv_onde_verse(chaine); } });
    }];
    double fin = CACurrentMediaTime() + 0.1;
    if (fin > gSilenceDes) gSilenceDes = fin;
}

/* Le moteur a pu s'arrêter pendant l'attente (un casque branché) : une voix ne
 * se lance que sur un moteur qui tourne. */
static void hcv_onde_reveille(unsigned long chaine)
{
    if (chaine != gOndeChaine) return;
    if (!hcv_moteur_pret()) { gOndeTourne = NO; gOndeChaine++; return; }
    for (int i = 0; i < 3; i++) hcv_onde_verse(chaine);
    if (chaine == gOndeChaine) [gOndeVoix play];
}

static void hcv_onde_joue(NSData *pts, double hz, double attaque, double chute)
{
    BOOL tournait = [gMoteur isRunning];
    if (!hcv_moteur_pret()) return;          /* pas de sortie audio */
    if (!gOndeVoix) {
        gOndeFormat = [[AVAudioFormat alloc] initStandardFormatWithSampleRate:HCV_ONDE_FREQ
                                                                     channels:1];
        gOndeVoix = [[AVAudioPlayerNode alloc] init];
        [gMoteur attachNode:gOndeVoix];
        [gMoteur connect:gOndeVoix to:[gMoteur mainMixerNode] format:gOndeFormat];
    }
    hco_joue(&gOnde, [pts bytes], (int)([pts length] / sizeof(float)), hz, HCV_ONDE_FREQ,
             attaque, chute);
    if (gOndeTourne && tournait) return;     /* les tranches suivantes l'entendront */

    unsigned long chaine = ++gOndeChaine;    /* les rappels de l'ancienne se taisent */
    gOndeTourne = YES;
    [gOndeVoix stop];
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(HCV_ONDE_REVEIL * NSEC_PER_SEC)),
                   gFileSons, ^{ @autoreleasepool { hcv_onde_reveille(chaine); } });
    hcv_veille_dans(HCV_SILENCE);
}

/* Remplacée par une autre avant d'avoir servi. Un « play stop » entre les deux
 * la sauve : c'était une vraie note, frappée puis lâchée, et elle résonne. */
static BOOL hcv_onde_perimee(unsigned long v, unsigned long arrets)
{
    os_unfair_lock_lock(&gSonVerrou);
    BOOL oui = v != gOndeVoulue && arrets == gOndeArrets;
    os_unfair_lock_unlock(&gSonVerrou);
    return oui;
}

/* UNE FRAPPE NE SE COUPE PAS EN DEUX POUR UN DESSIN. Un tambour de MiniDrum
 * lance trois ou quatre ondes dans un « repeat », et une boucle laisse HC
 * redessiner : trois occasions entre la première et la dernière onde du Kick,
 * comptées dans le conteneur. Que l'image tombe là, et les autres ondes
 * partaient après elle : « dadoom et pas doom », rapporté par l'utilisatrice
 * DANS HC le 31 décembre. Les trois mêmes ondes sans boucle, sur une carte où
 * rien ne bouge, faisaient « doom » (son banc, le même soir).
 *
 * Une onde demande donc à l'image d'attendre HCV_ONDE_CALME, le temps que ses
 * sœurs partent, et jamais plus de HCV_ONDE_CALME_MAX en tout : un script qui
 * joue sans arrêt doit encore se voir. cocoa_idle_corps le lit. */
#define HCV_ONDE_CALME      0.003
#define HCV_ONDE_CALME_MAX  0.030
static CFTimeInterval gCalmeDebut = 0, gCalmeFin = 0;      /* fil principal */

static void cocoa_play_wave(const float *table, int n, double hz,
                            double attaque, double chute)
{
    CFTimeInterval t = CACurrentMediaTime();
    if (t >= gCalmeFin) gCalmeDebut = t;                   /* une frappe neuve */
    gCalmeFin = t + HCV_ONDE_CALME;
    Object *c = hc_current_card();
    gOndePile = c ? c->owner : NULL;
    if (!gFileSons)
        gFileSons = dispatch_queue_create("fr.labynet.hc.sons", DISPATCH_QUEUE_SERIAL);
    NSData *pts = [NSData dataWithBytes:table length:sizeof *table * (NSUInteger)n];
    os_unfair_lock_lock(&gSonVerrou);
    unsigned long v = ++gOndeVoulue, arrets = gOndeArrets;
    os_unfair_lock_unlock(&gSonVerrou);
    dispatch_async(gFileSons, ^{
        @autoreleasepool { if (!hcv_onde_perimee(v, arrets)) hcv_onde_joue(pts, hz, attaque, chute); }
    });
}

/* `net` : toutes les notes, tout de suite. Sinon (« play stop »), la note tenue
 * s'éteint en sa chute, et celles qui résonnent finissent de résonner. */
static void hcv_onde_tais(BOOL net)
{
    if (!gOndePile) return;
    if (net) gOndePile = NULL;
    os_unfair_lock_lock(&gSonVerrou);
    gOndeArrets++;
    os_unfair_lock_unlock(&gSonVerrou);
    dispatch_async(gFileSons, ^{ hco_tais(&gOnde, net); });
}

/* La pile courante a changé (cocoa_stack_changed, AppDelegate.m). */
void hcv_onde_change_de_pile(Object *pile)
{
    if (gOndePile && pile != gOndePile) hcv_onde_tais(YES);
}

/* « play stop » : tout ce qui a été demandé jusqu'ici se tait — ce qui joue,
 * et ce qui attend encore dans la file. « the sound » dit « done » aussitôt,
 * sans attendre que la file y soit arrivée. NON MESURÉ : ce que répond
 * HyperCard juste après « play stop » ; « done » est ce que dit un son fini. */
static void cocoa_stop_sound(void) {
    hcv_onde_tais(NO);
    os_unfair_lock_lock(&gSonVerrou);
    gSonCoupeA = gSonDemandes;
    gSonFin = 0;
    os_unfair_lock_unlock(&gSonVerrou);
    if (!gFileSons) return;               /* aucun son n'a jamais été demandé */
    dispatch_async(gFileSons, ^{
        /* LES VOIX NE S'ARRÊTENT QUE SI ELLES SONNENT. Chaque onde d'un
         * tambour est suivie d'un « play stop », qui arrêtait une par une les
         * huit voix de chaque format, muettes, sur la file qui pose aussi les
         * ondes. Du travail pour rien, vu dans le code le 31 décembre en
         * cherchant le « dadoom » de MiniDrum ; ce n'en était PAS la cause,
         * et ce que coûte un arrêt n'est pas mesuré.
         * La marge couvre la latence de la sortie. */
        if (CACurrentMediaTime() < gVoixFin + 0.25) {
            for (NSArray<AVAudioPlayerNode *> *l in [gVoix allValues])
                for (AVAudioPlayerNode *v in l) [v stop];
            gVoixFin = 0;
        }
        gFinNotes = 0;                    /* la file des mélodies se vide */
        gGenerationNotes++;               /* et ses départs prévus se taisent */
        gSilenceDes = CACurrentMediaTime();
    });
}

/* « the sound », pour cocoa_global_get : le nom du son qui joue, ou rien —
 * le noyau dit alors « done ». Joue : une demande pas encore servie et pas
 * coupée, ou un son posé qui n'a pas fini. */
static const char *cocoa_son_en_cours(void)
{
    static char rendu[256];
    os_unfair_lock_lock(&gSonVerrou);
    BOOL attend = gSonDemandes > gSonServis && gSonDemandes > gSonCoupeA;
    BOOL joue = attend || CACurrentMediaTime() < gSonFin;
    snprintf(rendu, sizeof rendu, "%s", joue ? gSonNom : "");
    os_unfair_lock_unlock(&gSonVerrou);
    return rendu;
}

/* « flash » : la carte entière inversée, puis remise (v3_cmd_flash, qui
 * tient chaque état quelques ticks). drawRect: peint l'inversion PAR-DESSUS
 * tout le reste dans la vue retenue ci-dessous ; la boucle d'attente du
 * noyau (attends, puis cocoa_idle) fait le reste et montre l'image.
 *
 * L'INVERSION APPARTIENT À UNE VUE, pas au programme. C'était un simple
 * booléen, lu par le drawRect: de TOUTES les vues — il y en a une par pile
 * ouverte : une autre fenêtre qui se redessinait pendant le flash
 * s'inversait aussi. Et l'invalidation passait par gView, qui suit la
 * fenêtre active : si elle changeait entre l'inversion et la remise, la
 * remise repeignait la mauvaise vue, et la bonne restait inversée jusqu'au
 * prochain redessin venu d'ailleurs. Trouvé par un audit extérieur, déduit
 * du code, pas observé. On retient donc la vue, comme gVueVerrou pour
 * l'écran gelé, et en __weak pour la même raison : une fenêtre fermée
 * pendant le flash laisse nil, à qui l'on peut tout envoyer. */
static __weak HCView *gFlashVue = nil;

static void cocoa_flash_screen(int inverse)
{
    HCView *vue = inverse ? gView : gFlashVue;
    gFlashVue = inverse ? gView : nil;
    [vue setNeedsDisplay:YES];
}

/* « beep 3 » : le son d'alerte choisi dans les Réglages Système, trois fois.
 *
 * LE SCRIPT N'ATTEND PAS, mesuré dans HyperCard par l'utilisatrice le 31
 * décembre (v3_cmd_beep, hc_core.c). Les bips se rangent donc sur gFileSons,
 * et partent un par un, à HC_BIP_ECART secondes. Cmd-. vide la file.
 *
 * PAR LE MOTEUR DE « play », ET NON PAR CELUI DU MAC. Deux essais, MESURÉS
 * DANS HC (l'application) par l'utilisatrice le même jour :
 *   · NSBeep tous les tiers de seconde : « beep 3 » en sonnait deux, « beep
 *     4 » trois. Un bip se perdait dans un autre ;
 *   · le suivant à la fin annoncée du précédent : trois, mais trop espacés
 *     (« beep...beep....beep ») — la fin compte toute la queue du son.
 * Notre moteur superpose les sons : un bip part pendant que l'autre s'éteint.
 * L'écart se compte APRÈS la pose, une fois le moteur réveillé.
 *
 * NON MESURÉ : le réglage du volume des alertes, repris tel quel comme gain ;
 * et le son d'office quand rien n'est choisi, Tink, de mémoire. Un son qu'on
 * ne peut pas lire (le bac à sable, un son effacé) ou trop long pour un
 * tampon revient à NSBeep. */
static int  gBips = 0;                   /* ceux qui restent à sonner */
static BOOL gBipTourne = NO;             /* un départ est déjà prévu */

/* Sur gFileSons : le son d'alerte, à son volume. nil : à NSBeep de jouer. */
static AVAudioPCMBuffer *hcv_bip_tampon(void)
{
    NSUserDefaults *r = [NSUserDefaults standardUserDefaults];
    NSString *chemin = [r stringForKey:@"com.apple.sound.beep.sound"];
    if (![chemin length]) chemin = @"/System/Library/Sounds/Tink.aiff";
    id son = hcv_son([chemin stringByExpandingTildeInPath]);
    if (![son isKindOfClass:[AVAudioPCMBuffer class]]) return nil;
    AVAudioPCMBuffer *b = son;

    id reglage = [r objectForKey:@"com.apple.sound.beep.volume"];
    float gain = [reglage respondsToSelector:@selector(floatValue)] ? [reglage floatValue] : 1.0f;
    if (!(gain < 1.0f)) return b;
    if (gain < 0.0f) gain = 0.0f;
    AVAudioPCMBuffer *m = [[AVAudioPCMBuffer alloc] initWithPCMFormat:[b format]
                                                        frameCapacity:[b frameLength]];
    if (!m || ![m floatChannelData] || ![b floatChannelData]) return b;
    [m setFrameLength:[b frameLength]];
    /* Entrelacé, un seul canal porte tout, au pas de « stride ». */
    for (AVAudioChannelCount c = 0; c < [[b format] channelCount]; c++)
        for (AVAudioFrameCount i = 0; i < [b frameLength]; i++)
            [m floatChannelData][c][i * [m stride]] =
                [b floatChannelData][c][i * [b stride]] * gain;
    return m;
}

static void hcv_bip_suivant(void)
{
    if (gBips <= 0) { gBipTourne = NO; return; }
    gBips--;
    gBipTourne = YES;
    @autoreleasepool {
        AVAudioPCMBuffer *b = hcv_bip_tampon();
        if (b) (void)hcv_pose_tampon(b);
        else   dispatch_async(dispatch_get_main_queue(), ^{ NSBeep(); });
    }
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW,
                                 (int64_t)(HC_BIP_ECART * NSEC_PER_SEC)),
                   gFileSons, ^{ hcv_bip_suivant(); });
}

static void hcv_bips_tais(void)
{
    if (gFileSons) dispatch_async(gFileSons, ^{ gBips = 0; });
}

static void cocoa_beep(int n)
{
    if (!gFileSons)
        gFileSons = dispatch_queue_create("fr.labynet.hc.sons", DISPATCH_QUEUE_SERIAL);
    dispatch_async(gFileSons, ^{
        gBips += n;
        if (gBips > HC_BIPS_MAX) gBips = HC_BIPS_MAX;
        if (!gBipTourne) hcv_bip_suivant();
    });
}

/* ═══ Cmd-. ═════════════════════════════════════════════════════════════
 *
 * Pendant un script, la boucle d'événements tourne (cocoa_idle ci-dessous),
 * mais personne ne SORT les événements clavier de la file : NSApp ne les
 * distribue que dans sa propre boucle, qui attend la fin du script. Une
 * touche frappée pendant un « repeat forever » y restait donc — et Cmd-. avec
 * elle. On va la chercher.
 *
 * Toutes les frappes en attente sont retirées, Cmd-. est gardé pour nous, les
 * autres sont REMISES en tête de file, dans leur ordre : elles seront servies
 * après le script, comme avant. Regarder seulement la première ne suffisait
 * pas — une flèche tapée avant Cmd-. l'aurait cachée pour toujours.
 *
 * LES CLICS SORTENT AVEC LES FRAPPES, sans quoi l'ordre se perd. On ne
 * retirait que les frappes : remises en tête, elles passaient DEVANT un clic
 * resté dans la file. Mesuré DANS HC (l'application) le 30 septembre, banc de
 * docs/mesures/reentrance.txt — cliquer « Clic A » pendant un script, PUIS
 * taper x ; le journal disait :
 *
 *     touche x à t=481, Long en cours : false
 *     clic A à t=481, Long en cours : false
 *
 * Signalé d'abord par un audit extérieur (point 12). Un seul masque pour les
 * deux familles : nextEventMatchingMask les rend dans l'ordre d'arrivée, et
 * les remettre toutes en tête, à l'envers, rétablit cet ordre-là. Les
 * glissements viennent avec, pour qu'un geste enfoncé-glissé-relâché ne soit
 * pas coupé en deux ; le reste — survol, molette — ne porte pas d'ordre qui
 * compte, et reste où il est.
 *
 * Le même relevé montre que le clic ATTEND la fin du script : il n'est pas
 * servi au passage (« Long en cours : false »). Ce que fait HyperCard d'un
 * clic ou d'une touche donnés pendant un script n'est pas mesuré.
 *
 * Le point se reconnaît au CARACTÈRE, pas à la touche : sur un clavier
 * AZERTY il se tape avec Maj, sur une touche que QWERTY appelle « ; ».
 * charactersIgnoringModifiers garde l'effet de Maj, et donne bien « . ». */
static BOOL hcv_est_cmd_point(NSEvent *e)
{
    if (!([e modifierFlags] & NSEventModifierFlagCommand)) return NO;
    return [[e charactersIgnoringModifiers] isEqualToString:@"."] ||
           [[e characters] isEqualToString:@"."];
}

static BOOL hcv_trace_clic(NSEvent *e);

static void hcv_guette_cmd_point(void)
{
    NSMutableArray<NSEvent *> *gardees = nil;
    BOOL vu = NO;
    NSEvent *e;
    const NSEventMask ordonnes =
        NSEventMaskKeyDown | NSEventMaskKeyUp |
        NSEventMaskLeftMouseDown  | NSEventMaskLeftMouseUp  | NSEventMaskLeftMouseDragged |
        NSEventMaskRightMouseDown | NSEventMaskRightMouseUp | NSEventMaskRightMouseDragged |
        NSEventMaskOtherMouseDown | NSEventMaskOtherMouseUp | NSEventMaskOtherMouseDragged;
    while ((e = [NSApp nextEventMatchingMask:ordonnes
                                   untilDate:[NSDate distantPast]
                                      inMode:NSDefaultRunLoopMode
                                     dequeue:YES]) != nil) {
        /* « the keysDown » : la frappe est vue ici, pendant le script, et
         * nulle part ailleurs. Elle reste dans la file, comme le clic. */
        hcv_touche_suit(e);
        if ([e type] == NSEventTypeKeyDown && hcv_est_cmd_point(e)) { vu = YES; continue; }
        /* Pause et Abort du débogueur pendant une trace : pris ici, comme
         * Cmd-., puisque le bouton ne verrait son clic qu'après le script. */
        if (hcv_trace_clic(e)) continue;
        /* UN SCRIPT QUI LIT keysDown GARDE SES FRAPPES — toutes, et non plus
         * les seules répétitions. Chaque coup de batteur laissait son appui et
         * son relâché en file, que ce guetteur sortait puis remettait À CHAQUE
         * IMAGE : cent événements recopiés soixante fois par seconde après
         * cinquante coups, et de plus en plus. Rapporté par l'utilisatrice
         * DANS HC (l'application) le 2 octobre : « après quelques coups de
         * flipper ça devient super lent ». Le jeu lit le clavier lui-même ;
         * une frappe gardée ne servirait qu'à être livrée en vrac à la fin.
         * L'état des touches est déjà à jour (hcv_touche_suit, au-dessus). */
        if (([e type] == NSEventTypeKeyDown || [e type] == NSEventTypeKeyUp) &&
            CACurrentMediaTime() - gTouchesInterrogees < 0.5)
            continue;                       /* voir gTouchesInterrogees */
        /* « the mouseClick » : c'est ICI qu'un clic donné pendant le script
         * est vu, et nulle part ailleurs — mouseDown: ne le recevra qu'après
         * (voir plus haut). Le clic reste dans la file.
         *
         * ET IL N'EST COMPTÉ QU'UNE FOIS. Remis en tête de file, le même clic
         * repasse ici à chaque tour de guette, et relevait le drapeau à
         * chaque fois : un seul clic pendant « repeat until the ticks - t >
         * 300 / if the mouseClick then add 1 to n » donnait n = 235, rapporté
         * DANS HC (l'application) le 1er octobre. Le banc du 30 septembre
         * sortait de sa boucle au premier « true » et ne pouvait pas le voir.
         * Un événement remis en file garde son horodatage : c'est lui qui le
         * reconnaît. */
        if ([e type] == NSEventTypeLeftMouseDown && [e timestamp] > gClicCompte) {
            gMouseClicked = YES;
            gClicCompte = [e timestamp];
            /* ET OÙ IL A EU LIEU. mouseDown: ne verra ce clic qu'après le
             * script ; c'est donc ici que clickLoc, clickLine, clickChunk et
             * clickText doivent l'apprendre. Sans cela, le
             *
             *     wait until the mouseClick
             *     get the clickChunk
             *
             * de « HyperTalk Reference » lisait le clic PRÉCÉDENT — celui sur
             * le bouton « Run the Script », qui n'est pas un champ : vide.
             * Rapporté le 5 octobre DANS HC (l'application). Le même calcul
             * que mouseDown: : la vue, puis le calque. */
            if (gView && [e window] == [gView window]) {
                NSPoint p = hcv_vue_vers_calque(
                    [gView convertPoint:[e locationInWindow] fromView:nil]);
                Object *hit = part_at(hc_current_card(), p);
                gClickPoint = p;
                gClickField = (hit && hit->type == OBJ_FIELD) ? hit : NULL;
            }
        }
        if (!gardees) gardees = [NSMutableArray array];
        [gardees addObject:e];
    }
    /* À l'envers, chacune EN TÊTE : l'ordre d'origine est rétabli. */
    for (NSEvent *g in [gardees reverseObjectEnumerator])
        [NSApp postEvent:g atStart:YES];
    if (vu) { hc_interrompre(); hcv_onde_tais(YES); hcv_bips_tais(); }
}

/* UNE RÉSERVE D'OBJETS TEMPORAIRES PAR IMAGE.
 *
 * AppKit vide sa réserve « autorelease » ENTRE deux événements. Or un script
 * entier — une partie de flipper — tourne à l'intérieur d'UN seul événement,
 * le clic qui l'a lancé : tout objet temporaire de chaque image (événements
 * recopiés par le guetteur, listes de keysDown, chemins de dessin)
 * s'accumulait jusqu'à la fin du script. Rapporté par l'utilisatrice le 2
 * octobre DANS HC (l'application) : « la mémoire grimpe dans Xcode ». La
 * réserve est rendue ici à chaque tour ; rien de ce que cocoa_idle crée ne
 * lui survit autrement que par une référence forte. */
static void cocoa_idle_corps(void);
static void hcv_xw_affiche(void);      /* les fenêtres des modules, plus bas */
static void cocoa_idle(void) {
    @autoreleasepool {
        cocoa_idle_corps();
    }
}

static void cocoa_idle_corps(void) {
    /* Le drapeau du noyau s'efface à la lecture : on le reporte tout de suite
     * sur la vue, sinon l'étranglement plus bas le consommerait sans rien
     * montrer. */
    if (hc_take_visual_dirty()) hcv_invalide_tout();

    /* Au plus soixante fois par seconde. Ce qui n'est pas montré maintenant
     * reste marqué sale et partira à l'image suivante : rien ne se perd, et la
     * boucle de script n'est pas ralentie par l'affichage. */
    static CFTimeInterval prochaine = 0;
    CFTimeInterval maintenant = CACurrentMediaTime();
    if (maintenant < prochaine) return;
    /* Une frappe est en train de partir : l'image attend (cocoa_play_wave). */
    if (maintenant < gCalmeFin && maintenant < gCalmeDebut + HCV_ONDE_CALME_MAX) return;
    /* On avance d'un pas fixe, sans dériver ; si on a pris du retard, on
     * repart de maintenant plutôt que de rattraper en rafale. */
    prochaine += 1.0 / 60.0;
    if (prochaine < maintenant) prochaine = maintenant + 1.0 / 60.0;;

    /* Un tour de boucle d'événements, et non un simple display.
     *
     * Une partie de ce qui est visible ne vit pas dans drawRect: — le
     * surlignage d'un champ est dessiné par gFieldEditor, une NSTextView
     * adossée à un CALQUE. Marquer la vue sale ne suffit pas : le contenu d'un
     * calque n'atteint l'écran qu'à la validation de la transaction, que seule
     * la boucle d'événements déclenche.
     *
     * Les clics et les touches, eux, NE SONT PAS servis ici : ce tour-là
     * fait passer les minuteurs et les blocs en attente, pas les événements,
     * que seul NSApp distribue. Ce commentaire affirmait le contraire ; le
     * banc de docs/mesures/reentrance.txt, joué DANS HC, a montré qu'un clic
     * attend la fin du script. hcv_guette_cmd_point, juste après, va
     * chercher dans la file ce qui doit être vu tout de suite. beforeDate:
     * [NSDate date] veut dire « ne dors pas si la file est vide ». */
    [[gView window] displayIfNeeded];
    hcv_xw_affiche();
    [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                             beforeDate:[NSDate date]];
    hcv_guette_cmd_point();
}

static NSFont *text_font(void) {
    if (!gTextFont) {
        gTextFont = [NSFont fontWithName:@"Helvetica" size:gTextSize];
        if (!gTextFont) gTextFont = [NSFont systemFontOfSize:gTextSize];
    }
 
    if (!gTextStyleName || [gTextStyleName length] == 0) return gTextFont;

    NSFontTraitMask traits = 0;
    NSString *s = [gTextStyleName lowercaseString];
    if ([s rangeOfString:@"bold"].location   != NSNotFound) traits |= NSBoldFontMask;
    if ([s rangeOfString:@"italic"].location != NSNotFound) traits |= NSItalicFontMask;

    if (traits) {
        NSFont *f = [[NSFontManager sharedFontManager]
                        convertFont:gTextFont toHaveTrait:traits];
        if (f) return f;
    }
    return gTextFont;
}

static NSDictionary *text_attrs(void) {
    NSColor *c = gInkColor;
    if (!c) c = (gInk == INK_WHITE) ? [NSColor whiteColor] : [NSColor blackColor];
    NSMutableDictionary *a = [NSMutableDictionary dictionary];
    a[NSFontAttributeName] = text_font();
    a[NSForegroundColorAttributeName] = c;
    if (gTextUnderline) a[NSUnderlineStyleAttributeName] = @(NSUnderlineStyleSingle);
    return a;
}

static void stamp_text(NSBitmapImageRep *rep, NSString *s, NSPoint pos) {
    if (!rep || [s length] == 0) return;
    NSGraphicsContext *base = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
    if (!base) return;
    CGContextRef cg = [base CGContext];
    NSGraphicsContext *ctx = [NSGraphicsContext graphicsContextWithCGContext:cg flipped:YES];

    [NSGraphicsContext saveGraphicsState];
    [NSGraphicsContext setCurrentContext:ctx];
    [ctx setShouldAntialias:YES];

    CGFloat H = [rep pixelsHigh];
    CGContextTranslateCTM(cg, 0, H);
    CGContextScaleCTM(cg, 1, -1);

    NSDictionary *attrs = text_attrs();
    NSFont *f = [attrs objectForKey:NSFontAttributeName];
    CGFloat montee = f ? [f ascender] : 0;

    CGFloat largeur = [s sizeWithAttributes:attrs].width;
    CGFloat x = pos.x;
    if (gTextAlign) {
        NSString *al = [gTextAlign lowercaseString];
        if      ([al isEqualToString:@"center"]) x -= largeur / 2;
        else if ([al isEqualToString:@"right"])  x -= largeur;
    }

    NSPoint haut = NSMakePoint(x, pos.y - montee);
    [s drawAtPoint:haut withAttributes:attrs];

    if (gTextStyleName &&
        [[gTextStyleName lowercaseString] rangeOfString:@"bold"].location
            != NSNotFound) {
        NSFont *f2 = [attrs objectForKey:NSFontAttributeName];
        NSString *nom = f2 ? [f2 fontName] : @"";
        if ([nom rangeOfString:@"Bold"].location == NSNotFound)
            [s drawAtPoint:NSMakePoint(haut.x + 1, haut.y) withAttributes:attrs];
    }
    [NSGraphicsContext restoreGraphicsState];
}

typedef struct { const char *glyph; int kind; int value; } ToolCell;

@interface SprayPreview : NSView
@end

@implementation SprayPreview
- (void)drawRect:(NSRect)dirty {
    [[NSColor whiteColor] setFill];
    NSRectFill([self bounds]);

    int w = (int)[self bounds].size.width, h = (int)[self bounds].size.height;
    if (w < 1 || h < 1) return;

    NSBitmapImageRep *rep = [[NSBitmapImageRep alloc]
        initWithBitmapDataPlanes:NULL pixelsWide:w pixelsHigh:h
                    bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES isPlanar:NO
                   colorSpaceName:NSCalibratedRGBColorSpace
                      bytesPerRow:0 bitsPerPixel:0];
    memset([rep bitmapData], 0, (size_t)[rep bytesPerRow] * h);

    for (int pass = 0; pass < 3; pass++) {
        NSPoint a = NSMakePoint(gSprayRadius + 4, h/2);
        NSPoint b = NSMakePoint(w - gSprayRadius - 4, h/2);
        spray_stroke(rep, a, b, gSprayRadius, gSprayDensity);
    }

    [rep drawInRect:[self bounds]];
    [[NSColor grayColor] setStroke];
    NSFrameRect([self bounds]);
}
@end

/* ═══ L'ÉDITEUR DE SCRIPT : LA LIGNE FAUTIVE ENCADRÉE ════════════════════
 *
 * Demandé à l'usage : « le plus important, c'est que l'user voie exactement
 * l'endroit du script qui fâche ; l'éditeur n'est pas très convivial, il faut
 * que la ligne fautive soit correctement encadrée, comme dans HyperCard ; des
 * scripts complexes peuvent devenir cryptiques ».
 *
 * L'éditeur SÉLECTIONNAIT la ligne. Une sélection n'est pas un repère : elle
 * disparaît au premier clic, et la première touche frappée REMPLACE la ligne
 * entière — on corrigeait une faute en effaçant la ligne qui la portait.
 * HyperCard, lui, l'encadre d'un rectangle, qui reste pendant qu'on lit le
 * reste du script, et ne touche pas au texte.
 *
 * Trois pièces :
 *   HCScriptView   la vue de texte, qui dessine le cadre SOUS le texte et le
 *                  retire à la première modification — les numéros de ligne
 *                  ne veulent alors plus dire la même chose ;
 *   HCLignesRegle  les numéros de ligne dans la marge, celui de la ligne
 *                  fautive en rouge : le dialogue dit « ligne 42 », la marge
 *                  le montre, personne ne compte ;
 *   hcv_plage_de_ligne  qui compte les lignes EXACTEMENT comme le noyau —
 *                  sur « \n » seulement. lineRangeForRange: coupe aussi sur
 *                  « \r », U+2028, U+2029 et U+0085 : un script qui en
 *                  porterait un ferait encadrer la ligne d'à côté.
 *
 * Écrit sans pouvoir lancer AppKit ici : compilé par le job macOS de
 * l'intégration, pas exécuté. Voir le banc dans docs/mesures/audit.txt. */

/* La ligne `ligne` (1 pour la première) : sa plage de caractères, sans son
 * saut de ligne. {NSNotFound, 0} si le texte n'a pas autant de lignes. */
static NSRange hcv_plage_de_ligne(NSString *s, NSInteger ligne)
{
    NSUInteger len = [s length], i = 0;
    NSInteger l = 1;
    if (ligne < 1) return NSMakeRange(NSNotFound, 0);
    while (i < len && l < ligne) {
        if ([s characterAtIndex:i] == '\n') l++;
        i++;
    }
    if (l < ligne) return NSMakeRange(NSNotFound, 0);
    NSUInteger fin = i;
    while (fin < len && [s characterAtIndex:fin] != '\n') fin++;
    if (fin > i && [s characterAtIndex:fin - 1] == '\r') fin--;
    return NSMakeRange(i, fin - i);
}

/* UNE FENÊTRE DE SCRIPT TIENT SON PROPRE OBJET.
 *
 * L'objet, la vue de texte et le panneau étaient rangés dans l'état du
 * DOCUMENT ACTIF (editTarget, editView, editPanel de HCDoc). Le bouton OK les
 * relisait là au moment du clic — chez le document actif à cet instant, qui
 * n'est plus forcément celui qui avait ouvert le script. Signalé par
 * l'utilisatrice DANS HC (l'application) le 18 novembre : ouvrir un script,
 * aller dans une autre pile, revenir, et « le bouton OK ne marche plus ».
 * Un panneau n'est jamais la fenêtre principale : cliquer dedans laisse
 * l'autre pile active, son état n'a pas d'éditeur, et OK ne faisait rien.
 * Même défaut, déduit du code et non observé, avec deux scripts ouverts dans
 * la même pile : le second écrasait l'état du premier, dont OK enregistrait
 * alors le texte du second.
 *
 * Chaque panneau a donc sa fiche, retrouvée par la fenêtre du bouton cliqué.
 * L'adresse de l'objet y est remise à NULL quand il meurt (object_gone), comme
 * toute adresse que l'interface retient. */
@interface HCEditionScript : NSObject <NSWindowDelegate>
@property (nonatomic) Object *cible;
@property (nonatomic, strong) NSTextView *vue;
@property (nonatomic, strong) NSPanel *panneau;
@end

static NSMutableArray<HCEditionScript *> *gEditions;

@implementation HCEditionScript
- (void)windowWillClose:(NSNotification *)note {
    (void)note;
    [self.panneau setDelegate:nil];
    /* Plus tard : la fenêtre est encore en train de se fermer, et c'est
     * cette fiche qui la retient. */
    HCEditionScript *moi = self;
    dispatch_async(dispatch_get_main_queue(), ^{ [gEditions removeObject:moi]; });
}
@end

static HCEditionScript *hcv_edition_de(id sender)
{
    NSWindow *w = [sender respondsToSelector:@selector(window)] ? [sender window] : nil;
    for (HCEditionScript *ed in gEditions)
        if (ed.panneau == w) return ed;
    return nil;
}

static void hcv_editions_oublient(Object *mort)
{
    for (HCEditionScript *ed in gEditions)
        if (ed.cible == mort) ed.cible = NULL;
}

@interface HCScriptView : NSTextView
@property (nonatomic) NSInteger ligneEncadree;   /* 0 : aucune */
/* La ligne que le DÉBOGUEUR va exécuter : en vert, avec une flèche dans la
 * marge, pour ne pas la confondre avec le cadre rouge d'une erreur. Signalé
 * à l'usage, au premier essai du débogueur, le 26 novembre : « manque un
 * peu le feedback de la ligne qui s'exécute ». 0 : aucune. */
@property (nonatomic) NSInteger ligneCourante;
@end

@implementation HCScriptView

- (void)setLigneEncadree:(NSInteger)l {
    _ligneEncadree = l;
    [self setNeedsDisplay:YES];
    [[[self enclosingScrollView] verticalRulerView] setNeedsDisplay:YES];
}

- (void)setLigneCourante:(NSInteger)l {
    _ligneCourante = l;
    [self setNeedsDisplay:YES];
    [[[self enclosingScrollView] verticalRulerView] setNeedsDisplay:YES];
}

/* Le rectangle de la ligne, dans les coordonnées de la vue : TOUTE la largeur
 * de ses fragments, pour qu'une ligne longue et repliée soit encadrée entière. */
- (NSRect)rectDeLigne:(NSInteger)ligne {
    NSLayoutManager *lm = [self layoutManager];
    NSTextContainer *tc = [self textContainer];
    NSString *s = [self string];
    if (!lm || !tc) return NSZeroRect;
    NSRange r = hcv_plage_de_ligne(s, ligne);
    if (r.location == NSNotFound) return NSZeroRect;

    NSRect box = NSZeroRect;
    if (r.length > 0) {
        NSRange g = [lm glyphRangeForCharacterRange:r actualCharacterRange:NULL];
        __block NSRect u = NSZeroRect;
        [lm enumerateLineFragmentsForGlyphRange:g
                                     usingBlock:^(NSRect rect, NSRect utilise,
                                                  NSTextContainer *c, NSRange gr,
                                                  BOOL *stop) {
            (void)utilise; (void)c; (void)gr; (void)stop;
            u = NSIsEmptyRect(u) ? rect : NSUnionRect(u, rect);
        }];
        box = u;
    } else if (r.location < [s length]) {
        NSUInteger gi = [lm glyphIndexForCharacterAtIndex:r.location];
        box = [lm lineFragmentRectForGlyphAtIndex:gi effectiveRange:NULL];
    } else {
        box = [lm extraLineFragmentRect];     /* la ligne vide, tout au bout */
    }
    if (NSIsEmptyRect(box)) return NSZeroRect;
    NSPoint o = [self textContainerOrigin];
    return NSOffsetRect(box, o.x, o.y);
}

/* Le cadre SOUS le texte : il ne masque pas un caractère. */
- (void)drawViewBackgroundInRect:(NSRect)rect {
    [super drawViewBackgroundInRect:rect];
    if (self.ligneCourante > 0) {
        NSRect c = [self rectDeLigne:self.ligneCourante];
        if (!NSIsEmptyRect(c)) {
            c.origin.x = 0;
            c.size.width = [self bounds].size.width;
            [[[NSColor systemGreenColor] colorWithAlphaComponent:0.22] setFill];
            NSRectFillUsingOperation(c, NSCompositingOperationSourceOver);
        }
    }
    if (self.ligneEncadree <= 0) return;
    NSRect box = [self rectDeLigne:self.ligneEncadree];
    if (NSIsEmptyRect(box)) return;
    box = NSInsetRect(box, 1, 0);
    [[[NSColor systemRedColor] colorWithAlphaComponent:0.10] setFill];
    NSRectFillUsingOperation(box, NSCompositingOperationSourceOver);
    NSBezierPath *cadre = [NSBezierPath bezierPathWithRect:NSInsetRect(box, 1, 1)];
    [cadre setLineWidth:2];
    [[NSColor systemRedColor] setStroke];
    [cadre stroke];
}

/* Le texte change : le cadre désignait une ligne d'un texte qui n'est plus
 * celui-ci. On le retire plutôt que de le laisser mentir. */
- (void)didChangeText {
    [super didChangeText];
    if (self.ligneEncadree) self.ligneEncadree = 0;
    [[[self enclosingScrollView] verticalRulerView] setNeedsDisplay:YES];
}

@end

/* ENCADRER UNE LIGNE DE L'ÉDITEUR ET Y POSER LE CURSEUR — le corps de
 * encadreLigne:dansVue:, sorti en fonction pour servir aussi aux menus
 * « Handlers » et « Functions » ci-dessous, définis avant HCView : une
 * méthode de HCView qu'aucun en-tête ne déclare n'y serait pas visible. */
static void hcv_encadre_ligne(NSTextView *tv, int ligne)
{
    if (!tv) return;
    if ([tv isKindOfClass:[HCScriptView class]])
        ((HCScriptView *)tv).ligneEncadree = ligne;
    NSRange r = hcv_plage_de_ligne([tv string], ligne);
    if (r.location == NSNotFound) return;
    [tv setSelectedRange:NSMakeRange(r.location, 0)];
    [tv scrollRangeToVisible:r];
    [[tv window] makeFirstResponder:tv];
}

/* LES MENUS « HANDLERS » ET « FUNCTIONS » DE LA FENÊTRE DE SCRIPT.
 *
 * HyperCard 2.4 en a deux, en haut de sa fenêtre de script, qui listent les
 * gestionnaires « on » et « function » du script — l'utilisatrice les a
 * montrés le 9 octobre, dans Basilisk II. Choisir un nom mène à sa ligne.
 *
 * La liste se refait À CHAQUE OUVERTURE du menu (menuNeedsUpdate:), sur le
 * texte en cours d'édition : un gestionnaire qu'on vient d'écrire y est déjà,
 * sans enregistrer. Le noyau la dresse (hct_gestionnaires, harnais
 * listegest) : « on X » ne compte que si « end X » le suit.
 *
 * NON MESURÉ DANS HYPERCARD : l'ordre de la liste (on garde celui du texte)
 * et ce que le choix sélectionne exactement (on encadre la ligne et l'on y
 * pose le curseur, comme le bouton « Script » d'un dialogue d'erreur). */
@interface HCMenuGestionnaires : NSObject <NSMenuDelegate>
@property (nonatomic, weak) NSTextView *vue;
@property (nonatomic) BOOL fonctions;
@end

@implementation HCMenuGestionnaires

- (void)menuNeedsUpdate:(NSMenu *)menu {
    /* Le premier article d'un menu déroulant est son titre : il reste. */
    while ([menu numberOfItems] > 1) [menu removeItemAtIndex:1];
    NSTextView *tv = self.vue;
    const char *src = tv ? [[tv string] UTF8String] : NULL;
    if (!src) return;
    enum { HCV_GESTIONNAIRES_MAX = 512 };
    HctGestionnaire *g = calloc(HCV_GESTIONNAIRES_MAX, sizeof *g);
    if (!g) return;
    int n = hct_gestionnaires(src, g, HCV_GESTIONNAIRES_MAX);
    for (int i = 0; i < n; i++) {
        if ((g[i].fonction != 0) != (self.fonctions != NO)) continue;
        NSString *t = [NSString stringWithUTF8String:g[i].nom];
        if (!t) continue;
        NSMenuItem *it = [[NSMenuItem alloc] initWithTitle:t
                                                    action:@selector(va:)
                                             keyEquivalent:@""];
        [it setTarget:self];
        [it setTag:g[i].ligne];
        [menu addItem:it];
    }
    free(g);
}

- (void)va:(NSMenuItem *)it {
    hcv_encadre_ligne(self.vue, (int)[it tag]);
}

@end

/* Le délégué d'un menu n'est qu'une référence faible : il vit attaché à son
 * bouton, et meurt avec la fenêtre. */
static char kHcvMenuGestionnaires;

@interface HCLignesRegle : NSRulerView
- (instancetype)initAvecVue:(NSTextView *)tv;
- (void)texteBouge:(NSNotification *)n;
@end

@implementation HCLignesRegle

- (instancetype)initAvecVue:(NSTextView *)tv {
    self = [super initWithScrollView:[tv enclosingScrollView]
                         orientation:NSVerticalRuler];
    if (self) {
        [self setClientView:tv];
        /* 38 pour les numéros, et 10 de plus à gauche pour la pastille des
         * points d'arrêt. */
        [self setRuleThickness:48];

        /* TOUTE LA MARGE SE REDESSINE, À CHAQUE MOUVEMENT DU TEXTE.
         *
         * AppKit ne redessine d'une règle que la bande qui vient d'apparaître,
         * et fait glisser le reste. Mais les numéros dépendent de la place
         * des lignes, qui change sans que la règle le sache : un défilement
         * demandé par le débogueur (scrollRangeToVisible), un texte qui se
         * replie autrement, une fenêtre agrandie. MESURÉ DANS HC
         * (l'application) par l'utilisatrice le 30 novembre : à un arrêt du
         * débogueur, la marge s'arrêtait à 14 sur un script de 16 lignes,
         * sans la flèche verte ; après un défilement, il n'y avait plus que
         * 10, 11 et 12, des trous autour ; en faisant défiler encore, les
         * numéros revenaient. Le calcul était juste, le dessin périmé.
         *
         * On écoute donc les trois mouvements — le défilement (les bornes de
         * la vue qui défile), la taille du texte, son contenu — et chacun
         * redemande la marge entière. Les observateurs « par sélecteur »
         * sont retirés seuls à la mort de la règle (macOS 10.11 et plus). */
        NSClipView *clip = [[tv enclosingScrollView] contentView];
        [clip setPostsBoundsChangedNotifications:YES];
        [tv setPostsFrameChangedNotifications:YES];
        NSNotificationCenter *nc = [NSNotificationCenter defaultCenter];
        [nc addObserver:self selector:@selector(texteBouge:)
                   name:NSViewBoundsDidChangeNotification object:clip];
        [nc addObserver:self selector:@selector(texteBouge:)
                   name:NSViewFrameDidChangeNotification object:tv];
        [nc addObserver:self selector:@selector(texteBouge:)
                   name:NSTextDidChangeNotification object:tv];
    }
    return self;
}

- (void)texteBouge:(NSNotification *)n {
    (void)n;
    [self setNeedsDisplay:YES];
}

/* L'objet dont cette règle numérote le script : celui de la fenêtre qui
 * porte sa vue (HCEditionScript). NULL s'il est mort entre-temps. */
- (Object *)cible {
    NSView *tv = [self clientView];
    for (HCEditionScript *ed in gEditions)
        if (ed.vue == tv) return ed.cible;
    return NULL;
}

/* LES POINTS D'ARRÊT DU DÉBOGUEUR (la 1.1) : un clic dans la marge pose ou
 * ôte un point sur la ligne cliquée, comme dans Xcode. HyperCard le faisait
 * par Option-clic dans le texte, ou par « Set Checkpoint » — NON MESURÉ
 * DANS HYPERCARD, à relever : le geste exact et son raccourci.
 *
 * Le point vise le numéro de ligne du script ENREGISTRÉ : c'est lui que le
 * noyau exécute. Une ligne ajoutée sans cliquer sur OK décale les numéros. */
- (void)mouseDown:(NSEvent *)ev {
    NSTextView *tv = (NSTextView *)[self clientView];
    Object *o = [self cible];
    if (!o || ![tv isKindOfClass:[NSTextView class]]) return;
    NSLayoutManager *lm = [tv layoutManager];
    NSTextContainer *tc = [tv textContainer];
    if (!lm || !tc) return;

    NSPoint p = [tv convertPoint:[ev locationInWindow] fromView:nil];
    NSPoint o2 = [tv textContainerOrigin];
    p.x = 1;                                    /* le début de la ligne */
    p.y -= o2.y;
    NSString *s = [tv string];
    NSUInteger i = [s length];
    if ([s length] > 0 && p.y <= NSMaxY([lm usedRectForTextContainer:tc])) {
        NSUInteger gi = [lm glyphIndexForPoint:p inTextContainer:tc];
        i = [lm characterIndexForGlyphAtIndex:gi];
    }
    NSInteger ligne = 1;
    for (NSUInteger k = 0; k < i && k < [s length]; k++)
        if ([s characterAtIndex:k] == '\n') ligne++;

    hc_debug_point_pose(o, (int)ligne, !hc_debug_point(o, (int)ligne));
    [self setNeedsDisplay:YES];
}

- (void)drawHashMarksAndLabelsInRect:(NSRect)rect {
    NSTextView *tv = (NSTextView *)[self clientView];
    if (![tv isKindOfClass:[NSTextView class]]) return;
    NSLayoutManager *lm = [tv layoutManager];
    NSTextContainer *tc = [tv textContainer];
    if (!lm || !tc) return;
    NSString *s = [tv string];
    NSUInteger len = [s length];

    [[NSColor windowBackgroundColor] setFill];
    NSRectFill(rect);

    NSInteger fautive = [tv isKindOfClass:[HCScriptView class]]
                      ? ((HCScriptView *)tv).ligneEncadree : 0;
    Object *cible = [self cible];
    NSDictionary *ordinaire = @{
        NSFontAttributeName : [NSFont monospacedDigitSystemFontOfSize:10
                                                               weight:NSFontWeightRegular],
        NSForegroundColorAttributeName : [NSColor secondaryLabelColor] };
    NSDictionary *rouge = @{
        NSFontAttributeName : [NSFont monospacedDigitSystemFontOfSize:10
                                                               weight:NSFontWeightBold],
        NSForegroundColorAttributeName : [NSColor systemRedColor] };

    /* Les lignes VISIBLES seulement : la première, puis ligne à ligne. */
    NSRect visible = [[[self scrollView] contentView] bounds];
    NSRange gv = [lm glyphRangeForBoundingRect:visible inTextContainer:tc];
    NSUInteger i = [lm characterRangeForGlyphRange:gv actualGlyphRange:NULL].location;
    if (i > len) i = len;
    while (i > 0 && [s characterAtIndex:i - 1] != '\n') i--;
    NSInteger ligne = 1;
    for (NSUInteger k = 0; k < i; k++)
        if ([s characterAtIndex:k] == '\n') ligne++;

    CGFloat oy = [tv textContainerOrigin].y;
    for (int garde = 0; garde < 10000; garde++) {
        NSRect frag;
        if (i < len) {
            NSUInteger gi = [lm glyphIndexForCharacterAtIndex:i];
            frag = [lm lineFragmentRectForGlyphAtIndex:gi effectiveRange:NULL];
        } else {
            frag = [lm extraLineFragmentRect];
            if (NSIsEmptyRect(frag)) break;
        }
        if (NSMinY(frag) > NSMaxY(visible)) break;

        NSString *n = [NSString stringWithFormat:@"%ld", (long)ligne];
        NSDictionary *at = (ligne == fautive) ? rouge : ordinaire;
        NSSize t = [n sizeWithAttributes:at];
        NSPoint haut = [self convertPoint:NSMakePoint(0, NSMinY(frag) + oy) fromView:tv];
        NSPoint bas  = [self convertPoint:NSMakePoint(0, NSMaxY(frag) + oy) fromView:tv];
        CGFloat y = MIN(haut.y, bas.y) + (fabs(bas.y - haut.y) - t.height) / 2;
        [n drawAtPoint:NSMakePoint([self ruleThickness] - 5 - t.width, y)
        withAttributes:at];
        /* La flèche de la ligne que le débogueur va exécuter. */
        if ([tv isKindOfClass:[HCScriptView class]] &&
            ((HCScriptView *)tv).ligneCourante == ligne) {
            CGFloat h = 10, yc = y + t.height / 2;
            NSBezierPath *fl = [NSBezierPath bezierPath];
            [fl moveToPoint:NSMakePoint(2, yc - h / 2)];
            [fl lineToPoint:NSMakePoint(12, yc)];
            [fl lineToPoint:NSMakePoint(2, yc + h / 2)];
            [fl closePath];
            [[NSColor systemGreenColor] setFill];
            [fl fill];
        }
        /* La pastille d'un point d'arrêt, à gauche du numéro. */
        if (cible && hc_debug_point(cible, (int)ligne)) {
            CGFloat d = 8;
            NSRect r = NSMakeRect(3, y + (t.height - d) / 2, d, d);
            [[NSColor systemRedColor] setFill];
            [[NSBezierPath bezierPathWithOvalInRect:r] fill];
        }

        if (i >= len) break;                        /* la ligne vide du bout */
        while (i < len && [s characterAtIndex:i] != '\n') i++;
        if (i >= len) break;                        /* dernière ligne, sans saut */
        i++;
        ligne++;
    }
}

@end

/* ═══ LE DÉBOGUEUR (la 1.1) ═══════════════════════════════════════════════
 *
 * Le noyau s'arrête AVANT une ligne — un point posé dans la marge de
 * l'éditeur, un « debug checkpoint », un pas — et appelle cocoa_debug_pause.
 * On ouvre le script de l'objet sur cette ligne, encadrée, et l'on attend le
 * geste dans un petit panneau modal :
 *
 *   Step       la ligne suivante du même gestionnaire          (Cmd-S)
 *   Step Into  la ligne suivante, même dans un gestionnaire appelé (Cmd-I)
 *   Go         jusqu'au prochain point d'arrêt                 (Cmd-G)
 *   Trace      avancer SEUL, ligne à ligne, dans le même gestionnaire
 *   Trace Into avancer seul, même dans un gestionnaire appelé      (Cmd-T)
 *   Abort      arrêter le script                               (Cmd-A)
 *   Pause      pendant une trace : s'arrêter sur la ligne qui vient
 *
 * Trace attend traceDelay ticks entre deux lignes ; la flèche avance et le
 * panneau suit (cocoa_debug_trace) ; seuls Pause et Abort y répondent ; un
 * point rouge l'arrête, Cmd-. l'interrompt.
 *
 * et, dessous, les variables : les locales du gestionnaire, puis les
 * globales (hc_debug_variables) — le Variable Watcher d'HyperCard, qu'on
 * peut modifier pendant la pause (voir HCDebogueur, plus bas).
 *
 * Le panneau est MODAL : pendant la pause, le reste de HC ne répond pas, et
 * le script attend, suspendu dans la pile d'appels. C'est le plus sûr pour
 * une première version — un script relancé par un clic pendant qu'un autre
 * est suspendu mélangerait leurs états.
 *
 * LE MENU D'HYPERCARD, MESURÉ DANS HYPERCARD (Basilisk II) le 26 novembre,
 * sur une capture de l'utilisatrice : Step ⌘S, Step Into ⌘I, Trace, Trace
 * Into ⌘T, Go ⌘G, Trace Delay…, Set Checkpoint ⌘D, Abort ⌘A, Variable
 * Watcher, Message Watcher. Les boutons en prennent les mots et les touches.
 * Des BOUTONS et pas un menu : « c'est mieux que le menu je trouve, c'est
 * plus direct les boutons », dit par l'utilisatrice le même soir.
 *
 * APRÈS UNE ERREUR (le bouton « Debug » du dialogue), le même panneau montre
 * les variables FIGÉES à l'instant de l'erreur (hc_debug_erreur_variables) ;
 * Step, Step Into et Go sont grisés, Abort seul ferme — comme dans le menu
 * d'HyperCard à ce moment-là, mesuré sur la même capture.
 *
 * Écrit sans pouvoir lancer AppKit ici : compilé par le job macOS de
 * l'intégration, pas exécuté. */
/* LE VARIABLE WATCHER, MODIFIABLE.
 *
 * MESURÉ DANS HYPERCARD (Basilisk II), sur la capture de l'utilisatrice du
 * 26 novembre : en tête le nom du gestionnaire (« mouseUp »), une liste à
 * deux colonnes — le nom, la valeur —, et dessous une zone pour la valeur
 * de la variable choisie. HC reprend cette forme : la liste (Name, Value),
 * et dessous la valeur ENTIÈRE de la ligne choisie, que l'on modifie
 * pendant la pause ; chaque frappe l'écrit (hc_debug_variable_pose), et
 * Step ou Go repartent avec elle.
 *
 * Après une erreur (le bouton « Debug »), les variables sont figées, le
 * script est fini : la zone se lit, elle ne s'écrit pas.
 *
 * NON MESURÉ : comment HyperCard valide une modification (Retour, Entrée,
 * un clic ailleurs) ; ici, chaque frappe compte. Comment il distingue les
 * globales ; ici, « global » devant le nom. */
@interface HCDebogueur : NSObject <NSTableViewDataSource, NSTableViewDelegate,
                                   NSTextViewDelegate>
@property (nonatomic, strong) NSPanel *panneau;
@property (nonatomic, strong) NSTextField *ou;
@property (nonatomic, strong) NSTableView *table;
@property (nonatomic, strong) NSTextView *valeur;
@property (nonatomic, strong) NSMutableArray<NSMutableDictionary *> *lignes;
@property (nonatomic) BOOL fige;                               /* après une erreur */
@property (nonatomic, strong) NSArray<NSButton *> *avancer;   /* Step … Go */
@property (nonatomic, strong) NSButton *abandon;
@property (nonatomic, strong) NSTextField *delai;              /* Trace Delay */
@property (nonatomic, strong) NSButton *pause;                 /* pendant une trace */
@property (nonatomic) BOOL enTrace;
@property (nonatomic) int demande;                             /* HC_TRACE_… */
@end

static HCDebogueur *gDebogueur;

static void hcv_debug_une_var(void *u, const char *nom, const char *val, int globale)
{
    NSMutableArray *t = (__bridge NSMutableArray *)u;
    [t addObject:[@{ @"nom": hcv_texte(nom), @"val": hcv_texte(val),
                     @"globale": @(globale) } mutableCopy]];
}

@implementation HCDebogueur

- (NSButton *)bouton:(NSString *)titre touche:(NSString *)k geste:(int)g x:(CGFloat)x {
    NSButton *b = [[NSButton alloc] initWithFrame:NSMakeRect(x, 10, 82, 30)];
    [b setTitle:titre];
    [b setBezelStyle:NSBezelStyleRounded];
    if ([k length]) {
        [b setKeyEquivalent:k];
        [b setKeyEquivalentModifierMask:NSEventModifierFlagCommand];
    }
    [b setTag:g];
    [b setTarget:self];
    [b setAction:@selector(geste:)];
    [b setAutoresizingMask:NSViewMaxYMargin];
    [[self.panneau contentView] addSubview:b];
    return b;
}

- (void)construis {
    if (self.panneau) return;
    self.lignes = [NSMutableArray array];
    self.panneau = [[NSPanel alloc]
        initWithContentRect:NSMakeRect(320, 120, 604, 360)
                  styleMask:(NSWindowStyleMaskTitled | NSWindowStyleMaskResizable)
                    backing:NSBackingStoreBuffered
                      defer:NO];
    [self.panneau setTitle:@"Debugger"];
    [self.panneau setReleasedWhenClosed:NO];
    NSView *v = [self.panneau contentView];

    self.ou = [NSTextField labelWithString:@""];
    [self.ou setFrame:NSMakeRect(10, 330, 414, 20)];
    [self.ou setAutoresizingMask:NSViewWidthSizable | NSViewMinYMargin];
    [v addSubview:self.ou];

    /* « Trace Delay », en ticks : le « Trace Delay… » du menu Debugger
     * d'HyperCard, ici une case du panneau — l'utilisatrice préfère les
     * boutons au menu. Le texte exact du dialogue d'HyperCard : non mesuré. */
    NSTextField *td = [NSTextField labelWithString:@"Trace Delay:"];
    [td setFrame:NSMakeRect(430, 330, 90, 20)];
    [td setAlignment:NSTextAlignmentRight];
    [td setAutoresizingMask:NSViewMinXMargin | NSViewMinYMargin];
    [v addSubview:td];
    self.delai = [[NSTextField alloc] initWithFrame:NSMakeRect(524, 328, 70, 22)];
    [self.delai setTarget:self];
    [self.delai setAction:@selector(delaiChange:)];
    [self.delai setAutoresizingMask:NSViewMinXMargin | NSViewMinYMargin];
    [v addSubview:self.delai];

    /* La liste : Name, Value. */
    NSScrollView *sl = [[NSScrollView alloc] initWithFrame:NSMakeRect(10, 140, 584, 184)];
    [sl setHasVerticalScroller:YES];
    [sl setBorderType:NSBezelBorder];
    [sl setAutoresizingMask:NSViewWidthSizable | NSViewHeightSizable];
    self.table = [[NSTableView alloc] initWithFrame:[[sl contentView] bounds]];
    NSTableColumn *cn = [[NSTableColumn alloc] initWithIdentifier:@"nom"];
    [[cn headerCell] setStringValue:@"Name"];
    [cn setWidth:130];
    [cn setEditable:NO];
    NSTableColumn *cv = [[NSTableColumn alloc] initWithIdentifier:@"val"];
    [[cv headerCell] setStringValue:@"Value"];
    [cv setWidth:434];
    [cv setEditable:NO];
    [cv setResizingMask:NSTableColumnAutoresizingMask];
    [self.table addTableColumn:cn];
    [self.table addTableColumn:cv];
    [self.table setColumnAutoresizingStyle:NSTableViewLastColumnOnlyAutoresizingStyle];
    [self.table setDataSource:self];
    [self.table setDelegate:self];
    [self.table setFont:[NSFont fontWithName:@"Monaco" size:11]];
    [sl setDocumentView:self.table];
    [v addSubview:sl];

    /* Dessous, la valeur entière de la variable choisie. */
    NSScrollView *se = [[NSScrollView alloc] initWithFrame:NSMakeRect(10, 50, 584, 84)];
    [se setHasVerticalScroller:YES];
    [se setBorderType:NSBezelBorder];
    [se setAutoresizingMask:NSViewWidthSizable | NSViewMaxYMargin];
    self.valeur = [[NSTextView alloc] initWithFrame:[[se contentView] bounds]];
    [self.valeur setFont:[NSFont fontWithName:@"Monaco" size:11]];
    [self.valeur setAutoresizingMask:NSViewWidthSizable];
    [self.valeur setRichText:NO];
    [self.valeur setAutomaticQuoteSubstitutionEnabled:NO];
    [self.valeur setAutomaticDashSubstitutionEnabled:NO];
    [self.valeur setAutomaticTextReplacementEnabled:NO];
    [self.valeur setDelegate:self];
    [se setDocumentView:self.valeur];
    [v addSubview:se];

    /* Les mots et les touches du menu Debugger d'HyperCard, relevés sur la
     * capture du 26 novembre ; Trace n'y a pas de touche. */
    self.avancer = @[
        [self bouton:@"Step"       touche:@"s" geste:HC_DEBUG_PAS          x:10],
        [self bouton:@"Step Into"  touche:@"i" geste:HC_DEBUG_PAS_DEDANS   x:94],
        [self bouton:@"Trace"      touche:@""  geste:HC_DEBUG_TRACE        x:178],
        [self bouton:@"Trace Into" touche:@"t" geste:HC_DEBUG_TRACE_DEDANS x:262],
        [self bouton:@"Go"         touche:@"g" geste:HC_DEBUG_CONTINUE     x:346] ];
    self.abandon =
        [self bouton:@"Abort"      touche:@"a" geste:HC_DEBUG_ABANDON      x:430];
    /* PAUSE : actif pendant une trace seulement. Demandé par l'utilisatrice
     * le 27 novembre, « il manque un bouton pause pour trace » ; non mesuré
     * dans HyperCard. La trace s'arrête sur la ligne qui vient, comme à un
     * point rouge. */
    self.pause =
        [self bouton:@"Pause"      touche:@""  geste:-1                    x:514];
    [self.pause setAction:@selector(pauseTrace:)];
    [self.pause setEnabled:NO];
}

- (void)pauseTrace:(id)sender {
    (void)sender;
    if (self.enTrace) self.demande = HC_TRACE_PAUSE;
}

- (NSInteger)numberOfRowsInTableView:(NSTableView *)tv {
    (void)tv;
    return (NSInteger)[self.lignes count];
}

- (id)tableView:(NSTableView *)tv objectValueForTableColumn:(NSTableColumn *)col
            row:(NSInteger)r {
    (void)tv;
    if (r < 0 || r >= (NSInteger)[self.lignes count]) return @"";
    NSDictionary *l = self.lignes[(NSUInteger)r];
    if ([[col identifier] isEqualToString:@"nom"])
        return [l[@"globale"] boolValue]
            ? [@"global " stringByAppendingString:l[@"nom"]] : l[@"nom"];
    /* Une valeur de plusieurs lignes : la première, et la suite en bas. */
    NSString *val = l[@"val"];
    NSRange nl = [val rangeOfCharacterFromSet:[NSCharacterSet newlineCharacterSet]];
    return nl.location == NSNotFound ? val
        : [[val substringToIndex:nl.location] stringByAppendingString:@" …"];
}

- (void)montreValeurChoisie {
    NSInteger r = [self.table selectedRow];
    BOOL ok = r >= 0 && r < (NSInteger)[self.lignes count];
    [self.valeur setString:ok ? self.lignes[(NSUInteger)r][@"val"] : @""];
    [self.valeur setEditable:ok && !self.fige];
}

- (void)tableViewSelectionDidChange:(NSNotification *)n {
    (void)n;
    [self montreValeurChoisie];
}

/* Chaque frappe écrit la variable : Step ou Go repartent avec elle. */
- (void)textDidChange:(NSNotification *)n {
    (void)n;
    if (self.fige) return;
    NSInteger r = [self.table selectedRow];
    if (r < 0 || r >= (NSInteger)[self.lignes count]) return;
    NSMutableDictionary *l = self.lignes[(NSUInteger)r];
    NSString *t = [[self.valeur string] copy];
    if (hc_debug_variable_pose([l[@"nom"] UTF8String], [l[@"globale"] intValue],
                               [t UTF8String])) {
        l[@"val"] = t;
        [self.table reloadDataForRowIndexes:[NSIndexSet indexSetWithIndex:(NSUInteger)r]
                              columnIndexes:[NSIndexSet indexSetWithIndex:1]];
    }
}

/* Une valeur qui n'est pas un entier ne change rien : la case reprend la
 * valeur en vigueur. */
- (void)delaiChange:(id)sender {
    (void)sender;
    long n = 0;
    if (hcv_entier_strict([[self.delai stringValue] UTF8String], &n))
        hc_trace_delai_pose(n > 32767 ? 32767 : (n < 0 ? 0 : (int)n));
    [self.delai setIntValue:hc_trace_delai()];
}

- (void)geste:(id)sender {
    /* Pendant une trace, il n'y a pas de boucle modale à arrêter : Abort
     * se dit au noyau par la réponse de la ligne suivante. */
    if (self.enTrace) {
        if ([sender tag] == HC_DEBUG_ABANDON) self.demande = HC_TRACE_ABANDON;
        return;
    }
    /* La case lue avant de repartir : une valeur tapée sans Retour compte. */
    [self delaiChange:nil];
    [NSApp stopModalWithCode:[sender tag]];
}

- (int)attendSur:(Object *)o message:(const char *)message ligne:(int)ligne {
    return [self attendSur:o message:message ligne:ligne erreur:NO];
}

/* Pendant une TRACE : le panneau suit, sans attendre de geste. Les
 * boutons sont grisés — le script tourne ; Cmd-. l'interrompt. */
- (int)suisLaTrace:(Object *)o message:(const char *)message ligne:(int)ligne {
    [self construis];
    /* Le geste fait pendant l'attente de la ligne précédente. */
    int r = self.demande;
    self.demande = HC_TRACE_SUIT;
    if (r != HC_TRACE_SUIT) {
        self.enTrace = NO;
        [self.pause setEnabled:NO];
        return r;
    }
    self.enTrace = YES;
    for (NSButton *b in self.avancer) [b setEnabled:NO];
    [self.abandon setEnabled:YES];
    [self.pause setEnabled:YES];
    [self.delai setEnabled:NO];
    self.fige = YES;
    [self remplisPour:o message:message ligne:ligne erreur:NO];
    /* Clé, pour que Pause et Abort répondent au premier clic. */
    if (![self.panneau isVisible]) [self.panneau makeKeyAndOrderFront:nil];
    [self.panneau display];
    return HC_TRACE_SUIT;
}

- (void)finDeTrace {
    self.enTrace = NO;
    self.demande = HC_TRACE_SUIT;
    if (!self.panneau) return;
    [self.pause setEnabled:NO];
    [self.panneau orderOut:nil];
    [self.abandon setEnabled:YES];
}

- (void)remplisPour:(Object *)o message:(const char *)message ligne:(int)ligne
             erreur:(BOOL)erreur {
    /* La variable choisie reste choisie d'un pas à l'autre, si elle existe
     * encore : on suit une valeur en avançant. */
    NSString *choisie = nil;
    NSInteger r0 = [self.table selectedRow];
    if (r0 >= 0 && r0 < (NSInteger)[self.lignes count])
        choisie = self.lignes[(NSUInteger)r0][@"nom"];

    NSMutableArray *t = [NSMutableArray array];
    if (erreur)
        message = hc_debug_erreur_variables(hcv_debug_une_var, (__bridge void *)t);
    else
        hc_debug_variables(hcv_debug_une_var, (__bridge void *)t);
    self.lignes = t;
    [self.table reloadData];
    NSInteger sel = [t count] ? 0 : -1;
    if (choisie)
        for (NSUInteger i = 0; i < [t count]; i++)
            if ([t[i][@"nom"] caseInsensitiveCompare:choisie] == NSOrderedSame) {
                sel = (NSInteger)i;
                break;
            }
    if (sel >= 0)
        [self.table selectRowIndexes:[NSIndexSet indexSetWithIndex:(NSUInteger)sel]
                byExtendingSelection:NO];
    else
        [self.table deselectAll:nil];
    [self montreValeurChoisie];

    char d[1100];
    hc_describe(o, d, sizeof d);
    NSString *gest = (message && *message)
        ? [NSString stringWithFormat:@" — %@", hcv_texte(message)] : @"";
    [self.ou setStringValue:[NSString stringWithFormat:@"%@%@, line %d%@",
                             hcv_texte(d), gest, ligne, erreur ? @" (error)" : @""]];
}

- (int)attendSur:(Object *)o message:(const char *)message ligne:(int)ligne
          erreur:(BOOL)erreur {
    [self construis];
    self.enTrace = NO;
    self.demande = HC_TRACE_SUIT;
    [self.pause setEnabled:NO];
    for (NSButton *b in self.avancer) [b setEnabled:!erreur];
    [self.abandon setEnabled:YES];
    [self.delai setIntValue:hc_trace_delai()];
    [self.delai setEnabled:YES];
    self.fige = erreur;
    [self remplisPour:o message:message ligne:ligne erreur:erreur];

    /* À droite de la fenêtre du script, pour ne pas cacher la ligne. */
    for (HCEditionScript *x in gEditions)
        if (x.cible == o) {
            NSRect f = [x.panneau frame];
            [self.panneau setFrameTopLeftPoint:NSMakePoint(NSMaxX(f) + 8, NSMaxY(f))];
            /* Ramené dans l'écran si la fenêtre du script est déjà à droite. */
            NSScreen *ecran = [x.panneau screen] ?: [NSScreen mainScreen];
            [self.panneau setFrame:[self.panneau constrainFrameRect:[self.panneau frame]
                                                           toScreen:ecran]
                           display:NO];
            break;
        }
    [self.panneau makeKeyAndOrderFront:nil];
    NSModalResponse r = [NSApp runModalForWindow:self.panneau];
    [self.panneau orderOut:nil];
    if (r < HC_DEBUG_CONTINUE || r > HC_DEBUG_TRACE_DEDANS) return HC_DEBUG_ABANDON;
    return (int)r;
}

@end

/* Le script de l'objet, ouvert, la ligne fléchée en vert et visible : pour
 * une pause, une erreur, et chaque ligne d'une trace. */
static HCEditionScript *hcv_debug_montre_ligne(Object *o, int ligne, BOOL erreur)
{

    /* Le script de l'objet, ouvert sur la ligne : la fenêtre déjà ouverte si
     * elle existe, sinon une neuve. */
    HCEditionScript *ed = nil;
    for (HCEditionScript *x in gEditions)
        if (x.cible == o) { ed = x; break; }
    if (!ed) {
        /* Après une erreur, la ligne fautive encadrée en rouge, comme
         * « Script » ; la flèche verte s'y ajoute plus bas. */
        [gView editScriptOf:o atLine:erreur ? ligne : 0];
        for (HCEditionScript *x in gEditions)
            if (x.cible == o) ed = x;
    } else if (erreur && ed.vue) {
        hcv_encadre_ligne(ed.vue, ligne);
    }
    /* Une seule ligne courante à la fois : quand le pas change de script,
     * l'ancienne fenêtre perd sa flèche. */
    for (HCEditionScript *x in gEditions)
        if (x != ed && [x.vue isKindOfClass:[HCScriptView class]])
            ((HCScriptView *)x.vue).ligneCourante = 0;
    if ([ed.vue isKindOfClass:[HCScriptView class]]) {
        HCScriptView *sv = (HCScriptView *)ed.vue;
        sv.ligneCourante = ligne;
        NSRange r = hcv_plage_de_ligne([sv string], ligne);
        if (r.location != NSNotFound) [sv scrollRangeToVisible:r];
        /* Après le défilement, et pas avant : la marge entière, avec la
         * flèche — voir HCLignesRegle, initAvecVue:. */
        [[[sv enclosingScrollView] verticalRulerView] setNeedsDisplay:YES];
    }
    [ed.panneau orderFront:nil];
    /* Tout de suite, et non au prochain tour de boucle : la boucle modale qui
     * suit dessinerait bien, mais la flèche doit être là quand le panneau
     * s'ouvre. La carte aussi, telle que le script l'a laissée. */
    [ed.panneau display];
    [gView display];
    return ed;
}

static int hcv_debogueur_montre(Object *o, const char *message, int ligne,
                                BOOL erreur)
{
    HCEditionScript *ed = hcv_debug_montre_ligne(o, ligne, erreur);
    if (!gDebogueur) gDebogueur = [[HCDebogueur alloc] init];
    int geste = [gDebogueur attendSur:o message:message ligne:ligne erreur:erreur];

    /* La flèche suit le pas ; quand on repart librement, elle s'efface. */
    if ((geste == HC_DEBUG_CONTINUE || geste == HC_DEBUG_ABANDON) &&
        [ed.vue isKindOfClass:[HCScriptView class]])
        ((HCScriptView *)ed.vue).ligneCourante = 0;
    return geste;
}

static int cocoa_debug_pause(Object *o, const char *message, int ligne)
{
    if (!gView || !o) return HC_DEBUG_CONTINUE;
    return hcv_debogueur_montre(o, message, ligne, NO);
}

/* Une ligne de TRACE : la flèche avance, le panneau suit, sans attendre.
 * Objet nul : la trace est finie, la flèche s'efface et le panneau se
 * retire. */
/* UN CLIC DANS LE PANNEAU PENDANT UNE TRACE.
 *
 * Les clics ne sont pas distribués pendant qu'un script tourne (voir
 * cocoa_idle_corps et docs/mesures/reentrance.txt) : le bouton Pause ne
 * recevrait le sien qu'une fois la trace finie. hcv_guette_cmd_point le
 * sort donc de la file et le confie ici ; on regarde sous quel bouton il
 * est tombé. Tout clic dans le panneau est pris — le remettre en file le
 * livrerait après la trace, à contretemps. */
static BOOL hcv_trace_clic(NSEvent *e)
{
    if (!gDebogueur || !gDebogueur.enTrace || [e window] != gDebogueur.panneau)
        return NO;
    if ([e type] == NSEventTypeLeftMouseDown) {
        NSView *v = [gDebogueur.panneau contentView];
        NSPoint p = [v convertPoint:[e locationInWindow] fromView:nil];
        if (NSPointInRect(p, [gDebogueur.pause frame]))
            gDebogueur.demande = HC_TRACE_PAUSE;
        else if (NSPointInRect(p, [gDebogueur.abandon frame]))
            gDebogueur.demande = HC_TRACE_ABANDON;
    }
    return YES;
}

static void hcv_trace_efface(void)
{
    for (HCEditionScript *x in gEditions)
        if ([x.vue isKindOfClass:[HCScriptView class]])
            ((HCScriptView *)x.vue).ligneCourante = 0;
    [gDebogueur finDeTrace];
}

static int cocoa_debug_trace(Object *o, const char *message, int ligne)
{
    if (!gView) return HC_TRACE_SUIT;
    if (!o) { hcv_trace_efface(); return HC_TRACE_SUIT; }
    if (!gDebogueur) gDebogueur = [[HCDebogueur alloc] init];
    /* Abort : le script s'arrête, la flèche et le panneau s'en vont. Pause :
     * la pause qui suit montre elle-même la ligne. */
    int r = [gDebogueur suisLaTrace:o message:message ligne:ligne];
    if (r == HC_TRACE_ABANDON) { hcv_trace_efface(); return r; }
    if (r == HC_TRACE_PAUSE) return r;
    hcv_debug_montre_ligne(o, ligne, NO);
    return HC_TRACE_SUIT;
}

/* ═══ LE MESSAGE WATCHER (la 1.1) ════════════════════════════════════════
 *
 * MESURÉ DANS HYPERCARD (Basilisk II), sur une capture de l'utilisatrice le
 * 26 novembre : une petite fenêtre « Message Watcher », deux cases en tête,
 * « Hide unused messages » (cochée sur la capture) et « Hide idle » (non
 * cochée), et dessous la liste des messages, un par ligne — « mouseUp ».
 *
 * Le noyau signale chaque message deux fois (message_vu, hc_core.h) : au
 * départ, où on le range — avant ceux que son gestionnaire enverra —, et au
 * retour, où l'on apprend si quelqu'un l'a pris. « Hide unused messages »
 * cache ceux que personne n'a pris ; « Hide idle », le message idle.
 *
 * Fenêtre FERMÉE, le rappel rend la main tout de suite : idle part sans
 * cesse, et rien ne doit coûter quand personne ne regarde.
 *
 * NON MESURÉ, et écrit comme tel :
 *   - le retrait des messages imbriqués (deux espaces par niveau ici) ;
 *   - si HyperCard montre les appels de fonction (ici, oui) ;
 *   - si HyperCard montre les commandes intégrées, « put », « go », qu'il
 *     envoie aussi comme messages (HC ne les envoie pas : absentes) ;
 *   - l'état des cases à la première ouverture (ici, celui de la capture) ;
 *   - la place de la commande dans les menus : HyperCard l'a dans son menu
 *     Debugger, HC dans le menu Tools.
 *
 * Compilé par la CI, joué DANS HC (l'application) par l'utilisatrice. */
@interface HCMessageVu : NSObject
@property (nonatomic) int ident;
@property (nonatomic) int prof;
@property (nonatomic) int pris;                 /* -1 : pas encore revenu */
@property (nonatomic, strong) NSString *nom;
@end
@implementation HCMessageVu
@end

#define HCV_MW_MAX 500                          /* au-delà, les plus anciens partent */

static NSPanel  *gMWPanel = nil;
static NSButton *gMWCacheInutiles = nil;
static NSButton *gMWCacheIdle = nil;
static NSTextView *gMWTexte = nil;
static NSMutableArray<HCMessageVu *> *gMWListe = nil;
static NSTimeInterval gMWDernier = 0;
static BOOL gMWPrevu = NO;

@interface HCMessageWatcherCible : NSObject
@end
static HCMessageWatcherCible *gMWCible = nil;

static void hcv_mw_dessine(void)
{
    gMWPrevu = NO;
    if (!gMWPanel || ![gMWPanel isVisible]) return;
    BOOL sansInutiles = [gMWCacheInutiles state] == NSControlStateValueOn;
    BOOL sansIdle     = [gMWCacheIdle state] == NSControlStateValueOn;
    NSMutableString *t = [NSMutableString string];
    for (HCMessageVu *m in gMWListe) {
        if (sansInutiles && m.pris == 0) continue;
        if (sansIdle && [m.nom caseInsensitiveCompare:@"idle"] == NSOrderedSame)
            continue;
        for (int i = 0; i < m.prof && i < 40; i++) [t appendString:@"  "];
        [t appendString:m.nom];
        [t appendString:@"\n"];
    }
    [gMWTexte setString:t];
    [gMWTexte scrollRangeToVisible:NSMakeRange([t length], 0)];
    [gMWTexte display];
    gMWDernier = [NSDate timeIntervalSinceReferenceDate];
}

@implementation HCMessageWatcherCible
- (void)redessine:(id)x { (void)x; hcv_mw_dessine(); }
- (void)caseChangee:(id)x { (void)x; hcv_mw_dessine(); }
@end

/* Au plus dix fois par seconde pendant qu'un script tourne ; le reste au
 * prochain tour de la boucle d'événements, quand le script a fini. */
static void hcv_mw_plus_tard(void)
{
    NSTimeInterval now = [NSDate timeIntervalSinceReferenceDate];
    if (now - gMWDernier >= 0.1) { hcv_mw_dessine(); return; }
    if (gMWPrevu) return;
    gMWPrevu = YES;
    [gMWCible performSelector:@selector(redessine:) withObject:nil afterDelay:0.1];
}

static void cocoa_message_vu(int ident, const char *message, Object *cible,
                             int prof, int pris)
{
    (void)cible;
    if (!gMWPanel || ![gMWPanel isVisible] || !message) return;
    if (pris < 0) {
        HCMessageVu *m = [[HCMessageVu alloc] init];
        m.ident = ident;
        m.prof = prof;
        m.pris = -1;
        m.nom = hcv_texte(message);
        [gMWListe addObject:m];
        if ([gMWListe count] > HCV_MW_MAX)
            [gMWListe removeObjectsInRange:NSMakeRange(0, [gMWListe count] - HCV_MW_MAX)];
    } else {
        /* Du plus récent au plus ancien : le retour suit de près le départ. */
        for (NSInteger i = (NSInteger)[gMWListe count] - 1; i >= 0; i--)
            if (gMWListe[(NSUInteger)i].ident == ident) {
                gMWListe[(NSUInteger)i].pris = pris;
                break;
            }
    }
    hcv_mw_plus_tard();
}

static void hcv_mw_installe(void)
{
    if (gMWPanel) return;
    gMWListe = [NSMutableArray array];
    gMWCible = [[HCMessageWatcherCible alloc] init];
    gMWPanel = [[NSPanel alloc]
        initWithContentRect:NSMakeRect(40, 140, 280, 220)
                  styleMask:(NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                             NSWindowStyleMaskResizable | NSWindowStyleMaskUtilityWindow)
                    backing:NSBackingStoreBuffered
                      defer:NO];
    [gMWPanel setTitle:@"Message Watcher"];
    [gMWPanel setReleasedWhenClosed:NO];
    [gMWPanel setFloatingPanel:YES];
    [gMWPanel setHidesOnDeactivate:YES];
    NSView *v = [gMWPanel contentView];

    gMWCacheInutiles = [NSButton checkboxWithTitle:@"Hide unused messages"
                                            target:gMWCible
                                            action:@selector(caseChangee:)];
    [gMWCacheInutiles setFrame:NSMakeRect(6, 196, 172, 20)];
    [gMWCacheInutiles setState:NSControlStateValueOn];
    [gMWCacheInutiles setAutoresizingMask:NSViewMinYMargin];
    [v addSubview:gMWCacheInutiles];

    gMWCacheIdle = [NSButton checkboxWithTitle:@"Hide idle"
                                        target:gMWCible
                                        action:@selector(caseChangee:)];
    [gMWCacheIdle setFrame:NSMakeRect(180, 196, 96, 20)];
    [gMWCacheIdle setState:NSControlStateValueOff];
    [gMWCacheIdle setAutoresizingMask:NSViewMinYMargin];
    [v addSubview:gMWCacheIdle];

    NSScrollView *sc = [[NSScrollView alloc] initWithFrame:NSMakeRect(0, 0, 280, 192)];
    [sc setHasVerticalScroller:YES];
    [sc setAutoresizingMask:NSViewWidthSizable | NSViewHeightSizable];
    gMWTexte = [[NSTextView alloc] initWithFrame:[[sc contentView] bounds]];
    [gMWTexte setEditable:NO];
    [gMWTexte setFont:[NSFont fontWithName:@"Monaco" size:10]];
    [gMWTexte setAutoresizingMask:NSViewWidthSizable];
    [sc setDocumentView:gMWTexte];
    [v addSubview:sc];
}

/* Montrer ou cacher : le menu Tools, et « show window "Message Watcher" ». */
static void hcv_mw_montre(BOOL oui)
{
    if (oui) {
        hcv_mw_installe();
        [gMWPanel orderFront:nil];
        hcv_mw_dessine();
    } else if (gMWPanel) {
        [gMWPanel orderOut:nil];
    }
}

/* ═══ LA PALETTE NAVIGATOR ════════════════════════════════════════════════
 *
 * « palette navigator » : la palette d'HyperCard 2, son dessin au point
 * près (hc_navigator.h, relevé sur une capture d'HyperCard) et ses onze
 * boutons. Le noyau ne tient aucun état de fenêtre : il pose ses questions
 * par le rappel `fenetre` (hc_core.h), servi ici par cocoa_fenetre.
 *
 * UN BOUTON EXÉCUTE SA LIGNE DE « the commands » comme si on la tapait dans
 * la boîte de messages — hc_do, le même chemin que messageBoxEntered. La
 * ligne est un doMenu : le noyau sert les flèches, Back et Home, et passe
 * les autres à cocoa_do_menu.
 *
 * LA FENÊTRE EST DESSINÉE ENTIÈRE, barre de titre comprise : une fenêtre
 * sans bord d'AppKit, qu'on déplace en la saisissant par sa barre et qu'on
 * ferme par sa case, comme la petite fenêtre d'HyperCard. Une barre de titre
 * de macOS l'aurait doublée.
 *
 * NON MESURÉ, et écrit comme tel :
 *   - l'inversion du bouton sous le doigt : c'est le geste des boutons du
 *     Mac, pas un relevé de la palette ;
 *   - « the loc of window "Navigator" » et le point de « palette nom, point »
 *     désignent ici le coin haut-gauche du CONTENU, sous la barre de titre,
 *     comme les fenêtres du Toolbox ; HyperCard n'a pas été mesuré ;
 *   - « the hilitedButton » se dessine inversé, comme un bouton enfoncé ;
 *   - l'identifiant de la fenêtre est le numéro de fenêtre de macOS. */
#include "hc_navigator.h"
#include "hc_palettes.h"

/* Le coin du contenu dans le dessin : sous la barre de titre, après le bord. */
#define NAV_CONTENU_G 1
#define NAV_CONTENU_H (NAV_TITRE_BAS + 1)

static NSPanel  *gNavPanel     = nil;   /* créée à la première ouverture */
static BOOL      gNavOuverte   = NO;    /* fermée : la fenêtre n'existe plus */
static BOOL      gNavMontree   = NO;    /* hide window la garde, cachée */
static int       gNavHilite    = 0;     /* the hilitedButton ; 0 : aucun */
static int       gNavId        = 0;
static NSString *gNavCommandes = nil;   /* nil : celles d'HyperCard */

static BOOL nav_dans(NavRect r, int x, int y)
{
    return x >= r.g && x <= r.d && y >= r.h && y <= r.b;
}

/* Ce qui est sous ce point de la palette : 1 à 11 un bouton, -1 la case de
 * fermeture, 0 rien. */
static int nav_cible(int x, int y)
{
    if (nav_dans(NAV_FERMETURE, x, y)) return -1;
    for (int i = 0; i < NAV_NBOUTONS; i++)
        if (nav_dans(NAV_BOUTONS[i], x, y)) return i + 1;
    return 0;
}

static NSString *nav_commandes(void)
{
    return gNavCommandes ? gNavCommandes : hcv_texte(NAV_COMMANDES);
}

/* La hauteur de l'écran qui porte la barre de menus : HyperCard compte ses
 * y depuis son HAUT, AppKit depuis son bas. */
static CGFloat nav_h0(void)
{
    NSArray<NSScreen *> *ecrans = [NSScreen screens];
    return [ecrans count] ? NSMaxY([ecrans[0] frame]) : 0;
}

/* Le coin du contenu, en coordonnées d'écran d'HyperCard. */
static void nav_loc(int *g, int *h)
{
    NSRect f = [gNavPanel frame];
    *g = (int)lround(NSMinX(f)) + NAV_CONTENU_G;
    *h = (int)lround(nav_h0() - NSMaxY(f)) + NAV_CONTENU_H;
}

static void nav_place(int g, int h)
{
    [gNavPanel setFrameTopLeftPoint:
        NSMakePoint((CGFloat)(g - NAV_CONTENU_G),
                    nav_h0() - (CGFloat)(h - NAV_CONTENU_H))];
}

static void nav_ferme(BOOL parLaCase);

@interface HCNavigatorVue : NSView
@end

@implementation HCNavigatorVue {
    int _presse;    /* sous le doigt : comme nav_cible, 0 si rien */
}

- (BOOL)isFlipped { return YES; }
- (BOOL)acceptsFirstMouse:(NSEvent *)e { (void)e; return YES; }

- (void)drawRect:(NSRect)sale {
    (void)sale;
    NSBitmapImageRep *rep = [[NSBitmapImageRep alloc]
        initWithBitmapDataPlanes:NULL pixelsWide:NAV_LARGEUR pixelsHigh:NAV_HAUTEUR
                   bitsPerSample:8 samplesPerPixel:1 hasAlpha:NO isPlanar:NO
                  colorSpaceName:NSDeviceWhiteColorSpace
                     bytesPerRow:0 bitsPerPixel:8];
    unsigned char *px = [rep bitmapData];
    if (!px) return;
    NSInteger ligne = [rep bytesPerRow];
    for (int y = 0; y < NAV_HAUTEUR; y++) {
        for (int x = 0; x < NAV_LARGEUR; x++) {
            BOOL noir = NAV_DESSIN[y][x] == '#';
            int c = nav_cible(x, y);
            if (c != 0 && (c == _presse || c == gNavHilite)) noir = !noir;
            px[y * ligne + x] = noir ? 0 : 255;
        }
    }
    [[NSGraphicsContext currentContext]
        setImageInterpolation:NSImageInterpolationNone];
    [rep drawInRect:[self bounds] fromRect:NSZeroRect
          operation:NSCompositingOperationCopy fraction:1.0
     respectFlipped:YES hints:nil];
}

/* Un bouton du Mac : inversé tant que le doigt est dessus, et il n'agit
 * qu'au relâcher DEDANS. Ailleurs, la barre de titre déplace la palette. */
- (void)mouseDown:(NSEvent *)e {
    NSPoint p = [self convertPoint:[e locationInWindow] fromView:nil];
    int cible = nav_cible((int)floor(p.x), (int)floor(p.y));
    if (cible == 0) {
        if (p.y <= NAV_TITRE_BAS) [[self window] performWindowDragWithEvent:e];
        return;
    }
    BOOL dedans = YES;
    _presse = cible;
    [self display];
    for (;;) {
        NSEvent *s = [[self window] nextEventMatchingMask:
                          NSEventMaskLeftMouseDragged | NSEventMaskLeftMouseUp];
        NSPoint q = [self convertPoint:[s locationInWindow] fromView:nil];
        dedans = nav_cible((int)floor(q.x), (int)floor(q.y)) == cible;
        if ([s type] == NSEventTypeLeftMouseUp) break;
        int voulu = dedans ? cible : 0;
        if (voulu != _presse) { _presse = voulu; [self display]; }
    }
    _presse = 0;
    [self display];
    if (!dedans) return;
    if (cible < 0) { nav_ferme(YES); return; }

    NSArray<NSString *> *lignes =
        [nav_commandes() componentsSeparatedByString:@"\n"];
    if ((NSUInteger)cible > [lignes count]) return;
    NSString *cmd = lignes[(NSUInteger)cible - 1];
    if ([cmd length] == 0) return;
    hc_do([cmd UTF8String]);
    [gView applyStackSize];
    [gView updateWindowTitle];
    [gView setNeedsDisplay:YES];
}

@end

static void nav_ouvre(const char *point)
{
    if (!gNavPanel) {
        gNavPanel = [[NSPanel alloc]
            initWithContentRect:NSMakeRect(0, 0, NAV_LARGEUR, NAV_HAUTEUR)
                      styleMask:(NSWindowStyleMaskBorderless |
                                 NSWindowStyleMaskNonactivatingPanel)
                        backing:NSBackingStoreBuffered defer:NO];
        [gNavPanel setFloatingPanel:YES];
        [gNavPanel setBecomesKeyOnlyIfNeeded:YES];
        [gNavPanel setHidesOnDeactivate:YES];
        [gNavPanel setReleasedWhenClosed:NO];
        [gNavPanel setHasShadow:NO];     /* le dessin porte la sienne */
        [gNavPanel setExcludedFromWindowsMenu:YES];
        [gNavPanel setContentView:[[HCNavigatorVue alloc]
            initWithFrame:NSMakeRect(0, 0, NAV_LARGEUR, NAV_HAUTEUR)]];
        gNavId = (int)[gNavPanel windowNumber];
        if (gNavId <= 0) gNavId = 1;
    }
    /* Le point est compté depuis le coin de la CARTE ; sans lui, 10,20,
     * selon Jeanne DeVoto. Une palette déjà ouverte ne bouge que si l'on
     * donne un point. */
    int px = 10, py = 20;
    BOOL donne = point && sscanf(point, "%d,%d", &px, &py) == 2;
    if (donne || !gNavOuverte) {
        int cg = 0, ch = 0;
        const char *coin = cocoa_global_get("card window topLeft");
        if (!coin || sscanf(coin, "%d,%d", &cg, &ch) != 2) { cg = 0; ch = 0; }
        nav_place(cg + px, ch + py);
    }
    /* « the windows » liste les fenêtres qui ont un titre : la palette n'en
     * porte un que tant qu'elle existe. */
    [gNavPanel setTitle:@"Navigator"];
    gNavOuverte = YES;
    gNavMontree = YES;
    [gNavPanel orderFront:nil];
    [[gNavPanel contentView] setNeedsDisplay:YES];
}

static void nav_ferme(BOOL parLaCase)
{
    if (!gNavPanel || !gNavOuverte) return;
    [gNavPanel orderOut:nil];
    [gNavPanel setTitle:@""];
    gNavOuverte = NO;
    gNavMontree = NO;
    if (parLaCase) {
        hc_palette_fermee("Navigator", gNavId);
        [gView updateWindowTitle];
        [gView setNeedsDisplay:YES];
    }
}

static int nav_lit(const char *prop, char *out, int outlen)
{
    if (!out || outlen <= 0) return -1;
    int g, h;
    nav_loc(&g, &h);
    if (!strcasecmp(prop, "name"))          snprintf(out, (size_t)outlen, "Navigator");
    else if (!strcasecmp(prop, "id"))       snprintf(out, (size_t)outlen, "%d", gNavId);
    else if (!strcasecmp(prop, "buttonCount"))
                                            snprintf(out, (size_t)outlen, "%d", NAV_NBOUTONS);
    else if (!strcasecmp(prop, "hilitedButton"))
                                            snprintf(out, (size_t)outlen, "%d", gNavHilite);
    else if (!strcasecmp(prop, "commands")) snprintf(out, (size_t)outlen, "%s",
                                                     [nav_commandes() UTF8String]);
    else if (!strcasecmp(prop, "visible"))  snprintf(out, (size_t)outlen, "%s",
                                                     gNavMontree ? "true" : "false");
    else if (!strcasecmp(prop, "loc") || !strcasecmp(prop, "location") ||
             !strcasecmp(prop, "topLeft"))
                                            snprintf(out, (size_t)outlen, "%d,%d", g, h);
    else if (!strcasecmp(prop, "rect") || !strcasecmp(prop, "rectangle"))
        snprintf(out, (size_t)outlen, "%d,%d,%d,%d", g, h,
                 g + NAV_LARGEUR - NAV_CONTENU_G, h + NAV_HAUTEUR - NAV_CONTENU_H);
    else return -1;
    return 1;
}

static int nav_pose(const char *prop, const char *val)
{
    if (!val) val = "";
    if (!strcasecmp(prop, "hilitedButton")) {
        gNavHilite = atoi(val);
        [[gNavPanel contentView] setNeedsDisplay:YES];
        return 1;
    }
    if (!strcasecmp(prop, "commands")) {
        gNavCommandes = hcv_texte(val);
        return 1;
    }
    if (!strcasecmp(prop, "visible")) {
        gNavMontree = !strcasecmp(val, "true");
        if (gNavMontree) [gNavPanel orderFront:nil];
        else             [gNavPanel orderOut:nil];
        return 1;
    }
    if (!strcasecmp(prop, "loc") || !strcasecmp(prop, "location") ||
        !strcasecmp(prop, "topLeft")) {
        int g, h;
        if (sscanf(val, "%d,%d", &g, &h) != 2) return -1;
        nav_place(g, h);
        return 1;
    }
    return -1;
}

/* ═══ LES PALETTES DES PILES ══════════════════════════════════════════════
 *
 * « palette "QSJColor" » : une PLTE et sa PICT, venues avec une pile d'Apple
 * (hc_palettes.h). Le noyau tient l'état, les boutons et l'image ; ceci n'est
 * que la fenêtre, dessinée entière comme la Navigator ci-dessus, et pour la
 * même raison.
 *
 * NON MESURÉ, et écrit comme tel : la hauteur de la barre et ses rayures, et
 * le lettrage du nom quand la palette en porte un. */
static NSMutableDictionary<NSNumber *, NSPanel *> *gPalettes;

@interface HCPaletteVue : NSView
@property (nonatomic) int ident, barre;       /* barre : sa hauteur, bord compris */
@property (nonatomic, copy) NSString *nom;    /* nil : sans titre */
@end

@implementation HCPaletteVue {
    int  _presse;        /* le bouton sous le doigt, 0 si aucun */
    BOOL _surLaCase;
    id   _guet;
}

- (BOOL)isFlipped { return YES; }
- (BOOL)acceptsFirstMouse:(NSEvent *)e { (void)e; return YES; }

/* Le coin du CONTENU, en coordonnées d'écran d'HyperCard : le noyau le rend
 * à « the loc of window ». */
- (void)viewDidMoveToWindow {
    if (_guet) [[NSNotificationCenter defaultCenter] removeObserver:_guet];
    _guet = nil;
    NSWindow *w = [self window];
    if (!w) return;
    int ident = self.ident, barre = self.barre;
    _guet = [[NSNotificationCenter defaultCenter]
        addObserverForName:NSWindowDidMoveNotification object:w queue:nil
                usingBlock:^(NSNotification *n) {
        NSRect f = [(NSWindow *)[n object] frame];
        hc_palette_bouge(ident, (int)lround(NSMinX(f)) + 1,
                         (int)lround(nav_h0() - NSMaxY(f)) + barre);
    }];
}

- (void)dealloc {
    if (_guet) [[NSNotificationCenter defaultCenter] removeObserver:_guet];
}

- (NSRect)laCase { return NSMakeRect(6, floor((self.barre - 8) / 2.0), 7, 7); }

- (void)drawRect:(NSRect)sale {
    (void)sale;
    CGFloat L = NSWidth([self bounds]) - 1, H = NSHeight([self bounds]) - 1;
    [[NSColor blackColor] setFill];
    NSRectFill(NSMakeRect(0, 0, L, H));                  /* le bord */
    NSRectFill(NSMakeRect(1, 1, L, H));                  /* l'ombre */
    [[NSColor whiteColor] setFill];
    NSRectFill(NSMakeRect(1, 1, L - 2, self.barre - 2));
    [[NSColor blackColor] setFill];
    for (CGFloat y = 3; y < self.barre - 2; y += 2)
        NSRectFill(NSMakeRect(2, y, L - 4, 1));
    NSRect c = [self laCase];
    [[NSColor whiteColor] setFill];
    NSRectFill(NSInsetRect(c, -1, 0));
    [[NSColor blackColor] setFill];
    NSRectFill(c);
    if (!_surLaCase) {
        [[NSColor whiteColor] setFill];
        NSRectFill(NSInsetRect(c, 1, 1));
    }
    if (self.nom) {
        NSDictionary *a = @{ NSFontAttributeName: [NSFont systemFontOfSize:9],
                             NSForegroundColorAttributeName: [NSColor blackColor] };
        NSSize t = [self.nom sizeWithAttributes:a];
        CGFloat x = floor((L - t.width) / 2);
        [[NSColor whiteColor] setFill];
        NSRectFill(NSMakeRect(x - 4, 1, t.width + 8, self.barre - 2));
        [self.nom drawAtPoint:NSMakePoint(x, floor((self.barre - t.height) / 2))
               withAttributes:a];
    }

    int l = (int)L - 2, h = (int)H - self.barre - 1;
    if (l <= 0 || h <= 0) return;
    NSMutableData *rvb = [NSMutableData dataWithLength:(NSUInteger)l * (NSUInteger)h * 3];
    if (!rvb || !hc_palette_image(self.ident, _presse, [rvb mutableBytes])) return;
    NSBitmapImageRep *rep = [[NSBitmapImageRep alloc]
        initWithBitmapDataPlanes:NULL pixelsWide:l pixelsHigh:h
                   bitsPerSample:8 samplesPerPixel:3 hasAlpha:NO isPlanar:NO
                  colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:0 bitsPerPixel:0];
    unsigned char *px = [rep bitmapData];
    if (!px) return;
    for (int y = 0; y < h; y++)
        memcpy(px + y * [rep bytesPerRow],
               (const unsigned char *)[rvb bytes] + (size_t)y * (size_t)l * 3, (size_t)l * 3);
    [[NSGraphicsContext currentContext] setImageInterpolation:NSImageInterpolationNone];
    [rep drawInRect:NSMakeRect(1, self.barre, l, h) fromRect:NSZeroRect
          operation:NSCompositingOperationCopy fraction:1.0 respectFlipped:YES hints:nil];
}

/* Ce qui est sous ce point : 1 à n un bouton, -1 la case, 0 rien. */
- (int)cible:(NSPoint)p {
    if (NSPointInRect(p, NSInsetRect([self laCase], -2, -2))) return -1;
    if (p.y < self.barre) return 0;
    return hc_palette_sous(self.ident, (int)floor(p.x) - 1, (int)floor(p.y) - self.barre);
}

- (void)mouseDown:(NSEvent *)e {
    NSPoint p = [self convertPoint:[e locationInWindow] fromView:nil];
    int cible = [self cible:p];
    if (cible == 0) {
        if (p.y < self.barre) [[self window] performWindowDragWithEvent:e];
        return;
    }
    BOOL dedans = YES;
    for (;;) {
        _presse = dedans && cible > 0 ? cible : 0;
        _surLaCase = dedans && cible < 0;
        [self display];
        NSEvent *s = [[self window] nextEventMatchingMask:
                          NSEventMaskLeftMouseDragged | NSEventMaskLeftMouseUp];
        dedans = [self cible:[self convertPoint:[s locationInWindow] fromView:nil]] == cible;
        if ([s type] == NSEventTypeLeftMouseUp) break;
    }
    _presse = 0;
    _surLaCase = NO;
    [self display];
    if (!dedans) return;
    /* Le script peut fermer cette palette : rien de `self` après l'appel. */
    int ident = self.ident;
    if (cible < 0) hc_palette_case(ident);
    else           hc_palette_clic(ident, cible);
    [gView applyStackSize];
    [gView updateWindowTitle];
    [gView setNeedsDisplay:YES];
}

@end

static void cocoa_pal_montre(int id, const char *nom, int titre, int x, int y,
                             int l, int h, int visible)
{
    if (!gPalettes) gPalettes = [NSMutableDictionary dictionary];
    NSPanel *w = gPalettes[@(id)];
    int barre = titre ? 14 : 11;
    if (!w) {
        NSRect r = NSMakeRect(0, 0, l + 3, h + barre + 2);
        w = [[NSPanel alloc] initWithContentRect:r
                                       styleMask:(NSWindowStyleMaskBorderless |
                                                  NSWindowStyleMaskNonactivatingPanel)
                                         backing:NSBackingStoreBuffered defer:NO];
        [w setFloatingPanel:YES];
        [w setBecomesKeyOnlyIfNeeded:YES];
        [w setHidesOnDeactivate:YES];
        [w setReleasedWhenClosed:NO];
        [w setHasShadow:NO];
        [w setExcludedFromWindowsMenu:YES];
        HCPaletteVue *v = [[HCPaletteVue alloc] initWithFrame:r];
        v.ident = id;
        v.barre = barre;
        v.nom = titre ? hcv_texte(nom ? nom : "") : nil;
        [w setContentView:v];
        [w setTitle:hcv_texte(nom ? nom : "")];
        gPalettes[@(id)] = w;
    }
    [w setFrameTopLeftPoint:NSMakePoint((CGFloat)(x - 1), nav_h0() - (CGFloat)(y - barre))];
    if (visible) [w orderFront:nil];
    else         [w orderOut:nil];
    [[w contentView] setNeedsDisplay:YES];
}

static void cocoa_pal_redessine(int id)
{
    [[gPalettes[@(id)] contentView] setNeedsDisplay:YES];
}

static void cocoa_pal_ferme(int id)
{
    NSPanel *w = gPalettes[@(id)];
    if (!w) return;
    [w orderOut:nil];
    [w setTitle:@""];
    [gPalettes removeObjectForKey:@(id)];
}

/* LES FENÊTRES D'HYPERCARD LUI-MÊME : « tool window », « pattern window »,
 * « message window », « scroll window » — dont les noms, chez HyperCard comme
 * ici, sont « Tools », « Patterns », « Message » et « Scroll ». Le noyau traduit les mots-clés.
 *
 * Venues de la démonstration « Run the Script » de « HyperTalk Reference »,
 * qui lit leur visible et leur loc, les cache pour jouer son exemple, puis
 * les remet. Elles existent toujours : la palette des motifs, créée à la
 * demande, se crée si on la montre ou la déplace.
 *
 * LA LOC EST LE COIN HAUT-GAUCHE DU CONTENU, en coordonnées de l'écran de la
 * barre de menus, y vers le bas — comme la Navigator. La valeur exacte
 * qu'HyperCard rend pour ces palettes n'est PAS MESURÉE ; ce qui compte pour
 * la démonstration est qu'une loc relue se repose au même endroit. */
/* ═══ LA PALETTE SCROLL ═══════════════════════════════════════════════════
 *
 * Go ▸ Scroll : la palette entière est la carte, et le rectangle dedans la
 * partie visible ; on le tire à la souris pour faire défiler. Dit ainsi par
 * l'utilisatrice, de mémoire d'HyperCard, le 24 décembre (docs/mesures/
 * scroll.txt, le non-mesuré compris). Demandée par elle le même jour, pour
 * les grandes cartes de New Stack.
 *
 * Une carte qui tient dans sa fenêtre s'y montre entière : le rectangle
 * occupe alors toute la palette, et rien ne bouge.
 *
 * NON MESURÉ : son allure exacte, la carte qui suit PENDANT le geste, et si
 * tirer le bord du rectangle rétrécissait la fenêtre — HC a sa poignée pour cela. */
#define SCROLL_COTE 128            /* le plus grand côté de la palette */

@interface HCScrollVue : NSView
@end

@implementation HCScrollVue {
    NSPoint _prise;                /* du doigt au coin du rectangle, en carte */
}

- (BOOL)isFlipped { return YES; }
- (BOOL)isOpaque  { return YES; }
- (BOOL)acceptsFirstMouse:(NSEvent *)e { (void)e; return YES; }

/* Points de carte par point de palette. */
- (CGFloat)rapport {
    CGFloat l = NSWidth([self bounds]);
    return (gView && l > 0) ? NSWidth([gView bounds]) / l : 1;
}

- (void)drawRect:(NSRect)sale {
    (void)sale;
    [[NSColor colorWithCalibratedWhite:0.75 alpha:1] setFill];
    NSRectFill([self bounds]);
    if (!gView) return;
    CGFloat k = [self rapport];
    NSRect v = hcv_visible(gView);
    NSRect r = NSIntegralRect(NSMakeRect(NSMinX(v) / k, NSMinY(v) / k,
                                         NSWidth(v) / k, NSHeight(v) / k));
    r = NSIntersectionRect(r, [self bounds]);
    [[NSColor whiteColor] setFill];
    NSRectFill(r);
    [[NSColor blackColor] setFill];
    NSFrameRect(r);
}

- (NSPoint)carteDe:(NSEvent *)e {
    NSPoint p = [self convertPoint:[e locationInWindow] fromView:nil];
    CGFloat k = [self rapport];
    return NSMakePoint(p.x * k, p.y * k);
}

- (void)poseSous:(NSPoint)p {
    hcv_defile_a(gView, p.x - _prise.x, p.y - _prise.y);
    [self setNeedsDisplay:YES];
}

- (void)mouseDown:(NSEvent *)e {
    if (!gView) return;
    NSPoint p = [self carteDe:e];
    NSRect v = hcv_visible(gView);
    /* Hors du rectangle : il vient se centrer sous la souris. */
    _prise = NSPointInRect(p, v)
        ? NSMakePoint(p.x - NSMinX(v), p.y - NSMinY(v))
        : NSMakePoint(NSWidth(v) / 2, NSHeight(v) / 2);
    [self poseSous:p];
}

- (void)mouseDragged:(NSEvent *)e { [self poseSous:[self carteDe:e]]; }

- (void)defile:(NSNotification *)n { (void)n; [self setNeedsDisplay:YES]; }

@end

/* La palette prend la forme de la carte active, son coin haut-gauche tenu. */
static void hcv_scroll_maj(void)
{
    if (!gScrollPanel || !gView) return;
    NSSize c = [gView bounds].size;
    if (c.width < 1 || c.height < 1) return;
    CGFloat k = SCROLL_COTE / MAX(c.width, c.height);
    NSSize t = NSMakeSize(MAX(24, round(c.width * k)), MAX(24, round(c.height * k)));
    NSRect f = [gScrollPanel frame];
    if (!NSEqualSizes([[gScrollPanel contentView] frame].size, t)) {
        NSRect n = [gScrollPanel frameRectForContentRect:
                       NSMakeRect(0, 0, t.width, t.height)];
        n.origin = NSMakePoint(NSMinX(f), NSMaxY(f) - NSHeight(n));
        [gScrollPanel setFrame:n display:YES];
    }
    [[gScrollPanel contentView] setNeedsDisplay:YES];
}

/* Créée cachée ; c'est l'appelant qui la montre. */
static void hcv_scroll_cree(void)
{
    if (gScrollPanel) return;
    gScrollPanel = [[NSPanel alloc]
        initWithContentRect:NSMakeRect(560, 420, SCROLL_COTE, SCROLL_COTE)
                  styleMask:(NSWindowStyleMaskTitled | NSWindowStyleMaskUtilityWindow |
                             NSWindowStyleMaskClosable |
                             NSWindowStyleMaskNonactivatingPanel)
                    backing:NSBackingStoreBuffered defer:NO];
    [gScrollPanel setTitle:@"Scroll"];
    [gScrollPanel setFloatingPanel:YES];
    [gScrollPanel setBecomesKeyOnlyIfNeeded:YES];
    [gScrollPanel setHidesOnDeactivate:YES];
    [gScrollPanel setReleasedWhenClosed:NO];
    HCScrollVue *v = [[HCScrollVue alloc]
        initWithFrame:NSMakeRect(0, 0, SCROLL_COTE, SCROLL_COTE)];
    [gScrollPanel setContentView:v];
    /* La carte peut défiler sans la palette : deux doigts sur le pavé. */
    [[NSNotificationCenter defaultCenter] addObserver:v selector:@selector(defile:)
        name:NSViewBoundsDidChangeNotification object:nil];
    hcv_scroll_maj();
}

/* Une autre pile passe devant : Hcdocument.m, setCurrent:. */
void hcv_scroll_suit(void) { hcv_scroll_maj(); }

static NSPanel *hcv_palette_hc(const char *nom, BOOL creer)
{
    if (!strcasecmp(nom, "Scroll")) {
        if (creer) hcv_scroll_cree();
        return gScrollPanel;
    }
    if (!strcasecmp(nom, "Tools")) {
        if (!gToolPanel && creer) {
            [gView installToolPalette];       /* elle se montre en naissant */
            [gToolPanel orderOut:nil];
        }
        return gToolPanel;
    }
    if (!strcasecmp(nom, "Patterns")) {
        if (!gPatternPanel && creer) {
            [gView installPatternPalette];
            [gPatternPanel setReleasedWhenClosed:NO];
        }
        return gPatternPanel;
    }
    /* La boîte de messages naît avec l'application : installMessageBox pose
     * aussi l'hôte, et ne se rappelle pas. */
    if (!strcasecmp(nom, "Message")) return gMsgPanel;
    return nil;
}

static BOOL hcv_palette_hc_nom(const char *nom)
{
    return !strcasecmp(nom, "Tools") || !strcasecmp(nom, "Patterns") ||
           !strcasecmp(nom, "Message") || !strcasecmp(nom, "Scroll");
}

static void hcv_palette_montre(NSPanel *p, BOOL montrer)
{
    if (!montrer) { [p orderOut:nil]; return; }
    /* Comme le menu : la boîte a pu changer pendant qu'elle était cachée. */
    if (p == gMsgPanel && gMsgBox)
        [gMsgBox setStringValue:hcv_texte(hc_message_lu())];
    if (p == gScrollPanel) hcv_scroll_maj();
    [p orderFront:nil];                    /* sans prendre le clavier */
}

static int hcv_palette_fenetre(const char *nom, const char *quoi,
                               const char *prop, const char *valeur,
                               char *out, int outlen)
{
    if (!strcmp(quoi, "existe")) return 1;
    if (!strcmp(quoi, "palette")) return 0;     /* pas « palette Tools » */

    BOOL lire = !strcmp(quoi, "lit");
    NSPanel *p = hcv_palette_hc(nom, !lire);
    if (lire && !p) {                          /* jamais ouverte */
        if (prop && !strcasecmp(prop, "visible")) {
            if (out && outlen > 0) snprintf(out, (size_t)outlen, "false");
            return 1;
        }
        p = hcv_palette_hc(nom, YES);
    }
    if (!p) return 0;

    if (!strcmp(quoi, "montre")) { hcv_palette_montre(p, YES); return 1; }
    if (!strcmp(quoi, "cache") || !strcmp(quoi, "ferme")) {
        hcv_palette_montre(p, NO);
        return 1;
    }
    if (!prop) return -1;

    NSRect c = [p contentRectForFrameRect:[p frame]];
    int g = (int)lround(NSMinX(c)), h = (int)lround(nav_h0() - NSMaxY(c));
    int lg = (int)lround(NSWidth(c)), ht = (int)lround(NSHeight(c));

    if (lire) {
        if (!out || outlen <= 0) return -1;
        if (!strcasecmp(prop, "visible"))
            snprintf(out, (size_t)outlen, "%s", [p isVisible] ? "true" : "false");
        else if (!strcasecmp(prop, "name"))
            snprintf(out, (size_t)outlen, "%s", nom);
        else if (!strcasecmp(prop, "loc") || !strcasecmp(prop, "location") ||
                 !strcasecmp(prop, "topLeft"))
            snprintf(out, (size_t)outlen, "%d,%d", g, h);
        else if (!strcasecmp(prop, "rect") || !strcasecmp(prop, "rectangle"))
            snprintf(out, (size_t)outlen, "%d,%d,%d,%d", g, h, g + lg, h + ht);
        else if (!strcasecmp(prop, "width"))
            snprintf(out, (size_t)outlen, "%d", lg);
        else if (!strcasecmp(prop, "height"))
            snprintf(out, (size_t)outlen, "%d", ht);
        else return -1;
        return 1;
    }

    if (!strcmp(quoi, "pose")) {
        const char *v = valeur ? valeur : "";
        if (!strcasecmp(prop, "visible")) {
            hcv_palette_montre(p, strcasecmp(v, "true") == 0);
            return 1;
        }
        if (!strcasecmp(prop, "loc") || !strcasecmp(prop, "location") ||
            !strcasecmp(prop, "topLeft")) {
            int ng, nh;
            if (sscanf(v, "%d , %d", &ng, &nh) != 2) return -1;
            NSRect nc = NSMakeRect(ng, nav_h0() - nh - NSHeight(c),
                                   NSWidth(c), NSHeight(c));
            [p setFrame:[p frameRectForContentRect:nc] display:YES];
            return 1;
        }
        return -1;
    }
    return -1;
}

/* Le rappel `fenetre` du noyau : la Navigator, et les quatre fenêtres
 * d'HyperCard ci-dessus. Toute autre est introuvable, et le noyau le dit. */
static int cocoa_fenetre(const char *nom, const char *quoi, const char *prop,
                         const char *valeur, char *out, int outlen)
{
    if (nom && quoi && hcv_palette_hc_nom(nom))
        return hcv_palette_fenetre(nom, quoi, prop, valeur, out, outlen);
    /* « show window "Message Watcher" », « hide window … ». NON MESURÉ : si
     * HyperCard l'acceptait ainsi, et ses autres propriétés. */
    if (nom && quoi && strcasecmp(nom, "Message Watcher") == 0) {
        if (!strcmp(quoi, "existe")) return 1;
        if (!strcmp(quoi, "montre")) { hcv_mw_montre(YES); return 1; }
        if (!strcmp(quoi, "cache"))  { hcv_mw_montre(NO);  return 1; }
        if (!strcmp(quoi, "lit") && prop && !strcasecmp(prop, "visible")) {
            if (out && outlen > 0)
                snprintf(out, (size_t)outlen, "%s",
                         (gMWPanel && [gMWPanel isVisible]) ? "true" : "false");
            return 1;
        }
        return -1;
    }
    if (!nom || !quoi || strcasecmp(nom, "Navigator") != 0) return 0;
    if (!strcmp(quoi, "palette")) {
        nav_ouvre(valeur);
        if (out && outlen > 0) snprintf(out, (size_t)outlen, "%d", gNavId);
        return 1;
    }
    if (!gNavOuverte) return 0;
    if (!strcmp(quoi, "existe")) return 1;
    if (!strcmp(quoi, "montre")) { return nav_pose("visible", "true"); }
    if (!strcmp(quoi, "cache"))  { return nav_pose("visible", "false"); }
    if (!strcmp(quoi, "ferme")) {
        nav_ferme(NO);
        if (out && outlen > 0) snprintf(out, (size_t)outlen, "palette %d", gNavId);
        return 1;
    }
    if (!strcmp(quoi, "lit"))  return prop ? nav_lit(prop, out, outlen) : -1;
    if (!strcmp(quoi, "pose")) return prop ? nav_pose(prop, valeur) : -1;
    return -1;
}

/* ═══ LES FENÊTRES DES MODULES ════════════════════════════════════════════
 *
 * « NewXWindow » d'un XCMD ou d'un XFCN (hc_wasm.h) : une fenêtre que le
 * noyau numérote et nomme, et que l'hôte montre par les rappels xw_
 * (hc_core.h). Elle ne porte qu'une image, que le module lui donne toute
 * faite (DrawXWindow) : la vue la redessine à son rythme, soixante fois par
 * seconde au plus pendant que le module calcule (cocoa_idle).
 *
 * COMPILÉ PAR LA CI ; RIEN DE CECI N'A TOURNÉ avant d'être joué DANS HC
 * (l'application).
 *
 * NON MESURÉ, et écrit comme tel :
 *   - le style — le procID du Mac — n'est pas dessiné : une fenêtre à titre
 *     et case de fermeture, à petite barre de titre si elle flotte ;
 *   - le rectangle est celui du CONTENU, en coordonnées de l'écran de la
 *     barre de menus, y vers le bas — comme les palettes ; une fenêtre qui
 *     s'ouvrirait sous la barre de menus est ramenée dans l'écran ;
 *   - ce que l'image ne couvre pas est noir ;
 *   - l'encre que lit GetCardPicture est ce qui est opaque et sombre : la
 *     peinture d'HyperCard n'avait que du noir. */

@interface HCModuleVue : NSView
@property (nonatomic, strong) NSBitmapImageRep *image;
@property (nonatomic) int echelle;
@end

@implementation HCModuleVue

- (BOOL)isFlipped { return YES; }
- (BOOL)isOpaque  { return YES; }

- (void)drawRect:(NSRect)sale {
    [[NSColor blackColor] setFill];
    NSRectFill(sale);
    NSBitmapImageRep *im = self.image;
    if (!im) return;
    CGFloat e = self.echelle > 0 ? self.echelle : 1;
    [[NSGraphicsContext currentContext]
        setImageInterpolation:NSImageInterpolationNone];
    [im drawInRect:NSMakeRect(0, 0, [im pixelsWide] * e, [im pixelsHigh] * e)
          fromRect:NSZeroRect operation:NSCompositingOperationCopy
          fraction:1.0 respectFlipped:YES hints:nil];
}

@end

@interface HCModuleDelegue : NSObject <NSWindowDelegate>
@property (nonatomic) int ident;
@end

@implementation HCModuleDelegue

/* La case de fermeture : le noyau prévient le module (xCloseEvt), puis fait
 * fermer la fenêtre par cocoa_xw_ferme. Elle ne se ferme pas d'elle-même. */
- (BOOL)windowShouldClose:(NSWindow *)w {
    (void)w;
    hc_xw_fermee(self.ident);
    [gView setNeedsDisplay:YES];
    return NO;
}

@end

static NSMutableDictionary<NSNumber *, NSPanel *>         *gModFen;
static NSMutableDictionary<NSNumber *, HCModuleDelegue *> *gModDel;  /* le délégué n'est pas retenu par sa fenêtre */

static NSPanel *xw_de(int id) { return gModFen[@(id)]; }

/* « gauche,haut,droite,bas » de l'écran d'HyperCard, en contenu d'AppKit. */
static NSRect xw_contenu(int g, int h, int d, int b)
{
    CGFloat l = d - g > 1 ? d - g : 1, t = b - h > 1 ? b - h : 1;
    return NSMakeRect(g, nav_h0() - h - t, l, t);
}

static int cocoa_xw_ouvre(int id, const char *titre, const int r[4],
                          int visible, int style, int flottante)
{
    (void)style;
    if (!gModFen) {
        gModFen = [NSMutableDictionary dictionary];
        gModDel = [NSMutableDictionary dictionary];
    }
    NSWindowStyleMask m = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable;
    if (flottante) m |= NSWindowStyleMaskUtilityWindow;
    NSRect c = xw_contenu(r[0], r[1], r[2], r[3]);
    NSPanel *p = [[NSPanel alloc] initWithContentRect:c styleMask:m
                                              backing:NSBackingStoreBuffered
                                                defer:NO];
    if (!p) return 0;
    [p setFloatingPanel:flottante ? YES : NO];
    [p setBecomesKeyOnlyIfNeeded:YES];
    [p setHidesOnDeactivate:flottante ? YES : NO];
    [p setReleasedWhenClosed:NO];
    [p setTitle:hcv_texte(titre)];
    HCModuleVue *v = [[HCModuleVue alloc]
        initWithFrame:NSMakeRect(0, 0, NSWidth(c), NSHeight(c))];
    v.echelle = 1;
    [p setContentView:v];
    HCModuleDelegue *d = [[HCModuleDelegue alloc] init];
    d.ident = id;
    [p setDelegate:d];
    /* « 0,0,128,128 », que MAC•CAM donne : chez HyperCard, la barre de
     * titre passait sous la barre de menus. Ici, la fenêtre reste dans la
     * partie visible de l'écran. */
    NSArray<NSScreen *> *ecrans = [NSScreen screens];
    if ([ecrans count])
        [p setFrame:[p constrainFrameRect:[p frame] toScreen:ecrans[0]]
            display:NO];
    gModFen[@(id)] = p;
    gModDel[@(id)] = d;
    if (visible) [p orderFront:nil];
    return 1;
}

static void cocoa_xw_ferme(int id)
{
    NSPanel *p = xw_de(id);
    if (!p) return;
    [p setDelegate:nil];
    [p orderOut:nil];
    [p setTitle:@""];          /* « the windows » ne liste que les titrées */
    [p close];
    [gModFen removeObjectForKey:@(id)];
    [gModDel removeObjectForKey:@(id)];
}

/* L'image indexée devient une image RVB, ici, en natif : le module n'a
 * qu'à poser ses octets. Le tampon resert tant que la taille ne change pas. */
static void cocoa_xw_image(int id, const unsigned char *px, int l, int h,
                           const unsigned char *pal, int e)
{
    NSPanel *p = xw_de(id);
    if (!p || !px || !pal || l <= 0 || h <= 0) return;
    HCModuleVue *v = (HCModuleVue *)[p contentView];
    NSBitmapImageRep *rep = v.image;
    if (!rep || [rep pixelsWide] != l || [rep pixelsHigh] != h)
        rep = [[NSBitmapImageRep alloc]
            initWithBitmapDataPlanes:NULL pixelsWide:l pixelsHigh:h
                       bitsPerSample:8 samplesPerPixel:3 hasAlpha:NO
                            isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace
                         bytesPerRow:0 bitsPerPixel:0];
    unsigned char *d = [rep bitmapData];
    if (!d) return;
    NSInteger ligne = [rep bytesPerRow];
    for (int y = 0; y < h; y++) {
        unsigned char *q = d + y * ligne;
        const unsigned char *s = px + (size_t)y * (size_t)l;
        for (int x = 0; x < l; x++, q += 3) {
            const unsigned char *c = pal + 3 * s[x];
            q[0] = c[0]; q[1] = c[1]; q[2] = c[2];
        }
    }
    v.image = rep;
    v.echelle = e > 0 ? e : 1;
    [v setNeedsDisplay:YES];
}

/* Pendant qu'un module calcule, seule la respiration fait voir ses images. */
static void hcv_xw_affiche(void)
{
    for (NSPanel *p in [gModFen allValues])
        if ([p isVisible]) [p displayIfNeeded];
}

/* PictResource et « toscrap » de MACCAM, comme l'a voulu l'utilisatrice :
 * une photographie de la fenêtre, telle qu'on la voit, au presse-papiers. */
static int xw_copie(NSPanel *p)
{
    NSView *v = [p contentView];
    NSRect b = [v bounds];
    NSBitmapImageRep *rep = [v bitmapImageRepForCachingDisplayInRect:b];
    if (!rep) return 0;
    [v cacheDisplayInRect:b toBitmapImageRep:rep];
    NSImage *im = [[NSImage alloc] initWithSize:b.size];
    [im addRepresentation:rep];
    NSPasteboard *pb = [NSPasteboard generalPasteboard];
    [pb clearContents];
    return [pb writeObjects:@[ im ]] ? 1 : 0;
}

static int cocoa_xw_fenetre(int id, const char *quoi, const char *prop,
                            const char *valeur, char *out, int outlen)
{
    NSPanel *p = xw_de(id);
    if (!p || !quoi) return 0;
    if (!strcmp(quoi, "montre")) { [p orderFront:nil]; return 1; }
    if (!strcmp(quoi, "cache"))  { [p orderOut:nil];   return 1; }
    if (!strcmp(quoi, "copie"))  return xw_copie(p);
    if (!prop) return -1;

    NSRect c = [p contentRectForFrameRect:[p frame]];
    int g = (int)lround(NSMinX(c)), h = (int)lround(nav_h0() - NSMaxY(c));
    int lg = (int)lround(NSWidth(c)), ht = (int)lround(NSHeight(c));

    if (!strcmp(quoi, "lit")) {
        if (!out || outlen <= 0) return -1;
        size_t n = (size_t)outlen;
        if (!strcasecmp(prop, "visible"))
            snprintf(out, n, "%s", [p isVisible] ? "true" : "false");
        else if (!strcasecmp(prop, "name"))
            snprintf(out, n, "%s", [[p title] UTF8String]);
        else if (!strcasecmp(prop, "loc") || !strcasecmp(prop, "location") ||
                 !strcasecmp(prop, "topLeft"))
            snprintf(out, n, "%d,%d", g, h);
        else if (!strcasecmp(prop, "rect") || !strcasecmp(prop, "rectangle"))
            snprintf(out, n, "%d,%d,%d,%d", g, h, g + lg, h + ht);
        else if (!strcasecmp(prop, "bottomRight") || !strcasecmp(prop, "botRight"))
            snprintf(out, n, "%d,%d", g + lg, h + ht);
        else if (!strcasecmp(prop, "width"))  snprintf(out, n, "%d", lg);
        else if (!strcasecmp(prop, "height")) snprintf(out, n, "%d", ht);
        else if (!strcasecmp(prop, "left"))   snprintf(out, n, "%d", g);
        else if (!strcasecmp(prop, "top"))    snprintf(out, n, "%d", h);
        else if (!strcasecmp(prop, "right"))  snprintf(out, n, "%d", g + lg);
        else if (!strcasecmp(prop, "bottom")) snprintf(out, n, "%d", h + ht);
        else return -1;
        return 1;
    }

    if (!strcmp(quoi, "pose")) {
        const char *v = valeur ? valeur : "";
        int a, b, d, e;
        NSRect nc;
        if (!strcasecmp(prop, "visible")) {
            if (!strcasecmp(v, "true")) [p orderFront:nil];
            else                        [p orderOut:nil];
            return 1;
        }
        if (!strcasecmp(prop, "name")) { [p setTitle:hcv_texte(v)]; return 1; }
        if (!strcasecmp(prop, "loc") || !strcasecmp(prop, "location") ||
            !strcasecmp(prop, "topLeft")) {
            if (sscanf(v, "%d , %d", &a, &b) != 2) return -1;
            nc = xw_contenu(a, b, a + lg, b + ht);
        } else if (!strcasecmp(prop, "rect") || !strcasecmp(prop, "rectangle")) {
            if (sscanf(v, "%d , %d , %d , %d", &a, &b, &d, &e) != 4) return -1;
            nc = xw_contenu(a, b, d, e);
        } else if (!strcasecmp(prop, "width")) {
            if (sscanf(v, "%d", &a) != 1) return -1;
            nc = xw_contenu(g, h, g + a, h + ht);
        } else if (!strcasecmp(prop, "height")) {
            if (sscanf(v, "%d", &a) != 1) return -1;
            nc = xw_contenu(g, h, g + lg, h + a);
        } else {
            return -1;
        }
        [p setFrame:[p frameRectForContentRect:nc] display:YES];
        return 1;
    }
    return -1;
}

/* LA PEINTURE D'UNE COUCHE, pour GetCardPicture : le calque tel que le
 * dessin le tient (paint_bitmap), sa ligne 0 en haut. */
static int cocoa_peinture(Object *couche, const int r[4], unsigned char *noir)
{
    if (!couche || !gView) return 0;
    NSRect b = [gView bounds];
    NSBitmapImageRep *rep = paint_bitmap(couche, (int)b.size.width,
                                         (int)b.size.height);
    const unsigned char *d = rep ? [rep bitmapData] : NULL;
    NSInteger ligne = d ? [rep bytesPerRow] : 0;
    NSInteger spp   = d ? [rep samplesPerPixel] : 0;
    int pw = d ? (int)[rep pixelsWide] : 0, ph = d ? (int)[rep pixelsHigh] : 0;
    size_t k = 0;
    for (int y = r[1]; y < r[3]; y++)
        for (int x = r[0]; x < r[2]; x++, k++) {
            int encre = 0;
            if (d && spp >= 3 && x >= 0 && y >= 0 && x < pw && y < ph) {
                const unsigned char *q = d + y * ligne + x * spp;
                int alpha = spp >= 4 ? q[3] : 255;
                encre = alpha >= 128 && q[0] + q[1] + q[2] < 3 * 128;
            }
            noir[k] = (unsigned char)encre;
        }
    return 1;
}

/* ═══ LES BULLES D'AIDE ═══════════════════════════════════════════════════
 *
 * Celles de System 7, pour HMShowBalloon d'un module — l'XCMD Ballons de
 * MAC•CAM d'abord (xcmd/exemples/ballons.c), qui les montrait sur ses
 * boutons au survol. L'article « Show Balloons » du menu Help les allume,
 * comme celui du menu des bulles de System 7 ; HC s'en souvient d'un
 * lancement à l'autre.
 *
 * La bulle pointe sur la souris et s'efface quand la souris sort de sa
 * zone, ou que HC passe derrière une autre application : un guet de dix
 * fois par seconde, tant qu'elle est là.
 *
 * NON MESURÉ, et écrit comme tel : son dessin — un rectangle arrondi
 * cerné de noir, et sa pointe —, sa police (Geneva 11), sa place — au-dessus
 * à droite de la souris, en dessous si l'écran manque —, et qu'une bulle ne
 * s'ouvre pas quand la souris n'est pas déjà dans sa zone. */

static NSString *const HCV_BULLES = @"HCShowBalloons";

BOOL hcv_bulles_allumees(void)
{
    return [[NSUserDefaults standardUserDefaults] boolForKey:HCV_BULLES];
}

static void hcv_bulle_efface(void);

void hcv_bulles_bascule(void)
{
    BOOL b = !hcv_bulles_allumees();
    [[NSUserDefaults standardUserDefaults] setBool:b forKey:HCV_BULLES];
    if (!b) hcv_bulle_efface();
}

/* Des CGFloat, et non un enum : Xcode refuse l'arithmétique entre les deux
 * (-Wenum-float-conversion, vu dans le journal de la CI). */
static const CGFloat BULLE_MARGE = 6, BULLE_QUEUE = 12, BULLE_LARGEUR = 220;

@interface HCBulleVue : NSView
@property (nonatomic, strong) NSAttributedString *texte;
@property (nonatomic) BOOL queueEnHaut;    /* la bulle sous la souris */
@end

@implementation HCBulleVue

- (BOOL)isFlipped { return YES; }

- (void)drawRect:(NSRect)sale {
    (void)sale;
    NSRect b = [self bounds];
    CGFloat q = BULLE_QUEUE;
    NSRect corps = self.queueEnHaut
        ? NSMakeRect(0.5, q + 0.5, NSWidth(b) - 1, NSHeight(b) - q - 1)
        : NSMakeRect(0.5, 0.5, NSWidth(b) - 1, NSHeight(b) - q - 1);
    NSBezierPath *p = [NSBezierPath bezierPathWithRoundedRect:corps
                                                      xRadius:8 yRadius:8];
    /* La pointe part du bord, côté souris, et touche le coin de la vue. */
    NSBezierPath *pointe = [NSBezierPath bezierPath];
    CGFloat bord = self.queueEnHaut ? NSMinY(corps) : NSMaxY(corps);
    CGFloat coin = self.queueEnHaut ? 0.5 : NSHeight(b) - 0.5;
    [pointe moveToPoint:NSMakePoint(12, bord)];
    [pointe lineToPoint:NSMakePoint(1, coin)];
    [pointe lineToPoint:NSMakePoint(24, bord)];
    [p appendBezierPath:pointe];
    [[NSColor whiteColor] setFill];
    [p fill];
    [pointe fill];
    [[NSColor blackColor] setStroke];
    [p setLineWidth:1];
    [p stroke];
    /* Le bord sous la pointe se recouvre de blanc : la bulle et sa pointe
     * ne font qu'un. */
    [[NSColor whiteColor] setStroke];
    NSBezierPath *joint = [NSBezierPath bezierPath];
    [joint moveToPoint:NSMakePoint(13, bord)];
    [joint lineToPoint:NSMakePoint(23, bord)];
    [joint setLineWidth:1.5];
    [joint stroke];
    [self.texte drawWithRect:NSInsetRect(corps, BULLE_MARGE, BULLE_MARGE)
                     options:NSStringDrawingUsesLineFragmentOrigin
                     context:nil];
}

@end

static NSPanel *gBulle;
static NSRect   gBulleZone;            /* en coordonnées d'écran d'AppKit */
static NSTimer *gBulleGuet;

static void hcv_bulle_efface(void)
{
    [gBulleGuet invalidate];
    gBulleGuet = nil;
    [gBulle orderOut:nil];
}

static BOOL hcv_bulle_tient(void)
{
    return [NSApp isActive]
        && NSPointInRect([NSEvent mouseLocation], NSInsetRect(gBulleZone, -1, -1));
}

static int cocoa_bulles(void) { return hcv_bulles_allumees() ? 1 : 0; }

static int cocoa_bulle(const char *texte, const int r[4])
{
    if (!hcv_bulles_allumees()) return 0;
    if (!gView || ![gView window]) return 1;
    NSRect vr = NSMakeRect(r[0], r[1], r[2] - r[0], r[3] - r[1]);
    gBulleZone = [[gView window] convertRectToScreen:
                     [gView convertRect:vr toView:nil]];
    if (!hcv_bulle_tient()) { hcv_bulle_efface(); return 1; }

    NSFont *f = [NSFont fontWithName:@"Geneva" size:11];
    if (!f) f = [NSFont systemFontOfSize:11];
    NSAttributedString *t = [[NSAttributedString alloc]
        initWithString:hcv_texte(texte)
            attributes:@{ NSFontAttributeName: f,
                          NSForegroundColorAttributeName: [NSColor blackColor] }];
    NSRect m = [t boundingRectWithSize:NSMakeSize(BULLE_LARGEUR, 10000)
                               options:NSStringDrawingUsesLineFragmentOrigin
                               context:nil];
    CGFloat l = ceil(NSWidth(m)) + 2 * BULLE_MARGE + 2;
    CGFloat h = ceil(NSHeight(m)) + 2 * BULLE_MARGE + 2 + BULLE_QUEUE;
    if (l < 40) l = 40;

    /* La pointe sur la souris : la bulle au-dessus à droite, ou en dessous
     * si le haut de l'écran manque. */
    NSPoint s = [NSEvent mouseLocation];
    NSScreen *ecran = [[gView window] screen];
    if (!ecran) ecran = [NSScreen mainScreen];
    NSRect vis = [ecran visibleFrame];
    BOOL dessous = s.y + h > NSMaxY(vis);
    NSRect cadre = NSMakeRect(s.x - 1, dessous ? s.y - h : s.y, l, h);
    if (NSMaxX(cadre) > NSMaxX(vis)) cadre.origin.x = NSMaxX(vis) - l;

    if (!gBulle) {
        gBulle = [[NSPanel alloc] initWithContentRect:cadre
                                            styleMask:(NSWindowStyleMaskBorderless |
                                                       NSWindowStyleMaskNonactivatingPanel)
                                              backing:NSBackingStoreBuffered
                                                defer:NO];
        [gBulle setOpaque:NO];
        [gBulle setBackgroundColor:[NSColor clearColor]];
        [gBulle setHasShadow:YES];
        [gBulle setIgnoresMouseEvents:YES];
        [gBulle setLevel:NSPopUpMenuWindowLevel];
        [gBulle setReleasedWhenClosed:NO];
        [gBulle setExcludedFromWindowsMenu:YES];
        [gBulle setContentView:[[HCBulleVue alloc] initWithFrame:
                                   NSMakeRect(0, 0, l, h)]];
    }
    HCBulleVue *v = (HCBulleVue *)[gBulle contentView];
    v.texte = t;
    v.queueEnHaut = dessous;
    [gBulle setFrame:cadre display:NO];
    [v setNeedsDisplay:YES];
    [gBulle orderFront:nil];

    if (!gBulleGuet) {
        gBulleGuet = [NSTimer timerWithTimeInterval:0.1 repeats:YES
                                              block:^(NSTimer *tm) {
            (void)tm;
            if (!hcv_bulle_tient()) hcv_bulle_efface();
        }];
        [[NSRunLoop currentRunLoop] addTimer:gBulleGuet
                                     forMode:NSRunLoopCommonModes];
    }
    return 1;
}

/* ═══ LE GLISSER D'UN CONTOUR GRIS ════════════════════════════════════════
 *
 * DragGrayRgn d'un module — l'XFCN FullDrag de MAC•CAM, qui fait glisser
 * un carré de dessin sur un autre, ou sur la fenêtre CAM. Tant que le bouton
 * est enfoncé, le contour des rectangles suit la souris par-dessus la carte,
 * la souris tenue dans la limite ; hors de la marge, il disparaît. Le
 * relâcher est consommé, comme par le Toolbox : la carte ne reçoit pas de
 * mouseUp.
 *
 * NON MESURÉ, et écrit comme tel : le contour est un pointillé gris d'un
 * point ; celui du Mac était un motif gris en mode XOR. */

@interface HCContourVue : NSView
@property (nonatomic, strong) NSArray<NSValue *> *rects;
@property (nonatomic) NSPoint decalage;
@property (nonatomic) BOOL montre;
@end

@implementation HCContourVue

- (BOOL)isFlipped { return YES; }
- (NSView *)hitTest:(NSPoint)p { (void)p; return nil; }

- (void)drawRect:(NSRect)sale {
    (void)sale;
    if (!self.montre) return;
    NSBezierPath *p = [NSBezierPath bezierPath];
    for (NSValue *v in self.rects) {
        NSRect r = NSOffsetRect([v rectValue], self.decalage.x, self.decalage.y);
        [p appendBezierPathWithRect:NSInsetRect(r, 0.5, 0.5)];
    }
    const CGFloat tirets[2] = { 2, 2 };
    [p setLineDash:tirets count:2 phase:0];
    [p setLineWidth:1];
    [[NSColor grayColor] setStroke];
    [p stroke];
}

@end

/* La souris, en coordonnées carte : « the mouseLoc », et le glisser d'un
 * contour, qui doivent dire le même point. */
static NSPoint hcv_souris_carte(void)
{
    NSPoint s = [NSEvent mouseLocation];
    NSRect  w = [[gView window] convertRectFromScreen:NSMakeRect(s.x, s.y, 0, 0)];
    return [gView convertPoint:w.origin fromView:nil];
}

static int cocoa_contour(const int *r, int n, const int depart[2],
                         const int lim[4], const int marge[4], int axe,
                         int *dh, int *dv)
{
    *dh = *dv = 0;
    if (!gView || ![gView window] || n <= 0) return 1;
    if (!([NSEvent pressedMouseButtons] & 1)) return 1;

    NSMutableArray<NSValue *> *rects = [NSMutableArray array];
    for (int i = 0; i < n; i++)
        [rects addObject:[NSValue valueWithRect:
            NSMakeRect(r[4 * i], r[4 * i + 1], r[4 * i + 2] - r[4 * i],
                       r[4 * i + 3] - r[4 * i + 1])]];
    HCContourVue *v = [[HCContourVue alloc] initWithFrame:[gView bounds]];
    v.rects = rects;
    [gView addSubview:v];

    BOOL dedans = YES;
    for (;;) {
        NSPoint p = hcv_souris_carte();
        dedans = p.x >= marge[0] && p.x < marge[2] && p.y >= marge[1] && p.y < marge[3];
        /* PinRect : la souris tenue dans la limite. */
        CGFloat x = MAX(lim[0], MIN(p.x, lim[2] - 1));
        CGFloat y = MAX(lim[1], MIN(p.y, lim[3] - 1));
        *dh = axe == 2 ? 0 : (int)x - depart[0];     /* arrondi de the mouseLoc */
        *dv = axe == 1 ? 0 : (int)y - depart[1];
        v.decalage = NSMakePoint(*dh, *dv);
        v.montre = dedans;
        [v display];
        if (!([NSEvent pressedMouseButtons] & 1)) break;
        NSEvent *e = [NSApp nextEventMatchingMask:(NSEventMaskLeftMouseDragged |
                                                   NSEventMaskLeftMouseUp)
                                        untilDate:[NSDate dateWithTimeIntervalSinceNow:0.05]
                                           inMode:NSEventTrackingRunLoopMode
                                          dequeue:YES];
        if (e && [e type] == NSEventTypeLeftMouseUp) break;
    }
    [v removeFromSuperview];
    [gView setNeedsDisplay:YES];
    return dedans ? 1 : 0;
}

@implementation HCView {
    HCDoc _doc;
}

- (void *)docState { return &_doc; }

- (Object *)rememberedCard { return _doc.card; }

- (Object *)documentCard {
    if (gDoc == &_doc) {
        Object *c = hc_current_card();
        if (c) {
            /* Le changement de carte se constate ICI, et pas ailleurs : tout
             * ce qui a besoin de la carte courante passe par cette méthode,
             * qu'on y arrive par le menu Go, par « go next » dans un script,
             * par un bouton, ou par l'ouverture d'une pile. Poser le constat
             * dans prepareForCardChange n'aurait couvert que la moitié de ces
             * chemins — et la moitié manquante aurait donné un Revert qui
             * ramène à l'état d'une visite précédente.
             *
             * Quitter la carte vaut Keep, comme dans HyperCard : ce qu'on y
             * laisse en partant est gardé. */
            if (c != _doc.card) [self forgetKeepSnapshot];
            _doc.card = c;
        }
        return c;
    }
    return _doc.card;
}

/* ═══ Le verrou d'écran, appliqué ═══════════════════════════════════════
 *
 * Tout ce qui veut redessiner la carte finit ici, d'où qu'il vienne : un
 * rappel de l'hôte, une méthode de la vue, un minuteur, ou AppKit lui-même.
 * C'est donc ici, et nulle part ailleurs, que « lock screen » retient.
 *
 * Le garde `self == gVueVerrou` limite l'effet à la vue qui était active au
 * verrouillage : les autres documents ouverts continuent de se rafraîchir
 * normalement, même si l'un d'eux passe devant pendant le verrou.
 *
 * Au déverrouillage, hcv_verrou_ecran remet gLockScreen à NO AVANT de
 * réinvalider — ces deux méthodes laissent alors passer, et la carte se
 * recompose une seule fois. */
- (void)setNeedsDisplay:(BOOL)flag
{
    if (flag && gLockScreen && self == gVueVerrou) { gSaleTout = YES; return; }
    [super setNeedsDisplay:flag];
}

- (void)setNeedsDisplayInRect:(NSRect)r
{
    if (gLockScreen && self == gVueVerrou) {
        gSaleRect  = gSaleUnPeu ? NSUnionRect(gSaleRect, r) : r;
        gSaleUnPeu = YES;
        return;
    }
    [super setNeedsDisplayInRect:r];
}

- (void)startAntsTimer {
    if (gAntsTimer) return;
    gAntsTimer = [NSTimer scheduledTimerWithTimeInterval:1.0/15.0
                                                  target:self
                                                selector:@selector(antsTick:)
                                                userInfo:nil
                                                 repeats:YES];
}

- (void)stopAntsTimer {
    /* LE MINUTEUR EST UNIQUE, LES SÉLECTIONS NE LE SONT PLUS.
     *
     * Tant que la sélection était un global, l'arrêter quand elle disparaît
     * était juste. Depuis qu'elle est par document, la fenêtre qui abandonne
     * la sienne arrêterait les fourmis de la fenêtre d'à côté, dont la
     * sélection est toujours là : elle se figerait sans raison visible.
     *
     * C'est le défaut que ma propre correction introduisait, et il est de la
     * famille qu'on traque depuis trois jours — un chemin corrigé, son jumeau
     * oublié. On ne s'arrête donc que si PLUS AUCUN document n'a de
     * sélection. */
    for (HCDocument *d in [HCDocument allDocuments]) {
        HCDoc *e = (HCDoc *)[d.view docState];
        if (e && (e->selRectActive || e->lassoActive)) return;
    }
    if (gAntsTimer) { [gAntsTimer invalidate]; gAntsTimer = nil; }
}

- (void)antsTick:(NSTimer *)t {
    if (!gSelRectActive && !gLassoActive) {
        [self stopAntsTimer];
        return;
    }
    gAntsPhase += 1.0;
    if (gAntsPhase >= 8.0) gAntsPhase = 0.0;
    [self setNeedsDisplay:YES];
}

- (void)updateWindowTitle {
    Object *card = [self documentCard];
    if (!card) return;
    Object *stack = card->owner;
    while (stack && stack->type != OBJ_STACK) stack = stack->owner;
    if (!stack) return;
    const char *nm = stack->name ? stack->name : "Untitled";
    [[self window] setTitle:hcv_texte(nm)];
}

- (void)newBackground:(id)sender {
    if (hcv_menu_trappe("New Background")) return;   /* la pile détourne l'article */
    Object *card = hc_current_card();
    if (!card) return;
    Object *stack = card->owner;
    while (stack && stack->type != OBJ_STACK) stack = stack->owner;
    if (!stack) return;

    /* Un fond neuf n'a pas de nom, comme dans HyperCard (dit par
     * l'utilisatrice le 17 octobre, non vu) ; HC le nommait « Fond 1 ».
     *
     * Le noyau crée le fond et sa carte juste après la courante, et envoie
     * les six messages d'HyperCard — closeCard, closeBackground,
     * newBackground, newCard, openBackground, openCard —, TOUS À UNE
     * CARTE : MESURÉS DANS HYPERCARD 2.4.1 (Basilisk II) le 24 octobre. HC
     * envoyait newBackground au fond, où le script de la carte ne le voyait
     * pas, et posait la carte en fin de pile. Le noyau garde aussi la carte
     * qu'un gestionnaire supprimerait (revue du 24 octobre). */
    gSelected = NULL;
    hc_nouvelle_carte(1);
    [gView setNeedsDisplay:YES];
}

/* UN BOUTON OU UN CHAMP NEUF, tracé à l'outil comme pris au menu Objects :
 * un seul endroit, pour que les deux chemins ne divergent pas. Il va sur le
 * fond quand on édite le fond. La place et la taille sont à l'appelant.
 *
 * « New Button » et « New Field », les noms que leur donne HyperCard — dit
 * par l'utilisatrice le 17 octobre, non vu. HC les nommait « Bouton 3 » et
 * « Champ 3 ». */
static Object *hcv_part_neuve(int type)
{
    Object *card = hc_current_card();
    if (!card) return NULL;
    Object *owner = gEditBackground ? card->bg : card;
    if (!owner) owner = card;
    if (type == OBJ_BUTTON) return hc_new_button(owner, "New Button");

    Object *o = hc_new_field(owner, "New Field");
    /* UN CHAMP NEUF NAÎT EN GENEVA 12, comme dans HyperCard 2.4.1 :
     * « the textSize » et « the textFont » d'un champ neuf y répondent
     * 12 et Geneva — mesuré DANS HYPERCARD (Basilisk II) par
     * l'utilisatrice le 11 octobre, et accordé par elle. Il naissait en
     * police système, et « the textFont » répondait vide. Geneva est
     * livrée avec macOS : le champ est DESSINÉ en Geneva, et la réponse
     * dit vrai.
     *
     * Ici seulement, à la souris et par le menu : les champs d'une pile
     * qu'on ouvre, ceux d'un collage ou d'un script, gardent ce qu'ils ont
     * — rien ne change dans les piles existantes. */
    if (o) {
        free(o->textfont);
        o->textfont = strdup("Geneva");
        o->textsize = 12;
    }
    return o;
}

/* NEW BUTTON ET NEW FIELD, au menu Objects — et à « doMenu », par quoi une
 * pile d'HyperCard fabrique ses boutons : il n'y a pas de « create button »
 * en HyperTalk. Les deux articles manquaient, alors que la note de la 0.7.8
 * annonçait déjà « New Button in the Objects menu » ; signalé par
 * l'utilisatrice le 17 octobre.
 *
 * Comme le collage d'un bouton, plus bas : l'outil Bouton (ou Champ) est
 * choisi, l'objet neuf sélectionné, et il reçoit newButton (ou newField).
 * L'outil choisi par le menu : NON MESURÉ, comme le message. La place, au
 * milieu de la carte, est celle que décrit le manuel d'HyperCard ; la
 * taille et le style sont ceux que HC donne déjà à un objet neuf — 120 × 24
 * et 200 × 100, « rectangle ». Les trois : NON MESURÉS DANS HYPERCARD.
 *
 * L'outil se choisit AVANT la naissance : cocoa_choose_tool défait la
 * sélection. */
static void hcv_part_du_menu(int type)
{
    if (hcv_menu_trappe(type == OBJ_BUTTON ? "New Button" : "New Field"))
        return;                                 /* la pile détourne l'article */
    Object *card = hc_current_card();
    if (!card) return;
    Object *stack = card->owner;
    while (stack && stack->type != OBJ_STACK) stack = stack->owner;
    int cw = (stack && stack->w > 0) ? stack->w : 512;
    int ch = (stack && stack->h > 0) ? stack->h : 342;

    cocoa_choose_tool(type == OBJ_BUTTON ? "button" : "field");
    Object *o = hcv_part_neuve(type);
    if (!o) return;
    o->x = (cw - o->w) / 2;
    o->y = (ch - o->h) / 2;
    gSelected = o;
    [gView setNeedsDisplay:YES];
    hc_send(o, type == OBJ_BUTTON ? "newButton" : "newField");
}

- (void)newButton:(id)sender { hcv_part_du_menu(OBJ_BUTTON); }
- (void)newField:(id)sender  { hcv_part_du_menu(OBJ_FIELD); }

- (BOOL)acceptsFirstResponder { return YES; }

/* ═══ Le curseur de l'outil, sur la carte et nulle part ailleurs ═══════
 *
 * AppKit demande ses zones de curseur à la vue, et les réapplique tout seul
 * chaque fois que la souris y entre. C'est ce qui fait qu'on retrouve son
 * crayon en revenant d'une palette, sans que personne ait à s'en occuper.
 *
 * Un « set the cursor » venu d'un script l'emporte : le pointeur reste alors
 * celui qu'il a demandé, y compris au-dessus de la carte, jusqu'au prochain
 * changement d'outil. Et quand le script a caché le pointeur, on ne pose
 * aucune zone du tout — en poser une le ferait réapparaître au premier
 * mouvement. */
- (void)resetCursorRects
{
    [super resetCursorRects];
    /* Caché : on ne pose rien, et [NSCursor hide] tient tout seul. */
    if (gCursorHidden) return;
    /* Un script tient le curseur : c'est LE SIEN qu'on pose, pas rien. Ne rien
     * poser laissait AppKit revenir à la flèche par défaut. */
    NSCursor *c = (gCursorScripte && gCursorScripteObj)
                ? gCursorScripteObj
                : hcv_curseur_outil((int)gTool);
    if (c) [self addCursorRect:[self visibleRect] cursor:c];
}

- (void)showPopupMenuFor:(Object *)o atPoint:(NSPoint)p {
    if (!o->contents || !*o->contents) return;
    NSArray *lines = [hcv_texte(o->contents)
                      componentsSeparatedByString:@"\n"];

    NSMenu *menu = [[NSMenu alloc] initWithTitle:@""];

    NSMutableDictionary *iat = [obj_attrs(o, 12, nil) mutableCopy];
    [iat removeObjectForKey:NSForegroundColorAttributeName];

    for (NSUInteger i = 0; i < [lines count]; i++) {
        NSString *t = lines[i];
        if ([t length] == 0) continue;
        NSMenuItem *it = [[NSMenuItem alloc] initWithTitle:t
                                                    action:@selector(popupChosen:)
                                             keyEquivalent:@""];
        [it setAttributedTitle:
            [[NSAttributedString alloc] initWithString:t attributes:iat]];
        [it setTarget:self];
        [it setTag:(NSInteger)(i + 1)];
        if ((int)(i + 1) == o->selectedline) [it setState:NSControlStateValueOn];
        [menu addItem:it];
    }
    gPopupTarget = o;
    NSPoint origin = NSMakePoint(o->x, o->y + o->h);
    [menu popUpMenuPositioningItem:nil
                        atLocation:origin
                            inView:self];
}

- (void)popupChosen:(id)sender {
    if (gPopupTarget) {
        gPopupTarget->selectedline = (int)[sender tag];
        hc_send(gPopupTarget, "mouseUp");
    }
    gPopupTarget = NULL;
    [self setNeedsDisplay:YES];
}

/* ═══ LE MENU LOCAL DE L'XFCN « PopUpMenu » ═════════════════════════════
 *
 * Le noyau imite l'XFCN (v3_popupmenu, hc_core.c) et nous demande le menu :
 * un article par ligne, « - » pour un trait, « ( » en tête pour un article
 * grisé. On le montre, et l'on rend le rang choisi — 0 si rien.
 *
 * popUpMenuPositioningItem est SYNCHRONE : il ne rend la main qu'une fois le
 * menu refermé, après avoir envoyé l'action de l'article choisi. Le script
 * qui attend la valeur attend donc, comme sous HyperCard.
 *
 * Le point vient en coordonnées d'ÉCRAN façon HyperCard — depuis le coin
 * haut-gauche de l'écran qui porte la barre de menus, le premier de
 * [NSScreen screens] ; AppKit compte ses y depuis le bas de cet écran. */
static int gPopupChoix = 0;

- (void)popupFonctionChoisie:(id)sender {
    gPopupChoix = (int)[sender tag];
}

static int cocoa_popup_menu(const char *articles, int coche, int haut, int gauche)
{
    if (!gView || !articles) return 0;
    NSArray<NSString *> *lignes =
        [hcv_texte(articles) componentsSeparatedByString:@"\n"];
    NSMenu *menu = [[NSMenu alloc] initWithTitle:@""];
    [menu setAutoenablesItems:NO];
    NSMenuItem *place = nil;
    NSInteger rang = 0;
    for (NSString *l in lignes) {
        rang++;
        NSMenuItem *it;
        if ([l isEqualToString:@"-"]) {
            it = [NSMenuItem separatorItem];
        } else {
            BOOL grise = [l hasPrefix:@"("];
            NSString *titre = grise ? [l substringFromIndex:1] : l;
            it = [[NSMenuItem alloc] initWithTitle:titre
                                            action:@selector(popupFonctionChoisie:)
                                     keyEquivalent:@""];
            [it setTarget:gView];
            [it setEnabled:!grise];
        }
        [it setTag:rang];
        if (rang == coche) { [it setState:NSControlStateValueOn]; place = it; }
        [menu addItem:it];
    }

    NSPoint ou;
    if (haut == HC_PAS_DE_POINT || gauche == HC_PAS_DE_POINT) {
        ou = [NSEvent mouseLocation];
    } else {
        NSArray<NSScreen *> *ecrans = [NSScreen screens];
        CGFloat h0 = [ecrans count] ? NSMaxY([ecrans[0] frame]) : 0;
        ou = NSMakePoint((CGFloat)gauche, h0 - (CGFloat)haut);
    }
    gPopupChoix = 0;
    [menu popUpMenuPositioningItem:place atLocation:ou inView:nil];
    return gPopupChoix;
}

static BOOL object_selection_active(void)
{
    return (gSelected != NULL && gTool != TOOL_BROWSE) ? YES : NO;
}

/* LE CALQUE DE PEINTURE, VU DU NOYAU — pour la VALIDATION des menus.
 *
 * Le pendant de paintLayer, sans passer par une vue. Il existe parce que
 * valider un article de menu et l'exécuter ne se font pas depuis le même
 * endroit :
 *
 *   - à l'EXÉCUTION, `self` est la vue à qui l'action a été envoyée, et
 *     paintLayer est ce qu'il faut : elle tient aussi la comptabilité du
 *     changement de carte ;
 *   - à la VALIDATION, `self` est la vue que le MENU A CAPTURÉE à sa
 *     construction — AppDelegate fait « [mi setTarget:view] » avec la vue du
 *     démarrage. documentCard ne répond vraiment que pour le document ACTIF
 *     (« if (gDoc == &_doc) ») et rend sinon la carte qu'elle gardait, ou
 *     rien. D'où quatre articles grisés pour de bon : Keep, Revert, et les
 *     deux qu'on venait d'ajouter.
 *
 * Tous les autres articles de ce menu se valident sur des globales —
 * paint_selection_active, juste en dessous, lit gTool et gSelRectActive — et
 * c'est exactement pour ça qu'ils n'ont jamais eu ce défaut.
 *
 * Elle ne touche à RIEN, et c'est voulu : documentCard oublie l'instantané
 * de Keep quand la carte a changé, ce qui n'a aucune raison d'arriver
 * pendant qu'on ouvre un menu pour regarder. */
static Object *hcv_calque_courant(void)
{
    Object *card = hc_current_card();
    if (!card) return NULL;
    Object *layer = gEditBackground ? card->bg : card;
    return layer ? layer : card;
}

static BOOL paint_selection_active(void)
{
    return ((gTool == TOOL_SELRECT && gSelRectActive) ||
            (gTool == TOOL_LASSO   && gLassoActive) ||
            gFloating) ? YES : NO;
}

/* Le nombre de parts du calque qui porte cet objet — boutons et champs
 * mêlés, comme les compte hc_part_number. Le noyau les compte par type ; les
 * additionner ici évite un symbole de plus pour une addition. */
static int parts_du_calque(Object *o)
{
    if (!o || !o->owner) return 0;
    return hc_part_count(o->owner, OBJ_BUTTON) +
           hc_part_count(o->owner, OBJ_FIELD);
}

/* ═══ BRING CLOSER / SEND FARTHER ═══════════════════════════════════════
 *
 * Il n'y avait AUCUN moyen de changer l'ordre de superposition : un bouton
 * posé sous un champ y restait pour toujours. Le noyau sait déplacer une
 * part depuis « set the partNumber » ; il ne manquait que ces deux portes.
 *
 * Le sens : la part 1 est DESSOUS. drawRect parcourt parts[] en croissant,
 * donc la dernière est dessinée par-dessus, et part_at_layer teste les clics
 * à rebours pour attraper celle du dessus. Rapprocher, c'est donc monter
 * d'un rang. Les deux lectures s'accordent, et c'est ce qui fait que le
 * déplacement se voit ET se clique.
 *
 * L'ÉCRÊTAGE EST DANS LE NOYAU, pas ici : hc_set_part_number borne le rang à
 * [1, nombre de parts]. Un article de menu grisé aux extrémités et un noyau
 * qui écrête disent la même chose, mais le grisage est un CONFORT — « doMenu
 * "Bring Closer" » ne passe pas par la validation, et doit rester sans
 * effet plutôt que de déborder. */
- (void)deplaceSelectionDe:(int)pas
{
    if (!object_selection_active()) { NSBeep(); return; }
    int r = hc_part_number(gSelected);
    if (r <= 0) { NSBeep(); return; }
    hc_set_part_number(gSelected, r + pas);
    [self setNeedsDisplay:YES];
}

- (void)bringCloser:(id)sender { (void)sender; [self deplaceSelectionDe:1]; }
- (void)sendFarther:(id)sender { (void)sender; [self deplaceSelectionDe:-1]; }

/* ═══ CE QUI A ÉTÉ COPIÉ, ET DANS QUEL ORDRE ═══════════════════════════
 *
 * gClipboard n'est PAS le presse-papiers : c'est le morceau de dessin qui
 * FLOTTE. Déplacer une sélection l'y range (copy_rect, au mouseDown), sans
 * que personne ait rien copié. Or « Coller », faute de mieux, posait
 * gClipboard : le morceau qu'on venait seulement de déplacer revenait.
 * Rapporté le 5 octobre DANS HC (l'application) : déplacer un bout de
 * dessin, copier un bouton polygone, coller — avec un outil qui n'est pas
 * Bouton — et c'est le dessin qui arrive.
 *
 * D'où un presse-papiers d'IMAGE à part, rempli par Copier et Couper
 * seulement, sur une COPIE du morceau : les transformations du menu Paint
 * travaillent en place sur le morceau flottant, et ne doivent pas changer ce
 * qu'on a copié.
 *
 * Et la mémoire de l'ORDRE : « Coller » pose ce qui a été copié EN DERNIER,
 * objet, carte ou image. Le presse-papiers du système compte : une image
 * copiée dans une autre application après notre dernière copie est plus
 * récente, et c'est elle qui se colle — son compteur de changements le
 * dit. */
static NSBitmapImageRep *gPresseImage = nil;
static int     gPresseW = 0, gPresseH = 0;
static NSPoint gPressePts[4096];
static int     gPressePtsCount = 0;
typedef enum { PRESSE_AUCUNE, PRESSE_IMAGE, PRESSE_OBJET } HCPresse;
static HCPresse  gPresseDerniere = PRESSE_AUCUNE;
static NSInteger gPresseVuPb     = -1;   /* changeCount du système à notre dernière copie */

static void hcv_presse_image_retient(void)
{
    if (!gClipboard) return;
    /* Le presse-papiers du Mac reçoit l'image ICI, à la copie explicite, et
     * nulle part ailleurs : copy_rect et copy_freeform l'écrivaient, et ils
     * servent aussi à soulever le morceau qu'on déplace. Chaque déplacement
     * devenait une copie plus récente que le bouton copié — rapporté DANS HC
     * (l'application) après la première correction. */
    NSImage *img = [[NSImage alloc] initWithCGImage:[gClipboard CGImage]
                                               size:NSMakeSize(gClipW, gClipH)];
    NSPasteboard *pb = [NSPasteboard generalPasteboard];
    [pb clearContents];
    if (img) [pb writeObjects:@[img]];

    gPresseImage = [gClipboard copy];
    gPresseW = gClipW; gPresseH = gClipH;
    gPressePtsCount = gClipPtsCount;
    memcpy(gPressePts, gClipPts, sizeof gPressePts[0] * (size_t)gClipPtsCount);
    gPresseDerniere = PRESSE_IMAGE;
    gPresseVuPb = [[NSPasteboard generalPasteboard] changeCount];
}

static void hcv_presse_objet_retient(void)
{
    gPresseDerniere = PRESSE_OBJET;
    gPresseVuPb = [[NSPasteboard generalPasteboard] changeCount];
}

/* Le système a-t-il reçu quelque chose depuis notre dernière copie ? */
static BOOL hcv_presse_systeme_plus_recent(void)
{
    return gPresseVuPb < 0 ||
           [[NSPasteboard generalPasteboard] changeCount] != gPresseVuPb;
}

/* UNE IMAGE ARRIVÉE AU PRESSE-PAPIERS DU MAC APRÈS LA CARTE COPIÉE passe
 * devant elle : c'est la dernière copie. Le collage d'un bouton faisait déjà
 * cette vérification ; celui de la carte l'avait oubliée. Rapporté le 18
 * octobre DANS HC (l'application) : Copy Card, puis le bouton de MAC•CAM qui
 * envoie « toscrap » — l'image de la fenêtre CAM au presse-papiers —, puis
 * Coller : la CARTE arrivait. Une image copiée dans une autre application
 * avait le même sort. Une copie de texte, elle, ne la chasse pas : elle ne
 * se colle pas sur la carte. */
static BOOL hcv_presse_image_systeme(void)
{
    return hcv_presse_systeme_plus_recent() &&
           [[NSPasteboard generalPasteboard] canReadObjectForClasses:@[[NSImage class]]
                                                             options:nil];
}

- (void)copy:(id)sender {
    if (object_selection_active()) {
        if (hc_copy_part(gSelected)) { hcv_presse_objet_retient(); return; }
    }

    if (gFloating && gClipboard) {
        hcv_presse_image_retient();          /* écrit aussi le presse-papiers du Mac */
        return;
    }

    Object *card = hc_current_card();
    if (!card) return;
    Object *layer = gEditBackground ? card->bg : card;
    if (!layer) layer = card;
    NSBitmapImageRep *rep = paint_bitmap(layer, (int)[self bounds].size.width,
                                                (int)[self bounds].size.height);
    if (gTool == TOOL_SELRECT && gSelRectActive) {
        copy_rect(rep, gSelStart, gSelEnd);
        hcv_presse_image_retient();
    } else if (gTool == TOOL_LASSO && gLassoActive) {
        copy_freeform(rep, gLassoPts, gLassoCount);
        hcv_presse_image_retient();
    }
}

- (void)cut:(id)sender {
    if (object_selection_active()) {
        if (gSelected == gEditingField) [self endFieldEdit];
        if (hc_cut_part(gSelected)) {
            hcv_presse_objet_retient();
            gSelected = NULL;
            [gView setNeedsDisplay:YES];
            return;
        }
    }

    if (gFloating && gClipboard) {
        [self copy:sender];
        gFloating = NO;
        gFloatDragging = NO;
        [gView setNeedsDisplay:YES];
        return;
    }

    Object *card = hc_current_card();
    if (!card) return;
    Object *layer = gEditBackground ? card->bg : card;
    if (!layer) layer = card;
    NSBitmapImageRep *rep = paint_bitmap(layer, (int)[self bounds].size.width,
                                                (int)[self bounds].size.height);
    hcv_peinture_touchee();   /* voir hcv_peinture_touchee */
    if (gTool == TOOL_SELRECT && gSelRectActive) {
        copy_rect(rep, gSelStart, gSelEnd);
        hcv_presse_image_retient();
        erase_rect(rep, gSelStart, gSelEnd);
        gSelRectActive = NO;
    } else if (gTool == TOOL_LASSO && gLassoActive) {
        copy_freeform(rep, gLassoPts, gLassoCount);
        hcv_presse_image_retient();
        erase_freeform(rep, gLassoPts, gLassoCount);
        gLassoActive = NO;
        gLassoCount = 0;
    }
    [gView setNeedsDisplay:YES];
}

/* ==================== cartes : couper, copier, dupliquer ====================
 *
 * Articles de menu DISTINCTS de Couper et Copier, comme dans HyperCard. Les
 * partager rendrait Cmd-C imprévisible : copy: a déjà trois sens selon le
 * contexte — objet sélectionné, sélection flottante, région de peinture — et
 * la carte en ferait un quatrième dans l'état le plus courant, outil Browse et
 * rien de sélectionné.
 *
 * Coller, lui, reste commun : il se contente de poser ce que le presse-papiers
 * contient. */

- (void)copyCard:(id)sender {
    if (hcv_menu_trappe("Copy Card")) return;   /* la pile détourne l'article */
    (void)sender;
    Object *card = hc_current_card();
    if (!card) return;
    /* Même raison : on copie ce qui est à l'écran, pas ce qui dormait dans le
     * noyau depuis le dernier enregistrement. Si un dessin n'a pas pu
     * redescendre, la copie emporterait l'ancien : on renonce. */
    if (![self flushPaintToKernel]) { NSBeep(); return; }
    if (hc_copy_card(card)) hcv_presse_objet_retient();
}

- (void)cutCard:(id)sender {
    if (hcv_menu_trappe("Cut Card")) return;   /* la pile détourne l'article */
    (void)sender;
    Object *card = hc_current_card();
    if (!card) return;

    /* Lâcher ce que la vue retient de cette carte AVANT qu'elle soit libérée :
     * champ en édition, objet sélectionné, ET le cache de peinture.
     *
     * Ce dernier est indexé par POINTEUR d'objet, et flushPaintToKernel appelle
     * hc_set_paint sur chacune de ses clés. Une carte coupée mais laissée dans
     * le cache faisait donc appeler free sur un objet rendu — plantage dans
     * free, loin de sa cause.
     *
     * On vide APRÈS le flush : ce que la carte avait de peint doit d'abord
     * redescendre dans le noyau, faute de quoi la copie au presse-papiers
     * emporterait un calque périmé. Et si un dessin n'a pas pu redescendre,
     * on renonce AVANT de vider le cache : il serait le seul exemplaire du
     * dessin (revue du 24 octobre). */
    if (gEditingField) [self endFieldEdit];
    gSelected = NULL;
    if (![self flushPaintToKernel]) { NSBeep(); return; }
    [self clearPaintCache];

    if (!hc_cut_card(card)) {
        /* hc_delete_card refuse la dernière carte d'une pile. */
        NSBeep();
        return;
    }
    hcv_presse_objet_retient();
    [gView setNeedsDisplay:YES];
}

- (void)duplicateCard:(id)sender {
    if (hcv_menu_trappe("Duplicate Card")) return;   /* la pile détourne l'article */
    (void)sender;
    Object *card = hc_current_card();
    if (!card) return;

    /* Redescendre la peinture avant de cloner : sans cela le clone emporterait
     * le calque tel qu'il était au dernier enregistrement, et non ce que l'on
     * voit à l'écran. Si un dessin n'a pas pu redescendre, on renonce. */
    if (![self flushPaintToKernel]) { NSBeep(); return; }

    Object *nouvelle = hc_duplicate_card(card);
    if (!nouvelle) { NSBeep(); return; }

    hc_set_current_card(nouvelle);
    gSelected = NULL;
    hc_send(nouvelle, "newCard");
    [gView setNeedsDisplay:YES];
}

- (void)paste:(id)sender {
    /* Une carte d'abord : c'est la nature du presse-papiers qui décide, pas
     * l'outil courant. Déduire du contexte se tromperait dès qu'une carte a
     * été copiée puis l'outil Bouton choisi. */
    /* Une image copiée APRÈS la carte l'emporte : c'est la dernière copie. */
    if (hc_clipboard_has_card() && gPresseDerniere != PRESSE_IMAGE &&
        !hcv_presse_image_systeme()) {
        Object *card = hc_current_card();
        Object *stack = card ? card->owner : NULL;
        Object *nouvelle = stack ? hc_paste_card(stack) : NULL;
        if (nouvelle) {
            /* Coller a pu apporter des icônes de l'autre pile. Le catalogue de
             * travail doit être refait ici : hcicon_edit_bind se contente de
             * comparer les pointeurs, et cette pile étant déjà liée, il ne
             * verrait rien changer — les boutons resteraient vides jusqu'au
             * prochain changement de fenêtre. */
            hcicon_edit_sync(stack);

            hc_set_current_card(nouvelle);
            gSelected = NULL;
            hc_send(nouvelle, "newCard");
            [gView setNeedsDisplay:YES];
        } else {
            /* Seul échec possible ici : le fond de la carte copiée n'existe
             * pas dans cette pile. On le dit, plutôt que de ne rien faire. */
            NSAlert *a = [[NSAlert alloc] init];
            [a setMessageText:@"This card cannot be pasted"];
            [a setInformativeText:@"Its background does not exist in this stack."];
            [a runModal];
        }
        return;
    }

    /* UN BOUTON OU UN CHAMP COPIÉ EN DERNIER SE COLLE QUEL QUE SOIT L'OUTIL,
     * et l'outil Bouton est choisi. MESURÉ DANS HYPERCARD (Basilisk II) par
     * l'utilisatrice le 5 octobre : copier un bouton, prendre un autre
     * outil, Paste — le bouton est collé, et l'outil Bouton sélectionné. Pour
     * un champ, l'outil Champ, par symétrie : NON MESURÉ. */
    BOOL objet_dernier = gPresseDerniere == PRESSE_OBJET &&
                         !hcv_presse_systeme_plus_recent();
    if (hc_clipboard_has_part() &&
        (gTool == TOOL_BUTTON || gTool == TOOL_FIELD || objet_dernier)) {
        if (gTool != TOOL_BUTTON && gTool != TOOL_FIELD) {
            Object *cp = hc_clipboard_part();
            cocoa_choose_tool(cp && cp->type == OBJ_FIELD ? "field" : "button");
        }
        Object *card = hc_current_card();
        if (card) {
            Object *owner = (gEditBackground && card->bg) ? card->bg : card;
            Object *p = hc_paste_part(owner);
            if (p) {
                /* LE CATALOGUE DE TRAVAIL DOIT APPRENDRE CE QUI VIENT D'ARRIVER.
                 *
                 * Coller un bouton transplante son icône dans la pile — et lui
                 * donne un NUMÉRO NEUF quand l'ancien était déjà pris par un
                 * autre dessin. HCicons ne voit pas stack->icons : il en tient
                 * une copie, refaite par hcicon_edit_sync.
                 *
                 * Sans cet appel l'icône était bel et bien dans la pile, et
                 * invisible partout : hcicon_find ne connaissait pas son
                 * nouveau numéro, donc le bouton collé ne dessinait rien et le
                 * panneau ne la listait pas. On la croyait perdue alors
                 * qu'elle était seulement ignorée.
                 *
                 * Le chemin des CARTES faisait déjà cet appel, juste au-dessus.
                 * Celui des objets l'avait oublié : l'invariant est que toute
                 * pose qui touche stack->icons doit être suivie d'un sync. */
                if (card->owner) hcicon_edit_sync(card->owner);

                gSelected = p;
                hc_send(p, p->type == OBJ_BUTTON ? "newButton" : "newField");
                [gView setNeedsDisplay:YES];
                return;
            }
        }
    }

    /* Un objet copié en dernier qui n'a pas pu se coller ci-dessus : on ne
     * colle RIEN, plutôt qu'une image plus ancienne. */
    if (objet_dernier) {
        NSBeep();
        return;
    }

    if (gFloating) {
        [self dropFloating];
    }

    /* L'image à coller : celle du système si elle est plus récente que notre
     * dernière copie, sinon la nôtre. JAMAIS le morceau qui flottait : il a
     * été déplacé, pas copié. */
    NSBitmapImageRep *acoller = nil;
    if (hcv_presse_systeme_plus_recent()) {
        NSPasteboard *pb = [NSPasteboard generalPasteboard];
        NSArray *imgs = [pb readObjectsForClasses:@[[NSImage class]] options:nil];
        if (imgs.count > 0) {
            NSData *tiff = [imgs[0] TIFFRepresentation];
            /* Ramenée au format du dessin : une image grise, sur 1 bit ou
             * planaire faisait lire stamp_clipboard au-delà de ses lignes
             * (revue 2 de Grok). */
            NSBitmapImageRep *ext =
                hcp_canonique([NSBitmapImageRep imageRepWithData:tiff]);
            /* Une image du système que l'on ne peut pas prendre — plus de
             * 20 000 points de côté, ou illisible — se refuse d'un bip.
             * Retomber sur notre dernière copie collerait une AUTRE image,
             * plus ancienne, sans rien dire (revue du 24 octobre). */
            if (!ext) { NSBeep(); return; }
            acoller = ext;
            gClipW = (int)[ext pixelsWide];
            gClipH = (int)[ext pixelsHigh];
            gClipPtsCount = 0;
        }
    }
    if (!acoller && gPresseImage && gPresseDerniere == PRESSE_IMAGE) {
        acoller = [gPresseImage copy];       /* le collage peut se transformer */
        gClipW = gPresseW; gClipH = gPresseH;
        gClipPtsCount = gPressePtsCount;
        memcpy(gClipPts, gPressePts, sizeof gClipPts[0] * (size_t)gPressePtsCount);
    }
    if (acoller) {
        /* LA SÉLECTION, C'EST MAINTENANT LE MORCEAU COLLÉ. L'ancienne restait
         * active après Copy : un clic sur le collage tombait hors d'elle, et
         * mouseDown: le posait au lieu de le prendre. Rapporté par
         * l'utilisatrice DANS HC (l'application) le 24 décembre : « le click
         * sur le paste ne bouge pas la sélection ». Au lasso de même. */
        gSelRectActive  = NO;
        gSelRectDrawing = NO;
        gLassoActive    = NO;
        gLassoCount     = 0;
        gClipboard = acoller;
        gFloating = YES;
        NSRect b = [self bounds];
        gFloatPos = NSMakePoint((b.size.width - gClipW)/2, (b.size.height - gClipH)/2);
        NSRect vu = hcv_visible(self);
        if (!NSEqualRects(vu, b)) {            /* au milieu de ce qu'on voit */
            gFloatPos = NSMakePoint(round(NSMidX(vu) - gClipW / 2.0),
                                    round(NSMidY(vu) - gClipH / 2.0));
        }
        [gView setNeedsDisplay:YES];
    }
}

- (BOOL)validateMenuItem:(NSMenuItem *)item {
    SEL a = [item action];

    /* LE MENU STYLE : actif sur un champ en édition, grisé ailleurs. Ses
     * coches disent ce que la sélection a d'un bout à l'autre — Plain quand
     * elle n'a aucun style, un corps quand elle n'en a qu'un —, comme celles
     * d'HyperCard, qui cochait Plain et 12 sur la capture du 11 octobre.
     * Globales seulement, pas `self` : voir plus bas, Bring Closer. */
    if (a == @selector(styleMenu:)) {
        if (!gEditingField || !gFieldEditor) {
            [item setState:NSControlStateValueOff];
            return NO;
        }
        CGFloat corps = 0;
        int commun = style_plage_commun([gFieldEditor textStorage],
                                        [gFieldEditor selectedRange],
                                        [gFieldEditor typingAttributes], &corps);
        NSInteger t = [item tag];
        BOOL coche = NO;
        if (t == HCV_STYLE_PLAIN)                 coche = (commun == 0);
        else if (t >= HC_BOLD && t <= HC_GROUP)  coche = (commun & (int)t) != 0;
        else if (t > HCV_STYLE_CORPS)            coche = lround(corps) == t - HCV_STYLE_CORPS;
        [item setState:coche ? NSControlStateValueOn : NSControlStateValueOff];
        return YES;
    }

    if (a == @selector(toggleAntialias:)) {
        [item setState:gAntialias ? NSControlStateValueOn : NSControlStateValueOff];
        return YES;
    }

    if (a == @selector(togglePolySouple:)) {
        [item setState:gPolySouple ? NSControlStateValueOn : NSControlStateValueOff];
        return YES;
    }

    if (a == @selector(togglePalette:)) {
        [item setState:[self paletteVisibleForTag:[item tag]]
                        ? NSControlStateValueOn : NSControlStateValueOff];
        return YES;
    }

    if (a == @selector(copy:) || a == @selector(cut:))
        return object_selection_active() || paint_selection_active();

    /* Bring Closer et Send Farther n'ont de sens que sur un objet
     * sélectionné, et chacun se grise À SON EXTRÉMITÉ : la part du dessus ne
     * peut pas monter, celle du dessous ne peut pas descendre. C'est la seule
     * information vraie qu'on puisse donner d'avance, et elle évite de
     * chercher pourquoi « ça ne fait rien ».
     *
     * Aucun appel à `self` ici, contrairement aux articles de peinture :
     * gSelected est une globale, donc la vue que le MENU a capturée à sa
     * construction n'entre pas en jeu — c'est ce qui avait gardé Keep et
     * Revert grisés pour de bon. */
    if (a == @selector(bringCloser:) || a == @selector(sendFarther:)) {
        if (!object_selection_active()) return NO;
        int r = hc_part_number(gSelected);
        if (r <= 0) return NO;
        return (a == @selector(bringCloser:))
               ? (r < parts_du_calque(gSelected)) : (r > 1);
    }

    /* Les articles du menu Paint n'ont de sens que sur une sélection de
     * peinture. HyperCard les grisait de même — et c'est plus sûr que de les
     * laisser cliquables pour ne rien faire.
     *
     * Quatre font exception, parce qu'ils ne transforment pas une sélection :
     * Keep et Revert portent sur la carte entière, Select All en crée une,
     * Clear Picture la vide. Les griser faute de sélection les rendrait
     * inaccessibles au moment précis où on les cherche — juste après un
     * dessin raté, quand plus rien n'est sélectionné. Revert reste grisé tant
     * qu'il n'y a nulle part où revenir : c'est la seule information vraie
     * qu'on puisse en donner d'avance. */
    if (a == @selector(paintOp:)) {
        NSInteger t = [item tag];

        /* LES QUATRE QUI NE DEMANDENT PAS DE SÉLECTION. Les griser faute de
         * sélection rendrait « Select All » impossible à atteindre — il est
         * fait pour en CRÉER une — et « Clear Picture » inutilisable au
         * moment où l'on veut vider un calque entier.
         *
         * TOUTES CES VALIDATIONS PASSENT PAR hcv_calque_courant, et pas par
         * [self paintLayer] : `self` est ici la vue que le MENU a capturée à
         * sa construction, pas la vue active. C'est ce qui gardait Keep,
         * Revert, Select All et Clear Picture grisés pour de bon. Le
         * pourquoi est en tête de hcv_calque_courant. */
        if (t == HCV_PAINT_SELECTALL || t == HCV_PAINT_CLEAR)
            return hcv_calque_courant() != NULL;

        /* Opaque et Transparent portent une COCHE : c'est un mode, pas une
         * action, et l'utilisateur doit voir lequel des deux est en cours.
         * La palette des outils montre déjà le même état ; les deux lisent
         * la même variable, donc elles ne peuvent pas se contredire. */
        if (t == HCV_PAINT_OPAQUE || t == HCV_PAINT_TRANSPARENT) {
            BOOL coche = (t == HCV_PAINT_TRANSPARENT) ? gTransparentBg
                                                      : !gTransparentBg;
            [item setState:coche ? NSControlStateValueOn
                                 : NSControlStateValueOff];
            return YES;
        }

        /* La grille porte une COCHE et ne demande AUCUNE sélection : c'est un
         * réglage de dessin, pas une transformation. La griser faute de
         * sélection la rendrait inatteignable au moment précis où on
         * l'allume — avant de dessiner. */
        if (t == HCV_PAINT_GRID) {
            [item setState:gGrid ? NSControlStateValueOn
                                 : NSControlStateValueOff];
            return YES;
        }

        /* « Draw Centered » : la coche de la grille, et pour la même raison
         * elle ne se grise pas — on l'allume AVANT de tracer la forme. */
        if (t == HCV_PAINT_CENTERED) {
            [item setState:gCentered ? NSControlStateValueOn
                                     : NSControlStateValueOff];
            return YES;
        }
        if (t == HCV_PAINT_MULTIPLE) {
            [item setState:gDrawMultiple ? NSControlStateValueOn
                                         : NSControlStateValueOff];
            return YES;
        }

        /* FatBits porte sa coche comme la grille, mais se GRISE sous un outil
         * qui ne peint pas : là il n'a aucun effet, et un article cochable
         * qui ne fait rien est pire qu'un article grisé. C'est la même règle
         * que partout ailleurs dans ce menu — ne proposer que ce qui agira. */
        if (t == HCV_PAINT_FATBITS) {
            [item setState:gFatBits ? NSControlStateValueOn
                                    : NSControlStateValueOff];
            return hcv_outil_peint();
        }

        /* Pas de coche : il OUVRE une boîte, il ne bascule pas un état. Le
         * cocher laisserait croire qu'un réglage est en cours. */
        if (t == HCV_PAINT_POLYSIDES) return hcv_outil_peint();

        if (t == HCV_PAINT_KEEP) return hcv_calque_courant() != NULL;
        if (t == HCV_PAINT_REVERT) {
            /* paintLayer d'abord : il passe par documentCard, qui peut oublier
             * l'instantané si la carte a changé depuis. Lire gKeepSnap avant
             * lui donnerait un article actif pointant sur un instantané que le
             * clic suivant aurait déjà jeté. */
            Object *l = hcv_calque_courant();
            return l != NULL && gKeepSnap != nil && gKeepLayer == l;
        }
        return paint_selection_active();
    }
    /* « Icône… » reste TOUJOURS disponible, même sans bouton sélectionné : le
     * panneau gère les icônes de la pile, qui sont des ressources. On peut donc
     * en créer et en dessiner avec n'importe quel outil ; faute de bouton, OK
     * referme sans rien attribuer. */
    if (a == @selector(paste:)) {
        /* Une carte se colle quel que soit l'outil : c'est la nature du
         * presse-papiers qui commande, comme dans paste: lui-même. Sans cette
         * branche, l'article restait grisé après « Copier la carte » — la
         * validation n'autorisait que les outils Bouton et Champ. */
        if (hc_clipboard_has_card() && gPresseDerniere != PRESSE_IMAGE &&
            !hcv_presse_image_systeme())
            return YES;
        BOOL objet_dernier = gPresseDerniere == PRESSE_OBJET &&
                             !hcv_presse_systeme_plus_recent();
        if (hc_clipboard_has_part() &&
            (gTool == TOOL_BUTTON || gTool == TOOL_FIELD || objet_dernier))
            return YES;
        /* Même règle que paste: — le morceau qui flotte ne compte pas. */
        if (objet_dernier) return NO;
        return (gPresseImage != nil && gPresseDerniere == PRESSE_IMAGE) ||
               (hcv_presse_systeme_plus_recent() &&
                [[NSPasteboard generalPasteboard] canReadObjectForClasses:@[[NSImage class]] options:nil]);
    }
    return YES;
}

/* LA VUE A LA TAILLE DE LA CARTE, QUOI QUE FASSE LA FENÊTRE. AppKit étire la
 * vue de contenu avec sa fenêtre, et le calque de peinture, créé à la taille
 * de la vue, repartirait de l'image enregistrée : le dessin serait perdu. */
- (void)setFrameSize:(NSSize)newSize {
    if (!NSEqualSizes(_carteTaillee, NSZeroSize)) newSize = _carteTaillee;
    [super setFrameSize:newSize];
    [self setNeedsDisplay:YES];
}

- (void)print:(id)sender {
    (void)sender;
    
    Object *card = [self documentCard];
     
    if (!card) return;
    Object *tab[1] = { card };
    cocoa_print_cards(tab, 1, NULL);   /* le menu imprime la carte ENTIERE */
}

- (void)changeColor:(id)sender {
     
    NSColorPanel *panneau = (NSColorPanel *)sender;
    if (![panneau respondsToSelector:@selector(color)]) return;
    NSColor *c = [panneau color];

    if (gColorTarget) {
        if (gColorTarget == 1) gInkColor  = c;
        else                   gBackColor = c;
        [(NSView *)[gToolPanel contentView] display];
        [gView setNeedsDisplay:YES];
        return;
    }

    if (gEditingField && gFieldEditor) {
        NSRange r = [gFieldEditor selectedRange];
        if (r.length > 0) {
            [[gFieldEditor textStorage]
                addAttribute:NSForegroundColorAttributeName value:c range:r];
        } else {
            NSMutableDictionary *ta =
                [[gFieldEditor typingAttributes] mutableCopy];
            ta[NSForegroundColorAttributeName] = c;
            [gFieldEditor setTypingAttributes:ta];
        }
        [gView setNeedsDisplay:YES];
        return;
    }

    gInkColor = c;
    [gView setNeedsDisplay:YES];
}

- (void)underline:(id)sender {
    gTextUnderline = !gTextUnderline;
    [gView setNeedsDisplay:YES];
}

- (void)commitText {
    if (!gTextActive) return;
    if ([gTextBuf length] > 0) {
        Object *card = hc_current_card();
        Object *layer = gEditBackground ? card->bg : card;
        if (!layer) layer = card;
        if (layer) {
            NSBitmapImageRep *rep = paint_bitmap(layer, (int)[self bounds].size.width,
                                                        (int)[self bounds].size.height);
            hcv_peinture_touchee();   /* voir hcv_peinture_touchee */
            stamp_text(rep, gTextBuf, gTextPos);
        }
    }
    gTextActive = NO;
    gTextBuf = nil;
    [self setNeedsDisplay:YES];
}

- (void)changeFont:(id)sender {
    Object *tgt = gFontTarget ? gFontTarget
                    : (gEditingField ? gEditingField
                    : ((gSelected && gTool != TOOL_BROWSE) ? gSelected : NULL));

    NSFont *nf = [sender convertFont:(tgt ? obj_font(tgt, 12) : text_font())];

    if (tgt) {
            NSFontManager *fm = [NSFontManager sharedFontManager];
            NSFontTraitMask tr = [fm traitsOfFont:nf];

            NSFontDescriptor *pd =
                [[nf fontDescriptor] fontDescriptorWithSymbolicTraits:
                    [[nf fontDescriptor] symbolicTraits] &
                    ~(NSFontDescriptorTraitBold | NSFontDescriptorTraitItalic)];
            NSFont *plain = [NSFont fontWithDescriptor:pd size:[nf pointSize]];
            if (!plain) {
                plain = nf;
                if (tr & NSBoldFontMask)
                    plain = [fm convertFont:plain toNotHaveTrait:NSBoldFontMask];
                if (tr & NSItalicFontMask)
                    plain = [fm convertFont:plain toNotHaveTrait:NSItalicFontMask];
            }
            if (!plain) plain = nf;

            free(tgt->textfont);
            NSString *fam = [plain familyName];
            if (!fam || [fam hasPrefix:@"."]) {
                tgt->textfont = NULL;
            } else {
                tgt->textfont = strdup([fam UTF8String]);
            }
            tgt->textsize = (int)[nf pointSize];

            int st = tgt->textstyle & ~(HC_BOLD | HC_ITALIC);
            if (tr & NSBoldFontMask)   st |= HC_BOLD;
            if (tr & NSItalicFontMask) st |= HC_ITALIC;
            tgt->textstyle = st;

            if (tgt == gEditingField && gFieldEditor)
                [gFieldEditor setFont:obj_font(tgt, 12)];

            [fm setSelectedFont:obj_font(tgt, 12) isMultiple:NO];
            hc_sync_size_field(tgt);
        } else {
        gTextFont = nf;
        gTextSize = (int)[nf pointSize];
    }
    [[NSFontManager sharedFontManager] setSelectedFont:nf isMultiple:NO];
    [gView setNeedsDisplay:YES];
}

static int gColorTarget = 0;

- (void)showDrawColorPanel:(BOOL)ink {
    gColorTarget = ink ? 1 : 2;
    NSColorPanel *p = [NSColorPanel sharedColorPanel];
    [p setColor:(ink ? gInkColor : gBackColor)];
    [[self window] makeFirstResponder:self];
    [p orderFront:nil];
}

- (void)changeAttributes:(id)sender {
    [gView setNeedsDisplay:YES];
}

- (NSFontPanelModeMask)validModesForFontPanel:(NSFontPanel *)fontPanel {
    return NSFontPanelModesMaskStandardModes;
}

- (void)ditherSelection:(id)sender {
    if (hcv_menu_trappe("Dither Selection")) return;   /* la pile détourne l'article */
    if (gFloating && gClipboard) {
        dither_region(gClipboard, 0, 0, gClipW-1, gClipH-1, NULL, 0);
        gFloatOrig = nil;      /* modifiée sur place : l'originale n'est plus elle */
        gFloatEtiree = nil;
        [gView setNeedsDisplay:YES];
        return;
    }
    Object *card = hc_current_card();
    if (!card) return;
    Object *layer = gEditBackground ? card->bg : card;
    if (!layer) layer = card;
    NSBitmapImageRep *rep = paint_bitmap(layer, (int)[self bounds].size.width,
                                                (int)[self bounds].size.height);
    hcv_peinture_touchee();   /* voir hcv_peinture_touchee */
    if (gSelRectActive) {
        dither_region(rep, (int)MIN(gSelStart.x,gSelEnd.x), (int)MIN(gSelStart.y,gSelEnd.y),
                           (int)MAX(gSelStart.x,gSelEnd.x), (int)MAX(gSelStart.y,gSelEnd.y),
                           NULL, 0);
        [gView setNeedsDisplay:YES];
        return;
    }
    if (gLassoActive && gLassoCount >= 3) {
        double minx=gLassoPts[0].x, maxx=minx, miny=gLassoPts[0].y, maxy=miny;
        for (int i=1;i<gLassoCount;i++){
            if(gLassoPts[i].x<minx)minx=gLassoPts[i].x;
            if(gLassoPts[i].x>maxx)maxx=gLassoPts[i].x;
            if(gLassoPts[i].y<miny)miny=gLassoPts[i].y;
            if(gLassoPts[i].y>maxy)maxy=gLassoPts[i].y;
        }
        dither_region(rep, (int)floor(minx), (int)floor(miny),
                           (int)ceil(maxx),  (int)ceil(maxy),
                           gLassoPts, gLassoCount);
        [gView setNeedsDisplay:YES];
        return;
    }
    dither_region(rep, 0, 0, (int)[rep pixelsWide]-1, (int)[rep pixelsHigh]-1, NULL, 0);
    [gView setNeedsDisplay:YES];
}

/* ═══ FLATTEN COLORS ═══════════════════════════════════════════════════
 *
 * Des aplats de couleur, à côté de Dither : voulu par l'utilisatrice le 21
 * décembre, une extension décidée par elle. Les mêmes cibles que Dither —
 * ce qui flotte, sinon la sélection, sinon le lasso, sinon toute la couche
 * —, et une fenêtre qui demande le nombre de couleurs, de 2 à 32 (8 au
 * départ), l'aperçu suivant le curseur. Cancel rend l'image d'avant. Le
 * calcul est celui de HC-Web : hcp_aplats, HC/hc_pixels.h. */
static NSBitmapImageRep *gAplatsRep, *gAplatsAvant;
static int gAplatsZone[4], gAplatsNPoly, gAplatsN = 8;
static NSPoint *gAplatsPoly;
static NSTextField *gAplatsVu;

- (void)aplatsApplique {
    if (!gAplatsRep || !gAplatsAvant) return;
    paint_restore(gAplatsRep, gAplatsAvant);
    paint_aplats(gAplatsRep, gAplatsZone[0], gAplatsZone[1], gAplatsZone[2], gAplatsZone[3],
                 gAplatsPoly, gAplatsNPoly, gAplatsN);
    [gAplatsVu setStringValue:[NSString stringWithFormat:@"%d", gAplatsN]];
    [self setNeedsDisplay:YES];
    [self displayIfNeeded];
}

- (void)aplatsGlisse:(NSSlider *)curseur {
    gAplatsN = (int)[curseur integerValue];
    [self aplatsApplique];
}

- (void)flattenColors:(id)sender {
    (void)sender;
    if (hcv_menu_trappe("Flatten Colors")) return;   /* la pile détourne l'article */
    BOOL flotte = (gFloating && gClipboard);
    NSBitmapImageRep *rep = nil;
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    gAplatsPoly = NULL; gAplatsNPoly = 0;
    if (flotte) {
        rep = gClipboard; x1 = gClipW - 1; y1 = gClipH - 1;
    } else {
        Object *card = hc_current_card();
        if (!card) return;
        Object *layer = gEditBackground ? card->bg : card;
        if (!layer) layer = card;
        rep = paint_bitmap(layer, (int)[self bounds].size.width, (int)[self bounds].size.height);
        if (!rep) return;
        x1 = (int)[rep pixelsWide] - 1; y1 = (int)[rep pixelsHigh] - 1;
        if (gSelRectActive) {
            x0 = (int)MIN(gSelStart.x, gSelEnd.x); y0 = (int)MIN(gSelStart.y, gSelEnd.y);
            x1 = (int)MAX(gSelStart.x, gSelEnd.x); y1 = (int)MAX(gSelStart.y, gSelEnd.y);
        } else if (gLassoActive && gLassoCount >= 3) {
            double minx = gLassoPts[0].x, maxx = minx, miny = gLassoPts[0].y, maxy = miny;
            for (int i = 1; i < gLassoCount; i++) {
                minx = MIN(minx, gLassoPts[i].x); maxx = MAX(maxx, gLassoPts[i].x);
                miny = MIN(miny, gLassoPts[i].y); maxy = MAX(maxy, gLassoPts[i].y);
            }
            x0 = (int)floor(minx); y0 = (int)floor(miny);
            x1 = (int)ceil(maxx);  y1 = (int)ceil(maxy);
            gAplatsPoly = gLassoPts; gAplatsNPoly = gLassoCount;
        }
        [self beginPaintUndo];
        hcv_peinture_touchee();   /* voir hcv_peinture_touchee */
    }
    gAplatsRep = rep;
    gAplatsAvant = paint_copy(rep);
    gAplatsZone[0] = x0; gAplatsZone[1] = y0; gAplatsZone[2] = x1; gAplatsZone[3] = y1;

    NSAlert *a = [[NSAlert alloc] init];
    [a setMessageText:@"Flatten Colors"];
    [a setInformativeText:@"Number of colors"];
    [a addButtonWithTitle:@"OK"];
    [a addButtonWithTitle:@"Cancel"];
    NSView *v = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 240, 24)];
    NSSlider *curseur = [NSSlider sliderWithValue:gAplatsN minValue:2 maxValue:32
                                           target:self action:@selector(aplatsGlisse:)];
    [curseur setFrame:NSMakeRect(0, 0, 200, 24)];
    [curseur setContinuous:YES];
    gAplatsVu = [NSTextField labelWithString:@""];
    [gAplatsVu setFrame:NSMakeRect(208, 3, 32, 18)];
    [v addSubview:curseur];
    [v addSubview:gAplatsVu];
    [a setAccessoryView:v];
    [self aplatsApplique];

    if ([a runModal] != NSAlertFirstButtonReturn) {
        paint_restore(rep, gAplatsAvant);
    } else if (flotte) {
        gFloatOrig = nil;      /* modifiée sur place : l'originale n'est plus elle */
        gFloatEtiree = nil;
    }
    gAplatsRep = nil; gAplatsAvant = nil; gAplatsVu = nil; gAplatsPoly = NULL;
    [self setNeedsDisplay:YES];
}

- (void)popupFlashTick:(NSTimer *)timer {
    if (!gPopupTarget || gPopupChosenRow < 0) { close_popup_menu(); return; }
    gPopupFlashInverted = !gPopupFlashInverted;
    if (--gPopupFlashToggles <= 0) {
        NSInteger row = gPopupChosenRow;
        [timer invalidate];
        gPopupFlashTimer = nil;
        choose_popup_row(self, row);
        return;
    }
    [self setNeedsDisplay:YES];
}

- (void)keyDown:(NSEvent *)event {
    /* Le site jumeau de hcv_touche_suit : une lecture d'événement qui lève
     * une exception. -characterAtIndex:0 sur une chaîne VIDE en lève une, et
     * une touche morte peut en donner une — performKeyEquivalent: le teste
     * déjà, « touche morte, accent en cours ». Lu dans le code, non mesuré.
     * Zéro ne correspond à aucune touche servie plus bas. */
    NSString *nues0 = [event charactersIgnoringModifiers];
    unichar key = [nues0 length] ? [nues0 characterAtIndex:0] : 0;
    NSUInteger mods = [event modifierFlags];
    BOOL cmd = (mods & NSEventModifierFlagCommand) != 0;

    if (gPopupTarget && !cmd) {
        if (gPopupFlashTimer) return;
        NSInteger count = gPopupItems.count;
        if (key == 27) { close_popup_menu(); [self setNeedsDisplay:YES]; return; }
        if (key == NSUpArrowFunctionKey) {
            NSInteger row = gPopupKeyboardRow < 0 ? count - 1 : gPopupKeyboardRow - 1;
            while (row >= 0 && !popup_row_is_enabled(row)) row--;
            if (row >= 0) { gPopupKeyboardRow = row; [self setNeedsDisplay:YES]; }
            return;
        }
        if (key == NSDownArrowFunctionKey) {
            NSInteger row = gPopupKeyboardRow < 0 ? 0 : gPopupKeyboardRow + 1;
            while (row < count && !popup_row_is_enabled(row)) row++;
            if (row < count) { gPopupKeyboardRow = row; [self setNeedsDisplay:YES]; }
            return;
        }
        if ((key == NSEnterCharacter || key == NSCarriageReturnCharacter) &&
            popup_row_is_enabled(gPopupKeyboardRow)) {
            flash_popup_selection(self, gPopupKeyboardRow); return;
        }
        return;
    }

    if (gFloating && !cmd) {
        if (key == NSEnterCharacter || key == NSCarriageReturnCharacter) {
            [self dropFloating];
            return;
        }
        /* Échap ou Suppression abandonnent la zone flottante.
         *
         * Elle n'est ni gSelRectActive ni gLassoActive — ces drapeaux ont été
         * baissés au soulèvement — donc les cas de suppression plus bas ne la
         * voyaient pas, et la touche restait sans effet.
         *
         * Le geste sert surtout après un Option-glisser : on duplique, on
         * change d'avis, et l'on jette la copie sans avoir à la déposer puis
         * à la resélectionner. Après un glissement ordinaire, le calque a
         * déjà été effacé au soulèvement : abandonner supprime alors vraiment
         * la zone, ce qui est bien ce qu'on attend de Suppression. */
        if (key == 27 || key == NSDeleteCharacter || key == NSDeleteFunctionKey) {
            hcv_efface_peinture_choisie();
            return;
        }
    }

    if (gTool == TOOL_TEXT && gTextActive && !cmd) {
        if (key == 27) {
            gTextActive = NO;
            [self setNeedsDisplay:YES];
            return;
        }
        if (key == NSDeleteCharacter || key == NSBackspaceCharacter) {
            NSUInteger n = [gTextBuf length];
            if (n > 0) [gTextBuf deleteCharactersInRange:NSMakeRange(n-1, 1)];
            [self setNeedsDisplay:YES];
            return;
        }
        NSString *chars = [event characters];
        if ([chars length] > 0) {
            if ([chars isEqualToString:@"\r"]) chars = @"\n";
            [gTextBuf appendString:chars];
            [self setNeedsDisplay:YES];
        }
        return;
    }

    /* Le lasso ou le rectangle de peinture : la même fonction que
     * « type numToChar(8) » d'un script (cocoa_type_text). */
    if ((key == NSDeleteCharacter || key == NSDeleteFunctionKey) &&
        hcv_efface_peinture_choisie())
        return;

    /* UN POLYGONE NE DISPARAÎT JAMAIS PAR DELETE. Demandé par l'utilisatrice
     * — « faudra pas faire disparaître tout le bouton avec la touche
     * Delete ! » : on veut ôter un sommet, et le bouton entier partait. Delete
     * ôte le sommet choisi s'il en reste plus de trois ; sinon, un bip. Le
     * bouton entier s'enlève par Couper (⌘X), un geste délibéré que Coller
     * rattrape. */
    if ((key == NSDeleteCharacter || key == NSDeleteFunctionKey) &&
        gSelected && gTool != TOOL_BROWSE && hc_est_polygone(gSelected)) {
        if (gSelected == gPolyEdite && gPolySommetChoisi >= 0 &&
            hc_sommet_ote(gSelected, gPolySommetChoisi)) {
            gPolySommetChoisi = -1;
            [self setNeedsDisplay:YES];
        } else {
            NSBeep();
        }
        return;
    }

    if ((key == NSDeleteCharacter || key == NSDeleteFunctionKey) &&
        gSelected && gTool != TOOL_BROWSE) {
        hc_delete_part(gSelected);
        gSelected = NULL;
        [self setNeedsDisplay:YES];
        return;
    }

    /* En dernier, une fois écartés les modes propres à HC — menu déroulant,
     * zone flottante, outil Texte, suppressions. Ceux-là sont à nous et
     * gardent la main ; tout le reste appartient à la pile, qui peut
     * maintenant nommer la touche. */
    if ([self envoieToucheHyperCard:event]) return;

    [super keyDown:event];
}

- (void)inkChosen:(id)sender {
    gInk = (HCInk)[sender tag];
     
}

- (BOOL)isFlipped { return YES; }

/* LA FENÊTRE N'A PLUS FORCÉMENT LA TAILLE DE LA CARTE, le 24 décembre.
 *
 * Deux demandes de l'utilisatrice, le même jour : la palette Scroll, pour les
 * cartes plus grandes que l'écran, et la poignée de la fenêtre — « changer la
 * taille de la fenêtre pas de la pile, et si la fenêtre est plus large ou plus
 * grande on aurait une zone grise ».
 *
 * La vue garde TOUJOURS la taille de la carte — le calque de peinture est créé
 * à cette taille, et la souris, le dessin et l'impression n'en savent rien. Elle
 * se glisse dans une vue défilante sans barres, qui suit, elle, la fenêtre.
 * SEULEMENT QUAND IL LE FAUT : la poignée tirée, ou la carte trop grande.
 * Une pile ordinaire garde ainsi la vue toute simple d'avant. (Toutes y
 * étaient d'abord ; le triangle disparu du film de la cheminée les en a fait
 * sortir, à tort : il manque aussi dans la 1.1.4. docs/mesures/scroll.txt.)
 *
 * Une pile s'ouvre à la taille de sa carte, ou de l'écran si elle le passe.
 * Le seuil ne compte pas le Dock : une fenêtre qui passait un peu dessous
 * n'est pas rognée pour autant. */

static BOOL hcv_deborde(NSScreen *ecran, CGFloat l, CGFloat h)
{
    if (!ecran) ecran = [NSScreen mainScreen];
    if (!ecran) return NO;
    NSRect tout = [ecran frame], vis = [ecran visibleFrame];
    CGFloat titre = NSHeight([NSWindow frameRectForContentRect:NSMakeRect(0, 0, 100, 100)
                                  styleMask:NSWindowStyleMaskTitled]) - 100;
    return l > NSWidth(tout) || h + titre > NSMaxY(vis) - NSMinY(tout);
}

/* Le bouton vert de la fenêtre : la carte entière, ou ce qui tient. */
NSRect hcv_cadre_entier(HCView *v, NSRect place)
{
    NSWindow *win = [v window];
    if (!win) return place;
    NSRect c = [win contentRectForFrameRect:place];
    NSSize s = [v bounds].size;
    NSRect n = [win frameRectForContentRect:
                   NSMakeRect(0, 0, MIN(s.width, floor(NSWidth(c))),
                                    MIN(s.height, floor(NSHeight(c))))];
    NSRect f = [win frame];
    n.origin.x = MAX(NSMinX(place), MIN(NSMinX(f), NSMaxX(place) - NSWidth(n)));
    n.origin.y = MAX(NSMinY(place), MIN(NSMaxY(f) - NSHeight(n), NSMaxY(place) - NSHeight(n)));
    return n;
}

BOOL hcv_carte_deborde(int l, int h)
{
    return hcv_deborde([[gView window] screen], l, h);
}

/* Entrer dans la vue défilante, ou en sortir. La vue garde la taille de la
 * carte d'un bout à l'autre (setFrameSize:), donc le dessin ne craint rien. */
- (void)defileDans:(NSWindow *)win taille:(NSSize)carte oui:(BOOL)oui {
    NSScrollView *d = [self enclosingScrollView];
    BOOL dedans = d != nil;
    if (oui == dedans) {
        if (!NSEqualSizes([self frame].size, carte)) [self setFrameSize:carte];
        return;
    }
    /* Le clavier peut être à la vue, ou à l'éditeur d'un champ, dedans. */
    NSResponder *clavier = [win firstResponder];
    if (![clavier isKindOfClass:[NSView class]] ||
        ![(NSView *)clavier isDescendantOf:self]) clavier = nil;
    NSRect f = NSMakeRect(0, 0, carte.width, carte.height);
    if (oui) {
        d = [[NSScrollView alloc] initWithFrame:f];
        [d setContentView:[[HCClip alloc] initWithFrame:f]];
        [d setHasVerticalScroller:NO];
        [d setHasHorizontalScroller:NO];
        [d setBorderType:NSNoBorder];
        [d setDrawsBackground:YES];
        [d setBackgroundColor:[NSColor colorWithCalibratedWhite:0.6 alpha:1]];
        [d setAutomaticallyAdjustsContentInsets:NO];
        [d setHorizontalScrollElasticity:NSScrollElasticityNone];
        [d setVerticalScrollElasticity:NSScrollElasticityNone];
        [[d contentView] setPostsBoundsChangedNotifications:YES];
        [win setContentView:d];
        [self setAutoresizingMask:NSViewNotSizable];
        [self setFrame:f];
        [d setDocumentView:self];
    } else {
        [d setDocumentView:nil];
        [self setFrame:f];
        [self setAutoresizingMask:NSViewWidthSizable | NSViewHeightSizable];
        [win setContentView:self];
    }
    if (clavier) [win makeFirstResponder:clavier];
    [self setNeedsDisplay:YES];
}

/* La fenêtre a changé de taille, ou va le faire (Hcdocument.m). `bouge` : la
 * poignée est prise, on entre dans la vue défilante sans attendre. Sinon, la
 * fenêtre revenue à la taille de sa carte retrouve sa vue toute simple. */
- (void)ajusteFenetre:(BOOL)bouge {
    NSWindow *win = [self window];
    if (!win || NSEqualSizes(_carteTaillee, NSZeroSize)) return;
    NSSize c = [win contentRectForFrameRect:[win frame]].size;
    [self defileDans:win taille:_carteTaillee
                 oui:bouge || !NSEqualSizes(c, _carteTaillee)];
    if (self == gView) hcv_scroll_maj();
}

- (void)applyStackSize {
    Object *card = [self documentCard];
    if (!card) return;
    Object *stack = card->owner;
    while (stack && stack->type != OBJ_STACK) stack = stack->owner;
    if (!stack) return;
    int w = stack->w > 0 ? stack->w : 512;
    int h = stack->h > 0 ? stack->h : 342;

    NSWindow *win = [self window];
    if (!win) return;
    /* Appelée à chaque ligne de la boîte de message : la fenêtre ne se
     * retaille que pour une autre pile, ou une carte qui a changé de taille.
     * Sans quoi elle reprendrait à chaque fois ce que la poignée a fait. */
    if (stack == _pileTaillee && NSEqualSizes(_carteTaillee, NSMakeSize(w, h))) {
        [self updateWindowTitle];
        [self setNeedsDisplay:YES];
        return;
    }
    _pileTaillee  = stack;
    _carteTaillee = NSMakeSize(w, h);
    NSRect frame = [win frame];
    NSRect content = NSMakeRect(0, 0, w, h);
    BOOL grande = hcv_deborde([win screen], w, h);
    NSRect vis = [([win screen] ?: [NSScreen mainScreen]) visibleFrame];
    if (grande) {
        NSRect place = [win contentRectForFrameRect:vis];
        content.size.width  = MIN(w, floor(NSWidth(place)));
        content.size.height = MIN(h, floor(NSHeight(place)));
    }
    [self defileDans:win taille:NSMakeSize(w, h) oui:grande];
    if (!([win styleMask] & NSWindowStyleMaskResizable)) {
        [win setStyleMask:[win styleMask] | NSWindowStyleMaskResizable];
        [win setCollectionBehavior:NSWindowCollectionBehaviorFullScreenNone];
        [win setContentMinSize:NSMakeSize(120, 80)];
    }
    NSRect newFrame = [win frameRectForContentRect:content];
    newFrame.origin = frame.origin;
    newFrame.origin.y = frame.origin.y + frame.size.height - newFrame.size.height;
    if (grande) {                        /* rangée dans l'écran */
        newFrame.origin.x = MAX(NSMinX(vis), MIN(NSMinX(newFrame), NSMaxX(vis) - NSWidth(newFrame)));
        newFrame.origin.y = MAX(NSMinY(vis), MIN(NSMinY(newFrame), NSMaxY(vis) - NSHeight(newFrame)));
    }
    [win setFrame:newFrame display:YES animate:NO];
    [self ajusteFenetre:NO];
    [self updateWindowTitle];
    [self setNeedsDisplay:YES];
}

- (void)installPolySidesPalette {
    /* Les mêmes mesures que la palette, lues au même endroit : une taille
     * recopiée ici aurait fini par ne plus correspondre au contenu. */
    CGFloat cell = 46, gap = 3, margin = 6;
    CGFloat w = margin*2 + NUM_POLYCHOIX*cell + (NUM_POLYCHOIX-1)*gap;
    CGFloat h = margin*2 + cell;
    gPolySidesPanel = [[NSPanel alloc]
        initWithContentRect:NSMakeRect(220, 170, w, h)
                  styleMask:(NSWindowStyleMaskTitled | NSWindowStyleMaskUtilityWindow |
                             NSWindowStyleMaskClosable | NSWindowStyleMaskNonactivatingPanel)
                    backing:NSBackingStoreBuffered defer:NO];
    [gPolySidesPanel setTitle:@"Polygon Sides"];
    [gPolySidesPanel setFloatingPanel:YES];
    [gPolySidesPanel setBecomesKeyOnlyIfNeeded:YES];
    [gPolySidesPanel setHidesOnDeactivate:YES];
    [gPolySidesPanel setReleasedWhenClosed:NO];
    PolySidesPalette *grid =
        [[PolySidesPalette alloc] initWithFrame:NSMakeRect(0, 0, w, h)];
    [gPolySidesPanel setContentView:grid];
    [gPolySidesPanel makeKeyAndOrderFront:nil];
}

/* LE DOUBLE-CLIC SUR L'OUTIL TEXTE. Dans HyperCard, il ouvre la fenêtre des
 * polices et des styles du texte peint — c'est là, et non dans un menu
 * Style, qu'on les choisit : mesuré DANS HYPERCARD (Basilisk II) par
 * l'utilisatrice le 4 décembre. HC ouvre le panneau des polices du système,
 * celui qui change déjà le texte peint par le menu Format (changeFont:, plus
 * haut), avec la police courante choisie. La vue devient le premier
 * répondant : c'est à elle que le panneau envoie changeFont:. */
- (void)showTextStylePanel {
    [[self window] makeFirstResponder:self];
    [[NSFontManager sharedFontManager] setSelectedFont:text_font() isMultiple:NO];
    [[NSFontManager sharedFontManager] orderFrontFontPanel:self];
}

- (void)showPolySidesPalette {
    if (!gPolySidesPanel) { [self installPolySidesPalette]; return; }
    [gPolySidesPanel makeKeyAndOrderFront:nil];
    hcv_palette_maj(gPolySidesPanel);
}

- (void)installWidthPalette {
    int cols = 4, rows = 3;
    CGFloat cell = 40, gap = 3, margin = 6;
    CGFloat w = margin*2 + cols*cell + (cols-1)*gap;
    CGFloat h = margin*2 + rows*cell + (rows-1)*gap;
    gWidthPanel = [[NSPanel alloc]
        initWithContentRect:NSMakeRect(200, 150, w, h)
                  styleMask:(NSWindowStyleMaskTitled | NSWindowStyleMaskUtilityWindow | NSWindowStyleMaskClosable |
                             NSWindowStyleMaskNonactivatingPanel)
                    backing:NSBackingStoreBuffered defer:NO];
    [gWidthPanel setTitle:@"Line Size"];
    [gWidthPanel setFloatingPanel:YES];
    [gWidthPanel setBecomesKeyOnlyIfNeeded:YES];
    [gWidthPanel setHidesOnDeactivate:YES];
    [gWidthPanel setReleasedWhenClosed:NO];
    WidthPalette *grid = [[WidthPalette alloc] initWithFrame:NSMakeRect(0, 0, w, h)];
    [gWidthPanel setContentView:grid];
    [gWidthPanel makeKeyAndOrderFront:nil];
}

- (void)installBrushPalette {
    int cols = 4, rows = (NUM_BRUSHES + cols - 1) / cols;
    CGFloat cell = 34, gap = 3, margin = 6;
    CGFloat w = margin*2 + cols*cell + (cols-1)*gap;
    CGFloat h = margin*2 + rows*cell + (rows-1)*gap;
    gBrushPanel = [[NSPanel alloc]
        initWithContentRect:NSMakeRect(250, 300, w, h)
                  styleMask:(NSWindowStyleMaskTitled | NSWindowStyleMaskUtilityWindow | NSWindowStyleMaskClosable |
                             NSWindowStyleMaskNonactivatingPanel)
                    backing:NSBackingStoreBuffered defer:NO];
    [gBrushPanel setTitle:@"Brushes"];
    [gBrushPanel setFloatingPanel:YES];
    [gBrushPanel setBecomesKeyOnlyIfNeeded:YES];
    [gBrushPanel setHidesOnDeactivate:YES];
    [gBrushPanel setReleasedWhenClosed:NO];
    BrushPalette *grid = [[BrushPalette alloc] initWithFrame:NSMakeRect(0, 0, w, h)];
    [gBrushPanel setContentView:grid];
    [gBrushPanel makeKeyAndOrderFront:nil];
}

/* ═══ Les articles du menu Paint ════════════════════════════════════════
 *
 * Une seule action pour les huit : l'étiquette de l'article dit laquelle.
 * Toutes suivent le même chemin — trouver la zone, prendre l'instantané
 * d'annulation, transformer, redessiner — et l'écrire huit fois serait huit
 * occasions d'en oublier un morceau.
 *
 * La ZONE, c'est la sélection : le polygone du lasso s'il est actif, sinon le
 * rectangle des fourmis. Sans sélection il ne se passe rien, et
 * validateMenuItem: grise les articles pour le dire d'avance — c'est ce que
 * faisait HyperCard, et c'est plus sûr que d'appliquer à toute la carte une
 * transformation qu'on ne pourrait plus distinguer d'une fausse manœuvre. */
/* Y a-t-il de quoi travailler ? Rend NO sans rien toucher si non. */
static BOOL hcv_zone_peinture(int *x0, int *y0, int *x1, int *y1,
                              NSPoint **poly, int *npoly)
{
    *poly = NULL; *npoly = 0;

    if (gLassoActive && gLassoCount >= 3) {
        double minx = gLassoPts[0].x, maxx = minx;
        double miny = gLassoPts[0].y, maxy = miny;
        for (int i = 1; i < gLassoCount; i++) {
            if (gLassoPts[i].x < minx) minx = gLassoPts[i].x;
            if (gLassoPts[i].x > maxx) maxx = gLassoPts[i].x;
            if (gLassoPts[i].y < miny) miny = gLassoPts[i].y;
            if (gLassoPts[i].y > maxy) maxy = gLassoPts[i].y;
        }
        *x0 = (int)floor(minx); *y0 = (int)floor(miny);
        *x1 = (int)ceil(maxx);  *y1 = (int)ceil(maxy);
        *poly = gLassoPts; *npoly = gLassoCount;
        return YES;
    }
    if (gSelRectActive) {
        *x0 = (int)MIN(gSelStart.x, gSelEnd.x);
        *x1 = (int)MAX(gSelStart.x, gSelEnd.x);
        *y0 = (int)MIN(gSelStart.y, gSelEnd.y);
        *y1 = (int)MAX(gSelStart.y, gSelEnd.y);
        return YES;
    }
    return NO;
}

- (void)paintOp:(id)sender
{
    /* Un script peut détourner l'article, comme pour les autres menus :
     *
     *     on doMenu what
     *       if what is "Revert" then answer "Pas sur cette carte."
     *       else pass doMenu
     *     end doMenu
     *
     * Le détournement se fait ICI et pas dans paintOpTag : celui-ci est aussi
     * le chemin qu'emprunte « doMenu "Invert" » venu d'un script, et l'y
     * mettre ferait rappeler le gestionnaire par lui-même. gDansDoMenu couvre
     * déjà ce cas, mais un seul garde vaut mieux que deux qui doivent
     * s'accorder. */
    if (hcv_menu_trappe([[sender title] UTF8String])) return;
    [self paintOpTag:[sender tag]];
}

/* Séparée de l'action pour que « doMenu "Invert" » y arrive aussi : un script
 * n'a pas d'article de menu à envoyer, donc pas d'étiquette à lire.
 *
 * TOUT PASSE PAR gView, ET AUCUN `self` NE SUBSISTE ICI.
 *
 * `self` est la vue que le MENU a capturée à sa construction — la première
 * fenêtre ouverte — et non celle qu'on regarde. Le fichier avertit de ce
 * piège à deux endroits déjà, pour Keep, Revert et les validations, et cette
 * méthode l'ignorait sur onze lignes.
 *
 * Signalé à l'usage sous sa forme la plus spectaculaire : « Clear Picture »
 * choisi dans la pile demo EFFAÇAIT la carte de la pile « Sans titre ». Et
 * pour cause — [self documentCard] rendait la carte de la vue capturée, qui
 * n'est pas le document actif ; toute la méthode travaillait donc sur la
 * mauvaise pile dès qu'il y avait plus d'une fenêtre.
 *
 * On ne corrige pas « Clear Picture » : on retire le `self` de la méthode.
 * N'en traiter qu'un aurait laissé les dix autres, qui sont le même défaut
 * attendant un autre signalement.
 *
 * L'autre chemin, « doMenu » venu d'un script, appelle déjà
 * [gView paintOpTag:] : self y valait gView, et rien n'y change. */
- (void)paintOpTag:(NSInteger)quoi
{
    /* Keep et Revert portent sur la carte entière, pas sur une sélection : ils
     * passent donc AVANT qu'on en cherche une. Les exiger derrière le test de
     * zone les rendrait inutilisables au moment où on en a le plus besoin —
     * juste après un dessin raté, quand plus rien n'est sélectionné. */
    if (quoi == HCV_PAINT_KEEP)   { [gView keepPaint];   return; }
    if (quoi == HCV_PAINT_REVERT) { [gView revertPaint]; return; }

    /* SELECT ALL, CLEAR PICTURE, OPAQUE ET TRANSPARENT, pour la même raison :
     * aucun ne transforme une sélection. Les deux premiers en FONT une ou la
     * vident, les deux derniers changent le mode de dessin.
     *
     * Le corps de Select All et de Clear Picture vivait dans cocoa_do_menu,
     * qui n'est appelé que par « doMenu ». Les scripts les avaient donc, la
     * SOURIS non : aucun article de menu ne les servait. Les remonter ici
     * donne une seule mise en œuvre et trois portes — l'article de menu, le
     * script, et la palette pour la transparence — qui ne peuvent plus
     * diverger. C'est la règle qu'on s'applique partout ailleurs. */
    if (quoi == HCV_PAINT_SELECTALL) {
        /* gView ET PAS self. `self` est ici la vue que le MENU a capturée à
         * sa construction — la première fenêtre ouverte —, pas celle qu'on
         * regarde. Le fichier le dit déjà pour Keep, Revert et les
         * validations, et Select All l'ignorait : la sélection prenait la
         * taille de la carte de la PREMIÈRE pile, appliquée à la carte de la
         * seconde. Signalé à l'usage, exactement sous cette forme. */
        /* L'outil Select vient avec : Cut, Copy et Clear n'agissent sur le
         * rectangle qu'avec lui (paint_selection_active). Le pinceau en main,
         * Select All entourait la carte et les laissait gris. MESURÉ DANS HC
         * par l'utilisatrice le 22 décembre, dans l'appli et dans HC-Web
         * (web/hote.c, même correction). HyperCard : NON MESURÉ. */
        if (gTool != TOOL_SELRECT) cocoa_choose_tool("select");
        NSRect b = [gView bounds];
        gSelStart = NSMakePoint(0, 0);
        gSelEnd   = NSMakePoint(b.size.width, b.size.height);
        gSelRectActive = YES;
        gLassoActive   = NO;
        gLassoCount    = 0;
        [gView startAntsTimer];
        [gView setNeedsDisplay:YES];
        return;
    }

    if (quoi == HCV_PAINT_CLEAR) {
        /* La SÉLECTION d'abord, tout le calque seulement s'il n'y en a pas.
         * C'est ce que fait HyperCard, et c'est la seule lecture qui ne
         * détruise pas plus que ce qu'on montrait à l'écran. */
        if (gTool == TOOL_SELRECT && gSelRectActive) {
            Object *card = [gView documentCard];
            if (!card) return;
            Object *layer = gEditBackground ? card->bg : card;
            if (!layer) layer = card;
            NSBitmapImageRep *rep =
                paint_bitmap(layer, (int)[gView bounds].size.width,
                                    (int)[gView bounds].size.height);
            if (!rep) return;
            [gView beginPaintUndo];
            erase_rect(rep, gSelStart, gSelEnd);
            gSelRectActive = NO;
            [gView stopAntsTimer];
            [gView setNeedsDisplay:YES];
            return;
        }
        [gView eraseAll];
        return;
    }

    /* Le fond des formes et du texte : opaque le recouvre, transparent le
     * laisse voir. La palette des trames portait déjà cette bascule ; elle
     * n'était ni dans un menu ni atteignable par script. On POSE la valeur
     * au lieu de la basculer — « doMenu "Transparent" » doit rendre le
     * dessin transparent, pas l'inverser : un script qui l'appelle deux fois
     * ne doit pas défaire son propre travail. */
    /* LA GRILLE BASCULE, elle ne se pose pas : l'article de menu d'HyperCard
     * est une coche, et « doMenu "Grid" » fait exactement ce que ferait le
     * clic. Pour la POSER à une valeur précise il y a « set the grid to true »,
     * qui passe par cocoa_global_set — deux portes, deux gestes distincts, et
     * le même état derrière. */
    if (quoi == HCV_PAINT_GRID) {
        gGrid = !gGrid;
        return;
    }

    /* Le dessin centré bascule comme la grille, et pour les mêmes raisons :
     * l'article est une coche, « doMenu "Draw Centered" » fait ce que ferait
     * le clic, et « set the centered to true » reste la porte pour POSER une
     * valeur précise. setNeedsDisplay pour la même raison qu'à l'écriture par
     * script — l'aperçu en cours doit suivre. */
    if (quoi == HCV_PAINT_CENTERED) {
        gCentered = !gCentered;
        [gView setNeedsDisplay:YES];
        return;
    }
    if (quoi == HCV_PAINT_MULTIPLE) {
        gDrawMultiple = !gDrawMultiple;
        return;
    }

    /* FATBITS. On CENTRE à l'allumage sur le dernier point peint : sans cela
     * on tomberait sur le coin supérieur gauche du calque, qui n'est presque
     * jamais ce qu'on était en train de regarder — et il faudrait ⌘-glisser
     * jusqu'à son ouvrage avant de pouvoir y toucher. */
    if (quoi == HCV_PAINT_POLYSIDES) {
        [gView showPolySidesPalette];
        return;
    }

    if (quoi == HCV_PAINT_FATBITS) {
        gFatBits = !gFatBits;
        if (gFatBits) hcv_fat_centre(gFatDernier, [gView bounds], hcv_visible(gView));
        [gView setNeedsDisplay:YES];
        return;
    }

    if (quoi == HCV_PAINT_OPAQUE || quoi == HCV_PAINT_TRANSPARENT) {
        gTransparentBg = (quoi == HCV_PAINT_TRANSPARENT);
        [gView setNeedsDisplay:YES];
        /* La palette des OUTILS montre cet état — c'est elle qui porte la
         * case, pas celle des trames. Sans ce rafraîchissement elle
         * resterait à l'ancienne valeur, et les deux se contrediraient sous
         * les yeux de l'utilisateur. */
        hcv_palette_maj(gToolPanel);
        return;
    }

    int x0, y0, x1, y1, npoly;
    NSPoint *poly;
    if (!hcv_zone_peinture(&x0, &y0, &x1, &y1, &poly, &npoly)) { NSBeep(); return; }

    Object *card = [gView documentCard];
    if (!card) return;
    Object *layer = gEditBackground ? card->bg : card;
    if (!layer) layer = card;

    NSBitmapImageRep *rep = paint_bitmap(layer, (int)[gView bounds].size.width,
                                                (int)[gView bounds].size.height);
    if (!rep) return;

    [gView beginPaintUndo];

    switch (quoi) {
        case HCV_PAINT_INVERT:  paint_invert(rep, x0,y0,x1,y1, poly,npoly);      break;
        case HCV_PAINT_DARKEN:  paint_darken(rep, x0,y0,x1,y1, poly,npoly);      break;
        case HCV_PAINT_LIGHTEN: paint_lighten(rep, x0,y0,x1,y1, poly,npoly);     break;
        case HCV_PAINT_TRACE:   paint_trace_edges(rep, x0,y0,x1,y1, poly,npoly); break;
        case HCV_PAINT_FLIPH:   paint_flip(rep, x0,y0,x1,y1, 1);                 break;
        case HCV_PAINT_FLIPV:   paint_flip(rep, x0,y0,x1,y1, 0);                 break;

        /* Fill remplit la sélection de la trame courante, à l'encre courante,
         * et respecte « fond transparent » comme les formes pleines : c'est le
         * seul article du menu qui peint au lieu de transformer.
         *
         * L'encre EFFACE est écartée : remplir avec elle laisserait la zone
         * vide, ce que fait déjà la gomme, et on ne l'aurait su qu'après. */
        case HCV_PAINT_FILL:
            if (gInk == INK_ERASE) { NSBeep(); return; }
            paint_fill_zone(rep, x0,y0,x1,y1, poly,npoly);
            break;

        /* La rotation change la FORME de la sélection dès qu'elle n'est pas
         * carrée : ses côtés s'échangent. On y déplace les fourmis, sans quoi
         * elles entoureraient une zone qui n'a plus rien à voir avec l'image.
         *
         * Un lasso devient alors un simple rectangle : son polygone ne
         * survivrait pas à la rotation, et prétendre le contraire donnerait
         * une sélection qui ne recouvre plus ce qu'elle désigne. */
        case HCV_PAINT_ROTL:
        case HCV_PAINT_ROTR: {
            NSRect neuf = NSZeroRect;
            paint_rotate(rep, x0,y0,x1,y1,
                         quoi == HCV_PAINT_ROTR ? +1 : -1, &neuf);
            gLassoActive = NO;
            gLassoCount  = 0;
            gSelStart = NSMakePoint(NSMinX(neuf), NSMinY(neuf));
            gSelEnd   = NSMakePoint(NSMaxX(neuf), NSMaxY(neuf));
            gSelRectActive = YES;
            [gView startAntsTimer];
            break;
        }
        default: return;
    }

    [gView setNeedsDisplay:YES];
}

/* VIDER LE CALQUE — et non « effacer » au sens de la gomme.
 *
 * Celui-ci NE SUIT PAS le mode opaque/transparent, exprès. La gomme est un
 * geste de dessin : ce qu'elle laisse derrière elle est une question de
 * mode, comme pour les trames. Vider un calque est autre chose — c'est
 * retirer son contenu, pas peindre par-dessus. En mode opaque, le faire
 * suivre la règle aurait rempli la carte entière de blanc FRANC, masquant le
 * fond pour toujours au lieu de le découvrir, et « Clear Picture » serait
 * devenu destructeur sans le dire.
 *
 * Écrit ici pour qu'on ne « corrige » pas cette incohérence apparente plus
 * tard : elle est le résultat d'un choix, pas d'un oubli. */
- (void)eraseAll {
    Object *card = [self documentCard];
    if (!card) return;
    Object *layer = gEditBackground ? card->bg : card;
    if (!layer) layer = card;

    NSBitmapImageRep *rep = paint_bitmap(layer, (int)[self bounds].size.width,
                                                (int)[self bounds].size.height);
    if (!rep) return;

    [self beginPaintUndo];

    NSGraphicsContext *ctx = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
    [NSGraphicsContext saveGraphicsState];
    [NSGraphicsContext setCurrentContext:ctx];
    CGContextClearRect([ctx CGContext],
                       CGRectMake(0, 0, [rep pixelsWide], [rep pixelsHigh]));
    [NSGraphicsContext restoreGraphicsState];

    [self setNeedsDisplay:YES];
}

- (void)showBrushPalette {
    if (!gBrushPanel) [self installBrushPalette];
    else [gBrushPanel makeKeyAndOrderFront:nil];
}

- (void)widthChosen:(id)sender {
    gLineWidth = (int)[sender tag];
}

- (void)showPatternPalette {
   if (!gPatternPanel) [self installPatternPalette];
   else [gPatternPanel makeKeyAndOrderFront:nil];
    [gPatternPanel setReleasedWhenClosed:NO];
}

- (void)showWidthPalette {
   if (!gWidthPanel) [self installWidthPalette];
   else [gWidthPanel makeKeyAndOrderFront:nil];
    [gWidthPanel setReleasedWhenClosed:NO];
}

- (void)installPatternPalette {
    int cols = 4, rows = (NUM_PATTERNS + cols - 1) / cols;
    CGFloat cell = 32, gap = 4, margin = 6;
    CGFloat w = margin*2 + cols*cell + (cols-1)*gap;
    CGFloat h = margin*2 + rows*cell + (rows-1)*gap;
    gPatternPanel = [[NSPanel alloc]
        initWithContentRect:NSMakeRect(560, 200, w, h)
                  styleMask:(NSWindowStyleMaskTitled | NSWindowStyleMaskUtilityWindow | NSWindowStyleMaskClosable |
                             NSWindowStyleMaskNonactivatingPanel)
                    backing:NSBackingStoreBuffered
                      defer:NO];
    [gPatternPanel setTitle:@"Patterns"];
    [gPatternPanel setFloatingPanel:YES];
    [gPatternPanel setBecomesKeyOnlyIfNeeded:YES];
    [gPatternPanel setHidesOnDeactivate:YES];
    PatternPalette *grid = [[PatternPalette alloc] initWithFrame:NSMakeRect(0, 0, w, h)];
    [gPatternPanel setContentView:grid];
    [gPatternPanel makeKeyAndOrderFront:nil];
}

/* Ne composer que la portion du calque qui recoupe la zone sale.
 *
 * Composer le calque ENTIER à chaque redessin coûtait une vingtaine de
 * millisecondes, deux fois — celui du fond et celui de la carte. Sur un tracé
 * de plusieurs milliers de segments, c'est là que passait tout le temps, et
 * c'est pourquoi la pile d'origine paraissait plus vive sous Basilisk :
 * QuickDraw ne rafraîchissait que les pixels touchés.
 *
 * La vue est retournée, origine en haut ; un NSBitmapImageRep ne l'est pas.
 * Le rectangle source se déduit donc par symétrie verticale. */
static BOOL draw_layer_fat(NSBitmapImageRep *rep, NSRect dest);

static void draw_layer_dirty(NSBitmapImageRep *rep, NSRect sale) {
    if (!rep) return;
    CGFloat W = [rep pixelsWide], H = [rep pixelsHigh];
    NSRect dest = NSIntersectionRect(NSIntegralRect(sale), NSMakeRect(0, 0, W, H));
    if (NSIsEmptyRect(dest)) return;
    if (hcv_fat() && draw_layer_fat(rep, dest)) return;
    NSRect src = NSMakeRect(dest.origin.x,
                            H - (dest.origin.y + dest.size.height),
                            dest.size.width, dest.size.height);
    [rep drawInRect:dest fromRect:src
          operation:NSCompositingOperationSourceOver fraction:1.0
     respectFlipped:YES hints:nil];
}

/* SOUS FATBITS, LE CALQUE SE GROSSIT ICI, PIXEL PAR PIXEL, ET NON PAR QUARTZ.
 *
 * RELEVÉ DANS HC (l'application) par l'utilisatrice, le 27 octobre : « la
 * grille est décalée d'un pixel vers le bas par rapport au big pixel ». Sa
 * capture d'écran, lue au pixel, l'a dit plus exactement. Les traits de la
 * grille tombent bien tous les huit points depuis le haut de la vue, et sur
 * la PREMIÈRE colonne de chaque gros pixel ; mais chaque gros pixel commence
 * une LIGNE plus haut que son trait. C'est le dessin qui est remonté d'un
 * point d'écran, pas la grille qui est descendue, et sur l'axe vertical
 * seulement : celui où l'image est retournée. Le clic, lui, était juste —
 * le crayon peignait la case que montrait la grille.
 *
 * La grille et le calque partagent pourtant la même transformation, et
 * l'origine est entière (hcv_fat_centre). Reste l'agrandissement lui-même :
 * Quartz grossit une image « sans interpolation » à sa façon, et la façon
 * dont il choisit le pixel source sur une frontière n'est écrite nulle part.
 * Elle a pris le pixel du dessous sur le bord bas de chaque case, sur l'axe
 * retourné. Pourquoi exactement : NON MESURÉ, et on ne le cherche pas.
 *
 * On ne lui demande donc plus d'agrandir. L'image est recopiée ici,
 * chaque pixel de calque répété en un carré de k × k pixels d'ÉCRAN — k
 * vaut huit fois l'échelle de l'écran, lue sur le contexte —, puis dessinée
 * dans le même rectangle qu'avant : de l'image à l'écran, il ne reste
 * qu'une copie à l'échelle un, qui n'a rien à choisir. Le format, la
 * composition et l'espace de couleur sont ceux du calque (paint_bitmap),
 * donc les couleurs ne bougent pas.
 *
 * Rend NO quand le calque n'a pas la forme attendue, ou que l'échelle n'est
 * pas entière : on retombe alors sur le dessin d'avant, décalé mais juste
 * pour le reste.
 *
 * LE JUMEAU, LAISSÉ : la sélection flottante (gClipboard, dans
 * drawCardContent:) est encore grossie par Quartz, et sous FatBits elle suit
 * la souris par huitièmes de pixel avant d'être posée par stamp_clipboard.
 * Qu'elle montre le même décalage : NON MESURÉ. */
static BOOL draw_layer_fat(NSBitmapImageRep *rep, NSRect dest)
{
    if ([rep isPlanar] || [rep bitsPerPixel] % 8 != 0) return NO;
    unsigned char *s = [rep bitmapData];
    if (!s) return NO;

    CGContextRef cg = [[NSGraphicsContext currentContext] CGContext];
    if (!cg) return NO;
    CGSize d = CGContextConvertSizeToDeviceSpace(cg, CGSizeMake(1, 1));
    double kx = fabs(d.width), ky = fabs(d.height);
    int k = (int)lround(kx);
    if (k < 1 || k > 64 || fabs(kx - k) > 1e-6 || fabs(ky - k) > 1e-6)
        return NO;

    int x0 = (int)dest.origin.x, y0 = (int)dest.origin.y;
    int cw = (int)dest.size.width, ch = (int)dest.size.height;
    if (cw <= 0 || ch <= 0) return NO;

    NSBitmapImageRep *g = [[NSBitmapImageRep alloc]
        initWithBitmapDataPlanes:NULL
                      pixelsWide:cw * k pixelsHigh:ch * k
                   bitsPerSample:[rep bitsPerSample]
                 samplesPerPixel:[rep samplesPerPixel]
                        hasAlpha:[rep hasAlpha] isPlanar:NO
                  colorSpaceName:[rep colorSpaceName]
                    bitmapFormat:[rep bitmapFormat]
                     bytesPerRow:0 bitsPerPixel:[rep bitsPerPixel]];
    if (!g) return NO;
    /* Le retag AVANT d'écrire un pixel, comme dans paint_bitmap : la méthode
     * rend une nouvelle rep. */
    NSColorSpace *cs = [rep colorSpace];
    if (cs) {
        NSBitmapImageRep *marque = [g bitmapImageRepByRetaggingWithColorSpace:cs];
        if (marque) g = marque;
    }
    unsigned char *t = [g bitmapData];
    if (!t) return NO;

    NSInteger bpp  = [rep bitsPerPixel] / 8;
    NSInteger sbpr = [rep bytesPerRow], tbpr = [g bytesPerRow];
    NSInteger large = (NSInteger)cw * k * bpp;
    for (int r = 0; r < ch; r++) {
        /* Les données d'un NSBitmapImageRep commencent par la rangée du HAUT,
         * comme les rangées du calque : la rangée r du rectangle est la
         * rangée y0 + r des données. */
        const unsigned char *src = s + (NSInteger)(y0 + r) * sbpr
                                     + (NSInteger)x0 * bpp;
        unsigned char *ligne = t + (NSInteger)r * k * tbpr;
        for (int c = 0; c < cw; c++)
            for (int i = 0; i < k; i++)
                memcpy(ligne + ((NSInteger)c * k + i) * bpp,
                       src + (NSInteger)c * bpp, (size_t)bpp);
        for (int i = 1; i < k; i++)
            memcpy(ligne + (NSInteger)i * tbpr, ligne, (size_t)large);
    }

    [g drawInRect:dest
         fromRect:NSMakeRect(0, 0, [g size].width, [g size].height)
        operation:NSCompositingOperationSourceOver fraction:1.0
   respectFlipped:YES hints:nil];
    return YES;
}

/* Le dessin de la carte, en coordonnées de CALQUE.
 *
 * Séparé de drawRect: pour FatBits : ce corps a plusieurs `return`, et un
 * état graphique sauvé avant eux se perdrait sur l'un des chemins. Le
 * wrapper restaure toujours, quel que soit le chemin pris ici. */
- (void)drawCardContent:(NSRect)dirtyRect {
    /* Lier le catalogue d'icônes à la pile de CETTE fenêtre, avant tout dessin.
     *
     * HCicons ne retient qu'une copie de travail, alors que plusieurs piles
     * peuvent être ouvertes en même temps : c'est donc la fenêtre en train de
     * se dessiner qui doit imposer la sienne. Lier une fois au chargement ne
     * suffirait pas — la seconde pile ouverte écraserait le catalogue de la
     * première, qui afficherait alors de mauvaises icônes.
     *
     * Sans travail quand c'est déjà la bonne pile, donc gratuit au redessin. */
    {
        /* UN REDESSIN NE DOIT JAMAIS VIDER LE CATALOGUE.
         *
         * On passait NULL dès que documentCard ne rendait rien, et
         * hcicon_edit_bind(NULL) appelle hcicon_edit_sync(NULL), qui EFFACE la
         * copie de travail : il ne reste alors que les icônes d'origine.
         *
         * Le panneau Icônes ouvert par le menu le déclenchait. Il devient la
         * fenêtre active, la fenêtre de carte se redessine, et si ce redessin
         * trouve documentCard à NULL — vue qui n'est pas le document courant,
         * ou pile dont la carte n'est pas encore posée — les icônes de la pile
         * disparaissaient de la grille sous les yeux de l'utilisatrice. Par
         * l'autre porte, le bouton « Icon… » du panneau d'information, la
         * fenêtre de carte n'est pas réactivée de la même façon : le défaut ne
         * se voyait pas, ce qui est exactement ce qui le rendait difficile à
         * situer.
         *
         * CE N'ÉTAIT QUE LA MOITIÉ, ET LA SECONDE A ÉTÉ RELEVÉE LE 26 OCTOBRE.
         * Une vue qui n'est pas le document courant ne trouve pas NULL : elle
         * trouve SA carte, et lie donc le catalogue à SA pile. Or le menu vise
         * la vue de la première fenêtre, et le panneau ouvert par Edit ▸ Icon…
         * la redessinait à l'ouverture et à chaque geste : avec « Untitled »
         * encore ouverte, la grille n'avait plus que les icônes d'origine —
         * et les retrouvait quand on fermait Untitled. Corrigé des deux
         * côtés : editIcon: passe la main à la vue active (HCdialogs.m), et
         * les vues du panneau lient le catalogue à leur pile avant de le lire
         * (IconGrid, HCFatBits).
         *
         * Rompre le lien est une décision, pas un effet de bord d'un dessin :
         * Hcdocument le fait explicitement par hcicon_edit_sync(NULL) quand
         * une pile se ferme, et c'est le seul endroit qui doive le faire. Un
         * dessin qui ne sait pas quelle pile montrer ne sait rien — il ne
         * décide donc rien, et laisse le catalogue tel quel. */
        Object *dc = [self documentCard];
        if (dc && dc->owner) hcicon_edit_bind(dc->owner);
    }

    if (visual_pending(self)) {
        dispatch_async(dispatch_get_main_queue(), ^{
            [self runVisualTransition];
        });
    }

    if ([self drawVisualStep]) return;

    [[NSColor whiteColor] setFill];
    NSRectFill(dirtyRect);

    Object *card = [self documentCard];
    if (!card) return;

    NSRect b = [self bounds];

    /* « set the showPict of this background to false » CACHE LA PEINTURE SANS
     * L'EFFACER, et c'est le seul endroit qui doive le savoir : la propriete
     * est dans le modele, le dessin la lit. Les OBJETS de la couche restent
     * visibles — showPict ne parle que de la peinture, et un bouton cache avec
     * elle serait un bouton qu'on ne peut plus cliquer.
     *
     * CE QUI N'EST PAS MESURE, et qui s'ecrit comme non mesure : ce que fait
     * HyperCard quand on prend un OUTIL DE PEINTURE sur une couche dont la
     * peinture est cachee. Montrer le dessin pendant l'edition eviterait de
     * peindre a l'aveugle ; le cacher obeit a la lettre de la propriete. On
     * obeit a la lettre, parce qu'inventer une exception serait decider seul.
     * Le banc, s'il se joue un jour : cacher la peinture, prendre le crayon,
     * tracer, et regarder si le trait apparait. */
    if (card->bg) {
        if (card->bg->show_pict)
            draw_layer_dirty(paint_bitmap(card->bg, (int)b.size.width, (int)b.size.height),
                             dirtyRect);
        for (int i = 0; i < card->bg->nparts; i++)
            if (part_touche(card->bg->parts[i], dirtyRect))
                draw_part(card->bg->parts[i]);
    }

    /* La PEINTURE de la carte disparaît en édition de fond, toujours : c'est
     * ce qu'on demande à ⌘B, voir le fond seul et pouvoir y dessiner. */
    if (!gEditBackground && card->show_pict)
        draw_layer_dirty(paint_bitmap(card, (int)b.size.width, (int)b.size.height),
                         dirtyRect);

    /* Ses OBJETS, eux, restent visibles quand un outil d'objet est en main,
     * puisque cet outil peut les attraper. Même question, même réponse que
     * part_at : couche_carte_visible() répond aux deux. */
    if (couche_carte_visible())
        for (int i = 0; i < card->nparts; i++)
            if (part_touche(card->parts[i], dirtyRect))
                draw_part(card->parts[i]);

    if (gSelected) {
        NSRect r = NSMakeRect(gSelected->x, gSelected->y, gSelected->w, gSelected->h);
        /* Ocre pour un objet du FOND, rouge pour un objet de la carte.
         *
         * Depuis que les outils Bouton et Champ atteignent les deux calques,
         * on peut tenir un objet de fond sans être en édition de fond — et le
         * déplacer, le redimensionner ou le supprimer le fait alors sur TOUTES
         * les cartes de ce fond. Cette portée-là doit se voir avant le geste,
         * pas se découvrir après. L'ocre est déjà la couleur du cadre
         * d'édition de fond, juste en dessous : c'est le même mot dans le même
         * vocabulaire, et pas un code de plus à retenir. */
        NSColor *teinte = hc_owner_is_bg(gSelected)
            ? [NSColor colorWithRed:0.6 green:0.4 blue:0.2 alpha:1.0]
            : [NSColor redColor];
        [teinte setStroke];
        NSBezierPath *path = [NSBezierPath bezierPathWithRect:NSInsetRect(r, -2, -2)];
        [path setLineWidth:2];
        [path stroke];
        [teinte setFill];
        CGFloat s = 6;
        NSPoint corners[4] = {
            {r.origin.x, r.origin.y},
            {r.origin.x + r.size.width, r.origin.y},
            {r.origin.x, r.origin.y + r.size.height},
            {r.origin.x + r.size.width, r.origin.y + r.size.height}
        };
        for (int i = 0; i < 4; i++)
            NSRectFill(NSMakeRect(corners[i].x - s/2, corners[i].y - s/2, s, s));

        /* Les SOMMETS d'un polygone, avec l'outil Bouton : des ronds, pour
         * ne pas les confondre avec les poignées carrées des coins. Le sommet
         * choisi — celui que Delete ôterait — est plein ; les autres sont
         * creux. */
        if (gTool == TOOL_BUTTON && hc_est_polygone(gSelected)) {
            static int xy[2 * HC_SOMMETS_MAX];
            int n = hc_bouton_sommets(gSelected, xy, HC_SOMMETS_MAX);
            for (int i = 0; i < n; i++) {
                NSRect rond = NSMakeRect(xy[2 * i] - 4, xy[2 * i + 1] - 4, 8, 8);
                NSBezierPath *bp = [NSBezierPath bezierPathWithOvalInRect:rond];
                BOOL choisi = (gSelected == gPolyEdite && i == gPolySommetChoisi);
                [(choisi ? teinte : [NSColor whiteColor]) setFill];
                [bp fill];
                [teinte setStroke];
                [bp setLineWidth:1.5];
                [bp stroke];
            }
        }
    }

    if (gDragging) {
        [[NSColor blueColor] setStroke];
        NSBezierPath *path = [NSBezierPath bezierPathWithRect:gDragRect];
        [path setLineWidth:1];
        CGFloat dash[] = {4, 3};
        [path setLineDash:dash count:2 phase:0];
        [path stroke];
    }

    if (gEditBackground) {
        [[NSColor colorWithRed:0.6 green:0.4 blue:0.2 alpha:1.0] setStroke];
        NSBezierPath *frame = [NSBezierPath bezierPathWithRect:NSInsetRect(b, 4, 4)];
        [frame setLineWidth:4];
        CGFloat dash[] = {10, 5};
        [frame setLineDash:dash count:2 phase:0];
        [frame stroke];
    }

    /* Aperçu dynamique des formes géométriques */
    if (gShapeDrawing) {
        BOOL centre = hcv_centre_actif([NSEvent modifierFlags]);
        NSRect box = compute_shape_rect(gShapeStart, gShapeEnd, centre);

        [[NSColor blueColor] setStroke];
        NSBezierPath *preview = nil;
        if (gTool == TOOL_LINE) {
            preview = [NSBezierPath bezierPath];
            if (centre) {
                NSPoint opposite = NSMakePoint(2 * gShapeStart.x - gShapeEnd.x,
                                               2 * gShapeStart.y - gShapeEnd.y);
                [preview moveToPoint:opposite];
            } else {
                [preview moveToPoint:gShapeStart];
            }
            [preview lineToPoint:gShapeEnd];
        } else if (gTool == TOOL_RECT) {
            preview = [NSBezierPath bezierPathWithRect:box];
        } else if (gTool == TOOL_OVAL) {
            preview = [NSBezierPath bezierPathWithOvalInRect:box];
        } else {
            /* LES FORMES POLYGONALES, par les mêmes sommets que la gravure.
             *
             * Le polygone régulier se lit CENTRE → RAYON : on lui passe les
             * deux points BRUTS, car `box` les a normalisés en rectangle et
             * aurait perdu à la fois son centre et son angle. Le rectangle
             * arrondi, lui, est bien une boîte.
             *
             * L'aperçu et la gravure lisent la même fonction : ce qu'on voit
             * pendant le geste est ce qu'on obtient en relâchant. */
            NSPoint a = (gTool == TOOL_REGPOLY) ? gShapeStart : box.origin;
            NSPoint z = (gTool == TOOL_REGPOLY)
                        ? gShapeEnd
                        : NSMakePoint(NSMaxX(box), NSMaxY(box));
            NSPoint som[HC_FORME_SOMMETS_MAX];
            int nsom = shape_sommets(gTool, a, z, som, HC_FORME_SOMMETS_MAX);
            if (nsom >= 3) {
                preview = [NSBezierPath bezierPath];
                [preview moveToPoint:som[0]];
                for (int i = 1; i < nsom; i++) [preview lineToPoint:som[i]];
                [preview closePath];
            }
        }
        [preview setLineWidth:1];
        [preview stroke];
    }

    /* LA LIGNE BRISÉE EN COURS : les segments posés, puis l'élastique jusqu'au
     * curseur — d'un seul trait bleu continu, comme l'aperçu de l'outil
     * ligne. C'est le même geste, il doit se voir de la même façon.
     *
     * L'APERÇU NE FERME JAMAIS, même quand la gravure fermera.
     *
     * Je l'avais fermé, au nom de « montrer ce qu'on obtiendra ». À l'usage
     * c'est déroutant : à chaque sommet posé, le segment de fermeture saute
     * d'un bout à l'autre du dessin et masque ce qu'on est en train de
     * tracer. Signalé dès le premier essai.
     *
     * La règle « l'aperçu montre le résultat » avait raison sur le polygone
     * régulier, où la forme est ENTIÈRE à chaque instant du glissement. Ici
     * la figure n'existe qu'une fois le dernier sommet posé : jusque-là il
     * n'y a qu'un chemin en train de s'écrire, et le montrer fermé, c'est
     * montrer une figure que l'utilisateur n'a pas encore décrite. La
     * fermeture est un acte TERMINAL — elle appartient à la gravure. */
    if (gPolyDrawing && gPolyCount > 0) {
        [[NSColor blueColor] setStroke];
        NSBezierPath *lb = [NSBezierPath bezierPath];
        int k = 0;
        if (gPolySouple && gPolyCount < HCV_POLY_MAX) {
            /* La courbe telle qu'elle sera, la souris comptée comme un sommet
             * de plus. gPolyCount ne bouge pas : la case d'après sert de
             * brouillon. Elle ne se ferme que si l'on revient au départ. */
            int ferme = 0;
            gPolyPts[gPolyCount] = gPolyVise;
            gPolyCoins[gPolyCount] = gPolyViseCoin ? 1 : 0;
            k = poly_souple(gPolyPts, gPolyCoins, gPolyCount + 1, &ferme,
                            gPolySoupleTmp, HCV_SOUPLE_MAX);
        }
        if (k >= 1) {
            [lb moveToPoint:gPolySoupleTmp[0]];
            for (int i = 1; i < k; i++) [lb lineToPoint:gPolySoupleTmp[i]];
        } else {
            [lb moveToPoint:gPolyPts[0]];
            for (int i = 1; i < gPolyCount; i++) [lb lineToPoint:gPolyPts[i]];
            [lb lineToPoint:gPolyVise];
        }
        [lb setLineWidth:1];
        [lb stroke];
    }

    if (gFreeDrawing && gFreeCount > 1) {
        [[NSColor blueColor] setStroke];
        NSBezierPath *pv = [NSBezierPath bezierPath];
        [pv moveToPoint:gFreePts[0]];
        for (int i = 1; i < gFreeCount; i++) [pv lineToPoint:gFreePts[i]];
        [pv setLineWidth:1];
        [pv stroke];
    }

    /* LA SÉLECTION SE DESSINE DEPUIS *CE* DOCUMENT, PAS DEPUIS L'ACTIF.
     *
     * Les macros gSel… et gLasso… passent par gDoc, qui désigne le document
     * ACTIF — celui de la fenêtre au premier plan. Or drawRect: s'exécute
     * pour TOUTES les fenêtres : la ranger dans HCDoc ne suffisait pas, la
     * fenêtre du dessous aurait continué de peindre la sélection de celle du
     * dessus, à ses coordonnées.
     *
     * C'était la moitié que ma première correction laissait. Le déménagement
     * réparait le stockage ; il fallait aussi réparer la LECTURE. `moi` est
     * le document de la vue qui dessine, et lui seul. */
    {
        HCDoc *moi = &_doc;

        if ((moi->lassoDrawing || moi->lassoActive) && moi->lassoCount > 1) {
            [[NSColor blackColor] setStroke];
            NSBezierPath *pv = [NSBezierPath bezierPath];
            [pv moveToPoint:moi->lassoPts[0]];
            for (int i = 1; i < moi->lassoCount; i++)
                [pv lineToPoint:moi->lassoPts[i]];
            if (moi->lassoActive) [pv closePath];
            [pv setLineWidth:1];
            CGFloat dash[] = {4, 4};
            [pv setLineDash:dash count:2 phase:gAntsPhase];
            [pv stroke];
        }

        if (moi->selRectDrawing || moi->selRectActive) {
            NSRect sel = NSMakeRect(MIN(moi->selStart.x, moi->selEnd.x),
                                    MIN(moi->selStart.y, moi->selEnd.y),
                                    fabs(moi->selEnd.x - moi->selStart.x),
                                    fabs(moi->selEnd.y - moi->selStart.y));
            [[NSColor blackColor] setStroke];
            NSBezierPath *pv = [NSBezierPath bezierPathWithRect:sel];
            [pv setLineWidth:1];
            CGFloat dash[] = {4, 4};
            [pv setLineDash:dash count:2 phase:gAntsPhase];
            [pv stroke];
        }
    }

    if (gFloating && gClipboard) {
        NSRect fr = NSMakeRect(gFloatPos.x, gFloatPos.y, gClipW, gClipH);
        [gClipboard drawInRect:fr fromRect:NSZeroRect
                     operation:NSCompositingOperationSourceOver fraction:1.0
                respectFlipped:YES hints:nil];

        [[NSColor blackColor] setStroke];
        NSBezierPath *fp = [NSBezierPath bezierPath];
        if (gClipPtsCount >= 3) {
            [fp moveToPoint:NSMakePoint(gFloatPos.x + gClipPts[0].x,
                                        gFloatPos.y + gClipPts[0].y)];
            for (int i = 1; i < gClipPtsCount; i++)
                [fp lineToPoint:NSMakePoint(gFloatPos.x + gClipPts[i].x,
                                            gFloatPos.y + gClipPts[i].y)];
            [fp closePath];
        } else {
            fp = [NSBezierPath bezierPathWithRect:fr];
        }
        [fp setLineWidth:1];
        CGFloat dash[] = {4, 4};
        [fp setLineDash:dash count:2 phase:gAntsPhase];
        [fp stroke];

        /* Les quatre poignées (voir gFloatPoignee) : blanches cerclées de
         * noir, visibles sur un dessin clair comme sombre. */
        for (int k = 1; k <= 4; k++) {
            NSRect r = poignee_rect(k);
            [[NSColor whiteColor] setFill];
            NSRectFill(r);
            [[NSColor blackColor] setStroke];
            [NSBezierPath strokeRect:NSInsetRect(r, 0.5, 0.5)];
        }
    }

    if (gTextActive && gTextBuf) {
        NSDictionary *at = text_attrs();

        /* L'aperçu doit se placer comme la GRAVURE : à la ligne de base.
         * stamp_text a été corrigée pour poser le texte sur gTextPos, cet
         * aperçu non — d'où un texte affiché une ascendante trop haut pendant
         * la frappe, qui redescendait d'un coup à la validation. */
        NSFont *fp = [at objectForKey:NSFontAttributeName];
        CGFloat montee = fp ? [fp ascender] : 0;
        NSPoint haut = NSMakePoint(gTextPos.x, gTextPos.y - montee);

        [gTextBuf drawAtPoint:haut withAttributes:at];

        NSArray *lines = [gTextBuf componentsSeparatedByString:@"\n"];
        NSString *last = [lines lastObject];
        NSSize lastSz = [last sizeWithAttributes:at];
        NSSize oneLine = [@"Ag" sizeWithAttributes:at];

        /* Le curseur suit le même décalage, sans quoi il flotterait au-dessus
         * du texte qu'il est censé suivre. */
        CGFloat cy = haut.y + ([lines count] - 1) * oneLine.height;

        [[NSColor blackColor] setStroke];
        NSBezierPath *caret = [NSBezierPath bezierPath];
        [caret moveToPoint:NSMakePoint(gTextPos.x + lastSz.width, cy)];
        [caret lineToPoint:NSMakePoint(gTextPos.x + lastSz.width, cy + oneLine.height)];
        [caret setLineWidth:1];
        [caret stroke];
    }

    draw_popup_menu();
}

/* La grille de FatBits : un trait par pixel de calque, plus marqué tous les
 * huit. Sans repères on ne se situe pas dans un damier — c'est la leçon déjà
 * tirée dans l'éditeur d'icônes, et la seule chose qu'on lui emprunte : sa
 * grille à lui est câblée sur 32×32 et lit les bits d'une icône, pas un
 * calque, donc il n'y avait rien d'autre à reprendre.
 *
 * Dessinée APRÈS la restauration, donc en coordonnées de VUE : des traits
 * d'un pixel tracés sous la transformation en feraient huit. */
- (void)drawFatGrid
{
    NSRect b = [self bounds];

    [[NSColor colorWithWhite:0.80 alpha:1.0] setStroke];
    NSBezierPath *g = [NSBezierPath bezierPath];
    for (CGFloat x = 0; x <= b.size.width; x += HCV_FATBITS) {
        [g moveToPoint:NSMakePoint(x + 0.5, 0)];
        [g lineToPoint:NSMakePoint(x + 0.5, b.size.height)];
    }
    for (CGFloat y = 0; y <= b.size.height; y += HCV_FATBITS) {
        [g moveToPoint:NSMakePoint(0, y + 0.5)];
        [g lineToPoint:NSMakePoint(b.size.width, y + 0.5)];
    }
    [g setLineWidth:1];
    [g stroke];

    /* Tous les huit PIXELS DE CALQUE, soit soixante-quatre points à l'écran :
     * c'est le pas de la grille d'alignement, donc les deux modes se lisent
     * l'un dans l'autre au lieu de se contredire. Le décalage de l'origine
     * compte — sans lui les repères glisseraient au défilement et ne
     * repéreraient plus rien. */
    CGFloat dx = fmod(gFatOrigine.x, 8) * HCV_FATBITS;
    CGFloat dy = fmod(gFatOrigine.y, 8) * HCV_FATBITS;
    [[NSColor colorWithWhite:0.50 alpha:1.0] setStroke];
    NSBezierPath *q = [NSBezierPath bezierPath];
    for (CGFloat x = -dx; x <= b.size.width; x += 8 * HCV_FATBITS) {
        [q moveToPoint:NSMakePoint(x + 0.5, 0)];
        [q lineToPoint:NSMakePoint(x + 0.5, b.size.height)];
    }
    for (CGFloat y = -dy; y <= b.size.height; y += 8 * HCV_FATBITS) {
        [q moveToPoint:NSMakePoint(0, y + 0.5)];
        [q lineToPoint:NSMakePoint(b.size.width, y + 0.5)];
    }
    [q setLineWidth:1];
    [q stroke];
}

- (void)dessineSansFlash:(NSRect)dirtyRect
{
    /* L'ÉCRAN GELÉ D'ABORD, avant FatBits : l'image gelée est ce qui était
     * À L'ÉCRAN, grossissement compris, et la redessiner sous la
     * transformation la grossirait deux fois. Voir hcv_draw_locked. */
    if (hcv_draw_locked(self)) return;
    if (!hcv_fat()) {
        [self drawCardContent:dirtyRect];
        hcv_dessine_regard();            /* ⌘⌥ tenues : les contours */
        return;
    }

    /* Le rectangle sale d'AppKit ne veut plus rien dire sous la
     * transformation : on redessine la fenêtre grossie en entier, et on donne
     * au corps la zone de CALQUE qu'elle montre. Huit fois moins de surface à
     * couvrir, donc le coût reste celui d'un redessin ordinaire. */
    [[NSColor whiteColor] setFill];
    NSRectFill([self bounds]);

    [NSGraphicsContext saveGraphicsState];
    /* SANS INTERPOLATION : le grossissement doit montrer des CARRÉS. Lissé,
     * FatBits afficherait des pixels flous et ne servirait plus à rien — on y
     * vient justement pour voir où est le pixel. */
    [[NSGraphicsContext currentContext]
        setImageInterpolation:NSImageInterpolationNone];

    /* L'ordre des deux appels est celui du point, à l'envers : la DERNIÈRE
     * opération posée est la PREMIÈRE appliquée. On veut (calque − origine)
     * × 8, donc la translation en dernier. */
    NSAffineTransform *t = [NSAffineTransform transform];
    [t scaleXBy:HCV_FATBITS yBy:HCV_FATBITS];
    [t translateXBy:-gFatOrigine.x yBy:-gFatOrigine.y];
    [t concat];

    [self drawCardContent:hcv_fat_zone([self bounds])];

    [NSGraphicsContext restoreGraphicsState];
    [self drawFatGrid];
}

/* Le dessin de la carte, puis, pendant un « flash », la carte entière
 * inversée par-dessus — l'écran gelé et FatBits compris : les trois chemins
 * de dessineSansFlash finissent par un return, d'où cette enveloppe. */
/* ═══ DÉPOSER UN .wasm SUR LA PILE ═════════════════════════════════════
 *
 * Le raccourci d'Objects ▸ Modules… (décidé le 16 octobre) : un fichier
 * .wasm lâché sur la fenêtre devient un module de CETTE pile — celle de la
 * vue, pas forcément la pile active. Le reste du dépôt n'est pas accepté. */
- (void)viewDidMoveToWindow {
    [super viewDidMoveToWindow];
    if ([self window]) [self registerForDraggedTypes:@[NSPasteboardTypeFileURL]];
}

static NSArray<NSURL *> *modules_deposes(id<NSDraggingInfo> info)
{
    NSArray *urls = [[info draggingPasteboard]
        readObjectsForClasses:@[[NSURL class]]
                      options:@{NSPasteboardURLReadingFileURLsOnlyKey: @YES}];
    NSMutableArray<NSURL *> *w = [NSMutableArray array];
    for (NSURL *u in urls)
        if ([[[u pathExtension] lowercaseString] isEqualToString:@"wasm"]) [w addObject:u];
    return w;
}

- (NSDragOperation)draggingEntered:(id<NSDraggingInfo>)info {
    return [modules_deposes(info) count] ? NSDragOperationCopy : NSDragOperationNone;
}

- (BOOL)performDragOperation:(id<NSDraggingInfo>)info {
    NSArray<NSURL *> *w = modules_deposes(info);
    if (![w count]) return NO;
    Object *pile = NULL;
    for (HCDocument *d in [HCDocument allDocuments])
        if (d.view == self) { pile = d.stack; break; }
    if (!pile) return NO;
    return hcdlg_ajoute_modules(pile, w) > 0;
}

- (void)drawRect:(NSRect)dirtyRect
{
    [self dessineSansFlash:dirtyRect];
    /* Les vues des players, APRÈS le dessin : poser une vue pendant
     * drawRect: dérange AppKit. Une seule demande en attente à la fois. */
    if (!self.lecteursEnAttente) {
        self.lecteursEnAttente = YES;
        dispatch_async(dispatch_get_main_queue(), ^{
            self.lecteursEnAttente = NO;
            hcv_lecteurs_synchronise(self, [self documentCard]);
        });
    }
    if (self == gFlashVue) {
        [[NSColor whiteColor] setFill];
        NSRectFillUsingOperation([self bounds], NSCompositingOperationDifference);
    }
}

/* ═══ openField, closeField, exitField ══════════════════════════════════
 *
 * Les trois messages qu'HyperCard envoie autour de l'édition d'un champ, et
 * qui sont la seule façon pour une pile de CONTRÔLER une saisie :
 *
 *   openField   quand l'édition commence ;
 *   closeField  quand elle se termine ET que le texte a changé ;
 *   exitField   quand elle se termine sans que rien ait changé.
 *
 * C'est la distinction qui fait tout l'intérêt de la paire : un
 * « on closeField » qui valide et reformate ne doit pas se déclencher quand
 * l'utilisateur n'a fait que traverser le champ.
 *
 * D'où gTexteAuDebut, pris à l'ouverture et comparé à la fermeture. Le
 * comparer au texte du NOYAU serait faux : endFieldEdit vient justement d'y
 * recopier ce que contient l'éditeur, donc les deux seraient toujours égaux
 * et closeField ne partirait jamais.
 *
 * gSansMessageChamp couvre les fermetures TECHNIQUES — changer de pile, tout
 * remettre à zéro — où le champ s'en va sans que l'utilisateur ait quitté
 * quoi que ce soit. */
static NSString *gTexteAuDebut     = nil;
static BOOL      gSansMessageChamp = NO;

/* ═══ Les messages du clavier ═══════════════════════════════════════════
 *
 * HyperCard nomme les touches avant d'agir : arrowKey, tabKey, returnKey,
 * enterKey, functionKey, controlKey, keyDown. Une pile qui veut sa propre
 * navigation ou ses propres raccourcis n'a que ça, et HC n'en envoyait aucun.
 *
 * Rend YES si un gestionnaire a PRIS la touche : l'appelant s'arrête là. Un
 * gestionnaire qui fait « pass » rend 0, et la touche retrouve son effet
 * habituel — le même accord qu'avec returnInField.
 *
 * commandKeyDown n'y est pas, et ne peut pas y être : Cmd+lettre est pris par
 * les équivalents clavier des menus AVANT que keyDown: soit appelé. Il lui
 * faut performKeyEquivalent:, juste en dessous. */
/* ═══ commandKeyDown ════════════════════════════════════════════════════
 *
 * SIGNALÉ À L'USAGE : « ça ça marche pas », avec le gestionnaire sous les
 * yeux. Et le commentaire juste au-dessus le disait déjà — « il faudrait
 * performKeyEquivalent: » —, sans que personne l'ait percé. Une porte
 * annoncée et jamais ouverte, la signature de ce dépôt.
 *
 * POURQUOI keyDown: NE SUFFIT PAS. Cmd+lettre ne descend jamais jusque-là :
 * AppKit propose d'abord l'événement comme ÉQUIVALENT CLAVIER, et c'est la
 * barre de menus qui le mange. Se placer devant elle demande d'intercepter
 * performKeyEquivalent:, que la fenêtre propose à sa hiérarchie de vues avant
 * de laisser le menu décider.
 *
 * LE CONTRAT EST CELUI DES AUTRES TOUCHES, et c'est lui qui rend la chose
 * sûre : on rend YES seulement si un gestionnaire a VRAIMENT pris le message.
 * Un « pass », ou l'absence de gestionnaire, rend NO — et le raccourci de menu
 * garde exactement son effet d'aujourd'hui. Une pile sans « on commandKeyDown »
 * ne voit donc aucune différence.
 *
 * ET C'EST LÀ QUE SERT LE MESSAGE : supprimer un raccourci de menu dont on ne
 * veut pas. C'est l'idiome d'HyperCard, et il est SÉLECTIF —
 *
 *     on commandKeyDown k
 *       if k is "n" then exit commandKeyDown   -- Cmd+N ne fera rien
 *       pass commandKeyDown                    -- tout le reste au menu
 *     end commandKeyDown
 *
 * — parce qu'un gestionnaire qui finit normalement, « exit » compris, compte
 * pour une prise, tandis que « pass » rend la main. Mesuré dans
 * tests/harnais/clavier.c §5.
 *
 * LE REVERS EST LE MÊME MÉCANISME : une pile qui prend tout sans jamais passer
 * capture aussi Cmd+Q. HyperCard avait exactement le même, et protéger Cmd+Q
 * ici serait inventer une règle qu'il n'a pas. Il reste à forcer la fermeture ;
 * ce n'est pas agréable, mais c'est récupérable, et une pile qui fait ça le
 * fait exprès.
 *
 * On ne touche qu'aux événements portant COMMANDE, et l'on écarte les touches
 * de fonction et les caractères de contrôle : ceux-là passent par keyDown: et
 * ont déjà leur message. */
- (BOOL)performKeyEquivalent:(NSEvent *)event
{
    NSUInteger mods = [event modifierFlags] &
                      NSEventModifierFlagDeviceIndependentFlagsMask;
    if (!(mods & NSEventModifierFlagCommand)) return NO;

    /* Cmd-. PENDANT UN SCRIPT arrête, il ne s'envoie pas. D'ordinaire
     * hcv_guette_cmd_point le prend dans la file avant qu'il n'arrive ici ;
     * mais si AppKit le distribue quand même en plein script — ce qui n'est
     * pas mesuré —, ce serait un commandKeyDown IMBRIQUÉ dans le gestionnaire
     * qu'on veut arrêter. Au repos, hc_interrompre ne fait rien et la touche
     * suit son chemin, comme avant. */
    if (hcv_est_cmd_point(event)) {
        hc_interrompre();
        hcv_bips_tais();
        hcv_onde_tais(YES);                 /* une onde se tait aussi au repos */
        if (hc_interrompu()) return YES;
    }

    Object *carte = hc_current_card();
    if (!carte) return NO;

    NSString *nues = [event charactersIgnoringModifiers];
    if ([nues length] == 0) return NO;
    unichar k = [nues characterAtIndex:0];
    if (k < 32 || k == 0x7F) return NO;             /* contrôle, pas caractère */
    if (k >= 0xF700 && k <= 0xF8FF) return NO;      /* touche de fonction */

    /* La casse est celle que l'utilisateur a frappée : charactersIgnoringModifiers
     * laisse passer Majuscule, donc Cmd+B donne « b » et Cmd+Maj+B donne « B ».
     * C'est ce que « on commandKeyDown c » doit recevoir. */
    return hc_send_arg(carte, "commandKeyDown", [nues UTF8String]) ? YES : NO;
}

- (BOOL)envoieToucheHyperCard:(NSEvent *)event
{
    Object *carte = hc_current_card();
    if (!carte) return NO;

    NSString *nues = [event charactersIgnoringModifiers];
    if ([nues length] == 0) return NO;          /* touche morte, accent en cours */
    unichar key = [nues characterAtIndex:0];
    NSUInteger mods = [event modifierFlags];

    const char *msg = NULL;
    char arg[32];
    arg[0] = '\0';

    switch (key) {
        case NSLeftArrowFunctionKey:    msg = "arrowKey"; strcpy(arg, "left");  break;
        case NSRightArrowFunctionKey:   msg = "arrowKey"; strcpy(arg, "right"); break;
        case NSUpArrowFunctionKey:      msg = "arrowKey"; strcpy(arg, "up");    break;
        case NSDownArrowFunctionKey:    msg = "arrowKey"; strcpy(arg, "down");  break;
        case NSTabCharacter:            msg = "tabKey";                         break;
        case NSCarriageReturnCharacter: msg = "returnKey";                      break;
        case NSEnterCharacter:          msg = "enterKey";                       break;
        default: break;
    }

    /* CERTAINES TOUCHES DE FONCTION N'ARRIVENT JAMAIS ICI, et ce n'est pas
     * notre affaire. Sur un Mac moderne, F1 à F12 sont des touches SYSTÈME —
     * luminosité, Mission Control, Spotlight, volume — interceptées avant
     * l'application. Seules celles que le système ne réclame pas descendent
     * jusqu'à keyDown:, d'où le relevé d'usage : « ça marche pour certaines
     * function keys ».
     *
     * Tenir « fn » enfoncé, ou cocher « Utiliser F1, F2, etc. comme touches de
     * fonction standard » dans les réglages du clavier, les rend toutes.
     * Vérifié de notre côté : aucun menu de HC ne pose d'équivalent clavier en
     * F-quelque-chose, aucune sortie anticipée de keyDown: ne les attrape, et
     * le chemin du message est mesuré bon — « functionKey 3 » depuis un script
     * atteint son gestionnaire.
     *
     * C'est écrit pour que personne ne recherche un défaut qui n'est pas là. */
    if (!msg && key >= NSF1FunctionKey && key <= NSF15FunctionKey) {
        msg = "functionKey";
        snprintf(arg, sizeof arg, "%d", (int)(key - NSF1FunctionKey) + 1);
    }

    if (!msg && (mods & NSEventModifierFlagControl) && key >= 1 && key < 128) {
        msg = "controlKey";
        snprintf(arg, sizeof arg, "%d", (int)key);
    }

    if (!msg) {
        /* keyDown : toute touche qui produit un caractère, celui-ci en
         * argument. On prend [event characters] et non les touches nues :
         * « on keyDown k » attend le caractère TAPÉ, majuscule et accent
         * compris. */
        NSString *ch = [event characters];
        if ([ch length] == 0) return NO;
        unichar c = [ch characterAtIndex:0];
        if (c < 32 || c == 0x7F) return NO;             /* commande, pas caractère */
        if (c >= 0xF700 && c <= 0xF8FF) return NO;      /* touche de fonction */
        msg = "keyDown";
        snprintf(arg, sizeof arg, "%s", [ch UTF8String]);
    }

    return hc_send_arg(carte, msg, arg[0] ? arg : NULL) ? YES : NO;
}

/* ═══ returnInField ═════════════════════════════════════════════════════
 *
 * HyperCard envoie returnInField quand Retour est frappé dans un champ. Si
 * personne ne le traite, le retour à la ligne s'insère normalement — c'est
 * ce que fait « pass returnInField », et ici c'est un simple NO rendu à
 * NSTextView, qui poursuit son travail habituel.
 *
 * hc_send rend 1 seulement si un gestionnaire a VRAIMENT pris le message :
 * depuis que « pass » veut dire ce qu'il dit, un gestionnaire qui passe rend
 * la main, et la touche retrouve son effet normal. Les deux mécaniques se
 * répondent exactement.
 *
 * PAS d'enterInField. Sur un portable, Entrée n'existe que par Fn+Retour, et
 * Cocoa envoie les deux touches sur insertNewline: — les distinguer oblige à
 * fouiller l'événement courant. Se tromper ferait fermer le champ sur un
 * simple Retour : un risque réel sur la touche dont on se sert, pour servir
 * celle qu'on n'a pas. Le jour où enterInField manquera à quelqu'un, il sera
 * temps ; ce n'est pas aujourd'hui.
 *
 * Première méthode de délégué de texte de ce fichier. Les suivantes —
 * tabKey, arrowKey — passeront par ici. */
- (BOOL)textView:(NSTextView *)tv doCommandBySelector:(SEL)cmd
{
    if (tv != gFieldEditor || !gEditingField) return NO;

    if (cmd == @selector(insertNewline:))
        return hc_send(gEditingField, "returnInField") ? YES : NO;

    /* Tabulation dans un champ : HyperCard envoie tabKey. Sans preneur, la
     * tabulation s'insère comme d'habitude. */
    if (cmd == @selector(insertTab:))
        return hc_send_arg(hc_current_card(), "tabKey", NULL) ? YES : NO;

    return NO;
}

/* Ce qu'il faut lâcher avant de changer de carte depuis l'INTERFACE.
 *
 * Un clic sur un bouton passe par mouseDown:, qui referme déjà l'édition en
 * cours — sans quoi gEditingField et sa zone de texte flottante resteraient
 * affichés par-dessus la carte suivante. Un clic de MENU ne passe pas par là,
 * et n'avait donc personne pour faire ce ménage. */
/* Un article d'un menu de pile a été choisi. Le noyau décide de ce qui part
 * — le message de l'article, ou doMenu à défaut ; on ne fait que lui donner
 * les deux indices rangés dans l'étiquette.
 *
 * Même ménage et même rafraîchissement que le menu Go : ces messages
 * naviguent souvent (« goCurves » fait « go bg "Curves" »), et un clic de
 * menu ne fait tourner aucune boucle qui consommerait le drapeau visuel. */
- (void)hcMenuScriptItem:(id)sender
{
    NSInteger t = [sender tag];
    [self prepareForCardChange];
    hc_menu_choisi((int)(t / 1000), (int)(t % 1000));
    (void)hc_take_visual_dirty();
    [self updateWindowTitle];
    [self setNeedsDisplay:YES];
}

- (void)prepareForCardChange
{
    if (gEditingField) [self endFieldEdit];
    [self dropFloating];
    gSelected = NULL;
    /* La sélection de peinture porte sur les PIXELS DE CETTE CARTE. La garder
     * en changeant de carte laissait un cadre de fourmis sur la nouvelle,
     * autour de rien — et la première transformation du menu Paint se serait
     * appliquée à cette zone-là, sur une image qui n'a jamais été
     * sélectionnée. */
    hcv_abandonne_selection();
}

- (void)toggleBackground:(id)sender {
    if (hcv_menu_trappe("Background")) return;   /* la pile détourne l'article */
    gEditBackground = !gEditBackground;
    gSelected = NULL;
    [gView endFieldEdit];
    [gView setNeedsDisplay:YES];
}

- (void)testScribble {
    Object *card = hc_current_card();
    if (!card) return;
    NSBitmapImageRep *rep = paint_bitmap(card, 500, 400);
    hcv_peinture_touchee();   /* voir hcv_peinture_touchee */

    NSGraphicsContext *ctx = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
    [NSGraphicsContext saveGraphicsState];
    [NSGraphicsContext setCurrentContext:ctx];
    [ctx setShouldAntialias:NO];
    [[NSColor blackColor] setStroke];
    NSBezierPath *path = [NSBezierPath bezierPath];
    [path moveToPoint:NSMakePoint(50, 50)];
    [path curveToPoint:NSMakePoint(250, 150)
         controlPoint1:NSMakePoint(100, 200)
         controlPoint2:NSMakePoint(200, 20)];
    [path setLineWidth:3];
    [path stroke];

    [NSGraphicsContext restoreGraphicsState];
    [self setNeedsDisplay:YES];
}

- (Object *)paintLayer {
    Object *card = [self documentCard];
    if (!card) return NULL;
    Object *layer = gEditBackground ? card->bg : card;
    return layer ? layer : card;
}

/* UNE SEULE COPIE POUR L'ANNULATION PAR SCRIPT, et non une par trait.
 *
 * beginPaintUndo recopie toute l'image du calque. À la main, c'est une fois
 * par geste et cela ne se voit pas ; un script qui peint mille facettes la
 * recopiait mille fois. MESURÉ DANS HC (l'application) par l'utilisatrice le
 * 14 décembre, sur le tore de surfaces-facettes.stack : la peinture prenait
 * 908 ticks, contre 66 dans HC-Web sur la même machine, le calcul étant le
 * même des deux côtés (grid 22 / 22, facets 135 / 88, sort 28 / 22). Décidé
 * avec elle : pendant qu'un script tourne, seul le PREMIER trait prend la
 * copie, et Undo efface d'un coup tout ce que le script a peint. Le repos
 * (idleTick) rouvre la porte pour le geste ou le script suivant. */
static BOOL    gUndoDuScript      = NO;
static Object *gUndoDuScriptCalque = NULL;

- (void)beginPaintUndo {
    Object *layer = [self paintLayer];
    if (!layer) return;
    if (hc_is_running()) {
        if (gUndoDuScript && gUndoDuScriptCalque == layer &&
            gPaintUndo && gPaintUndoLayer == layer) {
            hcv_peinture_touchee();
            return;
        }
        gUndoDuScript       = YES;
        gUndoDuScriptCalque = layer;
    } else {
        gUndoDuScript = NO;
    }
    NSBitmapImageRep *rep = paint_bitmap(layer, (int)[self bounds].size.width,
                                                (int)[self bounds].size.height);
    if (!rep) return;
    gPaintUndo      = paint_copy(rep);
    gPaintUndoLayer = layer;
    hcv_peinture_touchee();

    /* Et, du même coup, le point de repère de Revert s'il n'en existe pas
     * encore pour ce calque.
     *
     * Ici et nulle part ailleurs : beginPaintUndo est déjà le passage obligé
     * de tout ce qui modifie la peinture — outils, menu Paint, collage,
     * effacement. Recenser à la main les endroits où « la peinture commence »,
     * c'est en oublier un, et l'oubli donnerait un Revert qui ramène à un état
     * plus ancien que l'utilisateur ne croit. Ce qui est pire que pas de
     * Revert du tout. */
    if (!gKeepSnap || gKeepLayer != layer) {
        gKeepSnap  = paint_copy(rep);
        gKeepLayer = layer;
    }
}

/* Keep : l'état courant devient le nouveau point de repère. Ce qui précède
 * n'est plus rattrapable par Revert — c'est le sens du mot. */
- (void)keepPaint {
    Object *layer = [self paintLayer];
    if (!layer) { NSBeep(); return; }
    NSBitmapImageRep *rep = paint_bitmap(layer, (int)[self bounds].size.width,
                                                (int)[self bounds].size.height);
    if (!rep) { NSBeep(); return; }
    gKeepSnap  = paint_copy(rep);
    gKeepLayer = layer;
}

/* Revert : retour au dernier point de repère.
 *
 * L'instantané SURVIT au retour : on doit pouvoir repeindre et revenir encore,
 * autant de fois qu'on veut. C'est pourquoi c'est paint_restore et non
 * paint_swap — l'échange aurait fait du point de repère une bascule.
 *
 * Un beginPaintUndo d'abord, pour qu'un Revert donné par erreur se défasse
 * d'un Cmd-Z : c'est l'article le plus destructeur du menu. */
- (void)revertPaint {
    Object *layer = [self paintLayer];
    if (!gKeepSnap || !layer || gKeepLayer != layer) { NSBeep(); return; }
    NSBitmapImageRep *rep = paint_bitmap(layer, (int)[self bounds].size.width,
                                                (int)[self bounds].size.height);
    if (!rep) { NSBeep(); return; }
    gPaintUndo      = paint_copy(rep);
    gPaintUndoLayer = layer;
    paint_restore(rep, gKeepSnap);
    hcv_peinture_touchee();
    [self setNeedsDisplay:YES];
}

/* Quitter la carte vaut Keep, comme dans HyperCard : ce qu'on y laisse est
 * gardé, et Revert ne peut plus le reprendre. Sans cet oubli, revenir sur une
 * carte ferait pointer Revert vers un état d'il y a une heure. */
- (void)forgetKeepSnapshot {
    gKeepSnap  = nil;
    gKeepLayer = NULL;
}

/* UNDO DANS UN CHAMP EN SAISIE : celui du texte.
 *
 * « undo: » remonte la chaîne des répondeurs depuis l'éditeur ; la NSTextView
 * ne le prend pas, c'est la FENÊTRE qui le fait pour elle. Mais la vue de la
 * carte est entre les deux, et l'attrapait pour la peinture : ⌘Z ne rendait
 * jamais ce qu'on venait d'effacer dans un champ (rapporté par l'utilisatrice
 * DANS HC le 22 décembre).
 *
 * Un seul cran, comme la peinture et comme HC-Web : ⌘Z défait, ⌘Z encore
 * refait. Tant qu'il reste de quoi refaire, rien n'a été tapé depuis — une
 * frappe vide la pile de Redo. */
static void hcv_defait_frappe(void)
{
    NSUndoManager *um = [gFieldEditor undoManager];
    [gFieldEditor breakUndoCoalescing];      /* la frappe en cours fait un cran */
    if ([um canRedo])      [um redo];
    else if ([um canUndo]) [um undo];
    else                   NSBeep();
}

- (void)undo:(id)sender {
    (void)sender;
    if (gEditingField && gFieldEditor) { hcv_defait_frappe(); return; }
    if (!gPaintUndo || !gPaintUndoLayer) { NSBeep(); return; }
    NSBitmapImageRep *rep = paint_bitmap(gPaintUndoLayer,
                                         (int)[self bounds].size.width,
                                         (int)[self bounds].size.height);
    if (!rep) return;
    paint_swap(rep, gPaintUndo);
    hcv_peinture_touchee();
    [self setNeedsDisplay:YES];
}

- (void)clearPaintCache {
    [gPaintCache removeAllObjects];
}

- (void)resetForNewStack {
    /* Fermeture technique : la pile s'en va, l'utilisateur n'a quitté aucun
     * champ. Un closeField ici ferait tourner le script d'un objet qui est
     * sur le point de disparaître. */
    if (gEditingField) {
        gSansMessageChamp = YES;
        [self endFieldEdit];
        gSansMessageChamp = NO;
    }
    [self dropFloating];
    close_popup_menu();
    hc_set_selection(NULL, 0, 0);
    [self stopSprayTimer];
    [self stopAntsTimer];

    HCDoc vide = {0};
    *gDoc = vide;

    gSelected       = NULL;
    gResizeHandle   = 0;
    gDragging       = NO;
    gPenDrawing     = NO;
    gLockedAxis     = AXIS_NONE;
    gSelRectActive  = NO;
    gSelRectDrawing = NO;
    gLassoActive    = NO;
    gLassoCount     = 0;
    gFloatDragging  = NO;
}

- (BOOL)flushPaintToKernel {
    if (!gPaintCache) return YES;

    NSMutableArray *mortes = [NSMutableArray array];
    BOOL complet = YES;     /* chaque calque vivant est repris par le noyau */

    for (NSValue *key in gPaintCache) {
        Object *o = [key pointerValue];

        /* Le cache est indexé par POINTEUR et rien ne l'invalide : une carte
         * coupée, une pile fermée, et l'adresse y reste. hc_set_paint ferait
         * alors free sur de la mémoire rendue — d'où un plantage à
         * l'enregistrement, très loin de sa cause, puisque le flush n'a lieu
         * qu'à ce moment-là.
         *
         * On demande donc au noyau, qui tient le registre des piles ouvertes.
         * Il ne déréférence pas l'adresse douteuse, il la compare aux objets
         * vivants. */
        if (!hc_layer_is_live(o)) {
            NSLog(@"[flush] o=%p calque mort, ignore", o);
            [mortes addObject:key];
            continue;
        }

        NSBitmapImageRep *rep = [gPaintCache objectForKey:key];
        if (!rep) continue;

        NSInteger w = [rep pixelsWide], h = [rep pixelsHigh];

        /* On recopie les octets tels quels : `fresh` doit donc porter le meme
           espace colorimetrique et le meme format alpha que `rep`. Figer
           NSCalibratedRGBColorSpace ici re-etiquetait les pixels sans les
           convertir, alors que le chargement, lui, convertissait pour de bon.
           C'est cette asymetrie qui rongeait les couleurs cycle apres cycle.
           Le calque vit desormais en sRGB (cf. paint_bitmap) et l'on grave en
           sRGB : l'aller-retour est l'identite au bit pres. */
        NSBitmapImageRep *fresh = [[NSBitmapImageRep alloc]
            initWithBitmapDataPlanes:NULL
                          pixelsWide:w pixelsHigh:h
                       bitsPerSample:8 samplesPerPixel:4
                            hasAlpha:YES isPlanar:NO
                      colorSpaceName:[rep colorSpaceName]
                        bitmapFormat:([rep bitmapFormat]
                                      & NSBitmapFormatAlphaNonpremultiplied)
                         bytesPerRow:w * 4 bitsPerPixel:32];

        unsigned char *src = [rep bitmapData];
        unsigned char *dst = [fresh bitmapData];
        if (!src || !dst) { complet = NO; continue; }
        NSInteger sbpr = [rep bytesPerRow], dbpr = [fresh bytesPerRow];
        NSInteger spp  = [rep samplesPerPixel];
        /* Pas en octets : samplesPerPixel n'est pas le pas des lors qu'une rep
           a 3 echantillons alignes sur 32 bits. */
        NSInteger sstride = [rep bitsPerPixel] / 8;
        NSInteger dstride = [fresh bitsPerPixel] / 8;
        for (NSInteger y = 0; y < h; y++) {
            for (NSInteger x = 0; x < w; x++) {
                unsigned char *sp = src + y*sbpr + x*sstride;
                unsigned char *dp = dst + y*dbpr + x*dstride;
                dp[0]=sp[0]; dp[1]=sp[1]; dp[2]=sp[2];
                dp[3] = (spp >= 4) ? sp[3] : 255;
            }
        }

        /* colorSpaceName ne transporte qu'un nom generique : on rattache le
           profil ICC exact de la source. Retagging = on change l'etiquette,
           jamais les valeurs. A faire une fois les pixels ecrits, la methode
           renvoyant une nouvelle rep. */
        NSColorSpace *cs = [rep colorSpace];
        if (!cs) cs = [NSColorSpace sRGBColorSpace];
        NSBitmapImageRep *tagged =
            [fresh bitmapImageRepByRetaggingWithColorSpace:cs];
        if (tagged) fresh = tagged;

        /* Un calque non repris n'arrête pas les autres, mais il se dit :
         * l'enregistrement écrirait l'ancien dessin et annoncerait la
         * réussite (revue 2 de Grok). */
        NSString *b64 = hcp_encode(fresh);
        if (!b64) {
            NSLog(@"[flush] o=%p ECHEC encodage", o);
            complet = NO;
            continue;
        }
        NSLog(@"[flush] o=%p grave %ldx%ld, %lu car.", o, (long)w, (long)h,
              (unsigned long)[b64 length]);
        if (!hc_set_paint(o, [b64 UTF8String])) complet = NO;
    }

    /* Hors de la boucle : on ne modifie pas une table qu'on parcourt. */
    for (NSValue *key in mortes) [gPaintCache removeObjectForKey:key];
    return complet;
}

- (void)mouseMoved:(NSEvent *)event {
    /* L'ÉLASTIQUE DE LA LIGNE BRISÉE, avant les menus surgissants : elle est
     * le seul outil qui ait besoin de savoir où va la souris ENTRE deux
     * clics. Les deux cas ne se rencontrent pas — les menus n'existent que
     * sous l'outil main —, mais l'ordre est choisi plutôt que subi. */
    if (gPolyDrawing) {
        gPolyVise = hcv_vue_vers_calque(
            [self convertPoint:[event locationInWindow] fromView:nil]);
        gPolyViseCoin = ([event modifierFlags] & NSEventModifierFlagShift) != 0;
        [self setNeedsDisplay:YES];
        return;
    }

    if (!gPopupTarget || gPopupFlashTimer) return;
    NSPoint p = [self convertPoint:event.locationInWindow fromView:nil];
    NSInteger row = popup_row_at_point(p);
    if (row == gPopupKeyboardRow) return;
    gPopupKeyboardRow = row;
    [self setNeedsDisplay:YES];
}

- (NSView *)hitTest:(NSPoint)point {
    if (gTool != TOOL_BROWSE && gEditingField) {
        [self endFieldEdit];
        [[self window] makeFirstResponder:self];
    }
    return [super hitTest:point];
}

- (void)mouseDown:(NSEvent *)event {
    NSPoint p = [self convertPoint:[event locationInWindow] fromView:nil];
    /* LA FRONTIÈRE DE FATBITS. Tout ce qui suit travaille en coordonnées de
     * CALQUE ; hors FatBits la conversion est l'identité, donc rien ne
     * change pour les quatre-vingt-six sites en aval. Voir l'en-tête de
     * hcv_vue_vers_calque. */
    NSPoint pvue = p;         /* gardé brut : le déplacement s'y mesure */
    p = hcv_vue_vers_calque(p);
    gFatDernier = p;          /* on centrera là-dessus si FatBits s'allume */

    /* OPTION-GLISSER DÉPLACE LA FENÊTRE GROSSIE, comme dans HyperCard ; ⌘ le
     * fait aussi. Avant tout le reste : sous FatBits on ne voit qu'un
     * huitième du calque, et sans moyen de bouger le mode ne servirait qu'au
     * coin où l'on est entré. Avant la sélection aussi, qu'Option-glisser
     * copierait hors de FatBits. Voir l'en-tête. */
    if (hcv_fat() && ([event modifierFlags] & (NSEventModifierFlagCommand |
                                               NSEventModifierFlagOption))) {
        gFatGlisse   = YES;
        gFatSaisiVue = pvue;
        gFatSaisiOrg = gFatOrigine;
        return;
    }

    /* 1. Menus Popup */
    if (gPopupTarget) {
        if (gPopupFlashTimer) return;
        NSInteger row = popup_row_at_point(p);
        if (row >= 0) {
            flash_popup_selection(self, row);
        } else {
            close_popup_menu();
            [self setNeedsDisplay:YES];
        }
        return;
    }

    /* L'ENCADRÉ DE « find » DISPARAÎT AU PREMIER CLIC, comme dans HyperCard.
     *
     * Rien ne l'effaçait : la boîte noire restait sur le champ tant qu'on ne
     * changeait pas de carte ou qu'on ne relançait pas une recherche. Cliquer
     * ailleurs — dans le champ ou en dehors — la laissait en place.
     *
     * hc_found_cache ne touche qu'à l'AFFICHAGE : « the foundChunk » et
     * « the foundText » continuent de répondre jusqu'à la recherche suivante.
     * C'est ce qui permet d'écrire « find "x" », de cliquer, puis
     * « select the foundChunk » — un idiome que ces piles emploient. */
    if (hc_found_cache()) [self setNeedsDisplay:YES];

    Object *hit = part_at(hc_current_card(), p);

    gClickPoint = p;
    gClickField = (hit && hit->type == OBJ_FIELD) ? hit : NULL;
    /* « THE MOUSECLICK » NE COMPTE PAS LE CLIC QUI LANCE LE SCRIPT.
     *
     * Le drapeau se posait à CHAQUE clic, y compris celui qui allait devenir
     * mouseDown puis mouseUp — et rien ne l'effaçait avant que le script
     * tourne. Signalé à l'usage sur le calendrier de Stack Templates : « le
     * titre change mais l'organisation des mois ne change pas ». Son
     * updateCalendar pose le titre, puis boucle sur les douze mois en
     * commençant par
     *
     *     if the mouseClick then exit repeat
     *
     * — une porte de sortie pour qui clique pendant le calcul. Le clic qui
     * avait lancé le bouton répondait « oui » dès le premier tour, et la
     * boucle sortait avant d'avoir touché un mois.
     *
     * HyperCard a déjà CONSOMMÉ ce clic en l'envoyant comme message ; le
     * calendrier d'Apple ne se dessinerait jamais autrement. Un clic compte
     * donc seulement s'il arrive PENDANT qu'un script tourne.
     *
     * Et AppKit ne le distribue PAS pendant le script : mesuré DANS HC le 30
     * septembre (docs/mesures/reentrance.txt), le clic attend la fin. Le
     * drapeau se lève donc dans hcv_guette_cmd_point, qui voit passer le
     * clic dans la file ; ici, on n'arrive qu'après. Ce que fait HyperCard du
     * clic lui-même — servi après le script, ou mangé par « the mouseClick »
     * — n'est pas mesuré.
     *
     * Hors script, le clic EFFACE le drapeau : un clic ancien ne doit pas
     * répondre à la place d'un clic neuf. */
    gMouseClicked = hc_is_running() ? YES : NO;

    /* ⌘⌥-CLIC OUVRE LE SCRIPT D'UN BOUTON, ⇧⌘⌥-CLIC CELUI D'UN CHAMP — voir
     * hcv_regard_de, qui dit aussi ce qu'on entoure.
     *
     * Avec n'importe quel outil, et avant tout geste d'outil : le clic est
     * pris, aucun mouseDown ne part vers la pièce. Après gMouseClicked
     * seulement, qu'un clic doit toujours effacer hors script (plus haut).
     * Sur une zone sans bouton ni champ, rien n'est pris et le clic suit son
     * cours ordinaire ; ce que fait HyperCard dans ce cas : NON MESURÉ. Sous
     * FatBits, ⌘ reste à la fenêtre grossie (plus haut). */
    {
        Object *aOuvrir = part_pour_script(hc_current_card(), p,
                                           hcv_regard_de([event modifierFlags]));
        if (aOuvrir) {
            if (gEditingField) [self endFieldEdit];
            [self editScriptOf:aOuvrir];
            return;
        }
    }

    /* 2. Fermeture prioritaire du mode édition de texte si l'outil n'est plus Browse */
    if (gTool != TOOL_BROWSE && gEditingField) {
        [self endFieldEdit];
    }

    /* 3. Double-clic sur un objet (Édition des infos ou du script) */
    /* LE DOUBLE-CLIC OUVRE LA FICHE D'UN OBJET — sous les OUTILS D'OBJET, et
     * sous eux seuls.
     *
     * La condition était « tout sauf la main », ce qui embarquait les douze
     * outils de peinture : double-cliquer sur un bouton le crayon en main
     * ouvrait sa fiche, alors qu'on était en train de dessiner. Personne ne
     * l'avait signalé, et pour cause — on ne double-clique pas en peignant.
     *
     * La ligne brisée, elle, s'y heurtait de plein fouet : son double-clic
     * de FIN passait ici d'abord, et terminer un tracé au-dessus d'un bouton
     * ouvrait une fiche au lieu de graver la ligne.
     *
     * Corrigé à la racine plutôt qu'en exceptant le nouvel outil : une
     * exception aurait fait tomber le suivant dans le même trou, et la
     * condition dit maintenant ce qu'elle veut dire. */
    if ((gTool == TOOL_BUTTON || gTool == TOOL_FIELD) &&
        hit && [event clickCount] == 2) {
        if (hit->type == OBJ_BUTTON)      [self showButtonInfo:hit];
        else if (hit->type == OBJ_FIELD)  [self showFieldInfo:hit];
        else                              [self editScriptOf:hit];
        return;
    }

    /* 3 bis. L'ÉDITEUR DE POLYGONE, avec l'outil Bouton. Un sommet d'abord —
     * il passe avant les poignées de coin, qu'il recouvre souvent : un
     * triangle a deux sommets aux coins de son rectangle. Puis un côté : un
     * sommet y naît, et se tire aussitôt. Sinon, le reste comme avant :
     * étirer par un coin, déplacer par l'intérieur.
     *
     * AVANT L'ÉTAPE 4, ET C'ÉTAIT TOUT LE DÉFAUT. Placé d'abord après elle,
     * il ne voyait que les clics tombés HORS du rectangle du bouton : l'étape
     * 4 prend tout clic dans le rectangle pour sélectionner et déplacer, et
     * rend la main. Les sommets semblaient marcher — ils sont sur le bord, la
     * moitié extérieure de leur rond était cliquable —, un côté jamais.
     * Rapporté DANS HC (l'application) par l'utilisatrice le 3 octobre :
     * « il manque le clic sur un côté qui crée une ancre ». */
    if (gSelected && gTool == TOOL_BUTTON && hc_est_polygone(gSelected)) {
        int px = (int)floor(p.x), py = (int)floor(p.y);
        int i = hc_sommet_proche(gSelected, px, py, 5);
        if (i < 0) {
            int c = hc_cote_proche(gSelected, px, py, 4);
            if (c >= 0) i = hc_sommet_insere(gSelected, c, px, py);
        }
        if (i >= 0) {
            gPolyEdite = gSelected;
            gPolySommetTire = i;
            gPolySommetChoisi = i;
            gMoving = NO;
            gDragging = NO;
            [self setNeedsDisplay:YES];
            return;
        }
    }

    /* 4. Priorité aux outils FIELD et BUTTON (sélection et déplacement direct) */
    if (gTool == TOOL_FIELD || gTool == TOOL_BUTTON) {
        if (hit && ((gTool == TOOL_FIELD  && hit->type == OBJ_FIELD) ||
                    (gTool == TOOL_BUTTON && hit->type == OBJ_BUTTON))) {
            
            gSelected = hit;
            gMoving = YES;
            [[self window] makeFirstResponder:self];
            gMoveStart = p;
            gObjStartX = hit->x;
            gObjStartY = hit->y;
            [self setNeedsDisplay:YES];
            return;
        }
    }

    /* 4 bis. Une POIGNÉE de la sélection qui flotte (voir gFloatPoignee).
     * Avant l'étape 5 : une poignée déborde du rectangle, et un clic hors
     * du rectangle y pose la sélection. */
    {
        int k = poignee_touchee(p);
        if (k) {
            poignee_commence(k);
            gFloatDragging = NO;
            return;
        }
    }

    /* 5. Gestion des sélections de peinture actives (Rectangulaire & Lasso) */
    if (gTool == TOOL_SELRECT && gSelRectActive) {
        NSRect selRect = NSMakeRect(MIN(gSelStart.x, gSelEnd.x), MIN(gSelStart.y, gSelEnd.y),
                                    fabs(gSelEnd.x - gSelStart.x), fabs(gSelEnd.y - gSelStart.y));
        if (NSPointInRect(p, selRect)) {
            [self beginPaintUndo];
            Object *layer = [self paintLayer];
            NSBitmapImageRep *rep = paint_bitmap(layer, (int)[self bounds].size.width, (int)[self bounds].size.height);
            
            copy_rect(rep, gSelStart, gSelEnd);
            
            BOOL optionDown = ([event modifierFlags] & NSEventModifierFlagOption) != 0;
            if (!optionDown) {
                erase_rect(rep, gSelStart, gSelEnd);
            }

            gFloating = YES;
            gFloatDragging = YES;
            gFloatPos = selRect.origin;
            gFloatGrab = NSMakePoint(p.x - gFloatPos.x, p.y - gFloatPos.y);
            gSelRectActive = NO;
            [self startAntsTimer];
            [self setNeedsDisplay:YES];
            return;
        } else if (gFloating) {
            [self dropFloating];
        }
    }

    if (gTool == TOOL_LASSO && gLassoActive && gLassoCount >= 3) {
        NSBezierPath *lassoPath = [NSBezierPath bezierPath];
        [lassoPath moveToPoint:gLassoPts[0]];
        for (int i = 1; i < gLassoCount; i++) [lassoPath lineToPoint:gLassoPts[i]];
        [lassoPath closePath];

        if ([lassoPath containsPoint:p]) {
            [self beginPaintUndo];
            Object *layer = [self paintLayer];
            NSBitmapImageRep *rep = paint_bitmap(layer, (int)[self bounds].size.width, (int)[self bounds].size.height);
            
            copy_freeform(rep, gLassoPts, gLassoCount);
            
            BOOL optionDown = ([event modifierFlags] & NSEventModifierFlagOption) != 0;
            if (!optionDown) {
                erase_freeform(rep, gLassoPts, gLassoCount);
            }
            
            double minx = gLassoPts[0].x, miny = gLassoPts[0].y;
            for (int i = 1; i < gLassoCount; i++) {
                if (gLassoPts[i].x < minx) minx = gLassoPts[i].x;
                if (gLassoPts[i].y < miny) miny = gLassoPts[i].y;
            }
            gFloating = YES;
            gFloatDragging = YES;
            gFloatPos = NSMakePoint(minx, miny);
            gFloatGrab = NSMakePoint(p.x - gFloatPos.x, p.y - gFloatPos.y);
            gLassoActive = NO;
            [self startAntsTimer];
            [self setNeedsDisplay:YES];
            return;
        } else if (gFloating) {
            [self dropFloating];
        }
    }

    if (gFloating) {
        NSRect fr = NSMakeRect(gFloatPos.x, gFloatPos.y, gClipW, gClipH);
        if (NSPointInRect(p, fr)) {
            gFloatDragging = YES;
            gFloatGrab = NSMakePoint(p.x - gFloatPos.x, p.y - gFloatPos.y);
        } else {
            [self dropFloating];
        }
        return;
    }

    /* 6. Préparation Undo pour les outils de dessin.
     *
     * La ligne brisée n'est PAS dans cette liste : son instantané se prend au
     * PREMIER clic seulement, dans son propre bloc. Le prendre à chaque clic
     * le remplacerait par un état déjà entamé, et « annuler » ne retirerait
     * plus que le dernier segment au lieu de la ligne entière — alors que la
     * gravure, elle, est unique et se fait à la fin. */
    if (gTool == TOOL_PENCIL || gTool == TOOL_BRUSH || gTool == TOOL_ERASER ||
        gTool == TOOL_SPRAY  || gTool == TOOL_FILL  || gTool == TOOL_FREEFORM ||
        hcv_outil_forme(gTool))
        [self beginPaintUndo];

    /* 6 bis. LA LIGNE BRISÉE — le seul outil dont l'état traverse plusieurs
     * clics.
     *
     * LE DOUBLE-CLIC NE POSE PAS DE SOMMET DE PLUS. AppKit envoie d'abord un
     * mouseDown de clickCount 1, PUIS un de clickCount 2 : le premier a déjà
     * posé le dernier sommet. Ne pas regarder le compte l'aurait posé deux
     * fois, et la ligne se serait terminée par un segment de longueur nulle —
     * invisible à l'écran, bien présent dans le bitmap. */
    if (gTool == TOOL_POLY) {
        if ([event clickCount] >= 2) { hcv_ligne_brisee_termine(); return; }
        hcv_ligne_brisee_sommet(self, p, ([event modifierFlags] & NSEventModifierFlagShift) != 0);
        return;
    }

    /* 7. Traitement des outils continus */
    if (gTool == TOOL_PENCIL || gTool == TOOL_BRUSH || gTool == TOOL_ERASER ||
        gTool == TOOL_SPRAY) {
        Object *card = hc_current_card();
        Object *layer = gEditBackground ? card->bg : card;
        if (!layer) layer = card;
        if (layer) {
            NSBitmapImageRep *rep = paint_bitmap(layer, (int)[self bounds].size.width,
                                                        (int)[self bounds].size.height);
            hcv_peinture_touchee();   /* voir hcv_peinture_touchee */
            gPenLast = p;
            gPenDrawing = YES;
            gLockedAxis = AXIS_NONE;
            /* Le sens du crayon se décide ICI, sur le pixel du premier
             * point, et ne rebascule plus jusqu'au relâchement. */
            /* floor ET PAS lround : le pixel N occupe l'intervalle [N, N+1),
             * donc la coordonnée continue X est DANS le pixel floor(X).
             *
             * lround lisait le pixel d'à côté dès que la fraction dépassait
             * un demi, et sous FatBits c'est le cas de tous les clics posés
             * au milieu d'une case — le centre du pixel N vaut exactement
             * N + 0,5, que lround remonte à N+1. Un clic sur deux décidait
             * donc d'après le pixel VOISIN : quand il était blanc, le crayon
             * peignait du noir sur du noir, et rien ne bougeait.
             *
             * « Il peine à démarrer et il efface un pixel sur deux », dans
             * les termes de l'usage — et l'un sur deux n'était pas une
             * approximation, c'était la fréquence à laquelle le voisin
             * différait.
             *
             * Hors de FatBits le défaut existait aussi, simplement invisible :
             * la souris y donne des coordonnées presque entières, dont la
             * fraction dépasse rarement un demi. */
            gPenEfface = (gTool == TOOL_PENCIL) &&
                         paint_pixel_encre(rep, (int)floor(p.x),
                                                (int)floor(p.y));
            if (gTool == TOOL_PENCIL)
                hcv_crayon(rep, p, p, gLineWidth, 0, gPenEfface);
            else if (gTool == TOOL_BRUSH)  brush_stroke(rep, p, p);
            else if (gTool == TOOL_SPRAY) {
                spray_stamp(rep, (int)lround(p.x), (int)lround(p.y),
                            gSprayRadius, gSprayDensity);
                [self startSprayTimer];
            }
            else                           unink_stroke(rep, p, p, HC_GOMME_LARGEUR);
            [self setNeedsDisplay:YES];
        }
        return;
    }

    if (hcv_outil_forme(gTool)) {
        gShapeStart = hcv_cale_pt(p);
        gShapeEnd = gShapeStart;
        gMultiDernier = gShapeStart;
        gShapeDrawing = YES;
        [self setNeedsDisplay:YES];
        return;
    }

    if (gTool == TOOL_FILL) {
        Object *card = hc_current_card();
        Object *layer = gEditBackground ? card->bg : card;
        if (!layer) layer = card;
        NSBitmapImageRep *rep = paint_bitmap(layer, (int)[self bounds].size.width,
                                                    (int)[self bounds].size.height);
        hcv_peinture_touchee();   /* voir hcv_peinture_touchee */
        flood_fill(rep, (int)p.x, (int)p.y);
        [self setNeedsDisplay:YES];
        return;
    }

    if (gTool == TOOL_FREEFORM) {
        /* Le double-clic ferme au trait la dernière courbe OUVERTE, sans la
         * remplir. Le premier clic du double-clic n'a rien tracé (un seul
         * point) : la courbe gardée est bien la dernière dessinée. */
        if ([event clickCount] >= 2) {
            gFreeDrawing = NO;
            gFreeCount = 0;
            if (gCourbeCount >= 3) {
                Object *card = hc_current_card();
                Object *layer = gEditBackground ? card->bg : card;
                if (!layer) layer = card;
                NSBitmapImageRep *rep = paint_bitmap(layer, (int)[self bounds].size.width,
                                                     (int)[self bounds].size.height);
                hcv_peinture_touchee();
                paint_freeform(rep, gCourbePts, gCourbeCount, gLineWidth, 1);
            }
            gCourbeCount = 0;
            [self setNeedsDisplay:YES];
            return;
        }
        gFreeCount = 0;
        gFreePts[gFreeCount++] = p;
        gFreeDrawing = YES;
        [self setNeedsDisplay:YES];
        return;
    }

    if (gTool == TOOL_LASSO) {
        [[self window] makeFirstResponder:self];
        gLassoCount = 0;
        gLassoPts[gLassoCount++] = p;
        gLassoDrawing = YES;
        gLassoActive = NO;
        [self stopAntsTimer];
        [self setNeedsDisplay:YES];
        return;
    }

    if (gTool == TOOL_SELRECT) {
        [[self window] makeFirstResponder:self];
        gSelStart = hcv_cale_pt(p); gSelEnd = gSelStart;
        gSelRectDrawing = YES;
        gSelRectActive = NO;
        [self stopAntsTimer];
        [self setNeedsDisplay:YES];
        return;
    }

    if (gTool == TOOL_TEXT) {
        [self commitText];
        gTextPos = p;
        gTextBuf = [NSMutableString string];
        gTextActive = YES;
        [[self window] makeFirstResponder:self];
        [[NSFontManager sharedFontManager] setSelectedFont:text_font() isMultiple:NO];
        [self setNeedsDisplay:YES];
        return;
    }

    /* 8. Outil BROWSE (Interaction avec la carte) */
    if (gTool == TOOL_BROWSE) {
        /* Refermer l'édition en cours avant tout AUTRE clic, sinon un champ
         * en cours d'édition la garde ouverte pendant qu'un bouton clique à
         * côté exécute son script.
         *
         * C'est un vrai problème quand ce script change de carte (« go
         * next », par exemple) : gEditingField et sa zone de texte flottante
         * pointaient toujours sur le champ de l'ANCIENNE carte, et
         * continuaient de s'afficher par-dessus la nouvelle — en
         * surimpression, comme si les deux cartes se superposaient. Chaque
         * branche ci-dessous appelait déjà endFieldEdit pour SON propre cas
         * (changer de champ, cliquer la carte nue), sauf celle-ci — cliquer
         * un bouton, un champ verrouillé ou un menu popup pendant qu'un AUTRE
         * champ s'édite — qui ne l'appelait jamais.
         *
         * On épargne le champ qu'on re-clique lui-même : y cliquer ne fait
         * que replacer le curseur, pas recommencer l'édition, et lui
         * appliquer endFieldEdit ici la fermerait pour rien. */
        if (gEditingField && hit != gEditingField) [self endFieldEdit];

        if (hit && hit->type == OBJ_FIELD && hit->style &&
            strcmp(hit->style, "scrolling") == 0) {
            CGFloat bw = 16;
            NSRect bar = NSMakeRect(hit->x + hit->w - bw, hit->y, bw, hit->h);
            if (NSPointInRect(p, bar)) {
                NSRect tr0 = field_text_rect(hit);
                CGFloat th = field_text_height(hit, tr0);
                CGFloat vh = tr0.size.height;
                CGFloat gy = bar.origin.y + 16, gh = bar.size.height - 32;
                CGFloat lh = [@"Ag" sizeWithAttributes:
                    @{NSFontAttributeName: obj_font(hit, 12)}].height;
                if (lh < 4) lh = 12;

                if (p.y < bar.origin.y + 16) {
                    hit->scroll -= (int)lh;
                } else if (p.y > bar.origin.y + hit->h - 16) {
                    hit->scroll += (int)lh;
                } else if (th > vh && gh > 8) {
                    CGFloat kh = gh * (vh / th);
                    if (kh < 12) kh = 12;
                    if (kh > gh) kh = gh;
                    CGFloat maxs = th - vh;
                    CGFloat pos = (maxs > 0) ? (hit->scroll / maxs) : 0;
                    if (pos < 0) pos = 0;
                    if (pos > 1) pos = 1;
                    CGFloat ky = gy + pos * (gh - kh);
                    if (p.y >= ky && p.y <= ky + kh) {
                        gScrollField = hit;
                        gScrollGrab  = p.y - ky;
                        gScrollGH    = gh;
                        gScrollKH    = kh;
                        gScrollGY    = gy;
                        gScrollMax   = maxs;
                        return;
                    }
                    if (p.y < ky) hit->scroll -= hit->h;
                    else          hit->scroll += hit->h;
                }
                field_clamp_scroll(hit);
                sync_editor_scroll(hit);
                [self setNeedsDisplay:YES];
                return;
            }
        }

        if (hit && hit->type == OBJ_BUTTON && hit->style &&
            strcmp(hit->style, "popup") == 0) {
            open_popup_menu(hit, self);
            return;
        }

        if (hit && hit->type == OBJ_FIELD) {
            if (hit->locktext) {
                if (hit->auto_select) {
                    int ligne = click_line_number(hit, p);
                    if (ligne > 0) {
                        const char *tx = hc_field_text(hit);
                        int deb = 0, n = 1;
                        while (n < ligne && tx[deb]) {
                            if (tx[deb] == '\n') n++;
                            deb++;
                        }
                        int fin = deb;
                        while (tx[fin] && tx[fin] != '\n') fin++;
                        hc_set_selection(hit, deb, fin - deb);
                    }
                }
                gPressed = hit;
                gPressedCard = hc_current_card();
                hc_send(hit, "mouseDown");
                /* mouseStillDown part en continu tant que le bouton reste
                 * enfoncé, même immobile — c'est ce qui fait marcher les
                 * boutons à répétition et les flèches de défilement. Un
                 * minuteur plutôt que mouseDragged:, qui ne se déclenche
                 * qu'au mouvement. */
                [self startStillDownTimer];
                [self setNeedsDisplay:YES];
            } else {
                [self beginFieldEdit:hit];
            }
            return;
        }

        if (hit) {
            gPressed = hit;
            gPressedCard = hc_current_card();
            if (hit->type == OBJ_BUTTON && hit->autohilite &&
                (!hit->style ||
                 (strcmp(hit->style, "checkBox") != 0 && strcmp(hit->style, "checkbox") != 0 &&
                  strcmp(hit->style, "radioButton") != 0 && strcmp(hit->style, "radiobutton") != 0))) {
                hc_set_hilite(hit, hc_current_card(), 1);
            }
            hc_send(hit, "mouseDown");
            /* Un slider se prend à l'appui, et se tire dans mouseDragged:.
             * Le script a pu le supprimer, ou changer de carte. */
            if (gPressed == hit && hc_object_is_live(hit) && hc_est_slider(hit))
                hc_slider_geste(hit, (int)p.x, (int)p.y, 1);
            [self startStillDownTimer];
            [self setNeedsDisplay:YES];
        } else {
            /* Clic sur la carte nue : HyperCard lui envoie quand même
             * mouseDown, d'où il remonte au fond puis à la pile. C'est ce qui
             * permet à un script de carte de réagir à un clic n'importe où —
             * les piles de navigation s'en servent beaucoup. endFieldEdit
             * déjà fait en entrée du bloc TOOL_BROWSE, inutile de le refaire
             * ici. */
            gPressed = hc_current_card();
            gPressedCard = gPressed;
            hc_send(gPressed, "mouseDown");
            [self startStillDownTimer];
        }
        return;
    }

    /* 9. Redimensionnement via poignées */
    if (gSelected) {
        int h = handle_at(gSelected, p);
        if (h) {
            gResizeHandle = h;
            gMoveStart = p;
            gObjStartX = gSelected->x;
            gObjStartY = gSelected->y;
            gObjStartW = gSelected->w;
            gObjStartH = gSelected->h;
            gMoving = NO;
            gDragging = NO;
            return;
        }
    }

    /* 10. Sélection générale ou tracé du rectangle de création */
    if (hit) {
        gSelected = hit;
        gMoving = YES;
        [[self window] makeFirstResponder:self];
        gMoveStart = p;
        gObjStartX = hit->x;
        gObjStartY = hit->y;
        gDragging = NO;
    } else {
        gSelected = NULL;
        gDragStart = p;
        gDragRect = NSMakeRect(p.x, p.y, 0, 0);
        gDragging = YES;
    }
    [self setNeedsDisplay:YES];
}

/* LA CARTE DÉFILE QUAND L'OUTIL ARRIVE AU BORD, demandé par l'utilisatrice le
 * 24 décembre : sur une carte plus grande que l'écran, le pinceau s'arrêtait
 * au bas de la fenêtre.
 *
 * autoscroll: d'AppKit ne suffit pas : il attend que la souris SORTE de la
 * vue, et la fenêtre touche le bas de l'écran — elle n'en sort jamais. On
 * prend donc une marge de quelques points DANS la vue. Une minuterie avance
 * la carte tant que le doigt y reste, et rejoue le glisser au même endroit de
 * la fenêtre : le trait, le cadre ou l'objet suit la carte.
 *
 * Rien à l'outil Browse, dont le glisser appartient aux scripts. */
#define DEFILE_MARGE 14.0
static NSTimer *gDefileBord;

/* De combien avancer sur un axe : 0 loin du bord, plus vite tout contre. */
static CGFloat defile_pas(CGFloat s, CGFloat debut, CGFloat fin, CGFloat max)
{
    CGFloat pas = 0;
    if (s > fin - DEFILE_MARGE)
        pas = MIN(3 + (s - (fin - DEFILE_MARGE)), 24);
    else if (s < debut + DEFILE_MARGE)
        pas = -MIN(3 + ((debut + DEFILE_MARGE) - s), 24);
    if (debut + pas < 0)  pas = -debut;
    if (fin + pas > max)  pas = max - fin;
    return round(pas);
}

- (NSPoint)pasDuBord {
    NSRect v = hcv_visible(self), b = [self bounds];
    NSPoint s = [self convertPoint:[[self window] mouseLocationOutsideOfEventStream]
                          fromView:nil];
    return NSMakePoint(defile_pas(s.x, NSMinX(v), NSMaxX(v), NSWidth(b)),
                       defile_pas(s.y, NSMinY(v), NSMaxY(v), NSHeight(b)));
}

- (void)guetteBord {
    if (gDefileBord || ![self enclosingScrollView] || gTool == TOOL_BROWSE) return;
    NSPoint pas = [self pasDuBord];
    if (pas.x == 0 && pas.y == 0) return;
    __weak HCView *moi = self;
    gDefileBord = [NSTimer timerWithTimeInterval:0.03 repeats:YES
                                           block:^(NSTimer *tm) {
        HCView *v = moi;
        NSPoint q = v ? [v pasDuBord] : NSZeroPoint;
        if (!([NSEvent pressedMouseButtons] & 1) || (q.x == 0 && q.y == 0)) {
            [tm invalidate];
            gDefileBord = nil;
            return;
        }
        NSRect vu = hcv_visible(v);
        hcv_defile_a(v, NSMinX(vu) + q.x, NSMinY(vu) + q.y);
        NSWindow *w = [v window];
        NSEvent *e = [NSEvent mouseEventWithType:NSEventTypeLeftMouseDragged
                                        location:[w mouseLocationOutsideOfEventStream]
                                   modifierFlags:[NSEvent modifierFlags]
                                       timestamp:[[NSProcessInfo processInfo] systemUptime]
                                    windowNumber:[w windowNumber]
                                         context:nil eventNumber:0 clickCount:1 pressure:1];
        if (e) [v mouseDragged:e];
    }];
    [[NSRunLoop currentRunLoop] addTimer:gDefileBord forMode:NSRunLoopCommonModes];
}

- (void)mouseDragged:(NSEvent *)event {
    if (!gFatGlisse) [self guetteBord];
    NSPoint p = [self convertPoint:[event locationInWindow] fromView:nil];
    /* Le déplacement de la fenêtre grossie, AVANT la conversion : il se
     * mesure en points de vue, contre ce qui a été saisi et ne bouge plus.
     * La portion sous le curseur reste sous le curseur, comme une main qui
     * tient la feuille. */
    if (gFatGlisse) {
        NSRect vue = [self bounds];
        CGFloat w = vue.size.width  / HCV_FATBITS;
        CGFloat h = vue.size.height / HCV_FATBITS;
        NSPoint org = NSMakePoint(
            gFatSaisiOrg.x - (p.x - gFatSaisiVue.x) / HCV_FATBITS,
            gFatSaisiOrg.y - (p.y - gFatSaisiVue.y) / HCV_FATBITS);
        /* hcv_fat_centre borne au calque, et prend un CENTRE : on lui donne
         * celui qui correspond à l'origine voulue, plutôt que de recopier ici
         * le bornage — une seconde copie qui aurait divergé de la première. */
        hcv_fat_centre(NSMakePoint(org.x + w / 2, org.y + h / 2), vue, vue);
        [self setNeedsDisplay:YES];
        return;
    }

    p = hcv_vue_vers_calque(p);          /* la même frontière qu'au mouseDown */
    BOOL shiftDown = ([event modifierFlags] & NSEventModifierFlagShift) != 0;

    if (gPopupTarget && !gPopupFlashTimer) {
        NSInteger row = popup_row_at_point(p);
        if (row != gPopupKeyboardRow) {
            gPopupKeyboardRow = row;
            [self setNeedsDisplay:YES];
        }
        return;
    }

    /* LE SLIDER QU'ON TIRE. Pas au milieu d'un script (cocoa_idle fait tourner
     * les événements) : le point suivant, ou le lâcher, rattrape. */
    if (gTool == TOOL_BROWSE && gPressed && hc_est_slider(gPressed)) {
        if (!hc_is_running()) hc_slider_geste(gPressed, (int)p.x, (int)p.y, 0);
        [self setNeedsDisplay:YES];
        return;
    }

    if (gPressed && gPressed->type == OBJ_FIELD && gPressed->auto_select) {
        int ligne = click_line_number(gPressed, p);
        if (ligne > 0) {
            const char *tx = hc_field_text(gPressed);
            int deb = 0, n = 1;
            while (n < ligne && tx[deb]) {
                if (tx[deb] == '\n') n++;
                deb++;
            }
            int fin = deb;
            while (tx[fin] && tx[fin] != '\n') fin++;
            hc_set_selection(gPressed, deb, fin - deb);
            [self setNeedsDisplay:YES];
        }
        return;
    }

    if (gScrollField) {
        CGFloat travel = gScrollGH - gScrollKH;
        if (travel > 0) {
            CGFloat pos = (p.y - gScrollGrab - gScrollGY) / travel;
            if (pos < 0) pos = 0;
            if (pos > 1) pos = 1;
            gScrollField->scroll = (int)(pos * gScrollMax);
            sync_editor_scroll(gScrollField);
        }
        [self setNeedsDisplay:YES];
        return;
    }

    if (gFloating && gFloatPoignee) {
        poignee_tire(p, shiftDown);
        [self setNeedsDisplay:YES];
        return;
    }

    if (gFloating && gFloatDragging) {
        NSPoint targetP = shiftDown ? constrain_to_axis(gMoveStart, p) : p;
        gFloatPos = NSMakePoint(targetP.x - gFloatGrab.x, targetP.y - gFloatGrab.y);
        [self setNeedsDisplay:YES];
        return;
    }

    /* Outils de dessin continu (Crayon, Pinceau, Aérographe, Gomme) avec verrou d'axe */
    if ((gTool == TOOL_PENCIL || gTool == TOOL_BRUSH || gTool == TOOL_ERASER || gTool == TOOL_SPRAY) && gPenDrawing) {
        if (shiftDown) {
            if (gLockedAxis == AXIS_NONE) {
                CGFloat dx = fabs(p.x - gPenLast.x);
                CGFloat dy = fabs(p.y - gPenLast.y);
                if (dx > 2 || dy > 2) {
                    gLockedAxis = (dx > dy) ? AXIS_HORIZONTAL : AXIS_VERTICAL;
                }
            }

            if (gLockedAxis == AXIS_HORIZONTAL) {
                p.y = gPenLast.y;
            } else if (gLockedAxis == AXIS_VERTICAL) {
                p.x = gPenLast.x;
            }
        } else {
            gLockedAxis = AXIS_NONE;
        }

        Object *card = hc_current_card();
        Object *layer = gEditBackground ? card->bg : card;
        if (!layer) layer = card;
        NSBitmapImageRep *rep = paint_bitmap(layer, (int)[self bounds].size.width, (int)[self bounds].size.height);
        hcv_peinture_touchee();   /* voir hcv_peinture_touchee */

        if (gTool == TOOL_PENCIL) {
            /* Le sens vient du mouseDown : voir gPenEfface. */
            hcv_crayon(rep, gPenLast, p, gLineWidth, 1, gPenEfface);
        } else if (gTool == TOOL_BRUSH) {
            brush_stroke(rep, gPenLast, p);
        } else if (gTool == TOOL_SPRAY) {
            spray_stroke(rep, gPenLast, p, gSprayRadius, gSprayDensity);
        } else if (gTool == TOOL_ERASER) {
            unink_stroke(rep, gPenLast, p, HC_GOMME_LARGEUR);
        }

        gPenLast = p;
        [self setNeedsDisplay:YES];
        return;
    }

    if (gTool == TOOL_FREEFORM && gFreeDrawing) {
        if (shiftDown) p = constrain_to_axis(gFreePts[0], p);
        if (gFreeCount < 4096) gFreePts[gFreeCount++] = p;
        [self setNeedsDisplay:YES];
        return;
    }

    if (gTool == TOOL_SELRECT && gSelRectDrawing) {
        gSelEnd = hcv_cale_pt(shiftDown ? constrain_to_axis(gSelStart, p) : p);
        [self setNeedsDisplay:YES];
        return;
    }

    if (gShapeDrawing) {
        /* Le calage APRÈS la contrainte d'axe : caler d'abord ferait dévier
         * le point de la ligne que shift venait de rendre droite, et la
         * droiture se perdrait sur un pixel. Dans cet ordre les deux tiennent
         * — un axe conservé, et les deux bouts sur la grille. */
        gShapeEnd = hcv_cale_pt(shiftDown ? constrain_to_axis(gShapeStart, p)
                                          : p);
        /* DRAW MULTIPLE : une copie gravée chaque fois que la forme a
         * avancé de « the multiSpace » pixels depuis la précédente. */
        if (gDrawMultiple &&
            hcv_multi_ecart(gMultiDernier, gShapeEnd) >= gMultiSpace) {
            Object *card = hc_current_card();
            Object *layer = card && gEditBackground ? card->bg : card;
            if (!layer) layer = card;
            if (layer) {
                NSBitmapImageRep *rep = paint_bitmap(layer, (int)[self bounds].size.width,
                                                     (int)[self bounds].size.height);
                hcv_peinture_touchee();   /* voir hcv_peinture_touchee */
                hcv_grave_forme(rep, gShapeStart, gShapeEnd,
                                hcv_centre_actif([event modifierFlags]));
                gMultiDernier = gShapeEnd;
            }
        }
        [self setNeedsDisplay:YES];
        return;
    }

    if (gPolySommetTire >= 0 && gSelected && gSelected == gPolyEdite) {
        /* Le sommet suit la souris, calé sur la grille comme tout objet. */
        hc_sommet_deplace(gSelected, gPolySommetTire,
                          hcv_cale((int)floor(p.x)), hcv_cale((int)floor(p.y)));
        [self setNeedsDisplay:YES];
        return;
    }

    if (gResizeHandle && gSelected) {
        NSPoint currentP = shiftDown ? constrain_to_axis(gMoveStart, p) : p;
        int dx = (int)(currentP.x - gMoveStart.x);
        int dy = (int)(currentP.y - gMoveStart.y);
        int x = gObjStartX, y = gObjStartY, w = gObjStartW, h = gObjStartH;
        switch (gResizeHandle) {
            case 1: x += dx; y += dy; w -= dx; h -= dy; break;
            case 2: y += dy; w += dx; h -= dy; break;
            case 3: x += dx; w -= dx; h += dy; break;
            case 4: w += dx; h += dy; break;
        }
        if (w < 8) w = 8;
        if (h < 8) h = 8;
        /* Le calage APRÈS le plancher de huit : caler d'abord aurait pu
         * ramener une largeur à zéro, que le plancher aurait relevée à huit —
         * donc un coin qui ne bouge plus et une poignée qui semble coincée.
         * Dans cet ordre, huit est déjà sur la grille et rien ne se perd. */
        gSelected->x = hcv_cale(x); gSelected->y = hcv_cale(y);
        gSelected->w = hcv_cale(w); gSelected->h = hcv_cale(h);
        [self setNeedsDisplay:YES];
        return;
    }

    if (gTool == TOOL_LASSO && gLassoDrawing) {
        if (gLassoCount < 4096) gLassoPts[gLassoCount++] = p;
        [self setNeedsDisplay:YES];
        return;
    }

    if (gMoving && gSelected) {
        NSPoint currentP = shiftDown ? constrain_to_axis(gMoveStart, p) : p;
        int dx = (int)(currentP.x - gMoveStart.x);
        int dy = (int)(currentP.y - gMoveStart.y);
        /* C'est la POSITION qui se cale, pas l'écart de la souris : deux
         * boutons traînés l'un après l'autre ont alors exactement le même x.
         * Caler l'écart n'aurait aligné que les gestes — chaque bouton
         * resterait décalé de là où il était parti. */
        gSelected->x = hcv_cale(gObjStartX + dx);
        gSelected->y = hcv_cale(gObjStartY + dy);
        [self setNeedsDisplay:YES];
        return;
    }

    if (!gDragging) return;
    NSPoint currentP = shiftDown ? constrain_to_axis(gDragStart, p) : p;
    CGFloat x = MIN(gDragStart.x, currentP.x);
    CGFloat y = MIN(gDragStart.y, currentP.y);
    CGFloat w = fabs(currentP.x - gDragStart.x);
    CGFloat h = fabs(currentP.y - gDragStart.y);
    /* Un objet NAÎT sur la grille, sans quoi il faudrait le recaler juste
     * après l'avoir tiré — et l'aperçu montrerait autre chose que ce qu'on
     * obtiendrait. */
    gDragRect = NSMakeRect((CGFloat)hcv_cale((int)lround(x)),
                           (CGFloat)hcv_cale((int)lround(y)),
                           (CGFloat)hcv_cale((int)lround(w)),
                           (CGFloat)hcv_cale((int)lround(h)));
    [self setNeedsDisplay:YES];
}

- (void)mouseUp:(NSEvent *)event {
    if (gFatGlisse) { gFatGlisse = NO; return; }

    if (gPopupTarget && !gPopupFlashTimer) {
        NSPoint pp = [self convertPoint:[event locationInWindow] fromView:nil];
        NSInteger row = popup_row_at_point(pp);
        if (row >= 0 && popup_row_is_enabled(row)) {
            flash_popup_selection(self, row);
        } else {
            if ([NSDate timeIntervalSinceReferenceDate] - gPopupOpenedAt > 0.25) {
                close_popup_menu();
                [self setNeedsDisplay:YES];
            }
        }
        return;
    }

    if (gScrollField) { gScrollField = NULL; return; }
    if (gFloating) {
        gFloatDragging = NO;
        gFloatPoignee = 0;
        return;
    }
    if (gPolySommetTire >= 0) {
        gPolySommetTire = -1;          /* il reste CHOISI, pour Delete */
        [self setNeedsDisplay:YES];
        return;
    }
    if (gResizeHandle) {
        gResizeHandle = 0;
        [self setNeedsDisplay:YES];
        return;
    }
    if (gTool == TOOL_PENCIL || gTool == TOOL_ERASER ||
        gTool == TOOL_BRUSH  || gTool == TOOL_SPRAY) {
        gPenDrawing = NO;
        gLockedAxis = AXIS_NONE;
        [self stopSprayTimer];
        return;
    }
    if (gTool == TOOL_SELRECT) {
        gSelRectDrawing = NO;
        gSelRectActive = (fabs(gSelEnd.x-gSelStart.x) > 3 && fabs(gSelEnd.y-gSelStart.y) > 3);
        if (gSelRectActive) [self startAntsTimer];
        [self setNeedsDisplay:YES];
        return;
    }
    if (gTool == TOOL_LASSO) {
        gLassoDrawing = NO;
        gLassoActive = (gLassoCount >= 3);
        if (gLassoActive) [self startAntsTimer];
        [self setNeedsDisplay:YES];
        return;
    }

    /* Gravure des formes géométriques */
    if (gShapeDrawing) {
        gShapeDrawing = NO;
        BOOL centre = hcv_centre_actif([event modifierFlags]);

        Object *card = hc_current_card();
        Object *layer = gEditBackground ? card->bg : card;
        if (!layer) layer = card;
        NSBitmapImageRep *rep = paint_bitmap(layer, (int)[self bounds].size.width, (int)[self bounds].size.height);
        hcv_peinture_touchee();   /* voir hcv_peinture_touchee */

        /* Avec Draw Multiple, la dernière copie de la traînée est peut-être
         * déjà celle-ci : la regraver par-dessus ne change aucun pixel. */
        hcv_grave_forme(rep, gShapeStart, gShapeEnd, centre);

        [self setNeedsDisplay:YES];
        return;
    }

    if (gTool == TOOL_FREEFORM) {
        gFreeDrawing = NO;
        if (gFreeCount >= 2) {
            Object *card = hc_current_card();
            Object *layer = gEditBackground ? card->bg : card;
            if (!layer) layer = card;
            NSBitmapImageRep *rep = paint_bitmap(layer, (int)[self bounds].size.width, (int)[self bounds].size.height);
            hcv_peinture_touchee();   /* voir hcv_peinture_touchee */
            /* Avec Filled, fermée et remplie d'office, comme HyperCard.
             * Sans, OUVERTE, et gardée pour le double-clic qui la ferme
             * au trait (mouseDown:, plus haut). */
            if (gShapeFilled && gFreeCount >= 3) {
                fill_freeform(rep, gFreePts, gFreeCount);
                paint_freeform(rep, gFreePts, gFreeCount, gLineWidth, 1);
                gCourbeCount = 0;
            } else {
                paint_freeform(rep, gFreePts, gFreeCount, gLineWidth, 0);
                gCourbeCount = gFreeCount;
                memcpy(gCourbePts, gFreePts, sizeof(NSPoint) * (size_t)gFreeCount);
            }
        }
        gFreeCount = 0;
        [self setNeedsDisplay:YES];
        return;
    }
    if (gTool == TOOL_BROWSE) {
        if (gPressed) {
            NSPoint p = [self convertPoint:[event locationInWindow] fromView:nil];
            Object *hit = part_at(hc_current_card(), p);

            /* TOUT CE QUI TOUCHE gDoc SE FAIT AVANT L'ENVOI.
             *
             * hc_send exécute du script, et le script peut tout changer sous
             * nos pieds : supprimer le bouton (« on mouseUp / delete me / end
             * mouseUp », l'idiome du bouton qui s'efface quand on s'en sert),
             * changer de carte, fermer la pile — donc congédier le document
             * dont gDoc est l'état. Lire ou écrire gDoc ensuite, c'est parier
             * sur ce qui aura survécu.
             *
             * On prend donc l'objet pressé et on remet l'ardoise à zéro
             * AVANT, puis on ne travaille plus que sur la variable locale.
             * Comme aucun rappel ne peut mettre une variable locale à NULL,
             * c'est hc_object_is_live qui dit si l'objet est encore là. */
            Object *presse = gPressed;
            Object *carteCliquee = gPressedCard;
            gPressed = NULL;
            gPressedCard = NULL;

            /* Pour la carte elle-même, part_at rend NULL : on compare
             * donc à la carte courante plutôt qu'au résultat du test. */
            /* Un slider lâché loin de lui a quand même été réglé : son
             * mouseUp part, après le dernier point. */
            BOOL tirette = hc_est_slider(presse);
            if (tirette && !hc_is_running()) {
                hc_slider_geste(presse, (int)p.x, (int)p.y, 0);
                if (!hc_object_is_live(presse)) {
                    [self setNeedsDisplay:YES];
                    return;
                }
            }
            if (hit == presse || tirette || (!hit && presse == hc_current_card()))
                hc_send(presse, "mouseUp");

            /* LA FIN DU CLIC S'APPLIQUE À LA CARTE DU CLIC.
             *
             * Elle lisait ici hc_current_card(), APRÈS le gestionnaire. Un
             * « go next card » dans mouseUp suffisait à éteindre le bouton sur
             * la carte d'arrivée ; avec un bouton de fond à sharedHilite faux
             * et un saut vers une autre pile, on inscrivait dans une carte de B
             * l'identifiant d'un bouton de A.
             *
             * La règle elle-même est descendue dans le noyau : c'est du modèle,
             * pas de l'affichage, et elle y devient vérifiable sans AppKit.
             * hc_fin_de_clic vérifie lui-même que les deux objets vivent. */
            hc_fin_de_clic(presse, carteCliquee);

            [self setNeedsDisplay:YES];
        }
        if (gMoving) {
            gMoving = NO;
            [self setNeedsDisplay:YES];
            return;
        }
        return;
    }

    if (!gDragging) return;
    gDragging = NO;
    if (gDragRect.size.width < 8 || gDragRect.size.height < 8) {
        [self setNeedsDisplay:YES];
        return;
    }
    /* Il reçoit newButton (ou newField), comme au menu et au collage :
     * NON MESURÉ DANS HYPERCARD pour le tracé à la souris. */
    Object *o = hcv_part_neuve(gTool == TOOL_BUTTON ? OBJ_BUTTON : OBJ_FIELD);
    if (!o) return;
    o->x = (int)gDragRect.origin.x;
    o->y = (int)gDragRect.origin.y;
    o->w = (int)gDragRect.size.width;
    o->h = (int)gDragRect.size.height;
    gSelected = o;
    [self setNeedsDisplay:YES];
    hc_send(o, o->type == OBJ_BUTTON ? "newButton" : "newField");
}

- (void)findInStack:(id)sender {
    if (hcv_menu_trappe("Find…")) return;   /* la pile détourne l'article */
    if (!gMsgBox) return;

    NSString *amorce = @"find \"\"";
    [gMsgBox setStringValue:amorce];
    [[self window] makeFirstResponder:gMsgBox];

    NSText *ed = [[self window] fieldEditor:YES forObject:gMsgBox];
    if (ed) {
        NSUInteger pos = [amorce length] - 1;
        [ed setSelectedRange:NSMakeRange(pos, 0)];
    }
}

- (void)dropFloating {
    if (!gFloating || !gClipboard) { gFloating = NO; return; }
    Object *card = hc_current_card();
    if (!card) { gFloating = NO; return; }
    Object *layer = gEditBackground ? card->bg : card;
    if (!layer) layer = card;
    NSBitmapImageRep *rep = paint_bitmap(layer, (int)[self bounds].size.width,
                                                (int)[self bounds].size.height);
    hcv_peinture_touchee();   /* voir hcv_peinture_touchee */
    stamp_clipboard(rep, gFloatPos);

    /* La sélection suit la zone déposée.
     *
     * Sans cela, gSelStart/gSelEnd et gLassoPts gardent leur position
     * d'origine : le tracé pointillé réapparaissait là d'où le dessin venait,
     * alors qu'il est maintenant ailleurs. La reprendre au même endroit
     * permet aussi de la redéplacer aussitôt, comme dans HyperCard. */
    if (gTool == TOOL_SELRECT) {
        gSelStart = gFloatPos;
        gSelEnd   = NSMakePoint(gFloatPos.x + gClipW, gFloatPos.y + gClipH);
        gSelRectActive = YES;
    } else if (gTool == TOOL_LASSO && gClipPtsCount >= 3) {
        for (int i = 0; i < gClipPtsCount && i < 4096; i++)
            gLassoPts[i] = NSMakePoint(gFloatPos.x + gClipPts[i].x,
                                       gFloatPos.y + gClipPts[i].y);
        gLassoCount = gClipPtsCount;
        gLassoActive = YES;
    }

    gFloating = NO;
    gFloatDragging = NO;
    gFloatPoignee = 0;
    gFloatOrig = nil;          /* l'image posée n'est plus à étirer */
    gFloatEtiree = nil;
    [self setNeedsDisplay:YES];
}

static NSTimer *gIdleTimer = nil;
static BOOL     gInIdle = NO;

- (void)startIdleTimer {
    if (gIdleTimer) return;
    gIdleTimer = [NSTimer scheduledTimerWithTimeInterval:1.0/10.0
                                                  target:self
                                                selector:@selector(idleTick:)
                                                userInfo:nil
                                                 repeats:YES];
}

- (void)stopIdleTimer {
    if (gIdleTimer) { [gIdleTimer invalidate]; gIdleTimer = nil; }
}

/* ═══ mouseEnter, mouseLeave, mouseWithin ═══════════════════════════════
 *
 * Le survol. Les boutons qui s'allument au passage du curseur sont partout
 * dans les piles des années 90, et HC n'envoyait aucun de ces trois messages.
 *
 * Traité au TEMPS MORT, avec « idle », et non sur les événements de
 * déplacement de souris. C'est l'architecture d'HyperCard, et elle nous
 * arrange doublement : rien à faire suivre à la fenêtre — pas de
 * setAcceptsMouseMovedEvents:, pas de mouseMoved: —, et surtout mouseWithin
 * est borné à dix envois par seconde au lieu d'un par pixel parcouru. Sur une
 * carte à cent boutons, la différence est exactement celle qu'on a passé la
 * journée à corriger ailleurs.
 *
 * Le prix : une transition est vue au dixième de seconde près. Pour un bouton
 * qui s'allume, personne ne le remarque.
 *
 * Trois gardes, chacun contre un vrai danger :
 *
 *   - seulement à l'outil doigt. Aux outils Bouton ou Champ, survoler un
 *     objet ne doit pas faire tourner son script : on l'AUTEURE, on ne s'en
 *     sert pas.
 *
 *   - rien pendant qu'on tient le bouton de la souris. Un glissement n'est
 *     pas un survol, et le script n'a pas à s'exécuter au milieu.
 *
 *   - à un changement de carte, on oublie l'objet survolé SANS lui envoyer
 *     mouseLeave. Il appartenait à l'ancienne carte et a pu être libéré :
 *     lui parler serait lire de la mémoire rendue. On compare les pointeurs
 *     de carte, on ne les déréférence jamais. */
static Object *gSurvole      = NULL;   /* l'objet sous le curseur          */
static Object *gSurvoleCarte = NULL;   /* et la carte où on l'a vu         */

/* ═══ UN OBJET MEURT ════════════════════════════════════════════════════
 *
 * L'interface garde des pointeurs sur des objets du noyau : l'objet survolé,
 * le sélectionné, le champ en cours d'édition, la cible d'un panneau, le
 * calque dont on tient l'instantané de Revert. Rien ne les prévenait qu'un
 * objet venait d'être libéré.
 *
 * « delete me » dans le gestionnaire d'un bouton laissait donc gSurvole sur
 * de la mémoire rendue, et le premier mouvement de souris ensuite envoyait
 * « mouseLeave » à un script qui n'existait plus : plantage dans
 * find_handler_k, en train de lire le script d'un objet mort. Le commentaire
 * juste au-dessus prévoyait déjà ce danger pour le CHANGEMENT DE CARTE — on
 * oublie l'objet survolé sans lui parler — mais pas pour sa suppression.
 *
 * Le noyau prévient maintenant, depuis hc_free, le seul endroit où un objet
 * meurt. Ici on oublie, sans jamais déréférencer : le pointeur ne sert qu'à
 * être comparé.
 *
 * La liste des emplacements est écrite UNE fois, ici. Tout Object * ajouté à
 * HCDoc doit y être ajouté aussi — c'est le prix d'un cache indexé par
 * adresse, et il vaut mieux le payer en un seul endroit qu'éparpillé. */
static void hcv_oublie_dans(HCDoc *d, Object *mort)
{
    if (!d) return;
    Object **emplacements[] = {
        &d->selected,
        &d->editingField, &d->pressed, &d->pressedCard,
        &d->popupTarget,
        &d->scrollField,  &d->clickField, &d->paintUndoLayer, &d->keepLayer,
        &d->card,
    };
    for (size_t i = 0; i < sizeof emplacements / sizeof *emplacements; i++)
        if (*emplacements[i] == mort) *emplacements[i] = NULL;
}

static void hcv_editions_oublient(Object *mort);

static void cocoa_object_gone(Object *mort)
{
    if (!mort) return;

    /* Un player qui meurt emporte sa vue et son film. */
    hcv_lecteur_oublie(mort);
    if (mort == gOndePile) hcv_onde_tais(YES);

    /* Chaque fenêtre de script tient l'adresse de son objet. */
    hcv_editions_oublient(mort);

    /* L'éditeur de polygone tient l'adresse du bouton qu'il édite. */
    if (mort == gPolyEdite) {
        gPolyEdite = NULL;
        gPolySommetTire = gPolySommetChoisi = -1;
    }

    /* gSelected N'EST PLUS ICI, ET C'ÉTAIT LE PIÈGE DU DÉMÉNAGEMENT.
     *
     * Tant qu'il était global, l'effacer d'une ligne suffisait. Devenu un
     * champ de HCDoc, la même ligne n'aurait nettoyé QUE le document actif —
     * un objet peut mourir dans une pile qui n'est pas celle du dessus, et
     * la fenêtre d'à côté aurait gardé l'adresse d'un objet libéré. Il est
     * donc passé dans la liste de hcv_oublie_dans, qui est appelée pour
     * chaque document ; c'est exactement ce que le commentaire de cette
     * liste réclame de tout Object * ajouté à HCDoc. */
    if (gFontTarget   == mort) gFontTarget   = NULL;
    if (gSurvole      == mort) gSurvole      = NULL;
    if (gSurvoleCarte == mort) gSurvoleCarte = NULL;

    /* Les panneaux d'info retiennent leur cible, et ils ne sont pas modaux. */
    hcdlg_objet_disparu(mort);

    /* Le document sans fenêtre, puis chacun de ceux qui en ont une : un objet
     * peut mourir dans une pile qui n'est pas celle du dessus. */
    hcv_oublie_dans(&gDoc0, mort);
    for (HCDocument *doc in [HCDocument allDocuments]) {
        HCView *v = doc.view;
        if (v) hcv_oublie_dans((HCDoc *)[v docState], mort);
    }
}

static void hcv_survol(HCView *v, Object *carte)
{
    if (gTool != TOOL_BROWSE || gDragging || gPenDrawing || gFloatDragging) {
        gSurvole = NULL;
        gSurvoleCarte = carte;
        return;
    }

    if (carte != gSurvoleCarte) {          /* on a changé de carte */
        gSurvole = NULL;
        gSurvoleCarte = carte;
    }

    NSWindow *w = [v window];
    Object *sous = NULL;
    if (w && [w isKeyWindow]) {
        NSPoint p = [v convertPoint:[w mouseLocationOutsideOfEventStream]
                           fromView:nil];
        if (NSPointInRect(p, hcv_visible(v))) sous = part_at(carte, p);
    }

    if (sous == gSurvole) {
        if (sous) hc_send(sous, "mouseWithin");
        return;
    }

    Object *ancien = gSurvole;
    gSurvole = sous;

    /* Un gestionnaire peut changer de carte sous nos pieds : on ne parle au
     * suivant que si l'on est toujours là où l'on croit être. */
    if (ancien) hc_send(ancien, "mouseLeave");
    /* On relit gSurvole plutôt que de réemployer `sous` : mouseLeave est du
     * script, il a pu supprimer l'objet qu'on s'apprêtait à saluer. Le noyau
     * remet alors gSurvole à NULL ; une variable locale, elle, ne l'apprend
     * jamais. La carte est vérifiée pour la même raison, depuis toujours. */
    if (gSurvole && hc_current_card() == carte) hc_send(gSurvole, "mouseEnter");
}

- (void)idleTick:(NSTimer *)t {
    (void)t;
    if (gInIdle || hc_is_running()) return;
    gUndoDuScript = NO;      /* le script a fini : le prochain trait reprend sa copie */

    HCView *v = gView;
    if (!v) return;
    Object *card = [v documentCard];
    if (!card) return;

    /* LE CURSEUR D'UN SCRIPT NE DURE QUE JUSQU'AU REPOS.
     *
     * C'est la règle d'HyperCard, et sans elle « set cursor to watch » laisse
     * une montre à l'écran POUR TOUJOURS : le script qui l'a posée n'a aucune
     * raison de la retirer, puisqu'il annonçait seulement « attends-moi ».
     * Une application figée sur une montre alors qu'elle ne fait plus rien,
     * c'est pire que pas de montre du tout.
     *
     * Le moment est le bon : ce minuteur ne tourne pas tant qu'un gestionnaire
     * s'exécute (hc_is_running, juste au-dessus). La montre reste donc affichée
     * pendant toute la boucle, et s'en va quand le travail est fini — ce qui
     * est exactement ce qu'elle voulait dire. */
    if (gCursorScripte) {
        gCursorScripte    = NO;
        gCursorScripteObj = nil;
        if (gCursorHidden) { [NSCursor unhide]; gCursorHidden = NO; }
        gCursorNom = [NSString stringWithUTF8String:hcv_curseur_nom_outil((int)gTool)];
        hcv_curseur_maj();
    }

    gInIdle = YES;
    hcv_survol(v, card);
    /* `card` est une variable locale, comme le `hit` du clic : un mouseLeave
     * ou un mouseWithin qui supprime la carte la libère au retour de son
     * envoi, et object_gone ne peut pas la mettre à NULL. Si elle n'existe
     * plus, ou n'est plus la carte courante, idle attend le tick suivant. */
    if (hc_object_is_live(card) && card == [v documentCard])
        hc_send(card, "idle");

    /* Et rafraîchir si l'un de ces gestionnaires a changé quelque chose.
     * Personne ne le faisait : un « on idle » qui bougeait un objet, ou un
     * mouseEnter qui allume un bouton, restaient invisibles jusqu'au prochain
     * redessin venu d'ailleurs. Le drapeau du noyau évite de tout repeindre
     * dix fois par seconde pour rien. */
    if (hc_take_visual_dirty()) [v setNeedsDisplay:YES];

    gInIdle = NO;
}

- (void)installMessageBox {
    gView = self;

    [self startIdleTimer];

    CGFloat w = 480, h = 30;
    gMsgPanel = [[NSPanel alloc]
        initWithContentRect:NSMakeRect(120, 120, w, h)
                  styleMask:(NSWindowStyleMaskTitled | NSWindowStyleMaskUtilityWindow |
                             NSWindowStyleMaskClosable |
                             NSWindowStyleMaskNonactivatingPanel)
                    backing:NSBackingStoreBuffered defer:NO];
    [gMsgPanel setTitle:@"Message"];
    [gMsgPanel setFloatingPanel:YES];
    [gMsgPanel setBecomesKeyOnlyIfNeeded:YES];
    [gMsgPanel setHidesOnDeactivate:YES];
    [gMsgPanel setReleasedWhenClosed:NO];

    gMsgBox = [[NSTextField alloc] initWithFrame:NSMakeRect(4, 3, w - 8, 24)];
    [gMsgBox setEditable:YES];
    [gMsgBox setSelectable:YES];
    [gMsgBox setBezeled:YES];
    [gMsgBox setDrawsBackground:YES];
    /* Fond et texte imposés ENSEMBLE.
     *
     * Le fond était figé à un blanc cassé, mais la couleur du texte restait
     * celle du système : en mode sombre elle passait au blanc, et la boîte
     * message devenait blanc sur blanc.
     *
     * La boîte message de HyperCard était noire sur blanc, et l'est restée
     * ici : c'est une fenêtre de PILE, pas un élément de l'interface de
     * macOS, et elle doit s'accorder à la carte qu'elle commande — laquelle
     * est blanche dans les deux modes. Imposer les deux couleurs plutôt que
     * suivre l'apparence est donc voulu. */
    [gMsgBox setBackgroundColor:[NSColor colorWithWhite:0.96 alpha:1.0]];
    [gMsgBox setTextColor:[NSColor blackColor]];
    [gMsgBox setAutoresizingMask:NSViewWidthSizable];
    [gMsgBox setStringValue:@""];
    [gMsgBox setTarget:self];
    [gMsgBox setAction:@selector(messageBoxEntered:)];
    /* LE NOYAU TIENT LE CONTENU DE LA BOÎTE, la fenêtre ne fait que le
     * montrer. « put msg » lit hc_message_lu(), et il faut donc que les deux
     * ne divergent jamais — sinon un script relirait ce qu'il a écrit
     * lui-même au lieu de ce qu'on voit à l'écran.
     *
     * Trois chemins écrivent dans cette fenêtre : le script (par HC_MSG, déjà
     * synchrone puisque le noyau est la source), la FRAPPE de l'utilisateur,
     * et la commande « type ». Les deux derniers doivent prévenir le noyau ;
     * c'est à quoi servent le délégué ci-dessous et hc_message_ecrit. */
    [gMsgBox setDelegate:(id)self];
    [gMsgBox setStringValue:hcv_texte(hc_message_lu())];
    [[gMsgPanel contentView] addSubview:gMsgBox];
    [gMsgPanel makeKeyAndOrderFront:nil];

    static HcHost host;
    host.line          = cocoa_line;
    host.erreur        = cocoa_erreur;
    host.field_changed = cocoa_field_changed;
    host.selection_changed = cocoa_selection_changed;
    host.ask           = cocoa_ask;
    host.answer_file   = cocoa_answer_file;
    host.ask_file      = cocoa_ask_file;
    host.save_stack    = cocoa_save_stack;
    host.open_stack    = cocoa_open_stack;
    host.load_stack    = cocoa_load_stack;
    hc_colors_init();
    host.print_cards   = cocoa_print_cards;
    host.stack_changed = cocoa_stack_changed;
    host.answer        = cocoa_answer;
    host.global_get    = cocoa_global_get;
    host.popup_menu    = cocoa_popup_menu;
    host.fenetre       = cocoa_fenetre;
    host.xw_ouvre      = cocoa_xw_ouvre;
    host.xw_ferme      = cocoa_xw_ferme;
    host.xw_image      = cocoa_xw_image;
    host.xw_fenetre    = cocoa_xw_fenetre;
    host.pal_montre    = cocoa_pal_montre;
    host.pal_redessine = cocoa_pal_redessine;
    host.pal_ferme     = cocoa_pal_ferme;
    host.peinture      = cocoa_peinture;
    host.bulles        = cocoa_bulles;
    host.bulle         = cocoa_bulle;
    host.contour       = cocoa_contour;
    host.raccourci_menu = cocoa_raccourci_menu;
    hcv_touches_installe();
    hcv_regard_installe();
    host.global_set    = cocoa_global_set;
    host.play_sound    = cocoa_play;
    host.stop_sound    = cocoa_stop_sound;
    host.play_notes    = cocoa_play_notes;
    host.play_wave     = cocoa_play_wave;
    host.player        = cocoa_player;
    host.flash_screen  = cocoa_flash_screen;
    host.beep          = cocoa_beep;
    host.choose_tool   = cocoa_choose_tool;
    host.drag          = cocoa_drag;
    host.click_at      = cocoa_click_at;
    host.click_twice_at = cocoa_click_twice_at;
    host.edite_script  = cocoa_edite_script;
    host.parle         = cocoa_parle;
    host.debug_pause   = cocoa_debug_pause;
    host.message_vu    = cocoa_message_vu;
    host.debug_trace   = cocoa_debug_trace;
    host.type_text     = cocoa_type_text;
    host.visual_effect = cocoa_visual_effect;
    host.idle          = cocoa_idle;
    host.do_menu       = cocoa_do_menu;
    host.style_menu    = cocoa_style_menu;
    host.menus_changed = cocoa_menus_changed;
    host.object_gone   = cocoa_object_gone;
    hc_set_host(&host);

    /* Mettre la barre d'accord avec le modèle, une fois pour toutes.
     *
     * Une pile peut avoir été ouverte AVANT que l'hôte soit installé — un
     * double-clic sur un fichier au lancement appelle application:openFile:
     * sans garantie d'ordre. Son openStack aurait alors créé ses menus dans
     * le noyau, et menus_changed, encore nul, n'aurait prévenu personne : le
     * modèle serait juste, l'écran vide. Une ligne l'évite. */
    cocoa_menus_changed();
}

/* L'UTILISATEUR TAPE : le noyau doit le savoir tout de suite.
 *
 * Sans cela « put msg » rendait la dernière valeur qu'un SCRIPT y avait
 * mise, en ignorant ce qui est à l'écran. Le délégué est appelé à chaque
 * frappe, ce qui est exactement la granularité voulue : un script lancé
 * depuis un bouton pendant qu'on tape doit voir le texte en cours. */
- (void)controlTextDidChange:(NSNotification *)note {
    if ([note object] == gMsgBox)
        hc_message_ecrit([[gMsgBox stringValue] UTF8String]);
}

- (void)messageBoxEntered:(id)sender {
    NSString *cmd = [gMsgBox stringValue];
    if ([cmd length] == 0) return;
    /* La ligne qu'on valide EST le contenu de la boîte : un script lancé
     * d'ici peut la relire, et c'est une tournure courante. */
    hc_message_ecrit([cmd UTF8String]);
    hc_do([cmd UTF8String]);

    [gView applyStackSize];
    [gView updateWindowTitle];
    [gView setNeedsDisplay:YES];
    [gMsgBox selectText:nil];
}

static NSTimer *gSprayTimer = nil;
static NSView       *gSprayPreview = nil;
static NSTextField  *gSprayRadiusLabel = nil;
static NSTextField  *gSprayDensityLabel = nil;

- (void)startSprayTimer {
    [self stopSprayTimer];
    gSprayTimer = [NSTimer scheduledTimerWithTimeInterval:1.0/24.0
                                                   target:self
                                                 selector:@selector(sprayTick:)
                                                 userInfo:nil
                                                  repeats:YES];
}

- (void)stopSprayTimer {
    if (gSprayTimer) { [gSprayTimer invalidate]; gSprayTimer = nil; }
}

- (void)sprayTick:(NSTimer *)t {
    if (!gPenDrawing || gTool != TOOL_SPRAY) { [self stopSprayTimer]; return; }
    Object *card = hc_current_card();
    if (!card) { [self stopSprayTimer]; return; }
    Object *layer = gEditBackground ? card->bg : card;
    if (!layer) layer = card;
    NSBitmapImageRep *rep = paint_bitmap(layer, (int)[self bounds].size.width,
                                                (int)[self bounds].size.height);
    hcv_peinture_touchee();   /* voir hcv_peinture_touchee */
    spray_stamp(rep, (int)lround(gPenLast.x), (int)lround(gPenLast.y),
                gSprayRadius, gSprayDensity);
    [self setNeedsDisplay:YES];
}

- (void)showSprayPalette {
    NSAlert *a = [[NSAlert alloc] init];
    [a setMessageText:@"Spray"];
    [a setInformativeText:@"Size of the cloud, and number of dots per pass."];
    [a addButtonWithTitle:@"OK"];
    [a addButtonWithTitle:@"Cancel"];

    NSView *c = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 280, 142)];

    SprayPreview *prev = [[SprayPreview alloc] initWithFrame:NSMakeRect(0, 72, 280, 62)];
    [c addSubview:prev];
    gSprayPreview = prev;

    NSTextField *rl = [[NSTextField alloc] initWithFrame:NSMakeRect(0, 42, 62, 18)];
    [rl setStringValue:@"Radius"];
    [rl setBezeled:NO]; [rl setDrawsBackground:NO]; [rl setEditable:NO];
    [c addSubview:rl];

    NSSlider *rs = [[NSSlider alloc] initWithFrame:NSMakeRect(62, 40, 176, 20)];
    [rs setMinValue:1]; [rs setMaxValue:32];
    [rs setNumberOfTickMarks:32];
    [rs setAllowsTickMarkValuesOnly:YES];
    [rs setIntValue:gSprayRadius];
    [rs setContinuous:YES];
    [rs setTarget:self]; [rs setAction:@selector(sprayRadiusChanged:)];
    [c addSubview:rs];

    gSprayRadiusLabel = [[NSTextField alloc] initWithFrame:NSMakeRect(244, 42, 36, 18)];
    [gSprayRadiusLabel setBezeled:NO]; [gSprayRadiusLabel setDrawsBackground:NO];
    [gSprayRadiusLabel setEditable:NO];
    [gSprayRadiusLabel setAlignment:NSTextAlignmentRight];
    [c addSubview:gSprayRadiusLabel];

    NSTextField *dl = [[NSTextField alloc] initWithFrame:NSMakeRect(0, 10, 62, 18)];
    [dl setStringValue:@"Density"];
    [dl setBezeled:NO]; [dl setDrawsBackground:NO]; [dl setEditable:NO];
    [c addSubview:dl];

    NSSlider *ds = [[NSSlider alloc] initWithFrame:NSMakeRect(62, 8, 176, 20)];
    [ds setMinValue:1]; [ds setMaxValue:120];
    [ds setIntValue:gSprayDensity];
    [ds setContinuous:YES];
    [ds setTarget:self]; [ds setAction:@selector(sprayDensityChanged:)];
    [c addSubview:ds];

    gSprayDensityLabel = [[NSTextField alloc] initWithFrame:NSMakeRect(244, 10, 36, 18)];
    [gSprayDensityLabel setBezeled:NO]; [gSprayDensityLabel setDrawsBackground:NO];
    [gSprayDensityLabel setEditable:NO];
    [gSprayDensityLabel setAlignment:NSTextAlignmentRight];
    [c addSubview:gSprayDensityLabel];

    [a setAccessoryView:c];
    [self updateSprayLabels];

    int oldR = gSprayRadius, oldD = gSprayDensity;

    if ([a runModal] != NSAlertFirstButtonReturn) {
        gSprayRadius  = oldR;
        gSprayDensity = oldD;
    }

    gSprayPreview       = nil;
    gSprayRadiusLabel   = nil;
    gSprayDensityLabel  = nil;
}

- (void)updateSprayLabels {
    [gSprayRadiusLabel  setStringValue:[NSString stringWithFormat:@"%d", gSprayRadius]];
    [gSprayDensityLabel setStringValue:[NSString stringWithFormat:@"%d", gSprayDensity]];
    [gSprayPreview setNeedsDisplay:YES];
}

- (void)sprayRadiusChanged:(id)sender {
    gSprayRadius = [sender intValue];
    [self updateSprayLabels];
}

- (void)sprayDensityChanged:(id)sender {
    gSprayDensity = [sender intValue];
    [self updateSprayLabels];
}

- (void)installToolPalette {
    int cols = 4, rows = (NUM_TOOLCELLS + cols - 1) / cols;
    CGFloat cell = 38, gap = 3, margin = 6;
    CGFloat w = margin*2 + cols*cell + (cols-1)*gap;
    CGFloat h = margin*2 + rows*cell + (rows-1)*gap;

    gToolPanel = [[NSPanel alloc]
        initWithContentRect:NSMakeRect(560, 350, w, h)
                  styleMask:(NSWindowStyleMaskTitled | NSWindowStyleMaskUtilityWindow |
                             NSWindowStyleMaskClosable |
                             NSWindowStyleMaskNonactivatingPanel)
                    backing:NSBackingStoreBuffered defer:NO];
    [gToolPanel setTitle:@"Tools"];
    [gToolPanel setFloatingPanel:YES];
    [gToolPanel setBecomesKeyOnlyIfNeeded:YES];
    [gToolPanel setHidesOnDeactivate:YES];
    [gToolPanel setReleasedWhenClosed:NO];

    ToolPalette *grid = [[ToolPalette alloc] initWithFrame:NSMakeRect(0, 0, w, h)];
    [gToolPanel setContentView:grid];
    [gToolPanel makeKeyAndOrderFront:nil];
}

- (void)showToolPalette {
    if (!gToolPanel) [self installToolPalette];
    else [gToolPanel makeKeyAndOrderFront:nil];
}

/* L'antialiasing des tracés de peinture : voir gAntialias (HCglobals.h). Ne
 * change que ce qu'on peindra ensuite ; le dessin déjà posé reste tel quel. */
- (void)toggleAntialias:(id)sender {
    (void)sender;
    gAntialias = !gAntialias;
}

/* Smooth Polygon : voir gPolySouple (HCglobals.h). Une ligne commencée change
 * d'allure aussitôt, dans l'aperçu comme à la gravure. */
- (void)togglePolySouple:(id)sender {
    (void)sender;
    gPolySouple = !gPolySouple;
    [self setNeedsDisplay:YES];
}

- (void)togglePalette:(id)sender {
    NSInteger tag = [sender tag];
    NSPanel *p = nil;
    switch (tag) {
        case 1: if (!gToolPanel)    { [self installToolPalette];    return; } p = gToolPanel;    break;
        case 2: if (!gPatternPanel) { [self installPatternPalette]; return; } p = gPatternPanel; break;
        case 3: if (!gWidthPanel)   { [self installWidthPalette];   return; } p = gWidthPanel;   break;
        case 4: if (!gBrushPanel)   { [self installBrushPalette];   return; } p = gBrushPanel;   break;
        case 5: if (!gMsgPanel)     { [self installMessageBox];     return; } p = gMsgPanel;     break;
        case 6: hcv_mw_montre(!(gMWPanel && [gMWPanel isVisible])); return;
        case 7: hcv_scroll_cree(); hcv_scroll_maj(); p = gScrollPanel;                          break;
        default: return;
    }
    if ([p isVisible]) [p orderOut:nil];
    else {
        /* La boîte a pu continuer de vivre pendant que sa fenêtre était
         * fermée : un script qui y écrit ne l'ouvre pas forcément. On la
         * remet d'accord avec le noyau avant de la montrer. */
        if (p == gMsgPanel && gMsgBox)
            [gMsgBox setStringValue:
                hcv_texte(hc_message_lu())];
        [p makeKeyAndOrderFront:nil];
    }
}

- (BOOL)paletteVisibleForTag:(NSInteger)tag {
    switch (tag) {
        case 1: return gToolPanel    && [gToolPanel isVisible];
        case 2: return gPatternPanel && [gPatternPanel isVisible];
        case 3: return gWidthPanel   && [gWidthPanel isVisible];
        case 4: return gBrushPanel   && [gBrushPanel isVisible];
        case 5: return gMsgPanel     && [gMsgPanel isVisible];
        case 6: return gMWPanel      && [gMWPanel isVisible];
        case 7: return gScrollPanel  && [gScrollPanel isVisible];
    }
    return NO;
}

- (void)toggleFilled:(id)sender {
    gShapeFilled = !gShapeFilled;
     
}

- (void)toolChosen:(id)sender {
    [self dropFloating];
    
    HCTool newTool = (HCTool)[sender tag];
    
    if (gEditingField) {
        [self endFieldEdit];
    }
    
    [[self window] makeFirstResponder:self];
    
    gTool = newTool;
    gSelected = NULL;
    [self setNeedsDisplay:YES];
}

- (void)editScriptOf:(Object *)obj {
    [self editScriptOf:obj atLine:0];
}

/* OUVRIR LE SCRIPT SUR LA LIGNE FAUTIVE.
 *
 * Signalé à l'usage : « le bouton script n'envoie pas sur la ligne fautive ».
 * L'éditeur s'ouvrait en haut d'un script qui peut en compter trois cents, et
 * l'on relisait tout pour retrouver ce que le noyau savait déjà — il l'écrit
 * même dans le message, « ligne 3 de button "B".casse », mais dans du TEXTE,
 * d'où l'interface ne pouvait pas le reprendre sans l'analyser. Il arrive
 * maintenant comme un nombre, par le rappel « erreur ».
 *
 * selectLine:inTextView: existait déjà et servait au bouton « Vérifier » : le
 * mécanisme était là, c'est le dialogue d'erreur qui ne s'en servait pas.
 *
 * La sélection se pose APRÈS makeKeyAndOrderFront : sur une fenêtre pas encore
 * affichée, scrollRangeToVisible n'a pas de géométrie à défiler et ne fait
 * rien. */
- (void)editScriptOf:(Object *)obj atLine:(int)ligne {
    NSPanel *panel = [[NSPanel alloc]
        initWithContentRect:NSMakeRect(300, 200, 480, 340)
                  styleMask:(NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskResizable)
                    backing:NSBackingStoreBuffered
                      defer:NO];
    /* Assez grand pour le nom entier : coupé au milieu d'un caractère,
     * hcv_texte le relirait en Latin-1. Et %@, pas %s, qui lit en MacRoman
     * (revue du 24 octobre). */
    char d[1100]; hc_describe(obj, d, sizeof d);
    [panel setTitle:[@"Script of " stringByAppendingString:hcv_texte(d)]];
    /* 258 de haut et non plus 286 : les menus « Handlers » et « Functions »
     * prennent la bande du haut, comme dans HyperCard 2.4. */
    NSScrollView *scroll = [[NSScrollView alloc] initWithFrame:NSMakeRect(10, 44, 460, 258)];
    [scroll setHasVerticalScroller:YES];
    [scroll setAutoresizingMask:NSViewWidthSizable | NSViewHeightSizable];
    HCScriptView *tv = [[HCScriptView alloc] initWithFrame:[[scroll contentView] bounds]];
    [tv setFont:[NSFont fontWithName:@"Monaco" size:12]];
    [tv setAutoresizingMask:NSViewWidthSizable];
    /* La règle HORIZONTALE est celle des paragraphes, que NSTextView montre et
     * cache à sa guise quand usesRuler est vrai ; il toucherait alors aussi à
     * la visibilité de NOTRE règle, la verticale. */
    [tv setUsesRuler:NO];
    /* DU CODE, PAS DE LA PROSE : macOS remplaçait les guillemets droits par
     * ceux de la langue du Mac — « » en français, „ “ en allemand — et
     * HyperTalk ne les lit pas. Rapporté par Jörg Kantel, qui tapait le
     * Hello World de son tutoriel de 1996 (son billet du 4 décembre) ; corrigé
     * le 12 à la demande de l'utilisatrice, comme la fenêtre de valeur plus
     * haut. Les tirets et les remplacements de texte aussi. */
    [tv setAutomaticQuoteSubstitutionEnabled:NO];
    [tv setAutomaticDashSubstitutionEnabled:NO];
    [tv setAutomaticTextReplacementEnabled:NO];
    const char *cur = hc_script_of(obj);
    [tv setString:cur ? hcv_texte(cur) : @""];
    [scroll setDocumentView:tv];
    HCLignesRegle *regle = [[HCLignesRegle alloc] initAvecVue:tv];
    [scroll setVerticalRulerView:regle];
    [scroll setHasVerticalRuler:YES];
    [scroll setRulersVisible:YES];
    [[panel contentView] addSubview:scroll];

    /* « Handlers: » et « Functions: », en haut — voir HCMenuGestionnaires.
     * Les mots sont ceux d'HyperCard. */
    {
        NSArray<NSString *> *titres = @[ @"Handlers:", @"Functions:" ];
        for (int k = 0; k < 2; k++) {
            CGFloat x = 10 + k * 235;
            NSTextField *l = [NSTextField labelWithString:titres[k]];
            [l setFrame:NSMakeRect(x, 312, 72, 18)];
            [l setAutoresizingMask:NSViewMinYMargin];
            [[panel contentView] addSubview:l];

            NSPopUpButton *pb = [[NSPopUpButton alloc]
                initWithFrame:NSMakeRect(x + 72, 308, 150, 26) pullsDown:YES];
            [pb addItemWithTitle:@""];
            HCMenuGestionnaires *deleg = [[HCMenuGestionnaires alloc] init];
            deleg.vue = tv;
            deleg.fonctions = (k == 1);
            [[pb menu] setDelegate:deleg];
            objc_setAssociatedObject(pb, &kHcvMenuGestionnaires, deleg,
                                     OBJC_ASSOCIATION_RETAIN_NONATOMIC);
            [pb setAutoresizingMask:NSViewMinYMargin];
            [[panel contentView] addSubview:pb];
        }
    }

    NSButton *verif = [[NSButton alloc] initWithFrame:NSMakeRect(290, 8, 90, 30)];
    [verif setTitle:@"Check"];
    [verif setBezelStyle:NSBezelStyleRounded];
    [verif setTarget:self];
    [verif setAction:@selector(checkScript:)];
    [verif setAutoresizingMask:NSViewMinXMargin | NSViewMaxYMargin];
    [[panel contentView] addSubview:verif];

    NSButton *ok = [[NSButton alloc] initWithFrame:NSMakeRect(390, 8, 80, 30)];
    [ok setTitle:@"OK"];
    [ok setBezelStyle:NSBezelStyleRounded];
    [ok setTarget:self];
    [ok setAction:@selector(saveScript:)];
    [ok setAutoresizingMask:NSViewMinXMargin | NSViewMaxYMargin];
    [[panel contentView] addSubview:ok];

    /* LA FENÊTRE TIENT SON OBJET ET SA VUE ELLE-MÊME — voir HCEditionScript. */
    HCEditionScript *ed = [[HCEditionScript alloc] init];
    ed.cible = obj;
    ed.vue = tv;
    ed.panneau = panel;
    [panel setReleasedWhenClosed:NO];
    [panel setDelegate:ed];
    if (!gEditions) gEditions = [NSMutableArray array];
    [gEditions addObject:ed];

    [panel makeKeyAndOrderFront:nil];
    if (ligne > 0) [self encadreLigne:ligne dansVue:tv];
}

/* ENCADRER, PAS SÉLECTIONNER — voir HCScriptView.
 *
 * Le curseur se pose au DÉBUT de la ligne, sans rien sélectionner : on peut
 * lire, cliquer ailleurs, revenir, le cadre reste ; et la première touche
 * frappée insère au lieu d'effacer la ligne. */
- (void)encadreLigne:(int)ligne dansVue:(NSTextView *)tv {
    hcv_encadre_ligne(tv, ligne);
}

- (void)selectLine:(int)ligne inTextView:(NSTextView *)tv {
    NSString *s = [tv string];
    NSUInteger deb = 0, len = [s length];
    int courante = 1;

    if (len == 0) return;

    while (deb < len && courante < ligne) {
        NSRange r = [s lineRangeForRange:NSMakeRange(deb, 0)];
        deb = NSMaxRange(r);
        courante++;
    }
    if (deb >= len) deb = len - 1;

    NSRange r = [s lineRangeForRange:NSMakeRange(deb, 0)];
    while (r.length > 0) {
        unichar c = [s characterAtIndex:NSMaxRange(r) - 1];
        if (c != '\n' && c != '\r') break;
        r.length--;
    }

    [tv setSelectedRange:r];
    [tv scrollRangeToVisible:r];
    [[tv window] makeFirstResponder:tv];
}

- (void)checkScript:(id)sender {
    HCEditionScript *ed = hcv_edition_de(sender);
    NSTextView *vue = ed.vue;
    if (!vue) return;

    const char *src = [[vue string] UTF8String];
    HctRapport rap;
    hct_verifie(src ? src : "", &rap, YES);

    if (rap.n == 0) {
        if ([vue isKindOfClass:[HCScriptView class]])
            ((HCScriptView *)vue).ligneEncadree = 0;
        NSAlert *a = [[NSAlert alloc] init];
        [a setMessageText:@"Script correct"];
        [a setInformativeText:@"No error found."];
        [a runModal];
        hct_rapport_libere(&rap);
        return;
    }

    NSMutableString *txt = [NSMutableString string];
    for (int i = 0; i < rap.n; i++) {
        HctSignalement *s = &rap.liste[i];
        [txt appendFormat:@"%@ line %d: %@",
             s->niveau == HCT_V_ERREUR ? @"Error" : @"Warning",
             s->ligne, hcv_texte(s->message)];
        if (s->extrait[0]) [txt appendFormat:@"  [%@]", hcv_texte(s->extrait)];
        [txt appendString:@"\n"];
    }

    const HctSignalement *p = hct_premier(&rap);
    if (p) [self encadreLigne:p->ligne dansVue:vue];

    NSAlert *a = [[NSAlert alloc] init];
    [a setMessageText:rap.nerreurs
        ? [NSString stringWithFormat:@"%d syntax error%@", rap.nerreurs,
                                     rap.nerreurs > 1 ? @"s" : @""]
        : @"Script correct, with remarks"];
    [a setInformativeText:txt];
    [a runModal];

    hct_rapport_libere(&rap);
}

- (void)saveScript:(id)sender {
    HCEditionScript *ed = hcv_edition_de(sender);
    if (!ed) return;
    if (ed.cible && ed.vue) {
        hc_set_script(ed.cible, [[ed.vue string] UTF8String]);
    } else if (ed.vue) {
        /* L'objet a été supprimé pendant que son script était ouvert : on
         * le dit, et l'on garde la fenêtre, pour que le texte puisse encore
         * être copié ailleurs. */
        NSAlert *a = [[NSAlert alloc] init];
        [a setMessageText:@"This object no longer exists"];
        [a setInformativeText:@"Its script could not be saved. The text is still "
                               @"in the window, if you want to copy it."];
        [a runModal];
        return;
    }
    [ed.panneau close];
    [gView setNeedsDisplay:YES];
}

- (void)beginFieldEdit:(Object *)field {
    if (!field) return;

    /* Interdiction d'éditer si l'outil n'est pas BROWSE ou si le champ est verrouillé */
    if (gTool != TOOL_BROWSE || field->locktext) {
        if (gEditingField) [self endFieldEdit];
        [[self window] makeFirstResponder:self];
        [self setNeedsDisplay:YES];
        return;
    }

    [self endFieldEdit];
    gEditingField = field;

    NSRect r = field_text_rect(field);
    BOOL isScroll = (field->style && strcmp(field->style, "scrolling") == 0);

    /* 1. Conteneur ScrollView ajusté et verrouillé au cadre */
    gFieldScroll = [[NSScrollView alloc] initWithFrame:r];
    [gFieldScroll setHasVerticalScroller:NO];
    [gFieldScroll setHasHorizontalScroller:NO];
    [gFieldScroll setAutohidesScrollers:YES];
    [gFieldScroll setBorderType:NSNoBorder];
    [gFieldScroll setDrawsBackground:NO];
    [gFieldScroll setWantsLayer:YES];
    [[gFieldScroll layer] setMasksToBounds:YES];

    NSSize sz = [gFieldScroll contentSize];

    /* 2. Instanciation et configuration du NSTextView */
    gFieldEditor = [[NSTextView alloc] initWithFrame:NSMakeRect(0, 0, sz.width, sz.height)];
    [gFieldEditor setMinSize:NSMakeSize(0, 0)];
    [gFieldEditor setMaxSize:NSMakeSize(FLT_MAX, FLT_MAX)];
    [gFieldEditor setVerticallyResizable:YES];
    [gFieldEditor setHorizontallyResizable:NO];
    [gFieldEditor setAutoresizingMask:NSViewWidthSizable];

    /* 3. Métriques et suppression des marges internes */
    NSTextContainer *container = [gFieldEditor textContainer];
    [container setContainerSize:NSMakeSize(sz.width, FLT_MAX)];
    [container setWidthTracksTextView:YES];
    [container setLineFragmentPadding:0];

    [gFieldEditor setTextContainerInset:NSMakeSize(0, 0)];
    [gFieldEditor setDrawsBackground:NO];
    [gFieldEditor setDelegate:self];

    /* LES RÈGLES DE MISE EN PAGE DE L'AFFICHAGE, à l'identique.
     *
     * Le champ affiché se compose dans field_layout (HCtext.m) :
     * NSLayoutManager, interligne de police DÉSACTIVÉ, compositeur par
     * défaut. L'éditeur prenait l'interligne de police et le compositeur de
     * Mac OS X 10.2 : chaque ligne y était plus haute, d'autant plus que la
     * police recommande d'interligne. MESURÉ par l'utilisatrice le 7
     * décembre DANS HC (l'application), huit lignes : en édition, 1 pixel de
     * plus par ligne en Helvetica, 2 en Times, et le texte sautait en
     * passant d'un mode à l'autre. Mêmes règles, même hauteur de ligne. */
    NSLayoutManager *lm = [gFieldEditor layoutManager];
    [lm setUsesFontLeading:NO];

    [gFieldEditor setDisplaysLinkToolTips:NO];
    [lm setBackgroundLayoutEnabled:NO];
    
    [gFieldEditor setRichText:YES];
    [gFieldEditor setImportsGraphics:NO];
    [gFieldEditor setUsesFontPanel:YES];
    [gFieldEditor setAllowsUndo:YES];

    /* 4. Chargement du texte et synchronisation de l'interligne statique */
    const char *tx = hc_field_text(field);
    NSString *str = hcv_texte(tx ? tx : "");
    NSDictionary *base = obj_attrs(field, 12, [NSColor blackColor]);

    [gFieldEditor setEditable:!field->locktext];
    [gFieldEditor setSelectable:YES];

    gForEditor = YES;
    [[gFieldEditor textStorage] setAttributedString:field_attr_string(field, str, base)];
    /* Le même pas que l'affichage, ligne par ligne (champ_pose_pas). */
    champ_pose_pas([gFieldEditor layoutManager], field, [gFieldEditor textStorage]);

    /* Ce qu'on tape prend le paragraphe de l'affichage : alignement et
     * interligne compris. La saisie imposait textHeight en hauteur minimale
     * ET maximale, même sans « Fixed Line Height » : un texte tapé dans un
     * champ vide n'avait pas l'interligne qu'il aurait une fois affiché. */
    NSMutableDictionary *tattr = [base mutableCopy];
    NSAttributedString *modele = field_attr_string(field, @" ", base);
    NSParagraphStyle *ps = [modele attribute:NSParagraphStyleAttributeName
                                     atIndex:0 effectiveRange:NULL];
    if (ps) tattr[NSParagraphStyleAttributeName] = ps;
    gForEditor = NO;
    [gFieldEditor setTypingAttributes:tattr];

    [gFieldScroll setDocumentView:gFieldEditor];

    /* Réinitialisation de l'origine du document */
    NSRect df = [gFieldEditor frame];
    if (df.origin.x != 0 || df.origin.y != 0) {
        df.origin = NSZeroPoint;
        [gFieldEditor setFrame:df];
    }

    [self addSubview:gFieldScroll];

    /* 5. Prise en charge du défilement pour les champs scrolling */
    if (isScroll) {
        field_clamp_scroll(field);
        if (field->scroll > 0) {
            [[gFieldEditor layoutManager] ensureLayoutForTextContainer:container];
            [[gFieldScroll contentView] scrollToPoint:NSMakePoint(0, field->scroll)];
            [gFieldScroll reflectScrolledClipView:[gFieldScroll contentView]];
        }

        [[gFieldScroll contentView] setPostsBoundsChangedNotifications:YES];
        [[NSNotificationCenter defaultCenter] addObserver:self
                                                 selector:@selector(fieldEditorDidScroll:)
                                                     name:NSViewBoundsDidChangeNotification
                                                   object:[gFieldScroll contentView]];
    }

    [[self window] makeFirstResponder:gFieldEditor];

    /* Une saisie neuve commence sans passé : la pile d'Undo est celle de la
     * fenêtre, et garderait les frappes du champ d'avant. */
    [[gFieldEditor undoManager] removeAllActions];

    /* openField en DERNIER, quand l'éditeur est entièrement en place : le
     * gestionnaire est du script, il peut sélectionner du texte, changer de
     * carte, refermer le champ. Tout ce qu'il touche doit déjà exister. */
    gTexteAuDebut = [[gFieldEditor string] copy];
    hc_send(field, "openField");
}

- (void)scrollWheel:(NSEvent *)event {
    NSPoint p = [self convertPoint:[event locationInWindow] fromView:nil];
    Object *hit = part_at(hc_current_card(), p);
    if (!hit || hit->type != OBJ_FIELD ||
        !(hit->style && strcmp(hit->style, "scrolling") == 0)) {
        [super scrollWheel:event];
        return;
    }

    CGFloat dy = [event scrollingDeltaY];
    if ([event hasPreciseScrollingDeltas]) hit->scroll -= (int)lround(dy);
    else                                   hit->scroll -= (int)lround(dy * 16);

    field_clamp_scroll(hit);
    sync_editor_scroll(hit);
    [self setNeedsDisplay:YES];
}

- (void)fieldEditorDidScroll:(NSNotification *)note {
    if (gSyncingEditorScroll) return;
    if (!gEditingField || !gFieldScroll) return;
    gEditingField->scroll =
        (int)lround(editor_fraction() * field_max_scroll(gEditingField));
    [self setNeedsDisplay:YES];
}

- (void)textViewDidChangeSelection:(NSNotification *)note {
    if (gApplyingSelection) return;
    if (!gEditingField || !gFieldEditor) return;
    if ([note object] != gFieldEditor) return;

    NSRange r = [gFieldEditor selectedRange];
    /* UTF-16 -> OCTETS. NSTextView compte en unités UTF-16, le noyau en
     * octets. Passer la NSRange telle quelle marchait tant que tout était en
     * ASCII, où les deux coïncident ; sur « été », sélectionner le premier é
     * donne une longueur Cocoa de 1, et le noyau retenait alors UN octet —
     * une demi-séquence UTF-8, que « the selection » ne pouvait plus rendre.
     *
     * byte_from_utf16 existait déjà et servait ailleurs dans ce fichier ; il
     * ne manquait qu'ici. */
    NSString *str = [gFieldEditor string];
    int b0 = byte_from_utf16(str, r.location);
    int b1 = byte_from_utf16(str, r.location + r.length);
    gApplyingSelection = YES;
    hc_set_selection(gEditingField, b0, b1 - b0);
    gApplyingSelection = NO;
}

/* LE MENU STYLE, sur le texte du champ qu'on édite. Voir HCtext.m pour le
 * menu relevé dans HyperCard 2.4.1.
 *
 * Un style BASCULE, comme dans tout éditeur Macintosh : si toute la
 * sélection l'a déjà, il s'ôte, sinon il se pose partout. Plain ôte tout ;
 * un corps se pose tel quel. Sans sélection, c'est la frappe qui suit qui
 * reçoit le style.
 *
 * Rien ne passe par le noyau ici : la NSTextView garde le texte stylé
 * pendant l'édition, et endFieldEdit en relit les plages à la fermeture,
 * comme pour le gras du menu Format ou la couleur du panneau. Le geste
 * s'annule par ⌘Z, puisqu'il est annoncé à la vue
 * (shouldChangeTextInRange: … didChangeText).
 *
 * NON MESURÉ, et écrit comme tel : ce que fait HyperCard du menu Style hors
 * d'un champ en édition — objet sélectionné à l'outil, outil texte de
 * peinture. Ici, il se grise. */
- (void)styleMenu:(id)sender {
    if (!gEditingField || !gFieldEditor) return;
    if (hcv_menu_trappe([[sender title] UTF8String])) return;   /* la pile détourne l'article */
    if (!gEditingField || !gFieldEditor) return;   /* son doMenu a pu clore l'édition */
    NSTextView *tv = gFieldEditor;
    NSRange r = [tv selectedRange];
    NSInteger t = [sender tag];

    int pose = 0, retire = 0;
    CGFloat corps = 0;
    if (t == HCV_STYLE_PLAIN) {
        retire = 0xFF;
    } else if (t >= HC_BOLD && t <= HC_GROUP) {
        int commun = style_plage_commun([tv textStorage], r,
                                        [tv typingAttributes], NULL);
        if (commun & (int)t) retire = (int)t;
        else                 pose   = (int)t;
    } else if (t == HCV_STYLE_AUTRE) {
        CGFloat avant = 0;
        style_plage_commun([tv textStorage], r, [tv typingAttributes], &avant);
        char dft[16] = "";
        if (avant > 0) snprintf(dft, sizeof dft, "%ld", lround(avant));
        const char *rep = cocoa_ask("Text size:", dft);
        if (!rep) return;
        long v = 0;
        /* Un entier, et dans la borne du noyau pour « set the textSize » et
         * pour le lecteur de pile : au-delà, plus rien ne s'affiche. Sinon,
         * on refuse — « 12abc » n'est pas 12. */
        if (!hcv_entier_strict(rep, &v) || v < 1 || v > HC_TEXTE_MAX) {
            NSBeep();
            return;
        }
        corps = (CGFloat)v;
        /* Le dialogue est modal, et tout a pu bouger derrière lui : on
         * reprend l'éditeur et sa sélection tels qu'ils sont MAINTENANT. */
        if (!gEditingField || !gFieldEditor) return;
        tv = gFieldEditor;
        r = [tv selectedRange];
    } else if (t > HCV_STYLE_CORPS) {
        corps = (CGFloat)(t - HCV_STYLE_CORPS);
    } else {
        return;
    }

    if (r.length == 0) {
        [tv setTypingAttributes:
            style_attrs_modifies([tv typingAttributes], pose, retire, corps)];
        return;
    }
    if (![tv shouldChangeTextInRange:r replacementString:nil]) return;
    style_plage_modifie([tv textStorage], r, pose, retire, corps);
    [tv didChangeText];
}

- (void)endFieldEdit {
    if (gFieldEditor && gEditingField) {
        if ([[self window] firstResponder] == gFieldEditor) {
            [[self window] makeFirstResponder:self];
        }

        NSString *str = [gFieldEditor string];

        hc_set_field_text(gEditingField, [str UTF8String]);
        hc_runs_clear(gEditingField);

        NSTextStorage *ts = [gFieldEditor textStorage];

        NSFont *fbase = obj_base_font(gEditingField, 12);
        NSString *fbaseName = [fbase familyName];
        if (!fbaseName) fbaseName = [fbase fontName];
        int fbaseSize = (int)lround([fbase pointSize]);
        int fbaseStyle = gEditingField->textstyle;

        NSUInteger len = [ts length], i = 0;
        while (i < len) {
            NSRange eff;
            NSDictionary *a = [ts attributesAtIndex:i
                              longestEffectiveRange:&eff
                                            inRange:NSMakeRange(i, len - i)];
            int st = style_bits_from_attrs(a);

            NSFont *rf = a[NSFontAttributeName];
            const char *fname = NULL;
            int fsize = 0;
            if (rf) {
                NSFontDescriptor *fd = [[rf fontDescriptor]
                    fontDescriptorWithSymbolicTraits:
                        [[rf fontDescriptor] symbolicTraits]
                        & ~(NSFontDescriptorTraitBold | NSFontDescriptorTraitItalic)];
                NSFont *plain = [NSFont fontWithDescriptor:fd size:[rf pointSize]];
                NSFont *src = plain ? plain : rf;
                NSString *nm = [src familyName];
                if (!nm) nm = [src fontName];
                int sz = (int)lround([rf pointSize]);

                if (![nm isEqualToString:fbaseName]) fname = [nm UTF8String];
                if (sz != fbaseSize)                 fsize = sz;
            }

            int fcolor = HC_COLOR_INHERIT;
            {
                /* La couleur récoltée dans l'éditeur Cocoa.
                 *
                 * On rejetait ici le noir ET le blanc, pour ne pas enregistrer
                 * une couleur là où l'utilisateur n'en avait posé aucune. Mais
                 * le blanc est une couleur qu'on choisit délibérément — sur un
                 * bandeau sombre, c'est même la seule qui convienne — et le
                 * noir en est une aussi dès qu'un champ a une autre couleur par
                 * défaut. Les deux se perdaient donc en refermant l'éditeur,
                 * alors que « set the textColor to white » les gardait.
                 *
                 * On ne rejette plus rien : c'est le TEXTE NON COLORÉ qui doit
                 * se reconnaître, et l'absence d'attribut s'en charge déjà,
                 * `rc` valant alors nil. */
                NSColor *rc = a[NSForegroundColorAttributeName];
                if (rc) {
                    NSColor *rgb = [rc colorUsingColorSpace:
                                        [NSColorSpace sRGBColorSpace]];
                    if (rgb) {
                        CGFloat rc0 = [rgb redComponent];
                        CGFloat gc0 = [rgb greenComponent];
                        CGFloat bc0 = [rgb blueComponent];
                        if (rc0 < 0) rc0 = 0;
                        if (rc0 > 1) rc0 = 1;
                        if (gc0 < 0) gc0 = 0;
                        if (gc0 > 1) gc0 = 1;
                        if (bc0 < 0) bc0 = 0;
                        if (bc0 > 1) bc0 = 1;
                        int r = (int)lround(rc0 * 255);
                        int g = (int)lround(gc0 * 255);
                        int b = (int)lround(bc0 * 255);
                        fcolor = (r << 16) | (g << 8) | b;
                    }
                }
            }

            if (st == fbaseStyle && !fname && fsize == 0 &&
                fcolor == HC_COLOR_INHERIT) {
                i = NSMaxRange(eff);
                if (eff.length == 0) break;
                continue;
            }

            int b0 = byte_from_utf16(str, eff.location);
            int b1 = byte_from_utf16(str, eff.location + eff.length);
            hc_run_add_color(gEditingField, b0, b1 - b0, st, fsize, fname, fcolor);
            i = NSMaxRange(eff);
            if (eff.length == 0) break;
        }
    }
    if (gEditingField && gFieldScroll &&
        gEditingField->style && strcmp(gEditingField->style, "scrolling") == 0) {
        gEditingField->scroll =
            (int)lround(editor_fraction() * field_max_scroll(gEditingField));
        field_clamp_scroll(gEditingField);
    }

    if (gFieldScroll)
        [[NSNotificationCenter defaultCenter]
            removeObserver:self
                      name:NSViewBoundsDidChangeNotification
                    object:[gFieldScroll contentView]];

    [gFieldEditor setDelegate:nil];

    /* Ce qu'il faut retenir AVANT de tout effacer : à qui parler, et si le
     * texte a bougé. */
    Object   *champ   = gEditingField;
    NSString *final   = gFieldEditor ? [gFieldEditor string] : nil;
    BOOL      change  = (champ && gTexteAuDebut && final &&
                         ![final isEqualToString:gTexteAuDebut]);

    [gFieldScroll removeFromSuperview];
    gFieldScroll = nil;
    gFieldEditor = nil;
    gEditingField = NULL;
    gTexteAuDebut = nil;
    [self setNeedsDisplay:YES];

    /* Le message part une fois l'état rendu : un gestionnaire qui rappellerait
     * endFieldEdit — en changeant de carte, par exemple — ne trouve alors plus
     * rien à fermer, et ne peut pas boucler. */
    if (champ && !gSansMessageChamp)
        hc_send(champ, change ? "closeField" : "exitField");
}
/* LE GESTE DE LA FENÊTRE A DOIT GARDER L'ÉTAT DE A.
 *
 * Ces trois méthodes passaient par gDoc — le document ACTIF — alors que le
 * geste appartient à la vue qui l'a commencé. Le scénario qui casse :
 *
 *     souris enfoncée dans la pile A ;
 *     le mouseDown de A fait « go to stack "B" » ;
 *     B devient le document actif, donc gDoc pointe sur B ;
 *     le minuteur créé par A se déclenche et lit gPressed — celui de B.
 *
 * Résultat : mouseStillDown ne part plus, ou part au mauvais objet. Et comme
 * le minuteur était un GLOBAL, la fenêtre B écrasait en plus celui de A.
 *
 * On travaille donc sur _doc, l'état de CETTE vue, jamais sur gDoc. */
- (void)startStillDownTimer {
    [self stopStillDownTimer];
    _doc.stillDownTimer = [NSTimer scheduledTimerWithTimeInterval:1.0/60.0
                                                       target:self
                                                     selector:@selector(stillDownTick:)
                                                     userInfo:nil
                                                      repeats:YES];

    /* Le mode « common » fait continuer le minuteur pendant qu'un menu est
     * ouvert ou qu'on redimensionne la fenêtre ; sans lui il se fige, et le
     * script cesse de recevoir mouseStillDown au pire moment.
     *
     * Tolérance nulle : macOS regroupe volontiers les déclenchements pour
     * économiser l'énergie, ce qui produit exactement les à-coups qu'on
     * cherche à supprimer. */
    [[NSRunLoop currentRunLoop] addTimer:_doc.stillDownTimer
                                 forMode:NSRunLoopCommonModes];
    [_doc.stillDownTimer setTolerance:0];
}

- (void)stopStillDownTimer {
    [_doc.stillDownTimer invalidate];
    _doc.stillDownTimer = nil;
}

- (void)stillDownTick:(NSTimer *)t {
    (void)t;
    /* _doc, et non gPressed : voir startStillDownTimer. */
    Object *presse = _doc.pressed;
    /* Une vue sans fenêtre n'a plus de geste en cours. Un minuteur RETIENT sa
     * cible : sans cette sortie, fermer la fenêtre pendant que le bouton est
     * enfoncé laisserait la vue en vie et le minuteur battre dans le vide. */
    if (![self window] || !presse || !([NSEvent pressedMouseButtons] & 1)) {
        [self stopStillDownTimer];
        return;
    }
    /* PAS DE mouseStillDown AU MILIEU D'UN SCRIPT.
     *
     * Le minuteur est inscrit dans les « common modes », et cocoa_idle fait
     * tourner la boucle d'événements pendant qu'un script travaille : il se
     * déclenchait donc AU MILIEU du gestionnaire, et envoyait un message
     * imbriqué dans celui qui tournait. Signalé à l'usage sur le calendrier de
     * Stack Templates, dont les flèches font
     *
     *     on mouseDown
     *       updateCalendar bg field "Year" + 1, "scroll left"
     *     end mouseDown
     *     on mouseStillDown
     *       mouseDown
     *     end mouseStillDown
     *
     * Bouton tenu : chaque tic lançait un updateCalendar DANS le précédent,
     * qui incrémentait l'année à son tour. Rejoué dans le noyau avec trois tics
     * pendant le script : un seul appui, 1995 devient 1999. À soixante tics
     * par seconde, et avec l'effet visuel qui dure, l'année s'emballait.
     *
     * HyperCard ne livre jamais un message pendant qu'un gestionnaire tourne :
     * mouseStillDown part ENTRE deux exécutions. Le minuteur reste armé ; le
     * tic qui suit la fin du script enverra le suivant, si le bouton est encore
     * enfoncé. */
    if (hc_is_running()) return;
    hc_send(presse, "mouseStillDown");
}
@end
