// eXoDOS, one game at a time: eXo's torrent file is the list of games, and aria2c fetches the one
// chosen zip. Nothing here unpacks or runs what it fetches. The user's folders and fetched games
// are kept in the exodos skill's notes file, which git ignores.
import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { CliError, UsageError } from './cli.mjs';
import { download } from './download.mjs';
import { to83 } from './fat.mjs';
import { formatBytes, writeAtomic } from './fsx.mjs';
import { findOnPath } from './manifest.mjs';
import { resolveBinary } from './nasm.mjs';
import { checkEntryName, readZipFile, stripCommonRoot } from './zip.mjs';

// eXo's full torrent file lists every game. eXo re-issues it with each release: re-pin it then.
const TORRENT = {
  url: 'https://www.retro-exo.com/eXoDOS.torrent',
  sha256: '98113c3f55a44e04dea1b60dfba8fc62e4e426c6b0f98bbd160a4356afda4e63',
  size: 2750031,
};
/** Zips above this are not opened: far too big for a lab D: anyway. */
const LOOK_INSIDE = 1024 ** 3;
export const SETUP_DOC = '.claude/skills/exodos/references/setup.md';

const sizeOf = (file) => fs.statSync(file, { throwIfNoEntry: false })?.size ?? null;

// ---- the notes file -------------------------------------------------------------------------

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

export function notesFile({ env, repo }) {
  return env.REBEEP_EXODOS_NOTES ? path.resolve(env.REBEEP_EXODOS_NOTES) : repo.exodosNotes;
}

const readNotes = (file) => (sizeOf(file) === null ? '' : fs.readFileSync(file, 'utf8'));

function writeNotes(file, text) {
  fs.mkdirSync(path.dirname(file), { recursive: true });
  writeAtomic(file, (tmp) => fs.writeFileSync(tmp, text));
}

const field = (text, label) => new RegExp(`^${label}:[ \\t]*(.*\\S)`, 'm').exec(text)?.[1] ?? null;

function setField(text, label, value) {
  const line = `${label}: ${value}`;
  const old = new RegExp(`^${label}:.*$`, 'm');
  if (old.test(text)) return text.replace(old, () => line);
  if (!text.includes(TABLE)) return `${text.trimEnd()}\n\n${line}\n`;
  return text.replace(TABLE, () => `${line}\n\n${TABLE}`);
}

/** The user's folders as recorded: `{ root, downloads }`, both null before `setup`. */
export function settings(file) {
  const text = readNotes(file);
  const root = field(text, 'eXoDOS folder');
  return { root, downloads: field(text, 'Downloads folder') ?? (root && path.join(root, 'downloads')) };
}

export function setFolders(file, root, downloads) {
  const text = readNotes(file) || BLANK;
  writeNotes(file, setField(setField(text, 'eXoDOS folder', root), 'Downloads folder', downloads));
}

/** Adds a row for a title the table doesn't have. */
export function record(file, title) {
  const lines = readNotes(file).split(/\r?\n/);
  if (lines.some((l) => l.split('|')[2]?.trim() === title)) return;
  const row = `| ${new Date().toLocaleDateString('en-CA')} | ${title} | | |`;
  let at = lines.indexOf(HEADER);
  if (at < 0) {
    lines.push('', TABLE, '', HEADER, '|---|---|---|---|', row, '');
  } else {
    while (lines[at]?.startsWith('|')) at++;
    lines.splice(at, 0, row);
  }
  writeNotes(file, lines.join('\n'));
}

/** Writes the lab name in a title's row. */
export function recordLabName(file, title, name) {
  const lines = readNotes(file)
    .split(/\r?\n/)
    .map((line) => {
      const cells = line.split('|');
      if (cells[2]?.trim() !== title) return line;
      cells[3] = ` ${name} `;
      return cells.join('|');
    });
  writeNotes(file, lines.join('\n'));
}

