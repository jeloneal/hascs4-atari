/* Ton: Kirchners Samples (geladen von engine/Sound.c, 8 Bit mit Vorzeichen, mono) über den DMA-Ton von TT und Falcon, wie auf dem STE, für den er sie gebaut hat.
   Die Register sind auf beiden Rechnern dieselben (STE-kompatibel): Anfang und Ende des Puffers, Rate (6258, 12517, 25033, 50066 Hz), mono, Start mit oder ohne Schleife.
   Der DMA liest nur aus dem ST-RAM: gespielt wird aus einer eigenen Kopie dort. 6258 Hz kann der Falcon im STE-Modus nicht, solche Samples werden verdoppelt und mit 12517 Hz gespielt.
   Auf beiden Seiten (PC und Atari) wird mitgeschrieben, was zuletzt gespielt wurde (TonZustand), damit der Vergleich prüft, dass beide dieselben Töne auslösen. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "compat.h"
#include "Sound.h"
#include "Global.h"
#include "ton.h"
#ifdef __MINT__
#include <mint/osbind.h>
#endif

int SoundSchleife(void);
unsigned SoundRate(unsigned f);

static unsigned long Gespielt, LetzteLaenge; static unsigned long LetzteSumme; static unsigned LetzteRate; static int LetzteSchleife;

void TonZustand(char *s, size_t n)
{
	snprintf(s, n, "Ton %lu: Laenge %lu Summe %08lx Rate %u Schleife %d", Gespielt, LetzteLaenge, LetzteSumme, LetzteRate, LetzteSchleife);
}

#ifdef __MINT__
static unsigned char *Puffer; static long PufferBlock; static unsigned long PufferPlatz;
static unsigned long DmaAnf, DmaEnd; static int DmaRate, DmaSchleife, DmaLos;
static long DmaSetzen(void)
{
	volatile unsigned char *r = (volatile unsigned char *)0xFFFF8900L;
	r[1] = 0;                                          /* anhalten */
	if (!DmaLos) return 0;
	r[3] = (unsigned char)(DmaAnf >> 16); r[5] = (unsigned char)(DmaAnf >> 8); r[7] = (unsigned char)DmaAnf;
	r[0x0F] = (unsigned char)(DmaEnd >> 16); r[0x11] = (unsigned char)(DmaEnd >> 8); r[0x13] = (unsigned char)DmaEnd;
	r[0x21] = (unsigned char)(0x80 | DmaRate);         /* mono, Rate */
	r[1] = (unsigned char)(DmaSchleife ? 3 : 1);       /* spielen, mit oder ohne Schleife */
	return 0;
}
void TonAus(void) { DmaLos = 0; Supexec(DmaSetzen); }
static void DmaSpielen(const SoundType *s, unsigned rate, int schleife)
{
	unsigned long n = s->Length, platz, i; int doppelt = rate == 0;
	DmaLos = 0; Supexec(DmaSetzen);                    /* erst anhalten, dann den Puffer anfassen */
	if (!s->Buffer || !n) return;
	platz = (doppelt ? 2 * n : n) + 2;
	if (platz > PufferPlatz) {
		if (PufferBlock > 0) Mfree((void *)PufferBlock);
		PufferBlock = Mxalloc((long)platz + 2, 0); PufferPlatz = 0;
		if (PufferBlock <= 0) { PufferBlock = 0; return; }        /* kein ST-RAM: dann eben still */
		Puffer = (unsigned char *)((PufferBlock + 1) & ~1L); PufferPlatz = platz;
	}
	if (doppelt) { for (i = 0; i < n; i++) Puffer[2 * i] = Puffer[2 * i + 1] = s->Buffer[i]; n *= 2; rate = 1; }
	else memcpy(Puffer, s->Buffer, n);
	n &= ~1UL;                                          /* Anfang und Ende müssen gerade sein */
	if (!n) return;
	DmaAnf = (unsigned long)Puffer; DmaEnd = DmaAnf + n; DmaRate = (int)rate; DmaSchleife = schleife; DmaLos = 1;
	Supexec(DmaSetzen);
}
#else
void TonAus(void) {}
#endif

static void TonSpielen(SoundType *s)
{
	unsigned long i, h = 2166136261UL; unsigned rate; int schleife = SoundSchleife();
	if (!SoundAusgabe) return;
	rate = s->Buffer ? SoundRate((unsigned)s->Frequency) : 0;
	for (i = 0; s->Buffer && i < s->Length; i++) h = ((h ^ s->Buffer[i]) * 16777619UL) & 0xFFFFFFFFUL;
	Gespielt++; LetzteLaenge = s->Buffer ? (unsigned long)s->Length : 0; LetzteSumme = h; LetzteRate = rate; LetzteSchleife = schleife;
#ifdef __MINT__
	DmaSpielen(s, rate, schleife);
#endif
}

void InitSound(void)
{
	SoundOff.Buffer = NULL; SoundOff.Length = 0;
	SoundAusgabe = TRUE;
	SoundPath[0] = 0;
	PlaySound = TonSpielen;
}
