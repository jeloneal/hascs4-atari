#!/usr/bin/env python3
"""takt.py [repo] – Zugzeit und freier Speicher in Hatari, schwarzweiß (SCHWARZ.INF) gegen Farbe, auf TT und Falcon (dort auch mit 16 Farben, FARBE16.INF), für grab1, eritra2 und flut1."""
import os, re, sys, shutil
R = sys.argv[1] if len(sys.argv) > 1 else os.path.dirname(os.path.dirname(os.path.abspath(__file__))); sys.path.insert(0, R + "/werkzeuge"); import vergleich
from hatari_lauf import lauf
for skr in ("grab1", "eritra2", "flut1"):
    q = open(f"{R}/tests/{skr}.skr").read(); spiel = re.match(r"# spiel (\S+)", q)[1]
    for m in ("tt", "falcon"):
        e = []
        for art in ("schwarz", "farbe") + (("farbe16",) if m == "falcon" else ()):
            z = f"{R}/build/lauf/takt-{art}"; vergleich.ordner(z, spiel); open(z + "/TEST.SKR", "w").write(q); open(z + "/PROBE.INF", "w").write(f"SPIELE\n{spiel}\nTEST.SKR\nATARI.TXT\n")
            if art == "schwarz": open(z + "/SCHWARZ.INF", "w").write("ja\n")
            if art == "farbe16": open(z + "/FARBE16.INF", "w").write("ja\n")
            open(z + "/BILD.INF", "w").write("an\n")
            lauf(R + "/build/atari/probe.prg", z, m, 4, 240)
            t = [int(x[1]) for x in re.finditer(r"^(\d+) ms bis (\d+) vor:", open(z + "/TAKT.TXT").read(), re.M) if int(x[2]) > 8]
            frei = re.search(r"jetzt (\d+)", open(z + "/ENDE.TXT").read())[1]
            e.append(f"{art} {sum(t) // len(t)} ms, frei {int(frei) // 1024} KB")
        print(skr, m, " | ".join(e))
