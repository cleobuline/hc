/* hc_core.h — Noyau du clone HyperCard : modèle d'objets et passage de messages.
 *
 * Hiérarchie fidèle à HyperCard :
 *     pile (stack)
 *       └── fonds (backgrounds)   ── boutons/champs de fond
 *       └── cartes (cards)        ── boutons/champs de carte
 *
 * Chaîne de remontée des messages (le coeur du système) :
 *     objet de carte  →  carte  →  fond  →  pile
 *     objet de fond   →  carte  →  fond  →  pile
 *
 * Un gestionnaire qui exécute `pass <message>` laisse le message
 * poursuivre sa route vers le maillon suivant.
 */
#ifndef HC_CORE_H
#define HC_CORE_H

#include "hc_notes.h"   /* HcNote, pour le crochet play_notes */

typedef enum {
    OBJ_STACK,
    OBJ_BACKGROUND,
    OBJ_CARD,
    OBJ_BUTTON,
    OBJ_FIELD
} ObjType;

typedef struct Object Object;

/* ---- Styles par plage de caractères ----
 * HyperCard laisse le style, la police et le corps varier à l'intérieur d'un
 * même champ : « set the textStyle of word 3 of line 2 of field 1 to bold ».
 * Le texte porte donc une liste de plages, chacune couvrant un intervalle de
 * caractères [start, start+len) et donnant les attributs qui s'y appliquent.
 * Ce qui n'est couvert par aucune plage prend les attributs du champ entier.
 *
 * Les trois attributs sont indépendants, comme dans HyperCard 2.x : poser un
 * style sur un mot ne touche pas sa police, et réciproquement. Chacun a sa
 * SENTINELLE D'HÉRITAGE, qui veut dire « prends la valeur du champ » :
 *     font  == NULL              -> Object.textfont
 *     size  == 0                 -> Object.textsize
 *     style == HC_STYLE_INHERIT  -> Object.textstyle
 *     color == HC_COLOR_INHERIT  -> noir, ou la couleur du champ
 *
 * La couleur est un ajout : HyperCard était en noir et blanc, et n'avait pas
 * de « textColor ». Elle suit néanmoins la même mécanique que les trois
 * autres, ce qui évite d'inventer un second système de plages. Encodée en
 * 0xRRGGBB, avec une sentinelle À PART de zéro — qui est le noir, une couleur
 * légitime qu'on doit pouvoir poser explicitement.
 * Le style a besoin d'une sentinelle À PART de zéro : zéro veut dire « plain,
 * explicitement », ce qui doit effacer le gras du champ sur cette plage. Les
 * confondre rendait « set the textStyle of word 3 to plain » sans effet dans
 * un champ gras — la plage était jetée, et le mot reprenait le gras du champ.
 * Une plage dont les trois champs valent leur sentinelle ne dit plus rien et
 * se fait jeter par runs_tidy.
 *
 * Ces sentinelles sont INTERNES : hc_run_attrs les résout avant de rendre la
 * main à l'hôte, qui ne voit que des valeurs effectives. */
struct TextRun { int start, len; int style; int size; char *font; int color; };
struct RunList { struct TextRun *v; int n, cap; };

/* Bits de style. Les trois premiers sont ceux qu'Object.textstyle utilisait
 * déjà, conservés à l'identique pour ne pas casser les piles enregistrées. */
#define HC_BOLD       1
#define HC_ITALIC     2
#define HC_UNDERLINE  4
#define HC_OUTLINE    8
#define HC_SHADOW    16
#define HC_CONDENSE  32
#define HC_EXTEND    64
#define HC_GROUP    128
#define HC_STYLE_MIXED   (-1) /* rendu par une lecture sur plage non homogène */
#define HC_STYLE_INHERIT (-2) /* plage muette sur le style : voir plus haut */
#define HC_COLOR_INHERIT (-1) /* plage muette sur la couleur : voir plus haut */

/* Traduit un nom de couleur, « #RRGGBB » ou « r,v,b » en 0xRRGGBB, et rend
 * HC_COLOR_INHERIT si ce n'en est pas une. Les noms sont acceptés en français
 * comme en anglais — vert, green, rouge, red… C'est le vocabulaire de
 * « set the textColor », ouvert pour que la peinture parle le même. */
/* « x is a date ». La MÊME définition que celle dont `convert` se sert, prise
 * dans son acception stricte : rien d'incompris dans la chaîne, et des
 * composantes qui existent au calendrier. 99/99/99 est donc refusé, et
 * « 12/25/96patate » aussi. Une heure seule n'est pas une date. */
int hc_est_date(const char *s);

int hc_color_from_name(const char *v);

/* La même, avec l'opacité : « 255,0,0,128 ». `alpha` reçoit 0..255, et 255
 * quand la couleur n'en mentionne pas. Seule la peinture s'en sert — un
 * calque a un canal alpha, une plage de style de champ n'en a pas. */
int hc_color_from_name_alpha(const char *v, int *alpha);

/* texte d'un champ de fond, propre à une carte, avec ses plages de style :
 * un champ de fond non partagé a un texte ET un style par carte. */
struct BgText { int field_id; char *text; struct RunList runs; };

/* L'allumage d'un bouton de fond NON PARTAGÉ, pour une carte donnée.
 *
 * Pendant exact de BgText : quand sharedHilite est faux, l'allumage cesse
 * d'être une propriété du bouton pour devenir une propriété de la carte —
 * chaque carte du fond garde le sien. Les cases à cocher d'un questionnaire
 * en dépendent, elles n'auraient aucun sens partagées.
 *
 * Une carte ne retient que les boutons qu'elle a effectivement allumés :
 * l'absence d'entrée vaut éteint. */
struct BgHilite { int button_id; int hilite; };

/* ---- Icônes de pile ----
 * HyperCard rangeait les icônes de boutons en ressources ICON dans le fichier
 * de pile lui-même : une pile emportait ses icônes, et un bouton n'en retenait
 * que le numéro. On fait pareil, la table appartient à l'objet PILE.
 *
 * 32×32 en 1 bit, soit 128 octets : 32 lignes de 4 octets, bit de poids fort à
 * gauche, bit à 1 = encre. C'est la disposition d'une ressource ICON, et celle
 * du catalogue d'origine compilé dans l'application — les deux tables se
 * lisent donc avec le même code.
 *
 * Le noyau ne sait pas dessiner : ces octets lui sont opaques, comme l'est
 * déjà le base64 de `paint`. */
#define HC_ICON_BYTES 128
#define HC_ICON_COTE   32                  /* une icône est carrée */
#define HC_ICON_PIXELS (HC_ICON_COTE * HC_ICON_COTE)   /* 1024 */
#define HC_ICON_COULEURS_MAX 256

/* UN CICON : LA MÊME ICÔNE, EN COULEUR.
 *
 * Un octet par pixel, index dans la palette de l'icône. L'INDEX 0 EST
 * TRANSPARENT — c'est ce qui remplace le masque 1 bit d'une ressource cicn du
 * Macintosh, et ça évite d'avoir deux images à tenir d'accord.
 *
 * LA PALETTE APPARTIENT À L'ICÔNE, pas à la pile. Une icône copiée d'une pile
 * à l'autre emporte donc ses couleurs, comme une ressource cicn emportait sa
 * table. Le prix est quelques octets répétés entre deux icônes de la même
 * famille ; le bénéfice est qu'aucune icône ne peut changer de couleurs parce
 * qu'une autre a été modifiée.
 *
 * POURQUOI UN INDEX ET NON DU RVBA DIRECT. Le format de pile est du TEXTE, et
 * le noyau doit pouvoir tenir un cicon sans savoir dessiner — c'est ce qui
 * rend la chose testable sous Linux, où tournent les harnais. Un PNG en base64
 * aurait été plus court à écrire et opaque au noyau : tout le cicon aurait
 * vécu dans la couche Cocoa, la seule qui n'a aucun test.
 *
 * ET LE CHOIX D'UN OCTET PLEIN plutôt que quatre bits : 256 couleurs au lieu
 * de 16, et surtout aucun dépaquetage de demi-octets. Mille vingt-quatre
 * octets par icône, écrits en hexadécimal comme les cent vingt-huit du noir et
 * blanc — une ligne du fichier reste une ligne de l'icône, et le dessin se
 * devine encore à l'œil nu. */
struct HcIconCouleur {
    int           ncouleurs;                             /* 1..HC_ICON_COULEURS_MAX */
    unsigned char palette[HC_ICON_COULEURS_MAX][3];      /* RVB ; [0] inutilisé */
    unsigned char pixels[HC_ICON_PIXELS];                /* index, 0 = transparent */
};

struct StackIcon {
    int           id;
    char         *name;                    /* possédé : libéré par hc_free */
    unsigned char bits[HC_ICON_BYTES];

    /* NULL tant que l'icône est en noir et blanc, et c'est le cas de toutes
     * celles d'avant. Quand il est posé, `bits` reste JUSTE : il porte la
     * silhouette, dérivée automatiquement (tout pixel non transparent est de
     * l'encre). Tout ce qui dessinait une icône avant continue donc de
     * marcher sans le savoir, et une pile en couleur reste utilisable là où
     * seul le noir et blanc est disponible. */
    struct HcIconCouleur *couleur;
};

/* --- couleur d'une icône ---
 * hc_icon_couleur      : NULL si l'icône est en noir et blanc.
 * hc_icon_couleur_cree : la crée si besoin, toute transparente, et la rend.
 *                        Rend NULL si la mémoire manque.
 * hc_icon_couleur_ote  : retour au noir et blanc ; `bits` est conservé tel
 *                        quel, donc la silhouette survit à la perte des
 *                        couleurs.
 * hc_icon_silhouette   : redérive `bits` depuis les pixels. Appelée par le
 *                        noyau après chaque écriture qu'il fait lui-même ;
 *                        un hôte qui touche `pixels` directement doit
 *                        l'appeler, sinon la silhouette date. */
struct HcIconCouleur *hc_icon_couleur(struct StackIcon *ic);
struct HcIconCouleur *hc_icon_couleur_cree(struct StackIcon *ic);
void                  hc_icon_couleur_ote(struct StackIcon *ic);
void                  hc_icon_silhouette(struct StackIcon *ic);

/* --- édition d'une icône en couleur ---
 *
 * TOUTE LA LOGIQUE EST ICI, ET C'EST DÉLIBÉRÉ. L'éditeur est en Objective-C,
 * donc sans aucun test automatique ; ce qu'on peut faire tenir dans le noyau y
 * gagne un harnais. Hciconedit.m ne garde que les clics et le dessin.
 *
 * hc_icon_couleur_depuis_bits : passe une icône NOIR ET BLANC en couleur SANS
 *     perdre son dessin — chaque pixel d'encre devient l'index 1, peint de la
 *     couleur donnée. C'est le geste « mettre en couleur » de l'éditeur, et il
 *     doit être sans perte : une icône qui se viderait en gagnant la couleur
 *     ferait perdre un travail au premier clic.
 *
 * hc_icon_pixel_pose / _lu : un pixel par son index. Poser met la silhouette à
 *     jour, si bien que `bits` ne peut pas dater d'un coup de pinceau.
 *     Rendent 0 (ou ne font rien) hors des bornes plutôt que de déborder.
 *
 * hc_icon_palette_pose : pose une couleur à un index, en agrandissant la
 *     palette si besoin. Refuse l'index 0, qui EST la transparence.
 *
 * hc_icon_palette_index : l'index de cette couleur, en la créant si elle n'y
 *     est pas. Rend 0 si la palette est pleine — l'appelant doit alors choisir
 *     la plus proche, ce que le noyau ne sait pas faire (il ne dessine pas).
 *     C'est cette porte que le collage d'une image utilisera.
 *
 * hc_icon_tourne : un quart de tour horaire, couleur comprise. */
int  hc_icon_couleur_depuis_bits(struct StackIcon *ic,
                                 unsigned char r, unsigned char v, unsigned char b);
void hc_icon_pixel_pose(struct StackIcon *ic, int x, int y, int index);
int  hc_icon_pixel_lu(const struct StackIcon *ic, int x, int y);
int  hc_icon_palette_pose(struct StackIcon *ic, int index,
                          unsigned char r, unsigned char v, unsigned char b);
int  hc_icon_palette_index(struct StackIcon *ic,
                           unsigned char r, unsigned char v, unsigned char b);
void hc_icon_tourne(struct StackIcon *ic);

/* COLLER UNE IMAGE DANS UNE ICÔNE.
 *
 * `rvba` fait HC_ICON_PIXELS × 4 octets, rouge-vert-bleu-alpha, ligne par
 * ligne du haut vers le bas. L'hôte s'occupe de découper et de mettre à
 * l'échelle — lui seul sait lire un PNG ou un presse-papiers ; le noyau ne
 * reçoit que des octets.
 *
 * UN ALPHA SOUS 128 DEVIENT TRANSPARENT, index 0. Le seuil plutôt qu'un
 * mélange : une icône n'a pas de demi-transparence, et prétendre le contraire
 * obligerait à inventer un fond pour mélanger avec.
 *
 * LA PALETTE SE CONSTRUIT SEULE :
 *   · 255 couleurs distinctes ou moins → elles sont reprises EXACTEMENT. Le
 *     collage est alors sans perte, et c'est le cas courant — un bout de
 *     dessin, un logo, un aplat.
 *   · au-delà → découpe médiane (median cut) en 255 boîtes, chaque boîte
 *     rendant la moyenne de ce qu'elle contient. C'est ce qui arrive sur une
 *     photo ou un tramé dense, où 256 couleurs sur 32×32 sont de toute façon
 *     un luxe.
 *
 * PAS DE TRAMAGE. Sur 32×32 un tramage ressemble à du bruit, il salit les
 * aplats, et il rend le dessin impossible à retoucher à la main ensuite —
 * ce qui est justement ce qu'on vient à faire dans un éditeur d'icônes.
 *
 * Rend le nombre de couleurs de la palette, ou 0 en cas d'échec. */
