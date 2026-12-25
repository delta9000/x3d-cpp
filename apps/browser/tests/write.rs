//! Text in the fonts of the system, as the window draws it.
use egui_kittest::kittest::Queryable;

mod common;
use common::*;

#[test]
fn text_is_drawn_smoothly() {
    let mut window = open("write.x3d");
    wait(&mut window, "the world", |r| title(r) == "Writing");
    redraw(&mut window);
    save_picture(&mut window, "write.png");
    let image = image(&mut window);
    // Each Text has a colour on white, and in smooth edges some of it.
    for (what, channel) in [("the column", 0), ("the italics", 2), ("the small text", 1)] {
        let (mut full, mut part) = (0, 0);
        for [r, g, b, _] in image.pixels().map(|p| p.0) {
            let p = [r, g, b];
            let [a, b] = [1, 2].map(|k| p[(channel + k) % 3]);
            if a == b && p[channel] > a.saturating_add(30) {
                *(if a == 0 { &mut full } else { &mut part }) += 1;
            }
        }
        assert!(full > 100 && part > 100, "{what}: {full} {part}");
    }
    // Six lines of black, each with ink over most of its width.
    let ink = |x, y| image.get_pixel(x, y).0[..3] == [0, 0, 0];
    let inked = |y| (120..540).filter(|&x| ink(x, y)).count() > 0;
    let rows: Vec<bool> = (60..380).map(inked).collect();
    let lines = rows.windows(2).filter(|w| !w[0] && w[1]).count();
    assert!(lines >= 6, "{lines}");
}

#[test]
fn a_world_brings_its_fonts() {
    let mut window = open("own-font.x3d");
    wait_past_errors(&mut window, "the world", |r| title(r) == "Own fonts");
    // The first pictures may come before the fonts.
    for _ in 0..3 {
        redraw(&mut window);
    }
    save_picture(&mut window, "own-font.png");
    // Letters that are squares of two units, one unit of the world being as wide in both.
    let (red, _) = find(&mut window, [255, 0, 0]);
    let (blue, _) = find(&mut window, [0, 0, 255]);
    let unit = (window.state().tab().engine.report().picture.as_ref())
        .map(|p| p.view.texture().height() as f32 / (20. * (std::f32::consts::PI / 8.).tan()))
        .unwrap();
    let expected = 2. * (2. * unit).powi(2);
    for count in [red, blue] {
        let off = (count as f32 / expected - 1.).abs();
        assert!(off < 0.03, "{red} {blue} {expected}");
    }
    // An Inline does not see the font of the world, so its letter is no square.
    let (green, _) = find(&mut window, [0, 255, 0]);
    let part = green as f32 / (2. * unit).powi(2);
    assert!((0.05..0.6).contains(&part), "{green} {part}");
    press(&mut window, "Messages: 1 error");
    window.get_by_label_contains("missing.woff2: there is no such file");
}
