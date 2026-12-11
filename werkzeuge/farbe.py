#!/usr/bin/env python3
"""farbe.py <spielordner> [hascs4-sprites] – legt <spielordner>/FARBE16.DAT (TT) und FARBE256.DAT (Falcon) an: die Farbbilder von HASCS IV zu den Kacheln dieses Spiels, für den Atari umgerechnet und schon in Bitebenen.
Die Kacheln holt der PC-Prüfstand (HASCS_BAENKE); zu jeder sucht HASCS IV sein Farbbild über crc32 der 32 Bytes (Graphics.c, SpriteContentHash), zuerst in sprites/spiele/<Spiel>/, dann in sprites/.
Je Bild 48x48 RGBA, hier auf 16x16 verkleinert (Mittel über 3x3), deckend ab Alpha 128. Zwei Paletten: 16 Farben (TT) und 256 (Falcon), Farbe 0 weiß und 1 schwarz (Papier und Tinte für Text).

Aufbau, alles Big-Endian: "HFB4" bzw. "HFB8", u16 Fassung 1, u16 Anzahl n; 16 bzw. 256 x RGB; n Einträge nach Hash aufsteigend:
  u32 Hash, u8 Art (1: hat durchsichtige Punkte), u8 0, 16 Worte Maske (1 = deckend, je Zeile ein Wort), 16 * E Worte Ebenen (E = 4 oder 8; Zeile j, Ebene e an Stelle j * E + e;
  das höchste Bit ist der linke Punkt). Genau so liegt ein Bild im Farbschirm des Atari; geladen wird ohne Umrechnen. Bis 09.12.2026 gab es stattdessen FARBE.DAT mit Farbnummern (Fassung 1, "HFRB")."""
import collections, glob, os, re, shutil, struct, subprocess, sys, zlib
from PIL import Image
B = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); sys.path.insert(0, B + "/werkzeuge")
import vergleich
ORDNER = {"ERITRA": "HASCS_Allein_in_Eritra", "FLUT": "HASCS_II_Die_Grosse_Flut", "GRAB": "HASCS_III_Das_Grab_von_Manuleos"}      # unser Spielordner -> der von HASCS IV


def baenke(spiel):
    d = f"{B}/build/lauf/baenke-{spiel}"; vergleich.ordner(d, spiel); open(d + "/s.skr", "w").write("# x\n")
    subprocess.run([B + "/build/pc/probe", "SPIELE", spiel, "s.skr", "OUT.TXT"], cwd=d, env=dict(os.environ, HASCS_BAENKE="BAENKE.BIN"), capture_output=True, timeout=120)
    b = open(d + "/BAENKE.BIN", "rb").read(); return [b[i:i + 32] for i in range(0, len(b), 32)]


def haeufigkeit(spiel):
    """wie oft jede Kachel in den Spielbildern der Testskripte dieses Spiels vorkommt (PC-Prüfstand, HASCS_BILDER)"""
    zahl = collections.Counter()
    for skr in glob.glob(B + "/tests/*.skr"):
        if re.match(r"# spiel (\S+)", open(skr).readline())[1] != spiel: continue
        d = f"{B}/build/lauf/farbe-{spiel}"; vergleich.ordner(d, spiel); b = d + "/bilder"; os.makedirs(b)
        subprocess.run([B + "/build/pc/probe", "SPIELE", spiel, os.path.abspath(skr), "OUT.TXT"], cwd=d, env=dict(os.environ, HASCS_BILDER=b), capture_output=True, timeout=300)
        for f in glob.glob(b + "/*.pbm"):
            raw = open(f, "rb").read()[-32000:]
            for ty in range(25):
                for tx in range(40): zahl[zlib.crc32(bytes(raw[(ty * 16 + j) * 80 + tx * 2 + i] for j in range(16) for i in range(2)))] += 1
        shutil.rmtree(d)
    return zahl


def palette(pixel, n):
    """n Farben: 0 weiß, 1 schwarz, der Rest Median-Cut über die deckenden Punkte"""
    if not pixel: return [(255, 255, 255), (0, 0, 0)] + [(0, 0, 0)] * (n - 2)
    m = Image.new("RGB", (len(pixel), 1)); m.putdata(pixel); q = m.quantize(n - 2, method=Image.MEDIANCUT); p = q.getpalette()[:3 * (n - 2)]
    rest = [tuple(p[i:i + 3]) for i in range(0, len(p), 3)]; rest += [(0, 0, 0)] * (n - 2 - len(rest))
    return [(255, 255, 255), (0, 0, 0)] + rest


def naechste(pal, c, merk):
    if c not in merk: merk[c] = min(range(len(pal)), key=lambda i: (pal[i][0] - c[0]) ** 2 * 3 + (pal[i][1] - c[1]) ** 2 * 4 + (pal[i][2] - c[2]) ** 2 * 2)
    return merk[c]


def main(spiel, sprites=os.path.expanduser("~/hascs-original/hascs/sprites")):
    kacheln = baenke(spiel); bilder = {}
    for k in kacheln:
        h = zlib.crc32(k)
        if h in bilder or not any(k): continue
        for d in (f"{sprites}/spiele/{ORDNER.get(spiel, spiel)}", sprites):
            p = f"{d}/{h:08x}.png"
            if os.path.exists(p): bilder[h] = Image.open(p).convert("RGBA").resize((16, 16), Image.BOX); break
    zahl = haeufigkeit(spiel)      # die Palette nach dem, was auf dem Schirm steht: jedes Bild einmal, dazu so oft, wie es in den Testläufen vorkam (höchstens 200-mal)
    pixel = [px[:3] for h, im in bilder.items() for _ in range(1 + min(zahl[h], 200)) for px in im.getdata() if px[3] >= 128]
    p16, p256 = palette(pixel, 16), palette(pixel, 256); m16, m256 = {}, {}
    def ebenen(farben, eb):
        return b"".join(struct.pack(">H", sum(((farben[y * 16 + x] >> e) & 1) << (15 - x) for x in range(16))) for y in range(16) for e in range(eb))
    groesse = []
    for eb, pal, merk in ((4, p16, m16), (8, p256, m256)):
        aus = bytearray(b"HFB%d" % eb + struct.pack(">HH", 1, len(bilder)))
        for c in pal: aus += bytes(c)
        for h in sorted(bilder):
            px = list(bilder[h].getdata()); deckend = [a[3] >= 128 for a in px]
            farben = [naechste(pal, a[:3], merk) if d else 0 for a, d in zip(px, deckend)]
            maske = b"".join(struct.pack(">H", sum(1 << (15 - x) for x in range(16) if deckend[y * 16 + x])) for y in range(16))
            aus += struct.pack(">IBB", h, 0 if all(deckend) else 1, 0) + maske + ebenen(farben, eb)
        open(f"{B}/spiele/{spiel}/FARBE{1 << eb}.DAT", "wb").write(aus); groesse.append(len(aus) // 1024)
    alt = f"{B}/spiele/{spiel}/FARBE.DAT"
    if os.path.exists(alt): os.remove(alt)
    print(f"{spiel}: {len(set(zlib.crc32(k) for k in kacheln if any(k)))} verschiedene Kacheln, {len(bilder)} mit Farbbild; FARBE16.DAT {groesse[0]} KB, FARBE256.DAT {groesse[1]} KB")


if __name__ == "__main__":
    for s in (sys.argv[1:] or ORDNER): main(s)
