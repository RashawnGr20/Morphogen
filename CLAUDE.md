# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project

Morphogen is a GPU-accelerated parametric design engine (C++17, targeting CUDA + OpenGL). The engine is at an early stage — right now it is a GLFW window with an OpenGL clear-color render loop driven by an `Engine`/`Renderer`/`Window` triple, plus a headless core library, a CLI that prints JSON (its version, the PNG debug pattern, and validating or realizing an architecture design), and a doctest binary.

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

Dependencies come from [cmake/Dependencies.cmake](cmake/Dependencies.cmake) through FetchContent, pinned by SHA256: GLFW 3.4, doctest 2.4.12 and nlohmann_json 3.11.3. The first configure needs network access. `stb_image_write.h` is vendored in [third_party/stb/](third_party/stb/), and [third_party/README.md](third_party/README.md) records the versions. OpenGL comes from `find_package(OpenGL)` and links as `OpenGL::GL`. MSYS2 is not needed.

Installed toolchain: MSVC 19.44 (VS 2022 Build Tools 17.14), CMake 3.31.6, Ninja 1.12.1, CUDA 13.5. GPU: RTX 3080, compute capability 8.6. On Windows, nvcc accepts only MSVC as its host compiler.

Targets (P0.4):
- `morphogen_core` is a static library with no GL and no CUDA. It exposes `src/` as a PUBLIC include root.
- `morphogen_domains` is a static library holding the domain code (so far `src/domains/architecture/`). It links core PUBLIC. Core never includes a domain header. The tests link it.
- `morphogen-cli` prints the Appendix B JSON envelope to stdout. It links core and domains.
  - **Commands:**
    - `--version`.
    - `debug-pattern --out <file.png> [--scale N]` (N from 1 to 64, default 16, giving 512×384).
    - `validate <design.json>` gives `data: {"valid": bool}`.
    - `realize <design.json>` gives the realized plan, and still does so when validation reports errors.
    - `evaluate <design.json> [--constraints f] [--cost f]` gives `data: {valid, metrics, evaluation}`. Metrics come back even for an invalid design. `valid` is `null` if an input file failed. Cost and constraint file errors have their message prefixed with the file name.
    - `render <design.json> --view plan --out <file.png>` writes the plan view at 2× and gives `{view, path, width, height, dx_m, cut_height_m}`. It also renders invalid designs.
  - **Argument and file problems** are envelope errors with exit 0: `NO_COMMAND`, `UNKNOWN_ARGUMENT`, `MISSING_ARGUMENT`, `INVALID_ARGUMENT`, `WRITE_FAILED`, `READ_FAILED`, `BAD_JSON` (a syntax error or a number overflow), and `RENDER_TOO_LARGE` (a plan view over 16 million cells). So are the design's own parse and validation Diagnostics. Only an uncaught engine exception gives `INTERNAL_ERROR` and exit 1.
- `morphogen_viewer` is the window app. It is built only when `MORPHOGEN_BUILD_VIEWER` is ON.
- `morphogen_tests` holds the doctest suites. It is built only when `MORPHOGEN_BUILD_TESTS` is ON.

The remaining options:
- `MORPHOGEN_ENABLE_CUDA` takes `ON`, `OFF` or `AUTO`. It is only resolved, never used, until P10.
- `MORPHOGEN_WARNINGS_AS_ERRORS` defaults to OFF.
- `MORPHOGEN_BOUNDS_CHECKS` takes `ON`, `OFF` or `AUTO`. `AUTO` means on in Debug only. It is a PUBLIC compile definition of core, so every target sees the same value. The CI presets force it `ON`.

Every target of ours links `morphogen_warnings` (`/W4`, or `-Wall -Wextra`).

