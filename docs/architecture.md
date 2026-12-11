# PRISMGUI Architecture

## Repository layout

```
prism-ui/
├── include/prismgui/       Public headers — the API contract
│   ├── prismgui.h          Stable C ABI (normative)
│   └── prismgui.hpp        Header-only idiomatic C++ layer
├── engine/                 Static core library (libprismcore)
│   ├── core/               Types, colors, math, logging
│   ├── events/             Input state machine
│   ├── rendering/          Draw list, font atlas, PNG writer
│   ├── styling/            Theme tables (dark/light)
│   ├── widgets/            Painter, immediate engine, retained engine
│   ├── platform/           Platform abstraction + headless/x11/win32
│   └── api/                C ABI implementation (c_api.cpp)
├── backends/
│   └── software/           Software rasterizer (AA, supersampling)
├── bindings/python/        Python binding (ctypes over the C ABI)
├── examples/               immediate_demo, retained_demo, c_demo, python_demo
├── tests/                  Unit + integration tests, test framework
├── third_party/            stb headers, fonts (+ licenses), X11 headers
├── docs/                   This documentation set
├── tools/                  build_all.sh and helper scripts
├── cmake/                  embed_file.cmake helper
├── studio/                 Reserved for the GUI studio (see roadmap)
└── packaging/              Reserved for installers/packages (see roadmap)
```

## Build graph

```
                    ┌────────────────────────────┐
                    │  prismcore (static)        │
                    │  core/events/rendering/    │
                    │  styling/widgets/platform  │
                    └──────────┬─────────────────┘
             ┌─────────────────┼──────────────────────┐
             ▼                 ▼                      ▼
   ┌─────────────────┐  ┌──────────────────┐  ┌──────────────────┐
   │ prismsw (static)│  │ prismgui (shared)│  │ prism_tests      │
   │ software raster.│  │ C ABI (c_api.cpp)│  │ prism_c_abi_test │
   └────────┬────────┘  └────────┬─────────┘  └──────────────────┘
            │                    │
            └───────┬────────────┘
                    ▼
        examples: immediate_demo, retained_demo, c_demo
        python binding loads libprismgui.so via ctypes
```

Targets:

| Target | Kind | Contents |
|---|---|---|
| `prismcore` | static | engine core (no C ABI) |
| `prismsw` | static | software rasterizer |
| `prismgui` | shared (`libprismgui.so`) | C ABI implementation, links both static libs, exports `prism_*` symbols only |
| `prism_tests` | executable | C++ unit + integration tests |
| `prism_c_abi_test` | executable | C-only consumer of the shared library |
| `immediate_demo`, `retained_demo`, `c_demo` | executables | example apps |

Options: `PRISM_BUILD_TESTS` (ON), `PRISM_BUILD_EXAMPLES` (ON),
`PRISM_BUILD_PYTHON_TESTS` (ON, drives `test_binding.py` from ctest).

## Engine layers (module relationships)

**core → rendering → styling → widgets → api**, with **platform** and
**backends** consumed sideways. Dependencies only point downward:

1. **core** — POD math (`Vec2`, `Rect`), colors, logging. Depends on nothing.
2. **rendering** — `DrawList` (text runs + shape commands + batched
   vertex buffers), `Font` (stb_truetype atlas rasterizer with DPI
   scale), `png` (stb_image_write). Depends on core.
3. **styling** — `Theme` value tables. Depends on core.
4. **widgets** — `Painter` (stateful paint surface), `im::Context`
   (immediate engine), `retained` (Widget/Label/Button/Checkbox/
   SliderFloat/Layout/Window). Depends on core/rendering/styling/events.
5. **events** — the input state machine (hover/capture/focus, button and
   slider mechanics). Depends on core.
6. **platform** — `PlatformWindow` interface + Headless/X11/Win32
   implementations. Depends on core.
7. **api** — `c_api.cpp` maps C ABI calls to engine objects; it owns the
   registry of live handles (contexts, windows, widgets, layouts,
   platform windows) and enforces ownership and error contracts.
8. **backends/software** — consumes `prism_draw_data` + font texture and
   produces RGBA pixels. Depends only on the render frontend's types.

## Public APIs

### C ABI (`include/prismgui/prismgui.h`) — normative

