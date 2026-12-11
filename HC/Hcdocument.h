#ifndef HCdocument_h
#define HCdocument_h

#import <Cocoa/Cocoa.h>
#import "hc_core.h"

@class HCView;

/* ═══ Une pile ouverte, avec sa fenêtre ══════════════════════════════════════
 *
 * Jusqu'ici l'application tenait une seule pile dans une variable globale, et
 * une seule fenêtre venue du nib. Ouvrir plusieurs piles demande de regrouper
 * ce qui va ensemble : la pile, le fichier d'où elle vient, sa fenêtre et sa
 * vue.
 *
 * La classe ne POSSÈDE pas la pile au sens de la mémoire — c'est hc_free qui
 * la libère, et le noyau tient son propre registre. Elle possède en revanche
 * la fenêtre et la vue, qui n'existent que pour elle.
 *
 * `path` est nil tant que la pile n'a jamais été enregistrée. Il sert à deux
 * choses : « Enregistrer » sans redemander, et la recherche de « go to stack
 * "X" », qui commence à côté de la pile courante comme le faisait HyperCard. */
@interface HCDocument : NSObject <NSWindowDelegate>

@property (assign, nonatomic) Object       *stack;
@property (strong, nonatomic) NSString     *path;
@property (strong, nonatomic) NSWindow     *window;
@property (strong, nonatomic) HCView       *view;
@property (assign, nonatomic) int           cardCount;  /* cartes créées */

/* Vrai dès que cette fenêtre a été au premier plan une première fois.
 *
 * suspendStack et resumeStack disent qu'on QUITTE une pile ouverte pour une
 * autre, et qu'on y REVIENT. La toute première fois qu'une fenêtre passe au
 * premier plan, on n'y revient pas : on l'ouvre, et c'est openStack qui le
 * dit. Sans ce drapeau, chaque ouverture aurait envoyé resumeStack dans la
 * foulée d'openStack, et une pile qui règle ses menus dans les deux les
 * aurait posés deux fois. */
@property (assign, nonatomic) BOOL          dejaVue;

/* Vrai à partir de windowWillClose:. Fermer une fenêtre lui fait perdre le
 * premier plan, ce qui enverrait suspendStack juste avant closeStack. */
@property (assign, nonatomic) BOOL          enFermeture;

/* L'EMPREINTE de la pile à l'ouverture, ou au dernier enregistrement
 * (hc_empreinte, sans le dessin), et la question qu'elle permet : la pile
 * a-t-elle changé ? Le dessin a sa propre marque, hcv_pile_peinte. Demandé
 * par l'utilisatrice le 27 novembre : « si la stack a été modifiée, à la
 * fermeture demander si on sauve ». */
@property (assign, nonatomic) unsigned long long empreinte;
- (BOOL)estModifie;

/* Poser la question « Save changes? » si la pile a changé. Rend NO si
 * l'utilisatrice annule, ou si l'enregistrement a échoué : la fenêtre reste
 * ouverte, HC ne quitte pas. */
- (BOOL)demandeSiModifie;

/* Le pendant de dejaVue pour les messages système du cycle de vie. */
- (void)envoiePile:(const char *)message;

/* Le document actif : celui dont la fenêtre est au premier plan. C'est lui
 * que visent les commandes de menu et les scripts. */
+ (HCDocument *)current;
+ (void)setCurrent:(HCDocument *)doc;

/* Tous les documents ouverts, dans l'ordre d'ouverture. */
+ (NSArray<HCDocument *> *)allDocuments;

/* Celui qui porte cette pile, ou nil. Sert aux callbacks du noyau, qui ne
 * connaissent que des Object *. */
+ (HCDocument *)documentForStack:(Object *)stack;

/* Fabrique un document complet : fenêtre, vue, enregistrement.
 *
 * `path` peut être nil pour une pile jamais enregistrée. La fenêtre est
 * décalée par rapport à la précédente, faute de quoi les piles s'empileraient
 * exactement l'une sur l'autre et l'on croirait qu'il ne s'en est ouvert
 * qu'une. */
+ (HCDocument *)documentWithStack:(Object *)stack path:(NSString *)path;

/* La même chose pour une pile où le NOYAU se rend (« go to stack "X" ») :
 * sa fenêtre reçoit openStack, mais ni openBackground ni openCard, que le
 * noyau envoie lui-même en posant la carte (change_de_carte). Sans quoi ils
 * partiraient deux fois. Voir envoiePile:. */
+ (HCDocument *)documentPourLeNoyau:(Object *)stack path:(NSString *)path;

/* HC est en train de quitter : les fenêtres qui passent devant pour poser
 * « Save changes? » n'envoient ni suspendStack ni resumeStack. Voir
 * applicationShouldTerminate: (AppDelegate.m). */
+ (void)setEnSortie:(BOOL)enSortie;

/* Enregistrer le document là où il vit, ou, s'il n'a jamais été enregistré,
 * là où l'utilisatrice le dit. Rend YES si c'est écrit. Défini dans
 * AppDelegate.m, à côté de « Save a Copy… », dont il partage l'écriture. */
BOOL hc_enregistre_document(HCDocument *doc);

/* Enregistre le document dans la liste et auprès du noyau. */
- (void)registerDocument;
- (void)unregisterDocument;

@end

#endif /* HCdocument_h */
