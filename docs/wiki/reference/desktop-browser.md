---
title: Desktop browser
summary: The packages, controls and stored files of x3d-browser, a Linux, macOS and Windows window for worlds, and what its worlds may reach.
tags: [reference, rendering, rust, navigation, troubleshooting]
updated: 2026-12-25
related:
  - ../how-to/use-the-desktop-browser.md
  - ../how-to/build-the-desktop-browser.md
  - ../how-to/allow-what-a-world-asks.md
  - ../how-to/control-a-world-from-another-program.md
  - examples/wgpu-host.md
  - examples/web.md
  - subsystems/rust-crate.md
  - subsystems/system-navigation.md
---

# Desktop browser

`apps/browser` is an X3D browser for the Linux, macOS and Windows desktop. The runtime behind the
[`x3d` crate](subsystems/rust-crate.md) runs the world, with
[Jolt](subsystems/physics-jolt.md) for its physics, the
[native wgpu host](examples/wgpu-host-embedding.md#a-window) draws it, with four samples per pixel
unless the world [asks for one](#browser-options), and
[egui](https://github.com/emilk/egui) draws the window.

| Guide | For |
|---|---|
| [Install and start it](../how-to/use-the-desktop-browser.md) | The packages, a first world, updates and removal |
| [Allow or refuse what a world asks](../how-to/allow-what-a-world-asks.md) | The questions above a world, and the sites it may load from |
| [Control a world from another program](../how-to/control-a-world-from-another-program.md) | Python programs and AI agents |
| [Build it](../how-to/build-the-desktop-browser.md) | Changing it, and systems without a package |

## Packages

Nightly and manual runs of the [CI workflow](https://github.com/delta9000/x3d-cpp/actions/workflows/ci.yml)
on `main` keep them as artifacts, and the [download page](https://delta9000.github.io/x3d-cpp/download/)
has the newest of each. They are development builds, not releases. `mise run browser-package` builds those of the system it runs on.

| Artifact | Package | What it is |
|---|---|---|
| `x3d-browser-linux-x86_64` | `x3d-browser_0.1.0_amd64.deb` | Declares the libraries it needs |
| | `x3d-browser-0.1.0-linux-x86_64.tar.gz` | One directory that runs from anywhere |
| `x3d-browser-macos-arm64` | `x3d-browser-0.1.0-macos-arm64.dmg` | X3D Browser for the Applications folder |
| `x3d-browser-windows-x86_64` | `x3d-browser-0.1.0-windows-x86_64-setup.exe` | Installs for the user, or for everyone with `/ALLUSERS` |
| | `x3d-browser-0.1.0-windows-x86_64.zip` | One directory that runs from anywhere |

No certificate signs them. The version stays at 0.1.0 until there is a release. The About window and
`x3d-browser --version` add the day and the commit of the build. The `.deb` has them in its version, so that
a later one replaces an earlier one.

| System | Needs | Draws with |
|---|---|---|
| Linux | x86_64, glibc 2.39 | A Vulkan driver that blends into RGBA32Float |
| macOS | 13.3 on Apple silicon | Metal |
| Windows | 10 version 1809, x86_64 | Direct3D 12. Without a graphics card Windows draws with the processor |

The Linux program uses the system's Vulkan loader and driver, ALSA, `libudev`, `libxkbcommon`, `libxkbcommon-x11`, and the
Wayland client or X11 libraries (`libX11`, `libX11-xcb`, `libxcb`, `libXcursor`, `libXi`).
The macOS and Windows packages use nothing that the system lacks.

The system opens `.x3d`, `.x3dv`, `.x3dj` and `.wrl` files and `.x3dz`, `.x3dvz` and `.wrz` with the
browser, and Linux their `.gz` forms too. On Windows a type that another program has stays with it.
`.json`, `.gltf`, `.glb`, `.ply` and `.spz` files keep the programs they had.
`third-party.txt` in the package has the licences of what is linked in.

## Command line

`x3d-browser [ADDRESS or FILE]` takes what the address field takes. Without it the window opens on the start page.
`--help` and `--version` print and exit. On Windows the program has no terminal to print to.

## Window

| Control | Effect |
|---|---|
| Address field, Ctrl+L | Opens an `http`, `https` or `file` address, a file, also below `~`, or a site's name. The field takes up the old address, so typing replaces it, and Esc puts it back. One that cannot be read stays to be put right |
| Open…, Ctrl+O, dropping a file | Opens a file in this tab, in any [encoding](capabilities.md), glTF, a splat capture, or the JSON file of a [3D Tiles](#3d-tiles) tileset |
| Back, Forward, Reload | Alt+Left, Alt+Right, Ctrl+R or F5 |
| Stop, Esc | Takes the place of Reload during a load, and ends it. The world before it goes on |
| Close the world, Esc | Leaves a world that has not responded for 3 seconds |
| Tabs, Ctrl+T, Ctrl+W, Ctrl+Tab, Ctrl+Shift+Tab | A new tab, closing one, the next and the previous one. Closing the last tab closes the window |
| Bookmark, Ctrl+D | Keeps the address, or forgets it |
| Scene, Ctrl+I | The [nodes of the world](#scene-panel) and their fields |
| Save a copy, Ctrl+S | Saves the world as [files of its own](#saving-a-copy) |
| Remote control…, in the Menu | Lets [other programs](#remote-control) see and change the world |
| Menu | A picture of the world or one [from each viewpoint](#pictures), a copy of the world, its source, its nodes, remote control, full screen, the keys, the settings, the guide to this program, and About with the version and the graphics driver |
| Menu, Example worlds | Goes to a start page, with the [example worlds](#example-worlds) |
| F1 | Lists the keys |
| F11 | Full screen |
| F12 | Saves the world as it is shown as a PNG file in the user's folder for [pictures](#pictures) |
| Sound, volume | For every tab. A narrow window leaves the volume to the settings, and has the controls in rows of their own |
| Viewpoints, navigation types | Lists of what the world offers. The buttons beside the viewpoints go to the previous and the next one, and choosing the one in use goes back to it. A viewpoint without a description goes by its DEF name |
| View all | Moves back until the whole world is in view |
| View | A menu that goes back to the viewpoint, levels the view to the horizon, sets the headlight, collision with walls, the speed at 0.1 to 10 times the world's own and whether a world that names no centre of rotation turns about its middle (on at first), hides the lists of viewpoints and navigation types, puts these settings back to where they started, copies where the user is as a Viewpoint, and [shows how the world is made](#how-a-world-is-made) |
| Pause | Stops the world's time and sound. A world's time is [the time of day](subsystems/system-time.md#time-origin-absolute-epoch-vs-application-relative), less its pauses. The user goes on: every key, drag, wheel, touch and gamepad movement, a WALK's fall and the way to a viewpoint or an object work as in a running world |
| Messages | What the world printed, and what is wrong in its files, with the line where it is known. The button counts the errors in red and the warnings in yellow. A problem shows once with its count. A click on one with a line shows it in the source. "Problems only" leaves out what Scripts print, "Copy" copies what is listed, and "Clear" empties the list. It keeps the newest 1,000. Another world starts with none |
| Source, Ctrl+U | The text of the world's file, up to 4 MiB, with its lines numbered, to read and copy |
| Window title | The world's title, or the description a Script sets |

macOS has Cmd in place of Ctrl, but for Ctrl+Tab. There Cmd+[ and Cmd+] go back and forward, and
Ctrl+Cmd+F is full screen beside F11.

A world without a Viewpoint starts at the default one, 10 m from the origin, and one without a Background
is black (ISO/IEC 19775-1 §7.2.2). A glTF model or splat capture opened by itself shows whole;
an X3D copy of it has no Viewpoint and starts at the default one.

In the world the primary button drags and clicks, the other buttons pan, and
the wheel zooms. A double click goes to the object under the pointer, and shows the
whole world beside its objects. The arrow keys and W, A, S and D move,
unless a text field or the Tab key has taken the keyboard. Home, End, Page Up and Page Down go to the first, last, previous
and next viewpoint (ISO/IEC 19775-1 §G.2). In the navigation type Explore, a drag with Ctrl zooms, one with Alt pans, and
a click with Shift [goes nearer to that point](subsystems/system-navigation.md#explore-2344) and turns about it from then on.

| Input | Effect |
|---|---|
| One finger | Drags and clicks, as the primary button does |
| FPS mouse look, in the View menu | In WALK and FLY a click on the world captures the mouse, which then turns the head while the keys move. Esc, another window, tab or dialog gives the mouse back and turns it off. The entry is grey in the other navigation types |
| Two fingers | Pan, and zoom as they part or close |
| Gamepad, left stick and triggers | Move. The left trigger goes down and the right one up |
| Gamepad, right stick | Turns the head in WALK and FLY, else goes round the world |
| Gamepad, shoulder buttons | Previous and next viewpoint |
| Gamepad, top button (Y or triangle) | Shows the whole world |

A bubble in the lower left corner of the world says what happens: how much of a load has
arrived, the description of the sensor or Anchor under the pointer, a saved picture, or
files on their way. The pointer reaches the world through it. An error of the window
itself, such as an address that cannot be read, stays there for 10 seconds, before anything else.

Until a world has its first picture, the tab says which one is opening. A world before it runs
and shows until the new one is loaded, and then its last picture fades.

A world that does not open, such as a file that is not there, leaves a page with the address, the reason, a button to try
again and one to go back to the world before it, which keeps running. Where the file is
text, another button shows it, at the line the reason names.

What the View menu sets lasts until another world opens in the tab or the user loads this one again. What it
[shows of how the world is made](#how-a-world-is-made) and a pause last for the tab. Without collision
WALK still stands on the ground. The copied Viewpoint, or OrthoViewpoint, has the
position in the world's coordinates, so it belongs at the top of the scene. It is in
ClassicVRML where the world's file is in ClassicVRML or VRML97, and in XML otherwise.

A file opened from disk loads again when it changes, and the view stays. Only the
world's own file is watched, not its Inlines, images or scripts.

A file opened in the system's file manager gets a tab of its own on macOS, and a window of its own on Linux and Windows.

An Anchor that names a world opens it in its tab, or in a new one when its
`parameter` has a `target` other than `_self`, `_parent` or `_top`. One that names
a web page opens the system's web browser. What a world does
only after the user agrees is under [Permissions](#permissions). The world in a hidden window or tab
keeps running, with its sound. There are at most 32 tabs.

An empty tab is the start page. It lists the bookmarks, the recent worlds and the [example worlds](#example-worlds). A cross
takes a bookmark or a recent world off its list, and "Clear" empties the recent ones. The Tab key reaches every
control, and each has a name for screen readers.

## Example worlds

The browser comes with a world that shows many parts of X3D at once, and worlds that each show one part. They need no network. The start page
has them with a picture. A row above an open one says what there is to do in it, and
leads to the previous one, the next one and all of them.

| World | What it shows |
|---|---|
| The orrery | Six planets on arms that twelve gear wheels turn. A Script cuts the teeth and keeps the wheels in mesh at any speed, forward and back, PROTOs make the wheels, a PointLight throws the planets' shadows round a hall that the Script builds, a pendulum swings on a hinge of the physics engine, and two viewpoints ride on the arms |
| Materials | PhysicalMaterial from rough to smooth and from plastic to metal, a scanned bronze, and light from a photograph around the world |
| Lights and shadows | Spotlights whose colours add up, their shadows, and a picture that a projector throws |
| Textures | A movie, normal maps, a mirror and a camera that draw the world again |
| Shapes | A NURBS surface to bend, extrusions, a height field, lines, points, and Text in several scripts |
| Animation | A railway on interpolators, smoke, a flag and a day that turns into night |
| Controls | Dragging, turning, sliding and pressing sensors |
| Scripts | The game of life in ECMAScript, which builds its cells |
| Physics | A wrecking ball on a chain, and a wall of loose bricks |
| A walk | Ground, walls, stairs and a door for WALK, with fog and levels of detail |
| A walking person | A skinned H-Anim figure |
| Particles | Fire, smoke, water and snow |
| Shaders | A sea in a GLSL program |
| Volumes | One scan in several render styles |
| Gaussian splats | A Gaussian splat capture beside the model it was made from |
| The globe | The Earth at its size, with places by latitude and longitude |
| Sound | A piano of oscillators, and a bee that is heard where it flies |
| Layers | Four views of one robot in layers of their own, and a heading placed by a layout |

They are ordinary files, in `share/x3d-browser/worlds` of the Linux packages, in
`Contents/Resources/worlds` of the macOS program and in `worlds` beside the Windows program.

## How a world is made

The View menu's Show list is for the authors of worlds. Everything in it is off at the
start, and lasts for the tab.

| Entry | What it shows |
|---|---|
| Surfaces, Wireframe, Points | The world's triangles filled, by their edges or by their corners, with both sides. A corner is 3 pixels wide, more on a display that is scaled up, and one device pixel where the world has a shader program of its own. Lines, points and Text stay as they are. Wireframe is greyed out if the graphics device cannot draw it |
| Bounding boxes | A box around each object, seen through others. At most 2,000 |
| Viewpoints | A small camera with its name where each viewpoint of the active layer's list is, the same size from near and far. At most 200 |
| Statistics | Frames a second, the time a frame takes the world and the drawing, the objects in view and in all, triangles, draw calls and lights, over half a second |

## Browser options

A world's Scripts change how the browser draws it with
[`Browser.setBrowserOption`](script-api.md#browser-object) and the options of
ISO/IEC 19775-1 Table 9.2. The options go back to the first value here when a world opens or loads again.

| Option | Values and effect |
|---|---|
| `Antialiased` | `TRUE`: four samples per pixel. `FALSE`: one, so edges are jagged |
| `Dashboard` | `TRUE`. `FALSE` hides the lists of viewpoints and navigation types below the world. The address, the tabs, the menus, Pause and Messages stay, and "Navigation lists" in the View menu brings the lists back |
| `EnableInlineViewpoints` | `TRUE`. `FALSE` leaves the viewpoints of Inlines out of the list |
| `PrimitiveQuality` | `Medium`. `Low` draws a Sphere, Cone and Cylinder with half as many faces in each direction, `High` with twice as many. A Box always has six |
| `QualityWhenMoving` | `Same` and `High`: no change. `Medium` draws three quarters of the picture's width and height while the camera moves, `Low` half, and enlarges it. The whole picture is back 0.2 seconds after the camera rests |
| `Shading` | `Phong`. `Flat` gives each triangle one normal. `Wireframe` draws the edges of the triangles. `Gouraud` looks like `Phong`, because light is worked out for each pixel. The View menu's Wireframe and Points come before it. Not honoured on a graphics device that cannot draw lines for surfaces |
| `TextureQuality` | `Medium`: the four nearest texels. `Low`: the nearest one. `High`: mipmaps, and up to 16 samples along a slanted surface. For the filters that an ImageTexture or PixelTexture leaves at `DEFAULT` |

`setBrowserOption` returns `false` for the two options with no effect here:

| Option | Why |
|---|---|
| `MotionBlur` | The renderer has no motion blur |
| `SplashScreen` | The browser has no splash screen, and its Scripts only run once the world is open |

## Pictures

F12 saves what the world shows, without the bubble, boxes and viewpoint marks. "Save a
picture from each viewpoint" goes through the viewpoints of the world's list, waits at each until
the view has arrived and the files on their way are here, for 10 seconds at most, and
then goes back to where the user was. A paused world stays paused. Moving
or choosing a viewpoint ends it with the pictures so far. The files are named after the world and
the viewpoint, and no file is replaced.

## Scene panel

The panel lists the nodes of the running world and the fields of the selected one, with
values that follow the world four times a second.

| Part | Behaviour |
|---|---|
| Tree | A node opens to its children in every field, an Inline to its loaded scene, and a PROTO instance to its body. A node used twice stands in both places. Up to 5,000 rows |
| Find, then a click in the world | Opens the tree down to the object and selects it. The world does not see the click. Esc cancels |
| Fields | Every field that can be read, except those of nodes. A PROTO instance shows its interface, and a Script the fields it declares. The type shows under the pointer. At most 100 elements and 1,000 bytes of a value |
| Changing a value | `inputOutput` fields take another value: Enter sets it and Esc leaves it. The panel says why a value was refused. A ROUTE can overwrite it at once. Not for images, DEF names and values longer than the panel shows. The file stays as it is, so loading it again undoes the changes. A [copy](#saving-a-copy) has them |
| Hide, Show | Turns the selected node's `visible` field off and on. A PROTO instance has none outside, so what is in it is hidden |
| Show only | Hides everything beside the selected node and beside the nodes above it. Lights, viewpoints and the background stay |
| Show all | Shows what was hidden here, not what the world hides itself. Hidden nodes are struck through in the tree. A saved copy shows them |
| A changed file | What was open stays open, up to 200 nodes, and what was hidden shows again |

## Saving a copy

A copy is made of one of two things. A tileset cannot be saved. Of a world that a Script has put in the
place of the file's with `Browser.replaceWorld` there is only a copy as it is now.

| Copy of | What it has |
|---|---|
| The world's file | The world as its author wrote it, with the values changed in the [scene panel](#scene-panel). What else has happened in the world, such as what its Scripts changed or another program [added](#remote-control), is not in it |
| The world as it is now | Every node, value and ROUTE as it stands when Save is pressed, whoever changed it, and what the panel hides stays hidden. An animated value is saved as it is at that moment. Comments and layout are lost. When the copy opens, clocks and Scripts start again, so a Script that builds nodes at the start builds them a second time |

Messages lists a panel change that is not in the copy: one in an Inline or a PROTO's body and,
in a copy of the file, one to a node that the file does not have, such as a glTF model's. A copy of
the file also leaves a change out, and Messages lists it, where the running world has added nodes beside the
changed one, or beside one above it, or removed some: its place in the file is not known then. A node with a
DEF name is always found.

| Choice | Effect |
|---|---|
| Format | X3D as XML, ClassicVRML or JSON, or VRML97. The extension of the name in the file dialog decides, so `.x3dz`, `.x3dvz`, `.wrz` or a final `.gz` saves a compressed file. The file of a glTF model or splat capture keeps its format, and the world made of it is saved as X3D |
| With the files it uses | Every Inline, EXTERNPROTO, image, sound, movie, font, shader and Script goes with it, also the ones the world has not loaded yet |

The dialog looks for these files when it opens. It takes what the world has loaded, and
fetches the other files that the world, its Inlines, its EXTERNPROTOs and its glTF models
name, under the same [permissions](#what-a-world-may-reach) and size limits. The running world
does not change. Of a url list with several entries, the copy has the first that can be read.

| Not in the copy | How you can tell |
|---|---|
| A file that cannot be read, or is outside the world's folder and was not allowed | The dialog says so, and Messages lists it when the copy is saved |
| A file whose address only a Script's code makes | It cannot be found. Load it in the world first, and it goes with the copy |
| A file that only a node added since the world opened names, and that is not loaded yet | The url still leads to it |
| The world or page that an Anchor opens | The url still leads to it |

| Part of the copy | What it is |
|---|---|
| A copy of the world's file | The same bytes, unless the format or a url changes. Then it is written anew, without its comments and layout |
| A file below the world's own folder | Goes to the same place below the copy's folder |
| A file from elsewhere | Goes to a folder with the name of its server, or to `files` for one on this machine, and the urls that lead to it change |
| A url that leads to no saved file | Becomes a whole address in a world from the web, and stays as it is in a world from a file. The code of a Script and the urls inside a glTF model stay as they are |
| VRML97 | Has no place for much of X3D. Messages lists what was left out |

Only the file named in the dialog is replaced. Where a file that differs is in the way of
another, nothing is saved and the status line names it. A file whose address does not make a
plain file name stays on the web. In the world's own folder only the world's file is written.

## Remote control

The world in a tab can be served to other programs on the same computer over
[X3DRC](x3drc.md), for a script, an editor or an AI agent. The dialog shows the address and a
token, which a program sends to be let in. The [guide](../how-to/control-a-world-from-another-program.md)
does it with Python and with an agent.

| Rule | Behaviour |
|---|---|
| Role | Every token is an [`editor`](x3drc.md#roles-and-policy): it sees the whole scene, writes `inputOutput` and `inputOnly` fields, and adds, moves and removes objects. It cannot bring in or change Scripts, shaders, Inlines, microphones, network endpoints and urls, except pictures and sounds inside the text itself (`data:` urls) |
| The file | Stays as it is. Changes last until the world is opened again. A [copy](#saving-a-copy) of the world as it is now keeps them |
| Token | 128 random bits from the system, kept in memory and never written to a file |
| Address | On the loopback interface only, at a free port |
| Duration | Until it is switched off, another world opens in the tab, or the user loads this one again. When the world's file changes and loads again, the token stays, the port changes and programs have to connect again |
| Sign | "Remote" in the status line |

## Text

Text is drawn in the system's fonts, with its edges smoothed.

| Part | Behaviour |
|---|---|
| Family | `SERIF`, `SANS` and `TYPEWRITER` are the system's default fonts. Any other name is that of an installed font. A character that the font lacks comes from one for its script |
| Scripts | HarfBuzz rules place the letters: kerning, ligatures, letters that join or change places, and lines of mixed direction. `language` picks the forms of a language |
| Fonts of the world | A FontLibrary's TrueType, OpenType, WOFF or WOFF2 file, under its own family names and `family`. It comes before the system's fonts, but does not replace `SERIF`, `SANS` or `TYPEWRITER`. The Text of an Inline cannot use the fonts of the world around it. A world has at most 64, each of 64 MiB unpacked |
| Style | A font without a bold or an italic face is thickened or slanted |
| Vertical text | One upright character to an em |
| No fonts installed | The fonts in the program have Latin, Greek and Cyrillic letters and some symbols |

A world has room for some 4,000 different letters, in a texture of 4096 by 4096 texels.
What no longer fits is left out. A line is cut off after 64 KiB.

## 3D Tiles

The address of a tileset's JSON file, mostly called `tileset.json`, opens a world around
the tileset: a sky, two lights, and a viewpoint that sees all of it from the south, or
stands closer where the tileset has nothing to show from there.
The tiles in view load until at most 16 pixels of detail are missing, and make way
as the user moves on. They are [part of the scene](c-api/tiles.md#tiles-in-a-running-scene),
so the double click, collision and every navigation type work on them. The world's
speed is a twentieth of the tileset's radius per second.

The bubble shows whether tiles are on their way, and Messages lists the ones that
failed. A hidden window loads no tiles. The [limits of the tile controller](subsystems/3d-tiles.md#selection-and-limits)
apply. The bytes of a tile are let go 10 seconds after it has them, so they
do not add up to the 1 GiB a world may keep.

## What it keeps

| File | Content |
|---|---|
| `$XDG_CONFIG_HOME/x3d-browser/settings.json` | Sound on or off, the volume, whether the last tabs open at start (off by default), and the [other sites](#other-sites) worlds load from |
| `$XDG_CONFIG_HOME/x3d-browser/permissions.json` | What worlds [may do without asking](#permissions), up to 200 answers |
| `$XDG_DATA_HOME/x3d-browser/bookmarks.json` | Up to 500 bookmarks |
| `$XDG_STATE_HOME/x3d-browser/recent.json` | The last 20 worlds |
| `$XDG_STATE_HOME/x3d-browser/session.json` | The size of the window, and the open tabs if they are to come back |

On macOS all of them are in `~/Library/Application Support/x3d-browser`. On Windows the settings and the
bookmarks are in `%APPDATA%\x3d-browser`, the others in `%LOCALAPPDATA%\x3d-browser`.

Only the user can read the files, and each is replaced in one step. A damaged one is renamed to
`.json.damaged`, and the browser starts without it. A tab that comes back loads
when it is first shown.

A MovieTexture plays with its sound, and seeks, loops and changes speed as the world
says. A movie appears when its whole file has arrived, and a world's movies
together hold at most 1 GiB.

## What a world may reach

| World from | Files | Web |
|---|---|---|
| A file | Its own directory and below. Other folders once the [user agrees](#permissions) | Public [sites the user agrees to](#other-sites) |
| A public server | None | Its own site, and public sites the user agrees to |
| A server on this machine or the local network | None | Its own site, and any other site the user agrees to |

A server counts as local when all the addresses its name had during the world's own download are on this
machine or the local network. A name with a public address among them is a public server.

A world from a file cannot name a file on another computer (`file://host/`), which Windows would sign
in to.

A document or resource is at most 256 MiB. The runtime's
[parse limits](subsystems/parse-readers.md) and Script limits apply, and all Scripts together
get 100 ms of a frame. Shader programs run on
the GPU without a time limit, so a hostile one can stall the display until the
driver resets it. A world keeps at most 1 GiB of what it fetched from the web and can ask
for at most 20,000 addresses. A server has 15 seconds to take a connection, and a file two minutes to
arrive. The browser goes through the proxy that the environment names, such as in `HTTPS_PROXY`.

### Permissions

The [guide](../how-to/allow-what-a-world-asks.md) helps with the answers. A row above the world says what it wants and has the buttons to allow it, to allow it always,
and to refuse. The buttons that allow it work once the question has stood for half a second, so that a
question cannot slip under a click. An answer goes only to the world that asked. The address of a page
is shown without a user name, which could pass for its site. A world can ask for at most 100 folders and 100 sites.
What it wants beyond that is refused.

| A world wants | It is asked about | After "No" |
|---|---|---|
| To read a file outside its own folder, in a world from a file | For each folder, which includes the folders below. The world runs, and the file is pending. It does not learn whether the file exists | The files count as missing until the world is loaded again |
| To load a file from another web site: an Inline, a picture, a Script | For each [site](#other-sites). The world runs, and the file is pending | The site's files count as missing until the world is loaded again |
| To open a web page or a new tab from a Script | Each time | Its Scripts open nothing until the world is loaded again. Messages lists what they tried, and what they asked for while the question stood |
| To hear the microphone | When a MicrophoneSource first sounds. The world is silent there until the answer | The microphone stays closed until the world is loaded again |
| To exchange [DIS](subsystems/dis.md) messages | For each address and port. Its DIS nodes have no network until the answer | It gets no other address until it is loaded again |
| To start an email, from a Script or an Anchor | Each time. Only the recipient, `cc`, the subject and the text reach the email program | The same for a Script. The next click on the Anchor asks again |

#### Other sites

A site is a server's name, with its port where that is not the usual one: `a.b`, `www.a.b` and `a.b:8080` are
three. An address that leads on to another site needs the user's agreement for that one too. The world's own address
does not: the site it ends at is the world's own.

The settings say what holds for every world:

| Files from other web sites | A site in the list | Another site |
|---|---|---|
| Ask (the default) | Loads | The world's "Always" answers hold, and the user is asked about the rest |
| Only from the sites below | Loads | Does not load, whatever was answered before |
| Allow all | Loads | Loads |

The list has sites with spaces, commas or lines between them. `*.example.com` stands for every name below
`example.com`, not for itself. None of this lets a world from a file or a public server reach this
machine or the local network.

A glTF model opened by itself and a [copy](#saving-a-copy) do not ask. The model does not open where it needs a file from
a site that is not listed. The copy leaves out files from sites the running world was not
allowed to load from, and Messages lists them.

#### Microphone and answers that are kept

While a world hears the microphone, "Microphone on" stands below it, and a click there switches
it off until the world is loaded again. The browser opens the system's default microphone,
whatever `mediaDeviceID` says, as long as an active MicrophoneSource leads to an output, and
closes it a second after that. A StreamAudioSource is silent.

"Always" holds for the web site a world is from, or for the one file. The settings list these
answers and take them back. One for a folder covers those below it. A world that opens pages within 2 seconds of each other is asked
about again even then. An answer about a folder also holds when the world's file changes and
loads again. A glTF file opened by itself gets no files from other folders.

## When something fails

| Failure | What happens |
|---|---|
| A world does not finish a step | After 3 seconds (30 while it draws, since the first picture waits for the driver's shader compiler) the window says so. Closing or replacing the world starts a new engine thread. |
| A load is stopped | Its connections are shut and its parsing ends. A name lookup or a connection attempt ends by itself, within its time limit. |
| The graphics device is lost | The window opens again on a new device, and the world goes on where it was. If the new device is lost within 30 seconds, the world is closed. |
| The sound device goes away | It is opened again, with a try every 5 seconds. |
| There is no sound device | A world that makes a sound says so in Messages. |

`x3d_cancel` stops a load, the start of a session and the drawing walk. It is only checked
before a tick, so a tick that has begun runs to its end. The abandoned thread keeps its
processor and memory until then, and a call that never returned would keep them until the
program ends. The program can always be closed.

## When it draws

| World | Steps and pictures |
|---|---|
| Moving | One step and one picture for each frame of the window. A world too slow for that gets fewer of both. |
| Standing still | 60 steps a second. A new picture comes when something changes, and 4 times a second without a change. Statistics, viewpoint marks and a tour keep the full rate. |
| Without a picture for a quarter of a second, as in a hidden window | A step every 30 ms, so that its sound goes on |

The shaders that most worlds need are compiled as soon as the window opens, on a
thread of their own, and all tabs share them.

## Not covered

- Movies other than MPEG-1 with MP2 sound (`.mpg`, `.m1v`).
- The inside of a StaticGroup in the scene panel.
- 3D Tiles inside another world, and servers of tiles that need a key.
- Enter as a click on what is under the pointer (ISO/IEC 19775-1 §G.4).
- Colour fonts. Emoji are drawn in the Text's colour, from another font.
- Frames, and what an Anchor's `parameter` field says besides `target`.
- A cache between runs.
- Packages for other processors, signed packages, and releases.

## Structure

| Source | Responsibility |
|---|---|
| `src/app.rs`, `src/tab.rs` | The window with its keys, and one tab with its engine and history |
| `src/about.rs` | The version of the build and the links to the guide and the issues |
| `src/shell.rs` | Opening the window again on a new device |
| `src/finder.rs` | The files that Finder opens, which macOS sends as events |
| `src/style.rs` | The colors of problems and the font with the signs on the buttons |
| `src/toolbar.rs`, `src/status.rs`, `src/panel.rs`, `src/start.rs` | The rows above and below the world, the bubble over it, the messages and the source, and the page of an empty tab |
| `src/input.rs`, `src/pad.rs` | Pointer, keys, fingers and gamepad for the world |
| `src/view.rs`, `src/watch.rs` | Keeping the view, and noticing a changed file |
| `src/overlay.rs`, `src/tour.rs` | The boxes, viewpoint marks and numbers over the world, and the way to a picture from each viewpoint |
| `src/remote.rs` | Serving the world to other programs |
| `src/store.rs` | The files kept between runs |
| `src/source.rs`, `src/shot.rs` | The text of a world's file and the saved picture |
| `src/save.rs`, `src/gather.rs` | The saved copy, and the search for the files that go with it |
| `src/engine.rs` | The thread that owns the session, the GPU resources and the sound. Movies decode on [threads of the renderer](examples/wgpu-host.md#movies). Two pictures take turns, so a slow world does not hold up the window. Another thread compiles the first shaders |
| `src/inspect.rs`, `src/tree.rs` | What the scene panel knows of the world, and how it is shown |
| `src/permit.rs` | What a world asks the user for, and the answers that are kept |
| `src/world.rs`, `src/location.rs` | Opening an address, and which links may be followed |
| `src/tiles.rs` | The world around a tileset, and the tiles that come and go in it |
| `src/fetch.rs` | Files and web addresses, on six threads for each world. An `autoRefresh` fetches again and shows the old image meanwhile |
| `src/text/` | The system's fonts: which has a character, the shaping of a line, and the texture with the glyphs |
| `src/sound.rs` | A tenth of a second of sound, rendered ahead |
| `package/` | The packages of each system with their icons and file types, and tests that open a world from each |
| `src/examples.rs`, `worlds/` | The example worlds on the start page and the row above them. `tour.json` has their order and texts, `generate.py` makes the data files, and `stage.sh` puts the folder of a package together |
| `egui/` | A patch that moves egui 0.38 from wgpu 30 to the renderer's 31, and the script that applies it |

`mise run browser-check` runs the format check, clippy and the tests. The
tests drive the whole window without a display, on Linux with Mesa's lavapipe.
On Windows `X3D_BROWSER_WARP` names a `d3d10warp.dll` to test with, such as that of Microsoft's test package:
the one in Windows (10.0.26100.33648) crashes in about one of ten test runs, where several devices draw at once.
`mise run browser-package-check` opens a world from each package and looks for it on the screen. On Linux it
unpacks them into a scratch directory and uses Xvfb. On macOS and Windows it also opens the world by its
file type, for which it installs the program, so it is meant for CI.
