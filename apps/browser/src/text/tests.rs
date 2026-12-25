use super::{
    files::unpack,
    fonts::{Fonts, Line, Own, Style},
};
use fontique::Blob;
use std::sync::Arc;

fn plain(family: &str) -> Style {
    Style::new(family, "PLAIN", "", 0)
}
fn lefts(line: &Line) -> Vec<f32> {
    line.glyphs.iter().map(|g| g.left).collect()
}

#[test]
fn a_machine_without_fonts_still_writes() {
    let mut fonts = Fonts::new(false);
    for text in ["Plain", "Čeština", "Ελληνικά", "Русский", "☀"] {
        let line = fonts.line(&plain("SERIF"), text, true).unwrap();
        assert_eq!(line.glyphs.len(), text.chars().count(), "{text}");
        let sorted = lefts(&line);
        assert!(sorted.is_sorted() && line.advance > 0., "{text} {sorted:?}");
    }
    assert!(fonts.has(&plain("SANS")) && fonts.has(&plain("Hack")));
    assert!(!fonts.has(&plain("No such font")));
    // Letters of one width in TYPEWRITER, and not in SANS.
    let width = |fonts: &mut Fonts, family, c| fonts.glyph(&plain(family), c).unwrap().advance;
    let [i, m] = ['i', 'm'].map(|c| width(&mut fonts, "TYPEWRITER", c));
    assert_eq!(i, m);
    assert!(width(&mut fonts, "SANS", 'i') < width(&mut fonts, "SANS", 'm'));
}

#[test]
fn letters_kern() {
    let mut fonts = Fonts::new(false);
    let style = plain("SANS");
    let mut advance = |text| fonts.line(&style, text, true).unwrap().advance;
    assert!(advance("AV") < advance("A") + advance("V") - 0.01);
}

#[test]
fn styles_differ() {
    let mut fonts = Fonts::new(false);
    let mut width = |style| {
        let glyph = fonts.glyph(&Style::new("SANS", style, "", 0), 'l').unwrap();
        let placed = glyph.placed.unwrap();
        placed.right - placed.left
    };
    let [plain, bold, italic] = ["PLAIN", "BOLD", "ITALIC"].map(&mut width);
    assert!(
        bold > plain + 0.02 && italic > plain + 0.05,
        "{plain} {bold} {italic}"
    );
}

#[test]
fn columns_stack_upright_letters() {
    let mut fonts = Fonts::new(false);
    for (down, order) in [(true, -1.), (false, 1.)] {
        let line = fonts.column(&plain("SANS"), "Hil", down).unwrap();
        assert_eq!((line.advance, line.glyphs.len()), (3., 3));
        for (i, glyph) in line.glyphs.iter().enumerate() {
            let cell = order * (i as f32 + 0.5);
            assert!(
                (glyph.top + glyph.bottom - 2. * cell).abs() < 0.5,
                "{line:?}"
            );
            assert!((glyph.left + glyph.right).abs() < 0.1, "{line:?}");
        }
    }
}

// Needs a font with Hebrew, Arabic and Devanagari. CI installs one.
#[test]
fn scripts_run_and_join_as_they_should() {
    let mut fonts = Fonts::new(true);
    let style = plain("SANS");
    // A line that runs to the left ends at the left.
    let hebrew = fonts.line(&style, "שלום", false).unwrap();
    assert_eq!(hebrew.glyphs.len(), 4);
    let order = lefts(&hebrew);
    assert!(
        order.is_sorted() && order[0] < -hebrew.advance + 0.2,
        "{order:?}"
    );
    assert!(hebrew.glyphs[3].right <= 0.05);
    // The runtime lays out letters that run to the right itself.
    assert!(fonts.line(&style, "Hello", false).is_none());

    // An Arabic letter alone, and in a word.
    let alone = fonts.line(&style, "ع", true).unwrap().glyphs[0].uv;
    let word = fonts.line(&style, "ععع", true).unwrap();
    assert_eq!(word.glyphs.len(), 3);
    let forms: Vec<_> = word.glyphs.iter().map(|g| g.uv).collect();
    assert!(
        !forms.contains(&alone) && forms[0] != forms[1] && forms[1] != forms[2],
        "{alone:?} {forms:?}"
    );

    // Letters of both directions in one line, and a number inside Arabic.
    let mixed = fonts.line(&style, "A אב B", true).unwrap();
    let parts = ["A", "ב", "א", "B"].map(|t| fonts.line(&style, t, true).unwrap().glyphs[0].uv);
    let shown: Vec<_> = mixed.glyphs.iter().map(|g| g.uv).collect();
    assert_eq!(shown, parts);
    let number = fonts.line(&style, "ب 12", false).unwrap();
    let parts = ["1", "2", "ب"].map(|t| fonts.line(&style, t, true).unwrap().glyphs[0].uv);
    let shown: Vec<_> = number.glyphs.iter().map(|g| g.uv).collect();
    assert_eq!(shown, parts);

    // The vowel sign i is written before its consonant.
    let hindi = fonts.line(&style, "कि", true).unwrap();
    let ka = fonts.line(&style, "क", true).unwrap().glyphs[0].uv;
    assert_eq!(hindi.glyphs.last().unwrap().uv, ka);
}

