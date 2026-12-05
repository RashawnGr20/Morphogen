# Design note: P00 Build and test foundation

Status: built, gate passed (`/gate 0` on 2026-12-03: fresh clone of `ec67ce6`, two-command build, `gate_p0` 1/1, CLI JSON parsed, CI green)
Tasks covered: P0.1 to P0.7

## 1. Goal in plain language
Today Morphogen is one Windows-only executable that only builds on a machine that has a specific absolute path and MSYS2's GLFW. After Phase 0, a fresh clone builds with two commands on Windows (MSVC) and Linux (gcc). It pulls its own dependencies. It is split into a headless library (`morphogen_core`), the existing window app (`morphogen_viewer`), a CLI that prints its version as JSON, and a doctest test binary whose `gate_p0` suite runs through `ctest -L gate_p0`. Every later phase uses this skeleton.

## 2. Proposal (written BEFORE any code)

### 2.0 Audit findings so far (input to P0.1)
These were found while I read the tree. P0.1 confirms them and records them in `docs/dev-setup.md`.

| Claim (CLAUDE.md / PLAN §1) | What the tree shows |
|---|---|
| `tests/` is empty | `tests/` does not exist (git does not track empty dirs) |
| Scaffolding dirs `src/domains/architecture/`, `src/gpu/kernels/raymarch/`, `src/engine/math/sdf/camera/` | None of them exist. Only `src/application`, `src/engine/{core,math}`, `src/render/opengl` exist |
| Toolchain is `D:/tools/ucrt64/bin/gcc.exe` | `gcc` is not on PATH. `.vscode/` is gitignored, so that setting is local only. On PATH: MSVC `cl` 14.44 (VS 2022 Build Tools), CMake 3.31.6 and Ninja (both bundled with VS), `nvcc` from CUDA 13.5, `nvidia-smi` |
| App builds | The absolute include in `main.cpp` points to a path that does not exist, so it almost certainly does not compile here |
| — | Latent bug: `Window::shouldClose()` returns `handle && glfwWindowShouldClose(handle)`. If window creation fails, `handle` is null, `shouldClose()` is false forever, and `Engine::run` spins on `glClear` with no GL context. See decision 7 |

P0.1 also runs `nvidia-smi`, `nvcc --version`, `cl`, `cmake --version` and `ninja --version`, and checks NVIDIA's CUDA 13.5 Windows install guide to confirm that MSVC is the only supported host compiler (D1).

### 2.1 What will be built

**P0.1 Audit:** `docs/dev-setup.md` (machine specs, tool versions, D1 confirmation), plus corrections to PLAN.md §1 and CLAUDE.md. No build files change.

**P0.2 Toolchain:** `CMakePresets.json`, version 6 (CMake ≥ 3.25):
- `windows-msvc-debug` and `windows-msvc-release`: Ninja generator, `cl` for C and C++, `binaryDir` = `build/${presetName}`.
- `linux-gcc-debug` and `linux-gcc-release`: Ninja, gcc.
- `ci-windows` and `ci-linux`: inherit from release, with `MORPHOGEN_BUILD_VIEWER=OFF` and `MORPHOGEN_ENABLE_CUDA=OFF`.
- Matching `buildPresets` and `testPresets`.
- `docs/dev-setup.md` explains which shell to open: "Developer PowerShell for VS 2022", or any shell where `cl` resolves.

The configure, build and test commands become:

```
cmake --preset windows-msvc-debug
cmake --build --preset windows-msvc-debug
ctest --preset windows-msvc-debug -L gate_p0
```

**P0.3 Portability:**
- `main.cpp`: `#include "Engine.h"`. P0.5 changes it again to `"viewer/Engine.h"`.
- `find_package(OpenGL REQUIRED)`, linked as `OpenGL::GL` instead of `opengl32`.
- `cmake/Dependencies.cmake` uses `FetchContent_Declare` and `FetchContent_MakeAvailable` for:
  - glfw 3.4, with docs, tests and examples OFF. Fetched only when `MORPHOGEN_BUILD_VIEWER` is on.
  - doctest 2.4.11.
  - nlohmann_json 3.11.3.

  Each is pinned to an exact release (see decision 4).
- `third_party/stb/stb_image_write.h`, with the upstream commit and license recorded in `third_party/README.md`. It is exposed through an INTERFACE target, `morphogen::stb`.
- No ImGui and no glad.

**P0.4 Split targets** (top-level `CMakeLists.txt`):
```cmake
cmake_minimum_required(VERSION 3.25)
project(Morphogen VERSION 0.1.0 LANGUAGES C CXX)

set(MORPHOGEN_ENABLE_CUDA AUTO CACHE STRING "ON, OFF or AUTO")
set_property(CACHE MORPHOGEN_ENABLE_CUDA PROPERTY STRINGS ON OFF AUTO)
option(MORPHOGEN_BUILD_VIEWER "Build the GLFW/OpenGL viewer" ON)
option(MORPHOGEN_BUILD_TESTS  "Build doctest suites" ON)

add_library(morphogen_core STATIC src/core/Version.cpp)        # no GL, no CUDA
add_executable(morphogen-cli src/cli/main.cpp)                  # links core + nlohmann_json
add_executable(morphogen_viewer src/viewer/main.cpp src/viewer/Engine.cpp
               src/viewer/Renderer.cpp src/viewer/Window.cpp)   # if MORPHOGEN_BUILD_VIEWER
add_executable(morphogen_tests tests/test_main.cpp tests/gate_p0.cpp)   # if MORPHOGEN_BUILD_TESTS
add_test(NAME gate_p0 COMMAND morphogen_tests --test-suite=gate_p0)
set_tests_properties(gate_p0 PROPERTIES LABELS gate_p0)
```
- AUTO resolves through `include(CheckLanguage)` and `check_language(CUDA)` into a non-cache variable, `MORPHOGEN_CUDA_ENABLED`. Phase 0 only reports the result with `message(STATUS ...)`. `enable_language(CUDA)` waits for P10.1, as the plan says.
- New public header `src/core/Version.h`:
```cpp
#pragma once
#include <string_view>
namespace morphogen {
std::string_view version();   // "0.1.0", from project(VERSION) via configure_file
}
```
- `morphogen-cli --version` prints the Appendix B envelope to stdout and exits 0:
  `{"ok":true,"schema_version":1,"data":{"name":"morphogen","version":"0.1.0"},"warnings":[],"errors":[]}`.
  Unknown arguments produce `ok:false` with error code `UNKNOWN_ARGUMENT` and exit 0, as Appendix B / P4.5 specify. Logs go to stderr.

