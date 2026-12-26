---
title: Script ECMAScript API
summary: "What ECMAScript code in a Script node can use: the Browser object, the scene, nodes and fields, scene creation, the clock and output events."
tags: [reference, script, ecmascript]
updated: 2026-12-25
related:
  - subsystems/system-script.md
  - ../explanation/decisions/0107-directoutput-writes-are-input-events.md
  - ../explanation/decisions/0048-script-node-handles.md
---

# Script ECMAScript API

Both engines (QuickJS, the default, and Duktape) give script code the same surface. The host
side of these calls, and their limits, are in
[Script execution](subsystems/system-script.md). Open gaps are the
`SCRIPT-*` entries in `docs/conformance/findings.yaml`.

## Browser object

| Member | Behavior |
|---|---|
| `name`, `version`, `getName()`, `getVersion()` | The names the host gave `ScriptSystem` |
| `currentTime`, `currentFrameRate`, `getCurrentFrameRate()` | Read-only; `currentTime` is the execution context's clock, the frame rate is 1 / the last tick interval |
| `currentSpeed`, `getCurrentSpeed()` | Bound viewpoint travel over the last tick interval, in m/s |
| `getWorldURL()` | `ScriptOptions::worldUrl` (C ABI `world_url`); empty when unset |
| `print(…)`, `println(…)` | Append the arguments, joined by spaces, to the script's captured log. `println` ends the line; `print` does not, so successive calls continue it (ISO/IEC 19777-1) |
| `description`, `getDescription()`, `setDescription(text)` | One text for the running world, shared by its Scripts and the host, which can show it as the window's title. Empty at first; at most 64 KiB |
| `changeViewpoint(action[, layer])` | `action` is `FIRST`, `LAST`, `NEXT` or `PREVIOUS`, in any case. Goes to that usable viewpoint in the layer's list (0 is the base layer, 1 on are the LayerSet's; without `layer`, the active layer). Next and previous wrap around. The viewpoint it leaves is not kept on the binding stack. Another layer throws INVALID_OPERATION_TIMING |
| `firstViewpoint([layer])`, `lastViewpoint`, `nextViewpoint`, `previousViewpoint` | `changeViewpoint` with that action |
| `renderingProperties`, `getRenderingProperties()`, `getRenderingProperty(name)` | What the host says it draws with (ISO/IEC 19775-2 Table 6.5): `Shading`, `MaxTextureSize` (`"4096x4096"`), `TextureUnits`, `AntiAliased`, `ColorDepth`, `TextureMemory`. An empty object when the host tells nothing. `getRenderingProperty` returns one as a string, or `undefined` |
| `browserProperties`, `getBrowserProperties()`, `getBrowserProperty(name)` | What the browser supports (Table 6.6), such as `PROTOTYPE_CREATE` and `XML_ENCODING`, as booleans |
| `setBrowserOption(name, value)` | Changes an option of ISO/IEC 19775-1 Table 9.2 and returns `true`, or returns `false` for a value the table lacks and for an option the host does not honour. `EnableInlineViewpoints` and `PrimitiveQuality` always work. Others depend on the host: [desktop browser](desktop-browser.md#browser-options), [web viewer](examples/web.md#browser-options) |
| `getBrowserOption(name)` | The option's value: a boolean, or a string as the table spells it. `undefined` for an option the host does not honour |
| `addRoute(fromNode, fromField, toNode, toField)` | Requires `directOutput`; validated like a document ROUTE. A missing or null node throws (INVALID_NODE). Returns an X3DRoute: `sourceNode`, `sourceField`, `destinationNode`, `destinationField` |
| `deleteRoute(route)`, `deleteRoute(fromNode, fromField, toNode, toField)` | Requires `directOutput`. `route` comes from `addRoute` or `currentScene.routes` |
| `createX3DFromString(text)`, `createVrmlFromString(text)` | See [Scene creation](#scene-creation) |
| `createX3DFromURL(url[, …])`, `createVrmlFromURL` | See [Scene creation](#scene-creation) |
| `loadURL(url, parameter)`, `replaceWorld(nodes)` | See [World requests](#world-requests) |
| `currentScene` | See [currentScene](#currentscene) |
| `supportedProfiles`, `getSupportedProfiles()`, `getProfile(name)` | Profile objects (`name`, `components`; `title` and `providerURL` empty) for the seven X3D profiles; `getProfile` throws for another name |
| `supportedComponents`, `getSupportedComponents()`, `getComponent(name[, level])` | Component objects (`name`, `level`; `title` and `providerURL` empty) at the level the Full profile includes ([profile tables](subsystems/validation.md#profile-tables)); `getComponent` throws for an unknown name or a higher level |

`url` and `parameter` take an MFString or a single string. Not provided:
`importDocument`, which takes a W3C DOM `Document` this runtime has no binding
for.

### Global shorthands

Older scripts use these. ISO/IEC 14772-1 annex C defines `TRUE` and `FALSE`; no
standard defines the others. A script's own function or field of the same name
replaces them.

| Name | Meaning |
|---|---|
| `print(…)`, `println(…)`, `trace(…)` | `Browser.println(…)` |
| `TRUE`, `FALSE`, `NULL` | `true`, `false`, `null` |

## Exceptions

ISO/IEC 19777-1 6.4: `X3DException` is a frozen object with one integer
constant per SAI error, numbered from 1 in clause order (`SAI_BROWSER_UNAVAILABLE`
= 1 to `SAI_URL_UNAVAILABLE` = 19). Each error is thrown as its named exception
object, an `Error` whose `code` is that constant and whose `name` is the object's
name. Scripts can construct them too (`new InvalidURLException(message)`).

| Raised by | Thrown as | `code` |
|---|---|---|
| An unknown name (`getNamedNode`, `getImportedNode`, `getExportedNode`, `createNode`'s type) | `InvalidNodeException` | `SAI_INVALID_NAME` |
| A null or disposed node passed to a service | `InvalidNodeException` | `SAI_INVALID_NODE` |
| A write to a disposed node handle | `InvalidNodeException` | `SAI_DISPOSED` |
| Text that `createX3DFromString` cannot parse, or that is [not valid X3D](#scene-creation) | `InvalidX3DException` | `SAI_INVALID_X3D` |
| `createX3DFromURL(url)` when no url loads, or one is still loading | `URLUnavailableException` | `SAI_URL_UNAVAILABLE` |
| An unknown field on a node handle | `InvalidFieldException` | `SAI_INVALID_FIELD` |
| A write to an initializeOnly or outputOnly field of another node | `InvalidFieldException` | `SAI_INVALID_ACCESS_TYPE` |
| A layer the scene lacks (`changeViewpoint` and the four viewpoint functions) | `InvalidOperationTimingException` | `SAI_INVALID_OPERATION_TIMING` |
| A profile or component level the browser lacks (`getProfile`, `getComponent`), an unknown `changeViewpoint` action | `InvalidInsufficientCapabilityException` | `SAI_INSUFFICIENT_CAPABILITY` |

`InvalidEventInException` and `InvalidEventOutException` derive from
`InvalidFieldException`. The other objects (`NoSuchBrowserException`,
`ConnectionException`, `InvalidBrowserException`, `InvalidImportedNodeException`,
`InvalidDocumentException`, `InvalidExecutionContextException`,
`InvalidURLException`,
`NodeUnavailableException`, `NodeInUseException`, `BrowserNotSharedException`) exist for scripts; no service raises them. A
`directOutput` refusal, a host without a scene or document, and an argument of
the wrong JavaScript type stay `TypeError` or `Error`.

## currentScene

| Member | Behavior |
|---|---|
| `rootNodes` | MFNode of the running scene's roots, read at each access. Assigning an MFNode replaces the roots and requires `directOutput`; a write to one element of the array changes only that copy |
| `worldURL` | As `Browser.getWorldURL()` |
| `specificationVersion`, `profile`, `components` | The document's `version`, its profile as a profile object, and its `<component>` statements as component objects. Empty or null when the host gave the system no document (`ScriptSystem::setDocument`) |
| `encoding` | From the world url's extension: `XML`, `VRML` (ClassicVRML), `ASCII` (VRML97), `BINARY`, `JSON`, else `NONE` |
| `routes` | The ROUTEs between scene nodes, as objects with `sourceNode`, `sourceField`, `destinationNode` and `destinationField`, read at each access |
| `getMetaData([name])` | The document's `<meta>` content for `name`, or `undefined`; with no name, an object of every name and content |
| `setMetaData(name, value)`, `addMetaData`, `removeMetaData(name)` | Require `directOutput` and a document. Give `name` the one value `value`; remove it |
| `getNamedNode(name)` | The node with that DEF name; throws for an unknown name |
| `updateNamedNode(name, node)`, `removeNamedNode(name)` | Require `directOutput`. Give `node` the DEF name, replacing what it named; remove the name (the node stays in the scene). Removing an unknown name throws |
| `getImportedNode(name)` | The node a loaded Inline exports under the IMPORT's `AS` name (else its imported name); throws for an unknown name or while the Inline is unloaded |
| `updateImportedNode(inline, exportedName[, importedName])`, `removeImportedNode(importedName)` | Require `directOutput`. Import what the DEF'd, loaded `inline` exports as `exportedName`, under `importedName` (default `exportedName`), replacing an import of that name; remove an import. Throw for an Inline that is not loaded or has no DEF name, a name it does not export, or an unknown import |
| `getExportedNode(name)` | The node this scene exports as `name`; throws for an unknown name |
| `updateExportedNode(name, node)`, `removeExportedNode(name)` | Require `directOutput`. Export `node`, which needs a DEF name in this scene, as `name`, replacing an export of that name; remove an export. Throw for a node without a DEF name or an unknown export |
| `createNode(type)` | A new node of a built-in type with default fields; throws for an unknown type. Kept alive for the script's lifetime, charged to the created-root quota |
| `addRootNode(node)`, `removeRootNode(node)` | Require `directOutput`. The subtree attaches to, or detaches from, every runtime system on the spot and the render feed reports the change; a removed node is not deleted (§4.4.3) |
| `addRoute`, `deleteRoute` | As on `Browser` |
| `protos`, `externprotos` | Arrays of the scene's PROTO and EXTERNPROTO [declarations](#proto-declarations), read at each access. Assigning an array replaces them and requires `directOutput` |
| `getProtoDeclaration(name)`, `getExternProtoDeclaration(name)` | The declaration of that name; throws for an unknown name |
| `updateProtoDeclaration(name, declaration)`, `updateExternProtoDeclaration(name, declaration)` | Require `directOutput`. Give `name` the declaration, from this scene or a created one, replacing the one that has the name. A name that is empty or a built-in node type throws. Instances already made keep the declaration they came from |
| `removeProtoDeclaration(name)`, `removeExternProtoDeclaration(name)` | Require `directOutput`. Existing instances stay; an unknown name throws |
| `createProto(name)` | A new instance of the PROTO, or else the EXTERNPROTO, of that name. See `newInstance()` |

## PROTO declarations

A declaration object is the same object each time a script reads it.

| Member | Behavior |
|---|---|
| `name`, `isExternProto` | The declaration's name; TRUE for an EXTERNPROTO |
| `fields` | The interface, as an array of `{name, accessType, dataType}` with `X3DConstants` values |
| `newInstance()` | A new instance with the interface's default values. It joins the scene when it is added to it, and lives as long as the script. Its ROUTEs and Scripts work as in an instance the document holds. For an EXTERNPROTO that is not loaded, it starts the load and throws `InvalidNodeException` unless the definition is ready at once |
| `urls` | EXTERNPROTO only: its url list |
| `loadState` | EXTERNPROTO only: `NOT_STARTED_STATE`, `IN_PROGRESS_STATE`, `COMPLETE_STATE` or `FAILED_STATE` of `X3DConstants` |
| `loadNow()` | EXTERNPROTO only: starts the load and returns at once. Read `loadState` on a later tick for the outcome |

EXTERNPROTO urls go through the host's prototype resolver, relative to the
document that declares them.

## World requests

`loadURL` resolves local `#Viewpoint` candidates in the script's document.
A match queues a Viewpoint bind with the URL jump rules. When the URL list
reaches an external candidate, the SDK hands the request to the host after
the tick. `replaceWorld` also goes to the host after the tick. Both
host-handled operations require a handler (`ScriptOptions::browserHandler`,
C ABI `browser_handler`).

| Call | The host receives |
|---|---|
| `loadURL(url, parameter)` | The url list in preference order, the parameters (`target=…`, as for Anchor) and the script's document directory |
| `replaceWorld(nodes)` | The nodes (an MFNode, or an object with `.rootNodes` such as a `createX3DFromString` result) and the scene's author-field store. `codec::documentFromNodes` (C ABI `x3d_world_document`) turns them into a new document that shares no node with the running one, keeping Script and PROTO-interface field values; ROUTEs are not carried |

## Field-type objects

A structured SF value is a JS object with numeric own properties (`x/y/z`,
`r/g/b`, `x/y/z/angle`). An object literal such as `{x: 1, y: 2, z: 3}` is
also accepted where a value is expected.

| Type | Constructors | Methods |
|---|---|---|
| `SFVec2f/2d/3f/3d/4f/4d` | Components | `add`, `subtract`, `multiply`, `divide`, `negate`, `dot`, `length`, `normalize`, `toString`; `cross` on the 3-component types |
| `SFColor`, `SFColorRGBA` | Components | `setHSV`, `getHSV`, `toString` |
| `SFRotation` | Four numbers, axis and angle, or from and to vectors | `getAxis`, `setAxis`, `inverse`, `multiply`, `multVec`, `slerp`, `toString` |
| `SFImage` | Width, height, components, pixels | Properties `width`, `height`, `comp`, `array`; `x` and `y` are the VRML97 names of the size |
| Every `MF*` | Elements | MF values are JS arrays: `new MFVec3f(a, b)` returns an `Array`, for which `Array.isArray` is true. An element below `length` that was never assigned reads as the default of its type |
| `VrmlMatrix`, `X3DMatrix4`, `X3DMatrix3`, `SFMatrix4f/4d`, `SFMatrix3f/3d` | Every element in row-major order, another matrix to copy, or none for the identity | `setTransform`, `getTransform`, `inverse`, `transpose`, `multLeft`, `multRight`, `multVecMatrix`, `multMatrixVec`, `toString` ([Matrices](#matrices)) |
| `SFString`, `SFFloat`, `SFDouble`, `SFInt32`, `SFTime` | One value | A JavaScript `String` or `Number` object, for older content such as `new MFString(new SFString(text))`. Scalar field values are primitives |
| `SFNode` | VRML or X3D text holding one node | The node, as `createVrmlFromString` makes it (ISO/IEC 14772-1 C.6.6.2). Throws when the text holds no node or several |

- Index access (`v[0]`, `c[2]`, `r[3]`) reads and writes the named component.
- `a.multiply(b)` on `SFRotation` applies `a` first, then `b` (the Open
  Inventor convention X_ITE also uses; the standard's wording does not fix the
  order).
- Values the runtime pushes into a script (handler arguments, seeded author
  fields) get the same prototypes. Each engine keeps its own name-to-prototype
  table, so a script that overwrites `SFVec3f` does not change what pushed
  values receive.
- SFString and MFString values keep embedded NUL characters.
- An array element the script never assigned, such as those a larger `length`
  adds, reads as the default of its type and reaches the field as that. A
  structured default is stored when first read, so `points[4].x = 1` works on
  one. At or past `length`, an element of a structured type reads as the default
  too and joins the array when the script writes a component of it, so
  `points[points.length].x = 1` appends; other types read as `undefined` there.
- There is no `SFBool` constructor, because a JavaScript `Boolean` object is
  true in a condition whatever it holds.

### Matrices

The matrix objects follow ISO/IEC 14772-1 C.6.19 and ISO/IEC 19777-1 7.9.11 and
7.9.12. Points are row vectors and the translation is the last row. An `SFMatrix`
value, made by a script or read from a field, has the same functions but is a
flat array of its elements. Either kind can be passed where a matrix is expected.

| Expression | Meaning |
|---|---|
| `m[r][c]` | The element in row `r`, column `c`, for reading and writing. Not for `SFMatrix` values |
| `m[i]` | Element `i` in row-major order. In an `SFMatrix` value it can be written; in the others it is a row that reads as that number, so they can be assigned to an `SFMatrix` field |
| `a.multRight(b)`, `a.multLeft(b)` | `a` then `b`; `b` then `a` |
| `m.multVecMatrix(v)`, `m.multMatrixVec(v)` | The point times the matrix, and the matrix times the point, divided by the homogeneous coordinate |
| `m.setTransform(t, r, s, so, c)` | The matrix of a Transform with those fields. Arguments left out or null take the Transform's defaults |
| `m.getTransform(t, r, s)` | Writes the components into the objects passed, skipping any left out or null. Shear is dropped, and a reflection gives a negative scale on the last axis |
| `m.inverse()` | A matrix of NaN when `m` is singular |

The rotation arguments of the 3x3 matrices are an angle in radians or an SFVec3f
whose `z` is that angle.

## Node handles and field access

An SFNode value in script code is a handle: a small table id the script can
neither read nor forge ([ADR-0048](../explanation/decisions/0048-script-node-handles.md)).

| Operation | Behavior |
|---|---|
| `node.field` | Reads the field; the value carries the field-type methods. An unknown name reads as `undefined` |
| `node.field = v`, `node.set_field = v` | Writes the field. On the Script itself: posts an event. On another node: requires `directOutput`; sent as an input event when the function returns, carrying the last value written to that field, so the node's handlers and the ROUTEs from the field fire. A read before then gives the previous value ([ADR-0107](../explanation/decisions/0107-directoutput-writes-are-input-events.md)) |
| A field with a fixed set of values, such as `FontStyle.style` or `Layout.align` | An SFString or MFString. Reads give the X3D 4.1 spelling (`SLIP_2`); writes also take the older one (`SLIP-2`). Writing a value the field does not have sends nothing |
| Write to an unknown, `outputOnly` or `initializeOnly` field | Throws `InvalidFieldException` |
| Write without `directOutput` to another node | Throws |
| Assign a handle to an SFNode or MFNode field | The field shares ownership of the node, as with DEF/USE |
| `a == b`, `a === b`, `indexOf` | Two references to one node are equal |
| `String(node)` | `[SFNode Transform]` |
| Handle to a node the scene dropped | Resolves to null |

`node.equals(other)` tells whether two handles name one node. `==` gives the same
answer here; ISO/IEC 19777-1 4.3.3.1 lets other browsers return false.

Every node handle has these functions, unless the node has a field of the same
name. On a disposed node they throw (`SAI_DISPOSED`), except `equals`.

| Function | Result |
|---|---|
| `getNodeName()` | The node type name. For a PROTO instance, the PROTO's name |
| `getNodeType()` | An MFInt32 of `X3DConstants` values: each abstract type the node implements, then its own type, or `X3DProtoInstance` for a PROTO instance |
| `getFieldDefinitions()` | An array of `{name, accessType, dataType}`, with `X3DConstants` values. Includes author fields; for a PROTO instance, the interface fields and `metadata` |
| `toXMLString()`, `toVRMLString()` | The node and its descendants as X3D XML or ClassicVRML. Fields at their default are left out, a node used twice is DEF and USE, and a PROTO instance is written as an instance with its present field values, without the declaration. A node a writer cannot express gives an empty node and a "not reproducible" comment |

### X3DConstants

`X3DConstants` holds the constants of ISO/IEC 19777-1 7.9.13 (Table 7.88), as
distinct integers. Scripts should use the names; the numbers can change between
versions.

| Names | Meaning |
|---|---|
| `inputOnly`, `outputOnly`, `inputOutput`, `initializeOnly` | Access types |
| `SFBool`, `MFBool`, and so on | Field types |
| `X3DNode`, `X3DChildNode`, and so on | Abstract node types, and `X3DProtoInstance` |
| `Anchor`, `Appearance`, and so on | The built-in node types |
| `INITIALIZED_EVENT`, `SHUTDOWN_EVENT`, `CONNECTION_ERROR`, `INITIALIZED_ERROR`, `NOT_STARTED_STATE`, `IN_PROGRESS_STATE`, `COMPLETE_STATE`, `FAILED_STATE` | Browser events and load states; no service here reports them |

## Scene creation

`createX3DFromString(text)` and `createVrmlFromString(text)` behave the same.

The SDK parser checks complete documents against the profile and components
of the document containing the Script. Headerless XML and Classic fragments
and VRML97 inherit those declarations. Java's `createX3DFromStream` uses the same check.
The asynchronous URL service continues to the next candidate when a
document exceeds the limit.

| Aspect | Behavior |
|---|---|
| Accepted text | A full document in any encoding, an XML fragment without `<X3D>`, or ClassicVRML without a header line; a leading UTF-8 BOM is stripped |
| Result | An MFNode array of the new root nodes that also answers to `.rootNodes`, so `group.children = Browser.createX3DFromString(s).rootNodes` works. It has `getNamedNode`, `updateNamedNode` and `removeNamedNode` for the DEF names in the text, the same three for its imported and its exported nodes, and the PROTO members of [`currentScene`](#currentscene) for its declarations, which need no `directOutput` and keep each declaration's own name. Text with only PROTO declarations is valid. Valid text without nodes gives an empty scene |
| `directOutput` | Not needed to create nodes; needed to insert them into another node's field |
| Text that is not valid X3D | Throws `InvalidX3DException`: malformed text, an unknown node type or field, a value its field type cannot hold, a node inside itself, or a ProtoInstance without a declaration. Content under a wrong containerField, and a missing header, are accepted |
| Lifetime | The created roots live as long as the script |
| PROTOs | Instances in the text work as in a document. An EXTERNPROTO loads through the host's resolver, against the script's document directory (for `createX3DFromURL`, the file's own). One the host is still fetching is filled in after its nodes are in the scene; one that cannot be loaded is noted in the script's log and has no content. The declarations stay with the created scene: use `updateProtoDeclaration` to give them to `currentScene` |
| ROUTEs and Script fields | ROUTEs in the text, and the author fields of its Scripts, work once their nodes are in the scene. A ROUTE ends with either of its nodes |
| IMPORT and EXPORT | They name nodes of the created scene only: `getExportedNode` finds an exported node at once, `getImportedNode` once its Inline is in the running scene and has loaded. A ROUTE in the text to or from an imported node works from then on. `currentScene` does not get the names |
| No factory configured by the host | Throws |
| Over the host's resource quota | Throws a catchable error |

`createX3DFromURL` fetches each url in turn through the host's resolver
(`AssetKind::Inline`, against the script's document directory). A Failed or
unparsable entry gives way to the next url and is noted in the script's log. A
file is read as the browser reads a world, so what is not valid in it is noted
in the log and the rest is used.

| Form | Result |
|---|---|
| `createX3DFromURL(url)` | Returns the scene, as `createX3DFromString` does. It never waits: when the resolver has not got the file yet it throws `URLUnavailableException`, and a later call can succeed. The web viewer's fetches are never ready at once; use another form there |
| `createX3DFromURL(url, callback[, data])` | Returns null. `callback(scene, data)` runs on a later tick, as a call of the script; `scene` is null when no url loads. `callback` is a function or the name of one, and `data` any value |
| `createX3DFromURL(url, node, field)` | Returns null. The root nodes go to `node.field` on a later tick, which must be an MFNode `inputOnly` or `inputOutput` field. Sending to a node other than the script needs `directOutput`, checked at the call |

The last two ask a Pending resolver again on later ticks. At most
`ScriptSystem::kMaxQueued` of them are in flight; further calls throw.

## Clock

`Date.now()`, `Date()` (with or without arguments, as in ECMA-262) and a
zero-argument `new Date()` read the same clock as
`Browser.currentTime`, in milliseconds (seconds × 1000), so scripts stay
reproducible under `x3d sim`'s deterministic clock. `Date` with arguments,
`Date.parse`, `Date.UTC` and the prototype methods keep their native behavior.

## Output events

| Assignment | Event |
|---|---|
| To an `outputOnly` global, even with the same value | Always generated (§29.2.4, SCRIPT-OUTPUTONLY-REEMIT) |
| To a component or element of an `outputOnly` value (`out.x = 1`, `out[0] = 1`) | Generated with the whole value, if it changed |
| None: an `outputOnly` value assigned on an earlier call | None; the value is not re-sent (SCRIPT-OUTPUTONLY-STALE) |
| To an `inputOutput` global with an unchanged value | None. Values compare as field values: a different node, or NaN changed to Infinity, is a change |
| To an `inputOutput` global with a new value | Generated after the handler returns |

The events of one function are sent after it returns, in the order in which the
script first assigned each field. Assigning a field again keeps its place and sends
the last value. Fields changed only through a component or element come last, in
declaration order (SCRIPT-OUTPUT-ORDER).

## Related

- [Script execution](subsystems/system-script.md)
- [ADR-0107: directOutput writes are input events](../explanation/decisions/0107-directoutput-writes-are-input-events.md)
- [ADR-0048: Script node handles](../explanation/decisions/0048-script-node-handles.md)
