use std::sync::{Arc, Mutex};
use x3d::*;

fn world(scene: &str) -> Document {
    parse(scene, NoResolver)
}
fn parse(scene: &str, resolver: impl Resolver + 'static) -> Document {
    let text = format!("<X3D version='4.0' profile='Full'><Scene>{scene}</Scene></X3D>");
    Document::parse(text.as_bytes(), resolver, LoadOptions::default()).unwrap()
}
fn start(doc: Document) -> Session {
    let options = SessionOptions {
        url: "file:///w/world.x3d".into(),
        size: [400, 200],
        ..Default::default()
    };
    doc.start(options).unwrap()
}
fn at(x: f32, y: f32, button: bool) -> Pointer {
    Pointer {
        position: [x, y],
        present: true,
        button,
        ..Default::default()
    }
}
fn click(s: &mut Session, x: f32, y: f32, time: &mut f64) {
    for button in [false, true, false] {
        s.set_pointer(at(x, y, button)).unwrap();
        *time += 0.1;
        s.tick(*time).unwrap();
    }
}

#[test]
fn a_world_loads_validates_and_writes() {
    let doc = Document::parse(
        b"<X3D version='4.0' profile='Immersive'><head><meta name='title' content='T \xc3\xa9'/></head>\
          <Scene><Shape><Appearance><Material transparency='2'/></Appearance><Box/></Shape></Scene></X3D>",
        NoResolver,
        LoadOptions::default(),
    )
    .unwrap();
    assert_eq!(doc.meta().unwrap(), [("title".into(), "T \u{e9}".into())]);
    let problems = doc.validate().unwrap();
    assert!(
        problems.iter().any(|d| d.message.contains("transparency")),
        "{problems:?}"
    );
    assert!(problems.iter().all(|d| d.line == Some(1)), "{problems:?}");
    let broken = Document::parse(b"<X3D>\n<Scene></X3D>", NoResolver, LoadOptions::default());
    assert_eq!(broken.err().unwrap().line, Some(2));
    let classic = doc.write(Encoding::ClassicVrml).unwrap();
    assert!(String::from_utf8(classic).unwrap().contains("Box"));
    assert_eq!(
        doc.write(Encoding::Auto).unwrap_err().status,
        Status::Argument
    );

    let vrml = |text: &str| {
        let doc = Document::parse(text.as_bytes(), NoResolver, LoadOptions::default()).unwrap();
        let map = |url: &str| (url != "#B").then(|| format!("a/{url}"));
        let (bytes, omitted) = doc.write_with(Encoding::Vrml97, map).unwrap();
        (String::from_utf8(bytes).unwrap(), omitted)
    };
    let anchor = vrml("<X3D><Scene><Anchor url='\"#B\" \"\u{e9}.wrl\"'/></Scene></X3D>").0;
    assert!(anchor.starts_with("#VRML V2.0 utf8"), "{anchor}");
    assert!(
        anchor.contains("\"#B\"") && anchor.contains("\"a/\u{e9}.wrl\""),
        "{anchor}"
    );
    let (_, omitted) = vrml("<X3D><Scene><Shape><Arc2D/></Shape></Scene></X3D>");
    let named = |d: &x3d::Diagnostic| d.message.contains("Arc2D");
    assert!(omitted.iter().any(named), "{omitted:?}");

    let late = "<X3D><Scene><Anchor url='\"far.x3d\"'/>\
        <Inline load='false' url='\"\u{e9}.x3d\" \"b.x3d\"'/></Scene></X3D>";
    let doc = Document::parse(late.as_bytes(), NoResolver, LoadOptions::default()).unwrap();
    assert_eq!(doc.resource_urls().unwrap(), [["\u{e9}.x3d", "b.x3d"]]);

    let bad = Document::parse(b"<X3D><Scene>", NoResolver, LoadOptions::default());
    let error = bad.err().unwrap();
    assert_eq!(error.status, Status::Parse);
    assert!(!error.message.is_empty());
}

#[test]
fn a_cancelled_load_stops() {
    let cancel = Cancel::new().unwrap();
    cancel.request();
    let load = || {
        let options = LoadOptions {
            cancel: Some(cancel.clone()),
            ..Default::default()
        };
        Document::parse(b"<X3D><Scene><Group/></Scene></X3D>", NoResolver, options)
    };
    assert_eq!(load().err().unwrap().status, Status::Cancelled);
    cancel.reset();
    let mut s = start(load().unwrap());
    s.tick(0.).unwrap();
    cancel.request();
    assert_eq!(s.tick(1.).unwrap_err().status, Status::Cancelled);
    cancel.reset();
    drop(cancel);
    s.tick(1.).unwrap();
}

