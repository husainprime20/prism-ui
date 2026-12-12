#!/usr/bin/env python3
"""VOID // a luxury-grade competitive gaming optimizer — PRISMGUI edition.

This is the VOID-OPTIMIZER application rebuilt on the PRISMGUI framework
(the original is a Rust/egui app).  It exercises the full library surface:
app chrome via the canvas API, scroll regions, collapsing catalog sections,
tab bars, dropdowns, radios, tooltips, toasts, modals, sparklines, ring
gauges, metric cards and animated typography.

Usage:
    python void_optimizer.py --out DIR      headless PNG renders
    python void_optimizer.py --live         interactive native window
    python void_optimizer.py --live --gpu gl    force OpenGL (or vk/software)
"""

import argparse
import math
import os
import random
import sys
import time

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                "..", "..", "bindings", "python"))
import prismgui  # noqa: E402
from prismgui import Color  # noqa: E402

# ── VOID palette (straight-alpha) ───────────────────────────────────────────
BG      = Color(0.016, 0.016, 0.020)   # window
INK     = Color(0.035, 0.035, 0.043)   # card
INK2    = Color(0.055, 0.055, 0.067)   # raised
RAIL    = Color(0.024, 0.024, 0.031)   # navigation rail
TXT     = Color(0.965, 0.965, 0.969)
DIM     = Color(0.620, 0.620, 0.647)
FAINT   = Color(0.439, 0.439, 0.471)
GHOST   = Color(0.306, 0.306, 0.337)
LINE    = Color(0.102, 0.102, 0.118)
LINE2   = Color(0.180, 0.180, 0.208)
WHITE   = Color(1.0, 1.0, 1.0)
ACC_OK  = Color(0.30, 0.78, 0.42)
ACC_WARN= Color(0.92, 0.66, 0.22)
ACC_ERR = Color(0.88, 0.32, 0.35)

RAIL_W = 216.0
PAD = 22.0

VERSION = "0.7.0-prism"

# ── the catalog (representative slice of the real engine) ────────────────────
TWEAKS = [
    # (id, category, name, description, risk)
    ("timer.res",    "Kernel",   "Timer resolution", "1 ms system clock tick for tighter frame pacing.", 1),
    ("tsc.policy",   "Kernel",   "TSC sync policy",  "Pin invariant TSC reads across cores.", 2),
    ("hags",         "Kernel",   "Hardware GPU scheduling", "Offload preemption to the GPU driver.", 1),
    ("sched.bias",   "Kernel",   "Foreground boost bias", "Favor the game thread in the scheduler.", 1),
    ("nagle",        "Network",  "Disable Nagle",    "Send small packets immediately — lower latency.", 1),
    ("throttle.idx", "Network",  "Throttling index", "Remove the connection throttling index.", 1),
    ("rss",          "Network",  "Receive-side scaling", "Spread NIC load across cores.", 1),
    ("power.ultimate","Profiles","Ultimate power plan", "No core parking, no clock ramps.", 1),
    ("gpu.pstate",   "Optimize", "GPU p-state lock", "Hold the highest performance level.", 2),
    ("mmcss",        "Optimize", "MMCSS game class", "Multimedia class scheduler — games first.", 1),
    ("fse",          "Free Fire","Fullscreen exclusive", "Bypass the compositor in the emulator.", 2),
    ("core.pin",     "Free Fire","Emulator core pin", "Pin the emulator to the fastest CCD.", 2),
    ("mouse.raw",    "Aim Lab",  "Raw input path",   "Unaccelerated, unfiltered mouse input.", 1),
]

PROFILES = [
    ("esports",     "Esports set", "Minimum latency, telemetry off, absolute focus.", 9),
    ("competitive", "Ignite",      "Aggressive clocks, aggressive scheduling.", 12),
    ("quiet",       "Quiet",       "Background downloads and updates are silenced.", 6),
]


def category_of(app, name):
    return [t for t in TWEAKS if t[1] == name]


