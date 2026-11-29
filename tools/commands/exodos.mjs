import fs from 'node:fs';
import path from 'node:path';
import { CliError, UsageError } from '../lib/cli.mjs';
import {
  SETUP_DOC,
  describeZip,
  fetchTorrent,
  fetchZip,
  findAria,
  games,
  notesFile,
  onDisk,
  pick,
  record,
  recordLabName,
  search,
  setFolders,
  settings,
  torrentFile,
  words,
} from '../lib/exodos.mjs';
import { formatBytes } from '../lib/fsx.mjs';
import media, { gameName } from './media.mjs';

const SHOWN = 25;
const NUMBER = { name: 'number', required: true, description: 'The number `rebeep exodos list` printed' };

const addMedia = media.verbs.find((v) => v.name === 'add');

function inside(parent, folder) {
  const rel = path.relative(parent, folder);
  return rel !== '..' && !rel.startsWith(`..${path.sep}`) && !path.isAbsolute(rel);
}

async function status(ctx) {
  const file = notesFile(ctx);
  const { root, downloads } = settings(file);
  const found = Boolean(root) && fs.existsSync(root);
  const torrent = found ? torrentFile(root) : null;
  const aria = await findAria(ctx, root);
  return {
    notes: { file, made: fs.existsSync(file) },
    folder: root ? { path: root, found } : null,
    downloads,
    list: torrent ? { games: games(torrent).length, torrent } : null,
    downloader: aria?.bin ?? null,
  };
}

function renderStatus(data, log) {
  log.info(`notes: ${data.notes.file}${data.notes.made ? '' : ' (not made yet)'}`);
  if (!data.folder) {
    log.info(`eXoDOS folder: not set. Ask the user for one, then run \`rebeep exodos setup <folder>\` (${SETUP_DOC})`);
  } else {
    log.info(`eXoDOS folder: ${data.folder.path}${data.folder.found ? '' : ' (missing)'}`);
    log.info(`downloads folder: ${data.downloads}`);
    const list = data.list ? `${data.list.games} games, from ${data.list.torrent}` : 'missing: run `rebeep exodos setup`';
    log.info(`list of games: ${list}`);
  }
  log.info(`downloader: ${data.downloader ?? `aria2c not found (${SETUP_DOC})`}`);
}

async function setup(ctx) {
  const file = notesFile(ctx);
  const old = settings(file);
  const root = path.resolve(ctx.args.folder);
  const kept = old.root === root ? old.downloads : null;
  const downloads = ctx.opts.downloads ? path.resolve(ctx.opts.downloads) : (kept ?? path.join(root, 'downloads'));
  for (const dir of [root, downloads]) {
    if (inside(ctx.repo.root, dir)) {
      throw new CliError(`${dir} is inside the ReBeep repo, where nothing of eXoDOS goes`, {
        hint: 'Ask the user for another folder.',
      });
    }
  }
  fs.mkdirSync(downloads, { recursive: true });
  fs.mkdirSync(root, { recursive: true });

  const torrent = torrentFile(root) ?? (await fetchTorrent(root, ctx.log));
  if (!games(torrent).length) throw new CliError(`${torrent} lists no eXoDOS games`);
  setFolders(file, root, downloads);
  return status(ctx);
}

async function list(ctx) {
  const wanted = words(ctx.args.title);
  if (!wanted.length) throw new UsageError('give some words of the title');
  const hits = search(notesFile(ctx), wanted);
  return { words: wanted, games: hits.slice(0, SHOWN), more: Math.max(0, hits.length - SHOWN) };
}

function renderList(data, log) {
  if (!data.games.length) return log.info(`no title has all of: ${data.words.join(' ')}. Try fewer words.`);
  for (const game of data.games) {
    const have = game.onDisk ? ', on disk' : '';
    log.info(`${String(game.number).padStart(5)}  ${game.title}  [${formatBytes(game.size)}${have}]`);
  }
  if (data.more) log.info(`... and ${data.more} more: add words`);
}

async function fetchGame(ctx) {
  const file = notesFile(ctx);
  const { folders, torrent, game } = pick(file, ctx.args.number);
  let zip = onDisk(folders, game);
  const fetched = zip === null;
  if (fetched) {
    const aria = await findAria(ctx, folders.root);
    zip = fetchZip(aria, folders, torrent, game, {
      json: ctx.json,
      onStart: () => ctx.log.step(`fetching ${game.title} (${formatBytes(game.size)})`),
    });
  }
  record(file, game.title);
  return { number: game.number, title: game.title, size: game.size, fetched, zip, ...describeZip(zip, game) };
}

