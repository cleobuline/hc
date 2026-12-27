//
//  HCdocument.m — une pile ouverte, avec sa fenêtre et sa vue
//

#import "Hcdocument.h"
#import "HCview.h"
#import "hc_file.h"     /* hc_empreinte */
#import "HCglobals.h"
#import "HCdialogs.h"    /* hcicon_panel_stack_closing */
#import "Hciconedit.h"   /* hcicon_edit_sync */

/* Définie dans HCview.m : désigne le HCDoc de la fenêtre active. */
extern void hc_set_active_doc(void *d);

/* La liste des documents ouverts, et celui qui est actif.
 *
 * Une liste plutôt qu'un tableau de taille fixe : rien n'oblige à borner le
 * nombre de piles ouvertes côté interface, et le noyau a déjà sa propre limite
 * pour son registre. */
static NSMutableArray<HCDocument *> *gDocs = nil;
static HCDocument *gCurrentDoc = nil;

/* La pile qui était au premier plan quand HC est passé à l'arrière-plan.
 *
 * Partir vers une autre application ne lui envoie rien (voir
 * windowDidResignMain:). Si l'on revient sur une AUTRE pile, ce retour est un
 * passage d'une fenêtre à l'autre, et celle-ci reçoit alors le suspendStack
 * qu'on lui avait épargné. Faible : elle a pu être fermée entre-temps. */
static __weak HCDocument *gPileQuittee = nil;

/* Vrai pendant documentPourLeNoyau: : le noyau enverra lui-même
 * openBackground et openCard (voir envoiePile:). */
static BOOL gLeNoyauSuit = NO;

/* Vrai pendant que HC quitte : voir setEnSortie:. */
static BOOL gEnSortie = NO;

@implementation HCDocument

+ (NSArray<HCDocument *> *)allDocuments {
    if (!gDocs) gDocs = [NSMutableArray array];
    return gDocs;
}

+ (HCDocument *)current { return gCurrentDoc; }

