/* Start module */
#include <stdio.h>
#include "compat.h"
#include "Start.h"
#include "Austausch.h"
#include <SDL3/SDL.h>
#include "Anzeige.h"

#include "System.h"
#include "Game.h"
#include "Disk.h"
#include "Global.h"
#include "Output.h"
#include "Charakter.h"
#include "Dialog.h"
#include "Screen.h"
#include "Sound.h"
#include "GameScanner.h"
#include "Image.h"

static unsigned Auswahl, /*SpriteAnzahl,*/ s;
static int Ok/*, OnceMore*/;

int ReadConfig() {

    /* ActivateGame() already discovered all paths (DiaPath, MapPath,
       PrgPath, PlaPath, SoundPath, IniFile) by scanning the actual
       filesystem case-insensitively.  The original Atari ST code loaded
       HASCS.CFG as a dialog script to set these paths, but that causes
       case-sensitivity bugs on Linux (CFG has uppercase "DEUTSCH\KARTEN\"
       while disk has lowercase "deutsch/karten/") and dialog-cache
       leakage between games.  We skip the CFG entirely. */

    ShowError = FALSE;
    LoadLevel(1);
    if (FileError)
        return FALSE;

    ShowError = TRUE;
    return TRUE;
}

static unsigned Anfangsmaske(void) {
	unsigned /*d, */x, wahl;
	NewScreen(8, 3, 24, 21, " HASCS IV ");
	/*d =*/ AddObject(2, 2, 20, 1, "#100#", BigText);
	/*d =*/ AddObject(2, 3, 20, 1, "#101#", BigText);
	/*d =*/ AddObject(2, 4, 20, 1, "#102#", BigText);
	/*d =*/ AddObject(2, 2, 20, 1, "#103#", 0);
	/*d =*/ AddObject(2, 3, 20, 1, "#104#", 0);
	/*d =*/ AddObject(2, 4, 20, 1, "#105#", 0);
	/*d =*/ AddObject(2, 6, 20, 1, "353", SpriteFill);
	x = AddObject(2, 8, 20, 1, "#111#", BigText|Outlined|Exit);
	/*d =*/ AddObject(2,10, 20, 1, "#112#", BigText|Outlined|Exit);
	/*d =*/ AddObject(2,12, 20, 1, "#113#", BigText|Outlined|Exit);
	/*d =*/ AddObject(2,18, 20, 1, "#114#", BigText|Outlined|Exit);
	/* Spielstaende als Datei (Lew Palm, 2026-10-15): exportieren und
	   importieren, bevor ein Held laeuft. Ueber "Ende", aber danach
	   angelegt, damit die Ziffer 4 Ende bleibt; Literale, denn kein
	   Spiel kennt Nummern dafuer (Fallgrube 28). */
	(void)AddObject(2,14, 20, 1, TexteEnglisch ? "      Export" : "    Exportieren",
	                BigText|Outlined|Exit);
	(void)AddObject(2,16, 20, 1, TexteEnglisch ? "      Import" : "    Importieren",
	                BigText|Outlined|Exit);

	DrawScreen();
	wahl = HandleScreen();
	RestoreScreen();

	return wahl + 1 - x;
}


/* Show a piece of narration, whichever store it lives in. HASCS I keeps its
 * intro and ending in inscriptions, the later generations in dialogs; the
 * caller says which by handing over a TextRef from Rules. */
static void ShowText(TextRefTyp t)
{
	if (t.Source == TextInscription) {
		if (LoadInschrift(t.Nummer))
			DoInschrift();
	} else if (t.Source == TextDialog) {
		ShowError = FALSE;
		DoDialog(t.Nummer);
		ShowError = TRUE;
	}
}

/* HASCS I death/revival mechanic (from HASCS.MOD lines 160-200).
 *
 * This is the rule as the port has always executed it, and it is **kept**:
 * the same rule now also exists as a generated dialog, and this is what that
 * dialog is measured against. Nothing in the engine calls it; the
 * differential test does. See RulesDialog.c and Start.h. */
