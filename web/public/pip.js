// Pip the robot, drawn with Canvas 2D: a round shell, a dark screen with lit
// eyes and mouth, two arms and an antenna lamp. pose() says where every part
// wants to be for what the toy does and feels (ToyCharacters.moment); PipRobot
// eases there, so one expression runs into the next.
((root) => {
  const TAU = 2 * Math.PI, clamp = (x, a, b) => Math.max(a, Math.min(b, x)), mix = (a, b, t) => a + (b - a) * t;
  const AMBER = [244, 190, 98], GREEN = [92, 224, 150], BLUE = [110, 190, 255], PINK = [255, 138, 168];
  const REST = {
    yaw: 0, pitch: 0, tilt: 0, lift: 0, squash: 0, sway: 0, step: 0, // the body; yaw and pitch -1..1
    left: .3, right: .3, reach: 0, chin: 0,                          // the arms: 0 down, 3 up; reach: hands over the eyes
    lid: 0, low: 0, slant: 0, size: 1, wink: 0, gx: 0, gy: 0,        // the eyes; low: a smiling eye, slant: a sad one
    star: 0, spiral: 0, tear: 0, dots: 0, zzz: 0, notes: 0,
    smile: .5, open: 0, wide: .5, blush: .25, heart: 0, ears: 0,
    r: AMBER[0], g: AMBER[1], b: AMBER[2], lamp: .55,
  };
  const FACES = {
    neutral: {},
    happy: { low: .62, smile: 1, blush: .9, left: .75, right: .75 },
    excited: { star: 1, smile: 1, open: .5, blush: .8, left: 2.5, right: 2.5, lamp: 1 },
    surprised: { size: 1.3, smile: 0, open: .7, wide: .1, left: 1.3, right: 1.3, pitch: -.35, lamp: 1 },
    sad: { slant: .9, lid: .22, smile: -.8, gy: .35, pitch: .4, blush: .05, tear: 1, left: .05, right: .05, lamp: .2 },
    curious: { wink: .35, tilt: .16, gx: .35, gy: -.2, smile: .3, wide: .3, yaw: .3 },
    caring: { low: .3, slant: .3, smile: .8, blush: 1, heart: 1, left: 1.15, right: 1.15, tilt: -.07 },
  };

  // view: {time, reduced, preview, movement}; state: the toy's live status.
  function pose(view = {}, state = {}) {
    const now = root.ToyCharacters.moment(view, state), still = !!view.reduced, t = still ? 0 : view.time || 0;
    const wave = (speed, late = 0) => still ? 0 : Math.sin(t * speed + late), lamp = (c, k) => { [p.r, p.g, p.b] = c; p.lamp = k; };
    const p = { ...REST }, face = FACES[now.mood];
    for (const k in face) p[k] = mix(p[k], face[k], now.level);
    p.yaw += .22 * wave(.7) * (now.mood === "neutral" ? 1 : .4); p.tilt += .025 * wave(1.1); p.lift += 1.2 * wave(2);
    if (now.mood === "happy") { p.tilt += .05 * wave(4) * now.level; lamp(AMBER, .9); }
    if (now.mood === "excited") { p.lift += 13 * Math.abs(wave(6)) * now.level; p.left += .35 * wave(12); p.right -= .35 * wave(12); }
    if (now.mood === "caring") lamp(PINK, .8);
    switch (now.activity) {
      case "listening":
        p.size = Math.max(p.size, 1.1) + .1 * now.hear; p.low *= .4; p.yaw *= .3; p.gx = 0; p.tilt += .09; p.pitch -= .1;
        p.ears = .35 + .65 * now.hear; p.smile = Math.max(p.smile, .35); p.open = 0; lamp(GREEN, .7 + .3 * now.hear); break;
      case "thinking":
        Object.assign(p, { gx: .55, gy: -.55, yaw: .3, tilt: -.07, chin: 1, smile: .1, open: 0, wide: .2, dots: 1, lid: .12, low: .1, star: 0 });
        lamp(BLUE, still ? .7 : .5 + .5 * wave(5)); break;
      case "speaking":
        p.open = now.mouth; p.wide = now.wide; p.lamp = .5 + .5 * now.mouth; p.pitch += .12 * wave(5.2);
        p.left = Math.max(p.left, .75 + .35 * wave(3.1)); p.right = Math.max(p.right, .85 + .4 * wave(2.3, 1)); break;
      case "singing": {
        const sway = Math.sin(now.beat * Math.PI / 2);
        Object.assign(p, { open: now.mouth, wide: .35, low: .6, smile: .9, notes: 1, star: 0, sway: 9 * sway, tilt: .1 * sway, yaw: .35 * sway });
        p.lift = -3 * Math.cos(now.beat * TAU); p.left = 1.2 - .5 * sway; p.right = 1.2 + .5 * sway; p.lamp = .6 + .4 * Math.cos(now.beat * TAU); break;
      }
      case "sleepy":
        Object.assign(p, { lid: .74 + .1 * wave(.9), smile: .25, pitch: .45, tilt: .1, yaw: .1, zzz: 1, blush: .2, left: .1, right: .1, lift: 1.5 * wave(1.2) });
        lamp(BLUE, .25); break;
    }
    if (now.awaiting && now.activity === "idle") { p.size = Math.max(p.size, 1.08); p.tilt += .1; p.lamp = still ? .8 : .7 + .3 * wave(4); }

    const jump = still ? 0 : (1 - Math.cos(t * 5)) / 2;
    switch (Number(view.movement) || 0) {
      case 1: p.lift = 9; p.squash = -.1; p.left = p.right = 2.9; break;
      case 2: p.right = 2.5 + .4 * wave(9); p.smile = 1; p.tilt = .06; break;
      case 3: p.left = 1.2 + .5 * wave(5); p.right = 1.2 + .5 * wave(5, 1); break;
      case 4: p.lift = 26 * Math.max(0, (jump - .3) / .7); p.squash = .16 * (1 - jump) - .06 * jump; p.left = p.right = .5 + 1.9 * jump; p.smile = 1; break;
      case 5: p.left = p.right = 2.6 + .25 * wave(9); p.open = .8; p.smile = 1; p.low = .55; p.lift = 5 * Math.abs(wave(7)); break;
      case 6: p.sway = 11 * wave(6); p.tilt = .13 * wave(6); p.step = wave(6); p.left = 1.3 + .9 * wave(6); p.right = 1.3 - .9 * wave(6); p.low = .55; p.smile = 1; break;
      case 7: p.tilt = .22 * wave(4); p.wink = .3 * wave(4); break;
      case 8: { const k = still ? 1 : clamp(.5 + 1.1 * Math.sin(t * 2.4), 0, 1); p.reach = k; p.smile = 1; p.open = .6 * (1 - k); p.star = 0; p.low = .5 * (1 - k); break; }
    }
    const e = Math.sin(Math.PI * now.phase), w = Math.sin(TAU * 3 * now.phase);
    switch (now.bit) {
      case "giggle": p.low = mix(p.low, .7, e); p.star *= 1 - e; p.smile = 1; p.open = Math.max(p.open, .45 * e); p.tilt += .1 * e * w; p.blush = 1; p.lift += 4 * e * Math.abs(w); break;
      case "yawn": p.lid = Math.max(p.lid, .85 * e); p.open = Math.max(p.open, e); p.wide = mix(p.wide, .1, e); p.pitch -= .5 * e; p.left += 2 * e; p.right += 2 * e; break;
      case "look_around": p.yaw = e * w; p.gx = .7 * e * w; break;
      case "wiggle": p.sway += 8 * e * w; p.tilt += .1 * e * w; p.left += 1.5 * e; p.right += 1.5 * e; p.smile = 1; break;
      case "sigh": p.lid = Math.max(p.lid, .45 * e); p.slant += .5 * e; p.smile -= .7 * e; p.pitch += .4 * e; p.squash += .05 * e; break;
      case "startle": p.size += .3 * e; p.low *= 1 - e; p.open = Math.max(p.open, .6 * e); p.wide = mix(p.wide, .1, e); p.lift += 12 * e; p.left += 1.4 * e; p.right += 1.4 * e; break;
      case "dizzy": p.spiral = Math.min(1, 2 * e); p.star = 0; p.tilt += .16 * e * w; p.smile = mix(p.smile, -.2, e); break;
      case "double_blink": p.lid = Math.max(p.lid, Math.abs(Math.sin(TAU * now.phase))); break;
    }
    return p;
  }

  const FAST = new Set(["open", "wide", "ears", "lid"]);
  class PipRobot {
    constructor() { this.now = null; this.last = 0; }
    // now in ms. Draws the whole square canvas.
    draw(ctx, size, view, now, state) {
      const want = pose(view, state), dt = clamp((now - this.last) / 1000, 0, .25);
      if (!this.now || view.reduced) this.now = want;
      else for (const k in want) this.now[k] += (want[k] - this.now[k]) * (1 - Math.exp(-dt * (FAST.has(k) ? 32 : 11)));
      this.last = now;
      paint(ctx, size, this.now, view.reduced ? 0 : view.time || 0, view.reduced);
    }
  }

  function paint(ctx, size, p, t, still) {
    const rgb = (c, a = 1) => `rgba(${c.map(Math.round).join()},${a})`, led = [184, 245, 237], lamp = [p.r, p.g, p.b];
    const ellipse = (x, y, rx, ry, fill, turn = 0) => { ctx.beginPath(); ctx.ellipse(x, y, Math.max(0, rx), Math.max(0, ry), turn, 0, TAU); ctx.fillStyle = fill; ctx.fill(); };
    const box = (x, y, w, h, r, fill) => { ctx.beginPath(); ctx.roundRect(x, y, w, h, r); ctx.fillStyle = fill; ctx.fill(); };
    const round = (x, y, r, ...stops) => { const g = ctx.createRadialGradient(x, y, 0, x, y, r); stops.forEach(([at, c]) => g.addColorStop(at, c)); return g; };
    const down = (y0, y1, ...stops) => { const g = ctx.createLinearGradient(0, y0, 0, y1); stops.forEach(([at, c]) => g.addColorStop(at, c)); return g; };
    const steel = (y0, y1) => down(y0, y1, [0, "#c9e6f3"], [.35, "#8fc3db"], [.8, "#6a9fbb"], [1, "#4f819d"]);
    // A lit shape on the screen: the light spreads a little around it.
    const lit = (path, a = 1, colour = led) => {
      ctx.lineJoin = "round";
      for (const [w, k] of [[11, .07], [6, .12]]) { ctx.strokeStyle = rgb(colour, k * a); ctx.lineWidth = w; ctx.stroke(path); }
      ctx.fillStyle = rgb(colour, a); ctx.fill(path);
    };
    ctx.save();
    ctx.setTransform(size / 240, 0, 0, size / 240, 0, 0);
    ctx.fillStyle = round(120, 96, 180, [0, "#eef7fd"], [1, "#bcd6e8"]); ctx.fillRect(0, 0, 240, 240);
    ctx.translate(120, 222); ctx.scale(.87, .87); ctx.translate(-120, -222); // room to jump
    const high = clamp(p.lift / 40, 0, 1);
    ellipse(120 + p.sway * .5, 222, 56 * (1 - .35 * high), 8 * (1 - .35 * high), `rgba(45,80,105,${.3 - .16 * high})`);

    // Feet, then the body between them and the head.
    for (const side of [-1, 1]) {
      const y = 213 - p.lift - Math.max(0, side * p.step) * 8;
      box(120 + side * 17 - 5, y - 20, 10, 18, 4, "#567f97");
      ellipse(120 + side * 19, y, 17, 9.5, steel(y - 10, y + 10));
    }
    ctx.translate(120 + p.sway, 206 - p.lift);
    ctx.rotate(p.tilt * .35);
    ctx.scale(1 + p.squash * .6, 1 - p.squash);
    box(-35, -56, 70, 54, 25, steel(-56, -2));
    box(-35, -56, 70, 54, 25, round(-14, -46, 46, [0, "rgba(255,255,255,.5)"], [1, "rgba(255,255,255,0)"]));
    { // The light on his chest: a lamp that turns into a heart.
      const beat = 1 + (still ? 0 : .08 * Math.sin(t * 5) * p.heart);
      ellipse(0, -26, 12.5, 12.5, "#3f6a84"); ellipse(0, -26, 20, 20, round(0, -26, 20, [0, rgb(lamp, .5 * p.lamp)], [1, rgb(lamp, 0)]));
      const heart = new Path2D(), s = 7.5 * beat, k = p.heart, n = 40;
      for (let i = 0; i <= n; ++i) {
        const a = i / n * TAU, hx = 16 * Math.sin(a) ** 3 / 16, hy = -(13 * Math.cos(a) - 5 * Math.cos(2 * a) - 2 * Math.cos(3 * a) - Math.cos(4 * a)) / 15;
        heart.lineTo(s * mix(Math.sin(a), hx, k), -26 + s * mix(-Math.cos(a), hy, k));
      }
      ctx.fillStyle = rgb(lamp.map(c => mix(c * .55, Math.min(255, c * 1.08), clamp(p.lamp, 0, 1)))); ctx.fill(heart);
    }
    box(-13, -64, 26, 12, 5, "#567f97");

    // The head turns on the neck. What is nearer to us moves further with yaw.
    ctx.save();
    ctx.translate(p.yaw * 3, -62 + p.pitch * 3);
    ctx.rotate(p.tilt);
    const X = p.yaw * 9, Y = -52 + p.pitch * 5;
    { // Antenna: it lags behind the head like a spring.
      const ax = -p.yaw * 6 - p.tilt * 40 - p.sway * .4, top = -124 - p.pitch * 3;
      ctx.beginPath(); ctx.moveTo(-p.yaw * 4, -100); ctx.quadraticCurveTo(-p.yaw * 5, -114, ax, top); ctx.strokeStyle = "#5d8ca6"; ctx.lineWidth = 5; ctx.lineCap = "round"; ctx.stroke();
      ellipse(ax, top - 4, 26, 26, round(ax, top - 4, 26, [0, rgb(lamp, .55 * p.lamp)], [1, rgb(lamp, 0)]));
      const lit = lamp.map(c => mix(c * .7, Math.min(255, c * 1.05), clamp(p.lamp, 0, 1)));
      ellipse(ax, top - 4, 9.5, 9.5, round(ax - 3, top - 7, 13, [0, "#fff"], [.35, rgb(lit)], [1, rgb(lit.map(c => c * .78))]));
    }
    for (const side of [-1, 1]) { // Ears: they glow with the child's voice.
      const x = side * 79 - p.yaw * 7, w = 9 + side * p.yaw * -3;
      if (p.ears > .02) for (const k of [1, 2]) {
        ctx.beginPath(); ctx.arc(x, -51, 14 + k * 8 * p.ears, side > 0 ? -.8 : Math.PI - .8, side > 0 ? .8 : Math.PI + .8);
        ctx.strokeStyle = rgb(GREEN, .75 * p.ears / k); ctx.lineWidth = 3; ctx.stroke();
      }
      box(x - w, -73, w * 2, 44, 8, steel(-73, -29));
      box(x - w * .45, -64, w * .9, 26, 4, rgb([63, 106, 132].map((c, i) => mix(c, GREEN[i], p.ears))));
    }
    box(-77, -105, 154, 108, 42, steel(-105, 3));
    box(-77, -105, 154, 108, 42, round(-34 - X, -92, 88, [0, "rgba(255,255,255,.6)"], [.5, "rgba(255,255,255,.12)"], [1, "rgba(255,255,255,0)"]));
    box(-64 + X * .6, -93 + p.pitch * 3, 128, 84, 31, "#4a7c98");
    box(-61 + X * .6, -90 + p.pitch * 3, 122, 78, 28, down(-90, -12, [0, "#1c3347"], [1, "#2c4b63"]));

    ctx.save();
    ctx.beginPath(); ctx.roundRect(-61 + X * .6, -90 + p.pitch * 3, 122, 78, 28); ctx.clip();
    for (const side of [-1, 1]) if (p.blush > .02) {
      const x = X * 1.6 + side * 45, y = Y + 21;
      ellipse(x, y, 13, 9, round(x, y, 13, [0, rgb(PINK, .75 * p.blush)], [1, rgb(PINK, 0)]));
    }
    const blink = still ? 0 : clamp(1 - Math.abs(t % 4.7 - 4.55) / .09, 0, 1);
    for (const side of [-1, 1]) {
      const scale = p.size * (1 + side * p.wink), w = 13.5 * scale * (1 + side * p.yaw * .12), h = 18 * scale;
      const x = X * 1.6 + side * 30 + p.gx * 8, y = Y - 4 + p.gy * 8, plain = (1 - p.star) * (1 - p.spiral);
      const lid = Math.max(p.lid, blink);
      if (plain > .02) { // A rounded block, cut by the lids; a shut eye stays a line.
        const eye = new Path2D(), N = 22, top = [], bottom = [];
        for (let i = 0; i <= N; ++i) {
          const u = -Math.cos(i / N * Math.PI), edge = h * (1 - Math.abs(u) ** 3.2) ** (1 / 2.4), inner = -u * side;
          let a = Math.max(-edge, Math.min(-h + 2 * h * lid - p.slant * h * (.55 * inner - .15), h * .45) - 4 * lid * u * u), b = Math.min(edge, h - 2 * h * p.low * (1 - .55 * u * u) + h * .12 * p.low);
          const middle = lid > p.low ? a : b;
          if (b - a < 3.4) { a = middle - 1.7; b = middle + 1.7; }
          top.push([x + u * w, y + a]); bottom.unshift([x + u * w, y + b]);
        }
        [...top, ...bottom].forEach(q => eye.lineTo(...q)); eye.closePath();
        lit(eye, plain);
      }
      if (p.star > .02) {
        const star = new Path2D(), r = 19 * p.star * (still ? 1 : 1 + .08 * Math.sin(t * 9 + side)), turn = still ? 0 : .12 * Math.sin(t * 5);
        for (let i = 0; i < 10; ++i) { const a = i * Math.PI / 5 - Math.PI / 2 + turn, k = i % 2 ? r * .52 : r; star.lineTo(x + k * Math.cos(a), y + k * Math.sin(a)); }
        star.closePath(); lit(star, p.star, [255, 224, 130]);
      }
      if (p.spiral > .02) {
        ctx.beginPath();
        for (let i = 0; i <= 60; ++i) { const a = i / 60 * 2.4 * TAU + t * 7 * side, k = 17 * i / 60; ctx.lineTo(x + k * Math.cos(a), y + k * Math.sin(a)); }
        ctx.strokeStyle = rgb(led, p.spiral); ctx.lineWidth = 3.4; ctx.lineCap = "round"; ctx.stroke();
      }
      if (p.tear > .05 && side > 0) {
        const fall = still ? .3 : t * .45 % 1, drop = new Path2D(), dy = y + 17 + 22 * fall, r = 4.2;
        drop.moveTo(x + 5, dy - r * 2.1); drop.quadraticCurveTo(x + 5 + r * 1.5, dy, x + 5, dy + r); drop.quadraticCurveTo(x + 5 - r * 1.5, dy, x + 5, dy - r * 2.1);
        lit(drop, p.tear * Math.sin(Math.PI * Math.min(1, fall + .12)), BLUE);
      }
    }
    { // The mouth: one line that opens. Its corners follow the feeling.
      const x = X * 1.7 + p.gx * 4, y = Y + 25, w = mix(9, 17, p.wide) + 4 * Math.max(0, p.smile) * (1 - p.open), deep = 17 * p.open, N = 18, top = [], bottom = [];
      for (let i = 0; i <= N; ++i) {
        const u = i / N * 2 - 1, line = -p.smile * 7 * (u * u - .4), gap = Math.sqrt(Math.max(0, 1 - u * u));
        top.push([x + u * w, y + line - 1.7 - deep * .35 * gap * (1 - .7 * Math.max(0, p.smile))]); bottom.unshift([x + u * w, y + line + 1.7 + deep * .75 * gap]);
      }
      const mouth = new Path2D(); [...top, ...bottom].forEach(q => mouth.lineTo(...q)); mouth.closePath();
      lit(mouth, 1);
      if (deep > 5) { ctx.save(); ctx.clip(mouth); ellipse(x, y + deep * .85, w * .6, deep * .42, rgb(PINK, .85)); ctx.restore(); }
    }
    for (let i = 0; i < 3 && p.dots > .02; ++i) ellipse(X * 1.6 - 46 + i * 9, Y + 25, 2.8, 2.8, rgb(BLUE, p.dots * (still ? .8 : .3 + .7 * Math.max(0, Math.sin(t * 5 - i * .9)))));
    ctx.globalAlpha = .1; ctx.fillStyle = "#fff"; // The glass.
    ctx.beginPath(); ctx.moveTo(-50 - X, -95); ctx.lineTo(-14 - X, -95); ctx.lineTo(-52 - X, -5); ctx.lineTo(-88 - X, -5); ctx.fill();
    ctx.restore();
    ctx.restore();

    // Arms, in front of the head: a bent tube and a mitten.
    for (const side of [-1, 1]) {
      const turn = side < 0 ? p.left : p.right, sx = side * 34, sy = -45;
      let hx = sx + side * (49 * Math.sin(turn) + 30 * clamp(turn - 1.6, 0, 1)), hy = sy + 40 * Math.cos(turn) + (turn > 1.6 ? -9 : 4);
      if (side > 0) { hx = mix(hx, 25, p.chin); hy = mix(hy, -62, p.chin); }
      hx = mix(hx, side * 27 + p.yaw * 8, p.reach); hy = mix(hy, -118 + p.pitch * 4, p.reach);
      const bend = 12 + 26 * p.reach + 16 * (side > 0 ? p.chin : 0), ex = (sx + hx) / 2 + side * bend, ey = (sy + hy) / 2 + 7;
      ctx.lineCap = "round";
      for (const [w, c] of [[10, "#4f7d96"], [5, "#83b4cc"]]) { ctx.beginPath(); ctx.moveTo(sx, sy); ctx.quadraticCurveTo(ex, ey, hx, hy); ctx.strokeStyle = c; ctx.lineWidth = w; ctx.stroke(); }
      const a = Math.atan2(hy - ey, hx - ex), grow = 1 + .5 * p.reach, r = 12.5 * grow;
      ellipse(hx + r * .75 * Math.cos(a - side * 1.25), hy + r * .75 * Math.sin(a - side * 1.25), 5 * grow, 5 * grow, "#7fb3cc");
      ellipse(hx, hy, r, r * .92, round(hx - 4, hy - 5, r * 1.7, [0, "#e3f4fb"], [.45, "#93c6dd"], [1, "#5c91ad"]), a);
    }

    // What floats beside him.
    const float = (text, x, y, s, a, colour) => { ctx.font = `700 ${s}px system-ui, sans-serif`; ctx.fillStyle = rgb(colour, a); ctx.fillText(text, x, y); };
    for (let i = 0; i < 3; ++i) {
      const u = still ? (i + 1) / 4 : (t * .35 + i / 3) % 1, a = Math.sin(Math.PI * u);
      if (p.zzz > .02) float("z", 66 + 16 * u + 4 * Math.sin(u * 9), -128 - 42 * u, 11 + 9 * u, p.zzz * a, [72, 112, 145]);
      if (p.notes > .02) { const side = i % 2 ? -1 : 1; float(i % 2 ? "♪" : "♫", side * (88 + 8 * Math.sin(u * 8)) - 7, -88 - 62 * u, 19, p.notes * a, [72, 112, 145]); }
    }
    ctx.restore();
  }

  root.PipRobot = PipRobot;
  Object.assign(PipRobot, { pose, REST });
})(globalThis);
