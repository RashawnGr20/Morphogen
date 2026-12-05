# Design note: P01 Fields and PNG debug output

Status: confirmed (P1.1 to P1.4 built)
Tasks covered: P1.1 to P1.4

## 1. Goal in plain language
After this phase the engine can hold a 2D or 3D field of numbers (a grid) and save any 2D field as a colored PNG you can open and look at. A CLI command writes a test picture: an "F" over a left-to-right gradient. If the picture is ever mirrored, upside down or rotated, the F shows it at a glance. This phase fixes the orientation convention (y points up in every image) once, with tests, before any geometry or physics depends on it.

## 2. Proposal (written BEFORE any code)

### 2.1 What will be built

New files. Every `.cpp` is added explicitly to its target in `CMakeLists.txt`.

| File | Task | Contents |
|---|---|---|
| `src/core/Grid.h` | P1.1 | `Grid2D<T>`, `Grid3D<T>` (header-only templates) |
| `src/core/Colormap.h`, `.cpp` | P1.2 | `Rgb8`, `Colormap` enum, `mapColor()`, the two lookup tables |
| `src/core/Image.h` | P1.2 | `ImageRgb8`, `ValueRange`, `colorize()` (template), `upscaleNearest()` |
| `src/core/Png.h`, `.cpp` | P1.2 | `encodePng()`, `writeFile()`, `writePng()`. The single TU that compiles stb_image_write |
| `src/core/DebugPattern.h`, `.cpp` | P1.3 | `makeDebugPattern()` returns the F-over-gradient grid |
| `src/core/Envelope.h`, `.cpp` | P1.3 | the Appendix B JSON envelope, moved out of `cli/main.cpp` (decision 10) |
| `src/cli/main.cpp` | P1.3 | command dispatch: `--version`, `debug-pattern` |
| `tests/core/test_grid.cpp`, `test_colormap.cpp`, `test_image_png.cpp` | P1.4 | `TEST_SUITE("gate_p1")` |
| `tests/data/debug_pattern.png` | P1.4 | golden image, committed after you eyeball it |
| `.gitattributes` | P1.4 | `*.png binary`, so git never converts line endings in PNGs |
| `docs/architecture.md` | P1.2 | a "Conventions" section: index order, y-up, image rows |

**`src/core/Grid.h`** (public header; bodies omitted):
```cpp
#pragma once
#include <cstddef>
#include <type_traits>
#include <vector>

namespace morphogen {

// Cell (i, j) of a Grid2D is column i (x, left to right) and row j (y, bottom to top).
// Storage is contiguous with x fastest: index(i, j) = i + nx * j.
template <class T>
class Grid2D
{
    static_assert(!std::is_same<T, bool>::value, "use std::uint8_t: std::vector<bool> is not contiguous");

  public:
    Grid2D(int nx, int ny, T initial = T{});      // throws std::invalid_argument if nx < 1 or ny < 1

    int nx() const;
    int ny() const;
    std::size_t size() const;                     // nx * ny

    std::size_t index(int i, int j) const;        // no check
    void coords(std::size_t n, int& i, int& j) const;  // inverse of index()

    T& at(int i, int j);                          // bounds-checked when MORPHOGEN_BOUNDS_CHECKS is on
    const T& at(int i, int j) const;

    void fill(T value);
    T minValue() const;
    T maxValue() const;

    T* data();                                    // nx * ny values, x fastest
    const T* data() const;

  private:
    int nx_;
    int ny_;
    std::vector<T> values_;
};

// Same rules in 3D: index(i, j, k) = i + nx * (j + ny * k).
template <class T>
class Grid3D
{
    // nx(), ny(), nz(), size(), index(i,j,k), coords(n,i,j,k), at(i,j,k), fill, minValue, maxValue, data()
};

}
```

**`src/core/Colormap.h`:**
```cpp
namespace morphogen {
struct Rgb8 { std::uint8_t r, g, b; };

enum class Colormap {
    Viridis,   // sequential, perceptually uniform (matplotlib)
    CoolWarm   // diverging, blue to grey to red (Moreland 2009)
};

// t in [0, 1]. Outside that range it is clamped. NaN maps to magenta (255, 0, 255).
Rgb8 mapColor(Colormap map, double t);
}
```

**`src/core/Image.h`:**
```cpp
namespace morphogen {
// Pixel rows are stored TOP row first, as image files expect. 3 bytes per pixel (R, G, B).
struct ImageRgb8 {
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> pixels;     // width * height * 3
    Rgb8 pixel(int x, int row) const;     // row 0 = top
};

struct ValueRange {
    double lo;
    double hi;                            // hi > lo, otherwise colorize throws
    template <class T> static ValueRange of(const Grid2D<T>& g);   // [minValue, maxValue]
};

// The y flip lives here and only here: grid cell (i, j) becomes pixel (x = i, row = ny - 1 - j).
template <class T>
ImageRgb8 colorize(const Grid2D<T>& grid, ValueRange range, Colormap map);

// Each pixel becomes a factor x factor block (for viewing tiny grids).
ImageRgb8 upscaleNearest(const ImageRgb8& image, int factor);
}
```

**`src/core/Png.h`:**
```cpp
namespace morphogen {
std::vector<std::uint8_t> encodePng(const ImageRgb8& image);          // in memory, deterministic
bool writeFile(const std::filesystem::path& path, const std::vector<std::uint8_t>& bytes);
// Plan name write_png(grid, path, range, colormap):
template <class T>
bool writePng(const Grid2D<T>& grid, const std::filesystem::path& path, ValueRange range,
              Colormap map, int upscale = 1);
}
```

