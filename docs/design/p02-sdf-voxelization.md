# Design note: P02 SDF scene and voxelization

Status: gate passed
Tasks covered: P2.1 to P2.5

## 1. Goal in plain language
After this phase the engine can describe geometry: boxes, spheres and upright cylinders, combined by union, subtract and intersect, each solid piece tagged with a material number. For any point it can answer "how far is the nearest surface?" and "which material is here?". It can also turn a scene into a grid of material numbers, one per cell, which is what every later grid solver will see. It reports how many cells each material covers and how thin the thinnest part of a material is, and it can dump a slice of any scene to PNG so you can check by eye that the grid looks like the scene.

## 2. Proposal (written BEFORE any code)

### 2.1 What will be built

New files. Every `.cpp` is added explicitly to its target in `CMakeLists.txt`. Everything lives in `src/core/` (flat, like Phase 1), so it stays headless, with no GL and no CUDA.

| File | Task | Contents |
|---|---|---|
| `src/core/Sdf.h` | P2.1, P2.2 | `Shape`, `Op`, the `Primitive` POD, the per-shape distance functions, `SdfSample`, `evaluatePrimitives()`. Header-only (decision 3) |
| `src/core/Scene.h`, `.cpp` | P2.1, P2.2 | builders `makeBox`, `makeSphere`, `makeCylinderZ`, `makeRect`, `makeCircle`; `class Scene` (ordered list, `add`, `distance`, `material`) |
| `src/core/GridGeometry.h` | P2.3 | `GridGeometry2D`, `GridGeometry3D`: cell size, origin and cell counts, plus `cellCenter()`. This is the "separate geometry struct" promised by P1 decision 4 |
| `src/core/Voxelize.h`, `.cpp` | P2.3 | `voxelize()`, `sampleDistance()`, `countMaterials()` (2D and 3D overloads) |
| `src/core/Grid.h` (edit) | P2.3 | one free function `sliceZ(grid3d, k)` that returns a `Grid2D` |
| `src/core/FeatureCheck.h`, `.cpp` | P2.4 | `minFeatureCells()` (2D and 3D) |
| `tests/core/test_sdf.cpp` | P2.1, P2.2 | primitive distances, the material rule, scene invariants |
| `tests/core/test_voxelize.cpp` | P2.3 | geometry, sampling, counts, `sliceZ`, 2D/3D agreement |
| `tests/core/test_feature_check.cpp` | P2.4 | known-thickness shapes |
| `tests/core/test_voxel_volume.cpp` | P2.5 | exact box volume, sphere and cylinder convergence |
| `tests/core/test_scene_slice.cpp` | P2.5 | the test scene, pixel checks and the PNG dump |
| `docs/validation.md` (new) | P2.5 | first entry: the measured sphere and cylinder volume errors |
| `docs/architecture.md` | P2.1 to P2.4 | Conventions: SDF sign, material rule, cell centers, feature size |

As in Phase 1, the comments in these sketches explain things for this note only. The real files carry none (standing instruction).

**`src/core/Sdf.h`** (header-only; bodies omitted):
```cpp
#pragma once
#include "core/Vec3.h"
#include <cstddef>
#include <cstdint>

namespace morphogen {

enum class Shape : std::uint8_t { Box, Sphere, CylinderZ };
enum class Op : std::uint8_t { Union, Subtract, Intersect };

// 32 bytes, trivially copyable, standard layout: an array of these can later be memcpy'd to the GPU.
struct Primitive
{
    Vec3 center;               // box center, sphere center, cylinder axis midpoint
    Vec3 halfSize;             // box half extents; cylinder: only z (half height) is used; sphere: unused
    float radius = 0.0f;       // sphere and cylinder
    Shape shape = Shape::Box;
    Op op = Op::Union;
    std::uint8_t material = 0; // 0 = empty (fluid / air); only Union primitives carry a material >= 1
    std::uint8_t reserved = 0; // keeps the size at 32 bytes with no hidden padding
};
static_assert(sizeof(Primitive) == 32);
static_assert(std::is_trivially_copyable_v<Primitive>);
static_assert(std::is_standard_layout_v<Primitive>);

struct SdfSample
{
    float distance;          // < 0 inside the solid, > 0 outside; +infinity for an empty scene
    std::uint8_t material;   // 0 exactly when distance >= 0
};

inline float boxDistance(Vec3 p, Vec3 center, Vec3 halfSize);       // exact Euclidean distance
inline float sphereDistance(Vec3 p, Vec3 center, float radius);     // exact
inline float cylinderZDistance(Vec3 p, Vec3 center, float radius, float halfHeight);  // exact, capped
inline float primitiveDistance(const Primitive& prim, Vec3 p);      // switch on prim.shape

// The whole scene fold (2.2). Pointer + count instead of std::vector so the same function
// can later run on a device array (P8, P11).
inline SdfSample evaluatePrimitives(const Primitive* prims, std::size_t count, Vec3 p);

}
```

**`src/core/Scene.h`:**
```cpp
#pragma once
#include "core/Sdf.h"
#include <vector>

namespace morphogen {

constexpr float kExtrudeHalfHeight = 1.0e4f;  // 2D shapes reach from z = -10 km to +10 km (decision 7)

// Builders return a shape with op = Union and material = 0; Scene::add sets both.
// All throw std::invalid_argument for non-finite input, a negative or zero size, or lo >= hi.
Primitive makeBox(Vec3 lo, Vec3 hi);
Primitive makeSphere(Vec3 center, float radius);
Primitive makeCylinderZ(float cx, float cy, float z0, float z1, float radius);
Primitive makeRect(float x0, float y0, float x1, float y1);      // z-extruded box, for 2D scenes
Primitive makeCircle(float cx, float cy, float radius);          // z-extruded cylinder, for 2D scenes

class Scene
{
  public:
    // Union needs material >= 1 (throws std::invalid_argument otherwise).
    // Subtract and Intersect ignore the material and store 0.
    void add(Primitive shape, Op op, std::uint8_t material = 0);

    SdfSample evaluate(Vec3 p) const;
    float distance(Vec3 p) const;
    std::uint8_t material(Vec3 p) const;

    const std::vector<Primitive>& primitives() const;
    std::size_t size() const;
    bool empty() const;

  private:
    std::vector<Primitive> primitives_;
};

}
```

Usage reads as a recipe: `scene.add(makeBox({0,0,0}, {1,1,1}), Op::Union, 1); scene.add(makeCylinderZ(0.5f, 0.5f, 0, 1, 0.2f), Op::Subtract);`

**`src/core/GridGeometry.h`** (header-only):
```cpp
#pragma once
#include "core/Vec3.h"

namespace morphogen {

// Square (2D) / cubic (3D) cells of side dx. The origin is the LOWER corner of cell (0,0[,0]),
// so cell (i,j) covers [x0 + i*dx, x0 + (i+1)*dx) and its center is x0 + (i + 0.5)*dx.
struct GridGeometry2D
{
    int nx = 1;
    int ny = 1;
    float dx = 1.0f;
    float x0 = 0.0f;
    float y0 = 0.0f;
    Vec3 cellCenter(int i, int j) const;           // z = 0: 2D scenes are sampled on the z = 0 plane
};

struct GridGeometry3D
{
    int nx = 1;
    int ny = 1;
    int nz = 1;
    float dx = 1.0f;
    Vec3 origin;
    Vec3 cellCenter(int i, int j, int k) const;
};

void validate(const GridGeometry2D& g);  // throws std::invalid_argument: size < 1, dx <= 0, non-finite
void validate(const GridGeometry3D& g);

}
```

