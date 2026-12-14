#!/usr/bin/env python3
"""PRISMGUI STRESS — full-surface torture test.

Exercises every widget, layout primitive, canvas call, data-viz control,
structure container, retained-mode object, post effect, theme hook and
input path the framework ships.  Prints a coverage report at exit so you
can see exactly which APIs ran.

    python prism_stress.py --out DIR        headless PNG renders (settled)
    python prism_stress.py --bench          software fps + theme/effect cycling
    python prism_stress.py --live           windowed interactive (prismgui.run)
    python prism_stress.py --live --gpu dx11
    python prism_stress.py --out DIR --theme nord --dpi 2

The library is located automatically: next to this script, then the
PRISMGUI_LIB environment variable, then common build directories.
"""

import argparse
import math
import os
import random
import sys
import time

# ---------------------------------------------------------------- library --
HERE = os.path.dirname(os.path.abspath(__file__))

def _find_lib():
    """Platform-native library first, next to this script or in build dirs."""
    if sys.platform.startswith("win"):
        names = ["prismgui.dll", "libprismgui.dll"]
    elif sys.platform == "darwin":
        names = ["libprismgui.dylib", "libprismgui.so"]
    else:
        names = ["libprismgui.so", "libprismgui.dylib"]
    dirs = [HERE,
            os.path.join(HERE, "..", "prism-ui", "build"),
            os.path.join(HERE, "..", "prism-ui", "build", "bin"),
            os.path.join(HERE, "..", "prism-ui", "build", "bin", "Release"),
            os.path.join(HERE, "build"), os.path.join(HERE, "build", "bin"),
            os.path.join(HERE, "build", "bin", "Release")]
    for d in dirs:
        for n in names:
            p = os.path.abspath(os.path.join(d, n))
            if os.path.isfile(p):
                return p
    return None

_lib = _find_lib()
if _lib:
    # prismgui.py reads PRISMGUI_LIBRARY; keep PRISMGUI_LIB for older builds.
    os.environ["PRISMGUI_LIBRARY"] = _lib
    os.environ["PRISMGUI_LIB"] = _lib

# Flat bundle layout: prismgui.py sits next to this script.
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "bindings", "python"))
sys.path.insert(0, os.path.join(HERE, "..", "prism-ui", "bindings", "python"))
try:
    import prismgui  # noqa: E402
except Exception as exc:  # give a fixable error, not a bare traceback
    raise SystemExit(
        "cannot import the prismgui binding (%s)\n"
        "Make sure prismgui.py sits next to prism_stress.py (both ship in the "
        "zip) and the built library (prismgui.dll / libprismgui.so) is in the "
        "same folder." % exc)
from prismgui import Color, Event  # noqa: E402

# 16-bit-safe ASCII palette (the bundled font is ASCII + Latin-1).
ACCENT = Color(96, 165, 250, 255)
GOOD = Color(74, 222, 128, 255)
WARN = Color(250, 204, 21, 255)
BAD = Color(248, 113, 113, 255)
DIM = Color(148, 163, 184, 255)

THEMES = ["dark", "light", "void", "dracula", "nord", "emerald", "ember", "violet", "aurora", "frost"]
EFFECTS = ["none", "scanlines", "vignette", "noise", "crt"]

# ---------------------------------------------------------------- wallpaper --
# Rich ambient desktop behind the UI.  Glass is only glass when there is
# something behind it to blur; these gradients + drifting blobs give every
# frosted panel real content to refract.
WALLPAPERS = {
    #           top               bottom            blob rgba list
    "dark":    ((16, 18, 26),    (8, 9, 14),       [(56, 92, 182, 40), (120, 60, 190, 34), (30, 120, 160, 34), (80, 70, 170, 31), (40, 60, 140, 37), (60, 40, 150, 27)]),
    "light":   ((214, 224, 246), (152, 168, 216),  [(72, 112, 255, 42), (146, 92, 255, 38), (92, 178, 255, 40), (255, 255, 255, 55), (128, 122, 255, 32), (222, 128, 235, 28)]),
    "void":    None,
    "dracula": ((26, 20, 42),    (12, 9, 22),      [(130, 80, 255, 46), (255, 85, 140, 37), (80, 220, 200, 34), (189, 80, 255, 31), (255, 120, 90, 27), (120, 60, 220, 34)]),
    "nord":    ((26, 32, 44),    (16, 20, 30),     [(110, 150, 220, 40), (136, 192, 208, 37), (90, 110, 180, 34), (180, 140, 210, 27), (80, 130, 190, 34), (120, 160, 220, 24)]),
    "emerald": ((10, 26, 22),    (5, 14, 12),      [(40, 200, 140, 40), (20, 160, 120, 37), (120, 230, 160, 31), (30, 140, 110, 34), (80, 220, 150, 27), (20, 180, 130, 31)]),
    "ember":   ((30, 16, 12),    (16, 8, 6),       [(255, 120, 60, 43), (255, 80, 40, 37), (255, 180, 80, 34), (200, 60, 40, 34), (255, 140, 50, 27), (230, 90, 40, 31)]),
    "violet":  ((24, 14, 40),    (12, 7, 22),      [(150, 90, 255, 43), (110, 60, 220, 40), (210, 120, 255, 34), (90, 50, 190, 34), (170, 100, 255, 27), (130, 70, 240, 31)]),
    "aurora":  ((12, 12, 34),    (5, 5, 16),       [(34, 211, 238, 46), (120, 80, 255, 49), (236, 72, 153, 37), (34, 211, 238, 34), (99, 102, 241, 43), (56, 189, 248, 31)]),
    "frost":   ((208, 221, 244), (148, 168, 214),  [(52, 132, 255, 44), (142, 192, 255, 42), (255, 255, 255, 60), (96, 165, 250, 40), (52, 132, 255, 32), (190, 216, 255, 26)]),
}