**`src/core/DebugPattern.h`:**
```cpp
namespace morphogen {
// 32 x 24 cells (non-square on purpose: a transposed writer changes the image shape).
// Background: a gradient from 0.0 at the left edge to 0.6 at the right (i only).
// Glyph: an upright "F" of value 1.0 in the left half, built in y-up cell coordinates.
// Stem i in [6, 9), j in [4, 20); top bar j in [17, 20), i in [6, 20); middle bar j in [11, 14), i in [6, 16).
Grid2D<float> makeDebugPattern();
}
```

**CLI (P1.3):**
```
morphogen-cli debug-pattern --out file.png [--scale N]     (N default 16, giving 512 x 384 pixels)
```
- On success, prints `{"ok":true, "data":{"path":"...","width":512,"height":384,"bytes":...}, ...}` and exits 0.
- A missing `--out` gives `MISSING_ARGUMENT`. A bad `--scale` gives `INVALID_ARGUMENT`. A failed write gives `WRITE_FAILED`. All of these report `ok:false` and exit 0 (decision 9).

**CMake:**
- `morphogen_core` gains the new `.cpp` files and links `morphogen::stb` PRIVATE, plus `nlohmann_json` PUBLIC (decision 10).
- New option `MORPHOGEN_BOUNDS_CHECKS` (`AUTO` = on in Debug builds only), passed to every target as a PUBLIC compile definition of core. The CI presets set it `ON` (decision 3).
- New ctest entries:
  - `gate_p1` runs `morphogen_tests --test-suite=gate_p1`.
  - `gate_p1_cli` runs `morphogen-cli debug-pattern --out <build>/debug_pattern.png`, passing if stdout contains `"ok":true`.
  - Both carry `LABELS gate_p1`.
- The test target gets `MORPHOGEN_TEST_DATA_DIR="${PROJECT_SOURCE_DIR}/tests/data"` so tests can find the golden file in every build directory.

### 2.2 How the pieces fit
```
makeDebugPattern() ──► Grid2D<float> ──colorize(range, map)──► ImageRgb8 ──upscaleNearest──► ImageRgb8
   (core)               (Grid.h)      ▲ y-flip happens here     (top row first)                 │
                                      │ mapColor() per cell                                      ▼
                                   Colormap LUTs                                   encodePng() ─► bytes ─► writeFile()
                                                                                   (stb, in Png.cpp)          │
morphogen-cli debug-pattern ── calls the chain above, prints the Envelope JSON ◄────────────────────────────┘
tests ── same chain in memory: pixel checks on ImageRgb8, byte-compare of encodePng() with tests/data/debug_pattern.png
```
- **Ownership:** every object is a plain value. A `Grid2D` owns its `std::vector`, an `ImageRgb8` owns its pixel vector, and functions return new objects by value. There are no pointers to manage, no GPU and no host/device boundary.
- **stb is hidden:** stb_image_write is compiled in exactly one file, `Png.cpp`. No public header includes it, so the rest of the engine never sees stb's macros.

### 2.3 Why this design
- **Decision:** one flat `std::vector<T>` per grid, x fastest, with `index()` doing the arithmetic.
  **Reason:** this is the layout every later phase assumes. The voxelizer, the LBM solver and the GPU kernels all address cells by a single linear index, and one contiguous block can be copied to the GPU in one call. x fastest means a row of cells sits next to each other in memory, so sweeping i in the inner loop is cache-friendly.
  **Rejected alternative:** `vector<vector<T>>` (rows scattered in memory, impossible to copy to the GPU in one call); Eigen or Boost.MultiArray (new dependencies); `std::mdspan` (C++23, we are on C++17).
  **Cost:** callers must not assume j-fastest (Fortran or NumPy `[j][i]` habits). The convention is documented in the header and in `docs/architecture.md`.
- **Decision:** the y flip happens in exactly one function, `colorize()`. Everything before it is y-up, and the image after it is stored top row first.
  **Reason:** a mirrored plan is the most common visual bug in this kind of code (PLAN Section 7). With one flip point, "flip missing" and "flip applied twice" can each only happen in one place, and one tiny test pins it down (Section 2.6).
  **Rejected alternative:** storing grids top row first (a "y-down" field), which would mean flipping every time physics code thinks in y-up; flipping inside the PNG encoder, which would hide the flip from the in-memory pixel tests.
  **Cost:** anyone reading `ImageRgb8` directly must remember that row 0 is the top.
- **Decision:** a separate `ImageRgb8` stage, with the PNG encoded to an in-memory byte vector before it is written.
  **Reason:** tests can check pixels and compare encoded bytes without touching the disk, and P13 (the viewer texture) and P14 (CPU renders) reuse the same image type.
  **Rejected alternative:** `write_png` writing straight from the grid to a file with `stbi_write_png(path, ...)`. Orientation would then only be testable by decoding the file again, which needs a PNG reader we do not have.
  **Cost:** one extra copy of a small image. That is negligible for debug output.
- **Decision:** writing the file with `std::ofstream` and a `std::filesystem::path`, not with stb's own `fopen`.
  **Reason:** on Windows, stb's `fopen` mishandles non-ASCII paths (an accented user name, OneDrive folders). `std::filesystem::path` handles them correctly on both platforms.
  **Rejected alternative:** stb's file writer with `STBIW_WINDOWS_UTF8` (it works, but the in-memory path is needed for tests anyway).
  **Cost:** about ten lines of our own file-writing code.
- **Decision:** colormaps as `enum class Colormap` plus fixed lookup tables (256 sRGB entries), with linear interpolation between neighboring entries.
  **Reason:** viridis is the standard perceptually uniform sequential map. It has no false bands, it stays readable in grayscale, and it is safe for color-blind viewers. Moreland's cool-to-warm is a standard diverging map for signed fields such as pressure, so its neutral middle reads as zero. Table values are copied from the published sources and verified (Section 2.6).
  **Rejected alternative:** formula approximations of viridis (smaller, but not exactly viridis); jet/rainbow (invents edges that are not in the data); a virtual `IColormap` class (an enum is enough for two maps and is easy to pass from the CLI).
  **Cost:** about 512 lines of table data in `Colormap.cpp`.
