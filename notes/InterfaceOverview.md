# How the Trainz interface works

Open **Select Route** in Trainz Simulator 2012 (build 61388). You can type in the search
field, move the pointer over a route, scroll through the list and open the selected route's
sessions. Jet supplies the controls for these interactions. The game supplies the routes,
their previews and the action behind **View Sessions**.

That division of work is easiest to see by following a control from its description on disk
to the pixels on screen. Along the way, we'll look at why a single drop-down contains two
scrollbars, why releasing a button and clicking it are separate events, and how the game
displays a session author's instructions.

## A menu is a tree of controls

Jet has its own window system. Its `Desktop` is the part of the engine that manages the
interface inside the game window, not the Windows desktop. It keeps track of which controls
are visible, which one is under the pointer and which one receives keyboard input.

The basic building block is a `Region`: a rectangle with a position, size, visibility and
event handlers. It can contain other regions. A child's position is relative to its parent,
so moving a window moves the controls inside it. A parent can also offset its contents:
think of a long list moving behind a stationary frame as you scroll.

Jet can build this tree from a `dialog.txt` resource. It reads a control type, looks up the
code that creates it (a *factory*) and applies properties from the description. For example,
the name `IEdit` loses its leading `I`, then `Edit` resolves to `EditBox`. Game code can
also create controls directly. Both paths use the same [control registry](../src/jet/ui/InterfaceSystem_7c/Plugins.cpp).

### Inside a drop-down

What looks like one field with an arrow is a small working interface of its own. These are
the children that Jet creates by default. Each label gives the object's type and its name
inside the parent.

```mermaid
flowchart TD
    D[DropDown] --> E["EditBox: Edit"]
    D --> B["Switch: Button"]
    D --> S["Scroller: List"]
    S --> L["ListView: ListView"]
    S --> V["Slider: VSlider"]
    S --> H["Slider: HSlider"]
```

The list starts hidden. Pressing either the field or the arrow runs the same handler. Before
opening, Jet calls `OnBeforePopDown`, giving the owner a chance to fill the list. If it is
still empty, nothing opens. Otherwise Jet measures the list, caps its height and gives it
keyboard focus. The two sliders let the list scroll vertically and horizontally without
requiring both bars to be visible.

Selecting a row copies its value into the field, puts the caret at the end, closes the list
and returns keyboard focus to the drop-down. Only then does Jet notify the owner through
`OnUpdate`. A handler reading the field at that point sees the new value.

This tree describes **which objects contain other objects**. Inheritance answers a different
question: **which behavior can a control reuse?** For example, `Button` derives from `Static`,
which derives from `EditBox`. A button can reuse text layout and wrapping without behaving
like an editable field. `Switch` adds an on/off state to the button, and `Check` and `Radio`
build on that.

Source: [DropDown](../src/jet/ui/InterfaceSystem_7c/DropDown.cpp),
[Scroller](../src/jet/ui/InterfaceSystem_7c/Scroller.cpp) and
[button classes](../src/jet/ui/InterfaceSystem_7c/Button.h).

## From a mouse movement to a click

Suppose the caret is in the search field and you move the pointer over a button. The button
can light up while typing still changes the search text. Jet tracks **pointer focus** and
**keyboard focus** separately.

`InputSystem` delivers events to the desktop through an input extension. The active state
decides how to interpret them. In normal use it finds the region under the pointer and keeps
the path from that region to its parents. During a drag, a control can hold on to that path
even when the pointer leaves its rectangle. This lets you keep dragging a narrow slider
without having to stay exactly over it.

Here's the ordinary left-button path, with the control enabled and no drag in progress:

```mermaid
sequenceDiagram
    participant I as InputSystem
    participant D as Desktop
    participant S as NormalState
    participant B as Button
    participant G as Dialog handler
    I->>D: Pointer moves
    D->>S: Find the region under the pointer
    S->>B: GotFocus
    I->>D: Left button down
    D->>S: LDown
    S->>B: Press
    B->>G: OnDown
    Note over B: Show pressed appearance
    I->>D: Left button up
    D->>S: LUp
    S->>B: Release
    B->>G: OnUp
    Note over B: Clear pressed appearance
    opt Click reported and target still valid
        I->>D: Click
        D->>S: LClick
        S->>B: Dispatch along saved path
        B->>G: OnClick
    end
```

Why keep the release and the click separate? The interface can change between them. A
release handler might close the dialog. Jet saves the release path and can invalidate it
if the target disappears. The later click is then consumed instead of activating whatever
has just appeared underneath.

