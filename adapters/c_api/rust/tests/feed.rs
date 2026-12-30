use std::sync::{Arc, Mutex};
use x3d::*;

fn start(scene: &str) -> Session {
    let text = format!("<X3D version='4.0' profile='Full'><Scene>{scene}</Scene></X3D>");
    let doc = Document::parse(text.as_bytes(), NoResolver, LoadOptions::default()).unwrap();
    let options = SessionOptions {
        size: [400, 200],
        ..Default::default()
    };
    let mut session = doc.start(options).unwrap();
    session.tick(0.).unwrap();
    session
}

#[test]
fn a_renderer_reads_items_and_follows_them() {
    let mut s = start(
        "<DirectionalLight/>
         <Transform DEF='Table' translation='1 2 3'><Shape DEF='Top'>
           <Appearance><Material DEF='Wood' diffuseColor='0.5 0.25 0' transparency='0.5'/>
             <PixelTexture image='1 2 3 0xFF0000 0x00FF00'/></Appearance>
           <IndexedFaceSet coordIndex='0 1 2 -1'><Coordinate point='0 0 0 1 0 0 0 1 0'/>
             <Color color='1 0 0 0 1 0 0 0 1'/><TextureCoordinate point='0 0 1 0 0 1'/></IndexedFaceSet>
         </Shape></Transform>",
    );
    let first = s.snapshot().unwrap();
    let [item] = first.added[..] else {
        panic!("{first:?}")
    };
    assert_eq!(s.item_order().unwrap(), [item]);
    assert_eq!(s.item_transform(item).unwrap()[12..15], [1., 2., 3.]);
    let path = s.item_path(item).unwrap();
    let names: Vec<_> = path.iter().map(|step| step.def.as_str()).collect();
    assert_eq!(names, ["Table", "Top"]);
    assert_eq!(path[1].field, "children");
    let table = path[0].node.unwrap();
    assert_eq!(s.node_type(table).unwrap(), "Transform");
    assert_eq!(s.find_def("Table").unwrap(), table);

    let mesh = s.item_mesh(item).unwrap();
    assert_eq!(mesh.positions(), [[0., 0., 0.], [1., 0., 0.], [0., 1., 0.]]);
    assert_eq!(mesh.indices(), [0, 1, 2]);
    assert_eq!(mesh.normals().unwrap(), [[0., 0., 1.]; 3]);
    assert_eq!(mesh.colors().unwrap()[1], [0., 1., 0., 1.]);
    assert_eq!(mesh.texcoord_set(0).unwrap()[1], [1., 0.]);
    assert_eq!(mesh.texcoord_set(0), mesh.texcoords());
    assert!(mesh.texcoord_set(1).is_none() && mesh.fog_depths().is_none());
    assert_eq!(mesh.topology, sys::X3D_TOPOLOGY_TRIANGLES);

    let material = s.item_material(item).unwrap();
    assert_eq!(material.diffuse, [0.5, 0.25, 0.]);
    assert_eq!(material.transparency, 0.5);
    assert!(material.back().unwrap().is_none());
    let textures = material.textures().unwrap();
    assert_eq!(textures[0].slot, sys::X3D_TEXTURE_SLOT_BASE_COLOR);
    assert_eq!(
        textures[0].pixels().unwrap(),
        [255, 0, 0, 255, 0, 255, 0, 255]
    );
    assert!(textures[0].urls().is_empty() && textures[0].multi_mode().is_empty());

    assert_eq!(s.lights().unwrap().len(), 1);
    assert_eq!(s.item_lights(item).unwrap(), [0]);

    let wood = s.find_def("Wood").unwrap();
    s.set_field(wood, "diffuseColor", [1., 1., 1.]).unwrap();
    s.set_field(table, "translation", [0., 0., 0.]).unwrap();
    s.tick(1.).unwrap();
    let changes = s.delta().unwrap();
    assert_eq!(changes.updated_material, [item]);
    assert_eq!(changes.updated_transform, [item]);
    assert!(changes.added.is_empty() && changes.replacement == 0);
    assert_eq!(s.item_transform(item).unwrap()[12..15], [0., 0., 0.]);

    s.remove(None, "", 1).unwrap();
    assert_eq!(s.item_path(item).unwrap_err().status, Status::Detached);
    s.tick(2.).unwrap();
    assert_eq!(s.delta().unwrap().removed, [item]);
    assert_eq!(
        s.item_mesh(item).err().unwrap().status,
        Status::NotFound,
        "the item is gone"
    );
    drop(s);
    assert_eq!(mesh.positions().len(), 3);
    assert_eq!(material.textures().unwrap().len(), 1);
}