- **Decision:** the golden test compares the encoded PNG bytes against a committed `tests/data/debug_pattern.png`, instead of storing only a hash (decision 7).
  **Reason:** the plan asks for a golden hash, but a committed file gives the same exactness and you can open it. "Regenerated deliberately and only after eyeballing it" then just means running `morphogen-cli debug-pattern --out tests/data/debug_pattern.png`, looking at it, and committing it. PLAN Section 6 allows exact comparison for this one trivial pattern, because it uses only `+`, `*`, `/` and table lookups. Those give identical IEEE results with MSVC and gcc on x64, and stb's deflate is its own deterministic code.
  **Rejected alternative:** a hash constant in the test (you cannot see what it encodes); comparing decoded pixels (needs a PNG decoder).
  **Cost:** a 5–10 KB binary file in the repo. If stb is ever bumped, the golden file must be regenerated and eyeballed again.

### 2.4 C++ concepts used here
- **Class templates (`template <class T> class Grid2D`)**: one source definition, and the compiler stamps out a separate class for each element type used: `Grid2D<float>` for the debug pattern, `Grid2D<std::uint8_t>` for the P2 material masks, `Grid2D<double>` for CPU reference fields. Template code must be visible wherever it is used, so `Grid.h` holds the full bodies (header-only). The rejected alternative is explicit instantiation in a `.cpp` for a fixed list of types, which is less flexible and gives the same speed.
- **`std::vector<T>` as storage**: the vector owns the cells and frees them automatically, and its memory is guaranteed contiguous, so `data()` hands out one block (for `memcpy` to a GPU later). Because the vector already knows how to copy, move and destroy itself, `Grid2D` writes none of those functions (the "rule of zero"). Copying a grid copies its cells, and moving it (for example returning it from `makeDebugPattern()`) just hands over the buffer.
- **`static_assert(!std::is_same<T, bool>::value, ...)`**: `std::vector<bool>` is a special case that packs bits, so it has no real `bool*` and `data()` would not compile in a confusing way. The assertion turns `Grid2D<bool>` into a clear compile error that says to use `std::uint8_t`.
- **`int` coordinates and `std::size_t` linear index**: `i, j, k` are `int`, so neighbor arithmetic such as `i - 1` at the edge can go negative and be caught, instead of wrapping to a huge unsigned number. The linear index is `std::size_t`, the type the vector uses, so a 3D grid larger than 2^31 cells still indexes correctly. `index()` converts before multiplying, so `nx * ny * nz` never overflows `int`.
- **`at()` with `#if MORPHOGEN_BOUNDS_CHECKS` and `throw std::out_of_range`**: when the macro is 1, `at()` checks each coordinate and throws an exception whose message names the bad index and the grid size. When it is 0, the check is compiled away entirely and costs nothing in Release. Because the template lives in a header, every `.cpp` must see the same macro value, otherwise two copies of `at()` would differ (an ODR violation). CMake therefore sets it once, as a PUBLIC definition on `morphogen_core`. The rejected alternative is `assert()`, which aborts the process, so doctest could not test that the check fires.
- **`enum class Colormap`**: a scoped enumeration, written `Colormap::Viridis`. It does not convert to `int` silently and its names do not leak into the namespace. The CLI can later map strings to it.
- **`static constexpr` lookup tables in an anonymous namespace (`Colormap.cpp`)**: the 256×3 byte tables are built into the program as read-only data at compile time, with no startup cost. The anonymous namespace makes them invisible outside `Colormap.cpp`, so only `mapColor()` can reach them.
- **`std::uint8_t` and explicit rounding**: color channels are exactly 8-bit unsigned values. Interpolated colors are rounded with `std::lround`, which rounds halves away from zero, then clamped to 0–255, so MSVC and gcc produce the same bytes. That is required for the exact golden comparison.
- **`std::isnan`**: detects NaN cells, which otherwise compare false with everything and would fall through the clamping silently. They get magenta, a color neither map contains, so bad values stand out in the image.
- **Function templates in headers (`colorize<T>`, `writePng<T>`)**: they work for any grid element type. The non-template parts (`mapColor`, `encodePng`) live in `.cpp` files, so stb and the tables are compiled once.
- **`stbi_write_png_to_func` with a captureless lambda**: stb is a C library and can only call back through a plain function pointer plus a `void*` context. A lambda with no captures converts to such a function pointer. We pass our `std::vector<std::uint8_t>*` as the `void*`, and the lambda casts it back and appends the bytes. This is how the PNG ends up in memory instead of a file.
- **`#define STB_IMAGE_WRITE_IMPLEMENTATION` in exactly one `.cpp`**: stb headers contain both declarations and the full implementation. The implementation is only emitted where this macro is defined, so defining it in two files would give duplicate-symbol link errors, and in none would give missing symbols.
- **`std::filesystem::path` and `std::ofstream(path, std::ios::binary)`**: a path type that stores Windows paths as wide characters, so non-ASCII folders work. `std::ios::binary` stops Windows from converting `\n` bytes inside the PNG to `\r\n`, which would corrupt it.
- **Returning objects by value (`ImageRgb8 colorize(...)`, `Grid2D<float> makeDebugPattern()`)**: the compiler builds the result directly in the caller's variable or moves the vector, so there is no deep copy. This is why functions can return images and grids freely.
- **`MORPHOGEN_TEST_DATA_DIR` compile definition**: CMake bakes the absolute path of `tests/data` into the test binary as a string literal, so the test finds its golden file no matter which build directory or working directory ctest uses.

