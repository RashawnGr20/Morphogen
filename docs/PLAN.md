# Morphogen Plan v3: from engine scaffold to an agent-driven design system (architecture first, then PC airflow)

Goal: build Morphogen into a complete system. A user types a design brief in plain language. A Claude-powered agent turns it into machine-checkable constraints, proposes parametric designs, and iterates against a GPU-accelerated engine that evaluates, sweeps and renders them until the constraints pass. The engine is domain-agnostic. The first domain is architecture (floor plans: areas, circulation, glazing, direct sun). The second domain is PC airflow (a 2D heatsink channel, a 3D cooler, a case).

Scope: the whole project. That means the engine library and CLI, the GPU kernels, the renderer and viewer, both domains, a frozen JSON API, the agent, and a measured evaluation of whether the tools help. The sneaker domain is parked until it has a concrete physical model.

This file supersedes the earlier plans. Save it as `docs/PLAN.md`.

---

## 0. How to use this file with Claude Code

1. Put this file at `docs/PLAN.md`. `CLAUDE.md` loads every session, so keep it short and true. Add one line: `Roadmap: docs/PLAN.md. Current phase: <n>.` Do not paste this plan into it, and do not `@import` it (an import loads the whole file every session).
2. This file is long on purpose. A session only needs Sections 0 to 3 and the current phase. The kickoff prompt (or the `/phase` command) says so.
3. Start each phase in a fresh session, in plan mode first (Shift+Tab twice, `/plan`, or `claude --permission-mode plan`).
4. Work one task at a time. Task IDs (P5.2 and so on) match the commits you make, the tracker in Section 10, the tests and the design notes.
5. When a task lands, tick it in Section 10, fill in the "As built" part of its design note, and correct `CLAUDE.md` wherever a fact changed (for example the "empty scaffolding" list).

Kickoff prompt template (or just run `/phase <N>`):

```
Read CLAUDE.md and Sections 0 to 3 of docs/PLAN.md, then Phase <N> only, starting with task <N>.1.
First confirm that the previous phase's gate passes on a clean build (ctest -L gate_p<N-1>).
Then write docs/design/p<NN>-<slug>.md from docs/design/TEMPLATE.md, proposal sections only (Section 2 of the template).
Do not write code. Stop and wait for my review of the design note.
```

### Explain as you build (design notes)

You want to see what was built and why, so you can change it while it is cheap to change. Every phase therefore has one design note, `docs/design/pNN-<slug>.md`, written from `docs/design/TEMPLATE.md`, in two halves:

1. **Proposal, written before any code.** Files and signatures, how the pieces fit, the reason for each decision (with the alternative that was rejected and what the choice costs), the C++ features used and what they do in plain words, the decisions that are yours to make with a recommended default, and how it will be tested. Claude Code stops here and waits. You mark each decision accepted or changed in the note.
2. **As built, written after the task lands.** What differs from the proposal and why, the tests that ran with real numbers, known limitations, and for each decision what it would take to change it later.

Rules:

- The note explains the C++ in terms of this codebase. "We use `std::span` here so kernels cannot be handed a wrong length" is useful. A generic tutorial paragraph is not.
- Anything that is cheap now and expensive later is flagged in the proposal under "Decisions for you". Typical ones are data layout (SoA or AoS), the scalar type, ownership of GPU memory, public header shape, JSON schema fields and anything that appears in the serve API.
- A task is not done until its As-built section exists and matches the code. If code and note disagree, the note is wrong and gets fixed.
- `/explain <file, class or task>` produces an on-demand plain-language walkthrough from the code and the notes, and reports any mismatch. It never edits code.
- Not every task needs a long note. Small tasks get a few lines under their phase's note. The proposal is mandatory for any new public type, any new directory, any GPU kernel and any schema change.

### How phases are built

Every phase adds one new risk on top of a base that earlier gates already proved. Each phase lists:

- **Trusted base:** what earlier gates verified, so a failure is not blamed on it.
- **New risk:** the only thing that is suspect while the phase is in progress.
- **Gate:** tests that must pass before the next phase starts. Gates stay in the suite permanently as regression tests.
- **If it fails:** where to look first.

### Debugging protocol

1. Run `ctest -L gate_p<N>`. If it fails, run the earlier gates to confirm the base is still green.
2. Look at the image. Every field and every scene can be dumped to PNG (Phase 1 onward). Mirrored plans, leaking walls and wrong shadows are obvious by eye and invisible in numbers.
3. Bisect over your task commits (you make one commit per task after review).
4. Log what happened in `docs/debug-log.md`: symptom, cause, fix. Repeat offenders go into the failure table in Section 7.

### Working agreements for Claude Code

- Read `CLAUDE.md` and the current phase before writing code. Do not claim a feature exists unless it is built and tested.
- Write the design-note proposal first and wait for my review before implementing (see "Explain as you build"). After the task lands, fill in the As-built section.
- Explain C++ constructs in the note by what they do in this code. Name the alternative that was not chosen.
- Build and run tests before calling a task done. Report what was actually run and what it printed.
- Never run `git commit`, `git push`, `git stash`, `git reset`, `git checkout` on tracked files, or any command that rewrites history. Stage finished work with `git add` (named files only, never `git add -A`) and stop. I review `git diff --staged` and commit myself. At the end of each task, print the suggested commit message in the form `P5.2: circulation distances over the door graph`, one commit per task, and a list of the staged files.
- Do not start the next task while the previous one is staged and unreviewed, unless I say to continue. If I have not committed yet, build on the working tree and say so.
- The CMake build does not glob sources. New `.cpp` and `.cu` files go into the target explicitly.
- Do not add dependencies beyond the ones named in this plan without asking. Python dependencies are `anthropic`, `pytest`, and (for analysis only) `numpy` and `matplotlib`.
- C++ tests use doctest. Each gate is a `TEST_SUITE("gate_pN")`, registered in CMake with `LABELS gate_pN`, so `ctest -L gate_pN` runs one gate. Long tests also get the label `slow`. Python tests live under `agent/tests` and run with `pytest`.
- Any GPU code needs a CPU reference and a parity test. GPU parity is judged on aggregate quantities with stated tolerances, never exact per-cell or per-ray equality.
- Never loosen a test tolerance to make it pass. If the achieved error is larger than expected, record it in `docs/validation.md` with the reason and ask me.
- Reference values from papers (benchmark tables, drag coefficients) must be verified against the source before they are committed to `tests/data/`. If the source is unreachable, stop and ask me to paste the numbers.
- API keys come from the environment and are never committed. No test may need an API key or a network connection.
- The CLI writes JSON to stdout only. Logs go to stderr.
- Changing a design schema means bumping `schema_version`, updating `docs/engine-api.md` and updating the golden tests.
- Ask before changing the toolchain, deleting files, or touching git history.
- Match the style of the file you edit. After `.clang-format` lands (P0.7), new code follows it.

---

## 1. Where things stand, and how this maps onto your engine doc

Sources: your `CLAUDE.md`, the README and the engine doc. P0.1 checked these against the tree on 2026-12-03 and corrected the list below. Details are in `docs/dev-setup.md`.

- C++17, CMake with Ninja, GLFW and OpenGL. `Engine` owns `Renderer`, which owns `Window`. The window clears to sage green `(0.54, 0.60, 0.36)`. `Vec3` is a float3 with two constructors.
- The build was written for MSYS2 UCRT64 gcc, which is not installed on this machine. Installed and on PATH: MSVC 19.44 (VS 2022 Build Tools 17.14), CMake 3.31.6, Ninja 1.12.1 and CUDA 13.5. The GPU is an RTX 3080 (compute capability 8.6).
- **The window app does not build today.** Configure fails because `find_package(glfw3)` finds nothing, and `main.cpp` includes `Engine.h` through an absolute path (`C:\Users\Rashawn\...`) that does not exist. P0.3 fixes both.
- CUDA and ImGui are not linked. `tests/` does not exist.
- The scaffolding dirs `src/domains/architecture/`, `src/gpu/kernels/raymarch/` and `src/engine/math/sdf/camera/` do not exist either. They are only names in the README and `CLAUDE.md`. `docs/architecture.md` and `docs/overview.md` exist and are empty.

With architecture first, the plan follows your doc's roadmap closely:

| Your doc phase | Handling in this plan |
|---|---|
| 0 to 4 (skeleton, loop, window, renderer abstraction) | Kept. The `Engine`/`Renderer`/`Window` code becomes the viewer app (P0.5, P13) |
| 2 Vec3 (in progress) | Finished minimally in P0.6. Solvers use flat arrays, not `Vec3` |
| 5 Architecture domain | P4 and P5 |
| 6 Simple geometry | Folded into P2. A box is just an SDF primitive, so there is one geometry system |
| 7 SDF / field representation | P1 (fields) and P2 (SDF, voxelization) |
| 8 CUDA integration | P10 |
| 9 CUDA ray marching | P8 (host and device tracer), P11 (daylight kernel), P15 (live render) |
| 10 Parameter UI | P13 |
| 11 Analysis overlays | P16 |
| 12 Export | P16 |

Added because the project's purpose is constrained optimization with an agent: metrics and constraints, sweeps, a serve API, the agent and its evaluation, and the whole PC airflow domain.

Three deliberate changes, with reasons:

1. **Headless first, window later.** Fields and scenes go to PNG from Phase 1, and the viewer arrives at Phase 13, when there is something worth looking at.
2. **CPU reference before every GPU port.** The validated CPU implementation is the oracle for CUDA.
3. **One geometry system and one tracer.** Every scene is a 3D SDF scene. The same ray tracer produces the sun analysis, the shaded renders and the shadows.

---

## 2. Key decisions

### D1. Toolchain for CUDA

As far as I know, `nvcc` on Windows only accepts MSVC (`cl.exe`) as its host compiler, so the current UCRT64 gcc setup cannot build CUDA targets. P0.1 confirmed this for CUDA 13.5: the Windows installation guide lists only MSVC (VS 2019, 2022 and 2026) as a host compiler. See `docs/dev-setup.md`.

- Option A (recommended): MSVC Build Tools plus the CUDA Toolkit, native Windows, CMake presets with Ninja. The viewer needs a native GL window, so this is the least friction.
- Option B: WSL2 with gcc and the CUDA toolkit. Fine for the headless engine and the agent, rougher for the OpenGL viewer.
- Either way, `morphogen_core` builds with no CUDA and no OpenGL, so CPU-only development and CPU-only CI always work.
- If this machine has no NVIDIA GPU, everything still works on the CPU backend. Only the GPU phases (10 to 12, 15, 28, 29, 35) are blocked, and the plan degrades gracefully because every GPU feature has a CPU twin.

### D2. Layering

- `morphogen_core`: math, grids, SDF scene, voxelizer, tracer, units, JSON IO, metrics, constraints, sweep, domain interface. No OpenGL, no CUDA.
- `morphogen_solvers`: CPU reference solvers for airflow (LBM, scalar transport). Depends on core.
- `morphogen_gpu`: CUDA backend. Optional.
- `morphogen_domains`: `architecture`, `pc_airflow`, `toy`. Each depends on core (and solvers where needed). Engine code never includes a domain header. Domains register themselves.
- `morphogen_viewer`: GLFW, glad, OpenGL, ImGui.
- `morphogen-cli`: headless executable, including serve mode.
- `agent/`: the Python agent. It talks to the engine only through the JSON API.
- `morphogen_tests`: doctest suites.

### D3. Geometry: one SDF scene

A scene is an ordered list of flat POD primitives (box, sphere, z-axis cylinder) with an operation (union, subtract, intersect) and a material id. Domains build scenes from parameters. Material ids are plain integers, and each domain defines its own table. Grid-based solvers see a voxelized material grid and never touch the SDF. Rays see the SDF directly.

Limits worth knowing: voxelization gives staircase boundaries (first-order geometric error), and features thinner than about two cells cannot be represented. Validators report `FEATURE_TOO_THIN` instead of silently dropping them.

### D4. The domain interface is extracted, not predicted

Phases 4 and 5 build the architecture domain with a clear seam. Phase 6 extracts the minimal `Domain` interface from that working code and adds a trivial `toy` domain with closed-form metrics, which keeps sweep and constraint tests fast and exact. The PC airflow domain (Phase 27) is the real test of the abstraction. Any engine change it forces is logged in `docs/architecture.md` as a flaw in the interface, with a note on whether the fix belongs in the interface or in the domain.

### D5. Compute backends: CPU reference, GPU twin

Each GPU feature has a CPU implementation and a CUDA implementation behind a small feature-specific interface (`IDaylightEvaluator`, `ILbmSolver`), plus a shared `ComputeContext` for device selection, streams, RAII buffers and memory budgeting. The CPU version is written, tested and validated first. CPU tests run in double precision where it matters, and the GPU runs float. GPU parity tolerances come from the observed float-versus-double difference on the CPU. `--backend cpu|cuda|auto` selects at runtime.

### D6. One tracer for analysis and for pictures

The ray tracer is written once, as header-only code that compiles for both host and device (a `MORPHOGEN_HD` macro that expands to `__host__ __device__` under nvcc and to nothing otherwise). It serves three jobs: sun analysis rays from floor samples (P8, P9, P11), camera rays for shaded renders (P14, P15), and shadow rays inside those renders. Because shading and analysis share a tracer, a sunlit patch on the floor in the picture is exactly the patch the daylight metric counted. A test enforces this (P14.4).