**P0.5 Include root and layout:**
- `src/engine/core/Engine.*`, `src/render/opengl/{Renderer,Window}.*` and `src/application/main.cpp` move to `src/viewer/`.
- `src/engine/math/Vec3.h` moves to `src/core/Vec3.h`.
- `src/` becomes the only include directory, so includes look like `"core/Vec3.h"` and `"viewer/Renderer.h"`.
- Moves use `git mv` so history is kept (allowed: it is not a history rewrite). Finished work is still only staged with `git add`.
- CLAUDE.md's build, architecture and include sections are rewritten. The roadmap line `Roadmap: docs/PLAN.md. Current phase: 0.` is added.

**P0.6 Vec3** (`src/core/Vec3.h`, header-only, everything below is new):
```cpp
#pragma once
#include <cmath>
namespace morphogen {
struct Vec3 {
    float x = 0.0f, y = 0.0f, z = 0.0f;
    constexpr Vec3() = default;
    constexpr Vec3(float x_, float y_, float z_) : x(x_), y(y_), z(z_) {}
    static constexpr Vec3 fromRGB255(int r, int g, int b);   // r/255, g/255, b/255
};
constexpr Vec3 operator+(Vec3 a, Vec3 b);
constexpr Vec3 operator-(Vec3 a, Vec3 b);
constexpr Vec3 operator*(Vec3 v, float s);
constexpr Vec3 operator*(float s, Vec3 v);
constexpr float dot(Vec3 a, Vec3 b);
inline float length(Vec3 v);          // std::sqrt(dot(v, v))
inline Vec3 normalize(Vec3 v);        // zero vector in -> zero vector out (decision 6)
}
```
The viewer's `Renderer` keeps its current clear-color literal, so the sage green stays bit-identical.

**P0.7 CI and style:**
- `.github/workflows/ci.yml`: a matrix of `windows-latest` (MSVC set up by `ilammy/msvc-dev-cmd`, pinned to a commit SHA) and `ubuntu-latest`. Each runs `cmake --preset ci-*`, then build, then `ctest --preset ci-* --output-on-failure`.
- `.clang-format`, see decision 9.
- `tests/test_main.cpp` contains only `#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN` and the include.
- `tests/gate_p0.cpp` holds `TEST_SUITE("gate_p0")` with:
  - a trivial version check: `morphogen::version()` is non-empty and equals the configured string;
  - the Vec3 tests, placed in the same suite.

### 2.2 How the pieces fit
```
morphogen_core (STATIC: Version.cpp, header-only Vec3)   no GL, no CUDA
   ├── morphogen-cli       (+ nlohmann_json)        stdout = JSON only
   ├── morphogen_viewer    (+ glfw, OpenGL::GL)     main → Engine → Renderer → Window (unchanged ownership)
   └── morphogen_tests     (+ doctest)              ctest -L gate_p0 → morphogen_tests --test-suite=gate_p0
```
All memory is owned by value as it is today. No heap ownership is added and nothing crosses a host/device boundary in this phase. Include directories come from targets: `morphogen_core` declares `src/` as PUBLIC, so every target that links core sees `src/`, and no target sets its own include path.

### 2.3 Why this design
- **Decision:** MSVC + Ninja on Windows (D1 option A).
  **Reason:** `cl` 14.44 and CUDA 13.5 are both installed. nvcc on Windows needs MSVC as its host compiler, and the viewer needs native GL.
  **Rejected alternative:** keep UCRT64 gcc (cannot host nvcc); WSL2 (poor fit for the GL viewer).
  **Cost:** you must build from a shell that has `cl` on the path. MinGW-specific habits go away.
- **Decision:** FetchContent with pinned versions.
  **Reason:** this is what makes "a fresh clone builds with two commands" possible. It also removes MSYS2.
  **Rejected alternative:** vcpkg or Conan (another tool to install); git submodules (an extra clone step, easy to forget); `find_package` first with FetchContent as fallback (two code paths, so a version can drift silently).
  **Cost:** the first configure needs network access to GitHub. Configure is slower the first time.
- **Decision:** `morphogen_core` as a real STATIC library containing `Version.cpp`.
  **Reason:** later phases put most code here, so the target shape should be right from the start. A static library has one well-defined link step.
  **Rejected alternative:** an INTERFACE (header-only) library for now (it has to change type later); SHARED (DLL export macros on Windows for no benefit).
  **Cost:** the library holds only one tiny `.cpp` for now.
- **Decision:** one `add_test` per gate, filtered with `--test-suite=gate_pN`, plus a `LABELS` property.
  **Reason:** this is exactly the convention PLAN §0 describes, it is explicit, and it needs one line per phase.
  **Rejected alternative:** `doctest_discover_tests` (one ctest entry per case, but discovery runs at build time and its label support depends on the doctest version).
  **Cost:** ctest reports pass or fail per suite. Per-case detail comes from doctest's own output (`--output-on-failure`).
- **Decision:** the CUDA option is a tri-state string that is only resolved, never used, in P0.
  **Reason:** the plan asks for the option now and puts the CUDA language in P10.
  **Rejected alternative:** a boolean `option()` (it cannot express AUTO).
  **Cost:** nothing yet.
