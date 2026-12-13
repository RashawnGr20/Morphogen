# Architecture

## Conventions

These hold everywhere in the engine. Tests pin each one.

### Grid indexing
- A cell of `Grid2D` is `(i, j)`, and a cell of `Grid3D` is `(i, j, k)`. `i` is x (left to right), `j` is y (bottom to top), and `k` is z.
- Storage is one contiguous `std::vector<T>` with x fastest:
  - `index(i, j) = i + nx * j`;
  - `index(i, j, k) = i + nx * (j + ny * k)`.
- Coordinates are `int`. The linear index is `std::size_t`. `coords()` is the inverse of `index()`.

### y points up, image rows point down
- Every grid, field and later geometry is **y-up**: `j = 0` is the bottom row.
- An `ImageRgb8` stores its rows **top row first**, as image files do: `row = 0` is the top. Each pixel is 3 bytes, R G B.
- The flip happens in exactly one place, `colorize()` in `src/core/Image.h`. Grid cell `(i, j)` becomes pixel `(x = i, row = ny - 1 - j)`. Nothing else flips or transposes. If a picture comes out mirrored top to bottom, look there first. If it comes out rotated or with its width and height swapped, look for `i` and `j` exchanged.

### Colormaps
- `mapColor(map, t)` takes `t` in [0, 1]. Values outside are clamped to the ends. NaN becomes magenta `(255, 0, 255)`, a color neither map contains.
- Between two table entries the color is interpolated linearly per channel and rounded half away from zero (`std::lround`), so MSVC and gcc give the same bytes.
- `colorize(grid, range, map)` maps `range.lo` to `t = 0` and `range.hi` to `t = 1`. It throws `std::invalid_argument` unless `hi > lo`.
- **Viridis** (`Colormap::Viridis`) is sequential: dark purple at low values to yellow at high. Use it for fields with one sign (density, speed, temperature).
- **Cool-warm** (`Colormap::CoolWarm`) is diverging: blue at low values, light grey in the middle, red at high. Use it for signed fields with a meaningful middle (pressure deviation, signed distance), with a range symmetric around that middle.
- Table sources (256 entries each, stored as bytes in `src/core/Colormap.cpp`):
  - Viridis: matplotlib v3.9.2, `lib/matplotlib/_cm_listed.py`, `_viridis_data`, each float converted with `floor(v * 255 + 0.5)`. Source file SHA256 `86980cc7b6e3c49c799e5d4f6d0bda0835011d07fc9e3691accda231a05e64e3`. License CC0.
  - Cool-warm: Kenneth Moreland, `https://www.kennethmoreland.com/color-advice/smooth-cool-warm/smooth-cool-warm-table-byte-0256.csv`, copied unchanged. Source file SHA256 `68a67431a6b1eb42930e4f1f33ff851e006b956655680adc178cc80a0c83ead4`.

### PNG output
- `encodePng(image)` encodes in memory through stb_image_write (8-bit RGB, no alpha). It is deterministic: the same image always gives the same bytes.
- `writeFile(path, bytes)` writes through `std::ofstream` in binary mode with a `std::filesystem::path`, so non-ASCII paths work on Windows. It returns false on failure instead of throwing.
- `writePng(grid, path, range, map, upscale)` is the whole chain: `colorize`, then `upscaleNearest`, then `encodePng`, then `writeFile`.
- stb is compiled only in `src/core/Png.cpp`, with `STBI_WRITE_NO_STDIO`. No public header includes it.

### Debug pattern
- `makeDebugPattern()` returns a 32×24 `Grid2D<float>`. It is wider than tall on purpose: a transposed writer would produce a 24×32 image.
- The background is a gradient in `i` only: `0.6f * i / 31`, from 0 at the left edge to 0.6 at the right.
- An "F" of value 1.0 is drawn in y-up cell coordinates (half-open ranges):
  - stem: `i` in [6, 9), `j` in [4, 20);
  - top bar: `j` in [17, 20), `i` in [6, 20);
  - middle bar: `j` in [11, 14), `i` in [6, 16).
- Correct output: the F reads normally, its bars point right, its top bar is near the top of the image, and the dark end of the gradient is on the left.
  - A mirrored F (bars pointing left) means a flipped `x`.
  - An upside-down F means a missing or doubled row flip.
  - A tall, narrow image means `i` and `j` are swapped.

