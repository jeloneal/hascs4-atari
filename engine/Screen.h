#ifndef SCREEN_H
#define SCREEN_H

#define MaxObjects 100

#define Exit  (1<<0) /* Flags */
#define Editable  (1<<1)
#define Selectable  (1<<2)

#define Outlined  (1<<8)
#define Inverted  (1<<9)
#define Edited  (1<<10)
#define Centered  (1<<11)
#define BigText  (1<<12)
#define SpriteFill  (1<<13)

typedef struct {
	unsigned x, y, w, h; /* relativ Position */
	char Text[81], Input[81];
	BITSET Flags; /* Special Properties */
} ObjectType;
  
typedef struct {
	unsigned x, y, w, h;
	char Title[81];
	ObjectType Obj[MaxObjects+1];
	int n; /* Number of Objects */
	unsigned Zurueck; /* der Rueckweg (ScreenZurueck), 0 fuer keinen */
	/* Der Knopf, den Return nimmt (HandleScreen): Pfeile und Tab
	   bewegen ihn, und erst dann wird er gezeigt -- wer mit Maus oder
	   Finger waehlt, sieht keinen zweiten getoenten Knopf. */
	unsigned Fokus;
	int FokusGezeigt;
} ScreenType;
    

extern ScreenType DScreen;
extern int DScreenActive; /* 1 while Screen overlay is visible, 0 after RestoreScreen */


/************************************************************************/

void NewScreen(unsigned sx, unsigned sy, unsigned sw, unsigned sh, char *t);

unsigned AddObject(unsigned ox, unsigned oy, unsigned ow, unsigned, char *t, BITSET f);

/* Welcher Exit-Knopf der Rueckweg ist: ihn waehlt die Zurueck-Taste
   (ZurueckTaste, System.h), und am Handy steht dann ein Kreuz im
   Fenster. Ohne ihn tut Zurueck in diesem Menue nichts. */
void ScreenZurueck(unsigned id);

/* Das Objekt im Tastaturfokus, wenn er gezeigt wird; sonst 0. */
unsigned ScreenFokus(void);
/* Ein Rueckweg ohne eigenen Knopf: HandleScreen liefert ihn auf Zurueck,
   und er ist keiner der Knoepfe (ReitFrage: Aufsteigen und Angreifen tun
   beide etwas, und Zurueck heisst keins von beiden). */
#define ScreenOhneKnopf 0xFFFFu

/************************************************************************/

void SetInputString(unsigned i, char *s);

/* Copies the object's input text into s, bounded by ssize. */
void GetInputString(unsigned i, char *s, size_t ssize);

void SetInputCard(unsigned i, unsigned c);

unsigned GetInputCard(unsigned i);

unsigned GetFlagSelected(unsigned i);

void SetFlagSelected(unsigned i, unsigned f);

/************************************************************************/

void DrawObject(unsigned i);

void DrawScreen(void);

/************************************************************************/

unsigned HandleScreen(void);

#endif /* SCREEN_H */
