# HASCS IV für Atari TT/Falcon. `make pc` und `make atari` bauen denselben Prüfstand, `make vergleich` lässt beide dasselbe spielen.
# Mindestanforderung: 68030, 4 MB, keine FPU. FPU=1 baut zum Messen mit 68882.
MINT ?= $(HOME)/tools/mint/root
MGCC = PATH=$(MINT)/usr/bin:$$PATH LD_LIBRARY_PATH=$(MINT)/usr/lib/x86_64-linux-gnu:$(MINT)/usr/lib m68k-atari-mint-gcc
ifeq ($(FPU),1)
CPU = -m68030 -m68881
BIB = -m68030
else
CPU = -m68030 -msoft-float
# gebunden wird gegen die 68000er-Bibliotheken: die für 68020-60 benutzen immer die FPU
BIB = -m68000
endif
# Logik und Fensterleinwand aus HASCS IV; Anzeige, SceneRender, System, Font, Satz, Spielwahl, Karte, Puppet, Sound und Flaechen ersetzt plattform/
ENGINE = Charakter Charset Dialog DialogIR Disk DiskV1 Game GameScanner Global Magic Monster MonsterWerte Native Output Rucksack RulesDialog Screen Spieler Start V2Dialog Weg \
	GameMenu Version Layout Formular Zeilensatz Graphics Image Austausch Sound
EIGEN = system_kern ersatz eingabe_skript zustand profil sicht welt rahmen werte meldungen fenster spielwahl tastatur zeiger farbkachel farbzeiger farbe_anzeige auswahl ton eingabe_atari austausch_hinweis anzeige bildschirm probe
DRITTE = third_party/cjson/cJSON third_party/miniz/miniz
C_ALLE = -std=gnu99 -DOHNE_SDL_TON -DDIALOG_HISTORY_MAX=200 -funsigned-char -fno-common -DOHNE_PNG -DMINIZ_NO_STDIO -DMINIZ_NO_ZLIB_COMPATIBLE_NAMES -Iplattform/inc -Iplattform -Ibuild/engine -Ibuild/engine/third_party
# SPARSAM: Effekte weglassen, die der Atari nicht zeigt (patches 09, 10). `make VOLL=1 pc` baut zum Vergleich die volle Fassung.
ifneq ($(VOLL),1)
C_ALLE += -DSPARSAM
endif
C_PC = $(C_ALLE) -g -O1 -w
C_ATARI = $(C_ALLE) $(CPU) -O2 -fomit-frame-pointer -w -DPfadLaenge=160 -DMAX_GAMES=12 -DMAX_COLOR_SPRITES=640 -DHashMerk=512

.PHONY: pc atari vergleich clean
pc: build/pc/probe
atari: build/atari/probe.prg build/atari/hascs4.prg build/atari/hascs16.prg build/atari/hascs256.prg

