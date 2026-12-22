// The characters of the fur page. Each gives the renderer its mesh and moves its bones.
const bytes = text => Uint8Array.from(atob(text), c => c.charCodeAt(0));
const shade = (c, k) => c.map(v => v * k);
const rgb = hex => [16, 8, 0].map(s => (hex >> s & 255) / 255);

// Trumbo, with motion clips recorded from the simulator.
window.makeTrumbo = () => {
  const T = window.TRUMBO, clips = {};
  for (const n in T.clips) clips[n] = new Int16Array(bytes(T.clips[n]).buffer);
  const stride = T.bones * 12 + 8;
  const m = {
    name: 'Trumbo', bones: T.bones, earBones: T.earBones, centre: .02, floor: -.93,
    pos: new Int16Array(bytes(T.pos).buffer), nor: new Int8Array(bytes(T.nor).buffer), tag: bytes(T.tag),
    solid: new Uint16Array(bytes(T.solid).buffer), coat: new Uint16Array(bytes(T.coat).buffer),
    palette(coat) {
      const b = rgb(coat.root);
      return [b, rgb(coat.belly), [.79, .60, .34], [.50, .31, .18], [.86, .56, .52], [.99, .96, .86], [.60, .35, .13], [.07, .05, .045], shade(b, .62), shade(b, .8), [.1, .07, .06], b].flat();
    },
    tips(coat) {
      const b = rgb(coat.tip), c = rgb(coat.bellyTip ?? coat.belly);
      return [b, c, b, b, b, b, b, b, b, shade(b, .8), b, b].flat();
    },
    now: 'calm', from: 'calm', blend: 1, clock: 0,
    move(mood, dt) {
      if (mood !== m.now) { m.from = m.now; m.now = mood; m.blend = 0; }
      m.blend = Math.min(1, m.blend + dt / .45);
      m.clock += dt;
      const e = m.blend * m.blend * (3 - 2 * m.blend), length = T.frames;
      const read = (clip, i) => {
        const f = m.clock * T.fps % length, a = Math.floor(f), b = (a + 1) % length, u = f - a, c = clips[clip];
        let v = c[a * stride + i] * (1 - u) + c[b * stride + i] * u;
        const seam = 8, near = a - (length - seam);  // the last half second runs into the first frame
        if (near >= 0) v += (c[i] - v) * ((near + u) / seam);
        return v;
      };
      for (let i = 0; i < stride; ++i) {
        let v = read(m.now, i);
        if (e < 1) v = read(m.from, i) * (1 - e) + v * e;
        if (i < T.bones * 12) m.matrices[i] = v / 16384;
        else m.ears[i - T.bones * 12] = v / 100;
      }
      for (const k of [3, 7]) m.ears[k] /= 100;
    },
  };
  return m;
};