- **Decision:** namespaced `morphogen::` for new core and CLI code, while the viewer classes stay unnamespaced.
  **Reason:** core is shared by every target and will later meet third-party names. The viewer's style is preserved (CLAUDE.md asks that existing style be matched).
  **Rejected alternative:** no namespace (name collisions later); namespacing the viewer too (churn with no benefit).
  **Cost:** two conventions for a while (decision 5).

### 2.4 C++ concepts used here
- **`#pragma once`** (all headers): stops `Vec3.h` from being pasted twice into one `.cpp` when both `Renderer.h` and a test include it. It is the existing style. The rejected alternative is `#ifndef` guards.
- **`namespace morphogen`**: `Vec3`, `dot`, `normalize` and `version` become `morphogen::Vec3` and so on. A later `glm::dot` or a third-party `Vec3` then cannot clash with ours. Inside the namespace, calls stay unqualified.
- **Default member initializers (`float x = 0.0f`) and `= default`**: today's `Vec3()` writes the three zeros in a mem-init list. Moving the zeros onto the members means the default constructor can simply be `= default` and still gives (0,0,0). Behavior is the same.
- **`constexpr` constructors and operators**: the compiler can evaluate `Vec3(1,2,3) + Vec3(1,1,1)` or `fromRGB255(138,153,92)` at compile time. The tests can therefore use `static_assert` on exact float values, and these helpers are already in the shape the later `MORPHOGEN_HD` header-only code needs. `length` and `normalize` are not constexpr because `std::sqrt` is not constexpr in C++17. They are marked `inline` instead.
- **`inline` on header functions**: `length` is defined in `Vec3.h`, which is included by several `.cpp` files (viewer, tests). Without `inline`, the linker would see several definitions and fail (the one-definition rule). `constexpr` functions are implicitly inline.
- **Free functions instead of member operators**: `operator*(float, Vec3)` cannot be a member, because the left operand is a `float`. Making `+`, `-` and `*` all free functions keeps them symmetric. `dot(a, b)` reads like the math. The rejected alternative is `a.dot(b)` members.
- **Pass by value (`Vec3 a`)**: Vec3 is 12 bytes and trivially copyable, so passing it by value is as cheap as a reference and avoids aliasing questions. The rejected alternative is `const Vec3&`.
- **Vec3 stays an aggregate-like POD of three floats**: no virtuals and no heap, so `sizeof(Vec3) == 12`, which a test checks. This matters when arrays of it are copied to the GPU later (D3 POD rule), although solvers use flat arrays (PLAN §1).
- **`static` member factory `fromRGB255`**: called as `Vec3::fromRGB255(138,153,92)`. A named factory makes the 0–255 to 0–1 conversion explicit at the call site. The rejected alternative is a third constructor, which would be ambiguous with the float constructor for integer arguments.
- **`std::string_view version()`**: returns a view of a string literal that `configure_file` bakes into the library at build time. Nothing is allocated and the literal lives for the whole program. The rejected alternative is a `#define` macro, which leaks into every including file.
- **CMake target visibility (PUBLIC/PRIVATE/INTERFACE)**: `target_include_directories(morphogen_core PUBLIC src)` means anything linking `morphogen_core` sees `src/`. PRIVATE dependencies, such as nlohmann_json on the CLI, do not leak to other targets. This is how the rule "core has no GL" is enforced: GL is linked PRIVATE to the viewer only.
- **Imported targets (`OpenGL::GL`, `glfw`, `doctest::doctest`, `nlohmann_json::nlohmann_json`)**: linking a target name instead of a raw library name like `opengl32` also brings that library's include paths and platform-correct library file. That is what makes the build portable to Linux.
- **doctest `TEST_SUITE` / `TEST_CASE` / `CHECK`, and `doctest::Approx`**: `TEST_SUITE("gate_p0") { TEST_CASE("Vec3 normalize") {...} }` tags cases so `--test-suite=gate_p0` selects them. `CHECK` records a failure and keeps going, while `REQUIRE` stops the case. `Approx` compares floats with a tolerance.

### 2.5 Decisions for you
| # | Question | Recommended default | Cheap now, costly later? |
|---|----------|--------------------|--------------------------|
| 1 | Drop the Windows UCRT64 gcc build entirely? | Yes. MSVC only on Windows, gcc on Linux | Medium. Keeping two Windows compilers doubles CI and warning differences |
| 2 | Binary name of the viewer | `morphogen_viewer` (the old `Morphogen.exe` goes away) | Cheap |
| 3 | Preset binary dirs | `build/<preset>`. The old `build/` is ignored, so delete it yourself | Cheap |
| 4 | Pin dependencies by Git tag or by URL tarball + SHA256 | URL tarball + `URL_HASH SHA256` (faster, tamper-checked, no git needed) | Cheap |
| 5 | Namespace `morphogen::` for core/cli now, viewer later | Yes | **Yes**: retrofitting a namespace across core later touches every file |
| 6 | `normalize` of a zero vector | Return (0,0,0), with a test that checks it | Medium. Callers will come to rely on whichever behavior exists |
| 7 | Fix the `Window::shouldClose` null-handle spin now (`!handle \|\| glfwWindowShouldClose(handle)`) | Yes, in P0.3, as a one-line behavior fix noted in As-built | Cheap |
| 8 | Compiler warnings | `/W4` on MSVC, `-Wall -Wextra` on gcc, through an INTERFACE target `morphogen_warnings`. Not treated as errors locally, treated as errors in CI | Medium. Turning warnings on later means a cleanup sweep |
| 9 | `.clang-format` base | Microsoft style (Allman braces, 4-space indent, column 100), closest to the existing code. Moved viewer files are reformatted once in P0.7 as a separate, format-only staged change | Cheap |
| 10 | Windows CI MSVC setup | `ilammy/msvc-dev-cmd` pinned by SHA. The alternative is a VS-generator CI preset with no action | Cheap |
| 11 | Scalar type of Vec3 | Stays `float` (Renderer use only; solvers use templated flat arrays) | Low |

