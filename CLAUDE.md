# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project

Morphogen is a GPU-accelerated parametric design engine (C++17, targeting CUDA + OpenGL). The engine is at an early stage — right now it is a GLFW window with an OpenGL clear-color render loop driven by an `Engine`/`Renderer`/`Window` triple, plus a headless core library, a CLI that prints its version as JSON, and a doctest binary.

The stack aspires to C++, CUDA, OpenGL, GLFW, Dear ImGui, and CMake. Only C++/OpenGL/GLFW/CMake are wired up so far. CUDA is detected (`MORPHOGEN_ENABLE_CUDA`) but not enabled as a language until P10.1, and ImGui is not linked.

## Build & run

Use a shell with MSVC loaded (`cl` must report x64, see [docs/dev-setup.md](docs/dev-setup.md)). From the repo root:

```bash
cmake --preset windows-msvc-debug
```

```bash
cmake --build --preset windows-msvc-debug
```

```bash
./build/windows-msvc-debug/morphogen_viewer.exe
```

```bash
ctest --preset windows-msvc-debug -L gate_p0
```

[CMakePresets.json](CMakePresets.json) defines `windows-msvc-{debug,release}`, `linux-gcc-{debug,release}` and `ci-{windows,linux}`. All of them use Ninja and build into `build/<preset>`.

Dependencies come from [cmake/Dependencies.cmake](cmake/Dependencies.cmake) through FetchContent, pinned by SHA256: GLFW 3.4, doctest 2.4.11 and nlohmann_json 3.11.3. The first configure needs network access. `stb_image_write.h` is vendored in [third_party/stb/](third_party/stb/), and [third_party/README.md](third_party/README.md) records the versions. OpenGL comes from `find_package(OpenGL)` and links as `OpenGL::GL`. MSYS2 is not needed.

Installed toolchain: MSVC 19.44 (VS 2022 Build Tools 17.14), CMake 3.31.6, Ninja 1.12.1, CUDA 13.5. GPU: RTX 3080, compute capability 8.6. On Windows, nvcc accepts only MSVC as its host compiler.

Targets (P0.4):
- `morphogen_core` is a static library with no GL and no CUDA. It exposes `src/` as a PUBLIC include root.
- `morphogen-cli` prints the Appendix B JSON envelope to stdout and always exits 0. `--version` is its only command.
- `morphogen_viewer` is the window app. It is built only when `MORPHOGEN_BUILD_VIEWER` is ON.
- `morphogen_tests` holds the doctest suites. It is built only when `MORPHOGEN_BUILD_TESTS` is ON.

The remaining options:
- `MORPHOGEN_ENABLE_CUDA` takes `ON`, `OFF` or `AUTO`. It is only resolved, never used, until P10.
- `MORPHOGEN_WARNINGS_AS_ERRORS` defaults to OFF.

Every target of ours links `morphogen_warnings` (`/W4`, or `-Wall -Wextra`).

Tests: each gate is a doctest `TEST_SUITE("gate_pN")`, registered with `add_test(NAME gate_pN COMMAND morphogen_tests --test-suite=gate_pN)` plus `LABELS gate_pN`. `gate_p0` currently holds 2 version tests. The test target defines `DOCTEST_CONFIG_USE_STD_HEADERS`, which MSVC 19.44 needs to print `std::string_view`.

The VS Code task in [.vscode/tasks.json](.vscode/tasks.json) compiles only the *currently open* file with gcc, and points at a gcc that no longer exists. It is unrelated to the real CMake build and should not be used to build the project.

## Architecture

The runtime is a single call chain — [main.cpp](src/application/main.cpp) constructs `Engine` and calls `run()`; that's it.

- [src/engine/core/Engine.{h,cpp}](src/engine/core/Engine.cpp) — owns the main loop (`initialize` → `while(isRunning && !renderer.shouldClose()) update()/render()` → `shutdown`), owns the `Renderer` by value, tracks `frameCount`.
- [src/render/opengl/Renderer.{h,cpp}](src/render/opengl/Renderer.cpp) — owns the `Window` by value and a `Vec3 clearColor`; each frame it polls window events, `glClear`s, and swaps buffers.
- [src/render/opengl/Window.{h,cpp}](src/render/opengl/Window.h) — thin GLFW wrapper (`create`, `pollEvents`, `swapBuffers`, `shouldClose`, `shutdown`).
- [src/engine/math/Vec3.h](src/engine/math/Vec3.h) — plain float3 struct.

Ownership goes Engine → Renderer → Window (composition by value, no smart pointers, no polymorphism). The renderer owns the window rather than the engine — new subsystems that don't belong to rendering should be siblings of `Renderer` inside `Engine`, not children of it.

No scaffolding directories exist in the tree. The target layout is PLAN.md Section 3, and Phase 0 migrates to it. [docs/architecture.md](docs/architecture.md) and [docs/overview.md](docs/overview.md) are empty placeholders.

When you add a new `.cpp`, add it explicitly to its target in [CMakeLists.txt](CMakeLists.txt), because the build does not glob sources. Includes work like this:
- New code (core, cli, tests) includes from the `src/` root, for example `#include "core/Version.h"`.
- The viewer (`morphogen_viewer`) still uses bare filenames through `src/engine/core`, `src/render/opengl` and `src/engine/math` until P0.5 migrates it.
- The generated `core/VersionConfig.h` lives in `build/<preset>/generated/`.

## Notes on existing code

- Class members are default-initialized in-body rather than via mem-init lists in several places (`Engine::Engine`, `Engine::initialize` setting `frameCount = 0`); the existing style is header-comment-free and slightly loose on `const`/init-order — match it when editing rather than aggressively refactoring.
- `Window::shouldClose()` returns true when there is no window handle (fixed in P0.3), so a failed window creation ends the loop instead of spinning.

## Roadmap and process 

Roadmap: docs/PLAN.md. Current phase: 0. Read Sections 0 to 3 plus the current phase only.
Commands: /phase <N>, /task <PN.M>, /explain <target>, /gate [N].
Process: design note first (docs/design/TEMPLATE.md), wait for my review, then code, then fill the As-built section.
Never commit or push. Stage with named `git add` only and suggest a message like "P5.2: message"; I review and commit. Never loosen test tolerances. No API keys in the repo.