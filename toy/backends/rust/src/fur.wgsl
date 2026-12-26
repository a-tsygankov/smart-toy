// Trumbo's layered coat: web/public/fur.js in WGSL. The coat is a stack of thin
// layers grown out of the skin, one instance each, the inner one first.

struct Scene {
  view: vec4f,       // rotation, tilt, centre, soft
  frame: vec4f,      // scale, floor, number of bones
  ground: vec4f,
  shape: vec4f,      // length, density, thickness, taper
  flow: vec4f,       // clump, curl, lean, layers
  mood: vec4f,       // puff, droop, ripple, tremble
  look: vec4f,       // shine, toon, time, glow
  ears: array<vec4f, 2>,
  ear_bones: vec4i,
  roots: array<vec4f, 12>,
  tips: array<vec4f, 12>,
}
@group(0) @binding(0) var<uniform> scene: Scene;
@group(0) @binding(1) var<storage, read> bones: array<vec4f>;
@group(0) @binding(2) var strands: texture_3d<f32>;
@group(0) @binding(3) var clumps: texture_3d<f32>;
@group(0) @binding(4) var tiling: sampler;

struct Skin {
  @location(0) pos: vec4i,
  @location(1) nor: vec4f,
  @location(2) tag: vec4u,   // bone, colour, length, size
}

fn bone(b: u32) -> mat4x3f {
  let i = b * 4u;
  return mat4x3f(bones[i].xyz, bones[i + 1u].xyz, bones[i + 2u].xyz, bones[i + 3u].xyz);
}

// The ears bend like cloth: the same arcs as bendEar in companion3d.hpp.
// v: place along and across, normal along and across.
fn arc(v: vec4f, start: f32, len: f32, degrees: f32) -> vec4f {
  if (v.x <= start || abs(degrees) < .05) { return v; }
  let k = radians(degrees) / len;
  let u = min(v.x - start, len * 1.15);
  let rest = v.x - start - u;
  let s = sin(k * u);
  let q = cos(k * u);
  return vec4f(start + s / k + rest * q - v.y * s, (1. - q) / k + rest * s + v.y * q, v.z * q - v.w * s, v.z * s + v.w * q);
}

struct Point { p: vec3f, n: vec3f }

fn bend(b: i32, at: Point) -> Point {
  let e4 = scene.ear_bones;
  var side = 0.;
  if (b == e4.x || b == e4.y) { side = 1.; } else if (b == e4.z || b == e4.w) { side = -1.; }
  if (side == 0.) { return at; }
  let e = scene.ears[select(1, 0, side > 0.)];
  let a = at.p * 100.;
  let n = at.n;
  let lift = arc(vec4f(a.z * 1.26, -side * a.x * 1.26, n.z, -side * n.x), 4., 46., e.z);
  let fold = arc(vec4f(-lift.x, lift.y, -lift.z, lift.w), 2., 44., -e.y);
  let curl = arc(vec4f(-a.y * 1.26 * (1. + e.w), fold.y, -n.y, fold.w), 8. + 52. * e.w, 68. - 40. * e.w, e.x);
  return Point(vec3f(-side * curl.y, -curl.x, -fold.x) * .01, vec3f(-side * curl.w, -curl.z, -fold.z));
}

fn turn_normal(m: mat4x3f, n: vec3f) -> vec3f {
  return normalize(m[0] * n.x / dot(m[0], m[0]) + m[1] * n.y / dot(m[1], m[1]) + m[2] * n.z / dot(m[2], m[2]));
}

fn seen(v: vec3f) -> vec3f {
  let c = cos(scene.view.x);
  let s = sin(scene.view.x);
  let t = cos(scene.view.y);
  let q = sin(scene.view.y);
  let p = vec3f(v.x * c + v.z * s, v.y, v.z * c - v.x * s);
  return vec3f(p.x, p.y * t - p.z * q, p.z * t + p.y * q);
}