### 2.6 How it will be tested
- **`gate_p0` (doctest, `ctest -L gate_p0`):**
  - `version()` equals the CMake project version.
  - Vec3: `+`, `-`, both `*` orders, and `dot` are exact (checked with `static_assert` and `CHECK`).
  - `length({3,4,0}) == 5` within `Approx` default epsilon.
  - `normalize` gives unit length within 1e-6 (float has about 7 significant digits) and keeps direction (dot with the original equals the length).
  - `normalize(0)` returns 0.
  - `fromRGB255(255,0,0) == {1,0,0}`, and `fromRGB255(0,0,0)` returns zero.
  - `sizeof(Vec3) == 12`.
- **Gate checks outside ctest, run by hand and reported with real output:**
  - fresh clone into a temp dir, then `cmake --preset windows-msvc-release` and `cmake --build --preset ...`;
  - `morphogen-cli --version` prints valid JSON (piped through a parser);
  - the viewer opens the sage-green window (you confirm by eye);
  - CI is green on both platforms after you push.
- No tolerance is loosened. This phase has no numerics beyond Vec3.

## 3. Your decisions (filled in after review)
| # | Decision | Notes |
|---|----------|-------|
| 1 | Drop the Windows UCRT64 gcc build: MSVC on Windows, gcc on Linux | Accepted as recommended (2026-12-03). P0.1 found UCRT64 is not installed anyway |
| 2 | Viewer binary is `morphogen_viewer` | Accepted as recommended |
| 3 | Preset binary dirs are `build/<preset>` | Accepted as recommended |
| 4 | Pin dependencies by URL tarball + SHA256 | Accepted as recommended |
| 5 | `morphogen::` namespace for core and CLI now, viewer later | Accepted as recommended |
| 6 | `normalize(0)` returns (0,0,0), with a test | Accepted as recommended |
| 7 | Fix the `Window::shouldClose` null-handle spin in P0.3 | Accepted as recommended |
| 8 | `/W4` and `-Wall -Wextra` through `morphogen_warnings`. Warnings are errors in CI only | Accepted as recommended |
| 9 | Microsoft-based `.clang-format`, with a separate format-only change in P0.7 | Accepted as recommended |
| 10 | Windows CI uses `ilammy/msvc-dev-cmd` pinned by SHA | Accepted as recommended |
| 11 | Vec3 scalar stays `float` | Accepted as recommended |

## 4. As built (written AFTER the tasks land)

### P0.1 Audit
- **Deviations from the proposal, and why:** none. The tool checks in Section 2.0 were confirmed, and one more finding was added: configuring the current build fails, because no `glfw3Config.cmake` can be found without MSYS2.
- **Files changed:**
  - `docs/dev-setup.md` (new)
  - `docs/PLAN.md` (Section 1 corrected, D1 marked confirmed, tracker ticked)
  - `CLAUDE.md` (build section, scaffolding list, notes on existing code)
  - this note (Status, Sections 3 and 4)

  No build files and no source files were touched.
- **Tests run, with real numbers:** there is no test suite yet. Commands run:
  - `nvidia-smi`: RTX 3080, compute capability 8.6, driver 621.14
  - `nvcc --version`: 13.5 V13.5.37
  - `cl`: 19.44.35230 x64
  - `cmake --version`: 3.31.6-msvc6
  - `ninja --version`: 1.12.1
  - `cmake -S . -B <scratch> -G Ninja`: fails at `find_package(glfw3)`
  - `cl /c ... main.cpp`: C1083 on the absolute include
- **D1 source:** NVIDIA CUDA 13.5 Installation Guide for Windows, Table 1. MSVC (VS 2019, 2022, 2026) is the only host compiler listed. VS 2022 is labelled "193x", while the installed compiler reports 19.44. Support is stated per IDE version (17.x), and P10.1 confirms it in practice.
- **Known limitations:** I did not run the viewer, because it cannot build until P0.3.
- **How to change each decision later:** not applicable to an audit.

### P0.2 Toolchain decision
- **Deviations from the proposal, and why:**
  - Added hidden presets `base`, `windows-base`, `linux-base` and `test-base`, which carry the shared settings.
  - Windows presets set `architecture: {x64, strategy: external}`. This makes IDEs (VS Code CMake Tools, Visual Studio) load the x64 MSVC environment themselves. Ninja cannot pick an architecture on its own.
  - Configure presets carry a `hostSystemName` condition, so each OS lists only its own presets.
  - Test presets set `noTestsAction: error`, so a label filter that matches nothing fails instead of passing. This guards the gate convention.
  - `CMAKE_EXPORT_COMPILE_COMMANDS=ON` is set for editors.
  - `cmake_minimum_required` in `CMakeLists.txt` stays at 3.20 until P0.4, as the plan says (P0.2 adds presets only).
- **Files changed:** `CMakePresets.json` (new), `docs/dev-setup.md` (shell and presets sections), `docs/PLAN.md` (tracker), `CLAUDE.md` (build section), this note.
- **Tests run, with real numbers:**
  - `cmake --list-presets=all` lists `windows-msvc-debug`, `windows-msvc-release` and `ci-windows` as configure presets on Windows (the Linux ones are hidden by their condition), plus all 6 build and 6 test presets.
  - `cmake --preset windows-msvc-debug` identifies `MSVC 19.44.35230.0` at `.../MSVC/14.44.35207/bin/Hostx64/x64/cl.exe` with Ninja, then fails at `find_package(glfw3)`. This is expected until P0.3.
- **Known limitations:**
  - The Linux presets are untested until CI exists (P0.7).
  - The CI presets set `MORPHOGEN_*` variables that do not exist until P0.4.
  - A pre-existing `build/CMakeCache.txt` (Visual Studio generator) sits next to the new `build/<preset>` dirs. It is not used by the presets, and you delete it (decision 3).
- **How to change later:**
  - Add a preset by inheriting `windows-base` or `linux-base`.
  - For a VS-generator preset, set `generator: "Visual Studio 17 2022"` and drop the compiler cache variables.