Tests: each gate is a doctest `TEST_SUITE("gate_pN")`, registered with `add_test(NAME gate_pN COMMAND morphogen_tests --test-suite=gate_pN)` plus `LABELS gate_pN`. `gate_p0` holds the version tests ([tests/gate_p0.cpp](tests/gate_p0.cpp)) and the Vec3 tests ([tests/core/test_vec3.cpp](tests/core/test_vec3.cpp)). `gate_p1` holds the grid, colormap, image/PNG, envelope and debug-pattern tests ([tests/core/](tests/core/)), plus a second ctest entry, `gate_p1_cli`, that runs `morphogen-cli debug-pattern` and passes when stdout contains `"ok":true`. `gate_p2` holds the SDF, scene, voxelizer, feature-check, volume-convergence and scene-slice tests ([tests/core/](tests/core/)). It takes about 9 s in Debug and 1 s in Release, mostly the 128³ volume study. Its scene-slice test writes `gate_p2_materials.png` and `gate_p2_distance.png` to `build/<preset>/test_output/` (the `MORPHOGEN_TEST_OUTPUT_DIR` define), for checking by eye. They are not golden files and are not committed. `gate_p3` holds the metrics, constraint-file and evaluation tests. `gate_p4` holds the architecture-domain tests, including five hand-checked golden designs and a 1 000-tree random tiling property test (seed 4; about 3 s in Debug and 0.2 s in Release), plus six `gate_p4_cli_*` ctest entries (label `gate_p4`) that run `validate` and `realize` on [tests/data/architecture/](tests/data/architecture/) files and match stdout with `PASS_REGULAR_EXPRESSION`. One of them, `gate_p4_cli_validate_invalid_exit`, has no regex, so it checks only that an invalid design exits 0. `gate_p5` holds the architecture metric tests: the P5.1 geometry metrics, the P5.2 circulation distances, the P5.3 cost model, the P5.4 scene, the P5.5 plan view, the P5.8 glazing minimums and the P5.7 full metric set of every golden design against hand values (written out in [docs/validation.md](docs/validation.md)). It takes about 3.6 s in Debug and 0.3 s in Release. The P5.7 scene-vs-box-list agreement test (17 M sampled points, exact material agreement away from faces) is excluded from that entry with `--test-case-exclude` and runs as its own ctest entry, `gate_p5_scene_agreement`, with labels `gate_p5` and `slow` (about 48 s in Debug and 3 s in Release). `ctest -L gate_p5` runs both, and `-LE slow` skips it. The P5.5 plan-view test writes `gate_p5_plan_four_rooms.png`, `gate_p5_plan_appendix_a.png` and `gate_p5_plan_circulation.png` to `build/<preset>/test_output/`, for checking by eye (street at the bottom). They are not golden files. `gate_p5` also has seven `gate_p5_cli_*` ctest entries (label `gate_p5`) that run `evaluate` and `render` on [tests/data/architecture/](tests/data/architecture/) and match stdout. A suite can span several files. The test target defines `DOCTEST_CONFIG_USE_STD_HEADERS`, which MSVC 19.44 needs to print `std::string_view`, and `MORPHOGEN_TEST_DATA_DIR` (the absolute path of [tests/data/](tests/data/)), so tests find golden files from any build directory.

Golden image: [tests/data/debug_pattern.png](tests/data/debug_pattern.png) is the CLI's default `debug-pattern` output, compared byte for byte by `gate_p1`. Regenerate it only on purpose (`morphogen-cli debug-pattern --out tests/data/debug_pattern.png`), look at it to confirm the F is upright and unmirrored, and only then commit it. [.gitattributes](.gitattributes) marks `*.png` binary.

CI: [.github/workflows/ci.yml](.github/workflows/ci.yml) builds and tests the `ci-windows` (MSVC) and `ci-linux` (gcc) presets on every push to `main` and on every PR. Both are CPU-only and build no viewer, and warnings are errors there. If something builds locally but fails CI, look for a warning first. One known trap: a `static_cast<void>(...)` silences MSVC's `[[nodiscard]]` warning but not gcc's `warn_unused_result`, so use the result instead (assign it). Another: gcc's `-Wunused-function` rejects an unused helper in an anonymous namespace, which MSVC's `/W4` never reports, so delete helpers that nothing calls.

Style: [.clang-format](.clang-format) (clang-format 19, shipped with VS Build Tools under `VC/Tools/Llvm/x64/bin`). New and edited code follows it. Run `clang-format -i <file>` on files you touch.

The VS Code task in [.vscode/tasks.json](.vscode/tasks.json) compiles only the *currently open* file with gcc, and points at a gcc that no longer exists. It is unrelated to the real CMake build and should not be used to build the project.

## Architecture

Layout (PLAN.md Section 3; P0.5 migrated to it):