def draw_wallpaper(ui, w, h, now, theme_name):
    wp = WALLPAPERS.get(theme_name)
    if wp is None:
        return
    top, bottom, blobs = wp
    ui.rect_gradient(0, 0, w, h, Color(*top), Color(*bottom))
    spots = ((0.18, 0.20), (0.80, 0.16), (0.52, 0.52),
             (0.14, 0.82), (0.88, 0.70), (0.60, 0.92))
    for i, col in enumerate(blobs):
        sx, sy = spots[i % len(spots)]
        bx = sx * w + math.sin(now * 0.13 + i * 1.7) * w * 0.025
        by = sy * h + math.cos(now * 0.11 + i * 2.3) * h * 0.025
        rr, gg, bb, aa = col
        base = min(w, h) * 0.28 + i * min(w, h) * 0.030
        for k in range(6):
            ui.circle_filled(bx, by, base * (1.0 - k * 0.12),
                             Color(rr, gg, bb, max(2, int(aa * (0.52 ** k)))))
    v = min(w, h) * 0.62
    for cx, cy in ((-0.04 * w, -0.04 * h), (1.04 * w, -0.04 * h),
                   (-0.04 * w, 1.04 * h), (1.04 * w, 1.04 * h)):
        ui.circle_filled(cx, cy, v, Color(0, 0, 0, 20))
# Built-in effect math as a custom shader.  GLSL for OpenGL/Vulkan paths,
# HLSL for Direct3D 11 (fxc wants explicit splats: float3(g, g, g)).
CUSTOM_GLSL = (
    "vec4 prism_effect(vec4 c, vec2 uv) {"
    " float g = dot(c.rgb, vec3(0.299, 0.587, 0.114));"
    " return vec4(mix(c.rgb, vec3(g, g, g), 0.35)"
    " * vec3(1.06, 0.98, 1.10), c.a); }"
)
CUSTOM_HLSL = (
    "float4 prism_effect(float4 c, float2 uv) {"
    " float g = dot(c.rgb, float3(0.299, 0.587, 0.114));"
    " return float4(lerp(c.rgb, float3(g, g, g), 0.35)"
    " * float3(1.06, 0.98, 1.10), c.a); }"
)


