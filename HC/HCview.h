#ifndef HCview_h
#define HCview_h

#import <Cocoa/Cocoa.h>
#import "hc_core.h"
#import "HCglobals.h"   /* declare gView, une bonne fois pour toutes */

/* Propose un article de menu à la pile avant que l'action native n'agisse.
 * Rend YES si un « on doMenu » l'a pris : l'appelant sort alors sans rien
 * faire. Voir le commentaire de sa définition dans HCview.m. */
/* Les articles du menu Paint. L'étiquette d'un article de menu porte lequel,
 * et c'est ce qui les relie : AppDelegate pose les articles, HCview les
 * exécute. En commun ici, plutôt qu'en nombres recopiés de part et d'autre —
 * la première modification aurait fait diverger les deux copies sans que rien
 * ne le signale.
 *
 * Les huit premiers transforment la sélection et l'exigent donc. FILL la
 * remplit, et l'exige aussi. KEEP et REVERT, eux, portent sur la carte
 * entière : ils n'ont pas de sélection à demander, et paintOpTag les traite
 * avant d'en chercher une. */
enum {
    HCV_PAINT_INVERT = 1, HCV_PAINT_DARKEN, HCV_PAINT_LIGHTEN,
    HCV_PAINT_TRACE,      HCV_PAINT_FLIPH,  HCV_PAINT_FLIPV,
    HCV_PAINT_ROTL,       HCV_PAINT_ROTR,   HCV_PAINT_FILL,
    HCV_PAINT_KEEP,       HCV_PAINT_REVERT,
    /* Les quatre qui NE TRANSFORMENT PAS une sélection — ils la font, la
     * vident, ou changent le mode de dessin. Comme Keep et Revert, ils
     * passent avant le test de sélection dans paintOpTag:.
     *
     * « Select All » et « Clear Picture » existaient déjà, mais SEULEMENT
     * pour les scripts : leur code vivait dans cocoa_do_menu, qui n'est
     * appelé que par « doMenu ». Aucun article de menu ne les servait, si
     * bien qu'on ne pouvait ni tout sélectionner ni vider un calque à la
     * souris. « Transparent » n'était atteignable que par la palette des
     * trames, et pas du tout par script. */
    HCV_PAINT_SELECTALL,  HCV_PAINT_CLEAR,
    HCV_PAINT_OPAQUE,     HCV_PAINT_TRANSPARENT,
    /* LA GRILLE. Un mode, comme Opaque et Transparent : elle porte une coche
     * et ne demande aucune sélection. Elle est dans cette énumération et pas
     * dans une autre parce qu'elle emprunte le même chemin — l'article de
     * menu, « doMenu "Grid" », et la propriété « the grid » — et qu'une
     * troisième porte vers le même état serait une de trop. */
    HCV_PAINT_GRID,
    /* FATBITS, l'autre mode du menu Options. Comme la grille : une coche,
     * aucune sélection demandée, et le même chemin unique. */
    HCV_PAINT_FATBITS,
    /* « Polygon Sides… » ouvre une boîte au lieu de basculer un mode : il ne
     * porte donc pas de coche, et se grise quand l'outil ne peint pas — la
     * même règle que FatBits. */
    HCV_PAINT_POLYSIDES,
    /* « Draw Centered ». Une coche, comme la grille, et le même chemin
     * unique : l'article de menu, « doMenu "Draw Centered" » et « the
     * centered » posent le MÊME état. Il ne se grise pas faute de sélection
     * — c'est un réglage qu'on allume AVANT de dessiner. */
    HCV_PAINT_CENTERED,
    /* « Draw Multiple ». Une coche encore, et le même chemin unique que
     * « Draw Centered » : l'article, « doMenu "Draw Multiple" » et « the
     * multiple ». */
    HCV_PAINT_MULTIPLE
};

/* Les étiquettes du menu Style. Un style y porte son BIT — HC_BOLD à
 * HC_GROUP, 1 à 128 — et un corps la valeur de HCV_STYLE_CORPS plus son
 * nombre de points : l'étiquette dit tout ce que l'action doit savoir, sans
 * table parallèle à tenir d'accord avec le menu. */
enum {
    HCV_STYLE_PLAIN = 256,
    HCV_STYLE_AUTRE = 257,           /* « Other… » : un corps à demander */
    HCV_STYLE_CORPS = 1000
};

BOOL hcv_menu_trappe(const char *article);
/* Une carte de cette taille passe-t-elle l'écran ? Elle défile alors, par la
 * palette Scroll. Et : la palette suit la pile qui passe devant. */
BOOL hcv_carte_deborde(int l, int h);
void hcv_scroll_suit(void);
@class HCView;
NSRect hcv_cadre_entier(HCView *v, NSRect place);

/* Redemander à la vue de carte quel curseur elle veut.
 *
 * À appeler dès que le choix change : outil, brosse, ou « set the cursor ».
 * Passe par les zones de curseur d'AppKit plutôt que par un [c set], pour que
 * le système le réapplique tout seul quand la souris revient sur la carte —
 * un curseur posé à la main serait écrasé par la première palette survolée et
 * ne reviendrait jamais. Voir la définition dans HCview.m. */