```
src/core/     morphogen_core: Version.{h,cpp}, Vec3.h, Grid.h, Colormap.{h,cpp}, Image.h, Png.{h,cpp}, DebugPattern.{h,cpp}, Envelope.{h,cpp}, Sdf.h, Scene.{h,cpp}, GridGeometry.h, Voxelize.{h,cpp}, FeatureCheck.{h,cpp}, Metrics.{h,cpp}, Diagnostic.h, JsonReader.{h,cpp}, Constraints.{h,cpp}, Evaluation.{h,cpp} (headless, no GL, no CUDA)
src/domains/architecture/  morphogen_domains: Design.{h,cpp}, Rules.h, DesignIO.{h,cpp}, Realize.{h,cpp}, Validate.{h,cpp}, PlanMetrics.{h,cpp}, Circulation.{h,cpp}, Cost.{h,cpp}, BuildScene.{h,cpp}, PlanView.{h,cpp} (links core PUBLIC)
src/cli/      morphogen-cli: main.cpp
src/viewer/   morphogen_viewer: main.cpp, Engine, Renderer, Window
tests/        morphogen_tests: test_main.cpp, gate_p0.cpp, core/test_vec3.cpp (gate_p0), core/test_{grid,colormap,image_png,envelope,debug_pattern}.cpp (gate_p1), core/test_{sdf,voxelize,feature_check,voxel_volume,scene_slice}.cpp (gate_p2), core/test_{metrics,constraints,evaluation}.cpp (gate_p3), domains/architecture/test_{design,design_io,realize,validate,golden_designs,layout_property}.cpp (gate_p4), domains/architecture/test_{plan_metrics,circulation,cost,build_scene,plan_view,golden_metrics}.cpp (gate_p5)
tests/data/   golden files (debug_pattern.png), constraints/ (the two Appendix B example files, copied unchanged), architecture/ (appendix_a.json verbatim from PLAN Appendix A, which is invalid because bed1 has no door; appendix_a_connected.json adds door d2, broken.json is truncated JSON for the `BAD_JSON` test, and single_room, two_rooms, six_rooms_ft, four_rooms_m and circulation_m.json are valid golden designs; circulation_m has a kitchen, a dining room, two bedrooms and two bathrooms for the P5.2 distances; cost_placeholder.json is the sample cost file, kept equal to the built-in placeholder model by a test, and four_rooms_constraints.json is a constraint file that four_rooms_m.json satisfies)
```

Only directories with files in them exist. `solvers/`, `gpu/`, `domains/` and the rest of Section 3 are created by the task that first puts a file there.

**One include root.** `src/` is the only include directory of ours. `morphogen_core` exposes it as PUBLIC, so every target that links core gets it. Includes are therefore always namespaced by folder: `#include "core/Vec3.h"`, `#include "viewer/Renderer.h"`. Never use bare filenames, and never add per-target include dirs for our own code. The one exception is the generated header `core/VersionConfig.h`, which lives in `build/<preset>/generated/` and is visible only to core and the tests.

**Viewer runtime.** It is a single call chain: [src/viewer/main.cpp](src/viewer/main.cpp) constructs `Engine` and calls `run()`.

- [src/viewer/Engine.{h,cpp}](src/viewer/Engine.cpp) owns the main loop (`initialize` → `while(isRunning && !renderer.shouldClose()) update()/render()` → `shutdown`), owns the `Renderer` by value, and tracks `frameCount`.
- [src/viewer/Renderer.{h,cpp}](src/viewer/Renderer.cpp) owns the `Window` by value and a `Vec3 clearColor`. Each frame it polls window events, `glClear`s, and swaps buffers.
- [src/viewer/Window.{h,cpp}](src/viewer/Window.h) is a thin GLFW wrapper (`create`, `pollEvents`, `swapBuffers`, `shouldClose`, `shutdown`).
- [src/core/Grid.h](src/core/Grid.h) defines `morphogen::Grid2D<T>` and `Grid3D<T>`, header-only.
  - **Storage:** one contiguous `std::vector<T>` with **x fastest**: `index(i,j) = i + nx*j` and `index(i,j,k) = i + nx*(j + ny*k)`.
  - **Coordinates:** `int`, with `std::size_t` for the linear index. `j` is y and increases **upward**.
  - **Access:** `at()` throws `std::out_of_range` when `MORPHOGEN_BOUNDS_CHECKS` is on. `coords()` is the inverse of `index()`.
  - **Other members:** `fill`, `minValue`/`maxValue` (not `min`/`max`, which clash with `<windows.h>` macros) and `data()`.
  - **Restrictions:** sizes below 1 throw `std::invalid_argument`. `bool` elements are rejected at compile time, so use `std::uint8_t`.
  - **No geometry:** there is no cell size or origin inside `Grid`. That lives in `GridGeometry` (below).
  - **`sliceZ(grid3d, k)`** is a free function that copies one z layer into a `Grid2D`. It always throws `std::out_of_range` for a bad `k`.