- **Lifecycle & versioning:** `prism_runtime_version`,
  `prism_config.struct_size`, `prism_create/destroy`, `prism_set_theme`.
- **Immediate mode:** `prism_frame_params`, `prism_begin_frame`,
  `prism_end_frame`, `prism_set_next_window_pos/size`, `prism_begin_panel`,
  `prism_end_panel`, `prism_text`, `prism_text_colored`, `prism_button`,
  `prism_checkbox`, `prism_slider_float`, `prism_input_text`,
  `prism_progress_bar`, `prism_separator`, `prism_same_line`,
  `prism_spacing`.
- **Retained mode:** `prism_label_create`, `prism_button_create`,
  `prism_checkbox_create`, `prism_slider_float_create`,
  `prism_widget_destroy`, `prism_widget_set_callback`,
  `prism_widget_get_rect`, `prism_checkbox_get/set_value`,
  `prism_slider_get/set_value`, `prism_vlayout_create`,
  `prism_hlayout_create`, `prism_layout_add`, `prism_layout_set_padding`,
  `prism_layout_set_spacing`, `prism_layout_destroy`,
  `prism_window_create`, `prism_window_set_layout`, `prism_window_layout`,
  `prism_window_paint`, `prism_window_handle_event`,
  `prism_window_render_software`, `prism_window_destroy`.
- **Events & rendering:** `prism_event` union, `prism_push_event`,
  `prism_get_draw_data`, `prism_render_software`, `prism_write_png`.
- **Platform window:** `prism_platform_window_create/destroy`,
  `poll_events`, `present`, `get_size`, `should_close`,
  `request_close`, `backend`.
- **Errors:** `prism_status`, `prism_status_string`.

### C++ (`include/prismgui/prismgui.hpp`)

- `prism::Context` — RAII context; `BeginFrame/EndFrame/PushEvent/
  Render/WritePNG/DrawData`; `MakeCurrent` for the immediate functions.
- `prism::im` — immediate free functions (`Begin/End/Text/Button/...`).
- `prism` retained classes — `Window`, `VerticalLayout`,
  `HorizontalLayout`, `Label`, `Button`, `Checkbox`, `SliderFloat`;
  `std::function` callbacks; `Widget::Rect()` for hit testing.
- `PRISM` — the master-spec spellings: `PRISM::Begin/Text/Button/End`
  (immediate), `PRISM::Window/VerticalLayout/Label/Button` (retained
  factories). `PRISM::Button` converts to `bool` (immediate click test)
  or to `std::shared_ptr<prism::Widget>` (retained child) depending on
  use, so both spec examples compile verbatim.
- Errors surface as `prism::Error` exceptions carrying `prism_status`.

### Python (`bindings/python/prismgui.py`)

`prismgui.Context` (immediate), `prismgui.Window/VLayout/HLayout/Label/
Button/Checkbox/Slider` (retained), `prismgui.PlatformWindow`,
`prismgui.write_png`. See [bindings.md](bindings.md).

## Data flow

**Immediate frame:** `BeginFrame` resets per-frame state → app calls
`im::` functions, each of which lays out *and* paints transient retained
widgets through `Painter` into the frame `DrawList` → `EndFrame` batches
and freezes draw data → `prism_render_software` (or a future GPU backend)
consumes `prism_draw_data` → pixels.

**Retained frame:** construction builds the widget tree →
`prism_window_layout` measures and places (logical px) →
`prism_window_paint` paints via the same `Painter` → same render path.
`prism_window_handle_event` feeds the shared input state machine, which
routes to widgets via callbacks.

**Platform loop:** `prism_platform_window_poll_events` produces
`prism_event`s → translated to logical pixels → fed to the context or
window → rendered → `prism_platform_window_present` (Win32 StretchDIBits,
X11 XPutImage, headless: no-op).

## Conventions

- Logical pixels everywhere; device pixels only at rasterization.
- Texture ids: 0 = solid white, 1 = font atlas (registry reserved for
  future user textures).
- 16-bit indices; one draw command may span multiple batches (65535
  vertex budget per batch).
- Widget ids: FNV-1a of the id stack; `active_id` = mouse capture,
  `focus_id` = keyboard focus.
- All public functions documented in the header they are declared in.
