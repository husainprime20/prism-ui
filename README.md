# PRISMGUI

![PRISMGUI widget gallery](showcase.png)

*A universal, cross-language GUI framework — C++20 core, stable C ABI,
immediate + retained modes, GPU backends (OpenGL, Vulkan, Direct3D 11),
software rasterizer, 10 designer themes with liquid-glass / glassmorphism
surfaces, animated modern widgets, menus, trees and tables.*

A universal, cross-language GUI framework with a C++20 engine core, a
stable C ABI, immediate *and* retained programming models, portable
rendering, and language bindings. Not a mockup: everything documented
here runs — the examples render real frames and the test suite verifies
pixels.

```
if (PRISM::Begin("Application")) {        // immediate mode
    PRISM::Text("Hello World");
    if (PRISM::Button("Click Me")) { /* Action */ }
}
PRISM::End();

auto window = PRISM::Window("Application");   // retained mode
auto layout = PRISM::VerticalLayout();
layout->Add(PRISM::Label("Hello World"));
layout->Add(PRISM::Button("Click Me"));
window->SetLayout(layout);
window->Show();
```

Both snippets are the master specification's examples — they compile
verbatim against `include/prismgui/prismgui.hpp`.

## Highlights

- **Engine-first architecture** — all UI behavior in one C++ core;
  backends and bindings are adapters ([docs/architecture.md](docs/architecture.md)).
- **Stable, versioned C ABI** (`prismgui.h`) — opaque handles,
  `struct_size` negotiation, `prism_status` errors; the interoperability
  foundation for every language ([docs/design.md](docs/design.md)).
- **Two programming models, one widget set** — immediate mode is
  implemented over the retained engine, so visuals and interaction are
  identical and the two mix freely.
- **Portable rendering** — a backend-agnostic display list with a
  production software rasterizer (4x supersampled anti-aliasing) today;
  GPU backends plug into the same contract later.
- **Language bindings** — Python (ctypes, zero dependencies) ships now;
  the binding recipe covers Rust/C#/Go/etc.
  ([docs/bindings.md](docs/bindings.md)).
- **Real platform layer** — headless (CI), Win32, and X11 windows with
  event translation and software presentation.

## Repository layout

```
include/prismgui/   Public headers: prismgui.h (C ABI), prismgui.hpp (C++)
engine/             Core: events, rendering, styling, widgets, platform, C ABI impl
backends/software/  Software rasterizer (AA)
bindings/python/    Python binding + tests
examples/           immediate_demo, retained_demo, c_demo, python_demo
tests/              Unit + integration tests (C++ and C)
third_party/        stb, fonts, X11 headers (with licenses)
docs/               Design, architecture, bindings, building, status, roadmap
tools/              build_all.sh
studio/, packaging/ Reserved (see roadmap)
```

## Quick start

```sh
tools/build_all.sh          # configure + build + all tests + demo gallery
```

```sh
cd build
./bin/immediate_demo --scale 2   # renders demo_out/immediate_frame_*.png
./bin/retained_demo              # renders demo_out/retained_frame.png
python3 ../examples/python_demo/demo.py
```

See [docs/building.md](docs/building.md) for options and toolchain notes.

## Module relationships

`core → rendering → styling → events → widgets → api`, with `platform`
and `backends` consumed sideways; the shared `libprismgui.so` wraps the
static engine and exports only `prism_*` symbols. Full map, build graph
and API inventory: [docs/architecture.md](docs/architecture.md).

## Public APIs

| Surface | Header / file | Notes |
|---|---|---|
| C ABI (normative) | `include/prismgui/prismgui.h` | versioned, `struct_size`-negotiated |
| C++ | `include/prismgui/prismgui.hpp` | header-only RAII over the ABI; `prism::` + `PRISM::` |
| Python | `bindings/python/prismgui.py` | ctypes; context, both widget models, platform, PNG |

## Language binding design

Bindings are pure ABI consumers: FFI struct declarations, handle
wrappers with the header's ownership rules, the language's error idiom
for `prism_status`, and callback marshaling. The Python binding is the
reference implementation (~400 lines, no dependencies); the recipe to
add Rust/C#/Go lives in [docs/bindings.md](docs/bindings.md), including
how two languages can drive one UI through the shared ABI.

## Status

What works and what remains — the honest inventory, including the
planned studio and packaging work — is in [docs/status.md](docs/status.md).
The forward plan is [docs/roadmap.md](docs/roadmap.md); design rationale
is [docs/design.md](docs/design.md).

## License

MIT (see `LICENSE`). Vendored third-party code keeps its own licenses
(`third_party/**/LICENSE*`).
