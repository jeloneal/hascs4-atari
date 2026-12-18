#!/usr/bin/env python3
"""disketten_probe.py – startet HASCS4.PRG in Hatari (Falcon, VGA, 4 MB, EmuTOS) direkt von build/disketten/HASCS4_1.ST in Laufwerk A:
und macht nach einigen Sekunden ein Bildschirmfoto (Spielauswahl); PROBE_RUNTER=n drueckt danach n-mal Pfeil runter, PROBE_RETURN=n n-mal Return, je mit Foto. Aufruf: werkzeuge/disketten_probe.py [sekunden] [falcon|tt]"""
import os, signal, subprocess, sys, time, shutil
B = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from hatari_lauf import stirbt_mit
HAT = os.path.expanduser("~/tools/hatari")
warte = float(sys.argv[1]) if len(sys.argv) > 1 else 25
maschine = sys.argv[2] if len(sys.argv) > 2 else "falcon"
z = f"{B}/build/lauf/disketten-{maschine}"; shutil.rmtree(z, ignore_errors=True); os.makedirs(z)
img = z + "/HASCS4_1.ST"; shutil.copy(f"{B}/build/disketten/HASCS4_1.ST", img)  # Kopie, damit das Image unberührt bleibt
fifo = z + "/fifo"
cmd = ["hatari", "--machine", maschine, "--tos", f"{HAT}/emutos-512k-1.4/etos512de.img", "--memsize", "4", "--fast-boot", "on",
       "--sound", "off", "--statusbar", "off", "--confirm-quit", "off", "--monitor", "vga", "--disk-a", img, "--drive-b", "off",
       "--screenshot-dir", z, "--screenshot-format", "png", "--cmd-fifo", fifo, "--log-level", "warn", "--fpu", "none",
       "--auto", "A:\\HASCS4\\HASCS4.PRG"]
if os.environ.get("PROBE_HD"):  # PROBE_HD=1: statt Diskette build/hascs4-test als C:\HASCS4 ueber das GEMDOS-Laufwerk (Pfadtiefe wie auf der Diskette)
    hd = z + "/hd"; shutil.copytree(f"{B}/build/hascs4-test", hd + "/HASCS4")
    i = cmd.index("--disk-a"); cmd[i:i+2] = ["--gemdos-drive", "c", "--harddrive", hd]; cmd[-1] = "C:\\HASCS4\\HASCS4.PRG"
if os.environ.get("PROBE_TRACE"): cmd[-2:-2] = ["--trace", os.environ["PROBE_TRACE"]]  # z. B. PROBE_TRACE=gemdos
env = dict(os.environ, SDL_VIDEODRIVER="offscreen", SDL_AUDIODRIVER="dummy", PATH=f"{HAT}/root/usr/bin:" + os.environ["PATH"], LD_LIBRARY_PATH=f"{os.path.expanduser('~/.local/lib')}:{HAT}/root/usr/lib/x86_64-linux-gnu")
p = subprocess.Popen(cmd, env=env, start_new_session=True, preexec_fn=stirbt_mit(), stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
for _ in range(100):
    if os.path.exists(fifo): break
    time.sleep(0.1)
time.sleep(warte)
def senden(t):
    with open(fifo, "w") as f: f.write(t + "\n")
senden("hatari-shortcut screenshot"); time.sleep(2)
for _ in range(int(os.environ.get("PROBE_RUNTER", "0"))):  # PROBE_RUNTER=n: vorher n-mal Pfeil runter (anderes Spiel in der Auswahl)
    senden("hatari-event keypress 80"); time.sleep(1)
for _ in range(int(os.environ.get("PROBE_RETURN", "0"))):  # PROBE_RETURN=n: n-mal Return (Spiel waehlen, Titel weiter), je mit Foto
    senden("hatari-event keypress 28")
    for _ in range(int(warte // 5)): time.sleep(5); senden("hatari-shortcut screenshot")  # alle 5 s ein Foto, damit Meldungen nicht entgehen
    time.sleep(2)
os.killpg(p.pid, signal.SIGKILL); out = p.communicate()[0]
open(z + "/log", "w").write(out); print(out[-1500:])
print("Fotos:", sorted(x for x in os.listdir(z) if x.endswith(".png")), "in", z)