#[test]
fn odd_text_is_harmless() {
    let mut fonts = Fonts::new(false);
    let style = Style::new("SERIF", "BOLDITALIC", "not a language", 0);
    let long = "é".repeat(100_000);
    for text in [
        "",
        " ",
        "a\0\n\u{2029}b",
        "\u{202e}\u{200d}\u{301}",
        "\u{10fffd}",
        &long,
    ] {
        for flag in [true, false] {
            if let Some(line) = fonts.line(&style, text, flag) {
                assert!(line.advance.is_finite());
            }
            assert!(
                fonts
                    .column(&style, text, flag)
                    .unwrap()
                    .advance
                    .is_finite()
            );
        }
    }
}

const FILES: [&[u8]; 3] = [
    include_bytes!("../../tests/worlds/squares.ttf"),
    include_bytes!("../../tests/worlds/squares.woff"),
    include_bytes!("../../tests/worlds/squares.woff2"),
];

#[test]
fn a_font_of_the_world_comes_first() {
    for file in FILES {
        let mut fonts = Fonts::new(false);
        fonts.bring(&[Own {
            family: "Mine".into(),
            file: Blob::new(Arc::new(unpack(file).unwrap())),
            scopes: vec![0],
        }]);
        for family in ["Mine", "Squares"] {
            assert!(fonts.has(&plain(family)));
            let glyph = fonts.glyph(&plain(family), 'A').unwrap();
            let p = glyph.placed.unwrap();
            assert_eq!(
                [p.left, p.bottom, p.right, p.top, glyph.advance],
                [0., 0., 1., 1., 1.]
            );
        }
        // What it lacks comes from elsewhere, and other families stay.
        assert!(fonts.glyph(&plain("Mine"), 'B').unwrap().placed.is_some());
        assert!(fonts.glyph(&plain("TYPEWRITER"), 'A').unwrap().advance < 0.9);
        fonts.bring(&[]);
        assert!(!fonts.has(&plain("Squares")));
    }
}

// 15.2.2.2 of the 4.1 draft forbids it.
#[test]
fn a_font_of_the_world_does_not_replace_the_common_ones() {
    for family in ["SERIF", "SANS", "TYPEWRITER"] {
        let mut fonts = Fonts::new(false);
        let before = fonts.glyph(&plain(family), 'A').unwrap().advance;
        fonts.bring(&[Own {
            family: family.into(),
            file: Blob::new(Arc::new(unpack(FILES[0]).unwrap())),
            scopes: vec![0],
        }]);
        let mut advance = |family| fonts.glyph(&plain(family), 'A').unwrap().advance;
        assert_eq!([advance(family), advance("Squares")], [before, 1.]);
    }
}

#[test]
fn a_font_is_for_its_own_file_and_those_around_it() {
    let mut fonts = Fonts::new(false);
    let of = |family: &str, scope| Style::new(family, "PLAIN", "", scope);
    fonts.bring(&[Own {
        family: "Mine".into(),
        file: Blob::new(Arc::new(unpack(FILES[0]).unwrap())),
        scopes: vec![2, 0],
    }]);
    fonts.expect("Later", &[3, 0]);
    for family in ["Mine", "Squares"] {
        assert!([0, 2].into_iter().all(|n| fonts.has(&of(family, n))));
        assert!([1, 3].into_iter().all(|n| !fonts.has(&of(family, n))));
    }
    // The answers for one file are not those for another.
    let mut advance = |scope| fonts.glyph(&of("Mine", scope), 'A').unwrap().advance;
    assert_eq!([advance(0), advance(2)], [1., 1.]);
    assert!(advance(1) < 0.95 && advance(3) < 0.95);
    assert!(fonts.expects(&of("Later", 0)) && fonts.expects(&of("Later", 3)));
    assert!(!fonts.expects(&of("Later", 1)) && !fonts.expects(&of("Later", 2)));
}

#[test]
fn damaged_fonts_are_refused_or_harmless() {
    assert!(unpack(b"").is_err() && unpack(b"<html>").is_err());
    // A table that claims 4 GiB.
    let mut large = FILES[1].to_vec();
    large[56..60].fill(255);
    assert!(unpack(&large).unwrap_err().to_string().contains("64 MiB"));
    for file in FILES {
        for at in 0..file.len() {
            let mut bytes = file.to_vec();
            bytes[at] ^= 0xff;
            if at % 7 == 0 {
                bytes.truncate(at);
            }
            let Ok(font) = unpack(&bytes) else { continue };
            let mut fonts = Fonts::new(false);
            fonts.bring(&[Own {
                family: "Mine".into(),
                file: Blob::new(Arc::new(font)),
                scopes: vec![0],
            }]);
            if let Some(line) = fonts.line(&plain("Mine"), "A A", true) {
                assert!(line.advance.is_finite());
            }
        }
    }
}
