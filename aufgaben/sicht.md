## Task: compute the hero's sight faster

HASCS IV is a role-playing game engine in C that we port to the Atari TT and Falcon (68030, 32 or 16 MHz, 4 MB, no FPU, 256-byte instruction and data caches).
Every step of the hero the engine computes what he sees: `MakeSichtBereich` (engine, Game.c) calls, in this order,
1. `SichtKopieren()`: copies the level around the hero into the sight area `SichtBereich[x][y]` (23x23 at radius 11, `MaxSichtmal2 + 1` per side);
2. `SichtStrahlen(feld, ende, strahlen, weite)`: walks the precomputed sight rays from the centre and marks the fields the hero sees (`LevelSpieler`, `LevelBekannt` in `.Spezial`); a ray stops behind the first field that is not transparent;
3. some engine work that does not touch the sight area, then `SichtAllesSetzen()`: for every sight tile the picture number in `OldScreen[x][y]` (field, object, monster or 513 = unknown), marks seen fields on the level map (`LevelKarte`) and tells the display what changed.
All three live in `plattform/sicht.c`, your file. They are correct; make them **faster**. **The result must stay exactly the same**: `SichtBereich`, `OldScreen`, `Level[..][..].Spezial`, the inverted-tile reset (`SichtUmgedrehtWeg`) and `BildGeaendert()` for every tile whose picture changed, the order of the first ray that reaches a field (it decides `LevelBekannt`).

### Where the time goes (TT in the emulator, 480 steps at the end of eritra2)
13.1 ms per step: `SichtStrahlen` about 55 %, `SichtAllesSetzen` about 35 % (with `SichtUmgedrehtWeg` and `BildGeaendert` called per changed tile), `SichtKopieren` about 7 %, `SichtAchsen` and `SichtLevelUmrechnung` the rest.
Ideas, none of them checked, pick what convinces you:
- `SichtStrahlen`: the rays overlap a lot near the centre, and each field visited reads `f->Spezial`, `f->Feld` and `Felder[f->Feld].Spezial` (a table of structs). A small table "transparent or not" for the sight area, filled while copying in `SichtKopieren`, saves the second lookup; `feld[k]` as one precomputed offset instead of two bytes; pointer walking instead of index arithmetic. Careful: `LevelSpieler` marks a field as reached by an earlier ray, and the first ray decides `LevelBekannt`.
- `SichtAllesSetzen`: the per-axis flags are already computed once; the column/row conditions (`(f & 0xF) == 0xA`) could become ranges of x and y; `SichtAchsen` is computed both in `SichtKopieren` and here for the same hero position (you may keep it in a static between the two calls, as long as it is recomputed when the hero, the level or the radius changes: check `Spieler.x`, `Spieler.y`, `MaxSichtweite`, the level size and `LvlCyclic`, or simply compute it in `SichtKopieren` and use it in `SichtAllesSetzen`, which always comes after it in the same step).
- `SichtKopieren`: copies 529 `LevelTyp` structs; maybe fewer fields are needed, maybe not. Measure.
- gcc 4.6 stops inlining small functions that are called from two places: in inner loops use `__attribute__((always_inline))`.
The block `#ifndef __MINT__ … SceneCels …` in `SichtAllesSetzen` is a check that runs only on the PC; keep it (it is not measured).

### Speed (TT in the emulator, 4 MB, no FPU; 480 steps in a circle around the hero at the end of each test script)
Now: eritra2 13.1 ms, flut1 14.3 ms, grab1 7.0 ms per step.
Required: eritra2 at most **9.8 ms**, flut1 at most **10.7 ms**, grab1 at most **5.3 ms**. Faster is welcome.

Plain C (gnu99, gcc 4.6 for the Atari), no assembler; the same file runs on the PC (64 bit) with AddressSanitizer and UndefinedBehaviorSanitizer. Make your own helpers `static`. Keep the four public functions (`SichtAchsen`, `SichtKopieren`, `SichtStrahlen`, `SichtAllesSetzen`) with their signatures; the declarations are in Global.h (engine, not yours).

### What the check does (`make pruefe A=sicht`, about 1 minute)
1. 24 random games on the PC (a test script, then 250 random steps), your version (with AddressSanitizer/UBSan) against the reference `tests/sicht_ref.c`: the whole game state after every input must be equal; the first different line is printed.
2. At the end of each test script, 480 steps in a circle: checksum of sight area, picture numbers and level marks equal to the reference on the PC and on the TT (Hatari), the game state on the TT equal to the PC, then the time per step on the TT.
3. The whole test bench builds for PC and Atari.

Start now: read `plattform/sicht.c`, run `make pruefe A=sicht` once to see the times, then change one thing at a time and check after each.
