# Brow widget API (experimental)

Include `brow/app.hpp`. Link `Brow::ui` in a CMake application
(`add_subdirectory(Brow)`); headless users can link `Brow::core`.
See `examples/gallery.cpp` and `examples/counter.cpp`.

```cpp
brow::App app("Settings");
brow::Parameter level{"integer", 0, 100};
level.step = 5;
app.state("volume", 50)
   .setter("volume.set", "Set volume", "volume", level)
   .begin(brow::WidgetKind::Card, "settings", "Audio")
       .slider("volume", "Volume", "volume", "volume.set", 0, 100, 5)
       .progress("meter", "Level", "volume")
   .end();
return brow::run(app, argc, argv);
```

## Widgets

| API | Behaviour |
| --- | --- |
| label | Static text or state value |
| button | Action with no parameters |
| toggle, checkbox | Boolean binding; action parameter `enabled` |
| slider, number | Integer binding; parameter `value`, matching range and step |
| text | UTF-8 single line editing; action parameter `value` |
| text(..., true) | Multiline draft; Enter inserts newline, Ctrl+Enter commits |
| choice(Select) | Popup with wheel scrolling; string enum `value` |
| choice(Radio/Tabs) | Segmented string choice; conditional groups can implement tab pages |
| progress | Read-only bounded integer display |
| data(List/Table/Tree/Chart) | Read-only arrays; table rows are arrays, tree rows may be objects with label/depth, chart values are numbers |
| icon, image | Glyph with accessible label; aspect-fitted developer-provided BMP |
| keybind | Capture a local key chord into typed string state; no system hotkey registration |
| widget(Separator) | Visual divider |
| begin/end | Row, Column, Grid, Panel, Card, Scroll, Toolbar, Sidebar, Menu containers |
| begin_if/end | Conditional group; state key/value equality controls layout and semantic visibility; use with a switch for collapsible sections |
| begin_if(Dialog, ...)/end | Conditional root modal; only its subtree is laid out and focusable while open |

A `Widget` can specify a parent, minimum height, grid column count, tooltip,
and condition with `visible_key` / `visible_value`. Container order is declaration
order; IDs are unique. Rows and grids have equal-width cells; columns stack
natural heights. The resizable application has a shared scrolling viewport
with clipping; large data widgets render only visible rows (up to 100,000 rows).
Scroll, Sidebar and Menu are styled containers, not independent scrollers,
native menu bars or tree-navigation controls.

## Interaction

- Tab / Shift+Tab traverses visible enabled controls and scrolls them into view.
- Enter / Space activates buttons, switches and checkboxes.
- Arrow keys increment numeric controls and cycle choices. Mouse drag adjusts
  sliders; number boxes use left/right halves to decrease/increase.
- Selection popups accept mouse selection; scroll the popup for long lists.
- Text drafts support UTF-8 codepoint cursor movement, Backspace/Delete,
  Ctrl+A, Ctrl+C/V, Enter to commit, Escape or focus change to discard.
  Commits use the revision from edit start; stale edits cannot overwrite state.
- Mouse wheel and Page Up/Down scroll content.
- Open a modal with a local action setting its visibility binding; give it a close button. The modal replaces the content viewport (no composited backdrop); if several are visible the lexicographically last dialog ID wins.
- Keybind: activate then press a key with optional modifiers; Esc cancels. The action stores a string, not a global shortcut.
- Theme supplies background, foreground, border, accent, font size, spacing,
  radius, hover easing and reduced-motion policy. `Theme::light()` is included.

## Semantic contract

Each registered widget creates a stable semantic node: id, role, label, parent,
focusable, visible, modal flag where applicable, optional description, bound value and actions. Data remains
marked untrusted by default. Conditional visibility propagates through ancestors.
Human and agent calls use the same revision and typed kernel. `setter()` creates
a pure local-state action; custom `action()` handlers must remain deterministic
and side-effect free. Registration and layout are static after seal. Configure
`agent_actions(Session{...})` to limit agent mutations; if omitted the previous
default grants registered local actions. Hiding a widget is not authorization.
The kernel continues blocking external and irreversible actions.

String parameters must explicitly opt into newlines with `multiline=true`.
Integer action schemas now support `step` (default 1); maximum is always reachable.
Choice schemas must supply matching enum choices. The renderer does not execute
network, shell, or system operations. Do not bind secrets to semantic state.

