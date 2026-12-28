# Brow developer SDK v1

Brow exposes the same native widget engine to C, Rust, Python, and declarative
projects. The C ABI is versioned separately from the C++ source API.

## Build

Follow the repository's platform build instructions. `BROW_BUILD_ABI=ON` is
enabled by default; the shared library is `brow_abi.dll` (Windows),
`libbrow_abi.so` (Linux), or `libbrow_abi.dylib` (macOS).
`BROW_BUILD_GUI=OFF` builds the headless SDK and CLI without SDL; windows,
rendering and the native editor require the GUI build. Set the native library
directory on your platform's dynamic-loader path if required. Windows vcpkg
DLLs must remain alongside the Brow executables/library or on the DLL search path.

Build and install (single-config generator):

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
cmake --install build --prefix ./sdk
```

Windows/MSVC: use the vcpkg toolchain and x64 triplet described in the README;
add `--config Release` to build and install, `-C Release` to CTest.
Executables and DLLs are in `build/Release`. Installation copies Brow's
executables, C header and library; dependency libraries remain the
responsibility of the integrator and are not bundled by the install target.

## Project format

A UTF-8 JSON file (max 1 MiB), schema `version: 1`. Duplicate keys, unknown
fields, invalid types and dangling bindings are rejected. See
[`counter.brow.json`](../examples/projects/counter.brow.json) and
[`host.brow.json`](../examples/projects/host.brow.json).

```json
{
  "version": 1,
  "title": "Hello",
  "state": {"name": "Brow"},
  "actions": [
    {
      "id": "rename",
      "parameters": {"value": {"type": "string", "max_length": 64}},
      "steps": [{"op": "parameter", "state": "name", "parameter": "value"}]
    }
  ],
  "widgets": [
    {"kind": "text", "id": "name", "label": "Name", "state": "name", "action": "rename"},
    {"kind": "label", "id": "preview", "label": "Hello", "state": "name"}
  ],
  "agent_actions": ["rename"]
}
```

- `state`: named JSON values. Key sets and types are immutable after sealing.
- `actions`: array of unique action definitions with ID, optional label,
  optional `parameters`, and `steps` (max 64) or `host: true`. Steps
  support `set` (literal value), `parameter` (copy a typed input),
  `increment` (32-bit signed integer, optional `delta`, default 1),
  and `toggle` (boolean). They run atomically with widget-state validation.
  `disabled_when: {"state":"key","equals":true,"reason":"Disabled"}` is optional.
- Parameters: `boolean`, `integer` (`min`, `max`, `step`), and
  `string` (`max_length`, optional `enum`, `multiline`).
  Boolean widgets bind parameter `enabled`; other inputs bind `value`.
- `widgets`: all declarative widget kinds from the C++ API, except custom
  C++ painters. Widgets accept `id`, `label`, `state`, `action`,
  `parent` (previously declared container) or nested `children`,
  `options`, `min`, `max`, `step`, `height`, `columns`,
  `tooltip`, `visible_key`, `visible_value`, `asset`, `variant`,
  and `layout`. Layout accepts `min_width`, `max_width`, `weight`,
  `min_height`, `gap`, `padding`, `responsive_cell`, `viewport_height`,
  `align`, `cross_align`, `justify`. Alignment values: stretch, start, center, end.
  Widget kinds: label, button, toggle, checkbox, slider, number, text, multiline,
  select, radio, tabs, progress, list, table, tree, chart, separator, row, column,
  grid, panel, card, scroll, toolbar, sidebar, menu, dialog, icon, image, keybind.
  Image assets are local BMP paths. CLI resolves relative image paths against
  the project directory; language bindings resolve them against working directory.
- `theme`: custom theme object (see WIDGETS.md); `theme_state` optionally
  binds a string state to Light/Dark/System.
- `agent_actions`: explicit allowlist for revisioned protocol requests;
  defaults to none. Local widget interaction does not require this allowlist.

Host actions are optional. Native callbacks produce a patch of existing state
keys. They must have no external side effects: actions may be previewed, rolled
back or rejected. No executable code is loaded from a project file. CLI/editor
can inspect host-bound projects but cannot execute them without a language host.

## C ABI

Include `<brow/brow.h>` from C or C++. Link `brow_abi`.

```c
#include <brow/brow.h>
#include <stdio.h>
int main(void) {
    const char *project =
        "{\"version\":1,\"title\":\"C app\",\"state\":{},"
        "\"actions\":[],\"widgets\":[{\"kind\":\"label\","
        "\"id\":\"hi\",\"label\":\"Hello from C\"}]}";
    brow_app *app = NULL;
    if (brow_app_create(project, NULL, NULL, &app)) {
        fprintf(stderr, "%s\n", brow_last_error());
        return 1;
    }
    char *snapshot = NULL;
    if (!brow_app_snapshot(app, &snapshot)) {
        puts(snapshot);
        brow_string_free(snapshot);
    }
    int rc = brow_app_run(app, 0, NULL);
    brow_app_destroy(app);
    return rc;
}
```

- `brow_abi_version()` returns 0x00010000; `brow_features()` indicates GUI support.
- App handles are opaque, creator-thread-bound and non-reentrant. Native GUI
  must run on the platform main thread. The caller owns callback context until
  destroy. Callback strings/result are borrowed for one invocation only.
- Native strings returned via output parameters are Brow-owned allocations:
  free with `brow_string_free`, never with the caller's allocator.
- ABI errors return nonzero and provide a borrowed thread-local
  `brow_last_error()`. Semantic failures are returned as normal JSON
  (`ok:false`). A run return value is the process-style frontend exit code,
  or -1 for an ABI error.
- `brow_app_snapshot`, `brow_app_state`, `brow_app_request` expose the
  semantic snapshot, state and JSONL request grammar. `brow_app_activate`
  handles local buttons/toggles; `brow_app_input` accepts a typed JSON value
  and expected revision.
- Host callbacks receive action ID, candidate-state JSON and parameter JSON.
  Use `brow_action_set_patch` or `brow_action_reject`. Never unwind or
  call into the same app from a callback.

## Python

The package is local and not published to PyPI. It uses ctypes, not a subprocess.

```powershell
$env:BROW_LIBRARY = "$PWD/build/Release/brow_abi.dll"
python -m pip install -e ./bindings/python
python bindings/python/example.py
```

On Linux/macOS use the absolute path to the built shared library. Python 3.9+
supported. API usage:

```python
from brow import App
from pathlib import Path

