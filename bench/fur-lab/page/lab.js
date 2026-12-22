{
const COATS = {
  Plush: {length: .05, density: 110, thickness: .62, taper: .6, clump: .25, curl: 0, lean: .7, layers: 24, shine: .12, glow: .35},
  Long: {length: .17, density: 70, thickness: .62, taper: .7, clump: .6, curl: 0, lean: .9, layers: 44, shine: .2, glow: .35},
  Curls: {length: .10, density: 48, thickness: .66, taper: .5, clump: 1, curl: .7, lean: .3, layers: 36, shine: .08, glow: .3},
  Tufts: {length: .14, density: 22, thickness: .85, taper: .8, clump: 0, curl: 0, lean: .9, layers: 36, shine: 0, glow: .2, toon: .8},
  Velvet: {length: .022, density: 190, thickness: .7, taper: .4, clump: .1, curl: 0, lean: .8, layers: 10, shine: .25, glow: .6},
};
const COLOURS = {
  Teal: {root: 0x3295A1, tip: 0x7FCAC2, belly: 0xE6D5A8, ground: 0xECDFCA},
  Orange: {root: 0xD84E31, tip: 0xFFC995, belly: 0xF6E3BE, ground: 0xCFE6E4},
  Violet: {root: 0x6A54AE, tip: 0xBEAAFF, belly: 0xE9DDF7, ground: 0xF6E3BE},
  Pink: {root: 0xDE5C96, tip: 0xFFCFDF, belly: 0xFFF0E4, ground: 0xD9E4F5},
  Cream: {root: 0xC9A982, tip: 0xFFF3DC, belly: 0xFFF8EA, iris: 0x4A86C8, ground: 0xB7D3C6},
  'Blue tips': {root: 0xF2B838, tip: 0x3FA7D6, belly: 0xFFF1C9, ground: 0xF4DCD2},
};
// What the coat does in each mood. puff: hair stands up; droop: hangs heavy;
// ripple: a wave of raised hair runs up; tremble: a fast shiver.
const MOODS = {
  calm: ['Calm', {puff: 0, droop: 0, ripple: 0, tremble: 0}],
  happy: ['Happy', {puff: .15, droop: 0, ripple: .8, tremble: 0}],
  scared: ['Scared', {puff: 1, droop: 0, ripple: 0, tremble: .8}],
  sad: ['Sad', {puff: 0, droop: 1.3, ripple: 0, tremble: 0}],
  sleepy: ['Sleepy', {puff: 0, droop: .35, ripple: .15, tremble: 0}],
  earwave: ['Hello', {puff: 0, droop: 0, ripple: .3, tremble: 0}],
};
const SLIDERS = {length: ['Length', .01, .3], density: ['Fineness', 15, 200], clump: ['Locks', 0, 1.4], curl: ['Curl', 0, 1.2], lean: ['Lying flat', 0, 2]};

const $ = id => document.getElementById(id), canvas = $('c'), makers = {Trumbo: makeTrumbo, Puff: makePuff}, made = {};
const pick = {who: 'Trumbo', coat: 'Long', colour: 'Teal', mood: 'calm'};
try { const s = JSON.parse(localStorage.furLab || '{}'); for (const k in pick) if (s[k]) pick[k] = s[k]; } catch {}
if (!makers[pick.who]) pick.who = 'Trumbo';
if (!COATS[pick.coat]) pick.coat = 'Long';
if (!COLOURS[pick.colour]) pick.colour = 'Teal';
if (!MOODS[pick.mood]) pick.mood = 'calm';
let coat = {...COATS[pick.coat]}, renderer = null;
const state = {rotation: .3, tilt: .19, time: 0, dt: .016, puff: 0, droop: 0, ripple: 0, tremble: 0, ground: rgb(COLOURS[pick.colour].ground)};
const calmMotion = matchMedia('(prefers-reduced-motion: reduce)');

const group = (id, names, key) => {
  $(id).innerHTML = Object.entries(names).map(([v, label]) => key === 'colour'
    ? `<button class="dot" data-v="${v}" aria-label="${v}" title="${v}" style="background:radial-gradient(circle at 50% 60%,#${COLOURS[v].root.toString(16)} 45%,#${COLOURS[v].tip.toString(16)} 75%)"></button>`
    : `<button data-v="${v}">${label}</button>`).join('');
  const mark = () => $(id).querySelectorAll('button').forEach(b => b.setAttribute('aria-pressed', b.dataset.v === pick[key]));
  $(id).onclick = e => {
    const b = e.target.closest('button');
    if (!b) return;
    pick[key] = b.dataset.v;
    if (key === 'coat') { coat = {...COATS[pick.coat]}; fill(); }
    mark();
    try { localStorage.furLab = JSON.stringify(pick); } catch {}
  };
  mark();
};
const same = o => Object.fromEntries(Object.keys(o).map(k => [k, k]));
group('who', same(makers), 'who');
group('coat', same(COATS), 'coat');
group('colour', same(COLOURS), 'colour');
group('mood', Object.fromEntries(Object.entries(MOODS).map(([k, v]) => [k, v[0]])), 'mood');
$('sliders').innerHTML = Object.entries(SLIDERS).map(([k, [name, a, b]]) => `<label>${name}<input type="range" id="s-${k}" min="${a}" max="${b}" step="any"></label>`).join('');
const fill = () => { for (const k in SLIDERS) $('s-' + k).value = coat[k]; };
fill();
for (const k in SLIDERS) $('s-' + k).oninput = e => coat[k] = +e.target.value;

const model = () => made[pick.who] ||= renderer.load(makers[pick.who]());

// Drag on the fur strokes it; drag beside it turns the character.
let drag = null, stroked = -9;
const place = e => { const r = canvas.getBoundingClientRect(); return [(e.clientX - r.left) / r.width, (e.clientY - r.top) / r.height]; };
canvas.onpointerdown = e => {
  canvas.setPointerCapture(e.pointerId);
  const [x, y] = place(e), at = renderer?.pick(model(), x, y, state)?.at;
  drag = {x, y, at};
  $('hint').style.opacity = 0;
};
canvas.onpointermove = e => {
  if (!renderer) return;
  const [x, y] = place(e);
  if (!drag) return;
  if (!drag.at) { state.rotation += (x - drag.x) * 5; state.tilt = Math.max(-.3, Math.min(.8, state.tilt + (y - drag.y) * 2)); drag.x = x; drag.y = y; return; }
  const at = renderer.pick(model(), x, y, state)?.at;
  if (at) {
    const d = at.map((v, i) => v - drag.at[i]), n = Math.hypot(...d);
    if (n > .012) { renderer.stroke(model(), at, d.map(v => v / n), .24); drag.at = at; stroked = state.time; }
  }
};
canvas.onpointerup = canvas.onpointercancel = () => drag = null;

let last = 0, detail = 1, sharp = Math.min(2, devicePixelRatio || 1), slow = 0, frames = 0, since = 0;
const step = dt => {
  const m = model(), petted = state.time - stroked < 1.2, want = petted ? {puff: 0, droop: 0, ripple: .25, tremble: 0} : MOODS[pick.mood][1];
  state.dt = dt; state.time += dt;
  for (const k in want) state[k] += (want[k] - state[k]) * (1 - Math.exp(-dt * 6));
  const g = rgb(COLOURS[pick.colour].ground);
  state.ground = state.ground.map((v, i) => v + (g[i] - v) * (1 - Math.exp(-dt * 6)));
  m.move(petted ? 'petted' : pick.mood, calmMotion.matches ? 0.0001 : dt);
  renderer.relax(m, dt, 7);
  renderer.zoom = pick.who === 'Trumbo' ? .37 : .5;
  renderer.draw(m, {...coat, ...COLOURS[pick.colour], layers: Math.max(6, Math.round(coat.layers * detail))}, state);
};
const size = () => {
  const w = Math.round(canvas.clientWidth * sharp), h = Math.round(canvas.clientHeight * sharp);
  if (canvas.width !== w || canvas.height !== h) { canvas.width = w; canvas.height = h; }
};
// Fewer layers first, then fewer pixels, until the device keeps up.
const tune = ms => {
  if (ms > 24) ++slow; else slow = Math.max(0, slow - 1);
  if (slow < 2) return;
  slow = 0;
  if (detail > .55) detail -= .15; else if (sharp > 1) sharp = Math.max(1, sharp - .5); else if (detail > .3) detail -= .1; else if (sharp > .6) sharp -= .2;
};
const frame = now => {
  requestAnimationFrame(frame);
  if (document.hidden) { last = 0; return; }
  const dt = last ? Math.min(.05, (now - last) / 1000) : .016;
  if (last) { since += now - last; ++frames; }
  last = now;
  size();
  step(dt);
  if (since > 700) {
    const ms = since / frames;
    $('speed').textContent = `${Math.round(1000 / ms)} frames a second, ${Math.max(6, Math.round(coat.layers * detail))} layers, ${canvas.width}×${canvas.height}`;
    tune(ms); since = frames = 0;
  }
};
try {
  renderer = new FurRenderer(canvas);
  size();
  window.furLab = {step, state, pick, renderer, model, setCoat: n => { pick.coat = n; coat = {...COATS[n]}; }, size, stroke: (...a) => { stroked = state.time; renderer.stroke(...a); }};
  if (!window.furLabStill) requestAnimationFrame(frame);
} catch (e) { $('hint').textContent = 'The fur cannot be drawn here: ' + e.message; }
}
