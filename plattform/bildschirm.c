/* Der echte Bildschirm: 640x400 schwarzweiß (ST-High) auf TT und Falcon, mit eigenem Bildspeicher im ST-RAM. Beim Ende steht alles wie vorher. */
#include <stdio.h>
#include <string.h>
#include "bildschirm.h"
#include "farbe.h"
#include "farbe_anzeige.h"
#ifdef __MINT__
#include <mint/osbind.h>
#include <mint/falcon.h>
#include <mint/cookie.h>

static int Wahl;
void BildschirmWahl(int farben) { Wahl = farben; }
static long AltLog, AltPhys, Block;
static int AltModus, Falcon, An, Farbig, Ebenen;
static short TtPalAlt[16]; static long FalPalAlt[256];
/* Falcon: Bildadresse und Farben zusätzlich direkt in die Register. Mit geladenem NVDI schaltet VsetScreen auf dem echten Falcon
   den Modus um, behält aber eine eigene Bildadresse statt unserer (BILD.TXT vom 19.12.2026): der Schirm blieb grau oder weiß. Seit die Adresse selbst gesetzt wird, geht es. */
static unsigned long HwPal[256], HwPalAlt[256]; static int HwZahl; static unsigned long HwBasis, HwIst, HwFarbe[3]; static unsigned HwShift, HwStShift, HwVco;
#define HW8(a) (*(volatile unsigned char *)(a))
#define HW16(a) (*(volatile unsigned short *)(a))
#define HWPAL ((volatile unsigned long *)0xFFFF9800L)
static long HwPalSetzen(void) { int i; for (i = 0; i < HwZahl; i++) HWPAL[i] = HwPal[i]; return 0; }
static long HwPalSichern(void) { int i; for (i = 0; i < 256; i++) HwPalAlt[i] = HWPAL[i]; return 0; }
static long HwPalZurueck(void) { int i; for (i = 0; i < 256; i++) HWPAL[i] = HwPalAlt[i]; return 0; }
static long HwLesen(void)
{
	HwIst = (unsigned long)HW8(0xFFFF8201L) << 16 | (unsigned long)HW8(0xFFFF8203L) << 8 | HW8(0xFFFF820DL);
	HwShift = HW16(0xFFFF8266L); HwStShift = HW8(0xFFFF8260L); HwVco = HW16(0xFFFF82C2L);
	HwFarbe[0] = HWPAL[0]; HwFarbe[1] = HWPAL[1]; HwFarbe[2] = HWPAL[2];
	return 0;
}
static long HwBasisSetzen(void) { HW8(0xFFFF8201L) = (unsigned char)(HwBasis >> 16); HW8(0xFFFF8203L) = (unsigned char)(HwBasis >> 8); HW8(0xFFFF820DL) = (unsigned char)HwBasis; return 0; }
static long HwAltSetzen(void) { HwBasis = (unsigned long)AltPhys; HwLesen(); if (HwIst != HwBasis) HwBasisSetzen(); return 0; }      /* beim Ende: wieder der Schirm von vorher */
int BildschirmProtokoll;
static void Notiz(const char *was)      /* jede Zeile einzeln geöffnet und geschlossen: bleibt das Programm hängen, steht die letzte Stelle in der Datei */
{
	static int begonnen; FILE *f; long nvdi = 0;
	if (!BildschirmProtokoll || !Falcon || !(f = fopen("BILD.TXT", begonnen ? "a" : "w"))) return;
	if (!begonnen) fprintf(f, "Wahl %d Tasten %lx Monitor %d NVDI %s\r\n", Wahl, (long)Kbshift(-1), VgetMonitor(), Getcookie(0x4E564449L, &nvdi) == 0 ? "ja" : "nein");
	begonnen = 1; Supexec(HwLesen);
	fprintf(f, "%s: Modus %x Phys %lx Log %lx Register %lx soll %lx Shift %x/%x VCO %x Farben %08lx %08lx %08lx\r\n", was, VsetMode(-1) & 0xFFFF, (long)Physbase(), (long)Logbase(), HwIst, HwBasis, HwShift, HwStShift, HwVco, HwFarbe[0], HwFarbe[1], HwFarbe[2]);
	fclose(f);
}
static void FalconNach(unsigned char *b)      /* nach VsetScreen: steht die Bildadresse? sonst selbst setzen */
{
	HwBasis = (unsigned long)b; Notiz("nach VsetScreen");
	Supexec(HwLesen); if (HwIst != HwBasis) { Supexec(HwBasisSetzen); Vsync(); Notiz("Adresse gesetzt"); }
}
static short Monitor(void) { return VgetMonitor(); }      /* Montype: 0 Schwarzweiß, 1 RGB, 2 VGA, 3 Fernseher */
static long MfpGpip(void) { return *(volatile unsigned char *)0xFFFFFA01L; }
/* Farbe, wenn ein Farbmonitor dran ist und SCHWARZ.INF fehlt. TT: Bit 7 des MFP (0 = Schwarzweiß-Monitor). Falcon: Monitor() 0 ist der Schwarzweiß-Monitor. */
static int FarbeMoeglich(void)
{
	FILE *f;
	if (Wahl == 1) return 0;
	if (!Wahl && (f = fopen("SCHWARZ.INF", "r"))) { fclose(f); return 0; }
	return Falcon ? Monitor() != 0 : (Supexec(MfpGpip) & 0x80) != 0;
}
/* Falcon: 256 Farben, oder 16 mit FARBE16.INF im Programmordner (halb so viel zu schreiben je Kachel, schneller, 150 KB weniger Bildspeicher; Farben aus FARBE16.DAT wie am TT) */
static int Falcon16(void)
{
	FILE *f;
	if (Wahl == 16 || Wahl == 256) return Wahl == 16;
	if ((f = fopen("FARBE16.INF", "r"))) { fclose(f); return 1; }
	return 0;
}
/* Ein Farbschirm, 640x480 (TT; Falcon am VGA-Monitor) oder 640x400 (Falcon am Fernseher oder RGB-Monitor), das Spielbild in der Mitte, oben und unten schwarz */
static int FarbschirmAn(void)
{
	long groesse; int zeilen, m = 0, y; unsigned char *b; FarbZiel fz;
	if (Falcon) { int bps = Falcon16() ? BPS4 : BPS8; m = VGA | COL80 | bps; if (Monitor() != 2) m = COL80 | bps | VERTFLAG | (VsetMode(-1) & PAL); Ebenen = bps == BPS4 ? 4 : 8; zeilen = Monitor() == 2 ? 480 : 400; }
	else { Ebenen = 4; zeilen = 480; }
	groesse = 80L * Ebenen * zeilen;
	Block = Mxalloc(groesse + 256, 0);
	if (Block <= 0) return 0;
	b = (unsigned char *)((Block + 255) & ~255L);
	AltLog = (long)Logbase(); AltPhys = (long)Physbase();
	if (Falcon) { AltModus = VsetMode(-1); VgetRGB(0, 256, FalPalAlt); Supexec(HwPalSichern); Notiz("vorher"); VsetScreen(b, b, 3, m); }
	else { AltModus = Getrez(); EgetPalette(0, 16, TtPalAlt); Setscreen(b, b, 4); }
	Vsync();
	if (Falcon) FalconNach(b);
	/* erst nach dem Umschalten: TOS leert dabei den Bildspeicher. Alles Farbe 1, schwarz */
	for (y = 0; y < zeilen; y++) { int g; unsigned char *z = b + y * 80L * Ebenen; memset(z, 0, 80 * Ebenen); for (g = 0; g < 40; g++) z[g * 2 * Ebenen] = z[g * 2 * Ebenen + 1] = 0xFF; }
	Farbig = 1;      /* vor der Palette: BildschirmPalette tut ohne Farbmodus nichts (sonst blieb die Systempalette, Farbe 1 rot) */
	{ static unsigned char grau[256][3]; int i; for (i = 0; i < 256; i++) grau[i][0] = grau[i][1] = grau[i][2] = (unsigned char)(i == 0 ? 255 : i == 1 ? 0 : 128); BildschirmPalette(&grau[0][0]); }
	fz.basis = b + (zeilen - 400) / 2 * 80L * Ebenen; fz.zeile = 80 * (unsigned)Ebenen; fz.ebenen = Ebenen;
	FarbeSchirm(&fz); Farbig = 1; An = 1;
	return 1;
}

