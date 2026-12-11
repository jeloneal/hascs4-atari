/* Image module */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <dirent.h>
#include "compat.h"
#include <arpa/inet.h> /* ntohs: Spritezeilen sind big-endian */
#include "Image.h"

#include "System.h"
#include "Disk.h"
#include "Output.h"
#include "Graphics.h"
#include "Global.h"
#include "Anzeige.h"
#include "GameScanner.h"

/* Definitions of the globals Image.h declares.
 * Every header declares these extern; this is where they live. */
unsigned CheckSum;

typedef struct {
	unsigned Version,
		Length,
		Planes,
		PatternLength,
		PixelWidth,
		PixelHeight,
		LineWidth,
		Lines; /* 2 Bytes Typ! */
} HeaderType;

typedef unsigned char *BytePtr;

static unsigned LineBytes, WordAusgleich;


/* Entpackt die Laeufe eines GEM-Image nach dest.
 *
 * Kirchners Fassung kannte weder das Ende der Quelle noch das des Ziels
 * und pruefte nur nach jedem Lauf, ob die Zeilen voll sind: ein
 * abgeschnittenes oder falsches PICTURE.NNN schrieb laufweise ueber den
 * Cache-Puffer hinaus und las hinter dem Dateipuffer weiter (Review M9).
 * Jetzt fragt jeder Lesezugriff `src < send` und jeder Schreibzugriff
 * `d < dend`; was nicht hineinpasst, ist kein Bild, und es gibt FALSE.
 * Was hineinpasst, wird genau wie bisher entpackt, CheckSum
 * eingeschlossen -- die Kopierschutzpruefung von HASCS II rechnet damit. */
static int Decompress(const unsigned char *src, unsigned long srclen,
		      unsigned char *dest, unsigned long destsize,
		      const HeaderType *ImageHeader)
{
	const unsigned char *send = src + srclen;
	unsigned char *d = dest, *dend = dest + destsize;
	unsigned long Count = 0, repetitions = 0, i, n, j;
	const unsigned long zeile = LineBytes + WordAusgleich;
	const unsigned long pl = ImageHeader->PatternLength;

	if (LineBytes == 0 || ImageHeader->Lines == 0) return FALSE;

#define LIES(b) do { if (src >= send) return FALSE; (b) = *src++; } while (0)
#define SCHREIB(b) do { if (d >= dend) return FALSE; *d++ = (b); } while (0)
	do {
		unsigned b, b2;
		if (src >= send) return FALSE;
		if (src[0] == 0 && src + 1 < send && src[1] == 0) {
			/* Zeilenwiederholung: 00 00 FF r */
			src += 2;
			LIES(b);
			if (b != 255) return FALSE; /* Flag nicht gefunden */
			LIES(b);
			repetitions = b;
		}
		if (src >= send) return FALSE;
		if (src[0] == 0 && src + 1 < send && src[1] != 0) {
			/* Musterlauf: 00 n <Muster> */
			src++;
			LIES(b);
			n = b;
			if ((unsigned long)(send - src) < pl)
				return FALSE;
			for (i = 0; i < n; i++)
				for (j = 0; j < pl; j++)
					SCHREIB(src[j]);
			Count += n * pl;
			src += pl;
		} else if (src[0] == 0) {
			/* 00 als letztes Byte ist kein Lauf. 00 00 ist die
			   naechste Zeilenwiederholung: wie im Original geschieht
			   in diesem Durchgang nichts ausser der Zeilenpruefung
			   unten, und der naechste liest sie. */
			if (src + 1 >= send) return FALSE;
		} else if (src[0] == 128) {
			/* Bitfolge: 80 n <n Bytes> */
			src++;
			LIES(b);
			for (i = b; i > 0; i--) {
				LIES(b2);
				CheckSum = (CheckSum + 1 + b2) % 32768;
				SCHREIB(b2);
				Count++;
			}
		} else {
			/* Vollauf */
			LIES(b);
			for (i = b % 128; i > 0; i--) {
				SCHREIB(b >= 128 ? 0xFF : 0x00);
				Count++;
			}
		}
		if (Count % LineBytes == 0) {
			if (WordAusgleich == 1)
				SCHREIB(0x00);
			while (repetitions > 1) {
				/* Wiederholt wird die Zeile vor d; vor dem Puffer
				   liegt keine. */
				if ((unsigned long)(d - dest) < zeile
				 || (unsigned long)(dend - d) < zeile)
					return FALSE;
				memcpy(d, d - zeile, zeile);
				d += zeile;
				Count += LineBytes;
				repetitions--;
			}
		}
	} while (Count < (unsigned long)ImageHeader->Lines * LineBytes);
#undef LIES
#undef SCHREIB
	return TRUE;
}

