//! How the window looks: the colours, icons and controls of the other
//! simulators (`sim-ui/src/sim-ui.css`, `dom.ts`), drawn with egui.

use crate::hints;
use std::collections::HashMap;
use std::sync::{Arc, LazyLock};

use eframe::egui::{
    self, Align, Align2, Color32, ComboBox, CornerRadius, CursorIcon, FontData, FontDefinitions,
    FontFamily, Galley, Layout, Painter, Pos2, Rect, Response, RichText, Role, Sense, Shape,
    Stroke, StrokeKind, TextStyle, TextWrapMode, Theme, Ui, Vec2, WidgetInfo, WidgetText, pos2,
    vec2,
};

/// The font of macOS; elsewhere egui's own is used.
const FONT: &str = "/System/Library/Fonts/SFNS.ttf";
/// Has the symbols egui's own font lacks, such as "▶". Only on Windows.
const SYMBOLS: &str = r"C:\Windows\Fonts\seguisym.ttf";

pub struct Look {
    pub bg: Color32,
    pub surface: Color32,
    pub sunk: Color32,
    pub ink: Color32,
    pub dim: Color32,
    pub line: Color32,
    pub accent: Color32,
    pub on_accent: Color32,
    pub live: Color32,
    pub on_live: Color32,
    pub ok: Color32,
    pub warn: Color32,
    pub idle: Color32,
}

const fn hex(c: u32) -> Color32 {
    Color32::from_rgb((c >> 16) as u8, (c >> 8) as u8, c as u8)
}

static LIGHT: Look = Look {
    bg: hex(0xe6efed),
    surface: hex(0xffffff),
    sunk: hex(0xf2f7f6),
    ink: hex(0x12302e),
    dim: hex(0x4f6d6a),
    line: hex(0xc6d8d5),
    accent: hex(0x0f6b66),
    on_accent: hex(0xffffff),
    live: hex(0xc5352b),
    on_live: hex(0xffffff),
    ok: hex(0x1e8a55),
    warn: hex(0xa86200),
    idle: hex(0x8aa19e),
};
static DARK: Look = Look {
    bg: hex(0x0d1a1a),
    surface: hex(0x172727),
    sunk: hex(0x112020),
    ink: hex(0xe3f0ee),
    dim: hex(0x97b1ae),
    line: hex(0x2b4443),
    accent: hex(0x54c4b9),
    on_accent: hex(0x06211f),
    live: hex(0xff7a6b),
    on_live: hex(0x2b0703),
    ok: hex(0x4fd08c),
    warn: hex(0xf0b04a),
    idle: hex(0x6d8785),
};

impl Look {
    #[must_use]
    pub fn of(ui: &Ui) -> &'static Self {
        if ui.visuals().dark_mode {
            &DARK
        } else {
            &LIGHT
        }
    }
}

/// How well something is.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Level {
    Ok,
    Warn,
    Bad,
    Active,
    Idle,
}

impl Level {
    fn colour(self, look: &Look) -> Color32 {
        match self {
            Self::Ok => look.ok,
            Self::Warn => look.warn,
            Self::Bad | Self::Active => look.live,
            Self::Idle => look.idle,
        }
    }
}

