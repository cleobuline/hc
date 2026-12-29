/* minsynth — LE SYNTHÉTISEUR DE POCHE, MONTÉ PAR LE CODE.
 *
 * Voulu par l'utilisatrice le 25 décembre, pour la 1.1.4 et pour la Home de
 * HC-Web, « à la place de la pile music » : l'onde qu'on voit est celle qu'on
 * entend. Sept rotators, trois sliders, « play wave », et un clavier, à la
 * souris, au doigt ou aux touches de l'ordinateur. MESURÉ par elle DANS HC
 * (l'application) — « ça sonne super bien pas de crachotis du tout » — et
 * dans HC-Web sur son Galaxy, avant Attack et Decay.
 *
 *     minsynth                  les essais
 *     minsynth MinSynth.stack   la pile du site et du DMG */
#include "hc_core.h"
#include "hc_file.h"
#include "hc_wasm.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static Object *c;
static const char *g_tenues = "";

static void ligne(HcLineKind k, int d, const char *t)
{ (void)d; if (k == HC_ERR) printf("   [ERR] %s\n", t ? t : ""); }

/* Une horloge à nous, quand Bach joue : chaque lecture avance de sept ticks,
 * pour qu'une note (13) passe sans attendre. Les clics tombent après tant de
 * notes, à tour de rôle. */
static int g_horloge, g_ticks, g_notes, g_ligne;
static double g_somme;
static const struct { int note; const char *ou; } *g_clics;
static const char *g_ou = "0,0";
static const char *lit(const char *n)
{
    static char r[32];
    if (!strcmp(n, "keysDown")) return g_tenues;
    if (!strcasecmp(n, "ticks")) { snprintf(r, sizeof r, "%d", g_ticks += g_horloge ? 7 : 0); return r; }
    if (!g_horloge) return NULL;
    if (!strcasecmp(n, "mouse")) return "up";
    if (!strcasecmp(n, "clickLoc") || !strcasecmp(n, "mouseLoc")) return g_ou;
    if (!strcasecmp(n, "mouseClick")) {
        if (!g_clics || !g_clics->ou || g_notes < g_clics->note) return "false";
        g_ou = (g_clics++)->ou;
        return "true";
    }
    return NULL;
}
static void coupe(void) { if (!g_horloge) puts("      hôte : play stop"); }
static int g_montre;   /* huit points de l'onde, pour en voir la forme */
static void onde(const float *t, int n, double hz, double attaque, double chute)
{
    if (g_horloge) {              /* la note, en numéro : 60 pour do4 */
        const char *f = NULL;
        for (int i = 0; i < c->nparts; i++)
            if (!strcmp(c->parts[i]->name, "Says")) f = hc_field_text(c->parts[i]);
        double note = f && strstr(f, "= ") ? atof(strstr(f, "= ") + 2) : 0;
        int m = (int)floor(69 + 12 * log2(note / 440) + .5);
        g_notes++;
        g_somme += m;
        if (g_ligne-- > 0) printf(" %d", m);
        return;
    }
    if (g_montre) {
        printf("      forme :");
        for (int i = 0; i < 8; i++) printf(" %+.2f", (double)t[i * n / 8 + 3]);
        puts("");
    }
    double m = 0;
    for (int i = 0; i < n; i++) m = fmax(m, fabs((double)t[i]));
    printf("      hôte : %d points à %.2f, crête %.2f, %g s / %g s\n", n, hz, m, attaque, chute);
}

/* Tout se place sur 640 points de large, et la marge fait place aux deux
 * flèches d'octave, de part et d'autre du piano. */
#define MARGE 20

static Object *bouton(const char *nom, const char *style, int x, int y, int w, int h,
                      int montre, const char *script)
{
    Object *b = hc_new_button(c, nom);
    b->x = x + MARGE; b->y = y; b->w = w; b->h = h;
    b->showname = montre;
    b->autohilite = 0;
    free(b->style);
    b->style = strdup(style);
    if (script) hc_set_script(b, script);
    return b;
}

static void champ(const char *nom, int y, int h, int taille, int style, const char *texte)
{
    Object *f = hc_new_field(c, nom);
    f->x = MARGE; f->y = y; f->w = 640; f->h = h;
    f->textsize = taille; f->textstyle = style; f->text_align = 1;
    f->locktext = 1;
    free(f->style);
    f->style = strdup("transparent");
    hc_set_field_text(f, texte);
}

static void fais(const char *f, ...)
{
    char q[400];
    va_list a;
    va_start(a, f);
    vsnprintf(q, sizeof q, f, a);
    va_end(a);
    hc_do(q);
}

