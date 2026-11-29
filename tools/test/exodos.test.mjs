// `rebeep exodos`, on a made-up eXoDOS torrent and game zip, with a fake aria2c.
// No game files are involved and nothing is downloaded.
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { test } from 'node:test';
import { repoRoot } from '../lib/paths.mjs';
import { writeZip } from '../lib/zip.mjs';
import { makeTempDir, removeDir, runRebeep } from './helpers.mjs';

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
console.log('fake aria2c progress');
const value = (flag) => args.find((a) => a.startsWith(flag + '=')).slice(flag.length + 1);
const out = value('--index-out');
const target = path.join(value('--dir'), out.slice(out.indexOf('=') + 1));
const bytes = fs.readFileSync(process.env.FAKE_GAME);
fs.writeFileSync(target, process.env.FAKE_FAIL ? bytes.subarray(0, 10) : bytes);
process.exitCode = process.env.FAKE_FAIL ? 7 : 0;
`;

/** A throwaway eXoDOS folder, notes file, lab home and downloader. */
function sandbox(fn) {
  const dir = makeTempDir();
  const box = {
    root: path.join(dir, 'eXo DOS'),
    notes: path.join(dir, 'local.md'),
    home: path.join(dir, 'home'),
    other: path.join(dir, 'other home'),
    log: path.join(dir, 'aria.log'),
  };
  box.zip = path.join(box.root, 'downloads', 'Grand Race (1988).zip');
  box.lab = path.join(box.home, 'media', 'games', 'PRIX.zip');
  try {
    fs.mkdirSync(box.root);
    fs.writeFileSync(path.join(box.root, 'eXoDOS.torrent'), TORRENT);
    fs.writeFileSync(path.join(dir, 'game.zip'), GAME);
    fs.writeFileSync(path.join(dir, 'aria2c.mjs'), FAKE_ARIA);
    box.run = (args, extra = {}) =>
      runRebeep(['exodos', ...args], {
        env: {
          REBEEP_HOME: box.home,
          REBEEP_EXODOS_NOTES: box.notes,
          REBEEP_ARIA2C: process.execPath,
          REBEEP_ARIA2C_PREFIX_ARGS: JSON.stringify([path.join(dir, 'aria2c.mjs')]),
          FAKE_LOG: box.log,
          FAKE_GAME: path.join(dir, 'game.zip'),
          FAKE_FAIL: '',
          ...extra,
        },
      });
    box.ok = (args, extra) => {
      const r = box.run(args, extra);
      assert.equal(r.code, 0, r.stderr);
      return r.stdout;
    };
    box.fail = (args, code, message, extra) => {
      const r = box.run(args, extra);
      assert.equal(r.code, code, r.stderr);
      assert.match(r.stderr, message);
    };
    box.fetched = () => (fs.existsSync(box.log) ? fs.readFileSync(box.log, 'utf8').trim().split('\n') : []);
    box.rows = () => fs.readFileSync(box.notes, 'utf8').split('\n').filter((l) => l.includes('Grand Race'));
    fn(box);
  } finally {
    removeDir(dir);
  }
}

test('exodos: before a folder is chosen, it says to run setup', () => sandbox((box) => {
  assert.match(box.ok(['status']), /eXoDOS folder: not set/);
  box.fail(['list', 'race'], 1, /rebeep exodos setup <folder>/);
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
  const inside = path.join(repoRoot(), 'build', 'exodos-must-not-exist');
  for (const args of [['setup', inside], ['setup', box.root, '--downloads', inside]]) {
    box.fail(args, 1, /inside the ReBeep repo/);
  }
  assert.ok(!fs.existsSync(inside));
  assert.ok(!fs.existsSync(box.notes));
}));

test('exodos list: only the games, the exact title first', () => sandbox((box) => {
  box.ok(['setup', box.root]);
  const lines = box.ok(['list', 'space hop']).trimEnd().split('\n');
  assert.match(lines[0], /^ {4}5 {2}Space Hop \(1989\) {2}\[5 B\]$/);
  assert.match(lines[1], /^ {4}4 {2}Space Hop II \(1990\)/);
  const race = box.ok(['list', 'grand race']);
  assert.match(race, /^ {4}1 {2}Grand Race/);
  assert.doesNotMatch(race, /^ {4}3 /m); // the media zip under Content is not a game
  assert.match(box.ok(['list', 'escape']), /no title has all of/); // an unsafe name is left out
  box.fail(['list', 'space', 'hop'], 2, /unexpected argument 'hop'/);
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
  assert.match(out, /next: rebeep exodos add 1 PRIX/);

  assert.match(box.ok(['fetch', '1']), /already on disk, nothing fetched/);
  assert.equal(box.fetched().length, 1);
  assert.equal(box.rows().length, 1);
  assert.match(box.ok(['list', 'grand race']), /on disk\]/);
}));

test('exodos fetch: --json prints one envelope, and aria2c talks on stderr', () => sandbox((box) => {
  box.ok(['setup', box.root]);
  const r = box.run(['fetch', '1', '--json']);
  assert.equal(r.code, 0, r.stderr);
  assert.equal(r.stdout.trimEnd().split('\n').length, 1);
  const envelope = JSON.parse(r.stdout);
  assert.equal(envelope.ok, true);
  assert.equal(envelope.data.fetched, true);
  assert.equal(envelope.data.zip, box.zip);
  assert.equal(envelope.data.labName, 'PRIX');
  assert.match(r.stderr, /fake aria2c progress/);
}));

test('exodos fetch: a download that stops keeps what arrived and notes nothing', () => sandbox((box) => {
  box.ok(['setup', box.root]);
  box.fail(['fetch', '1'], 1, /aria2c exit 7/, { FAKE_FAIL: '1' });
  assert.ok(!fs.existsSync(box.zip));
  assert.ok(fs.existsSync(path.join(box.root, 'downloads', '.partial-1', 'Grand Race (1988).zip')));
  assert.equal(box.rows().length, 0);
  box.ok(['fetch', '1']);
  assert.ok(!fs.existsSync(path.join(box.root, 'downloads', '.partial-1')));
}));

test('exodos fetch: refuses what is not a game, and never overwrites a zip', () => sandbox((box) => {
  box.ok(['setup', box.root]);
  box.fail(['fetch', '2'], 1, /not a game's number/);
  box.fail(['fetch', 'race'], 2, /give the number/);
  fs.writeFileSync(box.zip, 'someone else');
  box.fail(['fetch', '1'], 1, /not the size eXo lists/);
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

test('exodos add: imports a fetched game, and replaces only when told', () => sandbox((box) => {
  box.ok(['setup', box.root]);
  box.fail(['add', '1', 'PRIX'], 1, /rebeep exodos fetch 1/);
  box.ok(['fetch', '1']);
  box.fail(['add', '1', '1988'], 1, /not a lab name/);
  box.fail(['add', '1', 'CON'], 1, /invalid game name/);
  box.ok(['add', '1', 'prix']);
  assert.deepEqual(fs.readFileSync(box.lab), GAME);
  assert.match(box.rows()[0], /\| Grand Race \(1988\) \| PRIX \|/);

  fs.writeFileSync(box.lab, 'the game there before');
  box.fail(['add', '1', 'PRIX'], 2, /needs --yes/);
  assert.equal(fs.readFileSync(box.lab, 'utf8'), 'the game there before');
  box.ok(['add', '1', 'PRIX', '--home', box.other]); // another lab has no PRIX: nothing to ask
  box.ok(['add', '1', 'PRIX', '--yes']);
  assert.deepEqual(fs.readFileSync(box.lab), GAME);
}));

test('exodos add: --preview changes nothing', () => sandbox((box) => {
  box.ok(['setup', box.root]);
  box.ok(['fetch', '1']);
  const notes = fs.readFileSync(box.notes, 'utf8');
  assert.match(box.ok(['add', '1', 'PRIX', '--preview']), /would add Grand Race \(1988\) to the lab as PRIX/);
  assert.ok(!fs.existsSync(box.lab));

  fs.mkdirSync(path.dirname(box.lab), { recursive: true });
  fs.writeFileSync(box.lab, 'the game there before');
  assert.match(box.ok(['add', '1', 'PRIX', '--preview']), /would replace the lab's game PRIX/);
  assert.equal(fs.readFileSync(box.lab, 'utf8'), 'the game there before');
  assert.equal(fs.readFileSync(box.notes, 'utf8'), notes);
}));

test('exodos: help shows how to search and how to replace', () => {
  assert.match(runRebeep(['exodos', 'list', '--help']).stdout, /Quote more than one word/);
  const add = runRebeep(['exodos', 'add', '--help']).stdout;
  for (const text of ['<number> <name>', '--preview', '--yes']) assert.ok(add.includes(text), text);
});