Shading model: normals from central differences of the SDF, Lambert from the sun direction, a constant ambient term, hard shadows from one shadow ray, per-material albedo. Soft ambient occlusion from a few SDF samples along the normal is an optional extra. OpenGL only displays the finished image on a textured quad (a few lines of GLSL). If you later want a pure GLSL fragment-shader ray marcher, it can be added as a second renderer, but it would not share code with the analysis.

Windows are open holes in v1: sun passes through them fully, with no glass attenuation, no sky light and no interior bounce. Metrics are labelled direct-sun proxies, not daylight factors.

### D7. The agent proposes, the code judges

The model chooses topology and proposes designs and parameters. Everything that decides whether a design is good (validity, metrics, constraint satisfaction) is computed by the engine. The harness evaluates the hard constraints itself and builds the final report from engine output, so every number the user sees is real. The agent talks to the engine through the serve API as a subprocess, with no bindings, which keeps it language-agnostic, easy to test with a fake engine, and lets one CUDA context stay warm.

### D8. Airflow solver: lattice Boltzmann

D2Q9 in 2D, D3Q19 in 3D, with a `Real` template parameter (float or double). LBM maps directly onto CUDA, handles arbitrary voxel geometry through bounce-back, and needs no mesh generation.

- The first collision operator is BGK, the simplest reference. TRT (two relaxation rates, magic parameter 3/16) follows in the walls phase and becomes the default, since it costs about the same and gives better wall accuracy and stability.
- Turbulence modeling (LES) arrives in the 3D phases only. Turbulence is not a 2D phenomenon, so 2D runs stay laminar.
- Fans are body-force regions. Rotating blades are not modeled.

### D9. Heat: explicit scalar transport with conjugate conduction

Temperature is a scalar on the same grid, advected with the LBM velocity (first-order upwind), with diffusion everywhere. Solids and fluid are handled in one equation: volumetric heat capacity times dT/dt equals the divergence of conductivity times gradient of T, plus sources. Face conductivity uses the harmonic mean, so heat flux across a solid-fluid interface is conservative.

Steady state is the goal (D11). Steady results do not depend on heat capacity, and metals have heat capacity thousands of times larger than air, which would make explicit time marching crawl. So solids get a pseudo heat capacity chosen to keep the solid diffusion number near the explicit stability limit. Transient temperatures are therefore not physical in v1, and `docs/units.md` must say so.

Out of scope for v1: buoyancy, radiation, temperature-dependent properties.

### D10. Units and the Reynolds budget (airflow)

Schemas are in SI. A single `LatticeUnits` class converts to lattice units. With lattice velocity `u_lat` (default 0.05, never above 0.1), physical peak velocity `U`, cell size `dx` and kinematic viscosity `nu`:

```
nu_lat = nu * u_lat / (U * dx)
tau    = 3 * nu_lat + 0.5
```

`tau` must stay above a floor (`tau_min`, default 0.52, configurable) or the solver goes unstable. Rearranged, the condition is `U * dx <= nu * u_lat / nu_lat_min`. For air (`nu` about 1.5e-5 m^2/s), `u_lat` 0.05 and `tau_min` 0.52, the right side is about 1.1e-4 m^2/s. Then `U` = 0.5 m/s needs `dx` of about 0.22 mm or finer, and `U` = 2 m/s needs about 0.056 mm. The units phase recomputes these numbers in tests.

This one inequality shapes the airflow roadmap:

- A 2D laminar heatsink channel at about 0.5 m/s fits comfortably, so it comes first.
- A 3D cooler at realistic fan velocities needs either very fine grids or a turbulence model.
- A full case at 3 mm cells is far outside the laminar budget, so case results rely on LES and are only good for comparing designs against each other.

The airflow validator must emit `TAU_UNSTABLE` as an error when `tau` falls below the floor, with a hint to lower the velocity or refine `dx`.

### D11. Steady state only (airflow)

Airflow reports steady-state metrics. Every evaluation reports `converged`, the step count and a residual. A run that hits the step cap is reported as not converged, never silently accepted.

### D12. See your results

Fields and scenes export to PNG from Phase 1, designs to OBJ and sun samples to CSV in Phase 16, and airflow fields to VTK (for ParaView) in Phase 37. Debugging by image beats debugging by printed numbers.

---

## 3. Target repo layout

```
Morphogen/
  CMakeLists.txt
  CMakePresets.json
  CLAUDE.md
  README.md
  cmake/Dependencies.cmake
  third_party/            (vendored: stb_image_write.h, glad)
  docs/
    PLAN.md
    design/               (TEMPLATE.md and one note per phase, pNN-<slug>.md)
    dev-setup.md          (P0.1)
    units.md              (P23)
    validation.md         (running log of benchmark errors and convergence studies)
    benchmarks.md         (GPU benchmarks, from P11 onward)
    architecture.md       (interface decisions and the friction log)
    engine-api.md         (P17)
    debug-log.md
    results.md            (P22, P39)
  src/
    core/                 (math, grid, sdf, voxelize, tracer, units, json_io, metrics, constraints, sweep, domain)
    solvers/              (lbm2d, lbm3d, scalar_transport, boundaries, collision)
    gpu/                  (compute_context, kernels/)
    domains/
      toy/
      architecture/
      pc_airflow/
    viewer/               (the existing Engine, Renderer, Window, plus ImGui panels)
    cli/                  (main.cpp, commands/, serve)
  agent/
    pyproject.toml
    morphogen_agent/      (engine_client, tools, state, loop, prompts/<domain>/, run.py)
    tests/
    bench/                (benchmark prompts, runner, analysis)
  runs/                   (gitignored traces)
  tools/                  (plotting scripts, benchmark runners)
  tests/
    data/                 (golden designs, expected outputs, reference tables)
```

Single include root `src/` with namespaced includes (`#include "core/Vec3.h"`). The existing `src/engine`, `src/render/opengl` and `src/application` folders are migrated in P0.5. The class named `Engine` becomes the viewer's application loop. "The engine" in this document means the headless library and CLI.

---

## 4. Milestones (natural stopping points)

Sizes: S is a session or two, M is several sessions, L is a week or more of part-time work. Each milestone leaves a coherent project, so stopping at any of them is fine. M4 is the headline: a prompt becomes a verified floor plan, with measured evidence that the tools help, and it needs no fluid simulation at all.

| Milestone | After phase | What exists |
|---|---|---|
| M1 | 9 | A CPU architecture evaluator: floor plan JSON in, validated metrics out (areas, circulation, glazing, direct sun), constraints, and seeded sweeps |
| M2 | 12 | The same evaluator on CUDA, with measured speedups and batched GPU sweeps |
| M3 | 16 | An interactive architecture studio: viewer, shaded 3D view with sun and shadows, analysis overlays, exports |
| M4 | 22 | The agent: a single prompt becomes a verified floor plan, with a benchmark comparing tool-using conditions against a single-shot baseline |
| M5 | 29 | A second domain: a validated 2D airflow and heat solver, a heatsink scenario, GPU-accelerated, with sweeps |
| M6 | 37 | 3D airflow (a cooler and a case) on the GPU, with fan and turbulence models, plus a 3D viewer and exports |
| M7 | 39 | The agent working across both domains, with a cross-domain evaluation and the final write-up |

---

## 5. Phases

### Part A: Foundation

#### Phase 0: Build and test foundation (M)

Trusted base: your window app builds on this machine today.
New risk: toolchain and build configuration only.

- **P0.1 Audit.** Read the tree and correct Section 1 and `CLAUDE.md` where they are wrong. Run `nvidia-smi`, `nvcc --version`, `cl`, `cmake --version`, `ninja --version`. Write findings to `docs/dev-setup.md`. Change no build files.
- **P0.2 Toolchain decision.** Apply D1. Add `CMakePresets.json` (`windows-msvc-debug`, `windows-msvc-release`, a Linux gcc preset). Document which shell to open so `cl` is on the path.
- **P0.3 Portability.** Replace the absolute include in `main.cpp`. Use `find_package(OpenGL)` and `OpenGL::GL`. Add `cmake/Dependencies.cmake` with FetchContent for glfw, doctest and nlohmann_json. Vendor `stb_image_write.h`. Do not add ImGui or glad yet. Nothing should need MSYS2 to provide GLFW afterwards.
- **P0.4 Split targets.** `morphogen_core` (static library, no GL, no CUDA), `morphogen_viewer` (the current window app), `morphogen-cli` (prints version as JSON), `morphogen_tests`. Options `MORPHOGEN_ENABLE_CUDA` (AUTO) and `MORPHOGEN_BUILD_VIEWER` (ON).
- **P0.5 Include root and layout.** Migrate to Section 3 with `src/` as the single include root. Update `CLAUDE.md`, which currently documents bare-filename includes.
- **P0.6 Vec3.** Add only what is needed now: addition, subtraction, scalar multiply, dot, length, normalize, and the RGB 0-255 helper you were exploring. Unit tests for each.
- **P0.7 CI and style.** GitHub Actions building CPU-only (no CUDA, no viewer) on Windows MSVC and Ubuntu and running `ctest`. Add `.clang-format`. Establish the `gate_pN` suite and label convention with a trivial `gate_p0` suite.

Gate: a fresh clone builds with two commands (configure, build). `ctest -L gate_p0` passes. The viewer still opens the sage-green window. `morphogen-cli --version` prints JSON. CI is green on both platforms.
If it fails: this phase has no numerics, so failures are configuration. Check that the shell has `cl` on the path, that FetchContent can reach GitHub, and that no stale `build/` directory from the old toolchain is being reused.

#### Phase 1: Fields and PNG debug output (S)

Trusted base: Phase 0.
New risk: indexing and orientation. This is where y-flips and transposes get caught, once, before any physics exists.

- **P1.1 Grids.** `Grid2D<T>` and `Grid3D<T>`: contiguous storage with x fastest, an `index(i,j,k)` helper, `at()` with bounds checks in debug builds, `fill`, `min`, `max`.
- **P1.2 Colormaps and PNG.** A perceptual sequential colormap and a diverging one, plus `write_png(grid, path, range, colormap)`. Document the convention: y increases upward in the image, and the writer flips rows accordingly.
- **P1.3 Test pattern.** CLI command `debug-pattern --out file.png` writes an asymmetric pattern (an "F" glyph over a gradient) so flips and transposes are visible at a glance.
- **P1.4 Tests.** Index round trip, colormap endpoints, and a golden PNG hash for the test pattern (regenerated deliberately and only after eyeballing it).

Gate: `gate_p1` passes and the "F" appears upright and unmirrored.
If it fails: a mirrored F means the row flip is missing or doubled. A rotated F means `i` and `j` are swapped in the writer.

#### Phase 2: SDF scene and voxelization (M)

Trusted base: grids and PNG output.
New risk: geometry only. No solver exists yet.

- **P2.1 Primitives.** Flat POD structs (no virtual functions, since this data will be copied to the GPU later): box, sphere, z-axis cylinder. Builders for 2D shapes create z-extruded boxes and cylinders, because 2D scenes are sampled on the z = 0 plane.
- **P2.2 Scene operations.** Ordered list with union, subtract, intersect, and a material id per primitive. `distance(p)` and `material(p)`. Rule for material: the last primitive whose distance is negative at `p` wins, and a subtract resets to material 0 (fluid).
- **P2.3 Voxelizer.** Sample cell centers into `Grid2D<uint8_t>` or `Grid3D<uint8_t>`. Report the cell count per material.
- **P2.4 Feature check.** `min_feature_cells(mask, material)` for the `FEATURE_TOO_THIN` validation later.
- **P2.5 Tests.** Aligned box volume exact, sphere and cylinder volume within a stated tolerance with measured convergence as resolution doubles, subtract carving a hole, material priority, and a PNG slice of a test scene (a box with a cylindrical hole and a thin fin).

Gate: `gate_p2` passes and the PNG slice looks like the scene.
If it fails: wrong volumes usually mean cell centers are sampled at corners (off by half a cell) or `dx` is applied twice.

---

### Part B: Architecture domain on the CPU

#### Phase 3: Metrics and constraints (M)

Trusted base: Phases 0 to 2. This phase is pure data, so bugs here are cheap to find.
New risk: the constraint logic.

- **P3.1 `Metrics`.** An ordered map from dotted names to doubles, with units recorded per metric.
- **P3.2 Constraint file.** Hard clauses with `le`, `ge`, `eq` (with a tolerance for `eq`), and soft clauses with `minimize` or `maximize`, a weight and an optional `scale` so soft terms with different units are comparable. Spelled-out operators survive pasting into forms and shells. Example in Appendix B.
- **P3.3 Evaluation.** Per-clause results (metric, operator, target, actual, passed, violation size), overall feasibility, a weighted soft score, and `UNKNOWN_METRIC` listing the available names.
- **P3.4 Tests.** Hand-built metric maps, boundary values, missing metrics, tolerance on `eq`.

Gate: `gate_p3` passes.
If it fails: these are logic bugs. Read the failing clause result and compare it with a hand calculation.

#### Phase 4: Architecture I, schema, realization and validation (M)

Trusted base: grids, SDF, metrics and constraints.
New risk: the design representation and its geometry. No simulation or rays yet.