+ (void)setCurrent:(HCDocument *)doc {
    if (!doc || doc == gCurrentDoc) return;

    /* LA SÉLECTION DE PEINTURE NE TRAVERSE PAS LES FENÊTRES.
     *
     * Elle porte sur les pixels d'une carte précise, mais l'état qui la
     * retient est global : rectangle actif, points du lasso, fourmis. Passer
     * d'une pile à l'autre laissait donc une sélection de la pile A vivante
     * sous la pile B, et un « Effacer » ou un « Couper » dans B s'y appliquait
     * — sur une zone que personne n'avait jamais sélectionnée là.
     *
     * On l'abandonne AVANT de faire suivre gView, pour que la minuterie des
     * fourmis s'arrête sur la vue qui la portait.
     *
     * Perdre sa sélection en changeant de fenêtre est un petit désagrément ;
     * la voir agir sur la mauvaise pile n'en est pas un. La garder par
     * document — la ranger dans HCDoc, comme le reste de l'état de fenêtre —
     * serait plus aimable, et c'est la suite naturelle de ce nettoyage. */
    hcv_abandonne_selection();

    /* ET LA SÉLECTION D'OBJET ? ELLE N'A PLUS BESOIN DE RIEN ICI.
     *
     * Elle a traversé les fenêtres longtemps : gSelected était un global de
     * processus, et gTool l'est toujours, si bien qu'en passant de la pile A
     * à la pile B avec l'outil Bouton en main, object_selection_active()
     * restait vrai sur un objet de A. Couper le supprimait dans la fenêtre du
     * dessous, Bring Closer y changeait l'ordre de superposition, changeFont:
     * le restylait, et drawRect peignait son cadre rouge par-dessus la carte
     * de B, aux coordonnées d'un objet absent.
     *
     * Le premier correctif l'effaçait ici, d'une ligne, comme la sélection de
     * peinture juste au-dessus. Elle est maintenant un champ de HCDoc, donc
     * PAR FENÊTRE : il n'y a plus rien à effacer, puisque hc_set_active_doc
     * échange déjà tout le bloc quelques lignes plus bas. Revenir sur la pile
     * A y retrouve sa sélection, au lieu de l'avoir perdue.
     *
     * Et c'est mieux qu'un effacement : effacer suppose qu'on n'oublie aucun
     * chemin de bascule ; ranger supprime la question. Le paragraphe
     * ci-dessus disait « la garder par document serait plus aimable, et c'est
     * la suite naturelle de ce nettoyage » — pour la peinture, elle reste à
     * faire. */

    gCurrentDoc = doc;

    /* gView désigne la vue ACTIVE : c'est par lui que passent le noyau et les
     * palettes, qui n'ont pas à savoir combien de fenêtres existent. Le faire
     * suivre ici est ce qui rend le reste du programme indifférent au nombre
     * de piles ouvertes. */
    gView = doc.view;
    hcv_scroll_suit();
    /* L'état de document suit la fenêtre active : sans cela, toutes les vues
     * partageraient un même champ en édition, un même objet sélectionné, une
     * même carte — et la seconde fenêtre afficherait le contenu de la
     * première. */
    hc_set_active_doc([doc.view docState]);

    /* Et rendre au noyau la carte de CETTE pile.
     *
     * L'échange se fait dans les deux sens, et il manquait un sens. La vue
     * active lit hc_current_card() à chaque dessin et mémorise ce qu'elle y
     * trouve ; la vue inactive garde la sienne. Mais à l'instant du
     * basculement, la vue qui reprend la main est déjà « active » alors que le
     * noyau tient encore la carte de la pile qu'on vient de quitter — elle
     * adoptait donc une carte étrangère, et la sienne était perdue.
     *
     * D'où rememberedCard, qui court-circuite cette lecture. Le test sur
     * `owner` couvre le cas où la carte mémorisée n'appartient plus à la pile ;
     * on retombe alors sur la première, comme avant. */
    Object *garde = [doc.view rememberedCard];
    if (garde && garde->owner == doc.stack) {
        hc_set_current_card(garde);
    } else if (doc.stack) {
        Object *cur = hc_current_card();
        if (!cur || cur->owner != doc.stack) {
            for (int i = 0; i < doc.stack->nparts; i++)
                if (doc.stack->parts[i]->type == OBJ_CARD) {
                    hc_set_current_card(doc.stack->parts[i]);
                    break;
                }
        }
    }
}

+ (HCDocument *)documentForStack:(Object *)stack {
    if (!stack) return nil;
    for (HCDocument *d in [self allDocuments])
        if (d.stack == stack) return d;
    return nil;
}

+ (void)setEnSortie:(BOOL)enSortie { gEnSortie = enSortie; }

+ (HCDocument *)documentPourLeNoyau:(Object *)stack path:(NSString *)path {
    BOOL avant = gLeNoyauSuit;
    gLeNoyauSuit = YES;
    HCDocument *d = [HCDocument documentWithStack:stack path:path];
    gLeNoyauSuit = avant;
    return d;
}

