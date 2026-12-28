/* hc_file.c — Format de pile texte, v1.
 *
 * Un objet s'ouvre par une ligne d'en-tête et se ferme par « end <type> ».
 * Les lignes de script et de contenu sont préfixées par « | » : ainsi un
 * script contenant « end mouseUp » ou « end script » ne casse pas l'analyse.
 *
 *     stack "Essai"
 *     script
 *     | on mouseUp
 *     |   beep
 *     | end mouseUp
 *     end script
 *     end stack
 *
 *     background "commun"
 *     button "suivant"
 *     script
 *     | on mouseUp
 *     |   go to card "zaza"
 *     | end mouseUp
 *     end script
 *     end button
 *     end background
 *
 *     card "accueil" background "commun"
 *     field "notes"
 *     contents
 *     | du texte
 *     end contents
 *     textstyle 1
 *     run 3,2,2
 *     end field
 *     end card
 *
 * Le style d'un champ tient sur deux lignes de nature différente :
 *   textstyle N   style du champ entier, valeur de repli
 *   run s,l,N     une plage : N s'applique aux `l` octets à partir de `s`
 * Un champ de fond non partagé a un texte ET un style par carte : la carte
 * les écrit ensemble, le bloc « bgtextdata » suivi de ses lignes « bgrun ».
 *
 *     bghilite 14
 *     bgtext 12
 *     bgtextdata
 *     | note propre a cette carte
 *     end bgtextdata
 *     bgrun 0,4,1
 *
 * Les icones appartiennent a la PILE, comme les ressources ICON de HyperCard :
 * une pile emporte ses icones, et un bouton n'en retient que le numero.
 *
 *     iconres 20554 "Terminator"
 *     | 00000000
 *     | 00018000
 *     | ...
 *     end iconres
 *
 * 32x32 en 1 bit, soit 128 octets, ecrits en hexadecimal a raison de quatre
 * octets par ligne : une ligne du fichier est une ligne de l'icone, et il y en
 * a trente-deux. L'hexadecimal plutot que le base64 des blocs « paint » :
 * c'est court, ca se lit, et ca se retouche a la main. Bit de poids fort a
 * gauche, bit a 1 = encre — la disposition de HCICONS, a l'octet pres.
 *
 * Le mot-cle est « iconres » et non « icon », deja pris par l'attribut de
 * bouton. Les distinguer au seul garde « && part » ne tiendrait que parce que
 * la pile s'ecrit avant les cartes : trop fragile pour qu'on s'y fie.
 *
 * Un binaire anterieur relisant une pile qui contient des icones ne les
 * comprend pas, mais ne s'y casse pas : « iconres ... » ne repond a aucun
 * prefixe connu et les lignes « | » hors bloc sont deja ignorees.
 */
#include "hc_file.h"
#include "hc_wasm.h"   /* les modules d'une pile */
#include "hc_palettes.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>  /* strcasecmp */
#include <ctype.h>
#include <unistd.h>    /* close, pour le fichier temporaire de hc_save */
#include <sys/stat.h>  /* stat, fchmod : les permissions du fichier remplacé */
#include <fcntl.h>     /* open, F_FULLFSYNC : le temporaire jusqu'au disque */

/* LA DERNIÈRE VERSION DE FORMAT QUE CE BINAIRE COMPREND.
 *
 * Écrite par hc_save, exigée par hc_load : un seul endroit, sans quoi
 * l'écrivain et le lecteur finiraient par ne plus parler de la même chose. */
#define HC_FORMAT_MAX 2

/* POURQUOI LE DERNIER hc_load A REFUSÉ.
 *
 * hc_load rendait NULL pour tout — fichier absent, tronqué, sans ligne
 * « stack », d'un format inconnu — et l'interface n'avait que « Pile
 * illisible » à en dire. « Format trop récent » et « fichier abîmé »
 * appellent pourtant des gestes très différents de la part de l'utilisateur.
 *
 * Une phrase courte, en français, valable jusqu'au prochain hc_load. */
static char g_load_erreur[160] = "";

const char *hc_load_erreur(void)
{
    return g_load_erreur[0] ? g_load_erreur : NULL;
}

/* Écrit une chaîne entre guillemets, en protégeant les guillemets et les
 * contre-obliques qu'elle contient. Sans ça, un objet nommé
 *     go card "canard"
 * s'écrivait  button "go card "canard""  et le lecteur, qui s'arrête au
 * guillemet suivant, ne relisait que « go card ». Le nom était donc perdu
 * à l'écriture, pas à la lecture. */
/* UN RETOUR À LA LIGNE DANS UN NOM COUPAIT LE FICHIER EN DEUX.
 *
 * put_quoted n'échappait que le guillemet et la contre-oblique. Or le langage
 * pose n'importe quelle chaîne comme nom :
 *
 *     set the name of card button 1 to "Bonjour" & return & "Monde"
 *     save this stack
 *
 * L'en-tête sortait physiquement sur deux lignes —
 *
 *     button "Bonjour
 *     Monde"
 *
 * — et la relecture rendait un bouton nommé « Bonjour », la ligne « Monde" »
 * étant avalée comme une ligne inconnue. Sans un mot. Mesuré : le style et la
 * police se coupaient de la même façon.
 *
 * Le sérialiseur ne doit pas dépendre d'une restriction implicite de
 * l'interface : c'est le FORMAT qui sait encoder ce que le modèle accepte. */
static void put_quoted(FILE *f, const char *s)
{
    fputc('"', f);
    for (const char *p = s ? s : ""; *p; p++) {
        switch (*p) {
        case '"':  fputs("\\\"", f); break;
        case '\\': fputs("\\\\", f); break;
        case '\n': fputs("\\n",  f); break;
        case '\r': fputs("\\r",  f); break;
        default:   fputc(*p, f);
        }
    }
    fputc('"', f);
}

/* Une chaîne écrite SANS GUILLEMETS, seule sur sa ligne ou dans une liste
 * séparée par des virgules : une police de caractères.
 *
 * Le guillemet n'a rien à y faire, mais le retour à la ligne y couperait une
 * ligne structurelle comme ailleurs, et la virgule y découperait un champ de
 * trop. La virgule prend donc un échappement à elle, « \c », plutôt que
 * « \, » : ainsi la chaîne écrite ne contient PLUS AUCUNE virgule, et le
 * découpage des listes reste celui d'avant, à la virgule, sans rien savoir des
 * échappements.
 *
 * Les échappements inconnus sont rendus tels quels à la lecture : une pile
 * écrite avant ce changement, avec une police contenant une contre-oblique,
 * se relit exactement comme avant. */
static void put_echappe(FILE *f, const char *s)
{
    const char *d = s ? s : "";
    size_t n = strlen(d);
    for (size_t i = 0; i < n; i++) {
        /* Le lecteur applique ltrim et rtrim aux lignes structurelles : un
         * blanc AU BORD de la chaîne y serait mangé. Il suffit de protéger le
         * premier et le dernier caractère — ceux du milieu sont à l'abri
         * derrière eux. « Times New Roman » s'écrit donc toujours tel quel, et
         * une police à blancs de bord revient enfin intacte. */
        int bord = (i == 0 || i == n - 1);
        switch (d[i]) {
        case '\\': fputs("\\\\", f); break;
        case '\n': fputs("\\n",  f); break;
        case '\r': fputs("\\r",  f); break;
        case ',':  fputs("\\c",  f); break;
        case '\t': fputs("\\t",  f); break;
        case ' ':  if (bord) fputs("\\s", f); else fputc(' ', f); break;
        default:   fputc(d[i], f);
        }
    }
}

/* Le pendant lecture, SUR PLACE : la chaîne décodée n'est jamais plus longue
 * que la chaîne encodée. */
static void desechappe(char *s)
{
    if (!s) return;
    char *e = s;
    for (const char *p = s; *p; ) {
        if (*p == '\\' && p[1]) {
            switch (p[1]) {
            case 'n':  *e++ = '\n'; p += 2; continue;
            case 'r':  *e++ = '\r'; p += 2; continue;
            case 'c':  *e++ = ',';  p += 2; continue;
            case 't':  *e++ = '\t'; p += 2; continue;
            case 's':  *e++ = ' ';  p += 2; continue;
            case '\\': *e++ = '\\'; p += 2; continue;
            case '"':  *e++ = '"';  p += 2; continue;
            default: break;               /* inconnu : tel quel */
            }
        }
        *e++ = *p++;
    }
    *e = '\0';
}

static char *dupstr_file(const char *s)
{
    if (!s) return NULL;
    size_t n = strlen(s) + 1;
    char *p = malloc(n);
    if (!p) hc_memoire_epuisee("copy of a string read from a stack");
    memcpy(p, s, n);
    return p;
}

/* ==================== écriture ==================== */

/* UN « | » PAR SEGMENT, Y COMPRIS LE SEGMENT VIDE FINAL.
 *
 * L'ancienne boucle s'arrêtait sur « *p », si bien que « abc » et « abc\n »
 * produisaient EXACTEMENT le même fichier : une seule ligne « | abc ». Le
 * lecteur remettait ensuite un saut de ligne après chaque « | », et les deux
 * revenaient en « abc\n ». Un champ enregistré puis relu n'était donc plus le
 * même — et pas seulement dans les cas tordus : « abc » suffisait.
 *
 * Un texte de N sauts de ligne a N+1 segments. On les écrit tous, et le
 * lecteur les joint ENTRE eux au lieu d'ajouter après chacun :
 *
 *     "abc"     -> ["abc"]          -> | abc
 *     "abc\n"   -> ["abc", ""]      -> | abc      puis  |
 *     "a\nb"    -> ["a", "b"]       -> | a        puis  | b
 *     ""        -> [""]             -> |
 *
 * L'aller-retour est alors exact, et le format se relit sans ambiguïté. */
static void put_block_wrap(FILE *f, const char *tag, const char *text, int wrap)
{
    if (!text || !*text) return;
    fprintf(f, "%s\n", tag);
    const char *p = text;
    for (;;) {
        const char *nl = strchr(p, '\n');
        int len = nl ? (int)(nl - p) : (int)strlen(p);
        if (wrap) {
            /* découper en tronçons de 100 caractères (base64) : le lecteur
               les recolle et le décodeur base64 ignore les sauts de ligne. */
            int off = 0;
            while (off < len) {
                int chunk = (len - off > 100) ? 100 : (len - off);
                fprintf(f, "| %.*s\n", chunk, p + off);
                off += chunk;
            }
            if (len == 0) fprintf(f, "|\n");
        } else {
            fprintf(f, "| %.*s\n", len, p);
        }
        if (!nl) break;
        p = nl + 1;
    }
    fprintf(f, "end %s\n", tag);
}

static void put_block(FILE *f, const char *tag, const char *text)
{
    put_block_wrap(f, tag, text, 0);   /* scripts, contenus : pas de découpage */
}

/* Vrai pendant le calcul d'une EMPREINTE (hc_empreinte) : le dessin n'y
 * entre pas. Voir là-bas pourquoi. */
static int g_sans_peinture = 0;

static void put_paint(FILE *f, const char *b64)
{
    if (g_sans_peinture) return;
    put_block_wrap(f, "paint", b64, 1);   /* base64 : découpé en lignes courtes */
}

/* Une icône de pile : en-tête, puis 128 octets en hexadécimal, huit par
 * ligne. Le nom passe par put_quoted, il peut donc contenir un guillemet. */
static void put_icon(FILE *f, const struct StackIcon *ic)
{
    fprintf(f, "iconres %d ", ic->id);
    put_quoted(f, ic->name ? ic->name : "");
    fputc('\n', f);
    /* Quatre octets par ligne : une ligne du fichier = une ligne de l'icone,
     * comme dans la source de HCICONS. Trente-deux lignes, et le dessin se
     * devine a l'oeil nu dans le fichier. */
    for (int i = 0; i < HC_ICON_BYTES; i += 4) {
        fputs("| ", f);
        for (int k = 0; k < 4; k++) fprintf(f, "%02X", ic->bits[i + k]);
        fputc('\n', f);
    }
    fprintf(f, "end iconres\n");
}

/* UN MODULE (hc_wasm.h) : son nom, puis ses octets en hexadécimal,
 * soixante-quatre par ligne — comme les icônes, et pour la même raison : le
 * format est du texte, et le module doit s'y relire à l'octet près.
 *
 *     module "bonjour"
 *     | 0061736D0100000001...
 *     end module
 *
 * Un HC d'avant ne connaît pas ce bloc et le saute : la pile s'y ouvre, sans
 * ses modules — comme « ciconres », sans changer le numéro de format. */