static const char SCRIPT[] =
"-- MINSYNTH: the green wave is what you hear.\n"
"-- draw computes it from the knobs; play wave reads it again and again.\n\n"
"on openCard\n  global octave\n  put 0 into octave\n  octaveBy 0\n  draw\nend openCard\n\n"
"on draw\n  global wave\n"
"  put the thumbPosition of button \"Harmonic\" into f\n"
"  put 0.8 * the thumbPosition of button \"Volume\" into a\n"
"  put the thumbPosition of button \"Phase\" / 360 into ph\n"
"  put the thumbPosition of button \"Tone\" / 100 into k\n"
"  put the thumbPosition of button \"LFO\" into lfo\n"
"  put the thumbPosition of button \"Tremolo\" / 200 into tr\n"
"  put the thumbPosition of button \"FM\" / 10 into fm\n"
"  put the hilite of button \"Triangle\" into triangle\n"
"  put the hilite of button \"Square\" into square\n"
"  put the hilite of button \"Saw\" into saw\n"
"  put empty into wave\n  put empty into top\n  put empty into bottom\n"
"  repeat with x = 0 to 230\n"
"    put x / 230 into u\n"
"    put sin(2 * pi * lfo * u) into slow\n"
"    put 2 * pi * (f * u + ph) + fm * slow into t\n"
"    if triangle or square or saw then\n"
"      put (t / (2 * pi) + 100) mod 1 into p -- where we are in the cycle, 0 to 1\n"
"      if triangle then put 4 * abs((p + 0.75) mod 1 - 0.5) - 1 into y\n"
"      else if saw then put 0.8 * (2 * ((p + 0.5) mod 1) - 1) into y\n"
"      else if p < 0.5 then put 0.7 into y -- a square is louder than a sine\n"
"      else put -0.7 into y\n"
"    else put sin(t) into y\n"
"    add k * (sin(3 * t) / 3 + sin(5 * t) / 5) to y\n"
"    put y * a * (1 - tr * (1 + slow)) into y\n"
"    if x < 230 then put round(y * 100) / 100 & \",\" after wave\n"
"    put round(46 + x * 2.55) & \",\" & round(112 - 0.8 * y) & return after top\n"
"    put round(46 + x * 2.55) & \",\" & round(115 - 0.8 * y) & return before bottom\n"
"  end repeat\n"
"  set the points of button \"Wave\" to top & bottom\n"
"  sound\nend draw\n\n"
"-- Sine, Triangle, Square or Saw: the knobs work on the one that is lit\n"
"on shape which\n"
"  repeat with i = 1 to 4\n"
"    put item i of \"Sine,Triangle,Square,Saw\" into nom\n"
"    set the hilite of button nom to (nom is which)\n"
"  end repeat\nend shape\n\n"
"on sound\n  global wave, note, octave\n"
"  put the thumbPosition of button \"Harmonic\" into f\n"
"  if note is empty then put the thumbPosition of button \"Speed\" into turns\n"
"  else put note / f into turns\n"
"  put the thumbPosition of button \"Attack\" into rise\n"
"  put the thumbPosition of button \"Release\" into fall\n"
"  put \"harmonic\" && f && \"x\" && round(turns) && \"Hz =\" && round(f * turns) && \"Hz\" into t\n"
"  if octave > 0 then put \", octave +\" & octave after t\n"
"  if octave < 0 then put \", octave\" && octave after t\n"
"  put t into card field \"Says\"\n"
"  if the hilite of button \"Sound\" or note is not empty then\n"
"    play wave wave at turns attack rise decay fall\n"
"  else\n    play stop -- the note rings for as long as Release says\n  end if\nend sound\n\n"
"-- a key of the piano: it sounds as long as you hold it\n"
"function names\n  return \"C3,C#3,D3,D#3,E3,F3,F#3,G3,G#3,A3,A#3,B3,C4,C#4,D4,D#4,E4,F4,F#4,G4,G#4,A4,A#4,B4,C5\"\n"
"end names\n\n"
"on strike nom\n  global clicked, octave\n"
"  if clicked is not empty then set the hilite of button clicked to false\n"
"  put nom into clicked\n  set the hilite of button nom to true\n"
"  repeat with i = 1 to 25\n    if item i of names() is nom then exit repeat\n  end repeat\n"
"  press 130.8128 * 2 ^ ((i - 1) / 12 + octave)\nend strike\n\n"
"on letGo\n  global clicked, note\n  if clicked is empty then exit letGo\n"
"  put note into hz\n  put clicked into nom\n  put empty into clicked\n"
"  set the hilite of button nom to false\n  release hz\nend letGo\n\n"
"-- the two arrows, and the arrow keys: the whole keyboard moves by an octave\n"
"on octaveBy d\n  global octave\n"
"  put max(-2, min(2, octave + d)) into octave\n"
"  set the enabled of button \"Lower\" to octave > -2\n"
"  set the enabled of button \"Higher\" to octave < 2\n"
"  if octave > -2 then set the backColor of button \"left\" to black\n"
"  else set the backColor of button \"left\" to \"200,200,200\"\n"
"  if octave < 2 then set the backColor of button \"right\" to black\n"
"  else set the backColor of button \"right\" to \"200,200,200\"\n"
"  if d is not 0 then sound\nend octaveBy\n\n"
"on arrowKey which\n"
"  if which is \"left\" then octaveBy -1\n"
"  else if which is \"right\" then octaveBy 1\n"
"  else pass arrowKey\nend arrowKey\n\n"
"-- glissando: slide from key to key without letting go\n"
"on mouseStillDown\n  global clicked\n  if clicked is empty then exit mouseStillDown\n"
"  put the mouseLoc into p\n"
"  if p is not within \"40,388,640,500\" then exit mouseStillDown\n"
"  put empty into nom\n"
"  if item 2 of p < 454 and item 1 of p >= 67 then\n"
"    put (item 1 of p - 67) div 40 + 1 into i\n"
"    if (item 1 of p - 67) mod 40 < 26 then put item i of \"C#3,D#3,,F#3,G#3,A#3,,C#4,D#4,,F#4,G#4,A#4\" into nom\n"
"  end if\n"
"  if nom is empty then put item ((item 1 of p - 40) div 40 + 1) of \"C3,D3,E3,F3,G3,A3,B3,C4,D4,E4,F4,G4,A4,B4,C5\" into nom\n"
"  if nom is not empty and nom is not clicked then strike nom\nend mouseStillDown\n\n"
"on press hz\n  global note\n  put hz into note\n  sound\nend press\n\n"
"on release hz\n  global note\n  put empty into note\n"
"  set the thumbPosition of button \"Speed\" to hz / the thumbPosition of button \"Harmonic\"\n  sound\nend release\n\n"
"-- THE COMPUTER KEYBOARD: Q S D F G H J K L M are the white keys,\n"
"-- Z E  T Y U  O P the black ones (A S D F... and W on a QWERTY keyboard)\n"
"on keyDown k\n  global held, octave\n"
"  if k = \"a\" then put \"q\" into k\n  if k = \"w\" then put \"z\" into k\n  if k = \";\" then put \"m\" into k\n"
"  put offset(k, \"qzsedftgyhujkolpm\") into n\n"
"  if n = 0 or the length of k is not 1 then pass keyDown\n"
"  put item n of \"C3,C#3,D3,D#3,E3,F3,F#3,G3,G#3,A3,A#3,B3,C4,C#4,D4,D#4,E4\" into nom\n"
"  if nom is item 2 of held then exit keyDown -- the key repeats\n"
"  if held is not empty then set the hilite of button (item 2 of held) to false\n"
"  put charToNum(k) & \",\" & nom into held\n"
"  set the hilite of button nom to true\n"
"  press 130.8128 * 2 ^ ((n - 1) / 12 + octave)\nend keyDown\n\n"
"on idle\n  global held, note, clicked, playing\n"
"  if playing is true then bachOff -- the loop was interrupted\n"
"  if clicked is not empty and the mouse is up then letGo -- let go outside the piano\n"
"  if held is empty then exit idle\n"
"  put item 1 of held into c\n  put \",\" & the keysDown & \",\" into d\n"
"  if (\",\" & c & \",\") is in d then exit idle\n"
"  if c = 113 and \",97,\" is in d then exit idle\n  if c = 122 and \",119,\" is in d then exit idle\n"
"  if c = 109 and \",59,\" is in d then exit idle\n"
"  put note into hz\n  put item 2 of held into nom\n  put empty into held\n"
"  set the hilite of button nom to false\n  release hz\nend idle\n\n"
"-- the last two are for the harpsichord: phase, and shape\n"
"on preset f, k, lfo, tr, fm, rise, fall, ph, which\n"
"  if which is empty then put \"Sine\" into which\n"
"  if ph is empty then put 0 into ph\n"
"  shape which\n  set the thumbPosition of button \"Phase\" to ph\n"
"  set the thumbPosition of button \"Harmonic\" to f\n  set the thumbPosition of button \"Tone\" to k\n"
"  set the thumbPosition of button \"LFO\" to lfo\n  set the thumbPosition of button \"Tremolo\" to tr\n"
"  set the thumbPosition of button \"FM\" to fm\n"
"  set the thumbPosition of button \"Attack\" to rise\n  set the thumbPosition of button \"Release\" to fall\n  draw\nend preset\n\n"
"on closeCard\n  global note, held, clicked\n  put empty into note\n  put empty into clicked\n  put empty into held\n  play stop\nend closeCard\n";

