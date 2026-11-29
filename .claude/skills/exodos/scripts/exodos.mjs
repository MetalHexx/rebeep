// The exodos skill's script: finds a title in eXoDOS and fetches that one game's zip. It reads
// eXo's torrent file and drives aria2c. It never unpacks or runs anything it fetches.
//   node exodos.mjs where
//       What is set up: the folders, eXo's list of games, the downloader.
//   node exodos.mjs setup <eXoDOS folder> [--downloads <folder>]
//       Records the user's folders, and downloads eXo's torrent file (the list of games) when the
//       eXoDOS folder has none. Downloads go in its downloads/ subfolder unless told otherwise.
//   node exodos.mjs find <words of the title>
//   node exodos.mjs fetch <number that find printed>
//       Fetches that game unless its zip is on disk, and says what is inside.
//   node exodos.mjs lab <number> <NAME> [--replace]
//       Adds a fetched game to the lab (`rebeep media add game`). A game already in the lab under
//       that name is replaced only with --replace.
//
// The folders and the fetched games are kept in ../references/local.md, which git ignores, or in
// REBEEP_EXODOS_NOTES. The downloader is REBEEP_ARIA2C, else aria2c on PATH, else on Windows
// winget's or eXo's own copy. A downloader whose name ends in .mjs is run with Node.
import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { parseArgs } from 'node:util';
import { download } from '../../../../tools/lib/download.mjs';
import { to83 } from '../../../../tools/lib/fat.mjs';
import { findOnPath } from '../../../../tools/lib/manifest.mjs';
import { layout, repoRoot, resolveHome } from '../../../../tools/lib/paths.mjs';
import { checkEntryName, readZipFile, stripCommonRoot } from '../../../../tools/lib/zip.mjs';

// eXo's full torrent file lists every game. eXo re-issues it with each release: re-pin it then.
const TORRENT = {
  url: 'https://www.retro-exo.com/eXoDOS.torrent',
  sha256: '98113c3f55a44e04dea1b60dfba8fc62e4e426c6b0f98bbd160a4356afda4e63',
  size: 2750031,
};
const USAGE = 'usage: exodos.mjs where | setup <folder> [--downloads <folder>] | find <words> | fetch <number> | lab <number> <NAME> [--replace]';
const SHOWN = 25;
/** Zips above this are not opened: far too big for a lab D: anyway. */
const LOOK_INSIDE = 1024 ** 3;

const fail = (message) => {
  throw new Error(message);
};
const readable = (n) => {
  if (n >= 1e9) return `${(n / 1e9).toFixed(1)} GB`;
  return n >= 1e6 ? `${(n / 1e6).toFixed(1)} MB` : `${Math.max(1, Math.round(n / 1e3))} KB`;
};
const sizeOf = (file) => fs.statSync(file, { throwIfNoEntry: false })?.size ?? null;

// ---- the notes file -------------------------------------------------------------------------

const here = path.dirname(fileURLToPath(import.meta.url));
const TABLE = '## Fetched games';
const HEADER = '| Fetched | Title | Lab name | Notes |';
const BLANK = `# Your eXoDOS

The exodos skill's notes for this clone. Git ignores this file: it is never committed.

eXoDOS folder:
Downloads folder:

${TABLE}

${HEADER}
|---|---|---|---|
`;

function notesFile() {
  const other = process.env.REBEEP_EXODOS_NOTES;
  return other ? path.resolve(other) : path.resolve(here, '..', 'references', 'local.md');
}

function readNotes() {
  return sizeOf(notesFile()) === null ? '' : fs.readFileSync(notesFile(), 'utf8');
}

function writeNotes(text) {
  fs.mkdirSync(path.dirname(notesFile()), { recursive: true });
  fs.writeFileSync(notesFile(), text);
}

const field = (text, label) => new RegExp(`^${label}:[ \\t]*(.*\\S)`, 'm').exec(text)?.[1] ?? null;