- **P4.1 Schema and IO.** The slicing-tree design from Appendix A, parsed with nlohmann_json. Unknown fields are errors (this surfaces model typos immediately). `schema_version` is checked. `units` of `ft` or `m` is normalized to meters internally, and results are reported back in the input units.
- **P4.2 Types.** `Design`, `Site`, `LayoutNode`, `Opening`.
- **P4.3 Realization.** Slicing tree to absolute rectangles. Shared edges. Wall segments with shared walls deduplicated and an exterior flag.
- **P4.4 Validator.** Error codes from Appendix A with JSON Pointer paths and hints a model can act on. Includes the door graph and reachability from the entry (`NO_ENTRY`, `UNREACHABLE_ROOM`).
- **P4.5 CLI.** `validate` and `realize`, using the envelope from Appendix B. Exit code 0 whenever the command ran, even if the design is invalid. Nonzero only for engine failures.
- **P4.6 Tests.** At least five hand-built designs with hand-computed rectangles, one invalid design per error code, and a property test that random trees always tile the footprint with no overlap and no gaps (total area equals footprint area).

Gate: `gate_p4` passes.
If it fails: an area mismatch in the property test usually means the split ratio is applied to the wrong axis or the low/high child order is swapped. Dump a realized plan to JSON and check one tree by hand.

#### Phase 5: Architecture II, metrics, scene and plan view (M)

Trusted base: Phase 4.
New risk: metric definitions and scene construction.

- **P5.1 Geometry, program and glazing metrics.** Total and per-room area (gross, from the tree rectangles, not net of walls), lot coverage, minimum room dimension, aspect ratio, room counts by type, glazing ratio per room.
- **P5.2 Circulation.** Shortest-path distances with Dijkstra over door midpoints: entry to every room, kitchen to dining, each bedroom to its nearest bathroom.
- **P5.3 Cost.** `area * rate + wet_wall_length * plumbing_factor + window_area * window_rate`, with coefficients in a config file and labelled placeholders.
- **P5.4 Scene.** Build the SDF scene from the realized design: walls with thickness, floor slab, roof slab, window and door cutouts, optional neighbor massing boxes on the lot boundary. Also build a second representation made only of boxes (each wall split into pieces around its openings). The box list is the oracle input for Phase 8.
- **P5.5 Plan view.** Voxelize a horizontal slice just above the floor, with the roof removed, and write it to PNG.
- **P5.6 CLI.** `evaluate [--constraints file]` returning metrics and per-clause constraint results, and `render --view plan --out file.png`.
- **P5.7 Tests.** Golden designs with hand-computed metrics, circulation distances against hand-computed shortest paths, and a check that the SDF scene and the box list describe the same geometry (volume and sampled inside/outside tests agree).
- **P5.8 Glazing minimums** (added 2026-12-12). A per-room-type minimum glazing ratio (placeholder 8 % for living, kitchen, dining, bedroom and office), and the design-wide metrics `glazing.rooms_below_min` and `glazing.min_habitable_ratio`. A brief's light level ("lots of light") reaches the engine as a constraint on `glazing.min_habitable_ratio`.

Gate: `gate_p5` passes and the plan PNG matches the design by eye.
If it fails: a circulation distance that is too short usually means the path is allowed to cut through a wall instead of a door. Check the graph edges against the plan PNG.

#### Phase 6: Domain interface extraction (S)

Trusted base: Phase 5 works end to end with its own code.
New risk: refactoring. Every earlier test must stay green and unchanged.

- **P6.1 Interface.** From the working architecture code, extract the minimal `Domain` interface: name, JSON Schema of the design, validate, evaluate (returns metrics, warnings, optional images or fields), sweepable parameters, and named views. Virtual functions are fine here, since this is host-side orchestration. Data that goes to the GPU stays plain structs.
- **P6.2 Registry.** Domains register themselves. The CLI takes `--domain` (default `architecture`).
- **P6.3 `toy` domain.** Closed-form metrics over a few numeric parameters (a paraboloid with a known optimum, for example), so sweep tests are exact and fast.
- **P6.4 Boundary check.** A CMake or test-time check that nothing under `src/core` includes a domain header.

Gate: `gate_p6` passes, and every earlier gate passes unchanged.
If it fails: a failing old test means the refactor changed behavior. Revert the last task and redo it in smaller steps.

#### Phase 7: Parameter sweeps on the CPU (M)

Trusted base: the domain interface, with `toy` as an exact oracle.
New risk: sampling, ranking and parallel orchestration.

- **P7.1 Parameter addressing.** Sweepable parameters are numeric leaves addressed by JSON Pointer, each with `min`, `max` and a `type` (`float` or `int`). For architecture these are split ratios, footprint size, window widths and positions, and ceiling height. Topology (which rooms exist, split directions) never changes inside a sweep.
- **P7.2 Samplers.** Random and Latin hypercube, seeded for reproducibility.
- **P7.3 `sweep` command.** Generate N variants, reject invalid ones early, evaluate the rest in parallel (one worker per design), rank by feasibility then soft score, and return the top k with parameters and metrics, plus counts generated, valid and feasible. When nothing is feasible, return the least-violating variants.
- **P7.4 Refinement.** Optional `rounds`: narrow the ranges around the top variants and repeat.
- **P7.5 Outputs.** CSV of every sample and a `tools/plot_sweep.py` script.
- **P7.6 Tests.** On `toy`: the known optimum is recovered, runs are reproducible by seed, and results are identical regardless of thread count. On architecture: a sweep of about 200 variants under an area cap completes and the top results satisfy the hard constraints.

Gate: `gate_p7` passes.
If it fails: results that differ between runs mean unseeded randomness or a shared mutable object between workers.

#### Phase 8: Sun model and ray tracing on the CPU (M)

Trusted base: the scene from Phase 5.
New risk: tracer and sun correctness, verified by two independent implementations.

- **P8.1 Sun model.** Appendix A formulas, rotated by `north_deg`. Tests: noon altitude at an equinox is 90 minus latitude, and at the solstices 90 minus latitude plus or minus 23.44. Azimuth sanity at solar noon in the northern hemisphere (due south).
- **P8.2 Tracer.** An SDF sphere tracer as header-only code that compiles for host and device (the `MORPHOGEN_HD` macro from D6). POD ray and hit structs. Rays start slightly off the surface, with a step cap and a maximum distance. API: `trace(scene, ray) -> Hit`, plus `occluded(scene, ray, max_t)` for shadow and sun rays.
- **P8.3 Oracle.** A separate analytic ray versus axis-aligned-box slab intersector over the box list from P5.4.
- **P8.4 Agreement test.** Hit or miss agreement between tracer and oracle across many random rays and several designs. Report the disagreement fraction. Grazing-angle differences are expected and everything else is a bug.
- **P8.5 Performance baseline.** Rays per second, single-threaded, for the tracer and for the oracle. This is the CPU baseline for Phase 11.

Gate: `gate_p8` passes.
If it fails: systematic disagreement in one direction usually means the start offset is too small (self-intersection) or the box decomposition of a wall has a gap at a window edge.

#### Phase 9: Direct-sun metric (M)

Trusted base: tracer and oracle agree, sun model verified.
New risk: sampling and aggregation of the daylight metric.

- **P9.1 Sample grid.** Per room, sample points at 0.5 m spacing, 0.75 m above the floor, inset from the walls.
- **P9.2 Evaluator.** For each sample and each sun direction (Mar 21, Jun 21 and Dec 21, half-hour steps, sun above the horizon), a ray toward the sun is lit if it escapes the scene. Report mean lit hours per room for each reference day. Deterministic, parallel over samples. Behind `IDaylightEvaluator` with the CPU implementation first.
- **P9.3 Integration.** Metric names `rooms.<id>.sun_hours.mar21`, `.jun21`, `.dec21` in `evaluate`. Document it as a direct-sun proxy (no sky diffuse light, no glazing transmittance, no interior bounce) and not a daylight factor.
- **P9.4 Tests.** A room with a south-facing window gets more December sun than an otherwise identical room with a north-facing window. Lit hours grow with window width. Halving the sample spacing changes room averages by less than a stated tolerance (convergence).
- **P9.5 Sweeps with sun.** A sweep with a soft `maximize` on living-room December sun runs on the CPU. Record the wall time. This is the baseline for Phase 12.

Gate: `gate_p9` passes. M1 is reached.
If it fails: a south-facing room that gets no sun in the northern hemisphere means the `north_deg` rotation is applied the wrong way. Render the sun direction as an arrow in the plan view to check it by eye.

---

### Part C: CUDA and rendering

#### Phase 10: CUDA smoke test and compute context (S)

Trusted base: the CPU engine, all gates through Phase 9.
New risk: the CUDA toolchain and build integration, with no real kernel involved.

- **P10.1 CUDA in CMake.** Enable the CUDA language when `MORPHOGEN_ENABLE_CUDA` resolves on, build `morphogen_gpu`, set `CMAKE_CUDA_ARCHITECTURES` (use `native` if the installed CMake supports it, otherwise the architecture from `nvidia-smi`).
- **P10.2 Device query.** `morphogen-cli devices` prints GPU name, memory and compute capability as JSON.
- **P10.3 `ComputeContext`.** Device selection, stream pool, a `CUDA_CHECK` macro, RAII device buffers, and a free-memory query for budgeting.
- **P10.4 Smoke kernel.** A saxpy-style kernel with copies in both directions. The test passes with a logged skip when no device is present.
- **P10.5 Backend flag.** `--backend cpu|cuda|auto` plumbing. Nothing uses it yet.

Gate: `gate_p10` passes locally with a device, and CPU-only CI stays green. Every earlier gate passes unchanged.
If it fails: a build that cannot find a host compiler is the D1 toolchain issue, so open the shell that has `cl` on the path. A kernel that launches but returns zeros usually means a missing `cudaDeviceSynchronize` or an unchecked error code.

#### Phase 11: Daylight kernel on CUDA (L)

Trusted base: the CPU daylight evaluator (Phase 9), the host/device tracer (Phase 8), the compute context.
New risk: the GPU kernel. Everything else is known good, so any disagreement is a GPU bug.

- **P11.1 Scene packing.** Pack the SDF primitives, sample points and sun directions into flat device arrays.
- **P11.2 Kernel, simple first.** One thread per (sample, sun direction) using the shared tracer, with a reduction to per-room lit hours. Correctness before speed.
- **P11.3 Parity.** GPU versus CPU on the golden designs: per-room hours within a tolerance taken from the observed CPU float versus CPU double difference, and the fraction of rays that disagree logged (grazing cases are expected to differ).
- **P11.4 Optimize.** Only after parity: memory layout, occupancy, early termination. Each optimization is staged as its own change (with its own suggested commit message) and a before-and-after number.
- **P11.5 Benchmarks.** `morphogen-bench` compares CPU one thread, CPU all threads, the analytic oracle on the CPU, and the GPU, across sample counts and scene sizes. Time the GPU with CUDA events and report kernel-only and end-to-end including transfers. Write CSV and `docs/benchmarks.md` including machine specs. Compare against the fastest CPU implementation, otherwise the speedup is inflated.

Gate: `gate_p11` passes and `docs/benchmarks.md` has real numbers, including any scale at which the GPU does not win.
If it fails: parity that fails on a tiny scene points to indexing. A GPU result that is systematically lighter or darker than the CPU points to a different ray epsilon or a different sun direction convention.

#### Phase 12: GPU-batched sweeps (M)

Trusted base: a GPU daylight evaluator that matches the CPU.
New risk: batching and scheduling. A single design is far too small to fill a GPU.

- **P12.1 Packed batch kernel.** Upload N scenes with per-variant offsets and evaluate them in one launch. Results come back per variant.
- **P12.2 `sweep --backend cuda`.** Early validation and scene building stay on the CPU. Measure that they do not become the bottleneck.
- **P12.3 Correctness.** The same seed produces the same designs, so compare GPU sweep results with CPU sweep results: metrics within tolerance, top-k overlap reported (ties may reorder).
- **P12.4 Throughput.** Designs per second versus variant count, CPU all threads against GPU, with the crossover point. Add it to `docs/benchmarks.md`.

Gate: `gate_p12` passes. M2 is reached.
If it fails: results that differ only for some variants in a batch point to a wrong per-variant offset when packing.

#### Phase 13: Viewer I, plan view and parameter panel (M)

Trusted base: the evaluator and its backends. The viewer only consumes results, so it cannot break the numerics.
New risk: OpenGL and ImGui integration.

- **P13.1 Loader and texture.** Vendor glad. Draw a textured quad from an RGBA image with a minimal GLSL shader. The existing `Engine`, `Renderer` and `Window` become the app skeleton.
- **P13.2 ImGui.** Link ImGui. Panel with frame time, the current design file, and the selected view.
- **P13.3 Design loading.** Load a design JSON with hot reload. Show metrics, validation errors and per-clause constraint results (pass or fail, actual versus target). Evaluate on a worker thread so the UI never freezes.
- **P13.4 Parameter sliders.** Sliders for the sweepable parameters, debounced, re-evaluating on change and redrawing the plan view.

Gate: `gate_p13` covers the non-GUI parts (image packing, constraint-result formatting, debounce logic). Manually, a golden design opens and moving a slider updates the plan and the metrics.
If it fails: a blank quad is usually the texture format or row alignment. An upside-down plan is the y-flip from Phase 1 applied twice.

