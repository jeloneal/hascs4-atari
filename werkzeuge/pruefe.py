#!/usr/bin/env python3
"""pruefe.py <aufgabe> – Prüfer der Aufgaben für das lokale Modell. Letzte Zeile: 'ergebnis <aufgabe>: MATCH' oder 'ergebnis <aufgabe>: DIFFER'.

leinwand: 1. Zufallsfälle auf dem PC (neu gegen alt, mit Speicherprüfung), 2. Zeit auf dem TT in Hatari, 3. ganze Spielläufe auf dem TT gegen den PC.
welt, rahmen, werte, meldungen, fenster: 1. Zufallsfälle auf dem PC gegen eine langsame Vergleichsfassung, 2. Zeitgrenzen auf dem TT in Hatari, 3. der ganze Prüfstand baut."""
import os, re, shutil, subprocess, sys
B = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); sys.path.insert(0, B + "/werkzeuge")
from hatari_lauf import lauf
FAKTOR = {"Fenster": 12, "Bildstreifen": 5, "ScrollUp": 10}         # so viel schneller als das Original muss es auf dem TT sein


def baue(*ziele):
    r = subprocess.run(["make", "-s", "-j8", *ziele], cwd=B, capture_output=True, text=True)
    if r.returncode: print("DIFF  Bau fehlgeschlagen:"); print("\n".join(z for z in (r.stdout + r.stderr).split("\n") if "error" in z or "undefined" in z or "warning" in z)[:2500] or (r.stdout + r.stderr)[-1500:])
    return r.returncode == 0


def leinwand():
    q = open(B + "/plattform/leinwand_schnell.inc", encoding="utf-8").read()
    if re.search(r"\b(?:__asm__|asm)\b", q): print("DIFF  kein Assembler: die Datei muss auch auf dem PC laufen"); return False
    if not baue("build/pc/leinwand"): return False
    try: r = subprocess.run([B + "/build/pc/leinwand"], capture_output=True, text=True, timeout=240, errors="replace")
    except subprocess.TimeoutExpired: print("DIFF  Zufallsfälle auf dem PC: nach 240 s nicht fertig (Endlosschleife?)"); return False
    print("1. PC, Zufallsfälle gegen die alte Routine:"); print((r.stdout + r.stderr)[:2500])
    if r.returncode: return False
    if not baue("build/atari/leinwand.prg"): return False
    z = B + "/build/lauf/leinwand"; shutil.rmtree(z, ignore_errors=True); os.makedirs(z); ok, dauer, _ = lauf(B + "/build/atari/leinwand.prg", z, "tt", 4, 120)
    if not ok: print("DIFF  Testprogramm kam auf dem TT (Hatari) nicht zum Ende: Absturz oder Endlosschleife"); return False
    t = open(z + "/TEST.TXT", errors="replace").read(); m = open(z + "/ZEIT.TXT").read(); print("2. TT in Hatari, 4 MB, ohne FPU:"); print(t + m)
    if "DIFF" in t: return False
    gut = True; zeiten = re.findall(r"ZEIT (\w+)[^:]*: alt (\d+) us, neu (\d+) us", m)
    for n, alt, neu in zeiten:
        f = int(alt) / max(1, int(neu)); zu = f < FAKTOR[n]; gut &= not zu; print(f"{'DIFF  ' if zu else ''}{n}: {f:.1f}-mal so schnell, verlangt {FAKTOR[n]}-mal")
    if len(zeiten) != 3 or not gut: return False
    if not baue("pc", "atari"): return False
    r = subprocess.run(["python3", "werkzeuge/vergleich.py", "tests/flut1.skr", "tests/eritra2.skr", "tests/grab1.skr", "--maschine", "tt"], cwd=B, capture_output=True, text=True); print("3. Spielläufe PC gegen TT:"); print(r.stdout[-2000:])
    return r.returncode == 0