int ReviveOrDieInCode(void) {
	unsigned price = Spieler.Grad * Rules.Revive.GoldPerGrad;

	if (Spieler.Grad > 1 && Spieler.Gold >= price) {
		/* Revival: experienced enough, and able to pay */
		ShowText(Rules.Revive.ReviveText);
		SaveLevel(Spieler.LevelNumber);

		/* The price, every part of it from Rules */
		Spieler.EP     /= Rules.Revive.XPDivisor;
		Spieler.EPnext /= Rules.Revive.XPDivisor;
		Spieler.Gold   -= price;
		if (Spieler.Grad > Rules.Revive.GradLoss)
			Spieler.Grad -= Rules.Revive.GradLoss;
		{
			unsigned loss = (unsigned)Rules.Revive.TPMaxLoss.Base;
			unsigned k;
			for (k = 0; k < Rules.Revive.TPMaxLoss.Dice; k++)
				loss += Zufall(Rules.Revive.TPMaxLoss.Sides);
			if (Spieler.TPMax > loss)
				Spieler.TPMax -= loss;
			else
				Spieler.TPMax = 1;
		}
		Spieler.TP = Spieler.TPMax;
		Spieler.LevelNumber = Rules.Revive.TargetLevel;
		if (Rules.Revive.ToStartField) {
			Spieler.x = Spieler.StartX;
			Spieler.y = Spieler.StartY;
		}
		if (Spieler.Nahrung < Rules.Revive.MinNahrung)
			Spieler.Nahrung = Rules.Revive.MinNahrung;
		Spieler.Status &= SMann; /* clear all status except gender */

		if (Rules.Revive.ClassStatLoss) {
			/* the class's own attribute pays too */
			if (SKrieger & Spieler.Typ && Spieler.St > 1) Spieler.St--;
			if (SAbenteurer & Spieler.Typ && Spieler.Ge > 1) Spieler.Ge--;
			if (SMagier & Spieler.Typ && Spieler.In > 1) Spieler.In--;
			if (SPriester & Spieler.Typ && Spieler.Zt > 1) Spieler.Zt--;
		}

		LoadLevel(Spieler.LevelNumber);
		Spieler.Sichtweite = SetLightRange();
		LoadOrSavePlayer(FALSE);
		BildGeaendert();
		return FALSE; /* continue game */
	} else {
		/* Cannot revive: say so, and the game is over -- the same end
		   the later generations have (Lew Palm, 2026-10-15). The last
		   save stays, and the title mask continues it. */
		ShowText(Rules.Revive.FinalDeathText);
		return TRUE; /* game over */
	}
}

/* What the engine calls when the character dies, for every generation.
 *
 * The rule is a dialog: HASCS II and III ship one as dialog 999, and the
 * loader writes one for HASCS I out of Rules.Revive. The contract is the one
 * the later generations already used -- the dialog clears STot when the
 * character comes back and leaves it set when he does not.
 *
 * One thing stays here, deliberately: the bookkeeping around a revival
 * (recompute the light range, write the character out, redraw the panel),
 * which has no dialog command and is not a rule.
 *
 * The end is the same for every generation (Lew Palm, 2026-10-15): the
 * death text, then back to the title mask. HASCS I asked "Weiterspielen
 * (j/n)?" here, a keypress outside any menu, and "n" deleted the hero's
 * saved levels -- his last save could no longer be continued. Now it
 * stays, and "Spiel fortsetzen" loads it, as in HASCS II and III. */
int ReviveOrDie(void) {
	ShowText(Rules.DeathText);

	if (!(STot & Spieler.Status)) {
		/* Only for the generated rule. A game that ships its own
		   dialog 999 decides for itself whether the character is
		   written out, and writing him without being asked would
		   overwrite the save a player meant to go back to. */
		if (Rules.Revive.Enabled) {
			Spieler.Sichtweite = SetLightRange();
			LoadOrSavePlayer(FALSE);
			BildGeaendert();
		}
		return FALSE; /* continue game */
	}

	return TRUE;   /* the dialog had the last word: the game is over */
}

/* Das Level laden, auf dem der Spieler steht -- und es im Kopf benennen.
 *
 * Das Titelbild laedt zur Probe Level 1 und schreibt dessen Namen hinein.
 * Ein Spielstand auf einem anderen Level las sich dann bis zum ersten
 * Levelwechsel unter falschem Namen: im Bergwerk von Agent des Herzogs
 * stand oben "ALCATROZ". Das Original benennt das Level in der Zeile nach
 * dem Laden (HASCS_II.204/HASCS_II.MOD:153), und "Weiterspielen" nach dem
 * Tod geht dort ueber denselben Weg (:312), hier also auch. */
/* Mit mindestens einer Ziffer, wie HASCS_II.204/HASCS_II.MOD:310 es
   verlangt. Ohne die Bedingung ist ein gewoehnlicher Name 0 -- und in
   Allein in Eritra und Ueber Nedimor ist die Benutzernummer 0. */
