#!/usr/bin/env python3
"""Behavioral test for the Python binding (ctypes -> stable C ABI).

Run directly or through CTest.  Requires the built shared library; set
PRISMGUI_LIBRARY / PRISMGUI_ROOT (CTest does this automatically).
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import prismgui  # noqa: E402


def expect(cond, msg):
    if not cond:
        raise AssertionError(msg)


def test_immediate_api():
    ui = prismgui.Context(theme="dark")
    expect(prismgui.abi_version() == prismgui.PRISM_ABI_VERSION, "abi version")
    expect(prismgui.version_string() == "0.1.0", "version string")

    # Frame 1: discover button geometry.
    ui.begin_frame(640, 480)
    with ui.panel("Python Demo"):
        ui.text("Hello from Python")
        ui.button("Click Me")
        rect = ui.item_rect()
        ui.checkbox("Enable", False)
        ui.separator()
        ui.slider("Volume", 0.25, 0.0, 1.0)
        ui.input_text("Name", "")
        ui.progress_bar(0.5, overlay="50%")
    ui.end_frame()
    expect(rect.width > 0, "button rect captured")

    cx = rect.x + rect.width / 2
    cy = rect.y + rect.height / 2

    # Frame 2: press.
    ui.begin_frame(640, 480)
    ui.push_event(prismgui.Event.mouse_move(cx, cy))
    ui.push_event(prismgui.Event.mouse_button(cx, cy, pressed=True))
    with ui.panel("Python Demo"):
        ui.text("Hello from Python")
        clicked = ui.button("Click Me")
    ui.end_frame()
    expect(not clicked, "press is not a click")

    # Frame 3: release -> click.
    ui.begin_frame(640, 480)
    ui.push_event(prismgui.Event.mouse_button(cx, cy, pressed=False))
    with ui.panel("Python Demo"):
        ui.text("Hello from Python")
        clicked = ui.button("Click Me")
    ui.end_frame()
    expect(clicked, "release over button fires click")

    # Rendered output must contain geometry.
    data = ui.draw_data()
    expect(data.vertex_count > 0 and data.command_count > 0, "draw data")
    rgba = ui.render(320, 240)
    expect(len(rgba) == 320 * 240 * 4, "frame size")
    prismgui.write_png("python_binding_frame.png", rgba, 320, 240)
    expect(os.path.getsize("python_binding_frame.png") > 1000, "png written")
    os.remove("python_binding_frame.png")


def test_text_input_typing():
    ui = prismgui.Context()
    ui.begin_frame(640, 480)
    with ui.panel("Typing"):
        ui.input_text("Name", "")
        rect = ui.item_rect()
    ui.end_frame()

    cx = rect.x + rect.width / 2
    cy = rect.y + rect.height / 2
    ui.begin_frame(640, 480)
    ui.push_event(prismgui.Event.mouse_button(cx, cy, pressed=True))
    ui.push_event(prismgui.Event.mouse_button(cx, cy, pressed=False))
    with ui.panel("Typing"):
        value = ui.input_text("Name", "")
    ui.end_frame()

    ui.begin_frame(640, 480)
    ui.push_event(prismgui.Event.text("Py"))
    with ui.panel("Typing"):
        value = ui.input_text("Name", value)
    ui.end_frame()
    expect(value == "Py", f"typed text reaches the field (got {value!r})")

    ui.begin_frame(640, 480)
    ui.push_event(prismgui.Event.key(prismgui.PRISM_KEY_BACKSPACE))
    with ui.panel("Typing"):
        value = ui.input_text("Name", value)
    ui.end_frame()
    expect(value == "P", "backspace edits the field")


def test_retained_api():
    window = prismgui.Window("Retained Python", 320, 240)
    layout = prismgui.VLayout()
    layout.set_padding(12.0)
    layout.set_spacing(6.0)

    fired = []
    layout.add(prismgui.Label("Hello retained world"))
    layout.add(prismgui.Button("Press", on_clicked=lambda: fired.append(1)))
    box = prismgui.Checkbox("Toggle", False)
    layout.add(box)
    slider = prismgui.Slider("Level", 0.5, 0.0, 1.0)
    layout.add(slider)
    window.set_layout(layout)

    window.paint()
    data = window.draw_data()
    expect(data.vertex_count > 0, "retained draw data")

    rgba = window.render(320, 240)
    expect(len(rgba) == 320 * 240 * 4, "retained frame")

    box.set_value(True)
    expect(box.value(), "checkbox state")
    slider.set_value(0.75)
    expect(abs(slider.value() - 0.75) < 1e-5, "slider state")

    # Click through the window dispatch (center of the window).
    window.handle_event(prismgui.Event.mouse_move(160, 60))
    window.handle_event(prismgui.Event.mouse_button(160, 60, pressed=True))
    window.handle_event(prismgui.Event.mouse_button(160, 60, pressed=False))
    window.paint()


def test_platform_headless():
    win = prismgui.PlatformWindow(title="Py", width=320, height=240, backend="headless")
    expect(win.backend() == "headless", "backend name")
    expect(not win.should_close(), "open")
    expect(win.size() == (320.0, 240.0), "size")

    win.push_event(prismgui.Event.mouse_move(1, 2))
    events = win.poll_events()
    expect(len(events) == 1, "event round trip")
    expect(events[0].type == prismgui.PRISM_EVENT_MOUSE_MOVE, "event type")

    win.present(bytes(8 * 8 * 4), 8, 8)
    win.request_close()
    expect(win.should_close(), "close requested")


def main():
    tests = [test_immediate_api, test_text_input_typing, test_retained_api, test_platform_headless]
    for t in tests:
        print(f"[ RUN  ] {t.__name__}")
        t()
        print(f"[  OK  ] {t.__name__}")
    print(f"\n{len(tests)} python binding tests passed")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except AssertionError as exc:
        print(f"[ FAIL ] {exc}", file=sys.stderr)
        sys.exit(1)