### P0.3 Portability
- **Deviations from the proposal, and why:**
  - GLFW is fetched unconditionally for now. `MORPHOGEN_BUILD_VIEWER` does not exist until P0.4, which adds the guard.
  - `project()` now declares `LANGUAGES C CXX`, because GLFW is a C library (the proposal had this for P0.4).
  - Added `cmake_policy(SET CMP0135 NEW)` inside `Dependencies.cmake`, to silence the FetchContent timestamp warning. Extracted files are stamped with the extraction time.
  - The GLFW, doctest and nlohmann_json install rules are turned off.
  - `stb` is exposed as `morphogen::stb`, an ALIAS of the INTERFACE target `morphogen_stb`, with a SYSTEM include so its warnings stay out of our builds.
  - The `Morphogen` target keeps its name and its three include dirs until P0.4 and P0.5.
- **Files changed:**
  - New: `cmake/Dependencies.cmake`, `third_party/stb/stb_image_write.h` (v1.19, commit `6b5799b`, unmodified), `third_party/README.md`.
  - `CMakeLists.txt`: include Dependencies, `find_package(OpenGL REQUIRED)`, link `glfw OpenGL::GL`.
  - `src/application/main.cpp`: `#include "Engine.h"`.
  - `src/render/opengl/Window.cpp`: `shouldClose` returns `!handle || glfwWindowShouldClose(handle)`.
  - Docs: `docs/dev-setup.md`, `CLAUDE.md`, `docs/PLAN.md`.
- **Hashes:** SHA256 values were computed from downloads on 2026-12-03:
  - glfw-3.4.zip: `b5ec004b...a3e9`
  - doctest v2.4.11.tar.gz: `632ed2c0...0186`
  - json.tar.xz 3.11.3: `d6c65aca...757d`

  The full values are in `third_party/README.md`.
- **Tests run, with real numbers:** there is no test suite yet (that is P0.4 and P0.7).
  - Clean `cmake --preset windows-msvc-debug` (build dir deleted first): configured in 6.8 s, `Found OpenGL: opengl32`. The only warning is doctest's upstream `cmake_minimum_required` < 3.10 deprecation notice.
  - `cmake --build --preset windows-msvc-debug`: 27/27 steps, exit code 0, 0 compiler warnings or errors at the default warning level.
  - Ran `build/windows-msvc-debug/Morphogen.exe` for 4 s: window title `MORPHOGEN`, more than 660 frames rendered, closed through `CloseMainWindow`, then printed `engine shutdown` / `shutting down...` / `window shutdown` (clean exit through `glfwWindowShouldClose`).
  - The sage-green color was not checked by machine. You confirm it by eye.
- **Known limitations:**
  - The first configure needs GitHub access.
  - The doctest deprecation warning remains (upstream).
  - The null-handle path of `shouldClose` was not exercised. It needs a forced `glfwCreateWindow` failure and is covered only by reading the code.
  - Linux is not built until CI (P0.7).
- **How to change later:**
  - Bump a dependency by editing its `URL` and `URL_HASH` together and updating `third_party/README.md`.
  - To prefer a system package, add `FIND_PACKAGE_ARGS` to `FetchContent_Declare` (CMake ≥ 3.24). That reintroduces version drift (decision 4).

### P0.4 Split targets
- **Deviations from the proposal, and why:**
  - **Placement.** New code went straight into the target layout (`src/core/`, `src/cli/`, `tests/`). The viewer sources stay at their old paths, keeping their three bare include dirs, until P0.5 moves them.
  - **Version.** `configure_file` generates `build/<preset>/generated/core/VersionConfig.h`, which holds `inline constexpr std::string_view kVersion`. Only `morphogen_core` and the tests see it (PRIVATE include). The public API stays `morphogen::version()`.
  - **gate_p0 is registered here, not in P0.7.** The test target needed a suite to exist. P0.7 still adds CI and `.clang-format`.
  - **`DOCTEST_CONFIG_USE_STD_HEADERS` on `morphogen_tests`.** Without it, `CHECK(string_view == string_view)` fails to compile on MSVC 19.44 (`C2027: use of undefined type std::basic_ostream` in `__msvc_string_view.hpp`). doctest 2.4.11 forward-declares `std::ostream` instead of including it. Defining the macro makes doctest include the real headers.
  - **Fetched deps are `SYSTEM`** (a `FetchContent_Declare` argument, CMake ≥ 3.25), so `/W4` and `-Wall` never report warnings from inside GLFW, doctest or json.
  - **Warnings target landed here.** `morphogen_warnings` (decision 8) is linked by every target of ours, together with the option `MORPHOGEN_WARNINGS_AS_ERRORS` (default OFF). P0.7 turns it on in the CI presets.
  - **CLI additions.**
    - The CLI adds `timing_ms.total` from Appendix B, which the proposal's sample omitted.
    - It adds a `NO_COMMAND` error when called with no arguments.
    - Errors carry `path: ""`, since the error is not inside a document.
  - **Build settings.** `CMAKE_CXX_EXTENSIONS OFF` (strict `/std:c++17`, no gnu++17). `cmake_minimum_required` is now 3.25, which the presets and `SYSTEM` need.
  - **Option validation.** `MORPHOGEN_ENABLE_CUDA` values other than ON, OFF or AUTO fail configure.
- **Files changed:**
  - New: `cmake/VersionConfig.h.in`, `src/core/Version.h`, `src/core/Version.cpp`, `src/cli/main.cpp`, `tests/test_main.cpp`, `tests/gate_p0.cpp`.
  - Changed: `CMakeLists.txt` (rewritten), `cmake/Dependencies.cmake` (conditional fetch, SYSTEM).
  - Docs: `CLAUDE.md`, `docs/dev-setup.md`, `docs/PLAN.md`.