int hc_icon_colle_rvba(struct StackIcon *ic, const unsigned char *rvba);

/* --- copier une icône, et comparer deux icônes ---
 *
 * TOUT CE QUI DUPLIQUE UNE ICÔNE DOIT PASSER PAR ICI. Le presse-papiers le
 * faisait à la main, avec un memcpy des 128 bits — donc une icône en couleur
 * copiée d'une pile à l'autre arrivait EN NOIR ET BLANC. Le défaut était
 * discret parce que la silhouette, elle, passait : l'icône était là, au bon
 * endroit, juste décolorée. On aurait cherché du côté de l'affichage.
 *
 * hc_icon_meme_dessin compare les DEUX : le presse-papiers s'en sert pour
 * savoir si l'icône du même numéro, là-bas, est déjà la bonne. Ne comparer
 * que les bits ferait passer une icône en couleur pour identique à la version
 * noir et blanc qui porte la même silhouette — et la couleur serait perdue en
 * croyant avoir évité un doublon.
 *
 * hc_icon_copie_dessin ne touche NI le numéro NI le nom : ce sont des
 * identités, pas du dessin, et l'appelant les a déjà décidés. */
int  hc_icon_copie_dessin(struct StackIcon *dst, const struct StackIcon *src);
int  hc_icon_meme_dessin(const struct StackIcon *a, const struct StackIcon *b);

struct Object {
    ObjType  type;
    int      id;
    char    *name;      /* nom de l'objet (peut être NULL) */

    /* LE CHEMIN DU FICHIER, pour une PILE seulement, ou NULL.
     *
     * Le noyau ne le connaissait pas : c'était le document qui le tenait, et
     * « the long name of this stack » ne pouvait donc rendre que le NOM.
     * HyperCard y met le chemin complet, et c'est ce qui rend la forme longue
     * utilisable : deux piles ouvertes peuvent porter le même nom, leur chemin
     * non.
     *
     * Posé par hc_load et par hc_save, les deux seuls endroits qui le
     * connaissent. Il n'est JAMAIS écrit dans le .stack : le chemin dit où le
     * fichier se trouve, pas ce qu'il contient, et l'y graver le rendrait faux
     * au premier déplacement. */
    char    *path;
    char    *script;    /* script HyperTalk brut */

    /* Arbre du script, analysé une seule fois et gardé.
     *
     * L'ancien interpréteur relit et redécoupe le texte à chaque instruction :
     * sur une boucle de cent mille tours, les deux tiers du temps y passent.
     * L'exécuteur v3 travaille sur un arbre, qu'il serait absurde de
     * reconstruire à chaque message.
     *
     * Opaques ici : hc_core.h est du C pur et ne connaît pas les types de la
     * bibliothèque. Voir script_arbre() dans hc_core.c.
     *
     * INVALIDATION : toute écriture dans `script` doit passer par
     * hc_set_script, qui jette l'arbre. Modifier le champ en direct laisserait
     * un arbre décrivant l'ancien texte, et le gestionnaire exécuté ne serait
     * plus celui qu'on lit. */
    void    *arbre;     /* HctNoeud *   — racine, ou NULL                  */
    void    *reserve;   /* HctReserve * — mémoire de l'arbre               */
    void    *lot;       /* HctLot *     — jetons, pointant dans `script`   */
    int      arbre_sain;/* 1 si l'analyse n'a rien signalé                 */
    int      arbre_signale; /* le refus a déjà été tracé une fois           */
    int      arbre_faute_ligne; /* ligne de la première faute, 0 si aucune  */

    /* Un script peut se réécrire LUI-MÊME pendant qu'il s'exécute : le
     * calendrier d'Apple range ses données dans son propre script. Libérer
     * alors l'arbre et son texte tirerait le sol sous les pieds de
     * l'exécuteur — les nœuds ET les jetons y pointent.
     *
     * On compte donc les exécutions en cours, et l'on diffère. */
    int      arbre_usage;   /* profondeur d'exécution de cet arbre          */
    int      arbre_perime;  /* à jeter dès que l'usage retombe à zéro       */
    char   **textes_gardes; /* anciens scripts, encore lus par des jetons   */
    int      ntextes_gardes;

    Object  *owner;     /* propriétaire : pile pour fond/carte, carte ou fond pour les parts */
    Object  *bg;        /* pour une carte : son fond */

    Object **parts;     /* enfants : fonds+cartes pour la pile, boutons/champs sinon */
    int      nparts;
    int      capparts;

    int      visible;
    int      hilite;    /* bouton allumé (vidéo inverse) ; coché pour checkBox/radio */
    int marked;        /* carte marquee : « mark this card ». Toujours 0 ailleurs. */
    int      autohilite;/* le bouton s'allume automatiquement pendant le clic */
    int      textsize;  /* taille de police du nom (0 = défaut) */
    /* Interligne d'un champ, en pixels. 0 = déduit du corps, à la manière
     * d'HyperCard : quatre tiers de la taille de police.
     *
     * C'est une propriété du CHAMP ENTIER, et non des plages : HyperCard
     * espaçait toutes les lignes d'un champ également, quelles que soient les
     * tailles employées ligne à ligne. Les scripts d'époque s'appuient
     * dessus — « (mouseV - top of the target) div the textHeight » est la
     * façon canonique de trouver la ligne cliquée. Confondre textHeight et
     * textSize, comme on le faisait, rendait cette formule fausse d'un tiers
     * de ligne à chaque ligne. */
    int      textheight;
    int      showname;  /* le nom du bouton est-il affiché ? (1 = oui par défaut) */
    /* Bouton actif ? (1 = oui par défaut)
     *
     * Case « Enabled » de l'Info bouton de HyperCard 2. Un bouton désactivé ne
     * reçoit plus les messages de souris et son nom se dessine en gris : il
     * reste visible et à sa place, simplement inerte et visiblement inactif.
     * C'est le grisage des contrôles du Toolbox, que HyperCard a repris. */
    int      enabled;
    int      icon;      /* identifiant de ressource ICON (0 = aucune) */
    int      selectedline; /* ligne choisie d'un bouton popup (1..n, 0 = aucune) */
    /* FAMILLE : le groupement des boutons radio, 0 à 15 (0 = aucune).
     *
     * Deux boutons de la même couche et de la même famille s'excluent : en
     * allumer un éteint l'autre. C'est tout le mécanisme des boutons radio
     * d'HyperCard, et il tient dans hc_set_hilite — pas dans l'interface, qui
     * n'a rien à décider ici.
     *
     * Zéro n'est pas une famille mais son absence : un bouton de famille 0
     * n'exclut personne et personne ne l'exclut. C'est ce qui permet à la
     * valeur par défaut d'être « pas de groupement » sans cas particulier. */
    int      family;
    /* Largeur du titre d'un bouton popup, en points (0 = aucune réserve).
     *
     * La zone à gauche du menu où s'affiche le nom du bouton. Rangée ici
     * parce que c'est une propriété de l'objet que les scripts lisent et
     * écrivent ; son emploi au dessin appartient à l'interface. */
    int      titlewidth;
    /* UN PLAYER — un bouton de style « player », le lecteur vidéo de
     * LiveCode, la neuvième pièce (docs/mesures/quicktime.txt). Son fichier
     * est dans `contents` (« the filename »), et ces deux réglages valent
     * ZÉRO par défaut, comme tout le reste : barre de lecture MONTRÉE (« the
     * showController » de LiveCode, vrai par défaut), lecture UNE fois. */
    int      player_sans_barre;   /* 1 : showController à false */
    int      player_boucle;       /* 1 : looping à true          */
    /* UN SLIDER — un bouton de style « slider », la tirette (treizième
     * pièce, docs/projets/supercollider.md). Ses bornes sont dans `contents`,
     * une par ligne ; ici, sa position seulement. Rien tant qu'on n'y a pas
     * touché : il se tient alors à « start ». */
    double   slider_val;
    int      slider_pose;         /* 1 : slider_val a été posé   */

    /* L'EXTENSION DE HC : LES COULEURS ET LE POLYGONE D'UN BOUTON — et,
     * depuis le 12 octobre, le fond et le cadre d'un CHAMP (backcolor,
     * forecolor et leurs opacités ; voir couleur_objet, hc_core.c).
     *
     * La seule extension annoncée (voir CLAUDE.md), décidée le 2 octobre pour
     * les jeux. HyperCard n'avait rien de tel ; le vocabulaire est celui de
     * LiveCode et SuperCard — backColor, foreColor, hiliteColor, style
     * « polygon », points.
     *
     * ZÉRO VEUT DIRE « RIEN DE POSÉ », pour tous ces champs : un objet né d'un
     * calloc — neuf, importé d'HyperCard, relu d'une pile plus ancienne — se
     * dessine exactement comme avant. C'est la garantie de compatibilité, et
     * c'est pourquoi une couleur posée porte le bit HC_COUL_POSEE : le noir,
     * 0x000000, est une couleur, pas son absence.
     *
     * LES SOMMETS SONT RELATIFS au coin haut-gauche du bouton, et `pointsw`,
     * `pointsh` gardent la taille qu'avait le rectangle quand on les a posés.
     * Déplacer le bouton déplace donc sa forme, et l'agrandir l'étire, sans
     * qu'aucun sommet soit réécrit. hc_bouton_sommets rend les coordonnées de
     * carte. */
    int      backcolor;      /* l'intérieur                                  */
    int      forecolor;      /* le contour et le titre                       */
    int      hilitecolor;    /* l'intérieur quand le bouton est allumé       */
    /* L'OPACITÉ de chacune — demandée le 2 octobre pour des boutons
     * semi-transparents sur un fond tramé. Même règle : ZÉRO VEUT DIRE
     * OPAQUE, rien de posé ; posée, HC_ALPHA_POSE | 0..254. Un bouton
     * opaque, ancien ou importé, n'y a donc jamais rien. */
    int      backalpha, forealpha, hilitealpha;
    int     *points;         /* x0,y0, x1,y1… relatifs ; NULL si aucun       */
    int      npoints;        /* nombre de SOMMETS                            */
    int      pointsw, pointsh;

    /* propriétés de champ */
    int      locktext;       /* le champ est-il non modifiable ? */
    int      wide_margins;   /* marges larges */
    int      fixed_lh;       /* interligne fixe */
    int      show_lines;     /* lignes de guidage visibles */
    int      auto_tab;       /* tab passe au champ suivant */
    /* Exclu de « find ».
     *
     * Rangé parmi les propriétés de champ parce qu'il y est né, mais il vaut
     * pour TROIS sortes d'objets, comme dans HyperCard : un champ qu'on ne
     * fouille pas, une CARTE qu'on saute en entier, un FOND dont on saute
     * toutes les cartes. C'est ainsi qu'on garde une carte d'index ou un
     * mode d'emploi hors des résultats de recherche. */
    int      dont_search;

    /* Suppression interdite.
     *
     * Sur une CARTE, « delete this card » et l'article de menu la refusent.
     * Sur un FOND, c'est la disparition du fond qui est refusée — ce qui
     * revient à protéger sa DERNIÈRE carte, puisque rien d'autre ne supprime
     * un fond ici.
     *
     * HyperCard l'a aussi sur la pile ; nous non, faute de quoi que ce soit
     * qui supprime une pile dans le noyau. Mieux vaut ne pas offrir un
     * verrou qui ne ferme rien. */
    int      cant_delete;

    /* LA PILE VERROUILLÉE — « set the cantModify of this stack to true ».
     * Ne vaut que pour une pile. MESURÉ DANS HYPERCARD le 4 octobre : la
     * propriété se pose et se lit, et une pile verrouillée REFUSE EN SILENCE
     * qu'un script écrive dans un champ — pas de message, le script continue
     * (docs/mesures/long_id.txt). C'est ce verrou-là qui est posé, et lui
     * seul : ce que la pile verrouillée fait des autres changements — une
     * propriété posée, un bouton créé, la frappe de l'utilisateur — n'est
     * pas mesuré. */
    int      cant_modify;

    /* « set the cantAbort of this stack to true » : ⌘-point n'interrompt plus
     * les scripts de cette pile. Ne vaut que pour une pile. La démo « Run the
     * Script » de « HyperTalk Reference » la pose le temps de jouer son
     * exemple, et la retire après. Le comportement vient de la référence
     * d'Apple ; il n'est PAS mesuré dans HyperCard. */
    int      cant_abort;