### CLI envelope
- Every command prints one JSON object (Appendix B) to stdout: `ok`, `schema_version`, `data`, `warnings`, `errors`, `timing_ms`.
- Each error is `{code, path, message, hint}`. `path` is a JSON Pointer into the input document. It is `null` when the error has no location in a document, such as a bad command-line argument.
- The exit code is 0 whenever the command ran, including when it reports errors. It is 1 only when the engine itself throws (`INTERNAL_ERROR`).
- **Design commands** (`validate <design.json>`, `realize <design.json>`):
  - **Reading the file.** A file that cannot be read (missing, or a directory) is `READ_FAILED`. Text that is not JSON is `BAD_JSON`: the message is nlohmann's, and the hint gives the line and column. A number too large for a double is also `BAD_JSON`. All of these have `path: null`.
  - **Parse and validation Diagnostics** go into `errors` in that order, with their JSON Pointer paths.
  - **`validate` data** is `{"valid": bool}`. `valid` is true exactly when `errors` is empty, so it is also false when the file could not be read.
  - **`realize` data** is `toJson(plan, design)` whenever the design parsed, even when validation reports errors (`ok` is then false). If the design did not parse, `data` stays `{}`.

### Signed distance and primitives
- A signed distance is **negative inside** a solid, **positive outside**, and 0 on the surface. Units are the scene's units (meters in every domain).
- Primitives (`src/core/Sdf.h`) are one 32-byte struct, `Primitive`, tagged by `Shape`: `Box` (center and half extents), `Sphere` (center and radius) and `CylinderZ` (axis along z, center at mid-height, radius, half height in `halfSize.z`). Each has an exact distance function.
- Builders (`src/core/Scene.h`) take what callers have: `makeBox(lo, hi)` takes corners, and `makeCylinderZ(cx, cy, z0, z1, r)` takes a base center and a z range. They throw `std::invalid_argument` for non-finite values, `lo >= hi` on any axis, or a radius that is not positive.
- **2D shapes are 3D shapes sampled at z = 0.** `makeRect` and `makeCircle` extrude along z from `-kExtrudeHalfHeight` to `+kExtrudeHalfHeight` (10 km), so on the z = 0 plane they give the exact 2D distances.

### Scenes and the material rule
- A `Scene` (`src/core/Scene.h`) is an ordered list of primitives. `scene.add(shape, op, material)` appends one. A union needs a material from 1 to 255. Subtract and intersect store material 0, because they never paint.
- **Material 0 means empty** (air or fluid). Each domain defines what 1 to 255 mean.
- `evaluatePrimitives` (`src/core/Sdf.h`) folds the list in the order it was built, starting from distance +infinity and material 0:

  | op | distance | material |
  |---|---|---|
  | Union | `min(d, di)` | becomes the primitive's material where `di < 0` |
  | Subtract | `max(d, -di)` | (reset below) |
  | Intersect | `max(d, di)` | kept: intersect clips, it does not paint |

  After every step, the material is reset to 0 wherever `d >= 0`.
- **What follows from this:**
  - `material != 0` exactly where `distance < 0`;
  - a later union wins where unions overlap;
  - a subtract leaves material 0;
  - a point at distance exactly 0 is outside.
- **What the distance value means:** its sign is exact. Its value is the true distance outside a union, and a lower bound elsewhere. It never changes faster than the distance between two points, which is what sphere tracing (P8) needs. An empty scene, or one that is only subtracts and intersects, has distance +infinity everywhere.

### Grid geometry and voxelization
- A grid's position in space is a separate struct, `GridGeometry2D`/`GridGeometry3D` (`src/core/GridGeometry.h`): cell counts, one cell size `dx` (square or cubic cells), and an origin. `Grid2D`/`Grid3D` stay plain containers.
- **The origin is the lower corner of cell (0, 0[, 0]).** Cell `i` covers `[x0 + i*dx, x0 + (i+1)*dx)`, and its center is `x0 + (i + 0.5) * dx`. `cellCenter()` is the only place this is computed. If volumes come out one cell short per axis, look there first (sampling at corners).
- **2D geometry samples at z = 0.** A 3D geometry with `nz = 1` and `origin.z = -dx/2` therefore gives exactly the 2D result.
- `validate(geometry)` throws `std::invalid_argument` for a size below 1, a `dx` that is not positive and finite, or a non-finite origin. `voxelize` and `sampleDistance` call it first.
- `voxelize(scene, geometry)` stores `scene.material(cellCenter)` in each cell, giving a `Grid<std::uint8_t>`. `sampleDistance` stores `scene.distance(cellCenter)`, giving a `Grid<float>`. Both fill cells in storage order (x fastest), so cell `(i, j)` is at `index(i, j)` as usual.
- `countMaterials(mask)` returns a `std::array<std::size_t, 256>` indexed by material id. Its entries sum to the cell count.
- `sliceZ(grid3d, k)` (`src/core/Grid.h`) copies layer `k` into a `Grid2D` (one contiguous block, because x and y vary fastest). It always throws `std::out_of_range` for a bad `k`, even with bounds checks off. A slice keeps y up, so it goes straight into `colorize`/`writePng`.

