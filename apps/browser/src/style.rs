//! How the window looks.
use eframe::egui::{
    Color32, Context, FontData, FontFamily, Theme,
    epaint::text::{FontInsert, FontPriority, InsertFontFamily},
};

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
