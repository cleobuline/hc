/* LE PETIT PROGRAMME QUI ÉCOUTE LE MIDI, sur Mac. Écrit le 27 décembre pour
 * l'essai du Galaxy, et essayé par l'utilisatrice : il lit toutes les notes.
 * C'est de lui que partira l'entrée MIDI de HC (docs/projets/supercollider.md).
 *
 *     clang -w midi.c -o midi -framework CoreMIDI -framework CoreFoundation && ./midi
 *
 * Brancher le clavier d'abord : les sources ne sont cherchées qu'au départ. */
#include <CoreMIDI/CoreMIDI.h>
#include <stdio.h>
static const char *N[] = {"Do","Do#","Re","Re#","Mi","Fa","Fa#","Sol","Sol#","La","La#","Si"};
static int tete, k, v[2];
static void octet(int x) {
  if (x >= 0xF8) return;
  if (x >= 0x80) { tete = x; k = 0; return; }
  if (!tete || tete >= 0xF0) return;
  int c = tete & 0xF0;
  v[k++] = x;
  if (k < ((c == 0xC0 || c == 0xD0) ? 1 : 2)) return;
  k = 0;
  if (c == 0x90 && v[1]) printf("%s%d  enfoncee, force %d\n", N[v[0] % 12], v[0] / 12 - 1, v[1]);
  else if (c == 0x80 || c == 0x90) printf("%s%d  relachee\n", N[v[0] % 12], v[0] / 12 - 1);
  else if (c == 0xB0) printf("bouton %d : %d\n", v[0], v[1]);
  else printf("autre message %02X\n", tete);
  fflush(stdout);
}
static void recu(const MIDIPacketList *l, void *a, void *b) {
  const MIDIPacket *p = &l->packet[0];
  for (UInt32 i = 0; i < l->numPackets; i++) {
    for (int j = 0; j < p->length; j++) octet(p->data[j]);
    p = MIDIPacketNext(p);
  }
}
int main(void) {
  MIDIClientRef c; MIDIPortRef port;
  MIDIClientCreate(CFSTR("essai"), NULL, NULL, &c);
  MIDIInputPortCreate(c, CFSTR("entree"), recu, NULL, &port);
  ItemCount n = MIDIGetNumberOfSources();
  printf("%d source(s) MIDI\n", (int)n);
  for (ItemCount i = 0; i < n; i++) {
    MIDIEndpointRef s = MIDIGetSource(i);
    CFStringRef nom = NULL; char t[256] = "?";
    MIDIObjectGetStringProperty(s, kMIDIPropertyDisplayName, &nom);
    if (nom) CFStringGetCString(nom, t, sizeof t, kCFStringEncodingUTF8);
    printf("j'ecoute : %s\n", t);
    MIDIPortConnectSource(port, s, NULL);
  }
  fflush(stdout);
  CFRunLoopRun();
}
