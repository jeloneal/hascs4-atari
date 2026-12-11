| Starter für HASCS4.PRG mit fester Farbwahl: HASCS16.PRG (16 Farben) und HASCS256.PRG (256 Farben, nur Falcon; am TT gibt es 16).
| Ohne C-Bibliothek, rund 300 Bytes: gibt den eigenen Speicher bis auf einen kleinen Stapel zurück (Mshrink), startet HASCS4.PRG aus demselben
| Ordner mit der Kommandozeile FARBEN (Pexec 0) und endet mit dessen Ergebnis. HASCS4.PRG liest die Zeile aus seiner Basepage (hascs4.c).
| Übersetzt zweimal mit -DFARBEN=\"16\" bzw. \"256\" (Makefile).
	.text
start:
	move.l	4(sp),a0		| eigene Basepage
	move.l	12(a0),d0		| Textlänge
	add.l	20(a0),d0		| + Daten
	add.l	28(a0),d0		| + BSS
	add.l	#0x100+0x400,d0		| + Basepage + 1 KB Stapel
	move.l	a0,d1
	add.l	d0,d1
	and.l	#-2,d1
	move.l	d1,sp			| Stapel ans Ende des behaltenen Bereichs
	move.l	d0,-(sp)
	move.l	a0,-(sp)
	clr.w	-(sp)
	move.w	#0x4a,-(sp)		| Mshrink(0, basepage, länge)
	trap	#1
	lea	12(sp),sp
	clr.l	-(sp)			| Umgebung des Aufrufers
	pea	zeile
	pea	name
	clr.w	-(sp)			| laden und starten
	move.w	#0x4b,-(sp)		| Pexec
	trap	#1
	lea	16(sp),sp
	tst.l	d0
	bpl.s	ende
	pea	fehler			| HASCS4.PRG nicht gefunden: sagen und auf eine Taste warten
	move.w	#9,-(sp)		| Cconws
	trap	#1
	addq.l	#6,sp
	move.w	#1,-(sp)		| Cconin
	trap	#1
	addq.l	#2,sp
	moveq	#-1,d0
ende:
	move.w	d0,-(sp)
	move.w	#0x4c,-(sp)		| Pterm
	trap	#1

	.data
name:	.asciz	"HASCS4.PRG"
zeile:	.byte	laenge
text:	.ascii	FARBEN
	.set	laenge, . - text
	.byte	0
fehler:	.ascii	"\033EHASCS4.PRG fehlt in diesem Ordner.\r\nEine Taste beendet.\r\n"
	.byte	0
	.even
