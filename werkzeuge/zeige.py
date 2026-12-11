#!/usr/bin/env python3
"""zeige.py <skript> [falcon|tt] [eingaben] [ziel.png] – spielt ein Skript (höchstens so viele Eingaben) in Hatari auf dem echten Bildschirm und macht am Ende ein Foto."""
import glob, os, re, shutil, sys
B = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); sys.path.insert(0, B + "/werkzeuge")
import vergleich
from hatari_lauf import lauf


def main(skript, maschine="falcon", eingaben="60", ziel=""):
    q = open(f"{B}/tests/{skript}.skr").read().split("\n"); spiel = re.match(r"# spiel (\S+)", q[0])[1]; z = f"{B}/build/lauf/zeige-{maschine}"; vergleich.ordner(z, spiel); k = [x for x in q if x and x[0] != "#"][:int(eingaben)]
    open(z + "/TEST.SKR", "w").write("\n".join(k) + "\n"); open(z + "/PROBE.INF", "w").write(f"SPIELE\n{spiel}\nTEST.SKR\nATARI.TXT\n"); open(z + "/SCHIRM.INF", "w").write("an\n")
    if os.environ.get("ZEIGE_SCHWARZ"): open(z + "/SCHWARZ.INF", "w").write("ja\n")      # schwarzweiß erzwingen
    elif os.path.exists(z + "/SCHWARZ.INF"): os.remove(z + "/SCHWARZ.INF")
    lauf(B + "/build/atari/probe.prg", z, maschine, 4, 25); b = sorted(glob.glob(z + ".hatari/*.png"))
    if not b: sys.exit("kein Bild: " + open(z + ".hatari/log").read()[-600:])
    ziel = ziel or f"{B}/build/{skript}-{maschine}.png"; shutil.copy(b[-1], ziel); n = open(z + "/ATARI.TXT", encoding="utf-8", errors="replace").read().count("=="); print(ziel, f"nach {n} Zuständen")


if __name__ == "__main__": main(*sys.argv[1:])
