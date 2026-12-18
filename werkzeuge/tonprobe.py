#!/usr/bin/env python3
"""tonprobe.py <skript> <tt|falcon> [eingaben] [sekunden] – spielt ein Skript in Hatari mit Ton und schneidet ihn als WAV mit (build/ton-<skript>-<maschine>.wav).
Danach: wie viele hörbare Stellen der Mitschnitt hat und welches Sample des Spiels jeweils am besten passt (Kreuzkorrelation)."""
import glob, os, re, shutil, signal, subprocess, sys, time, wave, struct
B = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); sys.path.insert(0, B + "/werkzeuge")
import vergleich
from hatari_lauf import stirbt_mit
HAT = os.path.expanduser("~/tools/hatari")


def main(skript, maschine="tt", eingaben="60", sekunden="40"):
    q = open(f"{B}/tests/{skript}.skr").read().split("\n"); spiel = re.match(r"# spiel (\S+)", q[0])[1]; k = [x for x in q if x and x[0] != "#"][:int(eingaben)]
    z = f"{B}/build/lauf/ton-{maschine}"; vergleich.ordner(z, spiel); neben = z + ".hatari"; shutil.rmtree(neben, ignore_errors=True); os.makedirs(neben)
    open(z + "/TEST.SKR", "w").write("\n".join(k) + "\n"); open(z + "/PROBE.INF", "w").write(f"SPIELE\n{spiel}\nTEST.SKR\nATARI.TXT\n"); open(z + "/BILD.INF", "w").write("an\n")
    shutil.copy(B + "/build/atari/probe.prg", z + "/PROBE.PRG")
    env = dict(os.environ, SDL_VIDEODRIVER="offscreen", SDL_AUDIODRIVER="dummy", PATH=f"{HAT}/root/usr/bin:" + os.environ["PATH"], LD_LIBRARY_PATH=f"{os.path.expanduser('~/.local/lib')}:{HAT}/root/usr/lib/x86_64-linux-gnu")
    cmd = ["hatari", "--machine", maschine, "--tos", f"{HAT}/emutos-512k-1.4/etos512de.img", "--memsize", "4", "--fast-boot", "on", "--fast-forward", "off", "--sound", "25033", "--statusbar", "off", "--confirm-quit", "off",
           "--monitor", "vga", "--gemdos-drive", "c", "--harddrive", z, "--cmd-fifo", neben + "/fifo", "--log-level", "warn", "--fpu", "none", "--auto", "C:\\PROBE.PRG"]
    p = subprocess.Popen(cmd, cwd=neben, env=env, stdout=open(neben + "/log", "w"), stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, start_new_session=True, preexec_fn=stirbt_mit())
    def senden(t):
        fd = os.open(neben + "/fifo", os.O_WRONLY); os.write(fd, (t + "\n").encode()); os.close(fd)
    time.sleep(3); senden("hatari-shortcut recsound")
    t = time.time()
    while time.time() - t < int(sekunden) and not os.path.exists(z + "/ENDE.TXT"): time.sleep(0.5)
    time.sleep(2); senden("hatari-shortcut recsound"); time.sleep(1.5); os.killpg(p.pid, signal.SIGKILL); p.wait()
    w = sorted(glob.glob(neben + "/*.wav"))
    if not w: sys.exit("kein Mitschnitt: " + open(neben + "/log").read()[-500:])
    ziel = f"{B}/build/ton-{skript}-{maschine}.wav"; shutil.copy(w[0], ziel)
    f = wave.open(ziel); rate, kan, breite, n = f.getframerate(), f.getnchannels(), f.getsampwidth(), f.getnframes(); roh = f.readframes(n)
    werte = struct.unpack("<%dh" % (len(roh) // 2), roh) if breite == 2 else [x - 128 for x in roh]
    mono = werte[::kan]
    # hörbare Abschnitte: Fenster zu 10 ms mit Spitze über 2 % des Vollausschlags
    fen = rate // 100; laut = [max(abs(x) for x in mono[i:i + fen]) > (655 if breite == 2 else 3) for i in range(0, len(mono) - fen, fen)]
    stellen = []; an = None
    for i, l in enumerate(laut + [False]):
        if l and an is None: an = i
        if not l and an is not None:
            if i - an >= 5: stellen.append((an / 100, (i - an) / 100))
            an = None
    print(ziel, f"{n / rate:.1f} s, {rate} Hz, {kan} Kanal/Kanäle; hörbare Stellen (Beginn s, Dauer s):", [(round(a, 2), round(d, 2)) for a, d in stellen])
    return ziel, rate, mono, stellen


if __name__ == "__main__": main(*sys.argv[1:])