build/engine/.fertig: $(wildcard engine/* patches/*)
	@rm -rf build/engine; mkdir -p build; cp -r engine build/engine
	@for p in patches/*.patch; do patch -s -d build -p1 < $$p || exit 1; done
	@printf '\n#include "leinwand_schnell.inc"\n#ifdef LEINWAND_TEST\n#include "../../tests/leinwand_test.inc"\n#endif\n' >> build/engine/Graphics.c
	@touch $@
plattform/system_kern.c: engine/System.c werkzeuge/kern_holen.py
	python3 werkzeuge/kern_holen.py

O = $(ENGINE:%=engine/%.o) $(DRITTE:%=engine/%.o) $(EIGEN:%=plattform/%.o)
build/pc/engine/%.o: build/engine/.fertig
	@mkdir -p $(@D); gcc $(C_PC) -c build/engine/$*.c -o $@
build/pc/plattform/%.o: plattform/%.c build/engine/.fertig $(wildcard plattform/*.h)
	@mkdir -p $(@D); gcc $(C_PC) -D_GNU_SOURCE -c $< -o $@
build/pc/probe: $(O:%=build/pc/%)
	gcc $^ -lm -o $@
build/atari/engine/%.o: build/engine/.fertig
	@mkdir -p $(@D); $(MGCC) $(C_ATARI) -D_GNU_SOURCE -c build/engine/$*.c -o $@
build/atari/plattform/%.o: plattform/%.c build/engine/.fertig $(wildcard plattform/*.h)
	@mkdir -p $(@D); $(MGCC) $(C_ATARI) -D_GNU_SOURCE -c $< -o $@
build/atari/probe.prg: $(O:%=build/atari/%)
	$(MGCC) $(BIB) $^ -lm -o $@
# das Programm zum Spielen: wie der Prüfstand, mit hascs4.c statt probe.c, ohne Symbole
build/atari/hascs4.prg: $(filter-out build/atari/plattform/probe.o,$(O:%=build/atari/%)) build/atari/plattform/hascs4.o
	$(MGCC) $(BIB) -s -Wl,--wrap=_unx2dos $^ -lm -o $@
# Starter mit fester Farbwahl (plattform/starter.S): rufen HASCS4.PRG mit 16 bzw. 256 auf
build/atari/hascs%.prg: plattform/starter.S
	@mkdir -p $(@D); $(MGCC) -nostdlib -nostartfiles -s -DFARBEN='"$*"' $< -o $@
build/pc/engine/Graphics.o build/atari/engine/Graphics.o: plattform/leinwand_schnell.inc
build/pc/plattform/sicht.o build/atari/plattform/sicht.o: plattform/sicht_alles.inc
build/pc/plattform/farbe_anzeige.o build/atari/plattform/farbe_anzeige.o: plattform/untergrund.inc

# Prüfprogramm der Kopierroutinen (werkzeuge/pruefe.py leinwand)
LT = $(filter-out engine/Graphics.o plattform/probe.o,$(O))
build/pc/leinwand: $(LT:%=build/pc/%) plattform/leinwand_schnell.inc tests/leinwand_test.inc tests/leinwand_main.c
	gcc $(C_PC) -D_GNU_SOURCE -DLEINWAND_TEST -fsanitize=address,undefined -fno-sanitize-recover=undefined build/engine/Graphics.c tests/leinwand_main.c $(LT:%=build/pc/%) -lm -o $@
build/atari/leinwand.prg: $(LT:%=build/atari/%) plattform/leinwand_schnell.inc tests/leinwand_test.inc tests/leinwand_main.c
	$(MGCC) $(C_ATARI) -D_GNU_SOURCE -DLEINWAND_TEST -c build/engine/Graphics.c -o build/atari/Graphics_test.o
	$(MGCC) $(C_ATARI) -D_GNU_SOURCE -c tests/leinwand_main.c -o build/atari/leinwand_main.o
	$(MGCC) $(BIB) build/atari/Graphics_test.o build/atari/leinwand_main.o $(LT:%=build/atari/%) -lm -o $@
# Prüfprogramme der Anzeige: tests/<teil>_test.c mit allem außer probe.o
AT = $(filter-out plattform/probe.o,$(O))
TEILE = welt rahmen werte meldungen fenster spielwahl tastatur zeiger farbkachel farbzeiger farbe_anzeige
# Objekte, die ein Test selbst ersetzt
OHNE_spielwahl = plattform/eingabe_skript
# Umleitungen: der Test liefert diese Funktionen selbst
EXTRA_meldungen = -DMeldungsZeile=TestMeldungsZeile -DMeldungsZeileMittig=TestMeldungsZeileMittig
EXTRA_fenster = -DWeltVergessen=TestWeltVergessen -DRahmenVergessen=TestRahmenVergessen -DWerteVergessen=TestWerteVergessen -DMeldungenVergessen=TestMeldungenVergessen
.SECONDEXPANSION:
$(TEILE:%=build/pc/test_%): build/pc/test_%: plattform/%.c tests/%_test.c tests/teil_test.h tests/zellen_test.h tests/farbe_ref.inc plattform/anzeige.h plattform/eingabe.h plattform/farbe.h plattform/kachel.h $$(filter-out build/pc/plattform/%.o,$(AT:%=build/pc/%))
	gcc $(C_PC) $(EXTRA_$*) -D_GNU_SOURCE -Wall -Itests -fsanitize=address,undefined -fno-sanitize-recover=undefined plattform/$*.c tests/$*_test.c $(filter-out build/pc/plattform/$*.o $(OHNE_$*:%=build/pc/%.o),$(AT:%=build/pc/%)) -lm -o $@
$(TEILE:%=build/atari/test_%.prg): build/atari/test_%.prg: plattform/%.c tests/%_test.c tests/teil_test.h tests/zellen_test.h plattform/kachel.h $(AT:%=build/atari/%)
	$(MGCC) $(C_ATARI) $(EXTRA_$*) -D_GNU_SOURCE -Itests -c tests/$*_test.c -o build/atari/test_$*.o
	$(MGCC) $(C_ATARI) $(EXTRA_$*) -D_GNU_SOURCE -c plattform/$*.c -o build/atari/teil_$*.o
	$(MGCC) $(BIB) build/atari/test_$*.o build/atari/teil_$*.o $(filter-out build/atari/plattform/$*.o $(OHNE_$*:%=build/atari/%.o),$(AT:%=build/atari/%)) -lm -o $@
# Aufgabe sicht (werkzeuge/pruefe.py sicht): Prüfstand mit plattform/sicht.c unter AddressSanitizer/UBSan und mit der Vergleichsfassung tests/sicht_ref.c
OS = $(filter-out plattform/sicht.o,$(O))
build/pc/probe_san: plattform/sicht.c $(OS:%=build/pc/%)
	gcc $(C_PC) -D_GNU_SOURCE -Wall -fsanitize=address,undefined -fno-sanitize-recover=undefined -c plattform/sicht.c -o build/pc/sicht_san.o
	gcc -fsanitize=address,undefined build/pc/sicht_san.o $(OS:%=build/pc/%) -lm -o $@
build/pc/probe_ref: tests/sicht_ref.c $(OS:%=build/pc/%)
	gcc $(C_PC) -D_GNU_SOURCE -c tests/sicht_ref.c -o build/pc/sicht_ref.o
	gcc build/pc/sicht_ref.o $(OS:%=build/pc/%) -lm -o $@
# vom Aufseher vor jeder Sitzung im frischen Arbeitsordner aufgerufen: Baut der Ausgangsstand?
vorpruefung: pc atari
profil: atari
	@python3 werkzeuge/profil.py $(S) $(M)
messen:
	@python3 werkzeuge/messen.py "$(ANLASS)"
pruefe:
	@python3 werkzeuge/pruefe.py $(A)
.PHONY: profil pruefe messen vorpruefung
clean:
	rm -rf build
vergleich: pc atari
	@python3 werkzeuge/vergleich.py $(S)