int DebugModeFuer(const char *name, unsigned benutzer)
{
	if (!name || name[0] < '0' || name[0] > '9') return FALSE;
	return benutzer == StringToCard((char *)name);
}

void LevelBetreten(void)
{
	LoadLevel(Spieler.LevelNumber);
	BildGeaendert();
}

void SpielstandBetreten(void)
{
	LevelBetreten();
	GespeichertePositionPruefen();
}

static void PlayTheGame(unsigned Wie) {
	unsigned i;
	int Ende;

	for (i = 1; i <= 7; i++)
		OutputText(" "); /* Textzeilen löschen */
	OutputText("#109#");

	/* Ein fortgesetztes Spiel steht, wo sein Spielstand sagt -- und das
	   muss im Level liegen. Ein neues setzt die Stelle gleich selbst. */
	if (Wie == 2)
		SpielstandBetreten();
	else
		LevelBetreten();
	if (Wie == 1 || Wie == 3) {
		Spieler.Sichtweite = SetLightRange();
		/* LevelSpezial[0/1], die rohen Woerter des Kopfs: in HASCS I
		 * und II der Start. Unter einem HASCS-III-Kopf der Version 10
		 * stehen dort Bytes der Flags und der Sichtweite, und das
		 * Original setzt den Spieler in die Mitte (HASCSIII/250295/
		 * START.I:130) -- das bleibt, wie es war. LevelFlags und
		 * LevelSichtweite tragen fuer HASCS III jetzt, was ihr Name
		 * sagt, und sind kein Startpunkt mehr. */
		Spieler.x = LevelSpezial[0];
		Spieler.y = LevelSpezial[1];
		/* Where this game began. Free to remember for everyone; only
		 * a revival ever reads it back. */
		Spieler.StartX = Spieler.x;
		Spieler.StartY = Spieler.y;
		/* The copy-protection action (DCheckSum, dialog 0) needs a
		 * checksum over the title picture. Which picture, and whether
		 * there is one at all, is a per-game fact.
		 * Original: HASCS_II.MOD:224-238. */
		if (Rules.ChecksumImage[0]) {
			char titlePath[DateiPfadLaenge], found[256], alt[24];
			snprintf(alt, sizeof alt, "%s", Rules.ChecksumImage);
			if (FindFileCI(PrgPath, Rules.ChecksumImage, found)) {
				Concat(titlePath, PrgPath, found);
				LoadImagePath(titlePath);
			} else {
				size_t n = strlen(alt);   /* the other extension */
				if (n > 4) snprintf(alt + n - 4, 5, ".IMG");
				if (FindFileCI(PrgPath, alt, found)) {
					Concat(titlePath, PrgPath, found);
					LoadImagePath(titlePath);
				}
			}
			FileError = FALSE; /* the picture is optional */
		}

		/* HASCS I keeps the intro in inscription 0; dialog 0 there is
		 * a title card that renders as an empty window. Rules says
		 * which store to read. */
		ShowText(Rules.IntroText);
		LoadOrSavePlayer(FALSE); /* Anfangsabspeichern */
	}
	BildGeaendert();

	SpielEnde = 0;
	do {
		int wie;
		Ende = TRUE;
		switch (wie = DoGame()) {
		case 1 : /* draufgegangen */
			Ende = ReviveOrDie();
			break;
		case 3 : /* geschafft ! */
			/* The two differ only in whether the ending is spoken
			 * before or after the game is wound up. */
			if (Rules.VictoryTextFirst) {
				ShowText(Rules.VictoryText);
				DeleteLevels();
				LoadOrSavePlayer(FALSE);
			} else {
				DeleteLevels();
				LoadOrSavePlayer(FALSE);
				ShowText(Rules.VictoryText);
			}
			break;
		}
		if (Ende) SpielEnde = wie;
	} while (!Ende);
}


static void TexteLaden(void);

void TexteBereitstellen(void) {
	TexteLaden();
	UnbekannteNamenSetzen(ActiveGameEnglisch);
	/* Eigene Klassennamen eines Spiels (games.json, 2026-10-20): die
	   Texte 0-4 sind in jeder Generation die Namen der Klassen. */
	{
		unsigned k;
		for (k = 0; k < MaxClasses; k++)
			if (Rules.ClassName[k][0]) TextSetzen(k, Rules.ClassName[k]);
		/* Und was games.json am Text des Spiels berichtigt. */
		for (k = 0; k < TextKorrekturZahl; k++)
			TextSetzen(TextKorrekturen[k].Nummer, TextKorrekturen[k].String);
	}
	/* Gefragt wird beim Aufstieg nur, wo ein Lehrmeister einen
	   aufgehobenen einloesen kann (Lew Palm, 2026-10-15): sieben Spiele
	   haben einen, in allen anderen war ein Nein verschenkt. Die Dialoge
	   sind jetzt erreichbar, auch die von HASCS III aus der CFG. */
	if (Rules.Stufe.Frage && !LehrmeisterImSpiel())
		Rules.Stufe.Frage = FALSE;
}