class App:
    def __init__(self):
        self.view = 0
        self.t0 = time.time()
        self.applied = set()
        self.motion = True
        self.sound = True
        self.guard = True
        self.cov = 0.0            # eased coverage percent
        self.modal = None         # (kicker, title, body, plan, ok, action)
        self.open_sections = {"Kernel": True}
        self.profile_sel = 0
        self.quality_sel = 1
        self.telemetry = [random.uniform(8, 14) for _ in range(48)]
        self.jitter_hist = [random.uniform(0.2, 0.9) for _ in range(48)]
        self.job = None           # (label, progress, done)
        self.score_hist = [0.55, 0.6, 0.58, 0.66, 0.7, 0.68, 0.74, 0.8]

    # -- actions -----------------------------------------------------------
    def apply_tweak(self, ui, tid):
        self.applied.add(tid)
        ui.toast(f"applied · {tid}", kind=1)
        self.job = (f"applying {tid}", 0.0)

    def revert_all(self, ui):
        self.applied.clear()
        ui.toast("every change reverted", kind=0)

    def confirm(self, kicker, title, body, plan, ok, action):
        self.modal = (kicker, title, body, plan, ok, action)


VIEWS = [
    ("Dashboard", "command deck",
     "The state of the machine, the games it can see, and one button that fixes both."),
    ("Optimizer", "the catalog",
     "Every change in the catalog, with its live value on this machine."),
    ("Profiles", "one-tap loadouts",
     "Curated loadouts. One press writes them; one press takes them back."),
    ("Free Fire", "emulator tuning",
     "Detect the emulator, pin its cores, raise its priority, then go."),
    ("Network", "latency lab",
     "Nagle, throttling index and queue shape — 40 ms versus 20 ms."),
    ("Kernel", "deep system",
     "Timer resolution, TSC policy, HAGS, scheduler bias."),
    ("Monitor", "live telemetry",
     "One-second telemetry, sleep-jitter benchmark, live process boost."),
    ("Aim Lab", "sensitivity",
     "Convert sensitivity between games and run the warm-up ladder."),
    ("Settings", "presets & engine",
     "Sound, motion, safety rails and the exact machine report."),
]


# ── chrome ------------------------------------------------------------------
def rail(app, ui, w, h, now):
    ui.rect_filled(0, 0, RAIL_W, h, RAIL)
    ui.line(RAIL_W, 0, RAIL_W, h, LINE, 1.0)

    # wordmark + breathing dot
    ui.canvas_text(PAD, 18, "VOID", TXT)
    pulse = 0.5 + 0.5 * math.sin(now * 1.5) if app.motion else 1.0
    ui.circle_filled(RAIL_W - PAD, 24, 3.0, Color(1, 1, 1, 0.28 + 0.62 * pulse))
    ui.canvas_text(PAD, 44, VERSION, GHOST)
    ui.canvas_text(RAIL_W - PAD - 34, 44, "native", GHOST)
    ui.line(PAD, 72, RAIL_W - PAD, 72, LINE, 1.0)
    ui.canvas_text(PAD, 84, "WORKSPACE", GHOST)

    y = 108.0
    for i, (title, _k, _hint) in enumerate(VIEWS):
        active = app.view == i
        # invisible button for hit-testing; visuals drawn over it
        ui.set_cursor(PAD, y)
        clicked = ui.button_sized(f"##nav{i}", RAIL_W - PAD * 2.0, 30.0)
        if active:
            ui.rect_filled(PAD, y, 2.0, 18.0, TXT, 1.0)
            ui.canvas_text(PAD + 14, y + 8, title, TXT)
        else:
            ui.canvas_text(PAD + 14, y + 8, title, FAINT)
        if clicked:
            app.view = i
        y += 32.0

    # footer: engine state
    ui.line(PAD, h - 74, RAIL_W - PAD, h - 74, LINE, 1.0)
    ui.canvas_text(PAD, h - 62, "ENGINE", GHOST)
    ui.circle_filled(PAD + 6, h - 38, 3.0, ACC_OK if app.applied else GHOST)
    ui.canvas_text(PAD + 16, h - 46,
                   "watching" if app.applied else "idle", FAINT)


