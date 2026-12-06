/* arkaprout — UN CASSE-BRIQUES À NOUS, NÉ DE « BRIQUES », pour le DMG.
 *
 * Demandé par l'utilisatrice le 30 novembre, quand EtherNet, un testeur
 * sur Mac M5 Max, a demandé un « Arkanoid ». Pas Arkanoid lui-même, dont le
 * nom et les niveaux sont à Taito : un jeu du même genre, avec nos idées.
 * Ce que « Briques » n'avait pas :
 *   · des briques dures, à 2 ou 3 coups, qui pâlissent à chaque coup, et
 *     des incassables ;
 *   · dix murs dessinés, puis on recommence plus vite (cinq le 30
 *     novembre, cinq de plus le 1er décembre) ; chacun peut être fini ;
 *   · des capsules : raquette large, balle lente, vie de plus.
 * Textes du jeu en anglais. Tout vit dans tests/donnees/arkaprout_pile.txt.
 *
 *   arkaprout pile.txt                    le test
 *   arkaprout pile.txt Arka-prout.stack   écrit la pile, pour le DMG
 *
 * Le hasard des capsules a sa graine (« set the randomSeed »), posée ici.
 * NON VÉRIFIÉ ICI : le rendu, les sons, la vitesse réelle — à jouer DANS HC
 * (l'application). */
#include "hc_core.h"
#include "hc_file.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static char g_dernier[512];
static void ma_ligne(HcLineKind k, int d, const char *t)
{
    (void)d;
    if (k == HC_MSG) { snprintf(g_dernier, sizeof g_dernier, "%s", t ? t : ""); }
    else if (k == HC_ERR) printf("   [ERR] %s\n", t);
}

static const char *g_tenues = "";
static const char *glob_lit(const char *nom)
{
    return strcmp(nom, "keysDown") == 0 ? g_tenues : NULL;
}

/* Le clavier de la vraie boucle : rien, puis Échap tenu, avec le code que
 * HC lui donne — 65307, celui de LiveCode (hcv_code_touche, HCview.m). À la
 * lecture FILET, le filet fait ce que ferait Cmd-. : si Échap n'arrête pas
 * la partie, le défaut se lit au lieu de bloquer la suite. */
#define FILET 400
static int g_lectures = 0;
static const char *glob_echap(const char *nom)
{
    if (!strcmp(nom, "mouseClick")) return "false";
    if (strcmp(nom, "keysDown")) return NULL;
    if (++g_lectures == FILET) hc_interrompre();
    return g_lectures >= 20 ? "65307" : "";
}

/* UN CLIC SUR LE BOUTON DE NOUVELLE PARTIE, PENDANT LA PARTIE. Rapporté le 30
 * novembre par EtherNet, sur Arka-prout : le bouton ne répondait pas. Un
 * clic donné pendant qu'un script tourne attend dans la file ; la boucle le
 * voit par « the mouseClick » et, s'il est tombé sur le bouton, arrête la
 * partie pour que le clic lui parvienne. Ici, à la vingtième image, un clic
 * au centre du bouton — une seule fois, comme « the mouseClick ». */
static char g_clic_loc[32];
static int g_clic_donne = 0;
static int g_echap_apres = 0;     /* Échap tenu à partir de cette image, 0 : jamais */
static const char *glob_clic(const char *nom)
{
    if (!strcmp(nom, "clickLoc")) return g_clic_loc;
    if (!strcmp(nom, "mouseClick")) {
        if (g_lectures >= 20 && !g_clic_donne) { g_clic_donne = 1; return "true"; }
        return "false";
    }
    if (strcmp(nom, "keysDown")) return NULL;
    if (++g_lectures == FILET) hc_interrompre();
    return g_echap_apres && g_lectures >= g_echap_apres ? "65307" : "";
}

static char *lire(const char *chemin)
{
    FILE *f = fopen(chemin, "rb");
    if (!f) { perror(chemin); return NULL; }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    char *t = malloc((size_t)n + 1);
    if (!t) { fclose(f); return NULL; }
    if (fread(t, 1, (size_t)n, f) != (size_t)n) { free(t); fclose(f); return NULL; }
    t[n] = 0; fclose(f);
    return t;
}

static Object *g_carte;