+ (HCDocument *)documentWithStack:(Object *)stack path:(NSString *)path {
    if (!stack) return nil;

    int w = stack->w > 0 ? stack->w : 512;
    int h = stack->h > 0 ? stack->h : 342;

    /* Décaler chaque nouvelle fenêtre : sans cela elles se superposeraient au
     * pixel près, et rien ne dirait qu'une seconde pile s'est ouverte. */
    NSInteger rang = [[self allDocuments] count];
    CGFloat dx = 24 * (rang % 8), dy = 24 * (rang % 8);

    NSWindow *win = [[NSWindow alloc]
        initWithContentRect:NSMakeRect(140 + dx, 320 - dy, w, h)
                     /* Pas de redimensionnement ICI : applyStackSize le permet
                      * (HCview.m), une fois la vue dans sa vue defilante. Le
                      * calque de peinture est cree a la taille de la vue, et le
                      * laisser changer en cours de route le faisait repartir du
                      * PNG enregistre, effacant tout ce qui avait ete peint
                      * depuis la derniere sauvegarde. */
                     styleMask:(NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                                NSWindowStyleMaskMiniaturizable)
                    backing:NSBackingStoreBuffered defer:NO];
    [win setReleasedWhenClosed:NO];

    HCView *v = [[HCView alloc] initWithFrame:NSMakeRect(0, 0, w, h)];
    [v setAutoresizingMask:NSViewWidthSizable | NSViewHeightSizable];
    [win setContentView:v];

    HCDocument *d = [[HCDocument alloc] init];
    d.stack  = stack;
    d.path   = path;
    d.window = win;
    d.view   = v;
    [win setDelegate:d];

    [d registerDocument];
    /* La fenêtre reçoit sa poignée, et une carte plus grande que l'écran s'y
     * range. */
    [v applyStackSize];
    [win setTitle:path ? [path lastPathComponent]
                       : (stack->name ? hcv_texte(stack->name)
                                      : @"Untitled")];
    [win makeKeyAndOrderFront:nil];
    /* La vue doit être premier répondant, pas seulement présente.
     *
     * Les articles de menu à cible nulle — Couper, Copier, Coller — descendent
     * la chaîne des répondants. Si celle-ci part de la FENÊTRE, elle ne passe
     * jamais par la vue : AppKit ne trouve pas paste:, et grise l'article sans
     * même appeler validateMenuItem:. Cela ne se voyait pas avec l'outil
     * Bouton, dont les clics appellent makeFirstResponder:, mais l'outil
     * Browse n'a aucune raison de le faire. */
    [win makeFirstResponder:v];

    /* openStack, ENFIN.
     *
     * Le noyau ne l'envoyait que depuis « go to stack "X" » : ouvrir une pile
     * par le menu, par un double-clic ou au lancement ne le déclenchait
     * jamais. Tout ce qu'une pile fait à son ouverture — se donner ses menus,
     * régler ses champs, aller à la bonne carte — restait donc lettre morte
     * dès qu'on ne passait pas par un script.
     *
     * Ici et non chez l'appelant : c'est le seul point par lequel passent les
     * trois chemins d'ouverture. En dernier, une fois la fenêtre à l'écran et
     * la vue premier répondant, parce que le gestionnaire est du script et
     * qu'il peut vouloir montrer, écrire, ou changer de carte.
     *
     * La carte courante doit désigner CETTE pile avant l'envoi, sans quoi
     * « the target » et « me » parleraient de la fenêtre qu'on vient de
     * quitter. */
    [d envoiePile:"openStack"];
    /* L'empreinte APRÈS openStack : ce qu'une pile règle en s'ouvrant —
     * vider un champ, poser un compteur — n'est pas une modification de
     * l'utilisatrice, et ne doit pas faire poser la question. */
    hcv_pile_peinte_oublie(stack);
    d.empreinte = hc_empreinte(stack);
    [v setNeedsDisplay:YES];
    return d;
}

- (BOOL)estModifie {
    if (!self.stack) return NO;
    if (hcv_pile_peinte(self.stack)) return YES;
    unsigned long long e = hc_empreinte(self.stack);
    return e == 0 || e != self.empreinte;
}

/* LA QUESTION DU MAC : Save, Don't Save, Cancel — l'ordre et les mots que
 * macOS emploie partout. HyperCard ne la posait jamais : il enregistrait en
 * continu. C'est une protection propre à HC, qui ne touche à aucun mot
 * d'HyperTalk. */