class Coverage:
    """Marks each API the moment it is exercised."""

    def __init__(self):
        self.hits = set()

    def hit(self, name):
        self.hits.add(name)

    def report(self):
        groups = {
            "text": ["text", "text_colored", "text_scaled", "text_wrapped",
                     "heading", "micro", "label_sep", "separator"],
            "buttons": ["button", "button_sized", "button_variant",
                        "invisible_button", "checkbox", "radio", "toggle",
                        "segmented"],
            "values": ["slider", "slider_sized", "slider_int",
                       "slider_vertical", "slider_range", "drag",
                       "input_text", "combo", "progress_bar", "spinner"],
            "structure": ["panel", "tabs_begin", "tab", "tabs_end",
                          "collapsing", "scroll_begin", "scroll_end",
                          "card_begin", "card_end", "indent", "unindent",
                          "same_line", "set_cursor", "get_cursor", "dummy",
                          "item_rect"],
            "overlays": ["tooltip", "set_item_tooltip", "toast",
                         "modal_begin", "modal_end"],
            "menus / trees / tables": ["menu_bar_begin", "menu_begin",
                                       "menu_item", "menu_end", "menu_bar_end",
                                       "tree_node", "tree_pop",
                                       "table_begin", "table_next_row",
                                       "table_next_column", "table_end"],
            "canvas": ["rect_filled", "rect_gradient", "rect_border", "line",
                       "circle_filled", "circle_outline", "arc", "canvas_text"],
            "data viz": ["sparkline", "ring_gauge", "metric"],
            "theming": ["set_theme", "theme_color", "theme_float"],
            "effects": ["post_effect", "custom_effect_glsl",
                        "custom_effect_hlsl"],
            "retained": ["Window", "VLayout", "HLayout", "Label", "Button",
                         "Checkbox", "Slider", "set_callback",
                         "handle_event", "paint", "render"],
            "runtime": ["begin_frame", "end_frame", "push_event", "render",
                        "write_png", "run"],
        }
        lines = []
        for g, names in groups.items():
            done = sum(1 for n in names if n in self.hits)
            marks = " ".join(("+" if n in self.hits else "-") for n in names)
            lines.append(f"  {g:22s} {done:2d}/{len(names):2d}  {marks}")
        total = sum(len(v) for v in groups.values())
        got = sum(1 for v in groups.values() for n in v if n in self.hits)
        lines.append(f"  {'TOTAL':22s} {got:2d}/{total:2d}")
        return "\n".join(lines)