**`src/core/Voxelize.h`:**
```cpp
#pragma once
#include "core/Grid.h"
#include "core/GridGeometry.h"
#include "core/Scene.h"
#include <array>
#include <cstddef>
#include <cstdint>

namespace morphogen {

using MaterialCounts = std::array<std::size_t, 256>;   // index = material id

Grid2D<std::uint8_t> voxelize(const Scene& scene, const GridGeometry2D& geometry);
Grid3D<std::uint8_t> voxelize(const Scene& scene, const GridGeometry3D& geometry);
Grid2D<float> sampleDistance(const Scene& scene, const GridGeometry2D& geometry);
Grid3D<float> sampleDistance(const Scene& scene, const GridGeometry3D& geometry);
MaterialCounts countMaterials(const Grid2D<std::uint8_t>& mask);
MaterialCounts countMaterials(const Grid3D<std::uint8_t>& mask);

}
```

**`src/core/Grid.h`** (addition):
```cpp
template <class T> Grid2D<T> sliceZ(const Grid3D<T>& grid, int k);  // cell (i,j) = grid.at(i,j,k); throws std::out_of_range for a bad k
```

**`src/core/FeatureCheck.h`:**
```cpp
#pragma once
#include "core/Grid.h"
#include <cstdint>
#include <optional>

namespace morphogen {

constexpr int kDefaultFeatureLimit = 8;

// The largest w <= limit such that every cell of `material` lies inside at least one
// w x w (2D) or w x w x w (3D) block made only of that material, inside the grid.
// std::nullopt if the material does not occur. A result equal to `limit` means "at least limit".
// Throws std::invalid_argument unless 1 <= limit <= 255 (the run counters are bytes).
std::optional<int> minFeatureCells(const Grid2D<std::uint8_t>& mask, std::uint8_t material,
                                   int limit = kDefaultFeatureLimit);
std::optional<int> minFeatureCells(const Grid3D<std::uint8_t>& mask, std::uint8_t material,
                                   int limit = kDefaultFeatureLimit);

}
```

**CMake:**
- `morphogen_core` gains `Scene.cpp`, `Voxelize.cpp` and `FeatureCheck.cpp`.
- The test target gains the five test files and `MORPHOGEN_TEST_OUTPUT_DIR="${PROJECT_BINARY_DIR}/test_output"` (decision 9).
- `gate_p2` is registered in P2.1 (`add_test(NAME gate_p2 COMMAND morphogen_tests --test-suite=gate_p2)`, `LABELS gate_p2`), the same way P1.1 registered `gate_p1`.

### 2.2 How the pieces fit

```
domain code (P4 architecture, P27 airflow)            tests
        │ builds                                         │
        ▼                                                ▼
makeBox / makeRect / ... ──► Scene::add(shape, op, material)
                                  │ owns std::vector<Primitive>  (host memory)
                                  ▼
          Scene::evaluate(p) ──► evaluatePrimitives(data(), size(), p)   [header-only, GPU-ready later]
                                  │   per primitive: primitiveDistance ── switch(shape)
                                  │   fold: union / subtract / intersect, material rule
                                  ▼
                          SdfSample {distance, material}
                                  │
       GridGeometry{2D,3D} ──► voxelize(scene, geometry) ── one evaluate per cell center ──► Grid{2D,3D}<uint8_t>
                           └─► sampleDistance(scene, geometry) ─────────────────────────────► Grid{2D,3D}<float>
                                  │
                 countMaterials(mask) ──► std::array<size_t, 256>
                 minFeatureCells(mask, material) ──► optional<int>     (P27 validator: FEATURE_TOO_THIN)
                 sliceZ(grid3d, k) ──► Grid2D ──► colorize / writePng (Phase 1) ──► PNG for your eyes
```

- **Who owns what.** `Scene` owns its primitives in a `std::vector`. Grids returned by `voxelize` are returned by value (moved, not copied). No GPU memory exists yet. The pointer-plus-count signature of `evaluatePrimitives` is the only concession to the GPU phases, so P11 can call it on a device copy of the same 32-byte array.
- **The scene fold**, in the order the primitives were added:
  ```
  d = +infinity, m = 0
  for each primitive (distance di, op, material mat):
      Union:      d = min(d, di);  if di < 0: m = mat
      Subtract:   d = max(d, -di)
      Intersect:  d = max(d, di)
      if d >= 0:  m = 0
  ```
  This gives, by construction, **material is non-zero exactly where distance is negative**. It also gives the plan's rules: a later union wins where it is inside, and a subtract resets to material 0. Intersect clips what is already there and does not paint its own material (decision 5).
- **Inside means strictly negative.** A cell center at exactly distance 0 is outside. Cell centers sit half a cell away from faces aligned with the grid, so ties only happen when a face goes exactly through cell centers, and then the rule is deterministic.
- **2D scenes are 3D scenes sampled at z = 0.** `makeRect` and `makeCircle` build z-extruded boxes and cylinders, and `GridGeometry2D::cellCenter` returns z = 0. A 3D voxelization with `nz = 1` and `origin.z = -dx/2` therefore gives exactly the 2D grid, and a test checks that.

### 2.3 Why this design

- **Decision:** one flat `Primitive` struct with a `Shape` tag, 32 bytes, for all three shapes.
  **Reason:** the plan wants flat POD data that is copied to the GPU later (P2.1, D3, D6). A single type makes the scene one contiguous array that can be copied in one call, and `primitiveDistance` is a `switch`, which works on a GPU, unlike virtual calls.
  **Rejected alternative:** a separate struct per shape inside a `std::variant` (std::variant cannot be used in CUDA device code, and copying it is not a plain memcpy); a virtual `Primitive` base class (virtual calls do not survive a copy to the GPU, and the plan rules it out).
  **Cost:** some fields are unused for some shapes (a sphere ignores `halfSize`). Adding a shape means adding a `Shape` value, a distance function and a `case`. Its parameters must fit the existing fields or the struct grows.
- **Decision:** boxes stored as center plus half extents; builders take the low and high corners.
  **Reason:** the exact box distance formula is written in terms of `|p - center| - halfSize`. Corners are what callers have (room rectangles, fin positions).
  **Rejected alternative:** storing corners and converting on every evaluation.
  **Cost:** none worth noting. One subtraction and one halving in the builder.
- **Decision:** `float` for all geometry (decision 1).
  **Reason:** `Vec3` is already `float`, and the GPU will run `float` (D5). Precision is ample: a 30 m building at 5 cm cells, or a 10 cm heatsink at 0.05 mm cells, needs about 1 part in 10^4. `float` resolves about 1 part in 10^7.
  **Rejected alternative:** `double` (twice the GPU memory and much slower on consumer GPUs); templating everything on `Real`, which D8 does for the LBM solver. Geometry is evaluated once per cell before a run, so double precision buys nothing there.
  **Cost:** exact-equality tests need dx values that are exact in binary, such as 1/64.