    /* LA PEINTURE DE LA COUCHE EST-ELLE MONTRÉE ? « set the showPict of this
     * card to false » cache le dessin sans l'effacer, et c'est l'idiome du
     * bouton « Hide Card Picture » — « Readymade Buttons » en fait son sujet.
     *
     * DEUX DIFFÉRENCES AVEC cant_delete, SON JUMEAU DE DRAPEAU, et toutes deux
     * se paient si on les oublie :
     *
     *   la valeur par DÉFAUT est VRAIE — une couche montre sa peinture — donc
     *     tout objet neuf doit la poser à 1, et non compter sur le calloc ;
     *   le bit du FICHIER D'ORIGINE est INVERSÉ : la spec le nomme « not show
     *     pict », bit 13 du mot à 0x14. Le lire sans l'inverser cacherait la
     *     peinture de toutes les piles qui la montrent.
     *
     * Dans NOTRE format, c'est pour la même raison le mot « hidepict » qui
     * s'écrit, et seulement quand la peinture est cachée : une pile enregistrée
     * avant que cette propriété existe se relit en montrant son dessin. */
    int      show_pict;
    int      shared_text;    /* texte partagé entre cartes du même fond */
    /* Allumage partagé entre cartes du même fond ? (1 = oui par défaut)
     *
     * Case « Shared Hilite » de l'Info bouton. À faux, l'allumage réel est
     * stocké dans chaque carte (voir bghilites) et non dans ce champ : ne
     * jamais lire ni écrire o->hilite directement pour un bouton de fond,
     * passer par hc_hilite_of et hc_set_hilite. */
    int      shared_hilite;

    /* Carte marquée. « mark cards where <condition> » les désigne, « print
     * marked cards » ou « go next marked card » les parcourt : c'est ainsi
     * qu'on travaille sur un sous-ensemble d'une pile sans la modifier. */


    /* Alignement du texte : 0 gauche, 1 centré, 2 droite. HyperCard n'en
     * connaît pas d'autre — pas de justifié. */
    int      text_align;

    /* autoSelect : cliquer dans le champ sélectionne la LIGNE entière au lieu
     * de poser un curseur. C'est ainsi que se font les sommaires et les listes
     * de choix, sans une ligne de script — le sommaire de MacCam fait à la
     * main ce que cette propriété donne pour rien.
     *
     * Elle suppose le champ verrouillé : un champ où l'on peut taper n'a pas
     * de raison de sélectionner des lignes entières. HyperCard imposait la
     * même condition. */
    int      auto_select;
    int      multiple_lines;  /* autoSelect : plusieurs lignes à la fois */

    /* dontWrap : les lignes trop longues sont coupées au bord au lieu de
     * passer à la ligne. Utile pour les données en colonnes, où un retour
     * automatique décalerait tout. */
    int      dont_wrap;

    char    *textfont;       /* nom de police (NULL = défaut) */
    int      textstyle;      /* bits HC_BOLD… : style du champ entier, valeur
                              * de repli pour tout ce qu'aucune plage ne couvre */
    struct RunList runs;     /* champs : plages de style. Pour un champ de fond
                              * non partagé, c'est le repli ; le style réel de
                              * chaque carte est dans ses bgtexts (voir plus haut) */
    int      scroll;         /* décalage vertical d'un champ scrolling, en pixels */

    /* pour une CARTE : textes propres des champs de fond non partagés */
    struct BgText *bgtexts;
    int      nbgtexts, capbgtexts;

    /* pour une CARTE : l'allumage des boutons de fond non partagés. */
    struct BgHilite *bghilites;
    int      nbghilites, capbghilites;
    char    *contents;  /* contenu textuel (champs) ; pour un champ de fond
                         * non partagé, c'est la valeur par défaut : le texte
                         * réel est stocké dans chaque carte (voir bgtexts) */

    /* géométrie : rectangle en coordonnées carte (pixels).
       rect = (left, top, right, bottom) = (x, y, x+w, y+h). */
    int      x, y, w, h;
    char    *style;     /* boutons : rectangle, roundRect, checkBox… ; NULL = défaut */
    char    *paint;     /* cartes/fonds : bitmap peinture encodé base64 (opaque pour le noyau) */

    /* pour une PILE : ses icônes. Nul partout ailleurs. */
    struct StackIcon *icons;
    int      nicons, capicons;

    /* pour une PILE : ses modules, des XCMD et XFCN en WebAssembly
     * (hc_wasm.h). Nul partout ailleurs. Des POINTEURS, et non un tableau
     * de modules : un module en cours d'appel ne doit pas bouger quand un
     * autre s'ajoute. */
    struct HcModule **modules;
    int      nmodules, capmodules;

    /* pour une PILE : ses palettes, PLTE et PICT d'une pile d'Apple
     * (hc_palettes.h). Nul partout ailleurs. */
    struct HcPalette **palettes;
    int      npalettes;
};

/* ---- Construction ---- */
/* Relevé des retours de la v3 vers le reste du noyau : ce que l'exécuteur v3
 * ne sait pas faire sur l'arbre et sert autrement — par le recours, ou en
 * relisant du texte.
 *
 * Sert à décider ce qu'on peut retirer de hc_core.c : promener toutes les
 * piles, puis appeler hc_v3_bilan(). Ce qui n'y figure jamais est un candidat
 * à la coupe ; le reste porte encore.
 *
 * Il a servi deux fois pour de bon : zéro passage par l'exécuteur de LIGNES
 * sur 172 harnais, et ses 2 327 lignes ont pu partir ; puis, avec
 * HC_SANS_V1, le moteur d'EXPRESSIONS — term_value, call_function,
 * parse_expr —, retiré le 2 octobre (docs/mesures/sansv1.txt). */
void hc_v3_bilan(void);
/* La version de HC, telle que le noyau la connaît.
 *
 * L'application Cocoa porte la sienne dans MARKETING_VERSION, et c'est ELLE
 * qui fait foi pour le binaire livré : « the version » interroge d'abord
 * l'hôte. Cette constante est la réponse pour tout ce qui tourne sans hôte —
 * les harnais, notamment —, et le repère à mettre à jour avec le projet
 * Xcode quand la version change.
 *
 * CE PARAGRAPHE DÉCRIVAIT UNE INTENTION, PAS LA RÉALITÉ, et il faut le dire
 * ici parce que c'est le défaut de famille du projet. « the version
 * interroge d'abord l'hôte » était vrai du noyau — mais AUCUN .m ne
 * répondait à « version ». La porte était annoncée et jamais percée, si bien
 * que le #define gagnait toujours : il est resté à 0.6.6 pendant que
 * l'application annonçait 0.6.9.4, et un script qui teste « the version » se
 * trompait de trois versions. Relevé en cherchant "version" dans les deux
 * .m : zéro occurrence.
 *
 * cocoa_global_get répond maintenant depuis CFBundleShortVersionString, donc
 * depuis MARKETING_VERSION — une seule source de vérité. Ce qui suit n'est
 * plus qu'un repli, et le repli doit rester juste : docs/livraison.md le
 * rappelle à l'étape « la version ». */
#define HC_VERSION "1.1.4"

/* CE QUE « the version » RÉPOND, ET POURQUOI CE N'EST PAS LA NÔTRE.
 *
 * Mesuré, et pas supposé : la pile d'initiation d'Apple, « Découvrir
 * HyperCard », porte ceci dans le script de son fond —
 *
 *     on checkHCVersion
 *       if the version < 2.2 then
 *         answer … "requiert la version 2.2 d'HyperCard" … the version …
 *
 * — et importée dans HC elle s'ouvre, exécute ce gestionnaire, et refuse
 * poliment de tourner : « Vous utilisez la version 0.6.9.4 ». Le script fait
 * exactement son travail.
 *
 * ET CE N'EST PAS UN CAS ISOLÉ : la porte de version était une pratique
 * standard en 1993, jusque chez Apple. Toute pile d'archive qui en porte une
 * resterait fermée, définitivement, sans recours pour l'utilisatrice — et sans
 * qu'aucune pile de 1993 puisse apprendre l'existence de HC.
 *
 * Donc « the version » rend la dernière version d'HyperCard. La question que
 * pose un script n'est pas « quelle est ta version ? » mais « quelle version
 * d'HyperCard ai-je sous les pieds ? », et y répondre par notre numérotation
 * est le vrai contresens : aucun stack n'attend cette réponse. C'est ce que
 * fait toute couche de compatibilité.
 *
 * LA NÔTRE RESTE LISIBLE, sous « the hcVersion » : un script peut donc
 * s'adapter à HC en connaissance de cause, ce qui n'était pas possible en
 * confondant les deux. Décision de l'autrice, prise en voyant le refus. */
#define HC_VERSION_HYPERCARD "2.4.1"

void hc_v3_bilan_remise_a_zero(void);

/* Armer le relevé de fin de processus : si HC_V3_RELEVE nomme un fichier, les
 * deux tableaux y sont AJOUTÉS à la sortie, sans rien écrire sur la sortie
 * standard. C'est ce qui permet de mesurer le corpus entier sans toucher une
 * seule référence de test.
 *
 * Appelée au PREMIER COMPTAGE, jamais depuis un point d'entrée : 56 des 192
 * harnais n'appellent pas hc_set_host, et armer de là mesurait les deux tiers
 * du corpus en le présentant comme entier. Idempotente, et sans effet si
 * HC_V3_RELEVE n'est pas posé. */
void hc_v3_releve_arme(void);

Object *hc_new_stack(const char *name);
Object *hc_new_background(Object *stack, const char *name);
Object *hc_new_card(Object *stack, Object *bg, const char *name);
/* La même, posée juste après `apres` (New Card, New Background). */
Object *hc_new_card_after(Object *stack, Object *bg, const char *name, Object *apres);
/* New Card (fond_neuf = 0) et New Background (1) : la carte neuve après la
 * courante, ses messages dans l'ordre d'HyperCard. Rend la carte, ou NULL
 * si un gestionnaire l'a supprimée. */
Object *hc_nouvelle_carte(int fond_neuf);
Object *hc_new_button(Object *owner, const char *name);
/* 1 si l'objet est un PLAYER : un bouton de style « player » (le lecteur
 * vidéo, la neuvième pièce ; hct_arbre.h, HCT_OBJ_PLAYER). */
int     hc_est_player(const Object *o);

/* LE SLIDER : une tirette dans la carte, demandée par l'utilisatrice le 25
 * décembre. Ses réglages s'écrivent dans Contents, comme les articles d'un
 * popup — décidé par elle —, une ligne chacun, dans n'importe quel ordre :
 *
 *     start 20        à gauche, ou en bas (0 à défaut)
 *     end 2000        à droite, ou en haut (100 à défaut)
 *     step 10         facultatif : sans lui, un pas fin et rond
 *     scale octaves   facultatif : pour les fréquences, où l'oreille compte
 *                     en rapports ; il faut deux bornes au-dessus de zéro
 *
 * LA FORME DÉCIDE DU SENS, dit par elle : plus haut que large, il est debout.
 *
 * « the thumbPosition » le lit et le pose, et « scrollbarDrag valeur » lui
 * arrive pendant le geste : les mots de LiveCode. Le même calcul sert à
 * l'appli Mac et à HC-Web, pour que la tirette soit où le noyau la croit. */
int     hc_est_slider(const Object *o);     /* « slider » OU « rotator » */
/* LE ROTATOR : le bouton rond, « avec le même contents », demandé par elle le
 * même jour. C'est un slider dessiné en rond, de style « rotator » : mêmes
 * réglages, même thumbPosition, même scrollbarDrag — hc_est_slider répond oui
 * pour lui aussi. Il tourne sur 270 degrés, start en bas à gauche, end en bas
 * à droite. On ne le fait pas tourner en rond : on tire vers le HAUT ou la
 * DROITE pour monter, comme dans les logiciels de musique, sans saut à
 * l'appui, et Majuscule rend le geste cinq fois plus fin. */
int     hc_est_rotator(const Object *o);
/* Centre x, y ; rayon de l'anneau (son milieu) ; rayon du bouton ; angle du
 * repère, en degrés depuis le haut, dans le sens des aiguilles : -135 à 135. */
void    hc_rotator_dessin(const Object *o, double g[5]);
int     hc_slider_debout(const Object *o);
/* La rainure et la tirette, dans le repère du bouton : x, y, largeur,
 * hauteur. Le nom, s'il se montre, garde sa bande : en haut d'un slider
 * couché, en bas d'un slider debout. */
void    hc_slider_dessin(const Object *o, int rainure[4], int tirette[4]);
void    hc_slider_valeur(const Object *o, char *out, int outlen);
/* Poser une valeur : bornée, et calée sur le pas. Rend 1 si elle change. */
int     hc_slider_pose(Object *o, double v);
/* Le geste : l'appui (prise sur la tirette, ou saut sous la souris), puis
 * chaque déplacement. En points de carte. Envoie scrollbarDrag quand la
 * valeur change, et rend 1. */
int     hc_slider_geste(Object *o, int x, int y, int appui);
Object *hc_new_field(Object *owner, const char *name);
void    hc_set_script(Object *o, const char *script);

/* Jette l'arbre analysé d'un objet. hc_set_script et hc_free l'appellent déjà ;
 * à appeler soi-même si l'on modifie `script` par un autre chemin — l'arbre
 * décrirait sinon un texte qui n'existe plus. */