#### Phase 14: Shaded render on the CPU (M)

Trusted base: the tracer, sun model and scene.
New risk: camera, shading and lighting, in one place, on the CPU, where it is easy to debug.

- **P14.1 Camera.** Perspective and orthographic cameras, an isometric preset, and a plan preset. Pixel to ray generation.
- **P14.2 Shading.** Normals from SDF central differences, Lambert from the sun direction, ambient term, per-material albedo, background color.
- **P14.3 Shadows.** One shadow ray per hit toward the sun using `occluded`. Sun direction from date, time of day, latitude and `north_deg`.
- **P14.4 Consistency test.** For random floor points, the shadow ray result in the renderer matches the lit or unlit decision used by the daylight metric. Same tracer, same epsilon, same answer.
- **P14.5 CLI.** `render --view iso|persp|plan --date D --time T --out file.png`.
- **P14.6 Image tests.** Compare against golden images with a mean absolute error tolerance (float differences across machines make byte hashes fragile). An open-air test scene where a box casts a shadow of known length.
- **P14.7 Optional.** Soft ambient occlusion from a few SDF samples along the normal.

Gate: `gate_p14` passes and the renders look right, including a sun patch on the floor that moves when the time changes.
If it fails: shadows that are detached from their casters point to the shadow ray starting inside the surface. Banding on flat walls points to normals taken with too large a finite-difference step.

#### Phase 15: CUDA ray marching and the live 3D view (L)

Trusted base: the CPU renderer and the shared host/device tracer.
New risk: the GPU render path and OpenGL interop.

- **P15.1 Render kernel.** One thread per pixel using the same trace, shade and shadow code as the CPU.
- **P15.2 Image parity.** GPU image versus CPU image: mean absolute error under a stated threshold on the golden scenes. Differences should be confined to edges.
- **P15.3 Interop.** Write directly into a GL texture through CUDA/OpenGL interop, with a host-copy fallback that is also used when no device exists (the CPU renderer then feeds the same texture).
- **P15.4 Orbit camera and sun sliders.** Orbit and zoom, date and time-of-day sliders that move the sun, and the parameter sliders from Phase 13 now reshaping the 3D model live.
- **P15.5 Frame budget.** Measure frame time at 720p and 1080p, and record it in `docs/benchmarks.md`. A target of an interactive frame rate is an aim to measure, not a promise.

Gate: `gate_p15` covers the image parity and the host-copy path. Manually, the orbit view runs with live sun and sliders.
If it fails: image differences everywhere point to a different camera convention or shading constant between the CPU and GPU versions. Differences only at edges are float behavior and are acceptable within the threshold.

#### Phase 16: Analysis overlays and export (M)

Trusted base: complete evaluators and renderers. This phase only displays and exports.
New risk: overlay correctness, file formats.

- **P16.1 Daylight overlay.** Per-sample lit hours drawn as a heatmap on the floor plan, selectable by reference day.
- **P16.2 Circulation overlay.** The shortest path from the entry to a selected room drawn on the plan, with its length.
- **P16.3 Labels and status.** Room labels and constraint pass or fail badges.
- **P16.4 Exports.** PNG screenshot, design presets (save and load JSON), metrics as CSV and JSON, an OBJ mesh of walls and slabs built from the box list, and the sun sample grid as CSV.
- **P16.5 Tests.** The mean of the overlay values in a room equals the reported room hours, the drawn path length equals the circulation metric, OBJ vertex and face counts match the box list, and presets round trip.

Gate: `gate_p16` passes. M3 is reached.
If it fails: an overlay whose average differs from the metric means the overlay and the metric are sampling different grids. Use one sampler for both.

---

### Part D: The agent on the architecture domain

#### Phase 17: Serve mode and API freeze (M)

Trusted base: one domain working through the interface, with CPU and GPU backends.
New risk: the process protocol only.

- **P17.1 `serve`.** Persistent process, JSON lines on stdin and stdout, request ids, handling of malformed lines, per-request timeouts, clean shutdown. Keeps the CUDA context and the domain registry warm. Requests name the `domain`.
- **P17.2 Commands.** `describe`, `validate`, `realize`, `evaluate`, `sweep` and `render`. `render` writes a PNG into a run directory and returns its path.
- **P17.3 `describe`.** Lists domains, the design JSON Schema per domain, the metric catalog with units, sweepable parameters, and error codes. This is what the agent generates its tool definitions from.
- **P17.4 Docs and golden tests.** `docs/engine-api.md` documents every command with example requests and responses. Golden-file tests check the envelope.
- **P17.5 Error catalog.** One consolidated list of codes with hints written so a model can act on them.
- **P17.6 Freeze v1.** Version number, the `schema_version` policy, and a statement of what counts as breaking. Adding a domain, a metric or a command is non-breaking. Renaming or removing one is breaking.

Gate: `gate_p17` passes: `serve` survives a malformed request, and the API doc matches the golden tests.
If it fails: a hang on shutdown is almost always a worker thread or CUDA stream still running. Join or synchronize before exit.

#### Phase 18: Agent I, engine client, fake engine, tools and run state (M)

Trusted base: the frozen v1 API.
New risk: the Python side, with no model involved. Nothing here calls the Anthropic API.

- **P18.1 Package.** `agent/` with `pyproject.toml`, `pytest`, and a CI job that runs the Python tests without an API key.
- **P18.2 Engine client.** A subprocess wrapper around `serve` mode with timeouts, restart on crash, and structured errors. A fake engine returning canned and scriptable responses for tests.
- **P18.3 Tool definitions.** `set_constraints`, `propose_design`, `evaluate_design`, `sweep_design`, `render_design`, `finalize`. Each tool's description is written for the model. Input schemas are generated from `describe`, so a new domain needs no new tool code.
- **P18.4 Run state.** The harness stores every design under an id (`d1`, `d2`, ...) with a parent link and cached metrics, and the model refers to ids. A `modify_design` tool taking a JSON Patch against a parent id is a stretch goal that cuts token use.
- **P18.5 Tests.** Tool schemas validate, run state tracks lineage, the client restarts a crashed fake engine, and timeouts surface as structured errors.

Gate: `gate_p18` passes (pytest, no key, no GPU).
If it fails: schema mismatches mean `describe` and the tool generator disagree. Fix the generator and not the individual tools.

#### Phase 19: Agent II, the loop, prompts, stop check and tracing (L)

Trusted base: tools, client and run state, tested against the fake engine.
New risk: the model loop. The first real API calls happen here.

Use the official `anthropic` Python package. Tool-use message formats change, so follow the current tool use documentation at docs.claude.com while building this phase and do not rely on this plan for field names.

- **P19.1 Manual tool-use loop.** Send messages and tools, execute each requested tool, return results, stop on a final answer, an iteration cap or a token budget. Model name from an environment variable (default to a Sonnet-class model, compare an Opus-class model later). Tool errors go back to the model as readable results, never as crashes.
- **P19.2 System prompt.** Coordinate conventions, units, a schema summary, and the workflow: set constraints first, validate, evaluate, use sweep for continuous tuning, change topology only when a sweep cannot satisfy the constraints. State explicitly that success may only be claimed after a passing `evaluate`. Prompts live in `agent/morphogen_agent/prompts/architecture/` under version control and the prompt version is logged in every run.
- **P19.3 Code-side stop check.** The harness evaluates the hard constraints itself and builds the final report from engine output. A model claim of success that the engine does not confirm is overridden and reported as such.
- **P19.4 Tracing.** `runs/<id>/trace.jsonl` with every request, response, token count and latency, plus `summary.json`, the final design and its render.
- **P19.5 Scripted-model tests.** A fake model that replays scripted turns drives the loop through its terminations: final answer, iteration cap, budget exhaustion, tool error recovery and a false success claim.
- **P19.6 First live run.** One run on the example prompt ("2-bedroom house on a 30 by 60 ft lot, south-facing, max 1,200 sq ft, good winter sun in the living room"). Read the trace by hand.

Gate: `gate_p19` passes the scripted-model tests, and the live run leaves a complete trace and a design whose pass or fail status comes from the engine.
If it fails: a loop that never terminates means the stop condition depends on model output instead of harness state. A model that keeps proposing invalid designs means the validator hints are not actionable enough, so improve the hints before the prompt.

#### Phase 20: Agent III, render feedback, entry point and varied prompts (M)

Trusted base: a working loop.
New risk: image feedback and prompt robustness.

- **P20.1 Render feedback.** Return the plan or iso render to the model as an image in the tool result if the current docs confirm that is supported, otherwise as a follow-up user message.
- **P20.2 Entry point.** `python -m morphogen_agent.run --prompt "..." [--domain architecture] [--open-viewer]`, where the option opens the final design in the viewer.
- **P20.3 Varied prompts.** Three prompts that differ in lot size, program and orientation. Each must end with a design that passes its hard constraints in the engine, or with an honest failure report.
- **P20.4 Cost report.** Tokens, cost and wall time per run in `summary.json`, and a prompt iteration log (what changed in the prompt and why).

Gate: `gate_p20` passes (the offline parts), and the three live runs are traced and verified by the engine.
If it fails: a model that ignores the render usually needs the render described in the prompt, with an explicit instruction to compare the picture with the metrics.

#### Phase 21: Evaluation I, benchmark set, conditions and harness (M)

Trusted base: a working agent on three prompts.
New risk: experimental design. Mistakes here invalidate everything after.

- **P21.1 Benchmark set.** About 24 prompts varying lot size, room program and orientation. Split 16 dev and 8 held out, and fix the split before running anything. Each prompt has ground-truth constraints written by hand, independent of the agent's own `set_constraints` output, so a parsing mistake cannot grade itself.
- **P21.2 Conditions.** B0 single shot with no tools (the engine scores the result afterward), B1 the loop with validator only, B2 full tools without sweep, B3 full tools with sweep. Same model, same prompts, same budget cap.
- **P21.3 Runner.** A script that runs (prompt, condition, repeat) triples, writes traces, resumes after interruption and never overwrites a finished run.
- **P21.4 Dry run.** The whole harness on the fake model and fake engine, and then three real runs to estimate cost. Decide the repeat count from that estimate before spending more.

Gate: `gate_p21` passes (dry run produces the expected table skeleton), and a written cost estimate exists.
If it fails: if conditions differ in anything but their tools (model, budget, prompt wording), the comparison is not fair. Diff the configs.

#### Phase 22: Evaluation II, runs, analysis and write-up (M)

Trusted base: a fixed benchmark and a tested harness.
New risk: statistical honesty.

- **P22.1 Runs.** Each (prompt, condition) several times, since outputs are stochastic (five if the cost estimate allows). Record pass rate, iterations, tokens and cost, wall time and final soft score.
- **P22.2 Analysis.** Pass rates with Wilson 95 percent intervals, paired comparisons on the same prompts, plots, and `docs/results.md`. One command regenerates every table from the traces.
- **P22.3 Harder prompts.** Easy prompts may be solved by B0, and B2 and B3 may look alike. Report that as found, then add harder prompts (tight area, awkward orientation, conflicting goals) where tools should matter, and say that they were added after seeing results.
- **P22.4 Demo.** A short recording of prompt to iterations to final plan in the viewer.

Gate: `gate_p22` covers the analysis script on stored traces. One command reproduces the tables. M4 is reached.
If it fails: intervals that overlap completely are a finding and not a bug. State it plainly.

---

### Part E: PC airflow as the second domain

Nothing in Parts B to D depends on this part. Airflow is built the same way as everything else: a validated CPU reference first, a GPU twin second, and the domain plugged in through the existing interface. The viewer, sweeps, constraints, serve API and agent should need little or no change, and every place they do is logged.

#### Phase 23: Units and the 2D LBM core, periodic (M)

Trusted base: grids, PNG output, SDF and voxelization (Phases 0 to 2). Nothing in Parts B to D depends on this part, so a problem here cannot break the architecture domain or the agent.
New risk: unit conversion first, then the collision and streaming kernels themselves, with no boundaries to blame.

- **P23.1 `LatticeUnits`.** Inputs: `dx`, physical peak velocity `U`, kinematic viscosity, `u_lat`. Outputs: `dt`, `nu_lat`, `tau`, and conversions for length, velocity, time, pressure, body force and thermal diffusivity, in both directions.
- **P23.2 Stability checks.** Structured warnings and errors: `tau` below the floor (`TAU_UNSTABLE`), `u_lat` above 0.1, thermal diffusion number above the explicit limit (the trigger to subcycle the thermal update later).
- **P23.3 `docs/units.md`.** The derivation from D10, the pressure conversion (lattice pressure is density times 1/3), the pseudo heat capacity note from D9, and a worked example.
- **P23.4 Unit tests.** Round-trip conversions, the worked example computed by hand, and the D10 `U * dx` bounds reproduced numerically.
- **P23.5 Lattice constants.** D2Q9 velocities, weights, opposite-direction table and the equilibrium function. Test that weights sum to 1 and that the lattice moments are right.
- **P23.6 `LbmSolver2D` (CPU).** Structure-of-arrays storage, two buffers, pull-style streaming with periodic wrap, BGK collision, macroscopic density and velocity. Templated on `Real`.
- **P23.7 `parallel_for`.** A small utility on `std::thread` in core. The update must give identical results regardless of thread count.
- **P23.8 Solver tests.** Mass conservation and momentum conservation in a periodic box. Taylor-Green vortex decay compared with the analytic decay rate (with kx = ky = k, velocity decays as exp(-2 nu k^2 t) and kinetic energy as exp(-4 nu k^2 t), which tests the `nu` to `tau` relation). Result independent of thread count.

