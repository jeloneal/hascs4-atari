#ifndef HASCS4_OUTPUT_H
#define HASCS4_OUTPUT_H

/*

   Textausgabe fÃ¼r HASCS II

   written by Alexander Kirchner

   Version 2.0  23.08.89
           2.1  21.09.90 PrintLongCard
           2.2  16.10.90 GetXY
           2.3  27.01.91 Text-Datenstruktur Ã¼bernommen
           3.0  29.06.91 Entfernung aller nicht HASCS Funktionen
           3.1  30.06.91 Stringfunktionen
           3.2  09.08.93 StringToInt,cap...

*/

#define MaxText 200      /* maximale Anzahl Texte */

typedef struct {  
	char String[60 * Utf8ProZeichen + 1];   /* UTF-8, siehe Global.h */
	unsigned Nummer, Sample;
} TextTyp;


extern unsigned TextMode;       /* 0 = normal, 1 = HASCS */
extern TextTyp Text[MaxText+1];   /* Ausgabetexte */
extern unsigned AnzahlTexte;

/* Was ein unerkannter Ring, Stab, eine Rolle, eine Phiole heisst (#420# bis
   #423#). Kirchner schrieb "???", und die meisten Spiele uebernahmen es;
   HASCS IV nennt sie "Unbekannter Ring" und so fort, in der Sprache des
   Spiels (Lew Palm, 2026-10-13). Ersetzt wird nur ein Platzhalter -- leer
   oder nur Fragezeichen --, was ein Autor selbst schrieb, bleibt. Fehlt
   der Eintrag, wird er angehaengt. */
void UnbekannteNamenSetzen(int englisch);
/* Ob die Texte des aktiven Spiels englisch sind -- gesetzt, wo sie
   bereitgestellt werden (UnbekannteNamenSetzen). Fuer HASCS IVs eigene
   Worte an Stellen, die GameScanner nicht kennen (Global.c). */
extern int TexteEnglisch;

/* HASCS IVs eigene Texte (Output.c): wie viele, der i-te (liefert seine
   Nummer), und der zu einer Nummer oder NULL. Eine Nummer, die die Tabelle
   eines Spiels nicht hat, loest Print mit ihnen auf. */
unsigned StandardTexteZahl(void);
unsigned StandardTextBei(unsigned i, const char **s);
const char *StandardText(unsigned nr);
extern unsigned UnresolvedTextCount;
/* Zaehlt jede Meldung ins Textfenster (BeginOutput). */
extern unsigned long MeldungenGeschrieben;

extern unsigned MaxX; /* letzte mÃ¶gliche Cursorposition zur Ausgabe */

/* Bricht einen Titel auf hoechstens `zeilen` Zeilen von je `breite`
   Zeichen um und zentriert jede. Gebrochen wird an Leerzeichen; ein Wort,
   das allein zu lang ist, wird hart getrennt, damit nichts verschwindet.
   Gibt zurueck, wie viele Zeilen belegt sind. Gezaehlt wird in Zeichen,
   nicht in Bytes -- ein Umlaut ist als UTF-8 zwei. */
unsigned TitelUmbrechen(const char *titel, char *aus[], unsigned zeilen,
                        unsigned breite, size_t groesse);

/* Ein Text als Spalte fester Breite -- gekuerzt und aufgefuellt, beides
   in Zeichen gezaehlt. */
void SpalteAusZeichen(const char *text, unsigned breite, char *aus,
                      size_t groesse);

extern void  (*PrintChar)(unsigned); /* ZeichenAusgabe, ein Codepoint */

/* Bildschirmsteuerung */

void Cls(); /* Ganzen Bildschirm lÃ¶schen */
void GotoXY(unsigned x, unsigned y); /* Cursorpositionierung */
void GetXY(unsigned *x, unsigned *y); /* aktuelle Cursorposition */

/* Bildschirmausgaben */

