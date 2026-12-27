//
//  AppDelegate.m
//  HC
//

#import "AppDelegate.h"
#include <errno.h>
#include <stdlib.h>   /* calloc/free, pour la liste du menu Recent */
#include <string.h>
#include <pwd.h>      /* getpwuid : le vrai dossier personnel, hors conteneur */
#include <unistd.h>   /* getuid */
#import "HCicons.h"   /* hcicon_id_for_text */
#import "HCview.h"
#import "HCdialogs.h"
#import "HCtext.h"     /* style_titre_menu, pour le menu Style */
#import "hc_core.h"
#import "hc_file.h"
#import "hc_origine.h"   /* lire une pile au format d'HyperCard */
#import "hc_importe.h"   /* et en bâtir une des nôtres */
#import "Hcdocument.h"

/* ═══ LA TAILLE D'UNE PILE NEUVE ═══════════════════════════════════════════
 *
 * Idée de l'utilisatrice, le 24 décembre : New Stack propose une liste de
 * formats, pour dessiner des flyers et des cartes de vœux. La même fenêtre
 * que HC-Web (FORMATS, web/index.html), les mêmes noms et les mêmes nombres.
 *
 * Un pixel vaut un point, 72 au pouce : « print card » imprime une carte à
 * sa taille réelle tant qu'elle tient dans la page (HCprint.m). La carte
 * classique est choisie d'office. Les tailles que proposait HyperCard ne sont
 * pas mesurées : elles n'y sont pas. */
static const struct { const char *nom; int l, h; } FORMATS_PILE[] = {
    { "HyperCard", 0, 0 },                     /* 0 : le titre d'un groupe */
    { "Classic", 512, 342 },
    { "Cards", 0, 0 },
    { "Postcard A6", 420, 298 },
    { "Postcard 4 × 6 in", 432, 288 },
    { "Greeting card 5 × 7 in", 360, 504 },
    { "Greeting card, square 14 cm", 397, 397 },
    { "Flyers", 0, 0 },
    { "Flyer A5", 420, 595 },
    { "Flyer half letter", 396, 612 },
    { "Flyer DL 10 × 21 cm", 283, 595 },
    { "Pages", 0, 0 },
    { "A4", 595, 842 },
    { "US Letter", 612, 792 },
};
#define NFORMATS_PILE ((int)(sizeof FORMATS_PILE / sizeof FORMATS_PILE[0]))

@interface HCFormatPile : NSObject <NSTextFieldDelegate>
@property (strong) NSView        *vue;
@property (strong) NSTextField   *nom, *champL, *champH, *papier;
@property (strong) NSPopUpButton *liste;
@property (strong) NSButton      *paysage;
@end

@implementation HCFormatPile

static NSTextField *format_etiquette(NSView *v, NSString *s, NSRect r)
{
    NSTextField *e = [[NSTextField alloc] initWithFrame:r];
    [e setStringValue:s];
    [e setEditable:NO]; [e setSelectable:NO];
    [e setBezeled:NO];  [e setDrawsBackground:NO];
    [v addSubview:e];
    return e;
}

/* Un nombre de la fenêtre, ramené entre les bornes de HC-Web. */
static int format_borne(NSTextField *c)
{
    NSInteger n = [c integerValue];
    return n < 64 ? 64 : n > 4096 ? 4096 : (int)n;
}

- (int)largeur { return format_borne(self.champL); }
- (int)hauteur { return format_borne(self.champH); }

- (instancetype)init {
    if (!(self = [super init])) return nil;
    NSView *v = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 330, 146)];
    self.vue = v;

    format_etiquette(v, @"Name:", NSMakeRect(0, 121, 74, 18));
    self.nom = [[NSTextField alloc] initWithFrame:NSMakeRect(76, 118, 250, 24)];
    [self.nom setStringValue:@"Untitled"];
    [v addSubview:self.nom];

    format_etiquette(v, @"Card size:", NSMakeRect(0, 88, 74, 18));
    self.liste = [[NSPopUpButton alloc] initWithFrame:NSMakeRect(73, 83, 256, 26)];
    [self.liste setAutoenablesItems:NO];
    NSMenu *m = [self.liste menu];
    for (int i = 0; i < NFORMATS_PILE; i++) {
        NSMenuItem *it = [[NSMenuItem alloc]
            initWithTitle:[NSString stringWithUTF8String:FORMATS_PILE[i].nom]
                   action:nil keyEquivalent:@""];
        [it setTag:i];
        if (FORMATS_PILE[i].l) [it setIndentationLevel:1];
        else                   [it setEnabled:NO];
        [m addItem:it];
    }
    [m addItem:[NSMenuItem separatorItem]];
    NSMenuItem *libre = [[NSMenuItem alloc] initWithTitle:@"Custom" action:nil keyEquivalent:@""];
    [libre setTag:-1];
    [m addItem:libre];
    [self.liste selectItemWithTag:1];
    [self.liste setTarget:self];
    [self.liste setAction:@selector(choisi:)];
    [v addSubview:self.liste];

    format_etiquette(v, @"Width:", NSMakeRect(0, 55, 74, 18));
    self.champL = [[NSTextField alloc] initWithFrame:NSMakeRect(76, 52, 52, 24)];
    format_etiquette(v, @"Height:", NSMakeRect(140, 55, 50, 18));
    self.champH = [[NSTextField alloc] initWithFrame:NSMakeRect(192, 52, 52, 24)];
    for (NSTextField *c in @[self.champL, self.champH]) {
        [c setDelegate:self];
        [v addSubview:c];
    }
    self.paysage = [NSButton checkboxWithTitle:@"Landscape" target:self
                                        action:@selector(couche:)];
    [self.paysage setFrame:NSMakeRect(76, 28, 160, 20)];
    [v addSubview:self.paysage];

    self.papier = format_etiquette(v, @"", NSMakeRect(0, 4, 330, 18));
    [self.papier setFont:[NSFont systemFontOfSize:[NSFont smallSystemFontSize]]];
    [self.papier setTextColor:[NSColor secondaryLabelColor]];
    [self choisi:self.liste];
    return self;
}

/* La case, et la taille sur papier, se déduisent des deux nombres. Une carte
 * plus grande que l'écran dit comment s'y promener. */
- (void)montre {
    int l = [self largeur], h = [self hauteur];
    [self.paysage setState:l > h ? NSControlStateValueOn : NSControlStateValueOff];
    [self.paysage setEnabled:l != h];
    if (hcv_carte_deborde(l, h))
        [self.papier setStringValue:@"Larger than your screen: use Go ▸ Scroll."];
    else
        [self.papier setStringValue:[NSString stringWithFormat:
            @"On paper: %.1f × %.1f cm, %.4g × %.4g in",
            l / 72.0 * 2.54, h / 72.0 * 2.54,
            round(l / 0.72) / 100, round(h / 0.72) / 100]];
}

- (void)choisi:(id)sender {
    (void)sender;
    NSInteger i = [[self.liste selectedItem] tag];
    if (i >= 0 && i < NFORMATS_PILE && FORMATS_PILE[i].l) {
        [self.champL setIntegerValue:FORMATS_PILE[i].l];
        [self.champH setIntegerValue:FORMATS_PILE[i].h];
    }
    [self montre];
}

- (void)couche:(id)sender {
    (void)sender;
    int l = [self largeur], h = [self hauteur];
    [self.champL setIntegerValue:h];
    [self.champH setIntegerValue:l];
    [self montre];
}

- (void)controlTextDidChange:(NSNotification *)n {
    (void)n;
    [self.liste selectItemWithTag:-1];
    [self montre];
}

@end

@interface AppDelegate () <NSMenuDelegate>
@property (strong) IBOutlet NSWindow *window;
@end

@implementation AppDelegate



static Object *gStack = NULL;
/* Chemin du fichier de la pile ouverte, ou nil pour une pile jamais
 * enregistrée. Sert à « go to stack "X" » : HyperCard cherchait d'abord à
 * côté de la pile courante, ce qui permettait à un ensemble de piles de
 * s'appeler entre elles sans chemin absolu. */
static NSString *gStackPath = nil;

/* Piles chargées SANS fenêtre, par « start using ».
 *
 * Elles n'appartiennent à aucun HCDocument — c'est justement ce qui les rend
 * invisibles — donc rien ne les libérerait à la fermeture d'une fenêtre. On
 * les retient ici pour les rendre à l'arrêt du programme. */
static NSMutableArray *gPilesEnUsage = nil;

/* Le compteur de cartes appartient au DOCUMENT : chaque pile numérote les
 * siennes. Voir HCDocument.cardCount. */

/* Pile reclamee par le Finder avant que l'interface existe. Voir
 * application:openFile: plus bas : l'Apple Event d'ouverture arrive ENTRE
 * applicationWillFinishLaunching: et applicationDidFinishLaunching:, donc
 * gView est encore nil au moment ou le Finder nous parle. On met le chemin
 * de cote et on le traite une fois la vue construite. */
static NSString *gPendingOpen = nil;
static NSString *trouver_pile(NSString *nom);   /* plus bas : go to stack */

/* ═══ LE DOSSIER DE TRAVAIL ════════════════════════════════════════════
 *
 * HC TOURNE EN BAC À SABLE : l'App Store l'exige. Un programme en bac à sable
 * ne lit et n'écrit que ce qu'on lui confie — le fichier choisi dans un
 * panneau, celui qu'on double-clique dans le Finder. Rien autour.
 *
 * MESURÉ DANS HC (l'application) par l'utilisatrice le 29 octobre, le bac à
 * sable allumé (docs/mesures/bac_a_sable.txt) : Home ne s'ouvrait plus au
 * lancement, « start using stack "outils" » répondait « pile introuvable »,
 * et l'enregistrement d'une pile était refusé. Les trois ont la même racine.
 *
 * Le remède, décidé avec elle : File ▸ « Choose Working Folder… ». Un
 * dossier choisi UNE fois, que HC garde d'une séance à l'autre sous la forme
 * d'un signet de sécurité — la seule façon qu'a le bac à sable de rendre, au
 * lancement suivant, un accès accordé dans un panneau. HC y cherche Home, et
 * les piles que nomment les scripts ; il peut y écrire librement.
 *
 * C'est l'équivalent, en plus simple, des « Search Paths » de la pile Home
 * d'HyperCard : un dossier au lieu d'une liste, et pas un mot de HyperTalk de
 * plus. Hors bac à sable — un HC compilé sans le droit —, tout marche comme
 * avant, et le dossier de travail s'ajoute aux endroits déjà fouillés.
 *
 * gDossierTravail garde son accès ouvert toute la séance : on ne le referme
 * qu'en en choisissant un autre. */
static NSString *const HC_CLE_DOSSIER = @"HCWorkingFolder";
static NSURL *gDossierTravail = nil;

/* Le VRAI dossier Documents de l'utilisatrice.
 *
 * En bac à sable, NSSearchPathForDirectoriesInDomains rend celui du
 * CONTENEUR, ~/Library/Containers/fr.labynet.HC/Data/Documents : caché, vide,
 * et sans rapport avec le sien. Proposer celui-là dans un panneau, c'est
 * envoyer ses piles là où le Finder ne les montre pas. Le dossier personnel
 * se lit donc dans la base des comptes, qui ne connaît pas le conteneur. */
static NSURL *dossier_documents(void)
{
    const struct passwd *pw = getpwuid(getuid());
    NSString *maison = (pw && pw->pw_dir) ? [NSString stringWithUTF8String:pw->pw_dir]
                                          : NSHomeDirectory();
    return [NSURL fileURLWithPath:[maison stringByAppendingPathComponent:@"Documents"]
                      isDirectory:YES];
}

/* Retient le dossier pour les séances suivantes. À appeler pendant que
 * l'accès est ouvert — juste après le panneau —, sans quoi le signet ne
 * porte aucun droit. */
static BOOL dossier_travail_retient(NSURL *url)
{
    NSError *err = nil;
    NSData *signet = [url bookmarkDataWithOptions:NSURLBookmarkCreationWithSecurityScope
                   includingResourceValuesForKeys:nil
                                    relativeToURL:nil
                                            error:&err];
    if (!signet) {
        NSLog(@"dossier de travail : signet impossible pour %@ (%@)", [url path], err);
        return NO;
    }
    [[NSUserDefaults standardUserDefaults] setObject:signet forKey:HC_CLE_DOSSIER];
    return YES;
}

/* Au lancement : rouvrir le dossier retenu, s'il y en a un.
 *
 * Un signet « périmé » — le dossier a été déplacé ou renommé — se résout
 * encore ; on le refait alors, pour la fois suivante. Un signet illisible —
 * le dossier a disparu — est oublié sans un mot : HC repart sans dossier de
 * travail, comme au premier lancement, et l'article du menu est là. */
static void dossier_travail_restaure(void)
{
    NSData *signet = [[NSUserDefaults standardUserDefaults] dataForKey:HC_CLE_DOSSIER];
    if (!signet) return;
    BOOL perime = NO;
    NSError *err = nil;
    NSURL *url = [NSURL URLByResolvingBookmarkData:signet
                                           options:NSURLBookmarkResolutionWithSecurityScope
                                     relativeToURL:nil
                               bookmarkDataIsStale:&perime
                                             error:&err];
    if (!url) {
        NSLog(@"dossier de travail : signet illisible, oublié (%@)", err);
        [[NSUserDefaults standardUserDefaults] removeObjectForKey:HC_CLE_DOSSIER];
        return;
    }
    /* Hors bac à sable, ceci peut rendre NO sans que rien manque : le
     * dossier est lisible de toute façon. On le garde donc dans les deux cas. */
    if (![url startAccessingSecurityScopedResource])
        NSLog(@"dossier de travail : pas d'accès ouvert sur %@", [url path]);
    gDossierTravail = url;
    if (perime) dossier_travail_retient(url);
}
static BOOL gLancee = NO;      /* vrai une fois applicationDidFinishLaunching passé */

/* AU LANCEMENT, startUp AVANT openStack, COMME HYPERCARD.
 *
 * MESURÉ DANS HYPERCARD 2.4.1 sous Basilisk II (System 7.5.3), le 1er
 * décembre 2026, avec une pile sonde lancée d'un double-clic dans le Finder,
 * trois fois : startUp (à la carte de la pile lancée, qui le passe à Home),
 * puis openStack, openBackground, openCard ; ni resume ni resumeStack
 * (docs/mesures/lancement.txt). Relevé DANS HC le 2 décembre : openStack,
 * startUp, resume.
 *
 * La pile posée dans la fenêtre vierge pendant le lancement
 * (loadStackAtPath:, installStack:) ne reçoit donc pas openStack tout de
 * suite : elle est retenue ici, et applicationDidFinishLaunching: le lui
 * envoie juste après startUp. Hors du lancement, rien ne change. */
static HCDocument *gOpenStackRetenu = nil;

static void envoie_openStack(HCDocument *d, Object *st) {
    if (!gLancee) gOpenStackRetenu = d;      /* après startUp, plus bas */
    else          [d envoiePile:"openStack"];
    /* L'empreinte APRÈS openStack, comme dans documentWithStack: ; retenu,
     * elle se reprend une seconde fois quand il part. */
    hcv_pile_peinte_oublie(st);
    d.empreinte = hc_empreinte(st);
}

/* Tous les articles de la barre de menus, sous-menus compris. Récursif parce
 * qu'un raccourci peut se cacher à deux niveaux — Format ▸ Font ▸ Bold. */
static void hc_menus_parcourir(NSMenu *m, void (^bloc)(NSMenuItem *))
{
    if (!m) return;
    for (NSMenuItem *it in [m itemArray]) {
        bloc(it);
        if ([it submenu]) hc_menus_parcourir([it submenu], bloc);
    }
}

/* Retrouve le menu Fichier fourni par le nib.
 *
 * Le chercher par son titre serait fragile : il s'appelle « File » ou
 * « Fichier » selon la langue du système, et le nib n'est pas localisé. On le
 * reconnaît donc à son CONTENU — c'est celui qui porte print: ou
 * runPageLayout:, deux actions qu'AppKit n'y met jamais par hasard.
 *
 * À défaut, on prend le deuxième menu de la barre : le premier est toujours
 * le menu d'application, le suivant est Fichier dans tous les gabarits. */
static NSMenu *find_file_menu(void)
{
    NSMenu *main = [NSApp mainMenu];
    if (!main) return nil;

    for (NSMenuItem *top in [main itemArray]) {
        NSMenu *sub = [top submenu];
        if (!sub) continue;
        for (NSMenuItem *it in [sub itemArray])
            if ([it action] == @selector(print:) ||
                [it action] == @selector(runPageLayout:))
                return sub;
    }
    return [main numberOfItems] > 1 ? [[main itemAtIndex:1] submenu] : nil;
}
/* Un article de menu qui porte son nom d'HyperCard n'a rien à traduire : on
 * le donne tel quel à hc_do_menu, qui l'envoie d'abord à la pile sous forme
 * de message doMenu et ne l'exécute que si personne ne l'intercepte. C'est le
 * chemin qu'HyperCard faisait suivre à TOUT choix de menu, et celui que
 * devront prendre les autres articles quand on les y branchera. */
/* Le sous-menu Recent, reconstruit à chaque ouverture. */
static NSMenu *gRecentMenu = nil;