#[test]
fn a_pending_inline_arrives_on_another_thread() {
    let ready = Arc::new(Mutex::new(false));
    let seen = Arc::new(Mutex::new(Vec::new()));
    let resolver = {
        let (ready, seen) = (ready.clone(), seen.clone());
        move |r: ResourceRequest| {
            seen.lock().unwrap().push((r.url.to_owned(), r.kind));
            if !*ready.lock().unwrap() {
                return Answer::Pending;
            }
            Answer::Ready {
                bytes: b"<X3D><Scene><Viewpoint description='inside'/><Inline url='\"next.x3d\"'/></Scene></X3D>"
                    .as_slice()
                    .into(),
                final_url: Some("https://b.example/moved/a.x3d".into()),
            }
        }
    };
    let options = LoadOptions {
        base: "https://a.example/worlds/".into(),
        ..Default::default()
    };
    let doc = Document::parse(
        b"<X3D><Scene><Inline url='\"a.x3d\"'/></Scene></X3D>",
        resolver,
        options,
    )
    .unwrap();
    let mut s = start(doc);
    s.tick(0.).unwrap();
    assert!(s.viewpoints().unwrap().is_empty());
    *ready.lock().unwrap() = true;
    std::thread::spawn(move || {
        s.tick(1.).unwrap();
        s.tick(2.).unwrap();
    })
    .join()
    .unwrap();
    let seen = seen.lock().unwrap();
    assert_eq!(
        seen[0],
        (
            "https://a.example/worlds/a.x3d".into(),
            ResourceKind::Inline
        )
    );
    // The redirect moved the base of the nested url.
    assert!(
        seen.iter()
            .any(|(u, _)| u == "https://b.example/moved/next.x3d"),
        "{seen:?}"
    );
}

#[test]
fn a_failed_inline_is_reported_once() {
    let mut s = start(world("<Inline DEF='I' url='\"gone.x3d\"'/>"));
    s.tick(0.).unwrap();
    let problems = s.take_load_problems().unwrap();
    assert!(problems.iter().any(|p| p.node_def == "I"), "{problems:?}");
    assert!(s.take_load_problems().unwrap().is_empty());
}

#[test]
fn clicking_an_anchor_makes_an_event() {
    let mut s = start(world(
        "<Anchor url='\"a.x3d\" \"b.x3d\"' parameter='\"target=_blank\"' description='go'>\
         <Shape><Box/></Shape></Anchor>",
    ));
    let mut time = 0.;
    s.tick(time).unwrap();
    s.set_pointer(at(200., 100., false)).unwrap();
    let target = s.target().unwrap();
    assert!(target.anchor && !target.sensor && target.point.is_some());
    assert_eq!(target.description, "go");
    // The default view is 10 m from a 2 m box: x = 20 is far to its left.
    s.set_pointer(at(20., 100., false)).unwrap();
    assert!(s.target().unwrap().point.is_none());
    click(&mut s, 200., 100., &mut time);
    let events = s.take_events();
    let [Event::Anchor(request)] = &events[..] else {
        panic!("{} events", events.len())
    };
    assert_eq!(request.urls, ["a.x3d", "b.x3d"]);
    assert_eq!(request.parameters, ["target=_blank"]);
    assert!(s.take_events().is_empty());
}

#[test]
fn pointers_reach_the_layer_they_are_over() {
    let layer = |left, right, name: &str| {
        format!(
            "<Layer><Viewport containerField='viewport' clipBoundary='{left} {right} 0 1'/>\
             <Viewpoint position='0 0 {}'/><Anchor url='\"{name}.x3d\"'><Shape><Box/></Shape></Anchor></Layer>",
            if name == "left" { 10 } else { 40 }
        )
    };
    let scene = format!(
        "<LayerSet activeLayer='1' order='1 2'>{}{}</LayerSet>",
        layer("0", "0.5", "left"),
        layer("0.5", "1", "right")
    );
    let mut s = start(world(&scene));
    let mut time = 0.;
    s.tick(time).unwrap();
    for (x, name) in [(100., "left.x3d"), (300., "right.x3d")] {
        click(&mut s, x, 100., &mut time);
        let events = s.take_events();
        let [Event::Anchor(request)] = &events[..] else {
            panic!("{name}: {} events", events.len())
        };
        assert_eq!(request.urls, [name]);
    }
}

