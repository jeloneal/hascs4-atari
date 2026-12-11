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
	if (Falcon) { AltModus = VsetMode(-1); VgetRGB(0, 256, FalPalAlt); VsetScreen(b, b, 3, m); }
	else { AltModus = Getrez(); EgetPalette(0, 16, TtPalAlt); Setscreen(b, b, 4); }
	Vsync();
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
	if (Falcon) { static long p[256]; int n = 1 << Ebenen; for (i = 0; i < n; i++) p[i] = (long)rgb[3 * i] << 16 | (long)rgb[3 * i + 1] << 8 | rgb[3 * i + 2]; VsetRGB(0, n, p); }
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
		VsetScreen(b, b, 3, m);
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
	if (Farbig) { if (Falcon) { VsetScreen(AltLog, AltPhys, 3, AltModus); VsetRGB(0, 256, FalPalAlt); } else { Setscreen(AltLog, AltPhys, AltModus); EsetPalette(0, 16, TtPalAlt); } Farbig = 0; }
	else if (Falcon) VsetScreen(AltLog, AltPhys, 3, AltModus); else { EsetPalette(0, 1, &TtAlt0); EsetPalette(254, 2, TtAlt); Setscreen(AltLog, AltPhys, AltModus); }
	Vsync(); Mfree(Block); An = 0;
}
#else
void BildschirmWahl(int farben) { (void)farben; }
int BildschirmAn(AnzeigeZiel *z) { (void)z; return 0; }
void BildschirmPalette(const unsigned char *rgb) { (void)rgb; }
void BildschirmAus(void) {}
#endif