static Object *pose_champ(const char *nom, int x, int y, int w, int h, int taille, int style)
{
    Object *f = hc_new_field(g_carte, nom);
    f->x = x; f->y = y; f->w = w; f->h = h;
    f->locktext = 1;
    if (taille) f->textsize = taille;
    f->textstyle = style;
    return f;
}

static Object *pose_bouton(const char *nom, const char *style, int x, int y, int w, int h)
{
    Object *b = hc_new_button(g_carte, nom);
    b->x = x; b->y = y; b->w = w; b->h = h;
    b->showname = 0;
    free(b->style); b->style = strdup(style);
    return b;
}

/* La carte fait 512 × 342. Le terrain, noir, de 10 à 370 ; les briques
 * depuis 11, 40, tous les 36 points en largeur et 14 en hauteur. */
static Object *monte(const char *script)
{
    Object *st = hc_new_stack("Arka-prout");
    hc_register_stack(st);
    Object *bg = hc_new_background(st, "Fond");
    g_carte = hc_new_card(st, bg, "Arka-prout");

    pose_bouton("Cadre", "rectangle", 8, 8, 364, 324);
    for (int r = 0; r < 6; r++)
        for (int c = 0; c < 10; c++) {
            char nom[8];
            snprintf(nom, sizeof nom, "B%d", r * 10 + c + 1);
            pose_bouton(nom, "rectangle", 11 + c * 36, 40 + r * 14, 34, 12);
        }
    pose_bouton("Raquette", "polygon", 0, 0, 50, 8);
    pose_bouton("Balle", "polygon", 0, 0, 8, 8);
    pose_bouton("Capsule", "polygon", 0, 0, 18, 8);

    Object *t = pose_champ("Titre", 382, 14, 124, 56, 18, HC_BOLD);
    hc_set_field_text(t, "ARKA\nPROUT");
    hc_set_field_text(pose_champ("LScore", 382, 76, 50, 20, 12, 0), "Score");
    pose_champ("Score", 434, 76, 72, 20, 12, HC_BOLD);
    hc_set_field_text(pose_champ("LVies", 382, 96, 50, 20, 12, 0), "Lives");
    pose_champ("Vies", 434, 96, 72, 20, 12, HC_BOLD);
    hc_set_field_text(pose_champ("LNiveau", 382, 116, 50, 20, 12, 0), "Level");
    pose_champ("Niveau", 434, 116, 72, 20, 12, HC_BOLD);
    pose_champ("Etat", 382, 140, 124, 36, 11, HC_ITALIC);
    hc_set_field_text(pose_champ("Aide", 382, 178, 124, 112, 10, 0),
        "Q or A / D: move\nZ, W or space: launch\nEsc: stop\n"
        "(arrow keys work too)\n\nCapsules:\nblue: wide paddle\n"
        "green: slow ball\nred: extra life");
    Object *n = pose_bouton("New game", "roundRect", 382, 296, 124, 26);
    n->showname = 1;
    hc_set_script(n, "on mouseUp\n  nouvellePartie\nend mouseUp\n");

    hc_set_script(st, script);
    hc_set_current_card(g_carte);
    return st;
}

static const char *global_txt(const char *nom)
{
    static char b[4096];
    char s[128];
    snprintf(s, sizeof s, "global %s\nput %s", nom, nom);
    g_dernier[0] = 0;
    hc_do(s);
    snprintf(b, sizeof b, "%s", g_dernier);
    return b;
}

static void rapport(void)
{
    g_dernier[0] = 0;
    hc_send(g_carte, "rapport");
    printf("   %s\n", g_dernier);
}

static Object *bouton(const char *nom)
{
    for (int i = 0; i < g_carte->nparts; i++)
        if (g_carte->parts[i]->type == OBJ_BUTTON && !strcmp(g_carte->parts[i]->name, nom))
            return g_carte->parts[i];
    return NULL;
}

static void envoie(const char *msg, const char *arg) { hc_send_arg(g_carte, msg, arg); }

/* Fait avancer la balle jusqu'à ce que la condition change, au plus n fois. */
static int jusqua(const char *globale, const char *valeur_initiale, int n)
{
    int i = 0;
    while (i < n && !strcmp(global_txt(globale), valeur_initiale)) { hc_send(g_carte, "avanceBalle"); i++; }
    return i;
}