void Print(char *s); /* String ausgeben */
void PrintAt(unsigned x, unsigned y, char *s); /* String an x, y ausgeben */
/* "#NNN#" aufloesen, alles andere durchreichen. */
void TextAufloesen(const char *s, char *r, size_t size);
/* Dasselbe ohne Klang und ohne Fehlermeldung -- fuer die Anzeige, die in
   jedem Bild nachschlaegt (L2). */
void TextNachschlagen(const char *s, char *r, size_t size);
/* Text nr der Tabelle setzen (angelegt, wenn es ihn nicht gibt). */
void TextSetzen(unsigned nr, const char *s);
/* Was games.json am Text eines Spiels berichtigt ("texte", 2026-10-26):
   ein Tippfehler des Autors, nicht seine Absicht. ActivateGame setzt sie,
   TexteBereitstellen legt sie ueber die Tabelle; die Dateien des Spiels
   bleiben, wie sie sind. */
#define TextKorrekturMax 8
typedef struct {
	unsigned Nummer;
	char String[60 * Utf8ProZeichen + 1];
} TextKorrekturTyp;
extern TextKorrekturTyp TextKorrekturen[TextKorrekturMax];
extern unsigned TextKorrekturZahl;
/* Eine schon aufgeloeste Beschriftung auf `breite` Zeichen: Polsterung
   am Ende weg, und was zu lang ist, endet mit einem Punkt. */
void LabelKuerzen(const char *aufgeloest, unsigned breite, char *kurz, size_t size);
void PrintCard(unsigned c, unsigned l); /* Zahl ausgeben */
void PrintLongCard(unsigned long x, unsigned z);
/* Was PrintLongCard druckt, als Zeichenkette: x rechtsbuendig in z
   Stellen, laenger, wenn x laenger ist. */
void LongCardToString(unsigned long x, unsigned z, char *s, size_t n);

/* Bildschirmeingaben */

/* Eine Eingabezeile, in Zeichen begrenzt (`l`) und in Bytes (`groesse`).
   Beides ist noetig, seit ein Zeichen bis zu drei Bytes hat: `l` ist,
   was der Schirm zeigt, `groesse` was der Puffer traegt. Die Makros
   nehmen die Groesse vom Ziel, und DESTSIZE ist ein Uebersetzungsfehler,
   wenn das Ziel ein Zeiger ist -- dann muss der Aufrufer sie nennen
   (Pitfall 18). */
void InputStringN(char *s, size_t groesse, unsigned l);
#define InputString(s, l) InputStringN((s), DESTSIZE(s), (l))
void InputCard(unsigned *c, unsigned l);
void InputClickN(char *s, size_t groesse, unsigned l,
                 unsigned *x, unsigned *y, BITSET *b);
#define InputClick(s, l, x, y, b) \
	InputClickN((s), DESTSIZE(s), (l), (x), (y), (b))

/* Textfensterausgaben */

void BeginOutput(void); /* Bereitet Ausgabe im Textfenster vor */
void EndOutput(void);  /* SchlieÃt Ausgabe im Textfenster ab */
void OutputText(char *s); /* beides */
/* Eine Meldung, die die Anzeige mittig setzt, in ihrer eigenen Breite --
   auch eine, die laenger ist als Kirchners 28 Zeichen und die Print
   deshalb umbricht (die Credits beim Start). Unter F1 steht jedes Stueck
   mittig in den Zellen. */
void OutputMittig(char *s);

/* Stringfunktionen */

void CardToString(unsigned c, unsigned l, char *s);
unsigned StringToCard(char *s);
int StringToInt(char *s);
int Compare(char *s, char *p);
int COMPARE(char *s, char *p);
int SMALLER(char *s, char *p);
/* s := p, and s := p + r, bounded by the destination.
   The macros pass the destination's real size; DESTSIZE refuses to compile if
   it is a pointer rather than an array, because then nobody knows the size.
   Where a pointer is genuinely all there is, call AssignN/ConcatN and say how
   large it is.
   Careful: System.c and Sound.c undefine these and use their own
   XAssign/XConcat, whose destination comes LAST. */
