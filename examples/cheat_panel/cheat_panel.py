#!/usr/bin/env python3
"""Cheat-panel-style GUI stress test for PRISMGUI.

This is a pure UI demo — a game "mod menu" lookalike that exercises the
framework: grouped panels, checkboxes, sliders, inputs, buttons, colored
text and progress bars, driven through the Python binding (ctypes over
the stable C ABI).  All settings are fake; there is no game-hacking
functionality here.

Modes
-----
  python3 cheat_panel.py                # headless: renders scripted PNG frames
  python3 cheat_panel.py --live         # interactive native window (needs a display)
  python3 cheat_panel.py --out DIR      # PNG output directory (default: cwd)

Headless mode produces two frames: a baseline, and a "live" frame after a
scripted mouse sequence toggles the Aimbot checkbox and drags the FOV
slider — proving the interaction model end to end.
"""

import argparse
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "..", "bindings", "python"))

import prismgui
from prismgui import Color

# ---------------------------------------------------------------------------
# Theme-ish accent colors (the engine theme provides the chrome)
# ---------------------------------------------------------------------------
ACCENT = Color(0.42, 0.62, 1.00, 1.0)   # blue
GREEN = Color(0.36, 0.82, 0.44, 1.0)    # status ok
DIM = Color(0.58, 0.63, 0.70, 1.0)      # secondary text
WARN = Color(0.95, 0.66, 0.30, 1.0)     # amber

CANVAS_W, CANVAS_H = 960.0, 880.0       # logical pixels


def default_state():
    return {
        # AIMBOT
        "aimbot": False, "silent": True, "trigger": False, "vischeck": True,
        "fov": 42.0, "smooth": 6.5, "aim_height": 62.0,
        # VISUALS
        "esp_box": True, "esp_skel": False, "esp_health": True, "glow": False,
        "distance": 250.0, "opacity": 85.0,
        # MISC
        "bhop": True, "autostrafe": False, "edgejump": False, "thirdperson": False,
        "speed": 1.15, "cpu": 0.37,
        # CONFIG
        "cfg_name": "legit_daily.cfg",
        "status": "ready",
        "frame": 0,
    }