Gate: `gate_p23` passes, with the measured Taylor-Green decay rate within 2 percent of analytic at 64 by 64 (record the actual error in `docs/validation.md`).
If it fails: unit tests failing point to the conversion formulas, so compare against the hand calculation in `docs/units.md` line by line. A wrong decay rate points to the `tau` to `nu` relation or the equilibrium. Drift in total mass or momentum points to streaming direction signs or the opposite-direction table. Compare one thread against many to rule out a race.

#### Phase 24: Walls, TRT collision and closed-domain benchmarks (M)

Trusted base: periodic LBM.
New risk: wall boundaries and the collision operator. Inlets and outlets come later.

- **P24.1 Bounce-back walls.** Half-way bounce-back for solid cells from the voxel mask.
- **P24.2 Body force.** Guo forcing for periodic channels.
- **P24.3 TRT collision.** Two relaxation rates with magic parameter 3/16. Becomes the default. BGK stays selectable.
- **P24.4 Moving lid.** A wall with a prescribed velocity for the cavity.
- **P24.5 Benchmarks as tests.** (a) Plane Poiseuille: periodic channel with body force, profile compared with the parabola, with the wall placed at the face halfway between the last fluid node and the first solid node. Check that the TRT result is nearly independent of viscosity. (b) Lid-driven cavity at Re 100: centerline velocity profiles compared with the tabulated values from Ghia, Ghia and Shin (1982), verified at the source.
- **P24.6 Record errors.** Achieved errors go into `docs/validation.md`. Test thresholds equal the achieved error plus a stated margin.

Gate: `gate_p24` passes.
If it fails: a parabola of the right shape but the wrong magnitude means the wall position is wrong by half a cell. Leaking walls show up as mass drifting through the solid in the PNG. Compare BGK and TRT on the same case to see whether the collision operator is at fault.


#### Phase 25: Open boundaries, forces and the cylinder benchmark (M)

Trusted base: walls and collision.
New risk: inlet and outlet boundary conditions, and force evaluation.

- **P25.1 Velocity inlet and pressure outlet.** Zou-He or a regularized scheme at the domain's low-x and high-x faces. Verify the choice against Kruger et al. (2017) and unit-test each boundary.
- **P25.2 Momentum-exchange force.** Drag and lift on a tagged set of solid cells.
- **P25.3 Steady-state detector.** Windowed relative change of kinetic energy and outlet mass flow, with a step cap. Reports `converged`, steps and residual.
- **P25.4 Mass-flow and pressure probes.** Mass flow through a plane, area-averaged pressure on a plane.
- **P25.5 Benchmarks.** Channel with a cylinder (built with the SDF scene) against the Schafer and Turek (1996) DFG 2D steady case at Re 20: drag and lift coefficients compared with the published reference range, verified at the source. Also a Re 100 run that must shed vortices with a Strouhal number in the published range (a range check, since it is time dependent).

Gate: `gate_p25` passes, and a velocity PNG of the cylinder wake looks right.
If it fails: a drag coefficient off by tens of percent usually means the outlet reflects or the blockage geometry differs from the benchmark. Check mass flow in versus out first.


#### Phase 26: Heat transport in 2D (M)

Trusted base: the flow solver, validated to Phase 25.
New risk: the thermal solver, tested against hand-checkable physics.

- **P26.1 Materials.** Table of conductivity, volumetric heat capacity and volumetric source per material, with air properties for fluid.
- **P26.2 `ScalarTransport` (CPU).** Per D9: upwind advection, harmonic-mean face conductivity, per-cell heat capacity, volumetric sources. Boundaries: fixed inlet temperature, zero-gradient outlet, adiabatic walls. Pseudo heat capacity for solids. Thermal substeps when the explicit limit is exceeded.
- **P26.3 Tests.** (a) 1D steady conduction through a slab, and through two materials in series, compared with the analytic flux. (b) Energy balance on a heated block in a channel: heat generated equals mass flow times heat capacity times bulk temperature rise, within a recorded tolerance. (c) A Gaussian blob advected at constant velocity, which measures numerical diffusion. Report it, and assert only a loose bound.

Gate: `gate_p26` passes. The energy balance closes within the recorded tolerance, and temperature PNGs look physical (hot wake behind the block, nothing leaking through adiabatic walls).
If it fails: an energy imbalance that grows with resolution points to the interface conductivity or the outlet treatment. Excess smearing in the blob test is the known cost of first-order upwind. A higher-order scheme is the fix, and it needs its own phase if the metrics prove too diffuse.


#### Phase 27: pc_airflow scenario S1, `channel_heatsink_2d`, end to end (L)

Trusted base: flow and heat solvers (validated through Phase 26), constraints (Phase 3), the domain interface (Phase 6) and the sweep (Phase 7).
New risk: assembling a second domain. This is the real test of the domain interface from D4, so every place the engine needs a change goes into the friction log.

- **P27.1 Schema and IO.** The S1 schema from Appendix C with unknown fields rejected and `schema_version` checked.
- **P27.2 Validator.** Error codes with JSON Pointer paths and hints a model can act on: `BAD_JSON`, `UNKNOWN_FIELD`, `OUT_OF_RANGE`, `FIN_OVERLAP`, `FEATURE_TOO_THIN`, `TAU_UNSTABLE`, `GRID_TOO_LARGE`.
- **P27.3 Builder.** Parameters to SDF scene to voxel grid to solver setup.
- **P27.4 Evaluator.** Flow to steady state, then heat to steady state. Compute the S1 metrics from Appendix C. Report `converged` for each stage.
- **P27.5 CLI.** `validate`, `evaluate [--constraints file] [--dx value] [--dump-fields dir]`, using the envelope from Appendix B. Exit code 0 whenever the command ran, even if the design is invalid. Nonzero only for engine failures.
- **P27.6 Register as a domain.** Implement the `Domain` interface and register it. The existing `describe`, `sweep` and constraint code must work on it unchanged.
- **P27.7 Convergence study.** Evaluate a golden design at dx, dx/2 and dx/4. Record how the metrics move in `docs/validation.md`, and choose the default `dx` so key metrics are within about 5 percent of the finest result. Also record two sanity trends: pressure drop rises with fin count, and thermal resistance behaves sensibly with fin spacing (a minimum may or may not appear in the range tested; report what is found).
- **P27.8 Friction log.** Record in `docs/architecture.md` every place the interface, the sweep, the constraint engine or the CLI needed a change for this domain, and whether the fix belongs in the interface or in the domain.

Gate: `gate_p27` passes. A golden design JSON gives metrics within the recorded tolerance, and the velocity and temperature PNGs look physically sensible.
If it fails: first confirm the design built what you think it built (dump the material mask PNG), then check `converged`, then check energy balance on the full assembly.


#### Phase 28: 2D flow and heat on CUDA (L)

Trusted base: CPU solvers validated through Phase 27, the CUDA toolchain and `ComputeContext` from Phase 10, and the parity method already used for the daylight kernel in Phase 11.
New risk: the GPU flow and thermal kernels. Everything else is known good, so any disagreement is a GPU bug.

- **P28.1 Solver interface.** `ILbmSolver` with `init(setup)`, `run(steps)` and `fetch(fields)`, a CPU implementation wrapping the existing solver, and the same for `ScalarTransport`. The S1 domain evaluates through the interface. Every earlier gate stays green.
- **P28.2 Flow kernel, simple first.** Device buffers (structure of arrays, two distribution buffers, mask). A straightforward stream-and-collide kernel with one thread per cell. Boundaries in a separate kernel. Get correctness before speed.
- **P28.3 Flow parity.** GPU against CPU on Taylor-Green, cavity and cylinder: compare fields and derived quantities after N steps. Tolerance comes from the observed CPU float versus CPU double difference. Record the numbers in `docs/validation.md`.
- **P28.4 Thermal kernel and parity.** Same approach for `ScalarTransport`, plus the energy-balance test on the GPU.
- **P28.5 S1 end to end.** `evaluate --backend cuda` on the golden S1 design matches the CPU metrics within the recorded tolerance.
- **P28.6 Optimize.** Only after parity: fuse streaming and collision, check memory coalescing, measure again. Each optimization is staged as its own change (with its own suggested commit message) and a before-and-after number.
- **P28.7 Benchmark harness.** `morphogen-bench` reports MLUPS (million lattice updates per second) for CPU one thread, CPU all threads and GPU across grid sizes. Time the GPU with CUDA events and report kernel-only and end-to-end including transfers. Write CSV and `docs/benchmarks.md` including machine specs. Compare against the fastest CPU implementation, otherwise the speedup is inflated.

Gate: `gate_p28` passes and `docs/benchmarks.md` has real numbers, including any grid size where the GPU does not win.
If it fails: if parity fails on step 1, the bug is in indexing or streaming direction. If it fails only after many steps, suspect a race between the stream and boundary kernels or a missing buffer swap. If only boundaries differ, check kernel launch ordering.

#### Phase 29: GPU sweeps and field views for S1 (M)

Trusted base: a GPU S1 evaluator that matches the CPU, the sweep (Phase 7), the viewer (Phase 13) and the packed-batch lessons from Phase 12.
New risk: running many heavier simulations concurrently, and showing solver fields through the domain's views.

- **P29.1 Concurrent solvers.** Unlike the tiny daylight jobs in Phase 12, a simulation is heavy enough to fill the GPU on its own, so use one solver instance per CUDA stream, each with its own buffers, limited by a memory budget (`GRID_TOO_LARGE` when a single design cannot fit, a queue otherwise).
- **P29.2 `sweep --backend cuda` on S1.** Early validation and voxelization stay on the CPU. Measure that they do not become the bottleneck.
- **P29.3 Correctness.** The same seed gives the same designs, so compare GPU and CPU sweep results: metrics within tolerance and top-k overlap reported.
- **P29.4 Throughput.** Designs per second versus variant count and grid size, CPU all threads against GPU, with the crossover point. Add it to `docs/benchmarks.md`.
- **P29.5 Field views.** Expose speed, temperature and the material mask as the domain's `views`, drawn through the same image path as the architecture plan view. The viewer should need no airflow-specific code beyond the view list. Log any friction.
- **P29.6 Trade-off plot.** Extend `tools/plot_sweep.py` to plot thermal resistance against pressure drop and mark the Pareto front.

Gate: `gate_p29` passes. M5 is reached.
If it fails: results that differ only when several streams run at once point to shared state between solver instances. Check static buffers and the default stream.

#### Phase 30: 3D flow on the CPU (M)

Trusted base: the 2D solver and its benchmarks.
New risk: the third dimension and D3Q19.

- **P30.1 D3Q19.** Constants and weights, with the same moment tests as D2Q9. Prefer a lattice-traits template shared with the 2D code, provided every 2D gate stays green.
- **P30.2 Walls, body force, TRT, inlet and outlet in 3D.**
- **P30.3 Tests.** (a) Extruded 2D consistency: a 3D domain with one periodic cell in z reproduces the 2D Poiseuille and Taylor-Green results. (b) Hagen-Poiseuille flow in a pipe built from an SDF cylinder, with flow rate compared with the analytic `pi R^4 dp / (8 mu L)`, and the staircase error recorded.
- **P30.4 Slices to PNG.** `--slice axis index` for any 3D field.
- **P30.5 Memory estimate.** A function that predicts device and host memory per design (about 150 bytes per cell for double-buffered D3Q19 floats, plus fields), used by the validator later.

Gate: `gate_p30` passes.
If it fails: if the extruded test disagrees with 2D, one of the 19 direction tables or weights is wrong. Compare the direction list to the 2D case. If the pipe flow rate is off by a constant factor, check the effective radius from the voxel count.


#### Phase 31: 3D heat transport and vents (M)

Trusted base: the 3D flow solver, and the 2D thermal solver and its tests.
New risk: thermal in 3D, and open boundaries away from the domain faces.

- **P31.1 3D `ScalarTransport`.** Port from 2D. Reuse the 2D tests extended to 3D (slab conduction, two-material interface, energy balance with a heated block in a duct).
- **P31.2 Vents.** Open-boundary (ambient pressure) cells on tagged wall locations with axis-aligned normals, usable for inflow and outflow. This generalizes the face-only boundaries from Phase 25.
- **P31.3 Tests.** A box with one open vent and a pressure difference imposed across two vents gives flow in the expected direction and conserves mass. Flux-weighted exhaust temperature closes the energy balance.

Gate: `gate_p31` passes.
If it fails: flow leaving through a vent that should be a wall means the normal direction was misassigned. Temperature rising without bound near a vent means the outflow treatment is trapping heat.


#### Phase 32: Fan model (S)

Trusted base: 3D flow with vents, thermal.
New risk: the fan source term.

