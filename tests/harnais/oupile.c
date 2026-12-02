/* « WHERE IS STACK "X"? » — la pile introuvable se demande (v3_pile_demandee).
 *
 * MESURÉ DANS HYPERCARD (Basilisk II) par l'utilisatrice le 2 décembre :
 * « go to stack "zzz" » ouvre le panneau d'ouverture de fichier, avec la
 * question « Where is stack "zzz"? ».
 *
 * Un faux hôte : open_stack ne connaît une pile que par son CHEMIN, comme
 * Cocoa ne trouve pas une pile absente du dossier de travail ; answer_file
 * note la question posée, et rend un chemin, ou l'annulation. On vérifie :
 *   · la question, au mot près ;
 *   · que le chemin choisi est bien ouvert, et que « go » y arrive ;
 *   · qu'une pile trouvée par son nom ne pose PAS la question ;
 *   · qu'une annulation laisse l'erreur d'avant (NON MESURÉ dans HyperCard) ;
 *   · les deux sites : « go to stack "X" » et « go to card 1 of stack "X" ». */
#include "hc_core.h"
#include <stdio.h>
#include <string.h>

static void ma_ligne(HcLineKind k, int d, const char *t)
{
    (void)d;
    if (k == HC_MSG) printf("   %s\n", t);
    else if (k == HC_ERR) printf("   [ERR] %s\n", t);
}

static Object *ailleurs;                 /* la pile qu'on trouve par le panneau */
static Object *disques;                  /* une autre, pour le second site */
static Object *voisine;                  /* celle qu'on trouve par son nom */
static int questions;
static const char *reponse;              /* ce que rend le panneau */

static const char *panneau(const char *question)
{
    questions++;
    printf("   panneau : %s\n", question);
    return reponse;
}

/* Comme cocoa_open_stack : la pile ouverte s'enregistre (hc_core.h,
 * open_stack). */
static Object *ouvre(const char *nom)
{
    Object *p = NULL;
    if (strcmp(nom, "/Disque/Ailleurs/CD Collectie") == 0) p = ailleurs;
    else if (strcmp(nom, "/Disque/Ailleurs/Disques") == 0) p = disques;
    else if (strcmp(nom, "Voisine") == 0) p = voisine;
    if (p) hc_register_stack(p);
    return p;
}

static Object *bouton;

static void essai(const char *titre, const char *corps, const char *rep)
{
    char s[600];
    snprintf(s, sizeof s, "on t\n  %s\n  put the result & \"|\" & the short name of this stack\nend t\n", corps);
    printf("── %s\n", titre);
    reponse = rep;
    questions = 0;
    hc_set_script(bouton, s);
    hc_send(bouton, "t");
    printf("   questions posées : %d\n", questions);
}

static Object *pile_avec_carte(const char *nom)
{
    Object *p = hc_new_stack(nom);
    Object *bg = hc_new_background(p, "");
    hc_new_card(p, bg, "");
    return p;                            /* PAS enregistrée : elle n'est pas ouverte */
}

int main(void)
{
    static HcHost h;
    h.line = ma_ligne;
    h.answer_file = panneau;
    h.open_stack = ouvre;
    hc_set_host(&h);

    Object *depart = hc_new_stack("Home");
    Object *bg = hc_new_background(depart, "");
    Object *carte = hc_new_card(depart, bg, "");
    hc_register_stack(depart);
    bouton = hc_new_button(carte, "Aller");
    ailleurs = pile_avec_carte("CD Collectie");
    disques = pile_avec_carte("Disques");
    voisine = pile_avec_carte("Voisine");

    hc_set_current_card(carte);
    essai("trouvée par le panneau", "go to stack \"CD Collectie\"",
          "/Disque/Ailleurs/CD Collectie");

    hc_set_current_card(carte);
    essai("trouvée par son nom : pas de question", "go to stack \"Voisine\"", NULL);

    hc_set_current_card(carte);
    essai("annulée : l'erreur d'avant", "go to stack \"Nulle part\"", NULL);

    hc_set_current_card(carte);
    essai("l'autre site : une carte d'une pile", "go to card 1 of stack \"Disques\"",
          "/Disque/Ailleurs/Disques");

    hc_set_current_card(carte);
    essai("le panneau rend une pile qui ne s'ouvre pas", "go to stack \"Fantome\"",
          "/Disque/Ailleurs/Fantome");
    return 0;
}
