/* Profiler für den Prüfstand auf dem Atari: Der 200-Hz-Takt (Timer C) zählt, an welcher Stelle das Programm gerade ist.
   Aktiv nur, wenn PROFIL.INF im Ordner liegt. Auswertung: werkzeuge/profil.py. Auf dem PC leer. */
#include <stdio.h>
#include <stdlib.h>
#include "plattform.h"
int ProfilAb = 8;      /* gezählt wird nach so vielen Zuständen; eine Zahl in PROFIL.INF ändert es (Vorspann messen) */
#ifdef __MINT__
#include <mint/osbind.h>
#include <mint/basepage.h>
extern void ProfTakt(void);
void (*ProfAlt)(void);
unsigned long ProfBasis, ProfLaenge, ProfAussen, ProfAn;
unsigned short *ProfFeld;
/* Ausnahmerahmen des 68030: SR, PC, Format. Über den beiden geretteten Registern liegt der PC bei 10(sp). */
__asm__("	.text\n	.even\n	.globl	_ProfTakt\n_ProfTakt:\n"
	"	tstl	_ProfAn\n	beq	2f\n	movel	%d0,%sp@-\n	movel	%a0,%sp@-\n	movel	%sp@(10),%d0\n	subl	_ProfBasis,%d0\n	cmpl	_ProfLaenge,%d0\n	bcc	1f\n"
	"	lsrl	#3,%d0\n	addl	%d0,%d0\n	moveal	_ProfFeld,%a0\n	addqw	#1,%a0@(0,%d0:l)\n	bra	3f\n1:	addql	#1,_ProfAussen\n3:	moveal	%sp@+,%a0\n	movel	%sp@+,%d0\n"
	"2:	movel	_ProfAlt,%sp@-\n	rts\n");
extern int main(int, char **);
static int Haengt;
static long Anhaengen(void) { ProfAlt = *(void (**)(void))0x114L; *(void (**)(void))0x114L = ProfTakt; return 0; }
static long Abhaengen(void) { *(void (**)(void))0x114L = ProfAlt; return 0; }

void ProfilStart(void)
{
	FILE *f = fopen("PROFIL.INF", "r");
	if (!f) return;
	if (fscanf(f, "%d", &ProfilAb) != 1) ProfilAb = 8;
	fclose(f);
	ProfBasis = (unsigned long)_base->p_tbase; ProfLaenge = (unsigned long)_base->p_tlen;
	ProfFeld = calloc(ProfLaenge / 8 + 1, 2);
	if (!ProfFeld) { fprintf(stderr, "Profil: kein Speicher\n"); return; }
	Supexec(Anhaengen); Haengt = 1;
}
void ProfilAn(int an) { ProfAn = an; }
void ProfilEnde(void)
{
	FILE *f; unsigned long i;
	ProfAn = 0;
	if (!Haengt) return;
	Supexec(Abhaengen); Haengt = 0;
	f = fopen("PROFIL.TXT", "w");
	fprintf(f, "main %lx\naussen %lu\n", (unsigned long)main - ProfBasis, ProfAussen);
	for (i = 0; i < ProfLaenge / 8 + 1; i++) if (ProfFeld[i]) fprintf(f, "%lx %u\n", i * 8, ProfFeld[i]);
	fclose(f);
}
#else
void ProfilStart(void) {}
void ProfilAn(int an) { (void)an; }
void ProfilEnde(void) {}
#endif
