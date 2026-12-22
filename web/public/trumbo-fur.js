// Trumbo with a layered coat, drawn by the graphics chip (fur.js) on a canvas of
// its own; the page copies each picture to the visible canvas, so everything
// else (other characters, pictures in comments) works as before. His motions,
// moods and colours come from the toy (toy/backends/shared/trumbo_rig.hpp).
(root => {
  // By the number of the page's material choice. Smooth skin has no coat.
  const COATS = {
    0: {length: .055, density: 66, thickness: .7, taper: .45, clump: .1, curl: .25, lean: .45, layers: 22, shine: .03, glow: .3, soft: .85},
    1: {length: .17, density: 70, thickness: .62, taper: .7, clump: .6, curl: 0, lean: .9, layers: 44, shine: .2, glow: .35, soft: 0},
    4: {length: .022, density: 130, thickness: .7, taper: .4, clump: .1, curl: 0, lean: .8, layers: 10, shine: .15, glow: .6, soft: .8},
    6: {length: .06, density: 60, thickness: .62, taper: .65, clump: .5, curl: 0, lean: 1.1, layers: 22, shine: .12, glow: .35, soft: .6},
  };
  // Long fur keeps the colours it has in the fur lab (bench/fur-lab, "Long", teal).
  const LAB = {root: [.196, .584, .631], tip: [.498, .792, .761], belly: [.902, .835, .659]};
  const SIZES = [720, 1080];  // by the page's quality choice
  // A slow device first loses layers, then pixels: [share of layers, of pixels].
  const STEPS = [[1, 1], [.75, 1], [.75, .75], [.55, .75], [.55, .6], [.4, .45]];

  // Watches the time between pictures. The page asks for one every 33 ms.
  class Pace {
    constructor() { this.reset(); }
    reset() { this.step = 0; this.fps = 0; this.lost = false; this.pause(); }
    pause() { this.last = 0; this.total = this.count = this.slow = 0; }
    // Returns true when the picture's detail changed.
    tick(now) {
      if (this.last) { this.total += now - this.last; ++this.count; }
      this.last = now;
      if (this.total < 1000) return false;
      const ms = this.total / this.count;
      this.fps = Math.round(1000 / ms);
      this.total = this.count = 0;
      this.slow = ms > 43 ? this.slow + 1 : 0;
      if (this.slow < 2) return false;
      if (this.step < STEPS.length - 1) { ++this.step; this.slow = 0; return true; }
      if (ms > 100 && this.slow >= 3) this.lost = true;  // the processor does better
      return false;
    }
  }

  // Colours of the roots and tips of the coat, from the toy's ten.
  function colours(ten, material) {
    const root = new Float32Array(36), tip = new Float32Array(36);
    root.set(ten);
    root.set([.1, .07, .06], 30);                               // inside the trunk
    root.set([ten[0] * .4, ten[1] * .4, ten[2] * .4], 33);      // folds of the mouth
    tip.set(root);
    for (const c of [0, 1, 9]) for (let i = 0; i < 3; ++i) {
      const v = ten[c * 3 + i];
      root[c * 3 + i] = v;
      tip[c * 3 + i] = Math.min(1, v * 1.15) * .84 + .16;
    }
    if (material === 1) {
      const {root: r, tip: t, belly} = LAB, shade = (c, k) => c.map(v => v * k);
      root.set(r, 0); root.set(belly, 3); root.set(shade(r, .62), 24); root.set(shade(r, .8), 27); root.set(shade(r, .4), 33);
      tip.set(t, 0); tip.set(belly, 3); tip.set(shade(t, .8), 27);
    }
    return {root, tip};
  }

  class TrumboFur {
    // toy: the WebAssembly module. Throws when the device has no WebGL2.
    constructor(toy, canvas = document.createElement("canvas")) {
      this.toy = toy;
      this.canvas = canvas;
      this.renderer = new root.FurRenderer(canvas);
      this.renderer.zoom = .3185;  // as large as the processor draws him
      this.pace = new Pace();
      this.state = {rotation: 0, tilt: .19, time: 0, dt: 0, puff: 0, droop: 0, ripple: 0, tremble: 0, ground: [.96, .91, .835]};
      this.strokedAt = -9;
      this.petted = 0;
      this.broken = false;
      canvas.addEventListener("webglcontextlost", () => { this.broken = true; });
      this.model = this.renderer.load(this.mesh());
    }

    // Copies: WebGL does not take the shared memory of the toy's threads.
    mesh() {
      const M = this.toy, h = M.HEAP32.slice(M._toy_trumbo_rig() >> 2, (M._toy_trumbo_rig() >> 2) + 15);
      const [count, solid, coat, bones, foldAt, folds] = h, buffer = () => M.HEAPU8.buffer;
      this.fold = {from: foldAt, count: folds, pos: h[10], nor: h[11]};
      const model = {
        name: "Trumbo", bones, earBones: [...h.slice(6, 10)], centre: .19, floor: -.95,
        pos: new Int16Array(buffer(), h[10], count * 4).slice(), nor: new Int8Array(buffer(), h[11], count * 4).slice(),
        tag: new Uint8Array(buffer(), h[12], count * 4).slice(),
        solid: new Uint16Array(buffer(), h[13], solid).slice(), coat: new Uint16Array(buffer(), h[14], coat).slice(),
        palette: () => this.colours.root, tips: () => this.colours.tip,
      };
      return model;
    }

    static has(material) { return material in COATS; }

    // view: {material, quality, time, rotation, reduced, preview, movement}, now in ms.
    draw(view, now) {
      if (this.broken) throw new Error("the graphics chip was taken away");
      const M = this.toy, m = this.model, s = this.state;
      if (this.material !== view.material || this.quality !== view.quality) {
        this.material = view.material; this.quality = view.quality; this.pace.reset();
      }
      this.pace.tick(now);
      const [detail, pixels] = STEPS[this.pace.step], size = Math.round(SIZES[view.quality] * pixels), coat = COATS[view.material];
      if (this.canvas.width !== size) this.canvas.width = this.canvas.height = size;
      s.dt = this.lastDraw ? Math.min(.1, (now - this.lastDraw) / 1000) : .033;
      this.lastDraw = now;
      const hand = now / 1000 - this.strokedAt < .9 ? 1 : 0;
      this.petted += (hand - this.petted) * (1 - Math.exp(-s.dt * (hand ? 4 : 1.5)));

      const at = M._toy_trumbo_pose(view.material, view.time, view.rotation, view.reduced ? 1 : 0, view.preview, view.movement, this.petted) >> 2;
      const f = M.HEAPF32.slice(at, at + m.bones * 12 + 42);
      let i = m.bones * 12;
      m.matrices.set(f.subarray(0, i));
      m.ears.set(f.subarray(i, i += 8));
      [s.puff, s.droop, s.ripple, s.tremble] = f.subarray(i, i += 4);
      this.colours = colours(f.subarray(i, i + 30), view.material);
      const {from, count, pos, nor} = this.fold, buffer = M.HEAPU8.buffer;
      m.pos.set(new Int16Array(buffer, pos + from * 8, count * 4), from * 4);
      m.nor.set(new Int8Array(buffer, nor + from * 4, count * 4), from * 4);
      this.renderer.reshape(m, from, count);
      s.rotation = view.rotation;
      s.time = view.reduced ? 0 : view.time;
      this.renderer.relax(m, s.dt, 7);
      this.renderer.draw(m, {...coat, layers: Math.max(6, Math.round(coat.layers * detail))}, s);
      return this.canvas;
    }

    // What is under a point of the picture (0..1): {at, bone}, or null.
    pick(x, y) { return this.renderer.pick(this.model, x, y, this.state); }
    // 1 or -1 for his ears (as toy_companion_touch), 0 for the rest of him.
    ear(hit) { const i = hit ? this.model.earBones.indexOf(hit.bone) : -1; return i < 0 ? 0 : i < 2 ? 1 : -1; }
    // A hand moved over him from one hit to another. True when it moved enough.
    stroke(from, to, now) {
      const d = to.at.map((v, i) => v - from.at[i]), n = Math.hypot(...d);
      if (n < .012) return false;
      this.renderer.stroke(this.model, to.at, d.map(v => v / n), .24);
      this.strokedAt = now / 1000;
      return true;
    }
  }

  root.TrumboFur = TrumboFur;
  Object.assign(TrumboFur, {Pace, COATS, STEPS, colours});
})(globalThis);