def topbar(app, ui, w, now):
    x = RAIL_W + PAD
    title, kicker, hint = VIEWS[app.view]
    ui.canvas_text(x, 22, kicker.upper(), GHOST)
    ui.canvas_text(x, 44, title, TXT)
    ui.canvas_text(x, 78, hint, FAINT)
    ui.line(x, 108, w - PAD, 108, LINE, 1.0)

    # job strip
    if app.job:
        label, progress, _ = app.job
        ui.canvas_text(x, 118, label, FAINT)
        ui.rect_filled(x, 136, w - x - PAD, 3.0, LINE2, 1.5)
        ui.rect_filled(x, 136, (w - x - PAD) * progress, 3.0, TXT, 1.5)


def status_bar(app, ui, w, h):
    y = h - 34.0
    ui.line(RAIL_W, y, w, y, LINE, 1.0)
    ui.canvas_text(RAIL_W + PAD, y + 10,
                   f"void engine {VERSION} · {len(app.applied)} applied", GHOST)
    ui.canvas_text(w - PAD - 190, y + 10, "press 1-9 to switch views", GHOST)


# ── views -------------------------------------------------------------------
def dashboard(app, ui, w, h, now):
    x = RAIL_W + PAD
    total = len(TWEAKS)
    applied = len(app.applied)
    target = 100.0 * applied / total
    # eased coverage ring
    app.cov += (target - app.cov) * 0.12

    ui.set_cursor(x, 128)
    ui.micro("catalog coverage")
    ui.set_cursor(x, 150)
    ui.canvas_text(x, 148, f"{app.cov:.0f}", TXT)
    ui.canvas_text(x + 42, 148, "%", FAINT)
    ui.set_cursor(x, 224)
    ui.text(f"{applied} applied · {applied} verified on this machine · "
            f"{len(PROFILES)} profiles")
    ui.set_cursor(x, 252)
    if ui.button("match mode"):
        for tid, *_ in TWEAKS[:6]:
            app.applied.add(tid)
        ui.toast("match mode — 6 changes staged", kind=1)
    ui.same_line(10.0)
    if ui.button("esports set"):
        app.confirm("loadout", "Apply the esports set?",
                    "Nine curated changes for minimum latency.",
                    ["telemetry is disabled", "power plan switches to Ultimate",
                     "background apps are paused"],
                    "Apply set", "profile.esports")
    ui.same_line(10.0)
    if ui.button("ignite"):
        app.confirm("loadout", "Apply the competitive set?",
                    "Twelve aggressive changes. Slightly higher risk.",
                    ["GPU p-state lock engages", "MMCSS game class",
                     "core parking disabled"],
                    "Ignite", "profile.competitive")
    ui.same_line(10.0)
    if ui.button("revert everything"):
        app.confirm("safety", "Revert every applied change?",
                    "Every entry in the applied stack is restored to its "
                    "pre-VOID value.",
                    ["registry values are deleted or reset to defaults",
                     "services are re-enabled and started",
                     "power plan returns to Balanced"],
                    "Revert all", "revert.all")

    # score ring + stats
    ui.set_cursor(x + w - RAIL_W - PAD - 150, 132)
    score = 0.55 + 0.35 * min(1.0, app.cov / 100.0)
    ui.ring_gauge(score, 130.0, f"{score * 1000:.0f}", "VOID score")

    # metric row
    ui.set_cursor(x, 320)
    ui.metric("FPS", "241", "avg", 150)
    ui.same_line(12.0)
    ui.metric("LATENCY", "8.2", "ms", 150)
    ui.same_line(12.0)
    ui.metric("JITTER", "0.4", "ms", 150)
    ui.same_line(12.0)
    ui.metric("PROCESSES", "148", "", 150)

    # pre-flight section
    ui.set_cursor(x, 412)
    ui.micro("pre-flight")
    checks = [("power plan is Ultimate", "ok"),
              ("fullscreen optimizations off", "ok"),
              ("core parking disabled", "ok" if "power.ultimate" in app.applied else "todo"),
              ("Nagle disabled", "ok" if "nagle" in app.applied else "todo")]
    y = 436.0
    for label, state in checks:
        color = ACC_OK if state == "ok" else ACC_WARN
        ui.circle_filled(x + 5, y + 7, 3.5, color)
        ui.canvas_text(x + 18, y, label, FAINT if state == "ok" else TXT)
        y += 24.0

    # telemetry sparkline
    ui.set_cursor(x, 552)
    ui.micro("frame time · last 48 s")
    ui.set_cursor(x, 572)
    ui.sparkline(app.telemetry, width=min(420.0, w - RAIL_W - PAD * 2.0 - 170.0))


