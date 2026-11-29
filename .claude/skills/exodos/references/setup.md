# Set up

Work through what `rebeep exodos status` says is missing, with the user: offer to do each step, or
tell them how, whichever they like.

## Say this first

- eXoDOS's games are copyrighted. Whether to download them is the user's call.
- A torrent also uploads to others while it runs. `fetch` stops it once the game is in.

## Which setup

Give the user the choice, with the sizes:

| Setup | Downloads | For |
|---|---|---|
| **Games only** (suggest it) | eXo's torrent file, 2.6 MB, then each game | Testing ReBeep and making profiles. Any system |
| **eXoDOS Lite** | About 6.6 GB, then eXo's setup unpacks about 8 GB more | Also browsing the games in eXo's own front end |
| **They have eXoDOS** | Nothing | Point `setup` at its folder: its zips are reused |

## The folders

Ask where eXoDOS should live: assume no default. Check that drive's free space. Games download to
its `downloads` subfolder unless they name another. Neither folder goes inside the repo. Then:

```sh
rebeep exodos setup <folder>   # --downloads <folder> for another
```

## The downloader: aria2

`fetch` needs `aria2c`. When `status` finds none:

1. Find how [aria2](https://aria2.github.io/) installs on their system, show the command, ask, then
   run it. A command that needs their password, they run (`! <command>`).
2. Run `status` again. If it still finds none, set `REBEEP_ARIA2C` to the program's absolute path.

Verified on Windows 11: `winget install --id aria2.aria2 --exact --version 1.37.0`. Linux and
macOS: not verified.

## eXoDOS Lite

Only when they want eXo's front end. Work out the download with them:

1. Get `eXoDOS_Lite.torrent` from [eXo's page](https://www.retro-exo.com/exodos.html) and download
   it with whatever torrent program they like, or `aria2c` (`--seed-time=0` stops sharing when
   done). The torrent makes an `eXoDOS` folder: save it into that folder's parent.
2. They run eXo's setup in the folder; on Windows it is `Setup eXoDOS.bat`. From reading it, never
   run here: it takes about an hour by its own estimates, asks about adult games, screen options
   and a desktop icon, and adds a ScummVM settings file to their user profile if they have none.
   Elsewhere, follow eXo's page (not verified).
3. `rebeep exodos setup <folder>`.

## A new eXoDOS release

`setup` refuses a torrent file from eXo's site that isn't the pinned one. Check eXo's page, then
update `TORRENT` (SHA-256 and size) in
[`tools/lib/exodos.mjs`](../../../../tools/lib/exodos.mjs).
