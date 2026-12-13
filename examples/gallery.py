#!/usr/bin/env python3
"""PRISMGUI widget gallery - the v4 control set across all built-in themes.

Renders a showcase board of every modern control (gradient buttons, pill
toggles, segmented control, drag scalar, sliders incl. vertical + range,
spinner, cards, data viz) with the built-in designer themes.

    python gallery.py --out DIR          render all themes to PNG
    python gallery.py --live --theme void
"""

import argparse
import math
import os
import random
import sys
import time

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                "..", "bindings", "python"))
import prismgui  # noqa: E402
from prismgui import Color  # noqa: E402

W, H = 1024.0, 880.0


class State:
    def __init__(self):
        self.toggle_on = True
        self.toggle_off = False
        self.ambient = True
        self.seg = 1
        self.int_val = 42
        self.gain = 0.65
        self.range_lo, self.range_hi = 22.0, 74.0
        self.vert = 0.55
        self.check = True
        self.radio_a = True
        self.radio_b = False
        self.telemetry = [random.uniform(8, 15) for _ in range(64)]
        self.view_rect = None
        self.n1, self.n2, self.n3 = True, True, False


WALLPAPERS = {
    # theme: (top, bottom, blob colors as 0xRRGGBB)
    "dark":    ((16, 18, 30), (10, 12, 22), [0x2b4a8f, 0x6d3fa0, 0x1d6e8f, 0x35407a]),
    "light":   ((214, 224, 242), (188, 202, 228), [0x7aa5f5, 0xa78bfa, 0x5ec8e8, 0x8fa8e8]),
    "dracula": ((28, 22, 44), (18, 14, 30), [0x8b5cf6, 0xec4899, 0x3b82f6, 0x6d28d9]),
    "nord":    ((32, 40, 56), (22, 28, 40), [0x5e81ac, 0x88c0d0, 0x81a1c1, 0x5d7aa8]),
    "emerald": ((12, 30, 28), (8, 20, 20), [0x10b981, 0x0ea5a4, 0x22c55e, 0x14866f]),
    "ember":   ((36, 20, 18), (22, 12, 12), [0xf97316, 0xef4444, 0xf59e0b, 0xb45309]),
    "violet":  ((26, 20, 48), (16, 12, 32), [0x8b5cf6, 0xd946ef, 0x6366f1, 0x4c1d95]),
    "aurora":  ((16, 12, 42), (8, 8, 24), [0x22d3ee, 0xa78bfa, 0xf472b6, 0x3b82f6]),
    "frost":   ((222, 232, 248), (196, 210, 234), [0x60a5fa, 0xa78bfa, 0x22d3ee, 0x93c5fd]),
}


def draw_wallpaper(ui, theme_name):
    wp = WALLPAPERS.get(theme_name)
    if wp is None or theme_name == "void":
        return
    top, bottom, blobs = wp
    ui.rect_gradient(0, 0, W, H, Color(*top), Color(*bottom))
    # Soft aurora blobs: concentric translucent discs read as glow.
    spots = [(0.14, 0.18, 300), (0.88, 0.12, 260), (0.72, 0.88, 360),
             (0.22, 0.80, 280), (0.52, 0.45, 420)]
    for i, (fx, fy, r0) in enumerate(spots):
        c = blobs[i % len(blobs)]
        rr, gg, bb = (c >> 16) & 255, (c >> 8) & 255, c & 255
        for k in range(4):
            t = k / 4.0
            ui.circle_filled(W * fx, H * fy, r0 * (1.0 - t * 0.55),
                             Color(rr, gg, bb, 26 - k * 5))


