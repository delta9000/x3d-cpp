//! What the scene panel shows: the open part of the world's node tree, and the
//! fields of one node.
use crate::save::Change;
use std::{
    collections::HashSet,
    sync::Arc,
    time::{Duration, Instant},
};
use x3d::{Access, Node, OutlineRow, Session};

/// Rows of the tree. A world can have millions of nodes.
const ROWS: usize = 5000;
/// Elements shown of a field with many values.
const ELEMENTS: usize = 100;
/// Bytes shown of one value, such as a Script's text.
const TEXT: usize = 1000;
/// Attributes that few nodes have.
const RARE: [&str; 5] = ["DEF", "USE", "class", "id", "style"];
/// Nodes that stay open when the file loads again.
const KEPT: usize = 200;
/// The time between two looks at the world.
const PERIOD: Duration = Duration::from_millis(250);

pub enum Inspect {
    Open(Node, bool),
    Select(Node),
    /// Gives a field another value.
    Set {
        node: Node,
        field: String,
        text: String,
    },
    /// Opens the tree down to the object under the pointer, and selects it.
    Find,
}

pub struct Value {
    pub name: String,
    pub field_type: &'static str,
    pub text: String,
    /// The user can change it, and the text is all of it.
    pub editable: bool,
}

/// The panel's content at one time.
pub struct Tree {
    pub rows: Vec<OutlineRow>,
    pub open: HashSet<Node>,
    /// There are more rows than these.
    pub truncated: bool,
    pub selected: Option<Node>,
    pub values: Vec<Value>,
    /// Why the last change was refused.
    pub refused: Option<String>,
    /// How often an object was found by a click.
    pub found: u64,
}

#[derive(Default)]
pub struct Inspector {
    open: HashSet<Node>,
    selected: Option<Node>,
    found: u64,
    refused: Option<String>,
    // When the next look is due.
    due: Option<Instant>,
}

impl Inspector {
    /// Comes with the change to a field, where that was the command.
    pub fn apply(&mut self, world: &mut Session, command: Inspect) -> x3d::Result<Option<Change>> {
        let mut change = None;
        // The window may still show the nodes of the world before this one.
        let here = |node: Node| world.fields(node).is_ok();
        if matches!(command, Inspect::Select(_) | Inspect::Set { .. }) {
            self.refused = None;
        }
        match command {
            Inspect::Open(node, true) if here(node) => {
                self.open.insert(node);
            }
            Inspect::Open(node, false) => {
                self.open.remove(&node);
            }
            Inspect::Select(node) if here(node) => self.selected = Some(node),
            Inspect::Set { node, field, text } => {
                if let Err(error) = world.set_field_text(node, &field, &text) {
                    self.refused = Some(format!("{field}: {error}"));
                } else {
                    let open: Vec<_> = self.open.iter().copied().collect();
                    let rows = world.outline(&open, ROWS)?.rows;
                    let row = rows.into_iter().find(|row| row.node == node);
                    change = row.map(|row| Change {
                        path: world.node_path(node).unwrap_or_default(),
                        node_type: if row.proto_name.is_empty() {
                            row.node_type
                        } else {
                            row.proto_name
                        },
                        field,
                        text,
                    });
                }
            }
            Inspect::Find => {
                if let Some((last, above)) = world.nodes_at_pointer()?.split_last() {
                    self.open.extend(above);
                    self.selected = Some(*last);
                    self.found += 1;
                }
            }
            _ => return Ok(None),
        }
        self.due = None;
        Ok(change)
    }

    /// The tree as it is now, once a new look at it is due.
    pub fn look(&mut self, world: &Session) -> x3d::Result<Option<Arc<Tree>>> {
        let start = Instant::now();
        if self.due.is_some_and(|due| start < due) {
            return Ok(None);
        }
        let open: Vec<_> = self.open.iter().copied().collect();
        let outline = world.outline(&open, ROWS)?;
        let mut values = Vec::new();
        if let Some(node) = self.selected {
            match world.fields(node) {
                Ok(fields) => {
                    for field in fields {
                        let nodes = matches!(field.field_type, "SFNode" | "MFNode" | "");
                        if nodes || field.access == Access::InputOnly {
                            continue;
                        }
                        let text = world.field_text(node, &field.name, ELEMENTS);
                        let Ok((mut text, count)) = text else {
                            continue;
                        };
                        if text == "\"\"" && RARE.contains(&field.name.as_str()) {
                            continue;
                        }
                        let whole = count <= ELEMENTS && text.len() <= TEXT;
                        if !whole {
                            text.truncate(text.floor_char_boundary(TEXT));
                            text += &format!("… ({count} in all)");
                        }
                        // Other nodes know this one by its DEF name.
                        let name = matches!(field.name.as_str(), "DEF" | "USE");
                        let image = matches!(field.field_type, "SFImage" | "MFImage");
                        let writable = field.access == Access::InputOutput && !name && !image;
                        values.push(Value {
                            name: field.name,
                            field_type: field.field_type,
                            text,
                            editable: writable && whole,
                        });
                    }
                }
                // It has left the scene.
                Err(_) => self.selected = None,
            }
        }
        // A large tree does not slow the world down.
        self.due = Some(Instant::now() + PERIOD.max(start.elapsed() * 20));
        Ok(Some(Arc::new(Tree {
            rows: outline.rows,
            open: self.open.clone(),
            truncated: outline.truncated,
            selected: self.selected,
            values,
            refused: self.refused.clone(),
            found: self.found,
        })))
    }

    /// Where the open nodes and the selected one are, for the same file loaded
    /// again.
    pub fn paths(&self, world: &Session) -> (Vec<String>, Option<String>) {
        let path = |node: &Node| world.node_path(*node).ok();
        (
            self.open.iter().take(KEPT).filter_map(path).collect(),
            self.selected.as_ref().and_then(path),
        )
    }
    pub fn at(world: &Session, (open, selected): (Vec<String>, Option<String>)) -> Self {
        let find = |path: String| world.find_path(&path).ok();
        Self {
            open: open.into_iter().filter_map(find).collect(),
            selected: selected.and_then(find),
            ..Self::default()
        }
    }
}