/* LE PRÉLUDE EN DO de Bach (BWV 846), demandé par l'utilisatrice le 26
 * décembre : « t'as plus qu'à nous faire un bouton séquence de prélude de
 * Bach dans minSynth, t'avais qu'à pas en parler !!! ». Une ligne par mesure,
 * en numéros de notes (60 : do4). Cinq notes suffisent : la mesure les joue
 * a b c d e c d e, deux fois. Les trois dernières sont écrites en entier.
 *
 * Pendant qu'il joue, une seule boucle tient le temps et lit les clics, comme
 * dans MiniDrum : les boutons ronds, Attack, Decay, les formes, les
 * préréglages et les flèches restent vivants. */
static const char BACH[] =
"\n-- THE PRELUDE IN C, by Johann Sebastian Bach: one line for each bar.\n"
"-- 60 is middle C. Five notes a b c d e are played a b c d e c d e, twice.\n"
"function score\n"
"  put empty into s\n"
"  put \"60,64,67,72,76\" & return after s\n"
"  put \"60,62,69,74,77\" & return after s\n"
"  put \"59,62,67,74,77\" & return after s\n"
"  put \"60,64,67,72,76\" & return after s\n"
"  put \"60,64,69,76,81\" & return after s\n"
"  put \"60,62,66,69,74\" & return after s\n"
"  put \"59,62,67,74,79\" & return after s\n"
"  put \"59,60,64,67,72\" & return after s\n"
"  put \"57,60,64,67,72\" & return after s\n"
"  put \"50,57,62,66,72\" & return after s\n"
"  put \"55,59,62,67,71\" & return after s\n"
"  put \"55,58,64,67,73\" & return after s\n"
"  put \"53,57,62,69,74\" & return after s\n"
"  put \"53,56,62,65,71\" & return after s\n"
"  put \"52,55,60,67,72\" & return after s\n"
"  put \"52,53,57,60,65\" & return after s\n"
"  put \"50,53,57,60,65\" & return after s\n"
"  put \"43,50,55,59,65\" & return after s\n"
"  put \"48,52,55,60,64\" & return after s\n"
"  put \"48,55,58,60,64\" & return after s\n"
"  put \"41,53,57,60,64\" & return after s\n"
"  put \"42,48,57,60,63\" & return after s\n"
"  put \"44,53,59,60,62\" & return after s\n"
"  put \"43,53,55,59,62\" & return after s\n"
"  put \"43,52,55,60,64\" & return after s\n"
"  put \"43,50,55,60,65\" & return after s\n"
"  put \"43,50,55,59,65\" & return after s\n"
"  put \"43,51,57,60,66\" & return after s\n"
"  put \"43,52,55,60,67\" & return after s\n"
"  put \"43,50,55,60,65\" & return after s\n"
"  put \"43,50,55,59,65\" & return after s\n"
"  put \"36,48,55,58,64\" & return after s\n"
"  put \"36,48,53,57,60,65,60,57,60,57,53,57,53,50,53,50\" & return after s\n"
"  put \"36,47,67,71,74,77,74,71,74,71,67,71,62,65,64,62\" & return after s\n"
"  put \"36,48,64,67,72\" & return after s\n"
"  return s\nend score\n\n"
"on bach\n  global playing, note, quiet, grab, lit\n"
"  put true into playing\n  put empty into grab\n  put empty into lit\n"
"  set the hilite of button \"Bach\" to true\n"
"  send mouseUp to button \"Harpsichord\" -- change the sound while it plays, if you like\n"
"  put score() into s\n  put the ticks into t\n"
"  repeat with bar = 1 to 34\n"
"    put line bar of s into b\n"
"    repeat with i = 1 to 16\n"
"      if the number of items of b > 5 then put item i of b into m\n"
"      else put item (char (i - 1) mod 8 + 1 of \"12345345\") of b into m\n"
"      play stop\n      sing m\n"
"      add 13 to t\n"
"      if bar = 34 and i > 10 then add 2 * (i - 10) to t -- slowing down\n"
"      waitUntil t\n      if not playing then exit repeat\n"
"    end repeat\n    if not playing then exit repeat\n"
"  end repeat\n"
"  repeat with i = 1 to 5 -- the last chord, rolled\n"
"    if not playing then exit repeat\n"
"    play stop\n    sing item i of line 35 of s\n    add 5 to t\n    waitUntil t\n"
"  end repeat\n"
"  if playing then waitUntil t + 60\n"
"  bachOff\nend bach\n\n"
"-- Bach, Claude or Sound: only one of them plays. A click on another,\n"
"-- while one plays, starts it.\n"
"on autoplay which\n  global quiet, wanted\n"
"  if the ticks < quiet then exit autoplay -- the click that stopped it\n"
"  repeat while which is not empty\n"
"    put empty into wanted\n"
"    if which is \"Sound\" then\n"
"      set the hilite of button \"Sound\" to not the hilite of button \"Sound\"\n"
"      sound\n"
"    else\n"
"      set the hilite of button \"Sound\" to false\n"
"      if which is \"Bach\" then bach\n      else claude\n    end if\n"
"    put wanted into which\n  end repeat\nend autoplay\n\n"
"on bachOff\n  global playing, note, quiet, grab, lit\n"
"  put false into playing\n  put empty into note\n  put empty into grab\n"
"  if lit is not empty then set the hilite of button lit to false\n"
"  put empty into lit\n  play stop\n"
"  set the hilite of button \"Bach\" to false\n"
"  set the hilite of button \"Claude\" to false\n"
"  put the ticks + 20 into quiet\nend bachOff\n\n"
"-- one note: its key lights up, when the piano has it\n"
"on sing m\n  global octave, lit\n"
"  if lit is not empty then set the hilite of button lit to false\n"
"  put empty into lit\n"
"  if m >= 48 and m <= 72 then\n"
"    put item m mod 12 + 1 of \"C,C#,D,D#,E,F,F#,G,G#,A,A#,B\" & m div 12 - 1 into lit\n"
"    set the hilite of button lit to true\n  end if\n"
"  press 440 * 2 ^ ((m - 69) / 12 + octave)\nend sing\n\n"
"on waitUntil t\n  global playing\n"
"  repeat until the ticks >= t or not playing\n"
"    watch\n    if t - the ticks > 1 then wait 1 tick\n"
"  end repeat\nend waitUntil\n\n"
"-- while Bach plays: a click on a control works it, anywhere else stops\n"
"on watch\n  global grab\n"
"  if the mouseClick then touched the clickLoc\n"
"  if grab is empty then exit watch\n"
"  if the mouse is up then\n    put empty into grab\n    exit watch\n  end if\n"
"  put the mouseLoc into p\n"
"  if p is item 5 to 6 of grab then exit watch\n"
"  put p into item 5 to 6 of grab\n"
"  put item 1 of grab into nom\n"
"  if nom is \"Attack\" or nom is \"Release\" then\n"
"    put 400 into r\n    if nom is \"Release\" then put 250 into r\n"
"    set the thumbPosition of button nom to item 4 of grab * r ^ ((item 1 of p - item 2 of grab) / 128)\n"
"    sound\n"
"  else\n"
"    put item offset(char 1 to 2 of nom, \"HaVoPhToLFTrFM\") div 2 + 1 of \"39,100,360,100,7,100,100\" into r\n"
"    put (item 1 of p - item 2 of grab - item 2 of p + item 3 of grab) / 150 into v\n"
"    set the thumbPosition of button nom to item 4 of grab + v * r\n"
"    draw\n  end if\nend watch\n\n"
"on touched p\n  global grab, playing, wanted\n"
"  repeat with i = 1 to 9\n"
"    put item i of \"Harmonic,Volume,Phase,Tone,LFO,Tremolo,FM,Attack,Release\" into nom\n"
"    if p is within the rect of button nom then\n"
"      put nom & \",\" & p & \",\" & the thumbPosition of button nom & \",\" & p into grab\n"
"      exit touched\n    end if\n  end repeat\n"
"  repeat with i = 1 to 13\n"
"    put item i of \"Sine,Triangle,Square,Saw,Whistle,Reed,Organ,Bell,Robot,Siren,Harpsichord,Lower,Higher\" into nom\n"
"    if p is within the rect of button nom then\n"
"      send mouseUp to button nom\n      exit touched\n    end if\n  end repeat\n"
"  repeat with i = 1 to 3\n"
"    put item i of \"Bach,Claude,Sound\" into nom\n"
"    if p is within the rect of button nom and not the hilite of button nom then put nom into wanted\n"
"  end repeat\n"
"  put false into playing\nend touched\n";