/* Die Tabelle, wie das Spiel sie mitbringt, und was HASCS IV fuer ein
   Spiel ohne eigene Texte einsetzt. */
static void TexteLaden(void) {
	/* Ein natives Spiel hat seine Tabelle schon: ActivateGame nahm sie
	   aus texts.json. LoadIniTexts wuerde sie leeren und mangels
	   INI-Datei umkehren, und die Vorgaben unten traeten an ihre Stelle.
	   Was die Tabelle dann noch leer laesst, behandeln die Regeln darunter
	   wie bei jedem anderen Spiel. */
	if (!Rules.TextsShipped) {
		LoadIniTexts(); /* Try binary/plaintext INI file first */
		if (AnzahlTexte == 0 && Rules.IniFromDialog) {
			/* HASCS III uses dialog-script INI files (dialog 1000) */
			ShowError = FALSE;
			DoDialog(IniDialog);
			ShowError = TRUE;
		}
	}
	if (AnzahlTexte == 0 && Rules.RequireIniTexts) {
		/* HASCS III requires INI texts for menu labels #100#-#114# */
		fprintf(stderr, "FATAL: Keine Texte geladen! "
			"(IniFile='%s', PrgPath='%s')\n", IniFile, PrgPath);
		fprintf(stderr, "Das Spiel kann ohne Texte nicht starten.\n");
		ExitWorkstation(1);
	}
	/* HASCS I/II games may have no global INI file — load hardcoded
	 * German defaults so #NNN# text tokens resolve correctly. */
	if (AnzahlTexte == 0)
		LoadDefaultTexts();

	/* Set #100# (title) and #105# (author) for HASCS I/II games.
	 * Center text within the 20-char BigText title area to match
	 * the HASCS III title screen appearance. */
	if (Rules.SynthesiseTitleTexts) {
		unsigned ti;
		for (ti = 1; ti <= AnzahlTexte; ti++) {
			if (Text[ti].Nummer == 100 && Text[ti].String[0] == '\0') {
				/* Der Titel auf die drei Zeilen der Maske --
				   #100#, #101#, #102# --, umgebrochen statt
				   abgeschnitten. Zwoelf der siebenundzwanzig
				   Titel sind laenger als eine Zeile; aus
				   "Expedition nach Vartoria" wurde vorher
				   "EXPEDITION NACH VART". */
				char *ziel[3] = { NULL, NULL, NULL };
				unsigned k, gefunden = 0;
				for (k = 1; k <= AnzahlTexte && gefunden < 3; k++)
					if (Text[k].Nummer >= 100
					 && Text[k].Nummer <= 102
					 && Text[k].String[0] == '\0') {
						ziel[Text[k].Nummer - 100] =
							Text[k].String;
						gefunden++;
					}
				if (ziel[0]) {
					char *dicht[3]; unsigned d = 0;
					for (k = 0; k < 3; k++)
						if (ziel[k]) dicht[d++] = ziel[k];
					/* Wie viele Zeilen belegt wurden, ist
					   hier ohne Belang: die uebrigen sind
					   leer und drucken nichts. */
					(void)TitelUmbrechen(ActiveGameTitle,
					                     dicht, d, 20,
					                     sizeof Text[ti].String);
				}
			}
			/* Center #105# (author line) if it has content */
			if (Text[ti].Nummer == 105 && Text[ti].String[0] != '\0') {
				char *s = Text[ti].String;
				/* Strip existing leading spaces */
				char *start = s;
				while (*start == ' ') start++;
				unsigned len = strlen(start);
				if (len > 0 && len < 40) {
					unsigned pad = (40 - len) / 2;
					char buf[61];
					memset(buf, ' ', pad);
					strncpy(buf + pad, start, sizeof buf - 1 - pad);
					buf[sizeof buf - 1] = '\0';
					strncpy(s, buf, sizeof Text[ti].String - 1);
					s[sizeof Text[ti].String - 1] = '\0';
				}
			}
		}
	}
}


