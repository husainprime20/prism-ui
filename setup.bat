@echo off
setlocal
rem ============================================================
rem  PRISM OPTIMIZER - one-time setup for Windows
rem  Builds prismgui.dll and drops it next to prism_optimizer.py
rem  Run this ONCE from this folder. Needs: VS 2022 + CMake + curl
rem ============================================================

where cmake >nul 2>nul
if errorlevel 1 (
  echo [X] CMake not found. Install it first: https://cmake.org/download/
  exit /b 1
)

if not exist prism-src (
  echo [1/3] Downloading PRISMGUI source...
  curl -L -o prism-ui.zip https://github.com/husainprime20/prism-ui/archive/refs/heads/arena/ef0ab732-prism-ui.zip
  if errorlevel 1 ( echo [X] download failed & exit /b 1 )
  tar -xf prism-ui.zip
  ren prism-ui-arena-ef0ab732-prism-ui prism-src
  del prism-ui.zip
)

echo [2/3] Building prismgui.dll  ^(first build takes a few minutes^)...
cmake -S prism-src -B prism-src\build -G "Visual Studio 17 2022" >nul
if errorlevel 1 ( echo [X] cmake configure failed & exit /b 1 )
cmake --build prism-src\build --config Release
if errorlevel 1 ( echo [X] build failed & exit /b 1 )

echo [3/3] Installing DLL next to the app...
copy /Y prism-src\build\bin\Release\prismgui.dll . >nul
if errorlevel 1 ( echo [X] DLL not found at prism-src\build\bin\Release\prismgui.dll & exit /b 1 )

echo.
echo ================= DONE =================
echo Now run AS ADMINISTRATOR:
echo     python prism_optimizer.py --live
echo ========================================