/* Cocoa appelle ceci juste avant d'afficher le sous-menu : c'est là, et
 * seulement là, que l'historique est à jour. */
- (void)menuNeedsUpdate:(NSMenu *)menu
{
    if (menu != gRecentMenu) return;
    [menu removeAllItems];

    /* SANS DOUBLON. La pile brute en contient forcément — un aller-retour
     * entre deux cartes y inscrit la première deux fois — et le menu finissait
     * par montrer la même carte trois ou quatre fois. HyperCard ne faisait
     * jamais cela : revisiter une carte y remontait sa vignette au lieu d'en
     * ajouter une seconde. */
    int brut = hc_recent_count();
    if (brut <= 0) {
        NSMenuItem *vide = [[NSMenuItem alloc] initWithTitle:@"(none)"
                                                      action:NULL
                                               keyEquivalent:@""];
        [vide setEnabled:NO];
        [menu addItem:vide];
        return;
    }
    Object **vues = calloc((size_t)brut, sizeof *vues);
    if (!vues) return;
    int n = hc_recent_distinct(vues, brut);

    /* Rang 0 est la carte COURANTE — celle qu'on regarde. L'énumérer
     * n'offrirait qu'un aller vers soi-même, donc on part de 1. */
    for (int i = 1; i < n; i++) {
        Object *c = vues[i];
        if (!c) continue;
        char buf[256];
        hc_describe(c, buf, sizeof buf);
        NSMenuItem *mi = [[NSMenuItem alloc]
                             initWithTitle:hcv_texte(buf)
                                    action:@selector(goRecentItem:)
                             keyEquivalent:@""];
        [mi setTarget:self];
        /* La CARTE elle-même, pas son rang.
         *
         * Le rang était relu au clic dans une liste reconstruite : entre
         * l'ouverture du menu et le clic, une navigation — un « on idle »
         * suffit — pouvait changer l'historique, et le rang désignait alors
         * une autre carte. Un pointeur ne bouge pas, et hc_go_card vérifie
         * qu'il vit encore avant de s'en servir. */
        [mi setRepresentedObject:[NSValue valueWithPointer:c]];
        [menu addItem:mi];
    }
    free(vues);
    if ([menu numberOfItems] == 0) {
        NSMenuItem *vide = [[NSMenuItem alloc] initWithTitle:@"(none)"
                                                      action:NULL
                                               keyEquivalent:@""];
        [vide setEnabled:NO];
        [menu addItem:vide];
    }
}

/* La carte voyage dans representedObject : le TITRE ne suffirait pas à la
 * désigner — deux cartes peuvent porter le même nom — et un rang ne survit pas
 * à un historique qui change pendant que le menu est ouvert. */
/* « Show Balloons » / « Hide Balloons », comme le menu des bulles de
 * System 7 : l'article dit ce qu'il fera. */
- (void)basculeBulles:(NSMenuItem *)mi
{
    hcv_bulles_bascule();
    [mi setTitle:hcv_bulles_allumees() ? @"Hide Balloons" : @"Show Balloons"];
}

- (void)goRecentItem:(id)sender
{
    NSValue *v = [sender representedObject];
    Object *cible = v ? (Object *)[v pointerValue] : NULL;
    if (!cible) return;

    [gView prepareForCardChange];
    /* hc_go_card refuse une carte disparue depuis la construction du menu :
     * supprimer une carte laisse un article qui la nomme encore. */
    if (!hc_go_card(cible)) return;

    /* Même raison qu'au-dessus dans goMenuItem: : un clic de menu ne fait
     * tourner aucune boucle, personne ne consomme le drapeau du noyau, et
     * l'écran resterait sur la carte précédente. */
    (void)hc_take_visual_dirty();
    [gView updateWindowTitle];
    [gView setNeedsDisplay:YES];
}

- (void)goMenuItem:(id)sender
{
    NSString *t = [sender title];
    if (!t) return;

    [gView prepareForCardChange];
    hc_do_menu([t UTF8String]);

    /* ET REDESSINER — c'est ce qui manquait.
     *
     * Le chemin des SCRIPTS obtient son rafraîchissement de cocoa_idle,
     * appelée à chaque respiration de la boucle d'exécution : elle consomme
     * le drapeau du noyau et invalide la vue. Un clic de menu ne fait tourner
     * aucune boucle, personne ne consommait donc le drapeau, et la carte
     * courante changeait SANS que l'écran bouge.
     *
     * D'où l'illusion que seul « First » fonctionnait : après plusieurs
     * « Next » silencieux, il ramenait la carte courante sur celle que
     * l'écran montrait encore, et l'affichage redevenait juste — non parce
     * qu'il s'était rafraîchi, mais parce que la réalité l'avait rejoint.
     *
     * On consomme le drapeau nous-mêmes pour ne pas laisser à la prochaine
     * respiration une invalidation TOTALE dont on vient de faire l'ouvrage. */
    (void)hc_take_visual_dirty();
    [gView updateWindowTitle];
    [gView setNeedsDisplay:YES];
}

