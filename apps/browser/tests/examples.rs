//! The example worlds on the start page and the row above them.
mod common;

use common::{click, keys, press, redraw, save_picture, start, title, wait};
use eframe::egui::{Key, Modifiers, pos2, vec2};
use egui_kittest::kittest::Queryable;
use x3d_browser::store::Store;

#[test]
fn the_examples_open_one_after_another() {
    let mut window = start(None, Store::default());
    window.set_size(vec2(1000., 700.));
    window.run_steps(3);
    save_picture(&mut window, "gallery.png");
    press(&mut window, "Controls");
    wait(&mut window, "the example", |r| title(r) == "Controls");
    assert!(window.query_by_label_contains("of 17").is_some());
    redraw(&mut window);
    save_picture(&mut window, "example.png");

    // A click on a button leaves the keyboard to the world.
    click(&mut window, pos2(107., 61.));
    wait(&mut window, "the next one", |r| title(r) == "Scripts");
    redraw(&mut window);
    assert!(window.get_by_label("World").is_focused());

    press(&mut window, "Previous example");
    wait(&mut window, "the first again", |r| title(r) == "Controls");

    // The start page comes in a tab of its own, once.
    press(&mut window, "All examples");
    assert!(window.state().tab().url().is_none());
    assert!(window.query_by_label("Next example").is_none());
    keys(&mut window, Modifiers::CTRL, Key::Tab);
    press(&mut window, "Menu");
    press(&mut window, "Example worlds");
    assert!(window.state().tab().url().is_none());
    keys(&mut window, Modifiers::CTRL, Key::Tab);
    assert_eq!(title(&window.state().tab().engine.report()), "Controls");
}
