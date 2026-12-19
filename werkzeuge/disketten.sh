#!/bin/sh
# disketten.sh – baut aus build/hascs4-test/ zwei HD-Disketten-Images (1,44 MB, .ST) für echte Hardware.
#   Diskette 1: HASCS4\ mit Programm, Startern, Monstern und SPIELE\GRAB – allein spielbar.
#   Diskette 2: HASCS4\SPIELE\ERITRA und \FLUT – auf die Platte in denselben HASCS4-Ordner kopieren.
#   GRAB muss zum Programm: ERITRA (HASCS I) und FLUT (HASCS II) holen Kirchners Schrift aus dem HASCS-III-Spiel.
# Format: PC-1,44-MB-Aufbau (80 Spuren, 2 Seiten, 18 Sektoren), liest TOS 4 am Falcon und TOS 3 am TT.
# Voraussetzung: python3 werkzeuge/paket.py (legt build/hascs4-test/ an). Braucht mtools.
set -e
B=$(cd "$(dirname "$0")/.." && pwd)
Q="$B/build/hascs4-test"
Z="$B/build/disketten"
[ -f "$Q/HASCS4.PRG" ] || { echo "erst werkzeuge/paket.py laufen lassen" >&2; exit 1; }
rm -rf "$Z"; mkdir -p "$Z"
export MTOOLS_SKIP_CHECK=1 MTOOLS_NO_VFAT=1

leer() { # $1 Image, $2 Name
	dd if=/dev/zero of="$1" bs=512 count=2880 status=none
	mformat -i "$1" -f 1440 -a -v "$2" ::
	mmd -i "$1" ::/HASCS4 ::/HASCS4/SPIELE
}

D1="$Z/HASCS4_1.ST"; leer "$D1" HASCS4_1
for f in HASCS4.PRG HASCS16.PRG HASCS256.PRG LIESMICH.TXT; do mcopy -i "$D1" "$Q/$f" ::/HASCS4/; done
mcopy -i "$D1" -s "$Q/monster" ::/HASCS4/
mmd -i "$D1" ::/HASCS4/SPIELE/GRAB
find "$Q/SPIELE/GRAB" -mindepth 1 -maxdepth 1 ! -name HASCSEDI.PRG -exec mcopy -i "$D1" -s {} ::/HASCS4/SPIELE/GRAB/ \;      # Kirchners Editor: zum Spielen nicht nötig, 110 KB; im Zip ist er dabei

D2="$Z/HASCS4_2.ST"; leer "$D2" HASCS4_2
mcopy -i "$D2" -s "$Q/SPIELE/ERITRA" "$Q/SPIELE/FLUT" ::/HASCS4/SPIELE/

for d in "$D1" "$D2"; do printf '%s: ' "$(basename "$d")"; mdir -i "$d" -/ :: | grep -i "free" | tail -1; done

# Gegenprobe: alles wieder auspacken und mit build/hascs4-test vergleichen
R="$Z/rueck"; mkdir -p "$R"
mcopy -i "$D1" -s ::/HASCS4 "$R/"
mcopy -i "$D2" -s -n ::/HASCS4/SPIELE "$R/HASCS4/"
diff -r -x HASCSEDI.PRG "$Q" "$R/HASCS4" && echo "Gegenprobe: gleich (ohne HASCSEDI.PRG)"
rm -rf "$R"
python3 -c "import zipfile,sys; z=zipfile.ZipFile(sys.argv[1],'w',zipfile.ZIP_DEFLATED); [z.write(f, f.split('/')[-1]) for f in sys.argv[2:]]" "$B/build/hascs4-disketten.zip" "$D1" "$D2" "$Q/LIESMICH.TXT"
echo "fertig: $Z/HASCS4_1.ST, $Z/HASCS4_2.ST, $B/build/hascs4-disketten.zip"