- (void)applicationDidFinishLaunching:(NSNotification *)aNotification {
    /* Apprendre au noyau à lire un nom d'icône.
     *
     * hc_core est du C99 et ne peut pas inclure HCicons.h, qui importe Cocoa :
     * on lui dépose donc la fonction. Sans cette ligne « set the icon of me to
     * "Close Box" » retomberait sur atoi, c'est-à-dire sur 0 — aucune icône,
     * et sans le moindre message. À poser avant qu'un script puisse tourner. */
    hc_set_icon_resolver(hcicon_id_for_text);
    /* Et de quoi lui dire si un numéro est déjà pris par une icône d'origine,
     * quand il transplante les icônes d'une carte collée. */
    hc_set_icon_builtin_check(hcicon_builtin_has);

    /* UNE GRAINE NEUVE POUR LE HASARD, à chaque lancement.
     *
     * Le noyau tire par rand(), et personne n'appelait srand : la graine
     * restait 1, et random rejouait — en principe — la même suite à chaque
     * ouverture de HC. Relevé à la lecture du code le 28 novembre, en
     * écrivant le harnais des dessins ; NON MESURÉ dans l'application.
     * arc4random tire la graine, bornée au domaine de « the randomSeed », qui
     * la relira. Avant qu'un script puisse tourner. */
    hc_graine_hasard((int)(arc4random() & 0x7FFFFFFF));

    /* Pile vide au démarrage : une carte sur un fond, rien de plus.
     * La pile de démonstration qui vivait ici — deux cartes, trois boutons et
     * leurs scripts — a fait son temps : « Nouvelle pile » et « Ouvrir » sont
     * en place, et le programme n'a plus à se fabriquer un contenu factice
     * pour avoir quelque chose à montrer. */
    gStack = hc_new_stack("Untitled");
    /* L'enregistrement auprès du noyau se fait par HCDocument, plus bas :
     * un seul endroit qui décide, plutôt que deux qui pourraient diverger. */
    Object *bg = hc_new_background(gStack, "");      /* sans nom, comme dans HyperCard */
    Object *c1 = hc_new_card(gStack, bg, "");
    hc_set_current_card(c1);

    // --- vue et message box ---
    NSRect frame = [[self.window contentView] bounds];
    HCView *view = [[HCView alloc] initWithFrame:frame];
    [view setAutoresizingMask:NSViewWidthSizable | NSViewHeightSizable];
    [self.window setContentView:view];
    [self.window setTitle:@"HyperCard"];

    /* Ni redimensionnement, ni plein ecran, POUR L'INSTANT : applyStackSize
     * donne sa poignee a la fenetre une fois la vue dans sa vue defilante
     * (HCview.m), et jamais avant. Le calque de peinture est cree
     * a la taille de la vue, et le laisser changer en cours de route le fait
     * repartir du PNG enregistre : tout ce qui a ete peint depuis la derniere
     * sauvegarde disparait. Voir paint_bitmap.
     *
     * Cette fenetre-ci vient du nib, donc son masque s'y regle aussi — on le
     * corrige ici pour que la raison soit lisible avec le reste du code. Les
     * piles ouvertes ensuite passent par HCDocument, qui fait de meme. */
    [self.window setStyleMask:([self.window styleMask]
                               & ~NSWindowStyleMaskResizable)];
    [self.window setCollectionBehavior:NSWindowCollectionBehaviorFullScreenNone];

    /* Le document initial, autour de la fenêtre venue du nib.
     *
     * Une seule pile est ouverte pour l'instant, mais elle passe déjà par
     * HCDocument : c'est ce qui permettra d'en ouvrir d'autres sans que le
     * reste du programme ait à changer. gView désigne toujours la vue active,
     * et HCDocument la fait suivre. */
    HCDocument *doc = [[HCDocument alloc] init];
    doc.stack  = gStack;
    doc.window = self.window;
    doc.view   = view;
    [self.window setDelegate:doc];
    [doc registerDocument];

    [view installMessageBox];
    [view installToolPalette];
    [view installPatternPalette];
    [view installWidthPalette];
    [view applyStackSize];

    /* --- menu « Pile » : nos commandes propres, ajoutées en bout de barre.
     * Le menu Fichier, lui, vient du nib et se remplit plus bas. --- */
        NSMenu *mainMenu = [NSApp mainMenu];
        NSMenuItem *fileItem = [[NSMenuItem alloc] init];
        NSMenu *fileMenu = [[NSMenu alloc] initWithTitle:@"Objects"];
    NSMenuItem *siItem = [[NSMenuItem alloc] initWithTitle:@"Stack Info…"
                                                        action:@selector(showStackInfo)
                                                 keyEquivalent:@""];
        /* ATTENTION, PIÈGE : `view` est la vue de la PREMIÈRE fenêtre, celle
         * qui existe au moment où la barre de menus se construit. Elle ne
         * change plus ensuite, quel que soit le nombre de piles ouvertes.
         *
         * Une action de menu qui lit l'état de SA vue — [self documentCard],
         * [self bounds] — travaille donc sur la mauvaise pile dès qu'il y a
         * deux fenêtres. « Clear Picture » choisi dans une pile effaçait la
         * carte d'une autre ; paintOpTag: en portait dix-huit occurrences.
         *
         * Les actions qui passent par hc_current_card() ou par les macros
         * gDoc-> n'ont pas ce problème : elles désignent le document ACTIF.
         * C'est le cas de toutes les autres, vérifié — mais la prochaine
         * qu'on écrira ne le sera pas d'office.
         *
         * « Vérifié » ne l'était pas pour les panneaux : Card Info…, Bkgnd
         * Info…, Stack Info… et Icon… prennent bien leur objet au noyau, mais
         * font de `self` la cible de leurs boutons et la vue qu'ils
         * redessinent. Relevé le 26 octobre par le panneau Icônes, qui perdait
         * les icônes de la pile tant que la première fenêtre restait ouverte.
         * Tous quatre passent maintenant la main à gView en entrant
         * (HCdialogs.m, editIcon:).
         *
         * RÈGLE : une action de menu ne lit jamais `self` pour savoir sur
         * quoi travailler. Elle demande au noyau, ou à gView. */
        [siItem setTarget:view];
        [fileMenu addItem:siItem];
        /* Les modules de la pile : ses XCMD et XFCN en WebAssembly (hc_wasm.h).
         * Décidé par l'utilisatrice le 16 octobre, à côté de Stack Info. */
        NSMenuItem *moItem = [[NSMenuItem alloc] initWithTitle:@"Modules…"
                                                        action:@selector(showModules)
                                                 keyEquivalent:@""];
        [moItem setTarget:view];
        [fileMenu addItem:moItem];
        [fileMenu addItemWithTitle:@"New Card"
                            action:@selector(newCard:)
                     keyEquivalent:@"n"];
        /* Pas de raccourci : une suppression irréversible ne doit pas être à
         * une frappe de distance d'une commande voisine. */
        [fileMenu addItemWithTitle:@"Delete Card"
                            action:@selector(deleteCard:)
                     keyEquivalent:@""];
    NSMenuItem *ciItem = [[NSMenuItem alloc] initWithTitle:@"Card Info…"
                                                        action:@selector(showCardInfo)
                                                 keyEquivalent:@""];
        [ciItem setTarget:view];
        [fileMenu addItem:ciItem];

        /* --- l'ordre de superposition ---
         *
         * Leur place chez HyperCard : dans le menu Objets, après les Info et
         * avant les créations. ⌘+ et ⌘− comme là-bas.
         *
         * La cible est posée explicitement, comme pour les voisins servis par
         * la vue : sans elle l'envoi remonte la chaîne des réponses, et un
         * champ en cours d'édition pourrait avaler le message. Les deux se
         * grisent d'eux-mêmes — voir validateMenuItem: — faute d'objet
         * sélectionné, et chacun à son extrémité. */
        [fileMenu addItem:[NSMenuItem separatorItem]];
        NSMenuItem *bcItem = [[NSMenuItem alloc] initWithTitle:@"Bring Closer"
                                                        action:@selector(bringCloser:)
                                                 keyEquivalent:@"+"];
        [bcItem setTarget:view];
        [fileMenu addItem:bcItem];
        NSMenuItem *sfItem = [[NSMenuItem alloc] initWithTitle:@"Send Farther"
                                                        action:@selector(sendFarther:)
                                                 keyEquivalent:@"-"];
        [sfItem setTarget:view];
        [fileMenu addItem:sfItem];

        [fileMenu addItem:[NSMenuItem separatorItem]];
        NSMenuItem *bgItem = [[NSMenuItem alloc] initWithTitle:@"Background"
                                                        action:@selector(toggleBackground:)
                                                 keyEquivalent:@"b"];
        [bgItem setTarget:view];
        [fileMenu addItem:bgItem];
        [fileItem setSubmenu:fileMenu];
        [mainMenu addItem:fileItem];
    /* New Button et New Field, avant New Background : l'ordre du menu
     * Objects d'HyperCard. Ils manquaient — signalé par l'utilisatrice le
     * 17 octobre. Sans raccourci. */
    NSMenuItem *nbtItem = [[NSMenuItem alloc] initWithTitle:@"New Button"
                                                        action:@selector(newButton:)
                                                 keyEquivalent:@""];
        [nbtItem setTarget:view];
        [fileMenu addItem:nbtItem];
    NSMenuItem *nfdItem = [[NSMenuItem alloc] initWithTitle:@"New Field"
                                                        action:@selector(newField:)
                                                 keyEquivalent:@""];
        [nfdItem setTarget:view];
        [fileMenu addItem:nfdItem];
    NSMenuItem *nbItem = [[NSMenuItem alloc] initWithTitle:@"New Background"
                                                        action:@selector(newBackground:)
                                                 keyEquivalent:@""];
        [nbItem setTarget:view];
        [fileMenu addItem:nbItem];

        NSMenuItem *biItem = [[NSMenuItem alloc] initWithTitle:@"Bkgnd Info…"
                                                        action:@selector(showBackgroundInfo)
                                                 keyEquivalent:@""];
        [biItem setTarget:view];
        [fileMenu addItem:biItem];

    /* --- menu Fichier : ouvrir et enregistrer ---
     * Leur place naturelle, et celle où tout utilisateur de Mac va les
     * chercher. On les met en tête, avant Fermer et Imprimer.
     *
     * La cible est posée explicitement : sans elle l'envoi remonte la chaîne
     * des réponses, qui part du premier répondant — donc de la vue, puis de
     * la fenêtre. Le délégué d'application n'y figure qu'en dernier recours,
     * et un champ en cours d'édition pourrait avaler le message avant lui. */
    NSMenu *sysFile = find_file_menu();
    if (sysFile) {
        /* Faire le ménage AVANT d'insérer les nôtres, sinon les index de
         * l'insertion se décalent.
         *
         * Le nib apporte les commandes de document standard d'AppKit — New,
         * Open…, Open Recent, Save…, Save As… — qui ne mènent nulle part ici :
         * ce programme ne repose pas sur NSDocument, et elles restent grisées
         * en doublon des nôtres. On les retire par leur ACTION et non par leur
         * titre, qui change avec la langue du système.
         *
         * Print et Page Setup restent : ils serviront le jour où l'impression
         * d'une carte sera écrite. */
        SEL morts[] = {
            @selector(newDocument:),
            @selector(openDocument:),
            @selector(saveDocument:),
            @selector(saveDocumentAs:),
            @selector(saveDocumentTo:),
            @selector(revertDocumentToSaved:),
        };
        for (NSInteger i = [sysFile numberOfItems] - 1; i >= 0; i--) {
            NSMenuItem *it = [sysFile itemAtIndex:i];

            /* « Open Recent » n'a pas d'action propre : c'est un sous-menu
             * peuplé par le contrôleur de documents. On le reconnaît à ce
             * qu'il porte un sous-menu contenant clearRecentDocuments:. */
            BOOL recent = NO;
            for (NSMenuItem *sub in [[it submenu] itemArray])
                if ([sub action] == @selector(clearRecentDocuments:)) { recent = YES; break; }

            BOOL mort = recent;
            for (unsigned k = 0; !mort && k < sizeof morts / sizeof *morts; k++)
                if ([it action] == morts[k]) mort = YES;

            if (mort) [sysFile removeItemAtIndex:i];
        }

        /* Deux séparateurs qui se suivent, ou un séparateur en tête, sont ce
         * que laisse toujours une suppression d'entrées. */
        for (NSInteger i = [sysFile numberOfItems] - 1; i >= 0; i--) {
            if (![[sysFile itemAtIndex:i] isSeparatorItem]) continue;
            if (i == 0 || i == [sysFile numberOfItems] - 1 ||
                [[sysFile itemAtIndex:i-1] isSeparatorItem])
                [sysFile removeItemAtIndex:i];
        }

        /* HyperCard réservait Cmd-N à « Nouvelle carte », et laissait
         * « Nouvelle pile » sans raccourci. On garde cette répartition : c'est
         * la carte qu'on crée cent fois par séance, pas la pile. */
        NSMenuItem *np = [[NSMenuItem alloc] initWithTitle:@"New Stack…"
                                                    action:@selector(newStack:)
                                             keyEquivalent:@""];
        [np setTarget:self];

        NSMenuItem *op = [[NSMenuItem alloc] initWithTitle:@"Open Stack…"
                                                    action:@selector(openStack:)
                                             keyEquivalent:@"o"];
        [op setTarget:self];

        NSMenuItem *sv = [[NSMenuItem alloc] initWithTitle:@"Save a Copy…"
                                                    action:@selector(saveStack:)
                                             keyEquivalent:@"s"];
        [sv setTarget:self];

        /* Le dossier de travail : voir son en-tête, plus haut. Dans le menu
         * File, décidé par l'utilisatrice le 29 octobre. */
        NSMenuItem *wf = [[NSMenuItem alloc] initWithTitle:@"Choose Working Folder…"
                                                    action:@selector(chooseWorkingFolder:)
                                             keyEquivalent:@""];
        [wf setTarget:self];

        NSMenuItem *dm = [[NSMenuItem alloc] initWithTitle:@"Load Demos…"
                                                    action:@selector(loadDemos:)
                                             keyEquivalent:@""];
        [dm setTarget:self];

        [sysFile insertItem:np atIndex:0];
        [sysFile insertItem:op atIndex:1];
        [sysFile insertItem:sv atIndex:2];
        [sysFile insertItem:wf atIndex:3];
        [sysFile insertItem:dm atIndex:4];
        [sysFile insertItem:[NSMenuItem separatorItem] atIndex:5];
    } else {
        /* Nib inattendu : plutôt que de perdre les deux commandes, on les
         * laisse dans le menu Pile, là où elles étaient. */
        [fileMenu addItem:[NSMenuItem separatorItem]];
        NSMenuItem *np = [fileMenu addItemWithTitle:@"New Stack…"
                                             action:@selector(newStack:)
                                      keyEquivalent:@""];
        [np setTarget:self];
        NSMenuItem *op = [fileMenu addItemWithTitle:@"Open Stack…"
                                             action:@selector(openStack:)
                                      keyEquivalent:@"o"];
        [op setTarget:self];
        NSMenuItem *sv = [fileMenu addItemWithTitle:@"Save a Copy…"
                                             action:@selector(saveStack:)
                                      keyEquivalent:@"s"];
        [sv setTarget:self];
        NSMenuItem *wf = [fileMenu addItemWithTitle:@"Choose Working Folder…"
                                             action:@selector(chooseWorkingFolder:)
                                      keyEquivalent:@""];
        [wf setTarget:self];
        NSMenuItem *dm = [fileMenu addItemWithTitle:@"Load Demos…"
                                             action:@selector(loadDemos:)
                                      keyEquivalent:@""];
        [dm setTarget:self];
    }

    /* « LEAVE A COMMENT… », sous « About HC » dans le menu de l'application.
     * Voulu par l'utilisatrice le 24 novembre, pour la 1.1 : une page de
     * commentaires sur son site. Le menu de l'application vient du nib ; on
     * y cherche l'article d'À propos par son action, et l'on se pose dessous.
     * Introuvable — un nib inattendu —, rien : le lien reste dans À propos. */
    {
        NSMenu *app = [[[NSApp mainMenu] itemAtIndex:0] submenu];
        NSInteger i = app ? [app indexOfItemWithTarget:nil andAction:@selector(hcAPropos:)] : -1;
        if (i >= 0) {
            NSMenuItem *cm = [[NSMenuItem alloc] initWithTitle:@"Leave a Comment…"
                                                        action:@selector(laisseCommentaire:)
                                                 keyEquivalent:@""];
            [cm setTarget:self];
            [app insertItem:cm atIndex:i + 1];
        }
    }

    /* --- menu « Outils » : afficher ou masquer les palettes ---
     * HyperCard laissait refermer ses palettes et les rappeler d'ici, avec une
     * coche devant celles qui sont à l'écran. Une seule entrée par palette,
     * qui bascule : deux entrées « Afficher » et « Masquer » en laisseraient
     * toujours une inutile. Le tag identifie la palette côté vue. */
    /* --- menu Go ---
     *
     * Il n'existait pas. HyperCard en a toujours eu un, et le noyau sait
     * désormais exécuter ses articles seul (hc_do_menu, table MENUS_NOYAU) :
     * il ne manquait que de quoi les CLIQUER.
     *
     * Chaque article passe par hc_do_menu et non par « go next » : c'est ce
     * qui envoie d'abord le message doMenu à la pile, et permet donc à un
     * « on doMenu » de détourner la navigation — tout l'intérêt de la
     * manœuvre. Le titre de l'article EST le nom d'HyperCard, si bien qu'il
     * n'y a rien à traduire.
     *
     * Pas de raccourcis clavier : HyperCard donnait Cmd-1 à Cmd-4 à First,
     * Prev, Next et Last, mais ici ces quatre touches ouvrent déjà les
     * palettes du menu Tools. Entre deux fidélités qui se contredisent, celle
     * qui ne casse rien.
     *
     * « Back » suit maintenant l'historique de navigation du noyau, alimenté
     * à chaque openCard. Il passe par doMenu comme les quatre autres, donc un
     * « on doMenu » de la pile peut le détourner.
     *
     * « Recent » y est maintenant, sous une autre forme : HyperCard ouvrait
     * une palette de vignettes des cartes visitées, nous en faisons un
     * sous-menu qui les NOMME. C'est le même service — revenir à une carte
     * qu'on a vue — rendu avec ce que Cocoa donne pour rien. La vignette
     * demanderait un instantané par carte, que le noyau ne garde pas.
     *
     * Le sous-menu se reconstruit à chaque ouverture (menuNeedsUpdate:) :
     * l'historique change à chaque openCard, et un menu bâti une fois pour
     * toutes montrerait l'état du lancement.
     *
     * « Home » manquait, et HC-Web l'avait : signalé par l'utilisatrice le 24
     * décembre. Le noyau le sert depuis longtemps (MENUS_NOYAU, « go home »)
     * et dit la faute quand il n'y a pas de pile Home sous la main. L'ordre
     * est celui de HC-Web : Back, Home, puis les quatre directions. */
    NSMenuItem *goItem = [[NSMenuItem alloc] init];
    NSMenu *goMenu = [[NSMenu alloc] initWithTitle:@"Go"];
    for (NSString *t in @[ @"Back", @"Home", @"-", @"First", @"Prev", @"Next", @"Last" ]) {
        if ([t isEqualToString:@"-"]) {
            [goMenu addItem:[NSMenuItem separatorItem]];
            continue;
        }
        NSMenuItem *mi = [[NSMenuItem alloc] initWithTitle:t
                                                    action:@selector(goMenuItem:)
                                             keyEquivalent:@""];
        [mi setTarget:self];
        [goMenu addItem:mi];
    }
    [goMenu addItem:[NSMenuItem separatorItem]];

    NSMenuItem *recentItem = [[NSMenuItem alloc] initWithTitle:@"Recent"
                                                        action:NULL
                                                 keyEquivalent:@""];
    gRecentMenu = [[NSMenu alloc] initWithTitle:@"Recent"];
    [gRecentMenu setDelegate:self];
    [recentItem setSubmenu:gRecentMenu];
    [goMenu addItem:recentItem];

    /* « Scroll », au menu Go comme dans HyperCard — dit par l'utilisatrice le
     * 24 décembre. Sa place exacte dans le menu n'est pas mesurée. */
    NSMenuItem *defItem = [[NSMenuItem alloc] initWithTitle:@"Scroll"
                                                     action:@selector(togglePalette:)
                                              keyEquivalent:@""];
    [defItem setTag:7];
    [defItem setTarget:view];
    [goMenu addItem:defItem];

    [goItem setSubmenu:goMenu];
    [mainMenu addItem:goItem];

    /* --- menu Paint ---
     *
     * Les articles d'image d'HyperCard, dans son ordre. Ce commentaire a dit
     * longtemps qu'il en manquait sept — « Select, Fill, Pickup, Opaque,
     * Transparent, Keep et Revert » —, et il est resté tel quel pendant que
     * Fill, Keep et Revert arrivaient. Un commentaire qui recense ce qui
     * manque vieillit mal : il devient une liste de reproches périmés.
     *
     * Ce qu'on a maintenant : la sélection, l'effacement, les cinq
     * transformations, les quatre rotations et retournements, le mode de
     * fond, et les deux articles de séance.
     *
     * CE COMMENTAIRE A LONGTEMPS DIT QU'IL MANQUAIT « Pickup ». Vérification
     * faite sur une vraie HyperCard : cet article n'existe pas. Il était donc
     * reproché au menu de ne pas contenir quelque chose qui n'a jamais été là,
     * et l'affirmation avait l'autorité d'un commentaire sans en avoir la
     * source. Un manque inventé se recopie aussi bien qu'un manque réel.
     *
     * Pas de raccourcis clavier : ceux d'HyperCard sont pris ici (⌘S pour
     * enregistrer, ⌘A pour tout sélectionner), et deux fidélités qui se
     * contredisent se tranchent en faveur de celle qui ne casse rien.
     *
     * validateMenuItem: les grise tant qu'il n'y a pas de sélection de
     * peinture — c'est ce que faisait HyperCard, et c'est plus sûr que de les
     * laisser cliquables pour ne rien faire. */
    NSMenuItem *paintItem = [[NSMenuItem alloc] init];
    NSMenu *paintMenu = [[NSMenu alloc] initWithTitle:@"Paint"];
    struct { NSString *titre; NSInteger tag; } peint[] = {
        /* En haut, les deux qui ne transforment pas : l'un FAIT la sélection
         * que tous les autres exigent, l'autre la vide — ou vide le calque
         * entier s'il n'y en a pas. Ils existaient pour les scripts
         * (« doMenu "Select All" ») et pour eux seuls : aucun article ne les
         * servait, si bien qu'on ne pouvait ni tout sélectionner ni effacer à
         * la souris. */
        { @"Select All",      HCV_PAINT_SELECTALL },
        { @"Clear Picture",   HCV_PAINT_CLEAR     },
        { nil,                0                   },   /* séparateur */
        { @"Fill",            HCV_PAINT_FILL    },
        { @"Invert",          HCV_PAINT_INVERT  },
        { @"Darken",          HCV_PAINT_DARKEN  },
        { @"Lighten",         HCV_PAINT_LIGHTEN },
        { @"Trace Edges",     HCV_PAINT_TRACE   },
        { nil,                0                 },   /* séparateur */
        { @"Rotate Left",     HCV_PAINT_ROTL    },
        { @"Rotate Right",    HCV_PAINT_ROTR    },
        { @"Flip Vertical",   HCV_PAINT_FLIPV   },
        { @"Flip Horizontal", HCV_PAINT_FLIPH   },
        { nil,                0                 },   /* séparateur */
        /* Le MODE de fond, pas une action : les deux portent une coche, et
         * validateMenuItem: dit lequel est en cours. La palette des outils
         * porte la même bascule et lit la même variable — elles ne peuvent
         * donc pas se contredire. « Transparent » n'était jusqu'ici ni dans
         * un menu ni atteignable par script. */
        { @"Opaque",          HCV_PAINT_OPAQUE      },
        { @"Transparent",     HCV_PAINT_TRANSPARENT },
        { nil,                0                 },   /* séparateur */
        /* En bas du menu, comme dans HyperCard : ce sont les deux seuls
         * articles qui portent sur toute la séance de peinture. */
        { @"Keep",            HCV_PAINT_KEEP    },
        { @"Revert",          HCV_PAINT_REVERT  },
    };
    for (int i = 0; i < (int)(sizeof peint / sizeof *peint); i++) {
        if (!peint[i].titre) { [paintMenu addItem:[NSMenuItem separatorItem]]; continue; }
        NSMenuItem *mi = [[NSMenuItem alloc] initWithTitle:peint[i].titre
                                                    action:@selector(paintOp:)
                                             keyEquivalent:@""];
        [mi setTag:peint[i].tag];
        [mi setTarget:view];
        [paintMenu addItem:mi];
        /* DITHER ET FLATTEN COLORS, au menu Paint, après Trace Edges, comme
         * dans HC-Web : ils vivaient dans un autre menu, ce que
         * l'utilisatrice a relevé le 21 décembre (« dithering et flatten
         * colors devraient être dans le menu paint »). Leurs actions ne
         * changent pas ; ⌘D reste à Dither. */
        if (peint[i].tag == HCV_PAINT_TRACE) {
            NSMenuItem *di = [[NSMenuItem alloc] initWithTitle:@"Dither Selection"
                                                        action:@selector(ditherSelection:)
                                                 keyEquivalent:@"d"];
            [di setTarget:view];
            [paintMenu addItem:di];
            NSMenuItem *fc = [[NSMenuItem alloc] initWithTitle:@"Flatten Colors…"
                                                        action:@selector(flattenColors:)
                                                 keyEquivalent:@""];
            [fc setTarget:view];
            [paintMenu addItem:fc];
        }
    }
    [paintItem setSubmenu:paintMenu];
    [mainMenu addItem:paintItem];

    /* --- menu Options ---
     *
     * HyperCard en met treize ici. HC n'en pose que CINQ, et c'est
     * délibéré : des neuf autres, trois existent déjà ailleurs dans HC et
     * n'auraient ajouté qu'un second chemin vers la même chose —
     *
     *     Draw Filled    la palette d'outils le bascule déjà
     *     Line Size…     menu Tools, ⌘3
     *     Brush Shape…   menu Tools, ⌘4
     *
     * — et les cinq derniers (Edit Pattern… et les quatre transformations
     * libres) n'ont rien derrière eux.
     *
     * « DRAW MULTIPLE » en est sorti le 5 octobre : « HyperTalk Reference »
     * le pose dans sa démonstration « Run the Script », et les outils de
     * forme laissent maintenant leur traînée de copies.
     *
     * « Polygon Sides… » a longtemps été dans cette seconde liste, faute
     * d'outil polygone. Il en sort avec lui.
     *
     * « DRAW CENTERED » Y ÉTAIT AUSSI, sous le motif « la touche Option le
     * fait déjà ». Le geste, oui. Mais l'article de menu n'est pas qu'un
     * geste : il porte un MODE, qui dure, et que « the centered » lit et
     * pose. Une pile réelle — un traceur de courbes qui remet la propriété à
     * faux à chaque idle — tombait en erreur à chaque battement, faute de
     * cette propriété ; et une touche enfoncée ne se lit pas depuis
     * HyperTalk. Une commodité au clavier n'a jamais remplacé un réglage.
     *
     * Un menu de cinq articles a l'air pauvre. Un menu de treize dont huit
     * mentent l'est davantage, et on ne s'en aperçoit qu'après avoir cliqué.
     *
     * LES QUATRE QU'ON POSE n'existaient nulle part ailleurs. La grille sert
     * aux deux gestes qu'on répète le plus — aligner des boutons, tirer un
     * trait droit ; FatBits est le seul moyen de poser un pixel précis ; le
     * nombre de côtés n'avait que « set the polySides » pour se régler ; et
     * le dessin centré n'avait que la touche Option, qu'aucun script
     * n'atteint. */
    NSMenuItem *optItem = [[NSMenuItem alloc] init];
    NSMenu *optMenu = [[NSMenu alloc] initWithTitle:@"Options"];
    struct { NSString *titre; NSInteger tag; } opts[] = {
        { @"Grid",    HCV_PAINT_GRID    },
        { @"FatBits", HCV_PAINT_FATBITS },
        { @"Draw Centered", HCV_PAINT_CENTERED },
        { @"Draw Multiple", HCV_PAINT_MULTIPLE },
        /* Les trois points disent qu'une boîte s'ouvre — la convention Mac,
         * et le titre exact d'HyperCard. */
        { @"Polygon Sides…", HCV_PAINT_POLYSIDES },
    };
    for (int i = 0; i < (int)(sizeof opts / sizeof *opts); i++) {
        NSMenuItem *mi =
            [[NSMenuItem alloc] initWithTitle:opts[i].titre
                                       action:@selector(paintOp:)
                                keyEquivalent:@""];
        [mi setTag:opts[i].tag];
        [mi setTarget:view];
        [optMenu addItem:mi];
        /* L'ANTIALIASING (gAntialias, HCglobals.h) : une coche, décochée au
         * lancement, voulue par l'utilisatrice le 20 décembre. Au menu
         * Options, après Draw Multiple, avec les autres réglages de la
         * peinture, comme dans HC-Web : elle était au menu Tools, et sa main
         * la cherchait ici (le 21 décembre, « c'est plus logique »). */
        if (opts[i].tag == HCV_PAINT_MULTIPLE) {
            NSMenuItem *aa = [[NSMenuItem alloc] initWithTitle:@"Antialiasing"
                                                        action:@selector(toggleAntialias:)
                                                 keyEquivalent:@""];
            [aa setTarget:view];
            [optMenu addItem:aa];
            /* SMOOTH POLYGON (gPolySouple, HCglobals.h), à la même place que
             * dans HC-Web. */
            NSMenuItem *sp = [[NSMenuItem alloc] initWithTitle:@"Smooth Polygon"
                                                        action:@selector(togglePolySouple:)
                                                 keyEquivalent:@""];
            [sp setTarget:view];
            [optMenu addItem:sp];
        }
    }
    [optItem setSubmenu:optMenu];
    [mainMenu addItem:optItem];

    NSMenuItem *toolsItem = [[NSMenuItem alloc] init];
    NSMenu *toolsMenu = [[NSMenu alloc] initWithTitle:@"Tools"];
    struct { NSString *title; NSInteger tag; NSString *key; } pals[] = {
        { @"Tools",     1, @"1" },
        { @"Patterns",  2, @"2" },
        { @"Line Size", 3, @"3" },
        { @"Brushes",   4, @"4" },
        /* Cmd-M, le raccourci d'HyperCard pour la boîte de message. */
        { @"Message",   5, @"m" },
        /* Le Message Watcher (la 1.1) : HyperCard l'a dans son menu
         * Debugger, sans raccourci ; HC n'a pas ce menu. Voir HCview.m. */
        { @"Message Watcher", 6, @"" },
    };
    for (int i = 0; i < (int)(sizeof pals / sizeof *pals); i++) {
        NSMenuItem *mi = [[NSMenuItem alloc] initWithTitle:pals[i].title
                                                    action:@selector(togglePalette:)
                                             keyEquivalent:pals[i].key];
        [mi setTag:pals[i].tag];
        [mi setTarget:view];
        [toolsMenu addItem:mi];
    }
    [toolsItem setSubmenu:toolsMenu];
    [mainMenu addItem:toolsItem];

    /* --- menu Style ---
     *
     * Celui d'HyperCard 2.4.1, relevé dans Basilisk II par l'utilisatrice le
     * 11 octobre : les neuf styles, les six corps, « Other… ». Chaque style
     * s'écrit dans son propre style ; aucun article n'a de raccourci, et
     * l'on n'en invente pas. Il agit sur le texte du champ qu'on édite, et
     * se grise ailleurs (validateMenuItem:, HCview.m).
     *
     * C'est par lui qu'on pose « Group » sur des mots : le lien hypertexte
     * d'HyperCard, qu'un script de champ suit par « the clickText ». */
    NSMenuItem *styleItem = [[NSMenuItem alloc] init];
    NSMenu *styleMenu = [[NSMenu alloc] initWithTitle:@"Style"];
    [styleMenu setAutoenablesItems:YES];
    struct { NSString *titre; NSInteger tag; } styles[] = {
        { @"Plain",     HCV_STYLE_PLAIN },
        { @"Bold",      HC_BOLD      },
        { @"Italic",    HC_ITALIC    },
        { @"Underline", HC_UNDERLINE },
        { @"Outline",   HC_OUTLINE   },
        { @"Shadow",    HC_SHADOW    },
        { @"Condense",  HC_CONDENSE  },
        { @"Extend",    HC_EXTEND    },
        { @"Group",     HC_GROUP     },
    };
    for (int i = 0; i < (int)(sizeof styles / sizeof *styles); i++) {
        NSMenuItem *mi = [[NSMenuItem alloc] initWithTitle:styles[i].titre
                                                    action:@selector(styleMenu:)
                                             keyEquivalent:@""];
        [mi setTag:styles[i].tag];
        [mi setTarget:view];
        /* Group s'écrit droit sur la capture : il ne se voit pas. Plain
         * aussi, évidemment ; les autres montrent ce qu'ils font. */
        if (styles[i].tag != HCV_STYLE_PLAIN && styles[i].tag != HC_GROUP)
            [mi setAttributedTitle:style_titre_menu(styles[i].titre,
                                                    (int)styles[i].tag)];
        [styleMenu addItem:mi];
    }
    [styleMenu addItem:[NSMenuItem separatorItem]];
    static const int corpsMenu[] = { 9, 10, 12, 14, 18, 24 };
    for (int i = 0; i < (int)(sizeof corpsMenu / sizeof *corpsMenu); i++) {
        NSMenuItem *mi = [[NSMenuItem alloc]
            initWithTitle:[NSString stringWithFormat:@"%d", corpsMenu[i]]
                   action:@selector(styleMenu:)
            keyEquivalent:@""];
        [mi setTag:HCV_STYLE_CORPS + corpsMenu[i]];
        [mi setTarget:view];
        [styleMenu addItem:mi];
    }
    [styleMenu addItem:[NSMenuItem separatorItem]];
    {
        NSMenuItem *mi = [[NSMenuItem alloc] initWithTitle:@"Other…"
                                                    action:@selector(styleMenu:)
                                             keyEquivalent:@""];
        [mi setTag:HCV_STYLE_AUTRE];
        [mi setTarget:view];
        [styleMenu addItem:mi];
    }
    [styleItem setSubmenu:styleMenu];
    [mainMenu addItem:styleItem];

    /* --- retirer les menus du gabarit qui ne servent à rien ici ---
     * View, Window et Help viennent du nib d'Xcode. Le premier ne pilote
     * qu'une barre d'outils inexistante ; les deux autres s'adressent à une
     * application à fenêtres multiples et à un livre d'aide qui n'existe pas.
     *
     * L'ordre compte : AppKit garde une référence sur les menus Fenêtre et
     * Aide et continue d'y écrire — la liste des fenêtres ouvertes, l'entrée
     * de recherche d'aide. Il faut donc les lui RENDRE avant de les retirer,
     * sinon il écrit dans un menu qui n'est plus dans la barre.
     *
     * On les reconnaît à leur contenu et non à leur titre, qui suit la langue
     * du système : ce nib n'est pas localisé, mais la barre, elle, l'est. */
    [NSApp setWindowsMenu:nil];
    [NSApp setHelpMenu:nil];

    /* --- menu Edit : ne garder que ce qui a un sens ici ---
     * Le gabarit apporte quatre sous-menus qui s'adressent à un traitement de
     * texte : Find, Spelling and Grammar, Substitutions, Transformations. Rien
     * de tout cela ne s'applique à une pile.
     *
     * Speech reste : HyperCard avait « speak » en HyperTalk via MacinTalk, et
     * des piles entières lisaient leur texte à voix haute.
     *
     * Find est remplacé par la version d'HyperCard : pas de panneau, mais
     * « find "" » préparé dans la boîte de message. */
    NSMenu *editMenu = nil;
    for (NSMenuItem *top in [mainMenu itemArray]) {
        for (NSMenuItem *it in [[top submenu] itemArray])
            if ([it action] == @selector(paste:)) { editMenu = [top submenu]; break; }
        if (editMenu) break;
    }

    if (editMenu) {
        SEL sousMenusMorts[] = {
            @selector(performFindPanelAction:),       /* Find                  */
            @selector(showGuessPanel:),               /* Spelling and Grammar  */
            @selector(checkSpelling:),
            @selector(orderFrontSubstitutionsPanel:), /* Substitutions         */
            @selector(toggleSmartInsertDelete:),
            @selector(uppercaseWord:),                /* Transformations       */
            @selector(capitalizeWord:),
        };
        for (NSInteger i = [editMenu numberOfItems] - 1; i >= 0; i--) {
            NSMenu *sub = [[editMenu itemAtIndex:i] submenu];
            if (!sub) continue;
            BOOL mort = NO;
            for (NSMenuItem *it in [sub itemArray]) {
                for (unsigned k = 0; !mort && k < sizeof sousMenusMorts / sizeof *sousMenusMorts; k++)
                    if ([it action] == sousMenusMorts[k]) mort = YES;
                if (mort) break;
            }
            if (mort) [editMenu removeItemAtIndex:i];
        }

        for (NSInteger i = [editMenu numberOfItems] - 1; i >= 0; i--) {
            if (![[editMenu itemAtIndex:i] isSeparatorItem]) continue;
            if (i == 0 || i == [editMenu numberOfItems] - 1 ||
                [[editMenu itemAtIndex:i-1] isSeparatorItem])
                [editMenu removeItemAtIndex:i];
        }

        [editMenu addItem:[NSMenuItem separatorItem]];
        NSMenuItem *fd = [[NSMenuItem alloc] initWithTitle:@"Find…"
                                                    action:@selector(findInStack:)
                                             keyEquivalent:@"f"];
        [fd setTarget:view];
        [editMenu addItem:fd];

        /* Cartes : articles DISTINCTS de Couper et Copier, comme dans
         * HyperCard. Coller n'en a pas besoin — il pose ce que le
         * presse-papiers contient, carte ou bouton. */
        [editMenu addItem:[NSMenuItem separatorItem]];
        NSMenuItem *cc = [[NSMenuItem alloc] initWithTitle:@"Copy Card"
                                                    action:@selector(copyCard:)
                                             keyEquivalent:@""];
        [cc setTarget:view];
        [editMenu addItem:cc];

        NSMenuItem *xc = [[NSMenuItem alloc] initWithTitle:@"Cut Card"
                                                    action:@selector(cutCard:)
                                             keyEquivalent:@""];
        [xc setTarget:view];
        [editMenu addItem:xc];

        NSMenuItem *dc = [[NSMenuItem alloc] initWithTitle:@"Duplicate Card"
                                                    action:@selector(duplicateCard:)
                                             keyEquivalent:@""];
        [dc setTarget:view];
        [editMenu addItem:dc];

        /* « Icon… » d'HyperCard : ouvre le panneau des icônes, sur le bouton
         * sélectionné s'il y en a un, sinon pour gérer les icônes de la pile
         * (editIcon:, HCdialogs.m).
         *
         * ⌘I. Ce commentaire affirmait « pas de raccourci, HyperCard n'en
         * avait pas » : un souvenir écrit comme un fait. La démonstration
         * commandKeyDown de « HyperTalk Reference » (Apple) dit le contraire —
         * « commandKeyDown "I" -- Shortcut for Icon command in Edit menu » —,
         * et l'utilisatrice l'a vu dans le menu Edit d'HyperCard 2.4.1
         * (Basilisk II) le 9 octobre. */
        NSMenuItem *ic = [[NSMenuItem alloc] initWithTitle:@"Icon…"
                                                    action:@selector(editIcon:)
                                             keyEquivalent:@"i"];
        [ic setTarget:view];
        [editMenu addItem:ic];
    }

    SEL signatures[] = {
        @selector(toggleToolbarShown:),           /* View   */
        @selector(runToolbarCustomizationPalette:),
        @selector(arrangeInFront:),               /* Window */
        @selector(performMiniaturize:),
        @selector(performZoom:),
        @selector(showHelp:),                     /* Help   */
    };
    for (NSInteger i = [mainMenu numberOfItems] - 1; i >= 0; i--) {
        NSMenu *sub = [[mainMenu itemAtIndex:i] submenu];
        if (!sub || sub == toolsMenu || sub == fileMenu || sub == sysFile) continue;

        BOOL mort = NO;
        for (NSMenuItem *it in [sub itemArray]) {
            for (unsigned k = 0; !mort && k < sizeof signatures / sizeof *signatures; k++)
                if ([it action] == signatures[k]) mort = YES;
            if (mort) break;
        }
        if (mort) [mainMenu removeItemAtIndex:i];
    }

    /* --- menu Help : les bulles d'aide ---
     * Le Help du gabarit est parti avec son livre d'aide, qui n'existe pas.
     * Celui-ci ne porte que « Show Balloons », l'article du menu des bulles
     * de System 7 : il allume les bulles que montrent les modules
     * (HMShowBalloon) — l'XCMD Ballons de MAC•CAM, et celles des piles qui
     * la reprendront. Voulu par l'utilisatrice le 17 octobre. */
    {
        NSMenuItem *haut = [[NSMenuItem alloc] initWithTitle:@"Help"
                                                      action:nil
                                               keyEquivalent:@""];
        NSMenu *aide = [[NSMenu alloc] initWithTitle:@"Help"];
        NSMenuItem *b = [[NSMenuItem alloc]
            initWithTitle:hcv_bulles_allumees() ? @"Hide Balloons" : @"Show Balloons"
                   action:@selector(basculeBulles:)
            keyEquivalent:@""];
        [b setTarget:self];
        [aide addItem:b];
        [haut setSubmenu:aide];
        [mainMenu addItem:haut];
    }

    /* ═══ Les raccourcis d'HyperCard passent avant ceux du gabarit ═══════
     *
     * Le nib d'Xcode apporte un menu Format complet, et son « Bold » porte
     * ⌘B — le raccourci d'HyperCard pour passer dans le fond. Deux articles
     * pour une frappe : AppKit n'en sert qu'un, et ce n'était pas le nôtre.
     * Le ⌘B d'HyperCard était donc mort depuis le premier jour, sans que
     * rien ne le dise : un menu ne signale pas qu'on lui a volé sa touche.
     *
     * On tranche comme partout ailleurs ici — en faveur de la fidélité qui
     * ne casse rien. Le raccourci revient à Background ; Bold reste dans son
     * menu, cliquable, et HC a de toute façon sa propre voie pour le style
     * (l'Info du champ, « set the textStyle of word 3 to bold »).
     *
     * La table dit QUI possède chaque frappe, et le balayage retire la
     * touche à tous les autres — y compris à des articles que ce gabarit
     * n'a pas encore et qu'une version future d'Xcode ajoutera. Traiter le
     * seul cas connu aurait demandé de revenir ici à chaque collision, et
     * une collision ne se voit pas : elle se constate des mois plus tard,
     * quand quelqu'un remarque qu'une touche ne fait plus rien.
     *
     * Par ACTION et non par titre, comme les deux ménages plus haut : le
     * titre change avec la langue du système. */
    {
        struct { NSString *touche; SEL proprietaire; } nos[] = {
            { @"b", @selector(toggleBackground:) },   /* Background      */
            { @"n", @selector(newCard:)          },   /* New Card        */
            { @"d", @selector(ditherSelection:)  },   /* Dither          */
            { @"f", @selector(findInStack:)      },   /* Find…           */
            { @"o", @selector(openStack:)        },   /* Open Stack…     */
            { @"s", @selector(saveStack:)        },   /* Save a Copy…    */
            { @"m", @selector(togglePalette:)    },   /* Message         */
            { @"1", @selector(togglePalette:)    },   /* Tools           */
            { @"2", @selector(togglePalette:)    },   /* Patterns        */
            { @"3", @selector(togglePalette:)    },   /* Line Size       */
            { @"4", @selector(togglePalette:)    },   /* Brushes         */
        };
        for (unsigned k = 0; k < sizeof nos / sizeof *nos; k++) {
            NSString *touche = nos[k].touche;
            SEL proprietaire = nos[k].proprietaire;
            hc_menus_parcourir(mainMenu, ^(NSMenuItem *it) {
                if (![[[it keyEquivalent] lowercaseString] isEqualToString:touche])
                    return;
                /* ⌘⇧B est une autre frappe que ⌘B : on ne la revendique pas.
                 * Et une équivalence sans ⌘ ne peut pas nous gêner. */
                NSEventModifierFlags mods = [it keyEquivalentModifierMask];
                if (!(mods & NSEventModifierFlagCommand)) return;
                if (mods & (NSEventModifierFlagShift | NSEventModifierFlagOption |
                            NSEventModifierFlagControl)) return;
                if ([it action] == proprietaire) return;
                [it setKeyEquivalent:@""];
            });
        }
    }

    [self.window setReleasedWhenClosed:NO];
    [view applyStackSize];

    /* Le Finder nous a peut-etre demande une pile avant que tout ceci existe. */
    /* Le dossier de travail AVANT tout ce qui cherche une pile : Home juste
     * en dessous, et la pile qu'aurait demandée le Finder, dont les scripts
     * peuvent en appeler d'autres dès openStack. */
    dossier_travail_restaure();

    if (gPendingOpen) {
        NSString *p = gPendingOpen;
        gPendingOpen = nil;
        [self loadStackAtPath:p];
    } else {
        /* LANCÉ SEUL, HC OUVRE LA PILE HOME, COMME HYPERCARD.
         *
         * Relevé DANS HYPERCARD (Basilisk II) par l'utilisatrice le 27
         * octobre : lancé seul, HyperCard ouvre Home ; lancé par une autre
         * pile, il n'ouvre que celle-ci (docs/mesures/home.txt). C'est
         * pourquoi ce chemin est celui où le Finder n'a rien demandé.
         *
         * Home se cherche comme « go to stack "Home" » : à côté de
         * l'application, puis dans Documents, avec ou sans « .stack »
         * (trouver_pile). Introuvable, rien ne change : la pile « Untitled »
         * reste, sans dialogue — le « Where is Home? » d'HyperCard, de mémoire
         * et non mesuré, dérouterait qui découvre HC. Trouvée, elle remplace
         * « Untitled », encore vierge, par le chemin de File ▸ Open.
         *
         * En bac à sable, c'est dans le dossier de travail que trouver_pile
         * la trouve : ailleurs, HC n'a pas le droit de lire. */
        NSString *home = trouver_pile(@"Home");
        if (home) [self loadStackAtPath:home];
    }
    gLancee = YES;

    /* startUp : le tout premier message d'HyperCard, envoyé une fois, quand
     * tout est en place.
     *
     * Ici et pas plus haut : le gestionnaire est du script, il peut vouloir
     * ouvrir une pile, poser des menus, aller à une carte. Rien de cela n'a
     * de sens tant que les menus ne sont pas construits et la fenêtre pas à
     * l'écran. gLancee vient d'être posé : c'est lui qui dit à
     * envoie_openStack que le lancement est fini. */
    hc_env_message("startUp");

    /* Puis openStack, à la pile posée pendant le lancement : voir
     * envoie_openStack. Sauf si le gestionnaire de startUp l'a fermée ou
     * remplacée. */
    HCDocument *retenu = gOpenStackRetenu;
    gOpenStackRetenu = nil;
    if (retenu && retenu.stack && !retenu.enFermeture) {
        Object *st = retenu.stack;
        [retenu envoiePile:"openStack"];
        if (retenu.stack == st) {
            hcv_pile_peinte_oublie(st);
            retenu.empreinte = hc_empreinte(st);
        }
    }
}
/* NI suspend NI resume AU CHANGEMENT D'APPLICATION, COMME HYPERCARD.
 *
 * HC les envoyait ici, dans applicationDidResignActive: et
 * applicationDidBecomeActive:, à chaque départ vers une autre application et
 * à chaque retour — et resume aussi juste après startUp, didBecomeActive:
 * arrivant après applicationDidFinishLaunching:. Relevé DANS HC le 2
 * décembre, lancé avec une pile sonde : openStack, startUp, resume.
 *
 * MESURÉ DANS HYPERCARD 2.4.1 sous Basilisk II (System 7.5.3), le 1er
 * décembre : ni au lancement ni en passant au Finder et en revenant (quatre
 * fois, journal vide), HyperCard n'envoie suspend ou resume
 * (docs/mesures/lancement.txt, docs/mesures/suspendstack.txt). Les deux
 * méthodes sont donc retirées.
 *
 * NON MESURÉ : la référence HyperTalk les décrit quand HyperCard lance
 * lui-même une autre application (« open "app" ») ; HC n'a pas cette
 * commande. */
