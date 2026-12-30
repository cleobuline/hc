/* graine_pal.c — des graines de PALETTES pour le fuzzer.
 *
 *   graine_pal <dossier>     écrit <dossier>/nb.pal, 8.pal, 16.pal, 32.pal
 *
 * Une graine : la taille de la PLTE sur deux octets, la PLTE, puis la PICT.
 * Rien d'autre autour, pour que chaque coup du fuzzer tombe dans l'une ou
 * l'autre : dans un MacBinary, elles se noient dans la pile. Les monteurs sont
 * ceux du harnais palettes, repris par inclusion (voir graine_mb.c). */
#define main palettes_main
#include "../harnais/palettes.c"
#undef main

int main(int argc, char **argv)
{
    if (argc != 2) { fprintf(stderr, "graine_pal <dossier>\n"); return 2; }
    static const char *const NOM[] = { "nb", "8", "16", "32" };
    static const int BITS[] = { 0, 8, 16, 32 };
    for (int i = 0; i < 4; i++) {
        T p = plte(i % 3, i & 1, "go next card", "go last card\rput 1"),
          im = BITS[i] ? pict_couleur(BITS[i]) : pict_nb();
        char chemin[4096];
        snprintf(chemin, sizeof chemin, "%s/%s.pal", argv[1], NOM[i]);
        FILE *f = fopen(chemin, "wb");
        if (!f) { perror(chemin); return 1; }
        fputc((int)(p.n >> 8), f);
        fputc((int)(p.n & 255), f);
        fwrite(p.o, 1, p.n, f);
        fwrite(im.o, 1, im.n, f);
        fclose(f);
    }
    return 0;
}
