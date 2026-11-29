// The exodos skill's script, on a made-up eXoDOS torrent and game zip, with a fake aria2c.
// No game files are involved and nothing is downloaded.
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { test } from 'node:test';
import { fileURLToPath } from 'node:url';
import { writeZip } from '../lib/zip.mjs';
import { makeTempDir, removeDir } from './helpers.mjs';

const repo = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..', '..');
const script = path.join(repo, '.claude', 'skills', 'exodos', 'scripts', 'exodos.mjs');

const date = new Date(2026, 0, 1);
const GAME = writeZip([
  { name: 'PRIX/GAME.EXE', bytes: Buffer.from('MZ made up'), date },
  { name: 'PRIX/START.BAT', bytes: Buffer.from('game\r\n'), date },
  { name: 'PRIX/Grand Race (1988).exo', bytes: Buffer.alloc(0), date },
]);

function bencode(value) {
  if (Number.isInteger(value)) return Buffer.from(`i${value}e`);
  if (typeof value === 'string') return Buffer.from(`${Buffer.byteLength(value)}:${value}`);
  const [open, parts] = Array.isArray(value)
    ? ['l', value.map(bencode)]
    : ['d', Object.keys(value).sort().flatMap((k) => [bencode(k), bencode(value[k])])];
  return Buffer.concat([Buffer.from(open), ...parts, Buffer.from('e')]);
}

const file = (name, length = 5) => ({ length, path: name.split('/') });
const TORRENT = bencode({
  info: {
    name: 'eXoDOS',
    files: [
      file('eXo/eXoDOS/Grand Race (1988).zip', GAME.length), // 1
      file('eXoDOS Manual.pdf'), // 2
      file('Content/GameData/eXoDOS/Grand Race (1988).zip'), // 3
      file('eXo/eXoDOS/Space Hop II (1990).zip'), // 4
      file('eXo/eXoDOS/Space Hop (1989).zip'), // 5
      file('eXo/eXoDOS/..\\Escape (1990).zip'), // 6
      file('eXo/util/util.zip'), // 7
    ],
  },
});

// Writes what the real aria2c would: the chosen file, into --dir under the --index-out name.
const FAKE_ARIA = `
import fs from 'node:fs';
import path from 'node:path';
const args = process.argv.slice(2);
fs.appendFileSync(process.env.FAKE_LOG, JSON.stringify(args) + '\\n');
const value = (flag) => args.find((a) => a.startsWith(flag + '=')).slice(flag.length + 1);
const out = value('--index-out');
const target = path.join(value('--dir'), out.slice(out.indexOf('=') + 1));
const bytes = fs.readFileSync(process.env.FAKE_GAME);
fs.writeFileSync(target, process.env.FAKE_FAIL ? bytes.subarray(0, 10) : bytes);
process.exit(process.env.FAKE_FAIL ? 7 : 0);
`;

/** A throwaway eXoDOS folder, notes file, lab home and downloader. */
function sandbox(fn) {
  const dir = makeTempDir();
  const box = {
    root: path.join(dir, 'eXo DOS'),
    notes: path.join(dir, 'local.md'),
    home: path.join(dir, 'home'),
    log: path.join(dir, 'aria.log'),
  };
  box.zip = path.join(box.root, 'downloads', 'Grand Race (1988).zip');
  try {
    fs.mkdirSync(box.root);
    fs.writeFileSync(path.join(box.root, 'eXoDOS.torrent'), TORRENT);
    fs.writeFileSync(path.join(dir, 'game.zip'), GAME);
    fs.writeFileSync(path.join(dir, 'aria2c.mjs'), FAKE_ARIA);
    box.run = (args, extra = {}) => {
      const r = spawnSync(process.execPath, [script, ...args], {
        encoding: 'utf8',
        timeout: 30000,
        env: {
          ...process.env,
          REBEEP_EXODOS_NOTES: box.notes,
          REBEEP_ARIA2C: path.join(dir, 'aria2c.mjs'),
          REBEEP_HOME: box.home,
          NO_COLOR: '1',
          FAKE_LOG: box.log,
          FAKE_GAME: path.join(dir, 'game.zip'),
          FAKE_FAIL: '',
          ...extra,
        },
      });
      if (r.error) throw r.error;
      return { code: r.status, out: r.stdout, err: r.stderr };
    };
    box.ok = (args, extra) => {
      const r = box.run(args, extra);
      assert.equal(r.code, 0, r.err);
      return r.out;
    };
    box.fetched = () => (fs.existsSync(box.log) ? fs.readFileSync(box.log, 'utf8').trim().split('\n') : []);
    box.rows = () => fs.readFileSync(box.notes, 'utf8').split('\n').filter((l) => l.includes('Grand Race'));
    fn(box);
  } finally {
    removeDir(dir);
  }
}

test('exodos: before a folder is chosen, it says to run setup', () => sandbox((box) => {
  assert.match(box.ok(['where']), /eXoDOS folder: not set/);
  const r = box.run(['find', 'race']);
  assert.equal(r.code, 1);
  assert.match(r.err, /run setup <folder>/);
}));

test('exodos setup: records the folders, and uses the torrent already there', () => sandbox((box) => {
  const out = box.ok(['setup', box.root]);
  assert.match(out, /3 games/);
  assert.doesNotMatch(out, /downloading/);
  assert.ok(fs.statSync(path.join(box.root, 'downloads')).isDirectory());
  const notes = fs.readFileSync(box.notes, 'utf8');
  assert.ok(notes.includes(`eXoDOS folder: ${box.root}\n`));
  assert.ok(notes.includes(`Downloads folder: ${path.join(box.root, 'downloads')}\n`));

  const other = path.join(box.root, 'my games');
  box.ok(['setup', box.root, '--downloads', other]);
  box.ok(['setup', box.root]); // the chosen downloads folder is kept
  assert.ok(fs.readFileSync(box.notes, 'utf8').includes(`Downloads folder: ${other}\n`));
}));

