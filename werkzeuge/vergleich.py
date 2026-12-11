#!/usr/bin/env python3
"""vergleich.py [skript …] [--maschine falcon,tt] [--mb 4] – spielt jedes Eingabeskript auf dem PC und in Hatari und vergleicht den Spielzustand Zeile für Zeile.
Erste Zeile eines Skripts: '# spiel ERITRA'. Letzte Zeile der Ausgabe: 'ergebnis vergleich: GLEICH' oder 'ergebnis vergleich: VERSCHIEDEN'."""
import argparse, glob, os, re, shutil, subprocess, sys
B = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); sys.path.insert(0, B + "/werkzeuge")
from hatari_lauf import lauf
SPENDER = "GRAB"                                                   # HASCS-III-Spiel, aus dem Zeichensatz und Fensterbilder kommen


def ordner(ziel, spiel):
    shutil.rmtree(ziel, ignore_errors=True); os.makedirs(ziel + "/SPIELE")
    shutil.copytree(B + "/spiele/monster", ziel + "/monster")
    for s in ({spiel, SPENDER} if spiel != "*" else {s for s in os.listdir(B + "/spiele") if s != "monster"}): shutil.copytree(f"{B}/spiele/{s}", f"{ziel}/SPIELE/{s}")      # "*": alle, für die Spielauswahl


def main(skripte, maschinen, mb, zeit):
    gut = True
    for sk in skripte:
        n = os.path.splitext(os.path.basename(sk))[0]; spiel = re.match(r"# spiel (\S+)", open(sk).readline())[1]; pc = f"{B}/build/lauf/{n}-pc"; ordner(pc, spiel)
        r = subprocess.run([B + "/build/pc/probe", "SPIELE", spiel, os.path.abspath(sk), "PC.TXT"], cwd=pc, capture_output=True, text=True, timeout=120); soll = open(pc + "/PC.TXT", encoding="utf-8").read().split("\n")
        if r.returncode: print(f"{n}: PC-Lauf endet mit {r.returncode}: {r.stderr[-300:]}"); gut = False; continue
        for m in maschinen:
            st = f"{B}/build/lauf/{n}-{m}"; ordner(st, spiel); shutil.copy(sk, st + "/TEST.SKR"); open(st + "/PROBE.INF", "w").write(f"SPIELE\n{spiel}\nTEST.SKR\nATARI.TXT\n")
            ok, dauer, neben = lauf(B + "/build/atari/probe.prg", st, m, mb, zeit); p = st + "/ATARI.TXT"; ist = open(p, encoding="utf-8", errors="replace").read().replace("\r", "").split("\n") if os.path.exists(p) else []
            ab = next((i for i in range(max(len(soll), len(ist))) if i >= len(soll) or i >= len(ist) or soll[i] != ist[i]), None); info = open(st + "/ENDE.TXT").read().replace("\n", ", ") if ok else "Programm kam nicht zum Ende"
            print(f"{n} auf {m} mit {mb} MB: {'gleich' if ab is None and ok else 'VERSCHIEDEN'}, {len([z for z in soll if z.startswith('==')])} Zustände, {dauer:.0f} s; {info}")
            if ab is not None or not ok:
                gut = False
                if ab is not None: print("  nach:", next((soll[j] for j in range(min(ab, len(soll) - 1), -1, -1) if soll[j].startswith("==")), "Anfang")); print("  PC:   ", soll[ab][:230] if ab < len(soll) else "(Ende)"); print("  Atari:", ist[ab][:230] if ab < len(ist) else "(Ende)")
    return gut


if __name__ == "__main__":
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter); a.add_argument("skripte", nargs="*"); a.add_argument("--maschine", default="falcon,tt"); a.add_argument("--mb", type=int, default=4); a.add_argument("--zeit", type=int, default=120); x = a.parse_args()
    ok = main(x.skripte or sorted(glob.glob(B + "/tests/*.skr")), x.maschine.split(","), x.mb, x.zeit); print(f"ergebnis vergleich: {'GLEICH' if ok else 'VERSCHIEDEN'}"); sys.exit(not ok)