source = Path("examples/projects/host.brow.json").read_text(encoding="utf-8")
with App(source, callbacks={"double": lambda state, params: {"count": state["count"] * 2 + 1}}) as app:
    print(app.activate("double"))
    print(app.state())
    app.run("--backend", "auto")
```

`app.request`, `app.invoke`, `app.input`, `app.snapshot`, `app.state`,
and `app.run` return real native results; exceptions indicate transport/ABI
failure. Keep the context manager on its creator/main thread.

## Rust

No external crate dependencies. Add a local Cargo dependency:
`brow-sdk = { path = "/path/to/Brow/bindings/rust" }`.
Import it as `brow`. The wrapper uses RAII and is !Send/!Sync.

```powershell
$env:BROW_LIB_DIR = "$PWD/build/Release"
$env:PATH = "$env:BROW_LIB_DIR;$env:PATH"
cargo run --manifest-path bindings/rust/Cargo.toml --example counter -- --backend direct3d12
```

Linux: set `BROW_LIB_DIR="$PWD/build"` and add it to `LD_LIBRARY_PATH`;
on macOS use `DYLD_LIBRARY_PATH`. The crate links the native ABI; it does
not compile the engine or distribute native binaries. Use a compatible
architecture/toolchain (MSVC for the Windows x64 build).

```rust
let mut app = brow::App::from_json(include_str!("brow.json"))?;
println!("{}", app.activate("inc")?);
println!("{}", app.state()?);
app.run(&[])?;
# Ok::<(), brow::Error>(())
```

`App::with_handler` accepts a closure `(action, state_json, params_json)`
returning `Result<String, String>` (a JSON patch or error); panics are caught
and rejected at the ABI boundary. State/protocol outputs are JSON strings,
allowing applications to choose their own JSON library.

## CLI

```text
brow new MyApp
brow validate MyApp/brow.json
brow inspect MyApp/brow.json
brow invoke MyApp/brow.json increment --preview
brow run MyApp/brow.json --backend vulkan
brow render MyApp/brow.json preview.bmp
brow editor MyApp/brow.json
brow studio MyApp/brow.json
```

`new` refuses existing directories. `invoke` operates on a fresh in-memory
instance; it never rewrites the source file. Semantic failures exit with
status 2; invalid files or other CLI errors exit 1. `render` uses the software
screenshot backend. Native renderer flags are passed through to the engine.

## Brow Editor and Brow Studio

`brow-editor PROJECT.json` opens the standalone editor. Native Brow widgets
provide a multiline JSON editor (Ctrl+Enter or click another control to commit),
formatter, validation, a widget palette, hierarchy, semantic action inspector,
property editing (label and parent), sibling ordering, subtree removal,
and save. Palette-generated controls receive appropriate state and typed actions.
Select a widget by typing its ID and loading properties; project JSON is still
the source of truth for arbitrary settings. Structural edits normalize nested
children into a flat parent-linked list. Removing a subtree preserves state and
actions since they may be shared.

Save is explicit, uses a temporary file and replacement, and refuses if
the source changed externally. Closing with an unsaved committed draft restores
the editor; choose Save or Discard & close.

### Live visual designer

The left pane uses Brow's normal widgets, and the right pane renders the actual
project with Brow's normal widget engine in a composited render target. Source
edits rebuild the preview immediately; invalid drafts retain the last valid
render and disable preview interaction. Restart preview resets runtime state.
The highlighted JSON editor uses monospace tokens for keys, strings, numbers,
literals and punctuation (lexical highlighting, not a full language server).

- **Design mode:** select a palette type and drag Add / drag widget into the
  preview. Drag an existing widget to move it. Drop on the middle of a container
  to nest inside, or near the top/bottom of a widget to insert before/after.
  Invalid placements and cycles are rejected without rewriting the document.
  Click a preview widget to load its properties. Drop into blank preview space
  to move/add at the root. Layout remains responsive, not absolute positioning.
- **Interact mode:** disable Design mode to use native buttons, sliders, text,
  scrolling and other controls. Preview state is isolated from project source.
- **Semantic debugger:** enable Pause actions to stop before each mutation, or
  enter a specific action ID as a breakpoint. Step commits one pending action;
  the debugger shows the revision, result, changed state values and current
  state. It keeps the latest 128 results in memory. An invalid/stale action
  is rejected through the normal kernel. Restart preview clears the trace.
  Source changes reset the runtime and debugger.

`brow-studio` opens the workspace start page; `brow-studio PROJECT.json`
opens the integrated designer directly. `brow-editor PROJECT.json` opens it
standalone. The original semantic demonstration remains `brow-studio-demo`;
the older `--agent-socket` option still routes to that demo.

## Distribution packages

After building, generate a native SDK archive:

```sh
cpack --config build/CPackConfig.cmake -B dist
```

For Visual Studio add `-C Release`. Windows produces ZIP; Linux and macOS
produce tar.gz. Native archives contain the CLI, Studio, editor, C ABI,
header, sample projects and documentation. Windows also includes vcpkg's
app-local DLLs; a matching MSVC runtime is required. Linux/macOS archives
require the runtime dependencies described in the README (not standalone
AppImage/DMG packages).

CI builds and uploads a platform-native archive, pure-Python SDK wheel and
Rust .crate archive under each platform's distribution artifact. Wheels and
Rust crates require the matching native SDK library. To build language packages:

```sh
python -m pip wheel --no-deps bindings/python -w dist
cargo package --manifest-path bindings/rust/Cargo.toml --allow-dirty --no-verify
```

These are downloadable CI artifacts, not public PyPI/crates.io or OS package
registry releases. No installer signing or cross-architecture portability is
claimed.

### Current limits

The editor is limited to 16 KiB JSON source. The visual designer supports
structural drag/drop, not freeform positioning or handles for sizing. It is a
semantic action debugger, not a C/C++/Rust/Python source-level debugger.
The preview pane does not yet expose its own OS accessibility tree; the
editor controls remain accessible. No multi-file tabs, code completion,
custom painter/shader authoring or host callback execution within Studio.
## Tests

CTest exercises C ABI ownership, callbacks, transaction rollback, CLI
scaffolding/validation, Python bindings, editor model and native screenshots.
Rust tests run in CI against the exact built C ABI. Existing engine tests remain.
