//! What the scene panel shows: the open part of the world's node tree, and the
//! fields of one node.
use crate::save::Change;
use std::{
    collections::HashSet,
    sync::Arc,
    time::{Duration, Instant},
};
use x3d::{Access, Field, Node, OutlineRow, Session};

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

/// The field that hides a node and what is below it.
const VISIBLE: &str = "visible";

fn is_visible(field: &Field) -> bool {
    field.name == VISIBLE && field.access == Access::InputOutput
}

/// None for a node that cannot be hidden itself.
fn visible(world: &Session, node: Node) -> Option<bool> {
    let fields = world.fields(node).ok()?;
    let has = fields.iter().any(is_visible);
    let (text, _) = world.field_text(node, VISIBLE, 1).ok().filter(|_| has)?;
    Some(text == "true")
}

/// The shown tree with the PROTO instances and one node open all the way down.
/// An instance is hidden through what is in it.
struct Branch {
    rows: Vec<OutlineRow>,
    at: usize,
}

impl Branch {
    /// None for a node that the tree does not show.
    fn of(world: &Session, open: &HashSet<Node>, node: Node) -> x3d::Result<Option<Self>> {
        let mut open: Vec<_> = open.iter().copied().collect();
        loop {
            let rows = world.outline(&open, ROWS)?.rows;
            let Some(at) = rows.iter().position(|row| row.node == node) else {
                return Ok(None);
            };
            let branch = Self { rows, at };
            // What is in the node may be used beside it too.
            let here = at..=at + branch.below(at).len();
            let closed = branch.rows.iter().enumerate().filter(|(i, row)| {
                row.has_children && (here.contains(i) || !row.proto_name.is_empty())
            });
            let mut closed: HashSet<_> = closed.map(|(_, row)| row.node).collect();
            closed.retain(|node| !open.contains(node));
            if closed.is_empty() || branch.rows.len() >= ROWS {
                return Ok(Some(branch));
            }
            open.extend(closed);
        }
    }

    fn below(&self, at: usize) -> &[OutlineRow] {
        let below = &self.rows[at + 1..];
        let depth = self.rows[at].depth;
        let end = below.iter().position(|row| row.depth <= depth);
        &below[..end.unwrap_or(below.len())]
    }

    /// The topmost nodes at and below a row that can be hidden.
    fn topmost(&self, world: &Session, at: usize) -> Vec<Node> {
        let mut nodes = Vec::new();
        let mut inside = None;
        for row in std::iter::once(&self.rows[at]).chain(self.below(at)) {
            if inside.is_some_and(|depth| row.depth > depth) {
                continue;
            }
            inside = visible(world, row.node).map(|_| row.depth);
            if inside.is_some() {
                nodes.push(row.node);
            }
        }
        nodes
    }

    /// The same beside the node and beside everything above it.
    fn others(&self, world: &Session) -> Vec<Node> {
        // Each row's parent, from the rows above it that are still open.
        let mut above: Vec<usize> = Vec::new();
        let mut parents = Vec::with_capacity(self.rows.len());
        for (i, row) in self.rows.iter().enumerate() {
            while above
                .last()
                .is_some_and(|&a| self.rows[a].depth >= row.depth)
            {
                above.pop();
            }
            parents.push(above.last().copied());
            above.push(i);
        }
        let way: HashSet<_> = std::iter::successors(Some(self.at), |&i| parents[i]).collect();
        let beside = (0..self.rows.len()).filter(|i| {
            let parent = parents[*i];
            let level = parent.is_none_or(|p| p != self.at && way.contains(&p));
            level && !way.contains(i)
        });
        let mut nodes: Vec<_> = beside.flat_map(|i| self.topmost(world, i)).collect();
        // A node can be used in both places.
        let mut kept: HashSet<_> = way.iter().map(|&i| self.rows[i].node).collect();
        kept.extend(self.below(self.at).iter().map(|row| row.node));
        nodes.retain(|node| !kept.contains(node));
        nodes
    }
}

fn hide(world: &mut Session, nodes: Vec<Node>, hidden: &mut HashSet<Node>) -> x3d::Result<()> {
    for node in nodes {
        if visible(world, node) == Some(true) {
            world.set_field_text(node, VISIBLE, "false")?;
            hidden.insert(node);
        }
    }
    Ok(())
}

