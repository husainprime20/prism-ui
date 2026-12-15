"""prismgui — Python bindings for the PRISMGUI cross-language GUI framework.

The binding is pure-stdlib (ctypes) and talks to the stable C ABI exported by
libprismgui, exactly like any other language binding will:

    import prismgui

    ui = prismgui.Context()
    with ui.panel("Application"):
        ui.text("Hello World")
        if ui.button("Click Me"):
            print("clicked!")

    rgba = ui.render(640, 480)
    prismgui.write_png("frame.png", rgba, 640, 480)

See bindings/README.md for the binding architecture.
"""

from __future__ import annotations

import ctypes
import fnmatch
import os
import sys
from ctypes import (
    POINTER,
    Structure,
    Union,
    c_char,
    c_char_p,
    c_float,
    c_int32,
    c_size_t,
    c_uint16,
    c_uint32,
    c_uint8,
    c_void_p,
)
from typing import List, Optional

__all__ = [
    "Context",
    "Window",
    "VLayout",
    "HLayout",
    "Label",
    "Button",
    "Checkbox",
    "Slider",
    "PlatformWindow",
    "Event",
    "Color",
    "write_png",
    "abi_version",
    "version_string",
]

# --------------------------------------------------------------------------
# Library loading
# --------------------------------------------------------------------------

def _load_library() -> ctypes.CDLL:
    """Locates libprismgui.  Search order:

    1. ``PRISMGUI_LIBRARY`` - explicit path to the shared library.
    2. The folder of THIS file - drop the built library next to prismgui.py
       (this is the supported app layout, works everywhere).
    3. The current working directory.
    4. ``PRISMGUI_ROOT`` and the inferred repo root - every build output
       layout CMake can produce (single-config, multi-config MSVC, MinGW).
    5. Bare sonames resolved by the OS loader.
    """
    candidates = []
    env = os.environ.get("PRISMGUI_LIBRARY")
    if env:
        candidates.append(env)

    here = os.path.dirname(os.path.abspath(__file__))
    roots = [here, os.getcwd()]
    for r in (os.environ.get("PRISMGUI_ROOT", ""),
              os.path.dirname(os.path.dirname(here))):
        if r and r not in roots:
            roots.append(r)

    lib_names = [
        os.path.join("build", "libprismgui.so"),
        os.path.join("build", "libprismgui.dylib"),
        os.path.join("build", "libprismgui.dll"),
        os.path.join("build", "prismgui.dll"),
        os.path.join("build", "bin", "libprismgui.so"),
        os.path.join("build", "bin", "prismgui.dll"),
        os.path.join("build", "bin", "libprismgui.dll"),
    ]
    for root in roots:
        # library directly in the folder (the app layout)
        for n in ("prismgui.dll", "libprismgui.dll",
                  "libprismgui.so", "libprismgui.dylib"):
            candidates.append(os.path.join(root, n))
        for name in lib_names:
            candidates.append(os.path.join(root, name))
        # Multi-config generators (MSVC) append the config dir; scan for it.
        for cfg in ("Release", "Debug", "RelWithDebInfo", "MinSizeRel"):
            candidates.append(os.path.join(root, "build", "bin", cfg, "prismgui.dll"))
            candidates.append(os.path.join(root, "build", cfg, "prismgui.dll"))
        # Last resort: a bounded recursive search under <root>/build.
        build_dir = os.path.join(root, "build")
        if os.path.isdir(build_dir):
            for pattern in ("prismgui*.dll", "libprismgui.*", "prismgui*.dylib"):
                for dirpath, dirnames, filenames in os.walk(build_dir):
                    dirnames[:] = [
                        d for d in dirnames
                        if dirpath.count(os.sep) - build_dir.count(os.sep) < 3
                    ]
                    for fn in filenames:
                        if fnmatch.fnmatch(fn, pattern) and not fn.endswith((".lib", ".a", ".pdb", ".exp")):
                            candidates.append(os.path.join(dirpath, fn))

    candidates += ["libprismgui.so", "libprismgui.dylib", "prismgui.dll"]
    tried = []
    broken = []
    for path in candidates:
        if path in tried:
            continue
        tried.append(path)
        try:
            return ctypes.CDLL(path)
        except OSError as exc:
            if os.path.isabs(path) and os.path.exists(path):
                broken.append(f"  {path}\n      -> {exc}")
    msg = "cannot locate a loadable PRISMGUI shared library.\n"
    if broken:
        msg += (
            "FOUND but FAILED TO LOAD (stale library missing new symbols, "
            "32/64-bit mismatch, or bad image):\n"
            + "\n".join(broken)
            + "\nFix: rebuild it from the latest source.\n"
        )
    msg += (
        "Build the project first (see docs/building.md):\n"
        "  cmake -S . -B build && cmake --build build --config Release\n"
        "or point PRISMGUI_LIBRARY at the built library "
        "(e.g. build\\bin\\Release\\prismgui.dll on Windows).\n"
        "Searched:\n  " + "\n  ".join(tried[:16])
    )
    raise OSError(msg)


_lib = _load_library()


# --------------------------------------------------------------------------
# C ABI types
# --------------------------------------------------------------------------

PRISM_ABI_VERSION = 1

PRISM_OK = 0
PRISM_ERR_INVALID_ARGUMENT = 1
PRISM_ERR_OUT_OF_MEMORY = 2
PRISM_ERR_UNSUPPORTED = 3
PRISM_ERR_IO = 4
PRISM_ERR_FONT = 5
PRISM_ERR_PLATFORM = 6
PRISM_ERR_ABI_MISMATCH = 7
PRISM_ERR_STATE = 8
PRISM_ERR_NOT_FOUND = 9

PRISM_EVENT_MOUSE_MOVE = 1
PRISM_EVENT_MOUSE_BUTTON = 2
PRISM_EVENT_MOUSE_SCROLL = 3
PRISM_EVENT_KEY = 4
PRISM_EVENT_TEXT = 5
PRISM_EVENT_WINDOW_RESIZE = 6
PRISM_EVENT_WINDOW_CLOSE = 7

PRISM_MOUSE_LEFT = 0
PRISM_MOUSE_RIGHT = 1
PRISM_MOUSE_MIDDLE = 2