- **Tests run, with real numbers:**
  - **Clean configure, `windows-msvc-debug`:** `Looking for a CUDA compiler - .../CUDA/v13.5/bin/nvcc.exe`, `Morphogen: CUDA ON (MORPHOGEN_ENABLE_CUDA=AUTO), viewer ON, tests ON`, configured in 12.7 s.
  - **Clean build with `--clean-first`:** exit 0, **0 compiler warnings at /W4** across core, cli, viewer and tests.
  - **`ctest --preset windows-msvc-debug -L gate_p0`:** `1/1 Test #1: gate_p0 ... Passed 0.05 sec`, 100% passed. Run directly, `morphogen_tests --test-suite=gate_p0` reports `test cases: 2 | 2 passed`, `assertions: 6 | 6 passed`.
  - **`ctest -L gate_p9`** (no such tests): `No tests were found!!!`, exit 8. The `noTestsAction: error` guard works.
  - **`morphogen-cli --version`:** `{"data":{"name":"morphogen","version":"0.1.0"},"errors":[],"ok":true,"schema_version":1,"timing_ms":{"total":0.1578},"warnings":[]}`, exit 0, parsed by Python's `json`, no BOM.
  - **`morphogen-cli`** with no arguments prints `ok:false` with `NO_COMMAND`. **`morphogen-cli --frobnicate`** prints `ok:false` with `UNKNOWN_ARGUMENT`. Both exit 0.
  - **`ci-windows` preset:** `CUDA OFF, viewer OFF, tests ON`. Only `doctest-src` and `nlohmann_json-src` were fetched (no GLFW). Built 7/7 with no warnings. gate_p0 passed, and no `morphogen_viewer.exe` was produced.
  - **`morphogen_viewer.exe`:** ran for 3 s with window `MORPHOGEN`, then shut down cleanly.
- **Known limitations:**
  - **Self-referential version test.** The version test compares `version()` with the generated constant, which comes from the same CMake value. The format check (`MAJOR.MINOR.PATCH`) is the real guard.
  - **Untested platform.** Linux is still not built (P0.7).
  - **Shell artifact.** Piping the CLI through PowerShell 5.1 adds a UTF-8 BOM. That comes from the shell, not the CLI (bash pipes show the raw bytes start with `{`).
- **How to change later:**
  - Bump the version in `project(Morphogen VERSION ...)`.
  - New gates need one `add_test` plus `set_tests_properties` pair each.
  - Move the JSON envelope into core (`json_io`) when the second command arrives.

### P0.5 Include root and layout
- **Deviations from the proposal, and why:** none in substance.
  - The moved files keep their content except for their `#include` lines. `Vec3` is still the unnamespaced two-constructor struct until P0.6.
  - The emptied old directories (`src/application`, `src/engine/{core,math}`, `src/render/opengl`) were removed. Git does not track directories, so this has no effect on the diff.
  - Unused Section 3 directories (`solvers/`, `gpu/`, `domains/`, `third_party/glad`, ...) were not created as empty placeholders.
- **Files changed:**
  - Moved with `git mv`, so git records them as renames:
    - `src/application/main.cpp` → `src/viewer/main.cpp`
    - `src/engine/core/Engine.{h,cpp}` → `src/viewer/`
    - `src/render/opengl/{Renderer,Window}.{h,cpp}` → `src/viewer/`
    - `src/engine/math/Vec3.h` → `src/core/Vec3.h`
  - Includes rewritten to `"viewer/..."` and `"core/Vec3.h"`.
  - `CMakeLists.txt`: viewer sources repointed, and the viewer's three PRIVATE include dirs removed. The viewer now gets `src/` from `morphogen_core`'s PUBLIC include.
  - Docs: `CLAUDE.md` (architecture and include rules rewritten), `docs/PLAN.md` (tracker).
- **Tests run, with real numbers:**
  - **Clean configure and build, `windows-msvc-debug`:** configured in 11.5 s, built 34/34 steps, exit 0, 0 warnings.
  - **`ctest -L gate_p0`:** 1/1 passed (0.04 s).
  - **Stale paths:** `compile_commands.json` contains 0 references to `engine/`, `render/opengl` or `application`.
  - **`morphogen_viewer.exe`:** opened `MORPHOGEN` and shut down cleanly.
  - **`morphogen-cli --version`:** prints version `0.1.0`.
- **Known limitations:**
  - Nothing enforces "no bare includes" yet. A stray `#include "Vec3.h"` would simply fail to compile, which is the enforcement for now.
  - Core does not yet have a "no domain headers" check. That arrives in P6.4.
- **How to change later:** adding a folder under `src/` needs no CMake include change, only the new sources in their target.

### P0.6 Vec3
- **Deviations from the proposal, and why:**
  - **Test location.** The Vec3 tests live in `tests/core/test_vec3.cpp` (still `TEST_SUITE("gate_p0")`), not in `gate_p0.cpp`. Test files mirror the `src/` layout, and doctest merges same-named suites across files, so `--test-suite=gate_p0` still runs them all.
  - **Extra compile-time checks.** Beyond the proposed `sizeof(Vec3) == 12`, `static_assert(std::is_trivially_copyable<Vec3>)` locks in the "memcpy-able for the GPU" property.
  - **Exact comparisons.** Tests compare with a local `constexpr sameExact` helper (component-wise `==`). That is valid because every value used is exactly representable in float. No `operator==` was added to `Vec3`, since it was not in the task list and float equality on a public type invites misuse.
  - **No clamping in `fromRGB255`.** Values outside 0–255 map outside 0–1. This is documented in the header.
  - **Viewer default unchanged.** `Renderer` now holds a `morphogen::Vec3` (the viewer stays unnamespaced, per decision 5). Its clear-color literal `(0.54f, 0.60f, 0.36f)` is unchanged, so the window color is bit-identical. `fromRGB255(138,153,92)` gives (0.5412, 0.6, 0.3608) and is not used there.