/* « H, C », la pièce de Claude, demandée par l'utilisatrice le 27 décembre :
 * « et si tu nous faisais une composition à toi, qu'on ajouterait à côté du
 * bouton Bach ? ». Bach signait B, A, C, H ; en notation allemande H est le si
 * et C le do, si bien que HC a sa signature à lui : si, do. Le motif est à la
 * voix du haut presque partout, et le si, frotté contre la basse, se résout
 * sur le do. Six notes par mesure, trente mesures, et les deux dernières
 * notes, seules, signent. */
static const char CLAUDE[] =
"\n-- H, C -- by Claude, for Patricia. In German, H is B natural, and C is C:\n"
"-- two notes for HC. They are in the top voice, and they sign at the end.\n"
"function song\n  put empty into s\n"
"  put \"45,52,57,71,72,64\" & return after s\n"
"  put \"41,48,57,71,72,69\" & return after s\n"
"  put \"40,48,55,71,72,67\" & return after s\n"
"  put \"43,50,59,74,72,71\" & return after s\n"
"  put \"38,50,57,76,74,69\" & return after s\n"
"  put \"48,52,57,74,72,69\" & return after s\n"
"  put \"47,53,62,69,68,65\" & return after s\n"
"  put \"40,47,56,71,68,64\" & return after s\n"
"  put \"45,52,60,71,72,76\" & return after s\n"
"  put \"41,48,57,72,77,76\" & return after s\n"
"  put \"40,48,55,71,72,79\" & return after s\n"
"  put \"43,50,59,79,77,74\" & return after s\n"
"  put \"38,50,57,77,76,74\" & return after s\n"
"  put \"43,53,59,74,71,67\" & return after s\n"
"  put \"36,48,55,71,72,76\" & return after s\n"
"  put \"40,50,56,71,74,68\" & return after s\n"
"  put \"41,53,60,81,79,77\" & return after s\n"
"  put \"41,50,59,79,77,74\" & return after s\n"
"  put \"40,52,59,79,76,71\" & return after s\n"
"  put \"45,52,60,76,72,71\" & return after s\n"
"  put \"38,50,60,77,76,74\" & return after s\n"
"  put \"43,53,59,74,71,72\" & return after s\n"
"  put \"40,55,60,71,72,76\" & return after s\n"
"  put \"44,52,62,71,76,74\" & return after s\n"
"  put \"45,52,60,71,72,64\" & return after s\n"
"  put \"41,48,57,71,72,69\" & return after s\n"
"  put \"43,52,60,71,72,76\" & return after s\n"
"  put \"41,53,60,68,72,77\" & return after s\n"
"  put \"43,55,64,72,76,79\" & return after s\n"
"  put \"43,53,60,74,71,67\" & return after s\n"
"  return s\nend song\n\n"
"on claude\n  global playing, note, quiet, grab, lit\n"
"  put true into playing\n  put empty into grab\n  put empty into lit\n"
"  set the hilite of button \"Claude\" to true\n"
"  send mouseUp to button \"Bell\"\n"
"  put song() into s\n  put the ticks into t\n"
"  repeat with bar = 1 to 30\n"
"    put line bar of s into b\n"
"    repeat with i = 1 to 6\n"
"      play stop\n      sing item i of b\n"
"      add 17 to t\n"
"      if bar mod 8 = 0 and i > 3 then add 2 * (i - 3) to t -- a breath\n"
"      if bar > 28 then add 2 * (bar - 28) + i to t -- slowing down\n"
"      waitUntil t\n      if not playing then exit repeat\n"
"    end repeat\n    if not playing then exit repeat\n"
"  end repeat\n"
"  repeat with i = 1 to 6 -- a wide chord, then H, held, and C\n"
"    if not playing then exit repeat\n"
"    play stop\n    sing item i of \"36,48,55,64,71,72\"\n"
"    add item i of \"14,14,14,40,70,20\" to t\n    waitUntil t\n"
"  end repeat\n"
"  play stop\n  if playing then waitUntil t + 150\n"
"  bachOff\nend claude\n";

