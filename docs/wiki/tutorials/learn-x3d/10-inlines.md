---
title: "Lesson 10: Inlines and reuse"
summary: Load one X3D file into another with Inline, share nodes with DEF and USE, and reach into an Inline with IMPORT and EXPORT.
tags: [tutorial, x3d, browser, inline, reuse]
updated: 2026-12-14
related:
  - 09-scripts.md
  - 11-characters.md
  - index.md
hide: [toc]
---

# Lesson 10: Inlines and reuse

Large worlds are built from parts. The tree in the editor lives in its own
file, `parts/tree.x3d`, and an `Inline` loads it. You will plant a second tree,
reuse a rock, and change the colour of the leaves from outside the tree's file.

<iframe class="x3d-playground" src="../../../viewer/playground.html?lesson=../tutorials/learn-x3d/scenes/10-inlines.json" title="Lesson 10 editor" loading="lazy" style="width:100%;height:640px;border:1px solid #2c2f35;border-radius:8px"></iframe>

## Three ways to reuse

| Way | Gives you | Write |
|---|---|---|
| `DEF` / `USE` | The same node in two places: change it once, both change | `<Shape USE="Rock"/>` |
| `Inline` | A whole file loaded into the world; each Inline has its own copy | `<Inline url='"parts/tree.x3d"'/>` |
| Prototype | A new node type with its own fields ([lesson 8](08-prototypes.md)) | `<ProtoInstance name="Ball"/>` |

`url` is a list of strings; the first one that loads is used. It is relative to
the file that names it.

## Names across files

The DEF names inside an inlined file are its own: the outer world cannot ROUTE
to them directly. The inlined file marks the nodes it shares with `EXPORT`,
and the outer world brings one in under a local name with `IMPORT`:

```xml
<EXPORT localDEF="Leaves"/>                                         <!-- in parts/tree.x3d -->
<IMPORT inlineDEF="Tree" importedDEF="Leaves" AS="TreeLeaves"/>     <!-- in the world -->
```

After the IMPORT, `TreeLeaves` works in ROUTEs like any DEF name.

Next: [Lesson 11: Characters with H-Anim](11-characters.md).

## Where next

- Every node, field and default: the [node reference](../../reference/nodes/index.md).
- Run a world in your own program: [Load, run and extract your first scene](../first-scene.md).
- Watch a file on your disk in the browser as you edit it: [View a scene while you edit it](../../how-to/view-a-scene-live.md).
