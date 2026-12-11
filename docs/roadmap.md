# PRISMGUI Roadmap

Milestones are ordered; each is shippable on its own. Milestone 1 is
complete — see [status.md](status.md) for the honest inventory.

## Milestone 1 — Engine core (complete)

- Repo, CMake build, tests
- C++ engine core, software rendering, basic widgets
- Stable C ABI, platform window, input
- Immediate + retained modes, examples, Python binding

## Milestone 2 — Text, keyboard, layout depth

- Full text input: caret, selection, clipboard, IME composition
- Complete keyboard model: tab order across nested layouts, accelerators,
  focus ring visuals
- Grid layout, split panes, scroll containers
- More widgets: combo box, list view, tabs, menu bar, tooltip
- Modal windows and popups

## Milestone 3 — GPU backends & performance

- OpenGL 3.3 backend (reference GPU path, wide reach)
- Vulkan backend (reference for modern platforms)
- Metal/D3D11-12 backends behind the same `prism_draw_data` contract
- Texture management API (user images), draw-list optimizations
- Profiling harness, frame budgets, benchmarks in CI

## Milestone 4 — Rich interactions

- Drag-and-drop, docking layout
- Animation framework (transitions, timelines, easing)
- Theming API for app-defined themes (runtime reload)
- Tree view, data grid, virtualized lists

## Milestone 5 — Cross-language expansion

- Rust binding (`sys` crate + safe wrapper), C# binding, Go binding
- Binding test matrix in CI (all languages against one ABI suite)
- Language bridge examples (Python UI driven by C++ callbacks and
  vice versa)

## Milestone 6 — Accessibility & platform polish

- Windows UI Automation bridge, Linux AT-SPI bridge, macOS accessibility
- Screen-reader semantics for every widget
- HiDPI edge cases (mixed-DPI multi-monitor), input method polish
- XRender/XShm presentation path

## Milestone 7 — Studio & packaging

- `studio/`: visual editor — widget palette, property inspector, live
  preview, theme editor; user projects in any supported language
  (engine hosted via the C ABI)
- `packaging/`: Python wheels, deb/rpm, nuget, cargo crate publishing,
  static + shared library installers, docs site
- Long-term support policy for the ABI (versioning, deprecation windows)