/* LES BULLES D'AIDE, voulues par l'utilisatrice le 27 décembre (« on a les
 * ballons ! »), après avoir demandé à quoi sert Harmonic. C'est l'XCMD Ballons
 * de MAC•CAM (xcmd/exemples/ballons.c), que la pile emporte avec elle ; Help ▸
 * Show Balloons les allume. Pendant un air, le script tourne : pas de bulle. */
static const char BULLES[] =
"\n-- BALLOONS: choose Show Balloons in the Help menu, and point at a knob.\n"
"on mouseEnter\n"
"  put the short name of the target into nom\n"
"  if nom is \"Wave\" then put \"Screen\" into nom\n"
"  if nom is \"left\" then put \"Lower\" into nom\n"
"  if nom is \"right\" then put \"Higher\" into nom\n"
"  put tips() into s\n"
"  repeat with i = 1 to the number of lines of s\n"
"    put line i of s into l\n"
"    if char 1 to (the length of nom + 1) of l is nom & \":\" then\n"
"      ballons the rect of button nom, char (the length of nom + 2) to 999 of l\n"
"      exit mouseEnter\n    end if\n  end repeat\nend mouseEnter\n\n"
"function tips\n  put empty into s\n"
"  put \"Harmonic:Which multiple of the base frequency you hear. With Sound on, it climbs the notes of a bugle. On the piano the note stays, and only its colour changes.\" & return after s\n"
"  put \"Volume:How loud the sound is: the height of the green wave.\" & return after s\n"
"  put \"Phase:Where the wave begins. Alone, you hear no difference; with LFO, Tremolo or FM, the colour changes.\" & return after s\n"
"  put \"Tone:Adds two harmonics, the third and the fifth: from a plain whistle to a reed.\" & return after s\n"
"  put \"LFO:How many slow waves fit on the screen. Tremolo and FM follow them: turn those up first.\" & return after s\n"
"  put \"Tremolo:The slow wave opens and closes the volume, inside the sound: rougher, like a bell.\" & return after s\n"
"  put \"FM:The slow wave squeezes and stretches the green one: bells, metal and robots.\" & return after s\n"
"  put \"Speed:The base frequency: how many times per second the wave is read. Harmonic times Speed is the note you hear with Sound.\" & return after s\n"
"  put \"Attack:How long the sound takes to rise. Short: a hammer, or a plucked string. Long: a bow.\" & return after s\n"
"  put \"Release:How long the sound rings after you let the key go.\" & return after s\n"
"  put \"Sine:The plainest wave: one frequency, and nothing else.\" & return after s\n"
"  put \"Triangle:A few soft harmonics: a flute, more or less.\" & return after s\n"
"  put \"Square:Only the odd harmonics, 1, 3, 5, 7: a hollow sound, like a clarinet.\" & return after s\n"
"  put \"Saw:All the harmonics: a bright sound, like a bow or a brass.\" & return after s\n"
"  put \"Whistle:A ready sound: it sets all the knobs. Then turn them, and make it yours.\" & return after s\n"
"  put \"Reed:A ready sound: a sine, with Tone at the top.\" & return after s\n"
"  put \"Organ:A small organ, found by ear by Patricia: Reed, with a little FM.\" & return after s\n"
"  put \"Bell:A ready sound: a short Attack, and a very long Release.\" & return after s\n"
"  put \"Robot:A ready sound: Tremolo at the top, and a lot of Tone.\" & return after s\n"
"  put \"Siren:A ready sound that takes its time to rise. Hold the key.\" & return after s\n"
"  put \"Harpsichord:A harpsichord, found by ear by Patricia.\" & return after s\n"
"  put \"Bach:The Prelude in C. Every knob works while it plays.\" & return after s\n"
"  put \"Claude:H, C: a small piece by Claude. In German, H is the note B, and C is C: two notes for HC.\" & return after s\n"
"  put \"Sound:A note that does not stop, to hear what the knobs do.\" & return after s\n"
"  put \"Lower:The whole piano goes one octave down. The left arrow key does it too.\" & return after s\n"
"  put \"Higher:The whole piano goes one octave up. The right arrow key does it too.\" & return after s\n"
"  put \"Screen:This is the sound itself: the script draws this wave, and play wave reads it.\" & return after s\n"
"  return s\nend tips\n";