#[test]
fn navigation_moves_the_camera_and_comes_back() {
    let mut s = start(world(
        "<Viewpoint description='near' position='0 0 10'/>\
         <ViewpointGroup description='far away' center='0 0 9999' size='1 1 1'>\
         <Viewpoint description='hidden'/></ViewpointGroup>\
         <Viewpoint description='far' position='0 0 50'/>\
         <NavigationInfo type='\"EXAMINE\" \"FLY\"'/><Shape><Box/></Shape>",
    ));
    s.tick(0.).unwrap();
    let views = s.viewpoints().unwrap();
    let listed: Vec<_> = views
        .iter()
        .filter(|v| v.listed)
        .map(|v| &v.description[..])
        .collect();
    assert_eq!(listed, ["near", "far"]);
    assert_eq!(views[1].groups, ["far away"]);
    let nav = s.navigation().unwrap();
    assert_eq!((nav.mode, nav.viewpoint), (NavMode::Examine, Some(0)));
    assert!(nav.offered.contains(&NavMode::Fly) && !nav.offered.contains(&NavMode::Walk));

    let depth = |s: &Session| s.camera().unwrap().view[14];
    let first = depth(&s);
    s.zoom(0.5).unwrap();
    s.tick(1.).unwrap();
    assert!(depth(&s) > first, "zooming in moves the eye closer");
    let offset = s.view_offset().unwrap();
    s.reset_view().unwrap();
    s.tick(2.).unwrap();
    assert!((depth(&s) - first).abs() < 1e-4);
    s.set_view_offset(&offset).unwrap();
    s.tick(3.).unwrap();
    assert!(depth(&s) > first);
    s.set_navigation(Some(NavMode::Fly)).unwrap();
    s.tick(4.).unwrap();
    assert_eq!(s.navigation().unwrap().mode, NavMode::Fly);
    s.nav_key(NavKey::Forward, true).unwrap();
    s.tick(5.).unwrap();
    let flown = depth(&s);
    s.tick(6.).unwrap();
    assert!(depth(&s) > flown);
    assert_eq!(s.bind_viewpoint(9).unwrap_err().status, Status::NotFound);
}

#[test]
fn scripts_read_keys_print_and_ask_for_worlds() {
    if !has_feature(sys::X3D_FEATURE_SCRIPT_ENGINE) {
        return;
    }
    let mut s = start(world(
        "<KeySensor DEF='K'/><Script DEF='S' directOutput='true'>\
         <field name='key' type='SFString' accessType='inputOnly'/>\
         <field name='act' type='SFInt32' accessType='inputOnly'/><![CDATA[ecmascript:\
         function key(v) { Browser.print('key ' + v); Browser.loadURL(new MFString('n.x3d'), new MFString('target=t')); }\
         function act(v) { Browser.print('act ' + v); \
           Browser.replaceWorld(Browser.createVrmlFromString(\"Viewpoint { description 'made' }\".replace(/'/g, '\"'))); }\
         ]]></Script>\
         <ROUTE fromNode='K' fromField='keyPress' toNode='S' toField='key'/>\
         <ROUTE fromNode='K' fromField='actionKeyPress' toNode='S' toField='act'/>",
    ));
    s.tick(0.).unwrap();
    s.key(Key::Char('\u{e9}'), true).unwrap();
    s.tick(1.).unwrap();
    s.key(Key::Home, true).unwrap();
    s.tick(2.).unwrap();
    assert_eq!(
        s.key(Key::Function(13), true).unwrap_err().status,
        Status::Argument
    );
    let log = s.take_script_log().unwrap();
    assert!(
        log.contains("key \u{e9}") && log.contains("act 13"),
        "{log}"
    );
    let mut events = s.take_events().into_iter();
    let Some(Event::LoadUrl(request)) = events.next() else {
        panic!("no loadURL: {log}")
    };
    assert_eq!(
        (&request.urls[0][..], &request.parameters[0][..]),
        ("n.x3d", "target=t")
    );
    let Some(Event::ReplaceWorld(next)) = events.next() else {
        panic!("no replaceWorld: {log}")
    };
    // The new world outlives the session that made it.
    drop(s);
    let mut next = start(next.unwrap());
    next.tick(0.).unwrap();
    assert_eq!(next.viewpoints().unwrap()[0].description, "made");
}

#[test]
fn sound_needs_the_audio_option() {
    let mut samples = [1.; 2 * 512 + 1];
    let mut quiet = start(world("<Group/>"));
    assert_eq!(
        quiet
            .render_audio(&mut samples, 2, 48000.)
            .unwrap_err()
            .status,
        Status::Unsupported
    );
    let mut s = world(
        "<Transform translation='0 0 9'><Sound maxBack='100' maxFront='100' minBack='50' minFront='50'>\
         <AudioClip DEF='A' loop='true' url='\"tone.wav\"'/></Sound></Transform>",
    )
    .start(SessionOptions { audio: true, ..Default::default() })
    .unwrap();
    s.tick(0.).unwrap();
    s.render_audio(&mut samples, 2, 48000.).unwrap();
    assert_eq!(samples, [0.; 2 * 512 + 1]);
}