void    hc_arbre_oublie(Object *o);
void    hc_free(Object *stack);
int     hc_delete_part(Object *o);
/* Rend 1 si le noyau a modifié quelque chose de visible depuis le dernier
   appel, et remet le drapeau à zéro. */
int hc_take_visual_dirty(void);
/* Supprime une carte et la libère. Renvoie 0 sans rien faire si c'est la
 * DERNIÈRE carte de la pile : HyperCard refusait aussi, et une pile sans carte
 * n'a pas de sens.
 *
 * Si la carte supprimée était la carte courante, celle-ci passe à la suivante
 * — ou à la précédente s'il n'y en a pas. L'hôte doit donc relire
 * hc_current_card après l'appel, et lâcher AVANT tout ce qu'il retient de la
 * carte : objet sélectionné, champ en édition, sélection de texte. */
int     hc_delete_card(Object *card);

/* Nombre de cartes d'une pile. */
int     hc_card_count(Object *stack);
/* Cette pile n'a-t-elle VRAIMENT jamais servi ? Voir hc_core.c : c'est le
 * test qui autorise l'interface à remplacer la pile « Sans titre » du
 * démarrage, et il comptait les cartes là où il fallait chercher une trace. */
int     hc_stack_vierge(Object *stack);

/* ---- allumage d'un bouton ----
 * LE seul chemin d'accès. Pour un bouton de fond dont sharedHilite est faux,
 * l'allumage vit dans la carte et non dans le bouton : lire ou écrire
 * o->hilite en direct donnerait la même valeur sur toutes les cartes du fond,
 * ce qui est précisément ce que « non partagé » exclut.
 *
 * `card` est la carte où l'on regarde ; NULL prend la carte courante. */
/* Bascule « Shared Text » d'un champ de fond, en déménageant texte et plages
 * de style entre la carte et l'objet. Ne jamais écrire field->shared_text en
 * direct : le contenu deviendrait inaccessible. */
/* Rend 0 si la mémoire manque : rien n'a basculé, texte, styles et drapeau. */
int     hc_set_shared_text(Object *field, int shared);

int     hc_hilite_of(Object *btn, Object *card);

/* Vrai si l'allumage de ce bouton se range DANS LA CARTE et non sur le bouton :
 * un bouton de fond dont sharedHilite est faux. La vue en a besoin pour savoir
 * si la carte du clic lui est indispensable. */
int     hc_hilite_par_carte(Object *btn);

/* Le chemin du fichier d'une pile, ou NULL si elle n'a jamais été lue ni
 * enregistrée. hc_load et hc_save le posent ; personne d'autre n'a à le faire. */
const char *hc_stack_path(Object *stack);
void        hc_set_stack_path(Object *stack, const char *path);

/* La fin automatique d'un clic : case qui bascule, radio qui s'allume et
 * éteint ses voisins, bouton ordinaire qui s'éteint.
 *
 * `carte_cliquee` est la carte sur laquelle le CLIC a eu lieu, retenue avant
 * l'envoi de mouseUp — et non la carte courante après, qu'un « go next card »
 * dans le gestionnaire aurait déjà changée. Les deux objets sont vérifiés
 * vivants ici ; l'appelant n'a rien à tester. */
void    hc_fin_de_clic(Object *btn, Object *carte_cliquee);
void    hc_set_hilite(Object *btn, Object *card, int on);
/* Pose la famille d'un bouton radio (0 = aucune, 1 à 15). Rend 0 et ne touche
 * à rien hors de ces bornes — on n'écrête pas : ramener 20 à 15 rangerait le
 * bouton avec des frères qu'il n'a pas choisis. Éteint les frères de la
 * famille rejointe si le bouton est déjà allumé. C'est la SEULE porte, pour
 * le script comme pour le dialogue Infos bouton. */
int     hc_set_family(Object *btn, int famille);
/* Pose l'entrée par identifiant, pour le chargement, qui n'a pas l'objet. */
void    hc_set_hilite_raw(Object *card, int button_id, int on);

/* ---- L'extension : couleurs et polygone d'un bouton ----
 * Voir les champs backcolor… points dans Object. */

/* Une couleur posée : HC_COUL_POSEE | 0xRRGGBB. Zéro : aucune. */
#define HC_COUL_POSEE   0x1000000
#define HC_COUL_RVB(c)  ((c) & 0xFFFFFF)
/* Une opacité posée : HC_ALPHA_POSE | 0..254. Zéro : opaque (255). */
#define HC_ALPHA_POSE   0x100
#define HC_ALPHA(a)     (((a) & HC_ALPHA_POSE) ? ((a) & 0xFF) : 255)
/* Au plus tant de sommets : un polygone de mille côtés est déjà un cercle. */
#define HC_SOMMETS_MAX  1000

/* Le bouton est-il un polygone ? Son style dit « polygon ». */
int     hc_est_polygone(const Object *o);
/* Les sommets en coordonnées de CARTE, x0,y0,x1,y1… dans `xy` (2 × max
 * entiers), et leur nombre. Un polygone sans sommets rend les quatre coins de
 * son rectangle ; un bouton ovale, 32 points de son ellipse ; tout autre
 * bouton, son rectangle. C'est la forme que voient `within` et `intersect`. */
int     hc_bouton_sommets(const Object *o, int *xy, int max);
/* Le point (x, y) de la carte est-il dans la forme du bouton ? Le bord
 * compte comme dedans. */
int     hc_dans_forme(const Object *o, int x, int y);
/* Les formes de deux boutons se touchent-elles ? */
int     hc_formes_se_touchent(const Object *a, const Object *b);
/* Pose les sommets depuis du texte — « x,y » par ligne, coordonnées de
 * carte — et cale le rectangle sur eux. Vide efface. Rend 0 et ne touche à
 * rien si le texte n'est pas une liste de points, ou n'en a qu'un. */
int     hc_pose_sommets(Object *o, const char *texte);

/* L'ÉDITEUR DE POLYGONE (docs/mesures/polygone.txt). Coordonnées de CARTE.
 *
 * hc_polygone_par_defaut : un polygone sans sommets reçoit un triangle
 *     inscrit dans son rectangle. Rend 1 s'il l'a posé. À appeler partout où
 *     un bouton DEVIENT polygone : « set the style », le dialogue Infos.
 * hc_sommet_deplace : pose le sommet i en (x, y).
 * hc_sommet_insere  : un sommet neuf en (x, y), entre le sommet `apres` et
 *     le suivant ; rend son indice, -1 si refusé.
 * hc_sommet_ote     : ôte le sommet i — REFUSÉ (0) s'il n'en reste que
 *     HC_SOMMETS_MIN : un polygone ne descend jamais sous le triangle.
 * hc_sommet_proche  : l'indice du sommet à moins de `tol` points, -1 sinon.
 * hc_cote_proche    : l'indice du sommet de DÉPART du côté à moins de `tol`
 *     points, -1 sinon. */
#define HC_SOMMETS_MIN  3
int     hc_polygone_par_defaut(Object *o);
int     hc_sommet_deplace(Object *o, int i, int x, int y);
int     hc_sommet_insere(Object *o, int apres, int x, int y);
int     hc_sommet_ote(Object *o, int i);
int     hc_sommet_proche(const Object *o, int x, int y, int tol);
int     hc_cote_proche(const Object *o, int x, int y, int tol);

/* ---- Icônes de pile ----
 * `stack` doit être une pile ; tout rend NULL ou 0 sinon.
 *
 * hc_icon_add REMPLACE l'entrée si le numéro existe déjà, au lieu d'en ajouter
 * une seconde. Sans quoi un fichier contenant deux fois le même numéro ferait
 * grossir la table à chaque relecture, et hcicon_find n'aurait aucun moyen de
 * savoir laquelle des deux compte. Les octets d'une entrée neuve valent zéro :
 * c'est au dessinateur, pas au noyau, de la remplir.
 *
 * Les pointeurs rendus visent l'intérieur de la table et ne survivent donc pas
 * à un hc_icon_add ni à un hc_icon_remove — relire par numéro après coup. */
struct StackIcon *hc_icon_add(Object *stack, int id, const char *name);
struct StackIcon *hc_icon_get(Object *stack, int id);
struct StackIcon *hc_icon_at(Object *stack, int i);
int               hc_icon_count(Object *stack);
void              hc_icon_remove(Object *stack, int id);
/* ---- résolution d'un nom d'icône ----
 * « set the icon of me to "Close Box" » doit marcher aussi bien que par numéro.
 * Mais chercher un nom suppose de connaître les DEUX catalogues, celui de la
 * pile et celui compilé dans l'application — et ce dernier vit dans un fichier
 * Objective-C, que ce noyau en C99 ne peut pas inclure.
 *
 * D'où ce crochet : la couche Cocoa dépose sa fonction au démarrage, le noyau
 * l'appelle sans savoir ce qu'il y a derrière. Tant qu'elle n'est pas posée,
 * on se rabat sur atoi — les numéros marchent, les noms non. */
typedef int (*HCIconResolver)(const char *text);
void hc_set_icon_resolver(HCIconResolver fn);
int  hc_resolve_icon(const char *text);

/* Même mécanisme, pour savoir si un numéro est pris dans le catalogue
 * d'origine : transplanter les icônes d'une carte collée demande un numéro
 * libre, et « libre » doit l'être des deux côtés. Sans ce crochet, on ne
 * vérifie que la pile — au pire on masque une icône d'origine. */
typedef int (*HCIconTakenFn)(int id);
void hc_set_icon_builtin_check(HCIconTakenFn fn);

/* Il n'y a volontairement PAS de « hc_icon_next_id » ici. Choisir un numéro
 * libre suppose de connaître aussi le catalogue d'icônes compilé dans
 * l'application, dont les identifiants s'étalent de 128 à plus de 32000 ; le
 * noyau ne voit que la pile et se tromperait. Ce choix appartient à la couche
 * qui voit les deux tables — cf. hcicon_edit_free_id. */
/* Libère la table. À appeler depuis hc_free, sur la branche OBJ_STACK. */
void              hc_icons_free(Object *stack);

/* ---- Contexte d'exécution ---- */
void    hc_set_current_card(Object *card);
/* ---- Hôte : le noyau ne sait pas afficher, il délègue ----
 * Toute sortie du noyau (boîte de message, trace du dispatcher, erreurs)
 * passe par ces callbacks. La console les branche sur printf ; une interface
 * graphique les brancherait sur ses vues. Le noyau reste identique.
 *
 * kind identifie la nature de la ligne :
 *   HC_MSG    contenu de la boîte de message (« put » sans destination)
 *   HC_TRACE  bavardage du dispatcher
 *   HC_ERR    erreurs et avertissements (« !! », « ?? »)
 *   HC_INFO   retours d'action (« → x ← … », « ♪ beep »)
 * depth est la profondeur d'imbrication des messages (pour l'indentation). */
typedef enum { HC_MSG, HC_TRACE, HC_ERR, HC_INFO } HcLineKind;

