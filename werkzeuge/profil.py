#!/usr/bin/env python3
"""profil.py <skript> [falcon|tt] – wo bleibt die Zeit auf dem Atari? Spielt tests/<skript>.skr mit dem eingebauten 200-Hz-Profiler in Hatari und listet die Funktionen."""
import os, re, shutil, subprocess, sys
B = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); sys.path.insert(0, B + "/werkzeuge")
import vergleich
from hatari_lauf import lauf


def symbole(prg):
    R = os.path.expanduser("~/tools/mint/root"); env = dict(os.environ, PATH=R + "/usr/bin:" + os.environ["PATH"], LD_LIBRARY_PATH=f"{R}/usr/lib/x86_64-linux-gnu:{R}/usr/lib")
    z = [x.split() for x in subprocess.run(["m68k-atari-mint-nm", "-n", prg], capture_output=True, text=True, env=env, check=True).stdout.split("\n")]
    return sorted((int(x[0], 16), x[2].lstrip("_")) for x in z if len(x) == 3 and x[1] in "tT" and not x[2].endswith(".o") and not x[2].startswith((".L", "L")) )


def main(skript, maschine="falcon", n=22):
    n = int(n)
    sk = f"{B}/tests/{skript}.skr"; spiel = re.match(r"# spiel (\S+)", open(sk).readline())[1]; z = f"{B}/build/lauf/profil-{skript}-{maschine}"; vergleich.ordner(z, spiel); shutil.copy(sk, z + "/TEST.SKR")
    open(z + "/PROBE.INF", "w").write(f"SPIELE\n{spiel}\nTEST.SKR\nATARI.TXT\n"); open(z + "/PROFIL.INF", "w").write(os.environ.get("PROFIL_AB", "8") + "\n")  # PROFIL_AB=n: erst nach n Zuständen zählen (7 = ab der letzten Eingabe vor dem ersten Text)
    if os.environ.get("PROFIL_BILD"): open(z + "/BILD.INF", "w").write("an\n")  # Bild an: Anzeige auf dem Schirm (Farbe, wenn der Monitor sie kann)
    if os.environ.get("PROFIL_SICHT"): open(z + "/SICHTZEIT.INF", "w").write("an\n")  # 480 Schritte im Kreis am Ende (Aufgabe sicht)
    if os.environ.get("PROFIL_SCHWARZ"): open(z + "/SCHWARZ.INF", "w").write("ja\n")
    ok, dauer, _ = lauf(B + "/build/atari/probe.prg", z, maschine, 4, 240)
    if not ok: sys.exit("Programm kam nicht zum Ende")
    t = open(z + "/PROFIL.TXT").read().split("\n"); s = symbole(B + "/build/atari/probe.prg"); v = int(t[0].split()[1], 16) - next(a for a, x in s if x == "main"); aussen = int(t[1].split()[1]); d = {}; i = 0
    for a, c in ((int(x.split()[0], 16) - v, int(x.split()[1])) for x in t[2:] if x):
        while i + 1 < len(s) and s[i + 1][0] <= a + 7: i += 1
        d[s[i][1]] = d.get(s[i][1], 0) + c
    ges = sum(d.values()) + aussen; zuege = len([x for x in open(z + "/TAKT.TXT") if re.search(r"bis (\d+) vor", x) and int(re.search(r"bis (\d+) vor", x)[1]) > 8])
    print(f"{skript} auf {maschine}: {ges * 5 / 1000:.1f} s in {zuege} Zügen, {ges * 5 / max(1, zuege):.0f} ms je Zug; außerhalb des Programms (TOS) {100 * aussen / ges:.1f} %"); k = 0
    for f, c in sorted(d.items(), key=lambda x: -x[1])[:n]: k += c; print(f"  {100 * c / ges:5.1f} %  zusammen {100 * k / ges:5.1f} %  {f}")


if __name__ == "__main__": main(*(sys.argv[1:] or ["eritra2"]))
