//! Paints the window on the processor, for a computer with no graphics chip.
//!
//! Windows and Linux imitate a missing chip, and draw every point of the
//! window again for each picture. Here only what changed is drawn: while the
//! toy just sits there, that is the toy.

use std::collections::{HashMap, HashSet};

use eframe::egui::epaint::{ClippedShape, Mesh, Primitive, Vertex, textures::TexturesDelta};
use eframe::egui::{Color32, Context, FullOutput, Rect, Shape, TextureId};

/// A smoothed edge reaches a little out of its shape.
const EDGE: f32 = 2.0;
/// More separate places than this are drawn as one.
const PLACES: usize = 16;

/// A part of the window in its own points: right and bottom are outside.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct Area {
    pub left: usize,
    pub top: usize,
    pub right: usize,
    pub bottom: usize,
}

impl Area {
    fn new(rect: Rect, size: [usize; 2]) -> Self {
        // `as` stops at zero and at the largest number, and makes NaN zero.
        Self {
            left: (rect.min.x as usize).min(size[0]),
            top: (rect.min.y as usize).min(size[1]),
            right: (rect.max.x as usize).min(size[0]),
            bottom: (rect.max.y as usize).min(size[1]),
        }
    }

    fn is_empty(self) -> bool {
        self.left >= self.right || self.top >= self.bottom
    }

    fn both(self, other: Self) -> Self {
        Self {
            left: self.left.max(other.left),
            top: self.top.max(other.top),
            right: self.right.min(other.right),
            bottom: self.bottom.min(other.bottom),
        }
    }

    fn around(self, other: Self) -> Self {
        Self {
            left: self.left.min(other.left),
            top: self.top.min(other.top),
            right: self.right.max(other.right),
            bottom: self.bottom.max(other.bottom),
        }
    }
}

struct Texture {
    size: [usize; 2],
    points: Vec<Color32>,
}

/// The window's picture, and what it was made of.
#[derive(Default)]
pub struct Canvas {
    size: [usize; 2],
    /// Rows from the top; blue is the lowest byte, the highest is not used.
    points: Vec<u32>,
    textures: HashMap<TextureId, Texture>,
    shapes: Vec<ClippedShape>,
    scale: f32,
}

impl Canvas {
    #[cfg(windows)]
    pub fn size(&self) -> [usize; 2] {
        self.size
    }

    pub fn points(&self) -> &[u32] {
        &self.points
    }

    /// Brings the picture up to date; returns the parts that changed.
    pub fn paint(&mut self, ctx: &Context, output: FullOutput, size: [usize; 2]) -> Vec<Area> {
        let FullOutput {
            mut textures_delta,
            shapes,
            pixels_per_point: scale,
            ..
        } = output;
        let mut all = size != self.size || (scale - self.scale).abs() > f32::EPSILON;
        if size != self.size {
            self.points = vec![0; size[0] * size[1]];
        }
        (self.size, self.scale) = (size, scale);
        let changed = self.take_textures(&textures_delta);
        // The letters moved inside their texture.
        all |= changed.contains(&TextureId::default());

        let places: Vec<Area> = shapes.iter().map(|s| self.place(s)).collect();
        let areas = if all {
            vec![Area {
                left: 0,
                top: 0,
                right: size[0],
                bottom: size[1],
            }]
        } else {
            self.differences(&shapes, &places, &changed)
        };
        let areas: Vec<Area> = areas.into_iter().filter(|a| !a.is_empty()).collect();
        if !areas.is_empty() {
            let touched = shapes
                .iter()
                .zip(&places)
                .filter(|(_, p)| areas.iter().any(|a| !a.both(**p).is_empty()))
                .map(|(s, _)| s.clone())
                .collect();
            let primitives = ctx.tessellate(touched, scale);
            for area in &areas {
                self.fill(*area, 0);
                for p in &primitives {
                    let clip = p.clip_rect * scale;
                    let clip = Rect::from_min_max(clip.min.round(), clip.max.round());
                    let clip = Area::new(clip, size).both(*area);
                    match &p.primitive {
                        Primitive::Mesh(mesh) => self.mesh(mesh, clip, scale),
                        Primitive::Clear(rect) => {
                            self.fill(Area::new(*rect * scale, size).both(clip), 0);
                        }
                        // Only the fur is drawn that way, and it needs a chip.
                        Primitive::Callback(_) => {}
                    }
                }
            }
        }
        self.shapes = shapes;
        for id in &textures_delta.free {
            self.textures.remove(id);
        }
        // egui checks that nothing was forgotten.
        textures_delta.clear();
        areas
    }