typedef struct {
    void (*line)(HcLineKind kind, int depth, const char *text);
    void (*field_changed)(Object *field);   /* champ modifié : rafraîchir l'affichage */

    /* UNE ERREUR DE SCRIPT VIENT D'ARRÊTER UN GESTIONNAIRE.
     *
     * `line(HC_ERR, …)` sert à TRACER : elle part ligne par ligne, pendant
     * l'exécution, et une interface est libre de l'envoyer au journal. C'est
     * ce que faisait la nôtre — NSLog, et rien d'autre. Résultat : toutes les
     * erreurs de script étaient invisibles pour qui n'avait pas lancé
     * l'application depuis Xcode. Pas seulement les nôtres : la syntaxe,
     * l'objet introuvable, le verbe inconnu. Depuis toujours.
     *
     * Celle-ci sert à AVERTIR. Elle part UNE FOIS, à la fin du gestionnaire le
     * plus extérieur, avec toutes les lignes d'erreur accumulées. Une erreur
     * arrête le gestionnaire : il y a donc au plus un appel par clic, et une
     * interface peut ouvrir un dialogue sans craindre d'en ouvrir cent.
     *
     * `objet` est celui dont le script s'exécutait — de quoi proposer
     * « Script » et ouvrir l'éditeur sur le bon script, comme HyperCard. Il
     * peut être NULL.
     *
     * `ligne` EST LE RANG DE LA LIGNE FAUTIVE dans ce script, 1 pour la
     * première, 0 si le noyau ne l'a pas située. Sans elle, « Script »
     * ouvrait l'éditeur en haut d'un script qui peut en compter trois cents,
     * et l'on relisait tout pour retrouver ce que le noyau savait déjà —
     * signalé à l'usage : « le bouton script n'envoie pas sur la ligne
     * fautive ». Le message la porte depuis toujours, mais dans son TEXTE,
     * d'où personne ne peut la reprendre sans l'analyser.
     *
     * Facultatif : un hôte qui ne la pose pas garde exactement le
     * comportement d'avant. */
    void (*erreur)(const char *texte, Object *objet, int ligne);

    /* Mémoire épuisée : le noyau ne peut plus continuer et va s'arrêter.
     * DERNIÈRE CHANCE pour l'hôte de sauver ce qui est ouvert et de le dire à
     * l'utilisateur. Il ne faut rien allouer ici — c'est précisément ce qui
     * vient d'échouer. S'il revient, le noyau s'arrête. Facultatif. */
    void (*panic)(const char *quoi);

    /* Boîtes de dialogue. L'hôte renvoie un pointeur valide jusqu'au prochain
     * appel ; NULL vaut annulation.
     *   ask     : saisie de texte, deflt peut être vide
     *   answer  : choix parmi 1 à 3 boutons ; b2 et b3 peuvent être NULL,
     *             le dernier fourni est le bouton par défaut */
    const char *(*ask)(const char *prompt, const char *deflt);
    const char *(*answer)(const char *prompt, const char *b1,
                          const char *b2, const char *b3);

    /* ---- panneaux de fichier ----
     * Rendent le chemin choisi, ou NULL si l'utilisateur annule.
     *
     * Distincts d'ask et answer parce qu'ils ne demandent pas du texte mais un
     * emplacement. Ils servent aussi de recours à « open file » quand le nom
     * seul ne mène à rien — c'est ce que faisait HyperCard, dont les scripts
     * écrivent « open file "notes" » sans chemin.
     *
     * Sous le bac à sable de macOS, c'est la seule façon d'atteindre un
     * fichier hors des dossiers autorisés : le désigner vaut autorisation. */
    const char *(*answer_file)(const char *prompt);
    const char *(*ask_file)(const char *prompt, const char *deflt);

    /* Enregistre une COPIE de la pile sous un autre nom.
     *
     * C'est ce que veut dire « save stack "X" as "Y" » : dupliquer, et non
     * enregistrer les modifications en cours — HyperCard écrivait en continu,
     * et n'avait pas de commande d'enregistrement.
     *
     * Le noyau délègue parce qu'il ne connaît pas le format de fichier :
     * celui-ci vit dans hc_file.c, que le noyau n'inclut pas. Renvoyer 0
     * signale l'échec, que la commande traduit dans « the result ». */
    int (*save_stack)(Object *stack, const char *path);

    /* ---- plusieurs piles ouvertes ----
     * open_stack   « go to stack "X" » sur une pile qui n'est pas ouverte :
     *              l'hôte la trouve, la charge, l'enregistre par
     *              hc_register_stack et la rend. NULL s'il ne la trouve pas.
     *              Seul l'hôte sait où chercher un fichier et comment lui
     *              donner une fenêtre.
     * stack_changed  la pile courante vient de changer : à l'hôte d'amener sa
     *              fenêtre au premier plan et de redessiner. */
    Object *(*open_stack)(const char *nom);

    /* Charge une pile SANS lui donner de fenêtre.
     *
     * C'est ce que demande « start using stack "X" » : la pile entre dans la
     * chaîne de messages, ses gestionnaires deviennent appelables, mais elle
     * reste invisible. Une bibliothèque n'a pas à s'afficher — HyperCard ne la
     * montrait pas, et ouvrir une fenêtre pour chaque pile d'outils déclarée
     * encombrerait l'écran sans rien apporter.
     *
     * L'hôte doit l'enregistrer par hc_register_stack et la retenir pour
     * pouvoir la libérer plus tard : le noyau ne possède aucune pile. */
    Object *(*load_stack)(const char *nom);

    /* Imprime des cartes.
     *
     * `cartes` est un tableau de `n` cartes, dans l'ordre où elles doivent
     * sortir. Le noyau se contente de le composer — il ne sait rien du papier,
     * des marges ni du pilote d'imprimante.
     *
     * Une carte par page : HyperCard en disposait plusieurs sur une feuille,
     * mais ses piles faisaient toutes 512×342. Avec des tailles libres, une
     * grille demanderait de décider quoi faire d'une carte plus large que la
     * page — pour un gain qui ne vaut pas cette complication.
     *
     * LE DÉCOUPAGE EST UN ARGUMENT, ET NON UN SECOND CROCHET.
     *
     * « print card from 0,0 to 512,304 » n'imprime qu'une PARTIE de la carte :
     * trois fonds de « Stack Templates » l'écrivent, avec le commentaire de leur
     * auteur — « prints only the invoice part of the card, does not print the
     * buttons along the bottom ». `decoupe` vaut NULL pour une carte entière, ou
     * pointe quatre entiers en coordonnées carte : gauche, haut, droite, bas.
     *
     * Passé dans la signature plutôt que dans un second crochet facultatif, et
     * c'est délibéré : un hôte qui l'oublierait ne compilerait pas, là où un
     * crochet séparé aurait laissé l'ancien chemin imprimer la carte ENTIÈRE
     * sans un mot. Le site jumeau qu'on ne peut pas rater est celui que le
     * compilateur réclame. */
    void (*print_cards)(Object **cartes, int n, const int *decoupe);
    void    (*stack_changed)(Object *stack);

    /* Propriétés globales : tout ce que le noyau ne peut pas connaître seul
     * (souris, clavier, écran, horloge). L'hôte renvoie une chaîne valide
     * jusqu'au prochain appel, ou NULL si le nom lui est inconnu.
     * Noms attendus par les scripts d'origine :
     *   mouse      « up » / « down »
     *   mouseLoc   « x,y » en coordonnées carte
     *   optionKey, commandKey, shiftKey   « up » / « down »
     * Le nom arrive sans « the » et sans tenir compte de la casse. */
    const char *(*global_get)(const char *name);
    void        (*global_set)(const char *name, const char *value);

    void (*play_sound)(const char *name);   /* play "boing" */
    void (*stop_sound)(void);               /* play stop — le mot nu seulement */
    /* play "boing" tempo 120 "c4q e g" : le son, et ses notes déjà lues
     * (hc_notes.h). Le tableau n'appartient qu'à l'appel : à recopier. Sans
     * ce crochet, le noyau joue le son une fois, comme avant. */
    void (*play_notes)(const char *name, const HcNote *notes, int n);
    /* LA TABLE D'ONDE : « play wave x at 220 » (hc_core.c, v3_joue_onde).
     * `n` hauteurs, de -1 à 1, relues en boucle `hz` fois par seconde jusqu'à
     * « play stop ». Un second appel remplace la table SANS couper le son.
     * `attaque` : les secondes qu'une note NEUVE met à monter. `chute` : ce
     * qu'elle met à s'éteindre après « play stop » ; pendant ce temps, une
     * autre peut déjà commencer. Le tableau n'appartient qu'à l'appel. */
    void (*play_wave)(const float *table, int n, double hz,
                      double attaque, double chute);
    /* LE LECTEUR VIDÉO d'un player (un bouton de style « player ») : `op`
     * vaut "start", "stop", "currentTime" (lu, en secondes, dans out),
     * "duration" (lu), "setTime" (valeur dans `v`). Rend 1 si l'hôte a su,
     * 0 sinon. Sans ce crochet, un player reste une image fixe : start et
     * stop ne font rien, currentTime et duration valent 0. */
    int  (*player)(Object *o, const char *op, const char *v, char *out, int outlen);
    /* flash : la carte inversée (1), puis remise (0). Le noyau tient chaque
     * état quelques ticks ; sans ce crochet, rien ne clignote. */
    void (*flash_screen)(int inverse);
    /* beep : n bips, SANS ATTENDRE (mesuré dans HyperCard, v3_cmd_beep).
     * L'hôte les met en file derrière ceux qui restent à sonner, à
     * HC_BIP_ECART secondes au moins l'un de l'autre ; il n'en garde pas plus de
     * HC_BIPS_MAX, sans quoi une boucle sonnerait encore une heure après le
     * script. Cmd-. vide la file. Sans ce crochet, rien ne sonne. */
#define HC_BIP_ECART (1.0 / 3.0)
#define HC_BIPS_MAX  20
    void (*beep)(int n);

    /* ---- outils et gestes simulés ----
     * Le noyau ne connaît ni la palette ni la souris : il analyse la commande
     * et délègue. `mods` est une liste éventuelle de touches séparées par des
     * virgules — « shiftKey », « optionKey », « commandKey » — ou NULL.
     *
     * choose_tool  « choose line tool »  : nom d'outil en minuscules, tel
     *              qu'HyperCard l'écrit (browse, brush, line, spray…).
     * drag         « drag from 10,10 to 90,90 » : trace avec l'outil courant.
     * click_at     « click at 100,120 » : un clic complet, appui et relâchement.
     * type_text    « type "bonjour" » : frappe dans ce qui a le focus.
     * click_twice_at  « click twice at 100,120 » : un double-clic. Le mot
     *              est celui de LiveCode (« click [twice] at <point> »), une
     *              extension annoncée de HC, décidée par l'utilisatrice le
     *              24 novembre : sans lui, aucun script ne
     *              peut terminer un polygone, ni dans HC ni dans HyperCard
     *              (mesuré DANS HYPERCARD par l'utilisatrice le même jour).
     *              Facultatif : un hôte qui ne le donne pas reçoit deux
     *              click_at.
     *
     * Ensemble, choose et drag permettent à un script de DESSINER, ce qui
     * était une signature d'HyperCard : les piles s'y fabriquaient des
     * graphiques à la volée. */
    void (*choose_tool)(const char *name);
    void (*drag)(int x1, int y1, int x2, int y2, const char *mods);
    void (*click_at)(int x, int y, const char *mods);
    void (*type_text)(const char *text, const char *mods);
    void (*click_twice_at)(int x, int y, const char *mods);

    /* ---- effet de transition ----
     * Appelé juste AVANT un changement de carte, quand un « visual » a été
     * armé. L'hôte photographie l'écran de départ, laisse le noyau changer de
     * carte, puis anime le passage à l'arrivée.
     *
     * `effect` porte le nom d'HyperCard, éventuellement en plusieurs mots
     * (« barn door open », « iris close »). `speed` vaut « fast », « slow »,
     * « very fast », « very slow » ou la chaîne vide. `image` vaut « black »,
     * « white », « gray », « inverse », « card », ou la chaîne vide — c'est
     * VERS quoi on fond, un fondu au noir se faisant en deux temps :
     * « visual dissolve to black » puis « visual dissolve to card ».
     *
     * Appelé AUSSI juste avant « lockScreen false », quand le script écrit
     * « unlock screen with visual <effet> » : l'image de départ est alors
     * l'écran gelé, l'arrivée ce que le script a dessiné pendant le verrou.
     * L'hôte doit donc garder une image de l'écran au verrouillage. Ce
     * second appel ne touche pas à un « visual » armé pour le prochain go. */
    void (*visual_effect)(const char *effect, const char *speed, const char *image);

    /* Sélection de texte posée par « select … of field X ». L'hôte met la
     * surbrillance dans son éditeur de champ : sans lui, la sélection serait
     * vraie pour les scripts et invisible à l'écran. `field` NULL veut dire
     * « plus rien de sélectionné ». Les bornes sont en caractères, dans le
     * texte rendu par hc_field_text ; une longueur nulle est un point
     * d'insertion. */
    void (*selection_changed)(Object *field, int start, int len);

    /* Appelé à chaque tour de boucle « repeat ». C'est là qu'une interface
     * graphique redessine et rend la main : sans lui, une boucle d'animation
     * monopolise le fil principal et rien ne s'affiche avant la fin. */
    void (*idle)(void);
    void (*do_menu)(const char *item);

    /* Un article du menu Style — Plain, Bold… Group, un corps — demandé par
     * « doMenu ». Quand l'hôte tient le texte dans un éditeur de champ
     * ouvert, c'est à lui de l'appliquer : il rend 1. Sinon il rend 0, et le
     * noyau l'applique aux plages de la sélection qu'il connaît. NULL vaut 0. */
    int  (*style_menu)(const char *article);

    /* La barre de menus créée par script a changé : créée, supprimée,
     * remplie, activée. L'hôte relit tout par les accesseurs hc_menu_* et
     * reconstruit son reflet. Un seul rappel pour toutes les opérations : le
     * modèle est petit, et le reconstruire en entier évite d'inventer un
     * protocole de mises à jour fines que personne ne saurait tenir. */
    void (*menus_changed)(void);

    /* Un objet VA ÊTRE LIBÉRÉ. L'hôte oublie tout pointeur qu'il gardait
     * dessus : l'objet survolé, le sélectionné, le champ en cours d'édition,
     * la cible d'un panneau.
     *
     * NE JAMAIS DÉRÉFÉRENCER l'argument — il ne sert qu'à être comparé. Au
     * moment de l'appel l'objet est encore lisible, mais ses enfants seront
     * libérés juste après et s'y fier serait bâtir sur du sable.
     *
     * Sans ce rappel, un cache indexé par adresse n'a aucun moyen d'apprendre
     * que son objet est mort. « delete me » dans le gestionnaire d'un bouton
     * laissait l'interface avec un pointeur pendant, et le premier mouvement
     * de souris ensuite envoyait « mouseLeave » à un script libéré. */
    void (*object_gone)(Object *o);

    /* LE DÉBOGUEUR (la 1.1). Le noyau s'arrête AVANT une ligne — un point
     * d'arrêt, « debug checkpoint », un pas — et appelle ce rappel avec
     * l'objet, le nom du gestionnaire et le numéro de la ligne dans le
     * script. L'hôte la montre, attend le geste de l'utilisatrice, et rend
     * l'un des HC_DEBUG_… ci-dessous. Il peut faire tourner sa boucle
     * d'événements pendant ce temps : le script attend, suspendu.
     * NULL = pas de débogueur ; le noyau ne s'arrête jamais. */
    int (*debug_pause)(Object *o, const char *message, int ligne);

    /* LE MESSAGE WATCHER : chaque message envoyé, deux fois — à son départ
     * (pris = -1), puis à son retour (pris = 1 si un gestionnaire l'a pris,
     * 0 sinon ; un « pass » jusqu'au bout ne compte pas). `id` est le même
     * aux deux appels, et croît d'un message à l'autre ; `profondeur` est 0
     * pour un message de l'hôte (un clic, idle), 1 pour un message envoyé
     * par un gestionnaire, etc. Les fonctions de l'utilisateur passent aussi.
     * Le rappel ne doit RIEN exécuter : il regarde. NULL : rien. */
    void (*message_vu)(int id, const char *message, Object *cible,
                       int profondeur, int pris);

    /* TRACE : la ligne que le script va exécuter, montrée SANS s'arrêter —
     * après le geste HC_DEBUG_TRACE ou HC_DEBUG_TRACE_DEDANS. Le noyau attend
     * ensuite traceDelay ticks, en respirant. Appelé une dernière fois avec
     * un objet NUL quand le script est fini : l'hôte efface sa flèche.
     * NULL : la trace avance sans rien montrer, et sans attendre.
     *
     * L'hôte RÉPOND : HC_TRACE_SUIT pour continuer, HC_TRACE_PAUSE pour
     * s'arrêter SUR CETTE LIGNE comme à un point d'arrêt (le bouton Pause),
     * HC_TRACE_ABANDON pour arrêter le script (Abort). Au dernier appel,
     * l'objet nul, la réponse est ignorée. */
    int (*debug_trace)(Object *o, const char *message, int ligne);

    /* UN MENU LOCAL, POUR L'XFCN « PopUpMenu » (Andrew Gilmartin, Brown
     * University), que des piles d'époque appellent et dont le code 68000
     * ne peut pas tourner ici — voir v3_popupmenu dans hc_core.c.
     *
     * `articles` : un article par ligne. « - » est un trait de séparation ;
     * un article qui commence par « ( » est grisé, le « ( » ôté. `coche` :
     * le rang de l'article coché, 0 pour aucun. `haut`, `gauche` : le point
     * de l'ÉCRAN — compté depuis le coin haut-gauche de l'écran qui porte la
     * barre de menus — où placer l'article coché, ou le menu ; HC_PAS_DE_POINT
     * pour « là où est la souris ».
     *
     * Rend le rang de l'article choisi, 1 pour le premier, séparateurs
     * comptés ; 0 si l'on n'a rien choisi. Synchrone : le script attend. */
    int (*popup_menu)(const char *articles, int coche, int haut, int gauche);

    /* LES FENÊTRES NOMMÉES : « window "Navigator" ». Elles appartiennent à
     * l'hôte, pas à la pile ; le noyau lui pose toutes ses questions par ce
     * seul rappel. `quoi` dit laquelle :
     *
     *     "existe"    la fenêtre existe-t-elle ?
     *     "montre"    show window — "cache" : hide window
     *     "ferme"     close window ; `out` reçoit « palette <id> » si
     *                 c'était une palette, pour que le noyau envoie
     *                 closePalette
     *     "lit"       the <prop> of window — la valeur dans `out`
     *     "pose"      set the <prop> of window to <valeur>
     *     "palette"   palette <nom> [, <valeur> = le point] — ouvrir une
     *                 palette ; `out` reçoit l'identifiant de sa fenêtre
     *
     * Rend 1 si c'est fait, 0 si la fenêtre (ou la palette) n'existe pas,
     * -1 si la propriété est inconnue ou ne se pose pas. */
    int (*fenetre)(const char *nom, const char *quoi, const char *prop,
                   const char *valeur, char *out, int outlen);

    /* JOUER LE RACCOURCI ⌘+touche DE LA BARRE DE MENUS, comme si on l'avait
     * tapé. C'est l'action par défaut de « commandKeyDown "V" » écrit dans un
     * script, quand aucun gestionnaire ne prend le message — voir
     * v3_cmd_commandkeydown. `touche` est le texte passé au message, tel que
     * le script l'a écrit. Facultatif : sans lui, le noyau dit qu'il ne sait
     * pas jouer le raccourci. */
    void (*raccourci_menu)(const char *touche);

    /* LES FENÊTRES DES MODULES — « NewXWindow » d'un XCMD ou d'un XFCN
     * (hc_wasm.h). Le noyau les numérote — `id`, toujours positif — et en
     * tient le nom ; l'hôte les montre.
     *
     *   xw_ouvre    une fenêtre : son titre, son rectangle de CONTENU en
     *               coordonnées de l'écran — gauche, haut, droite, bas,
     *               comptés comme pour les palettes —, visible ou non, son
     *               style (le procID du Mac, que l'hôte peut ignorer),
     *               flottante au-dessus de la carte ou non. Rend 1, ou 0 si
     *               elle n'a pas pu s'ouvrir ;
     *   xw_ferme    la fermer, sans rien rappeler ;
     *   xw_image    l'image à montrer : `largeur` × `hauteur` octets, une
     *               ligne après l'autre, chacun un indice dans `palette` —
     *               256 couleurs de trois octets, rouge, vert, bleu —,
     *               chaque point agrandi en carré de `echelle` de côté,
     *               depuis le coin haut-gauche. Les tableaux n'appartiennent
     *               qu'à l'appel : à recopier. L'hôte la redessine à son
     *               rythme, pas forcément à chaque image reçue ;
     *   xw_fenetre  ses propriétés de fenêtre, avec les mots du rappel
     *               `fenetre` : "lit" et "pose" (rect, loc, visible, name,
     *               width, height…), "montre", "cache" ; et "copie" — son
     *               image, telle qu'on la voit, au presse-papiers. Mêmes
     *               réponses : 1, 0, -1.
     *
     * Sans ces rappels, NewXWindow échoue : aucune fenêtre n'existe. */
    int  (*xw_ouvre)(int id, const char *titre, const int rect[4],
                     int visible, int style, int flottante);
    void (*xw_ferme)(int id);
    void (*xw_image)(int id, const unsigned char *pixels, int largeur,
                     int hauteur, const unsigned char *palette, int echelle);
    int  (*xw_fenetre)(int id, const char *quoi, const char *prop,
                       const char *valeur, char *out, int outlen);

    /* LA PEINTURE D'UNE COUCHE — carte ou fond —, pour GetCardPicture d'un
     * module : dans `rect` (coordonnées carte : gauche, haut, droite, bas),
     * un octet par point, une ligne après l'autre, 1 où l'encre est sombre,
     * 0 ailleurs et hors de la carte. Rend 1, ou 0. */
    int  (*peinture)(Object *couche, const int rect[4], unsigned char *noir);

    /* LES BULLES D'AIDE de System 7, pour HMGetBalloons et HMShowBalloon
     * d'un module — l'XCMD Ballons de MAC•CAM, et celles qui la suivront :
     *
     *   bulles  l'article « Show Balloons » est-il coché ? 1 ou 0 ;
     *   bulle   montrer `texte` dans une bulle pointée sur la souris, tant
     *           qu'elle reste dans `rect` (coordonnées carte : gauche,
     *           haut, droite, bas). Rend 1, ou 0 si les bulles sont
     *           éteintes.
     *
     * Sans ces rappels, les bulles sont éteintes. */
    int  (*bulles)(void);
    int  (*bulle)(const char *texte, const int rect[4]);

    /* LE GLISSER D'UN CONTOUR GRIS, pour DragGrayRgn d'un module — l'XFCN
     * FullDrag. Tant que le bouton de la souris est enfoncé, le contour des
     * `n` rectangles (quatre entiers chacun : gauche, haut, droite, bas)
     * suit la souris depuis `depart` (h, v), la souris tenue dans `limite`,
     * le contour effacé hors de `marge` ; `axe` : 0 libre, 1 horizontal, 2
     * vertical. Tout en coordonnées carte. Le déplacement final dans *dh et
     * *dv ; rend 1, ou 0 si l'on a lâché hors de `marge`. Le bouton déjà
     * relâché : 1, et un déplacement nul. */
    int  (*contour)(const int *rects, int n, const int depart[2],
                    const int limite[4], const int marge[4], int axe,
                    int *dh, int *dv);

    /* « edit script of cd btn 1 » : ouvrir l'éditeur de script de cet
     * objet, comme le menu Objects ou ⌘⌥-clic. MESURÉ DANS HYPERCARD
     * (Basilisk II) par l'utilisatrice le 29 novembre : la commande y ouvre
     * l'éditeur. Sans ce crochet, le noyau le dit et ne fait rien. */
    void (*edite_script)(Object *o);

    /* « speak "hello" » : dire ce texte à voix haute, sans attendre la fin.
     * `voix` est un nom de voix (« with voice "zarvox" »), `genre` « female »
     * ou « male » (« with female voice ») ; NULL tous deux : la voix du
     * système. MESURÉ DANS HYPERCARD (Basilisk II) par l'utilisatrice le 29
     * novembre : les trois formes y parlent. Sans ce crochet, le noyau le
     * dit et ne fait rien. */
    void (*parle)(const char *texte, const char *voix, const char *genre);

    /* LES PALETTES DES PILES (hc_palettes.h) : « palette "X" ». Le noyau en
     * tient l'état ; l'hôte montre une fenêtre flottante, sans rien décider.
     *
     *   pal_montre     créer la fenêtre `id`, ou la remettre à jour : son nom,
     *                  avec titre ou non, le coin de son CONTENU en
     *                  coordonnées de l'écran, la taille de l'image, visible
     *                  ou cachée. L'image se demande à hc_palette_image ;
     *   pal_redessine  l'image a changé ;
     *   pal_ferme      la fermer, sans rien rappeler.
     *
     * En retour, l'hôte appelle hc_palette_sous, hc_palette_clic,
     * hc_palette_bouge et hc_palette_case. Sans pal_montre, « palette » dit
     * qu'elle n'existe pas. */
    void (*pal_montre)(int id, const char *nom, int titre, int x, int y,
                       int l, int h, int visible);
    void (*pal_redessine)(int id);
    void (*pal_ferme)(int id);
} HcHost;

