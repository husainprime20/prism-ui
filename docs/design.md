# PRISMGUI Design

This document explains *why* the framework is shaped the way it is. The
companion documents cover the concrete structure ([architecture.md](architecture.md)),
the cross-language story ([bindings.md](bindings.md)), how to build
([building.md](building.md)), what currently works ([status.md](status.md)),
and what is planned ([roadmap.md](roadmap.md)).

## Goals

PRISMGUI is a universal cross-language GUI framework: one engine, many
languages, many backends, two programming models. Concretely:

1. **Engine-first.** All behavior lives in the C++ engine. Backends and
   bindings are adapters; none of them contains UI logic.
2. **Universal interoperability.** A stable C ABI is the lingua franca.
   Any language that can call C functions can use every PRISMGUI feature
   and can also drive a *different* language's UI through the same ABI.
3. **Two programming models, one core.** Immediate mode (single function
   calls per frame, Dear ImGui style) and retained mode (widget object
   trees, Qt/PySide style) share the same widgets, layout engine, painter,
   renderer, input routing and theming.
4. **Rendering portability.** A rendering frontend emits a small,
   backend-agnostic display list (painter commands + batched vertex
   buffers). A software rasterizer is the first backend; GPU backends plug
   in against the same frontend later.
5. **Production quality.** Versioned ABI with struct-size negotiation,
   explicit error codes across the boundary, defined ownership rules,
   testability at every layer, and honest documentation.

Non-goals for Milestone 1 are listed in [status.md](status.md): GPU
backends, full accessibility, text input/IME, and the studio are future
work, not partial stubs.

## Key decisions

### The C ABI is the contract