#[test]
fn materials_have_a_back_and_urls() {
    let mut s = start(
        "<Shape><Appearance><Material/>
           <Material containerField='backMaterial' diffuseColor='0 1 0'>
             <ImageTexture containerField='diffuseTexture' url='\"a.png\" \"b.png\"'/></Material>
         </Appearance><Box/></Shape>",
    );
    let item = s.snapshot().unwrap().added[0];
    let material = s.item_material(item).unwrap();
    let back = material.back().unwrap().unwrap();
    assert_eq!(back.diffuse, [0., 1., 0.]);
    let textures = back.textures().unwrap();
    assert_eq!(textures[0].urls(), ["a.png", "b.png"]);
    assert!(textures[0].pixels().is_none());
}

#[test]
fn layers_have_a_camera_and_an_environment() {
    let mut s = start(
        "<LayerSet activeLayer='2' order='1 2'>
           <Layer viewport='CLAMP'><Viewport clipBoundary='0 0.5 0 1'/>
             <Background skyColor='1 0 0 0 0 1' skyAngle='1.5' groundColor='0 1 0' frontUrl='\"f.png\"'/>
             <Shape><Box/></Shape></Layer>
           <Layer><Viewpoint position='0 0 7'/><NavigationInfo headlight='false'/>
             <Fog visibilityRange='20'/><Shape><Sphere/></Shape></Layer>
         </LayerSet>",
    );
    s.snapshot().unwrap();
    let layers = s.layers().unwrap();
    assert_eq!(layers.len(), 2);
    assert_eq!((layers[0].ordinal, layers[1].ordinal), (1, 2));
    assert_eq!(layers[0].viewport, [0., 0.5, 0., 1.]);
    assert!(layers[0].headlight && !layers[0].active);
    assert!(!layers[1].headlight && layers[1].active);
    assert_eq!(s.layer_camera(1).unwrap().view[14], -7.);

    let red = s.layer_environment(0).unwrap();
    let (colors, angles) = red.sky();
    assert_eq!(colors, [[1., 0., 0.], [0., 0., 1.]]);
    assert_eq!(angles, [1.5]);
    assert_eq!(red.ground().0, [[0., 1., 0.]]);
    assert_eq!(red.face(0).unwrap().unwrap().urls(), ["f.png"]);
    assert!(red.face(1).unwrap().is_none());
    let fog = s.layer_environment(1).unwrap();
    assert_eq!(fog.fog_visibility_range, 20.);
    assert!(fog.sky().0.is_empty() || fog.has_background == 0);

    let matrix = projection(&s.layer_camera(1).unwrap(), 2.).unwrap();
    assert_eq!(matrix[5] / matrix[0], 2.);
}