/* L'écran et l'état disent-ils la même chose ? 0, ou le numéro du premier
 * désaccord. Une case est vide (0), tient 1 à 3 coups, ou est incassable
 * (9) ; seules les cassables comptent pour finir le mur. */
static int controle(void)
{
    char br[128];
    snprintf(br, sizeof br, "%s", global_txt("gBriques"));
    if (strlen(br) != 60) return 1;
    int cassables = 0;
    for (int k = 0; k < 60; k++) {
        char nom[8]; snprintf(nom, sizeof nom, "B%d", k + 1);
        if (!strchr("01239", br[k])) return 6;
        cassables += br[k] >= '1' && br[k] <= '3';
        if (bouton(nom)->visible != (br[k] != '0')) return 2;
    }
    if (cassables != atoi(global_txt("gReste"))) return 3;
    if (atoi(global_txt("gScore")) % 5) return 4;
    if (strcmp(global_txt("gFini"), "true")) {
        double x = atof(global_txt("gBx")), y = atof(global_txt("gBy"));
        if (x < 10 || x > 370 || y < 10 || y > 340) return 5;
    }
    int capsule = global_txt("gCapsule")[0] != 0;
    if (bouton("Capsule")->visible != capsule) return 7;
    /* La raquette est là où le jeu la croit : centrée sur gPx, en bas. */
    Object *r = bouton("Raquette");
    if (abs(r->x + r->w / 2 - atoi(global_txt("gPx"))) > 1 || r->y < 300) return 8;
    return 0;
}

/* CHAQUE BRIQUE PEUT-ELLE ÊTRE ATTEINTE ? Une case cassable enfermée
 * derrière des incassables rendrait le mur impossible à finir. La balle
 * arrive par en bas ; elle passe d'une case à sa voisine (haut, bas, gauche,
 * droite) si aucune des deux n'est incassable — une cassable finit par
 * céder. Si elle atteint la rangée du haut, l'espace au-dessus du mur est à
 * elle, et toute la rangée du haut aussi. Les fentes de deux points entre
 * les briques ne laissent pas passer une balle de huit : elles ne comptent
 * pas. */
static const char *atteignable(const char *cases)
{
    static char msg[64];
    int vu[60] = {0}, pile[60], n = 0;
    for (int c = 0; c < 10; c++)
        if (cases[50 + c] != '9') { vu[50 + c] = 1; pile[n++] = 50 + c; }
    int haut_ouvert = 0;
    while (n > 0) {
        int k = pile[--n], r = k / 10, c = k % 10;
        if (r == 0 && !haut_ouvert) {
            haut_ouvert = 1;
            for (int cc = 0; cc < 10; cc++)
                if (cases[cc] != '9' && !vu[cc]) { vu[cc] = 1; pile[n++] = cc; }
        }
        static const int dr[] = { -1, 1, 0, 0 }, dc[] = { 0, 0, -1, 1 };
        for (int d = 0; d < 4; d++) {
            int r2 = r + dr[d], c2 = c + dc[d];
            if (r2 < 0 || r2 > 5 || c2 < 0 || c2 > 9) continue;
            int k2 = r2 * 10 + c2;
            if (!vu[k2] && cases[k2] != '9') { vu[k2] = 1; pile[n++] = k2; }
        }
    }
    int enfermees = 0;
    for (int k = 0; k < 60; k++)
        if (cases[k] >= '1' && cases[k] <= '3' && !vu[k]) enfermees++;
    if (enfermees) snprintf(msg, sizeof msg, "%d brique(s) ENFERMÉE(S)", enfermees);
    else snprintf(msg, sizeof msg, "toutes atteignables");
    return msg;
}

/* Le mur n, chargé à la main. */
static void mur(int n)
{
    char s[64];
    snprintf(s, sizeof s, "global gNiveau\nput %d into gNiveau\nnouveauMur", n);
    hc_do(s);
}

static void case_k(int k)
{
    char nom[8]; snprintf(nom, sizeof nom, "B%d", k);
    Object *b = bouton(nom);
    int c = b->backcolor;
    printf("   B%-2d « %c » %s, couleur %d,%d,%d\n", k, global_txt("gBriques")[k - 1],
           b->visible ? "visible" : "cachée", (c >> 16) & 255, (c >> 8) & 255, c & 255);
}

