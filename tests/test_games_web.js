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
const api = new Function(body + '; return {parseAspect, areaToMargin, marginToArea, defaultImage, builtinTemplates, applyTemplate, parseIni, serializeIni, geom, validKeys, validScumm, scummDefault, setCur: x => { cur = x; }};')();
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
// '>' macros: same accept/reject cases as tests/test_game_ini.cpp.
for (const ok of ['>x{*3}', '>x{d200}x', '>!', '>[shift]{+}1', '>[shift]1', '>[tab]{&}[f12]{&}[del]', '>{h20}{g10}a', '>\\{', '>a{*2}{d50}b'])
  assert(api.validKeys(ok), ok);
for (const ok of ['>', '<', '!', ',', '+', 'ctrl+<'])
  assert(api.validKeys(ok), ok);
for (const bad of ['<<', '!+!+!', '>[nokey]', '>a{&}', '>{&}a', '>a{+', '>[shift]{+}{*2}', '>x{*0}', '>x{*99}', '>a]', '>{d5}', '>x{dx}'])
  assert(!api.validKeys(bad), bad);

api.setCur({model: {vals: {aspect: '4:3', margin: '18.4|0|18.4|20.8'}}});
const g = api.geom();
assert(Math.abs(g.w / g.h - 4 / 3) < 1e-9);
assert(g.x >= g.free.x - 1e-9 && g.x + g.w <= g.free.x + g.free.w + 1e-9);
assert(g.y >= g.free.y - 1e-9 && g.y + g.h <= g.free.y + g.free.h + 1e-9);
// The picture uses the full free width or the full free height.
assert(Math.abs(g.h - g.free.h) < 1e-9 || Math.abs(g.w - g.free.w) < 1e-9);

api.setCur({model: {vals: {aspect: '16:10', margin: '0|0|0|0'}}});
const w = api.geom();
assert(Math.abs(w.h - 480) < 1e-9 && Math.abs(w.w - 768) < 1e-9);

// Bildförhållande: ratio or resolution, normalised.
assert.strictEqual(api.parseAspect('4:3'), '4:3');
assert.strictEqual(api.parseAspect('16:9'), '16:9');
assert.strictEqual(api.parseAspect('640x480'), '4:3');
assert.strictEqual(api.parseAspect(' 800 x 600 '), '4:3');
assert.strictEqual(api.parseAspect('320x200'), '8:5');
assert.strictEqual(api.parseAspect('0:3'), null);
assert.strictEqual(api.parseAspect('abc'), null);
assert.strictEqual(api.parseAspect('4:3:2'), null);

// Image area x,y,b,h <-> margin l|t|r|b.
assert.deepStrictEqual(api.areaToMargin({x: '', y: '', w: '', h: ''}), {margin: ''});
assert.deepStrictEqual(api.areaToMargin({x: '18,4', y: '0', w: '63.2', h: '79.2'}), {margin: '18.4|0|18.4|20.8'});
assert(api.areaToMargin({x: '50', y: '0', w: '60', h: '50'}).error);
assert(api.areaToMargin({x: '0', y: '0', w: '0', h: '50'}).error);
assert.deepStrictEqual(api.marginToArea('18.4|0|18.4|20.8'), {x: 18.4, y: 0, w: 63.2, h: 79.2});
assert.deepStrictEqual(api.marginToArea(''), {x: 0, y: 0, w: 100, h: 100});

// Defaults follow the firmware presets.
assert.strictEqual(api.defaultImage({controls: 'buttons'}).aspect, '4:3');
assert.strictEqual(api.defaultImage({}).aspect, '10:7');
assert.strictEqual(api.defaultImage({layout: 'platformer'}).margin, '18.4|0|18.4|20.8');

// Templates copy only layout keys and the built-ins round-trip.
const bt = api.builtinTemplates();
const gm = api.parseIni('title=T\nexecute=A.EXE\n');
api.applyTemplate(gm, bt.platformer);
assert.strictEqual(gm.buttons.length, 18);
assert.strictEqual(gm.vals.controls, 'buttons');
assert.strictEqual(gm.vals.aspect, '4:3');
assert.strictEqual(gm.vals.margin, '18.4|0|18.4|20.8');
assert.strictEqual(gm.vals.title, 'T');
assert.strictEqual(gm.vals.description, undefined);
assert(/^title=T\nexecute=A.EXE\n/.test(api.serializeIni(gm, 'game')));
assert(gm.buttons.every(x => api.validKeys(x.keys)));
api.applyTemplate(gm, bt.mouse);
assert.strictEqual(gm.buttons.length, 3);
assert.strictEqual(gm.vals.aspect, '10:7');

console.log('games web: ok');

// SCUMM: pad round-trip and default layout import.
{
  const pm = api.parseIni('title=X\ntype=scumm\npad=80.8|44.2|18.5|44.2\nbutton=<|@back|0|0|10|10\n');
  assert.deepStrictEqual(pm.pad, {x: 80.8, y: 44.2, w: 18.5, h: 44.2});
  assert(!pm.unknown.includes('pad'));
  assert(/^pad=80\.8\|44\.2\|18\.5\|44\.2$/m.test(api.serializeIni(pm, 'game')));
  pm.pad = null;
  assert(!/pad=/.test(api.serializeIni(pm, 'game')));
  assert(api.validScumm('@type') && api.validScumm('note:c') && api.validScumm('stop') && api.validScumm('a'));
  assert(!api.validScumm('nokey'));
  assert.strictEqual(api.defaultImage({type: 'scumm'}).aspect, '8:5');
  assert.strictEqual(api.scummDefault('nope'), null);
  for (const [e, n] of [['loom', 16], ['sq1', 14], ['monkey2', 18], ['indy3', 15], ['zak', 6]]) {
    const d = api.scummDefault(e);
    assert.strictEqual(d.buttons.length, n, e);
    assert(d.buttons.every(b => api.validScumm(b.keys) && b.x + b.w <= 100.01 && b.y + b.h <= 100.01), e);
    assert(d.pad.w > 0);
  }
}