void BildschirmPalette(const unsigned char *rgb)
{
	int i;
	if (!Farbig) return;
	if (Falcon) { static long p[256]; int n = 1 << Ebenen; for (i = 0; i < n; i++) p[i] = (long)rgb[3 * i] << 16 | (long)rgb[3 * i + 1] << 8 | rgb[3 * i + 2]; VsetRGB(0, n, p);
		for (i = 0; i < n; i++) HwPal[i] = (unsigned long)rgb[3 * i] << 24 | (unsigned long)rgb[3 * i + 1] << 16 | rgb[3 * i + 2];
		HwZahl = n; Vsync(); Notiz("nach VsetRGB"); Supexec(HwPalSetzen); Notiz("Farben gesetzt"); }
	else { static short p[16]; for (i = 0; i < 16; i++) p[i] = (short)((rgb[3 * i] >> 4) << 8 | (rgb[3 * i + 1] >> 4) << 4 | rgb[3 * i + 2] >> 4); EsetPalette(0, 16, p); }
}
/* TT: Im Schwarzweißmodus gelten die Farben 254 (Bit 0) und 255 (Bit 1), vier Bit je Anteil.
   Bit 1 im Farbregister 0 kehrt das ganze Bild um (EmuTOS: TT_DUOCHROME_INVERT); steht dort Weiß, ist es gesetzt. */