### Feature size
- `minFeatureCells(mask, material, limit = 8)` (`src/core/FeatureCheck.h`) returns the largest `w <= limit` such that every cell of `material` lies inside at least one `w × w` (2D) or `w × w × w` (3D) block made only of that material and lying inside the grid. This is a morphological opening with a `w`-sized square or cube.
- **Reading the result:**
  - 1 means some part is only one cell thick;
  - a result equal to `limit` means "at least `limit`";
  - `std::nullopt` means the material does not occur.
- **It works for any material, including 0.** `minFeatureCells(mask, 0)` measures the narrowest gap of fluid or air, for example between fins.
- **Every orientation counts.** A one-cell diagonal line, or a staircase two cells wide horizontally (about 1.4 cells across), gives 1.
- **Watch out for single-cell bumps.** A bump left by voxelizing a curved surface also gives 1. That is true of the grid the solver sees, but on coarse grids it can flag round shapes. The `FEATURE_TOO_THIN` validator (P27) decides how to report it.
- The cost is about `limit` passes over the grid, and the search stops at the first `w` that fails.

### Metrics
- A design's measured results are a `Metrics` object (`src/core/Metrics.h`): a map from a **dotted name** to a `MetricValue {value, unit}`, kept **sorted by name**. Iteration, `names()` and JSON therefore come out in the same order on every platform.
- **Names** are lowercase letters, digits and `_`, in non-empty parts joined by single dots: `total_area`, `count.bedroom`, `rooms.living.sun_hours.dec21`. Group related metrics by prefix. Domains must normalize free-text names (a room called "Living Room" becomes `living_room`).
- **Units** are free text, recorded and shown but never converted: `m2`, `ft2`, `Pa`, `K/W`, `h`, `count` for counts, and `1` for dimensionless values. A unit must not be empty. A constraint value is read in the metric's unit.
- `add(name, value, unit)` throws `std::invalid_argument` for a bad name, a non-finite value or an empty unit, and `std::logic_error` for a name added twice. These are domain bugs, not user errors.
- `toJson(metrics)` gives `{"count.bedroom": {"unit": "count", "value": 2.0}, ...}`. nlohmann_json sorts object keys, so `unit` comes before `value`.

### Constraint files
- A constraint file (Appendix B) is a JSON object with optional `schema_version` (default 1, nothing else accepted), `hard` and `soft` arrays. `parseConstraints(json)` (`src/core/Constraints.h`) reads an already-parsed document. Turning text into JSON, and reporting syntax errors, is the caller's job.
- **Hard clause:** `metric` (non-empty string), `op` (`"le"`, `"ge"` or `"eq"`), `value` (a finite number) and, for `eq` only, `tol` (a finite number ≥ 0, default `1e-9`, absolute).
- **Soft clause:** `metric`, `goal` (`"minimize"` or `"maximize"`), `weight` (a finite number ≥ 0, default 1) and `scale` (a finite number > 0, default 1).
- **Any other key is an error**, at the top level or in a clause.
- **Errors are returned, not thrown.** Each is a `Diagnostic {code, path, message, hint}` with a JSON Pointer path (keys escaped as `~0` for `~` and `~1` for `/`):
  - `INVALID_TYPE`: the wrong JSON type, and also a `schema_version` that is not a whole number;
  - `MISSING_FIELD`;
  - `UNKNOWN_FIELD`;
  - `INVALID_VALUE`;
  - `UNSUPPORTED_SCHEMA_VERSION`.
- **Every error is reported in one pass**, in this order: top-level unknown keys, `schema_version`, then hard clauses, then soft clauses. Within a clause the order is unknown keys, then `metric`, `op` or `goal`, `value`, then the optional numbers.
- **Follow-on errors are suppressed.** A `tol` is not judged when the clause's `op` is itself invalid.
- `constraints` is present only when there are no errors, and a clause with any error is never kept.
- `addError(envelope, diagnostic)` (`src/core/Envelope.h`) copies a `Diagnostic` into the envelope.

### Evaluation (the verdict rules)
- `evaluate(constraintSet, metrics)` (`src/core/Evaluation.h`) returns an `Evaluation`. Results come back in file order, so `hard[i]` answers hard clause `i`. Each result holds a copy of its clause, the actual value, the metric's unit, and the verdict.
- **Hard clauses**, with `a` the actual value and `v` the target. Boundaries are inclusive.

  | op | passes when | violation when failed |
  |---|---|---|
  | `le` | `a <= v` | `a - v` |
  | `ge` | `a >= v` | `v - a` |
  | `eq` | `abs(a - v) <= tol` | `abs(a - v) - tol` |

  The violation is 0 when the clause passes, and it is in the metric's unit.