static void put_module(FILE *f, const char *nom, const unsigned char *o,
                       size_t n)
{
    fprintf(f, "module ");
    put_quoted(f, nom);
    fputc('\n', f);
    for (size_t i = 0; i < n; i += 64) {
        fputs("| ", f);
        for (size_t k = i; k < n && k < i + 64; k++) fprintf(f, "%02X", o[k]);
        fputc('\n', f);
    }
    fprintf(f, "end module\n");
}

/* UNE PALETTE : les octets de sa PLTE, puis ceux de sa PICT, tels qu'Apple
 * les a écrits (hc_palettes.h), en deux blocs qui se suivent :
 *
 *     plteres 25932 "QSJColor"
 *     | 000008040000...
 *     end plteres
 *     plteimage
 *     | 21F800000000...
 *     end plteimage
 *
 * Un HC d'avant les saute, comme un module : la pile s'y ouvre sans elles. */
static void put_hexa(FILE *f, const unsigned char *o, size_t n)
{
    for (size_t i = 0; i < n; i += 64) {
        fputs("| ", f);
        for (size_t k = i; k < n && k < i + 64; k++) fprintf(f, "%02X", o[k]);
        fputc('\n', f);
    }
}
static void put_palette(FILE *f, const HcPalette *p)
{
    fprintf(f, "plteres %d ", p->id);
    put_quoted(f, p->nom);
    fputc('\n', f);
    put_hexa(f, p->plte, p->nplte);
    fprintf(f, "end plteres\nplteimage\n");
    put_hexa(f, p->pict, p->npict);
    fprintf(f, "end plteimage\n");
}

/* UNE ICÔNE EN COULEUR : un bloc À PART, et c'est voulu.
 *
 *     ciconres 20554 "Terminator"
 *     | c 1 FF0000
 *     | c 2 00FF00
 *     | 000102...            (32 lignes de 64 chiffres hexadécimaux)
 *     end ciconres
 *
 * POURQUOI UN BLOC SÉPARÉ plutôt qu'une extension d'« iconres ». Un binaire
 * d'avant ne comprend pas « ciconres » et le saute, exactement comme il
 * sautait « iconres » avant que celui-ci n'existe — mais il lit quand même le
 * bloc « iconres » qui précède, donc il retrouve l'icône EN NOIR ET BLANC au
 * lieu de ne rien retrouver. C'est la silhouette de hc_icon_silhouette qui
 * paye ici : elle est écrite pour de vrai dans le fichier, pas seulement
 * calculée en mémoire.
 *
 * Toute icône en couleur écrit donc SES DEUX BLOCS. Le prix est cent
 * vingt-huit octets répétés ; le bénéfice est qu'aucune pile ne devient
 * illisible en gagnant de la couleur.
 *
 * Les lignes de palette viennent AVANT les pixels : le relecteur peut ainsi
 * vérifier qu'un index désigne une couleur connue au moment où il le lit,
 * plutôt qu'à la fin du bloc. */
static void put_cicon(FILE *f, const struct StackIcon *ic)
{
    const struct HcIconCouleur *c = ic->couleur;
    if (!c) return;

    fprintf(f, "ciconres %d ", ic->id);
    put_quoted(f, ic->name ? ic->name : "");
    fputc('\n', f);
    for (int i = 1; i < c->ncouleurs; i++)
        fprintf(f, "| c %d %02X%02X%02X\n",
                i, c->palette[i][0], c->palette[i][1], c->palette[i][2]);
    /* Une ligne du fichier = une ligne de l'icône, comme pour iconres : le
     * dessin se devine à l'œil nu, et une ligne perdue se voit. */
    for (int y = 0; y < HC_ICON_COTE; y++) {
        fputs("| ", f);
        for (int x = 0; x < HC_ICON_COTE; x++)
            fprintf(f, "%02X", c->pixels[y * HC_ICON_COTE + x]);
        fputc('\n', f);
    }
    fprintf(f, "end ciconres\n");
}

/* Plages de style d'un champ, une par ligne :
 *     run <start>,<len>,<style>
 * Les offsets sont en octets dans le texte du champ, comme dans le noyau
 * (hc_run_at les rend tels quels). La liste est déjà triée et fusionnée par
 * runs_tidy à l'écriture, on la recopie donc dans l'ordre.
 * Le tag change selon le porteur : « run » pour la liste du champ lui-même,
 * « bgrun » pour celle qu'une carte tient sur un champ de fond non partagé. */
static void put_runs(FILE *f, const char *tag, const struct RunList *rl)
{
    if (!rl) return;
    for (int i = 0; i < rl->n; i++) {
        const struct TextRun *r = &rl->v[i];
        if (r->len <= 0) continue;
        /* Une plage muette sur les trois attributs décrit le champ : inutile.
         * Attention, `style == 0` n'est pas muet — c'est « plain », qui doit
         * survivre à l'enregistrement dans un champ gras. L'ancien test le
         * jetait, et le mot reprenait le gras du champ au rechargement. */
        if (r->style == HC_STYLE_INHERIT && r->size == 0 && !r->font &&
            r->color == HC_COLOR_INHERIT) continue;

        /* Trois formes, de la plus courte à la plus longue, pour que les piles
         * déjà enregistrées gardent exactement la même allure et qu'un binaire
         * plus ancien continue de les lire :
         *     s,l,style
         *     s,l,style,corps,police
         *     s,l,style,corps,police,couleur
         * La police pouvant contenir des espaces mais jamais de virgule, la
         * couleur se lit sans ambiguïté après la dernière. */
        if (r->size == 0 && !r->font && r->color == HC_COLOR_INHERIT) {
            fprintf(f, "%s %d,%d,%d\n", tag, r->start, r->len, r->style);
        } else {
            /* La police passe par put_echappe : sa virgule devient « \c », si
             * bien que la ligne n'en contient plus une seule de trop et que le
             * découpage ci-dessous reste exactement celui d'avant. */
            fprintf(f, "%s %d,%d,%d,%d,", tag, r->start, r->len, r->style, r->size);
            put_echappe(f, r->font ? r->font : "");
            if (r->color == HC_COLOR_INHERIT) fputc('\n', f);
            else fprintf(f, ",%d\n", r->color);
        }
    }
}

/* « points w,h x,y x,y … », tel que put_part l'écrit : la taille de
 * référence, puis deux sommets au moins, relatifs. Une ligne abîmée — un mot,
 * un nombre de trop ou de moins, une coordonnée hors bornes — laisse le
 * bouton sans sommets plutôt que de dessiner n'importe quoi. */
static void lit_sommets(Object *part, const char *s)
{
    static long v[2 * (HC_SOMMETS_MAX + 1)];
    int k = 0;
    const char *p = s;
    for (;;) {
        while (*p == ' ' || *p == ',' || *p == '\t' || *p == '\r' || *p == '\n') p++;
        if (!*p) break;
        char *fin = NULL;
        long n = strtol(p, &fin, 10);
        if (fin == p || k >= 2 * (HC_SOMMETS_MAX + 1)) return;
        if (n < -HC_COORD_MAX || n > HC_COORD_MAX) return;
        if (*fin && !strchr(" ,\t\r\n", *fin)) return;
        v[k++] = n;
        p = fin;
    }
    if (k < 6 || k % 2 || v[0] < 0 || v[1] < 0) return;
    int n = k / 2 - 1;
    int *pts = malloc(sizeof(int) * 2 * (size_t)n);
    if (!pts) return;
    for (int i = 0; i < 2 * n; i++) pts[i] = (int)v[i + 2];
    free(part->points);
    part->points  = pts;
    part->npoints = n;
    part->pointsw = (int)v[0];
    part->pointsh = (int)v[1];
}

static void put_part(FILE *f, Object *o)
{
    const char *kind = (o->type == OBJ_BUTTON) ? "button" : "field";
    fprintf(f, "%s ", kind); put_quoted(f, o->name); fputc('\n', f);
    fprintf(f, "rect %d,%d,%d,%d\n", o->x, o->y, o->x + o->w, o->y + o->h);
    /* Le style passait par un « %s » brut entre guillemets : un guillemet dans
     * le style refermait la chaîne, un retour à la ligne coupait le fichier. */
    if (o->style) { fprintf(f, "style "); put_quoted(f, o->style); fputc('\n', f); }
    put_block(f, "script", o->script);
    if (o->type == OBJ_FIELD || o->type == OBJ_BUTTON) put_block(f, "contents", o->contents);
    if (!o->visible) fprintf(f, "hidden\n");
    if (o->hilite) fprintf(f, "hilite\n");
    if (o->autohilite) fprintf(f, "autohilite\n");
    if (o->textsize) fprintf(f, "textsize %d\n", o->textsize);
    /* Écrit seulement s'il a été posé explicitement : zéro veut dire
     * « déduit du corps », et les piles enregistrées avant l'existence
     * de cette ligne se relisent donc sans rien perdre. */
    if (o->textheight) fprintf(f, "textheight %d\n", o->textheight);
    if (!o->showname) fprintf(f, "hidename\n");   /* nom masqué (défaut = affiché) */
    /* Comme « hidename » : on n'écrit que l'exception. Le défaut étant actif,
     * une pile où personne n'a désactivé de bouton reste identique à ce qu'une
     * version antérieure écrivait — et relisible par elle. */
    if (!o->enabled)  fprintf(f, "disabled\n");
    /* Même règle : on n'écrit que l'exception, le défaut étant partagé. */
    if (o->type == OBJ_BUTTON && !o->shared_hilite)
        fprintf(f, "unsharedhilite\n");
    if (o->icon) fprintf(f, "icon %d\n", o->icon);
    /* ÉCRITES SEULEMENT SI ELLES VALENT AUTRE CHOSE QUE LE DÉFAUT.
     *
     * Une pile écrite par cette version et relue par une version plus
     * ancienne ne doit pas se retrouver plus petite ni différente : les clés
     * inconnues sont ignorées à la lecture, et tant qu'on n'écrit rien pour
     * un bouton ordinaire, le fichier reste OCTET POUR OCTET celui d'avant.
     * C'est la condition pour que l'ajout de deux propriétés ne fasse pas
     * d'un .stack existant un fichier « modifié » aux yeux d'un diff. */
    if (o->family)     fprintf(f, "family %d\n", o->family);
    if (o->titlewidth) fprintf(f, "titlewidth %d\n", o->titlewidth);
    /* Le player (la neuvième pièce) : rien d'écrit tant que ses réglages
     * valent le défaut, donc rien de changé pour toutes les piles d'avant. */
    if (o->player_sans_barre) fprintf(f, "playernobar\n");
    if (o->player_boucle)     fprintf(f, "playerloop\n");
    /* Le slider : où est sa tirette. Ses bornes sont dans son contenu. */
    if (o->slider_pose) fprintf(f, "sliderthumb %.10g\n", o->slider_val);
    /* L'extension : couleurs et sommets, sous la même règle — rien d'écrit
     * pour un bouton qui n'en porte pas, donc rien de changé pour toutes les
     * piles d'avant. La couleur s'écrit sans son bit « posée » : c'est la
     * présence de la ligne qui le dit. Les sommets sont RELATIFS, précédés
     * de la taille de référence. */
    if (o->backcolor)   fprintf(f, "backcolor %d\n",   HC_COUL_RVB(o->backcolor));
    if (o->forecolor)   fprintf(f, "forecolor %d\n",   HC_COUL_RVB(o->forecolor));
    if (o->hilitecolor) fprintf(f, "hilitecolor %d\n", HC_COUL_RVB(o->hilitecolor));
    /* L'OPACITÉ, SUR SA PROPRE LIGNE, et seulement quand elle est posée :
     * une version antérieure ignore la ligne et garde la couleur, opaque.
     * L'écrire dans la ligne de couleur lui ferait perdre la couleur. */
    if (o->backalpha)   fprintf(f, "backalpha %d\n",   HC_ALPHA(o->backalpha));
    if (o->forealpha)   fprintf(f, "forealpha %d\n",   HC_ALPHA(o->forealpha));
    if (o->hilitealpha) fprintf(f, "hilitealpha %d\n", HC_ALPHA(o->hilitealpha));
    if (o->points && o->npoints > 0) {
        fprintf(f, "points %d,%d", o->pointsw, o->pointsh);
        for (int i = 0; i < o->npoints; i++)
            fprintf(f, " %d,%d", o->points[2 * i], o->points[2 * i + 1]);
        fputc('\n', f);
    }
    if (o->selectedline) fprintf(f, "selectedline %d\n", o->selectedline);
    if (o->locktext) fprintf(f, "locktext\n");
    if (o->wide_margins) fprintf(f, "widemargins\n");
    /* Écrites seulement si posées : une pile enregistrée avant l'existence de
     * ces lignes se relit donc sans rien perdre, et le fichier ne s'alourdit
     * pas de valeurs par défaut. */
    if (o->marked)         fprintf(f, "marked\n");
    if (o->auto_select)    fprintf(f, "autoselect\n");
    if (o->multiple_lines) fprintf(f, "multiplelines\n");
    if (o->dont_wrap)      fprintf(f, "dontwrap\n");
    if (o->text_align)     fprintf(f, "textalign %d\n", o->text_align);
    if (o->fixed_lh) fprintf(f, "fixedlineheight\n");
    if (o->show_lines) fprintf(f, "showlines\n");
    fprintf(f, "id %d\n", o->id);
    if (o->auto_tab) fprintf(f, "autotab\n");
    if (o->dont_search) fprintf(f, "dontsearch\n");
    if (o->cant_delete) fprintf(f, "cantdelete\n");
    if (o->shared_text) fprintf(f, "sharedtext\n");
    if (o->textfont && *o->textfont) {
        fprintf(f, "textfont "); put_echappe(f, o->textfont); fputc('\n', f);
    }
    if (o->textstyle) fprintf(f, "textstyle %d\n", o->textstyle);
    if (o->type == OBJ_FIELD) put_runs(f, "run", &o->runs);
    if (o->scroll) fprintf(f, "scroll %d\n", o->scroll);
    fprintf(f, "end %s\n", kind);
}

