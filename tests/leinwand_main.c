/* Prüfprogramm für plattform/leinwand_schnell.inc: auf dem PC Zufallsfälle, auf dem Atari wenige Zufallsfälle und die Zeitmessung. */
#include <stdio.h>
#include <stdlib.h>
#include "compat.h"
#include "Graphics.h"
#include "System.h"
#include "plattform.h"
int __argc; char **__argv;
int LeinwandTest(int faelle);
void LeinwandZeit(FILE *f);
void ProbeEnde(int ergebnis) { exit(ergebnis); }
int main(int argc, char **argv)
{
	int fehler;
	__argc = argc; __argv = argv;
	InitWorkstation("Test");
#ifdef __MINT__
	FILE *f = fopen("ZEIT.TXT", "w");
	freopen("TEST.TXT", "w", stdout);
	fehler = LeinwandTest(60); fflush(stdout);
	if (!fehler) LeinwandZeit(f);
	fclose(f); f = fopen("ENDE.TXT", "w"); fprintf(f, "Ergebnis %d\n", fehler); fclose(f);
#else
	fehler = LeinwandTest(argc > 1 ? atoi(argv[1]) : 30000);
#endif
	return fehler != 0;
}
