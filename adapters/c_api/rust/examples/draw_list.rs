//! Keeps a renderer's list of what to draw while a world runs.
//! Usage: cargo run --example draw_list [WORLD]
use std::{collections::HashMap, path::Path, rc::Rc};
use x3d::{Answer, Document, LoadOptions, Mesh, ResourceRequest, Session, SessionOptions, sys};

const WORLD: &str = r#"<X3D profile="Immersive" version="4.0"><Scene>
  <DirectionalLight/>
  <Transform DEF="Door"><Shape><Appearance><Material diffuseColor="0.8 0.2 0.1"/></Appearance>
    <Box size="2 4 0.2"/></Shape></Transform>
  <Transform translation="3 0 0"><Shape><Appearance><Material/></Appearance><Sphere/></Shape></Transform>
  <TimeSensor DEF="Clock" cycleInterval="4" loop="true"/>
  <OrientationInterpolator DEF="Swing" key="0 1" keyValue="0 1 0 0 0 1 0 1.57"/>
  <ROUTE fromNode="Clock" fromField="fraction_changed" toNode="Swing" toField="set_fraction"/>
  <ROUTE fromNode="Swing" fromField="value_changed" toNode="Door" toField="rotation"/>
</Scene></X3D>"#;

/// What a renderer keeps for an item. A real one has GPU buffers here.
struct Drawn {
    name: String,
    matrix: [f32; 16],
    mesh: Rc<Mesh>,
    color: [f32; 3],
    lights: Vec<u32>,
}

#[derive(Default)]
struct Renderer {
    items: HashMap<u32, Drawn>,
    /// Placements of one USEd geometry share a mesh.
    meshes: HashMap<(u64, u32), Rc<Mesh>>,
}

impl Renderer {
    fn mesh(&mut self, session: &Session, item: u32) -> x3d::Result<Rc<Mesh>> {
        if session.item_skinned(item)? {
            // Each skinned placement has a pose of its own.
            return Ok(Rc::new(session.item_deformed_mesh(item)?));
        }
        let info = session.item_info(item)?;
        let key = (info.mesh_source, info.mesh_version);
        if let Some(mesh) = self.meshes.get(&key) {
            return Ok(mesh.clone());
        }
        let mesh = Rc::new(session.item_mesh(item)?);
        self.meshes.insert(key, mesh.clone());
        Ok(mesh)
    }

    fn color(session: &Session, item: u32) -> x3d::Result<[f32; 3]> {
        let material = session.item_material(item)?;
        Ok(match material.model {
            sys::X3D_MATERIAL_PHONG => material.diffuse,
            sys::X3D_MATERIAL_PHYSICAL => material.base_color,
            _ => material.emissive,
        })
    }

    /// Call it after each tick.
    fn update(&mut self, session: &mut Session) -> x3d::Result<()> {
        let changes = session.delta()?;
        for item in &changes.removed {
            self.items.remove(item);
        }
        for &item in &changes.added {
            // Particles have no mesh, volumes and splats need drawing of their own.
            if session.item_info(item)?.kind != sys::X3D_ITEM_KIND_MESH {
                continue;
            }
            let path = session.item_path(item)?;
            let drawn = Drawn {
                name: path.iter().map(|step| step.def.as_str()).collect(),
                matrix: session.item_transform(item)?,
                mesh: self.mesh(session, item)?,
                color: Self::color(session, item)?,
                lights: session.item_lights(item)?,
            };
            self.items.insert(item, drawn);
        }
        for &item in &changes.updated_geometry {
            let mesh = self.mesh(session, item)?;
            self.items.entry(item).and_modify(|drawn| drawn.mesh = mesh);
        }
        for &item in &changes.updated_skin_pose {
            if let Some(drawn) = self.items.get_mut(&item) {
                drawn.mesh = Rc::new(session.item_deformed_mesh(item)?);
            }
        }
        for &item in &changes.updated_transform {
            if let Some(drawn) = self.items.get_mut(&item) {
                drawn.matrix = session.item_transform(item)?;
            }
        }
        for &item in &changes.updated_material {
            if let Some(drawn) = self.items.get_mut(&item) {
                drawn.color = Self::color(session, item)?;
            }
        }
        if changes.lights_changed {
            for (&item, drawn) in &mut self.items {
                drawn.lights = session.item_lights(item)?;
            }
        }
        // Meshes that no item has any more.
        self.meshes.retain(|_, mesh| Rc::strong_count(mesh) > 1);
        Ok(())
    }

    fn draw(&self, session: &Session) -> x3d::Result<()> {
        let layers = session.layers()?;
        for (i, layer) in layers.iter().enumerate() {
            let camera = session.layer_camera(i)?;
            let [left, right, bottom, top] = layer.viewport;
            let _projection = x3d::projection(&camera, 4. / 3. * (right - left) / (top - bottom))?;
            let _environment = session.layer_environment(i)?;
            for item in session.item_order()? {
                let Some(drawn) = self.items.get(&item) else {
                    continue;
                };
                if session.item_info(item)?.layer != layer.ordinal {
                    continue;
                }
                println!(
                    "  {:6} {} vertices at x {:.1}, turned {:.2}, colour {:?}, {} lights",
                    drawn.name,
                    drawn.mesh.positions().len(),
                    drawn.matrix[12],
                    (0. - drawn.matrix[2]).atan2(drawn.matrix[0]),
                    drawn.color,
                    drawn.lights.len() + usize::from(layer.headlight),
                );
            }
        }
        Ok(())
    }
}

fn main() -> Result<(), Box<dyn std::error::Error>> {
    let mut options = LoadOptions::default();
    let bytes = match std::env::args().nth(1) {
        Some(file) => {
            let directory = Path::new(&file).parent().unwrap_or(Path::new(""));
            options.base = std::path::absolute(directory)?.display().to_string();
            std::fs::read(file)?
        }
        None => WORLD.into(),
    };
    let files = |request: ResourceRequest| match std::fs::read(request.url) {
        Ok(bytes) => Answer::ready(bytes),
        Err(_) => Answer::Failed,
    };
    let mut session = Document::parse(&bytes, files, options)?.start(SessionOptions::default())?;
    let mut renderer = Renderer::default();
    for frame in 0..3 {
        session.tick(f64::from(frame))?;
        renderer.update(&mut session)?;
        println!("frame {frame}");
        renderer.draw(&session)?;
    }
    for problem in session.take_load_problems()? {
        eprintln!("{}", problem.detail);
    }
    Ok(())
}
