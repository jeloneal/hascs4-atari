#ifndef HASCS4_EDITORBILD_H
#define HASCS4_EDITORBILD_H

/* Was der Level-Editor auf den Schirm bringt: die 24x24 Kacheln des
 * Levels links oben, das Menue und die Palette rechts, die Infozeile
 * unten, und die Copyright-Maske davor.
 *
 * Es steht nicht in Editor.c, weil Editor.c `main` hat und kein Test es
 * binden kann -- hier zeichnen der Editor und die Tests dasselbe Bild.
 * Der Zustand, den das Bild zeigt, gehoert dem Editor; er reicht ihn je
 * Aufruf herein.
 *
 * Unter der neuen Grafik zeichnet die Kachelebene das Level wie im Spiel
 * (SceneEditor, SceneRender.h): Ersatzbilder, ein Objekt auf dem Boden
 * seiner Nachbarn, ein Fenster in seiner Wand -- ohne Licht und ohne
 * Sicht, alles hell und alles bekannt. Der alte Schirm bleibt, was er war:
 * Kirchners Bild, mit umgedrehten Kacheln fuer das, was markiert ist. */

#define EditorFelder     0
#define EditorMonster    1
#define EditorGegenstand 2
#define EditorParameter  3

typedef struct {
	unsigned xoff, yoff;   /* Levelfeld der linken oberen Kachel */
	unsigned modus;        /* EditorFelder .. EditorParameter */
	unsigned sprite;       /* gewaehlte Nummer; im Parametermodus die Art */
	unsigned level;        /* Levelnummer fuer die Infozeile */
	int geaendert;         /* Level ungespeichert: '*' in der Infozeile */
} EditorBildTyp;

/* Der ganze Schirm. x, y sind die Koordinaten, die die Infozeile nennt. */
void EditorBildZeichnen(const EditorBildTyp *b, unsigned x, unsigned y);
/* Das Levelfeld (i, j), wenn es im Ausschnitt liegt. */
void EditorFeldZeichnen(const EditorBildTyp *b, unsigned i, unsigned j);
void EditorLevelZeichnen(const EditorBildTyp *b);
void EditorInfoZeichnen(const EditorBildTyp *b, unsigned x, unsigned y);
/* Die Palette rechts unten -- im Parametermodus die Arten. */
void EditorPaletteZeichnen(const EditorBildTyp *b);

/* Die Parameterart, die im Parametermodus auf Schirmkachel (tx, ty) der
   Palette steht, oder 0. Dieselbe Rechnung zeichnet die Palette und
   trifft den Klick. */
unsigned EditorParameterArtBei(unsigned tx, unsigned ty);
/* Ihr Name, oder NULL fuer eine Art, die es nicht gibt. */
const char *EditorParameterArtName(unsigned art);

/* Die Copyright-Maske, gezeichnet; zurueck kommt das Eingabefeld der
   Benutzernummer. HandleScreen ist Sache des Aufrufers. */
unsigned EditorCopyRightMaske(void);

/* Der Editor verlaesst seine Maske (Musterbearbeitung, Spielstart): die
   Kachelebene zeichnet kein Level mehr, bis EditorLevelZeichnen wieder
   eines zeigt. */
void EditorAnsichtAus(void);

#endif
