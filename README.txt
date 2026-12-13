PRISMGUI STRESS - full-surface torture test
===========================================

Contents
--------
  prism_stress.py     the stress app (92-API coverage driver)
  prismgui.py         the Python binding (keep it NEXT TO prism_stress.py)
  libprismgui.so      Linux build of the PRISMGUI core (this bundle)
  prismgui.dll        put your Windows build here (same folder)
  stress_out/         sample renders, one per theme (8 PNGs;
                      10 in newer builds: + aurora, frost)
  README.txt          this file

Everything runs from this one folder - no install, no PYTHONPATH.

What it does
------------
Exercises EVERYTHING the framework ships and prints a coverage report:

  text        8/8    every text style (plain, colored, scaled, wrapped,
                     heading, micro, label-separator, separator)
  buttons     8/8    button, sized, all 5 variants, invisible, checkbox,
                     radio, toggle, segmented
  values     10/10   slider (float/sized/int/vertical/range), drag,
                     input_text, combo, progress_bar, spinner
  structure  16/16   panels, tabs, collapsing, scroll (60 rows), cards,
                     indent/unindent, same_line, cursor, dummy, item_rect
  overlays    5/5    tooltip, item tooltip, toast, modal open/close
  menus/tree 11/11   menu bar + dropdowns (shortcuts, selection dots),
                     trees (3 levels), tables (rows/columns)
  canvas      8/8    filled/gradient/bordered rects, lines, circles,
                     arcs, canvas text
  data viz    3/3    ring gauge, metric, sparkline
  theming     3/3    set_theme + live theme_color/theme_float mutation
                      (10 themes: dark light void dracula nord emerald
                       ember violet aurora frost - aurora/frost are the
                       liquid-glass showcase themes)
  effects     3/3    all post effects + custom GLSL + custom HLSL
  retained   11/11   Window/VLayout/HLayout/Label/Button/Checkbox/Slider,
                     callbacks, handle_event, paint, render
  runtime     6/6    begin/end_frame, push_event, render, write_png, run
                     (the `run` item requires a display: use --live)

Live keys
---------
  1 .. 9      theme: dark light void dracula nord emerald ember violet aurora
  0           theme: frost
  T           cycle tab          E: cycle post effect       ESC: quit

The app draws an ambient desktop wallpaper behind the UI - glass panels
blur and tint it (software path) or show it through translucent fills
(GPU paths).  Void keeps a flat background for pixel-exact legacy parity.

Headless runs auto-cycle every tab, subtab, modal, theme and effect so one
command touches the whole surface.  The last frame settles on CONTROLS with
the File menu open (that shot also proved the dropdown renders topmost).

How to run
----------
  python prism_stress.py --out out              # headless PNGs + coverage
  python prism_stress.py --bench --frames 240   # software fps + RSS
  python prism_stress.py --live                 # interactive (prismgui.run)
  python prism_stress.py --live --gpu dx11      # force a GPU backend
  python prism_stress.py --out out --theme void --dpi 2

Library location (first match wins)
-----------------------------------
  1. PRISMGUI_LIB environment variable (full path to the library)
  2. next to this script (libprismgui.so / prismgui.dll / libprismgui.dylib)
  3. ../prism-ui/build/... common build outputs

Windows
-------
This bundle carries the Linux library.  For Windows, build the DLL (2 min):

  Developer Command Prompt VS 2022
  cd <prism-ui branch>
  cmake --build build --config Release
  copy build\bin\Release\prismgui.dll  <this folder>

The script auto-loads prismgui.dll from its own folder (platform-native
library first).  Then:  python prism_stress.py --live --gpu dx11

Reference numbers (this sandbox, software rasterizer)
-----------------------------------------------------
  retained mode       rendered=ok, button click callback fires
  bench 1280x1060     ~285 ms/frame software for the full torture scene
                      (250-row scroll, all widgets, effect + theme rebuilds
                      every few frames).  GPU backends are 100x+ faster.
  coverage            91/92 headless (92/92 with --live), 0 crashes
