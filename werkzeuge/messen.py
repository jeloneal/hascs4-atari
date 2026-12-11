#!/usr/bin/env python3
"""messen.py [anlass] – misst Zugzeiten, Programmgröße und freien Speicher (Hatari, 4 MB, ohne FPU) und hängt sie an messwerte.jsonl an (für das Dashboard).
Gezählt werden die Eingaben nach der Charaktererschaffung (ab der achten). Nur messen, wenn der Vergleich PC gegen Atari stimmt."""
import datetime as dt, json, os, re, subprocess, sys
B = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); sys.path.insert(0, B + "/werkzeuge")
import vergleich
SKRIPTE = {"eritra2": "Eritra (I)", "flut1": "Flut (II)", "grab1": "Grab (III)"}


def main(anlass):
    if subprocess.run(["make", "-s", "-j8", "pc", "atari"], cwd=B).returncode: return 1
    if not vergleich.main([f"{B}/tests/{s}.skr" for s in SKRIPTE], ["falcon", "tt"], 4, 180): print("Vergleich stimmt nicht, nichts gespeichert"); return 1
    R = os.path.expanduser("~/tools/mint/root"); env = dict(os.environ, PATH=R + "/usr/bin:" + os.environ["PATH"], LD_LIBRARY_PATH=f"{R}/usr/lib/x86_64-linux-gnu:{R}/usr/lib")
    g = subprocess.run(["m68k-atari-mint-size", B + "/build/atari/probe.prg"], capture_output=True, text=True, env=env, check=True).stdout.split("\n")[1].split(); laeufe = []
    for s, n in SKRIPTE.items():
        for m in ("falcon", "tt"):
            z = f"{B}/build/lauf/{s}-{m}"; t = [int(x[1]) for x in re.finditer(r"^(\d+) ms bis (\d+) vor:", open(z + "/TAKT.TXT").read(), re.M) if int(x[2]) > 8]
            laeufe.append({"spiel": n, "maschine": {"falcon": "Falcon", "tt": "TT"}[m], "zuege": len(t), "mittel_ms": round(sum(t) / len(t)), "max_ms": max(t), "frei": int(re.search(r"jetzt (\d+)", open(z + "/ENDE.TXT").read())[1])})
    git = lambda *a: subprocess.run(["git", *a], cwd=B, capture_output=True, text=True).stdout.strip()
    e = {"zeit": dt.datetime.now().astimezone().isoformat(timespec="seconds"), "commit": git("rev-parse", "--short", "HEAD") + ("+" if git("status", "--short", "--", "engine", "plattform", "patches", "Makefile") else ""),
         "anlass": anlass, "code": int(g[0]), "daten": int(g[1]) + int(g[2]), "laeufe": laeufe}
    open(B + "/messwerte.jsonl", "a", encoding="utf-8").write(json.dumps(e, ensure_ascii=False) + "\n"); print(json.dumps(e, ensure_ascii=False, indent=1)); return 0


if __name__ == "__main__": sys.exit(main(" ".join(sys.argv[1:])))