function setField(text, label, value) {
  const line = `${label}: ${value}`;
  const old = new RegExp(`^${label}:.*$`, 'm');
  if (old.test(text)) return text.replace(old, () => line);
  if (!text.includes(TABLE)) return `${text.trimEnd()}\n\n${line}\n`;
  return text.replace(TABLE, () => `${line}\n\n${TABLE}`);
}

/** Adds a row for a title the table doesn't have. */
function record(title) {
  const lines = readNotes().split(/\r?\n/);
  if (lines.some((l) => l.split('|')[2]?.trim() === title)) return;
  const row = `| ${new Date().toLocaleDateString('en-CA')} | ${title} | | |`;
  let at = lines.indexOf(HEADER);
  if (at < 0) {
    lines.push('', TABLE, '', HEADER, '|---|---|---|---|', row, '');
  } else {
    while (lines[at]?.startsWith('|')) at++;
    lines.splice(at, 0, row);
  }
  writeNotes(lines.join('\n'));
}

/** Writes the lab name in a title's row. */
function recordLabName(title, name) {
  const lines = readNotes().split(/\r?\n/).map((line) => {
    const cells = line.split('|');
    if (cells[2]?.trim() !== title) return line;
    cells[3] = ` ${name} `;
    return cells.join('|');
  });
  writeNotes(lines.join('\n'));
}

function settings() {
  const text = readNotes();
  const root = field(text, 'eXoDOS folder');
  return { root, downloads: field(text, 'Downloads folder') ?? (root && path.join(root, 'downloads')) };
}

function ready() {
  const s = settings();
  if (!s.root) fail('no eXoDOS folder yet: ask the user for one, then run setup <folder> (references/setup.md)');
  if (!fs.existsSync(s.root)) fail(`the eXoDOS folder ${s.root} is gone: ask the user, then run setup <folder> again`);
  return s;
}

// ---- eXo's list of games ----------------------------------------------------------------------

/** eXo's own copy once its setup has run, else the one `setup` downloaded. */
function torrentFile(root) {
  const places = [path.join(root, 'eXo', 'util', 'aria', 'eXoDOS.torrent'), path.join(root, 'eXoDOS.torrent')];
  return places.find((file) => fs.existsSync(file)) ?? null;
}

const needTorrent = (root) => torrentFile(root) ?? fail(`no list of games in ${root}: run setup ${root}`);

/** The files a multi-file torrent lists, in order, as `{ path: [segments], length }`. */
function torrentFiles(buf) {
  let i = 0;
  const bad = () => fail('not a torrent file this script can read');
  const upTo = (byte) => {
    const end = buf.indexOf(byte, i);
    if (end < 0) bad();
    return end;
  };
  const next = (depth) => {
    if (depth > 8 || i >= buf.length) bad();
    const kind = String.fromCharCode(buf[i]);
    if (kind === 'i') {
      const end = upTo(0x65);
      const n = Number(buf.toString('latin1', i + 1, end));
      i = end + 1;
      return Number.isSafeInteger(n) ? n : bad();
    }
    if (kind === 'l' || kind === 'd') {
      i++;
      const items = [];
      while (buf[i] !== 0x65) items.push(next(depth + 1));
      i++;
      if (kind === 'l') return items;
      return new Map(items.flatMap((k, n) => (n % 2 ? [] : [[String(k), items[n + 1]]])));
    }
    const colon = upTo(0x3a);
    const length = Number(buf.toString('latin1', i, colon));
    if (!Number.isSafeInteger(length) || length < 0 || colon + 1 + length > buf.length) bad();
    i = colon + 1 + length;
    return buf.subarray(colon + 1, i);
  };
  const files = next(0)?.get?.('info')?.get?.('files');
  if (!Array.isArray(files)) bad();
  return files.map((f) => {
    const segments = f?.get?.('path');
    if (!Array.isArray(segments)) bad();
    return { path: segments.map(String), length: f.get('length') };
  });
}

