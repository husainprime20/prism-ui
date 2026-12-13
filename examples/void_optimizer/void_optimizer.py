#!/usr/bin/env python3
"""VOID // a luxury-grade competitive gaming optimizer - PRISMGUI edition.

The VOID-OPTIMIZER application rebuilt on the PRISMGUI framework (the
original is a Rust/egui app).  App chrome is composed from the canvas API
with vector icons and an ambient particle field; the working surface uses
the full widget set: scroll regions, collapsing catalog sections, tabs,
dropdowns, tooltips, toasts, modals, sparklines, ring gauges, metric
cards and scaled display numerals.

Usage:
    python void_optimizer.py --out DIR      headless PNG renders
    python void_optimizer.py --live         interactive native window
    python void_optimizer.py --live --gpu dx11  force Direct3D 11 (or vk/gl/software)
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
BG      = Color(0.016, 0.016, 0.020)
INK     = Color(0.035, 0.035, 0.043)
INK_TOP = Color(0.052, 0.052, 0.062)
RAIL    = Color(0.022, 0.022, 0.029)
TXT     = Color(0.965, 0.965, 0.969)
DIM     = Color(0.620, 0.620, 0.647)
FAINT   = Color(0.439, 0.439, 0.471)
GHOST   = Color(0.306, 0.306, 0.337)
LINE    = Color(0.102, 0.102, 0.118)
LINE2   = Color(0.180, 0.180, 0.208)
WHITE   = Color(1.0, 1.0, 1.0)
BAR     = Color(0.42, 0.31, 0.95)     # violet accent (like the original)
BAR_TOP = Color(0.62, 0.48, 1.0)
ACC_OK  = Color(0.30, 0.78, 0.42)
ACC_WARN= Color(0.92, 0.66, 0.22)

RAIL_W = 236.0
PAD = 22.0
VERSION = "0.7.0-prism"

# ── the catalog (representative slice of the real engine) ────────────────────
TWEAKS = [
    ("timer.res",    "Kernel",   "Timer resolution", "1 ms system clock tick for tighter frame pacing.", 1),
    ("tsc.policy",   "Kernel",   "TSC sync policy",  "Pin invariant TSC reads across cores.", 2),
    ("hags",         "Kernel",   "Hardware GPU scheduling", "Offload preemption to the GPU driver.", 1),
    ("sched.bias",   "Kernel",   "Foreground boost bias", "Favor the game thread in the scheduler.", 1),
    ("nagle",        "Network",  "Disable Nagle",    "Send small packets immediately - lower latency.", 1),
    ("throttle.idx", "Network",  "Throttling index", "Remove the connection throttling index.", 1),
    ("rss",          "Network",  "Receive-side scaling", "Spread NIC load across cores.", 1),
    ("power.ultimate","Profiles","Ultimate power plan", "No core parking, no clock ramps.", 1),
    ("gpu.pstate",   "Optimize", "GPU p-state lock", "Hold the highest performance level.", 2),
    ("mmcss",        "Optimize", "MMCSS game class", "Multimedia class scheduler - games first.", 1),
    ("fse",          "Free Fire","Fullscreen exclusive", "Bypass the compositor in the emulator.", 2),
    ("core.pin",     "Free Fire","Emulator core pin", "Pin the emulator to the fastest CCD.", 2),
    ("mouse.raw",    "Aim Lab",  "Raw input path",   "Unaccelerated, unfiltered mouse input.", 1),
]

PROFILES = [
    ("esports",     "Esports set", "Minimum latency, telemetry off, absolute focus.", 9),
    ("competitive", "Ignite",      "Aggressive clocks, aggressive scheduling.", 12),
    ("quiet",       "Quiet",       "Background downloads and updates are silenced.", 6),
]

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
     "Nagle, throttling index and queue shape - 40 ms versus 20 ms."),
    ("Kernel", "deep system",
     "Timer resolution, TSC policy, HAGS, scheduler bias."),
    ("Monitor", "live telemetry",
     "One-second telemetry, sleep-jitter benchmark, live process boost."),
    ("Aim Lab", "sensitivity",
     "Convert sensitivity between games and run the warm-up ladder."),
    ("Settings", "presets & engine",
     "Sound, motion, safety rails and the exact machine report."),
]

ICONS = ["grid", "sliders", "layers", "target", "nodes", "shield",
         "activity", "crosshair", "gear"]


# ── vector icons (16x16 box) ────────────────────────────────────────────────
def icon(ui, name, x, y, c):
    if name == "grid":
        for dx in (0, 9):
            for dy in (0, 9):
                ui.rect_filled(x + dx, y + dy, 6, 6, c, 1.5)
    elif name == "sliders":
        for i, dy in enumerate((2, 7, 12)):
            ui.line(x, y + dy, x + 15, y + dy, c, 1.4)
            kx = (4, 10, 7)[i]
            ui.circle_filled(x + kx, y + dy, 2.2, c)
    elif name == "layers":
        for i in range(3):
            ui.rect_border(x + i * 2, y + 2 + i * 4, 13, 7, c, 1.5, 1.2)
    elif name == "target":
        ui.circle_outline(x + 8, y + 8, 7, c, 1.3)
        ui.circle_outline(x + 8, y + 8, 3, c, 1.3)
        ui.circle_filled(x + 8, y + 8, 1.2, c)
    elif name == "nodes":
        ui.line(x + 3, y + 4, x + 13, y + 8, c, 1.1)
        ui.line(x + 3, y + 4, x + 8, y + 13, c, 1.1)
        ui.line(x + 13, y + 8, x + 8, y + 13, c, 1.1)
        for px, py in ((3, 4), (13, 8), (8, 13)):
            ui.circle_filled(x + px, y + py, 2.2, c)
    elif name == "shield":
        ui.arc(x + 8, y + 8, 6.6, -2.356, 2.356, c, 1.3)   # right side arc
        ui.arc(x + 8, y + 8, 6.6, 2.356, 3.927, c, 1.3)    # bottom
        ui.line(x + 2, y + 3, x + 8, y + 1, c, 1.3)
        ui.line(x + 14, y + 3, x + 8, y + 1, c, 1.3)
        ui.line(x + 8, y + 5, x + 8, y + 11, c, 1.3)
    elif name == "activity":
        ui.line(x, y + 8, x + 4, y + 8, c, 1.3)
        ui.line(x + 4, y + 8, x + 6, y + 3, c, 1.3)
        ui.line(x + 6, y + 3, x + 9, y + 13, c, 1.3)
        ui.line(x + 9, y + 13, x + 11, y + 8, c, 1.3)
        ui.line(x + 11, y + 8, x + 15, y + 8, c, 1.3)
    elif name == "crosshair":
        ui.circle_outline(x + 8, y + 8, 5.5, c, 1.3)
        for dx, dy in ((0, -8), (0, 8), (-8, 0), (8, 0)):
            ui.line(x + 8 + dx * 0.55, y + 8 + dy * 0.55,
                    x + 8 + dx, y + 8 + dy, c, 1.3)
    elif name == "gear":
        ui.circle_outline(x + 8, y + 8, 4.2, c, 1.3)
        for k in range(8):
            a = k * math.pi / 4
            ui.line(x + 8 + math.cos(a) * 5.4, y + 8 + math.sin(a) * 5.4,
                    x + 8 + math.cos(a) * 7.2, y + 8 + math.sin(a) * 7.2, c, 1.3)


# ── reusable surfaces ───────────────────────────────────────────────────────
def card(ui, x, y, w, h, hover=0.0):
    """VOID card: layered shadow + gradient body + double hairline."""
    ui.rect_filled(x + 2, y + 4, w, h, Color(0, 0, 0, 0.35), 10)
    top = Color(INK_TOP.r + 0.012 * hover, INK_TOP.g + 0.012 * hover,
                INK_TOP.b + 0.014 * hover)
    ui.rect_gradient(x, y, w, h, top, INK, 10)
    ui.rect_border(x, y, w, h, LINE, 10)
    ui.rect_border(x + 1, y + 1, w - 2, h - 2,
                   Color(LINE2.r, LINE2.g, LINE2.b, 0.35), 9)


def micro_label(ui, x, y, text, c=GHOST):
    ui.canvas_text(x, y, text.upper(), c, 1.0)


def toggle(ui, x, y, on, tid):
    """VOID pill toggle (AMBIENT switch).  Returns True when clicked."""
    w, h = 34.0, 18.0
    ui.set_cursor(x, y)
    clicked = ui.invisible_button(tid, w, h)
    if on:
        ui.rect_filled(x, y, w, h, Color(BAR.r, BAR.g, BAR.b, 0.85), h / 2)
        ui.circle_filled(x + w - 9.5, y + h / 2, 6.8, WHITE)
    else:
        ui.rect_filled(x, y, w, h, Color(1, 1, 1, 0.14), h / 2)
        ui.circle_filled(x + 9.5, y + h / 2, 6.8, Color(0.75, 0.75, 0.78))
    return clicked


def stat_card(ui, x, y, w, h, name, sub, value, unit, frac, note):
    card(ui, x, y, w, h)
    micro_label(ui, x + 16, y + 14, name)
    ui.canvas_text(x + 16, y + 32, sub, GHOST)
    ui.canvas_text(x + w - 90, y + 30, value, TXT, 2.6)
    ui.canvas_text(x + w - 26, y + 44, unit, FAINT)
    # gradient bar with marker
    bx, by, bw = x + 16, y + h - 42, w - 32
    ui.rect_filled(bx, by, bw, 5, LINE2, 2.5)
    ui.rect_gradient(bx, by, bw * max(0.02, frac), 5, BAR_TOP, BAR, 2.5)
    ui.circle_filled(bx + bw * max(0.02, frac), by + 2.5, 3.2, WHITE)
    ui.canvas_text(x + 16, y + h - 24, note, GHOST)
    ui.canvas_text(x + w - 60, y + h - 24, f"{frac * 100:.0f}%", FAINT)


def check_row(ui, x, y, ok, label, value):
    ui.circle_filled(x + 4, y + 6, 3.2, ACC_OK if ok else ACC_WARN)
    ui.canvas_text(x + 14, y, label, TXT if not ok else FAINT)
    ui.canvas_text(x + 14, y + 17, value, GHOST)


# ── app state ───────────────────────────────────────────────────────────────
class App:
    def __init__(self):
        self.view = 0
        self.t0 = time.time()
        self.applied = set()
        self.motion = True
        self.sound = True
        self.guard = True
        self.ambient = True
        self.cov = 0.0
        self.modal = None
        self.open_sections = {"Kernel": True}
        self.profile_sel = 0
        self.quality_sel = 1
        self.telemetry = [random.uniform(8, 14) for _ in range(48)]
        self.jitter_hist = [random.uniform(0.2, 0.9) for _ in range(48)]
        self.job = None
        self.particles = [(random.uniform(0, 1), random.uniform(0, 1),
                           random.uniform(0.25, 1.0), random.uniform(0, 6.28))
                          for _ in range(42)]

    def apply_tweak(self, ui, tid):
        self.applied.add(tid)
        ui.toast(f"applied · {tid}", kind=1)

    def revert_all(self, ui):
        self.applied.clear()
        ui.toast("every change reverted", kind=0)

    def confirm(self, kicker, title, body, plan, ok, action):
        self.modal = (kicker, title, body, plan, ok, action)


# ── chrome ------------------------------------------------------------------
def ambient(app, ui, w, h, now):
    if not (app.ambient and app.motion):
        return
    for i, (px, py, speed, phase) in enumerate(app.particles):
        x = (px * w + math.sin(now * 0.12 + phase) * 26.0) % w
        y = (py * h + now * 6.0 * speed) % h
        tw = 0.5 + 0.5 * math.sin(now * (0.7 + speed) + phase * 3.0)
        ui.circle_filled(x, y, 1.0 + speed, Color(1, 1, 1, 0.035 + 0.075 * tw))


def rail(app, ui, w, h, now):
    ui.rect_filled(0, 0, RAIL_W, h, RAIL)
    ui.line(RAIL_W, 0, RAIL_W, h, LINE, 1.0)

    # hex mark + wordmark
    cx, cy = PAD + 14, 30
    for k in range(6):
        a0 = k * math.pi / 3 + math.pi / 6
        a1 = (k + 1) * math.pi / 3 + math.pi / 6
        ui.line(cx + math.cos(a0) * 13, cy + math.sin(a0) * 13,
                cx + math.cos(a1) * 13, cy + math.sin(a1) * 13, LINE2, 1.4)
    ui.circle_outline(cx, cy, 5.0, TXT, 1.3)
    ui.canvas_text(PAD + 40, 18, "VOID", TXT, 1.45)
    pulse = 0.5 + 0.5 * math.sin(now * 1.5) if app.motion else 1.0
    ui.circle_filled(RAIL_W - PAD, 22, 2.6, Color(1, 1, 1, 0.28 + 0.62 * pulse))
    ui.canvas_text(PAD + 40, 42, VERSION, GHOST)
    ui.canvas_text(PAD + 40, 56, "pc optimization", GHOST)

    ui.line(PAD, 84, RAIL_W - PAD, 84, LINE, 1.0)
    micro_label(ui, PAD, 96, "main")

    y = 118.0
    for i, (title, _k, _hint) in enumerate(VIEWS):
        active = app.view == i
        ui.set_cursor(PAD, y)
        hit = ui.invisible_button(f"##nav{i}", RAIL_W - PAD * 2.0, 30.0)
        if active:
            ui.rect_filled(PAD, y + 4, 2.5, 22, TXT, 1.25)
            ui.rect_filled(PAD + 10, y, RAIL_W - PAD * 2.0 - 10, 30,
                           Color(1, 1, 1, 0.055), 7)
        icon(ui, ICONS[i], PAD + 18, y + 7, TXT if active else FAINT)
        ui.canvas_text(PAD + 46, y + 8, title, TXT if active else FAINT)
        ui.canvas_text(RAIL_W - PAD - 22, y + 9, f"0{i + 1}", GHOST)
        if hit:
            app.view = i
        y += 32.0

    # ── signal block ──
    sy = h - 178
    ui.line(PAD, sy - 12, RAIL_W - PAD, sy - 12, LINE, 1.0)
    micro_label(ui, PAD, sy, "signal")
    if toggle(ui, PAD, sy + 18, app.ambient, "##ambient"):
        app.ambient = not app.ambient
    ui.canvas_text(PAD + 46, sy + 16, "AMBIENT", TXT)
    ui.canvas_text(PAD + 46, sy + 31, "Nocturne", GHOST)
    # equalizer
    for i in range(22):
        amp = 3.0 + 8.0 * abs(math.sin(now * (0.8 + i * 0.09) + i)) if app.motion else 6.0
        ui.rect_filled(PAD + i * 8.4, sy + 62 - amp, 3.0, amp, LINE2, 1.5)
    ui.set_cursor(PAD, sy + 76)
    ui.slider_sized("##amb", 0.6, 0.0, 1.0, RAIL_W - PAD * 2.0, "%.2f")

    ui.circle_filled(PAD + 4, sy + 128, 2.6, GHOST)
    ui.canvas_text(PAD + 14, sy + 121, "AWAITING ORDERS", GHOST)

    # user card
    uy = h - 52
    ui.circle_filled(PAD + 14, uy + 12, 13, Color(1, 1, 1, 0.10))
    ui.canvas_text(PAD + 10, uy + 5, "N", TXT)
    ui.canvas_text(PAD + 36, uy + 2, "NOVA", TXT)
    ui.canvas_text(PAD + 36, uy + 18, "administrator", GHOST)
    icon(ui, "gear", RAIL_W - PAD - 14, uy + 6, GHOST)


def topbar(app, ui, w, now):
    x = RAIL_W + PAD
    title, kicker, hint = VIEWS[app.view]
    micro_label(ui, x, 24, f"/  {kicker}")
    ui.canvas_text(x, 42, title, TXT, 1.9)
    ui.canvas_text(x, 88, hint, FAINT)
    # right stats
    ui.canvas_text(w - PAD - 210, 26, "CPU", GHOST)
    ui.canvas_text(w - PAD - 210, 40, "1", TXT, 1.8)
    ui.canvas_text(w - PAD - 140, 26, "RAM", GHOST)
    ui.canvas_text(w - PAD - 140, 40, "57", TXT, 1.8)
    ui.rect_filled(w - PAD - 62, 28, 52, 22, Color(1, 1, 1, 0.07), 6)
    ui.canvas_text(w - PAD - 52, 33, "DARK", DIM)
    ui.line(x, 112, w - PAD, 112, LINE, 1.0)

    if app.job:
        label, progress, _ = app.job
        ui.canvas_text(x, 122, label, FAINT)
        ui.rect_filled(x, 140, w - x - PAD, 3.0, LINE2, 1.5)
        ui.rect_filled(x, 140, (w - x - PAD) * progress, 3.0, TXT, 1.5)


def status_bar(app, ui, w, h):
    y = h - 34.0
    ui.line(RAIL_W, y, w, y, LINE, 1.0)
    ui.canvas_text(RAIL_W + PAD, y + 10,
                   f"VOID {VERSION}   ·   DISCORD - linked   ·   "
                   f"GUARD {len(app.applied)} edits watched", GHOST)
    ui.canvas_text(w - PAD - 220, y + 10, "press 1-9 to switch views", GHOST)


# ── views -------------------------------------------------------------------
def dashboard(app, ui, w, h, now):
    x = RAIL_W + PAD
    total = len(TWEAKS)
    applied = len(app.applied)
    target = 100.0 * applied / total
    app.cov += (target - app.cov) * 0.12

    # stat row
    sy = 132.0
    cw = (w - RAIL_W - PAD * 3.0) / 4.0 - 10.0
    stats = [("cpu", "12 threads · 5.2 ghz", "6", "%", 0.06, "average"),
             ("ram", "32 gb · 6000 mt/s", "57", "%", 0.57, "average"),
             ("disk", "volume c: · 93/238 gb", "39", "%", 0.39, "average"),
             ("gpu", "rtx · 52°c", "41", "%", 0.41, "upload")]
    for i, (name, sub, val, unit, frac, note) in enumerate(stats):
        stat_card(ui, x + i * (cw + 13), sy, cw, 150, name, sub, val, unit,
                  frac, note)

    # coverage card + VOID score ring
    cy = sy + 166
    card(ui, x, cy, cw * 2 + 13, 128)
    micro_label(ui, x + 16, cy + 14, "catalog coverage")
    ui.canvas_text(x + 16, cy + 38, f"{app.cov:.0f}", TXT, 3.1)
    ui.canvas_text(x + 16 + 92, cy + 58, "%", FAINT, 1.6)
    ui.canvas_text(x + 16, cy + 96,
                   f"{applied} applied · {applied} verified on this machine · "
                   f"{len(PROFILES)} profiles", GHOST)
    score = 0.55 + 0.35 * min(1.0, app.cov / 100.0)
    card(ui, x + cw * 2 + 26, cy, cw + 0, 128)
    ui.set_cursor(x + cw * 2 + 26, cy + 10)
    ui.ring_gauge(score, 92.0, f"{score * 1000:.0f}", "VOID score")

    # actions
    ay = cy + 142
    ui.set_cursor(x, ay)
    if ui.button("match mode"):
        for tid, *_ in TWEAKS[:6]:
            app.applied.add(tid)
        ui.toast("match mode - 6 changes staged", kind=1)
    ui.same_line(10.0)
    if ui.button("esports set"):
        app.confirm("loadout", "Apply the esports set?",
                    "Nine curated changes for minimum latency.",
                    ["telemetry is disabled", "power plan switches to Ultimate",
                     "background apps are paused"], "Apply set", "profile.esports")
    ui.same_line(10.0)
    if ui.button("ignite"):
        app.confirm("loadout", "Apply the competitive set?",
                    "Twelve aggressive changes. Slightly higher risk.",
                    ["GPU p-state lock engages", "MMCSS game class",
                     "core parking disabled"], "Ignite", "profile.competitive")
    ui.same_line(10.0)
    if ui.button("revert everything"):
        app.confirm("safety", "Revert every applied change?",
                    "Every entry in the applied stack is restored to its "
                    "pre-VOID value.",
                    ["registry values are deleted or reset to defaults",
                     "services are re-enabled and started",
                     "power plan returns to Balanced"], "Revert all", "revert.all")

    # pre-flight + right column
    fy = ay + 46
    fw = cw * 2 + 13
    card(ui, x, fy, fw, 176)
    micro_label(ui, x + 16, fy + 14, "pre-flight")
    ui.rect_filled(x + 110, fy + 10, 64, 18, Color(1, 1, 1, 0.08), 9)
    ui.canvas_text(x + 122, fy + 13, "4 OPEN", DIM)
    checks = [("elevated", "token is elevated", True),
              ("power plan", "CoreVeeAir's", "power.ultimate" in app.applied),
              ("kernel timer", "1.000 ms", True),
              ("sleep jitter", "not measured", False),
              ("handshake rtt", "net lab not run", False),
              ("emulator", "found", True)]
    for i, (label, value, ok) in enumerate(checks):
        col = i % 3
        row = i // 3
        check_row(ui, x + 16 + col * (fw / 3.0), fy + 52 + row * 58, ok,
                  label, value)

    jx = x + fw + 13
    card(ui, jx, fy, w - PAD - jx, 176)
    micro_label(ui, jx + 16, fy + 14, "applied stack")
    ui.rect_filled(jx + w - PAD - jx - 74, fy + 10, 58, 18, Color(1, 1, 1, 0.08), 9)
    ui.canvas_text(jx + w - PAD - jx - 64, fy + 13, f"{applied}/85", DIM)
    if applied == 0:
        ui.canvas_text(jx + 16, fy + 56, "Nothing applied yet.", FAINT)
        ui.canvas_text(jx + 16, fy + 78, "Engines are on standby.", FAINT)
    else:
        yy = fy + 52
        for tid in list(app.applied)[:3]:
            ui.circle_filled(jx + 20, yy + 6, 2.6, ACC_OK)
            ui.canvas_text(jx + 30, yy, tid, FAINT)
            yy += 24
    micro_label(ui, jx + 16, fy + 132, "journal")
    ui.canvas_text(jx + 16, fy + 150, "19:11:40  engine start", GHOST)

    # telemetry strip
    ty = fy + 190
    micro_label(ui, x, ty, "frame time · last 48 s")
    ui.set_cursor(x, ty + 18)
    ui.sparkline(app.telemetry, width=fw)


def optimize(app, ui, w, h, now):
    x = RAIL_W + PAD
    ui.set_cursor(x, 132)
    ui.scroll_begin("catalog", h - 190.0)
    for cat in ["Optimize", "Kernel", "Network", "Free Fire", "Aim Lab"]:
        open_ = app.open_sections.get(cat, False)
        if ui.collapsing(cat, open_):
            app.open_sections[cat] = True
            for tid, _c, name, desc, risk in category_of(cat):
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


def profiles_view(app, ui, w, h, now):
    x = RAIL_W + PAD
    y = 132.0
    cw = (w - RAIL_W - PAD * 3.0) / 3.0
    for i, (pid, name, desc, count) in enumerate(PROFILES):
        cx = x + i * (cw + 13)
        card(ui, cx, y, cw, 170)
        micro_label(ui, cx + 16, y + 16, "loadout")
        ui.canvas_text(cx + 16, y + 40, name, TXT, 1.5)
        ui.canvas_text(cx + 16, y + 76, f"{count} changes", FAINT)
        ui.canvas_text(cx + 16, y + 98, desc[:44], GHOST)
        ui.set_cursor(cx + 16, y + 122)
        if ui.button(f"apply##{pid}"):
            app.confirm("loadout", f"Apply the {name.lower()}?", desc,
                        [f"{count} changes will be written",
                         "a restore point is captured first"],
                        "Apply", f"profile.{pid}")
        ui.same_line(10.0)
        if ui.button(f"inspect##{pid}"):
            ui.toast(f"inspect · {pid}", kind=0)


def monitor_view(app, ui, w, h, now):
    x = RAIL_W + PAD
    sy = 132.0
    cw = (w - RAIL_W - PAD * 3.0) / 4.0 - 10.0
    stats = [("cpu", "12 threads", "6", "%", 0.06),
             ("gpu", "rtx · 52°c", "41", "%", 0.41),
             ("ram", "32 gb", "9.4", "gb", 0.29),
             ("temp", "tctl", "61", "°c", 0.61)]
    for i, (name, sub, val, unit, frac) in enumerate(stats):
        stat_card(ui, x + i * (cw + 13), sy, cw, 132, name, sub, val, unit,
                  frac, "live")
    ty = sy + 148
    micro_label(ui, x, ty, "frame time · last 48 s")
    ui.set_cursor(x, ty + 18)
    ui.sparkline(app.telemetry, width=min(520.0, w - RAIL_W - PAD * 2.0 - 180))
    micro_label(ui, x, ty + 70, "sleep jitter · benchmark")
    ui.set_cursor(x, ty + 88)
    ui.sparkline(app.jitter_hist, width=min(520.0, w - RAIL_W - PAD * 2.0 - 180))
    ui.set_cursor(x + w - RAIL_W - PAD - 150, ty + 20)
    ui.ring_gauge(min(1.0, app.telemetry[-1] / 20.0), 110.0, "ms", "live")
    ui.set_cursor(x, ty + 150)
    if ui.button("run sleep-jitter benchmark"):
        app.job = ("benchmarking", 0.0)
        ui.toast("sleep-jitter benchmark started", kind=0)
    ui.same_line(10.0)
    if ui.button("boost foreground"):
        ui.toast("foreground process boosted", kind=1)


def settings_view(app, ui, w, h, now):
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
    ui.set_cursor(x, 200)
    if app.profile_sel == 0:
        app.sound = ui.checkbox("interface sounds", app.sound)
        app.motion = ui.checkbox("motion & animations", app.motion)
        app.ambient = ui.checkbox("ambient particles", app.ambient)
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
                        "a game starts.", 460)
        ui.combo("poll interval", ["1 s", "3 s", "5 s", "10 s"], 1)


STUBS = {
    3: [("emulator detection", "BlueStacks / MSI App Player / LDPlayer"),
        ("core pinning", "fastest CCD, threads 0-7"),
        ("priority class", "HIGH_PRIORITY_CLASS")],
    4: [("Nagle (TcpNoDelay)", "disabled - small packets leave immediately"),
        ("throttling index", "removed"),
        ("RSS queues", "spread across cores")],
    5: [("timer resolution", "1.000 ms"),
        ("TSC sync policy", "invariant, cross-checked"),
        ("HAGS", "enabled")],
    7: [("sensitivity converter", "Valorant -> CS2: ×3.18"),
        ("warm-up ladder", "tracking · flick · target switch"),
        ("raw input", "unaccelerated path")],
}


def stub_view(app, ui, w, h, now):
    x = RAIL_W + PAD
    name = VIEWS[app.view][0]
    y = 132.0
    for label, value in STUBS[app.view]:
        card(ui, x, y, w - RAIL_W - PAD * 2.0, 62)
        ui.canvas_text(x + 16, y + 12, label.upper(), GHOST)
        ui.canvas_text(x + 16, y + 32, value, TXT)
        y += 76
    ui.set_cursor(x, y + 12)
    if ui.button("apply all"):
        ui.toast(f"{name.lower()} - all applied", kind=1)
    ui.same_line(10.0)
    if ui.button("revert"):
        ui.toast(f"{name.lower()} - reverted", kind=0)


def category_of(name):
    return [t for t in TWEAKS if t[1] == name]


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
    ambient(app, ui, w, h, now)
    rail(app, ui, w, h, now)
    topbar(app, ui, w, now)
    status_bar(app, ui, w, h)

    views = [dashboard, optimize, profiles_view, stub_view, stub_view, stub_view,
             monitor_view, stub_view, settings_view]
    views[app.view](app, ui, w, h, now)

    if app.job:
        label, p = app.job[0], app.job[1]
        p = min(1.0, p + 0.12)
        app.job = (label, p, False) if p < 1.0 else None

    draw_modal(app, ui, w, h)


def run_headless(out_dir):
    app = App()
    ui = prismgui.Context(theme="dark", dpi_scale=4.0)
    w, h = 1280.0, 800.0
    os.makedirs(out_dir, exist_ok=True)
    for view in (0, 1, 2, 6):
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
    win = prismgui.PlatformWindow(title="VOID", width=1280, height=800,
                                  resizable=True, high_dpi=True)
    ui = prismgui.Context(theme="dark", dpi_scale=4.0)
    app = App()
    device = None
    if gpu not in ("software", "off"):
        try:
            device = prismgui.GpuDevice(win, api=gpu)
            print(f"rendering with {device.backend()} backend")
        except RuntimeError as exc:
            print(f"{exc} - falling back to software rasterizer")
    else:
        print("rendering with software rasterizer")

    w = h = 0
    dirty = True
    while not win.should_close():
        events = win.poll_events()
        for ev in events:
            if ev.type == prismgui.PRISM_EVENT_WINDOW_CLOSE:
                win.request_close()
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
            dirty = app.motion and (app.ambient or app.view in (0, 6))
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
                    choices=["auto", "gl", "opengl", "vk", "vulkan", "dx11", "d3d11",
                             "software", "off"])
    args = ap.parse_args()
    if args.live:
        run_live(gpu=args.gpu)
    else:
        run_headless(args.out)


if __name__ == "__main__":
    main()