- (BOOL)applicationShouldHandleReopen:(NSApplication *)sender hasVisibleWindows:(BOOL)flag {
    if (!flag) [self.window makeKeyAndOrderFront:nil];
    return YES;
}
- (void)applicationWillTerminate:(NSNotification *)aNotification {
    (void)aNotification;

    /* quit, AVANT tout démontage : c'est la dernière fois que les piles sont
     * entières, et un gestionnaire y lit encore ses champs. Le pendant de
     * startUp, et la dernière occasion qu'a une pile d'enregistrer ce qu'elle
     * tient en mémoire. */
    hc_env_message("quit");

    /* Les piles chargées par « start using » n'ont pas de fenêtre, donc rien
     * ne les libère à la fermeture. On les rend ici — et on les retire du
     * registre d'abord, comme partout ailleurs. */
    for (NSValue *v in gPilesEnUsage) {
        Object *st = [v pointerValue];
        if (!st) continue;
        hc_unregister_stack(st);
        hc_free(st);
    }
    [gPilesEnUsage removeAllObjects];
}
- (void)newCard:(id)sender {
    if (hcv_menu_trappe("New Card")) return;   /* la pile détourne l'article */
    /* La pile de la carte COURANTE, et non gStack : celui-ci désigne la
     * dernière pile chargée, pas celle qu'on regarde, et la nouvelle carte
     * atterrissait dans la mauvaise fenêtre. La carte courante, elle, sait
     * toujours à quelle pile elle appartient. */
    Object *cur = hc_current_card();
    if (!cur) return;
    Object *pile = cur->owner;
    while (pile && pile->type != OBJ_STACK) pile = pile->owner;
    if (!pile) return;

    HCDocument *doc = [HCDocument current];

    /* UNE CARTE NEUVE N'A PAS DE NOM, comme dans HyperCard — dit par
     * l'utilisatrice le 17 octobre, non vu. HC la nommait « carte 2 ».
     *
     * Le noyau la pose juste après la carte courante et lui envoie ses
     * messages dans l'ordre d'HyperCard — closeCard, newCard, openCard —,
     * MESURÉS DANS HYPERCARD 2.4.1 (Basilisk II) le 24 octobre. Ce menu
     * mettait la carte en fin de pile et n'envoyait rien (revue du 24
     * octobre, constat 5). Le compte se relit : un gestionnaire a pu
     * supprimer des cartes. */
    hc_nouvelle_carte(0);
    doc.cardCount = hc_card_count(pile);
    [doc.view setNeedsDisplay:YES];
}
- (void)deleteCard:(id)sender {
    if (hcv_menu_trappe("Delete Card")) return;   /* la pile détourne l'article */
    Object *cur = hc_current_card();
    if (!cur) return;

    /* Refuser AVANT de demander : proposer de supprimer puis répondre que
     * c'est impossible serait une conversation inutile. */
    Object *pile = cur->owner;
    while (pile && pile->type != OBJ_STACK) pile = pile->owner;

    if (hc_card_count(pile) <= 1) {
        NSAlert *a = [[NSAlert alloc] init];
        [a setMessageText:@"Last card"];
        [a setInformativeText:@"A stack has at least one card."];
        [a runModal];
        return;
    }

    NSAlert *a = [[NSAlert alloc] init];
    [a setMessageText:@"Delete this card?"];
    [a setInformativeText:@"Its text, its buttons and its picture will be lost. "
                           @"This cannot be undone."];
    [a addButtonWithTitle:@"Delete"];
    [a addButtonWithTitle:@"Cancel"];
    if ([a runModal] != NSAlertFirstButtonReturn) return;

    /* Lâcher tout ce que la vue retient de cette carte AVANT de la libérer :
     * objet sélectionné, champ en édition, sélection de texte, dernier clic.
     * Sans cela, le premier redessin lirait de la mémoire rendue. */
    [gView resetForNewStack];
    /* Le jumeau de windowWillClose: (Hcdocument.m) et de Cut Card : le cache
     * est à TOUTES les cartes et toutes les piles ; le dessin non enregistré
     * des autres se recopie dans le noyau avant qu'on le vide. La carte
     * supprimée, encore vivante ici, est recopiée aussi, puis libérée. */
    [gView flushPaintToKernel];
    [gView clearPaintCache];

    hc_delete_card(cur);

    [gView updateWindowTitle];
    [gView setNeedsDisplay:YES];
}