void hcv_curseur_maj(void);

/* REDEMANDER À LA PALETTE D'OUTILS DE SE REDESSINER.
 *
 * Nécessaire dès qu'un AUTRE panneau change gTool : la palette d'outils ne
 * l'apprend pas toute seule, et resterait à montrer l'outil précédent comme
 * actif — deux fenêtres qui se contredisent sous les yeux de l'utilisateur.
 *
 * Sans paramètre exprès : le panneau lui-même est privé à HCview.m, et
 * l'exposer pour qu'un appelant le repasse n'aurait servi qu'à lui donner
 * l'occasion de se tromper de panneau. */
void hcv_palette_outils_maj(void);

/* Abandonner la sélection de peinture — rectangle, lasso, tracé libre — et
 * arrêter les fourmis.
 *
 * Un seul endroit pour un geste que trois chemins réclament : « choose … tool »
 * par script, le clic dans la palette d'outils, et le changement de carte.
 * Recopier le nettoyage à chacun est précisément ce qui avait laissé le clic
 * de palette incomplet. Voir la définition dans HCview.m. */
void hcv_abandonne_selection(void);

/* L'OBJET SÉLECTIONNÉ DU DOCUMENT ACTIF, et sa pose.
 *
 * Il vit dans HCDoc, avec le reste de l'état de fenêtre, et HCDoc est privé
 * à HCview.m. Ces deux verbes sont ce qu'en voient la palette des outils et
 * le dialogue Infos — les seuls à en avoir besoin de l'extérieur. */
Object *hcv_selection(void);

/* UNE CHAÎNE POUR APPKIT, JAMAIS NIL.
 *
 * +stringWithUTF8String: rend NIL dès que les octets ne sont pas de l'UTF-8
 * valide, et -setStringValue: lève alors une assertion qui ARRÊTE
 * l'application. Voir HCview.m pour la mesure qui a fait percer ce trou. */
NSString *hcv_texte(const char *s);
/* La marque « on a peint sur cette pile », pour « Save changes? » à la
 * fermeture : voir HCview.m. */
void hcv_peinture_touchee(void);
BOOL hcv_pile_peinte(Object *pile);
void hcv_pile_peinte_oublie(Object *pile);
/* « play wave » se tait quand on quitte sa pile (HCview.m). */
void hcv_onde_change_de_pile(Object *pile);

/* Les bulles d'aide (HMShowBalloon d'un module) : « Show Balloons », au menu
 * Help. L'état se garde dans les réglages de HC. */
BOOL hcv_bulles_allumees(void);
void hcv_bulles_bascule(void);

/* Les dossiers où chercher ce qu'une pile nomme sans chemin : celui de la
 * pile ouverte, puis le dossier de travail (AppDelegate.m). Sert aux sons
 * rangés en fichiers à côté des piles (hcv_chemin_son). */
NSArray<NSString *> *hc_dossiers_des_piles(void);

/* Un entier tapé à la main, et rien d'autre autour que des blancs : « 12abc »
 * se refuse. Rend NO si ce n'en est pas un. Voir HCview.m. */
BOOL      hcv_entier_strict(const char *s, long *out);
void    hcv_selectionne(Object *o);

@interface HCView : NSView <NSTextViewDelegate>
- (void)installMessageBox;
/* La minuterie d'« idle ». Une seule pour toute l'application : elle envoie le
 * message à la carte de la fenêtre active, jamais aux autres. */
- (void)startIdleTimer;
- (void)stopIdleTimer;
- (void)idleTick:(NSTimer *)t;
/* L'état de document de cette vue, et la carte qu'elle affiche. Chaque fenêtre
 * a les siens ; HCDocument désigne l'actif par hc_set_active_doc. */
- (void *)docState;
- (Object *)documentCard;
/* La carte mémorisée par CETTE vue, sans passer par le noyau.
 * documentCard interroge hc_current_card() dès que la vue est active, ce qui
 * ne vaut rien au moment précis où l'on bascule de fenêtre : le noyau tient
 * encore la carte de la pile qu'on vient de quitter. */
- (Object *)rememberedCard;
- (void)dropFloating;
/* Lâcher l'édition et la sélection avant un changement de carte venu de
 * l'interface. Voir HCview.m. */
- (void)prepareForCardChange;
/* Un article d'un menu créé par script a été choisi ; l'étiquette de
 * l'article porte ses deux indices. Voir HCview.m. */
- (void)hcMenuScriptItem:(id)sender;
/* Les transformations du menu Paint. paintOp: lit l'étiquette de l'article ;
 * paintOpTag: sert aux scripts, qui n'en ont pas. Voir HCview.m. */
- (void)paintOp:(id)sender;
- (void)paintOpTag:(NSInteger)quoi;
/* Le menu Style, sur la sélection du champ en cours d'édition. */
- (void)styleMenu:(id)sender;
- (void)findInStack:(id)sender;
- (void)messageBoxEntered:(id)sender;
- (void)installToolPalette;
- (void)toolChosen:(id)sender;
- (void)editScriptOf:(Object *)obj;
/* La même, ouverte SUR UNE LIGNE : l'éditeur défile jusqu'à elle et
 * l'ENCADRE. `ligne` vaut 1 pour la première, 0 pour « n'importe où ».
 * C'est ce que fait le bouton « Script » du dialogue d'erreur. */