// Depth is 0..1 here and -1..1 in WebGL.
fn project(v: vec3f) -> vec4f {
  let p = seen(v - vec3f(0., scene.view.z, 0.));
  return vec4f(p.xy * scene.frame.xy, .5 - p.z * .15, 1.);
}

const LIGHT = vec3f(-.45, .75, .8);

struct Back { @builtin(position) at: vec4f, @location(0) p: vec2f }

@vertex fn back_vs(@builtin(vertex_index) i: u32) -> Back {
  let p = vec2f(select(-1., 3., i == 1u), select(-1., 3., i == 2u));
  return Back(vec4f(p, .9995, 1.), p);
}

@fragment fn back_fs(v: Back) -> @location(0) vec4f {
  let p = v.p / scene.frame.xy;
  let s = (p - vec2f(0., scene.frame.z)) / vec2f(.86, .13);
  let k = 1. - .30 * exp(-1.6 * dot(s, s)) - .05 * dot(p, p) * .3;
  return vec4f(scene.ground.rgb * k, 1.);
}

struct Solid {
  @builtin(position) at: vec4f,
  @location(0) n: vec3f,
  @location(1) c: vec3f,
  @location(2) open_gloss_fur: vec3f,
}

@vertex fn solid_vs(v: Skin) -> Solid {
  let b = v.tag.x;
  let c = v.tag.y;
  let a = bend(i32(b), Point(vec3f(v.pos.xyz) / 16384., v.nor.xyz));
  let m = bone(b);
  let bare = c >= 5u && c <= 7u;
  let gloss = select(select(0., .6, c == 2u), 1., bare);
  let fur = select(0., 1., v.tag.z > 0u && scene.flow.w > 0.);
  let open = select(max(v.nor.w, 0.), 1., bare);
  return Solid(project(m * vec4f(a.p, 1.)), seen(turn_normal(m, a.n)), scene.roots[c].rgb, vec3f(open, gloss, fur));
}

@fragment fn solid_fs(v: Solid) -> @location(0) vec4f {
  let n = normalize(v.n);
  let l = normalize(LIGHT);
  let h = normalize(l + vec3f(0., 0., 1.));
  let d = max(0., dot(n, l) * .6 + .4);
  let open = min(1., .42 + .62 * v.open_gloss_fur.x);
  let fur = v.open_gloss_fur.z;
  var c = v.c * (.36 + .72 * d) * open * mix(1., .5, fur);
  c += v.open_gloss_fur.y * pow(max(0., dot(n, h)), 70.) * .9 + (1. - fur) * .05 * pow(1. - clamp(n.z, 0., 1.), 3.);
  return vec4f(pow(c, vec3f(1. / 1.12)), 1.);
}

struct Shell {
  @builtin(position) at: vec4f,
  @location(0) rest: vec3f,
  @location(1) n: vec3f,
  @location(2) t: vec3f,
  @location(3) height_open: vec2f,
  @location(4) @interpolate(flat) root: vec3f,
  @location(5) @interpolate(flat) tip: vec3f,
}