static short TtAlt[2], TtAlt0;
static const short TtWeissSchwarz[2] = { 0x0FFF, 0x0000 };

int BildschirmAn(AnzeigeZiel *z)
{
	long vdo = 0; unsigned char *b;
	if (An) return 1;
	Getcookie(C__VDO, &vdo); vdo >>= 16;
	if (vdo < 2) { fprintf(stderr, "Nur TT und Falcon\n"); return 0; }
	Falcon = vdo == 3;
	if (FarbeMoeglich()) { if (FarbschirmAn()) return 1; fprintf(stderr, "Kein Speicher fuer den Farbschirm\n"); }
	Block = Mxalloc(32000L + 256, 0);                       /* nur ST-RAM: der Bildspeicher muss dort liegen */
	if (Block <= 0) { fprintf(stderr, "Kein Speicher fuer das Bild\n"); return 0; }
	b = (unsigned char *)((Block + 255) & ~255L);
	memset(b, 0, 32000);
	AltLog = (long)Logbase(); AltPhys = (long)Physbase();
	if (Falcon) {
		int m;
		AltModus = VsetMode(-1);
		m = STMODES | COL80 | BPS1 | (AltModus & (VGA | PAL));
		if (!(m & VGA)) m |= VERTFLAG;                    /* am Fernseher oder RGB-Monitor braucht 400 Zeilen das Zeilensprungverfahren */
		Supexec(HwPalSichern); Notiz("vorher");
		VsetScreen(b, b, 3, m);
		Vsync(); FalconNach(b);
		HwPal[0] = 0xFFFF00FFUL; HwPal[1] = 0; HwZahl = 2; Supexec(HwPalSetzen); Notiz("Farben gesetzt");
	} else {
		AltModus = Getrez();
		Setscreen(b, b, 2);
		Vsync();
		EgetPalette(254, 2, TtAlt);
		EsetPalette(254, 2, (void *)TtWeissSchwarz);
		{ short ohne; EgetPalette(0, 1, &TtAlt0); ohne = (short)(TtAlt0 & ~2); EsetPalette(0, 1, &ohne); }
	}
	Vsync();
	z->basis = b; z->zeile = 80; An = 1;
	return 1;
}

void BildschirmAus(void)
{
	if (!An) return;
	if (Farbig) { if (Falcon) { VsetScreen(AltLog, AltPhys, 3, AltModus); VsetRGB(0, 256, FalPalAlt); Vsync(); Supexec(HwAltSetzen); Supexec(HwPalZurueck); } else { Setscreen(AltLog, AltPhys, AltModus); EsetPalette(0, 16, TtPalAlt); } Farbig = 0; }
	else if (Falcon) { VsetScreen(AltLog, AltPhys, 3, AltModus); Vsync(); Supexec(HwAltSetzen); Supexec(HwPalZurueck); } else { EsetPalette(0, 1, &TtAlt0); EsetPalette(254, 2, TtAlt); Setscreen(AltLog, AltPhys, AltModus); }
	Vsync(); Mfree(Block); An = 0;
}
#else
int BildschirmProtokoll;
void BildschirmWahl(int farben) { (void)farben; }
int BildschirmAn(AnzeigeZiel *z) { (void)z; return 0; }
void BildschirmPalette(const unsigned char *rgb) { (void)rgb; }
void BildschirmAus(void) {}
#endif