PRISM_KEY_ESCAPE = 1
PRISM_KEY_ENTER = 2
PRISM_KEY_TAB = 3
PRISM_KEY_BACKSPACE = 4
PRISM_KEY_DELETE = 5
PRISM_KEY_LEFT = 6
PRISM_KEY_RIGHT = 7
PRISM_KEY_UP = 8
PRISM_KEY_DOWN = 9
PRISM_KEY_HOME = 10
PRISM_KEY_END = 11
PRISM_KEY_PAGE_UP = 12
PRISM_KEY_PAGE_DOWN = 13
PRISM_KEY_SPACE = 14

PRISM_EVENT_TEXT_MAX = 8


class Vec2(Structure):
    _fields_ = [("x", c_float), ("y", c_float)]


class Rect(Structure):
    _fields_ = [("x", c_float), ("y", c_float), ("width", c_float), ("height", c_float)]


class Color(Structure):
    """RGBA color.  Accepts the friendly 0..255 component convention used
    throughout the demos and converts to the C ABI's normalized [0, 1]."""
    _fields_ = [("r", c_float), ("g", c_float), ("b", c_float), ("a", c_float)]

    def __init__(self, r: float = 0.0, g: float = 0.0, b: float = 0.0, a: float = 255.0):
        super().__init__(r / 255.0, g / 255.0, b / 255.0, a / 255.0)


class _EventMouseMove(Structure):
    _fields_ = [("x", c_float), ("y", c_float)]


class _EventMouseButton(Structure):
    _fields_ = [("x", c_float), ("y", c_float), ("button", c_int32), ("pressed", c_int32)]


class _EventMouseScroll(Structure):
    _fields_ = [("dx", c_float), ("dy", c_float)]


class _EventKey(Structure):
    _fields_ = [("key", c_int32), ("pressed", c_int32)]


class _EventText(Structure):
    _fields_ = [("utf8", c_char * PRISM_EVENT_TEXT_MAX)]


class _EventResize(Structure):
    _fields_ = [("width", c_float), ("height", c_float)]


class _EventData(Union):
    _fields_ = [
        ("mouse_move", _EventMouseMove),
        ("mouse_button", _EventMouseButton),
        ("mouse_scroll", _EventMouseScroll),
        ("key", _EventKey),
        ("text", _EventText),
        ("resize", _EventResize),
    ]


class Event(Structure):
    _fields_ = [("type", c_uint32), ("flags", c_uint32), ("data", _EventData)]

    @staticmethod
    def mouse_move(x: float, y: float) -> "Event":
        e = Event()
        e.type = PRISM_EVENT_MOUSE_MOVE
        e.data.mouse_move.x = x
        e.data.mouse_move.y = y
        return e

    @staticmethod
    def mouse_button(x: float, y: float, button: int = PRISM_MOUSE_LEFT, pressed: bool = True) -> "Event":
        e = Event()
        e.type = PRISM_EVENT_MOUSE_BUTTON
        e.data.mouse_button.x = x
        e.data.mouse_button.y = y
        e.data.mouse_button.button = button
        e.data.mouse_button.pressed = 1 if pressed else 0
        return e

    @staticmethod
    def key(key: int, pressed: bool = True, mods: int = 0) -> "Event":
        e = Event()
        e.type = PRISM_EVENT_KEY
        e.flags = mods
        e.data.key.key = key
        e.data.key.pressed = 1 if pressed else 0
        return e

    @staticmethod
    def text(s: str) -> "Event":
        e = Event()
        e.type = PRISM_EVENT_TEXT
        raw = s.encode("utf-8")[: PRISM_EVENT_TEXT_MAX - 1]
        e.data.text.utf8 = raw
        return e


class _Vertex(Structure):
    _fields_ = [("x", c_float), ("y", c_float), ("u", c_float), ("v", c_float), ("rgba", c_uint32)]


class _DrawCmd(Structure):
    _fields_ = [
        ("clip_rect", Rect),
        ("index_offset", c_uint32),
        ("index_count", c_uint32),
        ("texture_id", c_uint32),
    ]


class DrawData(Structure):
    _fields_ = [
        ("vertices", POINTER(_Vertex)),
        ("vertex_count", c_uint32),
        ("indices", POINTER(c_uint16)),
        ("index_count", c_uint32),
        ("commands", POINTER(_DrawCmd)),
        ("command_count", c_uint32),
        ("display_width", c_float),
        ("display_height", c_float),
        ("atlas_width", c_uint32),
        ("atlas_height", c_uint32),
    ]


class _Config(Structure):
    _fields_ = [
        ("struct_size", c_uint32),
        ("font_path", c_char_p),
        ("font_size", c_float),
        ("theme_name", c_char_p),
        ("dpi_scale", c_float),
    ]


class _FrameParams(Structure):
    _fields_ = [
        ("struct_size", c_uint32),
        ("display_width", c_float),
        ("display_height", c_float),
        ("dpi_scale", c_float),
        ("time_seconds", ctypes.c_double),
    ]


class _WindowConfig(Structure):
    _fields_ = [
        ("struct_size", c_uint32),
        ("title", c_char_p),
        ("width", c_uint32),
        ("height", c_uint32),
        ("resizable", c_int32),
        ("high_dpi", c_int32),
        ("backend", c_char_p),
    ]


_WIDGET_CALLBACK = ctypes.CFUNCTYPE(None, c_void_p, c_void_p)


# --------------------------------------------------------------------------
# Function prototypes
# --------------------------------------------------------------------------

def _bind(name: str, restype, argtypes) -> ctypes._CFuncPtr:
    fn = getattr(_lib, name)
    fn.restype = restype
    fn.argtypes = argtypes
    return fn