/// Sets the font, sizes and colours of everything egui draws itself.
pub fn dress(ctx: &egui::Context) {
    let mut fonts = FontDefinitions::default();
    for (name, file, first) in [("system", FONT, true), ("symbols", SYMBOLS, false)] {
        let Ok(font) = std::fs::read(file) else {
            continue;
        };
        fonts
            .font_data
            .insert(name.into(), Arc::new(FontData::from_owned(font)));
        let family = fonts.families.entry(FontFamily::Proportional).or_default();
        let place = if first { 0 } else { family.len() };
        family.insert(place, name.into());
    }
    ctx.set_fonts(fonts);
    for (theme, look) in [(Theme::Light, &LIGHT), (Theme::Dark, &DARK)] {
        ctx.style_mut_of(theme, |s| {
            for (style, size) in [
                (TextStyle::Body, 15.0),
                (TextStyle::Button, 15.0),
                (TextStyle::Small, 13.0),
            ] {
                if let Some(font) = s.text_styles.get_mut(&style) {
                    font.size = size;
                }
            }
            s.spacing.item_spacing = vec2(8.0, 8.0);
            s.spacing.button_padding = vec2(14.0, 8.0);
            s.spacing.interact_size.y = 36.0;
            s.spacing.icon_width = 20.0;
            s.spacing.icon_width_inner = 12.0;
            s.interaction.selectable_labels = false;
            let v = &mut s.visuals;
            v.panel_fill = look.bg;
            v.window_fill = look.surface;
            v.window_stroke = Stroke::new(1.0, look.line);
            v.window_corner_radius = CornerRadius::same(14);
            v.menu_corner_radius = CornerRadius::same(12);
            v.extreme_bg_color = look.sunk;
            v.override_text_color = Some(look.ink);
            v.weak_text_color = Some(look.dim);
            v.selection.bg_fill = look.accent;
            v.selection.stroke = Stroke::new(1.0, look.on_accent);
            v.slider_trailing_fill = true;
            v.hyperlink_color = look.accent;
            for (w, edge) in [
                (&mut v.widgets.noninteractive, look.line),
                (&mut v.widgets.inactive, look.line),
                (&mut v.widgets.hovered, look.accent),
                (&mut v.widgets.active, look.accent),
                (&mut v.widgets.open, look.accent),
            ] {
                w.corner_radius = CornerRadius::same(10);
                w.bg_fill = look.sunk;
                w.weak_bg_fill = look.sunk;
                w.bg_stroke = Stroke::new(1.0, edge);
                w.fg_stroke = Stroke::new(1.5, look.ink);
                w.expansion = 0.0;
            }
        });
    }
}

#[must_use]
pub fn bold(text: impl Into<String>) -> RichText {
    RichText::new(text).variation(b"wght", 700.0)
}

/// Words laid out in one line, cut short with dots when there is no room.
fn words(ui: &Ui, text: RichText, size: f32, colour: Color32, width: f32) -> Arc<Galley> {
    WidgetText::from(text.size(size).color(colour)).into_galley(
        ui,
        Some(TextWrapMode::Truncate),
        width,
        TextStyle::Body,
    )
}

fn put(painter: &Painter, at: Pos2, align: Align2, galley: Arc<Galley>) {
    let rect = align.anchor_size(at, galley.size());
    painter.galley(rect.min, galley, Color32::PLACEHOLDER);
}

#[rustfmt::skip]
const ICONS: [(&str, &str); 15] = [
    ("mic", "M12 3a3 3 0 0 0-3 3v5a3 3 0 0 0 6 0V6a3 3 0 0 0-3-3ZM5.5 11a6.5 6.5 0 0 0 13 0M12 17.5V21M9 21h6"),
    ("mic off", "M9 9v2a3 3 0 0 0 4.6 2.5M15 11V6a3 3 0 0 0-5.7-1.3M5.5 11a6.5 6.5 0 0 0 10.2 5.3M18.5 11a6.4 6.4 0 0 1-.6 2.7M12 17.5V21M9 21h6M4 4l16 16"),
    ("stop", "M7 6h10a1 1 0 0 1 1 1v10a1 1 0 0 1-1 1H7a1 1 0 0 1-1-1V7a1 1 0 0 1 1-1Z"),
    ("restart", "M4 12a8 8 0 1 0 2.6-5.9M4 4v4.5h4.5"),
    ("flag", "M6 21V4M6 5c4-2.5 7 2 12-.5v9C13 16 10 11.5 6 14"),
    ("gear", "M4 7h9M17 7h3M4 17h3M11 17h9M15 4.5v5M9 14.5v5"),
    ("help", "M9 9.2a3 3 0 1 1 4.3 2.7c-.9.5-1.3 1-1.3 2.1M12 17.5v.1M12 21a9 9 0 1 0 0-18 9 9 0 0 0 0 18Z"),
    ("close", "M6 6l12 12M18 6 6 18"),
    ("send", "M5 12h13M12.5 6l6 6-6 6"),
    ("up", "M6 15l6-6 6 6"),
    ("down", "M6 9l6 6 6-6"),
    ("larger", "M14 4h6v6M20 4l-7 7M10 20H4v-6M4 20l7-7"),
    ("smaller", "M20 10h-6V4M14 10l6-6M4 14h6v6M10 14l-6 6"),
    ("compare", "M4 5h7v14H4ZM13 5h7v14h-7M6.5 9h2M6.5 12h2M15.5 9h2M15.5 15h2"),
    ("memory", "M12 7c-2-1.7-5-2-8-1.5v12c3-.5 6-.2 8 1.5 2-1.7 5-2 8-1.5v-12c-3-.5-6-.2-8 1.5ZM12 7v12"),
];