- (BOOL)demandeSiModifie {
    if (![self estModifie]) return YES;
    [self.window makeKeyAndOrderFront:nil];
    NSString *nom = self.path ? [[self.path lastPathComponent] stringByDeletingPathExtension]
                              : hcv_texte(self.stack->name ? self.stack->name : "Untitled");
    NSAlert *a = [[NSAlert alloc] init];
    [a setMessageText:[NSString stringWithFormat:
        @"Do you want to save the changes made to the stack \u201C%@\u201D?", nom]];
    [a setInformativeText:@"Your changes will be lost if you don't save them."];
    [a addButtonWithTitle:@"Save"];
    [a addButtonWithTitle:@"Cancel"];
    NSButton *non = [a addButtonWithTitle:@"Don't Save"];
    [non setKeyEquivalent:@"d"];
    [non setKeyEquivalentModifierMask:NSEventModifierFlagCommand];
    NSModalResponse r = [a runModal];
    if (r == NSAlertSecondButtonReturn) return NO;          /* Cancel */
    if (r == NSAlertThirdButtonReturn)  return YES;         /* Don't Save */
    return hc_enregistre_document(self);                     /* Save */
}

/* La poignée : la carte passe dans sa vue défilante AVANT que la fenêtre ne
 * bouge, et en sort si la fenêtre retrouve la taille de la carte. La palette
 * Scroll montre la nouvelle partie visible. */
- (void)windowWillStartLiveResize:(NSNotification *)n {
    (void)n;
    [self.view ajusteFenetre:YES];
}

- (void)windowDidEndLiveResize:(NSNotification *)n {
    (void)n;
    [self.view ajusteFenetre:NO];
}

- (void)windowDidResize:(NSNotification *)n {
    (void)n;
    if (![self.window inLiveResize]) [self.view ajusteFenetre:NO];
    hcv_scroll_suit();
}

/* Le bouton vert : la carte entière. */
- (NSRect)windowWillUseStandardFrame:(NSWindow *)w defaultFrame:(NSRect)place {
    (void)w;
    return self.view ? hcv_cadre_entier(self.view, place) : place;
}

/* La case rouge de la fenêtre : la question d'abord, s'il y a lieu. */
- (BOOL)windowShouldClose:(NSWindow *)w {
    (void)w;
    return [self demandeSiModifie];
}

- (void)registerDocument {
    if (!gDocs) gDocs = [NSMutableArray array];
    if (![gDocs containsObject:self]) [gDocs addObject:self];
    if (self.stack) hc_register_stack(self.stack);
    [HCDocument setCurrent:self];
}

- (void)unregisterDocument {
    /* Retirer du registre du noyau AVANT toute libération : il y garde des
     * pointeurs empruntés, et une pile libérée sans avoir été retirée y
     * laisserait une adresse morte. */
    if (self.stack) hc_unregister_stack(self.stack);
    [gDocs removeObject:self];
    if (gCurrentDoc == self) {
        gCurrentDoc = [gDocs lastObject];
        gView = gCurrentDoc.view;
        hc_set_active_doc(gCurrentDoc ? [gCurrentDoc.view docState] : NULL);
    }
}

/* ---- fenêtre ---- */

/* Envoyer un message système à CETTE pile.
 *
 * La carte courante doit d'abord désigner la pile visée, sans quoi « the
 * target » et « me » parleraient de la fenêtre qu'on vient de quitter — la
 * même précaution que prenaient déjà openStack et closeStack, à la main et en
 * double. Elle est ici une fois pour les six.
 *
 * hc_send et non hc_send_systeme : « lock messages » sert à parcourir une
 * pile sans réveiller ses gestionnaires de carte. Aucun des six ne survient
 * pendant un parcours — ils viennent de l'utilisateur ou du système : un
 * lancement, une extinction, un changement d'application, un clic sur une
 * autre fenêtre. Les retenir n'empêcherait rien et masquerait un départ. */
