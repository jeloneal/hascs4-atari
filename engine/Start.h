#ifndef START_H
#define START_H

/** Konfigurationsdatei lesen */
int ReadConfig();

/**  Spielstart zum Starten vom Editor */
void StartGame();
/* Die Credits beim Start ins Textfenster, je Angabe eine Zeile. */
void CopyrightAusgeben(void);

/* Die Texttabelle des aktiven Spiels fuellen, wie StartGame es tut:
   INI-Datei, sonst Dialog 1000, sonst die Vorgaben, dazu der Titel --
   oder nichts davon, wenn das Spiel seine Texte mitbringt
   (Rules.TextsShipped). Der eine Weg, damit der Konverter dieselbe
   Tabelle hinausschreibt, die ein Spieler zu sehen bekommt. */
void TexteBereitstellen(void);

/* Das Titelbild des Spiels als Vorspann (Lew Palm, 2026-10-19): es steht
   in der Welt, bis eine Taste, ein Klick oder TitelbildVorspannMs
   vergeht. Eine Taste gilt danach weiter (WaitInputNachgereicht), ein
   Klick ist verbraucht. Ohne Titelbild kehrt es sofort zurueck. */
void TitelbildVorspann(void);
extern int TitelbildVorspannMs;

/* Death, for every generation: run the dialog Rules.DeathText names and act
   on what it left in Spieler.Status. Returns TRUE when the game is over. */
int ReviveOrDie(void);

/* The HASCS I revival rule as engine code -- the reference the generated
   dialog is measured against. Nothing in the engine calls it; the
   differential test in tests/test_integration.c does, and it stays until
   that test has been green over the whole combination grid. */
int ReviveOrDieInCode(void);

/* Das Level betreten, auf dem der Spieler steht: laden und im Kopf des
   Bildschirms benennen. Der Weg nach einem geladenen Spielstand und nach
   "Weiterspielen" -- exportiert, damit ein Test ihn gehen kann. */
void LevelBetreten(void);
/* Das Level eines geladenen Spielstands betreten. */
void SpielstandBetreten(void);

/* Ob der Debug-Modus angeht: der Held traegt als Namen die Benutzernummer
   des Spielautors. */
int DebugModeFuer(const char *name, unsigned benutzer);

/* "Weiterspielen" (auswahl 2) und "alter Charakter" (3) nach der
   Dateiauswahl: die Figur `name` laden. Ein Spielstand, dessen Spiel
   geloest ist, laeuft als alter Charakter weiter -- *auswahl wird 3, mit
   demselben Namen. Liefert, ob eine Figur bereitsteht. */
int SpielstandUebernehmen(unsigned *auswahl, const char *name);

#endif /* START_H */