#[test]
fn imports_report_bad_bytes() {
    let error = Document::import_gltf(b"{}", "m", "", NoResolver)
        .err()
        .unwrap();
    assert_eq!(error.status, Status::Parse);
    assert_eq!(
        Document::import_splats(b"no", "s").err().unwrap().status,
        Status::Parse
    );
    let gltf =
        br#"{"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],"nodes":[{"name":"N"}]}"#;
    start(Document::import_gltf(gltf, "m", "", NoResolver).unwrap().0)
        .tick(0.)
        .unwrap();
}

#[test]
fn a_movie_decodes_apart_from_its_world() {
    if !has_feature(sys::X3D_FEATURE_MOVIES) {
        assert_eq!(Movie::open(b"").err().unwrap().status, Status::Unsupported);
        return;
    }
    assert_eq!(
        Movie::open(b"no movie").err().unwrap().status,
        Status::Parse
    );
    let bytes = include_bytes!("../../../../runtime/io/plmpeg/tests/fixtures/gop_stereo.mpg");
    let mut s = world(
        "<Sound><MovieTexture DEF='M' containerField='source' loop='true' url='\"a.mpg\" \"b.mpg\"'/></Sound>\
         <Shape><Appearance><MovieTexture url='\"c.mpg\"' load='false'/></Appearance><Box/></Shape>",
    )
    .start(SessionOptions { audio: true, ..Default::default() })
    .unwrap();
    s.tick(1.).unwrap();
    let list = s.movies().unwrap();
    assert_eq!(list.len(), 2);
    assert_eq!(list[0].urls, ["a.mpg", "b.mpg"]);
    assert!(list[1].urls.is_empty() && list[0].key != list[1].key);

    let mut movie = std::thread::spawn(move || Movie::open(bytes).unwrap())
        .join()
        .unwrap();
    let info = movie.info();
    assert_eq!((info.size, info.sound_channels), ([48, 32], 2));
    let first = movie.frame(0.).unwrap().rgba.to_vec();
    assert_eq!(first.len(), 48 * 32 * 4);
    let last = movie.frame(f64::INFINITY).unwrap();
    assert!((last.time - 1.96).abs() < 1e-9 && last.rgba != first);

    s.set_movie(&list[0], Some(&movie.source())).unwrap();
    drop(movie);
    s.tick(1.5).unwrap();
    assert!(s.movies().unwrap()[0].same_source(&list[0]));
    let mut samples = [0.; 2 * 512];
    s.render_audio(&mut samples, 2, 32000.).unwrap();
    assert!(samples.iter().any(|x| x.abs() > 0.01));
    s.set_movie(&list[0], None).unwrap();
    s.render_audio(&mut samples, 2, 32000.).unwrap();
    assert_eq!(samples, [0.; 2 * 512]);
}

#[test]
fn a_refresh_asks_for_new_bytes() {
    let seen = Arc::new(Mutex::new(Vec::new()));
    let log = seen.clone();
    let mut s = start(parse(
        "<Inline url='\"cam.x3d\"' autoRefresh='1'/>",
        move |r: ResourceRequest| {
            log.lock().unwrap().push(r.refresh);
            Answer::ready(b"<X3D><Scene><Group/></Scene></X3D>".as_slice())
        },
    ));
    for time in [0., 0.5, 1., 2.] {
        s.tick(time).unwrap();
    }
    let mut seen = seen.lock().unwrap();
    assert_eq!(seen[0], 0, "{seen:?}");
    seen.dedup();
    assert_eq!(seen.len(), 3, "{seen:?}");
    assert!(seen.is_sorted(), "{seen:?}");
}

#[test]
fn scripts_and_the_program_share_the_browser() {
    if !has_feature(sys::X3D_FEATURE_SCRIPT_ENGINE) {
        return;
    }
    let scene = "<Script><![CDATA[ecmascript:
        function initialize() {
            Browser.setBrowserOption('TextureQuality', 'low');
            Browser.setDescription(Browser.renderingProperties.MaxTextureSize + ' ' +
                Browser.getBrowserOption('TextureQuality') + Browser.setBrowserOption('Shading', 'Flat'));
        }]]></Script>";
    let options = SessionOptions {
        browser_options: vec![("TextureQuality".into(), "High".into())],
        rendering: Some(RenderingProperties {
            max_texture_size: [4096, 2048],
            ..Default::default()
        }),
        script_tick_budget: Some(std::time::Duration::from_millis(100)),
        ..Default::default()
    };
    let mut s = world(scene).start(options).unwrap();
    s.tick(0.).unwrap();
    assert_eq!(s.description().unwrap(), "4096x2048 Lowfalse");
    assert_eq!(s.browser_option("TextureQuality").unwrap(), "Low");
    let missing = s.browser_option("Shading").unwrap_err();
    assert_eq!(missing.status, Status::NotFound);
    s.set_browser_option("Shading", "Gouraud").unwrap();
    assert_eq!(s.browser_option("Shading").unwrap(), "Gouraud");
    let bad = s.set_browser_option("Shading", "Nice").unwrap_err();
    assert_eq!(bad.status, Status::Argument);
    s.set_description("mine").unwrap();
    assert_eq!(s.description().unwrap(), "mine");
}