function renderFetch(data, log) {
  if (!data.fetched) log.info(`already on disk, nothing fetched: ${data.title}`);
  log.info(`zip: ${data.zip}`);
  if (data.problem) return log.info(data.problem);
  log.info(`inside: ${data.files} files, ${formatBytes(data.unpacked)} unpacked`);
  log.info(`programs at the top: ${data.programs.length ? data.programs.join(', ') : 'none: look in its folders'}`);
  if (data.leftOut.length) {
    log.info(`deploy leaves out ${data.leftOut.length} without 8.3 names: ${data.leftOut.slice(0, 3).join(', ')}`);
  }
  log.info(`next: rebeep exodos add ${data.number} ${data.labName}`);
}

async function add(ctx) {
  const name = gameName(ctx.args.name);
  if (/^\d+$/.test(name)) {
    throw new CliError(`'${ctx.args.name}' is not a lab name`, {
      hint: 'Up to 8 of A-Z, 0-9, - and _, not only digits.',
    });
  }
  const file = notesFile(ctx);
  const { folders, game } = pick(file, ctx.args.number);
  const zip = onDisk(folders, game);
  if (!zip) {
    throw new CliError(`${game.title} isn't on disk`, { hint: `Run \`rebeep exodos fetch ${game.number}\` first.` });
  }
  const replaces = fs.existsSync(path.join(ctx.paths.mediaGames, `${name}.zip`));
  const result = { name, title: game.title, zip, replaces };
  if (ctx.preview) {
    ctx.log.info(
      replaces ? `would replace the lab's game ${name} with ${game.title}` : `would add ${game.title} to the lab as ${name}`,
    );
    return { ...result, preview: true, added: false };
  }
  if (replaces) {
    ctx.log.info(`the lab already has a game named ${name}`);
    if (!(await ctx.confirm(`Replace ${name} with ${game.title}?`))) return { ...result, added: false, cancelled: true };
  }
  await addMedia.run({ ...ctx, args: { kind: 'game', path: zip }, opts: { name } });
  record(file, game.title);
  recordLabName(file, game.title, name);
  return { ...result, added: true };
}

function renderAdd(data, log) {
  if (data.added) log.info('next: rebeep build run --deploy   (a "skipped" warning for the game: ask the user)');
  else if (data.cancelled) log.info('nothing changed');
}

export default {
  name: 'exodos',
  summary: 'Fetch one game at a time from eXoDOS',
  verbs: [
    {
      name: 'status',
      summary: 'Show the eXoDOS folders, the list of games and the downloader',
      args: [],
      options: [],
      destructive: false,
      examples: ['rebeep exodos status'],
      run: status,
      render: renderStatus,
    },
    {
      name: 'setup',
      summary: "Record your eXoDOS folders, and get eXo's list of games",
      description: "Downloads eXo's torrent file (the list of games) when the folder has none. Neither folder may be inside the repo.",
      args: [{ name: 'folder', required: true, description: 'Where eXoDOS lives, as the user chose' }],
      options: [
        { name: 'downloads', type: 'string', valueName: 'folder', description: 'Where games download (default: <folder>/downloads)' },
      ],
      destructive: false,
      examples: ['rebeep exodos setup ./eXoDOS', 'rebeep exodos setup ./eXoDOS --downloads ./dos-games'],
      run: setup,
      render: renderStatus,
    },
    {
      name: 'list',
      summary: 'Find games whose title has these words',
      description: 'Shows each match with its number, size and whether it is on disk. Quote more than one word.',
      args: [{ name: 'title', required: true, description: 'Words of the title' }],
      options: [],
      destructive: false,
      examples: ['rebeep exodos list "grand prix"'],
      run: list,
      render: renderList,
    },
    {
      name: 'fetch',
      summary: "Fetch one game's zip, unless on disk, and say what is inside",
      description:
        "The games are copyrighted: downloading one is the user's call, and a torrent also uploads while it runs. Nothing is unpacked or run.",
      args: [NUMBER],
      options: [],
      destructive: false,
      examples: ['rebeep exodos fetch 1234'],
      run: fetchGame,
      render: renderFetch,
    },
    {
      name: 'add',
      summary: 'Add a fetched game to the lab',
      description: 'Imports the zip as `rebeep media add game` does. Replacing a game in the lab takes a confirm or --yes.',
      args: [NUMBER, { name: 'name', required: true, description: 'Lab name, up to 8 characters, not only digits' }],
      options: [],
      destructive: true,
      examples: ['rebeep exodos add 1234 GPC', 'rebeep exodos add 1234 GPC --preview'],
      run: add,
      render: renderAdd,
    },
  ],
};