- **P32.1 Fan region.** A tagged disc or box applying a body force along an axis. Mode 1: fixed force density.
- **P32.2 Fan curve.** Mode 2: a linear curve (`dp_max` at zero flow, `q_max` at zero pressure). Measure the flow through the region cross-section, set the pressure jump from the curve, and relax the force toward it every N steps.
- **P32.3 Test.** Operating point: a fan region in a duct with both ends at ambient pressure, where the duct's laminar resistance is known (Hagen-Poiseuille or plane channel). The simulated flow should match the analytic intersection of the fan curve and the duct resistance.
- **P32.4 Document the model.** Swirl, blade effects and fan-to-fan interaction are not modeled. Default curves come from a real fan datasheet, cited in the docs.

Gate: `gate_p32` passes with the operating-point error recorded.
If it fails: flow that overshoots and oscillates means the relaxation is too aggressive. A steady but wrong flow means the flow measurement plane includes solid cells.


#### Phase 33: Turbulence model for 3D (M)

Trusted base: 3D flow, fan, vents.
New risk: the LES closure and its interaction with stability.

- **P33.1 Smagorinsky LES.** Local effective relaxation time from the strain rate (computed from the non-equilibrium stress, as in the standard LBM formulation), with the Smagorinsky constant configurable. Turbulent thermal diffusivity from a turbulent Prandtl number.
- **P33.2 Laminar no-regression.** Hagen-Poiseuille and the extruded-2D tests must still pass within their recorded tolerances with LES on. Smagorinsky is known to over-dissipate in laminar shear. If those tests degrade, switch to a model that vanishes in pure shear (WALE or Vreman) and record why.
- **P33.3 Stability test.** A 3D case-scale setup (coarse `dx`, several m/s through a fan region) runs 10,000 steps without NaN, with mass conserved and the steady-state detector eventually reporting convergence.
- **P33.4 Document fidelity.** State in `docs/validation.md` that case-scale results are coarse-grained and suited to comparing designs, not to predicting absolute temperatures.

Gate: `gate_p33` passes.
If it fails: NaNs at startup point to the initial condition with a fan force switched on instantly (ramp it). NaNs after thousands of steps point to a local `tau` that has approached 0.5 (clamp the effective viscosity and log how often).


#### Phase 34: pc_airflow scenario S2, `cooler_3d`, on the CPU (L)

Trusted base: 3D flow, thermal, vents, fan, LES, and the domain pattern from Phase 27.
New risk: assembling a 3D scenario.

- **P34.1 Schema and validator.** Appendix C. New codes: `COMPONENT_OVERLAP`, `FAN_BLOCKED`, `VENT_OUT_OF_RANGE`, `MEMORY_BUDGET` (from the P30.5 estimate), alongside the existing ones.
- **P34.2 Builder and evaluator.** A heatsink (base plus fins) on a heat source inside a duct, with a fan region. Metrics from Appendix C.
- **P34.3 CLI.** `evaluate`, `--slice` PNGs of speed and temperature through the fin stack.
- **P34.4 Sanity tests (relative claims only).** Increasing fan strength lowers source temperature. Blocking the outlet raises it. Removing every fin raises it.
- **P34.5 Convergence study.** At least two resolutions on a golden design, recorded in `docs/validation.md`.

Gate: `gate_p34` passes on a coarse grid within a reasonable CPU time budget (record it).
If it fails: bypass flow around the fins that dominates the result usually means the tip clearance or the duct walls are not what the schema says. Dump the mask slice.


#### Phase 35: 3D on CUDA (L)

Trusted base: the 3D CPU path, validated through S2, and the 2D CUDA experience.
New risk: the 3D GPU kernels only.

- **P35.1 D3Q19 kernel.** Simple version first, with parity against the CPU on the extruded-2D test, the pipe, and the S2 design.
- **P35.2 3D thermal, fan and vents on the GPU.** Each with a parity test.
- **P35.3 LES on the GPU.** Parity on the laminar tests (LES effectively off) and a statistical comparison on the case-scale stability setup.
- **P35.4 Memory budgeting.** Use the P30.5 estimate in the validator, limit concurrency to what fits, and report `MEMORY_BUDGET` clearly.
- **P35.5 Benchmarks.** MLUPS for 3D, S2 evaluation time on CPU versus GPU, and sweep throughput. Expect tens to hundreds of evaluations per hour, not thousands. Report the real number.

Gate: `gate_p35` passes and `docs/benchmarks.md` is updated.
If it fails: parity that holds in 2D and fails in 3D usually means one direction's offset or opposite index in the D3Q19 table. Check each of the 19 directions on a tiny grid.


#### Phase 36: pc_airflow scenario S3, `case_3d` (M)

Trusted base: everything in S2, on both backends.
New risk: scale and the lowest-fidelity physics in the plan.

- **P36.1 Schema.** Appendix C: a case box, fans on walls, vents, and several heat-generating components (GPU, CPU cooler block, PSU).
- **P36.2 Builder and metrics.** Per-component mean and peak temperature, per-component local air speed, total fan flow, flux-weighted exhaust temperature, and a dead-zone fraction (the share of fluid cells below a speed threshold).
- **P36.3 Sanity tests (relative).** Adding a front intake lowers GPU temperature. Blocking the rear vent raises it. Moving the GPU next to the intake lowers it.
- **P36.4 Convergence.** Two resolutions on a golden design, recorded.
- **P36.5 Fidelity statement.** Copy the P33.4 caveat into the README so no one reads the temperatures as predictions.

Gate: `gate_p36` passes on the GPU.
If it fails: a hot component with no airflow around it in the PNG slice is a real design result, not necessarily a bug. Check the dead-zone metric before suspecting the solver.


#### Phase 37: 3D viewer and exports (M)

Trusted base: complete evaluators. This phase only displays and exports.
New risk: slicing UI, file formats.

- **P37.1 Slice viewer.** Axis and index sliders through any 3D field, colormap range controls, component outlines overlaid on the slice.
- **P37.2 Exports.** VTK legacy structured-points files for speed, temperature and material mask (opens in ParaView), metrics as CSV, design presets as JSON, and a screenshot button.
- **P37.3 Scene render.** Draw the cooler or case scene (components, fans, vents) with the shaded renderer from Phases 14 and 15, next to the field slices. No new renderer code should be needed. Any that is needed goes in the friction log.

Gate: `gate_p37` covers the file writers (header correctness, point counts, round trip). A real exported file opens in ParaView. M6 is reached.
If it fails: a VTK file that loads with the axes swapped means x, y, z ordering in the writer does not match the grid convention from Phase 1.


---

### Part F: The agent across both domains, and the final write-up

#### Phase 38: Agent II, across domains (M)

Trusted base: the agent on architecture (Phases 17 to 22) and the airflow domain behind the same API (Phases 27 to 36).
New risk: generalizing the agent, and tools that run for a long time.

- **P38.1 Airflow prompt.** `prompts/pc_airflow/`: units and coordinate conventions (flow along +x), what each metric means, the physics caveats from D10 and the fidelity statement from Phase 33, the usual trade-offs (pressure drop against thermal resistance against fin mass), and guidance to sweep freely in 2D and sparingly in 3D.
- **P38.2 Tool generation check.** Tools for `pc_airflow` come from `describe` with no new tool code. Any code change that turns out to be needed goes in the friction log in `docs/architecture.md` as a flaw in the agent's domain abstraction.
- **P38.3 Long-running evaluations.** Per-domain and per-scenario tool timeouts, progress lines from `serve` (a heartbeat with the request id), cancellation of a request, and a per-run cap on the number of 3D evaluations and sweep variants.
- **P38.4 Airflow benchmark set.** About 12 prompts over S1 and S2 (S3 optional), hand-written ground-truth constraints that are independent of the agent's own `set_constraints` output, and a dev and held-out split fixed in advance.
- **P38.5 Fake-engine tests.** Airflow tool flows against the fake engine, including a timeout and a result that did not converge.
- **P38.6 Live runs.** Three varied airflow prompts, traced and verified by the engine.

Gate: `gate_p38` passes (offline tests), and the three live runs end with engine-verified results or honest failure reports.
If it fails: if the agent keeps proposing designs the validator rejects with `TAU_UNSTABLE` or `FEATURE_TOO_THIN`, the hints are not actionable enough. Improve the hints before touching the prompt.

#### Phase 39: Cross-domain evaluation and final write-up (M)

Trusted base: the architecture evaluation (Phase 22) and the airflow benchmark (Phase 38).
New risk: statistical honesty across two domains.

- **P39.1 Airflow runs.** Conditions B0 to B3 on the airflow benchmark. 3D runs are expensive, so use fewer repeats there and say so.
- **P39.2 Combined analysis.** Pass rates by domain and condition with Wilson 95 percent intervals, paired comparisons, cost and wall time, and the negative findings, stated plainly.
- **P39.3 README.** What Morphogen is, an architecture diagram, the results tables, the demo recording, the airflow fidelity statement, and a limitations section.
- **P39.4 Reproducibility.** One command regenerates every table in `docs/results.md` from the stored traces. Tag `v1.0`.

Gate: `gate_p39` covers the analysis script on stored traces, and the README states results that match the tables. M7 is reached.
If it fails: a README number that disagrees with `docs/results.md` means the README was written by hand. Generate the tables into it instead.

---

## 6. Testing strategy

- Unit tests (doctest) for every module, grouped into `gate_pN` suites. Python tests (pytest) for the agent, with a fake engine and a scripted fake model.
- Property tests for the slicing tree (no overlap, no gaps).
- Two independent ray implementations (the SDF tracer and the analytic box oracle) cross-checked against each other.
- Consistency tests between consumers of the same code: the renderer's shadow ray against the daylight metric, overlay averages against reported metrics.
- Analytic and published benchmarks for the airflow solvers: Taylor-Green, Poiseuille, lid-driven cavity, cylinder in a channel, Hagen-Poiseuille. Achieved errors live in `docs/validation.md`.
- Conservation tests everywhere: mass, momentum in periodic boxes, energy balance in thermal cases.
- Grid-convergence studies for every airflow scenario before its metrics are trusted, and sample-spacing convergence for the daylight metric.
- CPU versus GPU parity on aggregate quantities, skipped with a logged message when no device exists.
- Golden files in `tests/data/` for designs, CLI output and API envelopes. Images are compared by mean absolute error, not by hash, except for the trivial Phase 1 pattern.
- The `toy` domain for fast, exact sweep and constraint tests.
- CI runs everything that needs no GPU, no display and no API key, at reduced resolution. Tests labelled `slow` run locally or on a schedule.

## 7. Known failure signatures

Add a row to this table whenever a bug repeats.

| Symptom | Likely cause |
|---|---|
| Plan is mirrored or rotated in the PNG | Row flip missing or applied twice, or `i` and `j` swapped (Phase 1 convention) |
| Room areas do not sum to the footprint | Split ratio applied to the wrong axis, or low and high children swapped |
| Circulation path cuts through a wall | Door graph edges built from room adjacency instead of doors |
| South-facing room gets no sun in the northern hemisphere | `north_deg` rotation applied the wrong way |
| Shadows detached from their casters | Shadow ray starts inside the surface (epsilon too small) |
| Tracer and oracle disagree broadly | Self-intersection at the start, or a gap in the box decomposition at a window edge |
| GPU differs from CPU on a tiny scene | Indexing or packing offsets |
| GPU differs only after many steps | A race between kernels, a missing buffer swap, or float accumulation (compare against CPU float) |
| Results change with thread count | A race, or unseeded randomness |
| Agent loop never terminates | The stop condition depends on model output instead of harness state |
| Agent claims success the engine does not confirm | The stop check is not wired into the final report (Phase 19) |
| Agent keeps proposing invalid designs | Validator hints are not actionable. Fix the hints before the prompt |
| NaN within a few steps (airflow) | `tau` close to 0.5, lattice velocity above 0.1, or a force or inlet switched on instantly (ramp it) |
| Checkerboard pattern in density or pressure | Collision too close to the stability limit. Use TRT, raise `tau`, or refine `dx` |
| Airflow profile has the right shape and the wrong magnitude | Wall position off by half a cell, or a unit conversion error |
| Total mass drifts (airflow) | A leaking wall, or an outlet that reflects. Compare mass flow in and out |
| Thin fins vanish | Feature thinner than two cells. Refine `dx` (the validator should have caught it) |
| Temperature rises without bound | Explicit thermal limit exceeded, a trapped outflow, or no path for heat to leave |
| Heat leaks through adiabatic walls | Boundary flux not zeroed at solid faces, or a wrong interface conductivity |
| Metrics move more than 5 percent with resolution | Not converged in space. Record it in `docs/validation.md` and raise the default resolution |

## 8. Risks

- **Scale.** Forty phases is many months of part-time work. The milestones are the real units of progress, and M4 is a complete, resume-ready project without any airflow.
- **Toolchain mismatch (D1).** The biggest early engineering risk. Resolve in Phase 0 before any CUDA.
- **GPU not faster at small sizes.** Possible, especially for a single design. The benchmarks report where it wins and where it does not, and the CPU backends stay available.
- **Agent evaluation results.** Easy prompts may be solved without tools, and the tool-using conditions may look alike. Report what is found. Do not tune the benchmark after seeing results without saying so.
- **API cost.** The benchmark multiplies prompts, conditions and repeats. Estimate from a few real runs first (Phase 21), keep iteration and token caps, and use a cheaper model while developing.
- **Model unit and coordinate mistakes.** Mitigated by the `units` field, relative wall sides, and validator hints.
- **Reynolds budget (D10).** The biggest physics risk. 2D laminar heatsinks fit. 3D at fan velocities rely on LES, and case-scale results are coarse. Every claim about absolute temperature is out of scope. Relative comparisons between designs are the use.
- **No validation against hardware.** The airflow solvers are validated against analytic and published CFD benchmarks, not against measured PC temperatures. Say so in the README.
- **3D sweep cost.** A single 3D evaluation takes seconds to minutes even on a good GPU. Plan for tens to hundreds of variants per sweep, not thousands. Architecture and 2D airflow sweeps are where large counts are realistic.
- **Staircase geometry.** First-order boundary error and no sub-cell features. Mitigated by validators and convergence studies.
- **Schema churn.** Review each schema once at the end of its domain's first phase, then treat changes as versioned events.
- **Float differences between CPU and GPU.** Compare aggregates with tolerances, never exact per-cell or per-ray equality.
- **Scope creep.** See Section 9.