/* Les octets d'un fichier jusqu'au disque. Sur macOS, fsync ne pousse que
 * jusqu'au contrôleur ; F_FULLFSYNC va jusqu'au support. */
static int jusqu_au_disque(int fd)
{
#ifdef F_FULLFSYNC
    if (fcntl(fd, F_FULLFSYNC) == 0) return 0;
#endif
    return fsync(fd);
}

/* Le NOM aussi : le dossier qui porte le fichier renommé. Sans effet sur un
 * système qui ne le permet pas — le fichier lui-même est déjà écrit. */
static void dossier_jusqu_au_disque(const char *path)
{
    const char *barre = strrchr(path, '/');
    char dossier[1024];
    if (!barre) snprintf(dossier, sizeof dossier, ".");
    else if (barre == path) snprintf(dossier, sizeof dossier, "/");
    else if ((size_t)(barre - path) < sizeof dossier)
        snprintf(dossier, sizeof dossier, "%.*s", (int)(barre - path), path);
    else return;
    int fd = open(dossier, O_RDONLY);
    if (fd < 0) return;
    (void)jusqu_au_disque(fd);
    close(fd);
}

/* Sauvegarde ATOMIQUE : on écrit à côté, puis on renomme.
 *
 * fopen(path, "w") tronque le fichier AVANT d'écrire quoi que ce soit. Un
 * disque plein, un quota atteint, une coupure — et la pile d'origine est déjà
 * détruite, la nouvelle incomplète. Pour le document de l'utilisateur, c'est
 * la faute la plus coûteuse qu'un programme puisse commettre.
 *
 * On écrit donc dans « <chemin>.tmp », on vérifie que tout s'est bien passé
 * (ferror sur le flux ET le retour de fclose, car le dernier bloc peut
 * n'être écrit qu'à la fermeture), et seulement alors rename() prend la
 * place de l'ancien fichier. rename est atomique sur le même système de
 * fichiers : à aucun instant il n'existe de pile à moitié écrite sous le nom
 * attendu.
 *
 * En cas d'échec, le fichier temporaire est retiré et l'ancienne pile est
 * intacte — l'utilisateur perd sa sauvegarde, pas son travail. */
/* LE CONTENU D'UNE PILE, tel qu'il s'écrit : l'enregistrement le dirige vers
 * le fichier, l'empreinte vers la mémoire. Un seul écrivain, pour que les
 * deux ne puissent pas diverger. */
static void ecrit_contenu(Object *stack, FILE *f)
{
    fprintf(f, "-- pile HyperCard (format maison)\n");
    fprintf(f, "format %d\n\n", HC_FORMAT_MAX);

    fprintf(f, "stack "); put_quoted(f, stack->name); fputc('\n', f);
    fprintf(f, "size %d,%d\n", stack->w, stack->h);
    /* Écrit seulement s'il est posé : une version antérieure saute la ligne,
     * et une pile qui n'est pas verrouillée ne change pas d'un octet. */
    if (stack->cant_modify) fprintf(f, "cantmodify\n");
    if (stack->cant_abort)  fprintf(f, "cantabort\n");
    put_block(f, "script", stack->script);
    /* Les icônes tiennent dans le bloc de la pile : elles lui appartiennent,
     * et se relisent donc avant la première carte susceptible de s'y référer. */
    for (int i = 0; i < stack->nicons; i++) {
        put_icon(f, &stack->icons[i]);
        put_cicon(f, &stack->icons[i]);   /* rien si l'icône est en noir et blanc */
    }
    for (int i = 0; i < hc_module_nombre(stack); i++) {
        size_t n = 0;
        const unsigned char *o = hc_module_octets(stack, i, &n);
        put_module(f, hc_module_nom(stack, i), o, n);
    }
    for (int i = 0; i < hc_palettes_nombre(stack); i++)
        put_palette(f, hc_palette_de(stack, i));
    fprintf(f, "end stack\n\n");

    /* les fonds d'abord : les cartes s'y réfèrent par leur nom */
    /* les fonds d'abord : les cartes s'y réfèrent par leur nom */
    for (int i = 0; i < stack->nparts; i++) {
        Object *bg = stack->parts[i];
        if (bg->type != OBJ_BACKGROUND) continue;

        /* Un fond sans carte n'a pas d'existence dans HyperCard : il n'y est
         * jamais créé seul, et disparaît avec sa dernière carte. On ne le
         * réécrit donc pas — sans quoi les coquilles vides se transmettent
         * d'enregistrement en enregistrement, et deux fonds homonymes rendent
         * « go background "x" » imprévisible selon lequel resolve() trouve. */
        int utilise = 0;
        for (int j = 0; j < stack->nparts && !utilise; j++)
            if (stack->parts[j]->type == OBJ_CARD && stack->parts[j]->bg == bg)
                utilise = 1;
        if (!utilise) continue;

        fprintf(f, "background "); put_quoted(f, bg->name); fputc('\n', f);
        fprintf(f, "id %d\n", bg->id);
        if (bg->dont_search) fprintf(f, "dontsearch\n");
        if (bg->cant_delete) fprintf(f, "cantdelete\n");
        if (!bg->show_pict)  fprintf(f, "hidepict\n");
        put_block(f, "script", bg->script);
        put_paint(f, bg->paint);
        for (int j = 0; j < bg->nparts; j++) put_part(f, bg->parts[j]);
        fprintf(f, "end background\n\n");
    }

    for (int i = 0; i < stack->nparts; i++) {
        Object *c = stack->parts[i];
        if (c->type != OBJ_CARD) continue;
        fprintf(f, "card "); put_quoted(f, c->name);
        if (c->bg && c->bg->name) { fprintf(f, " background "); put_quoted(f, c->bg->name); }
        /* L'ID DU FOND, ET POURQUOI LE NOM NE SUFFIT PAS.
         *
         * Rien n'interdit deux fonds homonymes, et la lecture prenait le
         * PREMIER de ce nom : deux cartes attachées à deux fonds différents
         * mais de même nom se retrouvaient toutes deux sur le premier après un
         * aller-retour. Mesuré : la seconde carte perdait son fond ET tout
         * son contenu de fond, sans un mot.
         *
         * Le nom RESTE écrit : un binaire plus ancien continue de lire ces
         * fichiers, et il retrouvera le bon fond dans le cas courant où les
         * noms sont distincts. L'id ne fait que lever l'ambiguïté. */
        if (c->bg) fprintf(f, " backgroundid %d", c->bg->id);
        fprintf(f, "\n");
        fprintf(f, "id %d\n", c->id);
        if (c->marked)      fprintf(f, "marked\n");
        /* Les deux verrous de l'Info carte. Écrits seulement s'ils sont posés,
         * comme « marked » : une pile enregistrée avant qu'ils existent se
         * relit sans rien perdre. */
        if (c->dont_search) fprintf(f, "dontsearch\n");
        if (c->cant_delete) fprintf(f, "cantdelete\n");
        if (!c->show_pict)  fprintf(f, "hidepict\n");
        put_block(f, "script", c->script);
        put_paint(f, c->paint);
        /* L'allumage des boutons de fond NON PARTAGÉS appartient à la carte.
         * Une ligne par bouton allumé : l'absence vaut éteint, ce qui évite
         * une ligne par bouton et par carte dans une pile ordinaire. */
        for (int j = 0; j < c->nbghilites; j++)
            if (c->bghilites[j].hilite)
                fprintf(f, "bghilite %d\n", c->bghilites[j].button_id);

        for (int j = 0; j < c->nbgtexts; j++) {
            /* UN TEXTE VIDE NE S'ÉCRIT PAS. Le lecteur ne crée l'entrée qu'à
             * « end bgtextdata », et put_block n'écrit pas de bloc vide : un
             * « bgtext N » seul se perdait donc à la relecture, et une pile
             * relue puis réenregistrée ne donnait pas le même fichier. Trouvé
             * à l'audit du 20 décembre (aller-retour enregistrer, relire,
             * réenregistrer), après « set the sharedText » à true puis false.
             * Rien ne change pour qui lit la pile : pas d'entrée, c'est déjà
             * un texte vide — et les styles d'un texte vide ne portent sur
             * rien. */
            if (!c->bgtexts[j].text || !c->bgtexts[j].text[0]) continue;
            fprintf(f, "bgtext %d\n", c->bgtexts[j].field_id);
            put_block(f, "bgtextdata", c->bgtexts[j].text);
            /* le style suit le texte : un champ de fond non partagé a un
               style par carte, exactement comme il a un texte par carte */
            put_runs(f, "bgrun", &c->bgtexts[j].runs);
        }
        for (int j = 0; j < c->nparts; j++) put_part(f, c->parts[j]);
        fprintf(f, "end card\n\n");
    }

    /* LA SIGNATURE DE FIN, ET CE QU'ELLE SEULE PEUT DIRE.
     *
     * Le format écrit l'en-tête, puis les fonds, puis les cartes — et rien ne
     * certifiait que la dernière carte écrite était RÉELLEMENT la dernière. Un
     * fichier coupé juste après un « end card » parfaitement valide se relisait
     * donc comme une pile complète, amputée de tout ce qui suivait, et
     * l'utilisateur pouvait la réenregistrer par-dessus l'original.
     *
     * Aucune vérification de structure ne peut attraper ce cas : le fichier
     * tronqué est syntaxiquement irréprochable. Il faut une marque, et elle
     * n'a de sens que si l'écrivain la pose toujours — d'où le numéro de
     * format, qui dit au lecteur s'il a le droit de l'exiger. */
    fprintf(f, "end hc-file\n");
}