    /// Returns the textures that are new as a whole.
    fn take_textures(&mut self, delta: &TexturesDelta) -> HashSet<TextureId> {
        let mut whole = HashSet::new();
        for (id, deltas) in &delta.set {
            for d in deltas {
                let eframe::egui::ImageData::Color(image) = &d.image;
                if let Some([x, y]) = d.pos {
                    let Some(t) = self.textures.get_mut(id) else {
                        continue;
                    };
                    let rows = image.pixels().chunks_exact(image.resolution()[0].max(1));
                    for (row, new) in rows.enumerate() {
                        let at = (y + row) * t.size[0] + x;
                        t.points[at..at + new.len()].copy_from_slice(new);
                    }
                } else {
                    let points = image.pixels().to_vec();
                    let size = image.resolution();
                    self.textures.insert(*id, Texture { size, points });
                    whole.insert(*id);
                }
            }
        }
        whole
    }

    /// Where a shape can leave a mark.
    fn place(&self, s: &ClippedShape) -> Area {
        let bounds = s.transform_after_tessellation * s.shape.visual_bounding_rect();
        let rect = bounds.expand(EDGE).intersect(s.clip_rect.expand(1.0));
        if !rect.is_positive() {
            return Area::new(Rect::ZERO, self.size);
        }
        let rect = rect * self.scale;
        Area::new(
            Rect::from_min_max(rect.min.floor(), rect.max.ceil()),
            self.size,
        )
    }

    fn differences(
        &self,
        shapes: &[ClippedShape],
        places: &[Area],
        textures: &HashSet<TextureId>,
    ) -> Vec<Area> {
        let mut areas = Vec::new();
        let old = &self.shapes;
        // Something may have come or gone in the middle.
        let start = old.iter().zip(shapes).take_while(|(a, b)| a == b).count();
        let end = old[start..]
            .iter()
            .rev()
            .zip(shapes[start..].iter().rev())
            .take_while(|(a, b)| a == b)
            .count();
        let (old, new) = (&old[start..old.len() - end], start..shapes.len() - end);
        let same_number = old.len() == new.len();
        for (i, was) in old.iter().enumerate() {
            if !same_number || *was != shapes[start + i] {
                areas.push(self.place(was));
            }
        }
        for (i, shape) in shapes.iter().enumerate() {
            let is_new = new.contains(&i) && !(same_number && old[i - start] == *shape);
            if is_new || uses(&shape.shape, textures) {
                areas.push(places[i]);
            }
        }
        areas.retain(|a| !a.is_empty());
        merge(areas)
    }

    fn fill(&mut self, area: Area, color: u32) {
        if area.is_empty() {
            return;
        }
        for y in area.top..area.bottom {
            let row = y * self.size[0];
            self.points[row + area.left..row + area.right].fill(color);
        }
    }

    fn mesh(&mut self, mesh: &Mesh, clip: Area, scale: f32) {
        let Some(texture) = self.textures.get(&mesh.texture_id) else {
            return;
        };
        if clip.is_empty() {
            return;
        }
        for corners in mesh.indices.as_chunks::<3>().0 {
            let corner = |i: usize| {
                let v = mesh.vertices[corners[i] as usize];
                Vertex {
                    pos: v.pos * scale,
                    ..v
                }
            };
            let corners = [corner(0), corner(1), corner(2)];
            triangle(&mut self.points, self.size[0], texture, corners, clip);
        }
    }
}

fn uses(shape: &Shape, textures: &HashSet<TextureId>) -> bool {
    match shape {
        Shape::Vec(shapes) => shapes.iter().any(|s| uses(s, textures)),
        shape => textures.contains(&shape.texture_id()),
    }
}

/// Joins the areas that overlap: no point is drawn twice.
fn merge(mut areas: Vec<Area>) -> Vec<Area> {
    let mut done: Vec<Area> = Vec::new();
    while let Some(mut area) = areas.pop() {
        // A grown area may reach others that were clear of it before.
        while let Some(i) = done.iter().position(|d| !d.both(area).is_empty()) {
            area = area.around(done.swap_remove(i));
        }
        done.push(area);
    }
    if done.len() > PLACES {
        let one = done.iter().copied().reduce(Area::around);
        done = one.into_iter().collect();
    }
    done
}

