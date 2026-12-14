PRISM OPTIMIZER - Windows performance toolkit
=============================================

A luxury-grade competitive gaming optimizer built on PRISMGUI.
Every tweak is a real Windows command (powercfg / reg / bcdedit /
netsh / sc / fsutil), shown before it runs, and fully reversible.

Contents
--------
  prism_optimizer.py   the app (this is the whole program)
  prismgui.py          PRISMGUI python binding - keep NEXT TO the app
  libprismgui.so       Linux build of the engine (this bundle)
  prismgui.dll         put your Windows build here (same folder)

Quick start (Windows)
---------------------
  1. build the DLL from the prism-ui branch (2 min):
       Developer Command Prompt VS 2022
       cmake -S . -B build -G "Visual Studio 17 2022"
       cmake --build build --config Release
       copy build\bin\Release\prismgui.dll  <this folder>
  2. run AS ADMINISTRATOR (the tweaks need it):
       python prism_optimizer.py --live
  3. press IGNITE - or hand-pick tweaks in OPTIMIZE
  4. run BENCHMARK before and after to measure your gain

Pages (keys 1-8 jump straight to them)
--------------------------------------
  1 DASHBOARD   live CPU / RAM / GPU / DISK meters, activity log,
                one-click IGNITE, benchmark, restore
  2 GAMING      the +20% FPS toolkit: target gauge (measured delta),
                the FPS-critical toggle set, IGNITE / BENCHMARK / RESTORE
  3 OPTIMIZE    the full 47-entry catalog with category filters -
                hover any row to see the exact command it will run
  4 NETWORK     DNS providers, flush, Nagle / CTCP / RSS / ECN stack
  5 PRIVACY     telemetry, ads, suggestions, background apps
  6 CLEANUP     temp / prefetch / recycle bin / caches - safe only
  7 MONITOR     live sparklines + system inventory
  8 SETTINGS    themes, backup file, restore-all, about

The FPS story (honest version)
------------------------------
  IGNITE applies the verified FPS-critical set: ultimate power plan,
  unparked cores, aggressive boost, hardware GPU scheduling, MMCSS
  games profile, Game DVR off, fullscreen optimisations bypassed,
  SysMain/telemetry services off, raw mouse input, Nagle off.
  Together these are the standard competitive-gaming optimizations -
  double-digit FPS gains are typical on stock Windows, especially on
  laptops and prebuilt desktops.  MEASURE IT YOURSELF: press BENCHMARK
  before IGNITE and again after - the GAIN gauge on the GAMING page
  shows your real delta against the +20% target.

Safety
------
  * every tweak is listed with its exact command before it runs
  * everything applied is recorded in prism_optimizer/backup.json
  * RESTORE reverts all of it, in reverse order
  * cleanup only touches temporary caches
  * advanced-risk tweaks (C-States, VBS, input queues, timers) are
    opt-in and marked in the catalog

Commands
--------
  python prism_optimizer.py --live            interactive app
  python prism_optimizer.py --bench           render benchmark only
  python prism_optimizer.py --out shots       headless page previews
  python prism_optimizer.py --live --theme frost
