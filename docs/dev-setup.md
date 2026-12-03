# Development setup

Audit of the development machine and the repo, written for P0.1 on 2026-12-03. The build files have not changed yet. P0.2 adds the presets and P0.3 the portable dependencies, and this file is updated when they land.

## Machine

| Item | Value |
|---|---|
| OS | Windows 11 Pro (10.0.26300) |
| CPU | AMD Ryzen 5 5600, 6 cores |
| RAM | 15.9 GB |
| GPU | NVIDIA GeForce RTX 3080, 10240 MiB, compute capability 8.6 |
| Driver | 621.14 (WDDM), CUDA UMD 13.5 |

## Tools found on PATH

| Tool | Version | Source |
|---|---|---|
| `cl` (MSVC) | 19.44.35230 for x64 (toolset 14.44) | Visual Studio 2022 Build Tools 17.14 (`VSCMD_VER` 17.14.45, target arch x64) |
| `cmake` | 3.31.6-msvc6 | bundled with VS 2022 Build Tools |
| `ninja` | 1.12.1 | bundled with VS 2022 Build Tools |
| `nvcc` | 13.5, V13.5.37 | `C:\Program Files\NVIDIA GPU Computing Toolkit\CUDA\v13.5` (`CUDA_PATH` is set) |
| `nvidia-smi` | 621.14 | driver |
| `git` | 2.56.0.windows.4 | |
| `python` | 3.12.10 | |
| `gcc` | **not found** | `D:\tools\ucrt64` does not exist on this machine |

Commands used for this table: `nvidia-smi`, `nvidia-smi --query-gpu=name,compute_cap,memory.total,driver_version --format=csv`, `nvcc --version`, `cl`, `cmake --version`, `ninja --version`.

`cl` was already on PATH in the shell used for the audit, because the VS developer environment variables were loaded. A plain shell may not have it. P0.2 documents which shell to open.

## D1 check: CUDA host compiler on Windows

Source: NVIDIA, *CUDA Installation Guide for Microsoft Windows*, v13.5 (last updated Nov 02, 2026), Table 1 "Windows Compiler Support in CUDA 13.5":

| Compiler | IDE | Native x86_64 | C++ dialect |
|---|---|---|---|
| MSVC Version 195x | Visual Studio 2026 18.x | YES | C++14 (default), C++17, C++20 |
| MSVC Version 193x | Visual Studio 2022 17.x | YES | C++14 (default), C++17, C++20 |
| MSVC Version 192x | Visual Studio 2019 16.x | YES | C++14 (default), C++17 |

- MSVC is the only host compiler listed for Windows. The guide does not mention MinGW or gcc.
- The nvcc manual (section 1.2, "Supported Host Compilers") says that on Windows the default host compiler is `cl.exe`.
- **Conclusion:** the UCRT64 gcc toolchain cannot be the CUDA host compiler. D1 option A (MSVC + CUDA Toolkit, Ninja, CMake presets) stands, and every tool it needs is already installed.
- **Caveat:** the table labels VS 2022 as "MSVC 193x", while the installed compiler reports 19.44. Support is stated per IDE version (VS 2022 17.x), and 17.14 falls under it. P10.1 confirms this in practice with the first `.cu` build.
- **GPU architecture:** compute capability 8.6 means `CMAKE_CUDA_ARCHITECTURES=86`, or `native`. This is used in P10.1.

## State of the current build (before Phase 0 changes)

The window app does **not** build on this machine today. Both failures were confirmed:

1. Configure fails. `find_package(glfw3 REQUIRED)` finds no `glfw3Config.cmake`, because no MSYS2/UCRT64 install is present:
   ```
   cmake -S . -B <scratch> -G Ninja
   ...
   Could not find a package configuration file provided by "glfw3" ...
   -- Configuring incomplete, errors occurred!
   ```
2. `main.cpp` does not compile, even when compiled on its own with the right include directories:
   ```
   cl /nologo /c /std:c++17 /Isrc/engine/core /Isrc/render/opengl /Isrc/engine/math src/application/main.cpp
   src/application/main.cpp(1): fatal error C1083: Cannot open include file:
   'C:\Users\Rashawn\Morphogen\src\engine\core\Engine.h': No such file or directory
   ```

P0.3 fixes both: a relative include, and GLFW fetched through FetchContent.

## Repo audit

| Earlier claim | Actual state |
|---|---|
| `tests/` exists and is empty | Does not exist |
| Scaffolding dirs `src/domains/architecture/`, `src/gpu/kernels/raymarch/`, `src/engine/math/sdf/camera/` | Do not exist. The tracked sources are only `src/application/main.cpp`, `src/engine/core/Engine.{h,cpp}`, `src/engine/math/Vec3.h` and `src/render/opengl/{Renderer,Window}.{h,cpp}` |
| `docs/architecture.md`, `docs/overview.md` are placeholders | True: both are 0 bytes |
| `.vscode/settings.json` names the toolchain | No `settings.json` exists. `.vscode/tasks.json` is tracked (it was committed before `.vscode/` was gitignored) and points at `D:/tools/ucrt64/bin/gcc.exe`, which does not exist |
| `Vec3` is a float3 with two constructors | True |
| Window clears to sage green | The clear color is `(0.54, 0.60, 0.36)` in `Renderer::Renderer` (not run during this audit, since the build is broken) |

Latent bug: `Window::shouldClose()` returns `handle && glfwWindowShouldClose(handle)`. If `create()` fails, `handle` is null, so `shouldClose()` stays false and `Engine::run` loops forever, calling `glClear` with no GL context. The fix is scheduled for P0.3 (decision 7 in `docs/design/p00-build-foundation.md`).