- **Files changed:** `src/core/Vec3.h` (rewritten), `src/viewer/Renderer.h` (`morphogen::Vec3`), `tests/core/test_vec3.cpp` (new), `CMakeLists.txt` (test source added), `CLAUDE.md`, `docs/PLAN.md`.
- **Tests run, with real numbers:**
  - **Build:** `cmake --build --preset windows-msvc-debug` exited 0 with 0 warnings at `/W4`. The 9 `static_assert`s held, since a failure would have broken the build.
  - **`ctest -L gate_p0`:** 1/1 passed (0.05 s).
  - **`morphogen_tests --test-suite=gate_p0`:** `test cases: 10 | 10 passed`, `assertions: 35 | 35 passed`.
  - **Tolerances:** unit length and direction within relative `1e-6` (`doctest::Approx(...).epsilon(1e-6)`), over 4 inputs from magnitude about 1e-3 to about 2e3. `length` uses the default `Approx`. Everything else is exact.
  - **Viewer:** `morphogen_viewer.exe` opened `MORPHOGEN` and shut down cleanly.
- **Known limitations:**
  - **Tiny vectors.** `normalize` only special-cases exactly zero. Vectors so small that `dot(v, v)` underflows to 0 also return zero, which is correct by the same rule. A denormal length would produce large intermediate values but stays finite.
  - **No division or other operators.** There is no `operator/`, unary minus, compound assignment or `cross`, because they are not needed yet.
  - **Not yet GPU-ready.** There is no `MORPHOGEN_HD` annotation yet (P8.2).
- **How to change each decision later:**
  - **Scalar type** (decision 11): templating `Vec3<T>` touches every user. Today that is only `Renderer` and the tests.
  - **Zero-vector rule** (decision 6): changing it means updating the test "normalize of the zero vector..." and auditing every caller.
  - **Adding operators** is purely additive.

### P0.7 CI and style, part A (CI, .clang-format, warnings as errors)
P0.7 is split in two, so that the one-time reformat (decision 9) is its own commit and stays easy to review and skip in `git blame`. Part A is everything except the reformat. Part B is the format-only pass, staged only after Part A is committed.

