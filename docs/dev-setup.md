# Development setup

This file covers the development machine, the shell and presets to build with, the dependencies, and the P0.1 audit of 2026-12-03. Presets were added in P0.2 and portable dependencies in P0.3.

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

`cl` was already on PATH in the shell used for the audit, because the VS developer environment variables were loaded. A plain shell may not have it. See "Which shell to open" below.

## Which shell to open (Windows)

The Windows presets compile with `cl` through Ninja, so CMake must run in a shell where MSVC's environment is loaded (`cl`, `INCLUDE`, `LIB`). Any of these works:

- Start menu, **Developer PowerShell for VS 2022** (or **x64 Native Tools Command Prompt for VS 2022**).
- VS Code with the CMake Tools extension, using the kit "Visual Studio Build Tools 2022 Release - amd64".
- In an existing PowerShell, load the environment:
  ```powershell
  & "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\Tools\Launch-VsDevShell.ps1" -Arch amd64 -HostArch amd64
  ```

To check: `cl` should print `... Version 19.44... for x64`. If it prints `for x86`, the shell targets 32-bit, which CUDA does not support. Reopen it with `-Arch amd64`.

## Presets

Defined in `CMakePresets.json` (preset format version 6, which needs CMake ≥ 3.25):

| Configure preset | Host | Compiler | Build type | Notes |
|---|---|---|---|---|
| `windows-msvc-debug` | Windows | `cl` | Debug | |
| `windows-msvc-release` | Windows | `cl` | Release | |
| `linux-gcc-debug` | Linux | gcc / g++ | Debug | |
| `linux-gcc-release` | Linux | gcc / g++ | Release | |
| `ci-windows` | Windows | `cl` | Release | `MORPHOGEN_BUILD_VIEWER=OFF`, `MORPHOGEN_ENABLE_CUDA=OFF` |
| `ci-linux` | Linux | gcc / g++ | Release | same as `ci-windows` |

- **Generator and build directory:** every preset uses Ninja and builds into `build/<preset>`.
- **Host condition:** a preset is shown only on its own host OS, so `cmake --list-presets` on Windows lists only the Windows ones.
- **Compile commands:** `compile_commands.json` is exported for editors.
- **Tests:** test presets print output on failure and treat "no tests matched" as an error, so `ctest -L gate_pN` cannot pass vacuously.
- **Not yet defined:** the two `MORPHOGEN_*` options arrive in P0.4. Until then CMake warns that the CI presets set unused variables.

```
cmake --preset windows-msvc-debug
cmake --build --preset windows-msvc-debug
ctest --preset windows-msvc-debug -L gate_p0
```

## Targets and options (P0.4)

| Target | Kind | Links | Built when |
|---|---|---|---|
| `morphogen_core` | static library | nlohmann_json (PUBLIC), stb (PRIVATE) | always |
| `morphogen-cli` | executable | core (which brings nlohmann_json) | always |
| `morphogen_viewer` | executable | core, glfw, OpenGL::GL | `MORPHOGEN_BUILD_VIEWER=ON` |
| `morphogen_tests` | executable | core, doctest | `MORPHOGEN_BUILD_TESTS=ON` |

| Option | Default | Effect |
|---|---|---|
| `MORPHOGEN_ENABLE_CUDA` | `AUTO` | `AUTO` looks for nvcc and reports the result. `ON` fails configure if nvcc is missing. `OFF` skips the check. Nothing uses CUDA until P10 |
| `MORPHOGEN_BUILD_VIEWER` | `ON` | Builds the viewer and fetches GLFW |
| `MORPHOGEN_BUILD_TESTS` | `ON` | Builds the tests, fetches doctest, and registers the `gate_pN` ctest entries |
| `MORPHOGEN_WARNINGS_AS_ERRORS` | `OFF` | Adds `/WX` or `-Werror` (meant for CI) |
| `MORPHOGEN_BOUNDS_CHECKS` | `AUTO` | Grid `at()` bounds checks. `AUTO` means Debug only. `ON` in the CI presets |

On this machine `AUTO` finds `nvcc` 13.5, so configure prints `Morphogen: CUDA ON`.

## Continuous integration (P0.7)

`.github/workflows/ci.yml` runs on every push to `main`, on every pull request, and on demand (the "Run workflow" button). It has two jobs, which run in parallel and are not cancelled when the other fails:

| Job | Runner | Preset | Compiler setup |
|---|---|---|---|
| Windows MSVC | `windows-latest` | `ci-windows` | `ilammy/msvc-dev-cmd` loads the x64 MSVC environment (the CI version of "open the Developer PowerShell") |
| Ubuntu gcc | `ubuntu-latest` | `ci-linux` | system gcc; Ninja is installed with apt |

Each job runs the same three commands you run locally: `cmake --preset ...`, `cmake --build --preset ...`, `ctest --preset ...`.

- **What CI leaves out:** the viewer (CI machines have no display) and CUDA (they have no GPU).
- **Warnings are errors** (`MORPHOGEN_WARNINGS_AS_ERRORS=ON` in both CI presets), so a warning that slips through locally fails CI.
- **Pinned actions:** third-party actions are pinned to full commit SHAs, with the human-readable tag in a comment.
- **Seeing results:** the repo's **Actions** tab on GitHub, or `gh run list` / `gh run view` if you use the GitHub CLI.

## Code formatting (P0.7)

`.clang-format` at the repo root defines the style:
- based on Microsoft, 4-space indent, 100 columns;
- `{` on its own line after functions, classes and structs, but on the same line for `if`/`for`/`while`/`else` and namespaces;
- `Type* name` pointer style.

clang-format 19.1.5 ships with the VS 2022 Build Tools at `C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Tools\Llvm\x64\bin\clang-format.exe`. VS Code's C/C++ extension picks up `.clang-format` automatically ("Format Document", Shift+Alt+F).

```powershell
# format one file in place
clang-format -i src/core/Vec3.h
# check without changing anything (non-zero exit if a file would change)
clang-format --dry-run --Werror src/core/Vec3.h
```

## Dependencies (P0.3)

- **Fetched at configure time:** `cmake/Dependencies.cmake` fetches GLFW 3.4, doctest 2.4.12 and nlohmann_json 3.11.3 from GitHub, each pinned by SHA256, into `build/<preset>/_deps/`. The first configure therefore needs network access.
- **Vendored:** `stb_image_write.h` v1.19 lives in `third_party/stb/`.
- **Pinned versions:** `third_party/README.md` lists every version and hash.
- **OpenGL:** comes from the system through `find_package(OpenGL)` (`opengl32` on Windows, libGL on Linux).

A clean configure with `windows-msvc-debug` produces one warning, a CMake deprecation warning from doctest's own `CMakeLists.txt` (it declares `cmake_minimum_required` below 3.10). It is upstream and harmless on CMake 3.31.

Delete old build trees outside `build/<preset>` yourself. One example is `build/CMakeCache.txt` (Visual Studio generator), created on 2026-12-03 before P0.1, probably by VS Code's CMake Tools.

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

## State of the build before P0.3 (historical)

At the P0.1 audit the window app did not build on this machine. Both failures were confirmed, and P0.3 fixed both:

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

P0.3 fixed both: the include is now relative, and GLFW comes from FetchContent.

## Repo audit

| Earlier claim | Actual state |
|---|---|
| `tests/` exists and is empty | Does not exist |
| Scaffolding dirs `src/domains/architecture/`, `src/gpu/kernels/raymarch/`, `src/engine/math/sdf/camera/` | Do not exist. The tracked sources are only `src/application/main.cpp`, `src/engine/core/Engine.{h,cpp}`, `src/engine/math/Vec3.h` and `src/render/opengl/{Renderer,Window}.{h,cpp}` |
| `docs/architecture.md`, `docs/overview.md` are placeholders | True: both are 0 bytes |
| `.vscode/settings.json` names the toolchain | No `settings.json` exists. `.vscode/tasks.json` is tracked (it was committed before `.vscode/` was gitignored) and points at `D:/tools/ucrt64/bin/gcc.exe`, which does not exist |
| `Vec3` is a float3 with two constructors | True |
| Window clears to sage green | The clear color is `(0.54, 0.60, 0.36)` in `Renderer::Renderer` (not run during this audit, since the build is broken) |

Latent bug: `Window::shouldClose()` returns `handle && glfwWindowShouldClose(handle)`. If `create()` fails, `handle` is null, so `shouldClose()` stays false and `Engine::run` loops forever, calling `glClear` with no GL context. Fixed in P0.3 (`!handle || glfwWindowShouldClose(handle)`), decision 7 in `docs/design/p00-build-foundation.md`.