void AssignN(char *s, size_t ssize, const char *p);
void ConcatN(char *s, size_t ssize, const char *p, const char *r);
#define Assign(d, src)       AssignN((d), DESTSIZE(d), (src))
#define Concat(d, a, b)      ConcatN((d), DESTSIZE(d), (a), (b))
unsigned Length(char *s);
/* p := s[0..i-1], r := s[i..]. p may alias s; r may not. */
void SplitN(char *p, size_t psize, char *r, size_t rsize,
	    const char *s, unsigned i);
#define Split(p, r, s, i) SplitN((p), DESTSIZE(p), (r), DESTSIZE(r), (s), (i))
unsigned FindC(char *s, char c);
int InString(char *s1, char *s2);
char cap(char ch);
void AssignC(char *s, char c);

void InitOutput(void);

/* Puppet mode: read text window line (0-7) into buf. */
void GetTextWindowLine(unsigned line, char *buf, unsigned bufsize);
/* Zeile `line` des Textfensters, wie sie dasteht: die Meldung und, wenn
   dort gerade getippt wird, das Getippte mit dem Cursor (PLAN-UI L5). */
void MeldungsZeile(unsigned line, char *buf, unsigned bufsize);
/* Ist diese Zeile die Fortsetzung der vorigen -- hat Print eine zu lange
   Meldung hier umgebrochen? Die Anzeige setzt sie dann wieder zusammen
   und bricht nach ihrer eigenen Breite (Lew Palm, 2026-10-13). */
int MeldungsZeileFortsetzung(unsigned line);
/* Soll die Anzeige diese Zeile mittig setzen? (OutputMittig) */
int MeldungsZeileMittig(unsigned line);
int MeldungVerlaufMittig(unsigned i);
/* Wo das Textfenster im alten Schirm steht, in Textzellen. */
void TextFensterLage(unsigned *x, unsigned *y, unsigned *spalten, unsigned *zeilen);

/* Was oben aus dem Textfenster herausgefallen ist, damit eine Anzeige mit
   Platz mehr als acht Meldungen zeigen kann. Zeile 0 ist die zuletzt
   herausgefallene, also die direkt ueber der obersten sichtbaren. */
unsigned MeldungVerlaufAnzahl(void);
const char *MeldungVerlaufZeile(unsigned i);
int MeldungVerlaufFortsetzung(unsigned i);
void MeldungVerlaufLeeren(void);
/* Textfenster und Rueckblick leer: beim Eintritt in die Welt, damit das
   Copyright vom Start nicht als Rest in den Meldungen des Spiels steht
   (Lew Palm, 2026-10-13). */
void MeldungenLeeren(void);

/* Puppet mode: resolve #NNN# text ID to string (read-only, no side effects). */
int ResolveTextId(unsigned n, char *buf, unsigned bufsize);

/* Puppet mode: set to 1 during dialog/text input, 0 otherwise. */
extern int DialogInputActive;

/* Puppet mode: set to 1 while the character creation masks are on screen.
 * They are drawn directly rather than through Screen.c, so nothing else
 * distinguishes them from the running game -- and puppet callers that wait
 * for game_mode to become "game" would otherwise stop waiting right here,
 * with the mask still up and the player still at its dummy position. */
extern int CharakterMaskeAktiv;

/* Die Bearbeitungsmaske des Editors wartet auf Eingabe (DoEdit, nur um
 * dessen eigenes WaitInput gesetzt). Dasselbe Problem wie bei der Maske
 * oben: ohne den Merker sieht Puppet "game", und ein Test koennte nicht
 * sagen, ob der Editor die Maske je erreicht hat. */
extern int EditorMaskeAktiv;

