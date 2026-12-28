# Brow

**A native, agent-first GUI framework.**

Brow makes application state and named actions the shared contract between
humans and automated agents. A graphical renderer is one projection of the
same state; an LLM does not have to infer intent from pixels.

**v0.1.0 — first experimental implementation.** No Qt, GTK, Electron,
JavaScript or web frontend. C++20 core; SDL3 for native windows, input and
hardware-accelerated rendering where supported; FreeType for cached text glyphs,
Fontconfig for Linux font discovery; JsonCpp for the wire protocol.

## Implemented

- Typed, sealed state and action registry with stable component IDs.
- Monotonic revisions, compact diffs, role-specific snapshots and bounded history.
- Typed parameters, disabled reasons, provenance labels and action allowlists.
- Atomic batches, optimistic revision checks and non-mutating previews.
- Structured JSON-lines protocol through stdin/stdout, and opt-in Unix socket
  integration with the visual demo on Linux.
- Custom native drawing API, rounded geometry, flexible layout, glyph cache,
  frame-independent easing and reduced-motion controls. No constant repaint
  when idle.
- **Brow Studio:** a real native window demonstrating shared state. Edit the
  workspace name, adjust animation intensity, toggle reduced motion or run a
  sample action. The semantic inspector reflects the committed revision.

## Build (CachyOS / Arch Linux)

```sh
sudo pacman -S --needed base-devel cmake ninja pkgconf jsoncpp sdl3 freetype2 fontconfig harfbuzz fribidi libutf8proc at-spi2-core glib2 ttf-dejavu python
git clone https://github.com/1devhq/Brow.git
cd Brow
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
./build/brow-studio
```

Without a display, render a software snapshot:

```sh
./build/brow-studio --screenshot build/studio.bmp
```

Build only the semantic kernel / headless agent:

```sh
cmake -S . -B build-core -G Ninja -DBROW_BUILD_GUI=OFF
cmake --build build-core
./build-core/brow-agent
```

## Build (Windows x64 / MSVC)

Windows native GUI port. Install Visual Studio 2022 Build Tools with
Desktop development with C++, CMake, Git, Python and vcpkg. In PowerShell,
set `VCPKG_ROOT` to your vcpkg installation directory, then:

```powershell
& "$env:VCPKG_ROOT/vcpkg.exe" install jsoncpp sdl3 freetype harfbuzz fribidi utf8proc --triplet x64-windows
git clone https://github.com/1devhq/Brow.git
cd Brow
cmake -S . -B build -A x64 "-DCMAKE_TOOLCHAIN_FILE=$env:VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" -DVCPKG_TARGET_TRIPLET=x64-windows
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
.\build\Release\brow-studio.exe
```

Windows uses SDL3 for windows/input/rendering and FreeType with installed
Windows font files rather than Fontconfig. Standalone `brow-agent.exe` uses
the same JSONL protocol. Live Studio agent sockets are Linux-only; Windows
rejects `--agent-socket` explicitly until a secured local transport is implemented.
The Windows CI job builds and tests the port, including the software renderer.
Run `build/Release/brow-gallery.exe` to explore the widget catalog. You can also
run `scripts/build-windows.ps1` to install required vcpkg dependencies, build and
run CTest (pass `-SkipTests` to skip tests).

```powershell
.\build\Release\brow-gallery.exe --backend direct3d12 --render-stats
.\build\Release\brow-gallery.exe --backend vulkan --render-stats
```

## Build (macOS)

```sh
brew install sdl3 freetype fontconfig jsoncpp harfbuzz fribidi utf8proc ninja
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
./build/brow-gallery --backend metal --render-stats
```

Try `brow-effects` for live compositing and blur. See [Widgets and engine APIs](docs/WIDGETS.md) for GPU compositing, text
shaping, accessibility, animations, nested scrolling and layout options.
Explicit GPU backend selection and custom shader rendering require SDL 3.4+.

## Write an application

Brow now has an experimental reusable C++ application builder, not just Studio.
See [the counter example](examples/counter.cpp) for state, typed actions,
bound labels, buttons and switches. The [widget gallery](examples/gallery.cpp)
showcases the expanded catalog. Mouse and keyboard activation use the same
kernel as JSONL requests.

