# Language Bindings

PRISMGUI's cross-language strategy rests on one rule: **the C ABI is the
single source of truth**. Bindings are thin adapters over it — they add
language ergonomics (RAII, properties, exceptions, pythonic naming) but
no behavior. Anything expressible in one language is expressible in all
of them, and any language can drive any other language's UI through the
same ABI.

## How the Python binding works

`bindings/python/prismgui.py` is a dependency-free `ctypes` binding
(~400 lines) that demonstrates the pattern end to end:

1. **Loading.** `ctypes.CDLL(PRISMGUI_LIBRARY)` — the path comes from
   the `PRISMGUI_LIBRARY` environment variable, defaulting to
   `build/libprismgui.so` under the repo (`PRISMGUI_ROOT`). The same
   loader pattern works for any `dlopen`-style language.
2. **Structures.** ABI structs are re-declared field-for-field
   (`prism_config`, `prism_frame_params`, `prism_draw_data`, the
   `prism_event` union, `prism_rect`). `struct_size` fields are filled
   automatically — the ABI's forward-compatibility mechanism.
3. **Handles.** Opaque pointers (`prism_context*`, `prism_widget*`, ...)
   are held by small Python classes whose `close()`/`__del__` call the
   matching `prism_*_destroy`. Ownership rules from the C header carry
   over directly (attached widgets are owned by their window; the Python
   wrappers track this the same way the C++ header does).
4. **Callbacks.** `CFUNCTYPE` trampolines marshal `prism_widget_callback`
   into Python callables; the trampoline keeps a reference alive for the
   widget's lifetime.
5. **Errors.** Non-`PRISM_OK` statuses raise `PrismError` with
   `prism_status_string(status)` as the message.

### API surface (mirrors the C ABI exactly)

| Python | C ABI |
|---|---|
| `prismgui.Context(font_path=…, font_size=…, theme=…, dpi_scale=…)` | `prism_create` / `prism_destroy` |
| `ctx.begin_frame(w, h, dpi_scale=…)` / `ctx.end_frame()` | `prism_begin_frame` / `prism_end_frame` |
| `ctx.push_event(...)` helpers (`mouse_move`, `mouse_button`, `key`, `char`, `resize`, `close`) | `prism_push_event` |
| `ctx.render(w, h)` → `bytes` / `ctx.write_png(path, w, h)` | `prism_render_software` / `prism_write_png` |
| `prismgui.Window/VLayout/HLayout/Label/Button/Checkbox/Slider` | retained widget family |
| `widget.rect()` | `prism_widget_get_rect` |
| `prismgui.PlatformWindow` | `prism_platform_window_*` |
| `prismgui.write_png(path, rgba, w, h)` | `prism_write_png` |

`examples/python_demo/demo.py` builds a full retained window, clicks its
button programmatically via `rect()` (proving the interaction model is
reachable from the binding), and renders a PNG — the same behavior as the
C++ examples.

## Adding a new language

The recipe every binding follows (order matters):

1. **FFI declarations.** Re-declare the structs/enums from
   `prismgui.h` with the language's FFI (Rust: a `sys` crate with
   `#[repr(C)]`; C#: `DllImport` + `StructLayout`; Go: `cgo` or purego;
   Zig: `@cImport`; Nim: `importc`; Swift: a module map; Java/Kotlin:
   JNI or the foreign function API; etc.). ABI structs are C layout —
   no surprises.
2. **Handle wrappers.** One class per opaque pointer family with an
   explicit `destroy` in the destructor/close and the header's ownership
   rules encoded (attached widgets: destroy is a no-op on the wrapper's
   side — or simply never double-own).
3. **Error model.** Map `prism_status` to the language's idiom
   (exceptions, `Result`, error unions). Never ignore statuses.
4. **Callbacks.** Marshal function pointers to the language's callback
   mechanism; keep the trampoline alive as long as the widget.
5. **Ergonomic layer (optional).** Language-idiomatic naming
   (snake_case for Python, camelCase for C#/Java), properties for
   `get_value`/`set_value` pairs, RAII/context managers.
6. **Tests.** Port `bindings/python/test_binding.py`: lifecycle, both
   programming models, input injection through `prism_widget_get_rect`,
   render-to-PNG. The C ABI test (`tests/test_c_abi.c`) is the reference
   for expected behavior.

Because the ABI is stable and versioned (`PRISMGUI_ABI_VERSION`), a
binding compiled against version 1 keeps working against any future
1.x runtime; `struct_size` negotiation covers structure growth.

## Cross-language UI

The ABI is bidirectional: a Python app can create a window whose widgets
are driven from C++ callbacks (or vice versa) because everything crosses
the boundary as plain handles and C function pointers. A practical
pattern for the studio (see roadmap): the editor hosts the engine via
the C ABI, while user project scripts bind their own language to the
same ABI — both sides speak the same contract.

## Known binding limitations (Milestone 1)

- Python ships no wheel/installer yet (see roadmap); you run it against
  the built `libprismgui.so` via `PRISMGUI_LIBRARY`.
- The Python binding covers the full ABI except text input helpers
  (`prism_input_text` is present in the ABI but not exercised from
  Python yet).
- Only Python exists today; the recipe above is the plan for the rest.
