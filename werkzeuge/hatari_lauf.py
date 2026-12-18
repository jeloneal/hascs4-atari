#!/usr/bin/env python3
"""hatari_lauf.py <prg> <ordner> [--maschine tt|falcon] [--mb 4] [--zeit 120] – startet ein Programm in Hatari (EmuTOS) mit dem Ordner als Laufwerk C:.
Nichts wird angezeigt. Rückgabewert 0, wenn sich das Programm selbst beendet hat. Bei Zeitüberschreitung liegt ein Bildschirmfoto neben dem Ordner."""
import argparse, ctypes, glob, os, shutil, signal, subprocess, sys, time
HAT = os.path.expanduser("~/tools/hatari")


def stirbt_mit():
    """preexec_fn für Popen: Hatari läuft in eigener Session (start_new_session), ein Abbruch des Aufrufers (Strg-C, opencode beendet
    den Befehl, SIGKILL) erreicht es also nicht -- mit --fast-forward lief so ein Waisen-Hatari am 16.12.2026 sieben Stunden auf einem
    vollen Kern. PR_SET_PDEATHSIG lässt den Kernel Hatari mit SIGKILL beenden, sobald der startende Prozess stirbt."""
    vater = os.getpid()
    def vorher():
        ctypes.CDLL(None, use_errno=True).prctl(1, signal.SIGKILL)  # 1 = PR_SET_PDEATHSIG
        if os.getppid() != vater: os._exit(1)  # Vater schon vor dem prctl gestorben
    return vorher


def lauf(prg, ordner, maschine="falcon", mb=4, zeit=120, schnell=True, fpu=False, extra=()):
    ordner = os.path.abspath(ordner); neben = ordner + ".hatari"; shutil.rmtree(neben, ignore_errors=True); os.makedirs(neben); name = os.path.basename(prg).upper(); shutil.copy(prg, f"{ordner}/{name}")
    env = dict(os.environ, SDL_VIDEODRIVER="offscreen", SDL_AUDIODRIVER="dummy", PATH=f"{HAT}/root/usr/bin:" + os.environ["PATH"], LD_LIBRARY_PATH=f"{os.path.expanduser('~/.local/lib')}:{HAT}/root/usr/lib/x86_64-linux-gnu")
    cmd = ["hatari", "--machine", maschine, "--tos", f"{HAT}/emutos-512k-1.4/etos512de.img", "--memsize", str(mb), "--fast-boot", "on", "--fast-forward", "on" if schnell else "off", "--sound", "off", "--statusbar", "off",
           "--confirm-quit", "off", "--monitor", "vga", "--gemdos-drive", "c", "--harddrive", ordner, "--screenshot-dir", neben, "--screenshot-format", "png", "--cmd-fifo", neben + "/fifo", "--log-level", "warn", "--fpu", "68882" if fpu else "none", *extra, "--auto", "C:\\" + name]
    t = time.time(); ende = ordner + "/ENDE.TXT"
    if os.path.exists(ende): os.remove(ende)
    with open(neben + "/log", "w") as log:
        p = subprocess.Popen(cmd, env=env, stdout=log, stderr=log, stdin=subprocess.DEVNULL, start_new_session=True, preexec_fn=stirbt_mit())
        try:
            while time.time() - t < zeit and p.poll() is None and not os.path.exists(ende): time.sleep(0.2)
            fertig = os.path.exists(ende)
            if fertig: time.sleep(0.5)
            elif p.poll() is None:
                try: fd = os.open(neben + "/fifo", os.O_WRONLY | os.O_NONBLOCK); os.write(fd, b"hatari-shortcut screenshot\n"); os.close(fd); time.sleep(1.5)
                except OSError: pass
        finally:  # auch bei Ausnahme oder Strg-C nie ein Hatari zurücklassen
            if p.poll() is None: os.killpg(p.pid, signal.SIGKILL); p.wait()
    return fertig, time.time() - t, neben


if __name__ == "__main__":
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter); a.add_argument("prg"); a.add_argument("ordner"); a.add_argument("--maschine", default="falcon"); a.add_argument("--mb", type=int, default=4); a.add_argument("--zeit", type=int, default=120); x = a.parse_args()
    ok, dauer, neben = lauf(x.prg, x.ordner, x.maschine, x.mb, x.zeit); print(f"{'beendet' if ok else 'ZEIT ABGELAUFEN'} nach {dauer:.1f} s"); print(open(neben + "/log").read()[-1500:]); print(*glob.glob(neben + "/*.png")); sys.exit(not ok)