def draw_board(ui, st, now, theme_name):
    draw_wallpaper(ui, theme_name)
    # Title block
    ui.label_sep("PRISMGUI  /  WIDGET GALLERY")
    ui.set_cursor(28, 62)
    ui.text_scaled(f"Controls - {theme_name}", 1.9)
    ui.set_cursor(28, 112)
    ui.text("Gradient buttons, pill toggles, segmented controls, drag scalars,")
    ui.set_cursor(28, 132)
    ui.text("sliders, spinners, cards and live data - all themed at runtime.")

    # ── Row 1: buttons + toggles ──
    y = 176.0
    ui.set_cursor(28, y)
    if ui.card_begin("BUTTONS", 300.0, 210.0):
        ui.set_cursor(46, y + 56)
        ui.button_variant("Primary", 1)
        ui.same_line(10.0)
        ui.button_variant("Danger", 2)
        ui.set_cursor(46, y + 96)
        ui.button_variant("Success", 3)
        ui.same_line(10.0)
        ui.button_variant("Outline", 4)
        ui.set_cursor(46, y + 136)
        ui.button("Standard")
        ui.same_line(10.0)
        ui.spinner("##load", 10.0, 3.0)
        ui.card_end()

    ui.set_cursor(352, y)
    if ui.card_begin("TOGGLES", 300.0, 210.0):
        ui.set_cursor(370, y + 52)
        st.ambient = ui.toggle("AMBIENT", st.ambient)
        ui.set_cursor(370, y + 88)
        st.toggle_on = ui.toggle("Motion", st.toggle_on)
        ui.set_cursor(370, y + 124)
        st.toggle_off = ui.toggle("Bloom", st.toggle_off)
        ui.set_cursor(370, y + 160)
        st.check = ui.checkbox("Safety rails", st.check)
        ui.card_end()

    ui.set_cursor(676, y)
    if ui.card_begin("SEGMENTED", 320.0, 210.0):
        ui.set_cursor(694, y + 56)
        st.seg = ui.segmented("##seg", ["LOW", "MED", "HIGH", "ULTRA"], st.seg)
        ui.set_cursor(694, y + 100)
        st.radio_a = ui.radio("Balanced", st.radio_a)
        ui.set_cursor(694, y + 132)
        st.radio_b = ui.radio("Aggressive", st.radio_b)
        ui.set_cursor(694, y + 166)
        ui.label_sep("RISK")
        ui.card_end()

    # ── Row 2: sliders ──
    y2 = 412.0
    ui.set_cursor(28, y2)
    if ui.card_begin("SLIDERS & DRAG", 460.0, 230.0):
        ui.set_cursor(46, y2 + 54)
        st.gain = ui.slider_sized("Gain", st.gain, 0.0, 1.0, 300.0)
        ui.set_cursor(46, y2 + 92)
        st.int_val = ui.slider_int("Count", st.int_val, 0, 100)
        ui.set_cursor(46, y2 + 130)
        st.range_lo, st.range_hi = ui.slider_range(
            "Band", st.range_lo, st.range_hi, 0.0, 100.0)
        ui.set_cursor(46, y2 + 168)
        st.gain = ui.drag("Boost", st.gain, 0.002, 0.0, 1.0)
        ui.set_cursor(360, y2 + 56)
        st.vert = ui.slider_vertical("##vert", st.vert, 0.0, 1.0, 30.0, 140.0)
        ui.set_cursor(412, y2 + 60)
        ui.text("vertical")
        ui.set_cursor(412, y2 + 84)
        ui.text(f"{st.vert:.2f}")
        ui.card_end()

    ui.set_cursor(512, y2)
    if ui.card_begin("DATA", 484.0, 230.0):
        ui.set_cursor(530, y2 + 52)
        ui.ring_gauge(min(1.0, st.gain), 88.0, f"{st.gain * 100:.0f}", "LOAD")
        ui.set_cursor(650, y2 + 52)
        ui.metric("FRAME", "4.2", "ms", 160.0)
        ui.set_cursor(650, y2 + 130)
        ui.sparkline(st.telemetry, width=200.0, height=52.0)
        ui.set_cursor(870, y2 + 52)
        ui.progress_bar(min(1.0, st.int_val / 100.0), 96.0, f"{st.int_val}%")
        ui.set_cursor(870, y2 + 92)
        ui.progress_bar(0.42, 96.0)
        ui.set_cursor(870, y2 + 132)
        ui.text("live telemetry")
        ui.card_end()

    # ── Row 3: v5 widgets - menu bar, tree view, data table ──
    y3 = 652.0
    ui.set_cursor(28, y3)
    if ui.card_begin("WORKSPACE", 968.0, 212.0):
        if ui.menu_bar_begin():
            for label in ("File", "Edit", "View", "Help"):
                is_open = ui.menu_begin(label)
                if label == "View":
                    st.view_rect = ui.item_rect()  # entry rect (open or not)
                if is_open:
                    ui.menu_item("Save layout", "Ctrl+S")
                    ui.menu_item("Command palette", "Ctrl+K")
                    ui.menu_item("Toggle sidebar", "Ctrl+B")
                    ui.menu_end()
            ui.menu_bar_end()
        # tree view (left)
        ui.set_cursor(46, y3 + 56)
        visible, st.n1 = ui.tree_node("Assets", st.n1)
        if visible:
            ui.text("texture.png")
            ui.text("atlas.png")
            ui.tree_pop()
        visible, st.n2 = ui.tree_node("Scene", st.n2)
        if visible:
            ui.text("Camera")
            ui.tree_pop()
        # data table (right)
        ui.set_cursor(520, y3 + 56)
        if ui.table_begin("assets", ["NAME", "KIND", "SIZE"]):
            for row in (("hero.png", "texture", "2.4 MB"),
                        ("scene.json", "scene", "18 KB"),
                        ("theme.lua", "script", "6 KB")):
                ui.table_next_row()
                for cell in row:
                    ui.table_next_column()
                    ui.text(cell)
            ui.table_end()
        ui.card_end()