// Puff: a round little monster made of ellipsoids, moved by formulas.
window.makePuff = () => {
  const pos = [], nor = [], tag = [], solid = [], coat = [], parts = [];
  const colours = {fur: 0, belly: 1, horn: 2, foot: 3, mouth: 4, white: 5, iris: 6, pupil: 7, tongue: 9};
  // One ellipsoid. long: coat length at a point of the unit sphere, 0 for bare skin.
  const part = (name, colour, N, long, size = 20) => {
    const bone = parts.length, start = pos.length / 4, M = N / 2;
    parts.push(name);
    for (let i = 0; i <= M; ++i) for (let j = 0; j <= N; ++j) {
      const a = Math.PI * i / M, c = 2 * Math.PI * j / N, n = [Math.sin(a) * Math.cos(c), Math.cos(a), Math.sin(a) * Math.sin(c)];
      pos.push(...n.map(v => Math.round(v * 16384)), 0);
      nor.push(...n.map(v => Math.round(v * 127)), 127);
      tag.push(bone, colours[colour], long ? Math.max(0, Math.min(255, 255 * long(...n))) : 0, size);
    }
    for (let i = 0; i < M; ++i) for (let j = 0; j < N; ++j) {
      const a = start + i * (N + 1) + j, b = a + N + 1, t = [a, b + 1, b, a, a + 1, b + 1];
      solid.push(...t);
      if (long) coat.push(...t);
    }
  };
  const smooth = (a, b, x) => { x = Math.max(0, Math.min(1, (x - a) / (b - a))); return x * x * (3 - 2 * x); };
  // Short around the eyes and the mouth, longest on top of the head.
  part('body', 'fur', 72, (x, y, z) => {
    const eye = z > 0 ? Math.min(Math.hypot(Math.abs(x) - .3, (y - .3) * 1.0), Math.hypot(x * .75, y + .2)) : 1;
    return (.12 + .88 * smooth(.26, .52, eye)) * (.78 + .3 * smooth(.7, 1, y));
  }, 58);
  for (const s of ['L', 'R']) {
    part('ear' + s, 'fur', 28, () => .8);
    part('arm' + s, 'fur', 28, () => .8);
    part('foot' + s, 'foot', 28);
    part('horn' + s, 'horn', 20);
    part('white' + s, 'white', 40);
    part('iris' + s, 'iris', 32);
    part('pupil' + s, 'pupil', 28);
    part('glint' + s, 'white', 12);
    part('lid' + s, 'fur', 32, () => .12);
  }
  part('cornerL', 'pupil', 16);
  part('cornerR', 'pupil', 16);
  part('mouth', 'pupil', 32);
  part('tongue', 'tongue', 24);
  const m = {
    name: 'Puff', bones: parts.length, centre: -.09, floor: -.87,
    pos: new Int16Array(pos), nor: new Int8Array(nor), tag: new Uint8Array(tag), solid: new Uint16Array(solid), coat: new Uint16Array(coat),
    palette(coat) { const b = rgb(coat.root); return [b, rgb(coat.belly), [.93, .80, .55], shade(rgb(coat.tip), .72), [.3, .1, .1], [.99, .98, .94], rgb(coat.iris ?? 0x3f9c7a), [.05, .04, .05], b, [.93, .42, .46], b, b].flat(); },
    tips(coat) { const b = rgb(coat.tip); return Array(12).fill(b).flat(); },
    clock: 0, pose: null,
    move(mood, dt) {
      m.clock += dt;
      const t = m.clock, sin = Math.sin, want = {
        calm: {open: .12, lid: .16, look: .25 * sin(t * .7), up: 0, arm: .1, bounce: .012, wide: 1, smile: .5, hop: 0},
        happy: {open: .75, lid: .05, look: 0, up: .2, arm: 1.1, bounce: .03, wide: 1.03, smile: 1, hop: 1},
        scared: {open: .4, lid: -.2, look: .15 * sin(t * 3), up: .3, arm: .9, bounce: .004, wide: .93, smile: -.4, hop: 0},
        sad: {open: .04, lid: .42, look: -.1, up: -.35, arm: -.15, bounce: .008, wide: 1.0, smile: -1, hop: 0},
        sleepy: {open: .1, lid: .93, look: 0, up: -.2, arm: -.1, bounce: .025, wide: 1.02, smile: .3, hop: 0},
        petted: {open: .16, lid: .72, look: 0, up: -.05, arm: .3, bounce: .014, wide: 1.02, smile: 1, hop: 0},
        earwave: {open: .5, lid: .05, look: .1, up: .5 * sin(t * 7), arm: .4 + .4 * sin(t * 7), bounce: .02, wide: 1, smile: 1, hop: 0},
      }[mood] || {};
      m.pose ||= {...want};
      const k = 1 - Math.exp(-dt * 7), p = m.pose;
      for (const n in want) p[n] += (want[n] - p[n]) * k;
      const phase = t * 1.6 % 1, hop = p.hop * .20 * 4 * phase * (1 - phase), land = p.hop * Math.max(0, 1 - Math.min(phase, 1 - phase) * 7) * .09;
      const breath = sin(t * (mood === 'sleepy' ? 1.5 : 2.4)) * p.bounce, wide = p.wide + breath * .5 + land, tall = (2 - p.wide) + breath - land;
      const y0 = -.1 + hop - land * .5, sway = .07 * sin(t * 1.3) + p.hop * .1 * sin(t * 5);
      const blink = t % 4.3 > 4.12 ? 1 : 0, C = Math.cos(sway), S = Math.sin(sway);
      const put = (name, c, r, tilt = 0, free = false) => {
        const o = parts.indexOf(name) * 12, a = Math.cos(tilt), b = Math.sin(tilt), M = m.matrices;
        const spin = (x, y, z) => free ? [x, y, z] : [x * C - y * S, x * S + y * C, z];
        const col = [spin(a * r[0], b * r[0], 0), spin(-b * r[1], a * r[1], 0), [0, 0, r[2]], spin(...c)];
        col[3][1] += free ? 0 : y0;
        col.flat().forEach((v, i) => M[o + i] = v);
      };
      const R = [.60 * wide, .60 * tall, .54 * wide];
      put('body', [0, 0, 0], R);
      for (const [n, s] of [['L', -1], ['R', 1]]) {
        put('ear' + n, [s * .50 * wide, .50 * tall + p.up * .08, -.05], [.15, .25, .1], -s * (.75 - p.up * .9));
        put('horn' + n, [s * .20 * wide, .64 * tall, .05], [.055, .15, .055], -s * .3);
        put('arm' + n, [s * .60 * wide, -.12 + p.arm * .16, .16], [.12, .22, .12], s * (.35 + p.arm * 1.1));
        put('foot' + n, [s * .25, -.80 + hop * (.75), .16], [.17, .10, .24], 0, true);
        const ex = s * .19 * wide, ey = .18 * tall, ez = .40 * wide, lx = p.look * .05, dy = p.smile < -.5 ? -.03 : 0;
        put('white' + n, [ex, ey, ez], [.165, .18, .14]);
        put('iris' + n, [ex + lx, ey + dy, ez + .072], [.095, .1, .075]);
        put('pupil' + n, [ex + lx * 1.15, ey + dy, ez + .098], [.057, .064, .06]);
        put('glint' + n, [ex + lx - .034, ey + dy + .038, ez + .152], [.021, .023, .012]);
        const shut = Math.max(p.lid, blink), drop = (1 - shut) * .15;
        put('lid' + n, [ex, ey + drop, ez + .006 - drop * .75], [.178, .186, .15], p.smile < 0 ? s * p.smile * .22 : 0);
      }
      const open = Math.max(.02, p.open) * .13;
      put('mouth', [0, -.15 * tall, .49 * wide], [.13 + .02 * p.smile, .016 + open, .05]);
      for (const [n, s] of [['L', -1], ['R', 1]]) put('corner' + n, [s * (.125 + .02 * p.smile), -.15 * tall + .022 * p.smile + open * .2, .487 * wide], [.05, .015, .05], s * .75 * p.smile);
      put('tongue', [0, -.15 * tall - open * .55, .515 * wide], [.075, open * .45 + .002, .035]);
    },
  };
  return m;
};