def optimize(app, ui, w, h, now):
    x = RAIL_W + PAD
    ui.set_cursor(x, 128)
    ui.scroll_begin("catalog", h - 190.0)
    for cat in ["Optimize", "Kernel", "Network", "Free Fire", "Aim Lab"]:
        open_ = app.open_sections.get(cat, False)
        if ui.collapsing(cat, open_):
            app.open_sections[cat] = True
            for tid, _c, name, desc, risk in category_of(app, cat):
                on = tid in app.applied
                y = ui.get_cursor()[1]
                ui.set_cursor(x + 28, y)
                ui.text(name)
                ui.set_cursor(x + 300, y)
                new_on = ui.checkbox(f"##{tid}", on)
                ui.set_cursor(x + 360, y + 4)
                ui.canvas_text(x + 360, y + 4, f"risk {risk}", GHOST)
                ui.set_cursor(x + 28, y + 24)
                ui.text_wrapped(desc, w - RAIL_W - PAD * 3.0 - 28.0)
                ui.set_item_tooltip(tid)
                if new_on != on:
                    if new_on:
                        app.apply_tweak(ui, tid)
                    else:
                        app.applied.discard(tid)
                        ui.toast(f"reverted · {tid}", kind=0)
                ui.dummy(0.0, 6.0)
        else:
            app.open_sections[cat] = False
    ui.scroll_end()


def profiles(app, ui, w, h, now):
    x = RAIL_W + PAD
    y = 132.0
    for i, (pid, name, desc, count) in enumerate(PROFILES):
        ui.set_cursor(x, y)
        ui.metric(name.upper(), str(count), "changes", 260)
        ui.canvas_text(x + 280, y + 8, desc, FAINT)
        ui.set_cursor(x + 280, y + 34)
        if ui.button(f"apply##{pid}"):
            app.confirm("loadout", f"Apply the {name.lower()}?",
                        desc, [f"{count} changes will be written",
                               "a restore point is captured first"],
                        "Apply", f"profile.{pid}")
        ui.same_line(10.0)
        if ui.button(f"inspect##{pid}"):
            ui.toast(f"inspect · {pid}", kind=0)
        y += 108.0


def monitor(app, ui, w, h, now):
    x = RAIL_W + PAD
    ui.set_cursor(x, 132)
    ui.metric("CPU", "6.2", "%", 150)
    ui.same_line(12.0)
    ui.metric("GPU", "41.8", "%", 150)
    ui.same_line(12.0)
    ui.metric("RAM", "9.4", "GB", 150)
    ui.same_line(12.0)
    ui.metric("TEMP", "61", "°C", 150)

    ui.set_cursor(x, 226)
    ui.micro("frame time · last 48 s")
    ui.set_cursor(x, 248)
    ui.sparkline(app.telemetry, width=min(460.0, w - RAIL_W - PAD * 2.0 - 180.0))

    ui.set_cursor(x, 306)
    ui.micro("sleep jitter · benchmark")
    ui.set_cursor(x, 328)
    ui.sparkline(app.jitter_hist, width=min(460.0, w - RAIL_W - PAD * 2.0 - 180.0))

    ui.set_cursor(x + w - RAIL_W - PAD - 140, 232)
    ui.ring_gauge(min(1.0, app.telemetry[-1] / 20.0), 110.0, "ms", "live")

    ui.set_cursor(x, 400)
    if ui.button("run sleep-jitter benchmark"):
        app.job = ("benchmarking", 0.0)
        ui.toast("sleep-jitter benchmark started", kind=0)
    ui.same_line(10.0)
    if ui.button("boost foreground"):
        ui.toast("foreground process boosted", kind=1)