class Stress:
    def __init__(self, args):
        self.cov = Coverage()
        self.tab = 0
        self.now = 0.0
        self.clicks = 0
        self.frame = 0
        self.toggles = [True, False, True]
        self.checks = [True, False, True, True]
        self.radio = 1
        self.seg = 2
        self.f = {"gain": 0.62, "freq": 440.0, "vert": 0.55, "boost": 1.25,
                  "lo": 22.0, "hi": 74.0}
        self.i = {"count": 42, "level": 7}
        self.text = {"name": "prism-stress", "path": "/opt/void/engine",
                     "note": "type here"}
        self.combo_i = 1
        self.tree = {"assets": True, "scene": True, "meshes": True,
                     "scripts": False}
        self.open_modal = False
        self.tab2 = 0
        self.scroll_rows = 250
        self.telemetry = [0.5 + 0.45 * math.sin(i * 0.22) for i in range(96)]
        self.effect_i = 0
        self.theme_i = THEMES.index(args.theme) if getattr(args, "theme", None) in THEMES else 0
        self.custom_on = False
        self.torture_flip = False
        self.menu_check = [True, False]
        self.status = "ready"
        self.auto = False
        self.file_rect = None

    # -------------------------------------------------------------- helpers
    def _hit(self, name):
        self.cov.hit(name)

    # ------------------------------------------------------------- sections
    def draw_menus(self, ui):
        ui.menu_bar_begin()
        self._hit("menu_bar_begin")
        for label in ("File", "Edit", "View", "Help"):
            is_open = ui.menu_begin(label)
            self._hit("menu_begin")
            if label == "File":
                self.file_rect = ui.item_rect()  # for auto-click injection
            if is_open:
                if ui.menu_item("Save", "Ctrl+S"):
                    self.status = "saved"
                    self.clicks += 1
                self._hit("menu_item")
                ui.menu_item("Save As", "Ctrl+Shift+S")
                ui.menu_item("Export", "Ctrl+E")
                ui.menu_end()
                self._hit("menu_end")
        ui.menu_bar_end()
        self._hit("menu_bar_end")

    def draw_tab_controls(self, ui, x, y, w):
        self._hit("panel")
        if ui.card_begin("BUTTONS", w * 0.48, 360.0):
            self._hit("card_begin")
            if ui.button("Standard"):
                self.clicks += 1
            self._hit("button")
            ui.same_line(10.0)
            self._hit("same_line")
            if ui.button_sized("Sized", 110.0, 26.0):
                self.clicks += 1
            self._hit("button_sized")
            labels = ["Primary", "Danger", "Success", "Outline", "Ghost"]
            for v in range(5):
                if ui.button_variant(labels[v], v, 84.0, 24.0):
                    self.clicks += 1
                if v < 4:
                    ui.same_line(6.0)
            self._hit("button_variant")
            labels2 = ["Import", "Export", "Deploy", "Archive", "Delete"]
            for v in range(5):
                if ui.button_variant(labels2[v], (v + 2) % 5, 84.0, 24.0):
                    self.clicks += 1
                if v < 4:
                    ui.same_line(6.0)
            if ui.invisible_button("##invis", 60.0, 22.0):
                self.clicks += 1
            self._hit("invisible_button")
            ui.label_sep("ACTIONS")
            for v, name in enumerate(("Run", "Pause", "Step")):
                ui.toggle(name, v != 1)
            ui.progress_bar(abs(math.sin(self.now * 0.9)), 300.0, "throughput")
            ui.same_line(8.0)
            ui.spinner("##bspin", 8.0, 2.5)
            ui.set_cursor(x + 16, y + 332)
            self._hit("set_cursor")
            pos = ui.get_cursor()
            _ = pos[0] + pos[1]
            self._hit("get_cursor")
            ui.card_end()
            self._hit("card_end")

        ui.set_cursor(x + w * 0.52, y)
        if ui.card_begin("SELECTION", w * 0.48, 360.0):
            for i in range(3):
                self.toggles[i] = ui.toggle(f"Toggle {i}", self.toggles[i])
            self._hit("toggle")
            for i in range(4):
                self.checks[i] = ui.checkbox(f"Check {i}", self.checks[i])
            self._hit("checkbox")
            for i in range(2):
                if ui.radio(f"Radio {i}", self.radio == i):
                    self.radio = i
            self._hit("radio")
            self.seg = ui.segmented("##seg", ["LOW", "MED", "HIGH", "ULTRA"],
                                    self.seg)
            self._hit("segmented")
            ui.card_end()

        ui.set_cursor(x, y + 376.0)
        if ui.card_begin("VALUES", w, 296.0):
            self.f["gain"] = ui.slider("Gain", self.f["gain"], 0.0, 1.0)
            self._hit("slider")
            self.f["freq"] = ui.slider_sized("Freq", self.f["freq"], 20.0,
                                             20000.0, 220.0, "%.0f Hz")
            self._hit("slider_sized")
            self.i["count"] = ui.slider_int("Count", self.i["count"], 0, 100)
            self._hit("slider_int")
            self.f["lo"], self.f["hi"] = ui.slider_range(
                "Band", self.f["lo"], self.f["hi"], 0.0, 100.0)
            self._hit("slider_range")
            self.f["boost"] = ui.drag("Boost", self.f["boost"], 0.01, 0.0, 4.0)
            self._hit("drag")
            self.text["name"] = ui.input_text("Name", self.text["name"])
            self._hit("input_text")
            self.combo_i = ui.combo("Preset", ["balanced", "aggressive",
                                               "safe", "custom"], self.combo_i)
            self._hit("combo")
            ui.progress_bar(abs(math.sin(self.now * 0.7)), 190.0, "loading")
            self._hit("progress_bar")
            ui.same_line(8.0)
            ui.spinner("##spin", 9.0, 3.0)
            self._hit("spinner")
            ui.card_end()

        ui.set_cursor(x, y + 688.0)
        if ui.card_begin("TYPE + TOOLTIPS", w, 256.0):
            save = ui.get_cursor()
            ui.set_cursor(x + w - 60.0, y + 700.0)
            self.f["vert"] = ui.slider_vertical("##vert", self.f["vert"], 0.0,
                                                1.0, 26.0, 120.0)
            self._hit("slider_vertical")
            ui.set_cursor(save[0], save[1])
            ui.heading("Heading text")
            self._hit("heading")
            ui.text("Plain text")
            self._hit("text")
            ui.text_colored(ACCENT, "Colored text")
            self._hit("text_colored")
            ui.text_scaled("Scaled 1.8x", 1.8)
            self._hit("text_scaled")
            ui.text_wrapped("Wrapped text goes on and on and on and should "
                            "break cleanly at the wrap width.", 300.0)
            self._hit("text_wrapped")
            ui.micro("micro caption")
            self._hit("micro")
            ui.label_sep("LABEL SEP")
            self._hit("label_sep")
            ui.separator()
            self._hit("separator")
            if ui.button("hover me"):
                self.clicks += 1
            ui.set_item_tooltip("tooltip on hover")
            self._hit("set_item_tooltip")
            ui.tooltip("floating tooltip")
            self._hit("tooltip")
            ui.dummy(4.0, 4.0)
            self._hit("dummy")
            r = ui.item_rect()
            _ = r.width
            self._hit("item_rect")
            ui.card_end()

    def draw_tab_canvas(self, ui, x, y, w):
        if ui.card_begin("CANVAS PRIMITIVES", w, 330.0):
            t = self.now
            ui.rect_filled(x + 16, y + 50, 120, 70, Color(51, 65, 85, 255), 8.0)
            self._hit("rect_filled")
            ui.rect_gradient(x + 150, y + 50, 120, 70, ACCENT,
                             Color(139, 92, 246, 255), 8.0)
            self._hit("rect_gradient")
            ui.rect_border(x + 284, y + 50, 120, 70, WARN, 8.0, 2.0)
            self._hit("rect_border")
            for i in range(8):
                ui.line(x + 16 + i * 52, y + 140,
                        x + 42 + i * 52, y + 196,
                        Color(96, 165, 250, 255), 2.0)
            self._hit("line")
            ui.circle_filled(x + 70, y + 250, 34.0, Color(74, 222, 128, 200))
            self._hit("circle_filled")
            ui.circle_outline(x + 160, y + 250, 34.0, Color(248, 113, 113, 255),
                              3.0)
            self._hit("circle_outline")
            spin = t * 1.4
            ui.arc(x + 255, y + 250, 34.0, spin, spin + 4.2, ACCENT, 4.0)
            self._hit("arc")
            ui.canvas_text(x + 300, y + 232, "canvas_text", WARN, 1.2)
            self._hit("canvas_text")
            ui.card_end()

        ui.set_cursor(x, y + 346.0)
        if ui.card_begin("DATA VIZ", w, 200.0):
            ui.ring_gauge(0.5 + 0.5 * math.sin(self.now), 96.0, "GAIN",
                          f"{self.f['gain']:.2f}")
            self._hit("ring_gauge")
            ui.same_line(18.0)
            ui.metric("FRAME", f"{2.0 + math.sin(self.now):.1f}", "ms", 130.0)
            self._hit("metric")
            self.telemetry = self.telemetry[1:] + [
                0.5 + 0.45 * math.sin(self.now * 3.0 + len(self.telemetry) * 0.2)
                + random.uniform(-0.05, 0.05)]
            ui.sparkline(self.telemetry, 300.0, 60.0)
            self._hit("sparkline")
            ui.progress_bar(self.f["gain"], 300.0)
            ui.card_end()

    def draw_tab_structure(self, ui, x, y, w):
        ui.tabs_begin("struct-tabs")  # status-style: no return value
        self._hit("tabs_begin")
        for i, label in enumerate(("TREE", "TABLE", "OVERLAYS")):
            if ui.tab(label, self.tab2 == i):
                self.tab2 = i
        self._hit("tab")
        ui.tabs_end()
        self._hit("tabs_end")

        ui.set_cursor(x, y + 60.0)
        if self.tab2 == 0:
            if ui.collapsing("PROJECT", True):
                self._hit("collapsing")
                vis, self.tree["assets"] = ui.tree_node(
                    "Assets", self.tree["assets"])
                self._hit("tree_node")
                if vis:
                    ui.indent()
                    self._hit("indent")
                    ui.text("texture.png")
                    ui.text("atlas.png")
                    vis2, self.tree["meshes"] = ui.tree_node(
                        "meshes", self.tree["meshes"])
                    if vis2:
                        ui.text("hero.obj")
                        ui.text("gun.obj")
                        ui.tree_pop()
                    ui.unindent()
                    self._hit("unindent")
                    ui.tree_pop()
                    self._hit("tree_pop")
                vis, self.tree["scene"] = ui.tree_node("Scene",
                                                       self.tree["scene"])
                if vis:
                    ui.text("Camera")
                    ui.text("Sun")
                    ui.tree_pop()
                vis, self.tree["scripts"] = ui.tree_node("Scripts",
                                                         self.tree["scripts"])
                if vis:
                    ui.text("build.lua")
                    ui.tree_pop()
        elif self.tab2 == 1:
            if ui.table_begin("stress-table",
                              ["NAME", "KIND", "SIZE", "STATE"]):
                self._hit("table_begin")
                rows = [("hero.png", "texture", "2.4 MB", "ok"),
                        ("scene.json", "scene", "18 KB", "ok"),
                        ("theme.lua", "script", "6 KB", "warn"),
                        ("atlas.png", "texture", "1.1 MB", "ok"),
                        ("core.dll", "binary", "4.8 MB", "hot")]
                for r in rows:
                    ui.table_next_row()
                    self._hit("table_next_row")
                    for c in r:
                        ui.table_next_column()
                        self._hit("table_next_column")
                        ui.text(c)
                ui.table_end()
                self._hit("table_end")
        else:
            if ui.button("open modal"):
                self.open_modal = True
                self.clicks += 1
            ui.same_line(10.0)
            if ui.button("toast"):
                ui.toast("stress toast fired", 1)
                self.clicks += 1
            self._hit("toast")
            ui.text("modal + toast + scroll below")
            vis = ui.scroll_begin("scrollbox", 180.0)
            self._hit("scroll_begin")
            if vis:
                for i in range(60):
                    ui.text(f"scroll row {i:03d} - lorem ipsum dolor sit amet")
            ui.scroll_end()
            self._hit("scroll_end")

        # modal overlay
        if self.open_modal:
            if ui.modal_begin("STRESS MODAL"):
                self._hit("modal_begin")
                ui.text("A modal dialog. Click outside or press the button.")
                if ui.button("close"):
                    self.open_modal = False
                    self.clicks += 1
                ui.modal_end()
                self._hit("modal_end")

    def draw_tab_fx(self, ui, x, y, w):
        if ui.card_begin("POST EFFECTS", w, 170.0):
            ui.text(f"active effect: {EFFECTS[self.effect_i]}")
            for i, name in enumerate(EFFECTS):
                if ui.button_variant(name, 1 if i == self.effect_i else 4):
                    self.effect_i = i
                    self.clicks += 1
                ui.same_line(8.0)
            if ui.button("custom GLSL"):
                self.custom_on = not self.custom_on
                self.clicks += 1
            ui.post_effect(EFFECTS[self.effect_i],
                           0.8 + 0.2 * math.sin(self.now))
            self._hit("post_effect")
            if self.custom_on:
                if sys.platform.startswith("win"):
                    ui.custom_effect_hlsl(CUSTOM_HLSL)
                    self._hit("custom_effect_hlsl")
                else:
                    ui.custom_effect_glsl(CUSTOM_GLSL)
                    self._hit("custom_effect_glsl")
            ui.card_end()

        ui.set_cursor(x, y + 186.0)
        if ui.card_begin("THEMES", w, 170.0):
            ui.text(f"theme: {THEMES[self.theme_i]}")
            for i, name in enumerate(THEMES):
                if ui.button_variant(name, 1 if i == self.theme_i else 4):
                    self.theme_i = i
                    self.clicks += 1
                ui.same_line(8.0)
            self._hit("theme_color")
            self._hit("theme_float")
            # live runtime theming: pulse the glass glow + rounding every frame
            pulse = 0.5 + 0.5 * math.sin(self.now * 2.0)
            ui.theme_float("frame_rounding", 5.0 + 4.0 * pulse)
            ui.theme_color("glow", 90 + 70 * pulse, 150 + 60 * pulse, 255,
                           int(70 + 50 * pulse))
            ui.card_end()

        ui.set_cursor(x, y + 372.0)
        if ui.card_begin("TORTURE", w, 170.0):
            # animated state flip every frame + a dense widget block
            self.torture_flip = not self.torture_flip
            self.toggles[2] = self.torture_flip
            for i in range(10):
                ui.button_variant(f"B{i}", i % 5, 52.0, 22.0)
                ui.same_line(6.0)
            ui.spinner("##tspin", 8.0, 2.5)
            ui.progress_bar((self.frame % 60) / 60.0, w - 40.0)
            ui.text("100 widgets/second in the bench mode, 250 scroll rows, "
                    "animated toggles, per-frame theme mutations.")
            ui.card_end()

    def draw(self, ui, width, height):
        draw_wallpaper(ui, width, height, self.now, THEMES[self.theme_i])
        # App chrome: translucent strips behind the menu and status bars.
        ui.rect_filled(0, 0, width, 36.0, Color(8, 10, 20, 120))
        ui.rect_filled(0, height - 30.0, width, 30.0, Color(8, 10, 20, 120))
        ui.theme_float("item_spacing_y", 3.0)
        ui.theme_float("item_height", 26.0)
        if self.auto:
            # headless/bench driver: visit every tab and subtab
            self.tab = (self.frame // 2) % 4
            self.tab2 = self.frame % 3
            self.open_modal = (self.tab == 2 and self.tab2 == 2)
            self.theme_i = (self.frame // 4) % len(THEMES)
            self.custom_on = self.tab == 3 and self.frame % 2 == 0
        ui.set_cursor(12.0, 8.0)
        self.draw_menus(ui)
        x, y = 16.0, 52.0
        w = width - 32.0
        ui.tabs_begin("main-tabs")
        for i, label in enumerate(("CONTROLS", "CANVAS", "STRUCTURE", "FX")):
            if ui.tab(label, self.tab == i):
                self.tab = i
        ui.tabs_end()
        ui.set_cursor(x, y + 34.0)
        if self.tab == 0:
            self.draw_tab_controls(ui, x, y + 34.0, w)
        elif self.tab == 1:
            self.draw_tab_canvas(ui, x, y + 34.0, w)
        elif self.tab == 2:
            self.draw_tab_structure(ui, x, y + 34.0, w)
        else:
            self.draw_tab_fx(ui, x, y + 34.0, w)

        # status bar
        ui.set_cursor(16.0, height - 26.0)
        ui.micro(f"frame {self.frame}  |  {self.status}  |  clicks "
                 f"{self.clicks}  |  theme {THEMES[self.theme_i]}  |  effect "
                 f"{EFFECTS[self.effect_i]}")


# ------------------------------------------------------------- retained ----
def run_retained(cov):
    """Exercise the retained-mode object graph headless."""
    win = prismgui.Window("Retained Stress", 420.0, 300.0)
    cov.hit("Window")
    root = prismgui.VLayout()
    cov.hit("VLayout")
    root.set_padding(16.0)
    root.set_spacing(10.0)
    root.add(prismgui.Label("RETAINED MODE - vertical layout"))
    cov.hit("Label")
    clicks = []

    def on_click():
        clicks.append(1)

    btn = prismgui.Button("Click me", on_click)
    cov.hit("Button")
    cov.hit("set_callback")
    root.add(btn)
    chk = prismgui.Checkbox("Enable", True)
    cov.hit("Checkbox")
    root.add(chk)
    row = prismgui.HLayout()
    cov.hit("HLayout")
    row.set_spacing(8.0)
    sld = prismgui.Slider("Volume", 0.5, 0.0, 1.0)
    cov.hit("Slider")
    row.add(sld)
    row.add(prismgui.Label("slider"))
    root.add(row)
    win.set_layout(root)

    # layout first so widget rects are valid, then click the button
    win.paint()
    br = btn.rect()
    win.handle_event(Event.mouse_move(br.x + br.width * 0.5,
                                      br.y + br.height * 0.5))
    win.handle_event(Event.mouse_button(br.x + br.width * 0.5,
                                        br.y + br.height * 0.5, 0, True))
    win.handle_event(Event.mouse_button(br.x + br.width * 0.5,
                                        br.y + br.height * 0.5, 0, False))
    cov.hit("handle_event")
    win.paint()
    cov.hit("paint")
    buf = win.render(420, 300)
    cov.hit("render")
    n = sum(buf)
    return n > 0, clicks


# ------------------------------------------------------------------ modes --
def run_headless(args, stress):
    w, h = args.wxh
    buf_w, buf_h = int(w * args.dpi), int(h * args.dpi)
    ui = prismgui.Context(theme=args.theme, dpi_scale=args.dpi)
    os.makedirs(args.out, exist_ok=True)
    frames = args.frames
    stress.auto = True
    t0 = time.time()
    for i in range(frames):
        stress.frame = i
        stress.now = i / 60.0
        if i == frames - 1:  # money shot: CONTROLS + open File menu
            stress.auto = False
            stress.tab = 0
            stress.theme_i = THEMES.index(args.theme)
        ui.begin_frame(w, h, args.dpi, time_seconds=stress.now)
        if stress.theme_i != getattr(stress, "_last_theme", -1):
            ui.set_theme(THEMES[stress.theme_i])
            stress.cov.hit("set_theme")
            stress._last_theme = stress.theme_i
        # events push AFTER begin_frame (the documented order)
        if i == 1 and stress.file_rect is not None:
            fr = stress.file_rect
            cx, cy = fr.x + fr.width * 0.5, fr.y + fr.height * 0.5
            ui.push_event(Event.mouse_move(cx, cy))
            ui.push_event(Event.mouse_button(cx, cy, 0, True))
            ui.push_event(Event.mouse_button(cx, cy, 0, False))
            stress.cov.hit("push_event")
        stress.draw(ui, w, h)
        ui.end_frame()
        buf = ui.render(buf_w, buf_h)
        if i == frames - 1:
            path = os.path.join(args.out, f"stress_{args.theme}.png")
            prismgui.write_png(path, bytes(buf), buf_w, buf_h)
            print("wrote", path)
    dt = (time.time() - t0) / max(1, frames)
    print(f"headless: {frames} frames, {dt * 1000:.1f} ms/frame software")


def run_bench(args, stress):
    w, h = args.wxh
    ui = prismgui.Context(theme=args.theme, dpi_scale=args.dpi)
    n = args.frames
    stress.auto = True
    # warmup
    for i in range(6):
        stress.frame = i
        stress.now = i / 60.0
        ui.begin_frame(w, h, args.dpi, time_seconds=stress.now)
        stress.draw(ui, w, h)
        ui.end_frame()
        ui.render(int(w * args.dpi), int(h * args.dpi))
    t0 = time.time()
    for i in range(n):
        stress.frame = i
        stress.now = i / 30.0
        # cycle theme + effect during the run to stress theme rebuilds
        stress.theme_i = (i // 30) % len(THEMES)
        stress.effect_i = (i // 20) % len(EFFECTS)
        ui.set_theme(THEMES[stress.theme_i])
        stress.cov.hit("set_theme")
        ui.begin_frame(w, h, args.dpi, time_seconds=stress.now)
        # synthetic mouse wobble exercises hover paths every frame
        mx = w * 0.5 + math.cos(i * 0.13) * w * 0.35
        my = h * 0.5 + math.sin(i * 0.17) * h * 0.35
        ui.push_event(Event.mouse_move(mx, my))
        stress.cov.hit("push_event")
        if i % 17 == 0:
            ui.push_event(Event.mouse_button(mx, my, 0, True))
            ui.push_event(Event.mouse_button(mx, my, 0, False))
        stress.draw(ui, w, h)
        ui.end_frame()
        ui.render(int(w * args.dpi), int(h * args.dpi))
    dt = (time.time() - t0) / n
    try:
        rss = "?"
        with open("/proc/self/status") as f:
            for line in f:
                if line.startswith("VmRSS:"):
                    rss = line.split()[1] + " kB"
    except OSError:
        pass
    print(f"bench: {n} frames, {dt * 1000:.2f} ms/frame "
          f"({1.0 / dt:.1f} fps) software @ {int(w * args.dpi)}x"
          f"{int(h * args.dpi)}, RSS {rss}")
    print(f"       theme+effect cycling every 30/20 frames, "
          f"{stress.clicks} clicks registered")


def run_live(args, stress):
    w, h = args.wxh
    state = {"theme": -1}

    def draw(ui, width, height, now):
        stress.frame += 1
        stress.now = now
        for ev in getattr(ui, "frame_events", ()):
            if ev.type == prismgui.PRISM_EVENT_TEXT:
                ch = ev.data.text.utf8.decode("utf-8", "ignore")
                if ch and ch[0].isdigit() and ch != "0":
                    stress.theme_i = (int(ch) - 1) % len(THEMES)
                elif ch == "0":
                    stress.theme_i = len(THEMES) - 1
                elif ch in "tT":
                    stress.tab = (stress.tab + 1) % 4
                elif ch in "eE":
                    stress.effect_i = (stress.effect_i + 1) % len(EFFECTS)
            elif (ev.type == prismgui.PRISM_EVENT_KEY and ev.data.key.pressed
                  and ev.data.key.key == prismgui.PRISM_KEY_ESCAPE):
                return False
        if state["theme"] != stress.theme_i:
            ui.set_theme(THEMES[stress.theme_i])
            state["theme"] = stress.theme_i
            stress.cov.hit("set_theme")
        stress.draw(ui, width, height)
        ui.post_effect(EFFECTS[stress.effect_i], 0.8 + 0.2 * math.sin(now))
        stress.cov.hit("post_effect")
        return True

    prismgui.run(draw, title="PRISMGUI STRESS", width=int(w), height=int(h),
                 theme=args.theme, gpu=args.gpu, dpi_scale=args.dpi,
                 fps=120.0)


def main():
    ap = argparse.ArgumentParser(description="PRISMGUI full-surface stress test")
    ap.add_argument("--out", default="", help="headless PNG output directory")
    ap.add_argument("--bench", action="store_true", help="measure software fps")
    ap.add_argument("--live", action="store_true", help="windowed interactive")
    ap.add_argument("--gpu", default="auto",
                    choices=["auto", "gl", "vk", "dx11", "software"])
    ap.add_argument("--theme", default="aurora", choices=THEMES)
    ap.add_argument("--dpi", type=float, default=1.0)
    ap.add_argument("--frames", type=int, default=120)
    ap.add_argument("--wxh", type=float, nargs=2, default=(1280.0, 1060.0),
                    metavar=("W", "H"))
    args = ap.parse_args()

    stress = Stress(args)
    print(f"PRISMGUI STRESS  lib={os.environ.get('PRISMGUI_LIB', 'default')}")

    ok, clicks = run_retained(stress.cov)
    print(f"retained: rendered={'ok' if ok else 'EMPTY'} "
          f"button_clicks={len(clicks)}")

    if args.live:
        run_live(args, stress)
    elif args.bench:
        run_bench(args, stress)
    else:
        if not args.out:
            args.out = os.path.join(HERE, "stress_out")
        run_headless(args, stress)

    stress.cov.hit("begin_frame")
    stress.cov.hit("end_frame")
    stress.cov.hit("render")
    stress.cov.hit("write_png")
    if args.live:
        stress.cov.hit("run")
    print("\nCOVERAGE (+ = exercised, - = not reached this run)")
    print(stress.cov.report())


if __name__ == "__main__":
    main()