- [src/core/Colormap.{h,cpp}](src/core/Colormap.h), [Image.h](src/core/Image.h) and [Png.{h,cpp}](src/core/Png.h) turn a `Grid2D` into a PNG: `colorize` (the **only** y-flip, image rows are top first) → `upscaleNearest` → `encodePng` (stb, in memory) → `writeFile` (`std::ofstream`, binary). `writePng` chains all four. Colormaps are `Viridis` and `CoolWarm`, 256-entry byte tables with clamping and NaN as magenta. stb is compiled only in `Png.cpp`, and `morphogen_core` links `morphogen::stb` PRIVATE. The conventions are written down in [docs/architecture.md](docs/architecture.md).
- [src/core/DebugPattern.{h,cpp}](src/core/DebugPattern.h) builds the 32×24 orientation test grid: a 0 to 0.6 left-to-right gradient with an upright "F" of value 1.0. A mirrored or rotated F in the PNG means a flip or transpose bug.
- [src/core/Envelope.{h,cpp}](src/core/Envelope.h) builds the Appendix B envelope (`makeEnvelope`, `addError`). An error with no location has `"path": null`, while `""` is the JSON Pointer for the whole document. Core links `nlohmann_json` PUBLIC for it. [src/cli/main.cpp](src/cli/main.cpp) keeps its command handlers in `namespace morphogen::cli`.
- [src/core/Sdf.h](src/core/Sdf.h) is header-only (so P8/P10 can mark it host+device). It defines `Shape`, `Op` and the 32-byte `Primitive` (center, halfSize, radius, shape, op, material). `static_assert`s pin its size, trivial copyability and standard layout, because it will be copied to the GPU as is. It also has the exact distances `boxDistance`, `sphereDistance` and `cylinderZDistance`, plus `primitiveDistance`, which switches on the shape. Distance is negative inside. `SdfSample {distance, material}` and `evaluatePrimitives(ptr, count, p)` fold a primitive array: union is min and paints its material where it is inside, subtract is max(d, -di), intersect is max and clips without painting, and the material is reset to 0 wherever d >= 0. So `material != 0` exactly when `distance < 0`, and an empty scene is +infinity.
- [src/core/Scene.{h,cpp}](src/core/Scene.h) has the validating builders `makeBox(lo, hi)`, `makeSphere`, `makeCylinderZ(cx, cy, z0, z1, r)`, and the 2D `makeRect`/`makeCircle`. The 2D builders are z-extruded by `kExtrudeHalfHeight` (1e4) and sampled at z = 0. `class Scene` owns a `std::vector<Primitive>`. `add(shape, op, material)` throws for a union with material 0 and stores 0 for subtract and intersect. `evaluate`, `distance` and `material` call `evaluatePrimitives`. The material rule is written down in [docs/architecture.md](docs/architecture.md).
- [src/core/GridGeometry.h](src/core/GridGeometry.h) (header-only) defines `GridGeometry2D {nx, ny, dx, x0, y0}` and `GridGeometry3D {nx, ny, nz, dx, origin}`. Cells are square or cubic, and the origin is the **lower corner** of cell 0. `cellCenter(i, j[, k])` returns `origin + (i + 0.5) * dx`; it is the only place that formula lives, and 2D centers have z = 0. `validate()` throws `std::invalid_argument`.
- [src/core/Voxelize.{h,cpp}](src/core/Voxelize.h) has `voxelize(scene, geometry)` (material per cell center, giving `Grid<std::uint8_t>`), `sampleDistance` (giving `Grid<float>`) and `countMaterials(mask)` (giving `std::array<std::size_t, 256>`), each in a 2D and a 3D overload. They are single-threaded.
- [src/core/FeatureCheck.{h,cpp}](src/core/FeatureCheck.h) has `minFeatureCells(mask, material, limit = kDefaultFeatureLimit (8))`, in 2D and 3D. It returns the largest `w <= limit` such that every cell of that material lies in an all-material `w`-square or `w`-cube inside the grid (a morphological opening, computed with separable run-length erode and dilate passes). It returns `std::nullopt` if the material is absent, and throws for `limit < 1`. It works for material 0 (gaps). A one-cell bump on a curved surface reports 1.
- [src/core/Metrics.{h,cpp}](src/core/Metrics.h) has `class Metrics`, a `std::map<std::string, MetricValue {value, unit}>`, sorted by name. `add(name, value, unit)` throws `std::invalid_argument` for a name outside `[a-z0-9_]+(\.[a-z0-9_]+)*`, a non-finite value or an empty unit, and `std::logic_error` for a duplicate. `find` returns a pointer or `nullptr`. `names()` and iteration are sorted. `toJson(metrics)` gives `{name: {unit, value}}`. Units are never converted.
- [src/core/Diagnostic.h](src/core/Diagnostic.h) defines `Diagnostic {code, optional path, message, hint}`, one user-facing error (the in-memory form of an envelope error). `addError(envelope, diagnostic)` in `Envelope.h` copies it into the envelope. User mistakes are returned as Diagnostics. Exceptions are only for engine bugs (they become `INTERNAL_ERROR`).
- [src/core/JsonReader.{h,cpp}](src/core/JsonReader.h) is the shared JSON-reading helper for every parser. `JsonReader(object, path, errors)` is a short-lived reader holding references, so it must never outlive the JSON or the error vector. It has `allowOnly(keys[, hint])` (`UNKNOWN_FIELD`), typed `string`/`number`/`integer` reads with `Need::Required` (`MISSING_FIELD` with the given hint) or `Need::Optional`, returning `ReadStatus::Absent/Ok/Bad` (`INVALID_TYPE`; non-finite numbers give `INVALID_VALUE`), and `object`/`array` children. `expectObject`, `addDiagnostic` and `pointerToken` sit beside it.
- [src/core/Constraints.{h,cpp}](src/core/Constraints.h) has `parseConstraints(json)`, which returns `ParsedConstraints {optional<ConstraintSet>, vector<Diagnostic>}` with every error in one pass. The set holds `HardClause {metric, op Le/Ge/Eq, value, tolerance}` and `SoftClause {metric, goal, weight, scale}`. `spelling(op)` and `spelling(goal)` give the file words. They are deliberately not called `toString`, because doctest finds an unqualified `toString` by argument-dependent lookup and breaks. The file format and error codes are written down in [docs/architecture.md](docs/architecture.md).
- [src/core/Evaluation.{h,cpp}](src/core/Evaluation.h) has `evaluate(constraintSet, metrics)`, which returns `Evaluation {hard, soft, feasible, softScore, errors, availableMetrics}`. Results are in file order: `HardResult {clause, optional actual, unit, passed, violation}` and `SoftResult {clause, optional actual, unit, contribution}`. Boundaries are inclusive. `softScore` is a sum of ±weight·actual/scale, higher is better, computed even when infeasible. An unknown metric gives an `UNKNOWN_METRIC` Diagnostic (the hint lists the 3 nearest names by edit distance) and makes the design infeasible. `toJson(evaluation)` gives the result object, with `available_metrics` only after an unknown metric. The rules are written down in [docs/architecture.md](docs/architecture.md).
- [src/domains/architecture/Design.{h,cpp}](src/domains/architecture/Design.h) (`namespace morphogen::architecture`) has the design types.
  - **Units:** every length is in meters (`double`). `units` remembers the input `ft`/`m` for output only. `toMeters`/`fromMeters` use 0.3048.
  - **`Rect`** holds min and max corners `{x0, y0, x1, y1}` in lot coordinates.
  - **The layout** is a flat `vector<LayoutNode>`, with `LayoutNode = std::variant<Split {axis, ratio, a, b}, Room {id, type}>`, the root at index 0 and children by index.
  - **`Opening`** has `where = std::variant<OnExterior {room, side}, BetweenRooms {array<string, 2>}>`, plus `pos`, `width`, and `sill`/`head` for windows.
  - **Enums:** `RoomType` is a closed list of 10 (`kRoomTypeCount`). Enums map to and from their JSON words through `spelling(...)` and `...FromSpelling(...)`, which returns `std::nullopt` for unknown words.
