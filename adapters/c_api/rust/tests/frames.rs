//! What a program does every frame: fields, bodies and sound.
use std::time::Duration;
use x3d::*;

fn start(scene: &str, options: SessionOptions) -> Session {
    let text = format!("<X3D version='4.0' profile='Full'><Scene>{scene}</Scene></X3D>");
    let doc = Document::parse(text.as_bytes(), NoResolver, LoadOptions::default()).unwrap();
    let mut session = doc.start(options).unwrap();
    session.tick(0.).unwrap();
    session
}

#[test]
fn fields_are_set_and_read_as_values() {
    let mut s = start(
        "<Transform DEF='T'><Shape><Appearance><Material DEF='M'/>\
           <PixelTexture DEF='P'/></Appearance><Box/></Shape></Transform>\
         <Switch DEF='W'/><TimeSensor DEF='C'/><WorldInfo DEF='I'/>\
         <RigidBody DEF='B'/><GeoViewpoint DEF='G'/><Coordinate DEF='X'/>",
        SessionOptions::default(),
    );
    let [t, m, p, w, c, i, b, g, x] =
        ["T", "M", "P", "W", "C", "I", "B", "G", "X"].map(|name| s.find_def(name).unwrap());
    let points = vec![[1f32, 2., 3.], [4., 5., 6.]];
    let image = Image {
        width: 1,
        height: 2,
        components: 3,
        pixels: vec![1, 2, 3, 4, 5, 6].into(),
    };
    let turn = [0f32, 1., 0., 1.5];

    s.set_field(t, "translation", [1f32, 2., 3.]).unwrap();
    s.set_field(t, "rotation", turn).unwrap();
    // Literals of 64 bits.
    s.set_field(t, "scale", [2., 2., 0.1]).unwrap();
    s.set_field(m, "transparency", 0.25).unwrap();
    s.set_field(m, "diffuseColor", [1., 0.5, 0.]).unwrap();
    s.set_field(p, "image", image.clone()).unwrap();
    s.set_field(w, "whichChoice", -1).unwrap();
    s.set_field(c, "loop", true).unwrap();
    s.set_field(c, "stopTime", 7.5).unwrap();
    s.set_field(i, "title", "Dr\u{f6}hne").unwrap();
    s.set_field(i, "info", &["a", "b\0c"]).unwrap();
    s.set_field(b, "forces", &points).unwrap();
    s.set_field(b, "torques", &[[0., 0.1, 0.], [1., 0., 0.]])
        .unwrap();
    s.set_field(g, "position", [47., 8., 1e4]).unwrap();
    s.set_field(x, "point", &points[..1]).unwrap();
    assert_eq!(s.field::<[f32; 3]>(t, "translation").unwrap(), [0.; 3]);
    s.tick(1.).unwrap();

    assert_eq!(s.field::<[f32; 3]>(t, "translation").unwrap(), [1., 2., 3.]);
    assert_eq!(s.field::<[f32; 4]>(t, "rotation").unwrap(), turn);
    assert_eq!(s.field::<[f32; 3]>(t, "scale").unwrap(), [2., 2., 0.1]);
    assert_eq!(s.field::<f32>(m, "transparency").unwrap(), 0.25);
    assert_eq!(
        s.field::<[f32; 3]>(m, "diffuseColor").unwrap(),
        [1., 0.5, 0.]
    );
    assert_eq!(s.field::<Image>(p, "image").unwrap(), image);
    assert_eq!(s.field::<i32>(w, "whichChoice").unwrap(), -1);
    assert!(s.field::<bool>(c, "loop").unwrap());
    assert_eq!(s.field::<f64>(c, "stopTime").unwrap(), 7.5);
    assert_eq!(s.field::<String>(i, "title").unwrap(), "Dr\u{f6}hne");
    assert_eq!(s.field::<Vec<String>>(i, "info").unwrap(), ["a", "b\0c"]);
    assert_eq!(s.field::<Vec<[f32; 3]>>(b, "forces").unwrap(), points);
    assert_eq!(
        s.field::<Vec<[f32; 3]>>(b, "torques").unwrap(),
        [[0., 0.1, 0.], [1., 0., 0.]]
    );
    assert_eq!(s.field::<[f64; 3]>(g, "position").unwrap(), [47., 8., 1e4]);
    assert_eq!(s.field::<Vec<[f32; 3]>>(x, "point").unwrap(), points[..1]);
    s.set_field(b, "forces", &Vec::<[f32; 3]>::new()).unwrap();
    s.tick(2.).unwrap();
    assert!(s.field::<Vec<[f32; 3]>>(b, "forces").unwrap().is_empty());
}