/** A name from the torrent is used as a file name, so it must be a plain one. */
function plainName(name) {
  if (name.includes('/')) return false;
  try {
    checkEntryName(name);
    return true;
  } catch {
    return false;
  }
}

/** Every game: `eXo/eXoDOS/<title>.zip`. `number` is the file's place in the torrent, as aria2c counts. */
function games(torrent) {
  return torrentFiles(fs.readFileSync(torrent)).flatMap((file, i) => {
    const [top, folder, name, ...deeper] = file.path;
    if (top !== 'eXo' || folder !== 'eXoDOS' || deeper.length || !/\.zip$/i.test(name ?? '') || !plainName(name)) return [];
    return [{ number: i + 1, name, title: name.slice(0, -4), size: file.length }];
  });
}

/** The game's zip, complete, in the downloads folder or where eXo's installer puts it. */
function onDisk({ root, downloads }, game) {
  const places = [path.join(downloads, game.name), path.join(root, 'eXo', 'eXoDOS', game.name)];
  return places.find((file) => sizeOf(file) === game.size) ?? null;
}

// ---- commands -----------------------------------------------------------------------------------

function findAria(root) {
  if (process.env.REBEEP_ARIA2C) return process.env.REBEEP_ARIA2C;
  const found = findOnPath('aria2c');
  if (found || process.platform !== 'win32') return found;
  const places = [
    process.env.LOCALAPPDATA && path.join(process.env.LOCALAPPDATA, 'Microsoft', 'WinGet', 'Links', 'aria2c.exe'),
    root && path.join(root, 'eXo', 'util', 'aria', 'aria2c.exe'),
  ];
  return places.find((file) => file && fs.existsSync(file)) ?? null;
}

function where() {
  const { root, downloads } = settings();
  console.log(`notes: ${notesFile()}${sizeOf(notesFile()) === null ? ' (not made yet)' : ''}`);
  if (!root) {
    console.log('eXoDOS folder: not set. Ask the user for one, then run setup <folder> (references/setup.md)');
  } else {
    const torrent = fs.existsSync(root) ? torrentFile(root) : null;
    console.log(`eXoDOS folder: ${root}${fs.existsSync(root) ? '' : ' (missing)'}`);
    console.log(`downloads folder: ${downloads}`);
    console.log(`list of games: ${torrent ? `${games(torrent).length} games, from ${torrent}` : 'missing: run setup'}`);
  }
  console.log(`downloader: ${findAria(root) ?? 'aria2c not found (references/setup.md)'}`);
}

function inRepo(folder) {
  const rel = path.relative(repoRoot(), folder);
  return rel !== '..' && !rel.startsWith(`..${path.sep}`) && !path.isAbsolute(rel);
}

async function setup(folder, wanted) {
  if (!folder) fail('give the folder the user chose: setup <folder> [--downloads <folder>]');
  const old = settings();
  const root = path.resolve(folder);
  const kept = old.root === root ? old.downloads : null;
  const downloads = wanted ? path.resolve(wanted) : (kept ?? path.join(root, 'downloads'));
  for (const dir of [root, downloads]) {
    if (inRepo(dir)) fail(`${dir} is inside the ReBeep repo, where nothing of eXoDOS goes: ask for another folder`);
  }
  fs.mkdirSync(downloads, { recursive: true });
  fs.mkdirSync(root, { recursive: true });

  let torrent = torrentFile(root);
  if (!torrent) {
    torrent = path.join(root, 'eXoDOS.torrent');
    console.log(`downloading eXo's list of games (${readable(TORRENT.size)}) from ${TORRENT.url}`);
    try {
      await download(TORRENT.url, torrent, { sha256: TORRENT.sha256 });
    } catch (err) {
      const reissued = /SHA-256 mismatch/.test(err.message);
      fail(reissued ? `${err.message}\neXo's file is not the pinned one. Do not use it: check eXo's page for a new release, then re-pin TORRENT in exodos.mjs` : err.message);
    }
  }
  if (!games(torrent).length) fail(`${torrent} lists no eXoDOS games`);

  const text = readNotes() || BLANK;
  writeNotes(setField(setField(text, 'eXoDOS folder', root), 'Downloads folder', downloads));
  where();
}