int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "usage: %s pile.txt [Arka-prout.stack]\n", argv[0]); return 2; }
    char *script = lire(argv[1]);
    if (!script) return 2;
    static HcHost h; memset(&h, 0, sizeof h); h.line = ma_ligne; hc_set_host(&h);
    Object *st = monte(script);
    hc_do("set the randomSeed to 1990");

    if (argc > 2) {
        hc_send(g_carte, "openCard");
        if (hc_save(st, argv[2]) != 0) { fprintf(stderr, "impossible d'écrire %s\n", argv[2]); return 1; }
        printf("pile écrite : %s\n", argv[2]);
        hc_free(st); free(script);
        return 0;
    }

    puts("== 1. à l'ouverture, le premier mur ==");
    hc_send(g_carte, "openCard");
    rapport();
    printf("   cases %s\n", global_txt("gBriques"));
    printf("   contrôle : %d\n", controle());

    puts("\n== 1b. une nouvelle partie quand la raquette était déjà à 190 ==");
    envoie("raquetteEn", "190");
    envoie("nouvellePartie", "essai");
    {
        Object *r = bouton("Raquette");
        printf("   raquette : rect %d,%d %dx%d (centre %d) · gPx %s\n", r->x, r->y, r->w, r->h,
               r->x + r->w / 2, global_txt("gPx"));
    }

    puts("\n== 2. la raquette s'arrête aux murs, et la balle posée la suit ==");
    envoie("nouvellePartie", "essai");
    envoie("raquetteEn", "0");
    rapport();
    envoie("raquetteEn", "999");
    rapport();

    puts("\n== 3. lancée, la balle monte et touche une brique ==");
    envoie("nouvellePartie", "essai");
    hc_send(g_carte, "lance");
    printf("   %d images jusqu'au premier coup\n", jusqua("gScore", "0", 400));
    rapport();

    puts("\n== 4. les murs et le plafond renvoient la balle ==");
    hc_do("balleEn 20, 200, -3, -1");
    for (int i = 0; i < 5; i++) hc_send(g_carte, "avanceBalle");
    rapport();
    hc_do("balleEn 360, 200, 3, 1");
    for (int i = 0; i < 5; i++) hc_send(g_carte, "avanceBalle");
    rapport();

    puts("\n== 5. une brique dure pâlit à chaque coup, puis disparaît ==");
    envoie("nouvellePartie", "essai");
    case_k(1);
    for (int i = 0; i < 2; i++) { envoie("casse", "1"); case_k(1); }
    rapport();

    puts("\n== 6. une brique à trois coups ==");
    mur(2);
    case_k(5);
    for (int i = 0; i < 3; i++) { envoie("casse", "5"); case_k(5); }

    puts("\n== 7. l'incassable ne bouge pas ==");
    mur(2);
    case_k(51);
    for (int i = 0; i < 5; i++) envoie("casse", "51");
    case_k(51);
    rapport();
    printf("   contrôle : %d\n", controle());

    puts("\n== 8. les capsules : attrapées, ou perdues ==");
    static const char *types[] = { "large", "lente", "vie" };
    for (int i = 0; i < 3; i++) {
        envoie("nouvellePartie", "essai");
        hc_do("balleEn 100, 100, 0, -3");
        char s[64];
        snprintf(s, sizeof s, "capsuleEn 190, 250, %s", types[i]);
        hc_do(s);
        int n = 0;
        while (global_txt("gCapsule")[0] && n < 100) { hc_send(g_carte, "avanceCapsule"); n++; }
        g_dernier[0] = 0; hc_do("put card field \"Etat\"");
        char etat[64]; snprintf(etat, sizeof etat, "%s", g_dernier);
        printf("   %-6s attrapée en %d images · « %s » · ", types[i], n, etat);
        rapport();
    }
    envoie("nouvellePartie", "essai");
    hc_do("capsuleEn 30, 250, vie");
    {
        int n = 0;
        while (global_txt("gCapsule")[0] && n < 100) { hc_send(g_carte, "avanceCapsule"); n++; }
        printf("   loin de la raquette : perdue en %d images · ", n);
        rapport();
    }

    puts("\n== 9. la raquette large redevient petite à la balle perdue ==");
    envoie("nouvellePartie", "essai");
    envoie("prends", "large");
    rapport();
    hc_do("balleEn 30, 328, 0, 3");
    hc_send(g_carte, "avanceBalle");
    rapport();

    puts("\n== 10. une brique cassée lâche parfois une capsule ==");
    envoie("nouvellePartie", "essai");
    {
        int lachees = 0, cassees = 0;
        for (int k = 60; k >= 11 && cassees < 40; k--) {
            char n[8]; snprintf(n, sizeof n, "%d", k);
            envoie("casse", n);
            cassees++;
            if (global_txt("gCapsule")[0]) {
                lachees++;
                hc_do("global gCapsule\nput empty into gCapsule\nhide button \"Capsule\"");
            }
        }
        printf("   %d briques cassées, %d capsules lâchées · contrôle %d\n",
               cassees, lachees, controle());
    }

    puts("\n== 11. les dix murs, et le onzième recommence le premier ==");
    for (int n = 1; n <= 11; n++) {
        mur(n);
        char cases[128], reste[32];
        snprintf(cases, sizeof cases, "%s", global_txt("gBriques"));
        snprintf(reste, sizeof reste, "%s", global_txt("gReste"));
        printf("   mur %2d : %s · à casser %s · vitesse %s · %s\n", n, cases, reste,
               global_txt("gVit"), atteignable(cases));
    }

    puts("\n== 12. un mur abattu mène au suivant ==");
    envoie("nouvellePartie", "essai");
    for (int k = 1; k <= 60; k++) {
        char n[8]; snprintf(n, sizeof n, "%d", k);
        for (int i = 0; i < 3 && atoi(global_txt("gNiveau")) == 1; i++) {
            char c = global_txt("gBriques")[k - 1];
            if (c == '0' || c == '9') break;
            envoie("casse", n);
        }
        hc_do("global gCapsule\nput empty into gCapsule\nhide button \"Capsule\"");
        if (atoi(global_txt("gNiveau")) > 1) {
            g_dernier[0] = 0; hc_do("put card field \"Etat\"");
            printf("   après la case %d : champ Etat « %s »\n", k, g_dernier);
            break;
        }
    }
    rapport();
    printf("   contrôle %d\n", controle());

    puts("\n== 13. trois balles perdues, et c'est fini ==");
    envoie("nouvellePartie", "essai");
    for (int i = 0; i < 3; i++) {
        hc_do("balleEn 300, 328, 0, 3");
        hc_send(g_carte, "avanceBalle");
    }
    rapport();
    g_dernier[0] = 0; hc_do("put card field \"Etat\""); printf("   champ Etat : %s\n", g_dernier);

    puts("\n== 14. le clavier : Q D Z, espace, ou les flèches, et A W du QWERTY ==");
    h.global_get = glob_lit; hc_set_host(&h);
    envoie("nouvellePartie", "essai");
    static const struct { const char *tenues, *quoi; } tours[] = {
        { "",       "rien de tenu" },
        { "113",    "q : à gauche" },
        { "68",     "D majuscule : à droite" },
        { "65361",  "flèche gauche" },
        { "97",     "a (QWERTY) : à gauche" },
        { "100",    "d : à droite" },
        { "119",    "w (QWERTY) : lance" },
        { "32",     "espace : lance" },
    };
    for (size_t i = 0; i < sizeof tours / sizeof *tours; i++) {
        g_tenues = tours[i].tenues;
        hc_send(g_carte, "clavier");
        g_tenues = "";
        char px[16];
        snprintf(px, sizeof px, "%s", global_txt("gPx"));
        printf("   %s : raquette %s, posée %s\n", tours[i].quoi, px, global_txt("gColle"));
    }

    /* LE ROBOT : il suit la balle, en visant un peu à côté du centre pour
     * varier les angles, et se laisse distraire de temps en temps. Le
     * contrôle à chaque image. */
    puts("\n== 15. un robot joue, et l'écran suit l'état ==");
    {
        unsigned graine = 777;
        int images = 0, defaut = 0, parties = 0, perdues = 0, niveau_max = 1;
        int attrapees = 0;
        while (parties < 3) {
            envoie("nouvellePartie", "essai");
            int decalage = 0, distrait = 0, attente = 30;
            for (int t = 0; t < 15000; t++) {
                graine = graine * 1103515245u + 12345u;
                if (t % 200 == 0) decalage = (int)((graine >> 16) % 31) - 15;
                if (distrait > 0) distrait--;
                else if ((graine >> 8) % 3000 == 0) distrait = 90;
                char px_s[32], bx_s[32];
                snprintf(px_s, sizeof px_s, "%s", global_txt("gPx"));
                snprintf(bx_s, sizeof bx_s, "%s", global_txt("gBx"));
                int px = atoi(px_s), bx = (int)atof(bx_s);
                if (!strcmp(global_txt("gColle"), "true")) {
                    g_tenues = --attente <= 0 ? "32" : "";
                    if (attente <= 0) attente = 30;
                } else if (distrait) {
                    g_tenues = "";
                } else {
                    int cible = bx + decalage;
                    g_tenues = cible < px - 3 ? "113" : cible > px + 3 ? "100" : "";
                }
                int vies_avant = atoi(global_txt("gVies"));
                int capsule_avant = global_txt("gCapsule")[0] != 0;
                hc_send(g_carte, "tour");
                images++;
                if (atoi(global_txt("gVies")) < vies_avant) perdues++;
                if (capsule_avant && !global_txt("gCapsule")[0] &&
                    atoi(global_txt("gVies")) >= vies_avant) {
                    g_dernier[0] = 0; hc_do("put card field \"Etat\"");
                    if (strstr(g_dernier, "!") && !strstr(g_dernier, "Level")) attrapees++;
                }
                int niveau = atoi(global_txt("gNiveau"));
                if (niveau > niveau_max) niveau_max = niveau;
                int r = controle();
                if (r) { printf("   DÉFAUT %d à l'image %d\n", r, t); defaut++; break; }
                if (!strcmp(global_txt("gFini"), "true")) break;
            }
            g_tenues = "";
            parties++;
        }
        printf("   %d parties, %d images, niveau atteint %d, %d balle(s) perdue(s), "
               "%d capsule(s) attrapée(s), %s\n", parties, images, niveau_max, perdues,
               attrapees, defaut ? "DES DÉFAUTS" : "aucun défaut");
    }

    puts("\n== 16. Échap arrête la partie, dans la vraie boucle ==");
    h.global_get = glob_echap; hc_set_host(&h);
    g_lectures = 0;
    hc_send(g_carte, "nouvellePartie");
    {
        char etat[sizeof g_dernier];
        g_dernier[0] = 0;
        hc_do("put card field \"Etat\"");
        snprintf(etat, sizeof etat, "%s", g_dernier);
        printf("   %s · Etat « %s » · fini %s\n",
               g_lectures < FILET ? "arrêtée par Échap"
                                  : "Échap SANS EFFET, arrêtée par le filet",
               etat, global_txt("gFini"));
    }

    puts("\n== le bouton « New game » arrête la partie en cours ==");
    {
        Object *nb = bouton("New game");
        snprintf(g_clic_loc, sizeof g_clic_loc, "%d,%d", nb->x + nb->w / 2, nb->y + nb->h / 2);
        h.global_get = glob_clic; hc_set_host(&h);
        g_lectures = 0; g_clic_donne = 0;
        hc_send(g_carte, "nouvellePartie");
        printf("   %s après %d images · fini %s\n",
               g_lectures < FILET ? "partie arrêtée par le clic"
                                  : "clic SANS EFFET, arrêtée par le filet",
               g_lectures, global_txt("gFini"));
        /* Un clic ailleurs ne l'arrête pas : c'est Échap, vingt images
         * plus tard, qui la finit. */
        snprintf(g_clic_loc, sizeof g_clic_loc, "5,5");
        g_lectures = 0; g_clic_donne = 0; g_echap_apres = 40;
        hc_send(g_carte, "nouvellePartie");
        g_echap_apres = 0;
        printf("   un clic ailleurs : %s (après %d images)\n",
               g_lectures >= 40 && g_lectures < FILET ? "ignoré, la partie a continué jusqu'à Échap"
                                                      : "la partie s'est arrêtée À TORT", g_lectures);
    }

    hc_free(st); free(script);
    return 0;
}