def settings(app, ui, w, h, now):
    x = RAIL_W + PAD
    ui.set_cursor(x, 132)
    ui.tabs_begin("settings tabs")
    if ui.tab("General", app.profile_sel == 0):
        app.profile_sel = 0
    if ui.tab("Safety", app.profile_sel == 1):
        app.profile_sel = 1
    if ui.tab("Engine", app.profile_sel == 2):
        app.profile_sel = 2
    ui.tabs_end()
    ui.set_cursor(x, 196)
    if app.profile_sel == 0:
        app.sound = ui.checkbox("interface sounds", app.sound)
        app.motion = ui.checkbox("motion & animations", app.motion)
        app.guard = ui.checkbox("safety rails", app.guard)
        app.quality_sel = ui.combo("quality preset",
                                   ["performance", "balanced", "quality"],
                                   app.quality_sel)
    elif app.profile_sel == 1:
        app.guard = ui.checkbox("confirm every write", app.guard)
        ui.radio("create restore points", True)
        ui.radio("skip restore points", False)
        if ui.button("revert everything"):
            app.confirm("safety", "Revert every applied change?",
                        "Every entry in the applied stack is restored.",
                        ["registry values are reset", "services re-enabled"],
                        "Revert all", "revert.all")
    else:
        ui.text_wrapped("The engine re-reads the process table every few "
                        "seconds and offers the matching loadout the moment "
                        "a game starts.", 420)
        ui.combo("poll interval", ["1 s", "3 s", "5 s", "10 s"], 1)


STUBS = {
    3: ("Free Fire", [("emulator detection", "BlueStacks / MSI App Player / LDPlayer"),
                      ("core pinning", "fastest CCD, threads 0-7"),
                      ("priority class", "HIGH_PRIORITY_CLASS")]),
    4: ("Network", [("Nagle (TcpNoDelay)", "disabled — small packets leave immediately"),
                    ("throttling index", "removed"),
                    ("RSS queues", "spread across cores")]),
    5: ("Kernel", [("timer resolution", "1.000 ms"),
                   ("TSC sync policy", "invariant, cross-checked"),
                   ("HAGS", "enabled")]),
    7: ("Aim Lab", [("sensitivity converter", "Valorant → CS2: ×3.18"),
                    ("warm-up ladder", "tracking · flick · target switch"),
                    ("raw input", "unaccelerated path")]),
}


def stub_view(app, ui, w, h, now):
    x = RAIL_W + PAD
    name, rows = STUBS[app.view]
    y = 132.0
    ui.set_cursor(x, y)
    for label, value in rows:
        ui.canvas_text(x, y, label, FAINT)
        ui.canvas_text(x + 300, y, value, TXT)
        ui.line(x, y + 26, w - PAD, y + 26, LINE, 1.0)
        y += 42.0
    ui.set_cursor(x, y + 16)
    if ui.button("apply all"):
        ui.toast(f"{name.lower()} — all applied", kind=1)
    ui.same_line(10.0)
    if ui.button("revert"):
        ui.toast(f"{name.lower()} — reverted", kind=0)


# ── modal -------------------------------------------------------------------
def draw_modal(app, ui, w, h):
    if not app.modal:
        return
    kicker, title, body, plan, ok, action = app.modal
    if ui.modal_begin(title):
        ui.micro(kicker)
        ui.text_wrapped(body, 380.0)
        ui.separator()
        for item in plan:
            ui.text(f"· {item}")
        ui.separator()
        if ui.button(ok):
            if action == "revert.all":
                app.revert_all(ui)
            elif action.startswith("profile."):
                pid = action.split(".", 1)[1]
                for tid, *_ in TWEAKS[:9 if pid == "esports" else 12]:
                    app.applied.add(tid)
                ui.toast(f"{pid} applied", kind=1)
            app.modal = None
        ui.same_line(10.0)
        if ui.button("cancel"):
            app.modal = None
        ui.modal_end()


