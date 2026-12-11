#!/usr/bin/env python3
"""examples/python_demo/demo.py — PRISMGUI from Python.

Uses the ctypes binding in bindings/python — the same stable C ABI every
other language binding targets.

    python3 demo.py [--headless]

With --headless (or without a display) it renders frames to PNG using the
engine's CPU backend.
"""

import math
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "bindings", "python"))

import prismgui  # noqa: E402


def main() -> int:
    headless = "--headless" in sys.argv or not os.environ.get("DISPLAY")
    out_dir = "demo_out"

    ui = prismgui.Context(theme="dark")

    clicks = 0
    enabled = True
    gain = 0.5
    name = "grace"

    width, height = 640, 400
    frames = 3 if headless else 1

    for frame in range(frames):
        ui.begin_frame(width, height)
        with ui.panel("Application"):
            ui.text("Hello World from Python")
            ui.text_colored(prismgui.Color(1.0, 0.78, 0.0), "Same engine, same styling")
            ui.separator()
            if ui.button("Click Me"):
                clicks += 1
            enabled = ui.checkbox("Enable", enabled)
            gain = ui.slider("Gain", gain, 0.0, 1.0)
            name = ui.input_text("Name", name)
            ui.progress_bar(gain, overlay=f"{gain:.2f}")
        ui.end_frame()

        rgba = ui.render(width, height)

    os.makedirs(out_dir, exist_ok=True)
    out = os.path.join(out_dir, "python_frame.png")
    prismgui.write_png(out, rgba, width, height)
    print(f"wrote {out}")
    print(f"state: clicks={clicks} enabled={enabled} gain={gain:.2f} name={name}")

    if not headless:
        # Interactive loop on a real platform window.
        win = prismgui.PlatformWindow(title="PRISMGUI Python demo", width=width, height=height)
        print(f"platform backend: {win.backend()}")
        while not win.should_close():
            for event in win.poll_events():
                if event.type == prismgui.PRISM_EVENT_WINDOW_CLOSE:
                    win.request_close()
                ui.push_event(event)
            w, h = (int(v) for v in win.size())
            ui.begin_frame(w, h)
            with ui.panel("Application"):
                ui.text("Hello World from Python")
                if ui.button("Click Me"):
                    clicks += 1
                enabled = ui.checkbox("Enable", enabled)
                gain = ui.slider("Gain", gain, 0.0, 1.0)
                name = ui.input_text("Name", name)
                ui.progress_bar(gain, overlay=f"{gain:.2f}")
            ui.end_frame()
            rgba = ui.render(w, h)
            win.present(bytes(rgba), w, h)

    return 0


if __name__ == "__main__":
    sys.exit(main())