test('exodos setup: eXo\'s own torrent wins once its setup has run', () => sandbox((box) => {
  const own = path.join(box.root, 'eXo', 'util', 'aria', 'eXoDOS.torrent');
  fs.mkdirSync(path.dirname(own), { recursive: true });
  fs.writeFileSync(own, TORRENT);
  assert.ok(box.ok(['setup', box.root]).includes(`from ${own}`));
}));

test('exodos setup: nothing of eXoDOS goes inside the repo', () => sandbox((box) => {
  const inside = path.join(repo, 'build', 'exodos-must-not-exist');
  for (const args of [['setup', inside], ['setup', box.root, '--downloads', inside]]) {
    const r = box.run(args);
    assert.equal(r.code, 1);
    assert.match(r.err, /inside the ReBeep repo/);
  }
  assert.ok(!fs.existsSync(inside));
  assert.ok(!fs.existsSync(box.notes));
}));

test('exodos find: only the games, the exact title first', () => sandbox((box) => {
  box.ok(['setup', box.root]);
  const lines = box.ok(['find', 'space', 'hop']).trimEnd().split('\n');
  assert.match(lines[0], /^ {4}5 {2}Space Hop \(1989\) {2}\[1 KB\]$/);
  assert.match(lines[1], /^ {4}4 {2}Space Hop II \(1990\)/);
  const race = box.ok(['find', 'grand race']);
  assert.match(race, /^ {4}1 {2}Grand Race/);
  assert.doesNotMatch(race, /^ {4}3 /m); // the media zip under Content is not a game
  assert.match(box.ok(['find', 'escape']), /no title has all of/); // an unsafe name is left out
}));

test('exodos fetch: one file, noted once, with what is inside', () => sandbox((box) => {
  box.ok(['setup', box.root]);
  const out = box.ok(['fetch', '1']);
  assert.deepEqual(fs.readFileSync(box.zip), GAME);
  assert.deepEqual(fs.readdirSync(path.dirname(box.zip)), ['Grand Race (1988).zip']);
  const args = JSON.parse(box.fetched()[0]);
  assert.ok(args.includes('--select-file=1'));
  assert.ok(args.includes('--seed-time=0'));
  assert.equal(args.at(-1), path.join(box.root, 'eXoDOS.torrent'));
  assert.match(out, /inside: 3 files/);
  assert.match(out, /programs at the top: GAME\.EXE, START\.BAT/);
  assert.match(out, /leaves out 1 without 8\.3 names: Grand Race \(1988\)\.exo/);
  assert.match(out, /exodos\.mjs lab 1 PRIX/);

  assert.match(box.ok(['fetch', '1']), /already on disk, nothing fetched/);
  assert.equal(box.fetched().length, 1);
  assert.equal(box.rows().length, 1);
  assert.match(box.ok(['find', 'grand race']), /on disk\]/);
}));

test('exodos fetch: a download that stops keeps what arrived and notes nothing', () => sandbox((box) => {
  box.ok(['setup', box.root]);
  const r = box.run(['fetch', '1'], { FAKE_FAIL: '1' });
  assert.equal(r.code, 1);
  assert.match(r.err, /aria2c exit 7/);
  assert.ok(!fs.existsSync(box.zip));
  assert.ok(fs.existsSync(path.join(box.root, 'downloads', '.partial-1', 'Grand Race (1988).zip')));
  assert.equal(box.rows().length, 0);
  box.ok(['fetch', '1']);
  assert.ok(!fs.existsSync(path.join(box.root, 'downloads', '.partial-1')));
}));

test('exodos fetch: refuses what is not a game, and never overwrites a zip', () => sandbox((box) => {
  box.ok(['setup', box.root]);
  assert.match(box.run(['fetch', '2']).err, /not a game's number/);
  assert.match(box.run(['fetch', 'race']).err, /give the number/);
  fs.writeFileSync(box.zip, 'someone else');
  assert.match(box.run(['fetch', '1']).err, /not the size eXo lists/);
  assert.equal(fs.readFileSync(box.zip, 'utf8'), 'someone else');
  assert.equal(box.fetched().length, 0);
}));

test('exodos fetch: a zip eXo\'s installer fetched is used where it is', () => sandbox((box) => {
  const theirs = path.join(box.root, 'eXo', 'eXoDOS', 'Grand Race (1988).zip');
  fs.mkdirSync(path.dirname(theirs), { recursive: true });
  fs.writeFileSync(theirs, GAME);
  box.ok(['setup', box.root]);
  assert.ok(box.ok(['fetch', '1']).includes(`zip: ${theirs}`));
  assert.equal(box.fetched().length, 0);
}));

test('exodos lab: imports through the CLI, and replaces only when told', () => sandbox((box) => {
  box.ok(['setup', box.root]);
  assert.match(box.run(['lab', '1', 'PRIX']).err, /run fetch 1 first/);
  box.ok(['fetch', '1']);
  assert.match(box.run(['lab', '1', '1988']).err, /not a lab name/);
  box.ok(['lab', '1', 'prix']);
  assert.deepEqual(fs.readFileSync(path.join(box.home, 'media', 'games', 'PRIX.zip')), GAME);
  assert.match(box.rows()[0], /\| Grand Race \(1988\) \| PRIX \|/);
  assert.match(box.run(['lab', '1', 'PRIX']).err, /already has a game named PRIX/);
  box.ok(['lab', '1', 'PRIX', '--replace']);
}));
