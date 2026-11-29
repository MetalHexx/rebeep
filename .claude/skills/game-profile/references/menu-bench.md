# A bench with a menu: compare from one boot

When the user will go back and forth, give them one bench with a menu instead of one bench a run:
a speaker version and a sound card version of a game (hear the second, shape the first's patches
from it), a game with and without a profile, or two profiles. Set it up, and keep its rules, as
rebeep-dev's [bench.md](../../rebeep-dev/references/bench.md) says. Only the batch file differs.
Every game it starts must be on D: ([plan.md](plan.md#the-game-in-the-lab)).

## The template

```bat
@ECHO OFF
REM Bench: <game>, two to compare. BOOT.BAT runs it every boot.
IF NOT "%RBDEV%"=="1" GOTO CLEAN
:MENU
ECHO.
ECHO  1  <the speaker version>, ReBeep logging
ECHO  2  <the sound card version>, ReBeep off
ECHO  3  Done
CHOICE /C:123 /N Press 1, 2 or 3:
IF ERRORLEVEL 3 GOTO DONE
IF ERRORLEVEL 2 GOTO TWO
D:\REBEEP\REBEEP /U
LH D:\REBEEP\REBEEPD
D:
CD \GAMES\<NAME1>
ECHO <what to play, and how to quit>
ECHO Press Enter to start.
PAUSE >NUL
<program 1>
D:\REBEEP\REBEEPD /D
D:\REBEEP\REBEEPD /U
GOTO MENU
:TWO
D:\REBEEP\REBEEP /U
D:
CD \GAMES\<NAME2>
ECHO <what to listen for, and how to quit>
ECHO Press Enter to start.
PAUSE >NUL
<program 2>
GOTO MENU
:DONE
ECHO Close the VM. The log is D:\REBEEP\RBTRACE.TXT.
GOTO END
:CLEAN
ECHO This bench needs the ReBeep dev entry. Reboot and pick it.
:END
```

## Rules

- **Each choice sets up ReBeep itself:** unload what boot loaded (`REBEEP /U`), load only what the
  choice needs, and unload it after the game, so the next choice starts clean.
- **A sound card choice loads nothing.**
- **Comparing profiles:** both choices load `REBEEPD` with `/R:0`, one with `/G:LAB\<A>`, the
  other with `/G:LAB\<B>` or no `/G:`.
- **Test `ERRORLEVEL` from the highest choice down:** a test is true for its number and above.
- `/N` hides `CHOICE`'s own list of keys, so the prompt names them. Last in the list: `Done`.
- Each `/D` adds a dump to the one log, in the order picked: ask the user what they picked.
