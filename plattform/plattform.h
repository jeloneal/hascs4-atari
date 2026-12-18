/* Schnittstelle der Plattformschicht: was PC-Prüfstand und Atari beide liefern. */
#ifndef PLATTFORM_H
#define PLATTFORM_H
#include <stdio.h>
unsigned long ZufallStand(void);          /* Zustand des Zufallsgenerators */
void SkriptOeffnen(const char *datei);    /* Eingaben aus einer Datei statt von Maus und Tastatur */
void ZustandOeffnen(const char *datei);   /* Spielzustand bei jedem Warten hierhin schreiben */
void ZustandSchreiben(const char *anlass);
void ProbeEnde(int ergebnis);
void ProfilStart(void);                   /* Profiler (nur Atari, nur mit PROFIL.INF) */
void ProfilAn(int an);
extern int ProfilAb;
void ProfilEnde(void);
extern int EingabeProtokoll;              /* Handbetrieb: jede Eingabe nach TASTEN.TXT */
#endif