/* ENREGISTRER, Y COMPRIS EN BAC À SABLE, ET SANS JAMAIS ABÎMER L'ORIGINAL.
 *
 * hc_save écrit d'abord un fichier temporaire DANS LE DOSSIER de la pile,
 * puis le renomme par-dessus : une écriture qui échoue en route laisse
 * l'original intact. Mais en bac à sable, HC n'a le droit d'écrire que le
 * fichier choisi dans le panneau, pas d'en créer un autre à côté. Relevé
 * DANS HC (l'application) le 29 octobre : « The stack could not be written
 * to test.stack. » (docs/mesures/bac_a_sable.txt).
 *
 * On essaie donc hc_save d'abord : il réussit partout où HC peut écrire le
 * dossier — hors bac à sable, et dans le dossier de travail. S'il échoue, la
 * méthode qu'Apple prévoit pour le bac à sable : un dossier temporaire
 * AUTORISÉ, sur le même volume (NSItemReplacementDirectory), où l'on écrit
 * une copie, puis replaceItemAtURL, qui la met à la place de l'ancienne d'un
 * seul geste. L'écriture reste atomique, et l'original intact tant qu'elle
 * n'a pas réussi. Le chemin n'est adopté qu'à la fin, comme dans hc_save.
 *
 * Rend 0 si la pile est écrite. */
static int enregistre_pile(Object *pile, NSString *path)
{
    if (hc_save(pile, [path UTF8String]) == 0) return 0;

    NSFileManager *fm = [NSFileManager defaultManager];
    NSURL *dest = [NSURL fileURLWithPath:path];
    NSError *err = nil;
    NSURL *dossier = [fm URLForDirectory:NSItemReplacementDirectory
                                inDomain:NSUserDomainMask
                       appropriateForURL:dest
                                  create:YES
                                   error:&err];
    if (!dossier) {
        NSLog(@"enregistrement : pas de dossier temporaire pour %@ (%@)", path, err);
        return -1;
    }

    int r = -1;
    NSURL *tmp = [dossier URLByAppendingPathComponent:[dest lastPathComponent]];
    if (hc_save_copie(pile, [[tmp path] UTF8String]) == 0) {
        /* Une pile qui existe déjà se REMPLACE ; une pile neuve se dépose. */
        BOOL ok = [fm fileExistsAtPath:path]
            ? [fm replaceItemAtURL:dest withItemAtURL:tmp backupItemName:nil
                           options:0 resultingItemURL:NULL error:&err]
            : [fm moveItemAtURL:tmp toURL:dest error:&err];
        if (ok) {
            hc_set_stack_path(pile, [path UTF8String]);
            r = 0;
        } else {
            NSLog(@"enregistrement : remplacement refusé pour %@ (%@)", path, err);
        }
    }
    [fm removeItemAtURL:dossier error:NULL];
    return r;
}

- (void)saveStack:(id)sender {
    if (hcv_menu_trappe("Save a Copy…")) return;   /* la pile détourne l'article */
    /* La pile de la fenêtre ACTIVE, et non gStack.
     *
     * gStack date du temps où une seule pile pouvait être ouverte : il désigne
     * la dernière chargée, pas celle qu'on regarde. « Enregistrer » proposait
     * donc le nom de la mauvaise pile — et l'aurait enregistrée à sa place. */
    HCDocument *doc = [HCDocument current];
    /* PAS DE REPLI SUR gStack : IL PEUT DÉSIGNER UNE PILE LIBÉRÉE.
     *
     * gStack n'est jamais remis à NULL quand sa fenêtre se ferme, et
     * l'application ne quitte pas avec sa dernière fenêtre. Fermer la pile
     * puis taper Cmd-S relisait donc pile->name dans de la mémoire rendue, et
     * confiait la pile morte à hc_save. Trouvé par un audit, en lisant ; non
     * mesuré sur la machine. Sans document, il n'y a rien à enregistrer : on
     * le dit par un bip, comme le Finder. */
    Object *pile = doc.stack;
    if (!pile) { NSBeep(); return; }
    const char *nm = pile->name ? pile->name : "MaPile";
    NSSavePanel *panel = [NSSavePanel savePanel];
    /* %@ et non %s : %s lit la chaîne en MacRoman, et un nom de pile en
     * UTF-8 — « Épreuve » — arrivait en « Ã‰preuve » (revue du 24 octobre). */
    [panel setNameFieldStringValue:
        [hcv_texte(nm) stringByAppendingString:@".stack"]];
    /* Documents, et NON le dossier de l'application. Celui-ci est en lecture
     * seule quand l'application tourne depuis une image disque, et vaut
     * /Applications une fois installée — deux endroits où l'on n'enregistre
     * pas son travail. Ouvrir peut partir de l'application ; enregistrer, non. */
    /* LE DOSSIER DE LA PILE D'ABORD, Documents seulement à défaut.
     *
     * Proposer Documents à une pile qui vit ailleurs, c'est proposer de
     * l'enregistrer AILLEURS : on valide sans y penser, et le fichier
     * d'origine ne reçoit rien. C'est la moitié du défaut qui a fait
     * disparaître une carte collée — l'autre moitié était que cet article
     * n'écrivait plus qu'une copie.
     *
     * Enregistrer là où la pile habite déjà doit être le geste par défaut. */
    const char *ici = hc_stack_path(pile);
    if (ici && *ici) {
        NSString *chemin = hcv_texte(ici);
        [panel setDirectoryURL:
            [NSURL fileURLWithPath:[chemin stringByDeletingLastPathComponent]
                       isDirectory:YES]];
        [panel setNameFieldStringValue:[chemin lastPathComponent]];
    } else {
        /* Une pile neuve : le dossier de travail, sinon le VRAI Documents —
         * pas celui du conteneur, en bac à sable (dossier_documents). */
        [panel setDirectoryURL:gDossierTravail ? gDossierTravail
                                               : dossier_documents()];
    }
    /* Une FEUILLE attachée à la fenêtre de la pile, plutôt qu'un panneau
     * modal pour toute l'application.
     *
     * C'est plus juste ici : plusieurs piles peuvent être ouvertes, et bloquer
     * toutes les fenêtres pour n'en enregistrer qu'une n'a pas de sens. Cela
     * fait taire au passage les avertissements « found it necessary to prepare
     * implicitly » d'AppKit, que runModal déclenche depuis que les panneaux de
     * fichiers s'exécutent dans un service séparé.
     *
     * Contrepartie : la méthode rend la main AVANT que l'utilisateur ait
     * choisi. Un appelant qui enchaînerait sur l'enregistrement — quitter
     * après avoir enregistré, par exemple — doit passer par le bloc, pas par
     * la ligne d'après. */
    NSWindow *hote = doc.window;
    void (^fini)(NSModalResponse) = ^(NSModalResponse reponse) {
        if (reponse != NSModalResponseOK) return;
        NSString *path = [[panel URL] path];

        /* UN DESSIN QUE LE NOYAU N'A PAS REPRIS : on n'enregistre pas. Le
         * fichier aurait été complet, mais avec l'ancien dessin, et le
         * nouveau n'aurait plus vécu que dans un cache perdu au prochain
         * lancement (revue 2 de Grok). */
        if (![doc.view flushPaintToKernel]) {
            NSAlert *a = [[NSAlert alloc] init];
            [a setMessageText:@"The stack could not be saved."];
            [a setInformativeText:
                @"A drawing could not be prepared for saving, probably for "
                @"lack of memory. Nothing was written: the original file is "
                @"intact. Close other applications, then try again."];
            [a addButtonWithTitle:@"OK"];
            [a runModal];
            return;
        }

        /* ENREGISTRER D'ABORD, ADOPTER LE CHEMIN ENSUITE.
         *
         * doc.path était posé avant l'appel : si l'enregistrement échouait, HC
         * croyait néanmoins que le document vivait à cette nouvelle adresse —
         * et le prochain « Enregistrer » y écrasait ce qui s'y trouvait.
         *
         * Et l'échec ne se voyait que dans la console. Maintenant que hc_save
         * détecte vraiment les fautes d'écriture — disque plein, quota — il
         * faut le DIRE : perdre une sauvegarde en silence est la pire chose
         * qu'un éditeur puisse faire. */
        /* CET ARTICLE EST LE SEUL MOYEN D'ENREGISTRER : IL ENREGISTRE.
         *
         * J'avais fait de lui une vraie « copie » — écrire ailleurs sans
         * toucher à la pile ouverte — pour que son nom dise la vérité. C'était
         * une faute, et elle a coûté du travail à l'utilisatrice : HC n'a
         * AUCUN autre article d'enregistrement, HyperCard n'en ayant pas
         * besoin puisqu'il écrivait en continu. Coller une carte, enregistrer,
         * rouvrir — et la carte avait disparu, parce que la copie était partie
         * dans Documents et que le fichier d'origine n'avait jamais rien reçu.
         *
         * La leçon : un contrat d'API et un article de menu ne se corrigent
         * pas du même geste. La violation que l'audit signalait était celle de
         * HcHost.save_stack, le rappel de « save stack X as Y » — un ordre de
         * SCRIPT, qui a bien été corrigé, lui, en hc_save_copie. L'article de
         * menu, lui, est la porte de sortie de l'utilisatrice, et la seule.
         *
         * Il enregistre donc la pile à l'adresse choisie, et la pile habite
         * désormais là. Son nom ment un peu ; c'est le nom qu'il faudra
         * changer, pas ce comportement. */
        /* LA PILE PREND LE NOM DE SON FICHIER, comme dans HyperCard, où le
         * nom d'une pile est celui de son fichier.
         *
         * Relevé DANS HC (l'application) par l'utilisatrice le 27 octobre :
         * une pile « Untitled » enregistrée sous « home stack » gardait
         * « Untitled » dans sa fenêtre. Mesuré dans le noyau le même jour :
         * le nom restait aussi dans le FICHIER, et revenait à la relecture.
         *
         * Le nom change donc AVANT d'écrire, pour que le fichier le porte, et
         * l'ancien revient si l'écriture échoue. */
        char *ancien_nom = pile->name;
        NSString *base = [[path lastPathComponent] stringByDeletingPathExtension];
        const char *nouveau = [base length] > 0 ? [base UTF8String] : NULL;
        char *copie = nouveau ? strdup(nouveau) : NULL;
        if (copie) pile->name = copie;

        if (enregistre_pile(pile, path) != 0) {
            if (copie) { pile->name = ancien_nom; free(copie); }
            NSAlert *a = [[NSAlert alloc] init];
            [a setMessageText:@"The stack could not be saved."];
            [a setInformativeText:[NSString stringWithFormat:
                @"The stack could not be written to %@.\n\n"
                @"The original file is intact. Check the disk space "
                @"and the write permissions, then try again.",
                [path lastPathComponent]]];
            [a addButtonWithTitle:@"OK"];
            [a runModal];
            return;                   /* le document garde son ancien chemin */
        }
        doc.path = path;              /* « go to stack » cherchera à côté */
        if (copie) free(ancien_nom);
        /* Enregistrée : plus rien à demander à la fermeture. */
        doc.empreinte = hc_empreinte(pile);
        hcv_pile_peinte_oublie(pile);
        [doc.view updateWindowTitle];
    };

    if (hote) [panel beginSheetModalForWindow:hote completionHandler:fini];
    else      fini([panel runModal]);   /* aucune fenêtre : on retombe sur le modal */
}
/* Installe une pile déjà construite : libère l'ancienne, remet la vue à zéro,
 * se place sur la première carte. Partagé par l'ouverture d'un fichier et la
 * création d'une pile neuve — les deux font exactement la même chose une fois
 * la pile en main, et deux copies de cette séquence finiraient par diverger. */