/* Der Name wird einmal gelesen, wie im Original (HASCSIII/250295/
   START.I:192-216): bis 2026-10-09 (Review N13) oeffnete ein geloester
   Spielstand unter "Weiterspielen" die Dateiauswahl ein zweites Mal.
   Und ein Spielstand, der sich nicht laden laesst, wird gemeldet, statt
   still zur Titelmaske zurueckzufallen (wie N1 im Systemmenue). */
int SpielstandUebernehmen(unsigned *auswahl, const char *name)
{
	int Ok = TRUE;
	snprintf(Spieler.Name, sizeof Spieler.Name, "%.*s",
		 (int)(sizeof Spieler.Name - 1), name);
	FileError = FALSE;
	if (*auswahl == 2) {
		LoadOrSavePlayer(TRUE);
		Ok = !FileError;
		if (Ok && (Spieler.LevelNumber == 0
		        || Spieler.LevelNumber > 999))
			*auswahl = 3; /* geloest: weiter als alter Charakter */
	}
	if (Ok && *auswahl == 3) {
		LoadOldPlayer();
		Ok = !FileError;
		if (Ok)
			DeleteLevels();
	}
	if (!Ok) {
		fprintf(stderr, "Spielstand '%s' nicht lesbar\n", name);
		OutputText("Ladefehler!");
		FileError = FALSE;   /* gemeldet; zurueck zur Titelmaske */
	}
	return Ok;
}

/* Die Credits beim Start, je Angabe eine Zeile (Lew Palm, 2026-10-15).
   Kirchners "Copyright (c) 1987-1995" stammt aus seinem eigenen
   HASCS-III-Quelltext; die Portierung nach C machten Peter Backes und Lew
   Palm im April 2012, hauptsaechlich Peter. Keine Versionsnummer: die
   gehoert zu --version und ins Systemmenue, nicht zwischen die Namen.
   Mittig in der Breite der Anzeige (OutputMittig) -- die Zeilen sind
   laenger als Kirchners 28 Zeichen. Vorher leer: wer in die Titelmaske
   zurueckkommt, saehe sonst den vorigen Block im Verlauf darueber. */
void CopyrightAusgeben(void)
{
	MeldungenLeeren();
	OutputMittig("HASCS IV \xc2\xa9 2026 Lew Palm");
	OutputMittig("C-Portierung \xc2\xa9 2012 Peter Backes, Lew Palm");
	OutputMittig("HASCS I-III \xc2\xa9 1987-1995 Alexander Kirchner");
	if (SpielstaendeFluechtig) {
		OutputText("");
		OutputMittig("Dieser Browser gibt der Seite keinen Speicher:");
		OutputMittig("Spielst\xc3\xa4nde halten nur, bis sie zugeht.");
	}
}

/* HASCS I zeigte HASCS.INT, waehrend es Sprites und Daten lud
   (HASCS_I.2_0/HASCS.MOD:227-232), HASCS II sein Titelbild mittig und
   wartete (HASCS_II.204/HASCS_II.MOD:224-238); hier steht es, bis der
   Spieler weiter will, hoechstens sechs Sekunden. Eine Taste gilt danach in der
   Titelmaske weiter, ein Klick nicht: am Handy laege unter dem Finger der
   Knopf einer Maske, die er noch nicht gesehen hat. */
int TitelbildVorspannMs = 6000;

void TitelbildVorspann(void)
{
	EingabeTyp e;
	Uint64 bis;
	if (!TitelbildDa) return;
	TitelbildVorspannAktiv = 1;
	BildGeaendert();
	/* Roh, nicht WaitInput: dessen Warten mit Uhr nimmt Ziffern als
	   Richtungstasten und keine Klicks. Ein Knopf zaehlt mit dem
	   Druecken, und sein Loslassen wird hier noch abgeholt, sonst kaeme
	   es in der Maske an; ein Loslassen ohne Druecken davor (vom Tippen
	   in der Spielwahl) beendet nichts. */
	bis = SDL_GetTicks() + (Uint64)TitelbildVorspannMs;
	for (;;) {
		EingabeBis(&e, bis);
		if (e.Art == EingabeEnde) break;
		if (e.Art == EingabeDruck) {
			do EingabeBis(&e, bis);
			while (e.Art != EingabeLos && e.Art != EingabeEnde);
			break;
		}
		if (e.Art == EingabeTaste) {
			/* Eine Ziffer waehlt schon in der Maske; Return, Leertaste,
			   Escape beenden nur den Vorspann. */
			if (e.Taste >= '1' && e.Taste <= '9' && !TastePfeil)
				WaitInputNachgereicht = (char)e.Taste;
			break;
		}
		if (SDL_GetTicks() >= bis) break;
	}
	TitelbildVorspannAktiv = 0;
	BildGeaendert();
}

