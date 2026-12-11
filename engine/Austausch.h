#ifndef AUSTAUSCH_H
#define AUSTAUSCH_H

#include <stddef.h>

/* Spielstaende exportieren und importieren (Lew Palm, 2026-10-15; ROADMAP,
 * "Spielstaende exportieren und importieren").
 *
 * Eine Datei <Spiel>_<Datum>.hascs4save ist ein ZIP mit allen Helden eines
 * Spiels -- je Held NAME.sav und seine Levelkopien NAME.001 ... NAME.999,
 * genau die Namen, die die Engine selbst schreibt (Disk.c) -- und einer
 * spielstand.json: Spielverzeichnis, Titel, Datum, Helden.
 *
 * **Freundlich importiert**: keine Formatversion, die abgeglichen wird; was
 * fehlt, bekommt seinen Vorgabewert, was unbekannt ist, wird uebergangen.
 * Eine Levelkopie, die der Leser nicht versteht, bleibt weg -- das Level
 * ist dann wie nie besucht, der Held kommt durch --, und das ist ein
 * Hinweis, kein Fehler. Abgelehnt wird nur eine Datei eines anderen
 * Spiels, mit seinem Namen. Ein Held gleichen Namens wird nicht still
 * ersetzt: der Aufrufer fragt je Held.
 *
 * Gepackt und entpackt wird im Speicher (miniz, third_party/miniz, MIT):
 * am Desktop schreibt und liest der Aufrufer die Datei, im Browser geht
 * sie als Download hinaus und aus der Dateiauswahl herein. */

#define AustauschEndung   ".hascs4save"
#define AustauschMaxHelden 64

typedef struct {
	char datei[16];      /* Stamm der Dateien, "HELD" fuer HELD.sav */
	char name[64];       /* wie der Held heisst, aus seiner .sav */
	int  vorhanden;      /* hier liegt schon ein Held dieses Namens */
	unsigned kopien;     /* Levelkopien, die mitkommen */
	unsigned kopienWeg;  /* Levelkopien, die der Leser nicht versteht */
} AustauschHeld;

typedef struct {
	char spiel[160];     /* Spielverzeichnis, wie der Katalog es nennt */
	char titel[80];
	char datum[32];
	unsigned anzahl;
	AustauschHeld held[AustauschMaxHelden];
	void *zip;           /* das gelesene ZIP, bis AustauschFrei */
	size_t zipLaenge;
} AustauschTyp;

/* Packt alle Helden des aktiven Spiels (PlaPath) in ein ZIP im Speicher.
   *daten gehoert danach dem Aufrufer (free). Liefert die Zahl der Helden,
   0, wenn es keinen gibt (dann ist *daten NULL), und -1 bei einem Fehler
   -- meldung sagt dann, welcher. */
int SpielstaendePacken(void **daten, size_t *laenge, char *meldung, size_t n);

/* Der Dateiname fuer einen Export jetzt: Titel des Spiels, ASCII, mit
   Datum und Uhrzeit, damit ein zweiter Export den ersten nicht
   ueberschreibt. */
void AustauschDateiname(char *s, size_t n);

/* Liest ein ZIP aus dem Speicher (es wird kopiert). 1 = ein Spielstand
   dieses Spiels; 0 = abgelehnt, meldung sagt warum -- ein fremdes Spiel
   mit seinem Titel, oder keine Spielstanddatei. */
int SpielstaendeLesen(const void *daten, size_t laenge, AustauschTyp *a,
                      char *meldung, size_t n);

/* Schreibt Held i nach PlaPath: seine .sav und jede Levelkopie, die der
   Leser versteht; die alten Levelkopien eines gleichnamigen Helden gehen
   vorher weg, sonst mischten sich zwei Staende. Liefert 1 bei Erfolg. */
int HeldEinspielen(const AustauschTyp *a, unsigned i, char *meldung, size_t n);

void AustauschFrei(AustauschTyp *a);

/* Die Bedienung: packen und als Datei anbieten, holen und je Held
   einspielen -- ein gleichnamiger wird gefragt ("Ueberschreiben /
   Behalten"). Was geschah, steht in den Meldungen. */
void SpielstaendeExportieren(void);
void SpielstaendeImportieren(void);

#endif