Holding a button is another distinct case. With `RepeatLeft`, Jet waits 400 ms before
repeating, then sets a 40 ms delay between repeats. With `FastLeft`, it repeats on every
held update. That distinction matters when comparing scroll behavior: the same number of
milliseconds need not include the same number of updates. In the [briefing tests](Interface.md#game-checks-and-limitations)
the distance varied even within one run. We did not record which callbacks fired in that
briefing, so the exact cause of the variation is still open.

Source: [desktop events](../src/jet/ui/InterfaceSystem_7c/DesktopInput.cpp),
[normal input state](../src/jet/ui/InterfaceSystem_7c/NormalState.cpp) and
[button callbacks](../src/jet/ui/InterfaceSystem_7c/Button.cpp).

## How a button becomes pixels

Two Jet modules share the drawing work. `InterfaceSystem_7c` knows that a button is pressed,
where it belongs and which appearance to use. `InterfaceResources_7c` knows how to measure
and draw text, icons and bitmap borders. A button can have a separate icon and border for
its pressed state. If the default pressed graphics are missing, the button can reuse its
focus graphics.

```mermaid
flowchart TD
    C["A control changes appearance"] --> D["Mark the affected rectangle dirty"]
    D --> P["Combine changes and clip the paint area"]
    P --> B["Paint the region tree into a bitmap on the CPU"]
    R["Font glyphs, icons and borders"] --> B
    B --> U["Update the changed rectangles on a Canvas"]
    U --> L["Render2DCore: position, depth and opacity"]
    W["3D scene"] --> F["RenderSystem: final frame"]
    L --> F
```

A **dirty rectangle** is an area whose stored pixels are out of date. If only a button
changes, Jet can repaint that part of the window. It combines pending changes, draws the
background, the control itself and its visible children, then applies the final paint pass.
Each parent clips drawing to its bounds. A partially visible row at the bottom of a list
therefore stops at the frame instead of painting over the next control.

Once the bitmap is on a `Canvas`, Jet can move the layer or fade it by changing its position
or opacity. A fade need not redraw every character at every brightness level. The desktop
also manages a cursor, and Jet has separate drawing paths for sprites and on-screen displays
such as the console and profiler.

### Why a short label can change the layout

Before drawing a caption, Jet needs to know how much space it occupies. A glyph is the
picture of one character. The width of the visible ink and the distance to the next
character can differ. Jet keeps both the measurements and the location of the glyph pixels.
Bitmap fonts can point into an existing image. For TrueType faces, Jet can rasterize glyphs
through Windows GDI and reuse them from a bitmap cache.

Consider a narrow label whose translation takes two lines instead of one. Jet measures words
against the available width and chooses line breaks. A `Static` control with automatic height
enabled measures **both** its normal and focused appearances and takes the larger height.
That detail keeps a change of focus from cutting off the last line. The font tests include
CP1251 Cyrillic; the recorded game sessions used the English interface.

Source: [region painting](../src/jet/ui/InterfaceSystem_7c/RegionPaint.cpp),
[layer updates](../src/jet/ui/InterfaceSystem_7c/RegionDisplay.cpp),
[glyph cache](../src/jet/ui/InterfaceResources_7c/Font.cpp) and
[line layout](../src/jet/ui/InterfaceResources_7c/FontLayout.cpp).

## Two ways to display HTML

### Instructions written by a session author

Start **Elevated Railroad** and the briefing presents a heading, photographs and paragraphs
of instructions. The author controls the content. TrainzScript exposes `Browser::LoadHTMLString`
for supplying markup to the game's own document viewer. A session can carry its instructions
with it and display them offline.

The names found in `trainz.exe` help identify the parts of this viewer:

| Name | Role |
|---|---|
| `HTMLBuffer` | Holds the markup supplied by the script. |
| `HTMLToken*` | Represents pieces of markup recognized while reading the document. |
| `HTMLWindow`, `HTMLWindowBase` | Present the document in a game window. |
| `IHTMLButton`, `IHTMLClock`, `IHTMLVideo` | Represent interactive or changing content inside a document. |

These are game-specific components. The class names alone do not tell us which tags a
particular session uses or which formatting rules the viewer supports.

### Online news, help and store pages

For online pages, `trainz.exe` loads Mozilla XULRunner from `bin/mozilla`. The game talks
to it through `IWebBrowser`. A dedicated `MozillaThread` receives requests to navigate,
resize the view, change focus and handle mouse or clipboard events.

The split gives us two different compatibility tests. To check a change to the session
viewer, open an existing add-on and inspect its text, images and interactions. To check a
replacement for XULRunner, open an online dialog and test navigation and input. The
[WebView2 plan](../PORT_PLAN.md#phase-3-x64) concerns the second path.

The [binary analysis](../MODLOG.md#step-67-decisions-mozilla-cg-speedtree-2026-10-21)
identifies the two paths. The [Win32 game checks](Interface.md#game-checks-and-limitations)
exercised the briefing with the rebuilt Jet modules, not the online browser.

## Where scaling would fit

Jet currently takes its desktop dimensions from the window or viewport. The proposed scale
setting would change how much space controls *think* they have, while keeping the 3D scene
at the display's native resolution. On a 4K monitor that would look like this:

| UI scale | Logical desktop | 3D scene |
|---:|---:|---:|
| 100% | 3840 × 2160 | 3840 × 2160 |
| 125% | 3072 × 1728 | 3840 × 2160 |
| 150% | 2560 × 1440 | 3840 × 2160 |
| 200% | 1920 × 1080 | 3840 × 2160 |

At 200%, a button starting 100 units from the left and measuring 80 units across would
occupy screen pixels 200 through 359. Clicking at pixel 300 should reach the UI at logical
coordinate 150. Clicking a track switch in the world must still use the original scene
coordinates. The same distinction matters for the cursor tip, drag distances and popups.

[`Canvas::SetScale`](../src/jet/graphics/Render2DCore_7c/Canvas.cpp) already scales a layer's
contents, but leaves its origin in screen pixels. Changing that setting alone would make
the button wider without moving it to the right place or adjusting its clickable area.

There is a second question: **how sharp should the letters be?** Doubling a finished bitmap
enlarges the existing pixels. Rasterizing a TrueType glyph at twice the pixel height gives
it a finer outline. Bitmap fonts and icons still depend on the detail in the source artwork.
The [scaling plan](../PORT_PLAN.md#future-enhancement-interface-scaling) therefore separates
layout and input mapping from higher-resolution text. Both are future work.
