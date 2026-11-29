---
name: exodos
description: Get a DOS game from eXoDOS, one title at a time, to test ReBeep or build a game profile. Sets it up with the user (folders of their choosing, eXo's list of games, a downloader, and eXoDOS Lite if they want its game browser), finds a title, fetches only that game, adds it to the 86Box lab, checks that ReBeep hears its PC speaker, then offers a profile and a case study. Use when someone needs a copy of a DOS game to try with ReBeep, asks for a game by name, wants a new game to profile, or asks to set up eXoDOS.
---

# exodos

Gets one game at a time from [eXoDOS](https://www.retro-exo.com/exodos.html), a collection of DOS
games, into the lab. A thin router: read the one reference that matches.

**Start with** `rebeep exodos status` (`rebeep` stands for `node tools/rebeep.mjs`). It reads
`references/local.md` (the user's folders and fetched games, which git ignores) and says what is
missing. Don't ask again for what it already holds.

| The user wants | Reference |
|---|---|
| To set up, or `status` says something is missing; other folders | [references/setup.md](references/setup.md) |
| A game: find it, fetch it, put it on the VMs | [references/fetch.md](references/fetch.md) |
| To know ReBeep hears it, and what next | [references/heard.md](references/heard.md) |
| A profile for it | The [game-profile skill](../game-profile/SKILL.md) |
| VMs, deploys, benches | The [rebeep-dev skill](../rebeep-dev/SKILL.md) |

## The commands

`rebeep exodos <command>`; add `--help` for its arguments and options:

| Command | Does |
|---|---|
| `status` | The folders, the list of games and the downloader, as found |
| `setup <folder> [--downloads <folder>]` | Records the folders; downloads eXo's torrent file when there is none |
| `list <title>` | Titles with those words (quote more than one): number, size, whether on disk |
| `fetch <number>` | That one game's zip, unless on disk; what is inside; a lab name |
| `add <number> <name>` | Adds the fetched game to the lab; `--preview` first shows whether it replaces one |

## Always

- **The games are copyrighted,** downloading them is the user's call, and a torrent also uploads
  while it runs. Say so before the first download.
- **Ask first:** before installing a program, downloading, replacing a game in the lab (only then
  pass `--yes`), or deleting anything.
- **One title at a time,** the one the user chose: confirm its title and size before `fetch`.
- **Never run what eXoDOS holds on the host,** and never unpack a game: no game launchers or
  installers. The lab reads the zip. eXo's own setup, for Lite, is the user's to run.
- **Nothing of eXoDOS goes into the repo:** no games, torrent files, game lists or `local.md`.
- Keep the game's Notes in `local.md` current: heard or not, its profile, its case study.
- Offer commits; never make one unasked.