- **Soft clauses** contribute `weight * a / scale` for `maximize` and minus that for `minimize`. `soft_score` is their sum, and **higher is better**. It is computed even for an infeasible design, so rank by `feasible` first. Only differences between scores against the same file mean anything.
- **`feasible`** is true when every hard clause passed and there were no errors. An empty constraint set is feasible, with score 0.
- **An unknown metric** gives one `UNKNOWN_METRIC` Diagnostic per clause, with path `/hard/i/metric` or `/soft/i/metric`. The result has no actual value and no unit, a hard result has `passed` false and violation 0, a soft result contributes 0, and the design is infeasible.
  - The hint names up to 3 nearest metric names by edit distance, ties broken alphabetically, then the total count: `did you mean "count.bedroom"? 14 metrics are available`. With no metrics at all it says `the design has no metrics`.
  - `Evaluation::availableMetrics` then holds every metric name, sorted.
- **`toJson(evaluation)`** gives `{feasible, soft_score, hard: [...], soft: [...]}`.
  - A hard result is `{metric, op, value, actual, unit, passed, violation}`, plus `tol` on `eq` only.
  - A soft result is `{metric, goal, weight, scale, actual, unit, contribution}`.
  - `actual` and `unit` are `null` for an unknown metric.
  - `available_metrics` appears only when an `UNKNOWN_METRIC` occurred (as `[]` if the design has no metrics).
  - The Diagnostics are not in this object. The CLI puts them in the envelope's `errors`.

## Architecture domain

### Design types and units
- **Library and namespace.** The domain lives in `src/domains/architecture/`, in the `morphogen_domains` static library and `namespace morphogen::architecture`. Core never includes a domain header.
- **Lot coordinates.** The origin is the front-left corner of the lot, x points right, and y points away from the street. A `Rect` holds min and max corners `{x0, y0, x1, y1}`. Sides are relative to the lot axes: `front` is low y, `rear` high y, `left` low x, `right` high x.
- **Units.** Every length inside a `Design` is a `double` in **meters**. Input in feet is converted with `kMetersPerFoot = 0.3048`, which is exact by definition. `Design::units` remembers the input unit, which is used only for output and hint text.
- **The layout tree.** It is a flat `std::vector<LayoutNode>`, with `LayoutNode = std::variant<Split, Room>` and the root at index 0. A split holds its children `a` (low side) and `b` (high side) as indices, so a `Design` is a plain value and a copy is fully independent.
- **Openings.** An opening sits either `OnExterior {room, side}` or `BetweenRooms {two rooms}`. `pos` is a fraction along its wall segment, measured from the low-coordinate end.
- **Room types** are a closed list of 10: `living, kitchen, dining, bedroom, bathroom, entry, hall, office, laundry, storage`. Adding one is a schema change.
- **Placeholder minimum sides** (`Rules.h`, in meters; **not building code**):

  | Type | Living | Kitchen | Dining | Bedroom | Bathroom | Entry | Hall | Office | Laundry | Storage |
  |---|---|---|---|---|---|---|---|---|---|---|
  | Minimum side (m) | 3.0 | 2.1 | 2.4 | 2.4384 (8 ft) | 1.5 | 1.2 | 0.9 | 2.1 | 1.5 | 0.9 |

- **Geometric tolerance.** `kGeometryTolerance = 1e-9` m (absolute) is used for every "same line", "on the edge" and "inside" test.
- **Room cap.** A design has at most `kMaxRooms = 64` rooms.

### Design files (schema version 1)
- **Parsing.** `parseDesign(json)` (`DesignIO.h`) returns `ParsedDesign {optional<Design>, vector<Diagnostic>}`. It collects every schema error in one pass, in document order, and the design exists only when there are none.
- **Top-level keys.** All are required: `schema_version` (must be 1), `domain` (`"architecture"`), `units` (`"ft"` or `"m"`), `site {lot {w, d}, setbacks {front, rear, left, right}, north_deg, latitude_deg}`, `footprint {x, y, w, d}`, `ceiling_height`, `layout`, `openings` and `entry`.
- **Value ranges.**
  - Lengths: `w`, `d` and `ceiling_height` must be > 0, and setbacks ≥ 0.
  - Angles: `north_deg` is in [0, 360), and `latitude_deg` in [−90, 90].
- **Layout nodes.** A node with a `split` key is a split node `{split: "x"|"y", ratio, a, b}`, where `ratio` is strictly between 0 and 1 (otherwise `BAD_RATIO`). Any other node is a room `{id, type}`.
- **Ids** match `[a-z0-9_]+`.
- **Openings.**
  - A **window** is `{id, kind, room, side, pos, width, sill, head}`.
  - An **exterior door** is `{id, kind, room, side, pos, width}`, plus an optional `to: "exterior"`.
  - An **interior door** is `{id, kind, between: [room, room], pos, width}`.
  - A door is exterior when it has `room` and interior when it has `between`; having both or neither is `INVALID_VALUE` at the opening.