_bind("prism_abi_version", c_uint32, [])
_bind("prism_version_string", c_char_p, [])
_bind("prism_status_string", c_char_p, [c_int32])
_bind("prism_create", c_int32, [POINTER(_Config), POINTER(c_void_p)])
_bind("prism_destroy", None, [c_void_p])
_bind("prism_begin_frame", None, [c_void_p, POINTER(_FrameParams)])
_bind("prism_end_frame", None, [c_void_p])
_bind("prism_push_event", None, [c_void_p, POINTER(Event)])
_bind("prism_set_theme", c_int32, [c_void_p, c_char_p])
_bind("prism_get_mouse_pos", Vec2, [c_void_p])
_bind("prism_is_mouse_down", c_int32, [c_void_p, c_int32])
_bind("prism_set_next_window_pos", None, [c_void_p, c_float, c_float])
_bind("prism_set_next_window_size", None, [c_void_p, c_float, c_float])
_bind("prism_begin_panel", c_int32, [c_void_p, c_char_p])
_bind("prism_end_panel", None, [c_void_p])
_bind("prism_text", None, [c_void_p, c_char_p])
_bind("prism_text_colored", None, [c_void_p, Color, c_char_p])
_bind("prism_button", c_int32, [c_void_p, c_char_p])
_bind("prism_button_sized", c_int32, [c_void_p, c_char_p, c_float, c_float])
_bind("prism_invisible_button", c_int32, [c_void_p, c_char_p, c_float, c_float])
_bind("prism_checkbox", c_int32, [c_void_p, c_char_p, POINTER(c_int32)])
_bind(
    "prism_slider_float",
    c_int32,
    [c_void_p, c_char_p, POINTER(c_float), c_float, c_float, c_char_p],
)
_bind(
    "prism_slider_float_sized",
    c_int32,
    [c_void_p, c_char_p, POINTER(c_float), c_float, c_float, c_float, c_char_p],
)
_bind("prism_input_text", c_int32, [c_void_p, c_char_p, c_char_p, c_size_t])
_bind("prism_progress_bar", None, [c_void_p, c_float, c_float, c_char_p])
_bind("prism_separator", None, [c_void_p])
_bind("prism_same_line", None, [c_void_p, c_float])
_bind("prism_spacing", None, [c_void_p])

# v3: structure, overlays, data viz, typography
_bind("prism_scroll_begin", c_int32, [c_void_p, c_char_p, c_float])
_bind("prism_scroll_end", None, [c_void_p])
_bind("prism_collapsing", c_int32, [c_void_p, c_char_p, POINTER(c_int32)])
_bind("prism_tabs_begin", c_int32, [c_void_p, c_char_p])
_bind("prism_tab", c_int32, [c_void_p, c_char_p, POINTER(c_int32)])
_bind("prism_tabs_end", None, [c_void_p])
_bind("prism_radio", c_int32, [c_void_p, c_char_p, POINTER(c_int32)])
_bind("prism_combo", c_int32, [c_void_p, c_char_p, POINTER(c_char_p), c_int32, POINTER(c_int32)])
_bind("prism_tooltip", None, [c_void_p, c_char_p])
_bind("prism_set_item_tooltip", None, [c_void_p, c_char_p])
_bind("prism_toast", None, [c_void_p, c_int32, c_char_p])
_bind("prism_modal_begin", c_int32, [c_void_p, c_char_p])
_bind("prism_modal_end", None, [c_void_p])
_bind("prism_sparkline", None, [c_void_p, POINTER(c_float), c_int32, c_float, c_float])
_bind("prism_ring_gauge", None, [c_void_p, c_float, c_float, c_char_p, c_char_p])
_bind("prism_metric", None, [c_void_p, c_char_p, c_char_p, c_char_p, c_float])
_bind("prism_heading", None, [c_void_p, c_char_p])
_bind("prism_micro", None, [c_void_p, c_char_p])
_bind("prism_text_wrapped", None, [c_void_p, c_char_p, c_float])
_bind("prism_set_cursor", None, [c_void_p, c_float, c_float])
_bind("prism_get_cursor", None, [c_void_p, POINTER(c_float), POINTER(c_float)])
_bind("prism_dummy", None, [c_void_p, c_float, c_float])
_bind("prism_canvas_rect_filled", None, [c_void_p, Rect, Color, c_float])
_bind("prism_canvas_rect_gradient", None, [c_void_p, Rect, Color, Color, c_float])
_bind("prism_canvas_rect", None, [c_void_p, Rect, Color, c_float, c_float])
_bind("prism_canvas_line", None, [c_void_p, c_float, c_float, c_float, c_float, Color, c_float])
_bind("prism_canvas_text", None, [c_void_p, c_float, c_float, c_char_p, Color, c_float])
_bind("prism_canvas_circle_filled", None, [c_void_p, c_float, c_float, c_float, Color])
_bind("prism_canvas_circle", None, [c_void_p, c_float, c_float, c_float, Color, c_float])
_bind("prism_canvas_arc", None, [c_void_p, c_float, c_float, c_float, c_float, c_float, Color, c_float])
_bind("prism_text_scaled", None, [c_void_p, c_char_p, c_float])

# --- v4 widgets ---
_bind("prism_toggle", c_int32, [c_void_p, c_char_p, POINTER(c_int32)])
_bind("prism_segmented", c_int32, [c_void_p, c_char_p, POINTER(c_char_p), c_int32, POINTER(c_int32)])
_bind("prism_drag_float", c_int32, [c_void_p, c_char_p, POINTER(c_float), c_float, c_float, c_float, c_char_p])
_bind("prism_slider_int", c_int32, [c_void_p, c_char_p, POINTER(c_int32), c_int32, c_int32])
_bind("prism_slider_vertical", c_int32, [c_void_p, c_char_p, POINTER(c_float), c_float, c_float, c_float, c_float, c_char_p])
_bind("prism_slider_range", c_int32, [c_void_p, c_char_p, POINTER(c_float), POINTER(c_float), c_float, c_float, c_char_p])
_bind("prism_spinner", None, [c_void_p, c_char_p, c_float, c_float])
_bind("prism_label_separator", None, [c_void_p, c_char_p])
_bind("prism_button_variant", c_int32, [c_void_p, c_char_p, c_int32, c_float, c_float])
_bind("prism_card_begin", c_int32, [c_void_p, c_char_p, c_float, c_float])
_bind("prism_card_end", None, [c_void_p])
_bind("prism_theme_set_color", None, [c_void_p, c_char_p, Color])
_bind("prism_theme_set_float", None, [c_void_p, c_char_p, c_float])