/// A value that changes evenly over a triangle.
#[derive(Clone, Copy)]
struct Slope {
    /// At the window's corner.
    zero: f32,
    x: f32,
    y: f32,
}

impl Slope {
    fn at(self, x: f32, y: f32) -> f32 {
        self.zero + self.x * x + self.y * y
    }
}

/// Fills the points whose middle is inside; triangles that share an edge
/// neither overlap nor leave a gap.
fn triangle(points: &mut [u32], width: usize, texture: &Texture, mut v: [Vertex; 3], clip: Area) {
    v.sort_by(|a, b| a.pos.y.total_cmp(&b.pos.y));
    let [a, b, c] = v;
    let (ab, ac) = (b.pos - a.pos, c.pos - a.pos);
    let double = ab.x * ac.y - ac.x * ab.y;
    if double == 0.0 || !double.is_finite() {
        return;
    }
    let slope = |fa: f32, fb: f32, fc: f32| {
        let (fb, fc) = (fb - fa, fc - fa);
        let x = (fb * ac.y - fc * ab.y) / double;
        let y = (fc * ab.x - fb * ac.x) / double;
        Slope {
            zero: fa - x * a.pos.x - y * a.pos.y,
            x,
            y,
        }
    };
    let one_color = a.color == b.color && b.color == c.color;
    let one_place = a.uv == b.uv && b.uv == c.uv;
    let [w, h] = texture.size.map(|n| n as f32);
    let u = slope(a.uv.x * w - 0.5, b.uv.x * w - 0.5, c.uv.x * w - 0.5);
    let t = slope(a.uv.y * h - 0.5, b.uv.y * h - 0.5, c.uv.y * h - 0.5);
    let shades: [Slope; 4] = std::array::from_fn(|i| {
        let [a, b, c] = [a, b, c].map(|v| f32::from(v.color.to_array()[i]));
        slope(a, b, c)
    });
    let flat = one_place.then(|| sample(texture, fixed(a.uv.x * w - 0.5), fixed(a.uv.y * h - 0.5)));

    // The same two ends in the same order give both neighbours one edge.
    let edge = |from: Vertex, to: Vertex, y: f32| {
        from.pos.x + (y - from.pos.y) / (to.pos.y - from.pos.y) * (to.pos.x - from.pos.x)
    };
    let first = |x: f32| (x - 0.5).ceil().max(0.0) as usize;
    for y in first(a.pos.y).max(clip.top)..first(c.pos.y).min(clip.bottom) {
        let middle = y as f32 + 0.5;
        let long = edge(a, c, middle);
        let short = if middle < b.pos.y {
            edge(a, b, middle)
        } else {
            edge(b, c, middle)
        };
        let left = first(long.min(short)).max(clip.left);
        let right = first(long.max(short)).min(clip.right);
        if left >= right {
            continue;
        }
        let row = &mut points[y * width + left..y * width + right];
        let start = left as f32 + 0.5;
        let (mut tu, mut tv) = (fixed(u.at(start, middle)), fixed(t.at(start, middle)));
        let (du, dv) = (fixed(u.x), fixed(t.x));
        if one_color {
            if let Some(texel) = flat {
                let color = tint(texel, a.color);
                if color >> 24 == 255 {
                    row.fill(turned(color));
                } else if color != 0 {
                    row.iter_mut().for_each(|p| *p = over(color, *p));
                }
                continue;
            }
            for p in row {
                let color = tint(sample(texture, tu, tv), a.color);
                *p = over(color, *p);
                tu = tu.wrapping_add(du);
                tv = tv.wrapping_add(dv);
            }
        } else {
            let mut shade = shades.map(|s| s.at(start, middle));
            for p in row {
                let texel = flat.unwrap_or_else(|| sample(texture, tu, tv));
                // `as` keeps a rounding error at the edge inside 0..=255.
                let [r, g, b, a] = shade.map(|s| (s + 0.5) as u8);
                let color = tint(texel, Color32::from_rgba_premultiplied(r, g, b, a));
                *p = over(color, *p);
                tu = tu.wrapping_add(du);
                tv = tv.wrapping_add(dv);
                for (value, s) in shade.iter_mut().zip(&shades) {
                    *value += s.x;
                }
            }
        }
    }
}

