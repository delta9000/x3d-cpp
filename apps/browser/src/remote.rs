//! Other programs on this computer that look into the world and change it,
//! over X3DRC.
use crate::{app::App, engine::Command};
use anyhow::{Context, Result};
use eframe::egui::{self, Label, RichText};
use std::{
    fs::{self, File, OpenOptions},
    io::{Read, Write},
};
use x3d::{Session, sys::X3D_FEATURE_X3DRC};

/// Where the world is served, and the word that lets a program in.
#[derive(Clone, Debug)]
pub struct Remote {
    pub address: String,
    pub token: String,
}

fn random() -> Result<String> {
    let mut bytes = [0; 16];
    File::open("/dev/urandom")?.read_exact(&mut bytes)?;
    Ok(bytes.iter().map(|b| format!("{b:02x}")).collect())
}

impl Remote {
    /// With the token of an earlier listener, a program can come back.
    pub fn start(world: &mut Session, token: Option<String>) -> Result<Self> {
        let token = token.map_or_else(random, Ok)?;
        // An editor sees and changes every node, and cannot bring in urls and Scripts.
        let policy = serde_json::json!({
            "tokens": { token.as_str(): "editor" },
            "structure": "editor",
            "urls": ["data:"],
        });
        let path = std::env::temp_dir().join(format!("x3d-browser-{}.json", random()?));
        let mut options = OpenOptions::new();
        options.write(true).create_new(true);
        #[cfg(unix)]
        std::os::unix::fs::OpenOptionsExt::mode(&mut options, 0o600);
        let mut file =
            (options.open(&path)).with_context(|| format!("cannot write {}", path.display()))?;
        let port = file
            .write_all(policy.to_string().as_bytes())
            .map_err(anyhow::Error::from)
            .and_then(|()| Ok(world.serve(&path)?));
        let _ = fs::remove_file(&path);
        Ok(Self {
            address: format!("ws://127.0.0.1:{}/x3drc", port?),
            token,
        })
    }
}

/// Whether the library can serve a world.
pub fn available() -> bool {
    x3d::has_feature(X3D_FEATURE_X3DRC)
}

impl App {
    pub(crate) fn remote(&mut self, ctx: &egui::Context) {
        let remote = self.tab().engine.report().remote.clone();
        let dialog = egui::Modal::new(egui::Id::unique("remote")).show(ctx, |ui| {
            ui.set_width(420.);
            ui.heading("Remote control");
            ui.add_space(8.);
            let mut on = remote.is_some();
            let text = "Let programs on this computer see and change this world";
            if ui.checkbox(&mut on, text).changed() {
                self.tab().engine.send(Command::Serve(on));
            }
            ui.weak("They can add and remove objects. The world's file stays as it is.");
            if let Some(remote) = &remote {
                egui::Grid::new("remote").num_columns(3).show(ui, |ui| {
                    for (name, value) in [("Address", &remote.address), ("Token", &remote.token)] {
                        ui.label(name);
                        ui.add(Label::new(RichText::new(value).monospace()));
                        let copy = ui.button("Copy");
                        let copy =
                            copy.accessible_name(format!("Copy the {}", name.to_lowercase()));
                        if copy.clicked() {
                            ui.ctx().copy_text(value.clone());
                        }
                        ui.end_row();
                    }
                });
            }
            ui.weak("It ends when another world opens in this tab.");
            ui.add_space(8.);
            ui.button("Close").clicked()
        });
        if dialog.inner || dialog.should_close() {
            self.show_remote = false;
        }
    }
}