int ImageDecompress(const unsigned char *src, unsigned long srclen,
                    unsigned char *dest, unsigned long destsize,
                    unsigned patternLength, unsigned lineWidth,
                    unsigned lines)
{
	HeaderType h;
	memset(&h, 0, sizeof h);
	h.PatternLength = patternLength;
	h.LineWidth = lineWidth;
	h.Lines = lines;
	LineBytes = (lineWidth + 7) / 8;
	WordAusgleich = LineBytes % 2;
	return Decompress(src, srclen, dest, destsize, &h);
}

/* Liest ein GEM-Image ganz in den Speicher und schliesst die Datei, auf
 * jedem Weg. Bis zum Review (M7) blieb sie offen: CloseFile stand nur in
 * SaveImage, jeder Cache-Fehlgriff kostete einen Deskriptor, und nach
 * gut tausend Bildern scheiterte jedes OpenFile.
 *
 * Liefert den Kopf und, in *daten und *datenlaenge, was hinter ihm liegt.
 * Der Puffer ist GetBuffer's, gilt also bis zum naechsten GetBuffer. */
static int ImgLesen(char *name, HeaderType *h,
		    const unsigned char **daten, unsigned long *datenlaenge)
{
	unsigned long length;
	unsigned char *buf;
	int handle;

	length = FileLength(name);
	if (FileError) return FALSE;
	if (length < 16) return FALSE;
	handle = OpenFile(name);
	if (FileError) return FALSE;
	buf = GetBuffer(length);
	ReadFile(handle, length, buf);
	CloseFile(handle);
	if (FileError) return FALSE;

	h->Version = buf[0] * 256 + buf[1];
	h->Length = buf[2] * 256 + buf[3];
	h->Planes = buf[4] * 256 + buf[5];
	h->PatternLength = buf[6] * 256 + buf[7];
	h->PixelWidth = buf[8] * 256 + buf[9];
	h->PixelHeight = buf[10] * 256 + buf[11];
	h->LineWidth = buf[12] * 256 + buf[13];
	h->Lines = buf[14] * 256 + buf[15];
	if (h->Version != 1 || h->Length < 8 || h->Planes != 1)
		return FALSE;
	/* Die Kopflaenge steht in Worten in der Datei. */
	if (2UL * h->Length > length) return FALSE;
	*daten = buf + 2UL * h->Length;
	*datenlaenge = length - 2UL * h->Length;
	LineBytes = (h->LineWidth + 7) / 8;
	WordAusgleich = LineBytes % 2;
	return TRUE;
}

/* Wo Bild n eines Dialogs liegt. HASCS III nennt es PICTURE.NNN, HASCS
   II BILD.NNN (HASCS_II.204/HASCSKOM.MOD, DBild), und wie es geschrieben
   ist, entscheidet die Diskette: DIM schreibt "bild.001". Bis 2026-10-26
   fragte der Port nur nach PICTURE und genau so geschrieben, und keines
   der 33 Bilder von Kin O Kin, DIM und Rhodùn erschien je -- Rhodùns
   Landkarte "tat nichts" (Lew Palm). Die Datei entscheidet, nicht die
   Generation: auch eine native Kopie traegt die Namen ihres Spiels. */
static int BildDatei(unsigned n, char *name, size_t groesse)
{
	static const char *const art[] = { "PICTURE", "BILD" };
	char suche[16], gefunden[256];
	unsigned i;
	for (i = 0; i < sizeof art / sizeof art[0]; i++) {
		snprintf(suche, sizeof suche, "%s.%03u", art[i], n % 1000);
		if (!FindFileCI(DiaPath, suche, gefunden)) continue;
		return snprintf(name, groesse, "%s%s", DiaPath, gefunden)
		       < (int)groesse;
	}
	return 0;
}