## Run and test

`brow-gallery` launches native widgets, `--screenshot gallery.bmp` renders
a software preview, `--agent` provides an independent JSONL session, not
control of the live window. CTest includes kernel, app, widget contract,
SDL input event, and screenshot tests.

## Limits

This is a reusable foundational toolkit, not yet a complete toolkit like Qt.
No platform accessibility bridge (semantic tree is the foundation only),
password/secret inputs, IME composition or text shaping, grapheme-aware caret,
general image codecs (BMP only), native menu integration, drag/drop, context menus,
tooltips beyond the status hint, independent nested scroll areas, splitters,
editable/sortable tables, expandable trees, notification queue, custom layout
constraints, or Rust bindings. Tabs and radio groups have choice semantics
rather than independent platform accessibility children. Charts are simple bars.
Lists, trees, and tables are read-only; list painting is viewport-bounded but
the semantic snapshot still includes the entire underlying bound array.

## Rendering foundations

Control layout independently of semantic state and actions:

```cpp
brow::LayoutStyle grid;
grid.responsive_cell = 320; // maximum columns declared by begin(), minimum preferred cell
grid.gap = 12;
app.layout("gallery", grid);
brow::LayoutStyle sidebar;
sidebar.min_width = 180;
sidebar.max_width = 280;
sidebar.weight = 1;
app.layout("sidebar", sidebar);
```

Rows distribute available space by weight after allocating minimum widths;
capped children release space to other children. At narrow widths minimums
shrink proportionally to avoid horizontal overflow. Grid columns reflow to
fit the preferred cell width; descendants are measured at allocated width.
Padding and gap inherit theme defaults at -1. Max width 0 means unbounded;
alignment positions constrained children horizontally, and justify positions
unused horizontal row space. This is not a CSS flexbox implementation.

Themes accept strict JSON partial overrides of the default dark theme, with
colors as RGB integers or #RRGGBB strings. For example:

```sh
brow-gallery --theme examples/themes/aurora.json
brow-gallery --theme examples/themes/aurora.json --screenshot aurora.bmp
```

Applications can also call `app.theme(Theme::from_json(json))`, or use a
Theme object directly. Controls, row heights, spacing, focus ring width and
motion are theme metrics. Set `reduced_motion` to true to disable transitions.
The public animation header provides frame-rate-independent Tween easing
and a critically damped Spring; switches, progress bars, keyboard-driven
sliders and viewport scrolling use these primitives. Pointer dragging remains
direct. The application window waits for events while idle and uses the
display refresh rate to schedule active animation updates. VSync presents pace
active frames without a full extra timer delay; timer fallback is used when
VSync is unavailable.

Canvas uses SDL3 renderer acceleration when available; software rendering
remains supported for screenshots and tests. Visible text uses a bounded
four-page 1024×1024 RGBA glyph atlas (16 MiB of texture storage maximum),
with cached metrics separate from raster uploads and batched glyph geometry.
Glyphs are rasterized at the physical output density (1–4×) while widget
layout remains in logical coordinates. Rounded rectangle arc coordinates are cached. Canvas::stats() exposes glyph
uploads, batches, atlas pages and untextured geometry calls; reset_stats()
clears accumulated counters. This is not a custom GPU backend, and actual
frame pacing depends on renderer and display. Full text shaping, independent
nested scrolling, effects/shaders, and native accessibility bridges remain
future work.

## Engine extensions

Select GPU APIs with `--backend vulkan`, `--backend direct3d12`, or
`--backend metal`. They use the real SDL GPU device and never silently
fall back when explicitly requested. `--backend auto` prefers the SDL GPU
renderer then falls back to the platform renderer; `--backend legacy` and
`--backend software` are available for troubleshooting. SDL 3.4+ is required
for explicit GPU devices and shader rendering. `--list-backends` enumerates
compiled drivers, not guaranteed hardware support. `--render-stats` prints
actual renderer/device and counters. `--frames N` is a bounded smoke run.

Brow now uses FreeType, HarfBuzz, FriBidi and utf8proc for text. Fonts are
shaped in script/directional runs, including kerning, ligatures, combining
marks and right-to-left runs. The renderer tries additional system faces
for missing glyphs. Color emoji and full Unicode visual caret navigation
are not implemented yet. Editing deletes extended grapheme clusters
and shows platform IME composition. Build dependencies now include
`harfbuzz`, `fribidi`, `utf8proc` (Arch package libutf8proc).