type Strokes = Vec<Vec<[f32; 2]>>;

/// The icons as lines on a square of 24.
static LINES: LazyLock<HashMap<&str, Strokes>> = LazyLock::new(|| {
    ICONS
        .iter()
        .map(|(name, path)| (*name, flatten(path)))
        .collect()
});

fn flatten(path: &str) -> Strokes {
    let mut lines = Strokes::new();
    let path = kurbo::BezPath::from_svg(path).unwrap_or_default();
    kurbo::flatten(path, 0.05, |el| match el {
        kurbo::PathEl::MoveTo(p) => lines.push(vec![[p.x as f32, p.y as f32]]),
        kurbo::PathEl::LineTo(p) => {
            if let Some(line) = lines.last_mut() {
                line.push([p.x as f32, p.y as f32]);
            }
        }
        kurbo::PathEl::ClosePath => {
            if let Some(line) = lines.last_mut() {
                line.extend(line.first().copied());
            }
        }
        _ => {} // flattening leaves no curves
    });
    lines
}

pub fn icon(painter: &Painter, name: &str, centre: Pos2, size: f32, colour: Color32) {
    let k = size / 24.0;
    let stroke = Stroke::new(2.0 * k, colour);
    for line in LINES.get(name).into_iter().flatten() {
        let points: Vec<Pos2> = line
            .iter()
            .map(|[x, y]| centre + vec2(x - 12.0, y - 12.0) * k)
            .collect();
        for end in [points.first(), points.last()].into_iter().flatten() {
            painter.circle_filled(*end, k, colour);
        }
        painter.add(Shape::line(points, stroke));
    }
}

/// A place to press, with a name for screen readers and tests.
fn press(ui: &mut Ui, size: Vec2, name: &str) -> (Rect, Response) {
    let (rect, response) = ui.allocate_exact_size(size, Sense::click());
    response.widget_info(|| WidgetInfo::labeled(Role::Button, ui.is_enabled(), name));
    (rect, response.on_hover_cursor(CursorIcon::PointingHand))
}

fn focus_ring(ui: &Ui, response: &Response, rect: Rect, radius: f32) {
    if response.has_focus() {
        let stroke = Stroke::new(2.0, Look::of(ui).accent);
        ui.painter()
            .rect_stroke(rect.expand(1.0), radius, stroke, StrokeKind::Outside);
    }
}

/// A square button with an icon only.
pub fn tool(ui: &mut Ui, name: &str, label: &str) -> Response {
    let look = Look::of(ui);
    let (rect, response) = press(ui, Vec2::splat(40.0), label);
    if response.hovered() {
        ui.painter().rect_filled(rect, 12.0, look.bg);
    }
    focus_ring(ui, &response, rect, 12.0);
    icon(ui.painter(), name, rect.center(), 22.0, look.ink);
    hints::on(response, label)
}

/// The flag beside a line of the talk.
pub fn flag(ui: &mut Ui, marked: bool) -> Response {
    let look = Look::of(ui);
    let (rect, response) = press(ui, vec2(36.0, 36.0), "Mark this line");
    if ui.is_rect_visible(rect) {
        let colour = if marked {
            look.warn
        } else if response.hovered() {
            look.ink
        } else {
            look.dim
        };
        icon(ui.painter(), "flag", rect.center(), 18.0, colour);
        focus_ring(ui, &response, rect, 10.0);
    }
    response.on_hover_text(if marked { "Marked" } else { "Mark this line" })
}

/// A button of the dock: an icon over its name.
pub fn control(ui: &mut Ui, size: Vec2, name: &str, label: &str, on: bool) -> Response {
    let look = Look::of(ui);
    let (rect, response) = press(ui, size, label);
    let (fill, edge, ink) = if on {
        (look.live, look.live, look.on_live)
    } else {
        (
            look.surface,
            if response.hovered() {
                look.accent
            } else {
                look.line
            },
            look.ink,
        )
    };
    ui.painter()
        .rect(rect, 16.0, fill, Stroke::new(1.0, edge), StrokeKind::Inside);
    focus_ring(ui, &response, rect, 16.0);
    let text = words(ui, RichText::new(label), 13.0, ink, size.x - 6.0);
    if size.y >= 60.0 {
        icon(
            ui.painter(),
            name,
            rect.center() - vec2(0.0, 11.0),
            22.0,
            ink,
        );
        put(
            ui.painter(),
            rect.center() + vec2(0.0, 14.0),
            Align2::CENTER_CENTER,
            text,
        );
    } else {
        let left = rect.center().x - (text.size().x + 24.0) / 2.0;
        icon(
            ui.painter(),
            name,
            pos2(left + 9.0, rect.center().y),
            18.0,
            ink,
        );
        put(
            ui.painter(),
            pos2(left + 24.0, rect.center().y),
            Align2::LEFT_CENTER,
            text,
        );
    }
    response
}