- **Size limits.** At most 64 rooms (`INVALID_VALUE` at `/layout`), and no node deeper than 63 levels, which no 64-room tree needs.
- **Unknown keys** are `UNKNOWN_FIELD`, with a hint naming the fields that kind of object takes.
- **Writing designs.** `toJson(design)` writes the design back in its input units. Converted lengths are rounded to 6 decimals, so `24 ft` comes back as `24`, not `24.000000000000004`. Ratios, `pos` and angles are never converted, so they are never rounded. Exterior doors are always written with `"to": "exterior"`, and the Appendix A file round-trips to an equal JSON value.
- **Shared JSON reading.** `core/JsonReader.h` has `JsonReader`, a short-lived reader for one JSON object. It holds the object, its JSON Pointer path and the error list, and gives `allowOnly`, typed `string`/`number`/`integer` reads with `Need::Required`/`Optional`, and `object`/`array` children. `expectObject` and `addDiagnostic` sit beside it. Both the constraint parser and the design parser use it, so the same mistake is worded the same way.

### Realization: rooms, walls, opening placement
- **`realize(design)`** (`Realize.h`) returns `RealizedPlan {rooms, walls, openings}`. It never fails for a parsed design. A hand-built tree with a bad child index, a node reached twice, or an empty layout throws `std::logic_error`, because that is an engine bug.
- **Rooms** come out in depth-first tree order, `a` before `b`. Each `RealizedRoom` has `{id, type, rect (meters, lot coordinates), node (index into layout), path (JSON Pointer such as /layout/b/a)}`. A split's cut is computed once and given to both children, so siblings share their edge bit for bit.
- **Walls** (`WallSegment {orientation, at, from, to, low, high, side}`):
  - **Lines.** Every room edge lies on a horizontal (constant y) or vertical (constant x) line. Lines closer than `kGeometryTolerance` are the same line, and take the smallest coordinate.
  - **Pieces.** Each line is cut at every edge endpoint (endpoints closer than the tolerance merge, so no sliver walls), and each piece records the room on its low side (below or left) and its high side (above or right). `-1` means outside.
  - **Merging.** Neighbouring pieces with the same pair merge. So any two rooms share at most one wall segment, and a room's whole edge on one side is one exterior segment.
  - **`side`** (front, rear, left or right) is set only on exterior walls.
  - **Order:** horizontal before vertical, then by `at`, then by `from`.
- **Opening placement** (`PlacedOpening {issue, wall, from, to}`, in the order of `design.openings`):
  - **An exterior opening** goes on its room's wall on `side`, which must be exterior; otherwise the issue is `NotOnExterior`.
  - **An interior door** goes on the one wall the two rooms share; otherwise `NoSharedWall`.
  - **Position.** The span is `from + pos * length ± width/2`. If it runs past the wall by more than the tolerance, the issue is `OutOfRange`, and the wall and span are still recorded.
  - **An unknown room** gives `UnknownRoom`.
  - **Issues are geometry facts, not messages.** The validator (P4.4) turns them into Diagnostics.
- **`toJson(plan, design)`** writes `{units, footprint, rooms: [{id, type, path, x, y, w, d, area}], walls: [{x0, y0, x1, y1, exterior, side, rooms}], openings: [{id, kind, placed, wall, x0, y0, x1, y1}]}`, in the input units. Lengths and areas are rounded to 6 decimals (`toOutputLength`, `toOutputArea` in `DesignIO.h`). A wall's `rooms` lists the low side first. An unplaced opening has `placed: false` and `null` for its wall and coordinates.

### Validation
- **`validate(design, plan)`** (`Validate.h`) returns every semantic error as a `Diagnostic`. An empty vector means the design is valid. It never throws for a parsed design.
- **Order**, fixed: `DUPLICATE_ID`, `UNKNOWN_ROOM`, `NO_ENTRY`, `FOOTPRINT_OUTSIDE_SETBACKS`, `ROOM_TOO_SMALL` (tree order), the opening checks (file order: `OPENING_NOT_ON_EXTERIOR`, `DOOR_NO_SHARED_WALL`, `OPENING_OUT_OF_RANGE` for position, then for `sill` and `head`), `OPENINGS_OVERLAP`, `UNREACHABLE_ROOM` (tree order).
- **Paths:**
  - `DUPLICATE_ID` points at the second occurrence's `id`.
  - Room problems point at the room's layout node.
  - Opening problems point at the field to change (`room`, `between/k`, `side`, `between`, `pos`, `sill`, `head`).
  - Footprint problems point at `/footprint`, or `/site/setbacks` when the setbacks leave nothing buildable.
- **Hints:**
  - **Numbers** are in the input units, rounded for reading: 1 decimal in ft, 2 in m.
  - **Lists of names** (rooms, sides, doors) are sorted alphabetically, so a hint does not change when the tree is reordered.
  - **`ROOM_TOO_SMALL`** names the parent split, whose ratio is the fix.
  - **`UNREACHABLE_ROOM`** suggests the room's neighbours that are reachable, or all its neighbours if none is.