## 9. Out of scope

Multiple floors and building massing with floor counts (the single-floor slicing tree is deliberately simple), non-rectangular footprints, structural analysis, building code compliance, HVAC, realistic costing, furniture, pitched roofs, sky diffuse light and global illumination, glass transmittance. For airflow: buoyancy-driven flow, radiation, transient thermal results, temperature-dependent properties, rotating-blade fan models, adaptive grids, sub-cell geometry, mesh import. Also multi-GPU, and the sneaker domain (parked until it has a concrete physical model). Reconsider after M7.

## 10. Status tracker

Phase 0: Build and test foundation
- [x] P0.1 Audit
- [x] P0.2 Toolchain decision
- [x] P0.3 Portability
- [x] P0.4 Split targets
- [x] P0.5 Include root and layout
- [x] P0.6 Vec3
- [x] P0.7 CI and style

Phase 1: Fields and PNG debug output
- [x] P1.1 Grids
- [x] P1.2 Colormaps and PNG
- [x] P1.3 Test pattern
- [x] P1.4 Tests

Phase 2: SDF scene and voxelization
- [x] P2.1 Primitives
- [x] P2.2 Scene operations
- [x] P2.3 Voxelizer
- [x] P2.4 Feature check
- [x] P2.5 Tests

Phase 3: Metrics and constraints
- [x] P3.1 `Metrics`
- [x] P3.2 Constraint file
- [x] P3.3 Evaluation
- [x] P3.4 Tests

Phase 4: Architecture I, schema, realization and validation
- [x] P4.1 Schema and IO
- [x] P4.2 Types
- [x] P4.3 Realization
- [x] P4.4 Validator
- [x] P4.5 CLI
- [x] P4.6 Tests

Phase 5: Architecture II, metrics, scene and plan view
- [x] P5.1 Geometry, program and glazing metrics
- [x] P5.2 Circulation
- [x] P5.3 Cost
- [x] P5.4 Scene
- [x] P5.5 Plan view
- [x] P5.6 CLI
- [x] P5.7 Tests
- [x] P5.8 Glazing minimums

Phase 6: Domain interface extraction
- [ ] P6.1 Interface
- [ ] P6.2 Registry
- [ ] P6.3 `toy` domain
- [ ] P6.4 Boundary check

Phase 7: Parameter sweeps on the CPU
- [ ] P7.1 Parameter addressing
- [ ] P7.2 Samplers
- [ ] P7.3 `sweep` command
- [ ] P7.4 Refinement
- [ ] P7.5 Outputs
- [ ] P7.6 Tests

Phase 8: Sun model and ray tracing on the CPU
- [ ] P8.1 Sun model
- [ ] P8.2 Tracer
- [ ] P8.3 Oracle
- [ ] P8.4 Agreement test
- [ ] P8.5 Performance baseline

Phase 9: Direct-sun metric
- [ ] P9.1 Sample grid
- [ ] P9.2 Evaluator
- [ ] P9.3 Integration
- [ ] P9.4 Tests
- [ ] P9.5 Sweeps with sun

Phase 10: CUDA smoke test and compute context
- [ ] P10.1 CUDA in CMake
- [ ] P10.2 Device query
- [ ] P10.3 `ComputeContext`
- [ ] P10.4 Smoke kernel
- [ ] P10.5 Backend flag

Phase 11: Daylight kernel on CUDA
- [ ] P11.1 Scene packing
- [ ] P11.2 Kernel, simple first
- [ ] P11.3 Parity
- [ ] P11.4 Optimize
- [ ] P11.5 Benchmarks

Phase 12: GPU-batched sweeps
- [ ] P12.1 Packed batch kernel
- [ ] P12.2 `sweep --backend cuda`
- [ ] P12.3 Correctness
- [ ] P12.4 Throughput

Phase 13: Viewer I, plan view and parameter panel
- [ ] P13.1 Loader and texture
- [ ] P13.2 ImGui
- [ ] P13.3 Design loading
- [ ] P13.4 Parameter sliders

Phase 14: Shaded render on the CPU
- [ ] P14.1 Camera
- [ ] P14.2 Shading
- [ ] P14.3 Shadows
- [ ] P14.4 Consistency test
- [ ] P14.5 CLI
- [ ] P14.6 Image tests
- [ ] P14.7 Optional

Phase 15: CUDA ray marching and the live 3D view
- [ ] P15.1 Render kernel
- [ ] P15.2 Image parity
- [ ] P15.3 Interop
- [ ] P15.4 Orbit camera and sun sliders
- [ ] P15.5 Frame budget

Phase 16: Analysis overlays and export
- [ ] P16.1 Daylight overlay
- [ ] P16.2 Circulation overlay
- [ ] P16.3 Labels and status
- [ ] P16.4 Exports
- [ ] P16.5 Tests

Phase 17: Serve mode and API freeze
- [ ] P17.1 `serve`
- [ ] P17.2 Commands
- [ ] P17.3 `describe`
- [ ] P17.4 Docs and golden tests
- [ ] P17.5 Error catalog
- [ ] P17.6 Freeze v1

Phase 18: Agent I, engine client, fake engine, tools and run state
- [ ] P18.1 Package
- [ ] P18.2 Engine client
- [ ] P18.3 Tool definitions
- [ ] P18.4 Run state
- [ ] P18.5 Tests

Phase 19: Agent II, the loop, prompts, stop check and tracing
- [ ] P19.1 Manual tool-use loop
- [ ] P19.2 System prompt
- [ ] P19.3 Code-side stop check
- [ ] P19.4 Tracing
- [ ] P19.5 Scripted-model tests
- [ ] P19.6 First live run

Phase 20: Agent III, render feedback, entry point and varied prompts
- [ ] P20.1 Render feedback
- [ ] P20.2 Entry point
- [ ] P20.3 Varied prompts
- [ ] P20.4 Cost report

Phase 21: Evaluation I, benchmark set, conditions and harness
- [ ] P21.1 Benchmark set
- [ ] P21.2 Conditions
- [ ] P21.3 Runner
- [ ] P21.4 Dry run

Phase 22: Evaluation II, runs, analysis and write-up
- [ ] P22.1 Runs
- [ ] P22.2 Analysis
- [ ] P22.3 Harder prompts
- [ ] P22.4 Demo

Phase 23: Units and the 2D LBM core, periodic
- [ ] P23.1 `LatticeUnits`
- [ ] P23.2 Stability checks
- [ ] P23.3 `docs/units.md`
- [ ] P23.4 Unit tests
- [ ] P23.5 Lattice constants
- [ ] P23.6 `LbmSolver2D` (CPU)
- [ ] P23.7 `parallel_for`
- [ ] P23.8 Solver tests

Phase 24: Walls, TRT collision and closed-domain benchmarks
- [ ] P24.1 Bounce-back walls
- [ ] P24.2 Body force
- [ ] P24.3 TRT collision
- [ ] P24.4 Moving lid
- [ ] P24.5 Benchmarks as tests
- [ ] P24.6 Record errors

Phase 25: Open boundaries, forces and the cylinder benchmark
- [ ] P25.1 Velocity inlet and pressure outlet
- [ ] P25.2 Momentum-exchange force
- [ ] P25.3 Steady-state detector
- [ ] P25.4 Mass-flow and pressure probes
- [ ] P25.5 Benchmarks

Phase 26: Heat transport in 2D
- [ ] P26.1 Materials
- [ ] P26.2 `ScalarTransport` (CPU)
- [ ] P26.3 Tests

Phase 27: pc_airflow scenario S1, `channel_heatsink_2d`, end to end
- [ ] P27.1 Schema and IO
- [ ] P27.2 Validator
- [ ] P27.3 Builder
- [ ] P27.4 Evaluator
- [ ] P27.5 CLI
- [ ] P27.6 Register as a domain
- [ ] P27.7 Convergence study
- [ ] P27.8 Friction log

Phase 28: 2D flow and heat on CUDA
- [ ] P28.1 Solver interface
- [ ] P28.2 Flow kernel, simple first
- [ ] P28.3 Flow parity
- [ ] P28.4 Thermal kernel and parity
- [ ] P28.5 S1 end to end
- [ ] P28.6 Optimize
- [ ] P28.7 Benchmark harness

Phase 29: GPU sweeps and field views for S1
- [ ] P29.1 Concurrent solvers
- [ ] P29.2 `sweep --backend cuda` on S1
- [ ] P29.3 Correctness
- [ ] P29.4 Throughput
- [ ] P29.5 Field views
- [ ] P29.6 Trade-off plot

Phase 30: 3D flow on the CPU
- [ ] P30.1 D3Q19
- [ ] P30.2 Walls, body force, TRT, inlet and outlet in 3D
- [ ] P30.3 Tests
- [ ] P30.4 Slices to PNG
- [ ] P30.5 Memory estimate

Phase 31: 3D heat transport and vents
- [ ] P31.1 3D `ScalarTransport`
- [ ] P31.2 Vents
- [ ] P31.3 Tests

Phase 32: Fan model
- [ ] P32.1 Fan region
- [ ] P32.2 Fan curve
- [ ] P32.3 Test
- [ ] P32.4 Document the model

Phase 33: Turbulence model for 3D
- [ ] P33.1 Smagorinsky LES
- [ ] P33.2 Laminar no-regression
- [ ] P33.3 Stability test
- [ ] P33.4 Document fidelity

Phase 34: pc_airflow scenario S2, `cooler_3d`, on the CPU
- [ ] P34.1 Schema and validator
- [ ] P34.2 Builder and evaluator
- [ ] P34.3 CLI
- [ ] P34.4 Sanity tests (relative claims only)
- [ ] P34.5 Convergence study

Phase 35: 3D on CUDA
- [ ] P35.1 D3Q19 kernel
- [ ] P35.2 3D thermal, fan and vents on the GPU
- [ ] P35.3 LES on the GPU
- [ ] P35.4 Memory budgeting
- [ ] P35.5 Benchmarks

Phase 36: pc_airflow scenario S3, `case_3d`
- [ ] P36.1 Schema
- [ ] P36.2 Builder and metrics
- [ ] P36.3 Sanity tests (relative)
- [ ] P36.4 Convergence
- [ ] P36.5 Fidelity statement

Phase 37: 3D viewer and exports
- [ ] P37.1 Slice viewer
- [ ] P37.2 Exports
- [ ] P37.3 Scene render

Phase 38: Agent II, across domains
- [ ] P38.1 Airflow prompt
- [ ] P38.2 Tool generation check
- [ ] P38.3 Long-running evaluations
- [ ] P38.4 Airflow benchmark set
- [ ] P38.5 Fake-engine tests
- [ ] P38.6 Live runs

Phase 39: Cross-domain evaluation and final write-up
- [ ] P39.1 Airflow runs
- [ ] P39.2 Combined analysis
- [ ] P39.3 README
- [ ] P39.4 Reproducibility

---

## Appendix A: architecture domain

Coordinates: lot space, origin at the front-left corner of the lot, x to the right, y away from the street. `site.north_deg` is the compass bearing of +y. Wall sides are relative (`front` is low y, `rear` high y, `left` low x, `right` high x), and the engine reports compass exposure separately. All schemas are sketches and expect one revision at the end of Phase 5.

```json
{
  "schema_version": 1,
  "domain": "architecture",
  "units": "ft",
  "site": { "lot": { "w": 30, "d": 60 }, "setbacks": { "front": 15, "rear": 10, "left": 3, "right": 3 }, "north_deg": 0, "latitude_deg": 43.7 },
  "footprint": { "x": 3, "y": 15, "w": 24, "d": 32 },
  "ceiling_height": 9,
  "layout": {
    "split": "x", "ratio": 0.45,
    "a": { "id": "living", "type": "living" },
    "b": { "split": "y", "ratio": 0.4, "a": { "id": "entry", "type": "entry" }, "b": { "id": "bed1", "type": "bedroom" } }
  },
  "openings": [
    { "id": "w1", "kind": "window", "room": "living", "side": "front", "pos": 0.5, "width": 6, "sill": 2.5, "head": 7 },
    { "id": "d1", "kind": "door", "between": ["entry", "living"], "pos": 0.5, "width": 3 },
    { "id": "d0", "kind": "door", "room": "entry", "side": "front", "pos": 0.5, "width": 3, "to": "exterior" }
  ],
  "entry": "d0"
}
```