/// The big talk button. It is held, so it answers to a drag as well.
pub fn talk(ui: &mut Ui, size: Vec2, title: &str, more: &str, live: bool) -> Response {
    let look = Look::of(ui);
    let (rect, response) = ui.allocate_exact_size(size, Sense::click_and_drag());
    response.widget_info(|| WidgetInfo::labeled(Role::Button, ui.is_enabled(), title));
    let (fill, ink) = if live {
        (look.live, look.on_live)
    } else {
        (look.accent, look.on_accent)
    };
    ui.painter().rect_filled(rect, 20.0, fill);
    focus_ring(ui, &response, rect, 20.0);
    let title = words(ui, bold(title), 18.0, ink, size.x - 60.0);
    let more = words(ui, RichText::new(more), 13.0, ink, size.x - 60.0);
    let width = title.size().x.max(more.size().x) + 40.0;
    let left = rect.center().x - width / 2.0;
    icon(
        ui.painter(),
        "mic",
        pos2(left + 14.0, rect.center().y),
        28.0,
        ink,
    );
    let text = pos2(left + 40.0, rect.center().y + 1.0);
    put(ui.painter(), text, Align2::LEFT_BOTTOM, title);
    put(ui.painter(), text, Align2::LEFT_TOP, more);
    response.on_hover_cursor(CursorIcon::PointingHand)
}

/// A light of the header: what it is about and how it is.
pub fn light(
    ui: &mut Ui,
    size: Vec2,
    label: &str,
    value: &str,
    level: Level,
    meter: Option<f32>,
) -> Response {
    let look = Look::of(ui);
    let (rect, response) = press(ui, size, label);
    let colour = level.colour(look);
    let edge = match level {
        Level::Active => look.live,
        _ if response.hovered() => look.accent,
        _ => look.line,
    };
    let painter = ui.painter();
    painter.rect(
        rect,
        12.0,
        look.sunk,
        Stroke::new(1.0, edge),
        StrokeKind::Inside,
    );
    let dot = pos2(rect.left() + 15.0, rect.center().y);
    // A shape for each, so that colour is not the only difference.
    match level {
        Level::Warn => {
            painter.rect_filled(Rect::from_center_size(dot, Vec2::splat(9.0)), 2.0, colour);
        }
        Level::Bad => {
            let r = 7.0;
            let corners = vec![
                dot - vec2(0.0, r),
                dot + vec2(r, 0.0),
                dot + vec2(0.0, r),
                dot - vec2(r, 0.0),
            ];
            painter.add(Shape::convex_polygon(corners, colour, Stroke::NONE));
        }
        _ => {
            painter.circle_filled(dot, 5.0, colour);
            if level == Level::Active {
                painter.circle_filled(dot, 8.0, colour.gamma_multiply(0.25));
            }
        }
    }
    let text = pos2(rect.left() + 28.0, rect.center().y);
    let width = size.x - 34.0;
    put(
        painter,
        text,
        Align2::LEFT_BOTTOM,
        words(ui, RichText::new(label), 11.0, look.dim, width),
    );
    let value = RichText::new(value).variation(b"wght", 600.0);
    put(
        painter,
        text,
        Align2::LEFT_TOP,
        words(ui, value, 13.0, look.ink, width),
    );
    if let Some(level) = meter {
        let bar = Rect::from_min_size(
            rect.left_bottom() - vec2(0.0, 4.0),
            vec2(size.x * level.clamp(0.0, 1.0), 4.0),
        );
        painter
            .with_clip_rect(rect)
            .rect_filled(bar, 2.0, look.live);
    }
    focus_ring(ui, &response, rect, 12.0);
    response
}