static Object *pile(void)
{
    Object *s = hc_new_stack("MinSynth"), *f = hc_new_background(s, "");
    s->w = 640 + 2 * MARGE; s->h = 545;    /* des touches à la taille d'un doigt, voulu par elle */
    c = hc_new_card(s, f, "Synth");
    hc_set_current_card(c);
    char *tout = malloc(sizeof SCRIPT + sizeof BACH + sizeof CLAUDE + sizeof BULLES);
    if (!tout) abort();
    strcpy(tout, SCRIPT);
    strcat(tout, BACH);
    strcat(tout, CLAUDE);
    strcat(tout, BULLES);
    hc_set_script(c, tout);
    free(tout);

    champ("Title", 6, 28, 20, HC_BOLD, "MinSynth");
    c->parts[c->nparts - 1]->x = MARGE + 44;       /* entre les quatre formes et les airs */
    bouton("Sound", "roundRect", 562, 6, 58, 28, 1,
           "on mouseUp\n  autoplay \"Sound\"\nend mouseUp\n");
    /* La forme de l'onde, voulue par elle le 26 décembre. */
    static const struct { const char *nom; int x, w; } F[] = {
        { "Sine", 20, 60 }, { "Triangle", 86, 76 }, { "Square", 168, 70 }, { "Saw", 244, 56 } };
    for (int i = 0; i < 4; i++)
        bouton(F[i].nom, "roundRect", F[i].x, 6, F[i].w, 28, 1,
               "on mouseUp\n  shape the short name of me\n  draw\nend mouseUp\n")->hilite = i == 0;
    bouton("Bach", "roundRect", 428, 6, 56, 28, 1, "on mouseUp\n  autoplay \"Bach\"\nend mouseUp\n");
    bouton("Claude", "roundRect", 490, 6, 66, 28, 1, "on mouseUp\n  autoplay \"Claude\"\nend mouseUp\n");
    bouton("Screen", "roundRect", 20, 38, 600, 152, 0, NULL);
    bouton("Wave", "polygon", 26, 40, 588, 150, 0, NULL);
    fais("set the backColor of button \"Screen\" to \"20,40,30\"");
    fais("set the backColor of button \"Wave\" to \"90,255,140\"");
    fais("set the foreColor of button \"Wave\" to \"90,255,140\"");

    static const struct { const char *nom; int x, w; const char *bornes, *couleur; int v; } T[] = {
        { "Speed",  20,  280, "start 5\nend 440\nscale octaves",   "120,120,120", 55 },
        { "Attack", 320, 140, "start 5\nend 2000\nscale octaves",  "80,140,240",  20 },
        { "Release",  480, 140, "start 20\nend 5000\nscale octaves", "240,110,60",  200 },
    };
    for (int i = 0; i < 3; i++) {
        Object *b = bouton(T[i].nom, "slider", T[i].x, 194, T[i].w, 40, 1,
                           i ? "" : "on scrollbarDrag v\n  sound\nend scrollbarDrag\n");
        hc_set_field_text(b, T[i].bornes);
        fais("set the hiliteColor of button \"%s\" to \"%s\"", T[i].nom, T[i].couleur);
        fais("set the thumbPosition of button \"%s\" to %d", T[i].nom, T[i].v);
    }
    static const struct { const char *nom, *bornes, *couleur; int v; } R[] = {
        { "Harmonic",  "start 1\nend 40\nstep 1",  "255,120,40", 8 },
        { "Volume",  "start 0\nend 100\nstep 1", "230,40,60",  85 },
        { "Phase",   "start 0\nend 360\nstep 5", "40,90,230",  0 },
        { "Tone",    "start 0\nend 100\nstep 1", "40,180,70",  0 },
        { "LFO",     "start 1\nend 8\nstep 1",   "150,60,200", 1 },
        { "Tremolo", "start 0\nend 100\nstep 1", "240,190,30", 60 },
        { "FM",      "start 0\nend 100\nstep 1", "0,170,190",  30 },
    };
    for (int i = 0; i < 7; i++) {
        Object *b = bouton(R[i].nom, "rotator", 22 + i * 87, 238, 74, 88, 1,
                           "on scrollbarDrag v\n  draw\nend scrollbarDrag\n");
        hc_set_field_text(b, R[i].bornes);
        fais("set the hiliteColor of button \"%s\" to \"%s\"", R[i].nom, R[i].couleur);
        fais("set the thumbPosition of button \"%s\" to %d", R[i].nom, R[i].v);
    }
    champ("Says", 328, 18, 12, 0, "");
    champ("Keys", 505, 34, 11, 0, "Computer keys play too: the A row (Q on AZERTY) is white, the row above is black. Left and right arrows: octave.\nWhat does a knob do? Choose Show Balloons in the Help menu, and point at it.");

    /* cycles, tone, lfo, tremolo, fm, attack, decay */
    static const char *const P[][2] = {
        { "Whistle", "1, 0, 1, 0, 0, 60, 150" },  { "Reed",  "1, 100, 1, 0, 0, 30, 100" },
        /* L'orgue, trouvé par elle le lendemain : Reed, et FM à 13. */
        { "Organ",   "1, 100, 1, 0, 13, 30, 100, 0, \"Sine\"" },
        /* HARMONIC À UNE PUISSANCE DE DEUX, 1, 2, 4, 8 ou 16. Entendu par elle
         * le 29 décembre : « entre les différents presets les gammes ne sont
         * pas les mêmes ». Avec la FM ou le LFO, l'oreille suit le TOUR ENTIER
         * de la table, Harmonic fois plus grave que la touche : à 8, trois
         * octaves, la même note ; à 7 (Bell) ou 20 (Siren), une autre note. */
        { "Bell",    "8, 0, 2, 40, 22, 5, 3000" }, { "Robot", "4, 80, 1, 100, 60, 5, 60" },
        { "Siren",   "16, 20, 3, 0, 100, 800, 1200" },
        /* Trouvé à l'oreille par l'utilisatrice, le 26 décembre : « j'ai trouvé
         * un clavecin !!! ». Ses réglages, à l'unité près. */
        { "Harpsichord", "8, 82, 6, 85, 71, 9.63, 1850, 150, \"Saw\"" },
    };
    /* Rangés comme elle l'a fait en y glissant Organ. */
    static const int X[] = { -11, 67, 142, 232, 323, 424, 526 }, LARG[] = { 71, 65, 79, 85, 95, 95, 95 };
    for (int i = 0; i < 7; i++) {
        char t[120];
        snprintf(t, sizeof t, "on mouseUp\n  preset %s\nend mouseUp\n", P[i][1]);
        bouton(P[i][0], "roundRect", X[i], 350, LARG[i], 26, 1, t)->autohilite = 1;
    }

    /* Les flèches d'octave, voulues par elle le 26 décembre, « à droite et à
     * gauche du clavier bien sûr » : un bouton, et son triangle par-dessus. */
    for (int i = 0; i < 2; i++) {
        const char *t = i ? "on mouseUp\n  octaveBy 1\nend mouseUp\n" : "on mouseUp\n  octaveBy -1\nend mouseUp\n";
        int x = i ? 625 : -16;
        bouton(i ? "Higher" : "Lower", "roundRect", x, 388, 32, 112, 0, t)->autohilite = 1;
        bouton(i ? "right" : "left", "polygon", x + 8, 434, 16, 20, 0, t);
        x += MARGE;
        fais("set the points of button \"%s\" to \"%d,434\" & return & \"%d,444\" & return & \"%d,454\"",
             i ? "right" : "left", i ? x + 10 : x + 21, i ? x + 21 : x + 10, i ? x + 10 : x + 21);
    }

    /* Deux octaves, de do3 à do5 : les blanches, puis les noires par-dessus. */
    static const int B[] = { 0, 2, 4, 5, 7, 9, 11 }, M[] = { 1, 3, -1, 6, 8, 10, -1 };
    static const char *const L[] = { "C", "D", "E", "F", "G", "A", "B" };
    for (int noir = 0; noir < 2; noir++)
        for (int i = 0; i < 15; i++) {
            int d = noir ? M[i % 7] : B[i % 7];
            if (d < 0 || (noir && i == 14)) continue;
            char nom[16], t[200];
            snprintf(nom, sizeof nom, "%s%s%d", L[i % 7], noir ? "#" : "", 3 + i / 7);
            snprintf(t, sizeof t, "on mouseDown\n  strike \"%s\"\nend mouseDown\n\n"
                                  "on mouseUp\n  letGo\nend mouseUp\n", nom);
            bouton(nom, "rectangle", 20 + i * 40 + (noir ? 27 : 0), 388,
                   noir ? 26 : 41, noir ? 66 : 112, 0, t);
            if (noir) fais("set the backColor of button \"%s\" to black", nom);
            fais("set the hiliteColor of button \"%s\" to \"90,255,140\"", nom);
        }
    hc_send(c, "openCard");
    return s;
}