Why a slicing tree: each internal node splits its parent rectangle by a ratio along x or y, and leaves are rooms, so rooms always tile the footprint with no overlap and no gaps. A sweep over split ratios never produces overlapping rooms, which is what makes sweeps useful. The split of labor follows: the model chooses topology (which rooms exist, grouping, split directions, openings), and sweeps tune the continuous values (ratios, footprint size, window widths and positions). The trade-off is that L-shapes and courtyards cannot be expressed in v1.

Semantics:

- `split: "x"` divides the parent's width and `a` gets the low-x part. `split: "y"` divides depth and `a` gets the low-y part. `ratio` is the fraction given to `a`.
- `pos` is a fraction (0 to 1) along a wall segment, or along the shared edge for a door between two rooms.
- Unknown fields are errors, not ignored.
- Room areas are gross (from the tree rectangles). Wall thickness in the scene is a config value (placeholder 0.15 m) and does not change reported areas.

Error codes: `BAD_JSON`, `UNKNOWN_FIELD`, `DUPLICATE_ID`, `BAD_RATIO`, `FOOTPRINT_OUTSIDE_SETBACKS`, `ROOM_TOO_SMALL`, `OPENING_NOT_ON_EXTERIOR`, `OPENING_OUT_OF_RANGE`, `DOOR_NO_SHARED_WALL`, `NO_ENTRY`, `UNREACHABLE_ROOM`. Paths are JSON Pointers. Hints are written so a model can act on them directly (for example "minimum bedroom side is 8 ft").

Metrics:

| Name | Meaning |
|---|---|
| `total_area` | Sum of room areas |
| `lot_coverage` | Footprint area divided by lot area |
| `geometry.min_room_dim` | Smallest room side |
| `rooms.<id>.area`, `rooms.<id>.aspect` | Per-room area and aspect ratio |
| `count.<type>` | Room counts by type (`count.bedroom`) |
| `rooms.<id>.glazing_ratio` | Window area divided by floor area |
| `reachable_from_entry` | 1 when every room is reachable through doors, else 0 |
| `circulation.entry_to.<id>` | Shortest door-graph distance from the entry |
| `circulation.kitchen_to_dining`, `circulation.bed_to_bath.<id>` | Specific path lengths |
| `rooms.<id>.sun_hours.mar21`, `.jun21`, `.dec21` | Mean direct-sun hours per room |
| `cost.estimate` | Placeholder cost model, coefficients in a config file |

Sun model: declination = 23.44 degrees times sin(360 degrees times (284 + n) / 365) for day of year n, with reference days Mar 21 (n = 80), Jun 21 (n = 172) and Dec 21 (n = 355). Hour angle H = 15 degrees times (solar time in hours minus 12). Altitude from sin(alt) = sin(lat) sin(dec) + cos(lat) cos(dec) cos(H), and azimuth from the standard formulas, then rotated by `north_deg`. Equation of time and daylight saving are ignored. Sample points are 0.5 m apart and 0.75 m above the floor, at half-hour steps while the sun is above the horizon.

---

## Appendix B: command envelope and constraints

Every CLI and serve response uses one shape:

```json
{
  "ok": true,
  "schema_version": 1,
  "data": {},
  "warnings": [],
  "errors": [
    { "code": "ROOM_TOO_SMALL", "path": "/layout/b/a", "message": "bed1 is 6.2 x 9.0 ft", "hint": "minimum bedroom side is 8 ft" }
  ],
  "timing_ms": { "total": 12.4 }
}
```

Constraint file, architecture example:

```json
{
  "hard": [
    { "metric": "total_area", "op": "le", "value": 1200 },
    { "metric": "count.bedroom", "op": "eq", "value": 2 },
    { "metric": "reachable_from_entry", "op": "eq", "value": 1 }
  ],
  "soft": [
    { "metric": "rooms.living.sun_hours.dec21", "goal": "maximize", "weight": 2.0, "scale": 1.0 },
    { "metric": "cost.estimate", "goal": "minimize", "weight": 1.0, "scale": 10000 }
  ]
}
```

Airflow example:

```json
{
  "hard": [
    { "metric": "flow.dp_pa", "op": "le", "value": 15 },
    { "metric": "geometry.fin_mass_kg_per_m", "op": "le", "value": 0.4 }
  ],
  "soft": [
    { "metric": "thermal.r_th_k_per_w_m", "goal": "minimize", "weight": 2.0, "scale": 0.01 }
  ]
}
```

---

## Appendix C: pc_airflow schemas and metrics

All schemas are sketches. Expect one revision at the end of each scenario's first phase. Units are SI-based (millimeters for lengths, for readability). Unknown fields are errors.

### S1: `channel_heatsink_2d` (Phase 27)

A 2D channel with a heated base on the bottom wall and rectangular fins rising into the flow. Flow enters at the left and leaves at the right. The gap above the fin tips is a bypass path.

```json
{
  "schema_version": 1,
  "domain": "pc_airflow",
  "scenario": "channel_heatsink_2d",
  "resolution": { "dx_mm": 0.2 },
  "channel": { "length_mm": 60, "height_mm": 20, "inlet_velocity_m_s": 0.5, "inlet_temp_c": 25 },
  "base": { "x_mm": 15, "length_mm": 30, "thickness_mm": 3, "power_w_per_m": 1000, "material": "aluminum" },
  "fins": { "count": 8, "thickness_mm": 1.0, "height_mm": 12, "material": "aluminum" }
}
```

Fins are spaced evenly across the base length. In 2D, power is per meter of depth. With these numbers, the D6 bound `U * dx` of about 1.1e-4 m^2/s allows `dx` up to about 0.22 mm, so 0.2 mm is near the limit (P27 should check this against the real `tau`).

Metrics:

| Name | Meaning |
|---|---|
| `flow.dp_pa` | Area-averaged pressure drop, inlet to outlet |
| `flow.mass_flow_kg_s_per_m` | Mass flow per meter of depth |
| `flow.bypass_fraction` | Share of flow above the fin tips |
| `thermal.t_base_mean_k`, `thermal.t_base_max_k` | Base temperature |
| `thermal.q_removed_w_per_m` | Heat leaving with the outflow |
| `thermal.r_th_k_per_w_m` | (base mean minus inlet temperature) divided by power per meter |
| `geometry.fin_mass_kg_per_m` | Fin area times density |
| `solver.converged_flow`, `solver.converged_thermal`, `solver.steps` | Convergence information |

Typical constraints: hard `flow.dp_pa le <fan capability>` and `geometry.fin_mass_kg_per_m le <limit>`, soft `minimize thermal.r_th_k_per_w_m`.

Error codes: `BAD_JSON`, `UNKNOWN_FIELD`, `OUT_OF_RANGE`, `FIN_OVERLAP`, `FEATURE_TOO_THIN`, `TAU_UNSTABLE`, `GRID_TOO_LARGE`.

### S2: `cooler_3d` (Phase 34)

A heatsink on a heat source inside a duct, with a fan region. Flow along +x.

```json
{
  "schema_version": 1,
  "domain": "pc_airflow",
  "scenario": "cooler_3d",
  "resolution": { "dx_mm": 0.5 },
  "duct": { "size_mm": [120, 70, 50], "ambient_c": 25 },
  "source": { "pos_mm": [40, 0, 5], "size_mm": [40, 40, 3], "power_w": 100, "material": "copper" },
  "heatsink": { "base_size_mm": [40, 40, 3], "fin_count": 20, "fin_thickness_mm": 0.8, "fin_height_mm": 25, "material": "aluminum" },
  "fan": { "center_mm": [10, 35, 25], "diameter_mm": 60, "axis": "x", "curve": { "dp_max_pa": 30, "q_max_m3_s": 0.004 } }
}
```

The fan curve numbers above are placeholders and must be replaced with a cited datasheet in P32.4. The power spreads as a volumetric source over the source block.

Metrics: `thermal.t_source_max_k`, `thermal.t_source_mean_k`, `thermal.r_th_k_per_w`, `flow.dp_pa`, `flow.q_m3_s`, `flow.bypass_fraction`, `geometry.heatsink_mass_kg`, plus the solver convergence fields.

Additional error codes: `COMPONENT_OVERLAP`, `FAN_BLOCKED`, `VENT_OUT_OF_RANGE`, `MEMORY_BUDGET`.

### S3: `case_3d` (Phase 36)

```json
{
  "schema_version": 1,
  "domain": "pc_airflow",
  "scenario": "case_3d",
  "resolution": { "dx_mm": 4.0 },
  "case": { "size_mm": [450, 210, 450], "wall_mm": 4, "ambient_c": 25 },
  "fans": [
    { "id": "front1", "wall": "front", "center_mm": [105, 105], "diameter_mm": 120, "curve": { "dp_max_pa": 25, "q_max_m3_s": 0.03 } }
  ],
  "vents": [
    { "id": "rear", "wall": "rear", "rect_mm": [150, 120, 80, 80] }
  ],
  "components": [
    { "id": "gpu", "box_mm": { "pos": [130, 20, 150], "size": [300, 50, 120] }, "power_w": 250, "material": "aluminum" }
  ]
}
```

Metrics: `component.<id>.t_mean_k`, `component.<id>.t_max_k`, `component.<id>.air_speed_mean_m_s` (mean speed in a one-cell shell around the component), `fans.total_flow_m3_s`, `case.exhaust_t_mean_k` (flux-weighted), `case.dead_zone_fraction`, plus convergence fields. Placeholder numbers, to be replaced with datasheet-based values.

---


---

## Appendix D: LBM notes for Claude Code

Starting points only. Verify against Kruger et al., "The Lattice Boltzmann Method: Principles and Practice" (Springer, 2017) before relying on any of it.

- Sound speed squared is 1/3 in lattice units. Kinematic viscosity is `(tau - 1/2) / 3`. Pressure is density times 1/3.
- D2Q9 weights: 4/9 for the rest direction, 1/9 for the four axis directions, 1/36 for the four diagonals.
- D3Q19 weights: 1/3 for rest, 1/18 for the six axis directions, 1/36 for the twelve diagonals.
- Equilibrium: `f_eq_i = w_i * rho * (1 + 3 (c_i . u) + 4.5 (c_i . u)^2 - 1.5 (u . u))`.
- BGK relaxes all populations at rate `1/tau`. TRT splits populations into symmetric and antisymmetric parts with rates `1/tau_plus` and `1/tau_minus`, linked by the magic parameter `(tau_plus - 1/2)(tau_minus - 1/2)`, set to 3/16.
- Half-way bounce-back puts the wall midway between a fluid node and a solid node.
- Momentum-exchange force on a solid: sum over boundary links of `(f_i(x) + f_opposite(x)) * c_i` (check the sign and the half-way correction).
- Smagorinsky in LBM: effective `tau = tau_0 + tau_t`, where `tau_t` is computed from the magnitude of the non-equilibrium momentum-flux tensor and the Smagorinsky constant. Details differ by paper, so cite the one used.
- Check lattice Mach number every run: the maximum lattice velocity stays well under 0.1.

---

## Appendix E: validation references

Cite these in `docs/validation.md`, and verify every number at its source before it is staged.

- Taylor-Green vortex: analytic decay for a periodic domain.
- Plane Poiseuille and Hagen-Poiseuille: analytic profiles and flow rate.
- Ghia, Ghia and Shin (1982), "High-Re solutions for incompressible flow using the Navier-Stokes equations and a multigrid method", Journal of Computational Physics 48: lid-driven cavity centerline data.
- Schafer and Turek (1996), "Benchmark computations of laminar flow around a cylinder": DFG benchmark, steady Re 20 case and unsteady Re 100 case.
- Kruger et al. (2017), "The Lattice Boltzmann Method: Principles and Practice": boundary conditions, collision operators, forcing.
- Fan datasheets for default fan curves (cite the exact product and revision).

---

## Appendix F: agent notes

Tool set (names are fixed in Phase 18, descriptions are written for the model, input schemas come from `describe`):

- `set_constraints`: stores the hard and soft constraints for the run, returns the normalized form and any warnings (unknown metrics, impossible combinations).
- `propose_design`: takes a full design, or a patch plus a parent id, validates it, stores it under a new id (`d1`, `d2`, ...) and returns the id with validation errors and hints.
- `evaluate_design`: takes an id and returns metrics and per-clause constraint results.
- `sweep_design`: takes an id, the sweepable parameters with ranges, a variant count, a seed and a top-k, and returns the best variants as new ids with their metrics.
- `render_design`: takes an id and a view and returns an image.
- `finalize`: takes an id and ends the run. The harness re-evaluates that design itself and writes the report from engine output.

Loop outline: send the brief and the tools, run each tool call the model requests, return the results (errors included, as readable text), and repeat until the model finalizes, the iteration cap is hit or the token budget is spent. The harness, not the model, decides whether the hard constraints pass.

Workflow the prompt teaches: set constraints first, validate every proposal, evaluate before judging, use a sweep for continuous tuning, change topology only when a sweep cannot satisfy the constraints, and claim success only after a passing evaluation.

Evaluation design (Phases 21, 22, 38, 39): benchmark prompts with hand-written ground-truth constraints and a dev and held-out split fixed in advance. Conditions B0 (single shot, no tools, engine scores the result), B1 (loop with the validator only), B2 (full tools without sweep), B3 (full tools with sweep), all on the same model, prompts and budget cap. Several repeats per cell. Wilson 95 percent intervals on pass rates and paired comparisons on the same prompts.