int BildVorhanden(unsigned n)
{
	char name[DateiPfadLaenge];
	return BildDatei(n, name, sizeof name);
}

int LoadImageN(unsigned n, unsigned *ref_w, unsigned *ref_h)
{
#define w (*ref_w)
#define h (*ref_h)
	char Name[DateiPfadLaenge];
	unsigned i, id;
	HeaderType ImgHeader;
	const unsigned char *daten;
	unsigned long datenlaenge, groesse;

	id = n + 1024;
	i = /*System.*/GetCache(id);
	if (i != 0) {
		w = /*System.*/Cache[i].CacheInfo1; h = /*System.*/Cache[i].CacheInfo2;
		/*System.*/SetPicture(/*System.*/Cache[i].CacheInfo1, /*System.*/Cache[i].CacheInfo2, /*System.*/Cache[i].CacheBuffer);
		return TRUE;
	}

	CheckSum = 0;
	if (!BildDatei(n, Name, sizeof Name)) {
		fprintf(stderr, "FEHLER: Bild %u fehlt (PICTURE.%03u oder BILD.%03u in %s)\n",
		        n, n % 1000, n % 1000, DiaPath);
		return FALSE;
	}
	if (!ImgLesen(Name, &ImgHeader, &daten, &datenlaenge))
		return FALSE;
	groesse = (unsigned long)(LineBytes + WordAusgleich) * ImgHeader.Lines;
	i = /*System.*/NewCache(id, groesse);
	if (!Decompress(daten, datenlaenge, Cache[i].CacheBuffer, groesse,
			&ImgHeader)) {
		/* Kein Bild: der Eintrag darf nicht als eins gefunden
		   werden. Die LRU holt sich den Platz. */
		Cache[i].CacheId = 0;
		return FALSE;
	}
	/*System.*/Cache[i].CacheInfo1 = ImgHeader.LineWidth;
	/*System.*/Cache[i].CacheInfo2 = ImgHeader.Lines;
	/*System.*/SetPicture(/*System.*/Cache[i].CacheInfo1, /*System.*/Cache[i].CacheInfo2, /*System.*/Cache[i].CacheBuffer);
	w = /*System.*/Cache[i].CacheInfo1; h = /*System.*/Cache[i].CacheInfo2;
	return TRUE;
#undef w
#undef h
}


/* Load a GEM IMG file by path. Computes CheckSum as a side effect.
 * Used for HASCS II title images (copy protection checksum). */
int LoadImagePath(char *path)
{
	HeaderType ImgHeader;
	const unsigned char *daten;
	unsigned long datenlaenge, destsize;
	unsigned char *dest;
	int ok;

	CheckSum = 0;
	if (!ImgLesen(path, &ImgHeader, &daten, &datenlaenge))
		return FALSE;
	destsize = (unsigned long)(LineBytes + WordAusgleich) * ImgHeader.Lines;
	dest = malloc(destsize ? destsize : 1);
	if (!dest) return FALSE;
	ok = Decompress(daten, datenlaenge, dest, destsize, &ImgHeader);
	free(dest);
	return ok;
}

typedef unsigned char BildZeile[1000];

static BITSET GetSpritePattern(unsigned x, unsigned y, unsigned z)
{
	/* Durch KartenSpriteBei, wie der Editor (Review N6). Eine Spritezeile
	   liegt big-endian im Speicher, wie auf dem Atari; ihr Wert ist das,
	   was im Bild steht -- das hoechste Bit das linke Pixel. Bis
	   2026-10-14 ging der Speicherinhalt als Zahl hinaus, und auf jedem
	   Rechner, der little-endian zaehlt, standen in jeder Zeile die zwei
	   Haelften vertauscht (test_das_levelbild_zeigt_das_level). */
	return ntohs((*KartenSpriteBei(x, y))[z % 16]);
}