# --- v5: menus, trees, tables ---
_bind("prism_indent", None, [c_void_p, c_float])
_bind("prism_unindent", None, [c_void_p, c_float])
_bind("prism_tree_node", c_int32, [c_void_p, c_char_p, POINTER(c_int32)])
_bind("prism_tree_pop", None, [c_void_p])
_bind("prism_menu_bar_begin", c_int32, [c_void_p])
_bind("prism_menu_bar_end", None, [c_void_p])
_bind("prism_menu_begin", c_int32, [c_void_p, c_char_p])
_bind("prism_menu_item", c_int32, [c_void_p, c_char_p, c_char_p, c_int32])
_bind("prism_menu_end", None, [c_void_p])
_bind("prism_table_begin", c_int32, [c_void_p, c_char_p, POINTER(c_char_p), c_int32])
_bind("prism_table_next_row", c_int32, [c_void_p])
_bind("prism_table_next_column", c_int32, [c_void_p])
_bind("prism_table_end", None, [c_void_p])
_bind("prism_set_post_effect", None, [c_void_p, c_char_p, c_float])
_bind("prism_set_custom_effect_glsl", None, [c_void_p, c_char_p])
_bind("prism_set_custom_effect_hlsl", None, [c_void_p, c_char_p])
_bind("prism_set_custom_effect_spirv", None, [c_void_p, c_void_p, c_size_t])
_bind("prism_get_item_rect", Rect, [c_void_p])
_bind("prism_is_item_hovered", c_int32, [c_void_p])
_bind("prism_is_item_active", c_int32, [c_void_p])
_bind("prism_get_draw_data", None, [c_void_p, POINTER(DrawData)])
_bind("prism_render_software", c_int32, [c_void_p, POINTER(c_uint8), c_uint32, c_uint32, c_uint32])
_bind("prism_write_png", c_int32, [c_char_p, POINTER(c_uint8), c_uint32, c_uint32, c_uint32])

_bind("prism_window_create", c_void_p, [c_char_p, c_float, c_float])
_bind("prism_window_destroy", None, [c_void_p])
_bind("prism_window_set_layout", c_int32, [c_void_p, c_void_p])
_bind("prism_vlayout_create", c_void_p, [])
_bind("prism_hlayout_create", c_void_p, [])
_bind("prism_layout_destroy", None, [c_void_p])
_bind("prism_layout_add", c_int32, [c_void_p, c_void_p])
_bind("prism_layout_set_padding", None, [c_void_p, c_float])
_bind("prism_layout_set_spacing", None, [c_void_p, c_float])
_bind("prism_label_create", c_void_p, [c_char_p])
_bind("prism_button_create", c_void_p, [c_char_p])
_bind("prism_checkbox_create", c_void_p, [c_char_p, c_int32])
_bind("prism_slider_float_create", c_void_p, [c_char_p, c_float, c_float, c_float])
_bind("prism_widget_destroy", None, [c_void_p])
_bind("prism_widget_set_callback", None, [c_void_p, _WIDGET_CALLBACK, c_void_p])
_bind("prism_checkbox_set_value", None, [c_void_p, c_int32])
_bind("prism_checkbox_get_value", c_int32, [c_void_p])
_bind("prism_slider_set_value", None, [c_void_p, c_float])
_bind("prism_slider_get_value", c_float, [c_void_p])
_bind("prism_widget_get_rect", Rect, [c_void_p])
_bind("prism_window_handle_event", None, [c_void_p, POINTER(Event)])
_bind("prism_window_layout", c_int32, [c_void_p])
_bind("prism_window_paint", c_int32, [c_void_p])
_bind("prism_window_get_draw_data", None, [c_void_p, POINTER(DrawData)])
_bind(
    "prism_window_render_software",
    c_int32,
    [c_void_p, POINTER(c_uint8), c_uint32, c_uint32, c_uint32],
)

_bind("prism_platform_window_create", c_int32, [POINTER(_WindowConfig), POINTER(c_void_p)])
_bind("prism_platform_window_destroy", None, [c_void_p])
_bind("prism_platform_window_should_close", c_int32, [c_void_p])
_bind("prism_platform_window_request_close", None, [c_void_p])
_bind("prism_platform_window_poll_events", c_uint32, [c_void_p, POINTER(Event), c_uint32])
_bind(
    "prism_platform_window_present",
    c_int32,
    [c_void_p, POINTER(c_uint8), c_uint32, c_uint32, c_uint32],
)
_bind("prism_platform_window_get_size", None, [c_void_p, POINTER(c_float), POINTER(c_float)])
_bind("prism_platform_window_backend", c_char_p, [c_void_p])
_bind("prism_platform_window_push_event", c_int32, [c_void_p, POINTER(Event)])

_bind("prism_gpu_device_create", c_void_p, [c_void_p, c_int32, c_uint32, c_uint32])
_bind("prism_gpu_device_destroy", None, [c_void_p])
_bind("prism_gpu_device_backend", c_char_p, [c_void_p])
_bind("prism_gpu_device_resize", c_int32, [c_void_p, c_uint32, c_uint32])
_bind("prism_gpu_device_render", c_int32, [c_void_p, c_void_p])
_bind("prism_gpu_device_present", c_int32, [c_void_p])


# --------------------------------------------------------------------------
# Helpers
# --------------------------------------------------------------------------

def abi_version() -> int:
    return _lib.prism_abi_version()


def version_string() -> str:
    return _lib.prism_version_string().decode()


def _check(status: int) -> int:
    if status != PRISM_OK:
        raise RuntimeError(_lib.prism_status_string(status).decode())
    return status


def write_png(path: str, rgba, width: int, height: int, stride: int = 0) -> None:
    """Writes an RGBA8 buffer (bytes/bytearray/memoryview) as a PNG file."""
    buf = (c_uint8 * (len(rgba))).from_buffer_copy(bytes(rgba))
    _check(_lib.prism_write_png(path.encode(), buf, width, height, stride or width * 4))


# --------------------------------------------------------------------------
# Immediate-mode context
# --------------------------------------------------------------------------

class _Panel:
    def __init__(self, ctx: "Context", title: str):
        self._ctx = ctx
        self._title = title.encode()

    def __enter__(self) -> "Context":
        _lib.prism_begin_panel(self._ctx._handle, self._title)
        return self._ctx

    def __exit__(self, *exc) -> None:
        _lib.prism_end_panel(self._ctx._handle)