- [src/domains/architecture/DesignIO.{h,cpp}](src/domains/architecture/DesignIO.h) has `parseDesign(json)`, which returns `ParsedDesign {optional<Design>, errors}`, and `toJson(design)` (input units, converted lengths rounded to 6 decimals, exterior doors written with `to`). `toOutputLength` and `toOutputArea` are the shared output rounding. The schema is written down in [docs/architecture.md](docs/architecture.md).
- [src/domains/architecture/Realize.{h,cpp}](src/domains/architecture/Realize.h) has `realize(design)`, which returns `RealizedPlan`. It never fails for a parsed design, and throws `std::logic_error` for a broken hand-built tree.
  - **`rooms`:** `{id, type, rect, node, path}` in depth-first order.
  - **`walls`:** `WallSegment {orientation, at, from, to, low, high, side}`. Lines within `kGeometryTolerance` are grouped, cut at every endpoint, and runs with the same room pair merged. So two rooms share at most one segment, and `-1` means outside.
  - **`openings`:** `PlacedOpening {issue, wall, from, to}`, with `PlacementIssue` one of `None`, `UnknownRoom`, `NotOnExterior`, `NoSharedWall` or `OutOfRange`. Geometry is decided here; messages are written in the validator.
  - **Also:** `findRoom(plan, id)` returns the first match or -1, and `toJson(plan, design)` is the `realize` command's data.