# ── frame -------------------------------------------------------------------
def submit(app, ui, w, h, now):
    ui.rect_filled(0, 0, w, h, BG)
    rail(app, ui, w, h, now)
    topbar(app, ui, w, now)
    status_bar(app, ui, w, h)

    views = [dashboard, optimize, profiles, stub_view, stub_view, stub_view,
             monitor, stub_view, settings]
    views[app.view](app, ui, w, h, now)

    # job progress tick
    if app.job:
        label, p = app.job[0], app.job[1]
        p = min(1.0, p + 0.12)
        app.job = (label, p, False) if p < 1.0 else None

    draw_modal(app, ui, w, h)


def run_headless(out_dir):
    app = App()
    ui = prismgui.Context(theme="dark")
    w, h = 1280.0, 800.0
    os.makedirs(out_dir, exist_ok=True)
    for view in range(3):
        app.view = view
        app.cov = 100.0 * len(app.applied) / len(TWEAKS)
        ui.begin_frame(w, h, time_seconds=1.0)
        submit(app, ui, w, h, 1.0)
        ui.end_frame()
        buf = ui.render(int(w), int(h))
        path = os.path.join(out_dir, f"void_{view}.png")
        prismgui.write_png(path, bytes(buf), int(w), int(h))
        print("wrote", path)


def run_live(gpu="auto"):
    import ctypes
    win = prismgui.PlatformWindow(title="VOID", width=1280, height=800,
                                  resizable=True, high_dpi=True)
    ui = prismgui.Context(theme="dark")
    app = App()
    device = None
    if gpu not in ("software", "off"):
        try:
            device = prismgui.GpuDevice(win, api=gpu)
            print(f"rendering with {device.backend()} backend")
        except RuntimeError as exc:
            print(f"{exc} — falling back to software rasterizer")
    else:
        print("rendering with software rasterizer")

    w = h = 0
    dirty = True
    while not win.should_close():
        events = win.poll_events()
        for ev in events:
            if ev.type == prismgui.PRISM_EVENT_WINDOW_CLOSE:
                win.request_close()
            # number keys switch views
            if ev.type == prismgui.PRISM_EVENT_KEY and ev.data.key.pressed:
                code = ev.data.key.key
                if ord("1") <= code <= ord("9"):
                    app.view = code - ord("1")
        ww, wh = win.size()
        nw, nh = max(1, int(ww)), max(1, int(wh))
        if (nw, nh) != (w, h):
            w, h = nw, nh
            if device is not None:
                device.resize(w, h)
            dirty = True
        if events:
            dirty = True
        if app.job:
            dirty = True
        now = time.time() - app.t0
        if dirty:
            ui.begin_frame(float(w), float(h), time_seconds=now)
            for ev in events:
                ui.push_event(ev)
            submit(app, ui, float(w), float(h), now)
            ui.end_frame()
            if device is not None:
                device.render(ui)
                device.present()
            else:
                buf = ui.render(w, h)
                win.present(bytes(buf), w, h)
            dirty = app.motion and app.view in (0, 6)  # live animations
        else:
            time.sleep(0.01)
    if device is not None:
        device.close()
    print("window closed")


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--live", action="store_true", help="interactive native window")
    ap.add_argument("--out", default=".", help="PNG output directory (headless)")
    ap.add_argument("--gpu", default="auto",
                    choices=["auto", "gl", "opengl", "vk", "vulkan", "software", "off"])
    args = ap.parse_args()
    if args.live:
        run_live(gpu=args.gpu)
    else:
        run_headless(args.out)


if __name__ == "__main__":
    main()