def submit(ui: prismgui.Context, state: dict, rects: dict = None) -> None:
    """Submits the whole panel UI once (one frame)."""

    def remember(name, widget_rect):
        if rects is not None:
            rects[name] = widget_rect

    # ---- branding / status strip -------------------------------------------
    ui.set_next_window_pos(20, 16)
    ui.set_next_window_size(920, 64)
    with ui.panel("PRISM//PANEL"):
        ui.text_colored(ACCENT, "internal test build 1.0.0")
        ui.same_line()
        ui.text_colored(DIM, f"software renderer  ·  frame {state['frame']}")

    # ---- AIMBOT ------------------------------------------------------------
    ui.set_next_window_pos(20, 96)
    ui.set_next_window_size(450, 384)
    with ui.panel("AIMBOT"):
        state["aimbot"] = ui.checkbox("Enable Aimbot   [F1]", state["aimbot"])
        remember("chk_aimbot", ui.item_rect())
        state["silent"] = ui.checkbox("Silent Aim", state["silent"])
        state["trigger"] = ui.checkbox("Trigger Bot   [F2]", state["trigger"])
        state["vischeck"] = ui.checkbox("Visible Check", state["vischeck"])
        ui.separator()
        state["fov"] = ui.slider("FOV", state["fov"], 5.0, 180.0, "%.0f deg")
        remember("sld_fov", ui.item_rect())
        state["smooth"] = ui.slider("Smooth", state["smooth"], 1.0, 20.0, "%.1f")
        state["aim_height"] = ui.slider("Aim Height", state["aim_height"], 0.0, 100.0, "%.0f %%")

    # ---- VISUALS ----------------------------------------------------------
    ui.set_next_window_pos(20, 496)
    ui.set_next_window_size(450, 336)
    with ui.panel("VISUALS"):
        state["esp_box"] = ui.checkbox("ESP Box", state["esp_box"])
        state["esp_skel"] = ui.checkbox("Skeleton", state["esp_skel"])
        state["esp_health"] = ui.checkbox("Health Bar", state["esp_health"])
        state["glow"] = ui.checkbox("Glow", state["glow"])
        ui.separator()
        state["distance"] = ui.slider("View Distance", state["distance"], 50.0, 500.0, "%.0f m")
        state["opacity"] = ui.slider("Opacity", state["opacity"], 0.0, 100.0, "%.0f %%")

    # ---- MISC -------------------------------------------------------------
    ui.set_next_window_pos(486, 96)
    ui.set_next_window_size(450, 384)
    with ui.panel("MISC"):
        state["bhop"] = ui.checkbox("Bunny Hop   [SPACE]", state["bhop"])
        state["autostrafe"] = ui.checkbox("Auto Strafe", state["autostrafe"])
        state["edgejump"] = ui.checkbox("Edge Jump", state["edgejump"])
        state["thirdperson"] = ui.checkbox("Third Person   [V]", state["thirdperson"])
        ui.separator()
        state["speed"] = ui.slider("Speed Multiplier", state["speed"], 0.5, 3.0, "%.2f x")
        ui.progress_bar(state["cpu"], width=0.0, overlay="engine load")

    # ---- CONFIG -----------------------------------------------------------
    ui.set_next_window_pos(486, 496)
    ui.set_next_window_size(450, 336)
    with ui.panel("CONFIG"):
        state["cfg_name"] = ui.input_text("Config", state["cfg_name"])
        if ui.button("Save"):
            state["status"] = f"saved {state['cfg_name']}"
        ui.same_line()
        if ui.button("Load"):
            state["status"] = f"loaded {state['cfg_name']}"
        ui.same_line()
        if ui.button("Reset"):
            fresh = default_state()
            fresh["frame"] = state["frame"]
            state.update(fresh)
            state["status"] = "defaults restored"
        ui.separator()
        ui.text_colored(GREEN, f"status: {state['status']}")
        ui.same_line()
        ui.text_colored(DIM, "settings are fake - UI stress test only")


def render_frame(ui: prismgui.Context, state: dict, w: int, h: int, path: str,
                 rects: dict = None, events=None) -> None:
    state["frame"] += 1
    ui.begin_frame(CANVAS_W, CANVAS_H, dpi_scale=2.0)
    # Events are edge-triggered per frame: push them after begin_frame and
    # before widget submission so the input state machine sees them.
    for ev in (events or []):
        ui.push_event(ev)
    submit(ui, state, rects)
    ui.end_frame()
    # render() returns the pixels; write them out
    rgba = ui.render(w, h)
    prismgui.write_png(path, bytes(rgba), w, h)
    print(f"wrote {path}")


