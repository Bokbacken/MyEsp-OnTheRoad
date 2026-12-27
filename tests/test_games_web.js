'use strict';
// Host test of the pure logic in main/web/games.html (ini model, key validation, screen geometry).
const fs = require('fs');
const path = require('path');
const assert = require('assert');

const html = fs.readFileSync(path.join(__dirname, '..', 'main', 'web', 'games.html'), 'utf8');
const script = /<script>\r?\n([\s\S]*)<\/script>\s*<\/body>/.exec(html)[1];
const a = script.indexOf('/* ---------- ini model');
const b = script.indexOf('/* ---------- tree');
const c = script.indexOf('/* ---------- button editor');
const d = script.indexOf('let drag = null');
assert(a > 0 && b > a && c > b && d > c, 'games.html section markers moved');

const s0 = script.indexOf("const $ = ");
const body = script.slice(s0, b) + script.slice(c, d);
const api = new Function(body + '; return {parseIni, serializeIni, geom, validKeys, setCur: x => { cur = x; }};')();
const ini = '; comment\ntitle=Tim\nfoo=1\nbutton=A|ctrl|0,5|67,5|17,4|14,1|green\nclock=2,7\nbutton=B|c+0+f10|1|2|3|4\n';
const m = api.parseIni(ini);
assert.strictEqual(m.buttons.length, 2);
assert.strictEqual(m.buttons[0].x, 0.5);
assert.strictEqual(m.vals.clock, '2,7');
assert.deepStrictEqual(m.unknown, ['foo']);

m.vals.title = 'X';
m.vals.aspect = '4:3';
m.buttons[1].x = 10;
const out = api.serializeIni(m, 'game');
assert.strictEqual(out,
  '; comment\ntitle=X\nfoo=1\nbutton=A|ctrl|0.5|67.5|17.4|14.1|green\nbutton=B|c+0+f10|10|2|3|4\nclock=2,7\naspect=4:3\n');

// Clearing a value removes the line; unknown lines and comments survive.
m.vals.clock = '';
assert(!/clock=/.test(api.serializeIni(m, 'game')));
assert(/foo=1/.test(api.serializeIni(m, 'game')));

assert(api.validKeys('c+0+f10'));
assert(api.validKeys('@back'));
assert(!api.validKeys('a+b+c+d'));
assert(!api.validKeys('nokey'));

api.setCur({model: {vals: {aspect: '4:3', margin: '18.4|0|18.4|20.8'}}});
const g = api.geom();
assert(Math.abs(g.w / g.h - 4 / 3) < 1e-9);
assert(g.x >= g.free.x - 1e-9 && g.x + g.w <= g.free.x + g.free.w + 1e-9);
assert(g.y >= g.free.y - 1e-9 && g.y + g.h <= g.free.y + g.free.h + 1e-9);
// The picture uses the full free width or the full free height.
assert(Math.abs(g.h - g.free.h) < 1e-9 || Math.abs(g.w - g.free.w) < 1e-9);

api.setCur({model: {vals: {aspect: '16:10'}}});
const w = api.geom();
assert(Math.abs(w.h - 480) < 1e-9 && Math.abs(w.w - 768) < 1e-9);

console.log('games web: ok');