def render_theme(theme_name, out_dir):
    st = State()
    ui = prismgui.Context(theme=theme_name, dpi_scale=2.0)
    os.makedirs(out_dir, exist_ok=True)
    now = 1.0
    # Pass 1: discover the View menu rect.
    ui.begin_frame(W, H, time_seconds=now)
    draw_board(ui, st, now, theme_name)
    ui.end_frame()
    ui.render(int(W), int(H))
    # Pass 2: final render.  Click "View" (events push AFTER begin_frame)
    # so its dropdown is open in the showcase frame.
    vr = st.view_rect
    ui.begin_frame(W, H, time_seconds=now)
    if vr is not None:
        cx, cy = vr.x + vr.width * 0.5, vr.y + vr.height * 0.5
        ui.push_event(prismgui.Event.mouse_move(cx, cy))
        ui.push_event(prismgui.Event.mouse_button(cx, cy, 0, True))
        ui.push_event(prismgui.Event.mouse_button(cx, cy, 0, False))
    draw_board(ui, st, now, theme_name)
    ui.end_frame()
    buf = ui.render(int(W), int(H))
    path = os.path.join(out_dir, f"gallery_{theme_name}.png")
    prismgui.write_png(path, bytes(buf), int(W), int(H))
    print("wrote", path)


def run_live(theme_name):
    win = prismgui.PlatformWindow(title="PRISMGUI gallery", width=int(W),
                                  height=int(H), resizable=True, high_dpi=True)
    ui = prismgui.Context(theme=theme_name, dpi_scale=2.0)
    st = State()
    t0 = time.time()
    themes = ["dark", "light", "void", "dracula", "nord",
                  "emerald", "ember", "violet", "aurora", "frost"]
    current = theme_name if theme_name in themes else "dark"
    while not win.should_close():
        events = win.poll_events()
        for ev in events:
            if ev.type == prismgui.PRISM_EVENT_KEY and ev.data.key.pressed:
                code = ev.data.key.key
                if ord("1") <= code <= ord("9") or code == ord("0"):
                    current = themes[(code - ord("1")) % 10]
                    ui.set_theme(current)
        now = time.time() - t0
        w, h = win.size()
        ui.begin_frame(float(w), float(h), time_seconds=now)
        for ev in events:
            ui.push_event(ev)
        draw_board(ui, st, now, current)
        ui.end_frame()
        buf = ui.render(w, h)
        win.present(bytes(buf), w, h)
        time.sleep(0.01)
    print("closed")


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--out", default=".")
    ap.add_argument("--theme", default="dark")
    ap.add_argument("--live", action="store_true")
    args = ap.parse_args()
    if args.live:
        run_live(args.theme)
    else:
        for theme in ["dark", "light", "void", "dracula", "nord", "emerald",
                      "ember", "violet", "aurora", "frost"]:
            render_theme(theme, args.out)


if __name__ == "__main__":
    main()