- (void)editScriptOf:(Object *)obj atLine:(int)ligne;
/* DÉCLARÉE ICI PARCE QU'ELLE EST APPELÉE PLUS HAUT QU'ELLE N'EST DÉFINIE.
 *
 * Elle vivait sans déclaration : ses deux appels venaient après sa définition,
 * et le compilateur n'avait rien à redire. editScriptOf:atLine: l'appelle
 * AVANT, et un envoi à un sélecteur qu'aucune @interface ne déclare est refusé.
 *
 * C'est la troisième fois de ce projet qu'une référence en avant traverse le
 * seul compilateur qui ne tourne pas ici — icon_couleur_de et
 * hc_icon_copie_dessin_hcicon avant elle. La déclarer est plus sûr que de
 * compter sur l'ordre des définitions, qui change au premier déplacement. */
- (void)selectLine:(int)ligne inTextView:(NSTextView *)tv;
/* Encadre la ligne fautive dans l'éditeur de script, curseur au début de la
 * ligne, sans rien sélectionner. Déclarée ici pour la même raison que la
 * précédente : elle est appelée plus haut qu'elle n'est définie. */
- (void)encadreLigne:(int)ligne dansVue:(NSTextView *)tv;
- (void)saveScript:(id)sender;
- (void)beginFieldEdit:(Object *)field;
- (void)endFieldEdit;
- (void)commitText;
- (void)testScribble;
/* Rend NO si un calque n'a pas pu être repris par le noyau : un
 * enregistrement qui suivrait perdrait ce dessin sans le dire. */
- (BOOL)flushPaintToKernel;
- (void)clearPaintCache;
- (void)resetForNewStack;
- (void)toggleBackground:(id)sender;

/* L'ORDRE DE SUPERPOSITION DE L'OBJET SÉLECTIONNÉ.
 *
 * « Bring Closer » le rapproche du spectateur, « Send Farther » l'en éloigne.
 * C'est le rang de part du noyau : la part 1 est dessous, la dernière dessus,
 * et la vue dessine dans cet ordre-là — parts[] croissant — en testant les
 * clics à rebours. Les deux se contentent donc de déplacer la part d'un cran.
 *
 * deplaceSelectionDe: porte le corps, les deux actions ne font que lui donner
 * le sens. C'est la leçon des articles du menu Paint : une mise en œuvre,
 * plusieurs portes — l'article de menu et « doMenu » — et plus rien qui
 * puisse diverger. */
- (void)bringCloser:(id)sender;
- (void)sendFarther:(id)sender;
- (void)deplaceSelectionDe:(int)pas;
- (void)installPatternPalette;
- (void)applyStackSize;
- (void)ajusteFenetre:(BOOL)bouge;
- (void)installWidthPalette;
- (void)installBrushPalette;
- (void)startSprayTimer;
- (void)stopSprayTimer;
- (void)sprayTick:(NSTimer *)t;
- (void)showSprayPalette;
- (void)updateSprayLabels;
- (void)sprayRadiusChanged:(id)sender;
- (void)sprayDensityChanged:(id)sender;
- (void)widthChosen:(id)sender;
- (void)toggleFilled:(id)sender;
- (void)ditherSelection:(id)sender;
- (void)flattenColors:(id)sender;
- (void)showPatternPalette;
- (void)showToolPalette;
- (void)togglePalette:(id)sender;
- (void)toggleAntialias:(id)sender;
- (void)togglePolySouple:(id)sender;
- (BOOL)paletteVisibleForTag:(NSInteger)tag;
- (void)showWidthPalette;
/* La boîte « Polygon Sides » : le double-clic sur l'outil l'ouvre, et
 * l'article du menu Options aussi. Voir HCview.m. */
- (void)installPolySidesPalette;
- (void)showPolySidesPalette;
- (void)showTextStylePanel;
- (void)showBrushPalette;
- (void)newBackground:(id)sender;
- (void)newButton:(id)sender;     /* menu Objects, et doMenu */
- (void)newField:(id)sender;
- (void)updateWindowTitle;
- (void)showDrawColorPanel:(BOOL)ink;
- (void)eraseAll;
- (void)beginPaintUndo;
- (void)keepPaint;      /* menu Paint : Keep   — l'état courant fait référence */
- (void)revertPaint;    /* menu Paint : Revert — retour à cette référence */
- (void)undo:(id)sender;
- (void)cut:(id)sender;
- (void)copy:(id)sender;
- (void)paste:(id)sender;
/* Cartes : articles de menu distincts de Couper et Copier, comme dans
 * HyperCard. Coller reste commun — il pose ce que le presse-papiers contient. */
- (void)copyCard:(id)sender;
- (void)cutCard:(id)sender;
- (void)duplicateCard:(id)sender;
@end

#endif /* HCview_h */