class Context:
    """Immediate-mode UI context (the Python face of prism_context)."""

    def __init__(
        self,
        font_path: Optional[str] = None,
        font_size: float = 0.0,
        theme: str = "dark",
        dpi_scale: float = 0.0,
    ):
        self._handle = c_void_p()
        cfg = _Config()
        cfg.struct_size = ctypes.sizeof(_Config)
        cfg.font_path = font_path.encode() if font_path else None
        cfg.font_size = font_size
        cfg.theme_name = theme.encode()
        cfg.dpi_scale = dpi_scale
        _check(_lib.prism_create(ctypes.byref(cfg), ctypes.byref(self._handle)))

    def __del__(self):
        if getattr(self, "_handle", None):
            _lib.prism_destroy(self._handle)
            self._handle = None

    # --- frame lifecycle ---
    def begin_frame(self, width: float, height: float, dpi_scale: float = 1.0,
                    time_seconds: float = 0.0) -> None:
        params = _FrameParams()
        params.struct_size = ctypes.sizeof(_FrameParams)
        params.display_width = width
        params.display_height = height
        params.dpi_scale = dpi_scale
        params.time_seconds = time_seconds
        _lib.prism_begin_frame(self._handle, ctypes.byref(params))

    def end_frame(self) -> None:
        _lib.prism_end_frame(self._handle)

    def push_event(self, event: Event) -> None:
        _lib.prism_push_event(self._handle, ctypes.byref(event))

    def set_theme(self, theme: str) -> None:
        _check(_lib.prism_set_theme(self._handle, theme.encode()))

    def set_next_window_pos(self, x: float, y: float) -> None:
        _lib.prism_set_next_window_pos(self._handle, c_float(x), c_float(y))

    def set_next_window_size(self, w: float, h: float) -> None:
        _lib.prism_set_next_window_size(self._handle, c_float(w), c_float(h))

    def mouse_pos(self):
        return _lib.prism_get_mouse_pos(self._handle)

    # --- widgets ---
    def panel(self, title: str) -> _Panel:
        """`with ui.panel("Title") as p:` — scoped panel submission."""
        return _Panel(self, title)

    def text(self, s: str) -> None:
        _lib.prism_text(self._handle, s.encode("utf-8"))

    def text_colored(self, color: Color, s: str) -> None:
        _lib.prism_text_colored(self._handle, color, s.encode("utf-8"))

    def button(self, label: str) -> bool:
        return bool(_lib.prism_button(self._handle, label.encode("utf-8")))

    def checkbox(self, label: str, value: bool) -> bool:
        """Returns the (possibly new) value."""
        v = c_int32(1 if value else 0)
        _lib.prism_checkbox(self._handle, label.encode("utf-8"), ctypes.byref(v))
        return bool(v.value)

    def slider(self, label: str, value: float, vmin: float, vmax: float, fmt: str = "%.2f") -> float:
        v = c_float(value)
        _lib.prism_slider_float(
            self._handle, label.encode("utf-8"), ctypes.byref(v), vmin, vmax, fmt.encode()
        )
        return v.value

    def slider_sized(self, label: str, value: float, vmin: float, vmax: float,
                     width: float, fmt: str = "%.2f") -> float:
        v = c_float(value)
        _lib.prism_slider_float_sized(
            self._handle, label.encode("utf-8"), ctypes.byref(v), vmin, vmax,
            width, fmt.encode()
        )
        return v.value

    def input_text(self, label: str, value: str, capacity: int = 256) -> str:
        buf = ctypes.create_string_buffer(value.encode("utf-8"), capacity)
        _lib.prism_input_text(self._handle, label.encode("utf-8"), buf, capacity)
        return buf.value.decode("utf-8")

    def progress_bar(self, fraction: float, width: float = 0.0, overlay: str = "") -> None:
        _lib.prism_progress_bar(self._handle, fraction, width, overlay.encode("utf-8"))

    def separator(self) -> None:
        _lib.prism_separator(self._handle)

    def same_line(self, spacing: float = -1.0) -> None:
        _lib.prism_same_line(self._handle, spacing)

    def item_rect(self) -> Rect:
        return _lib.prism_get_item_rect(self._handle)

    # --- v3: structure ---
    def scroll_begin(self, str_id: str, height: float) -> None:
        _check(_lib.prism_scroll_begin(self._handle, str_id.encode("utf-8"), height))

    def scroll_end(self) -> None:
        _lib.prism_scroll_end(self._handle)

    def collapsing(self, label: str, open: bool) -> bool:
        """Returns the (possibly new) open flag; call content widgets when True."""
        v = c_int32(1 if open else 0)
        _lib.prism_collapsing(self._handle, label.encode("utf-8"), ctypes.byref(v))
        return bool(v.value)

    def tabs_begin(self, str_id: str) -> None:
        _check(_lib.prism_tabs_begin(self._handle, str_id.encode("utf-8")))

    def tab(self, label: str, selected: bool) -> bool:
        """Returns the (possibly new) selected flag."""
        v = c_int32(1 if selected else 0)
        _lib.prism_tab(self._handle, label.encode("utf-8"), ctypes.byref(v))
        return bool(v.value)

    def tabs_end(self) -> None:
        _lib.prism_tabs_end(self._handle)

    def radio(self, label: str, active: bool) -> bool:
        v = c_int32(1 if active else 0)
        _lib.prism_radio(self._handle, label.encode("utf-8"), ctypes.byref(v))
        return bool(v.value)

    def combo(self, label: str, items: List[str], current: int) -> int:
        """Dropdown selector; returns the (possibly new) index."""
        arr = (c_char_p * len(items))(*[s.encode("utf-8") for s in items])
        v = c_int32(current)
        _lib.prism_combo(self._handle, label.encode("utf-8"), arr, len(items), ctypes.byref(v))
        return v.value

    # --- v3: feedback & overlays ---
    def tooltip(self, text: str) -> None:
        _lib.prism_tooltip(self._handle, text.encode("utf-8"))

    def set_item_tooltip(self, text: str) -> None:
        _lib.prism_set_item_tooltip(self._handle, text.encode("utf-8"))

    def toast(self, message: str, kind: int = 0) -> None:
        _lib.prism_toast(self._handle, kind, message.encode("utf-8"))

    def modal_begin(self, title: str) -> bool:
        return bool(_lib.prism_modal_begin(self._handle, title.encode("utf-8")))

    def modal_end(self) -> None:
        _lib.prism_modal_end(self._handle)

    # --- v3: data visualization ---
    def sparkline(self, values: List[float], width: float = 0.0, height: float = 28.0) -> None:
        arr = (c_float * len(values))(*values)
        _lib.prism_sparkline(self._handle, arr, len(values), width, height)

    def ring_gauge(self, fraction: float, size: float = 64.0,
                   caption: str = "", value_text: str = "") -> None:
        _lib.prism_ring_gauge(self._handle, fraction, size,
                              caption.encode("utf-8"), value_text.encode("utf-8"))

    def metric(self, label: str, value: str, unit: str = "", width: float = 0.0) -> None:
        _lib.prism_metric(self._handle, label.encode("utf-8"),
                          value.encode("utf-8"), unit.encode("utf-8"), width)

    def button_sized(self, label: str, width: float, height: float = 0.0) -> bool:
        return bool(_lib.prism_button_sized(self._handle, label.encode("utf-8"),
                                            width, height))

    def invisible_button(self, str_id: str, width: float, height: float) -> bool:
        return bool(_lib.prism_invisible_button(self._handle, str_id.encode("utf-8"),
                                                width, height))

    # --- v3: typography ---
    def heading(self, text: str) -> None:
        _lib.prism_heading(self._handle, text.encode("utf-8"))

    def micro(self, text: str) -> None:
        _lib.prism_micro(self._handle, text.encode("utf-8"))

    def text_wrapped(self, text: str, wrap_width: float = 0.0) -> None:
        _lib.prism_text_wrapped(self._handle, text.encode("utf-8"), wrap_width)

    # --- v3: layout & canvas ---
    def set_cursor(self, x: float, y: float) -> None:
        _lib.prism_set_cursor(self._handle, x, y)

    def get_cursor(self):
        x, y = c_float(), c_float()
        _lib.prism_get_cursor(self._handle, ctypes.byref(x), ctypes.byref(y))
        return (x.value, y.value)

    def dummy(self, width: float, height: float) -> None:
        _lib.prism_dummy(self._handle, width, height)

    def rect_filled(self, x: float, y: float, w: float, h: float,
                    color: Color, rounding: float = 0.0) -> None:
        _lib.prism_canvas_rect_filled(self._handle, Rect(x, y, w, h), color, rounding)

    def rect_gradient(self, x: float, y: float, w: float, h: float,
                      top: Color, bottom: Color, rounding: float = 0.0) -> None:
        _lib.prism_canvas_rect_gradient(self._handle, Rect(x, y, w, h), top, bottom, rounding)

    def rect_border(self, x: float, y: float, w: float, h: float, color: Color,
                    rounding: float = 0.0, thickness: float = 1.0) -> None:
        _lib.prism_canvas_rect(self._handle, Rect(x, y, w, h), color, rounding, thickness)

    def line(self, x0: float, y0: float, x1: float, y1: float,
             color: Color, thickness: float = 1.0) -> None:
        _lib.prism_canvas_line(self._handle, x0, y0, x1, y1, color, thickness)

    def canvas_text(self, x: float, y: float, text: str, color: Color,
                    scale: float = 1.0) -> None:
        _lib.prism_canvas_text(self._handle, x, y, text.encode("utf-8"), color, scale)

    def text_scaled(self, text: str, scale: float) -> None:
        _lib.prism_text_scaled(self._handle, text.encode("utf-8"), scale)

    # --- v4 widgets ---
    def toggle(self, label: str, value: bool) -> bool:
        v = c_int32(1 if value else 0)
        _lib.prism_toggle(self._handle, label.encode("utf-8"), ctypes.byref(v))
        return bool(v.value)

    def segmented(self, str_id: str, items: list, current: int) -> int:
        arr = (c_char_p * len(items))(*[s.encode("utf-8") for s in items])
        cur = c_int32(current)
        _lib.prism_segmented(self._handle, str_id.encode("utf-8"), arr,
                             len(items), ctypes.byref(cur))
        return cur.value

    def drag(self, label: str, value: float, speed: float = 1.0,
             vmin: float = 0.0, vmax: float = 0.0, fmt: str = "%.3f") -> float:
        v = c_float(value)
        _lib.prism_drag_float(self._handle, label.encode("utf-8"), ctypes.byref(v),
                              speed, vmin, vmax, fmt.encode())
        return v.value

    def slider_int(self, label: str, value: int, vmin: int, vmax: int) -> int:
        v = c_int32(value)
        _lib.prism_slider_int(self._handle, label.encode("utf-8"), ctypes.byref(v),
                              vmin, vmax)
        return v.value

    def slider_vertical(self, str_id: str, value: float, vmin: float, vmax: float,
                        width: float, height: float, fmt: str = "%.2f") -> float:
        v = c_float(value)
        _lib.prism_slider_vertical(self._handle, str_id.encode("utf-8"),
                                   ctypes.byref(v), vmin, vmax, width, height,
                                   fmt.encode())
        return v.value

    def slider_range(self, label: str, lo: float, hi: float, vmin: float, vmax: float,
                     fmt: str = "%.1f") -> tuple:
        a, b = c_float(lo), c_float(hi)
        _lib.prism_slider_range(self._handle, label.encode("utf-8"),
                                ctypes.byref(a), ctypes.byref(b), vmin, vmax,
                                fmt.encode())
        return a.value, b.value

    def spinner(self, str_id: str = "##spin", radius: float = 10.0,
                thickness: float = 3.0) -> None:
        _lib.prism_spinner(self._handle, str_id.encode("utf-8"), radius, thickness)

    def label_sep(self, text: str = "") -> None:
        _lib.prism_label_separator(self._handle, text.encode("utf-8"))

    def button_variant(self, label: str, variant: int = 0,
                       width: float = 0.0, height: float = 0.0) -> bool:
        return bool(_lib.prism_button_variant(self._handle, label.encode("utf-8"),
                                              variant, width, height))

    def card_begin(self, title: str = "", width: float = 0.0,
                   height: float = 0.0) -> bool:
        return bool(_lib.prism_card_begin(self._handle, title.encode("utf-8"),
                                          width, height))

    def card_end(self) -> None:
        _lib.prism_card_end(self._handle)

    def theme_color(self, name: str, r: float, g: float, b: float,
                    a: float = 255.0) -> None:
        _lib.prism_theme_set_color(self._handle, name.encode("utf-8"), Color(r, g, b, a))

    def theme_float(self, name: str, value: float) -> None:
        _lib.prism_theme_set_float(self._handle, name.encode("utf-8"), value)

    # --- v5: menus, trees, tables ---
    def indent(self, width: float = 0.0) -> None:
        _lib.prism_indent(self._handle, width)

    def unindent(self, width: float = 0.0) -> None:
        _lib.prism_unindent(self._handle, width)

    def tree_node(self, label: str, open: bool) -> tuple:
        """Returns (visible, open).  Draw children while visible, then tree_pop()."""
        v = c_int32(1 if open else 0)
        visible = bool(_lib.prism_tree_node(self._handle, label.encode("utf-8"),
                                            ctypes.byref(v)))
        return visible, bool(v.value)

    def tree_pop(self) -> None:
        _lib.prism_tree_pop(self._handle)

    def menu_bar_begin(self) -> bool:
        return bool(_lib.prism_menu_bar_begin(self._handle))

    def menu_bar_end(self) -> None:
        _lib.prism_menu_bar_end(self._handle)

    def menu_begin(self, label: str) -> bool:
        """True while open: draw menu_item()s, then menu_end()."""
        return bool(_lib.prism_menu_begin(self._handle, label.encode("utf-8")))

    def menu_item(self, label: str, shortcut: str = "", selected: bool = False) -> bool:
        return bool(_lib.prism_menu_item(self._handle, label.encode("utf-8"),
                                         shortcut.encode("utf-8") if shortcut else None,
                                         1 if selected else 0))

    def menu_end(self) -> None:
        _lib.prism_menu_end(self._handle)

    def table_begin(self, str_id: str, headers: list) -> bool:
        arr = (c_char_p * len(headers))(*[s.encode("utf-8") for s in headers])
        return bool(_lib.prism_table_begin(self._handle, str_id.encode("utf-8"),
                                           arr, len(headers)))

    def table_next_row(self) -> bool:
        return bool(_lib.prism_table_next_row(self._handle))

    def table_next_column(self) -> bool:
        return bool(_lib.prism_table_next_column(self._handle))

    def table_end(self) -> None:
        _lib.prism_table_end(self._handle)

    def post_effect(self, name: str, strength: float = 1.0) -> None:
        """Screen-space shader pass: none|scanlines|vignette|noise|crt."""
        _lib.prism_set_post_effect(self._handle, name.encode("utf-8"), strength)

    def custom_effect_glsl(self, source: str) -> None:
        """Advanced: GLSL defining `vec4 prism_effect(vec4, vec2)`. None clears."""
        _lib.prism_set_custom_effect_glsl(
            self._handle, source.encode("utf-8") if source else None)

    def custom_effect_hlsl(self, source: str) -> None:
        """Advanced: HLSL defining `float4 prism_effect(float4, float2)` (DX11)."""
        _lib.prism_set_custom_effect_hlsl(
            self._handle, source.encode("utf-8") if source else None)

    def circle_filled(self, x: float, y: float, radius: float, color: Color) -> None:
        _lib.prism_canvas_circle_filled(self._handle, x, y, radius, color)

    def circle_outline(self, x: float, y: float, radius: float, color: Color,
                       thickness: float = 1.0) -> None:
        _lib.prism_canvas_circle(self._handle, x, y, radius, color, thickness)

    def arc(self, x: float, y: float, radius: float, angle_min: float, angle_max: float,
            color: Color, thickness: float = 2.0) -> None:
        _lib.prism_canvas_arc(self._handle, x, y, radius, angle_min, angle_max,
                              color, thickness)

    # --- output ---
    def draw_data(self) -> DrawData:
        data = DrawData()
        _lib.prism_get_draw_data(self._handle, ctypes.byref(data))
        return data

    def render(self, width: int, height: int) -> bytearray:
        """Renders the current frame with the CPU backend; returns RGBA8."""
        rgba = bytearray(width * height * 4)
        buf = (c_uint8 * len(rgba)).from_buffer(rgba)
        _check(_lib.prism_render_software(self._handle, buf, width, height, width * 4))
        return rgba