### 2.5 Decisions for you
| # | Question | Recommended default | Cheap now, costly later? |
|---|----------|--------------------|--------------------------|
| 1 | Function naming: the plan writes `write_png`, `min_feature_cells`; our code so far is camelCase (`fromRGB255`, `shouldClose`) | camelCase for functions and members (`writePng`), PascalCase for types. Plan names map one-to-one and are noted in comments | **Yes**: renaming the public API later touches every caller |
| 2 | Index types | `int` coordinates, `std::size_t` linear index | **Yes**: it is the shape of every solver loop |
| 3 | Bounds checks: when, and what happens | Throw `std::out_of_range` from `at()` when `MORPHOGEN_BOUNDS_CHECKS` is on: `AUTO` means Debug only, and the CI presets force it `ON` so CI actually exercises it. Unchecked `operator()` is not added until a profiler asks for it | Medium |
| 4 | Physical spacing (`dx`, origin) inside `Grid`? | No. Grids are pure index containers, and geometry comes in P2 as a separate small struct that travels with the grid | **Yes**: mixing them later changes every constructor |
| 5 | `min()`/`max()` names | `minValue()`/`maxValue()`. `<windows.h>` defines `min` and `max` macros that break any member called `min` (GLFW can pull it in on Windows) | Cheap |
| 6 | Colormaps | Viridis (matplotlib, CC0) and Moreland smooth cool-warm, 256-entry tables, linear interpolation, clamp outside [0,1], NaN shown as magenta | Cheap |
| 7 | Golden test form | Committed `tests/data/debug_pattern.png`, compared byte for byte (plus `.gitattributes` marking PNG as binary) | Cheap |
| 8 | Pattern size and output scale | 32×24 cells, CLI upscale ×16 to 512×384 px. The golden file is the CLI default output | Cheap |
| 9 | CLI behavior on errors | Envelope errors `MISSING_ARGUMENT`, `INVALID_ARGUMENT`, `WRITE_FAILED`, all exit 0 (Appendix B: nonzero only if the engine itself fails) | Medium: it sets the pattern every later command follows |
| 10 | Envelope cleanup, resolving the two `/explain` items | Move the envelope to `core/Envelope.{h,cpp}` (core links nlohmann_json PUBLIC). Errors with no location get `"path": null`: the key is always present and `""` keeps its JSON Pointer meaning "whole document". CLI-only helpers go in `namespace morphogen::cli` | **Yes**: the envelope is the frozen API the agent reads |
| 11 | Where conventions are documented | Header comments plus a "Conventions" section in `docs/architecture.md` (index order, y-up, image rows, colormap meaning) | Cheap |
| 12 | Image format | 8-bit RGB, no alpha. RGBA arrives with the viewer texture in P13 if needed | Cheap |

### 2.6 How it will be tested
All tests go in `TEST_SUITE("gate_p1")`. `ctest -L gate_p1` runs the doctest suite plus the CLI smoke test. Every check is exact unless noted.

**Grids (P1.1, P1.4):**
- **Index round trip.** On a deliberately non-cubic 3×4×5 grid, every `(i,j,k)` goes through `index()` and back through `coords()`, and the result must equal the input. The same is done exhaustively in 2D on a 3×4 grid. Every linear index from 0 to size−1 is hit exactly once.
- **Layout pinned.** `index(1,0,0)==1`, `index(0,1,0)==nx`, `index(0,0,1)==nx*ny`. This is the "x fastest" contract as numbers.
- **Construction and filling.** A new grid holds the initial value everywhere. `fill` overwrites every cell. `minValue`/`maxValue` find a planted minimum and maximum at the first, last and a middle cell.
- **Bounds checks.** When `MORPHOGEN_BOUNDS_CHECKS` is on, `at(-1,0)`, `at(nx,0)`, `at(0,ny)` and `at(0,0,nz)` throw `std::out_of_range`. The CI presets turn checks on, so this runs in CI.
- **Bad sizes.** A zero or negative size throws `std::invalid_argument`.