#define HC_PAS_DE_POINT (-32768)

/* Une palette vient d'être fermée PAR L'UTILISATRICE — la case de fermeture
 * de sa fenêtre. Le noyau envoie closePalette <nom>, <id> à la carte
 * courante, comme HyperCard ; « close window » l'envoie de lui-même. */
void hc_palette_fermee(const char *nom, int id);

/* La fenêtre d'un module vient d'être fermée PAR L'UTILISATRICE — sa case.
 * Le module en reçoit xCloseEvt, puis le noyau la fait fermer par xw_ferme :
 * l'hôte ne la ferme pas lui-même. */
void hc_xw_fermee(int id);

/* Installe l'hôte. Passer NULL rétablit l'hôte console par défaut. */
void        hc_set_host(const HcHost *h);
const HcHost *hc_host(void);          /* celui qui est posé, jamais NULL */

/* Épuisement mémoire : prévient l'hôte (dernière chance de sauver, cf. panic)
 * puis s'arrête. Ne revient jamais. */
/* Ne revient JAMAIS : elle finit par exit(1). Le dire au compilateur ôte à
 * l'analyseur statique de fausses alertes — « déréférence de NULL » juste
 * après un malloc raté qu'elle a déjà traité. */
#if defined(__GNUC__) || defined(__clang__)
__attribute__((noreturn))
#endif
void        hc_memoire_epuisee(const char *quoi);

Object *hc_current_card(void);

/* 1 si un gestionnaire est en cours d'exécution. L'hôte s'en sert pour ne pas
 * envoyer « idle » au milieu d'un script. */
int     hc_is_running(void);

/* Cmd-. : arrête TOUT ce qui tourne — le gestionnaire en cours et tous ceux
 * qui l'ont appelé —, sans dialogue d'erreur. L'hôte l'appelle quand il voit
 * passer la touche, ce qui ne peut arriver que pendant son rappel `idle` :
 * le noyau lui rend la main à chaque tour de boucle (au plus soixante fois
 * par seconde) et pendant un « wait ». Hors script, sans effet.
 * hc_interrompu() dit si un arrêt est en cours. */
void    hc_interrompre(void);
int     hc_interrompu(void);

/* ---- Le débogueur (la 1.1) ----
 * Les gestes que rend debug_pause : continuer jusqu'au prochain point
 * d'arrêt, avancer d'une ligne dans le même gestionnaire (« Step »), d'une
 * ligne où qu'elle soit (« Step Into »), ou abandonner le script.
 *
 * Les points d'arrêt sont posés par l'éditeur de script, sur un objet et un
 * numéro de ligne de son script ; ils vivent le temps de la session et
 * meurent avec leur objet. hc_debug_points rend leur nombre pour cet objet,
 * et en écrit au plus `max` dans `lignes` (qui peut être NULL). */
enum { HC_DEBUG_CONTINUE = 0, HC_DEBUG_PAS, HC_DEBUG_PAS_DEDANS, HC_DEBUG_ABANDON,
       /* Trace et Trace Into : avancer seul, ligne à ligne, en montrant
        * chaque ligne par debug_trace (HcHost), traceDelay ticks entre deux. */
       HC_DEBUG_TRACE, HC_DEBUG_TRACE_DEDANS };