After building, run `brow-counter` (Windows: `build/Release/brow-counter.exe`).
Pass `--agent` for a standalone headless instance or `--screenshot counter.bmp`
for a software-rendered preview. The headless instance does not control the
running GUI.

For an external CMake project, add Brow as a subdirectory and link your executable
to `Brow::ui` (GUI build enabled). Include `brow/app.hpp`.
See [Widget API](docs/WIDGETS.md) for the nested layout system, typed controls, themes,
conditional groups, input handling and current limitations. Rust bindings are not yet available.

## Agent workflow

Send newline-delimited JSON to `brow-agent`:

```json
{"op":"snapshot"}
{"op":"invoke","expected_rev":0,"call":{"action":"workspace.rename","params":{"name":"Agent workspace"}}}
{"op":"diff","since_rev":0}
```

The response contains the changed semantic nodes and resulting revision.
No screen coordinates, simulated keystrokes or computer vision are needed.

To attach an agent to **the actual visual demo**, use a private directory
in the current user's runtime directory:

```sh
mkdir -p -m 700 "$XDG_RUNTIME_DIR/brow-demo"
./build/brow-studio --agent-socket "$XDG_RUNTIME_DIR/brow-demo/studio.sock"
```

From a separate terminal:

```sh
python examples/agent_client.py "$XDG_RUNTIME_DIR/brow-demo/studio.sock" --rename "Agent workspace" --run
```

The visible state changes when the same action commits. Use **Pause agent**
in Studio to deny further agent requests. The socket is optional, intended
only for locally trusted processes under your account, and has no network
listener. See [protocol and security details](docs/PROTOCOL.md).

## Architecture

```text
              Brow application
                    |
       versioned state + action kernel
           /                     \
     native renderer        semantic projection
     layout / motion        JSONL / local socket
           |                     |
         human                 agent
```

The reusable headers in `include/brow/` expose the core, protocol, layout,
canvas and animation primitives. Studio is an example application, not
a general-purpose widget catalog. The projection and action schema are
currently static after registration; richer component trees, OS accessibility,
text shaping, virtualized tables, approval UI, secret inputs and renderer
backends are future work. Vulkan/OpenGL can be used via SDL's selected
renderer; there is no custom Vulkan renderer yet.

Brow will eventually power [Wrob](https://github.com/1devhq/Wrob). The
browser integration has not started. Native GUI rendering is custom,
but the windowing, font rasterization, and JSON dependencies are not
being reinvented.

## Development roadmap

1. Harden the semantic kernel, layout and animation system; expand reusable widgets.
2. Add accessibility, text shaping, input composition, themes, and safe agent sessions.
3. Build real applications with Brow and refine the public API.
4. **Brow Editor (later):** a visual GUI designer built entirely with Brow. Planned features include a component palette, drag-and-drop layout, property and action inspectors, live preview, semantic contract validation and source generation. It is not part of this release.
5. Integrate Brow into Wrob when the framework is ready.

## License

[1License 1.0](LICENSE). Commercial independent applications are permitted;
redistributed covered modifications retain the same license and source
access. Direct monetary sale of the covered project and its forks is
prohibited. Third-party dependencies retain their own licenses. This is
a custom source-available license, not OSI-approved.


## Developer SDK and Studio

Brow now provides a versioned C ABI, Rust and Python SDKs, a project CLI,
and native Editor/Studio development tools. All use the same widget engine,
typed actions, and semantic state kernel.

```powershell
.\build\Release\brow.exe new MyApp
.\build\Release\brow.exe validate MyApp\brow.json
.\build\Release\brow.exe run MyApp\brow.json --backend direct3d12
.\build\Release\brow-studio.exe MyApp\brow.json
```

On single-config Linux/macOS builds use `./build/brow` and
`./build/brow-studio`. `brow-studio-demo` is the original semantic demo
(`brow-studio --agent-socket ...` also delegates to it).

See [Developer SDK](docs/SDK.md) for the project format, language bindings,
CLI commands, editor behavior, installation, testing and limitations.