static int ecrit_pile(Object *stack, const char *path, int adopte)
{
    if (!stack || stack->type != OBJ_STACK || !path) return -1;

    /* Nom temporaire IMPRÉVISIBLE, par mkstemp, et non « <chemin>.tmp ».
     *
     * Le nom fixe avait deux défauts dans un répertoire partagé : il écrasait
     * sans prévenir un fichier qui portait déjà ce nom, et il suffisait d'y
     * poser un lien symbolique pour faire écrire la sauvegarde ailleurs.
     * mkstemp crée le fichier lui-même, en exclusivité, avec un nom que
     * personne ne peut deviner.
     *
     * Il reste dans le MÊME répertoire que la destination : rename() n'est
     * atomique qu'à l'intérieur d'un système de fichiers, et c'est cette
     * atomicité qui garantit qu'une sauvegarde interrompue laisse l'original
     * intact. */
    size_t lp = strlen(path);
    char *tmp = malloc(lp + 12);
    if (!tmp) return -1;
    memcpy(tmp, path, lp);
    memcpy(tmp + lp, ".XXXXXX", 8);

    int fd = mkstemp(tmp);
    if (fd < 0) { free(tmp); return -1; }

    /* LES PERMISSIONS DU FICHIER REMPLACÉ SURVIVENT À LA SAUVEGARDE.
     *
     * mkstemp crée en 0600 — c'est bien ce qu'on veut d'un temporaire, dont
     * personne d'autre n'a à lire le contenu pendant qu'on l'écrit. Mais
     * rename() lui donne ensuite le nom du document, avec ses permissions à
     * lui : une pile en 0644, partagée par un groupe ou publiée par un serveur
     * de fichiers, repassait en 0600 à chaque enregistrement. Mesuré :
     *
     *     avant :  -rw-r--r--
     *     après :  -rw-------
     *
     * Ce n'est pas le contenu de la pile, mais c'est bien le DOCUMENT de
     * l'utilisateur qui change sous lui, sans qu'on le lui dise.
     *
     * On recopie donc le mode de l'original. Pour une pile neuve, il n'y a pas
     * d'original : on prend ce que tout programme prend, 0666 filtré par le
     * umask, plutôt que le 0600 d'un temporaire.
     *
     * Best-effort : un fchmod qui échoue ne doit pas faire échouer une
     * sauvegarde par ailleurs valide — l'utilisateur garderait ses données au
     * prix de ses permissions, jamais l'inverse.
     *
     * Ce que cela NE fait PAS : sous macOS, remplacer le fichier par un
     * nouvel inode perd aussi les ACL et les attributs étendus (étiquettes du
     * Finder comprises). copyfile(3) saurait les reporter ; ce code-là ne
     * peut pas être exercé par la suite, qui tourne sous Linux, et il n'est
     * donc pas écrit ici. */
    {
        struct stat sb;
        if (stat(path, &sb) == 0) {
            if (fchmod(fd, sb.st_mode & 07777) != 0) { /* tant pis */ }
        } else {
            mode_t m = umask(0); umask(m);
            if (fchmod(fd, (mode_t)(0666 & ~m)) != 0) { /* tant pis */ }
        }
    }

    FILE *f = fdopen(fd, "w");
    if (!f) { close(fd); remove(tmp); free(tmp); return -1; }

    /* LE NUMÉRO DE FORMAT, ET POURQUOI IL ARRIVE MAINTENANT.
     *
     * La version 2 écrit les blocs de texte exactement : un « | » par
     * segment, segment vide final compris, si bien qu'un champ relu est
     * identique octet pour octet à ce qu'il était. La version 1 ne le
     * pouvait pas — « abc » et « abc\n » y donnaient le même fichier.
     *
     * Les deux lectures ne sont donc pas interchangeables, et il faut savoir
     * laquelle appliquer. Sans ce numéro, relire un ancien fichier à la
     * nouvelle règle lui retirerait un saut de ligne par bloc : l'ancien
     * écrivain n'écrivait pas le segment vide final, mais l'ancien lecteur en
     * fabriquait un. Le numéro rend le choix explicite plutôt que deviné.
     *
     * Un fichier sans ligne « format » est de la version 1, par construction :
     * elle n'existait pas quand ils ont été écrits. */
    ecrit_contenu(stack, f);

    /* Les deux vérifications comptent : ferror voit ce qui a échoué en
     * cours de route, fclose ce qui a échoué en vidant le dernier bloc.
     *
     * Et le temporaire va JUSQU'AU DISQUE avant de prendre le nom de
     * l'original : sans cela, une coupure de courant juste après rename
     * pouvait laisser le nouveau nom sur des blocs pas encore écrits, et
     * l'ancien fichier déjà décroché (revue 2 de Grok ; non rejoué). */
    int mauvais = ferror(f);
    if (!mauvais && (fflush(f) != 0 || jusqu_au_disque(fileno(f)) != 0))
        mauvais = 1;
    if (fclose(f) != 0) mauvais = 1;

    if (mauvais || rename(tmp, path) != 0) {
        remove(tmp);
        free(tmp);
        return -1;
    }
    free(tmp);
    dossier_jusqu_au_disque(path);
    if (adopte) hc_set_stack_path(stack, path);
    return 0;
}

/* ENREGISTRER, ET COPIER, NE SONT PAS LA MÊME CHOSE.
 *
 * hc_save adoptait le chemin dans tous les cas. Or son appelant le plus
 * fréquent est le rappel save_stack de l'hôte, dont le contrat écrit dans
 * hc_core.h dit exactement le contraire :
 *
 *     « Enregistre une COPIE de la pile sous un autre nom. C'est ce que veut
 *       dire "save stack X as Y" : dupliquer, et non enregistrer les
 *       modifications en cours. »
 *
 * Mesuré : « save this stack as "copie.stack" » déplaçait la pile en mémoire,
 * si bien que « the long name of this stack » changeait de réponse APRÈS une
 * commande censée ne rien changer. Un script qui fait une sauvegarde de
 * sécurité déménageait son propre document.
 *
 * Deux fonctions, donc, et le nom dit laquelle on veut. */
int hc_save(Object *stack, const char *path)
{
    return ecrit_pile(stack, path, 1);
}

int hc_save_copie(Object *stack, const char *path)
{
    return ecrit_pile(stack, path, 0);
}

/* Voir hc_file.h. */
int hc_stack_nom_du_fichier(Object *stack, const char *path)
{
    if (!stack || stack->type != OBJ_STACK || !path) return 0;
    const char *base = strrchr(path, '/');
    base = base ? base + 1 : path;
    size_t n = strlen(base);
    if (n > 6 && !strcasecmp(base + n - 6, ".stack")) n -= 6;
    if (n == 0) return 0;
    if (stack->name && strlen(stack->name) == n && !strncmp(stack->name, base, n)) return 0;
    char *nom = malloc(n + 1);
    if (!nom) { hc_memoire_epuisee("name of a stack"); return 0; }
    memcpy(nom, base, n);
    nom[n] = '\0';
    free(stack->name);
    stack->name = nom;
    return 1;
}

/* L'EMPREINTE D'UNE PILE : pour savoir, à la fermeture, si elle a changé
 * depuis qu'on l'a ouverte ou enregistrée. Demandé par l'utilisatrice le 27
 * novembre, après avoir perdu une carte en fermant une pile modifiée : HC ne
 * demandait rien, et HyperCard, qui enregistrait en continu, n'avait pas à
 * le faire.
 *
 * C'est ce que l'enregistrement écrirait — par le même écrivain,
 * ecrit_contenu —, haché (FNV-1a sur 64 bits). SANS LE DESSIN : il vit dans
 * les calques de l'interface et ne revient au noyau qu'à l'enregistrement,
 * réencodé en PNG, donc avec d'autres octets même sans retouche. L'interface
 * tient pour cela sa propre marque, « on a peint sur cette pile ».
 *
 * Rend 0 si la mémoire manque : l'appelant, faute de mieux, croira la pile
 * modifiée, et posera la question une fois de trop plutôt que de perdre. */
unsigned long long hc_empreinte(Object *stack)
{
    if (!stack || stack->type != OBJ_STACK) return 0;
    char *tampon = NULL;
    size_t taille = 0;
    FILE *f = open_memstream(&tampon, &taille);
    if (!f) return 0;
    g_sans_peinture = 1;
    ecrit_contenu(stack, f);
    g_sans_peinture = 0;
    int mauvais = ferror(f);
    if (fclose(f) != 0) mauvais = 1;
    if (mauvais || !tampon) { free(tampon); return 0; }
    unsigned long long h = 1469598103934665603ULL;
    for (size_t k = 0; k < taille; k++) {
        h ^= (unsigned char)tampon[k];
        h *= 1099511628211ULL;
    }
    free(tampon);
    return h ? h : 1;               /* 0 est réservé à « inconnue » */
}

/* ==================== lecture ==================== */

/* Une ligne, quelle que soit sa longueur.
 *
 * Le lecteur employait « char line[4096] » avec fgets. L'écrivain, lui, ne
 * découpe PAS les lignes de script ni de contenu — seul le base64 de la
 * peinture est tronçonné. Une ligne HyperTalk ou une ligne de champ de plus
 * de 4 093 caractères était donc coupée en deux à la relecture : le premier
 * morceau gardait son « | » et le second, qui ne l'avait pas, était pris pour
 * une ligne parasite et jeté.
 *
 * Mesuré : un champ de 8 000 caractères revenait à 4 093, un script de 5 020
 * à 4 105. Perte de données silencieuse au cycle sauvegarde → relecture, sur
 * le document de l'utilisateur.
 *
 * getline existe sur macOS comme sur Linux, mais exige _POSIX_C_SOURCE 200809
 * ou _GNU_SOURCE selon le compilateur, et ce fichier est en C99 nu. Vingt
 * lignes suffisent, et elles ne dépendent de rien.
 *
 * Le tampon est réemployé d'une ligne à l'autre : il ne grandit que si une
 * ligne l'exige, et se libère à la fin de la lecture. */
typedef struct { char *p; size_t cap; } Ligne;

/* TROIS RÉPONSES, et non deux : une ligne, une fin PROPRE, ou un échec.
 *
 * Cette fonction rendait 0 aussi bien à la fin du fichier qu'en cas d'échec
 * de realloc, et ne regardait pas ferror après fgets. Une pénurie de mémoire
 * ou une erreur d'entrée-sortie au milieu du fichier se lisait donc comme une
 * fin de fichier : hc_load s'arrêtait là, rendait une pile AMPUTÉE, et
 * l'appelant n'avait aucun moyen de le savoir.
 *
 * Le pire enchaînement est celui-là : chargement partiel, l'utilisateur ne
 * voit pas tout de suite ce qui manque, il enregistre, et l'original est
 * remplacé par la version incomplète.
 *
 *    1  une ligne est disponible
 *    0  fin de fichier propre
 *   -1  échec : mémoire ou lecture */
#define LIGNE_ECHEC (-1)
static int ligne_lit(Ligne *l, FILE *f)
{
    if (!l->p) {
        l->cap = 512;
        l->p = malloc(l->cap);
        if (!l->p) { l->cap = 0; return LIGNE_ECHEC; }
    }
    size_t used = 0;
    for (;;) {
        if (used + 1 >= l->cap) {
            size_t nc = l->cap * 2;
            char *np = realloc(l->p, nc);
            if (!np) return LIGNE_ECHEC;   /* l->p reste valide et libérable */
            l->p = np; l->cap = nc;
        }
        if (!fgets(l->p + used, (int)(l->cap - used), f)) {
            /* fgets rend NULL pour la fin comme pour l'erreur : c'est ferror
             * qui les sépare, et lui seul. */
            if (ferror(f)) return LIGNE_ECHEC;
            return used > 0;            /* fin de fichier : ce qu'on tient */
        }
        used += strlen(l->p + used);
        if (used && l->p[used - 1] == '\n') return 1;   /* ligne complète */
        if (feof(f)) return used > 0;                   /* dernière ligne */
    }
}

static void ligne_libere(Ligne *l) { free(l->p); l->p = NULL; l->cap = 0; }


static void rtrim(char *s)
{
    int n = (int)strlen(s);
    while (n > 0 && (s[n-1] == '\n' || s[n-1] == '\r' ||
                     s[n-1] == ' '  || s[n-1] == '\t'))
        s[--n] = '\0';
}

/* La fin de ligne SEULE. Voir l'appel dans hc_load : les espaces de fin
 * appartiennent au texte d'un bloc, la fin de ligne non. */
static void strip_eol(char *s)
{
    int n = (int)strlen(s);
    while (n > 0 && (s[n-1] == '\n' || s[n-1] == '\r')) s[--n] = '\0';
}

static char *ltrim(char *s)
{
    while (*s == ' ' || *s == '\t') s++;
    return s;
}

/* extrait le n-ième littéral entre guillemets de la ligne */
static int get_quoted(const char *line, int which, char *out, int outlen)
{
    int found = 0;
    const char *p = line;
    out[0] = '\0';
    while (*p) {
        if (*p == '"') {
            p++;
            int len = 0;
            int keep = (found == which);
            /* Un guillemet précédé d'une contre-oblique fait partie du nom :
               il ne referme pas la chaîne (voir put_quoted). */
            while (*p && *p != '"') {
                char c = *p;
                /* Les quatre échappements que put_quoted pose. Un échappement
                 * inconnu est rendu tel quel, contre-oblique comprise : une
                 * pile écrite avant ce changement se relit à l'identique. */
                if (c == '\\' && p[1]) {
                    switch (p[1]) {
                    case '"':  c = '"';  p++; break;
                    case '\\': c = '\\'; p++; break;
                    case 'n':  c = '\n'; p++; break;
                    case 'r':  c = '\r'; p++; break;
                    default: break;
                    }
                }
                if (keep && len < outlen - 1) out[len++] = c;
                p++;
            }
            if (keep) { out[len] = '\0'; return 1; }
            found++;
            if (*p == '"') p++;
        } else p++;
    }
    return 0;
}