Everything exported to non-C++ consumers goes through
`include/prismgui/prismgui.h`. The header is the normative contract:
opaque handles, fixed-width integer types, `extern "C"` linkage, no C++
types anywhere. `PRISMGUI_ABI_VERSION` (1) plus `prism_runtime_version()`
lets consumers check compatibility; every configuration struct starts
with `struct_size` so future fields can be added without breaking old
callers (the engine zero-fills anything beyond the caller's `struct_size`).

The C++ API (`prismgui.hpp`) is a thin, header-only convenience layer over
the same ABI — it adds RAII, exceptions (`prism::Error`), `std::function`
callbacks and smart-pointer ownership, but no behavior. This keeps the
C++ surface honest: whatever works through the header works through the
ABI, and vice versa.

### Immediate mode is implemented *on top of* the retained engine

The tempting shortcut is two parallel widget implementations. Instead the
immediate API builds a transient retained tree every frame: `im::Button`
lays out and paints a transient button widget, reports whether it was
activated, and the tree is discarded at frame end. Consequences:

- Exactly one widget implementation to maintain and test.
- Identical visuals and interaction behavior in both models.
- Mixed applications work naturally (an immediate overlay on a retained
  tree is trivial because they share state, painter and renderer).

The cost is one tree construction per frame, bounded by widget count —
cheap compared to rasterization, and the engine is designed so the tree
build is linear in widget count with no heap traffic beyond the nodes.

### Layout model

Milestone 1 implements a box-layout engine (`VerticalLayout`,
`HorizontalLayout`) with padding/spacing and preferred-size measurement.
Constraints (`min`/`max`/`stretch`) and more layout types (grid, split,
scroll) are designed-for but not implemented — see roadmap. Layout runs
in logical pixels; DPI scaling is applied at rasterization time (below),
which keeps all geometry, hit testing and event coordinates in one unit.

### DPI scaling

All UI metrics are in logical pixels. `prism_config.dpi_scale` (and
`prism_frame_params.dpi_scale`) tell the engine the device scale; the
font rasterizer rasterizes at `font_size × scale` and the rasterizer
stamps geometry at that scale. Output resolution is
`logical_size × scale`, so a 2× display gets a crisp 2× rendering with
the same layout. Hit testing stays in logical coordinates — event
translation happens at the platform layer boundary.

### Rendering pipeline

`Painter` turns paint calls into a `DrawList`: text runs (glyph quads from
the texture atlas) and shape commands (rects with per-corner rounding,
strokes, triangles — strokes and rounded corners are tessellated into
triangles). Each command carries a scissor rect and a sequence number;
batching merges adjacent same-texture quads into shared vertex/index
buffers with 16-bit indices.

The software rasterizer consumes draw data with a 4-sample rotated-grid
supersampling algorithm (MSAA-like). Sampling the *shape* rather than
just the geometry is what produces seamless rounded corners and
anti-aliased triangle edges. The accumulation format is 32-bit
fixed-point per channel with per-pixel sample counts, composited and
normalized at resolve time.

The contract between frontend and backend is `prism_draw_data`
(vertices, indices, commands with texture ids + clip rects). A GPU
backend consumes exactly the same structure.

### Input, focus, and id systems

Widget identity is a 32-bit FNV-1a hash of the id stack (window/panel
scopes plus label), stable across frames and across API models. The
engine tracks `hovered_id`, `active_id` (mouse capture — a pressed widget
keeps capture until release), and `focus_id` (keyboard). Buttons fire on
*release* while captured — the standard, forgiving interaction. Keyboard
events are routed to the focused widget; tab traversal exists in the C
ABI and tests, and is wired to the full tab-order cycle in the retained
engine (roadmap: complete traversal order + text input).

### Error handling and memory

Every fallible C function returns `prism_status`; `prism_status_string`
provides stable human-readable messages. Ownership rules are documented
in the header and enforced by construction: widget/layout handles are
owned by the window once attached (the C++ layer tracks this explicitly),
contexts own their theme/font state, and platform windows own their
surface buffers. The engine has no hidden global state except the C++
`Context::MakeCurrent` pointer used by the immediate convenience
functions (documented; thread-local).

### Threading rules

A `prism_context` is single-threaded: all calls for a context must come
from one thread at a time (external synchronization if shared). Separate
contexts are independent and may run on different threads. Platform
window calls must happen on the thread that created the window (Win32/X11
requirement). The C++ `Context::MakeCurrent` pointer is thread-local.

### Testing strategy

- **Unit tests** (no platform): draw list, font metrics, rasterizer
  (pixel-exact), theme, input state machine, painter, immediate widgets,
  retained widgets/layouts, C ABI, C++ API.
- **Integration tests**: full pipelines from widgets to PNG
  (PRISM-INT-*; each writes actual output files that are rendered in CI).
- **Binding tests**: Python runs the same smoke paths against the shared
  library through the C ABI only.

A test-only PNG decoder (stb_image) validates rendered frames; the
engine's PNG writer is itself exercised by these round trips.

## Visual design

The default theme is modeled on modern studio tools (VS Code / Blender):
dark neutral chrome, blue accent, restrained rounded corners, subtle
transitions. Typography is Public Sans (display/UI) and JetBrains Mono
(monospace), both bundled under OFL licenses. Every theme constant lives
in one table (`theme.cpp`) with light and dark variants.

## v4: theming, post effects and GPU backends (milestone 4)

### Theme system v3
Every widget reads from a `Theme` (colors + metrics); nothing is hardcoded.
Built-in themes: **dark**, **light**, **void**, **dracula**, **nord**
(`theme_by_name`).  Runtime theming mutates the active copy by property
name: `prism_theme_set_color(ctx, "accent", c)` /
`prism_theme_set_float(ctx, "card_rounding", 12)` (C++ `theme_set_color/
theme_set_float`, Python `theme_color/theme_float`).  v3 slots: card
surfaces, pill-toggle colors, danger/success/warning states, shadow tint,
glow tint, card/grab rounding, toggle size, glow size, frame gradient.

### Modern controls (v4 widget set)
`toggle` (pill switch, animated knob), `segmented`, `drag_float`,
`slider_int`, `slider_vertical`, `slider_range` (double grab),
`spinner` (animated), `label_separator`, `button_variant`
(0 normal / 1 primary / 2 danger / 3 success / 4 outline), and
`begin_card/end_card` containers.  All exposed through the C ABI and
Python bindings.

### Post effects + custom shaders
`prism_set_post_effect(ctx, name, strength)` selects a screen-space pass
applied in the fragment stage (and mirrored in the software rasterizer):
`"none" | "scanlines" | "vignette" | "noise" | "crt"`.

Custom effect hook (advanced): provide your own
`vec4 prism_effect(vec4 color, vec2 screen_pos)` —
- **OpenGL**: `prism_set_custom_effect_glsl` (GLSL, compiled at pipeline
  setup; the pipeline rebuilds automatically when the source changes).
- **Direct3D 11**: `prism_set_custom_effect_hlsl` (`float4 prism_effect
  (float4, float2)`; same slot as GLSL — set the one matching the backend).
- **Vulkan**: `prism_set_custom_effect_spirv` (precompiled SPIR-V for the
  fragment stage; interface contract: location 0 in vec4 color already
  resolved, push constants offset 16 = effect vec4, offset 32 = resolution).
- **Software**: named effects work; custom code is ignored.

The built-in effect math lives in `engine/rendering/shaders/prism.frag`
(Vulkan), `gpu_gl.cpp` (GLSL 330) and `gpu_dx11.cpp` (HLSL) — keep them
in sync.

### GPU backends
| backend | platform | notes |
|---|---|---|
| Direct3D 11 | Windows | primary Windows path (Auto chain starts here) |
| Vulkan | all | swapchain + dynamic ring buffers |
| OpenGL 3.3 | all | state-cached, orphaned streaming buffers |
| software | all | 4x4 supersampled rasterizer + effects |

Windows Auto chain: DX11 -> Vulkan -> OpenGL.  Vertex colors are packed
`0xRRGGBBAA`; every backend swizzles `.wzyx` in its vertex shader (the raw
byte/word reads all yield `(a,b,g,r)`).

Performance notes: GL streams with explicit buffer orphaning
(`BufferData(NULL)` + `BufferSubData`) and caches texture binds + scissor
state across batches; VK clamps scissors to the framebuffer extent and
skips redundant `vkCmdSetScissor`; DX11 streams with
`Map(WRITE_DISCARD)` and caches SRV/scissor state.