enum { HC_TRACE_SUIT = 0, HC_TRACE_PAUSE, HC_TRACE_ABANDON };
void    hc_debug_point_pose(Object *o, int ligne, int pose);
int     hc_debug_point(Object *o, int ligne);
int     hc_debug_points(Object *o, int *lignes, int max);
/* Les variables visibles à l'arrêt, pour le Variable Watcher : les locales du
 * gestionnaire en cours (globale = 0), puis toutes les globales (1). */
void    hc_debug_variables(void (*cb)(void *u, const char *nom, const char *val,
                                      int globale), void *u);
/* Écrire une variable pendant la pause (le Variable Watcher modifiable) :
 * une locale existante du gestionnaire arrêté (globale = 0), ou une globale
 * existante (1). Rend 1 si c'est écrit, 0 sinon. */
int     hc_debug_variable_pose(const char *nom, int globale, const char *valeur);
/* traceDelay, en ticks, pour la case « Trace Delay » du débogueur : lu, et
 * posé (borné à 0..32767) sans passer par un script. */
int     hc_trace_delai(void);
void    hc_trace_delai_pose(int ticks);
/* La graine du hasard, posée par l'hôte au lancement — comme « set the
 * randomSeed to n », sans script. Négative, elle vaut 0. */
void    hc_graine_hasard(int graine);
/* Les mêmes, FIGÉES au moment de la dernière erreur d'exécution, pour le
 * bouton « Debug » du dialogue d'erreur, qui paraît quand le script est fini.
 * Rend le nom du gestionnaire arrêté ("" hors gestionnaire). */
const char *hc_debug_erreur_variables(void (*cb)(void *u, const char *nom,
                                                 const char *val, int globale),
                                      void *u);

/* ---- Registre des piles ouvertes ----
 * Le noyau ne possède aucune pile : hc_load en rend une, hc_free la libère.
 * Mais pour que « stack "X" » et « go to stack "X" » désignent autre chose
 * que la pile courante, il doit savoir lesquelles sont ouvertes.
 *
 * L'hôte enregistre une pile après l'avoir chargée, et la RETIRE avant de la
 * libérer — sans quoi le registre garderait un pointeur mort. */
void    hc_register_stack(Object *stack);
void    hc_unregister_stack(Object *stack);
int     hc_stack_count(void);
Object *hc_stack_at(int i);

/* Ce calque — carte ou fond — appartient-il encore à une pile ouverte ?
 *
 * À interroger avant de se servir d'un pointeur conservé hors du noyau : un
 * cache indexé par adresse ne sait pas que son objet est mort. Ne déréférence
 * jamais l'argument, il ne fait que le comparer aux objets vivants. */
/* ---- Historique de navigation ----
 * Les cartes visitées, alimentées à l'envoi d'openCard. Rang 0 = la plus
 * récente. C'est ce que lisent « the recent cards », « go back », et les
 * articles Back et Recent du menu Go. */
int      hc_recent_count(void);
Object  *hc_recent_at(int i);
/* Les mêmes SANS DOUBLON, la plus récente d'abord : remplit out (au plus max
 * entrées) et rend le nombre écrit. C'est ce que montrent le menu Recent et
 * « the recent cards » ; l'historique brut, lui, garde ses répétitions, dont
 * « go back » a besoin pour retracer les pas. Les cartes visitées sous
 * « lock recent » n'y sont pas ; elles restent dans l'historique brut. */
int      hc_recent_distinct(Object **out, int max);
/* Revenir à la carte précédente. 0 s'il n'y a nulle part où revenir. */
int      hc_go_back(void);
/* Aller à la i-ème carte de la liste SANS DOUBLON (0 = la plus récente),
 * celle que montre l'article Recent du menu Go. 0 si ce rang n'existe pas. */
int      hc_go_recent(int i);
/* Aller à une carte désignée. 0 si ce n'est pas une carte, ou si elle a
 * disparu depuis que l'appelant en a pris l'adresse — à préférer à un rang
 * pour tout ce qui garde une cible entre deux tours de boucle d'événements. */
int      hc_go_card(Object *card);

int     hc_layer_is_live(Object *layer);

/* Le même test, à toute profondeur : boutons et champs compris. À employer
 * pour une VARIABLE LOCALE tenue de part et d'autre d'un hc_send — un
 * gestionnaire peut s'être supprimé lui-même. Les pointeurs que l'hôte
 * conserve durablement, eux, sont mieux servis par le rappel object_gone,
 * qui les remet à NULL sans qu'on ait à y penser. */
int     hc_object_is_live(Object *o);

/* ---- Coeur : envoi d'un message ---- */
/* Renvoie 1 si un gestionnaire a traité le message, 0 sinon. */
int     hc_send(Object *target, const char *message);

/* Choisir un article de menu. Envoie « doMenu <article> » à la carte courante
 * et n'exécute l'article que si personne ne l'intercepte — voir hc_core.c.
 * C'est par ici que doit passer TOUT déclenchement de menu, script ou clic. */
void    hc_do_menu(const char *item);

/* startUp, quit, suspend, resume : les messages du cycle de vie de
 * l'application. Envoyés à la carte courante, d'où ils remontent la
 * hiérarchie jusqu'à la pile. Voir la note à leur définition. */
void    hc_env_message(const char *message);

/* La moitié « message » de hc_do_menu : propose l'article à la pile et rend 1
 * si un gestionnaire l'a pris. Pour l'interface, dont les actions natives
 * savent déjà agir et n'ont qu'à demander d'abord. */
/* Envoie un message avec UN argument, et rend 1 si un gestionnaire l'a pris.
 * Les messages du clavier en ont tous un : « arrowKey left », « keyDown a »,
 * « functionKey 3 ». Passer NULL pour un message sans argument. */
int     hc_send_arg(Object *target, const char *message, const char *arg);

/* ---- les menus de la barre, créés par script ----
 *
 * Le modèle vit dans le noyau ; l'hôte n'en construit que le reflet. Il le
 * relit ici après chaque menus_changed. Les indices sont à base 0, alors que
 * HyperTalk compte à partir de 1 : « menuItem 4 » est l'indice 3. */
int         hc_menu_nombre(void);
const char *hc_menu_nom(int i);
int         hc_menu_est_actif(int i);
int         hc_menu_nb_articles(int i);
const char *hc_menu_article(int i, int j);
int         hc_menu_article_actif(int i, int j);
int         hc_menu_article_coche(int i, int j);
int         hc_menu_article_touche(int i, int j);   /* cmdChar, 0 si aucun */

/* L'utilisateur a choisi l'article j du menu i. Envoie le message de
 * l'article s'il en a un, sinon « doMenu <article> ». Un séparateur ne
 * déclenche rien. */
void        hc_menu_choisi(int i, int j);

int     hc_menu_trappe(const char *item);

/* Exécute une seule ligne de script dans le contexte de la carte courante
   (l'équivalent de la boîte de message d'HyperCard). */
void    hc_do(const char *line);

/* Une ligne envoyée par un MODULE (son SendCardMessage, hc_wasm.c) : jouée
 * comme dans la boîte de message, mais au milieu d'un script en cours, dont
 * elle garde l'état — la profondeur, me, la cible, les sorties de boucle —
 * pour le lui rendre intact. */
void    hc_ligne_de_module(const char *line);

/* Les autres rappels d'un module, dans le même état que la ligne. Les
 * chaînes rendues sont allouées : à libérer par l'appelant.
 *
 *   hc_module_evalue      EvalExpr ; NULL si l'expression ne se lit pas,
 *                         ou échoue ;
 *   hc_module_globale     GetGlobal ; vide si la globale n'existe pas ;
 *   hc_module_pose_globale SetGlobal, qui la crée au besoin ;
 *   hc_module_champ       GetFieldByName, ByNum, ByID : un champ de la
 *                         carte courante (carte != 0) ou de son fond,
 *                         par son nom si `nom` n'est pas NULL, sinon par
 *                         son numéro, ou son id si `par_id` ; NULL s'il
 *                         n'y en a pas ;
 *   hc_module_pose_champ  SetFieldBy… ; 0 s'il n'y a pas de tel champ. */
char   *hc_module_evalue(const char *expr);
char   *hc_module_globale(const char *nom);
void    hc_module_pose_globale(const char *nom, const char *valeur);
char   *hc_module_champ(int carte, const char *nom, int n, int par_id);
int     hc_module_pose_champ(int carte, const char *nom, int n, int par_id,
                             const char *valeur);

/* Pendant qu'un module calcule dans son fil, le fil de HC respire : l'hôte
 * redessine et lit ses événements, comme pendant un « wait ». Rend 1 si
 * l'arrêt est demandé (Cmd-.), et le module doit s'arrêter. */
int     hc_respire_module(void);

/* Les rappels de fenêtre d'un module, servis sur le fil de HC :
 *
 *   hc_module_bouton    Button : 1 si le bouton de la souris est enfoncé —
 *                       ou si l'arrêt est demandé (Cmd-.) ;
 *   hc_module_peinture  GetCardPicture : la peinture de la carte courante,
 *                       ou de son fond quand on l'édite (le rappel
 *                       `peinture` de l'hôte) ; 0 sans carte ni hôte ;
 *   hc_module_bulles    HMGetBalloons, hc_module_bulle HMShowBalloon : les
 *                       rappels `bulles` et `bulle` de l'hôte ; 0 sans lui ;
 *   hc_module_contour   DragGrayRgn : le rappel `contour` de l'hôte, rendu
 *                       comme le Toolbox (le vertical en haut, l'horizontal
 *                       en bas, 0x80008000 hors de la marge) ; 0 sans lui ;
 *   hc_xw_…             les rappels xw_ de l'hôte, ou rien sans lui. */
int     hc_module_bouton(void);
int     hc_module_peinture(const int rect[4], unsigned char *noir);
int     hc_module_bulles(void);
int     hc_module_bulle(const char *texte, const int rect[4]);
int     hc_module_contour(const int *rects, int n, const int depart[2],
                          const int limite[4], const int marge[4], int axe);
int     hc_xw_ouvre(int id, const char *titre, const int rect[4],
                    int visible, int style, int flottante);
void    hc_xw_ferme(int id);
void    hc_xw_image(int id, const unsigned char *pixels, int largeur,
                    int hauteur, const unsigned char *palette, int echelle);
int     hc_xw_hote(int id, const char *quoi, const char *prop,
                   const char *valeur, char *out, int outlen);

/* ---- Utilitaires ---- */
const char *hc_typename(ObjType t);
void        hc_describe(Object *o, char *buf, int buflen);

/* ---- les trois formes du nom d'un objet ----
 *
 *   HC_NOM_COURT   Bouton
 *   HC_NOM_ABREGE  button "Bouton"
 *   HC_NOM_LONG    card button "Bouton" of card id 101 of stack "Pile"
 *
 * La forme LONGUE est faite pour être RE-RÉSOLUE : « the long name of me »
 * passé à une fonction, puis employé comme référence depuis une autre carte,
 * retrouve le même objet. Elle porte donc la couche — « card button » et
 * « bkgnd button » ne désignent pas le même objet — et la portée jusqu'à la
 * pile. Une part de fond s'ancre sur son FOND, dont elle ne dépend pas d'une
 * carte à l'autre. */
#define HC_NOM_COURT  0
#define HC_NOM_ABREGE 1
#define HC_NOM_LONG   2
void        hc_nom_de(Object *o, int forme, char *out, int outlen);

/* Résout une référence d'objet (« button "toto" », « the field "notes" »,
   « this card »…) dans le contexte de la carte courante. NULL si introuvable. */
Object     *hc_resolve(const char *ref);

/* Script brut d'un objet (peut être NULL). */
const char *hc_script_of(Object *o);

/* ---- La boîte de messages ----
 *
 * Le noyau en garde le contenu : « put X » et « put X into msg » l'écrivent,
 * « put msg » le relit. Avant, rien ne le retenait et la lecture donnait
 * « objet introuvable ».
 *
 * L'hôte s'en sert aux deux bouts. hc_message_lu() donne ce qu'il doit
 * AFFICHER dans la fenêtre — il le reçoit déjà par HC_MSG, mais il en a
 * besoin aussi à l'ouverture de la fenêtre, quand aucun message n'est passé
 * depuis. hc_message_ecrit() sert à l'inverse : quand l'utilisateur TAPE
 * dans la boîte, le noyau doit le savoir, sans quoi le script relirait ce
 * qu'il a écrit lui-même et non ce qu'on voit à l'écran.
 *
 * hc_message_lu ne rend jamais NULL. */
const char *hc_message_lu(void);
void        hc_message_ecrit(const char *s);

/* Pose le contenu textuel d'un champ (pour l'édition interactive). */
/* Rend 0 si la mémoire manque : le champ est alors INTACT, texte et styles. */
int         hc_set_field_text(Object *field, const char *text);
/* Texte effectif d'un champ : propre à la carte courante s'il s'agit d'un
 * champ de fond non partagé. Ne renvoie jamais NULL. */