/* accumulateur de texte pour les blocs « | » */
/* « manque » retient qu'une allocation a échoué pendant la lecture d'un bloc.
 * Le drapeau est COLLANT : une fois posé il ne se retire plus, parce qu'un
 * script ou un texte tronqué est pire qu'un chargement refusé — l'utilisateur
 * réenregistrerait par-dessus l'original sans savoir ce qu'il a perdu. */
typedef struct { char *buf; size_t len, cap; int manque; int nseg; } Acc;

/* ACC_INVARIANT : buf vaut NULL SI ET SEULEMENT SI cap vaut 0 — c'est l'état
 * de départ ({0}) et celui que rend acc_take. Dans cet état, le test de
 * capacité est toujours vrai, et l'on passe par realloc avant tout memcpy ;
 * un realloc raté rend la main avant. Le test « !a->buf » des trois
 * fonctions qui suivent ne peut donc pas se déclencher. Il est là pour que
 * l'analyseur de clang, qui ne relie pas buf et cap, le voie écrit.
 *
 * Un audit extérieur recommandait « if (a->manque || !a->buf) return; » EN
 * TÊTE : buf valant NULL au départ, plus rien ne s'accumulait jamais.
 * Mesuré : deux harnais tombent — ceux qui relisent l'ancien format et la
 * peinture. */

static void acc_line(Acc *a, const char *s)
{
    size_t n = strlen(s);
    if (a->len + n + 2 > a->cap) {
        size_t cap = a->cap ? a->cap * 2 : 256;
        while (cap < a->len + n + 2) cap *= 2;
        char *p = realloc(a->buf, cap);
        if (!p) { a->manque = 1; return; }
        a->buf = p; a->cap = cap;
    }
    if (!a->buf) { a->manque = 1; return; }   /* voir ACC_INVARIANT */
    memcpy(a->buf + a->len, s, n);
    a->len += n;
    a->buf[a->len++] = '\n';
    a->buf[a->len]   = '\0';
}

/* Comme acc_line, mais sans ajouter de saut de ligne : le bloc paint est du
 * base64 découpé à l'écriture, il doit se recoller à l'identique. */
static void acc_join(Acc *a, const char *s)
{
    size_t n = strlen(s);
    if (a->len + n + 2 > a->cap) {
        size_t cap = a->cap ? a->cap * 2 : 256;
        while (cap < a->len + n + 2) cap *= 2;
        char *p = realloc(a->buf, cap);
        if (!p) { a->manque = 1; return; }
        a->buf = p; a->cap = cap;
    }
    if (!a->buf) { a->manque = 1; return; }   /* voir ACC_INVARIANT */
    memcpy(a->buf + a->len, s, n);
    a->len += n;
    a->buf[a->len] = '\0';
}

/* UN SEGMENT DE BLOC, JOINT AUX PRÉCÉDENTS.
 *
 * acc_line, juste au-dessus, ajoute un saut de ligne APRÈS chaque « | ». Un
 * texte relu finissait donc toujours par un saut de ligne, qu'il en eût un ou
 * non : « abc » revenait en « abc\n ». C'est le pendant lecture du défaut que
 * put_block_wrap vient de corriger côté écriture.
 *
 * Ici le saut se pose AVANT le segment, sauf pour le premier : N segments
 * donnent N-1 sauts, et le texte revient exactement tel qu'il est parti.
 *
 * acc_line reste, et sert aux fichiers d'AVANT ce changement : eux n'écrivent
 * pas le segment vide final, et les relire à la nouvelle règle leur retirerait
 * un saut de ligne qu'ils étaient censés avoir. Voir `format_fichier`. */
static void acc_seg(Acc *a, const char *s)
{
    size_t n = strlen(s);
    size_t besoin = a->len + n + 2;
    if (besoin > a->cap) {
        size_t cap = a->cap ? a->cap * 2 : 256;
        while (cap < besoin) cap *= 2;
        char *p = realloc(a->buf, cap);
        if (!p) { a->manque = 1; return; }
        a->buf = p; a->cap = cap;
    }
    if (!a->buf) { a->manque = 1; return; }   /* voir ACC_INVARIANT */
    if (a->nseg++ > 0) a->buf[a->len++] = '\n';
    memcpy(a->buf + a->len, s, n);
    a->len += n;
    a->buf[a->len] = '\0';
}

static char *acc_take(Acc *a)
{
    char *r = a->buf;
    a->buf = NULL; a->len = a->cap = 0; a->nseg = 0;
    return r;
}

/* Ajoute une plage de style à une liste. On écrit directement dans la
 * struct RunList plutôt que de passer par hc_run_add : celui-ci vise la liste
 * « active » (celle de la carte courante pour un champ de fond non partagé),
 * or au chargement il n'y a pas encore de carte courante et c'est une liste
 * précise que l'on veut remplir. Le fichier a été écrit trié et fusionné,
 * donc pas besoin de normaliser. */
/* « s,l,st » (ancienne forme) ou « s,l,st,taille,police ». Le nom de police
 * vient en dernier et court jusqu'au bout de la ligne : il peut donc contenir
 * des espaces (« Times New Roman ») sans qu'on ait à le citer. */
static int parse_run(const char *s, int *start, int *len, int *style,
                     int *size, char *font, int fontlen, int *color)
{
    *size = 0; font[0] = '\0'; *color = HC_COLOR_INHERIT;
    /* LES TROIS PREMIERS CHAMPS SONT LUS BORNÉS, ET LEUR ÉCHEC EST DISTINGUÉ.
     *
     * « %d » est indéfini sur ce qui dépasse un int, et ces deux-là sont des
     * DÉCALAGES dans le texte du champ : une valeur aberrante n'y reste pas
     * cosmétique. hc_entier_lu borne et dit si quelque chose a été lu, ce qui
     * garde la règle d'avant — trois nombres ou rien du tout. */
    {
        char q[3][32]; int lu = 0;
        if (sscanf(s, "%31[^,],%31[^,],%31[^,]", q[0], q[1], q[2]) != 3) return 0;
        *start = hc_entier_lu(q[0], 0, HC_COORD_MAX, 0, &lu);        if (!lu) return 0;
        *len   = hc_entier_lu(q[1], 0, HC_COORD_MAX, 0, &lu);        if (!lu) return 0;
        *style = hc_entier_lu(q[2], HC_STYLE_INHERIT, 0xFFFF, 0, &lu); if (!lu) return 0;
    }

    const char *p = s;
    for (int commas = 0; *p && commas < 3; p++)
        if (*p == ',') commas++;
    if (!*p) return 1;                       /* forme courte : rien de plus */

    /* Même raison qu'ailleurs : hc_entier veut TOUTE la chaîne, on lui donne
     * donc le champ seul et non la fin de la ligne. */
    {
        const char *fin = p;
        while (*fin && *fin != ',') fin++;
        char champ[32];
        size_t l = (size_t)(fin - p);
        if (l >= sizeof champ) l = sizeof champ - 1;
        memcpy(champ, p, l); champ[l] = '\0';
        *size = hc_entier(champ, 0, HC_TEXTE_MAX, 0);
    }
    const char *q = strchr(p, ',');
    if (!q) return 1;                        /* taille sans police */
    q++;

    /* La couleur, s'il y en a une, suit la DERNIÈRE virgule : un nom de police
     * peut contenir des espaces mais jamais de virgule, donc la découpe est
     * sans ambiguïté. Son absence laisse la sentinelle, et les piles écrites
     * avant l'existence de ce champ se relisent sans rien perdre. */
    const char *derniere = strrchr(q, ',');
    int n;
    if (derniere) {
        *color = hc_entier(derniere + 1, HC_COLOR_INHERIT, 0xFFFFFF, HC_COLOR_INHERIT);
        n = (int)(derniere - q);
    } else {
        n = (int)strlen(q);
    }
    while (n > 0 && (q[n-1] == '\n' || q[n-1] == '\r')) n--;
    if (n >= fontlen) n = fontlen - 1;
    if (n < 0) n = 0;
    memcpy(font, q, (size_t)n); font[n] = '\0';
    desechappe(font);
    return 1;
}

/* Rend 0 SI UNE PLAGE A ÉTÉ PERDUE, et l'appelant refuse alors le fichier.
 *
 * Elle rendait void, et une pénurie de mémoire faisait simplement disparaître
 * la plage : le champ revenait avec le bon texte et le mauvais style, sans un
 * mot. Le pire enchaînement est le même que partout ailleurs dans ce lecteur —
 * l'utilisateur ne voit pas tout de suite ce qui manque, il enregistre, et
 * l'original est remplacé par la version appauvrie.
 *
 * Le refus de la plage pour cause de contenu — longueur nulle, plage muette
 * sur tous les attributs — n'est PAS un échec : il n'y avait rien à garder. */
static int add_run(struct RunList *rl, int start, int len, int style,
                   int size, const char *font, int color)
{
    if (!rl || len <= 0 || start < 0) return 1;
    if (style == HC_STYLE_INHERIT && size == 0 && (!font || !*font) &&
        color == HC_COLOR_INHERIT) return 1;
    if (rl->n == rl->cap) {
        int cap = rl->cap ? rl->cap * 2 : 8;
        struct TextRun *v = (struct TextRun *)realloc(rl->v, (size_t)cap * sizeof *v);
        if (!v) return 0;
        rl->v = v; rl->cap = cap;
    }
    rl->v[rl->n].start = start;
    rl->v[rl->n].len   = len;
    rl->v[rl->n].style = style;
    rl->v[rl->n].size  = size;
    rl->v[rl->n].font  = (font && *font) ? dupstr_file(font) : NULL;
    rl->v[rl->n].color = color;
    rl->n++;
    return 1;
}

/* Un chiffre hexadécimal, ou -1. On ne se repose pas sur sscanf : une ligne
 * tronquée ou salie doit interrompre le remplissage sans écrire n'importe
 * quoi dans les 128 octets, et surtout sans déborder. */
