#!/usr/bin/env python3
"""zip_vers_bin.py -- un zip du Finder, plein de piles HyperCard, vers des .bin

    python3 -I zip_vers_bin.py piles.zip sortie/

Le Finder range les ressources d'un fichier (icones, palettes, sons) a cote de
lui, dans __MACOSX/.../._Nom, au format AppleDouble. On les recolle : un
MacBinary II par pile dans sortie/, et ses sons << snd >> dans sortie/sounds/.
Le bilan dit ce que chaque pile emporte. Le zip n'est jamais modifie.

Fait le 28 decembre pour les quinze quizz << Qui suis-je ? >>.
"""
import binascii, os, re, struct, sys, wave, zipfile


def entrees(a):
    """Les morceaux d'un AppleDouble : 2, les ressources ; 9, le Finder."""
    if len(a) < 26 or a[:4] != b"\0\5\x16\7":
        return {}
    n = struct.unpack(">H", a[24:26])[0]
    r = {}
    for i in range(n):
        k, o, l = struct.unpack(">3I", a[26 + i * 12:38 + i * 12])
        r[k] = a[o:o + l]
    return r


def ressources(r):
    if len(r) < 16:
        return []
    d, m, _, ml = struct.unpack(">4I", r[:16])
    c = r[m:m + ml]
    if len(c) < 30:
        return []
    tl, nl = struct.unpack(">HH", c[24:28])
    out = []
    for i in range(struct.unpack(">h", c[tl:tl + 2])[0] + 1):
        t, nb, p = struct.unpack(">4sHH", c[tl + 2 + i * 8:tl + 10 + i * 8])
        for j in range(nb + 1):
            q = tl + p + j * 12
            num, no, at = struct.unpack(">hHI", c[q:q + 8])
            at &= 0xFFFFFF
            nom = "" if no == 0xFFFF else c[nl + no + 1:nl + no + 1 + c[nl + no]].decode("mac_roman")
            l = struct.unpack(">I", r[d + at:d + at + 4])[0]
            out.append((t.decode("mac_roman"), num, nom, r[d + at + 4:d + at + 4 + l]))
    return out


def son(b):
    """Un << snd >> simple, 8 bits, un canal, non compresse ; sinon None."""
    f = struct.unpack(">H", b[:2])[0]
    p = 4 + 6 * struct.unpack(">H", b[2:4])[0] if f == 1 else 4
    for i in range(struct.unpack(">H", b[p:p + 2])[0]):
        cmd, _, x = struct.unpack(">HhI", b[p + 2 + i * 8:p + 10 + i * 8])
        if cmd in (0x8050, 0x8051):
            _, n, taux, _, _, code = struct.unpack(">IIIIIB", b[x:x + 21])
            return (round(taux / 65536), b[x + 22:x + 22 + n]) if code == 0 else None
    return None


def macbinaire(nom, finder, d, r):
    n = nom.encode("mac_roman", "replace")[:63]
    h = bytearray(128)
    h[1] = len(n)
    h[2:2 + len(n)] = n
    h[65:73], h[73], h[101] = finder[:8], finder[8] & ~1, finder[9]
    h[83:91] = struct.pack(">II", len(d), len(r))
    h[122] = h[123] = 129
    h[124:126] = struct.pack(">H", binascii.crc_hqx(bytes(h[:124]), 0))
    plein = lambda b: b + b"\0" * (-len(b) % 128)
    return bytes(h) + plein(d) + plein(r)


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    z, sortie = zipfile.ZipFile(sys.argv[1]), sys.argv[2]
    os.makedirs(os.path.join(sortie, "sounds"), exist_ok=True)
    noms, piles = set(z.namelist()), 0
    propre = lambda s: re.sub(r"[/:\0]", "-", s).strip().lstrip(".") or "sans nom"
    for n in sorted(noms):
        base = n.rsplit("/", 1)[-1]
        if n.startswith("__MACOSX/") or n.endswith("/") or base.startswith("."):
            continue
        d = z.read(n)
        if d[4:8] != b"STAK":                 # le premier bloc d'une pile
            continue
        double = "__MACOSX/" + n[:len(n) - len(base)] + "._" + base
        e = entrees(z.read(double)) if double in noms else {}
        r, finder = e.get(2, b""), (e.get(9, b"") + b"\0" * 16)[:16]
        if finder[:4] == b"\0\0\0\0":
            finder = b"STAKWILD" + finder[8:]
        with open(os.path.join(sortie, propre(base) + ".bin"), "wb") as f:
            f.write(macbinaire(base, finder, d, r))
        compte, joues = {}, []
        for t, num, nom, b in ressources(r):
            compte[t] = compte.get(t, 0) + 1
            if t == "snd ":
                s = son(b)
                joues.append((nom or str(num)) + ("" if s else " (non extrait)"))
                if s:
                    with wave.open(os.path.join(sortie, "sounds", propre(nom or str(num)) + ".wav"), "wb") as w:
                        w.setnchannels(1); w.setsampwidth(1); w.setframerate(s[0]); w.writeframes(s[1])
        piles += 1
        print(f"{base} : " + (", ".join(f"{v} {k.strip()}" for k, v in sorted(compte.items())) or "SANS RESSOURCES")
              + (" ; sons : " + ", ".join(joues) if joues else ""))
    print(f"{piles} pile(s)")


if __name__ == "__main__":
    main()