@vertex fn shell_vs(v: Skin, @builtin(instance_index) layer: u32) -> Shell {
  let b = v.tag.x;
  let c = v.tag.y;
  let rest = vec3f(v.pos.xyz) / 16384.;
  let a = bend(i32(b), Point(rest, v.nor.xyz));
  let m = bone(b);
  let old = bone(b + u32(scene.frame.w));
  let at = m * vec4f(a.p, 1.);
  let was = old * vec4f(a.p, 1.);
  let n = turn_normal(m, a.n);
  let h = f32(layer + 1u) / scene.flow.w;
  let part = f32(v.tag.z) / 255.;
  let time = scene.look.z;
  let mood = scene.mood;
  // A wave of raised hair runs up the body.
  let wave = mood.z * pow(.5 + .5 * sin(at.y * 7. - time * 5.), 3.);
  let up = clamp(mood.x + wave, 0., 1.);
  let len = scene.shape.x * part * (1. + .35 * up);
  var groom = vec3f(0., -1., -.25);
  groom -= n * dot(groom, n);
  let lean = scene.flow.z * (1. - .9 * up) + mood.y;
  var side = groom * lean + vec3f(0., -1., 0.) * mood.y * .5;
  side += clamp((was - at) * (1.6 / max(.03, scene.shape.x)), vec3f(-1.3), vec3f(1.3)) * (.4 + scene.shape.x * 5.);
  side += mood.w * .35 * vec3f(sin(time * 75. + at.y * 30.), 0., sin(time * 68. + at.x * 30.));
  side -= n * min(0., dot(side, n));
  // A hair keeps its length: what leans over does not also stand up.
  let tip = normalize(n + side) * len;
  let offset = mix(n * len, tip, h) * h + n * .0015;
  var o: Shell;
  o.at = project(at + offset);
  if (part < .02) { o.at = vec4f(2., 2., 2., 1.); }
  o.rest = (rest * f32(v.tag.w) * .01 + vec3f(f32(b) * .37, f32(b) * .11, 0.)) * scene.shape.y;
  o.n = seen(n);
  o.t = seen(normalize(mix(n, normalize(n + side * 2.), h)));
  o.height_open = vec2f(h, max(v.nor.w, 0.));
  o.root = scene.roots[c].rgb;
  o.tip = scene.tips[c].rgb;
  return o;
}

@fragment fn shell_fs(v: Shell) -> @location(0) vec4f {
  let h = v.height_open.x;
  let soft = scene.view.w;
  let lock = textureSample(clumps, tiling, v.rest / 32.);
  var q = v.rest + (lock.xyz - .5) * 4. * scene.flow.x * h * h;
  let a = h * 9. + lock.w * 12.;
  q += scene.flow.y * (.3 + h) * vec3f(sin(a), cos(a), sin(a + 2.));
  let s = textureSample(strands, tiling, q / 16.).xy;
  let edge = max(fwidth(s.x), .03);
  // Hairs too fine for the picture blend into an even coat instead of glittering.
  let far = .85 * smoothstep(.45, 1.2, length(fwidth(v.rest)));
  let own = mix(s.y, .5, far);
  let height = mix(.55, 1., own) * mix(1., .7 + .6 * lock.w, min(1., scene.flow.x * 1.5));
  let left = 1. - h / height;
  if (left <= 0.) { discard; }
  let r = scene.shape.z * pow(max(left, 0.), scene.shape.w);
  let cover = mix(1. - smoothstep(-edge, edge, s.x - r), min(1., r * r * 2.6), far);
  if (cover < .06) { discard; }
  let t = normalize(v.t);
  let n = normalize(v.n);
  let l = normalize(LIGHT);
  let tl = dot(t, l);
  let te = t.z;
  let around = sqrt(max(0., 1. - tl * tl));
  let d = max(0., dot(n, l) * .55 + .45);
  let open = min(1., .42 + .62 * v.height_open.y);
  let deep = mix(.36 + .5 * soft, 1., smoothstep(0., .8, h));  // roots sit in the shade of the coat
  var c = mix(v.root, v.tip, smoothstep(.35, 1., h) * (1. - .55 * soft)) * (.82 + .36 * mix(own, .5, soft));
  c *= (.36 + .74 * d * mix(1., around, .4)) * deep * open * 1.12;
  let shine = pow(max(0., around * sqrt(max(0., 1. - te * te)) - tl * te), 28.);
  c += scene.look.x * shine * h * d * mix(vec3f(1.), v.tip, .5);
  c += scene.look.w * pow(1. - clamp(n.z, 0., 1.), 2.5) * h * (v.tip * .5 + .25) * open;  // light through the tips at the outline
  return vec4f(pow(c, vec3f(1. / 1.12)), cover);
}
