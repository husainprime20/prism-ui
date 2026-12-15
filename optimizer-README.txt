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
  1. put ALL of these files in ONE folder:
       prism_optimizer.py   prismgui.py   setup.bat
  2. run setup.bat once  (needs VS 2022 + CMake + internet)
       it downloads the PRISMGUI source, builds prismgui.dll
       and drops it in this folder automatically
  3. run AS ADMINISTRATOR (the tweaks need it):
       python prism_optimizer.py --live
  4. press IGNITE - or hand-pick tweaks in OPTIMIZE
  5. run BENCHMARK before and after to measure your gain

  Manual build (if you prefer, instead of setup.bat):
       curl -L -o prism-ui.zip https://github.com/husainprime20/prism-ui/archive/refs/heads/arena/ef0ab732-prism-ui.zip
       tar -xf prism-ui.zip
       cd prism-ui-arena-ef0ab732-prism-ui
       cmake -S . -B build -G "Visual Studio 17 2022"
       cmake --build build --config Release
       copy build\bin\Release\prismgui.dll  <folder with the app>
  NOTE: cmake runs in the SOURCE folder, NOT the app folder.
  The app folder never contains CMakeLists.txt - that error just
  means the DLL was not built/placed yet.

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