For an independent scroll viewport use `begin(WidgetKind::Scroll, ...)`
and set `LayoutStyle::viewport_height` (default 240 logical pixels).
Wheel movement scrolls the innermost visible region, bubbles at its ends,
and keyboard focus is revealed through enclosing scroll regions.

The public `brow/effects.hpp` provides target `Layer` textures and a
`Compositor` for scoped drawing, opacity, separable nine-tap blur, and
developer-supplied compiled GPU fragment programs. Blur is intended for
opaque layers, uses two passes, and clamps edge samples. Custom programs
must match SDL's fragment resource binding convention; sampler 0 is the
source layer and optional fragment uniform block 0 is copied from caller
data. Explicit unsupported shader requests fail with an error. The sample
`examples/shaders/recolor.frag` compiles to SPIR-V with glslangValidator.

### Native accessibility

Brow exposes a stable semantic accessibility tree with visible/clipped bounds,
roles, labels, values, focus, enabled and checked state, and typed actions.
The native bridges are Windows MSAA (COM / WM_GETOBJECT), Linux AT-SPI
(D-Bus accessibility registry), and macOS AppKit accessibility elements.
Host actions route through the same validated widget API, not arbitrary code.
The native tree is available in App windows; Studio's separate hand-drawn
interface has not been migrated. The Windows bridge uses simple children,
not a full UI Automation provider. AT-SPI screen-coordinate accuracy depends
on the window system (Wayland restricts global window positions); rich
text-selection and table/collection accessibility interfaces are not complete.
Linux only pumps the D-Bus event context periodically when an accessibility
bus is available. Accessibility does not require a network service.

### Usability and layout refinements

* `app.bind_theme("choice")` resolves Light/Dark/System from string state.
  Explicit CLI theme files override the binding. `--high-contrast` selects a
  high contrast theme and `--reduce-motion` forces reduced animation.
* `app.variant("button.id", Variant::Primary)` supports default, primary,
  quiet and danger buttons. Focus rings and centered button captions are
  retained in every state.
* Rows can wrap with `responsive_cell` and child `cross_align` aligns
  items vertically in rows/grids. Value-only changes reuse cached layout.
* Scroll thumbs can be dragged; focused controls are revealed, and modal
  close restores the previous focus/outer scroll position.
* Input controls support grapheme-based selection, Shift+arrows, mouse
  selection, undo/redo, clipboard operations, IME composition, and multiline
  navigation. Enter commits (Ctrl/Command+Enter for multiline); Escape
  discards a draft. Caret hit-testing still uses logical prefix measurements
  rather than full mixed-direction visual caret maps.
* Select menus open near the anchor, fit the available height and accept
  arrow/Home/End/Enter navigation.

The compositor caches up to eight compiled fragment programs per instance;
repeated shader draws reuse the program. For native custom shaders, shader
sources are provided in GLSL (SPIR-V), HLSL (DXIL), and Metal Shading
Language. Compile with the platform's shader compiler, or submit MSL source
to an MSL-capable device. `brow-gpu-tests shader-file [backend] [spirv|dxil|msl|metallib]`
verifies a native device and shader output, provided the corresponding
driver and shader format are available. CI exercises Vulkan on Mesa's
software Vulkan implementation, which validates the graphics API rather
than physical-GPU throughput.

### Custom painting and diagnostics

Use `app.custom(id, caption, height, painter, optional_state_key)` to add a
semantic graphic with a developer-defined Canvas painter to any nested layout.
The painter receives a clipped logical rectangle, immutable state, and
the current theme. The gallery's signal preview uses the volume state as
an example. Custom painters are passive; use standard typed action controls
for interaction. Prefer scoped Compositor operations over changing native
renderer state yourself.

Run `brow-effects --backend vulkan` (or direct3d12/metal) to explore GPU layer
compositing and adjust the blur radius with the mouse or arrow keys. Its
software screenshot path is exercised by CTest.

`brow-gallery --backend direct3d12 --frames 1000 --render-stats --no-vsync`
prints draw+present wall-time mean, p50 and p95 alongside renderer and
atlas counters. Remove `--no-vsync` to test synchronized presentation.
These timings include CPU draw submission and present waits (and startup),
not isolated GPU timestamp queries or a guaranteed monitor FPS.
