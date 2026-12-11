/* Echte Eingabe auf dem Atari: Tastatur über das BIOS, Maus über die Line-A-Variablen des VDI (Position und Knöpfe), ein eigener Zeiger (zeiger.c).
   Der Zeiger des VDI bleibt versteckt: er würde in unser Bild zeichnen, ohne zu wissen, wann wir es ändern. Gezeichnet wird nur hier, vor jedem Warten. */
#ifdef __MINT__
#include <string.h>
#include <mint/osbind.h>
#include <mint/linea.h>
#include "compat.h"
#include "System.h"
#include "anzeige.h"
#include "eingabe.h"
#include "eingabe_atari.h"

static int Bereit, MausX = 320, MausY = 200, Knoepfe, AltXMax, AltYMax;
static long Takt(void) { return *(volatile long *)0x4baL; }
unsigned long AtariMs(void) { return (unsigned long)Supexec(Takt) * 5UL; }

static void Bereiten(void)
{
	if (Bereit) return;
	Bereit = 1;
	linea0();
	lineaa();                                            /* Zeiger des VDI verstecken */
	AltXMax = V_X_MAX; AltYMax = V_Y_MAX;                /* der VDI hält die Maus in diesen Grenzen: unser Bild hat 640x400 */
	V_X_MAX = 640; V_Y_MAX = 400;
	if (GCURX > 639) GCURX = 639;
	if (GCURY > 399) GCURY = 399;
	Knoepfe = MOUSE_BT & 3;
}

void AtariEingabeEnde(void)
{
	if (!Bereit) return;
	AnzeigeZeigerWeg();
	V_X_MAX = (short)AltXMax; V_Y_MAX = (short)AltYMax;
	linea9();                                            /* Zeiger des VDI wieder zeigen */
	Bereit = 0;
}

static void Maus(int *x, int *y)
{
	int mx = GCURX, my = GCURY;
	*x = mx < 0 ? 0 : mx > 639 ? 639 : mx;
	*y = my < 0 ? 0 : my > 399 ? 399 : my;
}

int AtariEreignis(EingabeTyp *e, long frist)
{
	unsigned long bis = frist >= 0 ? AtariMs() + (unsigned long)frist : 0;
	const AnzeigeZiel *z;
	Bereiten();
	memset(e, 0, sizeof *e);
	z = AnzeigeBild();
	AnzeigeZeigerWeg();
	AnzeigeZeigen();
	Maus(&MausX, &MausY);
	AnzeigeZeigerZeigen(MausX, MausY);
	for (;;) {
		int x, y, k;
		if (Bconstat(2)) {
			TasteTyp t;
			unsigned long b = (unsigned long)Bconin(2);
			if (TasteUebersetzen(b, (unsigned)Kbshift(-1), &t)) {
				if (t.ende) { AtariEingabeEnde(); ExitWorkstation(0); }
				TastePfeil = t.pfeil; TasteUmschalt = t.umschalt; TasteZiffernblock = t.ziffernblock; WaitInputCodepoint = t.cp;
				e->Art = EingabeTaste; e->Taste = (unsigned char)t.ch; e->x = MausX; e->y = MausY;
				return 1;
			}
		}
		Maus(&x, &y);
		if (x != MausX || y != MausY) { MausX = x; MausY = y; AnzeigeZeigerZeigen(x, y); }
		k = MOUSE_BT & 3;
		if (k != Knoepfe) {
			int neu = k & ~Knoepfe, los = Knoepfe & ~k;
			Knoepfe = k;
			e->x = MausX; e->y = MausY;
			if (neu) { e->Art = EingabeDruck; e->Knopf = neu & 1 ? EingabeLinks : EingabeRechts; }
			else { e->Art = EingabeLos; e->Knopf = los & 1 ? EingabeLinks : EingabeRechts; }
			return 1;
		}
		if (frist >= 0 && AtariMs() >= bis) { e->Art = EingabeEnde; return 0; }
	}
}

int AtariKnopfGehalten(void) { return Bereit ? MOUSE_BT & 3 : 0; }
#endif