- **Decision:** the scene fold uses `min`/`max` (2.2), not smooth blends.
  **Reason:** the sign of the result, which decides inside or outside, is exact. The value is exact outside a union and a safe lower bound elsewhere, which is what sphere tracing in P8 needs (it never oversteps a surface).
  **Rejected alternative:** smooth min (rounded joints), which changes shapes and complicates materials.
  **Cost:** distance inside combined shapes is a bound, not the true distance. Normals at sharp creases are not smooth, which is expected for boxes.
- **Decision:** material ids are `std::uint8_t`, and 0 means empty (fluid or air) (decision 4).
  **Reason:** the voxel grid is `Grid2D<std::uint8_t>`/`Grid3D<std::uint8_t>`, as Phase 1 planned for masks: one byte per cell, and up to 255 materials per domain. "0 = empty" is what the plan's subtract rule assumes.
  **Rejected alternative:** `int` materials (four times the memory for 3D grids of tens of millions of cells); a separate solid flag (two arrays to keep in sync).
  **Cost:** at most 255 solid materials per scene. A union must use 1 to 255, and `Scene::add` enforces that.
- **Decision:** cell centers are sampled, with the grid origin at the lower corner of cell (0,0[,0]) and a single `dx` (decision 6).
  **Reason:** Section 7 and the phase's "If it fails" both name sampling at corners as the classic half-cell bug. Pinning the convention to one function, `cellCenter`, gives that bug only one place to live, like the y-flip in Phase 1. One `dx` per grid is what LBM needs (it requires cubic cells).
  **Rejected alternative:** an origin at the center of cell 0 (it invites the half-cell error); separate `dx`, `dy`, `dz` (LBM cannot use them).
  **Cost:** grids with different spacing per axis need a new struct.
- **Decision:** `GridGeometry` is a separate struct and is not stored inside `Grid2D`/`Grid3D` (P1 decision 4, as promised).
  **Reason:** `Grid` stays a plain container that P1 already tested. Geometry is passed alongside wherever positions matter (voxelize now, solvers and metrics later).
  **Rejected alternative:** adding `dx` and an origin to `Grid` (it would change a tested type and mean nothing for non-spatial grids such as images).
  **Cost:** callers carry two objects, the grid and its geometry. If that gets tedious, a later phase can bundle them in a small struct without touching either.
- **Decision:** `Sdf.h` is header-only, and `evaluatePrimitives` takes a pointer and a count.
  **Reason:** D6 says the tracer, and with it these distance functions, will be compiled for host and device by adding a `MORPHOGEN_HD` macro in front of each function. That is only possible if the bodies are in a header. C++17 has no `std::span`, so pointer plus count is the plain form that works in CUDA too.
  **Rejected alternative:** bodies in `Sdf.cpp` (they would have to move later); `const std::vector<Primitive>&` (not usable on the device).
  **Cost:** every file that includes `Sdf.h` compiles the bodies. They are about 60 lines, so this is negligible.
- **Decision:** builders validate their input and throw `std::invalid_argument`; `Scene::add` enforces the material rule.
  **Reason:** a NaN or negative radius would silently produce an empty or inverted shape and make every later metric wrong. Catching it where the shape is made gives an error that names the cause. Domain validators (P4, P27) will report these as envelope errors before they reach the builders. The throw is a second line of defence.
  **Rejected alternative:** clamping bad values (it hides bugs); asserting (aborts the process, so it cannot be tested, the same reason as `at()` in Phase 1).
  **Cost:** builders are not `constexpr`/`noexcept`.
- **Decision:** `minFeatureCells` uses a **morphological opening**: it finds the largest `w` such that every cell of the material lies in some all-material `w`-sized square or cube (decision 8).
  **Reason:** it matches the question "can a w-cell-thick probe reach every part of this material?". It works for any orientation (a one-cell diagonal line correctly gives 1), it applies equally to gaps (`material = 0`, the fluid between fins), and for a fixed `w` it runs in time proportional to the number of cells (separable run-length passes, 2.4).
  **Rejected alternative:** the shortest run of consecutive cells along an axis (it reports the top row of a circle as thin, and taking the maximum over axes misses thin fins); a distance-transform "local thickness" (exact, but much more code and memory for a yes/no validator).
  **Cost:** a single-cell bump left by voxelizing a curved surface (for example the top cell of a rasterized sphere) also counts as a 1-cell feature. That is true of the voxel grid the solver sees, but it can flag round shapes at coarse resolutions. The P27 validator decides how to report it. The search stops at `limit`, so large features report "at least `limit`" in time proportional to `limit` times the number of cells.
- **Decision:** the scene-slice PNG is written by the `gate_p2` test into `build/<preset>/test_output/`, not by a new CLI command (decision 9).
  **Reason:** every CLI command is part of the API the agent will learn (Appendix B, P17). A demo command would have to be supported or removed later. The test needs the image anyway, and you open the file after `ctest`.
  **Rejected alternative:** `morphogen-cli scene-slice --out file.png`, like P1.3's `debug-pattern`.
  **Cost:** to see the slice you run the tests, not a command. No golden file: the slice is checked by pixel values and by your eye, not byte for byte.
- **Decision:** upright (z-axis) cylinders only.
  **Reason:** that is what the plan lists. 2D scenes are extrusions along z (round pillars in plans, pin fins in heatsinks), and tilted cylinders have no use case yet.
  **Rejected alternative:** cylinders along an arbitrary axis (more parameters in the POD, and a harder exact formula).
  **Cost:** an x- or y-axis cylinder later means a new `Shape` value.

### 2.4 C++ concepts used here