const words = (text) => text.toLowerCase().replace(/['’]/g, '').split(/[^a-z0-9]+/).filter(Boolean);

function find(query) {
  const wanted = words(query);
  if (!wanted.length) fail('give some words of the title');
  const s = ready();
  // 0: the title itself. 1: every word whole. 2: every word at least starts one.
  const rank = (game) => {
    const title = words(game.title);
    if (words(game.title.replace(/\([^)]*\)/g, '')).join(' ') === wanted.join(' ')) return 0;
    if (wanted.every((w) => title.includes(w))) return 1;
    return wanted.every((w) => title.some((t) => t.startsWith(w))) ? 2 : null;
  };
  const hits = games(needTorrent(s.root))
    .map((game) => ({ ...game, rank: rank(game) }))
    .filter((game) => game.rank !== null)
    .sort((a, b) => a.rank - b.rank || a.title.localeCompare(b.title));
  if (!hits.length) {
    console.log(`no title has all of: ${wanted.join(' ')}. Try fewer words.`);
    return;
  }
  for (const game of hits.slice(0, SHOWN)) {
    const have = onDisk(s, game) ? ', on disk' : '';
    console.log(`${String(game.number).padStart(5)}  ${game.title}  [${readable(game.size)}${have}]`);
  }
  if (hits.length > SHOWN) console.log(`... and ${hits.length - SHOWN} more: add words`);
}

/** Downloads one file of the torrent. A download that stops keeps what arrived, to go on from. */
function get({ root, downloads }, torrent, game) {
  const dest = path.join(downloads, game.name);
  if (fs.existsSync(dest)) fail(`${dest} is not the size eXo lists (${game.size} bytes). Ask the user to move it away, then fetch again`);
  const aria = findAria(root) ?? fail('aria2c not found: install aria2 with the user (references/setup.md), or set REBEEP_ARIA2C');
  const partial = path.join(downloads, `.partial-${game.number}`);
  fs.mkdirSync(partial, { recursive: true });
  const args = [
    `--dir=${partial}`,
    `--select-file=${game.number}`,
    `--index-out=${game.number}=${game.name}`,
    '--seed-time=0', // stop uploading as soon as the file is here
    '--file-allocation=none',
    '--allow-overwrite=true',
    '--continue=true',
    '--bt-stop-timeout=600',
    '--summary-interval=30',
    '--show-console-readout=false', // no line that redraws itself: unreadable in a captured log
    '--console-log-level=warn',
    torrent,
  ];
  console.log(`fetching ${game.title} (${readable(game.size)})`);
  const [command, first] = aria.endsWith('.mjs') ? [process.execPath, [aria]] : [aria, []];
  const run = spawnSync(command, [...first, ...args], { stdio: 'inherit' });
  if (run.error) fail(`could not run ${aria}: ${run.error.message}`);
  const got = path.join(partial, game.name);
  if (run.status !== 0 || sizeOf(got) !== game.size) {
    fail(`the download didn't finish (aria2c exit ${run.status}). What arrived is kept in ${partial}: fetch the same number again to go on`);
  }
  fs.renameSync(got, dest);
  fs.rmSync(partial, { recursive: true, force: true });
  return dest;
}

const is83 = (name) => name.split('/').every((segment) => {
  try {
    to83(segment);
    return true;
  } catch {
    return false;
  }
});

/** A name `rebeep media add game` takes: up to 8 of A-Z, 0-9, - and _, not only digits. */
function labName(text) {
  const name = text.toUpperCase().replace(/[^A-Z0-9_-]/g, '').slice(0, 8);
  return /^\d*$/.test(name) ? `G${name}`.slice(0, 8) : name;
}

/** What the next steps need to know about a zip, read without unpacking it. */
function describe(game, zip) {
  console.log(`zip: ${zip}`);
  if (game.size > LOOK_INSIDE) {
    console.log(`not looked into: ${readable(game.size)} is far more than a lab D: holds. Tell the user`);
    return;
  }
  let all;
  try {
    all = readZipFile(zip).entries;
  } catch (err) {
    console.log(`the lab can't read this zip: ${err.message}`);
    return;
  }
  const entries = stripCommonRoot(all);
  const files = entries.filter((e) => !e.isDir);
  const unpacked = files.reduce((n, e) => n + e.size, 0);
  const programs = files.map((e) => e.name).filter((n) => !n.includes('/') && /\.(exe|com|bat)$/i.test(n));
  const left = files.map((e) => e.name).filter((n) => !is83(n));
  const wrapper = entries === all ? null : all[0].name.split('/')[0];
  console.log(`inside: ${files.length} files, ${readable(unpacked)} unpacked`);
  console.log(`programs at the top: ${programs.length ? programs.join(', ') : 'none: look in its folders'}`);
  if (left.length) console.log(`deploy leaves out ${left.length} without 8.3 names: ${left.slice(0, 3).join(', ')}`);
  console.log(`next: node .claude/skills/exodos/scripts/exodos.mjs lab ${game.number} ${labName(wrapper ?? game.title)}`);
}

/** The folders, the torrent and the game that `find` printed as `number`. */
function pick(number) {
  if (!/^\d+$/.test(number ?? '')) fail('give the number that find printed');
  const s = ready();
  const torrent = needTorrent(s.root);
  const game = games(torrent).find((g) => g.number === Number(number));
  if (!game) fail(`${number} is not a game's number: use find`);
  return { s, torrent, game };
}

function toLab(number, wanted, replace) {
  if (!wanted) fail('usage: lab <number> <NAME> [--replace]');
  const name = wanted.toUpperCase();
  if (labName(name) !== name) fail(`${wanted} is not a lab name: up to 8 of A-Z, 0-9, - and _, not only digits`);
  const { s, game } = pick(number);
  const zip = onDisk(s, game) ?? fail(`${game.title} isn't on disk: run fetch ${number} first`);
  if (!replace && fs.existsSync(path.join(layout(resolveHome()).mediaGames, `${name}.zip`))) {
    fail(`the lab already has a game named ${name}. Ask the user: another name, or --replace`);
  }
  const cli = path.join(repoRoot(), 'tools', 'rebeep.mjs');
  const run = spawnSync(process.execPath, [cli, 'media', 'add', 'game', zip, '--name', name], { stdio: 'inherit' });
  if (run.status !== 0) fail('media add failed');
  record(game.title);
  recordLabName(game.title, name);
  console.log('next: node tools/rebeep.mjs build run --deploy   (a "skipped" warning for the game: ask the user)');
}

function fetchGame(number) {
  const { s, torrent, game } = pick(number);
  let zip = onDisk(s, game);
  if (zip) console.log(`already on disk, nothing fetched: ${game.title}`);
  else zip = get(s, torrent, game);
  record(game.title);
  describe(game, zip);
}

try {
  const { values, positionals } = parseArgs({
    allowPositionals: true,
    options: { downloads: { type: 'string' }, replace: { type: 'boolean' } },
  });
  const [command, ...rest] = positionals;
  if (command === 'where') where();
  else if (command === 'setup') await setup(rest[0], values.downloads);
  else if (command === 'find') find(rest.join(' '));
  else if (command === 'fetch') fetchGame(rest[0]);
  else if (command === 'lab') toLab(rest[0], rest[1], values.replace);
  else fail(USAGE);
} catch (err) {
  console.error(err.message);
  process.exitCode = 1;
}