- [src/domains/architecture/Validate.{h,cpp}](src/domains/architecture/Validate.h) has `validate(design, plan)`, which returns every semantic error as a `vector<Diagnostic>`, in a fixed order with follow-on errors suppressed. It turns `PlacementIssue`s into the Appendix A codes plus `UNKNOWN_ROOM` and `OPENINGS_OVERLAP`, and checks reachability from the entry door by BFS. Hint numbers use the input units, and name lists are sorted alphabetically. The rules are written down in [docs/architecture.md](docs/architecture.md).
- [src/domains/architecture/PlanMetrics.{h,cpp}](src/domains/architecture/PlanMetrics.h) has `addGeometryMetrics(metrics, design, plan)`: `total_area`, `lot_coverage`, `geometry.min_room_dim`, `geometry.window_area`, `rooms.<id>.{area,aspect,glazing_ratio}` and all 10 `count.<type>`. Lengths and areas are in the input units, rounded like `realize`; ratios have unit `1`, counts `count`. A duplicated room id gets no per-room metrics. It also has `addCirculationMetrics`: `reachable_from_entry`, `circulation.entry_to.<id>`, `circulation.kitchen_to_dining` and `circulation.bed_to_bath.<id>`, in the input length unit, left out when unreachable. `addGlazingRuleMetrics` (P5.8) adds `glazing.rooms_below_min` and `glazing.min_habitable_ratio` from the per-type `kMinimumGlazing` table. `addCostMetrics` adds `geometry.wet_wall_length` and `cost.estimate`, and `computeMetrics(design, plan, cost)` runs all four adders.
- [src/domains/architecture/Cost.{h,cpp}](src/domains/architecture/Cost.h) has `CostModel {areaRatePerM2, wetWallRatePerM, windowRatePerM2, currency}`, `placeholderCostModel()` (the `kPlaceholder...` constants in `Rules.h`), `parseCostModel(json)` (returns `ParsedCostModel`, SI rates ≥ 0), `isWetRoom` (kitchen, bathroom, laundry), `wetWallLength(plan)` (each segment touching a wet room, once), `windowArea` (one window or the whole design), `roomWindowAreas` (per room, indexed like `plan.rooms`) and `estimateCost`. The cost is computed in SI, so it does not depend on the input units.
- [src/domains/architecture/BuildScene.{h,cpp}](src/domains/architecture/BuildScene.h) turns `(design, plan, SceneOptions)` into 3D geometry two ways. `buildScene` gives an SDF `Scene`: wall boxes (centered, 0.15 m, extended half a thickness at the ends), then opening cut-outs (subtract), then floor, roof and neighbor boxes. `buildBoxes` gives the same house as plain `SceneBox`es, with cut-outs removed by `subtractBox`; it is Phase 8's oracle, read with `boxMaterialAt`. z = 0 is the floor top. Materials are wall 1, floor 2, roof 3, neighbor 4, and the placeholder sizes are in `Rules.h`. Neighbors are a `SceneOptions` input only, not part of the design file yet. The conventions are written down in [docs/architecture.md](docs/architecture.md).
- [src/domains/architecture/PlanView.{h,cpp}](src/domains/architecture/PlanView.h) has `makePlanView(design, plan, sceneOptions, viewOptions)`, which returns `PlanView {geometry, values}`. It voxelizes one 3D layer at `cutHeight` (1.2 m) with the roof off, then shades: wall 1.0, neighbor 0.8, room 0.45, lot 0.2, ground 0 (`kPlan...`). `dx` is 0.05 m, plus a 1 m margin around the lot. `writePlanPng` writes it with Viridis. More than `kMaxPlanCells` (16 M) throws.
- [src/domains/architecture/Circulation.{h,cpp}](src/domains/architecture/Circulation.h) builds the door graph (`CirculationGraph`: room centers first, then one node per placed door at its midpoint, straight-line edges inside each room) and runs Dijkstra (`shortestDistances`, +infinity for unreachable). The definitions are written down in [docs/architecture.md](docs/architecture.md).
- [src/domains/architecture/Rules.h](src/domains/architecture/Rules.h) holds `kGeometryTolerance` (1e-9 m), `kMaxRooms` (64) and the placeholder `kMinimumSides` and `kMinimumGlazing` tables (glazing 0.08 for living, kitchen, dining, bedroom and office, else 0). `static_assert`s check both are in enum order (`tableInEnumOrder`, a template) and in range. `minimumSide(type)`, `minimumGlazing(type)` and `isHabitable(type)` are constexpr.
- [src/core/Vec3.h](src/core/Vec3.h) defines `morphogen::Vec3`, a header-only float3 POD (12 bytes, trivially copyable). It has constexpr `+`, `-`, both orders of `*` with a scalar, `dot`, and `Vec3::fromRGB255`, plus inline `length` and `normalize`. `normalize` of zero returns zero. It lives in core so the viewer and later core code share it. Solvers will use flat arrays, not `Vec3`.

