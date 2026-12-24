//! What the scene panel shows: the open part of the world's node tree, and the
//! fields of one node.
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
    /// Opens the tree down to the object under the pointer, and selects it.
    Find,
}

pub struct Value {
    pub name: String,
    pub field_type: &'static str,
    pub text: String,
}

/// The panel's content at one time.
pub struct Tree {
    pub rows: Vec<OutlineRow>,
    pub open: HashSet<Node>,
    /// There are more rows than these.
    pub truncated: bool,
    pub selected: Option<Node>,
    pub values: Vec<Value>,
    /// How often an object was found by a click.
    pub found: u64,
}

#[derive(Default)]
pub struct Inspector {
    open: HashSet<Node>,
    selected: Option<Node>,
    found: u64,
    // When the next look is due.
    due: Option<Instant>,
}

impl Inspector {
    pub fn apply(&mut self, world: &Session, command: Inspect) -> x3d::Result<()> {
        // The window may still show the nodes of the world before this one.
        let here = |node: Node| world.fields(node).is_ok();
        match command {
            Inspect::Open(node, true) if here(node) => {
                self.open.insert(node);
            }
            Inspect::Open(node, false) => {
                self.open.remove(&node);
            }
            Inspect::Select(node) if here(node) => self.selected = Some(node),
            Inspect::Find => {
                if let Some((last, above)) = world.nodes_at_pointer()?.split_last() {
                    self.open.extend(above);
                    self.selected = Some(*last);
                    self.found += 1;
                }
            }
            _ => return Ok(()),
        }
        self.due = None;
        Ok(())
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
                        let Ok(mut text) = text else { continue };
                        if text == "\"\"" && RARE.contains(&field.name.as_str()) {
                            continue;
                        }
                        if text.len() > TEXT {
                            text.truncate(text.floor_char_boundary(TEXT));
                            text.push('…');
                        }
                        values.push(Value {
                            name: field.name,
                            field_type: field.field_type,
                            text,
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
