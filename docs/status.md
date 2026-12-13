# PRISMGUI Status — what works and what remains

Honest status as of 2026-12-13, branch `arena/ef0ab732-prism-ui`.
Everything listed under "What works" is implemented and tested where
marked. Benchmark numbers are from the author's machine (CPU rasterizer,
960x600 gallery workload).

## What works

### Engine core
- **Rendering frontend:** painter (stateful clip/transform stack), draw
  list (text runs, rounded rects, gradients, strokes, triangles, arcs,
  circles, scaled text), 16-bit-index vertex batching with per-command
  scissors.
- **Font rendering:** stb_truetype atlas (Public Sans + JetBrains Mono),
  kerning, `scale`-based display-size text from one supersampled atlas.
- **Software rasterizer:** 4x rotated-grid supersampling, per-command
  accumulation with dirty-bounds tracking and per-row span culling
  (3.3x at 960x600: 254 -> 77 ms/frame; output byte-identical).
- **Theming:** ten built-in themes (dark, light, void, dracula, nord, emerald,
  ember, violet, aurora, frost) with a liquid-glass / glassmorphism surface
  layer (backdrop blur, translucent tint, glossy highlight, rim light) —
  `Theme.glass` scales it; void stays flat for pixel-exact legacy parity
  + runtime theming by property name (`theme_set_color/float`).
- **Input:** hover/press/capture/release state machine, keyboard focus,
  text events, drag mechanics.
- **DPI:** logical layout + supersampled raster scale.

### Widgets
Immediate mode (68 behavior tests) + retained mode core.
- **v1-v2:** buttons, checkbox, radio, slider, text input, progress bar,
  separator, panel/window chrome, same-line flow, indents, tooltips
  (0.45 s), toasts (4 kinds), modals, animations (easing suite +
  `anim_toward` per-widget state).
- **v3:** scroll regions, collapsing headers, tab bars, dropdowns
  (`combo`), sparkline, ring gauge, metric cards, `heading/micro/
  text_wrapped`.
- **v4 modern controls:** animated pill `toggle`, `segmented`, `drag`
  scalar, `slider_int`, `slider_vertical`, `slider_range` (double grab),
  `spinner`, `label_separator`, `button_variant` (primary/danger/success/
  outline gradient buttons), `begin_card/end_card` containers.
- **Layout/canvas API:** `set_cursor/get_cursor/dummy`, canvas primitives
  (rect filled/gradient/border, line, text (scaled), circle filled/
  outline, arc), `metric(label, value, unit, width)`.

### GPU backends
- **Direct3D 11** (Windows): swapchain + WARP fallback, dynamic
  `Map(WRITE_DISCARD)` streaming, embedded HLSL pipeline, state caching.
- **Vulkan:** swapchain, per-frame mapped ring buffers, per-batch texture
  (white/atlas descriptor sets) + scissor caching, extent clamping.
- **OpenGL 3.3:** context via WGL/GLX (window-matched FBConfig + X11
  colormap fix), buffer orphaning, texture/scissor state caches.
- **Vertex color discipline:** packed `0xRRGGBBAA`, swizzled `.wzyx` in
  every backend's vertex shader.
- Windows Auto chain: DX11 -> Vulkan -> OpenGL; elsewhere Vulkan -> GL.
- Anti-aliasing on GPU paths is NOT yet at CPU quality (no MSAA).

### Post effects + custom shaders
- Screen-space effects (`scanlines`, `vignette`, `noise`, `crt`) with
  matching software-rasterizer math.
- Custom effect hook: GLSL (OpenGL, runtime compile + pipeline rebuild),
  HLSL (DX11), SPIR-V slot (Vulkan).

### Bindings & packaging
- **C ABI** (`prismgui.h`): full surface incl. widgets v3/v4, canvas,
  themes, effects, GPU device control.  `struct_size` negotiation.
- **C++20** RAII wrapper + **Python** ctypes binding (no dependencies).
- Examples: VOID-OPTIMIZER port (9 views, `--live`, `--gpu dx11|vk|gl|
  software`), widget gallery (10 themes, per-theme wallpapers), cheat panel, demos.
- CI: Linux + Windows build/test matrix (`.github/workflows/ci.yml`).
- MIT license.

## Not done yet
- GPU-path anti-aliasing (MSAA/analytic) to match the CPU rasterizer.
- Text input: selection + clipboard.
- Docking (splitter-attached windows).
- `pip` installability (wheels with prebuilt libraries).
- C ABI exception containment hardening is partial (create/init paths).
- DX11 backend needs on-hardware validation on Windows.