# --------------------------------------------------------------------------
# Retained-mode API
# --------------------------------------------------------------------------

class _Widget:
    def __init__(self, handle: int):
        self._handle = handle
        self._callback = None  # keep the trampoline alive

    def rect(self) -> Rect:
        return _lib.prism_widget_get_rect(self._handle)

    def set_callback(self, fn) -> None:
        self._callback = _WIDGET_CALLBACK(
            lambda widget, user: fn() if fn else None
        )
        _lib.prism_widget_set_callback(self._handle, self._callback, None)


class Label(_Widget):
    def __init__(self, text: str):
        super().__init__(_lib.prism_label_create(text.encode("utf-8")))


class Button(_Widget):
    def __init__(self, label: str, on_clicked=None):
        super().__init__(_lib.prism_button_create(label.encode("utf-8")))
        if on_clicked:
            self.set_callback(on_clicked)


class Checkbox(_Widget):
    def __init__(self, label: str, value: bool = False, on_changed=None):
        super().__init__(_lib.prism_checkbox_create(label.encode("utf-8"), 1 if value else 0))
        if on_changed:
            self.set_callback(lambda: on_changed(self.value()))

    def value(self) -> bool:
        return bool(_lib.prism_checkbox_get_value(self._handle))

    def set_value(self, value: bool) -> None:
        _lib.prism_checkbox_set_value(self._handle, 1 if value else 0)


