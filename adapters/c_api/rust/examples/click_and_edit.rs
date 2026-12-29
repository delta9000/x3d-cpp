//! Clicks a button in a world, hears it, and hangs a new lamp in answer.
use std::sync::mpsc;
use x3d::{Document, Edit, LoadOptions, NavKey, NoResolver, Pointer, SessionOptions};

const WORLD: &str = r#"<X3D profile="Immersive" version="4.0"><Scene>
  <NavigationInfo type='"WALK"'/><Viewpoint position="0 1.6 10"/>
  <Group DEF="Room"><TouchSensor DEF="Button" description="More light"/>
    <Transform translation="0 1.6 0"><Shape><Box/></Shape></Transform></Group>
</Scene></X3D>"#;

fn main() -> x3d::Result<()> {
    let options = SessionOptions {
        size: [800, 600],
        ..Default::default()
    };
    let doc = Document::parse(WORLD.as_bytes(), NoResolver, LoadOptions::default())?;
    let mut session = doc.start(options)?;
    let room = session.find_def("Room")?;
    let button = session.find_def("Button")?;
    let (send, clicks) = mpsc::channel();
    session.listen(button, "touchTime", move |time: f64| {
        _ = send.send(time);
    })?;
    session.tick(0.)?;

    // A tick takes one change of the button, so a click takes two.
    for (time, pressed) in [(1., true), (2., false)] {
        session.set_pointer(Pointer {
            position: [400., 300.],
            present: true,
            button: pressed,
            ..Default::default()
        })?;
        session.tick(time)?;
    }
    println!("over: {}", session.target()?.description);

    for time in clicks.try_iter() {
        println!("clicked at {time}");
        let (lamp, _) = session.create_nodes("<PointLight location='0 3 0'/>")?;
        session.edit(&[Edit::Insert {
            node: lamp[0],
            into: Some(room),
            field: "",
            before: None,
        }])?;
    }
    session.nav_key(NavKey::Forward, true)?;
    session.tick(3.)?;
    session.nav_key(NavKey::Forward, false)?;
    session.tick(4.)?;
    session.snapshot()?;
    println!("lights: {}", session.lights()?.len());
    println!("walked to z = {:.1}", -session.camera()?.view[14]);
    Ok(())
}