/* ENREGISTRER POUR FERMER : le « Save » de la question « Save changes? ».
 *
 * À sa place, sans redemander, si la pile a un fichier ; sinon, comme Save a
 * Copy…, un panneau, et la pile prend le nom de son fichier. Le panneau est
 * MODAL et non une feuille : la fermeture attend la réponse pour savoir si
 * elle peut avoir lieu. Rend YES si c'est écrit. */
BOOL hc_enregistre_document(HCDocument *doc)
{
    Object *pile = doc.stack;
    if (!pile) return YES;
    NSString *path = doc.path;
    BOOL neuf = ([path length] == 0);
    if (neuf) {
        NSSavePanel *panel = [NSSavePanel savePanel];
        const char *nm = pile->name ? pile->name : "Untitled";
        [panel setNameFieldStringValue:[hcv_texte(nm) stringByAppendingString:@".stack"]];
        if ([panel runModal] != NSModalResponseOK) return NO;
        path = [[panel URL] path];
    }
    if (![doc.view flushPaintToKernel]) {
        NSAlert *a = [[NSAlert alloc] init];
        [a setMessageText:@"The stack could not be saved."];
        [a setInformativeText:
            @"A drawing could not be prepared for saving, probably for "
            @"lack of memory. Nothing was written: the original file is "
            @"intact. Close other applications, then try again."];
        [a addButtonWithTitle:@"OK"];
        [a runModal];
        return NO;
    }
    char *ancien_nom = pile->name, *copie = NULL;
    if (neuf) {
        NSString *base = [[path lastPathComponent] stringByDeletingPathExtension];
        if ([base length]) { copie = strdup([base UTF8String]); if (copie) pile->name = copie; }
    }
    if (enregistre_pile(pile, path) != 0) {
        if (copie) { pile->name = ancien_nom; free(copie); }
        NSAlert *a = [[NSAlert alloc] init];
        [a setMessageText:@"The stack could not be saved."];
        [a setInformativeText:[NSString stringWithFormat:
            @"The stack could not be written to %@.\n\n"
            @"The original file is intact. Check the disk space "
            @"and the write permissions, then try again.",
            [path lastPathComponent]]];
        [a addButtonWithTitle:@"OK"];
        [a runModal];
        return NO;
    }
    if (copie) free(ancien_nom);
    doc.path = path;
    doc.empreinte = hc_empreinte(pile);
    hcv_pile_peinte_oublie(pile);
    [doc.view updateWindowTitle];
    return YES;
}

/* QUITTER : la même question, pile par pile. Cancel, ou un enregistrement
 * qui échoue, et HC reste ouvert. */
- (NSApplicationTerminateReply)applicationShouldTerminate:(NSApplication *)sender {
    (void)sender;
    /* Les questions qui suivent mettent devant, tour à tour, la fenêtre de
     * chaque pile modifiée : ce n'est pas changer de pile, et cela n'envoie
     * ni suspendStack ni resumeStack (Hcdocument.m, setEnSortie:). Si
     * l'utilisatrice annule, la fenêtre de devant reprend sa place, sans
     * message non plus : rien n'a été suspendu. */
    NSWindow *devant = [NSApp mainWindow];
    [HCDocument setEnSortie:YES];
    for (HCDocument *d in [[HCDocument allDocuments] copy])
        if (![d demandeSiModifie]) {
            if (devant) [devant makeKeyAndOrderFront:nil];
            [HCDocument setEnSortie:NO];
            return NSTerminateCancel;
        }
    return NSTerminateNow;
}

- (void)installStack:(Object *)st {
    if (!st) return;

    /* Une FENÊTRE de plus, et non un remplacement.
     *
     * Cette méthode remplaçait la pile ouverte, ce qui était la seule façon de
     * faire quand une seule pouvait l'être. Avec le multi-fenêtres, créer une
     * pile ne doit pas fermer celle qu'on regardait — pas plus que « Nouveau »
     * ne ferme le document courant dans un traitement de texte.
     *
     * Seule exception : un document resté vierge — jamais enregistré, une
     * carte, rien de créé — se laisse remplacer, faute de quoi on
     * accumulerait des fenêtres vides depuis le lancement. */
    Object *first = NULL;
    for (int i = 0; i < st->nparts; i++)
        if (st->parts[i]->type == OBJ_CARD) { first = st->parts[i]; break; }
    if (!first) {                       /* pile sans carte : on en fabrique une */
        Object *bg = hc_new_background(st, "");
        first = hc_new_card(st, bg, "");
    }

    HCDocument *actif = [HCDocument current];

    /* LA PEINTURE D'ABORD, SINON LA QUESTION PORTE SUR RIEN.
     *
     * Le dessin vit dans le cache de l'interface — un NSBitmapImageRep par
     * calque — et ne rejoint l'objet du noyau qu'à l'enregistrement ou au
     * changement de carte. hc_paint_of rendait donc VIDE sur une pile
     * couverte de dessin, et hc_stack_vierge, qui ne peut interroger que le
     * noyau, répondait « vierge » en toute bonne foi.
     *
     * C'est pourquoi le premier correctif n'a rien changé pour qui ne fait
     * que DESSINER : les boutons, les champs et les scripts, eux, sont dans
     * le noyau dès qu'on les pose, et ceux-là étaient bien vus.
     *
     * Une question posée au noyau exige que le noyau soit à jour. Le défaut
     * n'était pas dans le test mais dans ce qu'il avait sous les yeux. */
    /* Un dessin que le noyau n'a pas repris rend la pile NON vierge : sa
     * fenêtre n'est pas réemployée, et le cache garde le seul exemplaire du
     * dessin (revue du 24 octobre). */
    BOOL repris = actif ? [actif.view flushPaintToKernel] : YES;

    BOOL vierge = repris && actif && actif.path == nil && actif.stack &&
                  hc_stack_vierge(actif.stack) && actif.cardCount == 0;

    if (vierge) {
        Object *ancienne = actif.stack;
        [actif.view resetForNewStack];
        hc_unregister_stack(ancienne);
        actif.stack = st;
        hc_register_stack(st);
        hc_free(ancienne);

        hc_set_current_card(first);
        [actif.view clearPaintCache];
        [actif.view applyStackSize];
        [actif.view updateWindowTitle];
        [actif.window makeKeyAndOrderFront:nil];
        [actif.view setNeedsDisplay:YES];
        /* openStack : le site jumeau de l'ouverture d'un fichier, voir
         * là-bas (loadStackAtPath:). Au lancement, après startUp : voir
         * envoie_openStack. */
        actif.dejaVue = [actif.window isMainWindow];
        envoie_openStack(actif, st);
    } else {
        hc_set_current_card(first);
        [HCDocument documentWithStack:st path:nil];
    }

    gStack = st;
}

/* Charge une pile et l'installe. Le corps de l'ancien openStack:, sorti du
 * panneau de selection pour que le double-clic dans le Finder puisse
 * emprunter exactement le meme chemin. */
/* « go to stack "X" » sur une pile qui n'est pas ouverte : la trouver, la
 * charger, l'enregistrer, la rendre.
 *
 * Le noyau ne sait pas où chercher un fichier — c'est tout l'objet de ce
 * callback. Il ne sait pas non plus donner une fenêtre à une pile, ce qui
 * viendra quand plusieurs pourront être ouvertes ; pour l'instant la nouvelle
 * remplace l'ancienne dans l'unique fenêtre. */
/* Non statiques : l'hôte est monté dans HCview.m, qui les câble. */
Object *cocoa_open_stack(const char *nom);
Object *cocoa_load_stack(const char *nom);
void    cocoa_stack_changed(Object *stack);

/* Les deux premiers dossiers de trouver_pile, ci-dessous : celui de la pile
 * ouverte, puis le dossier de travail. Pour HCview.m, qui y cherche les sons
 * rangés en fichiers (hcv_chemin_son). */
NSArray<NSString *> *hc_dossiers_des_piles(void) {
    NSMutableArray *dossiers = [NSMutableArray array];
    if (gStackPath) [dossiers addObject:[gStackPath stringByDeletingLastPathComponent]];
    if (gDossierTravail) [dossiers addObject:[gDossierTravail path]];
    return dossiers;
}

/* Cherche un fichier de pile par son NOM seul, comme le faisait HyperCard :
 * d'abord à côté de la pile ouverte, puis à côté de l'application, enfin dans
 * Documents. Rend le chemin trouvé, ou nil.
 *
 * Les scripts d'époque écrivent « go to stack "Index" » sans chemin — c'est à
 * l'environnement de savoir où regarder. */
static NSString *trouver_pile(NSString *nom) {
    if ([nom length] == 0) return nil;

    /* Un chemin explicite se suffit à lui-même. */
    if ([nom hasPrefix:@"/"] || [nom hasPrefix:@"~"]) {
        NSString *p = [nom stringByExpandingTildeInPath];
        return [[NSFileManager defaultManager] fileExistsAtPath:p] ? p : nil;
    }

    /* LE DOSSIER DE TRAVAIL EN DEUXIÈME, juste après celui de la pile ouverte :
     * en bac à sable, c'est le seul où HC ait le droit de lire (voir son
     * en-tête). Documents est le VRAI, pas celui du conteneur. */
    NSMutableArray *dossiers = [NSMutableArray array];
    if (gStackPath) [dossiers addObject:[gStackPath stringByDeletingLastPathComponent]];
    if (gDossierTravail) [dossiers addObject:[gDossierTravail path]];
    [dossiers addObject:[[[NSBundle mainBundle] bundlePath]
                            stringByDeletingLastPathComponent]];
    [dossiers addObject:[dossier_documents() path]];

    /* Avec et sans l'extension : « go to stack "Index" » doit trouver
     * « Index.stack », qui est la façon dont on les nomme ici. */
    NSFileManager *fm = [NSFileManager defaultManager];
    for (NSString *d in dossiers) {
        for (NSString *suffixe in @[@"", @".stack"]) {
            NSString *p = [d stringByAppendingPathComponent:
                              [nom stringByAppendingString:suffixe]];
            /* LISIBLE, et pas seulement présent : en bac à sable, une pile
             * voisine peut exister sans qu'on ait le droit de la lire, et la
             * prendre ici ferait échouer le chargement au lieu de chercher
             * dans le dossier de travail, un cran plus loin. */
            if ([fm isReadableFileAtPath:p]) return p;
        }
    }
    return nil;
}

/* ---- les deux callbacks du multi-piles ----
 *
 * Ils sont appelés PENDANT l'exécution d'un script, ce qui interdit de
 * remplacer la pile sous les pieds de l'interpréteur : il tient des pointeurs
 * dans l'ancienne, et la libérer le ferait travailler sur de la mémoire
 * rendue.
 *
 * La question ne se pose plus depuis que chaque pile a sa fenêtre : on n'en
 * libère aucune, l'ancienne reste simplement derrière. */
/* « start using stack "X" » : charger sans montrer.
 *
 * HyperCard ne donnait pas de fenêtre à une pile en usage — une bibliothèque
 * n'a rien à afficher, et lui en ouvrir une encombrerait l'écran à chaque
 * déclaration. */
Object *cocoa_load_stack(const char *nom) {
    if (!nom || !*nom) return NULL;

    /* Les deux échecs possibles se distinguent ici, et NULLE PART ailleurs :
     * le noyau ne voit qu'un NULL et dit « No such stack » dans les deux cas.
     * Fichier absent et fichier illisible n'appellent pourtant pas le même
     * remède. */
    NSString *chemin = trouver_pile(hcv_texte(nom));
    if (!chemin) {
        NSLog(@"[using] fichier introuvable : « %s »", nom);
        return NULL;
    }

    /* hc_load ne rend NULL que si fopen échoue, ou si le fichier ne contient
     * aucune ligne « stack ». On ouvre donc nous-mêmes pour trancher : errno
     * distingue le refus de lecture (bac à sable, permissions) du fichier
     * simplement mal formé. */
    errno = 0;
    Object *st = hc_load([chemin UTF8String]);
    if (!st) {
        int e = errno;
        FILE *essai = fopen([chemin fileSystemRepresentation], "r");
        if (!essai) {
            NSLog(@"[using] ouverture refusée : %@ — %s",
                  chemin, strerror(errno ? errno : e));
        } else {
            fclose(essai);
            NSLog(@"[using] lisible mais sans ligne « stack » : %@", chemin);
        }
        return NULL;
    }

    hc_stack_nom_du_fichier(st, [chemin UTF8String]);   /* le nom du fichier */
    hc_register_stack(st);
    if (!gPilesEnUsage) gPilesEnUsage = [NSMutableArray array];
    [gPilesEnUsage addObject:[NSValue valueWithPointer:st]];
    return st;
}

Object *cocoa_open_stack(const char *nom) {
    if (!nom || !*nom) return NULL;
    NSString *n = hcv_texte(nom);

    /* Déjà ouverte : on ne la recharge pas, on ramène sa fenêtre devant.
     * Rouvrir un second exemplaire de la même pile donnerait deux vues d'un
     * même contenu, qui divergeraient à la première modification. */
    for (HCDocument *d in [HCDocument allDocuments]) {
        if (!d.stack || !d.stack->name) continue;
        if (strcasecmp(d.stack->name, nom) == 0) {
            [d.window makeKeyAndOrderFront:nil];
            return d.stack;
        }
    }

    NSString *chemin = trouver_pile(n);
    if (!chemin) return NULL;

    Object *st = hc_load([chemin UTF8String]);
    if (!st) return NULL;
    hc_stack_nom_du_fichier(st, [chemin UTF8String]);   /* le nom du fichier */

    /* Une FENÊTRE de plus, et non un remplacement : c'est tout l'objet du
     * multi-piles. L'ancienne reste ouverte derrière, avec son contenu. Le
     * noyau suit : openBackground et openCard viendront de lui. */
    [HCDocument documentPourLeNoyau:st path:chemin];
    return st;
}

void cocoa_stack_changed(Object *stack) {
    hcv_onde_change_de_pile(stack);
    if (!stack) return;

    /* Le noyau vient de se déplacer sur une autre pile : amener sa fenêtre au
     * premier plan. C'est windowDidBecomeMain: qui fera le reste — désigner le
     * document actif et faire suivre gView. */
    HCDocument *d = [HCDocument documentForStack:stack];
    if (d) {
        [d.window makeKeyAndOrderFront:nil];
        [d.view applyStackSize];
        [d.view setNeedsDisplay:YES];
        return;
    }

    /* UNE PILE EN USAGE N'A PAS DE FENÊTRE, ET L'ON VA SUR ELLE.
     *
     * « start using » la charge sans la montrer (cocoa_load_stack). Mais
     * HyperCard Help, en usage pour HyperTalk Reference, est aussi une pile
     * qu'on lit : l'article « HyperCard Help » de son menu fait
     *
     *     go this card of stack "HyperCard Help" in a new window
     *
     * Le noyau s'y rendait, et rien ne venait devant : aucune fenêtre ne la
     * portait. Signalé le 10 octobre DANS HC (l'application).
     *
     * Elle reçoit donc sa fenêtre ici, et la fenêtre la prend en charge : elle
     * sort de gPilesEnUsage, sans quoi la fermeture de la fenêtre puis la
     * sortie de l'application la libéreraient deux fois. Fermer cette fenêtre
     * la ferme comme toute autre pile, ce qui la retire aussi des piles en
     * usage (hc_unregister_stack) ; HyperTalk Reference la redéclare à son
     * resumeStack suivant. Ce que fait HyperCard de la pile en usage dont on
     * ferme la fenêtre : NON MESURÉ. */
    for (NSUInteger i = 0; i < [gPilesEnUsage count]; i++) {
        if ([gPilesEnUsage[i] pointerValue] != stack) continue;
        [gPilesEnUsage removeObjectAtIndex:i];
        [HCDocument documentPourLeNoyau:stack
                                   path:(stack->path && stack->path[0])
                                        ? hcv_texte(stack->path) : nil];
        return;
    }
}