void StartGame() {
	int austauschGemeldet = 0, ersteMaske = 1;
	Editor = FALSE;
	DebugMode = FALSE;
	SoundAusgabe = TRUE;
	MaxX = 78; /* Ausgabebreite */

	TexteBereitstellen();
	/* Das Titelbild des Autors steht hinter der Titelmaske (Anzeige.c). */
	(void)TitelbildLaden();

	Spieler.x = LevelBreite / 2;
	Spieler.y = LevelHoehe / 2;
	Spieler.Sichtweite = SetLightRange();
	Spieler.Typ = 1<<0; Spieler.Sprite = 10;

	MakeSichtBereich(TRUE);
	RestoreScreen();

	do {
		/* Der Sichtbereich folgt dem Fenster schon hier, nicht erst nach
		   dem ersten Zug (Lew Palm, 2026-10-16, am Handy): sonst hat
		   die Welt hinter Titelmaske und Charakterbogen die Zeilen des
		   alten Radius, und den Rest der Hoehe nimmt die Anzeige. Hier,
		   nicht vor dem Bogen: dort steht womoeglich noch die
		   Bildschirmtastatur und macht das Fenster niedrig. */
		SichtFensterAnpassen();
		/* Nach Exportieren oder Importieren bleibt stehen, was dabei
		   geschah -- die Credits leeren die Meldungen, und die Antwort
		   war weg, bevor die Maske wieder stand (2026-10-18). */
		if (!austauschGemeldet)
			CopyrightAusgeben();
		austauschGemeldet = 0;
		/* Einmal je Spielstart, vor der ersten Maske. */
		if (ersteMaske) {
			AnzeigeTitel = 1;
			TitelbildVorspann();
			ersteMaske = 0;
		}

		/* Bis ein Held da ist, zeigt die Anzeige keinen (Anzeige.h) --
		   auch nicht, waehrend nach seinem Namen gefragt wird. Erst
		   die Charaktermaske zeigt den Helden, der gerade entsteht.
		   Bis 2026-10-11 stand hier nach der Titelmaske schon ein
		   Held aus Nullen. */
		AnzeigeTitel = 1;
		Auswahl = Anfangsmaske();
		if (Auswahl == 5 || Auswahl == 6) {
			MeldungenLeeren();
			if (Auswahl == 5) SpielstaendeExportieren();
			else SpielstaendeImportieren();
			austauschGemeldet = 1;
		}
		else if (Auswahl != 1 && Auswahl != 2 && Auswahl != 3)
			AnzeigeTitel = 0;

		if (Auswahl == 1) {
			/* New game: name entry dialog */
			NewScreen(8, 7, 23, 7, "");
			(void)AddObject(2, 2, 19, 1, "#106#", BigText);
			s = AddObject(2, 4, 19, 1, "", Editable|Outlined|BigText);
			SetInputString(s, Spieler.Name);
			DrawScreen(); (void)HandleScreen(); RestoreScreen();
			GetInputString(s, Spieler.Name, sizeof Spieler.Name);
			Ok = FALSE;
			if (Compare(Spieler.Name, ""))
				Auswahl = 0;
			else {
				AnzeigeTitel = 0;
				Ok = CreateCharakter(&Spieler);
				if (Ok)
					DeleteLevels();
			}
		}

		if (Auswahl == 2 || Auswahl == 3) {
			/* Weiterspielen oder alter Charakter: eine Dateiauswahl */
			char selected[22];
			Ok = FALSE;
			if (ShowSaveBrowser(FALSE, selected, sizeof selected))
				Ok = SpielstandUebernehmen(&Auswahl, selected);
			AnzeigeTitel = 0;
		}

		if (Auswahl >= 1 && Auswahl <= 3) {

			if (Ok) {
				DebugMode = DebugModeFuer(Spieler.Name, BenutzerNummer);
				/* Ab hier gehoeren die Meldungen dem Spiel; das
				   Copyright vom Start hatte seinen Auftritt. */
				MeldungenLeeren();
				PlayTheGame(Auswahl);
			}

		} /* if (Auswahl... */

	} while (Auswahl != 4);
}