def run_headless(out_dir: str) -> None:
    w, h = int(CANVAS_W * 2), int(CANVAS_H * 2)
    ui = prismgui.Context(theme="dark", dpi_scale=2.0)
    state = default_state()
    rects = {}

    # Frame 1: baseline, remember widget rects for the scripted interaction.
    render_frame(ui, state, w, h, os.path.join(out_dir, "cheat_panel_0.png"), rects)

    chk = rects["chk_aimbot"]
    cx, cy = chk.x + chk.width * 0.5, chk.y + chk.height * 0.5

    # Scripted click on "Enable Aimbot": move + press + release in one frame
    # (same pattern the C++ immediate demo uses).
    render_frame(ui, state, w, h, os.path.join(out_dir, "cheat_panel_1.png"), events=[
        prismgui.Event.mouse_move(cx, cy),
        prismgui.Event.mouse_button(cx, cy, prismgui.PRISM_MOUSE_LEFT, True),
        prismgui.Event.mouse_button(cx, cy, prismgui.PRISM_MOUSE_LEFT, False),
    ])

    sld = rects["sld_fov"]
    sy = sld.y + sld.height * 0.5
    sx = sld.x + sld.width * 0.72   # drag the FOV handle toward the right

    # Scripted drag on the FOV slider: press frame, then drag + release frame.
    render_frame(ui, state, w, h, os.path.join(out_dir, "cheat_panel_tmp.png"), events=[
        prismgui.Event.mouse_move(sx, sy),
        prismgui.Event.mouse_button(sx, sy, prismgui.PRISM_MOUSE_LEFT, True),
    ])
    render_frame(ui, state, w, h, os.path.join(out_dir, "cheat_panel_2.png"), events=[
        prismgui.Event.mouse_move(sx + 6, sy),
        prismgui.Event.mouse_button(sx + 6, sy, prismgui.PRISM_MOUSE_LEFT, False),
    ])

    os.remove(os.path.join(out_dir, "cheat_panel_tmp.png"))
    print(f"final state: aimbot={state['aimbot']} fov={state['fov']:.0f} "
          f"status={state['status']!r}")


def run_live(gpu: str = "auto") -> None:
    """Interactive loop in a native window (Win32/X11); needs a display.

    Rendering: GPU (OpenGL 3.3 / Vulkan) when available — `gpu` selects the
    API ("auto" = Vulkan then OpenGL) — with the software rasterizer as the
    fallback/reference path.  The loop only renders when something actually
    changed (input, resize, state) and idles at ~0% CPU otherwise.  Events
    are edge-triggered per frame and must be pushed AFTER begin_frame so
    widget submission sees the click/release edges.
    """
    import time

    win = prismgui.PlatformWindow(title="PRISM//PANEL", width=int(CANVAS_W),
                                  height=int(CANVAS_H), resizable=True, high_dpi=True)
    ui = prismgui.Context(theme="dark")

    device = None
    if gpu not in ("software", "off"):
        try:
            device = prismgui.GpuDevice(win, api=gpu)
            print(f"rendering with {device.backend()} backend")
        except RuntimeError as exc:
            print(f"{exc} — falling back to software rasterizer")
    else:
        print("rendering with software rasterizer")

    state = default_state()
    w = h = 0
    dirty = True
    while not win.should_close():
        events = win.poll_events()
        for ev in events:
            if ev.type == prismgui.PRISM_EVENT_WINDOW_CLOSE:
                win.request_close()
        ww, wh = win.size()
        nw, nh = max(1, int(ww)), max(1, int(wh))
        if (nw, nh) != (w, h):
            w, h = nw, nh
            if device is not None:
                device.resize(w, h)
            dirty = True
        if events:
            dirty = True
        if dirty:
            state["frame"] += 1
            ui.begin_frame(float(w), float(h))
            for ev in events:
                ui.push_event(ev)
            submit(ui, state)
            ui.end_frame()
            if device is not None:
                device.render(ui)
                device.present()
            else:
                rgba = ui.render(w, h)
                win.present(bytes(rgba), w, h)
            dirty = False
        else:
            # Nothing changed: keep the Win32/X11 message pump responsive
            # without burning a core on redundant rendering.
            time.sleep(0.01)
    if device is not None:
        device.close()
    print("window closed")


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--live", action="store_true", help="interactive native window")
    ap.add_argument("--out", default=".", help="PNG output directory (headless mode)")
    ap.add_argument(
        "--gpu",
        default="auto",
        choices=["auto", "gl", "opengl", "vk", "vulkan", "software", "off"],
        help="GPU rendering backend for --live: auto = Vulkan then OpenGL "
             "(software fallback); 'software' forces the CPU rasterizer",
    )
    args = ap.parse_args()

    if args.live:
        run_live(gpu=args.gpu)
    else:
        os.makedirs(args.out, exist_ok=True)
        run_headless(args.out)


if __name__ == "__main__":
    main()