/* Wie die letzte Partie endete, bis die naechste beginnt: 0 laeuft (oder
 * noch keine), 1 tot, 3 geloest -- was DoGame zurueckgab
 * (StartGame). Puppet meldet es als `spielende=`; nach dem Tod steht die
 * Titelmaske, und ohne den Merker saehe ein Aufrufer nur ein Menue.
 * Ersetzt EnginePromptActive, seit die Frage "Weiterspielen (j/n)?" nach
 * dem Tod weg ist (Lew Palm, 2026-10-15). */
extern int SpielEnde;

/* Das Protokoll eines Gespraechs (Lew Palm, 2026-10-22): jede Zeile, die
 * ein Dialog, eine Inschrift oder ein erzeugter Dialog ausgibt, in der
 * Reihenfolge der Ausgabe, und jede Antwort des Spielers. Es beginnt mit
 * dem Gespraech (DialogHistoryClear) und gilt, bis das naechste beginnt.
 * Unter der neuen Grafik ist das Fenster eine Ansicht davon (Anzeige.c):
 * es liest das Protokoll, nicht die Zellen des alten Fensters, und
 * scrollt darueber in Bildschirmzeilen. Kirchners Zellfenster (F1) liest
 * es weiter zeilenweise (DialogViewportRender). */
#define DIALOG_HISTORY_MAX 1000
/* 60 Zeichen plus Abschluss -- in UTF-8 gerechnet, sonst schneidet eine
   Zeile mit Umlauten mitten in einem Zeichen ab und der Rueckblick zeigt
   ein Fragezeichen, wo das Fenster daneben den Text richtig hatte. */
extern char DialogHistory[DIALOG_HISTORY_MAX][60 * Utf8ProZeichen + 1];
extern unsigned char DialogHistoryIsPic[DIALOG_HISTORY_MAX];
extern unsigned DialogHistoryPicSrcY[DIALOG_HISTORY_MAX];
extern unsigned DialogHistoryPicWs[DIALOG_HISTORY_MAX];
extern unsigned DialogHistoryPicH;  /* total picture height for re-blit */
/* Die Bilder eines Gespraechs, als Kopie ihrer Punkte (Lew Palm,
   2026-10-24): die Ansicht setzt ein Bild als Block in den Fluss, und der
   Puffer, aus dem es kam, gehoert dem naechsten #PICTURE. Eine Bildzeile
   des Protokolls traegt die Nummer ihres Bildes (1 ist das erste, 0 kein
   Bild); DialogHistoryClear gibt sie frei. */
#define DialogBilderMax 16
typedef struct {
	unsigned w, h, zeile;          /* Punkte, Bytes je Zeile */
	unsigned char *punkte;         /* 1 Bit je Punkt, 1 ist Tinte */
} DialogBildTyp;
extern DialogBildTyp DialogBilder[DialogBilderMax];
extern unsigned DialogBilderZahl;
extern unsigned char DialogHistoryBild[DIALOG_HISTORY_MAX];
/* Merkt das zuletzt gesetzte Bild (BildPunkte); die folgenden
   DialogHistoryPushPic gehoeren zu ihm. */
void DialogHistoryBildMerken(void);
extern unsigned DialogHistoryCount;
/* Eine Antwort des Spielers -- getippt oder ein angeklicktes Wort. Sie
   ist immer ein eigener Absatz: bis 2026-10-22 hing der naechste Satz
   des Dialogs an ihr, wo er in ihrer Spalte begann. */
extern unsigned char DialogHistoryAntwort[DIALOG_HISTORY_MAX];
/* Wie breit das Fenster war, in Zeichen, als die Zeile kam -- danach
   entscheidet die Absatzregel, ob ein Wort noch gepasst haette. */
extern unsigned char DialogHistorySpalten[DIALOG_HISTORY_MAX];
/* Das Gespraech: seine laufende Nummer (je DialogHistoryClear eine), das
   Fenster, das es zuletzt geoeffnet hat (FensterGeoeffnet, 0 keines), wie
   viele Zeilen des Protokolls der Spieler schon gelesen hat, und wie breit
   das Fenster in Zeichen ist. */