- (void)envoiePile:(const char *)message
{
    Object *pile = self.stack;
    if (!pile || !message) return;

    Object *premiere = NULL;
    for (int i = 0; i < pile->nparts; i++)
        if (pile->parts[i]->type == OBJ_CARD) { premiere = pile->parts[i]; break; }
    if (!premiere) return;

    Object *cur = hc_current_card();
    if (!cur || cur->owner != pile) hc_set_current_card(premiere);

    /* UNE PILE QUI S'OUVRE OU SE FERME DANS SA FENÊTRE, C'EST TROIS MESSAGES.
     *
     * MESURÉ DANS HYPERCARD 2.4.1 sous Basilisk II (System 7.5.3), le 3
     * décembre 2026, avec une pile sonde (docs/mesures/ouverture_fermeture.txt) :
     * par File ▸ Open Stack… dans la même fenêtre ou dans une nouvelle, par
     * « go to stack », au lancement, une pile reçoit openStack,
     * openBackground, openCard ; quittée ou fermée par sa case, closeCard,
     * closeBackground, closeStack. Tous dans le même tick, tous à la carte.
     * Relevé DANS HC le même jour : openStack seul, closeStack seul.
     *
     * Ici, parce que c'est par ici que passent tous les openStack et
     * closeStack d'une fenêtre : documentWithStack:, les deux sites de la
     * fenêtre vierge (loadStackAtPath:, installStack:), windowWillClose:.
     * Sauf quand le noyau suit (documentPourLeNoyau:) : un go envoie déjà
     * openBackground et openCard en posant la carte. */
    BOOL ouverture = strcmp(message, "openStack") == 0 && !gLeNoyauSuit;
    BOOL fermeture = strcmp(message, "closeStack") == 0;
    if (fermeture) {
        [self envoieACarte:"closeCard"];
        [self envoieACarte:"closeBackground"];
        if (self.stack != pile) return;
    }
    hc_send(premiere, message);
    if (ouverture) {
        [self envoieACarte:"openBackground"];
        [self envoieACarte:"openCard"];
    }
}

/* Un message de carte à la carte courante de CETTE pile, et seulement si elle
 * l'est encore : un gestionnaire peut être allé ailleurs entre deux. Ce que
 * fait HyperCard dans ce cas : NON MESURÉ. */
- (void)envoieACarte:(const char *)message
{
    Object *pile = self.stack;
    Object *carte = hc_current_card();
    if (!pile || !carte || carte->owner != pile) return;
    hc_send(carte, message);
}

/* La fenêtre passe au premier plan : ce document devient l'actif.
 *
 * C'est le seul endroit qui décide du document courant, et c'est voulu :
 * l'utilisateur désigne la pile sur laquelle il travaille en cliquant sur sa
 * fenêtre, comme dans toute application à documents multiples. */
- (void)windowDidBecomeMain:(NSNotification *)note {
    [HCDocument setCurrent:self];
    /* Remettre la vue en premier répondant : le passage d'une fenêtre à
     * l'autre peut le laisser sur la fenêtre elle-même, et les articles de
     * menu à cible nulle ne trouveraient plus la vue. */
    if (self.view && [self.window firstResponder] != self.view)
        [self.window makeFirstResponder:self.view];
    /* Replacer le noyau sur la carte de CETTE pile : c'est setCurrent: qui
     * s'en charge maintenant, seul point de passage obligé de tous les
     * changements de document — la fermeture d'une fenêtre y passe aussi, et
     * dupliquer le choix ici les aurait fait diverger. */
    [self.view setNeedsDisplay:YES];

    /* En quittant, ce n'est pas l'utilisatrice qui change de pile : voir
     * setEnSortie: et windowDidResignMain:. */
    if (gEnSortie) return;

    /* resumeStack : on REVIENT sur cette pile. Pas la première fois — voir
     * dejaVue. L'envoi vient en dernier, la fenêtre en place et le document
     * courant désigné, parce que le gestionnaire est du script et peut
     * vouloir écrire, montrer, ou changer de carte. */
    /* Retour d'une autre application sur une pile qui n'est pas celle qu'on
     * avait quittée : celle-là, on la quitte maintenant, et elle reçoit son
     * suspendStack d'abord, comme à tout passage d'une fenêtre à l'autre.
     * Retour sur la même pile : rien n'avait été suspendu, rien à reprendre. */
    HCDocument *quittee = gPileQuittee;
    gPileQuittee = nil;
    if (quittee && quittee != self && quittee.dejaVue && !quittee.enFermeture)
        [quittee envoiePile:"suspendStack"];

    if (!self.dejaVue) { self.dejaVue = YES; return; }
    if (quittee != self) [self envoiePile:"resumeStack"];
}