class Slider(_Widget):
    def __init__(self, label: str, value: float, vmin: float, vmax: float, on_changed=None):
        super().__init__(_lib.prism_slider_float_create(label.encode("utf-8"), value, vmin, vmax))
        if on_changed:
            self.set_callback(lambda: on_changed(self.value()))

    def value(self) -> float:
        return _lib.prism_slider_get_value(self._handle)

    def set_value(self, value: float) -> None:
        _lib.prism_slider_set_value(self._handle, value)


class _Layout:
    def __init__(self, handle: int):
        self._handle = handle

    def add(self, widget: _Widget) -> None:
        _lib.prism_layout_add(self._handle, widget._handle)

    def set_padding(self, padding: float) -> None:
        _lib.prism_layout_set_padding(self._handle, padding)

    def set_spacing(self, spacing: float) -> None:
        _lib.prism_layout_set_spacing(self._handle, spacing)


class VLayout(_Layout):
    def __init__(self):
        super().__init__(_lib.prism_vlayout_create())


class HLayout(_Layout):
    def __init__(self):
        super().__init__(_lib.prism_hlayout_create())


class Window:
    """Retained-mode top-level window (the Python face of prism_window)."""

    def __init__(self, title: str, width: float, height: float):
        self._handle = _lib.prism_window_create(title.encode("utf-8"), width, height)

    def __del__(self):
        if getattr(self, "_handle", None):
            _lib.prism_window_destroy(self._handle)
            self._handle = None

    def set_layout(self, layout: _Layout) -> None:
        _check(_lib.prism_window_set_layout(self._handle, layout._handle))

    def handle_event(self, event: Event) -> None:
        _lib.prism_window_handle_event(self._handle, ctypes.byref(event))

    def paint(self) -> None:
        _check(_lib.prism_window_layout(self._handle))
        _check(_lib.prism_window_paint(self._handle))

    def draw_data(self) -> DrawData:
        data = DrawData()
        _lib.prism_window_get_draw_data(self._handle, ctypes.byref(data))
        return data

    def render(self, width: int, height: int) -> bytearray:
        rgba = bytearray(width * height * 4)
        buf = (c_uint8 * len(rgba)).from_buffer(rgba)
        _check(_lib.prism_window_render_software(self._handle, buf, width, height, width * 4))
        return rgba


