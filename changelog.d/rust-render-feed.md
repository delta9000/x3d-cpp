### Added

- The Rust crate has the render feed (`Session::snapshot`, `delta`, `item_mesh`, `item_material`, `layers`, `lights` and more), live edits (`create_nodes`, `insert`, `remove`, `edit`, `add_route`) and field listeners (`listen`) as safe calls.
- `Node::as_ptr`, `Session::node_from_ptr` and `ptr_out` connect the crate's types with its `sys` calls.
- `cargo run --example draw_list` and `--example click_and_edit` are whole Rust hosts.
- C ABI minor 34 adds `x3d_session_children`, which reads a whole list of nodes in one call. Python's `children()` uses it and no longer slows down with the square of the list's length.