static unsigned FillLine(unsigned z, BildZeile *ref_x)
{
	unsigned c,  i,  j; BITSET f;
#define x (*ref_x)
	i = 0;
	j = 0;
	f = GetSpritePattern(i, z / 16, z);
	do {
		c = 0;
		for (;;) {
			c++;
			if (i+c > /*Global.*/LevelBreite)
				break;
			if (f != GetSpritePattern(i+c, z / 16, z))
				break;
		}
		x[j++] = 0;
		x[j++] = c;
		x[j++] = GetSpritePattern(i, z / 16, z) / 256;
		x[j++] = GetSpritePattern(i, z / 16, z) % 256;
		i = i + c;
		if (i <= /*Global.*/LevelBreite)
			f = GetSpritePattern(i, z / 16, z);
	} while (i <= /*Global.*/LevelBreite);
	return j;
#undef x
}

static void MakeHeader(BildZeile z1, const HeaderType *h)
{
	z1[0] = h->Version / 256;
	z1[1] = h->Version % 256;
	z1[2] = h->Length / 256;
	z1[3] = h->Length % 256;
	z1[4] = h->Planes / 256;
	z1[5] = h->Planes % 256;
	z1[6] = h->PatternLength / 256;
	z1[7] = h->PatternLength % 256;
	z1[8] = h->PixelWidth / 256;
	z1[9] = h->PixelWidth % 256;
	z1[10] = h->PixelHeight / 256;
	z1[11] = h->PixelHeight % 256;
	z1[12] = h->LineWidth / 256;
	z1[13] = h->LineWidth % 256;
	z1[14] = h->Lines / 256;
	z1[15] = h->Lines % 256;
}

static int Ungleich(const BildZeile *ref_x, const BildZeile *ref_y,
                    unsigned LineLength)
{
#define x (*ref_x)
#define y (*ref_y)
	unsigned i;
	for (i = 0; i <= LineLength-1; i++)
		if (x[i] != y[i]) return TRUE;
	return FALSE;
#undef x
#undef y
}

int SaveImage(char *Name)
{
	BildZeile z1, z2;

	/*struct { unsigned char x, n, b1, b2; } PatternRun;*/
	struct { unsigned char x, n, flag, c; } ScanlineRun;
	HeaderType ImgHeader;

	unsigned z, counter, LineLength;
	int fh;
			 
	fh = /*System.*/CreateFile(Name);
	if (/*System.*/FileError) return FALSE;

	ImgHeader.Version = 1;
	ImgHeader.Length  = 8;
	ImgHeader.Planes  = 1;
	ImgHeader.PatternLength = 2;
	ImgHeader.PixelWidth = 0x0174;
	ImgHeader.PixelHeight = 0x0174;
	ImgHeader.LineWidth = (/*Global.*/LevelBreite+1) * 16;
	ImgHeader.Lines = (/*Global.*/LevelHoehe+1) * 16;
	
	MakeHeader(z1, &ImgHeader);
	/*System.*/WriteFile(fh, 16, z1);
	if (/*System.*/FileError) return FALSE;
		
	z = 0;
	LineLength = FillLine(z, &z1);

	do {
		counter = 0;
		for (;;) {
			counter++;
			if (counter >= 255 || z+counter >= ImgHeader.Lines) 
				break;
			if (FillLine(z+counter, &z2) != LineLength
			    || Ungleich(&z1, &z2, LineLength))
				break;
		}
		if (counter > 1) {
			ScanlineRun.x = 0; ScanlineRun.n = 0; ScanlineRun.flag = 0xFF; ScanlineRun.c = counter;
			/*System.*/WriteFile(fh, sizeof ScanlineRun, &ScanlineRun);
			if (/*System.*/FileError) return FALSE;
		}
		/*System.*/WriteFile(fh, LineLength, &z1);
		if (/*System.*/FileError) return FALSE;

		/* Die naechste Zeile frisch lesen: ein Lauf, der an 255 Zeilen
		   oder am Ende abbrach, hat sie nie gelesen, und z2 hielt dann
		   die vorige (test_das_levelbild_haelt_einen_lauf_von_255_
		   gleichen_zeilen). */
		z = z + counter;
		if (z < ImgHeader.Lines)
			LineLength = FillLine(z, &z1);
	} while (z < ImgHeader.Lines);

	/*System.*/CloseFile(fh);
	return TRUE;
}


