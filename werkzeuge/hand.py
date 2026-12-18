#!/usr/bin/env python3
"""hand.py <spiel|*> <tt|falcon> <ereignisse> [ziel.png] – spielt den Prüfstand in Hatari von Hand (Skriptname "-"): Tasten und Klicks über die Steuerleitung des Emulators.
Ereignisse, durch Leerzeichen getrennt: ein Zeichen (Taste), s<scancode> (z. B. s28 Return, s1 Esc, s72 Pfeil hoch, s104 Ziffernblock 8), klick, rechts, warte (eine Sekunde mehr), foto (Bildschirmfoto jetzt), ^q (Control-Q); ein ! davor: nicht auf das nächste Warten mit Zustand warten (z. B. eine Taste im Vorspann).
Am Ende ein Bildschirmfoto; der Zustand bei jedem Warten steht in build/lauf/hand-<maschine>/ATARI.TXT.
Mit HAND_PRG=hascs4 (oder hascs16, hascs256: die Starter mit Farbwahl) startet statt des Prüfstands das Programm zum Spielen (HASCS4.PRG, Spielname wird ignoriert, Protokoll per PROTOKOL.INF in ZUSTAND.TXT). HAND_TASTE=29 (Control) oder 56 (Alternate) hält die Taste vom Laden des Programms bis zum ersten Warten (Farbwahl beim Start). HAND_OHNE4=1 legt HASCS4.PRG nicht neben den Starter (Fehlermeldung prüfen)."""
import os, shutil, signal, subprocess, sys, time
B = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); sys.path.insert(0, B + "/werkzeuge")
import vergleich
from hatari_lauf import stirbt_mit
HAT = os.path.expanduser("~/tools/hatari")
SCAN = {"q": 16, "s": 31, "o": 24, "t": 20}      # Scancodes für ^-Ereignisse


def main(spiel, maschine, ereignisse, ziel=""):
    z = f"{B}/build/lauf/hand-{maschine}"; vergleich.ordner(z, spiel); neben = z + ".hatari"; shutil.rmtree(neben, ignore_errors=True); os.makedirs(neben)
    prg = os.environ.get("HAND_PRG", "probe").upper(); spielt = prg.startswith("HASCS"); aus = z + ("/ZUSTAND.TXT" if spielt else "/ATARI.TXT")      # HASCS16/HASCS256: Starter, rufen HASCS4.PRG
    if spielt: open(z + "/PROTOKOL.INF", "w").write("ja\n")
    if os.environ.get("HAND_SCHWARZ"): open(z + "/SCHWARZ.INF", "w").write("ja\n")
    if os.environ.get("HAND_FARBE16"): open(z + "/FARBE16.INF", "w").write("ja\n")      # Falcon mit 16 statt 256 Farben
    if not spielt: open(z + "/PROBE.INF", "w").write(f"SPIELE\n{spiel}\n-\nATARI.TXT\n"); open(z + "/SCHIRM.INF", "w").write("an\n")
    shutil.copy(B + f"/build/atari/{prg.lower()}.prg", z + f"/{prg}.PRG")
    if spielt and prg != "HASCS4" and not os.environ.get("HAND_OHNE4"): shutil.copy(B + "/build/atari/hascs4.prg", z + "/HASCS4.PRG")
    env = dict(os.environ, SDL_VIDEODRIVER="offscreen", SDL_AUDIODRIVER="dummy", PATH=f"{HAT}/root/usr/bin:" + os.environ["PATH"], LD_LIBRARY_PATH=f"{os.path.expanduser('~/.local/lib')}:{HAT}/root/usr/lib/x86_64-linux-gnu")
    cmd = ["hatari", "--machine", maschine, "--tos", f"{HAT}/emutos-512k-1.4/etos512de.img", "--memsize", "4", "--fast-boot", "on", "--fast-forward", "off", "--sound", "off", "--statusbar", "off", "--confirm-quit", "off",
           "--monitor", "vga", "--gemdos-drive", "c", "--harddrive", z, "--screenshot-dir", neben, "--screenshot-format", "png", "--cmd-fifo", neben + "/fifo", "--log-level", "warn", "--fpu", "none", "--auto", f"C:\\{prg}.PRG"]
    taste = os.environ.get("HAND_TASTE")
    if taste: cmd[1:1] = ["--trace", "gemdos"]      # im Protokoll steht, wann das Programm geladen wird; vorher gedrückt, würde EmuTOS die Taste beim Booten auswerten
    p = subprocess.Popen(cmd, env=env, stdout=open(neben + "/log", "w"), stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, start_new_session=True, preexec_fn=stirbt_mit())
    def senden(t):
        fd = os.open(neben + "/fifo", os.O_WRONLY); os.write(fd, (t + "\n").encode()); os.close(fd)
    def zustaende(): return open(aus, errors="replace").read().count(" vor: ") if os.path.exists(aus) else 0
    def warten_auf(n, s=60):
        t = time.time()
        while time.time() - t < s and zustaende() < n: time.sleep(0.2)
        time.sleep(0.6)
    t0 = time.time()
    if taste:
        while time.time() - t0 < 60 and "Pexec" not in "".join(l for l in open(neben + "/log", errors="replace") if f"{prg}.PRG" in l.upper()): time.sleep(0.01)
        senden(f"hatari-event keydown {taste}")
    while time.time() - t0 < 90 and not (os.path.exists(aus) and "==" in open(aus, errors="replace").read()): time.sleep(0.2)
    if taste: senden(f"hatari-event keyup {taste}")
    n = zustaende()
    for e in ereignisse.split():
        if e == "warte": time.sleep(1); continue
        if e == "foto": senden("hatari-shortcut screenshot"); time.sleep(1.5); continue
        if e.startswith("^"):          # ^q: Control und eine Taste (Scancode der Taste nach der Tabelle unten)
            senden("hatari-event keydown 29"); time.sleep(0.2); senden(f"hatari-event keypress {SCAN[e[1]]:02d}"); time.sleep(0.2); senden("hatari-event keyup 29"); time.sleep(1.5); continue
        if e == "klick": senden("hatari-event doubleclick")
        elif e == "rechts": senden("hatari-event rightdown"); time.sleep(0.15); senden("hatari-event rightup")
        elif e.startswith("!"): senden(f"hatari-event keypress {int(e[2:]):02d}" if e[1] == "s" else f"hatari-event keypress {e[1:]}")
        elif e[0] == "s" and len(e) > 1: senden(f"hatari-event keypress {int(e[1:]):02d}")
        else: senden(f"hatari-event keypress {e}")
        if not e.startswith("!"): n += 1; warten_auf(n, 30)
        else: time.sleep(1.5)
    senden("hatari-shortcut screenshot"); time.sleep(1.5); os.killpg(p.pid, signal.SIGKILL); p.wait()
    b = sorted(f for f in os.listdir(neben) if f.endswith(".png"))
    ziel = ziel or f"{B}/build/hand-{maschine}.png"
    if b: shutil.copy(f"{neben}/{b[-1]}", ziel)
    print(ziel if b else "kein Bild", f"nach {zustaende()} Zuständen, {len(ereignisse.split())} Ereignisse")


if __name__ == "__main__": main(*sys.argv[1:])