/// 16 bits of whole points, 16 of parts.
fn fixed(x: f32) -> i32 {
    (x * 65536.0).round() as i32
}

/// Two colours in one number, each with room to be multiplied by 256.
const PAIR: u32 = 0x00ff_00ff;

/// The texture between its four nearest points: alpha is the highest byte.
#[inline]
fn sample(texture: &Texture, u: i32, v: i32) -> u32 {
    let [w, h] = texture.size;
    let near = |at: i32, n: usize| {
        let whole = at >> 16;
        let clamp = |i: i32| usize::try_from(i).unwrap_or(0).min(n - 1);
        (
            clamp(whole),
            clamp(whole + 1),
            ((at >> 8) & 255).unsigned_abs(),
        )
    };
    let ((x0, x1, fx), (y0, y1, fy)) = (near(u, w), near(v, h));
    let at = |x: usize, y: usize| u32::from_le_bytes(texture.points[y * w + x].to_array());
    let mix = |a: u32, b: u32, part: u32| {
        let low = (((a & PAIR) * (256 - part) + (b & PAIR) * part) >> 8) & PAIR;
        let high = ((a >> 8) & PAIR) * (256 - part) + ((b >> 8) & PAIR) * part;
        low | (high & !PAIR)
    };
    if fx == 0 && fy == 0 {
        return at(x0, y0);
    }
    mix(
        mix(at(x0, y0), at(x1, y0), fx),
        mix(at(x0, y1), at(x1, y1), fx),
        fy,
    )
}

/// `a * b / 255`, rounded.
#[inline]
fn part(a: u32, b: u32) -> u32 {
    let x = a * b + 128;
    (x + (x >> 8)) >> 8
}

#[inline]
fn tint(texel: u32, color: Color32) -> u32 {
    if color == Color32::WHITE {
        return texel;
    }
    let (t, c) = (texel.to_le_bytes(), color.to_array());
    u32::from_le_bytes(std::array::from_fn(|i| {
        part(u32::from(t[i]), u32::from(c[i])) as u8
    }))
}

/// Red and blue change places for the window.
#[inline]
fn turned(color: u32) -> u32 {
    let [r, g, b, _] = color.to_le_bytes();
    u32::from_le_bytes([b, g, r, 0])
}

/// Lays a colour, already multiplied by its alpha, over a point of the window.
#[inline]
fn over(color: u32, under: u32) -> u32 {
    let clear = 255 - (color >> 24);
    let top = turned(color);
    if clear == 0 {
        return top;
    }
    let (t, u) = (top.to_le_bytes(), under.to_le_bytes());
    let mix = |i: usize| (u32::from(t[i]) + part(u32::from(u[i]), clear)).min(255) as u8;
    u32::from_le_bytes([mix(0), mix(1), mix(2), 0])
}

#[cfg(test)]
mod tests {
    use super::*;
    use eframe::egui::{self, ColorImage, Frame, RawInput, TextureHandle, TextureOptions, vec2};

    const SIZE: [usize; 2] = [400, 300];

    /// Everything the simulator's window is made of.
    fn draw(ui: &mut egui::Ui, picture: &TextureHandle, words: &str) {
        let shadow = egui::Shadow {
            offset: [0, 4],
            blur: 16,
            spread: 0,
            color: Color32::from_black_alpha(90),
        };
        // The test window of egui_kittest has a margin of its own.
        let whole = ui.ctx().content_rect();
        ui.set_clip_rect(whole);
        let ui = &mut ui.new_child(egui::UiBuilder::new().max_rect(whole));
        Frame::new()
            .fill(Color32::from_rgb(240, 236, 228))
            .show(ui, |ui| {
                ui.set_min_size(ui.available_size());
                ui.horizontal(|ui| {
                    let image = egui::Image::new((picture.id(), vec2(150.0, 150.0)));
                    ui.add(image.corner_radius(20.0));
                    Frame::window(ui.style()).shadow(shadow).show(ui, |ui| {
                        ui.set_max_width(150.0);
                        ui.heading(words);
                        ui.label("Привет! This stays as it is, in more than one line.");
                        let _ = ui.button("Press");
                    });
                });
                ui.painter().circle(
                    egui::pos2(80.0, 230.0),
                    30.0,
                    Color32::from_rgba_unmultiplied(200, 40, 40, 128),
                    egui::Stroke::new(3.0, Color32::DARK_BLUE),
                );
            });
    }

