---
title: "Lesson 8: Prototypes"
summary: Declare a new node type with ProtoDeclare, connect its fields with IS, and create instances with ProtoInstance.
tags: [tutorial, x3d, browser, proto]
updated: 2026-12-12
related:
  - 07-interaction.md
  - 09-scripts.md
hide: [toc]
---

# Lesson 8: Prototypes

A prototype is a node type you write yourself: a body of ordinary nodes behind
an interface of fields. The editor declares a `Ball` with a position and a
colour, and makes two of them.

<iframe class="x3d-playground" src="../../../viewer/playground.html?lesson=../tutorials/learn-x3d/scenes/08-prototypes.json" title="Lesson 8 editor" loading="lazy" style="width:100%;height:640px;border:1px solid #2c2f35;border-radius:8px"></iframe>

## The parts

| Element | Holds |
|---|---|
| `<ProtoDeclare name="Ball">` | The declaration; `name` is the new node type |
| `<ProtoInterface>` | One `<field>` per field: `name`, `type`, `accessType` and a default `value` |
| `<ProtoBody>` | The nodes each instance is made of. The first one decides where the instance may go: a Transform makes it a child node |
| `<IS><connect nodeField="…" protoField="…"/></IS>` | Inside a body node: ties that node's field to an interface field |
| `<ProtoInstance name="Ball">` | One instance; `<fieldValue>` sets a field, and a field without one keeps its default |

## Access types

| `accessType` | Set at creation | Receives events | Sends events |
|---|---|---|---|
| `initializeOnly` | yes | no | no |
| `inputOnly` | no | yes | no |
| `outputOnly` | no | no | yes |
| `inputOutput` | yes | yes | yes |

An `IS` connection must fit the body field: an `inputOutput` interface field can
only connect to an `inputOutput` body field, while `initializeOnly` connects to
an `initializeOnly` or `inputOutput` one. A Sphere's `radius` is
`initializeOnly`, so the `size` field in the exercise is `initializeOnly` too.
The report names a connection that does not fit.

Instances are nodes like any other: give one a DEF and ROUTE to its
`inputOutput` fields, such as `position`.

Next: [Lesson 9: Scripts](09-scripts.md).
