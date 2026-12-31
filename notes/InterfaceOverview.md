# How the Trainz interface works

Trainz Simulator 2012 (build 61388) does not draw its entire interface as a web page over the
3D scene. The **Select Route** button, a **session briefing** and an **online news page**
illustrate three different parts of the game. Only the last one needs Mozilla.

## A menu is a tree of controls

Jet has its own window system. Its `Desktop` is the part of the engine that manages the
interface inside the game window, not the Windows desktop. It keeps track of which controls
are visible, which one is under the pointer and which one receives keyboard input.

The basic building block is a `Region`: a rectangle that can contain other regions, respond
to events and paint itself. A dialog can describe its controls and their properties in a
`dialog.txt` resource. Jet reads the description, creates each control by name and connects
it to its parent. A route picker might look like this (illustrative, not the actual resource):

```text
Dialog
├── EditBox        Search field
├── ListView       Available routes
│   ├── Row        Municipal Transit Railroad
│   ├── Row        …
│   └── Slider     Scroll position
├── Static         Route preview
└── Button         View Sessions
```

This is a containment tree, not a class hierarchy. A row belongs to a list, but it is not a
kind of list. The game decides which routes to show and what happens when you choose one.
Jet supplies the controls, handles input and draws the result.

## What happens when you hover over a button?

1. `InputSystem` reports a mouse movement. The active desktop state uses the pointer position
   to find the region under it. A disabled control or an active drag can change how it responds.
2. The old and new controls receive focus notifications. The button can change its appearance
   without taking keyboard focus away from a text field.
3. Jet marks the affected rectangle as **dirty**, meaning its pixels are out of date. On the
   next paint pass, it combines pending changes and clips drawing to the affected area.
4. Controls paint into a bitmap in memory. `InterfaceResources` supplies fonts, glyphs, icons
   and borders. `InterfaceSystem` decides what to paint and where.
5. The updated rectangles go to a `Canvas` in `Render2DCore`. The rendering system displays
   the layer at its assigned position, depth and opacity over the scene.

This is why changing a button need not redraw every menu pixel. Moving or fading a whole
layer is also different from redrawing its contents. The same engine has separate paths for
sprites and on-screen overlays, so not every visible object belongs to one big menu bitmap.

See [desktop updates](../src/jet/ui/InterfaceSystem_7c/DesktopRuntime.cpp),
[region painting](../src/jet/ui/InterfaceSystem_7c/RegionPaint.cpp) and
[canvas updates](../src/jet/ui/InterfaceSystem_7c/RegionDisplay.cpp).

## Two ways to display HTML

**Scenario content.** A session author can use TrainzScript to supply a page of instructions,
images and interactive elements. The name `Browser::LoadHTMLString` is easy to misread:
it sends markup to the game's own HTML renderer, not to Mozilla. The game contains classes
for storing the markup (`HTMLBuffer`), breaking it into tokens (`HTMLToken*`) and displaying
it (`HTMLWindow`). It also has controls for buttons, clocks and video. A welcome page can
therefore look like a small website without opening a web connection.

**Online content.** Trainz also ships a real browser, Mozilla XULRunner, in `bin/mozilla`.
The game loads it for web views such as news, online help and store pages. It runs on its own
thread. The game forwards navigation, focus, resize and mouse events through a separate
`IWebBrowser` interface.

The distinction matters for compatibility. Replacing XULRunner for x64 should not change
how an old session interprets its briefing. Conversely, rebuilding the two Jet UI DLLs does
not recreate the game's HTML parser. The [binary analysis](../MODLOG.md#step-67-decisions-mozilla-cg-speedtree-2026-10-21)
identifies these paths; the [Win32 checks](Interface.md#game-checks-and-limitations) cover
the in-game briefing, not the online browser or every supported HTML tag.

## Where scaling would fit

Jet currently takes its desktop dimensions from the window or viewport. A future UI scale
could give controls a smaller **logical** desktop while leaving the 3D scene at full resolution.
At 200%, a button 100 logical units wide would occupy 200 screen pixels. A click at pixel 300
from the viewport's left edge would reach the UI at logical coordinate 150. A click on a
track switch in the world must still use the original scene coordinates.

[`Canvas::SetScale`](../src/jet/graphics/Render2DCore_7c/Canvas.cpp) already scales the contents
of a layer, but not its screen origin. Enlarging the bitmap alone would leave windows in the
wrong places and would not make their buttons clickable at the new positions. It would also
enlarge existing glyph pixels rather than draw sharper letters. The [scaling plan](../PORT_PLAN.md#future-enhancement-interface-scaling)
therefore separates layout and input mapping from higher-resolution text rendering. Neither
change is enabled in the current build.