Ownership goes Engine → Renderer → Window (composition by value, no smart pointers, no polymorphism). The renderer owns the window rather than the engine, so new viewer subsystems that don't belong to rendering should be siblings of `Renderer` inside `Engine`, not children of it. "The engine" in PLAN.md means the headless core and CLI. The class named `Engine` is only the viewer's application loop.

[docs/validation.md](docs/validation.md) is the running log of measured errors and convergence studies (P2.5 voxel volumes, P4.6 random-tree tiling). [docs/architecture.md](docs/architecture.md) holds the Conventions section (indexing, y-up, image rows, colormaps, PNG). [docs/overview.md](docs/overview.md) is an empty placeholder.

When you add a new `.cpp`, add it explicitly to its target in [CMakeLists.txt](CMakeLists.txt), because the build does not glob sources.

## Notes on existing code

- Layout and spacing follow [.clang-format](.clang-format). The whole tree was reformatted once in P0.7. Beyond formatting, the viewer code is still loose: constructors assign members in the body instead of using mem-init lists (`Engine::Engine`, `Window::Window`), and `const` is used inconsistently. Match it when editing rather than refactoring it unprompted.
- `Window::shouldClose()` returns true when there is no window handle (fixed in P0.3), so a failed window creation ends the loop instead of spinning.

## Roadmap and process 

Roadmap: docs/PLAN.md. Current phase: 5. Read Sections 0 to 3 plus the current phase only.
Commands: /phase <N>, /task <PN.M>, /explain <target>, /gate [N].
Process: design note first (docs/design/TEMPLATE.md), wait for my review, then code, then fill the As-built section.
Never commit or push. Stage with named `git add` only and suggest a message like "P5.2: message"; I review and commit. Never loosen test tolerances. No API keys in the repo.