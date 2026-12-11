# Building PRISMGUI

## Requirements

- CMake ≥ 3.20 (tested with 4.5)
- A C++20 compiler (tested with GCC 12) and a C11 compiler for the C test
- Ninja (recommended) or Make
- Linux, macOS (untested) or Windows (Win32 backend compiles there)
- Optional: Python 3 for the binding test

No external dependencies are required — stb headers, the fonts, and the
X11 headers used for the optional X11 backend are vendored under
`third_party/` with their licenses.

## Quick start

```sh
tools/build_all.sh          # configure + build + run every test
```

or manually:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
cd build && ctest --output-on-failure
```

## Build options

| Option | Default | Meaning |
|---|---|---|
| `PRISM_BUILD_TESTS` | ON | `prism_tests`, `prism_c_abi_test` |
| `PRISM_BUILD_EXAMPLES` | ON | `immediate_demo`, `retained_demo`, `c_demo` |
| `PRISM_BUILD_PYTHON_TESTS` | ON | registers `test_binding.py` with ctest |

## Running the examples

```sh
cd build
./bin/immediate_demo --scale 2      # writes demo_out/immediate_frame_*.png
./bin/retained_demo                 # writes demo_out/retained_frame.png
./bin/c_demo                        # writes c_demo_frame.png
python3 ../examples/python_demo/demo.py   # writes demo_out/python_frame.png
```

All examples run headless in CI: they render real frames to PNG files.
On a machine with a display (Win32 or X11), the retained example's
`Show()` opens a native window and runs the live event loop.

## Running tests

```sh
cd build
./bin/prism_tests          # 56 unit + integration tests
./bin/prism_c_abi_test     # C ABI consumer tests
ctest --output-on-failure  # all of the above + the Python binding test
```

The Python binding test can be run directly:

```sh
PRISMGUI_LIBRARY=$PWD/build/libprismgui.so PRISMGUI_ROOT=$PWD \
  python3 bindings/python/test_binding.py
```

## Toolchain notes

- The workspace toolchain lives in `~/.local/bin` (cmake, ninja); prepend
  it to `PATH` if your system lacks them.
- X11 support compiles against vendored headers and loads `libX11.so.6`
  dynamically at runtime (no link-time dependency); it activates
  automatically when an X display is available.
- The shared library exports only `prism_*` symbols; the engine is
  compiled into `libprismcore.a`/`libprismsw.a` and linked statically
  into it.