    fn colors(shift: u8) -> ColorImage {
        let points = (0..64 * 64).map(|i: usize| {
            let (x, y) = ((i % 64) as u8, (i / 64) as u8);
            Color32::from_rgb((x * 4).wrapping_add(shift), y * 4, 128)
        });
        ColorImage::new([64, 64], points.collect())
    }

    fn input() -> RawInput {
        let size = vec2(SIZE[0] as f32, SIZE[1] as f32);
        RawInput {
            screen_rect: Some(Rect::from_min_size(egui::Pos2::ZERO, size)),
            ..Default::default()
        }
    }

    #[test]
    fn it_looks_like_the_graphics_chip_drew_it() {
        let mut picture = None;
        let mut h = egui_kittest::Harness::builder()
            .with_size(vec2(SIZE[0] as f32, SIZE[1] as f32))
            .wgpu()
            .build_ui(|ui| {
                let picture = picture.get_or_insert_with(|| {
                    ui.ctx()
                        .load_texture("toy", colors(0), TextureOptions::LINEAR)
                });
                draw(ui, picture, "Hello");
            });
        h.run_steps(3);
        let chip = h.render().unwrap();

        let ctx = Context::default();
        ctx.set_theme(h.ctx.theme());
        let picture = ctx.load_texture("toy", colors(0), TextureOptions::LINEAR);
        let mut canvas = Canvas::default();
        for _ in 0..3 {
            let output = ctx.run_ui(input(), |ui| draw(ui, &picture, "Hello"));
            canvas.paint(&ctx, output, SIZE);
        }
        if let Some(dir) = std::env::var_os("TOY_PICTURES") {
            let bytes = canvas.points().iter().flat_map(|p| {
                let [b, g, r, _] = p.to_le_bytes();
                [r, g, b, 255]
            });
            let mut own = chip.clone();
            own.copy_from_slice(&bytes.collect::<Vec<u8>>());
            let dir = std::path::Path::new(&dir);
            own.save(dir.join("paint.png")).unwrap();
            chip.save(dir.join("paint-chip.png")).unwrap();
        }
        let mut far = 0;
        for (own, chip) in canvas.points().iter().zip(chip.pixels()) {
            let [b, g, r, _] = own.to_le_bytes();
            let apart = [r, g, b]
                .into_iter()
                .zip(chip.0)
                .map(|(a, b)| a.abs_diff(b));
            far += usize::from(apart.max().unwrap() > 12);
        }
        assert!(
            far < SIZE[0] * SIZE[1] / 500,
            "{far} points differ from the chip's"
        );
    }

    #[test]
    fn drawing_only_the_changes_gives_the_whole_picture() {
        let ctx = Context::default();
        let mut picture = ctx.load_texture("toy", colors(0), TextureOptions::LINEAR);
        let mut canvas = Canvas::default();
        let mut last = Vec::new();
        for step in 0..12u8 {
            // The picture moves, words change, a line comes and goes.
            if step % 3 != 0 {
                picture.set(colors(step * 9), TextureOptions::LINEAR);
            }
            let words = ["Hello", "Hello", "Good evening"][usize::from(step / 4)];
            let output = ctx.run_ui(input(), |ui| {
                draw(ui, &picture, words);
                if step == 6 {
                    ui.painter().debug_rect(
                        Rect::from_min_size(egui::pos2(200.0, 200.0), vec2(90.0, 40.0)),
                        Color32::RED,
                        "new",
                    );
                }
            });
            last = canvas.paint(&ctx, output, SIZE);
            let kept = canvas.points.clone();
            // The same shapes once more, from nothing.
            let output = FullOutput {
                shapes: canvas.shapes.clone(),
                pixels_per_point: canvas.scale,
                ..Default::default()
            };
            canvas.scale = 0.0;
            canvas.points.fill(0x0012_3456);
            canvas.paint(&ctx, output, SIZE);
            assert!(kept == canvas.points, "step {step} left something old");
        }
        let drawn: usize = last
            .iter()
            .map(|a| (a.right - a.left) * (a.bottom - a.top))
            .sum();
        assert!(
            (150 * 150..200 * 200).contains(&drawn),
            "only the toy's picture changed, not {drawn} points: {last:?}"
        );
    }
}
