# Find, fetch, put it in the lab

Commands are `rebeep exodos <command>`.

1. **Find:** `list "<title>"`. Show the matches as titles, years and sizes. Several versions (a
   remake, a CD or SCI edition): ask which. None: use fewer words; eXoDOS may know the game by
   another title.
2. **Choose well.** ReBeep needs a real-mode game that uses the PC speaker: a DOS/4GW game won't
   work, and a self-booting one isn't expected to
   ([compatibility](../../../../docs/guide/compatibility.md)). The lab's D: holds about 64 MB for
   everything, so older, small games suit it.
3. **Fetch,** once they say yes to that title and size: `fetch <number>`. Run a large one in the
   background. If it stops, the same command goes on from what arrived.
4. **Read what it prints:** the programs at the top, the unpacked size, and files a deploy leaves
   out (eXo's empty `.exo` marker is one, and harmless). Take the lab name it suggests, or a
   clearer one: up to 8 letters, digits, `-` or `_`, not only digits. It is the profile's name too.
5. **Into the lab:** `add <number> <name>`. A name already taken (it says it needs `--yes`): ask
   for another name, or to replace that game, then add `--yes`.
6. **Deploy** with every VM closed: `rebeep build run --deploy`. Read its warnings for the game:
   - `skipped: it needs ... clusters`: D: is full. Ask the user: remove a lab game
     (`rebeep media remove game --name <NAME> --preview` first), or make D: bigger.
   - `skipped ... without 8.3 names`: check the files named aren't ones the game needs.
7. **Next:** [heard.md](heard.md).

## Pitfalls

- eXo prepares its games for DOSBox. In the lab the game is the zip as it is: it may need its own
  setup program run on the VM, or a CD the VM doesn't have.
- A start script in the zip may use DOSBox-only commands such as `CONFIG` or `MOUNT`: read it, and
  start the game's own program with the settings file it would have written.
- The lab VMs have a mouse: the user clicks in the VM window to give it to the game, and `Ctrl+End`
  or a middle click takes it back. A game may need the mouse chosen in its own setup.
- A game that arrives with disc images is likely a CD edition: look for the floppy one.
- A title in `local.md` but gone from disk: `fetch` gets it again.
