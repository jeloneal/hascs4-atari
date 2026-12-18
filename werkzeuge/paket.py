#!/usr/bin/env python3
"""paket.py – legt build/hascs4-test/ und build/hascs4-test.zip an: HASCS4.PRG mit unseren Testspielen, zum Ausprobieren auf echter Hardware.
Auf dem Atari den Ordner auf die Festplatte kopieren und HASCS4.PRG starten (aus dem Ordner heraus)."""
import os, shutil, subprocess, sys, textwrap, zipfile
B = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); sys.path.insert(0, B + "/werkzeuge")
import vergleich
if subprocess.run(["make", "-s", "-j8", "atari"], cwd=B).returncode: sys.exit(1)
z = B + "/build/hascs4-test"; vergleich.ordner(z, "*"); shutil.copy(B + "/build/atari/hascs4.prg", z + "/HASCS4.PRG"); shutil.copy(B + "/build/atari/hascs16.prg", z + "/HASCS16.PRG"); shutil.copy(B + "/build/atari/hascs256.prg", z + "/HASCS256.PRG")
# LIESMICH.TXT: die Anzeige des Desktops bricht nicht um, also hier auf 76 Spalten. Ein Absatz je Zeile, "Wort: Text" wird eingerückt.
TEXT = """HASCS IV fuer Atari TT und Falcon, Testfassung

Starten: HASCS4.PRG aus diesem Ordner. Mindestens 4 MB, keine FPU noetig. Zuerst kommt die Spielauswahl (Spiele im Ordner SPIELE). Am besten den ganzen Ordner auf die Festplatte kopieren, von Diskette laedt es lange.
Tasten: Ziffernblock und Pfeile laufen, Return, Esc, Help (Tastenhilfe), Undo (wie Esc), F5/F9 schnell speichern/laden. Ende im Titelmenue oder Ctrl+Q.
Maus: Linksklick laufen/waehlen, Rechtsklick ansehen/ansprechen.
Farbe: an einem Farbmonitor automatisch (TT 640x480 mit 16 Farben, Falcon am VGA-Monitor 640x480 mit 256 Farben). Eine Datei SCHWARZ.INF in diesem Ordner erzwingt schwarzweiss; FARBE16.INF stellt den Falcon auf 16 Farben (etwas schneller, rund 200 KB mehr frei).
Taste: Beim Start von HASCS4.PRG Control halten waehlt 16 Farben, Alternate schwarzweiss. Nach dem Doppelklick druecken und halten, bis das Bild umschaltet. Geht vor allen anderen Einstellungen und auch mit NVDI ohne Starter.
Karte: In Farbe bleibt schon Gesehenes abgedunkelt sichtbar, ohne Monster und Gegenstaende. Ein- und ausschalten im Systemmenue (Esc), "Bekanntes zeigen". Die Wahl merkt sich das Programm mit einer Datei DUNKEL.INF in diesem Ordner.
Starter: HASCS16.PRG startet HASCS4.PRG mit 16 Farben, HASCS256.PRG mit 256 (nur Falcon; am TT gibt es 16). Beide brauchen HASCS4.PRG im selben Ordner und gelten vor den INF-Dateien.
NVDI: Ist es am Falcon geladen, zeigen die beiden Starter nur eine graue Flaeche. Dann HASCS4.PRG direkt starten (16 Farben: Control halten) oder NVDI nicht laden.
Parameter: Fuer andere Starter oder Desktops nimmt HASCS4.PRG 16, 256 oder SW (schwarzweiss).
Ton: die Samples der HASCS-III-Spiele (im Grab), abschaltbar im Systemmenue (Esc).
Fehler: Eine Datei PROTOKOL.INF in diesem Ordner laesst das Programm ZUSTAND.TXT (Spielzustand), TASTEN.TXT (jede Eingabe) und TAKT.TXT (Zeit je Eingabe) schreiben.
"""
def umbrechen(t):
    aus = []
    for a in t.rstrip("\n").split("\n"):
        k, _, r = a.partition(": ")
        if r and " " not in k: aus += textwrap.wrap(r, 76, initial_indent=(k + ":").ljust(11), subsequent_indent=" " * 11, break_on_hyphens=False) + [""]
        else: aus.append(a)
    return "\n".join(aus).rstrip("\n") + "\n"
lies = umbrechen(TEXT); assert max(map(len, lies.split("\n"))) <= 76
open(z + "/LIESMICH.TXT", "w", encoding="ascii", newline="\r\n").write(lies)
zp = z + ".zip"
with zipfile.ZipFile(zp, "w", zipfile.ZIP_DEFLATED) as f:
    for w, _, ds in os.walk(z):
        for d in ds: f.write(os.path.join(w, d), "HASCS4/" + os.path.relpath(os.path.join(w, d), z))
n = sum(len(fs) for _, _, fs in os.walk(z)); g = sum(os.path.getsize(os.path.join(w, d)) for w, _, ds in os.walk(z) for d in ds)
print(zp, f"{n} Dateien, {g // 1024} KB, zip {os.path.getsize(zp) // 1024} KB")