**Colormaps (P1.2, P1.4):**
- **Endpoints.** `mapColor(m, 0.0)` equals the first table entry and `mapColor(m, 1.0)` the last, exactly. The first and last viridis entries are compared with the values in matplotlib's source.
- **Viridis is perceptually ordered.** The relative luminance of the 256 entries strictly increases. This catches a transcription error in the table: a swapped or mistyped row breaks the order.
- **CoolWarm is diverging.** `t=0` is blue (b > r) and `t=1` is red (r > b). `t=0.5` is near-neutral (|r−g| and |g−b| ≤ 3). Luminance rises from both ends to the middle.
- **Edge values.** Out-of-range `t` (−1, 2) clamps to the endpoints, and NaN gives magenta.
- **Source verification.** Table values are copied from the source files at implementation time (matplotlib `_cm_listed.py` for viridis; Moreland's published 256-entry byte table for cool-warm). The source URL and commit or version are recorded in `Colormap.cpp`. If a source is unreachable, I stop and ask you (PLAN working agreement).

**Orientation (the main point of this phase):**
- **Tiny flip test.** A 3×2 grid is zero everywhere except cell `(1,0)` (column 1, bottom row) set to 1. After `colorize`, the image must be 3 wide and 2 tall, pixel `(x=1,row=1)` (bottom) must be the hot color, and every other pixel the cold color.
- **What it catches.** A missing flip puts the hot pixel in row 0. A transpose makes the image 2×3. A double flip (flip in `colorize` and again elsewhere) cannot occur, because nothing else flips. A second test also checks `upscaleNearest` keeps this.
- **The F.** In `colorize(makeDebugPattern())` at scale 1, the pixel at the stem's top-left cell is F-colored and lies in the top half of the image. The top bar extends to the right of the stem. The bottom-left corner pixel shows the gradient's minimum color. Upright and not mirrored are thereby checked in numbers as well as by eye.

**Golden image (P1.4):**
- **Byte comparison.** `encodePng(upscaleNearest(colorize(makeDebugPattern(), {0,1}, Viridis), 16))` must equal the bytes of `tests/data/debug_pattern.png`. The same comparison runs on both CI platforms, which is a real check that the bytes are deterministic across MSVC and gcc. If they differ, I will report it and propose switching this one test to decoded pixels; I will not loosen anything silently.
- **How the golden file is born.** I generate it, you open it and confirm that the F is upright and unmirrored, and only then is it committed. The test fails with a clear message if the file is missing.

**CLI (P1.3):**
- **`gate_p1_cli`.** It writes the pattern into the build folder and passes on `"ok":true`.
- **Manual check.** I run `morphogen-cli debug-pattern` without `--out` and with `--scale 0`, and show the `MISSING_ARGUMENT` and `INVALID_ARGUMENT` outputs.

**Gate:**
- `gate_p1` passes on Windows locally and on both CI platforms.
- `gate_p0` still passes.
- You confirm the F by eye.

## 3. Your decisions (filled in after review)
| # | Decision | Notes |
|---|----------|-------|
| 1 | Accepted: camelCase functions and members, PascalCase types | 2026-12-03, by you, in Section 3 |
| 2 | Accepted: `int` coordinates, `std::size_t` linear index | 2026-12-03, by you, in Section 3 |
| 3 | Accepted: `at()` throws `std::out_of_range` when `MORPHOGEN_BOUNDS_CHECKS` is on (AUTO = Debug, ON in CI presets) | 2026-12-03, by you, in Section 3 |
| 4 | Accepted: no `dx` or origin inside `Grid`; geometry is a separate struct in P2 | 2026-12-03, by you, in Section 3 |
| 5 | Accepted: `minValue()`/`maxValue()` | 2026-12-03, by you, through the question in chat (accept 5 to 12 as recommended) |
| 6 | Accepted: viridis + Moreland cool-warm, 256-entry tables, linear interpolation, clamp, NaN magenta | 2026-12-03, by you, through the question in chat (accept 5 to 12 as recommended) |
| 7 | Accepted: committed `tests/data/debug_pattern.png`, byte comparison, `.gitattributes` binary | 2026-12-03, by you, through the question in chat (accept 5 to 12 as recommended) |
| 8 | Accepted: 32x24 cells, CLI upscale x16 (512x384) | 2026-12-03, by you, through the question in chat (accept 5 to 12 as recommended) |
| 9 | Accepted: `MISSING_ARGUMENT` / `INVALID_ARGUMENT` / `WRITE_FAILED` in the envelope, exit 0 | 2026-12-03, by you, through the question in chat (accept 5 to 12 as recommended) |
| 10 | Accepted: envelope moves to `core/Envelope`, `"path": null` when no location, CLI helpers in `morphogen::cli` | 2026-12-03, by you, through the question in chat (accept 5 to 12 as recommended) |
| 11 | Accepted: header contents plus a Conventions section in `docs/architecture.md` | 2026-12-03, by you, through the question in chat (accept 5 to 12 as recommended) |
| 12 | Accepted: 8-bit RGB, no alpha | 2026-12-03, by you, through the question in chat (accept 5 to 12 as recommended) |

Standing instruction from 2026-12-03: code added to the project carries no comments. The comments shown in the Section 2.1 header sketches are explanations for this note only, and they are left out of the real files.

## 4. As built (written AFTER the tasks land)

### P1.1 Grids
- **Deviations from the proposal, and why:**
  - **No comments in the code** (your standing instruction). The conventions the header sketches stated as comments are recorded here instead:
    - `index(i,j) = i + nx*j` and `index(i,j,k) = i + nx*(j + ny*k)`;
    - `j` is y and increases upward;
    - `coords()` is the inverse of `index()`.
  - **Header guard default.** `Grid.h` falls back to `MORPHOGEN_BOUNDS_CHECKS 0` when the macro is not defined, so the header compiles outside our CMake (an editor's indexer, for example). Inside the build, `morphogen_core` always defines it: `$<IF:$<CONFIG:Debug>,1,0>` for `AUTO`, `1` for `ON`, `0` for `OFF`.
  - **Option validation.** The option rejects anything other than ON, OFF or AUTO at configure time. The configure status line now also prints `bounds checks <value>`.
  - **Silencing warnings.** `checkBounds` marks its parameters `[[maybe_unused]]` (C++17), so `/W4` does not warn about unused parameters when checks are compiled out. That attribute tells the compiler the unused parameter is intentional.
  - **Grid2D and Grid3D are two separate class templates** with parallel members, not one class templated on dimension. That is simpler to read, and the plan only ever needs 2D and 3D.
- **Files changed:**
  - New: `src/core/Grid.h`, `tests/core/test_grid.cpp`.
  - `CMakeLists.txt`: the option, the definition on core, the test source, and `gate_p1` ctest with its label.
  - `CMakePresets.json`: `MORPHOGEN_BOUNDS_CHECKS=ON` in both CI presets.
  - Docs: `CLAUDE.md`, `docs/dev-setup.md`, `docs/PLAN.md` (tracker), this note.
  - `docs/design/p00-build-foundation.md`: status set to gate passed, as promised.
- **Tests run, with real numbers** (`ctest --preset <p> --output-on-failure`, then `morphogen_tests --test-suite=gate_p1`):
  - **`windows-msvc-debug`:** `MORPHOGEN_BOUNDS_CHECKS=1`, build exit 0, 0 warnings. ctest `gate_p0` and `gate_p1` passed, 2/2. gate_p1: `test cases: 10 | 10 passed`, `assertions: 458 | 458 passed`.
  - **`ci-windows`:** `MORPHOGEN_BOUNDS_CHECKS=1`, Release with `/WX`, build exit 0. 2/2 passed, with 10 cases and 458 assertions.
  - **`windows-msvc-release`:** `MORPHOGEN_BOUNDS_CHECKS=0`, build exit 0. 2/2 passed, with 9 cases and 448 assertions. The bounds-check case is compiled out, as designed.
  - **Coverage:**
    - exhaustive index round trip on 3×4 (2D) and 3×4×5 (3D), with every linear index hit exactly once;
    - layout pinned with exact numbers (`index(2,3,4) == 59` on 3×4×5);
    - `at()` and `data()[index()]` agree;
    - initial value, `fill`, and min/max planted at the first, last and middle cells;
    - deep copy;
    - sizes below 1 throw;
    - every out-of-range side throws `std::out_of_range` when checks are on.
- **Known limitations:**
  - **NaN in min/max.** `minValue`/`maxValue` use `std::min_element`/`max_element`, so a NaN cell gives an order-dependent result. The colorizer (P1.2) treats NaN separately, but callers of min/max on float fields must not rely on them with NaNs present.
  - **No unchecked accessor.** There is no `operator()` (decision 3: add it only when profiling asks for it).
  - **Linux untested.** CI will build it on the next push.
- **How to change each decision later:**
  - **Index types:** change `int` and `std::size_t` in `Grid.h` and every loop that uses them. That cost grows with each phase.
  - **Bounds-check mechanism:** `checkBounds` is the only place it lives.
  - **Adding geometry (P2):** add a separate struct, without touching `Grid`.

### P1.2 Colormaps and PNG
- **Deviations from the proposal, and why:**
  - **Luminance test sampled every 4th entry (your call to keep or change).** Section 2.6 promised that viridis luminance "strictly increases" over all 256 entries. Run on the real tables after rounding to bytes, that is false, and not because of a transcription error:
    - viridis entries 112 and 113 are the same color `(38,130,142)`, and so are 129 and 130 `(32,146,140)`;
    - entries 94→95 and 145→146 dip by about 0.0002 in relative luminance (viridis is uniform in CAM02-UCS lightness, not in sRGB luminance, and 8-bit rounding adds noise of the same size);
    - cool-warm rises strictly up to entry 127, but has 8 tiny upticks on its falling half (for example 128→129).

    The test therefore compares entries 4 apart (0, 4, ..., 252, then 255; for cool-warm 0 to 127 rising and 128 to 255 falling), which is strict on both tables. To still catch transcription errors, it also pins five exact entries per map (0, 64, 128, 192, 255) to the source values, and checks that `mapColor` at every table position returns that entry exactly. If you prefer the original wording, the alternative is to store viridis as the source floats and test luminance on those. I did not make that switch, because decision 6 says byte tables.
  - **Viridis floats converted with rounding**, `floor(v * 255 + 0.5)`. matplotlib's own `bytes=True` path truncates instead. Rounding is what the commonly published byte values use (the last entry is `#FDE725` = `(253, 231, 37)`; truncation would give 36 for blue).
  - **Source records live in `docs/architecture.md`, not in a comment in `Colormap.cpp`** (no-comments instruction): URL, version and SHA256 of each downloaded source file.
  - **`colormapTable(map)` and `kColormapSize` are public.** The tests read the raw entries through them. `kNanColor` is public too, so the NaN color is named once.
  - **`Rgb8` has `==` and `!=`**, which the tests and the image code compare with.
  - **`upscaleNearest` and `ImageRgb8::pixel` are inline in `Image.h`**, as the file table planned. There is no `Image.cpp`. `upscaleNearest` throws `std::invalid_argument` for a factor below 1.
  - **`encodePng` validates its input.** It throws `std::invalid_argument` for an empty image or a pixel buffer whose size is not `width * height * 3`, and `std::runtime_error` if stb fails.
  - **`STBI_WRITE_NO_STDIO`** is defined before including stb, so stb's `fopen` code (and MSVC's deprecation warnings for it) is not compiled at all.
  - **The core tests for this task landed now**, in `tests/core/test_colormap.cpp` and `tests/core/test_image_png.cpp`, instead of all waiting for P1.4. P1.4 keeps the F-pattern checks and the golden PNG, which need P1.3's `makeDebugPattern()`.
  - **`nlohmann_json` is not linked to core yet.** It is needed for `Envelope` in P1.3.
- **Files changed:**
  - New: `src/core/Colormap.h`, `src/core/Colormap.cpp`, `src/core/Image.h`, `src/core/Png.h`, `src/core/Png.cpp`, `tests/core/test_colormap.cpp`, `tests/core/test_image_png.cpp`.
  - `CMakeLists.txt`: the two `.cpp` files added to core, `morphogen::stb` linked PRIVATE to core, the two test files added.
  - Docs: `docs/architecture.md` (the Conventions section, decision 11), `third_party/README.md` (names `Png.cpp`), `CLAUDE.md`, `docs/PLAN.md` (tracker), this note.
- **How the tables were made.** I downloaded both source files and generated the C++ arrays with a script, so no value was typed by hand. Spot checks against the source:
  - viridis row 0 `[0.267004, 0.004874, 0.329415]` → `(68, 1, 84)`; row 64 `[0.229739, 0.322361, 0.545706]` → `(59, 82, 139)`; row 255 `[0.993248, 0.906157, 0.143936]` → `(253, 231, 37)`;
  - cool-warm rows 0, 128 and 255 are `59,76,192`, `221,220,220` and `180,4,38` in the CSV.
- **Tests run, with real numbers** (`cmake --preset`, `cmake --build --preset`, `ctest --preset <p> --output-on-failure`, then `morphogen_tests --test-suite=gate_p1`):
  - **`windows-msvc-debug`:** build exit 0, no warnings. ctest `gate_p0` and `gate_p1` passed, 2/2. gate_p1: `test cases: 25 | 25 passed | 0 failed | 10 skipped`, `assertions: 1264 | 1264 passed`. (The 10 skipped are the gate_p0 cases, filtered out by `--test-suite`.)
  - **`ci-windows`** (`/WX`, bounds checks ON): build exit 0. 2/2 passed, with 25 cases and 1264 assertions.
  - **`windows-msvc-release`** (bounds checks off): build exit 0. 2/2 passed, with 24 cases and 1254 assertions.
  - **Coverage:**
    - five pinned source entries per map, and an exact hit at all 256 positions of both maps;
    - luminance order (sampled, see above) and the cool-warm diverging shape;
    - halfway interpolation and its rounding;
    - clamping at −1, 2 and ±infinity, and NaN as magenta;
    - the 3×2 flip test: only pixel `(x=1, row=1)` is hot;
    - `upscaleNearest` keeps the flip and builds exact blocks;
    - range ends, a NaN cell, `ValueRange::of`, and an empty or reversed range throwing;
    - the PNG signature, IHDR size, bit depth and color type, and identical bytes across two encodes;
    - bad image buffers rejected;
    - `writePng` round-tripping through a temp file byte for byte;
    - `writeFile` returning false for a missing directory.
- **Known limitations:**
  - **Linux untested.** The gcc build and the cross-compiler byte determinism run on the next CI push.
  - **The NaN check only applies to floating-point grids.** Integer grids cannot hold NaN.
  - **A constant grid needs an explicit range.** `ValueRange::of` on it gives `lo == hi`, which `colorize` rejects. The caller must pass a range.
- **How to change each decision later:**
  - **A new colormap:** add an enum value and a table in `Colormap.cpp`, and a case in `colormapTable`.
  - **Alpha (P13):** add an `ImageRgba8` next to `ImageRgb8`. `encodePng` passes `comp = 4` for it.
  - **Moving the flip:** don't. If you must, `colorize` is its only home, and the 3×2 test will tell you.

### P1.3 Test pattern
- **Deviations from the proposal, and why:**
  - **`--scale` is capped at 64.** The note only said "a bad `--scale` gives `INVALID_ARGUMENT`". Without a cap, `width * factor` in `upscaleNearest` can overflow `int` for absurd values (the P1.2 explain flagged this). 64 gives 2048×1536, far more than a debug view needs. Values outside 1 to 64 and non-numbers such as `abc` or `3x` give `INVALID_ARGUMENT`.
  - **`INTERNAL_ERROR` and exit 1.** `main` catches any exception the engine throws and still prints a valid envelope, with code `INTERNAL_ERROR`, plus one line on stderr, then exits 1. This is Appendix B's "nonzero only for engine failures" made concrete. The note listed only the three argument errors.
  - **`MISSING_ARGUMENT` also covers a flag with no value.** For example, `--scale` as the last argument.
  - **Pattern sizes are public constants.** `kDebugPatternNx = 32` and `kDebugPatternNy = 24` are in `DebugPattern.h`, so P1.4's tests can use them instead of repeating the numbers.
  - **`kEnvelopeSchemaVersion = 1`** is a named constant in `Envelope.h`.
  - **`addError` takes an optional path.** It is `std::optional<std::string>`, defaulting to none, which writes `"path": null`. When a later phase has a location, `""` (whole document) and pointers such as `/rooms/2/width` are kept as given.
  - **The CLI handlers are ordinary functions in `namespace morphogen::cli`** (decision 10), not in an anonymous namespace as before. `run` dispatches to `runVersion` and `runDebugPattern`.
  - **The CLI builds the PNG with the four separate calls**, not `writePng`, because the success JSON reports the byte count and the image size.
  - **Envelope tests landed now** (`tests/core/test_envelope.cpp`: a fresh envelope, a null path, and kept pointer paths). The F pixel checks and the golden PNG stay in P1.4.
- **Files changed:**
  - New: `src/core/DebugPattern.h`, `src/core/DebugPattern.cpp`, `src/core/Envelope.h`, `src/core/Envelope.cpp`, `tests/core/test_envelope.cpp`.
  - `src/cli/main.cpp`: rewritten around the dispatcher.
  - `CMakeLists.txt`:
    - the two `.cpp` files added to core;
    - core links `nlohmann_json` PUBLIC, so the CLI's own link to it was removed;
    - the test file added;
    - the `gate_p1_cli` ctest, with `PASS_REGULAR_EXPRESSION "\"ok\":true"` and `LABELS gate_p1`, writing to `<build dir>/debug_pattern.png`.
  - Docs: `CLAUDE.md`, `docs/architecture.md` (Debug pattern and CLI envelope conventions), `docs/dev-setup.md` (targets table), `docs/PLAN.md` (tracker), this note.
- **Tests run, with real numbers:**
  - **`windows-msvc-debug`:** build exit 0, no warnings. ctest 3/3 passed (`gate_p0`, `gate_p1`, `gate_p1_cli`). gate_p1: `test cases: 28 | 28 passed`, `assertions: 1281 | 1281 passed`.
  - **`ci-windows`** (`/WX`): 3/3 passed, with 28 cases and 1281 assertions.
  - **`windows-msvc-release`:** 3/3 passed, with 27 cases and 1271 assertions.
  - **The PNG is identical in all three builds:** SHA256 `857b254350887395c4f9aaf4ca7b81ac0aa0bc39f07ddf15ae5a394402ce2d20`, 6368 bytes, 512×384, 8-bit RGB.
  - **Manual CLI runs** (each exits 0 and prints `ok:false` with `"path":null` unless noted):
    - `debug-pattern --out <file>` gives `ok:true`, width 512, height 384, bytes 6368;
    - no `--out` gives `MISSING_ARGUMENT`;
    - `--scale 0` and `--scale abc` give `INVALID_ARGUMENT`;
    - `--scale` with no value gives `MISSING_ARGUMENT`;
    - an `--out` into a missing folder gives `WRITE_FAILED`;
    - `--bogus` and an unknown command give `UNKNOWN_ARGUMENT`;
    - no arguments gives `NO_COMMAND`;
    - `--version` is unchanged.
  - **Viewed by me:** the F is upright, its bars point right, and the dark end of the gradient is on the left. Your own eyeball check comes with the golden file in P1.4.
- **Known limitations:**
  - **Non-ASCII output paths from the command line.** `--out` comes from `argv`, which on Windows is in the ANSI code page, so a path with characters outside it can arrive mangled before `std::filesystem::path` sees it. Fixing that needs `wmain` or `GetCommandLineW`. Paths passed in code are unaffected.
  - **Missing folders are not created.** `--out` into a folder that does not exist gives `WRITE_FAILED`.
  - **Linux untested** until the next CI push.
- **How to change each decision later:**
  - **Scale cap:** `kMaxScale` in `main.cpp`.
  - **New CLI commands:** add a `runX` function in `morphogen::cli` and a branch in `run`.
  - **Pattern shape:** the three `fillRect` calls. Changing them means regenerating and re-eyeballing the golden file (P1.4).

### P1.4 Tests
- **Deviations from the proposal, and why:**
  - **Most of the Section 2.6 tests landed earlier.** The index round trip, layout, bounds and colormap tests came with P1.1 and P1.2, and the envelope tests with P1.3. P1.4 added only what needed `makeDebugPattern()`: the F checks and the golden PNG.
  - **The F checks go beyond the three in Section 2.6.** The proposal asked for three things: the stem's top-left pixel is F-colored and in the top half, the top bar extends right, and the bottom-left pixel is the gradient minimum. The test also checks:
    - the pixels just past each bar end and just below the stem are not F-colored;
    - the mirrored position of the stem `(25, row 4)` is not F-colored.
  - **A grid-level test was added as well.** Every one of the 768 cells is checked: the 102 F cells are exactly 1.0, and the rest follow `0.6 * i / 31`, within a relative 1e-6 (`doctest::Approx`), because the code computes in `float`. This is a new check, not a loosened one.
  - **The golden test reports the first differing byte offset** when the bytes do not match, and states the regeneration command when the file is missing.
  - **The golden file was generated by the CLI**, not by the test, so it is exactly what a user gets from `morphogen-cli debug-pattern`.
- **Files changed:**
  - New: `tests/core/test_debug_pattern.cpp`, `tests/data/debug_pattern.png`, `.gitattributes` (`*.png binary`).
  - `CMakeLists.txt`: the test file added; `MORPHOGEN_TEST_DATA_DIR="${PROJECT_SOURCE_DIR}/tests/data"` defined PRIVATE on `morphogen_tests`.
  - Docs: `CLAUDE.md` (the test-data define, the golden file and how to regenerate it, the layout), `docs/PLAN.md` (tracker), this note.
- **The golden file:** `tests/data/debug_pattern.png`, 6368 bytes, 512×384, 8-bit RGB, SHA256 `857b254350887395c4f9aaf4ca7b81ac0aa0bc39f07ddf15ae5a394402ce2d20`, the same hash P1.3 recorded for all three builds.
- **Tests run, with real numbers** (`cmake --preset <p>`, `cmake --build --preset <p>`, `ctest --preset <p> --output-on-failure`, then `morphogen_tests --test-suite=gate_p1`):
  - **`windows-msvc-debug`:** build exit 0, no warnings. ctest 3/3 passed (`gate_p0`, `gate_p1`, `gate_p1_cli`). gate_p1: `test cases: 31 | 31 passed | 0 failed | 10 skipped`, `assertions: 2076 | 2076 passed`.
  - **`ci-windows`** (`/WX`, bounds checks ON): build exit 0. 3/3 passed, with 31 cases and 2076 assertions.
  - **`windows-msvc-release`** (bounds checks off): build exit 0. 3/3 passed, with 30 cases and 2066 assertions. The bounds-check case is compiled out, as before.
  - **The golden test fails when it should:**
    - with the file moved away, it stops with `golden file missing: ...` and the regeneration command;
    - with one bit flipped at byte 1000, it fails with `first differing byte at offset 1000`;
    - with the file restored, it passes again (hash re-checked).
  - **Viewed by me:** the F is upright, its bars point right, and the dark end of the gradient is on the left. **Your eyeball check is still owed** before you commit the golden file (Section 2.6, gate).
- **Known limitations:**
  - **Linux untested.** The real cross-compiler check is the gcc CI job comparing its encoded bytes with this MSVC-made file. If it differs, I report it and propose switching this one test to decoded pixels, as Section 2.6 says. No tolerance is loosened silently.
  - **Bumping stb invalidates the golden file.** It must then be regenerated and eyeballed again.
- **How to change each decision later:**
  - **A new golden file:** put it in `tests/data/` and read it through `MORPHOGEN_TEST_DATA_DIR`.
  - **Comparing pixels instead of bytes:** that needs a PNG decoder (for example `stb_image.h`) in the tests only. The pixel-level F checks already exist.

## 5. Change log
- 2026-12-03: proposal written (Sections 1 and 2).
- 2026-12-03: decisions 1 to 12 accepted. P1.1 landed (Grid2D and Grid3D, the MORPHOGEN_BOUNDS_CHECKS option, gate_p1 registered).
- 2026-12-04: P1.2 landed (Colormap, Image, Png, Conventions section). The luminance test is sampled every 4th entry, which deviates from Section 2.6 (see As built).
- 2026-12-04: P1.3 landed (DebugPattern, Envelope moved to core, `debug-pattern` CLI, `gate_p1_cli`).
- 2026-12-05: P1.4 landed (F checks, golden `tests/data/debug_pattern.png`, `.gitattributes`, `MORPHOGEN_TEST_DATA_DIR`). The golden file still needs your eyeball check before commit.