const char *hc_field_text(Object *field);
/* ---- Plages de style : lecture par l'hôte, pour le rendu ----
 * L'hôte parcourt les plages du champ pour construire son texte attribué.
 * Les intervalles sont en caractères, dans le texte rendu par hc_field_text.
 * Ce qu'aucune plage ne couvre prend le style du champ (Object.textstyle). */
int         hc_run_count(Object *field);
int         hc_run_at(Object *field, int i, int *start, int *len, int *style);
/* Comme hc_run_at, mais rend aussi la police et le corps de la plage. Les
 * sentinelles sont déjà résolues : `font` et `size` valent ceux du champ quand
 * la plage ne dit rien, et ne sont donc jamais NULL ni nuls sans raison.
 * `font` pointe dans le modèle : valable jusqu'à la prochaine modification. */
int         hc_run_attrs(Object *field, int i, int *start, int *len,
                         int *style, int *size, const char **font);
/* Comme hc_run_attrs, plus la couleur. HC_COLOR_INHERIT y signifie « pas de
 * couleur propre » : l'hôte emploie alors la sienne, noire d'ordinaire. */
int         hc_run_attrs_color(Object *field, int i, int *start, int *len,
                               int *style, int *size, const char **font,
                               int *color);

/* ---- Plages de style : écriture en bloc, pour l'éditeur ----
 * Pendant la saisie c'est la vue qui détient le style ; à la fermeture elle
 * reconstruit les plages du noyau. On efface, puis on ajoute dans l'ordre.
 * hc_run_add tolère le désordre et les recouvrements : la liste est
 * normalisée ensuite. */
void        hc_runs_clear(Object *field);
int         hc_run_add(Object *field, int start, int len, int style);
/* Variante complète. `font` NULL ou vide et `size` nul valent « comme le
 * champ » : c'est ce que la vue doit passer quand la plage ne se distingue
 * pas du champ sur cet attribut, pour ne pas figer une valeur héritée. */
int         hc_run_add_full(Object *field, int start, int len,
                            int style, int size, const char *font);
/* Variante avec la couleur, en 0xRRGGBB. HC_COLOR_INHERIT laisse la plage
 * muette sur cet attribut, comme font NULL et 0 pour la police et le corps. */
int         hc_run_add_color(Object *field, int start, int len,
                             int style, int size, const char *font, int color);

/* Interligne effectif d'un champ, en pixels : textheight s'il est posé, sinon
 * quatre tiers du corps. Utilisé par le noyau pour « the textHeight » et par
 * l'hôte pour dessiner — une seule définition, sans quoi les scripts
 * calculeraient sur un interligne différent de celui qu'ils voient. */
int         hc_text_height(Object *o);

/* Plage surlignée par le dernier « find » dans ce champ. 1 si trouvé.
 *
 * `start` et `len` sont EN OCTETS, comme partout dans le noyau — c'est
 * « hit - tx » dans le texte UTF-8 du champ. Un hôte qui indexe en caractères
 * ou en UTF-16 doit convertir : passer ces valeurs telles quelles décale le
 * surlignage d'autant que le texte contient de caractères multi-octets avant
 * le motif. Ce n'était pas écrit, et le dessin l'a payé. */
int         hc_found_range(Object *field, int *start, int *len);

/* Retirer l'encadré du texte trouvé — HyperCard l'enlève au premier clic.
 * Les FONCTIONS ne sont pas touchées : « the foundChunk » et « the foundText »
 * restent valides jusqu'à la recherche suivante, ce qui permet de cliquer
 * entre un « find » et le « select the foundChunk » qui le suit.
 * Rend 1 si quelque chose était montré, pour que l'hôte ne redessine que
 * lorsqu'il y a de quoi. */
int         hc_found_cache(void);

/* ---- Sélection de texte ----
 * Posée par le verbe « select » et lue par « the selection ». L'hôte l'appelle
 * aussi quand l'utilisateur sélectionne à la souris, pour que les scripts
 * voient la même chose que l'écran.
 *
 * Bornes en caractères dans le texte rendu par hc_field_text, demi-ouvertes :
 * [start, start+len). Une longueur nulle est un point d'insertion.
 * Passer NULL comme champ efface la sélection.
 *
 * hc_set_selection prévient l'hôte par selection_changed ; l'hôte doit donc se
 * garder de la rappeler en réaction, sous peine de boucle. */
void        hc_set_selection(Object *field, int start, int len);
int         hc_get_selection(Object **field, int *start, int *len);

/* Calque de peinture (bitmap base64) d'une carte ou d'un fond.
   Le noyau ne l'interprète pas : il le stocke et le restitue tel quel.
   hc_set_paint rend 0 si la copie n'a pas tenu en mémoire : l'objet garde
   alors son ANCIEN dessin, intact. */
const char *hc_paint_of(Object *o);
int         hc_set_paint(Object *o, const char *base64);

/* Libère les variables globales (à appeler avant de quitter). */
void        hc_shutdown(void);
void        hc_set_id(Object *o, int id);

/* ---- Numérotation d'une part ----
 * HyperCard distingue deux compteurs, et les confondre fait écrire des
 * scripts qui ne désignent pas l'objet qu'on croit :
 *
 *   hc_object_number  rang parmi les objets DE MÊME TYPE chez le propriétaire.
 *                     C'est le N de « field N » et « button N ».
 *   hc_part_number    rang parmi TOUTES les parts, boutons et champs mêlés.
 *                     C'est le N de « part N », et l'ordre de tabulation.
 *
 * Un champ posé après cinq boutons a donc le numéro de champ 1 et le numéro
 * de part 6. Les deux renvoient 0 si l'objet n'est pas une part.
 *
 * Attention : la numérotation est PROPRE AU PROPRIÉTAIRE. Un champ de fond
 * numéro 1 se désigne « bg field 1 », et « card field 1 » est un autre objet.
 * hc_owner_is_bg dit de quel côté on se trouve. */
int         hc_object_number(Object *o);
int         hc_part_number(Object *o);
int         hc_owner_is_bg(Object *o);

/* Déplacer une part au rang voulu chez son propriétaire — c'est-à-dire
 * changer l'ORDRE DE SUPERPOSITION, la part de rang 1 étant dessous. Le rang
 * est écrêté à [1, nombre de parts] : hors bornes, il n'a qu'une lecture
 * possible, et « set the partNumber to 999 » pour passer au-dessus de tout
 * est l'idiome courant. Rend 0 si l'objet n'est pas une part. */
int         hc_set_part_number(Object *o, int rang);

/* ---- lire un entier venu d'un SCRIPT ou d'un FICHIER ----
 *
 * atoi ne dit jamais non. Il rend 0 sur du texte, s'arrête au premier
 * caractère qu'il ne comprend pas, et déborde en silence sur ce qui dépasse
 * un int — comportement INDÉFINI, pas seulement une valeur fausse.
 *
 * Trois conséquences mesurées :
 *
 *   set the width of … to 1e2     donnait 1, alors que « put 1e3 + 0 » vaut
 *                                 1000. Le même texte, deux réponses, selon
 *                                 le chemin qui l'a lu.
 *   id 2147483647 dans un .stack  faisait passer le compteur d'identifiants à
 *                                 -2147483648, et la carte suivante recevait
 *                                 un id négatif.
 *   rect -2147483648,0,2147483647 donnait une largeur de -1, par débordement
 *                                 de la soustraction.
 *
 * hc_entier lit comme le reste du langage — notation scientifique comprise —
 * et BORNE. Hors bornes ou illisible, il rend `defaut` : l'appelant décide
 * quoi faire d'une valeur absurde, au lieu d'en recevoir une indéfinie.
 *
 * Les bornes ne sont pas décoratives : HC_COORD_MAX laisse la place aux
 * additions et soustractions de rectangles sans jamais approcher du bord d'un
 * int, ce qui est tout l'intérêt. */
#define HC_COORD_MAX 1000000      /* un million de points : mille fois une carte */
#define HC_ID_MAX    1000000000   /* et « id + 1 » reste très loin du débordement */
#define HC_TEXTE_MAX 10000        /* corps, hauteur de ligne : au-delà, plus rien ne s'affiche */

int hc_entier(const char *s, int mini, int maxi, int defaut);

/* La même chose, en disant AUSSI si quelque chose a été lu. Certains
 * appelants ont besoin de la différence entre « zéro » et « rien » : une
 * ligne « run » dont les champs ne sont pas des nombres n'est pas une plage
 * de style à zéro, c'est une ligne à ignorer. */
int hc_entier_lu(const char *s, int mini, int maxi, int defaut, int *lu);

/* Une coordonnée ou une dimension : bornée à +/- HC_COORD_MAX. */
/* L'entier qui COMMENCE à `s` et s'arrête au premier blanc — pour les nombres
 * écrits au milieu d'une ligne, suivis d'autre chose : « iconres 20554
 * "Terminator" ». hc_entier, lui, exige que toute la chaîne soit un nombre. */
int hc_entier_tete(const char *s, int mini, int maxi, int defaut);

int hc_coord(const char *s, int defaut);

/* Un identifiant d'objet, tel qu'il sort d'un script ou d'un fichier : entre
 * 1 et HC_ID_MAX. Rend 0 sur tout le reste, et 0 n'est l'identifiant de
 * personne — la recherche échoue donc franchement au lieu de trouver. */
int hc_id(const char *s);

/* Un rang, 1-based comme en HyperTalk. Rend 0 sur tout le reste, et les deux
 * recherches par rang refusent déjà un rang inférieur à 1. */
int hc_rang(const char *s);
/* Nombre de parts d'un type donné chez un propriétaire (carte OU fond, sans
 * addition des deux : c'est ce que la numérotation par rang suppose). */
int         hc_part_count(Object *owner, ObjType type);

/* ---- Presse-papiers d'objets (copier/couper/coller boutons et champs) ----
 * HyperCard copie un OBJET, pas des pixels : le clone emporte nom, script,
 * géométrie, style, police, icône, et pour un champ ses plages et son texte.
 *
 * Le presse-papiers garde un objet DÉTACHÉ, sans propriétaire. Il survit donc
 * à la suppression de sa carte d'origine et au chargement d'une autre pile —
 * c'est ce qui permet de coller d'une pile vers une autre. hc_shutdown le
 * libère.
 *
 * À la pose, hc_paste_part attribue un identifiant NEUF (deux objets de même
 * id rendraient « field id 42 » ambigu), rattache l'objet au propriétaire
 * demandé, et le décale de quelques pixels si la place est déjà occupée.
 * C'est le propriétaire qui décide de la nature : coller sur une carte un
 * bouton pris sur un fond en fait un bouton de carte.
 *
 * L'hôte doit envoyer « newButton » ou « newField » à l'objet rendu : certains
 * scripts (le calendrier d'origine, par exemple) s'initialisent là. */
int      hc_copy_part(Object *o);            /* 1 si copié */
int      hc_cut_part(Object *o);             /* copie puis supprime */
Object  *hc_paste_part(Object *owner);       /* NULL si rien à coller */

/* ---- copier-coller de CARTES ----
 * Même presse-papiers que les parts : copier une carte écrase un bouton copié,
 * comme dans HyperCard.
 *
 * Une carte emporte ses boutons et champs de carte, son calque de peinture, sa
 * marque, et ses bgtexts — le texte non partagé des champs de fond, qui
 * appartient à la carte. Le FOND n'est pas copié : la carte s'appuie dessus,
 * elle ne le possède pas. Le presse-papiers en retient l'identifiant et le
 * retrouve au collage.
 *
 * Le FOND part aussi, en copie : coller dans une AUTRE pile l'y recrée. Coller
 * là où l'on a copié réutilise le fond existant — reconnu par identité, non par
 * identifiant, deux piles chargées de fichiers différents pouvant porter le
 * même numéro sans rien avoir de commun.
 *
 * Recréer un fond lui donne des identifiants neufs, y compris à ses champs. Les
 * bgtexts de la carte, qui les désignent, sont réétiquetés par position — sans
 * quoi le texte non partagé de la carte disparaîtrait à l'écran.
 *
 * Les ICÔNES de pile qu'utilisent les boutons partent également : un bouton ne
 * retient qu'un numéro, qui désigne le catalogue de sa pile d'origine. À
 * l'arrivée, un numéro déjà pris par une icône identique est réutilisé ; pris
 * par une autre, on en prend un libre et l'on réétiquette les boutons. Les
 * icônes d'origine ne voyagent pas : elles existent partout.
 *
 * La carte collée se pose juste après la carte courante, comme dans HyperCard,
 * et reçoit des identifiants neufs — elle et ses parts. */
int      hc_copy_card(Object *card);         /* 1 si copiée */
int      hc_cut_card(Object *card);          /* copie puis supprime */
Object  *hc_paste_card(Object *stack);       /* NULL si rien à coller */
Object  *hc_duplicate_card(Object *card);    /* sans toucher au presse-papiers */

/* À appeler quand une pile se ferme, AVANT hc_free : le presse-papiers y
 * emprunte un pointeur de fond, qui ne doit pas lui survivre. */
void     hc_clipboard_stack_closing(Object *stack);
Object  *hc_clipboard_part(void);            /* NULL si vide ; ne pas libérer */
int      hc_clipboard_has_card(void);        /* le presse-papiers porte une carte */
int      hc_clipboard_has_part(void);        /* ... un bouton ou un champ */
void     hc_clipboard_clear(void);

#endif /* HC_CORE_H */