- **Deviations from the proposal, and why:**
  - **Brace style.** `.clang-format` is Microsoft-based, but with **custom brace wrapping**: braces on their own line after functions, classes, structs, enums and unions; on the same line after `if`/`for`/`while`/`else`/`switch` and namespaces. I measured pure Microsoft style first with a dry run. It rewrote 26 lines of `cli/main.cpp` and 12 of `Vec3.h` just to move `if` braces, which is not how the code is written (including the viewer's own `if (!glfwInit()) {`). With the custom rules, code written in P0.4–P0.6 changes only where lines exceed 100 columns (`Version.*` and `gate_p0.cpp` change 0 lines).
  - **Other style settings:** `PointerAlignment: Left` (`char** argv`, matching the code), `IncludeBlocks: Preserve`, `InsertNewlineAtEOF`.
  - **Warnings as errors.** The `MORPHOGEN_WARNINGS_AS_ERRORS` option came in P0.4. This part only turns it on in both CI presets.
  - **Pinned actions.** CI pins both actions by commit SHA, `actions/checkout` as well as `ilammy/msvc-dev-cmd` (decision 10 named only the latter). SHAs were resolved with `git ls-remote` on 2026-12-03: checkout v5.1.0 = `fbc6f399...`, msvc-dev-cmd v1.13.0 = `0b201ec7...` (the commit of the annotated tag).
  - **Ninja on Linux** is installed with `apt-get` rather than through another third-party action.
  - **Workflow settings:**
    - Triggers: push to `main`, pull requests, and manual runs.
    - `fail-fast: false`, so a Linux failure still shows the Windows result.
    - `concurrency` cancels superseded runs.
    - `permissions: contents: read` (least privilege).
  - **No format check in CI yet.** It would fail until Part B reformats the tree. Whether to add one is a question for Part B.
- **Files changed:** `.clang-format` (new), `.github/workflows/ci.yml` (new), `CMakePresets.json` (CI presets: warnings as errors), `docs/dev-setup.md` (CI and formatting sections), `CLAUDE.md`, this note.
- **Tests run, with real numbers:**
  - **`ci-windows`, exactly the Windows CI job's commands, from an empty build dir:**
    - configure exit 0, `CUDA OFF, viewer OFF, tests ON`;
    - build 8/8, exit 0, 0 warnings, with `/WX` present on all 5 of our compile commands;
    - `ctest` `gate_p0` passed, exit 0.
  - **clang-format dry run** (19.1.5, lines differing per file):
    - `cli/main.cpp` 12, `Vec3.h` 9, `test_vec3.cpp` 9 (all line wrapping);
    - viewer files 8–62 each (spacing, trailing whitespace, access-specifier indent);
    - `Version.*`, `gate_p0.cpp`, `test_main.cpp` 0.
- **Not verified yet:**
  - **Linux (`ci-linux`)** has never been built. There is no WSL or Linux machine here, so the first Ubuntu CI run is its first build.
  - **The workflow YAML** has not been machine-validated locally (PyYAML is not installed, and adding it is a new dependency). GitHub validates it on push.
  - **CI green** needs you to push.
- **How to change later:**
  - **Style:** edit `.clang-format`, then reformat in its own commit.
  - **New CI job** (for example a Debug build or a format check): add a matrix entry or a step.
  - **Bump a pinned action:** run `git ls-remote <repo> refs/tags/<tag>^{}`, then replace the SHA and the comment together.

### P0.7 part A, fix after the first CI run (doctest 2.4.11 to 2.4.12)
- **Symptom:** both CI jobs failed at configure with the same error. Logs of run 47240162521, commit `fc3c369`:
  ```
  CMake Error at build/ci-*/_deps/doctest-src/CMakeLists.txt:1 (cmake_minimum_required):
    Compatibility with CMake < 3.5 has been removed from CMake.
  ```
- **Cause:** the runners have **CMake 4.5** (Windows 4.5.0, Ubuntu 4.5.1), but this machine has 3.31.6. doctest 2.4.11's `CMakeLists.txt` declares `cmake_minimum_required(VERSION 3.0)`. CMake 3.31 only printed the "Deprecation Warning" we had been seeing since P0.3, while CMake 4 refuses it. GLFW 3.4 (`3.4...3.28`) and nlohmann_json 3.11.3 (`3.1...3.14`) use the min...max range form, which CMake 4 accepts. json configured fine in the same failed run.
- **Fix:** doctest bumped to **2.4.12** (`cmake_minimum_required(VERSION 3.5)`). The archive's SHA256 is `73381c7a...2d70`, computed from the download on 2026-12-03. The API is unchanged and test sources are untouched.
- **Rejected alternative:** setting `CMAKE_POLICY_VERSION_MINIMUM=3.5`. The CMake error offers it as a "try configuring anyway" override, and it would also hide the same problem in any future dependency.
- **`DOCTEST_CONFIG_USE_STD_HEADERS` is still required with 2.4.12.** Compiling `tests/gate_p0.cpp` by hand without it still gives `C2027 ... std::basic_ostream` on MSVC 19.44.
- **Verified locally (CMake 3.31.6):**
  - clean `ci-windows` configure exit 0, build 8/8, 0 warnings with `/WX`;
  - `ctest` 1/1 passed;
  - `morphogen_tests` prints `doctest version is "2.4.12"`, `test cases: 10 | 10 passed`, `assertions: 35 | 35 passed`.
- **Not verified locally:** CMake 4. I tried to download CMake 4.5.1 to reproduce the failure, and the local permission check blocked it. The next CI run is the check.
- **Other findings in the logs:**
  - The Windows runner uses Visual Studio 2026 (MSVC 14.52), not VS 2022. That is fine: the CUDA 13.5 guide lists VS 2026, and our presets just pick up `cl`.
  - The `Node.js 20 is deprecated` annotation on `ilammy/msvc-dev-cmd` is only a warning. v1.13.0 is its latest tag, GitHub ran it on Node 24, and the MSVC environment loaded correctly in the log. Nothing to change until the action publishes a Node 24 release.
- **Lesson for `docs/debug-log.md` and Section 7 of the plan:** a CMake deprecation warning from a dependency is a future error. CI may run a newer CMake than this machine.

### P0.7 CI and style, part B (one-time format pass)
- **What:** ran `clang-format -i` (19.1.5, repo `.clang-format`) over every tracked C++ file in `src/` and `tests/`. Vendored `third_party/` is untouched.
- **Scope of the diff:** 10 files, +131/−136 lines. With whitespace ignored (`git diff -w`), 9 files and +32/−37 lines remain. Those are only:
  - brace placement (function and class braces onto their own line, empty bodies collapsed to `{}`);
  - removed blank lines;
  - lines wrapped at 100 columns;
  - `#include` lines sorted alphabetically within their existing blocks (`Renderer.h` now includes `core/Vec3.h` before `viewer/Window.h`; neither header depends on the other's order).

  No token other than whitespace and include order changed, and the clear color is still `(0.54f, 0.60f, 0.36f)`.
- **Visible style change in the viewer:** access specifiers moved from `    public :` to `  public:`, which is Microsoft's offset of −2 relative to members.
- **Tests run, with real numbers:**
  - `clang-format --dry-run --Werror` over all 14 files exits 0 (fully formatted).
  - `windows-msvc-debug --clean-first`: 35/35, exit 0, 0 warnings.
  - `ci-windows --clean-first`: 8/8 with `/WX`, exit 0.
  - `ctest` passes on both presets. `morphogen_tests`: 10/10 cases, 35/35 assertions.
  - `morphogen-cli --version` prints version `0.1.0`.
  - `morphogen_viewer.exe` opened `MORPHOGEN` and shut down cleanly.
- **Open items for you:**
  1. **Format check in CI.** Should CI fail on unformatted code (`clang-format --dry-run --Werror`)? Runner clang-format versions differ from the local 19.1.5, so the check would need a pinned clang-format version. That is cheap to add now that the tree is clean.
  2. **`.git-blame-ignore-revs`.** After you commit this, add its hash to that file (`git config blame.ignoreRevsFile .git-blame-ignore-revs`), so `git blame` skips the reformat. GitHub's blame view honors the file automatically.
  3. **The two `/explain` findings in `src/cli/main.cpp`** are still open: the namespace differs from decision 5, and the meaning of `path: ""` needs settling before P4.
- **How to change later:** edit `.clang-format`, run `clang-format -i` over `src/` and `tests/`, and commit the result as a format-only change.

## 5. Change log
- 2026-12-03: proposal written (Sections 1 and 2).
- 2026-12-03: all 11 recommended defaults accepted; status confirmed. P0.1 audit landed (As built, P0.1).
- 2026-12-03: P0.2 landed (CMakePresets.json, shell docs).
- 2026-12-03: P0.3 landed (FetchContent deps, OpenGL::GL, relative include, shouldClose fix, vendored stb).
- 2026-12-03: P0.4 landed (core/cli/viewer/tests targets, options, warnings target, gate_p0 registered).
- 2026-12-03: P0.5 landed (viewer to src/viewer, Vec3 to src/core, src/ as single include root).
- 2026-12-03: P0.6 landed (Vec3 operators, dot, length, normalize, fromRGB255; 8 gate_p0 test cases added).
- 2026-12-03: P0.7 part A (CI workflow, .clang-format, warnings as errors in CI). Part B (format pass) pending.
- 2026-12-03: first CI run failed on both platforms (CMake 4.5 rejects doctest 2.4.11's cmake_minimum_required). doctest bumped to 2.4.12.
- 2026-12-03: P0.7 part B (format pass). All P0 tasks built; gate not yet run.
- 2026-12-03: Phase 0 gate passed on a fresh clone of `ec67ce6`. CI green on both platforms.