extern unsigned long GespraechNummer;
extern unsigned long GespraechFenster;
extern unsigned GespraechGelesen;
extern unsigned GespraechSpalten;
/* Ein Ausfuehrer hat das Fenster seines Gespraechs geoeffnet, `spalten`
   Zeichen breit. */
void GespraechFensterMerken(unsigned spalten);
/* Ist das offene Fenster das des laufenden Gespraechs? */
int GespraechImFenster(void);
/* Was der Spieler gerade in diesem Gespraech tippt, oder NULL, wenn er
   nichts gefragt wird. */
const char *GespraechEingabe(void);
void DialogHistoryPushAntwort(const char *line);
/* Das Wort, auf das der letzte Klick im gesetzten Gespraech traf (die
   Anzeige setzt es): 1 und das Wort in `aus`, sonst 0. Ein HASCS-III-
   Dialog nimmt ein angetipptes Wort als Antwort (#INPUT, GetWord); im neu
   umbrochenen, gescrollten Text sagen die Zellen des alten Fensters nicht
   mehr, welches. */
extern int (*GespraechWortBei)(char *aus, unsigned groesse);
extern int ScrollUpRequested;
extern int ScrollDownRequested;

void DialogHistoryClear(void);
void DialogHistoryPush(const char *line);
void DialogHistoryPushPic(unsigned srcY, unsigned ws);

/* Viewport modes for DialogViewport */
#define DV_MODE_ALL  0  /* Pre-filled buffer: start at top, RETURN pages, exit at end */
#define DV_MODE_WAIT 1  /* Incremental buffer: start at bottom, RETURN always exits */
/* Eine Seite ist voll (die Ausfuehrer, wenn sie die naechste Zeile
   schreiben wollen). Im alten Fenster wie DV_MODE_WAIT; im Gespraech
   wartet es nur, wenn das Ungelesene nicht mehr ins Fenster passt (Lew
   Palm, 2026-10-22: wie ein Chat). Vor #WINDOW, #OUTPUT und einem Bild
   wird immer gewartet -- danach ist das Fenster zu. */
#define DV_MODE_SEITE 2
/* Was DV_MODE_SEITE zurueckgibt, wenn es nicht gewartet hat: die Seite
   ist voll, aber nicht gelesen. Wer danach zaehlt, ob noch etwas zu
   lesen ist, darf sie nicht als gelesen abhaken. */
#define DV_NICHT_GEWARTET 2

void DialogViewportRender(unsigned rx, unsigned ry, unsigned rx2,
                          unsigned xOff, unsigned zeilen, unsigned pos);
/* Returns: 0 = exited via RETURN/click, 1 = exited via wheel-down (DV_MODE_WAIT only),
   DV_NICHT_GEWARTET = DV_MODE_SEITE and nothing waited */
/* Ein Gespraech wird abgebrochen (Lew Palm, 2026-10-17): das Kreuz oben
   rechts, die Zurueck-Taste, mitten im Dialog oder in seiner Abfrage.
   DialogViewport und die Eingaben setzen es, die Ausfuehrer hoeren bei
   der naechsten Zeile auf, und DialogAusfuehren raeumt es weg, wenn der
   aeusserste Dialog endet. */
extern int DialogAbbruch;

/* Mit wem gesprochen wird (DoMonsterDialog), fuer die Titelzeile des
   Fensters: Name und Bildnummer (SceneNumberToBank), -1 ohne Partner
   (Lew Palm, 2026-10-17). GespraechSetzen sagt es auch dem Layout. */
extern char GespraechName[48];
extern int GespraechBild;
void GespraechSetzen(const char *name, int bild);

int DialogViewport(unsigned rx, unsigned ry, unsigned rx2,
                   unsigned xOff, unsigned zeilen,
                   unsigned start_pos, int mode);

extern unsigned DialogViewportCallCount;

#endif /* HASCS4_OUTPUT_H */