#[test]
fn a_field_of_another_type_is_an_error() {
    let mut s = start(
        "<Transform DEF='T'/><PixelTexture DEF='P'/><TouchSensor DEF='S'/>",
        SessionOptions::default(),
    );
    let [t, p, touch] = ["T", "P", "S"].map(|name| s.find_def(name).unwrap());
    let status = |r: Result<()>| {
        let error = r.unwrap_err();
        assert!(!error.message.is_empty());
        error.status
    };
    assert_eq!(status(s.set_field(t, "translation", 1f32)), Status::Type);
    assert_eq!(
        status(s.set_field(t, "translation", &[[0f32; 3]])),
        Status::Type
    );
    assert_eq!(status(s.set_field(t, "visible", 1)), Status::Type);
    assert_eq!(status(s.set_field(t, "children", 1)), Status::Unsupported);
    assert_eq!(status(s.set_field(t, "none", 1)), Status::NotFound);
    assert_eq!(status(s.set_field(t, "a\0b", 1)), Status::Argument);
    assert_eq!(
        status(s.set_field(t, &"long".repeat(40), 1)),
        Status::NotFound
    );
    assert_eq!(
        status(s.set_field(t, "translation", [1e300, 0., 0.])),
        Status::Argument
    );
    let touched = s.set_field(touch, "isActive", true);
    assert_eq!(status(touched), Status::NotWritable);
    let short = Image {
        width: 1 << 20,
        height: 1 << 20,
        components: 4,
        pixels: vec![0; 4].into(),
    };
    assert_eq!(status(s.set_field(p, "image", short)), Status::Argument);

    let error = s.field::<f32>(t, "translation").unwrap_err();
    assert_eq!(error.status, Status::Type);
    assert!(error.message.contains("SFVec3f"), "{error}");
    let list = s.field::<Vec<[f32; 3]>>(t, "translation");
    assert_eq!(list.unwrap_err().status, Status::Type);
    assert_eq!(s.find_def("none").unwrap_err().status, Status::NotFound);
    let other = start("<Transform DEF='T'/>", SessionOptions::default());
    let error = other.field::<[f32; 3]>(t, "translation").unwrap_err();
    assert_eq!(error.status, Status::Argument);
}

#[test]
fn events_reach_a_script() {
    if !has_feature(sys::X3D_FEATURE_SCRIPT_ENGINE) {
        return;
    }
    let mut s = start(
        "<Script DEF='S'><field name='hit' accessType='inputOnly' type='SFInt32'/>\
         <field name='sum' accessType='outputOnly' type='SFInt32' value='0'/>\
         <![CDATA[ecmascript: function hit(n) { sum = sum + n; }]]></Script>",
        SessionOptions::default(),
    );
    let script = s.find_def("S").unwrap();
    let refused = s.set_field(script, "hit", 1).unwrap_err();
    assert_eq!(refused.status, Status::NotWritable);
    s.post_event(script, "hit", 3).unwrap();
    s.tick(1.).unwrap();
    s.post_event(script, "hit", 4).unwrap();
    s.tick(2.).unwrap();
    assert_eq!(s.field::<i32>(script, "sum").unwrap(), 7);
}

#[test]
fn a_body_moves_under_the_forces_a_program_sets() {
    let mut s = start(
        "<RigidBodyCollection gravity='0 0 0'><RigidBody DEF='B' containerField='bodies' mass='2' position='0 5 0'>\
           <CollidableShape containerField='geometry'><Shape><Box/></Shape></CollidableShape>\
         </RigidBody></RigidBodyCollection><Transform DEF='T'/>",
        SessionOptions::default(),
    );
    let body = s.find_def("B").unwrap();
    let not_a_body = s.find_def("T").unwrap();
    assert_eq!(s.body_state(not_a_body).unwrap_err().status, Status::Type);
    if !has_feature(sys::X3D_FEATURE_PHYSICS) {
        assert_eq!(s.body_state(body).unwrap_err().status, Status::NotFound);
        return;
    }
    s.set_field(body, "forces", &[[0., 4., 0.]]).unwrap();
    for frame in 1..=60 {
        s.tick(f64::from(frame) / 60.).unwrap();
    }
    let state = s.body_state(body).unwrap();
    // 4 N on 2 kg for a second.
    assert!((state.linear_velocity[1] - 2.).abs() < 0.2, "{state:?}");
    assert!((state.position[1] - 6.).abs() < 0.2, "{state:?}");
    assert!(state.awake);
}

#[test]
fn sound_goes_through_the_queue() {
    let tone = || {
        let options = SessionOptions {
            audio: true,
            ..Default::default()
        };
        let mut session = start(
            "<AudioDestination><Gain><OscillatorSource frequency='440'/></Gain></AudioDestination>",
            options,
        );
        session.tick(1.).unwrap();
        session
    };
    let mut s = tone();
    // 4800 frames, which is no power of two.
    let (mut pump, mut feed) = audio_queue(2, 48000., Duration::from_millis(100));
    let mut played = [9f32; 100];
    feed.fill(&mut played, |sample| sample);
    assert_eq!(played, [0.; 100], "silence before the first sound");
    assert_eq!(pump.frames(), 4800);
    pump.volume = 0.5;
    let peak = pump.render(&mut s).unwrap();
    assert!(peak > 0.1 && peak <= 0.5, "{peak}");
    assert_eq!(pump.frames(), 0);

    // Another thread hears every sample once and in order. Silence, in the tone
    // or where the session is late, counts on neither side.
    const HEARD: usize = 2 * 48000;
    let device = std::thread::spawn(move || {
        let mut heard = Vec::new();
        while heard.len() < HEARD {
            let mut buffer = [0f32; 2 * 480];
            feed.fill(&mut buffer, |sample| sample);
            heard.extend(buffer.iter().filter(|sample| **sample != 0.));
            std::thread::yield_now();
        }
        heard
    });
    while !device.is_finished() {
        pump.render(&mut s).unwrap();
        std::thread::yield_now();
    }
    let heard = device.join().unwrap();
    let mut expected = vec![0.; 2 * HEARD];
    tone().render_audio(&mut expected, 2, 48000.).unwrap();
    let expected = expected.iter().map(|s| s * 0.5).filter(|s| *s != 0.);
    let wrong = (heard.iter().zip(expected)).position(|(a, b)| (a - b).abs() > 1e-3);
    assert_eq!(wrong, None);
}