pub enum Inspect {
    Open(Node, bool),
    Select(Node),
    /// Gives a field another value.
    Set {
        node: Node,
        field: String,
        text: String,
    },
    Hide(Node),
    Show(Node),
    /// Hides everything else that can be seen.
    ShowOnly(Node),
    /// Shows again what was hidden here.
    ShowAll,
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
    /// The selected node or what is in it can be hidden.
    pub hideable: bool,
    /// What the user has hidden.
    pub hidden: HashSet<Node>,
    /// Why the last change was refused.
    pub refused: Option<String>,
    /// How often an object was found by a click.
    pub found: u64,
}

#[derive(Clone)]
struct Known {
    node: Node,
    /// Its type, or its PROTO's name.
    kind: String,
    /// It is in an Inline or a PROTO instance.
    inside: bool,
}

#[derive(Default)]
pub struct Inspector {
    open: HashSet<Node>,
    selected: Option<Node>,
    found: u64,
    refused: Option<String>,
    // Visible before the user hid them.
    hidden: HashSet<Node>,
    // The selected node, whose row may be closed.
    known: Option<Known>,
    // When the next look is due.
    due: Option<Instant>,
}

impl Inspector {
    /// Comes with the change to a field, where that was the command.
    pub fn apply(&mut self, world: &mut Session, command: Inspect) -> x3d::Result<Option<Change>> {
        let mut change = None;
        // The window may still show the nodes of the world before this one.
        let here = |node: Node| world.fields(node).is_ok();
        let quiet = matches!(command, Inspect::Open(..) | Inspect::Find);
        if !quiet {
            self.refused = None;
        }
        match command {
            Inspect::Open(node, true) if here(node) => {
                self.open.insert(node);
            }
            Inspect::Open(node, false) => {
                self.open.remove(&node);
            }
            Inspect::Select(node) if here(node) => {
                self.selected = Some(node);
                self.known = self.about(world, node)?;
            }
            Inspect::Set { node, field, text } => {
                if let Err(error) = world.set_field_text(node, &field, &text) {
                    self.refused = Some(format!("{field}: {error}"));
                } else {
                    let known = self.known.iter().find(|known| known.node == node);
                    let known = match known {
                        Some(known) => Some(known.clone()),
                        None => self.about(world, node)?,
                    };
                    let path = world.node_path(node).unwrap_or_default();
                    change = Some(Change {
                        inside: known.as_ref().is_none_or(|known| known.inside),
                        counts: world.child_counts(&path),
                        path,
                        node_type: known.map_or_else(|| "node".into(), |known| known.kind),
                        field,
                        text,
                    });
                }
            }
            Inspect::Hide(node) if here(node) => {
                let branch = Branch::of(world, &self.open, node)?;
                let nodes = branch.map_or_else(Vec::new, |b| b.topmost(world, b.at));
                if nodes.is_empty() {
                    let reason = "nothing in this PROTO instance can be hidden";
                    self.refused = Some(reason.into());
                }
                hide(world, nodes, &mut self.hidden)?;
            }
            Inspect::Show(node) if here(node) => self.show(world, node),
            Inspect::ShowOnly(node) if here(node) => {
                let Some(branch) = Branch::of(world, &self.open, node)? else {
                    return Ok(None);
                };
                let others = branch.others(world);
                // A value is only read back after the next tick.
                let kept = |node: &Node| others.contains(node);
                let (kept, back) = self.hidden.iter().partition(|node| kept(node));
                self.hidden = back;
                self.show_all(world);
                self.hidden = kept;
                hide(world, others, &mut self.hidden)?;
            }
            Inspect::ShowAll => self.show_all(world),
            Inspect::Find => {
                if let Some((last, above)) = world.nodes_at_pointer()?.split_last() {
                    self.open.extend(above);
                    self.selected = Some(*last);
                    self.known = self.about(world, *last)?;
                    self.found += 1;
                }
            }
            _ => return Ok(None),
        }
        self.due = None;
        Ok(change)
    }