#[test]
fn closures_hear_fields() {
    let mut s = start("<Transform DEF='Lift'/><Transform DEF='Other'/>");
    let lift = s.find_def("Lift").unwrap();
    let heard = Arc::new(Mutex::new(Vec::new()));
    let hear = |heard: &Arc<Mutex<Vec<[f32; 3]>>>| {
        let heard = heard.clone();
        move |at: [f32; 3]| heard.lock().unwrap().push(at)
    };
    let one = s.listen(lift, "translation", hear(&heard)).unwrap();
    let two = s.listen(lift, "scale_changed", hear(&heard)).unwrap();
    assert_ne!(one, two);
    s.set_field(lift, "translation", [0., 1., 0.]).unwrap();
    s.tick(1.).unwrap();
    s.set_field(lift, "scale", [2., 2., 2.]).unwrap();
    s.tick(2.).unwrap();
    s.stop_listening(one).unwrap();
    assert_eq!(s.stop_listening(one).unwrap_err().status, Status::NotFound);
    s.set_field(lift, "translation", [0., 5., 0.]).unwrap();
    s.tick(3.).unwrap();
    assert_eq!(*heard.lock().unwrap(), [[0., 1., 0.], [2., 2., 2.]]);
    assert_eq!(Arc::strong_count(&heard), 2);

    let wrong = s.listen(lift, "translation", |_: f32| ()).unwrap_err();
    assert_eq!(wrong.status, Status::Type);
    assert!(wrong.message.contains("SFVec3f"), "{wrong}");
    let missing = s.listen(lift, "speed", |_: f32| ()).unwrap_err();
    assert_eq!(missing.status, Status::NotFound);
    let nodes = s.listen(lift, "children", |_: f32| ()).unwrap_err();
    assert_eq!(nodes.status, Status::Type);
    // The session of another world has other listeners.
    let mut other = start("<Transform DEF='Lift'/>");
    assert_eq!(
        other.stop_listening(two).unwrap_err().status,
        Status::NotFound
    );
    drop(s);
    assert_eq!(Arc::strong_count(&heard), 1);
}

#[test]
fn a_running_world_is_edited() {
    let mut s = start("<Group DEF='A'><Shape DEF='S'><Box/></Shape></Group><Group DEF='B'/>");
    let (a, b) = (s.find_def("A").unwrap(), s.find_def("B").unwrap());
    let shape = s.find_def("S").unwrap();
    assert_eq!(s.children(None, "").unwrap(), [a, b]);
    assert_eq!(s.children(Some(a), "children").unwrap(), [shape]);

    let (nodes, left_out) = s
        .create_nodes("<Transform nonsense='1'><Shape><Sphere/></Shape></Transform><TimeSensor/>")
        .unwrap();
    assert_eq!(nodes.len(), 2);
    assert!(
        left_out.iter().any(|d| d.message.contains("nonsense")),
        "{left_out:?}"
    );
    let (transform, clock) = (nodes[0], nodes[1]);
    assert_eq!(s.node_type(clock).unwrap_err().status, Status::Detached);
    s.insert(Some(b), "", 0, transform).unwrap();
    s.edit(&[
        Edit::Insert {
            node: clock,
            into: None,
            field: "",
            before: Some(a),
        },
        Edit::Move {
            node: shape,
            into: Some(b),
            field: "children",
            before: Some(transform),
            from: Some(Place {
                parent: Some(a),
                field: "",
                index: None,
            }),
        },
    ])
    .unwrap();
    assert_eq!(s.children(None, "").unwrap(), [clock, a, b]);
    assert_eq!(s.children(Some(b), "children").unwrap(), [shape, transform]);

    // All or nothing, and the message says which.
    let refused = s
        .edit(&[
            Edit::RemoveAll { node: shape },
            Edit::AddRoute {
                from: clock,
                output: "time",
                to: b,
                input: "speed",
            },
        ])
        .unwrap_err();
    assert_eq!(refused.status, Status::NotFound);
    assert!(refused.message.starts_with("edit 2: "), "{refused}");
    assert_eq!(s.children(Some(b), "children").unwrap().len(), 2);

    let (relay, _) = s.create_nodes("<BooleanToggle DEF='T'/>").unwrap();
    s.insert(None, "", usize::MAX, relay[0]).unwrap();
    s.add_route(clock, "isActive", relay[0], "set_boolean")
        .unwrap();
    s.remove_route(clock, "isActive", relay[0], "set_boolean")
        .unwrap();
    let gone = s.remove_route(clock, "isActive", relay[0], "set_boolean");
    assert_eq!(gone.unwrap_err().status, Status::NotFound);

    s.edit(&[Edit::Remove {
        node: shape,
        from: None,
    }])
    .unwrap();
    assert_eq!(s.node_type(shape).unwrap_err().status, Status::Detached);
    assert_eq!(s.find_def("S").unwrap_err().status, Status::NotFound);
    s.tick(1.).unwrap();
    assert_eq!(s.snapshot().unwrap().added.len(), 1);
}