#[test]
fn viewpoint_steps_and_a_held_look_move_the_view() {
    let views: String = (0..3)
        .map(|n| format!("<Viewpoint description='{n}' position='{n} 0 10'/>"))
        .collect();
    let mut s = start(world(&format!("<NavigationInfo type='\"FLY\"'/>{views}")));
    s.tick(0.).unwrap();
    let bound = |s: &Session| s.navigation().unwrap().viewpoint;
    let mut time = 0.;
    for (steps, index) in [
        (vec![ViewpointStep::Last], 2),
        (vec![ViewpointStep::Next], 0),
        (vec![ViewpointStep::Previous, ViewpointStep::Previous], 1),
        (vec![ViewpointStep::First], 0),
    ] {
        for step in steps {
            s.change_viewpoint(step, None).unwrap();
        }
        time += 1.;
        s.tick(time).unwrap();
        assert_eq!(bound(&s), Some(index));
    }
    let bad = s
        .change_viewpoint(ViewpointStep::Next, Some(3))
        .unwrap_err();
    assert_eq!(bad.status, Status::NotFound);

    s.look(1., 0.).unwrap();
    s.tick(time + 0.25).unwrap();
    let view = s.camera().unwrap().view;
    // The third row holds the backward axis: half a radian to the right.
    assert!((view[2] + 0.5f32.sin()).abs() < 1e-3, "{view:?}");
    assert!(s.look(f32::NAN, 0.).is_err());
}

#[test]
fn a_tileset_streams_into_a_running_world() {
    let json = br#"{"asset": {"version": "1.1"}, "geometricError": 9, "root": {
        "boundingVolume": {"sphere": [0, 0, 0, 1]}, "geometricError": 0,
        "contents": [{"uri": "box.gltf"}, {"uri": "gone.gltf"}]}}"#;
    let model = br#"{"asset": {"version": "2.0"}, "scene": 0, "scenes": [{"nodes": [0]}],
        "nodes": [{"name": "Empty"}]}"#;
    let mut asked = 0;
    let resolver = move |request: ResourceRequest| {
        asked += 1;
        match request.url {
            _ if asked == 1 => Answer::Pending,
            "http://a.b/box.gltf" => Answer::ready(&model[..]),
            _ => Answer::Failed,
        }
    };
    let frame = tileset_frame(json).unwrap();
    assert_eq!((frame.origin, frame.radius), ([0.; 3], 1.));
    assert_eq!(tileset_frame(b"{}").unwrap_err().status, Status::Parse);
    let options = TilesetOptions {
        origin: frame.origin,
        basis: Some(frame.basis),
        ..Default::default()
    };
    let mut tiles = Tileset::new(json, "http://a.b/tileset.json", resolver, &options).unwrap();
    let mut s = start(world("<Group DEF='Tiles'/>"));
    s.tick(0.).unwrap();
    let camera = s.camera().unwrap();
    let mut select = || tiles.tick(&camera, [400, 200], 16.).unwrap();
    assert!(select().pending().unwrap());
    let shown = (0..9)
        .map(|_| select())
        .find(|shown| !shown.pending().unwrap())
        .unwrap();
    assert_eq!(shown.count().unwrap(), 1);
    let errors = shown.errors().unwrap();
    assert!(
        errors.len() == 1 && errors[0].contains("gone.gltf"),
        "{errors:?}"
    );

    let mut time = 0.;
    for (tiles, there) in [(Some(&shown), 1), (None, 0)] {
        s.show_tiles("Tiles", tiles).unwrap();
        time += 1.;
        s.tick(time).unwrap();
        let children = out(|p| unsafe {
            let mut group = std::ptr::null();
            check(sys::x3d_session_find_def(
                s.as_ptr(),
                c"Tiles".as_ptr(),
                &mut group,
            ))
            .unwrap();
            sys::x3d_session_child_count(s.as_ptr(), group, c"children".as_ptr(), p)
        });
        assert_eq!(children.unwrap(), there);
    }
    let missing = s.show_tiles("Nowhere", Some(&shown)).unwrap_err();
    assert_eq!(missing.status, Status::NotFound);
}

