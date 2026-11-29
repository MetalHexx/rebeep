# Heard by ReBeep

Done when a log shows ReBeep played the game's notes and the user heard them. Set it up as a
[bench](../../rebeep-dev/references/bench.md) on `mirror-msdos`, so they only press Enter.

1. **Make the game use the PC speaker.** The VMs have a Sound Blaster, and a game that finds it may
   never touch the speaker ([the game in the lab](../../game-profile/references/plan.md#the-game-in-the-lab)).
   Look through its files (`node .claude/skills/game-profile/scripts/code.mjs --game <NAME> --list`)
   for a setup program or switch, and ask the user what they know. The bench chooses the speaker
   every time.
2. **The bench:** `LH D:\REBEEP\REBEEPD` without `/R:0`, the speaker choice, the game's own
   program, then `D:\REBEEP\REBEEPD /D` ([trace.md](../../rebeep-dev/references/trace.md)). Ask for a
   short play: the title screen and a little of the game.
3. **Fetch the log** before any deploy: `rebeep disk fetch mirror-msdos REBEEP\RBTRACE.TXT`.
4. **Read it:** `node .claude/skills/game-profile/scripts/trace.mjs parts <log>`; `noteon` lines are
   notes ReBeep played. Ask what they heard.

| What happened | Likely cause | Next |
|---|---|---|
| Notes, and they heard them | Heard | Below |
| No records | The sound card played, or the program ended before it made a sound | Check the speaker choice; start the game itself, not a launcher |
| Records but no notes | Speaker sound that isn't notes, such as digitized sound | Tell the user, and note it |
| The game hangs or won't start | The game, the VM or ReBeep | Try it on the clean boot entry, without ReBeep, to tell which |

## After

1. Write the result in the game's Notes in `local.md`.
2. Offer, as questions:
   - a profile: the [game-profile skill](../../game-profile/SKILL.md);
   - a case study page, a journal of what we learned, with or without a profile
     ([adding one](../../game-profile/references/case-studies.md#adding-one)).