- **`enum class Shape : std::uint8_t`**: an enum whose values do not leak into the namespace (you write `Shape::Box`, so it cannot clash with a `Box` elsewhere) and whose storage is exactly one byte. That byte size is what lets `Primitive` be 32 bytes. It does not convert to `int` silently, so a shape can never be mixed up with a material id.
- **`switch` over an enum class with no `default:`**: `primitiveDistance` lists every `Shape`. If a fourth shape is added and its `case` is forgotten, gcc's `-Wall` warns (`-Wswitch`) and MSVC warns that not all paths return a value. With CI's warnings-as-errors, the build then fails. A `default:` branch would silence exactly that check.
- **Trivially copyable, standard-layout struct, with `static_assert`**: "trivially copyable" means copying a `Primitive` is just copying its 32 bytes, so `memcpy` and later `cudaMemcpy` of a whole array are valid. "Standard layout" means the fields sit in declaration order with predictable offsets, the same on host and device compilers. The three `static_assert`s turn these promises into compile errors if someone adds a `std::string` or a virtual function. (`Primitive` is not strictly "POD" in C++ terms, because `Vec3` has a constructor and default member values. Trivially copyable plus standard layout is the property a GPU copy needs.)
- **The `reserved` byte**: the three one-byte fields would leave one byte of padding that the compiler fills with garbage. Naming it makes the 32 bytes fully defined, so two equal primitives also compare equal byte for byte, which is useful for hashing and golden tests later.
- **`inline` functions in a header**: normally a function defined in a header included by two `.cpp` files breaks the "one definition" rule at link time. `inline` tells the linker the copies are identical and to keep one. This is what makes `Sdf.h` header-only, and it is the form `MORPHOGEN_HD` will attach to in P8/P10.
- **Pointer plus count (`const Primitive* prims, std::size_t count`)**: a view of an array without owning it. `Scene` passes `primitives_.data()` and `primitives_.size()`; a CUDA kernel will pass a device pointer and the same count. `std::span` would be the safer form, but it is C++20 and the project is C++17.
- **`std::numeric_limits<float>::infinity()`**: the starting distance of the fold, "no surface anywhere". `min(infinity, d)` is `d`, so the first union needs no special case, and an empty scene reports infinity, which correctly means "nothing to hit".
- **`std::min`/`std::max` on floats**: the fold's union, subtract and intersect. They behave unpredictably with NaN, which is why builders reject non-finite input: NaN can never enter the fold from a primitive.
- **Function overloading (2D and 3D `voxelize`, `sampleDistance`, `countMaterials`, `minFeatureCells`)**: one name, chosen by argument type. `voxelize(scene, GridGeometry2D{...})` returns a `Grid2D`, and the 3D geometry returns a `Grid3D`. The compiler picks the right one, so callers cannot mix dimensions.
- **`std::array<std::size_t, 256>` (`MaterialCounts`)**: a fixed-size array stored by value, with one slot per possible `uint8_t` material. Counting is `counts[cell]++`, with no allocation and no map lookups. The `using` alias gives the type a meaningful name.
- **`std::optional<int>`**: `minFeatureCells` returns "no answer" (`std::nullopt`) when the material is absent, instead of a magic 0 or -1 that could be mistaken for a thickness.
- **Default member initializers in `GridGeometry`** (`int nx = 1;` and so on): a default-constructed geometry is a valid 1-cell grid, never uninitialized memory. Callers set fields by name (`g.nx = 64; g.dx = 1.0f / 64;`), which reads better than a five-argument constructor whose arguments could be swapped.
- **`constexpr float kExtrudeHalfHeight`, `constexpr int kDefaultFeatureLimit`**: named compile-time constants in the header, so tests and later validators use the same value instead of repeating a literal.
- **The separable opening in `FeatureCheck.cpp`**: for a fixed `w`, "a w-block starting at (i,j) is all material" is computed axis by axis. Along x, keep a running count of consecutive material cells; a cell starts a w-run if the count reaching forward is at least w. Then the same along y over that result (and z in 3D). "Covered by some such block" is the same pass in reverse: a cell is covered along x if a block start lies within the previous w cells. Each pass is one sweep over the grid with a small counter, stored in temporary `Grid<std::uint8_t>`s (counts saturate, `limit` stays far below 255).
- **Function template `sliceZ`**: written once in `Grid.h`, and works for `Grid3D<std::uint8_t>` (materials) and `Grid3D<float>` (distances) alike. It must live in the header because it is a template (the same reason `Grid` is header-only).
- **`std::mt19937` with a fixed seed, scaled by hand** (tests only): the random test points come from a generator whose output sequence the standard pins down exactly, so MSVC and gcc test the same points. `std::uniform_real_distribution` is deliberately not used, because its algorithm differs between standard libraries.