/* ═══ OUVRIR UNE PILE HYPERCARD ═════════════════════════════════════════
 *
 * Le noyau sait lire le format d'Apple et en bâtir une pile des nôtres. Il ne
 * manquait que la porte : ce qui suit est cette porte, et elle est PARTAGÉE —
 * le panneau d'ouverture, le double-clic dans le Finder et le lâcher sur le
 * Dock passent tous par loadStackAtPath:, qui reconnaît le format lui-même.
 * Une pile HyperCard n'a le plus souvent aucune extension ; demander à
 * l'utilisatrice de choisir « ouvrir » ou « importer » serait lui demander de
 * savoir ce qu'elle a sous la main.
 *
 * LE CHEMIN N'EST PAS REPRIS, ET C'EST LA PRÉCAUTION QUI COMPTE. La pile
 * importée est installée SANS fichier — comme une pile neuve. Enregistrer
 * demandera donc un nom, et notre format texte ne pourra jamais écraser le
 * binaire d'origine, qui est peut-être la seule copie qui reste d'une pile de
 * 1993. Un « Enregistrer » distrait ne doit pas pouvoir détruire ça.
 *
 * LES ICÔNES vivent dans le resource fork, qui ne survit pas à une copie
 * ordinaire hors du Mac. Une archive MacBinary (.bin), faite dans l'émulateur,
 * porte les deux parties : la même porte la reconnaît, en tire la pile et lit
 * les ICON de la ressource (hc_macbinaire, hc_origine_ressources,
 * hc_importe_icones). Rien à choisir pour l'utilisatrice : une pile de HC,
 * une pile HyperCard nue ou un .bin s'ouvrent par le même « Ouvrir ».
 *
 * CE QUI N'EST PAS TRADUIT est dit à l'écran quand il y en a : les motifs ne
 * sont pas lus. Le reste —
 * cartes, fonds, parts, propriétés, textes, scripts, dessins, identifiants —
 * est mesuré dans docs/mesures/pile_origine.txt, identifiants_de_part.txt et
 * dessins.txt. */
- (BOOL)importeAuFormatHyperCard:(NSString *)path {
    NSData *donnees = [NSData dataWithContentsOfFile:path];
    if (!donnees) {
        NSAlert *a = [[NSAlert alloc] init];
        [a setMessageText:@"The file cannot be read"];
        [a setInformativeText:[path lastPathComponent]];
        [a runModal];
        return NO;
    }

    /* UN MACBINARY porte la pile ET sa ressource : on lit la première comme
     * une pile nue, la seconde pour ses icônes. Le nom de la pile est celui
     * que porte l'en-tête — « Stack Templates.stack » —, pas celui du .bin. */
    const unsigned char *octets = [donnees bytes];
    size_t noctets = [donnees length];
    const unsigned char *ressource = NULL;
    size_t nressource = 0;
    NSString *nom = [[path lastPathComponent] stringByDeletingPathExtension];
    HcMacBinaire mb;
    if (hc_macbinaire(octets, noctets, &mb)) {
        octets = mb.donnees;       noctets = mb.ndonnees;
        ressource = mb.ressources; nressource = mb.nressources;
        char *u = hc_origine_utf8((const unsigned char *)mb.nom, strlen(mb.nom));
        if (u && *u) nom = [[NSString stringWithUTF8String:u] stringByDeletingPathExtension];
        free(u);
    }

    HcOrigPile orig;
    char pourquoi[200];
    if (hc_origine_lit(octets, noctets,
                       &orig, pourquoi, sizeof pourquoi) != 0) {
        /* LE MOTIF EST ÉCRIT POUR ÊTRE LU : le noyau distingue une pile
         * HyperCard 1.x, une pile à accès privé et un fichier abîmé, et ces
         * trois-là n'appellent pas le même geste. */
        NSAlert *a = [[NSAlert alloc] init];
        [a setMessageText:@"This HyperCard stack cannot be read"];
        [a setInformativeText:[NSString stringWithFormat:@"%@\n\n%@",
                               [path lastPathComponent], hcv_texte(pourquoi)]];
        [a runModal];
        return NO;
    }

    Object *st = hc_importe_pile(&orig, [nom UTF8String]);

    /* On retient de quoi parler AVANT de libérer : la structure de lecture ne
     * survit pas à cette ligne. */
    int anomalies = orig.anomalies;
    int perdus    = orig.perdus;
    int ordre_lu  = orig.ordre_lu;
    int nfonds    = orig.nfonds_lus;
    int ncartes   = orig.ncartes_lues;
    int decores   = orig.contenus_decores;
    int dessins   = 0;
    for (int i = 0; i < orig.nfonds_lus;   i++) if (orig.fonds[i].dessin.present)  dessins++;
    for (int i = 0; i < orig.ncartes_lues; i++) if (orig.cartes[i].dessin.present) dessins++;
    hc_origine_libere(&orig);

    if (!st) {
        NSAlert *a = [[NSAlert alloc] init];
        [a setMessageText:@"The stack could not be converted"];
        [a setInformativeText:[path lastPathComponent]];
        [a runModal];
        return NO;
    }

    /* LES ICÔNES DE LA RESSOURCE, quand il y en a une. Une ressource qui ne
     * se lit pas ne coûte pas la pile — les cartes et les scripts sont là —,
     * mais elle se DIT : les boutons montreront des cases vides, et il faut
     * savoir pourquoi. */
    char pourquoi_r[200] = "";
    BOOL ressource_illisible = NO;
    if (ressource) {
        HcOrigRessources res;
        if (hc_origine_ressources(ressource, nressource, &res,
                                  pourquoi_r, sizeof pourquoi_r) == 0) {
            if (hc_importe_icones(&res, st) < 0) {
                ressource_illisible = YES;
                snprintf(pourquoi_r, sizeof pourquoi_r, "out of memory");
            }
        } else {
            ressource_illisible = YES;
        }
        hc_origine_ressources_libere(&res);
    }

    [self installStack:st];
    gStackPath = nil;        /* jamais enregistrée : pas de dossier de référence */

    /* ON NE PARLE QUE QUAND IL Y A QUELQUE CHOSE À DIRE. Une boîte à chaque
     * import deviendrait un clic de plus qu'on apprend à écarter sans lire, et
     * c'est justement le jour où elle dirait quelque chose qu'on ne le verrait
     * pas. Deux faits la justifient, et eux seuls : une anomalie comptée, ou un
     * ordre des cartes non vérifié — celui-là change ce à quoi on peut se fier.
     *
     * L'ordre des cartes ne vient PAS de l'ordre des blocs dans le fichier : il
     * vient des blocs LIST et PAGE, et de leurs sommes de contrôle. Si elles ne
     * tombent pas juste, les cartes restent dans l'ordre du fichier, qui n'est
     * pas celui de la pile — il faut le dire, pas le taire. */
    if (anomalies > 0 || !ordre_lu || ressource_illisible) {
        NSMutableString *m = [NSMutableString string];
        [m appendFormat:@"%d background%s, %d card%s, %d picture%s.\n\n",
            nfonds,  nfonds  == 1 ? "" : "s",
            ncartes, ncartes == 1 ? "" : "s",
            dessins, dessins == 1 ? "" : "s"];
        if (!ordre_lu)
            [m appendString:@"THE ORDER OF THE CARDS COULD NOT BE CHECKED: the "
                            @"checksums of the card list do not add up. The "
                            @"cards are in the order of the FILE, which is not "
                            @"necessarily that of the stack.\n\n"];
        /* DEUX PHRASES, PARCE QU'IL Y A DEUX FAITS, ET L'UNE DES DEUX ÉTAIT
         * FAUSSE. Ce message disait « quelque chose n'a pas pu être lu et a été
         * laissé de côté » dès qu'une anomalie était comptée. Sur « Stack
         * Templates » l'anomalie unique est une TAILLE DE BLOC RÉPARÉE : rien
         * n'a été laissé de côté, et la chaîne des 65 blocs retombe exactement
         * sur la fin du fichier, ce qui est la preuve qu'elle a été bien lue.
         *
         * Le message annonçait donc une PERTE là où il n'y en avait pas, sur une
         * pile entièrement lue. Un diagnostic faux coûte plus cher qu'un
         * diagnostic vague : ici il faisait douter de toute la pile.
         *
         * `perdus` dit ce qui MANQUE, `anomalies` dit ce qui DEMANDE À ÊTRE
         * VÉRIFIÉ. Zéro perdu avec des anomalies est un état parfaitement
         * légitime, et c'est celui-là qu'il fallait savoir dire. */
        if (perdus > 0)
            [m appendFormat:@"%d item%s could not be read and %s left out. "
                            @"The rest of the stack is there.\n\n",
                perdus, perdus == 1 ? "" : "s", perdus == 1 ? "was" : "were"];
        if (anomalies > perdus) {
            int douteux = anomalies - perdus;
            [m appendFormat:@"%d cross-check%s of the file %s not add up: "
                            @"everything was read, but something deserves a look — "
                            @"a repaired block size, an unexpected style, a card "
                            @"the list does not name.\n\n",
                douteux, douteux == 1 ? "" : "s", douteux == 1 ? "does" : "do"];
        }
        /* CETTE PHRASE DISAIT « le texte est là, les styles non », ET C'EST
         * DEVENU FAUX : le bloc STBL est lu, et les plages de style arrivent
         * jusqu'au modèle — mesuré d'un bout à l'autre, import, hc_save et
         * hc_load compris, dans tests/harnais/origine.c.
         *
         * Elle disparaît plutôt que de se reformuler, et c'est la règle de cette
         * boîte : on ne parle que quand il y a quelque chose à dire. « 40 textes
         * portent des styles par plage » est un fait sur la pile, pas un manque —
         * une ligne de plus qu'on apprendrait à écarter sans lire, et c'est le
         * jour où elle dirait quelque chose qu'on ne le verrait pas.
         *
         * Ce qui RESTE non lu se dirait ici si ça arrivait : une plage dont le
         * décalage tombe dans un caractère, ou qui renvoie à une décoration
         * absente. Sur les quatre piles du corpus, zéro des deux. Pas de phrase
         * pour un cas qu'on n'a jamais vu — juste le compteur d'anomalies, qui
         * est là pour ça. */
        (void)decores;
        if (ressource_illisible)
            [m appendFormat:@"THE ICONS COULD NOT BE READ: the resource of "
                            @"the MacBinary file is damaged (%@). The stack is "
                            @"there; its icon buttons will show an empty "
                            @"square.\n\n", hcv_texte(pourquoi_r)];
        [m appendString:@"This stack has no file yet: saving will ask for a "
                        @"name, and the original will not be touched."];

        NSAlert *a = [[NSAlert alloc] init];
        [a setMessageText:[NSString stringWithFormat:@"“%@” is open", nom]];
        [a setInformativeText:m];
        [a runModal];
    }
    return YES;
}

- (BOOL)loadStackAtPath:(NSString *)path {
    /* LE FORMAT SE RECONNAÎT, IL NE SE DEMANDE PAS. hc_origine_reconnait ne
     * regarde que les quatre lettres du premier bloc — c'est un aiguillage, pas
     * une validation, et se tromper ne coûte qu'un refus écrit en clair. */
    {
        NSData *tete = nil;
        NSFileHandle *fh = [NSFileHandle fileHandleForReadingAtPath:path];
        if (fh) { tete = [fh readDataOfLength:128]; [fh closeFile]; }
        if (tete && hc_origine_reconnait([tete bytes], [tete length]))
            return [self importeAuFormatHyperCard:path];

        /* UN MACBINARY commence par un zéro, puis la longueur de son nom. Pour
         * en être sûr il faut tout le fichier — les longueurs annoncées
         * doivent y tenir —, d'où cette seconde lecture, faite seulement
         * quand l'en-tête en a l'air. Ce qu'il contient doit encore être une
         * PILE : un .bin d'autre chose se refuse en le disant. */
        const unsigned char *t = tete ? [tete bytes] : NULL;
        if (t && [tete length] == 128 && t[0] == 0 && t[1] >= 1 && t[1] <= 63) {
            NSData *tout = [NSData dataWithContentsOfFile:path];
            HcMacBinaire mb;
            if (tout && hc_macbinaire([tout bytes], [tout length], &mb)) {
                if (hc_origine_reconnait(mb.donnees, mb.ndonnees))
                    return [self importeAuFormatHyperCard:path];
                NSAlert *a = [[NSAlert alloc] init];
                [a setMessageText:@"This MacBinary file does not hold a stack"];
                [a setInformativeText:[NSString stringWithFormat:
                    @"%@\n\nIts type is “%s”, and a HyperCard stack is "
                    @"of type “STAK”.", [path lastPathComponent], mb.type]];
                [a runModal];
                return NO;
            }
        }
    }

    Object *loaded = hc_load([path UTF8String]);
    if (!loaded) {
        /* DIRE POURQUOI. « Pile illisible » suivi du seul nom de fichier
         * laissait l'utilisateur sans le moindre geste à faire. Le noyau
         * distingue maintenant le format trop récent du fichier abîmé, et les
         * deux appellent des réactions très différentes. */
        const char *pourquoi = hc_load_erreur();
        NSLog(@"échec du chargement : %@ — %s", path,
              pourquoi ? pourquoi : "raison inconnue");
        NSAlert *a = [[NSAlert alloc] init];
        [a setMessageText:@"The stack cannot be read"];
        [a setInformativeText:
            pourquoi ? [NSString stringWithFormat:@"%@\n\n%@",
                                 [path lastPathComponent], hcv_texte(pourquoi)]
                     : [path lastPathComponent]];
        [a runModal];
        return NO;
    }
    hc_stack_nom_du_fichier(loaded, [path UTF8String]);   /* le nom du fichier */

    /* Une FENÊTRE de plus, et non un remplacement.
     *
     * Ouvrir une pile ne ferme plus celle qu'on regardait : c'est le sens même
     * du multi-piles, et c'est ce que faisait HyperCard. La seule exception
     * est le document initial resté vierge — remplacer une pile « Sans titre »
     * où l'on n'a rien fait évite d'accumuler des fenêtres vides.
     *
     * « VIERGE » A ÉTÉ FAUX. Le test comptait les CARTES : une pile d'une
     * seule carte où l'on avait dessiné, posé des boutons et écrit un script
     * passait pour vide et partait à hc_free, sans confirmation ni message.
     * hc_stack_vierge cherche maintenant une TRACE — une part, de la
     * peinture, un script — et il est dans le noyau parce que ce test
     * s'écrivait ici en deux exemplaires, et parce que là-bas il se mesure. */
    HCDocument *actif = [HCDocument current];

    /* LA PEINTURE D'ABORD, SINON LA QUESTION PORTE SUR RIEN.
     *
     * Le dessin vit dans le cache de l'interface — un NSBitmapImageRep par
     * calque — et ne rejoint l'objet du noyau qu'à l'enregistrement ou au
     * changement de carte. hc_paint_of rendait donc VIDE sur une pile
     * couverte de dessin, et hc_stack_vierge, qui ne peut interroger que le
     * noyau, répondait « vierge » en toute bonne foi.
     *
     * C'est pourquoi le premier correctif n'a rien changé pour qui ne fait
     * que DESSINER : les boutons, les champs et les scripts, eux, sont dans
     * le noyau dès qu'on les pose, et ceux-là étaient bien vus.
     *
     * Une question posée au noyau exige que le noyau soit à jour. Le défaut
     * n'était pas dans le test mais dans ce qu'il avait sous les yeux. */
    /* Un dessin que le noyau n'a pas repris rend la pile NON vierge : sa
     * fenêtre n'est pas réemployée, et le cache garde le seul exemplaire du
     * dessin (revue du 24 octobre). */
    BOOL repris = actif ? [actif.view flushPaintToKernel] : YES;

    BOOL vierge = repris && actif && actif.path == nil && actif.stack &&
                  hc_stack_vierge(actif.stack) && actif.cardCount == 0;

    /* AVANT openStack, que les deux branches envoient : un gestionnaire qui
     * fait « go to stack "X" » doit chercher à côté de CETTE pile. */
    gStack = loaded;
    gStackPath = path;       /* pour que « go to stack "X" » cherche à côté */

    if (vierge) {
        Object *ancienne = actif.stack;
        [actif.view resetForNewStack];
        hc_unregister_stack(ancienne);
        actif.stack = loaded;
        actif.path  = path;
        hc_register_stack(loaded);
        hc_free(ancienne);

        Object *first = NULL;
        for (int i = 0; i < loaded->nparts; i++)
            if (loaded->parts[i]->type == OBJ_CARD) { first = loaded->parts[i]; break; }
        if (first) hc_set_current_card(first);

        [actif.view clearPaintCache];
        [actif.view applyStackSize];
        [actif.window setTitle:[path lastPathComponent]];
        [actif.window makeKeyAndOrderFront:nil];
        [actif.view setNeedsDisplay:YES];

        /* openStack, QUE CETTE BRANCHE N'ENVOYAIT PAS. Relevé DANS HC
         * (l'application) par Patrick Bores, un contributeur, le 2 décembre,
         * avec lldb sur hc_send : HC lancé AVEC une pile — double-clic dans
         * le Finder, « open -a HC pile », et Home au lancement — la pose dans
         * la fenêtre vierge « Untitled », par cette branche, et la pile ne
         * reçoit que startUp et resumeStack. La même pile ouverte dans un HC
         * déjà lancé passe par documentWithStack:, qui l'envoie.
         *
         * Et « déjà vue » repart de la fenêtre telle qu'elle est : la pile
         * est NEUVE dans cette fenêtre, le premier passage au premier plan
         * ne doit pas dire resumeStack — sauf si elle y est déjà, auquel cas
         * aucune notification ne viendra le poser. Le site jumeau est dans
         * installStack: (une pile d'Apple importée, New Stack).
         *
         * Au lancement, openStack part APRÈS startUp, comme dans HyperCard :
         * voir envoie_openStack. */
        actif.dejaVue = [actif.window isMainWindow];
        /* LA PILE CHANGE DE FENÊTRE : SON EMPREINTE AUSSI, que reprend
         * envoie_openStack. Sans elle, la pile ouverte dans la fenêtre vierge
         * du lancement — Home, le plus souvent — gardait l'empreinte de la
         * pile « Untitled » qu'elle remplace, et « Save changes? » se posait
         * à sa fermeture sans qu'on y ait touché. Rapporté DANS HC
         * (l'application) par l'utilisatrice le 27 novembre. Le site jumeau
         * est dans installStack:. */
        envoie_openStack(actif, loaded);
    } else {
        Object *first = NULL;
        for (int i = 0; i < loaded->nparts; i++)
            if (loaded->parts[i]->type == OBJ_CARD) { first = loaded->parts[i]; break; }
        if (first) hc_set_current_card(first);
        [HCDocument documentWithStack:loaded path:path];
    }
    return YES;
}