/** The recorded folders, for a command that needs them. */
function ready(file) {
  const s = settings(file);
  if (!s.root) {
    throw new CliError('no eXoDOS folder yet', {
      hint: `Ask the user for one, then run \`rebeep exodos setup <folder>\` (${SETUP_DOC}).`,
    });
  }
  if (!fs.existsSync(s.root)) {
    throw new CliError(`the eXoDOS folder ${s.root} is gone`, {
      hint: 'Ask the user, then run `rebeep exodos setup <folder>` again.',
    });
  }
  return s;
}

// ---- eXo's list of games ----------------------------------------------------------------------

/** eXo's own copy once its setup has run, else the one `setup` downloaded. */
export function torrentFile(root) {
  const places = [path.join(root, 'eXo', 'util', 'aria', 'eXoDOS.torrent'), path.join(root, 'eXoDOS.torrent')];
  return places.find((file) => fs.existsSync(file)) ?? null;
}

/** Downloads eXo's torrent file into the eXoDOS folder, checked against the pin. */
export async function fetchTorrent(root, log) {
  const dest = path.join(root, 'eXoDOS.torrent');
  log.step(`downloading eXo's list of games (${formatBytes(TORRENT.size)}) from ${TORRENT.url}`);
  try {
    await download(TORRENT.url, dest, { sha256: TORRENT.sha256 });
  } catch (err) {
    if (!/SHA-256 mismatch/.test(err.message)) throw err;
    throw new CliError(err.message, {
      hint: "eXo's file is not the pinned one. Do not use it: check eXo's page for a new release, then re-pin TORRENT in tools/lib/exodos.mjs.",
    });
  }
  return dest;
}