### 2.5 Decisions for you
| # | Question | Recommended default | Cheap now, costly later? |
|---|----------|--------------------|--------------------------|
| 1 | Geometry scalar type | `float` everywhere (`Primitive`, `GridGeometry`, distances) | **Yes**: it is in the GPU data layout |
| 2 | Primitive layout | One 32-byte `Primitive` with a `Shape` tag; box as center + half extents; builders take corners | **Yes**: GPU layout and every scene builder |
| 3 | Where the SDF math lives | Header-only `Sdf.h`, `evaluatePrimitives(ptr, count, p)` | Cheap |
| 4 | Material type and meaning | `std::uint8_t`, 0 = empty; unions must use 1 to 255 | **Yes**: grids, schemas and every domain's material table |
| 5 | Material rule details | The fold in 2.2: a later union wins, subtract resets to 0, **intersect clips but does not paint**, distance 0 counts as outside, so `material != 0` exactly when `distance < 0`. (The plan's literal "last negative primitive wins" would let an intersect paint over empty space and break that invariant) | Medium: scenes come to rely on it |
| 6 | Grid geometry convention | Origin = lower corner of cell 0, one `dx`, counts stored in the geometry, sample at `origin + (i + 0.5) * dx` | **Yes**: every solver and metric uses it |
| 7 | 2D extrusion half-height | `kExtrudeHalfHeight = 1.0e4f` (±10 km, far larger than any scene in meters) | Cheap |
| 8 | Feature-size definition | Opening with a w-square/cube, capped at `limit` (default 8), `nullopt` when absent; known false "1" for single-cell bumps on curved surfaces | Medium: P27's `FEATURE_TOO_THIN` builds on it |
| 9 | How you see the scene slice | The `gate_p2` test writes `build/<preset>/test_output/gate_p2_materials.png` and `gate_p2_distance.png`; no new CLI command, no golden file | Medium: CLI commands are API |
| 10 | Shape set | Box, sphere, z-cylinder only (as the plan lists) | Cheap: new shapes are additive |

### 2.6 How it will be tested

All in `TEST_SUITE("gate_p2")`. dx values are powers of two (1/16 to 1/128) so cell centers are exact in `float` and the exact-count tests are truly exact.

**Primitives (P2.1):**
- **Exact distances at hand-picked points.** For a box with corners (0,0,0) and (2,2,2):
  - (3,1,1) gives 1, (3,3,1) gives √2 and (3,3,3) gives √3;
  - (1,1,1) gives -1 (center) and (1.5,1,1) gives -0.5.

  The same is done for a sphere (center, on the surface, outside) and a z-cylinder (radial side, cap face, the rim edge with a √2-style corner distance). Values that are exact in binary are compared with `==`, and square roots with `doctest::Approx(...).epsilon(1e-6)` (float rounding of one `sqrt`).
- **2D builders.** `makeRect` and `makeCircle` at z = 0 give the 2D rectangle and circle distances, inside and outside.
- **Validation.** Builders throw on a negative or zero radius, `lo >= hi`, NaN and infinity.

**Scene (P2.2):**
- **Material priority.** Two overlapping unions: the overlap takes the later material, and swapping the order swaps it.
- **Subtract.** It carves a hole (material 0, distance > 0 at the hole center), and a later union refills it.
- **Intersect.** It clips: points outside the intersect shape become 0, and points inside keep their earlier material.
- **The invariant.** On 10 000 fixed-seed random points in a scene that mixes all three ops and all three shapes, `material(p) != 0` exactly when `distance(p) < 0`.
- **Safe for sphere tracing.** On 10 000 random point pairs, `|d(p) - d(q)| <= |p - q| * (1 + 1e-5) + 1e-6` (the Lipschitz property). The slack is float rounding on coordinates of size about 1, not a fudge for wrong distances.
- **The add rules.** An empty scene gives infinity and material 0. A union with material 0 throws. A subtract or intersect stores material 0.

**Voxelizer (P2.3):**
- **Cell centers.** `cellCenter(0,0)` is `origin + dx/2` and `cellCenter(nx-1, ...)` is `origin + (nx - 0.5) * dx`, compared exactly. `validate` rejects dx ≤ 0, NaN and sizes below 1.
- **2D equals the 3D slab.** A 2D scene of rects and circles voxelized in 2D equals, cell for cell, its 3D voxelization with `nz = 1, origin.z = -dx/2`.
- **Counts.** `countMaterials` sums to the cell count and matches hand counts on a small scene.
- **`sliceZ`.** It picks the right layer, checked with a grid whose values encode i, j and k, and throws for a bad `k`.

**Feature check (P2.4)**, with the exact expected value in each case:
- a 1-cell-wide fin gives 1, a 2-wide fin gives 2, and a 3×3 block gives 3;
- a 20×20 block gives `limit` (8);
- an L shape with 2-wide arms gives 2;
- a one-cell diagonal line gives 1;
- a 1-cell gap between two blocks, checked as material 0, gives 1;
- an absent material gives `nullopt`;
- 3D: a 1-cell plate gives 1, and a 4×4×4 cube with `limit = 8` gives 4.

**Volumes (P2.5)**, on the unit cube with n = 16, 32, 64 and 128 cells per side:
- **Aligned box: exact.** A box whose faces lie on cell faces gives exactly `(extent / dx)` cells per axis. The count is compared as an integer, in 2D and 3D. This is the test that catches corner sampling (it would give one fewer per axis) and dx applied twice.
- **Ties.** A box whose faces pass exactly through cell centers excludes those centers, because distance 0 counts as outside.
- **Sphere (r = 0.3) and cylinder (r = 0.3, caps at z = 0.25 and 0.75 on cell faces).** Eight fixed centers near (0.5, 0.5, 0.5), offset by up to ±0.03, so the result does not hinge on one lucky lattice alignment. Three checks:
  1. **A rigorous bound at every n and every center.** Only cells that straddle the surface can be miscounted, and they all lie within half a cell diagonal `h = (√3/2)·dx` of it. So `|V_voxel − V_exact|` cannot exceed the volume of the shell from `r − h` to `r + h` (for the cylinder, the shell around its side and caps). This holds for any correct voxelizer and is not a tuned number.
  2. **Convergence as resolution doubles.** The mean relative error over the eight centers at n = 128 must be at most 1/8 of the mean at n = 16, which is at least first order over three doublings. Lattice-count errors are not monotone at a single center (a prototype measured the sphere's error at n = 32 above that at n = 16), so the test averages over centers instead of demanding a drop at every step.
  3. **Accuracy at n = 128.** The worst relative error over the eight centers is at most 1e-3 for the sphere and 5e-3 for the cylinder.
- **Where those numbers come from.** I measured them before writing this note with a double-precision Python prototype of exactly this sampling, written to the scratchpad and not added to the repo:

  | n | sphere mean | sphere max | cylinder mean | cylinder max |
  |---|---|---|---|---|
  | 16 | 4.2e-3 | 1.0e-2 | 2.2e-2 | 4.7e-2 |
  | 32 | 1.5e-3 | 3.8e-3 | 4.3e-3 | 1.2e-2 |
  | 64 | 3.3e-4 | 7.8e-4 | 1.6e-3 | 3.4e-3 |
  | 128 | 9.5e-5 | 2.5e-4 | 8.9e-4 | 1.4e-3 |

  From 16 to 128 the mean error fell 44× for the sphere and 24× for the cylinder, so check 2 (at least 8×) has headroom. The n = 128 bounds in check 3 are 4× and 3.5× the measured worst cases. The C++ float results are recorded in `docs/validation.md` and in As-built. If they break a bound, I report it and ask you; I do not widen it.
- **Cost.** About 33 million distance evaluations, a few seconds in Debug. If it gets slow, it gets the `slow` label as well, not a smaller test.

**Scene slice and PNG (P2.5):**
- **The scene.** A 64×48×8 grid, dx = 1/64, origin (0, 0, 0.4375), sliced at k = 4:
  - **box:** material 1, x in [0.125, 0.625], y in [0.125, 0.625], z in [0.25, 0.75];
  - **hole:** subtract a z-cylinder at (0.3, 0.45) with r = 0.1, off-center up and left, so a flip shows;
  - **fin:** material 2, exactly 1 cell thick: x in [0.75, 0.765625], y in [0.25, 0.6875], z in [0.25, 0.75].
- **Pixel checks:** a cell in the hole is 0, a cell in the solid box is 1, fin cells are 2 and the cell right of the fin is 0.
- **Exact fin count:** material 2 covers exactly 28 cells in the slice.
- **Feature size:** `minFeatureCells` gives 1 for the fin and at least 4 for the box with its hole.
- **The PNGs:** the test writes `gate_p2_materials.png` (viridis, 0 to 2, ×8) and `gate_p2_distance.png` (cool-warm, symmetric range) into `test_output/`.
- **Your check:** you open them and confirm the slice looks like the scene. The box is on the left with its round hole toward its upper left, and the thin fin is a vertical line on the right whose top end is higher than the box's top edge.

**Gate:**
- `gate_p2` passes on Windows locally and on both CI platforms;
- `gate_p0` and `gate_p1` still pass;
- you confirm the PNG slice by eye.

## 3. Your decisions (filled in after review)
| # | Decision | Notes |
|---|----------|-------|
| 1 | Accepted: `float` for all geometry | 2026-12-05, by you, in chat ("accept all") |
| 2 | Accepted: one 32-byte `Primitive` with a `Shape` tag; box as center + half extents; builders take corners | 2026-12-05, by you, in chat ("accept all") |
| 3 | Accepted: header-only `Sdf.h`, `evaluatePrimitives(ptr, count, p)` | 2026-12-05, by you, in chat ("accept all") |
| 4 | Accepted: `std::uint8_t` materials, 0 = empty, unions use 1 to 255 | 2026-12-05, by you, in chat ("accept all") |
| 5 | Accepted: the fold in 2.2 (intersect clips and does not paint; distance 0 is outside) | 2026-12-05, by you, in chat ("accept all") |
| 6 | Accepted: origin at the lower corner of cell 0, one `dx`, counts in the geometry, sampling at `origin + (i + 0.5) * dx` | 2026-12-05, by you, in chat ("accept all") |
| 7 | Accepted: `kExtrudeHalfHeight = 1.0e4f` | 2026-12-05, by you, in chat ("accept all") |
| 8 | Accepted: opening with a w-square/cube, `limit` default 8, `nullopt` when absent | 2026-12-05, by you, in chat ("accept all") |
| 9 | Accepted: the `gate_p2` test writes the PNGs to `build/<preset>/test_output/`; no CLI command, no golden file | 2026-12-05, by you, in chat ("accept all") |
| 10 | Accepted: box, sphere and z-cylinder only | 2026-12-05, by you, in chat ("accept all") |

## 4. As built (written AFTER the tasks land)
### P2.1 Primitives
- **Deviations from the proposal, and why:**
  - **`primitiveDistance` ends with `return infinity` after the `switch`.** Section 2.4 said that with no `default:`, a forgotten `case` makes both compilers warn. I tested this with `cl /W4`, and it is only half true:
    - both MSVC (C4715) and gcc (`-Wreturn-type`) warn about the missing return when every case returns and nothing follows the `switch`, so a statement after it is required;
    - once it is there, MSVC at `/W4` does **not** flag a missing enumerator (C4062 is off by default);
    - gcc's `-Wswitch` (part of `-Wall`) still does, so the Linux CI job, with warnings as errors, catches a forgotten shape.

    If you also want MSVC to catch it, add `/w44062` to `morphogen_warnings` (one flag; I have not changed it). The trailing value is +infinity, which means "no surface", so a corrupted shape tag can only make a primitive invisible, never invent geometry.
  - **The builders' error messages name the inner builder.** `makeRect` reports as `makeBox: needs lo < hi on x`, and `makeCircle` as `makeCylinderZ`, because each delegates to the 3D builder.
  - **Only P2.1's part of the two headers exists.** `SdfSample`, `evaluatePrimitives` and `class Scene` arrive with P2.2. `Scene.h` currently holds `kExtrudeHalfHeight` and the five builders.
- **Files changed:**
  - New: `src/core/Sdf.h`, `src/core/Scene.h`, `src/core/Scene.cpp`, `tests/core/test_sdf.cpp`.
  - `CMakeLists.txt`: `Scene.cpp` added to core, `test_sdf.cpp` added to the tests, and the `gate_p2` ctest with `LABELS gate_p2`.
  - Docs: `docs/architecture.md` (Signed distance and primitives), `CLAUDE.md`, `docs/PLAN.md` (tracker), this note (Section 3 filled in, status confirmed).
- **Tests run, with real numbers** (`cmake --preset <p>`, `cmake --build --preset <p>`, `ctest --preset <p> --output-on-failure`, then `morphogen_tests --test-suite=gate_p2`):
  - **`windows-msvc-debug`:** build exit 0, no warnings. ctest 4/4 passed (`gate_p0`, `gate_p1`, `gate_p1_cli`, `gate_p2`). gate_p2: `test cases: 7 | 7 passed`, `assertions: 73 | 73 passed`.
  - **`ci-windows`** (`/WX`): 4/4 passed, with 7 cases and 73 assertions.
  - **`windows-msvc-release`:** 4/4 passed, with 7 cases and 73 assertions.
  - **Coverage:**
    - builder fields (center, half extents, radius, the default op and material);
    - exact box distances outside, on a face and inside; √2 and √3 at an edge and a corner, compared with `Approx(...).epsilon(1e-6)`;
    - exact sphere distances, including the 3-4-5 point;
    - capped cylinder distances on the side, the caps and the rim (√2), and inside;
    - `primitiveDistance` dispatching to the matching function;
    - 2D rect and circle at z = 0, including a point 50 deep inside a 100×100 rect, which shows the 10 km extrusion does not clamp it;
    - every builder rejecting NaN, infinity, an empty or inverted extent and a non-positive radius.
- **Known limitations:**
  - **Linux untested** until the next CI push.
  - **A 2D distance is clamped at 10 km depth.** Deep inside a 2D shape the distance cannot go below `-kExtrudeHalfHeight`. No scene in meters comes near that.
- **How to change each decision later:**
  - **A new shape:** add a `Shape` value, a distance function and a `case` in `primitiveDistance`. Its parameters must fit `center`, `halfSize` and `radius`, or the struct grows and the size `static_assert` must be updated on purpose.
  - **The extrusion height:** `kExtrudeHalfHeight` in `Scene.h`.

### P2.2 Scene operations
- **Deviations from the proposal, and why:**
  - **`SdfSample` has default member values** (`distance = +infinity`, `material = 0`), not the plain fields of the sketch. A default-constructed sample is then exactly "empty scene", which is the fold's starting point.
  - **`Scene::add` also zeroes `reserved`**, so a hand-built `Primitive` with garbage in that byte cannot break the "equal primitives are equal bytes" property from P2.1.
  - **The fold switches on `op`** with no `default:`, like `primitiveDistance`. A missing `Op` case is caught by gcc's `-Wswitch` in CI, but not by MSVC without `/w44062` (see P2.1).
  - **One expected value in my own test was wrong on the first run, and I fixed it.** A point at (1.5, 1, 1) in the union of two overlapping boxes is 0.5 from the nearest face of each box, so its distance is −0.5. I had written −1. The code was right, the hand calculation was wrong. No tolerance was involved.
  - **The invariant test also checks that every material 0 to 5 of the mixed scene was actually hit**, and that between 10% and 90% of the points are inside, so the test cannot pass by sampling only empty space.
- **Files changed:**
  - `src/core/Sdf.h`: `SdfSample`, `evaluatePrimitives`.
  - `src/core/Scene.h`, `src/core/Scene.cpp`: `class Scene`.
  - `tests/core/test_sdf.cpp`: eight new `gate_p2` cases.
  - Docs: `docs/architecture.md` (Scenes and the material rule), `CLAUDE.md`, `docs/PLAN.md` (tracker), this note.
- **Tests run, with real numbers** (`cmake --build --preset <p>`, `ctest --preset <p> --output-on-failure`, then `morphogen_tests --test-suite=gate_p2 -s`):
  - **`windows-msvc-debug`:** build exit 0, no warnings. ctest 4/4 passed. gate_p2: `test cases: 15 | 15 passed`, `assertions: 129 | 129 passed`.
  - **`ci-windows`** (`/WX`): 4/4 passed, with 15 cases and 129 assertions.
  - **`windows-msvc-release`:** 4/4 passed, with 15 cases and 129 assertions.
  - **Distance-change check:** the largest `|d(p) − d(q)| / |p − q|` over 10 000 pairs was **0.999786** in all three builds, against the limit of 1 (plus `1e-5` relative and `1e-6` absolute for float rounding). It sits just under 1 because near a flat face the distance changes almost exactly as fast as the point moves.
  - **The invariant test was shown to fail when it should.** With the line that resets the material where `d >= 0` removed from the fold, five checks failed, including `mismatches == 0`. With the line restored, all passed again.
  - **Coverage:**
    - an empty scene (+infinity, material 0);
    - the `add` rules (a union with material 0 throws, subtract and intersect store 0, `reserved` is zeroed);
    - a later union winning, in both orders, with exact distances;
    - subtract carving a hole that a later union refills;
    - intersect clipping while keeping materials, and an intersect alone giving an empty scene;
    - a 2D rect with a circular hole at z = 0;
    - the invariant and accessor agreement on 10 000 fixed-seed points;
    - the distance-change property on 10 000 fixed-seed pairs (half close together, half far apart).
- **Known limitations:**
  - **`evaluatePrimitives` itself checks nothing.** A raw array with a union of material 0 would break the invariant. `Scene::add` is the guard, and the GPU path (P11) must copy from a `Scene`.
  - **`Scene::add` does not re-validate a hand-filled `Primitive`.** The builders are the only validated way to make one.
  - **Evaluation cost grows with the number of primitives.** Every point walks the whole list. That is fine for tens of primitives. Hundreds per scene would want a bounding-volume check, which is a later concern.
  - **Linux untested** until the next CI push.
- **How to change each decision later:**
  - **Letting intersect paint:** in the `Op::Intersect` case of `evaluatePrimitives`, set the material where `d < 0` and the scene is solid, and update the "intersect clips" test and the architecture table.
  - **A new op:** add an `Op` value and a `case`. The reset line after the switch keeps the invariant, provided the new op only paints where its own distance is negative.

### P2.3 Voxelizer
- **Deviations from the proposal, and why:**
  - **`validate()` is `inline` in `GridGeometry.h`**, as the "header-only" row of the file table implies. Its two message helpers sit in `namespace detail`, which is visible to includers but signals "not API". An anonymous namespace in a header would give every `.cpp` its own copy.
  - **One private template does the sampling.** `sampleCells<T>(geometry, sampler)` in `Voxelize.cpp` loops over cell centers in storage order and writes through `grid.data()`. `voxelize` and `sampleDistance` each pass it a lambda: `[&scene](Vec3 p) { return scene.material(p); }` or `scene.distance(p)`. The loop order (k, then j, then i innermost) matches x-fastest storage, so the output pointer simply advances. This avoids four copies of the same loops, and the lambda is inlined, so it costs nothing at run time.
  - **`sliceZ` always checks `k`** and throws `std::out_of_range`, even when `MORPHOGEN_BOUNDS_CHECKS` is off. It runs once per slice, not once per cell, so the check is free. It copies the layer with one `std::copy`, because layer `k` is the contiguous block starting at `index(0, 0, k)`.
  - **`Grid.h` was reformatted.** The committed P1.1 file was not clang-format clean, and running `clang-format -i` on it (the CLAUDE.md rule for touched files) reflowed 18 existing lines: `template <class T> class` on one line, `{}` bodies, wrapped long lines. This is layout only, with no token changes besides `sliceZ`. `git diff -w` still shows it, because line breaks moved.
- **Files changed:**
  - New: `src/core/GridGeometry.h`, `src/core/Voxelize.h`, `src/core/Voxelize.cpp`, `tests/core/test_voxelize.cpp`.
  - `src/core/Grid.h`: `sliceZ`, plus the reformatting above.
  - `CMakeLists.txt`: `Voxelize.cpp` added to core, `test_voxelize.cpp` added to the tests.
  - Docs: `docs/architecture.md` (Grid geometry and voxelization), `CLAUDE.md`, `docs/PLAN.md` (tracker), this note.
- **Tests run, with real numbers** (`cmake --preset <p>`, `cmake --build --preset <p>`, `ctest --preset <p> --output-on-failure`, then `morphogen_tests --test-suite=gate_p2`):
  - **`windows-msvc-debug`:** build exit 0, no warnings. ctest 4/4 passed. gate_p2: `test cases: 22 | 22 passed`, `assertions: 223 | 223 passed`.
  - **`ci-windows`** (`/WX`): 4/4 passed, with 22 cases and 223 assertions.
  - **`windows-msvc-release`:** 4/4 passed, with 22 cases and 223 assertions.
  - **The half-cell bug is caught.** With the 2D `cellCenter` changed to sample corners (`i + 0.0f`), the exact center values, the cell-by-cell placement of a rect and the material counts all failed. Restored, all 22 cases pass.
  - **Coverage:**
    - exact cell centers in 2D and 3D (dx 0.25 and 0.5, non-zero origins);
    - `validate` rejecting sizes below 1, `dx` ≤ 0, NaN and infinity, and a non-finite origin, and `voxelize` and `sampleDistance` refusing a bad geometry;
    - a 2D rect and a one-cell rect placed cell by cell, y up, with exact counts 25/6/1;
    - a 3D box in exactly its 6 cells;
    - `sampleDistance` equal to `scene.distance` at every center, and the sign of the sampled distance agreeing with the mask;
    - 2D voxelization equal to the 3D `nz = 1` slab, cell for cell in both material and distance, with equal counts;
    - `sliceZ` on an index-coded `Grid3D<int>`, including the first and last layers and a bad `k`.
- **Known limitations:**
  - **Single-threaded.** One scene evaluation per cell. P2.5 measures the time on 128³ grids.
  - **Only the cell center counts.** A shape thinner than a cell can fall between centers and vanish. That is what `minFeatureCells` (P2.4) and the later `FEATURE_TOO_THIN` validator are for.
  - **Linux untested** until the next CI push.
- **How to change each decision later:**
  - **Threads:** parallelize the outer loop of `sampleCells`. Each cell is independent, and the output index is `index(i, j, k)`.
  - **Anti-aliased volume fractions** (several samples per cell): a new sampler, keeping `voxelize` as the exact center rule that the solvers expect.
  - **A different origin convention:** only `cellCenter`. The P2.3 center tests and the P2.5 exact box test will fail until they are updated on purpose.

### P2.4 Feature check
- **Deviations from the proposal, and why:**
  - **`limit` has no upper bound of 255.** The proposal planned saturating byte counters, hence "1 <= limit <= 255". The run counters ended up as plain `int` locals, and only the 0/1 cell flags are stored as bytes, so the cap had no reason left. Only `limit < 1` throws. A large `limit` does not cost extra once `w` exceeds the material's real thickness or any grid side, because the search stops at the first `w` that fails.
  - **The temporary buffers are `std::vector<std::uint8_t>`, not `Grid`s.** The passes work on one flat array for 2D and 3D alike, through a private `Extent {n[3], axes}`: 2D uses axes x and y with `n[2] = 1`, and 3D uses all three. A helper, `forEachLine(extent, axis, op)`, visits every grid line along one axis using its stride (1, `nx` or `nx·ny`). This is one implementation for both dimensions instead of two. The struct is called `Extent` because `Shape` is already the primitive enum.
  - **How one `w` is tested:**
    1. **Erode** along each axis in turn. Walking a line backwards with a run counter, a cell stays 1 if the `w` cells from it onward are all 1. After all axes, a 1 marks the low corner of an all-material `w`-block.
    2. **Dilate** along each axis. Walking forwards, a corner keeps the next `w` cells set. The result is every cell inside some such block.
    3. **Compare** with the original material cells. If every material cell is still set, `w` passes.

    Both line passes are in place. Each cell is read before it is overwritten, and the counter only carries information from cells already read.
  - **More tests than listed:**
    - a two-wide diagonal staircase (gives 1, since it is about 1.4 cells across);
    - a one-cell bump on a block (gives 1, the documented limitation, now pinned by a test);
    - two features where the thinner one decides;
    - a block filling the whole grid (limited by the grid side);
    - `limit` values of 3 and 30;
    - a 3D rod with a one-cell spoke.
- **Files changed:**
  - New: `src/core/FeatureCheck.h`, `src/core/FeatureCheck.cpp`, `tests/core/test_feature_check.cpp`.
  - `CMakeLists.txt`: `FeatureCheck.cpp` added to core, `test_feature_check.cpp` added to the tests.
  - Docs: `docs/architecture.md` (Feature size), `CLAUDE.md`, `docs/PLAN.md` (tracker), this note.
- **Tests run, with real numbers** (`cmake --preset <p>`, `cmake --build --preset <p>`, `ctest --preset <p> --output-on-failure`, then `morphogen_tests --test-suite=gate_p2`):
  - **`windows-msvc-debug`:** build exit 0, no warnings. ctest 4/4 passed. gate_p2: `test cases: 30 | 30 passed`, `assertions: 244 | 244 passed`.
  - **`ci-windows`** (`/WX`): 4/4 passed, with 30 cases and 244 assertions.
  - **`windows-msvc-release`:** 4/4 passed, with 30 cases and 244 assertions.
  - **An off-by-one is caught.** With the dilation covering one cell too few (`remaining = w - 1`), six checks failed, among them the 2-wide fin, the 3×3 block and the full-grid case. Restored, all pass.
  - **Every expected value is exact:**
    - a 1-wide fin gives 1, a 2-wide fin gives 2, and a 3×3 block gives 3;
    - a 20×20 block gives 8 by default, 3 with `limit = 3` and 20 with `limit = 30`;
    - a full 5×7 grid gives 5;
    - an L shape with 2-wide arms gives 2, and a 1-wide or 2-wide diagonal gives 1;
    - a block plus a 2-wide bar gives 2, and a block with a one-cell bump gives 1;
    - a one-cell gap of material 0 gives 1, and the 6-wide blocks beside it give 6;
    - an absent material gives `nullopt` in 2D and 3D;
    - 3D: plates of 1 and 2 cells give 1 and 2, a 4-cube gives 4, and a rod with a one-cell spoke gives 1;
    - `limit = 0` throws.
- **Known limitations:**
  - **A single-cell bump gives 1** (decision 8, now pinned by a test).
  - **The answer is a minimum.** It does not say where the thin part is. A validator that wants to point at it would need the set of cells that fail, which `openingKeepsAll` already computes internally.
  - **Blocks must fit inside the grid.** Material touching the grid edge is measured only by what lies inside the grid.
  - **Linux untested** until the next CI push.
- **How to change each decision later:**
  - **Reporting where the thin cells are:** return the failing cells (`inside && !work`) for the first failing `w`.
  - **A rounder probe**, a disk or ball instead of a square, to stop flagging staircase bumps: replace the separable box passes with a distance transform. That is more code, and the result is no longer exact in whole cells.

### P2.5 Tests
- **Deviations from the proposal, and why:**
  - **The eight centers are the prototype's own**, copied as literals from the Python `random.seed(1)` draws used to set the tolerances. The C++ numbers can therefore be compared one to one with the table in Section 2.6, and they match to 2–3 significant figures.
  - **The hole is checked with a 2D shell bound**, the same argument with `h = (√2/2)·dx`, instead of an exact count. A hand count of the cells inside a circle would just repeat the code under test.
  - **All 8 z-layers of the slice are checked for identical counts**, because the box, hole and fin span the whole slab. A z-ordering bug in `voxelize` or `sliceZ` would show up there.
  - **No `slow` label.** `gate_p2` takes 9.4 s in Debug and 1.15 s in Release and `ci-windows`. Labels apply per ctest entry, so `slow` would mark the whole gate. Moving the volume study into its own `gate_p2_slow` entry is your call (see below).
- **Files changed:**
  - New: `tests/core/test_voxel_volume.cpp`, `tests/core/test_scene_slice.cpp`, `docs/validation.md`.
  - `CMakeLists.txt`: the two test files, and `MORPHOGEN_TEST_OUTPUT_DIR="${PROJECT_BINARY_DIR}/test_output"` on `morphogen_tests`.
  - Docs: `CLAUDE.md`, `docs/PLAN.md` (tracker), this note.
- **Tests run, with real numbers** (`cmake --preset <p>`, `cmake --build --preset <p>`, `ctest --preset <p> --output-on-failure`, then `morphogen_tests --test-suite=gate_p2 -s`):
  - **`windows-msvc-debug`:** build exit 0, no warnings. ctest 4/4 passed (`gate_p2` 9.38 s). gate_p2: `test cases: 35 | 35 passed`, `assertions: 354 | 354 passed`.
  - **`ci-windows`** (`/WX`): 4/4 passed (`gate_p2` 1.15 s), with 35 cases and 354 assertions.
  - **`windows-msvc-release`:** 4/4 passed (`gate_p2` 1.15 s), with 35 cases and 354 assertions.
  - **Volume study, identical in all three builds:**

    | n | sphere mean | sphere max | cylinder mean | cylinder max |
    |---|---|---|---|---|
    | 16 | 4.18e-3 | 1.03e-2 | 2.16e-2 | 4.67e-2 |
    | 32 | 1.48e-3 | 3.77e-3 | 4.32e-3 | 1.20e-2 |
    | 64 | 3.26e-4 | 7.83e-4 | 1.59e-3 | 3.35e-3 |
    | 128 | 9.49e-5 | 2.47e-4 | 8.89e-4 | 1.40e-3 |

    The mean error fell 44× (sphere) and 24× (cylinder) from 16 to 128, against the required 8×. The worst error at 128 was 2.47e-4 (bound 1e-3) and 1.40e-3 (bound 5e-3). The shell bound held at every n and every center. The table is recorded in `docs/validation.md`.
  - **Exact tests:** the aligned box gives `(n/2)·(3n/4)·(n/8)` cells in 3D and `(n/2)·(3n/4)` in 2D at all four n. A box whose faces pass through cell centers gives 27 cells (3 per axis), and its distance at a face center is exactly 0.
  - **Scene slice:**
    - the hole, box, outside and fin cells are all as predicted, and the fin covers exactly 28 cells;
    - the hole area is within the 2D shell bound;
    - all 8 layers are identical;
    - `minFeatureCells` gives 1 for the fin and **5** for the box with its hole (required ≥ 4).
  - **Corner sampling is caught.** With the 3D `cellCenter` sampling corners in x, the exact box test failed at all four n and the tie test failed (27 cells expected). The sphere and cylinder tests would not catch it, as `docs/validation.md` explains. Restored, all pass.
  - **PNGs, viewed by me:** `build/<preset>/test_output/gate_p2_materials.png` (512×384) shows the box on the left, the round hole toward its upper left, and the one-cell fin on the right rising above the box's top edge. `gate_p2_distance.png` is blue inside the solid and red outside, with a red peak at the hole's center and the fin as a pale stripe (distance about 0). The rasterized hole shows single-cell steps on its edge, which is expected at r = 6.4 cells. **Your eyeball check is still owed for the gate.**
- **Known limitations:**
  - **Debug runtime.** About 9 s of `gate_p2`, almost all of it the 33 million evaluations of the 128³ study.
  - **The PNGs are not compared to anything.** They exist for your eye, and the numbers are pinned by the pixel and count checks.
  - **Linux untested** until the next CI push. The volume numbers there should match to float rounding. The exact-count tests must match exactly.
- **How to change each decision later:**
  - **Splitting off the slow study:** a second ctest entry, `add_test(NAME gate_p2_volume COMMAND morphogen_tests --test-suite=gate_p2 --test-case="sphere and cylinder*")` with `LABELS "gate_p2;slow"`, and the main `gate_p2` entry excluding that case with `--test-case-exclude`.
  - **New shapes:** add a row to the volume study, with the same three kinds of bound, and a new entry in `docs/validation.md`.

## 5. Change log
- 2026-12-05: proposal written (Sections 1 and 2).
- 2026-12-05: decisions 1 to 10 accepted.
- 2026-12-05: P2.1 landed (Primitive, exact distances, builders, gate_p2 registered). MSVC does not flag a missing `case` without `/w44062` (see As built).
- 2026-12-05: P2.2 landed (SdfSample, evaluatePrimitives fold, Scene class, invariant and distance-change tests).
- 2026-12-05: P2.3 landed (GridGeometry, voxelize, sampleDistance, countMaterials, sliceZ). Grid.h reformatted by clang-format.
- 2026-12-05: P2.4 landed (minFeatureCells by separable opening). The 255 cap on `limit` was dropped (see As built).
- 2026-12-05: P2.5 landed (exact box and tie tests, sphere and cylinder convergence, scene-slice PNGs, docs/validation.md). The C++ errors match the prototype. The eyeball check of the slice is pending.