#[test]
fn the_nodes_of_a_world_are_listed_and_read() {
    const WORLD: &str = "
        <ProtoDeclare name='Hut'><ProtoInterface>
            <field name='height' type='SFFloat' accessType='inputOutput' value='3'/>
            <field name='place' type='SFVec3f' accessType='inputOutput' value='0 7 0'/>
          </ProtoInterface><ProtoBody><Transform><IS>
            <connect nodeField='translation' protoField='place'/></IS></Transform></ProtoBody></ProtoDeclare>
        <Transform DEF='Mover' translation='1 2.5 0'>
          <Shape><IndexedFaceSet coordIndex='0 1 2 -1'>
            <Coordinate DEF='Points' point='0 0 0 1 0 0 0 1 0'/></IndexedFaceSet></Shape>
        </Transform>
        <ProtoInstance name='Hut'/>
        <TimeSensor DEF='Clock' cycleInterval='4' loop='true'/>
        <Script DEF='Code'><field name='words' type='MFString' accessType='initializeOnly' value='\"a\" \"b\"'/></Script>";
    let mut s = start(world(WORLD));
    s.tick(0.).unwrap();
    let list = |s: &Session, open: &[Node]| {
        let line =
            |r: &OutlineRow| format!("{}{}{}", " ".repeat(r.depth), r.node_type, r.proto_name);
        s.outline(open, 100)
            .unwrap()
            .rows
            .iter()
            .map(line)
            .collect::<Vec<_>>()
    };
    assert_eq!(
        list(&s, &[]),
        ["Transform", "TransformHut", "TimeSensor", "Script"]
    );
    let find = |path| s.find_path(path).unwrap();
    let mover = find("Mover");
    let first = s.outline(&[], 1).unwrap();
    assert!(first.truncated && first.rows[0].has_children);
    assert_eq!(
        (first.rows[0].node, first.rows[0].def.as_str()),
        (mover, "Mover")
    );
    assert_eq!(s.node_path(mover).unwrap(), "Mover");
    let shape = s.outline(&[mover], 100).unwrap().rows[1].clone();
    assert_eq!(
        (shape.field.as_str(), shape.index, shape.depth),
        ("children", 0, 1)
    );

    let fields = s.fields(mover).unwrap();
    let translation = fields.iter().find(|f| f.name == "translation").unwrap();
    assert_eq!(
        (translation.field_type, translation.access),
        ("SFVec3f", Access::InputOutput)
    );
    let text = |node, field, most| s.field_text(node, field, most).unwrap().0;
    assert_eq!(text(mover, "translation", 9), "1 2.5 0");
    let points = s.field_text(find("Points"), "point", 2).unwrap();
    assert_eq!(points, ("0 0 0, 1 0 0".into(), 3));
    assert_eq!(text(find("Clock"), "loop", 9), "true");
    assert_eq!(text(find("Code"), "words", 9), r#""a", "b""#);
    assert!(
        s.fields(find("Code"))
            .unwrap()
            .iter()
            .any(|f| f.name == "words")
    );
    let of_nodes = s.field_text(mover, "children", 9).unwrap_err();
    assert_eq!(of_nodes.status, Status::Unsupported);
    let hut = s.outline(&[], 100).unwrap().rows[1].node;
    let names: Vec<_> = s.fields(hut).unwrap().into_iter().map(|f| f.name).collect();
    assert_eq!(names, ["metadata", "height", "place"]);
    assert_eq!(text(hut, "height", 9), "3");
    assert_eq!(text(hut, "place", 9), "0 7 0");

    let other = start(world(WORLD));
    assert_eq!(other.fields(mover).unwrap_err().status, Status::Argument);
}

#[test]
fn the_node_under_the_pointer_is_found() {
    let mut s = start(world(
        "<Viewpoint position='0 0 5'/><Group DEF='Outer'><Shape DEF='Seen'><Box/></Shape></Group>",
    ));
    s.tick(0.).unwrap();
    assert!(s.nodes_at_pointer().unwrap().is_empty());
    s.set_pointer(at(200., 100., false)).unwrap();
    let path = s.nodes_at_pointer().unwrap();
    let names: Vec<_> = path.iter().map(|n| s.node_path(*n).unwrap()).collect();
    assert_eq!(names, ["Outer", "Seen"]);
    s.set_pointer(at(2., 2., false)).unwrap();
    assert!(s.nodes_at_pointer().unwrap().is_empty());
}

#[test]
fn fields_are_set_from_text() {
    let mut s = start(world(
        "<ProtoDeclare name='Hut'><ProtoInterface>
            <field name='place' type='SFVec3f' accessType='inputOutput' value='0 7 0'/>
          </ProtoInterface><ProtoBody><Transform DEF='Inner'><IS>
            <connect nodeField='translation' protoField='place'/></IS></Transform></ProtoBody></ProtoDeclare>
        <ProtoInstance name='Hut' DEF='H'/>
        <Shape><Text DEF='T' string='\"a\"'><FontStyle DEF='F'/></Text></Shape>
        <Material DEF='M'/><TimeSensor DEF='Clock'/><Coordinate DEF='C'/><Switch DEF='W'/>",
    ));
    s.tick(0.).unwrap();
    let mut time = 0.;
    for (node, field, text, then) in [
        ("H", "place", "1, 2 3", "1 2 3"),
        (
            "T",
            "string",
            r#""x \"y\"\n\\" "é", "z""#,
            r#""x \"y\"\n\\", "é", "z""#,
        ),
        ("T", "string", "plain words", r#""plain words""#),
        ("T", "string", "", ""),
        ("Clock", "loop", "true", "true"),
        ("Clock", "cycleInterval", "2.5", "2.5"),
        ("W", "whichChoice", "3", "3"),
        ("C", "point", "0 0 0, 1e2 0 -1", "0 0 0, 100 0 -1"),
    ] {
        let node = s.find_path(node).unwrap();
        s.set_field_text(node, field, text).unwrap();
        time += 1.;
        s.tick(time).unwrap();
        assert_eq!(s.field_text(node, field, 9).unwrap().0, then, "{field}");
    }
    let mut refused = |node: &str, field, text| {
        let node = s.find_path(node).unwrap();
        s.set_field_text(node, field, text).unwrap_err().status
    };
    for (node, field, text) in [
        ("C", "point", "0 0"),
        ("H", "place", "1 2 3 4 5 6"),
        ("H", "place", "1 inf 3"),
        ("H", "place", "1 1e99 3"),
        ("H", "place", ""),
        ("W", "whichChoice", "1.5"),
        ("Clock", "loop", "yes"),
        ("T", "string", r#""a" b"#),
        ("T", "string", r#""a"#),
    ] {
        assert_eq!(refused(node, field, text), Status::Argument, "{text}");
    }
    assert_eq!(refused("Clock", "time", "1"), Status::NotWritable);
    assert_eq!(refused("T", "fontStyle", "x"), Status::Unsupported);
}

#[test]
fn a_change_goes_into_the_document() {
    let text = "<Transform><Shape DEF='A b'><Box/></Shape>\
        <Transform><Shape><Text string='\"x\"'/></Shape></Transform></Transform>\
        <ProtoDeclare name='Hut'><ProtoInterface><field name='height' type='SFFloat' \
        accessType='inputOutput' value='3'/></ProtoInterface><ProtoBody><Group>\
        <Transform><Shape/></Transform></Group></ProtoBody></ProtoDeclare><ProtoInstance name='Hut'/>";
    let mut s = start(world(text));
    s.tick(0.).unwrap();
    let rows = s.outline(&[], 10).unwrap().rows;
    let open = |s: &Session, node| s.outline(&[node], 100).unwrap().rows;
    let hut = rows[1].node;
    let paths = |s: &Session| {
        let top = open(s, rows[0].node);
        let inner = s.outline(&[rows[0].node, top[2].node], 100).unwrap().rows;
        let shape = inner[3].node;
        let deep = s.outline(&[rows[0].node, top[2].node, shape], 100).unwrap();
        let words = deep.rows.iter().find(|r| r.node_type == "Text").unwrap();
        let body = open(s, hut).into_iter().find(|r| r.depth == 1);
        [
            rows[0].node,
            top[1].node,
            words.node,
            hut,
            body.unwrap().node,
        ]
        .map(|node| s.node_path(node).unwrap())
    };
    let [group, shape, words, hut, body] = paths(&s);

    let mut doc = world(text);
    let mut set = |path: &str, kind: &str, field: &str, text: &str| {
        doc.set_field_text(path, kind, field, text)
            .map_err(|e| e.status)
    };
    assert_eq!(set(&group, "Transform", "translation", "1, 2 3"), Ok(()));
    assert_eq!(set(&shape, "Shape", "visible", "FALSE"), Ok(()));
    assert_eq!(set(&words, "Text", "string", r#""a\"b", "c\\d""#), Ok(()));
    assert_eq!(set(&hut, "Hut", "height", "7"), Ok(()));
    assert!(set(&body, "Transform", "scale", "2 2 2").is_err());
    assert_eq!(
        set(&group, "Group", "visible", "false"),
        Err(Status::NotFound)
    );
    assert!(set("Room::Lamp", "Shape", "visible", "false").is_err());
    assert!(set("/roots/x", "Shape", "visible", "false").is_err());
    let mut again = start(doc);
    again.tick(0.).unwrap();
    let text = |path: &str, field: &str| {
        let node = again.find_path(path).unwrap();
        again.field_text(node, field, 9).unwrap().0
    };
    assert_eq!(text(&group, "translation"), "1 2 3");
    assert_eq!(text(&shape, "visible"), "false");
    assert_eq!(text(&words, "string"), r#""a\"b", "c\\d""#);
    assert_eq!(text(&hut, "height"), "7");
}

#[test]
fn child_counts_tell_where_a_scene_has_other_nodes() {
    let script = |code| {
        format!(
            "<Group/><Transform><Shape><Box/></Shape><Shape DEF='Named'/></Transform>
             <Script directOutput='true'><![CDATA[ecmascript: function initialize() {{ {code} }}]]></Script>"
        )
    };
    let path = "/roots/1/children/0/geometry/0";
    let mut document = world(&script(""));
    let mut s = start(world(&script("")));
    s.tick(0.).unwrap();
    assert_eq!(s.child_counts(path), [3, 2, 1]);
    assert_eq!(document.child_counts(path), [3, 2, 1]);
    assert!(s.child_counts("Named").is_empty() && document.child_counts("Named").is_empty());

    let remove = "var s = Browser.currentScene; s.removeRootNode(s.rootNodes[0]);";
    let mut s = start(world(&script(remove)));
    s.tick(0.).unwrap();
    let path = "/roots/0/children/0";
    assert_eq!(s.child_counts(path), [2, 2]);
    assert_eq!(document.child_counts(path), [3, 0]);
}

#[test]
fn hints_name_valid_content_without_effect() {
    let mut s = start(world("<TimeSensor DEF='Clock' loop='true'/>"));
    s.tick(0.0).unwrap();
    let hints = s.hints().unwrap();
    assert!(hints.iter().all(|h| h.severity == Severity::Hint));
    assert!(
        hints.iter().any(|h| h.message.contains("Clock")),
        "{hints:?}"
    );
}

#[test]
fn the_running_world_as_text() {
    let mut s = start(world("<Transform DEF='T'/><Group DEF='G'/>"));
    let node = s.find_path("T").unwrap();
    s.set_field_text(node, "translation", "1 2 3").unwrap();
    s.tick(1.0).unwrap();
    let text = |s: &mut Session, node, encoding| {
        let (text, omitted) = s.write(node, encoding).unwrap();
        assert!(omitted.is_empty(), "{omitted:?}");
        String::from_utf8(text).unwrap()
    };
    let whole = text(&mut s, None, Encoding::Xml);
    assert!(
        whole.contains("1 2 3") && whole.contains("Group"),
        "{whole}"
    );
    let part = text(&mut s, Some(node), Encoding::ClassicVrml);
    assert!(
        part.starts_with("#X3D") && !part.contains("Group"),
        "{part}"
    );
    let refused = s.write(None, Encoding::Vrml97).unwrap_err();
    assert_eq!(refused.status, Status::Argument);
}

#[test]
fn a_landing_body_is_reported_and_followed() {
    let scene = "<Transform DEF='Visual'/><RigidBodyCollection>\
        <RigidBody DEF='Floor' containerField='bodies' fixed='true' position='0 -0.5 0'>\
        <CollidableShape containerField='geometry'><Shape containerField='shape'>\
        <Box size='20 1 20'/></Shape></CollidableShape></RigidBody>\
        <RigidBody DEF='Ball' containerField='bodies' position='0 1 0'>\
        <CollidableShape containerField='geometry'><Shape containerField='shape'>\
        <Sphere radius='0.5'/></Shape></CollidableShape></RigidBody></RigidBodyCollection>";
    let quiet = start(world(scene));
    assert_eq!(quiet.contacts().unwrap_err().status, Status::Unsupported);
    if !has_feature(sys::X3D_FEATURE_PHYSICS) {
        return;
    }
    let options = SessionOptions {
        contacts: true,
        ..Default::default()
    };
    let mut s = world(scene).start(options).unwrap();
    let [ball, floor, visual] = ["Ball", "Floor", "Visual"].map(|def| s.find_path(def).unwrap());
    s.follow_body(visual, ball).unwrap();
    let mut landings = Vec::new();
    for frame in 0..60 {
        s.tick(f64::from(frame) / 60.).unwrap();
        let began = |c: &Contact| c.phase == ContactPhase::Began;
        landings.extend(s.contacts().unwrap().into_iter().filter(began));
    }
    assert_eq!(landings.len(), 1, "{landings:?}");
    let (_, hit) = landings[0].of(ball).unwrap();
    assert_eq!(hit.body, Some(floor));
    assert!(landings[0].approach_speed > 2.5 && landings[0].impulse > 0.);
    let (at, _) = s.field_text(visual, "translation", 100).unwrap();
    let height: f32 = at.split_whitespace().nth(1).unwrap().parse().unwrap();
    assert!((height - 0.5).abs() < 0.05, "{at}");
}