/** The files a multi-file torrent lists, in order, as `{ path: [segments], length }`. */
function torrentFiles(buf) {
  let i = 0;
  const bad = () => {
    throw new CliError('not a torrent file rebeep can read');
  };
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
export function games(torrent) {
  return torrentFiles(fs.readFileSync(torrent)).flatMap((file, i) => {
    const [top, folder, name, ...deeper] = file.path;
    if (top !== 'eXo' || folder !== 'eXoDOS' || deeper.length || !/\.zip$/i.test(name ?? '') || !plainName(name)) return [];
    return [{ number: i + 1, name, title: name.slice(0, -4), size: file.length }];
  });
}

function needTorrent(root) {
  const torrent = torrentFile(root);
  if (!torrent) {
    throw new CliError(`no list of games in ${root}`, { hint: `Run \`rebeep exodos setup ${root}\`.` });
  }
  return torrent;
}

/** The words of a title or a search: lower case, apostrophes dropped. */
export const words = (text) => text.toLowerCase().replace(/['’]/g, '').split(/[^a-z0-9]+/).filter(Boolean);

/** The games whose title has every wanted word, the best matches first. */
export function search(file, wanted) {
  const s = ready(file);
  // 0: the title itself. 1: every word whole. 2: every word at least starts one.
  const rank = (game) => {
    const title = words(game.title);
    if (words(game.title.replace(/\([^)]*\)/g, '')).join(' ') === wanted.join(' ')) return 0;
    if (wanted.every((w) => title.includes(w))) return 1;
    return wanted.every((w) => title.some((t) => t.startsWith(w))) ? 2 : null;
  };
  return games(needTorrent(s.root))
    .map((game) => ({ ...game, rank: rank(game) }))
    .filter((game) => game.rank !== null)
    .sort((a, b) => a.rank - b.rank || a.title.localeCompare(b.title))
    .map((game) => ({ number: game.number, title: game.title, size: game.size, onDisk: onDisk(s, game) !== null }));
}

/** The folders, the torrent and the game that `list` printed as `number`. */
export function pick(file, number) {
  if (!/^\d+$/.test(number)) throw new UsageError('give the number that `rebeep exodos list` printed');
  const s = ready(file);
  const torrent = needTorrent(s.root);
  const game = games(torrent).find((g) => g.number === Number(number));
  if (!game) {
    throw new CliError(`${number} is not a game's number`, { hint: 'Find it with `rebeep exodos list <title>`.' });
  }
  return { folders: s, torrent, game };
}

/** The game's zip, complete, in the downloads folder or where eXo's installer puts it. */
export function onDisk({ root, downloads }, game) {
  const places = [path.join(downloads, game.name), path.join(root, 'eXo', 'eXoDOS', game.name)];
  return places.find((file) => sizeOf(file) === game.size) ?? null;
}

// ---- the download -----------------------------------------------------------------------------

/**
 * How to run aria2c, as `{ bin, prefix }`: `REBEEP_ARIA2C`, else the one on PATH, else on Windows
 * winget's or eXo's own copy. Null when there is none.
 */
export async function findAria(ctx, root) {
  const { env } = ctx;
  if (env.REBEEP_ARIA2C || env.REBEEP_ARIA2C_PREFIX_ARGS) return resolveBinary(ctx, 'aria2c', 'REBEEP_ARIA2C');
  let bin = findOnPath('aria2c', env);
  if (!bin && process.platform === 'win32') {
    const places = [
      env.LOCALAPPDATA && path.join(env.LOCALAPPDATA, 'Microsoft', 'WinGet', 'Links', 'aria2c.exe'),
      root && path.join(root, 'eXo', 'util', 'aria', 'aria2c.exe'),
    ];
    bin = places.find((file) => file && fs.existsSync(file)) ?? null;
  }
  return bin ? { bin, prefix: [] } : null;
}

/**
 * Downloads one file of the torrent and returns its path. A download that stops keeps what
 * arrived, to go on from. With `json`, aria2c's own output goes to stderr.
 */
export function fetchZip(aria, { downloads }, torrent, game, { json, onStart }) {
  const dest = path.join(downloads, game.name);
  if (fs.existsSync(dest)) {
    throw new CliError(`${dest} is not the size eXo lists (${game.size} bytes)`, {
      hint: 'Ask the user to move it away, then fetch again.',
    });
  }
  if (!aria) {
    throw new CliError('aria2c not found', {
      hint: `Install aria2 with the user (${SETUP_DOC}), or set REBEEP_ARIA2C.`,
    });
  }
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
  onStart?.();
  const run = spawnSync(aria.bin, [...aria.prefix, ...args], { stdio: ['inherit', json ? 2 : 'inherit', 'inherit'] });
  if (run.error) throw new CliError(`could not run ${aria.bin}: ${run.error.message}`);
  const got = path.join(partial, game.name);
  if (run.status !== 0 || sizeOf(got) !== game.size) {
    throw new CliError(`the download didn't finish (aria2c exit ${run.status})`, {
      hint: `What arrived is kept in ${partial}: fetch the same number again to go on.`,
    });
  }
  fs.renameSync(got, dest);
  fs.rmSync(partial, { recursive: true, force: true });
  return dest;
}

// ---- what is in a game ------------------------------------------------------------------------

const is83 = (name) =>
  name.split('/').every((segment) => {
    try {
      to83(segment);
      return true;
    } catch {
      return false;
    }
  });

/** A lab name made from a title or folder: up to 8 of A-Z, 0-9, - and _, not only digits. */
function labName(text) {
  const name = text.toUpperCase().replace(/[^A-Z0-9_-]/g, '').slice(0, 8);
  return /^\d*$/.test(name) ? `G${name}`.slice(0, 8) : name;
}

/**
 * What the next steps need to know about a game's zip, read without unpacking it. `problem` says
 * why it wasn't read.
 */
export function describeZip(zip, game) {
  if (game.size > LOOK_INSIDE) {
    return { problem: `not looked into: ${formatBytes(game.size)} is far more than a lab D: holds. Tell the user` };
  }
  let all;
  try {
    all = readZipFile(zip).entries;
  } catch (err) {
    return { problem: `the lab can't read this zip: ${err.message}` };
  }
  const entries = stripCommonRoot(all);
  const files = entries.filter((e) => !e.isDir);
  const names = files.map((e) => e.name);
  const wrapper = entries === all ? null : all[0].name.split('/')[0];
  return {
    files: files.length,
    unpacked: files.reduce((n, e) => n + e.size, 0),
    programs: names.filter((n) => !n.includes('/') && /\.(exe|com|bat)$/i.test(n)),
    leftOut: names.filter((n) => !is83(n)),
    labName: labName(wrapper ?? game.title),
  };
}