- **Suppression** (one mistake, one error):
  - An opening naming an unknown room is not checked further.
  - Reachability is skipped if `NO_ENTRY` fired, or if any door names an unknown room.
  - A door between two existing rooms connects them for reachability even when its placement is wrong.
- **Tolerances:**
  - Every comparison allows `kGeometryTolerance`. So a footprint exactly on its setbacks, a window head exactly at the ceiling, and two openings that only touch are all valid.
  - `head <= sill` is invalid.

### Metrics (P5)
- **`addGeometryMetrics(metrics, design, plan)`** (`PlanMetrics.h`) adds the geometry, program and glazing metrics. Later adders (circulation, cost, sun) append to the same `Metrics`.
- **Units:** lengths and areas are in the design's input units (`ft`/`ft2` or `m`/`m2`), rounded to 6 decimals with `toOutputLength` and `toOutputArea`, so they match `realize`. Ratios have unit `1`, counts `count`. Ratios are computed in meters and are not rounded.
- **Metrics exist whenever the design parses,** valid or not. A metric with no value is left out, and a constraint that names it gets `UNKNOWN_METRIC`, which makes the design infeasible.

| Name | Unit | Definition |
|---|---|---|
| `total_area` | area | sum of the room rectangles (gross) |
| `lot_coverage` | `1` | footprint area / lot area |
| `geometry.min_room_dim` | length | smallest `min(w, d)` over all rooms |
| `geometry.window_area` | area | sum of `width × (head − sill)` over every window |
| `rooms.<id>.area` | area | the room rectangle |
| `rooms.<id>.aspect` | `1` | long side / short side, always ≥ 1 |
| `rooms.<id>.glazing_ratio` | `1` | the room's window areas / its floor area; doors do not count |
| `count.<type>` | `count` | rooms of each of the 10 types, always all 10, zeros included |

- **A room id used twice** (a `DUPLICATE_ID` design) gets no `rooms.<id>.*` metrics, because their value would be ambiguous. Totals and counts still include both rooms.
- **A window** counts toward its room's glazing by its declared size, whatever the validator says about its placement. A window naming an unknown room counts only toward `geometry.window_area`. If two rooms share an id, the window counts toward the first of them in depth-first order (`findRoom`).

### Glazing minimums (P5.8)
**What it is.** `addGlazingRuleMetrics(metrics, design, plan)` (`PlanMetrics.h`) checks each room against a minimum glazing ratio for its type, `kMinimumGlazing` in `Rules.h`.

**The table.** The values are placeholders:

| Room types | Minimum |
|---|---|
| living, kitchen, dining, bedroom, office (the habitable rooms) | 0.08 |
| bathroom, entry, hall, laundry, storage | 0 |

They are modelled on residential codes, but they have not been checked against any code text. They are not a code-compliance check.

| Name | Unit | Definition |
|---|---|---|
| `glazing.rooms_below_min` | `count` | rooms whose `glazing_ratio` is below their type's minimum by more than `kGlazingTolerance` (1e-9), so a room glazed at exactly the minimum passes. Always present |
| `glazing.min_habitable_ratio` | `1` | the smallest `glazing_ratio` over habitable rooms (`isHabitable(type)`, a minimum > 0). Left out if there is no habitable room |

**How each value is computed.**
- **Window areas:** both metrics use `roomWindowAreas` (`Cost.h`), the same per-room window areas as `rooms.<id>.glazing_ratio`.
- **Duplicated ids:** rooms that share an id are still counted, because neither metric needs an id.

**Asking for more light.** The table is only the default. A brief that asks for more light ("lots of light", "good natural lighting") becomes a constraint, for example `{"metric": "glazing.min_habitable_ratio", "op": "ge", "value": 0.15}`. Turning the words into a number is the agent's job (D7). `glazing.rooms_below_min le 0` asks for the default everywhere.

### Circulation (P5.2)
- **`buildCirculationGraph(design, plan)`** (`Circulation.h`) builds the door graph. Nodes `0 .. roomCount-1` are the room centers, in the order of `plan.rooms`. After them comes one node per door whose placement issue is `None`, at the midpoint of its span, in file order. `entryNode` is the node of the entry door (an exterior door whose id is `entry`), or −1 if there is none or it is not placed.
- **Edges:** inside each room, every pair of its nodes (its center and the doors on its walls) is joined by a straight line, stored in both directions. A door's rooms are its wall's `low` and `high`, so an exterior door belongs to one room only and a path never leaves the house.
- **Why no path cuts a wall:** a room is a rectangle, so a straight line between two of its points stays inside it. The only way into another room is through a door node both rooms share.
- **`shortestDistances(graph, source)`** is Dijkstra with a min-heap and lazy deletion. It returns one distance per node in meters, `+infinity` for unreachable nodes. A source outside the graph throws `std::invalid_argument`.
- **`addCirculationMetrics(metrics, design, plan)`** (`PlanMetrics.h`) adds:

| Name | Unit | Definition |
|---|---|---|
| `reachable_from_entry` | `1` | 1 if the entry door is placed and every room center is reachable from it, else 0. Always present |
| `circulation.entry_to.<id>` | length | entry door midpoint to the room center; left out if unreachable or the id is duplicated |
| `circulation.kitchen_to_dining` | length | shortest center-to-center distance over every kitchen–dining pair; left out if there is no reachable pair |
| `circulation.bed_to_bath.<id>` | length | for each bedroom with a unique id, the distance to the nearest bathroom center; left out if none is reachable |

- **Placed doors only.** A misplaced door has no position, so it connects nothing here, although the validator still counts it for `UNREACHABLE_ROOM`. Such a design already has a door error.
- Hand-computed distances are in `docs/validation.md`.

### Cost (P5.3)
- **The formula:** `cost.estimate = floor_area_m2 × area_rate + wet_wall_length_m × wet_wall_rate + window_area_m2 × window_rate`. It is computed in SI from the plan, so the same house costs the same whether its file is in feet or meters. It is not rounded. Its unit is the cost model's `currency`.
- **All coefficients are placeholders,** not real prices: 2000 per m² of floor, 1500 per m of wet wall, 900 per m² of window, in `usd` (`kPlaceholder...` in `Rules.h`, returned by `placeholderCostModel()`).
- **Wet rooms** are kitchen, bathroom and laundry (`isWetRoom`). **Wet wall length** (`wetWallLength`) is the total length of wall segments, interior or exterior, with a wet room on either side. Each segment is counted once, so a wall between a kitchen and a bathroom counts once.
- **Window area** (`windowArea`) is `width × (head − sill)` per window, doors excluded. `geometry.window_area` (P5.1) uses the same function.
- **`addCostMetrics(metrics, design, plan, cost)`** adds `geometry.wet_wall_length` (input length unit, rounded like other lengths) and `cost.estimate`. **`computeMetrics(design, plan, cost)`** runs the geometry, circulation and cost adders in that order and returns the result.
- **Cost files** are read by `parseCostModel(json)`, which returns `ParsedCostModel {optional<CostModel>, errors}`, every error in one pass. All rates are in SI. A sample equal to the built-in model is `tests/data/architecture/cost_placeholder.json`.

| Field | Type | Rule | Error code |
|---|---|---|---|
| `schema_version` | integer | required, must be 1 | `MISSING_FIELD`, `UNSUPPORTED_SCHEMA_VERSION` |
| `kind` | string | required, must be `"architecture_cost"` | `INVALID_VALUE` |
| `note` | string | optional, free text | |
| `currency` | string | required, lowercase letters only (it becomes the metric unit) | `INVALID_VALUE` |
| `area_rate_per_m2`, `wet_wall_rate_per_m`, `window_rate_per_m2` | number | required, ≥ 0 (0 switches that term off) | `MISSING_FIELD`, `INVALID_TYPE`, `INVALID_VALUE` |

Any other key is `UNKNOWN_FIELD`, and a document that is not an object is `INVALID_TYPE` at `""`.

### Scene (P5.4)
- **`buildScene(design, plan, options)`** (`BuildScene.h`) builds the house as an SDF `Scene`. **`buildBoxes(design, plan, options)`** builds the same house as a `vector<SceneBox {lo, hi, material}>`, boxes only, the oracle for Phase 8. `boxMaterialAt(boxes, p)` is a plain point-in-box loop (closed boxes, last match wins, 0 if none), so it shares no code with the SDF evaluation.
- **Materials** (`Rules.h`): wall 1, floor 2, roof 3, neighbor 4. Openings are holes, with no material.
- **Heights:** z = 0 is the top of the floor slab. The floor is [−slab, 0], walls are [0, ceiling_height], the roof is [ceiling_height, ceiling_height + slab].
- **Walls:**
  - **Shape:** one box per `WallSegment`, centered on its line, `wallThickness` thick (placeholder 0.15 m), extended by half a thickness at both ends.
  - **Corners:** every wall end in a slicing tree meets another wall or a footprint corner, so the extensions close every corner and T-junction and never stick out.
  - **Outer face:** the outside of the house is the footprint grown by half a thickness. Room areas do not change.
- **Slabs** (placeholder 0.2 m) cover the footprint grown by half a thickness. `includeRoof = false` leaves the roof out.
- **Cut-outs:**
  - **Extent:** one box per placed opening, along its placed span. A window runs from sill to head. A door runs from the floor to `min(doorHeight, ceiling_height)`, with `doorHeight` a placeholder of 2.1 m because doors have no head in the schema.
  - **Margins:** the box is `kCutoutMargin` (1 cm) deeper than the wall on each face, and 1 cm past the floor or ceiling when it reaches them, so no cut-out face lies on a wall face.
  - **Skipped:** an opening that is not placed, or a window with `head <= sill`, cuts nothing.