/* suspendStack : on QUITTE cette pile pour une autre, sans la fermer.
 *
 * Rien à faire si elle n'a jamais été au premier plan : on ne quitte pas ce
 * qu'on n'a pas visité. Et rien non plus pendant la fermeture — windowWillClose
 * envoie closeStack, qui dit déjà mieux ce qui se passe ; enchaîner les deux
 * ferait défaire la pile en deux temps. */
- (void)windowDidResignMain:(NSNotification *)note {
    (void)note;
    if (!self.dejaVue || self.enFermeture) return;

    /* EN QUITTANT HC, PAS DE suspendStack.
     *
     * MESURÉ DANS HYPERCARD 2.4.1 sous Basilisk II (System 7.5.3), le 3
     * décembre 2026 : quitter, Sonde devant, donne closeCard,
     * closeBackground, closeStack, sans suspendStack avant
     * (docs/mesures/ouverture_fermeture.txt, G). Relevé DANS HC le 4
     * décembre : la question « Save changes? » (demandeSiModifie) met devant
     * la fenêtre de la pile modifiée, et celle qui était devant recevait
     * suspendStack — sans resumeStack, puisque l'on quitte. HyperCard ne
     * posait pas cette question. */
    if (gEnSortie) return;

    /* Passer à une autre application n'est pas quitter la pile.
     *
     * Mesuré dans HyperCard 2.4.1 sous Basilisk II (System 7.5.3), le
     * 1er décembre 2026 : aller au Finder et revenir n'envoie ni suspendStack,
     * ni resumeStack, ni suspend, ni resume. suspendStack et resumeStack ne
     * partent que lorsqu'une autre fenêtre de pile de HyperCard passe devant
     * (docs/mesures/suspendstack.txt). Relevé dans HC le même jour : au
     * changement d'application, windowDidResignMain arrive [NSApp isActive]
     * déjà à NO ; d'une fenêtre de HC à l'autre, à YES. */
    if (![NSApp isActive]) { gPileQuittee = self; return; }

    [self envoiePile:"suspendStack"];
}