static int hexval(int c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

/* Le fond d'identifiant `id`, ou NULL. L'id est unique par construction :
 * hc_set_id garde le compteur au-dessus de tout ce qui a été lu. */
static Object *find_bg_id(Object *stack, int id)
{
    if (id <= 0) return NULL;
    for (int i = 0; i < stack->nparts; i++) {
        Object *o = stack->parts[i];
        if (o->type == OBJ_BACKGROUND && o->id == id) return o;
    }
    return NULL;
}

/* Un mot-clé suivi d'un nombre, cherché HORS des guillemets.
 *
 * Une carte peut s'appeler « backgroundid 7 » : chercher le mot dans la ligne
 * entière trouverait celui-là. On repart donc du dernier guillemet, après quoi
 * il ne reste que les mots-clés. Rend -1 si le mot n'y est pas. */
static int mot_nombre_apres_guillemets(const char *ligne, const char *mot)
{
    const char *fin = strrchr(ligne, '"');
    const char *p = strstr(fin ? fin : ligne, mot);
    if (!p) return -1;
    p += strlen(mot);
    while (*p == ' ' || *p == '\t') p++;
    if (*p < '0' || *p > '9') return -1;
    /* Le mot-clé cherché n'est pas forcément le dernier de la ligne : on ne
     * lit que le champ, pas ce qui le suit. */
    return hc_entier_tete(p, 0, HC_ID_MAX, -1);
}

static Object *find_bg(Object *stack, const char *name)
{
    for (int i = 0; i < stack->nparts; i++) {
        Object *o = stack->parts[i];
        if (o->type == OBJ_BACKGROUND && o->name && strcmp(o->name, name) == 0)
            return o;
    }
    return NULL;
}

Object *hc_load(const char *path)
{
    g_load_erreur[0] = '\0';

    FILE *f = fopen(path, "r");
    if (!f) return NULL;

    Object *stack = NULL;   /* la pile */
    Object *owner = NULL;   /* fond ou carte en cours */
    Object *part  = NULL;   /* bouton ou champ en cours */
    Object *target = NULL;  /* à qui appartient le bloc en cours */

    Ligne lg = { NULL, 0 };
    char nm[256], nm2[256]; (void)nm2;
    Acc acc = {0};
    int in_script = 0, in_contents = 0, in_paint = 0, in_bgtext = 0;
    int in_icon = 0;
    int in_cicon = 0;                    /* dans un bloc « ciconres » */
    int cicon_pos = 0;                   /* pixels déjà lus, 0..HC_ICON_PIXELS */
    struct StackIcon *cur_icon = NULL;   /* icône en cours de remplissage */
    int icon_pos = 0;                    /* octets déjà lus, 0..HC_ICON_BYTES */
    /* un bloc « module » : son nom, ses octets à mesure qu'ils arrivent */
    int in_module = 0;
    char module_nom[256] = "";
    unsigned char *module_o = NULL;
    size_t module_n = 0, module_cap = 0;
    int module_abime = 0;
    /* une palette passe par le même tampon : 0 un module, 1 sa PLTE, 2 sa
     * PICT. La PLTE attend sa PICT, qui la suit toujours. */
    int module_genre = 0, palette_id = 0, palette_abimee = 0;
    char palette_nom[256] = "";
    unsigned char *palette_o = NULL;
    size_t palette_n = 0;
    int bgtext_id = 0;
    int last_bgtext = -1;   /* index de la dernière entrée bgtext créée : les
                               lignes « bgrun » qui suivent s'y rattachent */

    /* La version du format, lue sur la ligne « format N ». Absente : c'est
     * un fichier d'avant ce numéro, donc de la version 1. */
    int format_fichier = 1;
    int format_trop_recent = 0;
    int icon_abimee = 0;
    /* Une seconde ligne « stack » : voir l'en-tête de pile, plus bas. */
    int pile_double = 0;
    /* La signature de fin a-t-elle été vue ? Voir le verdict, tout en bas. */
    int fin_vue = 0;

    int lecture = 0;
    while ((lecture = ligne_lit(&lg, f)) == 1) {
        char *line = lg.p;
        /* NE RETIRER QUE LA FIN DE LIGNE.
         *
         * rtrim enlevait aussi les espaces et les tabulations, y compris sur
         * le CONTENU d'un « | » : un champ valant « abc   » revenait « abc ».
         * La fin de ligne, elle, n'appartient à personne — c'est le fichier
         * qui la met. Les lignes de structure passent par rtrim juste
         * au-dessous, où retirer des blancs de fin est sans conséquence. */
        strip_eol(line);
        char *s = ltrim(line);

        /* --- lignes d'un bloc --- */
        if (in_script || in_contents || in_paint || in_bgtext || in_icon ||
            in_cicon || in_module) {
            if (s[0] == '|') {
                const char *piece = (s[1] == ' ') ? s + 2 : s + 1;
                if (in_module) {
                    /* Des paires hexadécimales, toutes : UN MODULE ABÎMÉ
                     * REFUSE LE FICHIER, comme une icône — un code amputé
                     * n'est pas un code plus court. */
                    for (const char *p = piece; p[0]; p += 2) {
                        int hi = p[1] ? hexval((unsigned char)p[0]) : -1;
                        int lo = p[1] ? hexval((unsigned char)p[1]) : -1;
                        if (hi < 0 || lo < 0
                            || module_n >= (module_genre ? HC_PALETTE_OCTETS_MAX
                                                         : HC_MODULE_OCTETS_MAX)) {
                            if (module_genre) palette_abimee = 1;
                            else              module_abime = 1;
                            break;
                        }
                        if (module_n == module_cap) {
                            size_t cap = module_cap ? module_cap * 2 : 4096;
                            unsigned char *v = realloc(module_o, cap);
                            if (!v) { acc.manque = 1; break; }
                            module_o = v;
                            module_cap = cap;
                        }
                        module_o[module_n++] = (unsigned char)(hi * 16 + lo);
                    }
                    continue;
                }
                if (in_cicon) {
                    /* Deux formes de ligne : une entrée de palette, ou une
                     * ligne de pixels.
                     *
                     * UNE LIGNE ABÎMÉE REFUSE LE FICHIER, comme pour iconres.
                     * Une icône complétée de zéros revient à moitié en
                     * silence, et on a décidé une fois pour toutes que ça
                     * n'était pas acceptable pour une image. */
                    if (piece[0] == 'c' && piece[1] == ' ') {
                        int idx = 0, r = 0, v = 0, b = 0;
                        if (sscanf(piece + 2, "%d %2x%2x%2x", &idx, &r, &v, &b) != 4 ||
                            idx < 1 || idx >= HC_ICON_COULEURS_MAX) {
                            icon_abimee = 1;
                            continue;
                        }
                        if (cur_icon) {
                            struct HcIconCouleur *c = hc_icon_couleur_cree(cur_icon);
                            if (!c) { acc.manque = 1; continue; }
                            c->palette[idx][0] = (unsigned char)r;
                            c->palette[idx][1] = (unsigned char)v;
                            c->palette[idx][2] = (unsigned char)b;
                            /* La palette monte jusqu'au plus grand index vu :
                             * un fichier qui saute une entrée garde un trou
                             * noir plutôt que de décaler tout ce qui suit. */
                            if (idx >= c->ncouleurs) c->ncouleurs = idx + 1;
                        }
                        continue;
                    }
                    for (const char *p = piece; p[0]; p += 2) {
                        int hi = p[1] ? hexval((unsigned char)p[0]) : -1;
                        int lo = p[1] ? hexval((unsigned char)p[1]) : -1;
                        if (hi < 0 || lo < 0 || cicon_pos >= HC_ICON_PIXELS) {
                            icon_abimee = 1; break;
                        }
                        /* UN INDEX HORS DE LA PALETTE REFUSE L'ICÔNE.
                         *
                         * put_cicon écrit la palette AVANT les pixels, et son
                         * commentaire en donnait la raison : « le relecteur
                         * peut ainsi vérifier qu'un index désigne une couleur
                         * connue ». Le relecteur ne le vérifiait pas. Un pixel
                         * « FF » dans une palette de quatre passait : la
                         * silhouette le comptait comme encre, l'éditeur comme
                         * transparent, et les deux vérités divergeaient. La
                         * même faute que hc_icon_pixel_pose, signalée par un
                         * audit extérieur ; celle-ci est son site jumeau. */
                        int idx = hi * 16 + lo;
                        if (cur_icon && cur_icon->couleur &&
                            idx >= cur_icon->couleur->ncouleurs) {
                            icon_abimee = 1; break;
                        }
                        if (cur_icon && cur_icon->couleur)
                            cur_icon->couleur->pixels[cicon_pos] =
                                (unsigned char)idx;
                        cicon_pos++;
                    }
                    continue;
                }
                if (in_icon) {
                    /* Paires de chiffres hexadécimaux. On s'arrête au premier
                     * caractère qui n'en est pas un, et de toute façon à
                     * HC_ICON_BYTES : une ligne trop longue ne déborde pas. */
                    for (const char *p = piece; p[0]; p += 2) {
                        int hi = p[1] ? hexval((unsigned char)p[0]) : -1;
                        int lo = p[1] ? hexval((unsigned char)p[1]) : -1;
                        /* UNE ICÔNE ABÎMÉE REFUSE LE FICHIER, elle ne se
                         * complète pas de zéros.
                         *
                         * On s'arrêtait au premier caractère qui n'était pas
                         * hexadécimal, et les octets manquants restaient nuls :
                         * l'icône revenait à moitié, en silence. C'était
                         * revendiqué, et ça ne l'est plus — le lecteur refuse
                         * une pile dont un texte a été amputé, il n'y a aucune
                         * raison d'accepter une image qui l'est.
                         *
                         * Un chiffre isolé en fin de ligne compte aussi : une
                         * paire coupée en deux n'est pas un octet. */
                        if (hi < 0 || lo < 0 || icon_pos >= HC_ICON_BYTES) {
                            icon_abimee = 1; break;
                        }
                        if (cur_icon) cur_icon->bits[icon_pos] = (unsigned char)(hi * 16 + lo);
                        icon_pos++;
                    }
                }
                else if (in_paint) acc_join(&acc, piece);   /* base64 : recoller */
                /* Version 2 : les segments se joignent entre eux, et le texte
                 * revient exact. Version 1 : un saut après chaque « | », comme
                 * l'ancien lecteur — ces fichiers-là n'ont pas de segment vide
                 * final à joindre. */
                else if (format_fichier >= 2) acc_seg(&acc, piece);
                else                          acc_line(&acc, piece);
                continue;
            }
            /* Hors « | », la ligne est structurelle : ses blancs de fin ne
             * veulent rien dire, et « end script » doit se reconnaître même
             * suivi d'une espace. */
            rtrim(s);
            if (strcmp(s, "end module") == 0) {
                /* Posé SANS vérification (hc_module_pose) : une pile garde
                 * son module même si cette version de HC le refuserait. Il
                 * le dira à son premier appel. */
                if (!module_abime && module_n && stack
                    && hc_module_pose(stack, module_nom, module_o,
                                      module_n) < 0)
                    acc.manque = 1;
                if (!module_n) module_abime = 1;
                in_module = 0;
                module_n = 0;
                continue;
            }
            if (in_module && strcmp(s, "end plteres") == 0) {
                /* Le tampon change de main : la PICT en prendra un neuf. */
                free(palette_o);
                palette_o = module_o;
                palette_n = module_n;
                if (module_genre != 1 || !module_n) palette_abimee = 1;
                module_o = NULL;
                module_n = module_cap = 0;
                in_module = 0;
                continue;
            }
            if (in_module && strcmp(s, "end plteimage") == 0) {
                if (module_genre != 2 || !palette_o) palette_abimee = 1;
                else if (stack && hc_palette_pose(stack, palette_nom, palette_id,
                                                  palette_o, palette_n,
                                                  module_o, module_n) < 0)
                    acc.manque = 1;
                free(palette_o);
                palette_o = NULL;
                palette_n = 0;
                in_module = 0;
                module_n = 0;
                continue;
            }
            if (strcmp(s, "end ciconres") == 0) {
                /* Les mille vingt-quatre pixels, tous. Et la silhouette se
                 * redérive ICI : le bloc « iconres » qui précède a posé des
                 * bits, mais ce sont les pixels en couleur qui font foi dès
                 * qu'il y en a. Sans cette ligne, une icône dont on aurait
                 * modifié la couleur à la main dans le fichier garderait
                 * l'ancienne silhouette. */
                if (cicon_pos != HC_ICON_PIXELS) icon_abimee = 1;
                else if (cur_icon) hc_icon_silhouette(cur_icon);
                in_cicon = 0; cur_icon = NULL; cicon_pos = 0;
                continue;
            }
            if (strcmp(s, "end iconres") == 0) {
                /* Les 128 octets d'une icône, tous, ou le fichier est refusé.
                 * Un bloc qui s'arrête plus tôt donnait une image complétée de
                 * zéros — une corruption graphique silencieuse. */
                if (icon_pos != HC_ICON_BYTES) icon_abimee = 1;
                in_icon = 0; cur_icon = NULL; icon_pos = 0;
                continue;
            }
            if (strcmp(s, "end script") == 0) {
                char *t = acc_take(&acc);
                if (target && t) hc_set_script(target, t);
                free(t);
                in_script = 0;
                continue;
            }
            if (strcmp(s, "end contents") == 0) {
                char *t = acc_take(&acc);
                if (target && (target->type == OBJ_FIELD || target->type == OBJ_BUTTON)) {
                    free(target->contents);
                    target->contents = t ? t : NULL;
                } else free(t);
                in_contents = 0;
                continue;
            }
            if (strcmp(s, "end bgtextdata") == 0) {
                char *t = acc_take(&acc);
                if (owner && owner->type == OBJ_CARD && bgtext_id) {
                    if (owner->nbgtexts == owner->capbgtexts) {
                        int cap = owner->capbgtexts ? owner->capbgtexts * 2 : 4;
                        struct BgText *bp = realloc(owner->bgtexts, (size_t)cap * sizeof *bp);
                        if (bp) { owner->bgtexts = bp; owner->capbgtexts = cap; }
                        /* L'agrandissement échoué faisait disparaître TOUT le
                         * texte de fond de cette carte sur cette carte-là, et
                         * `free(t)` en dessous jetait les octets. Le texte d'un
                         * champ de fond est du contenu utilisateur, pas un
                         * réglage : on refuse le fichier. */
                        else acc.manque = 1;
                    }
                    if (owner->nbgtexts < owner->capbgtexts) {
                        struct BgText *e = &owner->bgtexts[owner->nbgtexts];
                        e->field_id = bgtext_id;
                        e->text = t ? t : dupstr_file("");
                        /* realloc rend de la mémoire non initialisée : sans ce
                           nettoyage, la liste de plages part sur un pointeur
                           bidon et hc_free y passe. */
                        memset(&e->runs, 0, sizeof e->runs);
                        last_bgtext = owner->nbgtexts;
                        owner->nbgtexts++;
                        t = NULL;
                    }
                }
                free(t);
                in_bgtext = 0;
                continue;
            }
            if (strcmp(s, "end paint") == 0) {
                char *t = acc_take(&acc);
                if (target && (target->type == OBJ_CARD || target->type == OBJ_BACKGROUND)) {
                    free(target->paint);
                    target->paint = t ? t : NULL;
                } else free(t);
                in_paint = 0;
                continue;
            }
            continue;   /* ligne parasite dans un bloc : ignorée */
        }

        rtrim(s);
        if (!*s || (s[0] == '-' && s[1] == '-')) continue;   /* vide / commentaire */

        if (strncmp(s, "format ", 7) == 0) {
            /* UN FORMAT PLUS RÉCENT SE REFUSE, IL NE S'IMPROVISE PAS.
             *
             * Tout numéro positif était accepté, et tout ce qui valait deux ou
             * plus empruntait les règles de la version 2. Le jour où une
             * version 3 existe, un binaire d'aujourd'hui l'ouvrirait donc
             * comme s'il la connaissait, au lieu de dire qu'il ne la connaît
             * pas — et l'enregistrement suivant écraserait l'original avec ce
             * qu'il en aura compris. C'est la seule incompatibilité vraiment
             * coûteuse : celle qui ne se voit pas.
             *
             * Le numéro de version n'a d'intérêt que si le lecteur s'en sert
             * pour REFUSER. */
            int v = hc_entier(s + 7, 0, HC_ID_MAX, 0);
            if (v > HC_FORMAT_MAX) { format_trop_recent = v; break; }
            if (v > 0) format_fichier = v;
            continue;
        }

        /* --- ouverture de blocs texte --- */
        if (strcmp(s, "script") == 0)   { in_script = 1;   continue; }
        if (strcmp(s, "contents") == 0) { in_contents = 1; continue; }
        if (strcmp(s, "paint") == 0)    { in_paint = 1;    continue; }
        /* Allumage d'un bouton de fond non partagé, sur CETTE carte.
         * `owner` désigne le fond ou la carte en cours : on vérifie donc que
         * c'est bien une carte, un fond n'ayant pas de table d'allumage. */
        if (strncmp(s, "bghilite ", 9) == 0 && owner && owner->type == OBJ_CARD) {
            int bid = hc_id(s + 9);
            if (bid) hc_set_hilite_raw(owner, bid, 1);
            continue;
        }
        if (strncmp(s, "bgtext ", 7) == 0) { bgtext_id = hc_id(s + 7); continue; }
        if (strcmp(s, "bgtextdata") == 0)  { in_bgtext = 1; continue; }

        /* --- icône de pile ---
         * L'en-tête porte le numéro puis le nom : iconres 20554 "Terminator".
         * L'entrée est créée vide, les lignes « | » la remplissent ; une icône
         * dont le bloc serait tronqué garde donc ses octets manquants à zéro
         * plutôt que de disparaître. */
        /* --- icône de pile EN COULEUR ---
         * Le bloc suit celui de « iconres » et porte le même numéro : il
         * retrouve donc l'entrée déjà créée et lui ajoute ses couleurs. S'il
         * arrivait seul — fichier écrit à la main —, l'entrée se crée ici, et
         * sa silhouette sera dérivée à la fermeture du bloc. */
        if (strncmp(s, "ciconres ", 9) == 0 && stack) {
            int iid = hc_entier_tete(s + 9, -HC_ID_MAX, HC_ID_MAX, 0);
            if (!get_quoted(s, 0, nm, sizeof nm)) nm[0] = 0;
            cur_icon = hc_icon_add(stack, iid, nm);
            if (cur_icon && !hc_icon_couleur_cree(cur_icon)) acc.manque = 1;
            cicon_pos = 0;
            in_cicon  = 1;
            continue;
        }

        if (strncmp(s, "module ", 7) == 0 && stack && !owner) {
            if (!get_quoted(s, 0, module_nom, sizeof module_nom)
                || !module_nom[0])
                module_abime = 1;
            module_n = 0;
            module_genre = 0;
            in_module = 1;
            continue;
        }
        if (strncmp(s, "plteres ", 8) == 0 && stack && !owner) {
            palette_id = (int)strtol(s + 8, NULL, 10);
            if (!get_quoted(s, 0, palette_nom, sizeof palette_nom) || !palette_nom[0])
                palette_abimee = 1;
            module_n = 0;
            module_genre = 1;
            in_module = 1;
            continue;
        }
        if (strcmp(s, "plteimage") == 0 && stack && !owner) {
            module_n = 0;
            module_genre = 2;
            in_module = 1;
            continue;
        }

        if (strncmp(s, "iconres ", 8) == 0 && stack) {
            /* Le nom SUIT le numéro sur cette ligne : hc_entier, qui veut
             * toute la chaîne, rendait donc 0 pour toutes les icônes. */
            int iid = hc_entier_tete(s + 8, -HC_ID_MAX, HC_ID_MAX, 0);
            if (!get_quoted(s, 0, nm, sizeof nm)) nm[0] = 0;
            cur_icon = hc_icon_add(stack, iid, nm);
            icon_pos = 0;
            in_icon  = 1;
            continue;
        }

        /* --- plages de style --- */
        if (strncmp(s, "run ", 4) == 0) {
            int a, b, c, sz, co; char fn[128];
            if (part && part->type == OBJ_FIELD &&
                parse_run(s + 4, &a, &b, &c, &sz, fn, sizeof fn, &co) &&
                !add_run(&part->runs, a, b, c, sz, fn, co))
                acc.manque = 1;   /* une plage perdue = fichier refusé */
            continue;
        }
        if (strncmp(s, "bgrun ", 6) == 0) {
            int a, b, c, sz, co; char fn[128];
            if (owner && owner->type == OBJ_CARD &&
                last_bgtext >= 0 && last_bgtext < owner->nbgtexts &&
                parse_run(s + 6, &a, &b, &c, &sz, fn, sizeof fn, &co) &&
                !add_run(&owner->bgtexts[last_bgtext].runs, a, b, c, sz, fn, co))
                acc.manque = 1;
            continue;
        }

        /* --- en-têtes d'objets --- */
        if (strncmp(s, "stack ", 6) == 0) {
            /* UNE SECONDE PILE DANS LE MÊME FICHIER EST UN FICHIER ABÎMÉ.
             *
             * hc_save n'en écrit jamais qu'une. Une seconde ligne « stack »
             * écrasait le pointeur : la première pile, ses fonds et ses
             * cartes partaient dans la nature — trouvé par le fuzzing, fuite
             * à chaque fois — et les « button » qui suivaient s'attachaient
             * encore à une carte de l'ANCIENNE pile, que rien ne rendrait.
             * Deviner laquelle des deux l'utilisateur voulait ouvrir n'est
             * pas notre affaire : on refuse, avec un motif. */
            if (stack) { pile_double = 1; break; }
            get_quoted(s, 0, nm, sizeof nm);
            stack = hc_new_stack(nm);
            target = stack;
            continue;
        }
        if (!stack) continue;   /* rien avant la pile */

        if (strncmp(s, "size ", 5) == 0) {
            /* Même raison qu'au « rect » plus bas : « %d » est indéfini sur ce
             * qui dépasse un int, et une pile de deux milliards de points de
             * large n'est de toute façon pas une taille. */
            char q[2][32];
            if (sscanf(s + 5, "%31[^,],%31s", q[0], q[1]) == 2) {
                stack->w = hc_coord(q[0], stack->w);
                stack->h = hc_coord(q[1], stack->h);
            }
            continue;
        }
        if (strncmp(s, "background ", 11) == 0) {
            get_quoted(s, 0, nm, sizeof nm);
            owner = hc_new_background(stack, nm);
            target = owner;
            continue;
        }
        if (strncmp(s, "card ", 5) == 0) {
            get_quoted(s, 0, nm, sizeof nm);
            Object *bg = NULL;
            /* L'ID D'ABORD : il est sans ambiguïté. Le nom ne sert plus que de
             * repli, pour les fichiers écrits avant que l'id soit noté — et
             * pour un fichier dont l'id désignerait un fond absent, où le nom
             * reste la meilleure indication disponible. */
            int bgid = mot_nombre_apres_guillemets(s, "backgroundid");
            if (bgid > 0) bg = find_bg_id(stack, bgid);
            if (!bg && get_quoted(s, 1, nm2, sizeof nm2)) bg = find_bg(stack, nm2);
            owner = hc_new_card(stack, bg, nm);
            target = owner;
            last_bgtext = -1;
            continue;
        }
        if (strncmp(s, "button ", 7) == 0 && owner) {
            get_quoted(s, 0, nm, sizeof nm);
            part = hc_new_button(owner, nm);
            target = part;
            continue;
        }
        if (strncmp(s, "field ", 6) == 0 && owner) {
            get_quoted(s, 0, nm, sizeof nm);
            part = hc_new_field(owner, nm);
            target = part;
            continue;
        }
        if (strcmp(s, "hidden") == 0) {
            if (target) target->visible = 0;
            continue;
        }
        if (strcmp(s, "hilite") == 0) {
            if (target) target->hilite = 1;
            continue;
        }
        if (strcmp(s, "marked") == 0) {
            if (target) target->marked = 1;
            continue;
        }
        if (strcmp(s, "autohilite") == 0) {
            if (target) target->autohilite = 1;
            continue;
        }
        if (strncmp(s, "textheight ", 11) == 0 && part) {
            part->textheight = hc_entier(s + 11, 0, HC_TEXTE_MAX, part->textheight);
            continue;
        }
        if (strncmp(s, "textsize ", 9) == 0 && part) {
            part->textsize = hc_entier(s + 9, 0, HC_TEXTE_MAX, part->textsize);
            continue;
        }
        if (strncmp(s, "icon ", 5) == 0 && part) {
            part->icon = hc_entier(s + 5, -HC_ID_MAX, HC_ID_MAX, part->icon);
            continue;
        }
        if (strncmp(s, "family ", 7) == 0 && part) {
            /* Bornée à la lecture comme à l'écriture par script : un fichier
             * portant « family 99 » donnerait un groupe fantôme qu'aucune
             * commande ne peut créer. Hors bornes, on garde le défaut. */
            part->family = hc_entier(s + 7, 0, 15, part->family);
            continue;
        }
        /* L'extension : voir put_part. Une couleur illisible ou négative est
         * IGNORÉE : la lire comme 0 la posait en noir — mesuré, « backcolor
         * zz » rendait un bouton noir. Une ligne de sommets abîmée est ignorée
         * en entier. Un CHAMP porte depuis le 12 octobre son fond et son
         * cadre, avec leur opacité ; ni hiliteColor ni sommets : voir
         * couleur_objet (hc_core.c). */
        if (strncmp(s, "backcolor ", 10) == 0 && part) {
            int v = hc_entier(s + 10, -1, 0xFFFFFF, -1);
            if ((part->type == OBJ_BUTTON || part->type == OBJ_FIELD) && v >= 0)
                part->backcolor = HC_COUL_POSEE | v;
            continue;
        }
        if (strncmp(s, "forecolor ", 10) == 0 && part) {
            int v = hc_entier(s + 10, -1, 0xFFFFFF, -1);
            if ((part->type == OBJ_BUTTON || part->type == OBJ_FIELD) && v >= 0)
                part->forecolor = HC_COUL_POSEE | v;
            continue;
        }
        if (strncmp(s, "hilitecolor ", 12) == 0 && part) {
            int v = hc_entier(s + 12, -1, 0xFFFFFF, -1);
            if (part->type == OBJ_BUTTON && v >= 0)
                part->hilitecolor = HC_COUL_POSEE | v;
            continue;
        }
        /* L'opacité : 0 à 254 se pose ; 255, illisible ou hors bornes, rien. */
        if (strncmp(s, "backalpha ", 10) == 0 && part) {
            int v = hc_entier(s + 10, -1, 255, -1);
            if ((part->type == OBJ_BUTTON || part->type == OBJ_FIELD) && v >= 0 && v < 255)
                part->backalpha = HC_ALPHA_POSE | v;
            continue;
        }
        if (strncmp(s, "forealpha ", 10) == 0 && part) {
            int v = hc_entier(s + 10, -1, 255, -1);
            if ((part->type == OBJ_BUTTON || part->type == OBJ_FIELD) && v >= 0 && v < 255)
                part->forealpha = HC_ALPHA_POSE | v;
            continue;
        }
        if (strncmp(s, "hilitealpha ", 12) == 0 && part) {
            int v = hc_entier(s + 12, -1, 255, -1);
            if (part->type == OBJ_BUTTON && v >= 0 && v < 255)
                part->hilitealpha = HC_ALPHA_POSE | v;
            continue;
        }
        if (strncmp(s, "points ", 7) == 0 && part) {
            if (part->type == OBJ_BUTTON) lit_sommets(part, s + 7);
            continue;
        }
        if (strcmp(s, "playernobar") == 0 && part) { part->player_sans_barre = 1; continue; }
        if (strcmp(s, "playerloop") == 0 && part)  { part->player_boucle = 1;     continue; }
        if (strncmp(s, "sliderthumb ", 12) == 0 && part) {
            char *fin;
            double v = strtod(s + 12, &fin);
            if (part->type == OBJ_BUTTON && fin != s + 12 && v == v && v > -1e13 && v < 1e13) {
                part->slider_val = v;
                part->slider_pose = 1;
            }
            continue;
        }
        if (strncmp(s, "titlewidth ", 11) == 0 && part) {
            part->titlewidth = hc_entier(s + 11, 0, HC_TEXTE_MAX, part->titlewidth);
            continue;
        }
        if (strncmp(s, "selectedline ", 13) == 0 && part) {
            part->selectedline = hc_entier(s + 13, 0, HC_COORD_MAX, part->selectedline);
            continue;
        }
        if (strcmp(s, "locktext") == 0 && part)       { part->locktext = 1; continue; }
        if (strcmp(s, "widemargins") == 0 && part)    { part->wide_margins = 1; continue; }
        if (strcmp(s, "marked") == 0 && target)        { target->marked = 1; continue; }
        if (strcmp(s, "autoselect") == 0 && part)     { part->auto_select = 1; continue; }
        if (strcmp(s, "multiplelines") == 0 && part)  { part->multiple_lines = 1; continue; }
        if (strcmp(s, "dontwrap") == 0 && part)       { part->dont_wrap = 1; continue; }
        if (strncmp(s, "textalign ", 10) == 0 && part) { part->text_align = hc_entier(s + 10, 0, 2, part->text_align); continue; }
        if (strcmp(s, "fixedlineheight") == 0 && part) { part->fixed_lh = 1; continue; }
        if (strcmp(s, "showlines") == 0 && part)      { part->show_lines = 1; continue; }
        if (strcmp(s, "autotab") == 0 && part)        { part->auto_tab = 1; continue; }
        /* Sur « target » et non « part » : ces deux-là valent pour un champ,
         * une carte ou un fond, et target est justement la cible du bloc en
         * cours, quelle qu'elle soit. */
        if (strcmp(s, "dontsearch") == 0 && target)   { target->dont_search = 1; continue; }
        if (strcmp(s, "cantdelete") == 0 && target)   { target->cant_delete = 1; continue; }
        if (strcmp(s, "cantmodify") == 0 && target && target->type == OBJ_STACK) {
            target->cant_modify = 1; continue;
        }
        if (strcmp(s, "cantabort") == 0 && target && target->type == OBJ_STACK) {
            target->cant_abort = 1; continue;
        }
        /* « hidepict » N'EST PAS UN MOT DE HYPERTALK, et il ne faut pas le lire
         * comme tel : c'est un marqueur de NOTRE format de fichier, comme
         * « cantdelete » et « dontsearch » juste au-dessus. Aucun script n'écrit
         * jamais ce mot ; côté script il n'y a que la propriété « showPict ».
         *
         * Et c'est « hidepict » qui s'écrit plutôt que « showpict », parce que la
         * peinture se montre PAR DÉFAUT : c'est donc son absence qui est l'état
         * normal, et le marqueur ne coûte une ligne que dans le cas rare. C'est
         * aussi ce qui fait qu'une pile enregistrée avant l'existence de cette
         * propriété se relit en montrant son dessin. */
        if (strcmp(s, "hidepict") == 0 && target)    { target->show_pict = 0; continue; }
        if (strcmp(s, "sharedtext") == 0 && part)     { part->shared_text = 1; continue; }
        if (strncmp(s, "textfont ", 9) == 0 && part) {
            free(part->textfont);
            part->textfont = dupstr_file(s + 9);
            desechappe(part->textfont);
            continue;
        }
        if (strncmp(s, "textstyle ", 10) == 0 && part) {
            part->textstyle = hc_entier(s + 10, 0, 0xFFFF, part->textstyle);
            continue;
        }
        if (strncmp(s, "id ", 3) == 0 && target) {
            hc_set_id(target, hc_id(s + 3));
            continue;
        }
        if (strncmp(s, "scroll ", 7) == 0 && part) {
            part->scroll = hc_entier(s + 7, 0, HC_COORD_MAX, part->scroll);
            continue;
        }
        if (strcmp(s, "hidename") == 0 && part) {
            part->showname = 0;
            continue;
        }
        if (strcmp(s, "disabled") == 0 && part) {
            part->enabled = 0;
            continue;
        }
        if (strcmp(s, "unsharedhilite") == 0 && part) {
            part->shared_hilite = 0;
            continue;
        }
        if (strncmp(s, "rect ", 5) == 0 && part) {
            /* LES QUATRE NOMBRES SONT BORNÉS AVANT D'ÊTRE SOUSTRAITS.
             *
             * « %d » accepte tout ce qui tient dans un int, et la soustraction
             * qui suit débordait : « rect -2147483648,0,2147483647,10 » donnait
             * une largeur de -1. Un fichier n'a pas besoin d'être malveillant
             * pour en arriver là — un enregistrement fait après un calcul qui a
             * dérapé suffit.
             *
             * On lit chaque nombre par hc_coord, qui borne à un million de
             * points : mille fois la largeur d'une carte, et assez loin du bord
             * d'un int pour que la soustraction ne puisse plus déborder. Un
             * nombre hors bornes vaut zéro, et le rectangle reste lisible. */
            char q[4][32];
            if (sscanf(s + 5, "%31[^,],%31[^,],%31[^,],%31s",
                       q[0], q[1], q[2], q[3]) == 4) {
                int a = hc_coord(q[0], 0), b = hc_coord(q[1], 0);
                int c = hc_coord(q[2], 0), d = hc_coord(q[3], 0);
                part->x = a; part->y = b; part->w = c - a; part->h = d - b;
            }
            continue;
        }
        if (strncmp(s, "style ", 6) == 0 && part) {
            get_quoted(s, 0, nm, sizeof nm);
            free(part->style);
            part->style = nm[0] ? dupstr_file(nm) : NULL;
            continue;
        }

        /* --- fermetures --- */
        if (strcmp(s, "end button") == 0 || strcmp(s, "end field") == 0) {
            part = NULL; target = owner; continue;
        }
        if (strcmp(s, "end card") == 0 || strcmp(s, "end background") == 0) {
            /* Fermer la carte ferme aussi la part restée ouverte.
             *
             * Un fichier écrit à la main peut omettre « end field » : la carte
             * se referme quand même, et ce n'est PAS une troncature — l'objet
             * a bien une fin, elle est seulement implicite. Sans cette remise
             * à zéro, le contrôle de fin de fichier voyait une part ouverte et
             * refusait un fichier parfaitement lisible. Une coupure réelle au
             * milieu d'une part, elle, laisse part ET owner ouverts, puisque
             * ni l'un ni l'autre « end » n'a été rencontré. */
            part = NULL;
            owner = NULL; target = stack; last_bgtext = -1; continue;
        }
        if (strcmp(s, "end stack") == 0) { target = NULL; continue; }
        if (strcmp(s, "end hc-file") == 0) { fin_vue = 1; continue; }
    }

    free(acc.buf);
    ligne_libere(&lg);
    fclose(f);

    /* TROIS FAÇONS DE LIRE UNE PILE INCOMPLÈTE, UN SEUL VERDICT.
     *
     * Une seule allocation manquée pendant la lecture suffit à refuser toute
     * la pile. C'est brutal, et c'est voulu : rendre une pile où un script ou
     * le texte d'un champ a silencieusement perdu sa fin, c'est offrir à
     * l'utilisateur de l'enregistrer par-dessus l'original.
     *
     * Même verdict quand c'est le LECTEUR DE LIGNES qui a buté : il rend
     * maintenant -1 pour un échec, là où il rendait 0 comme pour une fin de
     * fichier ordinaire. La boucle s'arrêtait alors au même endroit dans les
     * deux cas, et la pile tronquée passait pour complète.
     *
     * Et même verdict, enfin, pour une coupure PROPRE au milieu d'un bloc.
     * « script » ouvre un bloc que « end script » ferme ; idem pour contents,
     * paint, bgtextdata et iconres. Un fichier tranché là se lit sans la
     * moindre erreur : la boucle s'arrête sur une fin de fichier ordinaire, et
     * le texte accumulé — un script amputé de sa moitié, le contenu d'un champ
     * sans sa fin — n'est même jamais posé sur l'objet, faute du « end » qui
     * l'y pose. La pile s'ouvrait donc, l'air complète, avec un script VIDE là
     * où il y en avait un. C'était le seul des trois cas qui restait. */
    int bloc_ouvert = in_script || in_contents || in_paint || in_bgtext ||
                      in_icon || in_cicon || in_module;
    free(module_o);
    if (palette_o) palette_abimee = 1;             /* une PLTE sans sa PICT */
    free(palette_o);

    /* UN OBJET RESTÉ OUVERT EST UNE TRONCATURE, LUI AUSSI.
     *
     * Le test ci-dessus ne regarde que les blocs de texte. Un fichier coupé
     * ENTRE deux objets — après « rect 10,10,100,40 », avant « end button » —
     * n'a aucun bloc ouvert et passait donc pour complet, avec un bouton sans
     * fin et une carte sans fin.
     *
     * À une fin propre, part et owner sont tous deux nuls : « end button »
     * remet part à NULL, « end card » remet owner à NULL. S'ils ne le sont
     * pas, le fichier s'est arrêté au milieu de quelque chose. */
    int objet_ouvert = (part != NULL) || (owner != NULL);

    /* ET LA SIGNATURE DE FIN, pour les fichiers qui savent la porter.
     *
     * C'est la seule chose qui attrape une coupure sur une frontière PROPRE —
     * juste après un « end card » —, où le fichier est syntaxiquement
     * irréprochable et où il manque simplement toutes les cartes suivantes.
     *
     * Exigée de la version 2 seulement : les fichiers d'avant n'en ont pas,
     * et les refuser rendrait illisible tout ce qui a été enregistré jusqu'ici.
     * Ce cas-là reste donc indétectable sur un fichier v1, et c'est une raison
     * de plus pour que les piles repassent par une sauvegarde. */
    int signature_manque = (format_fichier >= 2) && !fin_vue;

    if (format_trop_recent)
        snprintf(g_load_erreur, sizeof g_load_erreur,
                 "This stack is in format %d; this version of HC only knows "
                 "format %d.", format_trop_recent, HC_FORMAT_MAX);
    /* Avant les autres : la lecture s'est arrêtée NET sur la seconde pile, et
     * l'objet resté ouvert qu'on y trouve n'est pas une troncature. */
    else if (pile_double)
        snprintf(g_load_erreur, sizeof g_load_erreur,
                 "This file holds two stacks: it is damaged.");
    else if (acc.manque)
        snprintf(g_load_erreur, sizeof g_load_erreur,
                 "Not enough memory to read this whole stack.");
    else if (lecture == LIGNE_ECHEC)
        snprintf(g_load_erreur, sizeof g_load_erreur,
                 "Read error in the middle of the file.");
    else if (bloc_ouvert || objet_ouvert || signature_manque)
        snprintf(g_load_erreur, sizeof g_load_erreur,
                 "Incomplete file: it stops in the middle of the stack.");
    else if (icon_abimee)
        snprintf(g_load_erreur, sizeof g_load_erreur,
                 "An icon of this stack is incomplete or damaged.");
    else if (module_abime)
        snprintf(g_load_erreur, sizeof g_load_erreur,
                 "A module of this stack is incomplete or damaged.");
    else if (palette_abimee)
        snprintf(g_load_erreur, sizeof g_load_erreur,
                 "A palette of this stack is incomplete or damaged.");

    if (acc.manque || lecture == LIGNE_ECHEC || bloc_ouvert ||
        objet_ouvert || signature_manque || format_trop_recent || icon_abimee ||
        module_abime || palette_abimee || pile_double) {
        if (stack) hc_free(stack);
        return NULL;
    }
    if (!stack)
        snprintf(g_load_erreur, sizeof g_load_erreur,
                 "This file holds no stack.");
    /* Le noyau apprend ICI où la pile habite — « the long name of this stack »
     * en a besoin, et c'est le seul endroit qui le sache à la lecture. */
    else hc_set_stack_path(stack, path);
    return stack;
}

long hc_taille_fichier(const char *chemin)
{
    if (!chemin || !*chemin) return -1;
    struct stat st;
    if (stat(chemin, &st) != 0) return -1;
    return (long)st.st_size;
}
