/* bin_vers_stack.c — des piles HyperCard (.bin) vers le format de HC (.stack).
 *
 *   outils/archeologie/bin_vers_stack.sh sortie/ sortie/*.bin
 *
 * La même chaîne que l'application (importeAuFormatHyperCard:, AppDelegate.m) :
 * la pile, ses icônes, ses palettes, l'enregistrement. Puis la pile se relit, et
 * ses objets se comptent : « pareils », ou elle a perdu quelque chose. */
#include "hc_origine.h"
#include "hc_importe.h"
#include "hc_palettes.h"
#include "hc_file.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void compte(const Object *o, int *n)
{
    n[(int)o->type & 15]++;
    for (int i = 0; i < o->nparts; i++) compte(o->parts[i], n);
}

static unsigned char *lis(const char *chemin, size_t *n)
{
    FILE *f = fopen(chemin, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long l = ftell(f);
    rewind(f);
    unsigned char *o = l > 0 ? malloc((size_t)l) : NULL;
    if (o && fread(o, 1, (size_t)l, f) != (size_t)l) { free(o); o = NULL; }
    fclose(f);
    *n = o ? (size_t)l : 0;
    return o;
}

static int convertis(const char *dossier, const char *chemin)
{
    char nom[200], sortie[4096], mot[200] = "";
    const char *b = strrchr(chemin, '/');
    snprintf(nom, sizeof nom, "%s", b ? b + 1 : chemin);
    char *point = strrchr(nom, '.');
    if (point && point != nom) *point = '\0';

    size_t n;
    unsigned char *o = lis(chemin, &n);
    HcMacBinaire mb;
    HcOrigPile p;
    if (!o || !hc_macbinaire(o, n, &mb)) { printf("%s : pas un MacBinary\n", nom); free(o); return 0; }
    if (hc_origine_lit(mb.donnees, mb.ndonnees, &p, mot, sizeof mot)) {
        printf("%s : %s\n", nom, mot);
        free(o);
        return 0;
    }
    Object *s = hc_importe_pile(&p, nom);
    int anomalies = p.anomalies, perdus = p.perdus;
    hc_origine_libere(&p);
    if (!s) { free(o); return 0; }
    HcOrigRessources r;
    int icones = 0, palettes = 0;
    if (mb.nressources && !hc_origine_ressources(mb.ressources, mb.nressources, &r, mot, sizeof mot)) {
        icones = hc_importe_icones(&r, s);
        palettes = hc_importe_palettes(&r, s);
        hc_origine_ressources_libere(&r);
    }
    free(o);

    int avant[16] = { 0 }, apres[16] = { 0 };
    compte(s, avant);
    snprintf(sortie, sizeof sortie, "%s/%s.stack", dossier, nom);
    int ecrit = hc_save(s, sortie) == 0;
    hc_free(s);
    s = ecrit ? hc_load(sortie) : NULL;
    if (!s) { printf("%s : ne se relit pas\n", nom); return 0; }
    compte(s, apres);
    int pareils = !memcmp(avant, apres, sizeof avant) && hc_palettes_nombre(s) == palettes;
    printf("%s : %d icône(s), %d palette(s), %d anomalie(s), %d perdu(s), objets %s\n",
           nom, icones, palettes, anomalies, perdus, pareils ? "pareils" : "DIFFÉRENTS");
    hc_free(s);
    return pareils;
}

int main(int argc, char **argv)
{
    if (argc < 3) { fprintf(stderr, "bin_vers_stack <sortie> <pile.bin>...\n"); return 2; }
    int rates = 0;
    for (int i = 2; i < argc; i++) rates += !convertis(argv[1], argv[i]);
    printf("%d pile(s), %d à regarder\n", argc - 2, rates);
    return rates != 0;
}

/* Les modules (XCMD) ne servent pas ici : le noyau les demande, on dit non. */
int hc_modules_libere(){return 0;}
int hc_module_fenetre(){return -2;}
int hc_module_nombre(){return 0;}
int hc_module_xfcn(){return 0;}
int hc_module_xcmd(){return 0;}
int hc_module_fenetre_fermee(){return 0;}
int hc_module_octets(){return 0;}
int hc_module_nom(){return 0;}
int hc_module_pose(){return 0;}