# Teile der Anzeige: Zeitgrenzen in Mikrosekunden auf dem TT
GRENZE = {"welt": {"alles": 10000, "nichts": 4500, "schritt": 13000}, "rahmen": {"alles": 5000, "nichts": 300, "name": 2000},
          "werte": {"alles": 30000, "nichts": 1000, "tp": 13000}, "meldungen": {"alles": 18000, "nichts": 1500, "neu": 18000}, "spielwahl": {"start": 250000, "taste": 20000},
          "tastatur": {"taste": 100}, "zeiger": {"bewegen": 400, "weg": 400},
          "farbkachel": {"umrechnen8": 1700, "planar4": 40, "planar8": 70, "zweifarbig4": 60, "zweifarbig8": 100}, "farbzeiger": {"bewegen4": 500, "bewegen8": 800},
          "farbe_anzeige": {"alles": 90000, "nichts": 15000, "schritt": 90000, "alles8": 200000, "nichts8": 30000, "schritt8": 200000},
          "fenster": {"alles": 12000, "nichts": 9000, "marke": 9500}}
# Aufgaben, die an der Datei eines anderen Teils arbeiten (gleicher Test, eigene Zeitgrenzen)
GRENZE["farbe_langwort"] = {"alles": 76000, "nichts": 8000, "schritt": 81000, "alles8": 93000, "nichts8": 8500, "schritt8": 91000}      # Aufgabe 09.12.2026: Langwort-Tricks, Vergleichslösung 74 / 7,3 / 77,5 / 90 / 7,8 / 88,5 ms
DATEI = {"farbe_langwort": "farbe_anzeige"}


def teil(aufgabe):
    n = DATEI.get(aufgabe, aufgabe); grenze = GRENZE[aufgabe]
    q = open(f"{B}/plattform/{n}.c", encoding="utf-8").read()
    if re.search(r"\b(?:__asm__|asm)\b", q): print("DIFF  kein Assembler: die Datei muss auch auf dem PC laufen"); return False
    if not baue(f"build/pc/test_{n}"): return False
    try: r = subprocess.run([f"{B}/build/pc/test_{n}"], capture_output=True, text=True, timeout=240, errors="replace")
    except subprocess.TimeoutExpired: print("DIFF  Zufallsfälle auf dem PC: nach 240 s nicht fertig (Endlosschleife?)"); return False
    print("1. PC, Zufallsfälle:"); print((r.stdout + r.stderr)[:2500])
    if r.returncode: return False
    if not baue(f"build/atari/test_{n}.prg"): return False
    z = f"{B}/build/lauf/{n}"; shutil.rmtree(z, ignore_errors=True); os.makedirs(z); ok, dauer, _ = lauf(f"{B}/build/atari/test_{n}.prg", z, "tt", 4, 120)
    if not ok: print("DIFF  Testprogramm kam auf dem TT (Hatari) nicht zum Ende: Absturz oder Endlosschleife"); return False
    t = open(z + "/TEST.TXT", errors="replace").read(); m = open(z + "/ZEIT.TXT").read(); print("2. TT in Hatari, 4 MB, ohne FPU:"); print(t + m)
    if "DIFF" in t: return False
    gut = True; zeiten = re.findall(r"ZEIT (\w+): (\d+) us", m)
    for k, us in zeiten: zu = int(us) > grenze[k]; gut &= not zu; print(f"{'DIFF  ' if zu else ''}{k}: {us} us, erlaubt {grenze[k]} us")
    if {k for k, _ in zeiten} != set(grenze) or not gut: return False
    return baue("pc", "atari")


if __name__ == "__main__":
    a = sys.argv[1] if len(sys.argv) == 2 else ""
    if a != "leinwand" and a not in GRENZE: sys.exit(__doc__)
    ok = leinwand() if a == "leinwand" else teil(a); print(f"ergebnis {a}: {'MATCH' if ok else 'DIFFER'}"); sys.exit(not ok)
