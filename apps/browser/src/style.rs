//! How the window looks.
use eframe::egui::{
    Color32, Context, FontData, FontFamily, Theme, Ui, Vec2,
    epaint::text::{FontInsert, FontPriority, InsertFontFamily},
    vec2,
};

/// The room for a dialog's content, above its last row of buttons.
pub fn room(ctx: &Context) -> Vec2 {
    (ctx.content_rect().size() - vec2(32., 90.)).max(Vec2::splat(50.))
}

/// Gives a dialog its width, or less in a small window.
pub fn set_width(ui: &mut Ui, width: f32) {
    ui.set_width(width.min(room(ui.ctx()).x));
}

/// Signs for the buttons that need no font of the system, and problems in
/// colours that can be read on each theme's background.
pub fn apply(ctx: &Context) {
    for (name, font) in [
        ("signs", epaint_default_fonts::NOTO_EMOJI_REGULAR),
        ("more signs", epaint_default_fonts::EMOJI_ICON),
    ] {
        let family = InsertFontFamily {
            family: FontFamily::Proportional,
            priority: FontPriority::Lowest,
        };
        let font = FontData::from_static(font);
        ctx.add_font(FontInsert::new(name, font, vec![family]));
    }
    for (theme, error, warning) in [
        (Theme::Dark, [255, 118, 108], [246, 190, 80]),
        (Theme::Light, [186, 26, 26], [140, 84, 0]),
    ] {
        ctx.style_mut_of(theme, |style| {
            let colour = |[r, g, b]: [u8; 3]| Color32::from_rgb(r, g, b);
            style.visuals.error_fg_color = colour(error);
            style.visuals.warn_fg_color = colour(warning);
        });
    }
}