- (void)windowWillClose:(NSNotification *)note {
    (void)note;

    /* Fermer une fenêtre lui fait perdre le premier plan : sans ce drapeau,
     * windowDidResignMain enverrait suspendStack juste avant closeStack. */
    self.enFermeture = YES;

    /* Une pile qu'on ferme ne doit pas recevoir plus tard le suspendStack
     * d'un retour d'une autre application (windowDidBecomeMain:). */
    if (gPileQuittee == self) gPileQuittee = nil;

    /* Fermer une fenêtre libère sa pile.
     *
     * L'ordre compte, et chaque étape répare une façon de planter :
     *
     * 1. la vue lâche ce qu'elle retient — champ en édition, objet
     *    sélectionné, cache de bitmaps — sinon le prochain redessin suivrait
     *    des pointeurs dans de la mémoire rendue ;
     * 2. le noyau perd la pile de son registre, faute de quoi « stack "X" »
     *    la retrouverait après sa mort ;
     * 3. si la carte courante du noyau appartenait à cette pile, on le
     *    déplace vers une pile qui survit — l'interpréteur lit
     *    hc_current_card() à chaque commande ;
     * 4. et seulement là, hc_free.
     *
     * Sans cette libération, chaque fermeture perdait la pile entière :
     * cartes, champs, plages de style, bitmaps de peinture. */
    Object *pile = self.stack;

    /* Rendre CE document actif le temps du nettoyage : resetForNewStack agit
     * sur le document actif, et fermer une fenêtre qui n'est pas au premier
     * plan viderait celui d'une autre. */
    HCDocument *avant = [HCDocument current];
    [HCDocument setCurrent:self];

    /* closeStack AVANT tout démontage — c'est la dernière fois que la pile
     * est entière, et un gestionnaire y lit encore ses champs. Le pendant de
     * l'openStack de documentWithStack:, et ce par quoi une pile défait ce
     * qu'elle avait posé : ses menus, notamment, qui ne s'en iraient pas
     * autrement puisqu'ils ne vivent pas dans la pile.
     *
     * La carte courante doit être ici aussi, pour la même raison qu'à
     * l'ouverture. */
    [self envoiePile:"closeStack"];
    hcv_pile_peinte_oublie(pile);
    [self.view resetForNewStack];
    /* LE CACHE DE PEINTURE EST À TOUTES LES PILES, pas à celle-ci : un dessin
     * n'y vit que jusqu'à l'enregistrement. Le vider sans le recopier dans le
     * noyau perdait le dessin non enregistré des AUTRES fenêtres ouvertes.
     * Relevé à la lecture le 4 décembre, sur la piste d'un audit extérieur
     * (Antigravity) ; comme Cut Card (HCview.m), on recopie d'abord.
     * MESURÉ DANS HC (l'application) par l'utilisatrice le même jour : deux
     * piles, un trait dans B, A fermée — le trait disparaissait ; avec la
     * recopie, il reste. */
    [self.view flushPaintToKernel];
    [self.view clearPaintCache];
    [self unregisterDocument];
    /* unregisterDocument a déjà désigné un remplaçant si nous étions l'actif ;
     * on ne rétablit donc l'ancien que s'il survit et n'était pas nous. */
    if (avant && avant != self && [[HCDocument allDocuments] containsObject:avant])
        [HCDocument setCurrent:avant];

    if (pile) {
        Object *cur = hc_current_card();
        if (cur && cur->owner == pile) {
            Object *repli = NULL;
            HCDocument *autre = [HCDocument current];
            if (autre && autre.stack && autre.stack != pile) {
                for (int i = 0; i < autre.stack->nparts; i++)
                    if (autre.stack->parts[i]->type == OBJ_CARD) {
                        repli = autre.stack->parts[i];
                        break;
                    }
            }
            hc_set_current_card(repli);   /* NULL si c'était la dernière pile */
        }
        /* Les icônes appartiennent à la pile : deux choses la retiennent
         * encore, et toutes deux mourraient avec elle.
         *
         * Le panneau Icônes garde un pointeur sur la pile et sur celle que sa
         * grille dessine — on le referme s'il montrait celle-ci.
         *
         * Le catalogue de travail de HCicons, lui, est lié à une pile par son
         * ADRESSE. Une pile libérée puis une autre allouée au même endroit
         * passeraient pour la même, et l'on afficherait les icônes de la
         * défunte : on rompt le lien. Le prochain dessin d'une fenêtre
         * survivante rétablira le sien. */
        hcicon_panel_stack_closing(pile);
        hcicon_edit_sync(NULL);
        /* Le presse-papiers emprunte un pointeur sur le fond de la carte
         * copiée : il ne doit pas survivre à sa pile. La carte et la copie du
         * fond, elles, sont possédées et restent collables ailleurs. */
        hc_clipboard_stack_closing(pile);

        self.stack = NULL;
        hc_free(pile);
    }

    /* Rompre le lien : AppKit peut encore envoyer des messages à un délégué
     * après la fermeture, et nous n'avons plus rien à en faire. */
    [self.window setDelegate:nil];
    self.view   = nil;
    self.window = nil;
}

@end