# --------------------------------------------------------------------------
# Platform windows
# --------------------------------------------------------------------------

class PlatformWindow:
    def __init__(
        self,
        title: str = "PRISMGUI",
        width: int = 1280,
        height: int = 800,
        resizable: bool = True,
        high_dpi: bool = False,
        backend: str = "auto",
    ):
        self._handle = c_void_p()
        cfg = _WindowConfig()
        cfg.struct_size = ctypes.sizeof(_WindowConfig)
        cfg.title = title.encode()
        cfg.width = width
        cfg.height = height
        cfg.resizable = 1 if resizable else 0
        cfg.high_dpi = 1 if high_dpi else 0
        cfg.backend = backend.encode()
        _check(_lib.prism_platform_window_create(ctypes.byref(cfg), ctypes.byref(self._handle)))

    def __del__(self):
        if getattr(self, "_handle", None):
            _lib.prism_platform_window_destroy(self._handle)
            self._handle = None

    def should_close(self) -> bool:
        return bool(_lib.prism_platform_window_should_close(self._handle))

    def request_close(self) -> None:
        _lib.prism_platform_window_request_close(self._handle)

    def poll_events(self, max_events: int = 64) -> List[Event]:
        events = (Event * max_events)()
        count = _lib.prism_platform_window_poll_events(self._handle, events, max_events)
        return [events[i] for i in range(count)]

    def present(self, rgba, width: int, height: int, stride: int = 0) -> None:
        buf = (c_uint8 * len(rgba)).from_buffer_copy(bytes(rgba))
        _check(
            _lib.prism_platform_window_present(
                self._handle, buf, width, height, stride or width * 4
            )
        )

    def size(self):
        w = c_float()
        h = c_float()
        _lib.prism_platform_window_get_size(self._handle, ctypes.byref(w), ctypes.byref(h))
        return (w.value, h.value)

    def backend(self) -> str:
        return _lib.prism_platform_window_backend(self._handle).decode()

    def push_event(self, event: Event) -> None:
        _check(_lib.prism_platform_window_push_event(self._handle, ctypes.byref(event)))


class GpuDevice:
    """GPU rendering device (OpenGL 3.3 / Vulkan) for a PlatformWindow.

    Replaces the software rasterizer for presentation: call render(ctx) with
    the display list of a finished frame, then present().  Raises RuntimeError
    when no GPU API is available — fall back to Context.render() + window.present().
    """

    _APIS = {"auto": 0, "opengl": 1, "gl": 1, "vulkan": 2, "vk": 2,
             "directx11": 3, "dx11": 3, "d3d11": 3}

    def __init__(
        self,
        window: PlatformWindow,
        api: str = "auto",
        width: int = 0,
        height: int = 0,
    ):
        self._window = window  # keep alive: the device targets its surface
        self._handle = c_void_p()
        if width <= 0 or height <= 0:
            w, h = window.size()
            width, height = int(w), int(h)
        handle = _lib.prism_gpu_device_create(
            window._handle, self._APIS.get(api, 0), width, height
        )
        if not handle:
            raise RuntimeError(f"no GPU backend available (requested: {api})")
        self._handle = handle

    def backend(self) -> str:
        return _lib.prism_gpu_device_backend(self._handle).decode()

    def resize(self, width: int, height: int) -> None:
        _check(_lib.prism_gpu_device_resize(self._handle, width, height))

    def render(self, ctx: Context) -> None:
        """Renders the context's current display list into the backbuffer."""
        _check(_lib.prism_gpu_device_render(self._handle, ctx._handle))

    def present(self) -> None:
        _check(_lib.prism_gpu_device_present(self._handle))

    def close(self) -> None:
        if getattr(self, "_handle", None):
            _lib.prism_gpu_device_destroy(self._handle)
            self._handle = None

    def __del__(self):
        self.close()


# --------------------------------------------------------------------------
# One-call app runner
# --------------------------------------------------------------------------

def run(draw, title: str = "PRISMGUI", width: int = 960, height: int = 600,
        theme: str = "dark", gpu: str = "auto", dpi_scale: float = 1.0,
        fps: float = 60.0) -> None:
    """Open a window and run `draw(ui, width, height, now_seconds)`.

    The simplest possible PRISMGUI app::

        import prismgui

        def draw(ui, w, h, now):
            ui.label_sep("HELLO")
            if ui.button("quit"):
                return False          # returning False closes the window

        prismgui.run(draw, title="My tool")

    Rendering uses the best available GPU backend (DirectX 11 on Windows,
    then Vulkan, then OpenGL) and falls back to the built-in software
    rasterizer automatically.  `draw` is called every frame; return False
    to quit.
    """
    import time as _time

    win = PlatformWindow(title=title, width=width, height=height,
                         resizable=True, high_dpi=True)
    ui = Context(theme=theme, dpi_scale=dpi_scale)
    device = None
    if gpu not in ("software", "off"):
        try:
            device = GpuDevice(win, api=gpu)
        except RuntimeError:
            device = None
    t0 = _time.time()
    frame = 1.0 / fps if fps > 0 else 0.0
    while not win.should_close():
        events = win.poll_events()
        w, h = win.size()
        w, h = max(1, int(w)), max(1, int(h))
        now = _time.time() - t0
        ui.begin_frame(float(w), float(h), time_seconds=now)
        for ev in events:
            if ev.type == PRISM_EVENT_WINDOW_CLOSE:
                win.request_close()
            ui.push_event(ev)
        # Let the draw callback inspect this frame's input (keys, mouse...).
        ui.frame_events = events
        keep = draw(ui, float(w), float(h), now)
        ui.end_frame()
        if keep is False:
            break
        if device is not None:
            try:
                device.render(ui)
                device.present()
            except RuntimeError as exc:
                # A GPU pipeline failure must not kill the app: fall back to
                # the software rasterizer for the rest of the session.
                print(f"[prismgui] gpu render failed ({exc}); "
                      f"falling back to software")
                try:
                    device.close()
                except Exception:
                    pass
                device = None
                win.present(bytes(ui.render(w, h)), w, h)
        else:
            win.present(bytes(ui.render(w, h)), w, h)
        if frame:
            _time.sleep(min(frame, 0.01))
    if device is not None:
        device.close()
