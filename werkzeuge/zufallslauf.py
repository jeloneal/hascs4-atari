#!/usr/bin/env python3
"""zufallslauf.py <probe_a> <probe_b> [n] [schritte] – spielt n Zufallsverläufe (feste Saat) mit zwei PC-Prüfständen und vergleicht den Spielzustand Zeile für Zeile.
Jeder Verlauf: eines der Testskripte (eritra2, flut1, grab1) als Anfang, dann `schritte` zufällige Bewegungen (Ziffernblock 1-9).
Letzte Zeile: 'ergebnis zufallslauf: GLEICH' oder 'ergebnis zufallslauf: VERSCHIEDEN'."""
import os, random, re, subprocess, sys
B = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); sys.path.insert(0, B + "/werkzeuge")
import vergleich
ANFANG = ("eritra2", "flut1", "grab1")


def skript(i, schritte):
    q = open(f"{B}/tests/{ANFANG[i % 3]}.skr").read().rstrip("\n").split("\n"); z = random.Random(1000 + i)
    return "\n".join(q + [f"t {z.choice('12346789')}" for _ in range(schritte)]) + "\n"


def spielen(probe, ordner, text):
    spiel = re.match(r"# spiel (\S+)", text)[1]; vergleich.ordner(ordner, spiel); open(ordner + "/LAUF.SKR", "w").write(text)
    r = subprocess.run([probe, "SPIELE", spiel, "LAUF.SKR", "PC.TXT"], cwd=ordner, capture_output=True, text=True, timeout=300, errors="replace")
    aus = open(ordner + "/PC.TXT", encoding="utf-8", errors="replace").read().split("\n") if os.path.exists(ordner + "/PC.TXT") else []
    return r.returncode, r.stderr[-600:], aus


def main(a, b, n=24, schritte=250):
    gut = True
    for i in range(int(n)):
        t = skript(i, int(schritte)); ra, ea, sa = spielen(os.path.abspath(a), f"{B}/build/lauf/zufall-a", t); rb, eb, sb = spielen(os.path.abspath(b), f"{B}/build/lauf/zufall-b", t)
        name = f"Verlauf {i} ({ANFANG[i % 3]} + {schritte} Schritte)"
        if rb or ra:
            print(f"{name}: Prüfstand endet mit {ra} / {rb}\n  {eb or ea}"); gut = False; continue
        ab = next((k for k in range(max(len(sa), len(sb))) if k >= len(sa) or k >= len(sb) or sa[k] != sb[k]), None)
        if ab is None: print(f"{name}: gleich, {len([z for z in sa if z.startswith('==')])} Zustände"); continue
        gut = False; print(f"{name}: VERSCHIEDEN")
        print("  nach:", next((sa[j] for j in range(min(ab, len(sa) - 1), -1, -1) if sa[j].startswith("==")), "Anfang"))
        print("  soll:", sa[ab][:230] if ab < len(sa) else "(Ende)"); print("  ist: ", sb[ab][:230] if ab < len(sb) else "(Ende)")
        break
    print(f"ergebnis zufallslauf: {'GLEICH' if gut else 'VERSCHIEDEN'}"); return gut


if __name__ == "__main__":
    if len(sys.argv) < 3: sys.exit(__doc__)
    sys.exit(not main(*sys.argv[1:]))