#[test]
fn sys_calls_take_and_give_nodes() {
    let s = start("<Group DEF='A'/>");
    let a = s.find_def("A").unwrap();
    let mut raw = std::ptr::null();
    check(unsafe {
        sys::x3d_session_child_at(s.as_ptr(), std::ptr::null(), c"".as_ptr(), 0, &mut raw)
    })
    .unwrap();
    // SAFETY: this session gave the handle.
    let same = unsafe { s.node_from_ptr(raw) };
    assert_eq!(same, a);
    let count = out(|p| unsafe {
        sys::x3d_session_child_count(s.as_ptr(), a.as_ptr(), c"children".as_ptr(), p)
    });
    assert_eq!(count.unwrap(), 0);
}

#[test]
fn a_malformed_inline_says_so() {
    let bad = |request: ResourceRequest| match request.url.ends_with("bad.x3d") {
        true => Answer::ready(b"<X3D><Scene><Group></Scene></X3D>".to_vec()),
        false => Answer::Failed,
    };
    let text = "<X3D version='4.0' profile='Full'><Scene><Inline url='\"bad.x3d\"'/>\
                <Inline url='\"gone.x3d\"'/></Scene></X3D>";
    let doc = Document::parse(text.as_bytes(), bad, LoadOptions::default()).unwrap();
    let mut s = doc.start(SessionOptions::default()).unwrap();
    let problems = s.take_load_problems().unwrap();
    assert_eq!(problems.len(), 2);
    assert_eq!(problems[0].reason, sys::X3D_RESOURCE_REASON_MALFORMED);
    assert_eq!(problems[1].reason, sys::X3D_RESOURCE_REASON_UNRESOLVED);
}

#[test]
fn a_skinned_item_is_drawn_in_its_pose_from_the_start() {
    let mut s = start(
        "<HAnimHumanoid><Coordinate DEF='Skin' containerField='skinCoord' point='0 0 0 1 0 0 0 1 0'/>
           <HAnimJoint name='humanoid_root' containerField='skeleton' skinCoordIndex='0 1 2'
             skinCoordWeight='1 1 1' rotation='0 0 1 1.5707963'/>
           <Shape containerField='skin'><IndexedFaceSet coordIndex='0 1 2 -1'><Coordinate USE='Skin'/>
           </IndexedFaceSet></Shape></HAnimHumanoid><Shape><Box/></Shape>",
    );
    let first = s.delta().unwrap();
    let [skin, plain] = first.added[..] else {
        panic!("{first:?}")
    };
    assert!(first.updated_skin_pose.is_empty());
    assert!(s.item_skinned(skin).unwrap() && !s.item_skinned(plain).unwrap());
    assert_eq!(s.item_skinned(99).unwrap_err().status, Status::NotFound);
    assert_eq!(s.item_mesh(skin).unwrap().positions()[1], [1., 0., 0.]);
    let posed = s.item_deformed_mesh(skin).unwrap().positions()[1];
    assert!(posed[0].abs() < 1e-5 && (posed[1] - 1.).abs() < 1e-5);
}

#[test]
fn a_long_list_of_nodes_is_read_at_once() {
    let mut s = start(&"<Group/>".repeat(30_000));
    let start = std::time::Instant::now();
    assert_eq!(s.children(None, "").unwrap().len(), 30_000);
    // One call per node took most of a minute.
    assert!(start.elapsed().as_secs() < 10);
    s.tick(1.).unwrap();
}
