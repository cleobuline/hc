/* hc_file.h — Lecture et écriture des piles (format texte maison, v1). */
#ifndef HC_FILE_H
#define HC_FILE_H

#include "hc_core.h"

/* Écrit la pile dans un fichier. Renvoie 0 si tout va bien. */
int hc_save(Object *stack, const char *path);

/* Écrire une COPIE : le fichier est produit, mais la pile en mémoire garde son
 * adresse. C'est ce que veut dire « save stack "X" as "Y" », et ce que promet
 * le contrat de HcHost.save_stack. hc_save, lui, ADOPTE le chemin — c'est la
 * façon dont une pile sans adresse en reçoit une. */
int hc_save_copie(Object *stack, const char *path);

/* L'empreinte de ce que l'enregistrement écrirait, SANS LE DESSIN : deux
 * empreintes égales, la pile n'a pas changé hors peinture. 0 : inconnue (la
 * mémoire a manqué). Voir hc_file.c. */
unsigned long long hc_empreinte(Object *stack);

/* Relit une pile. Renvoie NULL en cas d'échec. */
Object *hc_load(const char *path);

/* Pourquoi le DERNIER hc_load a refusé, en une phrase, ou NULL s'il a réussi.
 *
 * hc_load rendait NULL pour tout — fichier absent, tronqué, sans ligne
 * « stack », d'un format inconnu — et l'interface n'avait que « Pile
 * illisible » à en dire. « Format trop récent » et « fichier abîmé » appellent
 * pourtant des gestes très différents. Valable jusqu'au prochain hc_load. */
const char *hc_load_erreur(void);

/* LE NOM D'UNE PILE EST CELUI DE SON FICHIER, comme dans HyperCard.
 *
 * Le fichier porte aussi un nom à l'intérieur (« stack "X" »), et hc_load le
 * reprend. Une pile renommée dans le Finder reprenait donc son ancien nom à
 * l'ouverture — titre de la fenêtre, « the name of this stack » — rapporté
 * par l'utilisatrice le 13 décembre, sur main. Les hôtes appellent cette
 * fonction après avoir ouvert une pile CHOISIE par un chemin : le nom de
 * base, sans dossier ni « .stack ». Un nom qui resterait vide ne change
 * rien. hc_load lui-même ne le fait pas : les harnais relisent des fichiers
 * temporaires et veulent le nom écrit dedans. Rend 1 si le nom a changé. */
int hc_stack_nom_du_fichier(Object *stack, const char *path);

#endif

/* La TAILLE DU FICHIER d'une pile, en octets, ou -1 si elle n'est pas
 * enregistrée ou introuvable. C'est ce que rend « the size of stack X » chez
 * HyperCard — une propriété du FICHIER, pas de la machine, et c'est hc_file
 * qui connaît les fichiers. Le noyau n'a donc pas à inclure <sys/stat.h>. */
long hc_taille_fichier(const char *chemin);