/* --- Nouvelle pile ---
 * On jette la pile courante. La confirmation n'est pas du zèle : il n'y a pas
 * d'indicateur de modification dans ce programme, donc rien ne distingue une
 * pile fraîchement enregistrée d'une heure de travail non sauvegardée. Tant
 * que ce sera le cas, mieux vaut demander. */
- (void)newStack:(id)sender {
    if (hcv_menu_trappe("New Stack…")) return;   /* la pile détourne l'article */
    NSAlert *a = [[NSAlert alloc] init];
    [a setMessageText:@"New Stack"];
    [a setInformativeText:@"The open stack will be closed. "
                           @"Anything not saved will be lost."];
    [a addButtonWithTitle:@"Create"];
    [a addButtonWithTitle:@"Cancel"];

    HCFormatPile *f = [[HCFormatPile alloc] init];
    [a setAccessoryView:f.vue];
    [[a window] setInitialFirstResponder:f.nom];

    if ([a runModal] != NSAlertFirstButtonReturn) return;

    NSString *name = [[f.nom stringValue]
        stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceCharacterSet]];
    if ([name length] == 0) name = @"Untitled";

    Object *st = hc_new_stack([name UTF8String]);
    /* Avant installStack: — la fenêtre et sa toile se taillent là-dessus. */
    st->w = [f largeur];
    st->h = [f hauteur];
    Object *bg = hc_new_background(st, "");
    hc_new_card(st, bg, "");

    [self installStack:st];
    gStackPath = nil;        /* jamais enregistrée : pas de dossier de référence */

    /* Après installStack: — la pile doit être en place et sa carte courante
     * avant qu'un script puisse s'y exécuter. Une pile neuve n'a bien sûr
     * aucun gestionnaire ; le message sert aux piles modèles, dont le script
     * est copié à la création. */
    hc_send(st, "newStack");
}

/* Dossier qui CONTIENT l'application — pas son intérieur.
 *
 * bundlePath désigne HC.app lui-même ; c'est son parent qui porte les piles
 * livrées à côté, demo.stack notamment. Sur une image disque montée, c'est le
 * volume ; une fois l'application installée, c'est /Applications. */
static NSURL *app_folder(void)
{
    NSString *p = [[NSBundle mainBundle] bundlePath];
    return [NSURL fileURLWithPath:[p stringByDeletingLastPathComponent]
                      isDirectory:YES];
}

- (void)openStack:(id)sender {
    if (hcv_menu_trappe("Open Stack…")) return;   /* la pile détourne l'article */
    NSOpenPanel *panel = [NSOpenPanel openPanel];
    [panel setCanChooseFiles:YES];
    [panel setAllowsMultipleSelection:NO];
    /* S'ouvrir là où l'application se trouve : sur l'image disque de
     * distribution, la pile de démonstration est juste à côté d'elle, et la
     * chercher à la main est le premier obstacle qu'un nouvel arrivant
     * rencontre. Le panneau retient ensuite le dernier dossier visité. */
    /* Le dossier de travail d'abord, s'il y en a un : c'est là que vivent
     * les piles qu'on a confiées à HC. */
    [panel setDirectoryURL:gDossierTravail ? gDossierTravail : app_folder()];
    if ([panel runModal] == NSModalResponseOK)
        [self loadStackAtPath:[[panel URL] path]];
}

/* File ▸ « Load Demos… » : LE NAVIGATEUR TÉLÉCHARGE, PAS HC.
 *
 * Décidé par l'utilisatrice le 30 octobre, entre deux voies : des démos
 * rangées dans l'application, ou un lien. Le lien l'a emporté, et c'est le
 * navigateur qui l'ouvre : il télécharge demo.dmg dans Téléchargements, le
 * Finder le monte au double-clic, et l'on glisse les piles dans son dossier
 * de travail.
 *
 * Trois raisons de ne pas télécharger depuis HC lui-même : il lui faudrait
 * le droit au réseau, que le bac à sable ne lui donne pas ; il ne pourrait
 * pas monter un DMG, le bac à sable ne lançant pas l'outil qui le fait ; et
 * l'App Store se méfie d'une application qui va chercher elle-même du code
 * (règle 2.5.2) — une pile porte des scripts. Ouvrir une page, en revanche,
 * ne demande aucun droit, et les démos se mettent à jour sur le site sans
 * nouvelle version de HC.
 *
 * L'adresse : déposée par l'utilisatrice le 30 octobre ; elle répond 200,
 * application/x-apple-diskimage, 5 355 087 octets. */
static NSString *const HC_URL_DEMOS = @"https://labynet.fr/download/demo.dmg";

- (void)loadDemos:(id)sender {
    (void)sender;
    if (hcv_menu_trappe("Load Demos…")) return;
    NSAlert *a = [[NSAlert alloc] init];
    [a setMessageText:@"Download the demo stacks?"];
    [a setInformativeText:
        @"Your web browser will download demo.dmg from labynet.fr. "
        @"Open it, then drag the stacks into your working folder "
        @"(File ▸ Choose Working Folder…)."];
    [a addButtonWithTitle:@"Download"];
    [a addButtonWithTitle:@"Cancel"];
    if ([a runModal] != NSAlertFirstButtonReturn) return;
    [[NSWorkspace sharedWorkspace] openURL:[NSURL URLWithString:HC_URL_DEMOS]];
}

/* File ▸ « Choose Working Folder… » : voir l'en-tête du dossier de travail,
 * en haut du fichier.
 *
 * Le dossier choisi est retenu tout de suite, pendant que le panneau en a
 * ouvert l'accès. Si la fenêtre ne montre encore rien — « Untitled » vierge,
 * le cas du tout premier lancement —, Home s'ouvre aussitôt, comme elle le
 * fera aux lancements suivants : choisir le dossier se voit. */
- (void)chooseWorkingFolder:(id)sender {
    (void)sender;
    if (hcv_menu_trappe("Choose Working Folder…")) return;
    NSOpenPanel *panel = [NSOpenPanel openPanel];
    [panel setCanChooseFiles:NO];
    [panel setCanChooseDirectories:YES];
    [panel setCanCreateDirectories:YES];
    [panel setAllowsMultipleSelection:NO];
    [panel setPrompt:@"Choose"];
    [panel setMessage:@"HC looks in this folder for your Home stack "
                      @"and for the stacks your scripts go to."];
    [panel setDirectoryURL:gDossierTravail ? gDossierTravail : dossier_documents()];
    if ([panel runModal] != NSModalResponseOK) return;

    NSURL *url = [panel URL];
    if (!dossier_travail_retient(url)) {
        NSAlert *a = [[NSAlert alloc] init];
        [a setMessageText:@"HC could not remember this folder."];
        [a setInformativeText:@"It will be used until HC quits. At the next "
                              @"launch, choose it again."];
        [a addButtonWithTitle:@"OK"];
        [a runModal];
    }
    if (gDossierTravail) [gDossierTravail stopAccessingSecurityScopedResource];
    [url startAccessingSecurityScopedResource];
    gDossierTravail = url;

    HCDocument *actif = [HCDocument current];
    if (actif && actif.path == nil && actif.stack && hc_stack_vierge(actif.stack)) {
        NSString *home = trouver_pile(@"Home");
        if (home) [self loadStackAtPath:home];
    }
}

/* Double-clic sur une pile dans le Finder. Sans ce message, AppKit refuse
 * le document avec « cannot open files in the HyperCard Stack format »,
 * meme quand le type est correctement declare dans Info.plist. */
- (BOOL)application:(NSApplication *)sender openFile:(NSString *)path {
    NSLog(@"openFile: %@ (gView=%@)", path, gView ? @"pret" : @"nil");
    if (!gLancee) { gPendingOpen = path; return YES; }   /* trop tot : voir plus haut */
    return [self loadStackAtPath:path];
}

/* Plusieurs piles laches d'un coup sur l'icone du Dock. */
- (void)application:(NSApplication *)sender openFiles:(NSArray<NSString *> *)paths {
    BOOL ok = NO;
    for (NSString *p in paths) {
        if (!gLancee) { gPendingOpen = p; ok = YES; break; }  /* on n'en garde qu'une */
        ok = [self loadStackAtPath:p] || ok;
    }
    [sender replyToOpenOrPrint:ok ? NSApplicationDelegateReplySuccess
                                  : NSApplicationDelegateReplyFailure];
}

/* « ABOUT HC » — LE PANNEAU DE macOS, ENRICHI, QUI INVITE SUR LABYNET.
 *
 * Demandé par l'utilisatrice le 3 octobre : un « À propos » joli, qui donne
 * envie de venir sur https://labynet.fr. Le panneau standard, et non une
 * fenêtre à nous — c'est son choix —, en anglais ET en français.
 *
 * Le panneau garde ce qu'il sait faire seul : l'icône, le nom, la version
 * lue dans CFBundleShortVersionString. On ne lui ajoute que les crédits, en
 * texte riche, avec un lien qui s'ouvre dans le navigateur. Les couleurs
 * sont celles du système (labelColor…) : le texte reste lisible en mode
 * sombre.
 *
 * Le menu appelle hcAPropos: par le premier répondeur ; NSApplication ne la
 * connaît pas et la passe à son délégué, ici.
 *
 * « Version » à vide : CFBundleVersion vaut encore 1 en dur, et le panneau
 * l'affichait entre parenthèses, « 0.7.8 (1) ». La chaîne vide est censée
 * l'ôter ; non vu à l'écran, à vérifier DANS HC. */
/* LA PAGE DES COMMENTAIRES, sur le site de l'utilisatrice — donnée par elle
 * le 24 novembre. Le menu (« Leave a Comment… ») et À propos y mènent. */
static NSString *const HC_URL_COMMENTAIRES = @"https://hc.labynet.fr/commentaires.php";

- (void)laisseCommentaire:(id)sender
{
    (void)sender;
    [[NSWorkspace sharedWorkspace] openURL:[NSURL URLWithString:HC_URL_COMMENTAIRES]];
}

- (IBAction)hcAPropos:(id)sender
{
    (void)sender;
    NSMutableParagraphStyle *centre = [[NSMutableParagraphStyle alloc] init];
    [centre setAlignment:NSTextAlignmentCenter];
    [centre setParagraphSpacing:4];

    NSFont *petite  = [NSFont systemFontOfSize:11];
    NSFont *grasse  = [NSFont boldSystemFontOfSize:11];
    NSFont *italien = [[NSFontManager sharedFontManager]
                          convertFont:petite toHaveTrait:NSItalicFontMask];
    NSDictionary *texte = @{ NSFontAttributeName: petite,
                             NSForegroundColorAttributeName: [NSColor labelColor],
                             NSParagraphStyleAttributeName: centre };
    NSDictionary *doux  = @{ NSFontAttributeName: italien,
                             NSForegroundColorAttributeName: [NSColor secondaryLabelColor],
                             NSParagraphStyleAttributeName: centre };
    NSDictionary *lien  = @{ NSFontAttributeName: grasse,
                             NSLinkAttributeName: [NSURL URLWithString:@"https://labynet.fr"],
                             NSParagraphStyleAttributeName: centre };
    NSDictionary *avis  = @{ NSFontAttributeName: grasse,
                             NSLinkAttributeName: [NSURL URLWithString:HC_URL_COMMENTAIRES],
                             NSParagraphStyleAttributeName: centre };
    /* SOUTENIR HC — demandé par l'utilisatrice le 6 octobre. Le bouton de don
     * PayPal qu'elle a créé, par son lien direct : un bouton en JavaScript ne
     * s'affiche que dans une page web. Lien vérifié : il ouvre la page de don
     * au nom de HC. GARDÉ DANS LA VERSION APP STORE, décidé par l'utilisatrice
     * le 27 novembre : Apple n'a rien dit à la soumission, et s'il refuse un
     * jour, « on perdra que 3 ou 4 jours et on fera une autre soumission ».
     * La page des commentaires porte aussi le bouton de don. */
    NSDictionary *don   = @{ NSFontAttributeName: grasse,
                             NSLinkAttributeName: [NSURL URLWithString:
                                 @"https://www.paypal.com/ncp/payment/V7F3MJJ2NRZ6L"],
                             NSParagraphStyleAttributeName: centre };

    NSMutableAttributedString *c = [[NSMutableAttributedString alloc] init];
    void (^ajoute)(NSString *, NSDictionary *) = ^(NSString *t, NSDictionary *a) {
        [c appendAttributedString:[[NSAttributedString alloc] initWithString:t
                                                                  attributes:a]];
    };

    ajoute(@"A HyperCard clone for today's Mac\n", texte);
    ajoute(@"Un clone d'HyperCard pour le Mac d'aujourd'hui\n\n", doux);

    ajoute(@"Stacks, news, and a pinball to play \u2014 come and visit\n", texte);
    ajoute(@"Des piles, des nouvelles et un flipper \u2014 venez nous voir\n", doux);
    ajoute(@"labynet.fr", lien);
    ajoute(@"\n\n", texte);

    ajoute(@"Tell us what you think, what you made, what you miss\n", texte);
    ajoute(@"Dites-nous ce que vous en pensez, ce que vous avez fait, ce qui manque\n", doux);
    ajoute(@"Leave a comment \u00B7 Laisser un commentaire", avis);
    ajoute(@"\n\n", texte);

    ajoute(@"HC is free. If you like it, you can help it grow\n", texte);
    ajoute(@"HC est gratuit. S'il vous plaît, vous pouvez l'aider \u00E0 grandir\n", doux);
    ajoute(@"Support HC \u00B7 Soutenir HC", don);
    ajoute(@"\n\n", texte);

    ajoute(@"\u00A9 2026 Patricia Benedetto \u00B7 co-author: Claude (Anthropic)\n", texte);
    /* LES CONTRIBUTEURS \u2014 demand\u00E9 par l'utilisatrice le 3 d\u00E9cembre : Patrick
     * Bores, premier contributeur (#221, #249), et Fr\u00E9d\u00E9ric Rinaldi, l'auteur
     * de l'XFCN FullDrag (1990-1992), refait en WebAssembly
     * (xcmd/exemples/fulldrag.c). */
    /* Et, le 18 d\u00E9cembre, \u00E0 sa demande : mkculp (PR #311, les formes du
     * guide relev\u00E9es sur 23 vraies piles), et Yamael, son ami, \u00E0 qui HC
     * doit l'id\u00E9e de la vid\u00E9o dans les cartes et la souris xylophoniste. */
    ajoute(@"With contributions by Patrick Bores and mkculp \u00B7 FullDrag XFCN by Fr\u00E9d\u00E9ric Rinaldi\n", texte);
    ajoute(@"Avec les contributions de Patrick Bores et mkculp \u00B7 XFCN FullDrag de Fr\u00E9d\u00E9ric Rinaldi\n", doux);
    /* TheJimmyJames, modérateur de Macintosh Repository, à qui HC doit le code
     * de ses boutons popup : ajouté le 24 décembre, à la demande de
     * l'utilisatrice. */
    ajoute(@"Popup buttons by TheJimmyJames\n", texte);
    ajoute(@"Boutons popup de TheJimmyJames\n", doux);
    ajoute(@"Ideas by Yamael: video in cards, the xylophone mouse\n", texte);
    ajoute(@"Id\u00E9es de Yamael : la vid\u00E9o dans les cartes, la souris xylophoniste\n", doux);
    ajoute(@"Free software, MIT licence \u00B7 Logiciel libre, licence MIT", doux);

    [NSApp orderFrontStandardAboutPanelWithOptions:@{
        NSAboutPanelOptionCredits: c,
        NSAboutPanelOptionVersion: @""
    }];
}
@end
