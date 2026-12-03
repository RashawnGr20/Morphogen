# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project

Morphogen is a GPU-accelerated parametric design engine (C++17, targeting CUDA + OpenGL). The engine is at an early stage — right now it is a GLFW window with an OpenGL clear-color render loop driven by an `Engine`/`Renderer`/`Window` triple. The only sources are the seven files listed under Architecture.

The stack aspires to C++, CUDA, OpenGL, GLFW, Dear ImGui, and CMake. Only C++/OpenGL/GLFW/CMake are wired up so far — CUDA is not enabled in [CMakeLists.txt](CMakeLists.txt) (`LANGUAGES CXX` only), and ImGui is not linked. Adding either means editing the CMake target and its `target_link_libraries`.

## Build & run

Build is Ninja-driven out of `build/`. From the repo root:

```bash
cmake -S . -B build -G Ninja
```

```bash
cmake --build build
```

```bash
./build/Morphogen.exe
```

**This build is currently broken on this machine** (verified in P0.1, see [docs/dev-setup.md](docs/dev-setup.md)). It was written for MSYS2 UCRT64 gcc (`D:/tools/ucrt64`), which is not installed. Configure fails at `find_package(glfw3 REQUIRED)`, and `main.cpp` fails on its absolute include. `opengl32` is linked directly, so the build is Windows-specific. P0.2 and P0.3 replace it with MSVC presets and FetchContent.

[CMakePresets.json](CMakePresets.json) has existed since P0.2: `windows-msvc-{debug,release}`, `linux-gcc-{debug,release}` and `ci-{windows,linux}`, all using Ninja and building into `build/<preset>`. Run them from a shell with MSVC loaded (`cl` must say x64, see [docs/dev-setup.md](docs/dev-setup.md)): `cmake --preset windows-msvc-debug`, then `cmake --build --preset windows-msvc-debug`. Configure still fails at the GLFW lookup until P0.3.

Installed toolchain: MSVC 19.44 (VS 2022 Build Tools 17.14), CMake 3.31.6, Ninja 1.12.1, CUDA 13.5. GPU: RTX 3080, compute capability 8.6. On Windows, nvcc accepts only MSVC as its host compiler.

There is no test runner yet, and `tests/` does not exist. Do not claim a test suite exists.

The VS Code task in [.vscode/tasks.json](.vscode/tasks.json) compiles only the *currently open* file with gcc, and points at a gcc that no longer exists. It is unrelated to the real CMake build and should not be used to build the project.

## Architecture

The runtime is a single call chain — [main.cpp](src/application/main.cpp) constructs `Engine` and calls `run()`; that's it.

- [src/engine/core/Engine.{h,cpp}](src/engine/core/Engine.cpp) — owns the main loop (`initialize` → `while(isRunning && !renderer.shouldClose()) update()/render()` → `shutdown`), owns the `Renderer` by value, tracks `frameCount`.
- [src/render/opengl/Renderer.{h,cpp}](src/render/opengl/Renderer.cpp) — owns the `Window` by value and a `Vec3 clearColor`; each frame it polls window events, `glClear`s, and swaps buffers.
- [src/render/opengl/Window.{h,cpp}](src/render/opengl/Window.h) — thin GLFW wrapper (`create`, `pollEvents`, `swapBuffers`, `shouldClose`, `shutdown`).
- [src/engine/math/Vec3.h](src/engine/math/Vec3.h) — plain float3 struct.

Ownership goes Engine → Renderer → Window (composition by value, no smart pointers, no polymorphism). The renderer owns the window rather than the engine — new subsystems that don't belong to rendering should be siblings of `Renderer` inside `Engine`, not children of it.

No scaffolding directories exist in the tree. The target layout is PLAN.md Section 3, and Phase 0 migrates to it. [docs/architecture.md](docs/architecture.md) and [docs/overview.md](docs/overview.md) are empty placeholders.

When you add a new `.cpp`, add it explicitly to the `add_executable(Morphogen ...)` list in [CMakeLists.txt](CMakeLists.txt) — the build does not glob sources. New include directories also need to be added to `target_include_directories`; the current include search paths are `src/engine/core`, `src/render/opengl`, `src/engine/math` (so headers across those dirs are included by bare filename, e.g. `#include "Vec3.h"` and `#include "Renderer.h"`).

## Notes on existing code

- [main.cpp](src/application/main.cpp) includes `Engine.h` with an absolute Windows path (`C:\Users\Rashawn\Morphogen\src\engine\core\Engine.h`). That path does not exist on this machine, so the file does not compile. It should be changed to `"Engine.h"` if you touch the file, since `src/engine/core` is already an include dir.
- Class members are default-initialized in-body rather than via mem-init lists in several places (`Engine::Engine`, `Engine::initialize` setting `frameCount = 0`); the existing style is header-comment-free and slightly loose on `const`/init-order — match it when editing rather than aggressively refactoring.
- `Window::shouldClose()` returns `handle && glfwWindowShouldClose(handle)`, so if window creation fails the main loop never exits. The fix is scheduled for P0.3.

## Roadmap and process 

Roadmap: docs/PLAN.md. Current phase: 0. Read Sections 0 to 3 plus the current phase only.
Commands: /phase <N>, /task <PN.M>, /explain <target>, /gate [N].
Process: design note first (docs/design/TEMPLATE.md), wait for my review, then code, then fill the As-built section.
Never commit or push. Stage with named `git add` only and suggest a message like "P5.2: message"; I review and commit. Never loosen test tolerances. No API keys in the repo.