/* Das Titelbild eines Spiels (Lew Palm, 2026-10-19): der Schirm, den das
 * Original vor dem Intro zeigte. HASCS I liest es aus HASCS.INT, HASCS II
 * aus HASCS_II.PIC oder HASCS_II.IMG (bisher nur fuer die Pruefsumme des
 * Kopierschutzes gelesen), HASCS III aus der Datei, die die Konfiguration
 * mit B# nennt -- Das Grab von Manuleos, TOMB.PIC, und das ist auch das
 * einzige .PIC im Systemverzeichnis eines HASCS-III-Spiels. Alle liegen
 * neben SPR und DAT (PrgPath). 32000 Bytes sind ein roher Schirm, 32034
 * ein Degas-Bild mit Kopf; alles andere ein GEM-Image. */
static const char *const TitelbildNamen[] = {
	"HASCS.INT", "HASCS_II.PIC", "HASCS_II.IMG"
};

static int TitelbildAus(const char *pfad, unsigned char *ziel32000)
{
	unsigned long laenge = FileLength((char *)pfad);
	if (FileError) { FileError = FALSE; return FALSE; }   /* nicht da: kein Bild */
	if (laenge == 32000 || laenge == 32034) {
		unsigned char *buf;
		int handle = OpenFile((char *)pfad);
		if (FileError) return FALSE;
		buf = GetBuffer(laenge);
		ReadFile(handle, laenge, buf);
		CloseFile(handle);
		if (FileError) return FALSE;
		/* Degas, monochrom: ein Wort Aufloesung (2), 16 Farbwoerter. */
		if (laenge == 32034 && (buf[0] != 0 || buf[1] != 2)) return FALSE;
		memcpy(ziel32000, buf + (laenge - 32000), 32000);
		return TRUE;
	} else {
		HeaderType h;
		const unsigned char *daten;
		unsigned long datenlaenge, groesse;
		unsigned char *ziel;
		unsigned y, zb;
		int ok;
		if (!ImgLesen((char *)pfad, &h, &daten, &datenlaenge)) return FALSE;
		if (h.LineWidth == 0 || h.LineWidth > 640 || h.Lines == 0 || h.Lines > 400)
			return FALSE;
		zb = LineBytes + WordAusgleich;
		groesse = (unsigned long)zb * h.Lines;
		ziel = malloc(groesse);
		if (!ziel) return FALSE;
		ok = Decompress(daten, datenlaenge, ziel, groesse, &h);
		if (ok) {
			memset(ziel32000, 0, 32000);
			for (y = 0; y < h.Lines; y++)
				memcpy(ziel32000 + y * 80, ziel + (unsigned long)y * zb,
				       LineBytes < 80 ? LineBytes : 80);
		}
		free(ziel);
		return ok;
	}
}

int TitelbildSuchen(const char *verzeichnis, unsigned char *ziel32000)
{
	char gefunden[256], pfad[DateiPfadLaenge];
	unsigned i;
	int fehler = FileError, da = 0;
	for (i = 0; i < sizeof TitelbildNamen / sizeof TitelbildNamen[0] && !da; i++)
		if (FindFileCI(verzeichnis, TitelbildNamen[i], gefunden)) {
			Concat(pfad, verzeichnis, gefunden);
			da = TitelbildAus(pfad, ziel32000);
		}
	if (!da) {
		/* HASCS III: das Bild, das B# nennt, hat den Namen des Satzes
		   (TOMB.PIC) -- das einzige .PIC neben SPR und DAT. */
		DIR *d = opendir(verzeichnis);
		struct dirent *de;
		while (d && !da && (de = readdir(d)) != NULL) {
			size_t l = strlen(de->d_name);
			if (l < 5 || strcasecmp(de->d_name + l - 4, ".PIC")) continue;
			Concat(pfad, verzeichnis, de->d_name);
			da = TitelbildAus(pfad, ziel32000);
		}
		if (d) closedir(d);
	}
	/* Ein fehlendes oder unlesbares Titelbild ist kein Fehler des
	   Spiels: was vorher an FileError stand, bleibt, sonst nichts. */
	FileError = fehler;
	return da;
}

int TitelbildLaden(void)
{
	TitelbildStand++;
	TitelbildDa = TitelbildSuchen(PrgPath, TitelbildPunkte);
	return TitelbildDa;
}