    // What the node's row tells. None without a row.
    fn about(&self, world: &Session, node: Node) -> x3d::Result<Option<Known>> {
        let open: Vec<_> = self.open.iter().copied().collect();
        let rows = world.outline(&open, ROWS)?.rows;
        let Some(at) = rows.iter().position(|row| row.node == node) else {
            return Ok(None);
        };
        let row = &rows[at];
        let mut depth = row.depth;
        let inside = rows[..at].iter().rev().any(|row| {
            let above = row.depth < depth;
            depth = depth.min(row.depth);
            above && (row.enters_inline || !row.proto_name.is_empty())
        });
        let kind = match row.proto_name.is_empty() {
            true => &row.node_type,
            false => &row.proto_name,
        };
        Ok(Some(Known {
            node,
            kind: kind.clone(),
            inside,
        }))
    }

    fn show(&mut self, world: &mut Session, node: Node) {
        let below = |node| Branch::of(world, &self.open, node).ok().flatten();
        let mut nodes = match visible(world, node) {
            None => below(node).map_or_else(Vec::new, |b| b.topmost(world, b.at)),
            _ => vec![node],
        };
        nodes.retain(|node| {
            self.hidden.remove(node);
            visible(world, *node) == Some(false)
        });
        for node in nodes {
            // One that has left the scene is out of sight anyway.
            let _ = world.set_field_text(node, VISIBLE, "true");
        }
    }
    fn show_all(&mut self, world: &mut Session) {
        for node in std::mem::take(&mut self.hidden) {
            let _ = world.set_field_text(node, VISIBLE, "true");
        }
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
        let instance =
            |row: &OutlineRow| Some(row.node) == self.selected && !row.proto_name.is_empty();
        let mut hideable = outline.rows.iter().any(instance);
        if let Some(node) = self.selected {
            match world.fields(node) {
                Ok(fields) => {
                    hideable |= fields.iter().any(is_visible);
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
            hideable,
            hidden: self.hidden.clone(),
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

#[cfg(test)]
mod tests {
    use super::*;
    use x3d::{Document, LoadOptions, NoResolver, SessionOptions};

    #[test]
    fn everything_beside_a_node_is_hidden() {
        let text = "<X3D version='4.1'><Scene>
            <ProtoDeclare name='Pair'><ProtoBody>
              <Transform><Shape/><Group/></Transform>
            </ProtoBody></ProtoDeclare>
            <Viewpoint/><DirectionalLight/>
            <Group DEF='Hall'>
              <Transform DEF='Room'><Shape DEF='Chair'/><Shape DEF='Table'/></Transform>
              <Transform DEF='Other'><Shape USE='Table'/></Transform>
              <Shape DEF='Off' visible='false'/>
              <Shape USE='Chair'/>
            </Group>
            <ProtoInstance DEF='Both' name='Pair'/>
            <Shape DEF='Outside'/>
          </Scene></X3D>";
        let document = Document::parse(text.as_bytes(), NoResolver, LoadOptions::default());
        let mut world = document.unwrap().start(SessionOptions::default()).unwrap();
        world.tick(0.).unwrap();
        let node = |world: &Session, def: &str| world.find_path(def).unwrap();
        let names = ["Hall", "Room", "Chair", "Table", "Other", "Off", "Outside"];
        let seen = |world: &Session| names.map(|def| visible(world, node(world, def)).unwrap());

        let mut inspector = Inspector::default();
        let mut time = 0.;
        let mut apply = |world: &mut Session, command| {
            inspector.apply(world, command).unwrap();
            time += 1.;
            world.tick(time).unwrap();
            inspector.hidden.len()
        };
        let [hall, chair, room, both] =
            ["Hall", "Chair", "Room", "Both"].map(|def| node(&world, def));
        apply(&mut world, Inspect::Open(hall, true));
        assert_eq!(apply(&mut world, Inspect::Hide(room)), 1);
        // With the room closed only the other use of the chair is in the tree.
        apply(&mut world, Inspect::Open(room, true));
        // With the two nodes in the instance's Transform.
        assert_eq!(apply(&mut world, Inspect::ShowOnly(chair)), 5);
        assert_eq!(seen(&world), [true, true, true, false, false, false, false]);
        assert_eq!(apply(&mut world, Inspect::ShowOnly(room)), 4);
        assert_eq!(seen(&world), [true, true, true, true, false, false, false]);
        // What the world hides stays hidden.
        assert_eq!(apply(&mut world, Inspect::ShowAll), 0);
        assert_eq!(seen(&world), [true, true, true, true, true, false, true]);

        assert_eq!(apply(&mut world, Inspect::Hide(both)), 2);
        assert_eq!(apply(&mut world, Inspect::Show(both)), 0);
    }
}