/* La pile emporte le module des bulles : donnees/modules/ballons.wasm. */
static Object *avec_bulles(Object *s, const char *chemin)
{
    static unsigned char o[8192];
    FILE *f = chemin ? fopen(chemin, "rb") : NULL;
    size_t n = f ? fread(o, 1, sizeof o, f) : 0;
    if (f) fclose(f);
    if (!n || n == sizeof o || hc_module_pose(s, "ballons", o, n)) {
        fprintf(stderr, "ballons.wasm introuvable : %s\n", chemin ? chemin : "");
        exit(2);
    }
    return s;
}
static int bulles(void) { return 1; }
static int bulle(const char *texte, const int r[4])
{ printf("      bulle %d,%d,%d,%d : %.60s\n", r[0], r[1], r[2], r[3], texte); return 1; }

int main(int argc, char **argv)
{
    static HcHost h;
    h.line = ligne;
    hc_set_host(&h);
    if (argc > 2) return hc_save(avec_bulles(pile(), argv[1]), argv[2]) != 0;
    h.bulles = bulles;
    h.bulle = bulle;

    h.play_wave = onde;
    h.stop_sound = coupe;
    h.global_get = lit;
    puts("== à l'ouverture : l'onde se dessine, et se tait ==");
    Object *s = avec_bulles(pile(), argc > 1 ? argv[1] : NULL);

    puts("== la touche H du clavier, son la3, puis lâchée ==");
    g_tenues = "104";
    hc_do("send \"keyDown h\" to this card");
    hc_send(c, "idle");
    g_tenues = "";
    hc_send(c, "idle");
    hc_send(c, "idle");

    puts("== les préréglages ==");
    static const char *const P[] = { "Whistle", "Reed", "Bell", "Robot", "Harpsichord", "Organ", "Siren" };
    for (int i = 0; i < 7; i++) {
        fais("send mouseUp to button \"%s\"", P[i]);
        fais("send mouseDown to button \"C4\"");
        fais("send mouseUp to button \"C4\"");
    }

    puts("== sinus, triangle, carré, dent de scie : un cycle, sans effet ==");
    static const char *const F[] = { "Sine", "Triangle", "Saw", "Square" };
    fais("preset 1, 0, 1, 0, 0, 5, 200");
    g_montre = 1;
    for (int i = 0; i < 4; i++) {
        fais("send mouseUp to button \"%s\"", F[i]);
        fais("send mouseDown to button \"C4\"");
        fais("send mouseUp to button \"C4\"");
    }
    puts("== le carré, puis la dent de scie, tous les boutons à fond : sans dépasser ==");
    fais("set the thumbPosition of button \"Volume\" to 100");
    fais("set the thumbPosition of button \"Tone\" to 100");
    fais("send \"scrollbarDrag 100\" to button \"Tone\"");
    fais("send mouseDown to button \"C4\"");
    fais("send mouseUp to button \"C4\"");
    fais("send mouseUp to button \"Saw\"");
    fais("send mouseDown to button \"C4\"");
    fais("send mouseUp to button \"C4\"");
    g_montre = 0;
    fais("set the thumbPosition of button \"Volume\" to 85");
    fais("send mouseUp to button \"Siren\"");

    puts("== les flèches : une octave plus haut, puis deux plus bas, et pas trois ==");
    fais("send mouseUp to button \"Whistle\"");
    fais("send mouseUp to button \"Higher\"");
    fais("send mouseDown to button \"C4\"");
    fais("send mouseUp to button \"C4\"");
    for (int i = 0; i < 4; i++) fais("send mouseUp to button \"left\"");
    fais("send mouseDown to button \"C4\"");
    fais("send mouseUp to button \"C4\"");
    fais("if the enabled of button \"Lower\" then put 1 / 0");
    for (int i = 0; i < 2; i++) fais("send \"arrowKey right\" to this card");
    fais("send mouseDown to button \"C4\"");
    fais("send mouseUp to button \"C4\"");
    fais("send mouseUp to button \"Siren\"");

    puts("== le prélude de Bach, en entier ==");
    g_horloge = 1; g_ligne = 32;
    printf("  ");
    fais("send mouseUp to button \"Bach\"");
    printf("\n   %d notes, somme %.0f\n", g_notes, g_somme);
    fais("put the hilite of button \"Bach\" && the hilite of button \"C5\" into card field \"Title\"");
    puts("== H, C, la pièce de Claude, en entier ==");
    g_notes = 0; g_somme = 0; g_ligne = 32; g_ticks += 100;
    printf("  ");
    fais("send mouseUp to button \"Claude\"");
    printf("\n   %d notes, somme %.0f\n", g_notes, g_somme);
    fais("put the hilite of button \"Claude\" && the hilite of button \"C5\" into card field \"Title\"");
    puts("== une flèche pendant qu'il joue le transpose, un clic ailleurs l'arrête ==");
    g_notes = 0; g_somme = 0; g_ligne = 12; g_ticks += 100;
    static const struct { int note; const char *ou; } K[] = { { 4, "660,400" }, { 8, "10,10" }, { 0, NULL } };
    g_clics = (const void *)K;
    printf("  ");
    fais("send mouseUp to button \"Bach\"");
    printf("\n   arrêté après %d notes\n", g_notes);
    puts("== Organ pendant qu'il joue change le son, sans l'arrêter ==");
    g_notes = 0; g_somme = 0; g_ligne = 12; g_ticks += 100;
    static const struct { int note; const char *ou; } O[] = { { 4, "200,363" }, { 8, "10,10" }, { 0, NULL } };
    g_clics = (const void *)O;
    printf("  ");
    fais("send mouseUp to button \"Bach\"");
    printf("\n   arrêté après %d notes\n", g_notes);
    g_horloge = 0;
    fais("send mouseUp to button \"Siren\"");

    puts("== Bach, puis Sound, puis Claude : un seul à la fois ==");
    g_horloge = 1; g_notes = 0; g_somme = 0; g_ligne = 12; g_ticks += 100;
    static const struct { int note; const char *ou; } E[] = { { 4, "600,20" }, { 0, NULL } };
    g_clics = (const void *)E;
    printf("  ");
    fais("send mouseUp to button \"Bach\"");
    printf("\n   %d notes\n", g_notes);
    fais("if the hilite of button \"Bach\" or not the hilite of button \"Sound\" then put 1 / 0");
    g_ticks += 100; g_notes = 0;
    static const struct { int note; const char *ou; } G[] = { { 4, "10,10" }, { 0, NULL } };
    g_clics = (const void *)G;
    printf("  ");
    fais("send mouseUp to button \"Claude\"");
    printf("\n   %d notes\n", g_notes);
    fais("if the hilite of button \"Claude\" or the hilite of button \"Sound\" then put 1 / 0");
    g_horloge = 0; g_ticks += 100;

    puts("== Sound : la note tient, et suit la vitesse ==");
    fais("send mouseUp to button \"Sound\"");
    fais("set the thumbPosition of button \"Speed\" to 110");
    fais("send \"scrollbarDrag 110\" to button \"Speed\"");
    fais("send mouseUp to button \"Sound\"");
    puts("== les bulles : chaque bouton nommé a la sienne ==");
    for (int i = 0; i < c->nparts; i++) {
        const char *nom = c->parts[i]->name;
        if (c->parts[i]->type != OBJ_BUTTON || strpbrk(nom, "345")) continue;
        printf("   %s\n", nom);
        hc_send(c->parts[i], "mouseEnter");
    }
    puts("   une touche du piano, et un champ : rien");
    fais("send mouseEnter to button \"C4\"");
    fais("send mouseEnter to card field \"Says\"");
    hc_free(s);
    return 0;
}