/// A setting: its name on the left, the control on the right.
pub fn field<R>(ui: &mut Ui, label: &str, control: impl FnOnce(&mut Ui) -> R) -> R {
    ui.horizontal(|ui| {
        ui.set_min_height(40.0);
        let width = ui.available_width();
        ui.allocate_ui_with_layout(
            vec2(width * 0.42, 40.0),
            Layout::left_to_right(Align::Center),
            |ui| {
                ui.set_width(width * 0.42);
                hints::on(ui.label(label), label);
            },
        );
        ui.with_layout(Layout::right_to_left(Align::Center), control)
            .inner
    })
    .inner
}

/// A list to choose one of.
pub fn pick<T, K, L>(ui: &mut Ui, title: &str, value: &mut T, all: &[(K, L)])
where
    T: Clone + PartialEq,
    K: Clone + Into<T>,
    L: AsRef<str>,
{
    let shown = all
        .iter()
        .find(|(id, _)| id.clone().into() == *value)
        .map_or("", |(_, l)| l.as_ref());
    field(ui, title, |ui| {
        let width = ui.available_width() - 4.0;
        ComboBox::from_id_salt(title)
            .selected_text(shown)
            .width(width)
            .truncate()
            .show_ui(ui, |ui| {
                ui.style_mut().visuals.widgets.inactive.bg_stroke = Stroke::NONE;
                for (id, label) in all {
                    let chosen = id.clone().into() == *value;
                    let text = if chosen {
                        RichText::new(label.as_ref()).color(Look::of(ui).on_accent)
                    } else {
                        label.as_ref().into()
                    };
                    if ui.selectable_label(chosen, text).clicked() {
                        *value = id.clone().into();
                    }
                }
            });
    });
}

/// A switch.
pub fn toggle(ui: &mut Ui, label: &str, on: &mut bool) {
    field(ui, label, |ui| {
        let look = Look::of(ui);
        let (rect, mut response) = ui.allocate_exact_size(vec2(48.0, 28.0), Sense::click());
        if response.clicked() {
            *on = !*on;
            response.mark_changed();
        }
        response.widget_info(|| WidgetInfo::selected(Role::CheckBox, ui.is_enabled(), *on, label));
        let at = ui.ctx().animate_bool_responsive(response.id, *on);
        ui.painter()
            .rect_filled(rect, 14.0, look.idle.lerp_to_gamma(look.accent, at));
        let knob = pos2(
            egui::lerp(rect.left() + 14.0..=rect.right() - 14.0, at),
            rect.center().y,
        );
        ui.painter().circle_filled(knob, 11.0, Color32::WHITE);
        focus_ring(ui, &response, rect, 14.0);
    });
}

/// A choice shown as a pill.
pub fn chip(ui: &mut Ui, label: &str, on: bool) -> Response {
    let look = Look::of(ui);
    let text = words(
        ui,
        RichText::new(label),
        14.0,
        if on { look.on_accent } else { look.ink },
        300.0,
    );
    let (rect, response) = press(ui, vec2(text.size().x + 26.0, 36.0), label);
    let (fill, edge) = if on {
        (look.accent, look.accent)
    } else {
        (look.surface, look.line)
    };
    ui.painter()
        .rect(rect, 18.0, fill, Stroke::new(1.0, edge), StrokeKind::Inside);
    put(ui.painter(), rect.center(), Align2::CENTER_CENTER, text);
    focus_ring(ui, &response, rect, 18.0);
    hints::on(response, label)
}

/// The button that does what a sheet is for.
pub fn primary(ui: &mut Ui, label: &str, ready: bool) -> Response {
    let look = Look::of(ui);
    let button = egui::Button::new((
        egui::Atom::grow(),
        bold(label).color(look.on_accent),
        egui::Atom::grow(),
    ))
    .fill(look.accent)
    .min_size(vec2(100.0, 40.0));
    hints::on(ui.add_enabled(ready, button), label)
}

/// A group of a sheet that opens and closes.
pub fn group(ui: &mut Ui, title: &str, open: bool, body: impl FnOnce(&mut Ui)) {
    let shown = egui::CollapsingHeader::new(bold(title))
        .id_salt(title)
        .default_open(open)
        .show_unindented(ui, body);
    hints::on(shown.header_response, title);
    ui.separator();
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn every_icon_is_drawn_inside_its_square() {
        for (name, _) in ICONS {
            let points: Vec<_> = LINES[name].iter().flatten().collect();
            assert!(points.len() > 2, "{name}");
            assert!(
                points
                    .iter()
                    .all(|[x, y]| (2.0..=22.0).contains(x) && (2.0..=22.0).contains(y)),
                "{name}"
            );
        }
    }
}