- **Order in the `Scene`:** wall unions, then cut-out subtracts, then floor, roof and neighbor unions. A subtract removes everything before it, so a cut-out can only remove wall, never a slab.
- **In the box list,** every cut-out is removed from every wall box by `subtractBox` (a box minus a box is at most 6 boxes: the slabs left and right of the hole in x, then in y, then in z). An opening that runs into a crossing wall's half thickness cuts it in both representations alike.
- **Neighbors** (`SceneOptions::neighbors`, not in the design file yet) are boxes just outside one lot edge, spanning the whole edge, `depth` deep and `height` tall.
- **Bad options** (a thickness, slab, door height, neighbor height or depth that is not positive and finite) throw `std::invalid_argument`. They come from code, not from a file.
- **Precision:** the layout is computed in `double` and converted to `float` once per coordinate, so both representations hold identical numbers.

### Plan view (P5.5)
- **`makePlanView(design, plan, sceneOptions, viewOptions)`** (`PlanView.h`) returns `PlanView {GridGeometry2D geometry, Grid2D<float> values}`, a horizontal cut through the house. **`writePlanPng(view, path, upscale = 2)`** writes it with Viridis over [0, 1].
- **The cut:**
  - **Geometry:** `buildScene` with the roof turned off is voxelized on a `GridGeometry3D` with `nz = 1`, whose cell centers sit at `cutHeight` (default 1.2 m above the floor). `sliceZ` then takes that layer.
  - **What shows:** doors (up to 2.1 m) and windows whose sill is below the cut appear as gaps in the walls.
- **Values:**
  - **Solid cells:** wall `kPlanWall` (1.0), neighbor `kPlanNeighbor` (0.8), both from the voxelized materials.
  - **Other cells,** by their center: inside a room rectangle `kPlanRoom` (0.45), inside the lot `kPlanLot` (0.2), otherwise `kPlanGround` (0).
  - **Effect:** a door gap shows room color on the inside and lot color on the outside.
- **Extent:** the lot, grown to include the outer wall faces and any neighbors, plus `margin` (default 1 m) on every side. Cells are `dx` (default 0.05 m) square, and the count rounds up.
- **Orientation:** y is up in the grid and `colorize` flips once, so the street (front, low y) is at the bottom of the image and the left of the lot is on the left.
- **Limits:**
  - **Grid size:** a view of more than `kMaxPlanCells` (16 million) cells throws `std::invalid_argument` before allocating anything.
  - **Bad options:** a cut height or `dx` that is not positive and finite, or a negative margin, also throws `std::invalid_argument`.

### CLI: evaluate and render (P5.6)
- **`morphogen-cli evaluate <design.json> [--constraints <file.json>] [--cost <file.json>]`:**
  - **Reading.** It reads every input file first. If any of them cannot be read or parsed, the errors from all of them are reported and the data is `{"valid": null, "metrics": null, "evaluation": null}`.
  - **Otherwise** it realizes and validates the design, computes the metrics (with the placeholder cost model unless `--cost` is given), and evaluates the constraints if `--constraints` is given.
  - **Data:** `{"valid": bool, "metrics": {...}, "evaluation": {...} | null}`. `metrics` is `toJson(Metrics)` and `evaluation` is `toJson(Evaluation)` from P3.
  - **Validation errors** go in `errors` (so `ok` is false), but the metrics are still returned.
  - **An infeasible design is not an error;** the evaluation says `"feasible": false`.
  - **Errors from the cost or constraint file,** including `UNKNOWN_METRIC`, are prefixed `in '<file>': ` in their message. Their `path` is a JSON Pointer into that file, not into the design.
- **`morphogen-cli render <design.json> --view plan --out <file.png>`:**
  - **Output.** It writes the plan view (P5.5) at 2× upscale. The data is `{"view": "plan", "path", "width", "height" (pixels), "dx_m", "cut_height_m"}`.
  - **Invalid designs** are rendered too, with their validation errors in `errors`.
  - **`--view`** takes only `plan`; any other value is `INVALID_ARGUMENT`.
  - **A plan view over 16 million cells** is not attempted: `RENDER_TOO_LARGE` at `/site/lot`.
  - **A file that cannot be written** gives `WRITE_FAILED`.
- **Options** may come before or after the design file. An unknown option is `UNKNOWN_ARGUMENT`, an option without a value `MISSING_ARGUMENT`, and an option given twice `INVALID_ARGUMENT`. No design file is `MISSING_ARGUMENT`, and two of them is `UNKNOWN_ARGUMENT`. Every one of these exits 0.
