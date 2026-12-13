# Design note: P05 Architecture II, metrics, scene and plan view

Status: confirmed
Tasks covered: P5.1 to P5.7

## 1. Goal in plain language
After this phase the engine can measure a house design, not just check it. It reports room areas, coverage, proportions, glazing, walking distances along the door graph and a placeholder cost as named metrics, and it judges them against a constraint file with the P3 evaluator. It also builds the house as 3D geometry for the first time: an SDF scene of walls, slabs and cut-out openings, plus a second, box-only description of the same house that Phase 8 will use as its oracle. A plan-view PNG lets you check the result by eye. Two CLI commands expose all of this: `evaluate` and `render --view plan`.

## 2. Proposal (written BEFORE any code)

### 2.1 What will be built

Everything is in `namespace morphogen::architecture`, in `morphogen_domains`. Core does not change: P5 uses `Metrics`, `evaluate`, `Scene`, `voxelize`, `sliceZ`, `writePng` and `JsonReader` as they are.

| File | Task | Contents |
|---|---|---|
| `src/domains/architecture/PlanMetrics.h`, `.cpp` | P5.1, P5.2, P5.3 | `addGeometryMetrics`, `addCirculationMetrics`, `addCostMetrics`, `computeMetrics` |
| `src/domains/architecture/Circulation.h`, `.cpp` | P5.2 | the door graph and Dijkstra |
| `src/domains/architecture/Cost.h`, `.cpp` | P5.3 | `CostModel`, its file parser, wet-wall length and window area |
| `src/domains/architecture/Rules.h` (edit) | P5.3, P5.4 | placeholder cost rates, wall and slab thickness, door height, material ids |
| `src/domains/architecture/BuildScene.h`, `.cpp` | P5.4 | `buildScene` (SDF) and `buildBoxes` (the box-only oracle) |
| `src/domains/architecture/PlanView.h`, `.cpp` | P5.5 | the plan-view grid and its PNG |
| `src/cli/main.cpp` (edit) | P5.6 | `evaluate` and `render` |
| `tests/domains/architecture/test_{plan_metrics,circulation,cost,build_scene,plan_view}.cpp` | P5.1 to P5.5 | unit tests, `gate_p5` |
| `tests/domains/architecture/test_golden_metrics.cpp` | P5.7 | hand-computed metrics on golden designs, scene vs box-list agreement |
| `tests/data/architecture/cost_placeholder.json`, `four_rooms_constraints.json`, plus new golden designs if needed | P5.3, P5.6, P5.7 | |
| `docs/architecture.md` (edit) | all | metric definitions, circulation rule, cost formula, scene conventions |

The file is named `PlanMetrics`, not `Metrics`, so that `domains/architecture/Metrics.h` and `core/Metrics.h` cannot be confused in an include line or an error message.

As before, the comments in the sketches below are for this note only. The real files carry none.

**`src/domains/architecture/PlanMetrics.h`:**
```cpp
#pragma once
#include "core/Metrics.h"
#include "domains/architecture/Cost.h"
#include "domains/architecture/Design.h"
#include "domains/architecture/Realize.h"

namespace morphogen::architecture {

void addGeometryMetrics(Metrics& out, const Design& design, const RealizedPlan& plan);      // P5.1
void addCirculationMetrics(Metrics& out, const Design& design, const RealizedPlan& plan);   // P5.2
void addCostMetrics(Metrics& out, const Design& design, const RealizedPlan& plan,
                    const CostModel& cost);                                                  // P5.3

Metrics computeMetrics(const Design& design, const RealizedPlan& plan, const CostModel& cost);   // all three

}
```
Three `add...` functions instead of one, so each task lands and is tested on its own, and a later caller (P9 adds sun hours) appends a fourth without touching the others. `Metrics::add` already throws on a duplicate name, so two adders that collide fail loudly.

**The metrics (decisions 1 to 5).** Lengths and areas are in the design's input units (decision 1), rounded with the existing `toOutputLength` and `toOutputArea` (6 decimals), so a 24 × 32 ft footprint reports exactly `768`.

| Name | Unit | Definition | Task |
|---|---|---|---|
| `total_area` | `ft2`/`m2` | sum of the room rectangles (gross) | P5.1 |
| `lot_coverage` | `1` | footprint area / lot area | P5.1 |
| `geometry.min_room_dim` | `ft`/`m` | smallest `min(w, d)` over all rooms | P5.1 |
| `rooms.<id>.area` | `ft2`/`m2` | the room's rectangle | P5.1 |
| `rooms.<id>.aspect` | `1` | long side / short side, so always ≥ 1 | P5.1 |
| `count.<type>` | `count` | rooms of that type, **all 10 types always present** (0 included) | P5.1 |
| `rooms.<id>.glazing_ratio` | `1` | sum over the room's windows of `width × (head − sill)`, divided by its floor area. Doors do not count | P5.1 |
| `geometry.window_area` | `ft2`/`m2` | sum of all window areas (decision 11) | P5.1 |
| `reachable_from_entry` | `1` | 1 if every room has a finite circulation distance, else 0 | P5.2 |
| `circulation.entry_to.<id>` | `ft`/`m` | door-graph distance from the entry door to the room's center; omitted if unreachable | P5.2 |
| `circulation.kitchen_to_dining` | `ft`/`m` | shortest center-to-center distance over every kitchen–dining pair; omitted if there is no such reachable pair | P5.2 |
| `circulation.bed_to_bath.<id>` | `ft`/`m` | for each bedroom, distance to the nearest bathroom; omitted if none is reachable | P5.2 |
| `geometry.wet_wall_length` | `ft`/`m` | total length of wall segments touching a wet room (decision 9, 11) | P5.3 |
| `cost.estimate` | `usd` (from the cost file) | the P5.3 formula, computed in SI | P5.3 |

**`src/domains/architecture/Circulation.h` (P5.2):**
```cpp
#pragma once
#include "domains/architecture/Design.h"
#include "domains/architecture/Realize.h"

#include <vector>

namespace morphogen::architecture {

struct Point2
{
    double x = 0.0;
    double y = 0.0;
};

struct GraphEdge
{
    int to = -1;
    double length = 0.0;    // meters, straight line
};

struct CirculationGraph
{
    std::vector<Point2> points;                    // nodes 0..roomCount-1 are room centers (same index as plan.rooms),
                                                   // then one node per placed door, at its midpoint
    std::vector<std::vector<GraphEdge>> edges;     // adjacency list, both directions stored
    int roomCount = 0;
    int entryNode = -1;                            // the entry door's node, -1 if it was not placed
};

CirculationGraph buildCirculationGraph(const Design& design, const RealizedPlan& plan);

std::vector<double> shortestDistances(const CirculationGraph& graph, int source);   // +infinity = unreachable

}
```
**The circulation rule (decision 6).**
- **Nodes:** one per room, at its center, and one per door whose placement issue is `None`, at the midpoint of its span on the wall.
- **Edges:** inside each room, every pair of its nodes (its center and the doors on its walls) is joined by a straight line. A room is a rectangle, so a straight line between two points on or inside it never leaves it. That is what stops a path from cutting through a wall: the only way from one room to the next is through a door node that both rooms share.
- **Distances:** `entry_to.<id>` starts at the entry door's node and ends at the room's center. The room-to-room metrics go center to center.
- **Doors that are not placed** have no position and are left out. The validator already reports them.
- **Exterior doors other than the entry** become nodes of their one room only, so a path never goes outside and comes back in.

Worked example, `four_rooms_m.json` (footprint x 2 to 10, y 3 to 13): entry is x 2–6, y 3–6; living x 2–6, y 6–13; kitchen x 6–10, y 3–6; bed1 x 6–10, y 6–13. Door midpoints: d0 (4, 3), d1 (4, 6), d2 (6, 4.5), d3 (6, 9.5).
- `entry_to.entry` = |(4,3) → (4,4.5)| = 1.5
- `entry_to.living` = 3 (d0→d1) + 3.5 (d1→center) = 6.5
- `entry_to.kitchen` = 2.5 (d0→d2) + 2 (d2→center) = 4.5
- `entry_to.bed1` = 3 + √16.25 (d1→d3) + 2 = 9.031128874… The straight line from the entry to bed1's center is shorter, and kitchen touches bed1, but there is no door there, so the path must go through living. This is exactly the plan's "too short" failure, written as a test.

**`src/domains/architecture/Cost.h` (P5.3):**
```cpp
#pragma once
#include "core/Diagnostic.h"
#include "domains/architecture/Design.h"
#include "domains/architecture/Realize.h"

#include <nlohmann/json.hpp>

#include <optional>
#include <string>
#include <vector>

namespace morphogen::architecture {

struct CostModel
{
    double areaRatePerM2 = 0.0;
    double wetWallRatePerM = 0.0;
    double windowRatePerM2 = 0.0;
    std::string currency;
};

CostModel placeholderCostModel();                 // values from Rules.h, labelled placeholders

struct ParsedCostModel
{
    std::optional<CostModel> model;
    std::vector<Diagnostic> errors;
};

ParsedCostModel parseCostModel(const nlohmann::json& document);

bool isWetRoom(RoomType type);                    // kitchen, bathroom, laundry
double wetWallLength(const RealizedPlan& plan);   // meters, each segment counted once
double windowArea(const Design& design);          // square meters

}
```
`cost.estimate = total_area_m2 × area_rate + wet_wall_length_m × wet_wall_rate + window_area_m2 × window_rate`. It is computed in SI, so the same house costs the same whether it was written in feet or meters.

The cost file (SI rates, read with `JsonReader`, every field required except `note`, unknown fields are errors as everywhere else):
```json
{
  "schema_version": 1,
  "kind": "architecture_cost",
  "note": "placeholder coefficients, not real prices",
  "currency": "usd",
  "area_rate_per_m2": 2000,
  "wet_wall_rate_per_m": 1500,
  "window_rate_per_m2": 900
}
```
For `four_rooms_m.json`: area 80 m², wet wall 14 m (the kitchen's four sides, 4 + 3 + 4 + 3), windows 2.16 + 1.8 = 3.96 m², so `cost.estimate` = 160 000 + 21 000 + 3 564 = 184 564.

**`src/domains/architecture/Rules.h` additions (P5.3, P5.4):**
```cpp
constexpr double kPlaceholderAreaRatePerM2 = 2000.0;
constexpr double kPlaceholderWetWallRatePerM = 1500.0;
constexpr double kPlaceholderWindowRatePerM2 = 900.0;

constexpr double kWallThickness = 0.15;    // Appendix A placeholder
constexpr double kSlabThickness = 0.20;
constexpr double kDoorHeight = 2.10;       // doors have no head in the schema

constexpr std::uint8_t kMaterialWall = 1;
constexpr std::uint8_t kMaterialFloor = 2;
constexpr std::uint8_t kMaterialRoof = 3;
constexpr std::uint8_t kMaterialNeighbor = 4;
```

**`src/domains/architecture/BuildScene.h` (P5.4):**
```cpp
#pragma once
#include "core/Scene.h"
#include "core/Vec3.h"
#include "domains/architecture/Design.h"
#include "domains/architecture/Realize.h"
#include "domains/architecture/Rules.h"

#include <cstdint>
#include <vector>

namespace morphogen::architecture {

struct Neighbor
{
    Side side = Side::Left;     // which lot edge it stands on, outside the lot
    double height = 0.0;        // meters
    double depth = 0.0;         // meters, away from the lot
};

struct SceneOptions
{
    double wallThickness = kWallThickness;
    double slabThickness = kSlabThickness;
    double doorHeight = kDoorHeight;
    bool includeRoof = true;
    std::vector<Neighbor> neighbors;
};

struct SceneBox
{
    Vec3 lo;
    Vec3 hi;
    std::uint8_t material = 0;
};

Scene buildScene(const Design& design, const RealizedPlan& plan, const SceneOptions& options);
std::vector<SceneBox> buildBoxes(const Design& design, const RealizedPlan& plan, const SceneOptions& options);

std::uint8_t boxMaterialAt(const std::vector<SceneBox>& boxes, Vec3 p);   // last box containing p wins, 0 if none

}
```
**Scene conventions (decision 12).**
- **Heights:** z = 0 is the top of the floor slab. The floor slab is z ∈ [−slab, 0], walls are [0, ceiling_height], and the roof slab is [ceiling_height, ceiling_height + slab].
- **Walls** are boxes centered on each `WallSegment` line, `wallThickness` thick, and extended by half a thickness at both ends. In a slicing tree every wall end meets another wall or a footprint corner, so the extension fills the corner and T-junction notches and never pokes out. The outer face of the house is therefore exactly the footprint grown by half a thickness. Room areas do not change (Appendix A).
- **Slabs** cover the footprint grown by half a thickness.
- **Openings** are cut out of the walls: a window from sill to head, a door from the floor to `min(doorHeight, ceiling_height)`, along the placed span. Cut-out boxes are 1 cm deeper than the wall on each face and 1 cm past the floor or ceiling when they reach it, so no cut-out face coincides with a wall face. An opening that was not placed cuts nothing.
- **Order inside the `Scene`:** wall unions, then opening subtracts, then floor, roof (if `includeRoof`) and neighbor unions. A subtract removes everything added before it (P2's rule), so putting the slabs after the cut-outs means a door can never cut the floor and a window at ceiling height can never cut the roof.
- **Neighbors** are boxes standing just outside the lot edge on their `side`, spanning the whole edge, `depth` deep and `height` tall. They are a `SceneOptions` input in P5, not part of the design file (decision 13).
- **Precision:** design geometry is `double`, and the scene is `float` (the `Primitive` is GPU data). The conversion happens once, in this file.

**The box list (decision 14).** `buildBoxes` produces the same house from boxes only. Walls, cut-outs and slabs are laid out by the same internal step as `buildScene`. Then every cut-out is removed from every wall box by an explicit box difference: a box minus a box is at most six boxes (the slabs below, above, in front, behind, left and right of the hole). Slabs and neighbors are appended after. `boxMaterialAt` is a plain point-in-box loop, so it shares no code with the SDF evaluation. What it does check: the op order, the subtract semantics, the float conversion and the primitive builders. What it cannot check: wall placement itself, which both representations take from the same step. Wall placement is checked separately, against hand-computed coordinates.

**`src/domains/architecture/PlanView.h` (P5.5):**
```cpp
#pragma once
#include "core/Grid.h"
#include "core/GridGeometry.h"
#include "domains/architecture/BuildScene.h"

#include <filesystem>

namespace morphogen::architecture {

struct PlanViewOptions
{
    double cutHeight = 1.2;    // meters above the floor (decision 15)
    float dx = 0.05f;          // meters per cell
    double margin = 1.0;       // meters of ground drawn around the lot
};

struct PlanView
{
    GridGeometry2D geometry;
    Grid2D<float> values;      // 0 ground, 0.2 lot, 0.45 room floor, 0.8 neighbor, 1.0 wall
};

PlanView makePlanView(const Design& design, const RealizedPlan& plan,
                      const SceneOptions& scene, const PlanViewOptions& view);

bool writePlanPng(const PlanView& view, const std::filesystem::path& path, int upscale = 2);

}
```
- **The slice:** a `GridGeometry3D` with `nz = 1`, whose single layer of cell centers sits at `z = cutHeight`, is voxelized with the existing 3D `voxelize`, and `sliceZ(grid, 0)` takes the layer out. Core is untouched. The roof is turned off (`includeRoof = false`), as the plan asks, although a slice below the ceiling never reaches it anyway.
- **The picture:** wall and neighbor cells come from the voxelized materials. Cells that are not solid are shaded from the 2D layout instead: inside a room rectangle, inside the lot, or outside. So door and window gaps show as floor-colored breaks in the wall lines. Viridis over [0, 1].
- **Orientation:** y is up in the grid and `colorize` flips once, so the street (the front, low y) is at the bottom of the image, and the left side of the lot is on the left.

**The CLI (P5.6, decision 16):**
```
morphogen-cli evaluate <design.json> [--constraints <file.json>] [--cost <file.json>]
morphogen-cli render <design.json> --view plan --out <file.png>
```
`evaluate` data:
```json
{
  "valid": true,
  "metrics": { "total_area": { "unit": "m2", "value": 80.0 } },
  "evaluation": { "feasible": true, "soft_score": 0.0, "hard": [], "soft": [] }
}
```
- `metrics` is `toJson(Metrics)` from P3, and `evaluation` is `toJson(Evaluation)` from P3, or `null` without `--constraints`.
- Validation errors, cost-file errors and constraint-file errors all go in `errors`, with `ok` false. Metrics are still returned whenever the design parses (decision 2), as `realize` already does with geometry.
- An `UNKNOWN_METRIC` from the evaluation is a mistake in the constraint file, so it goes in `errors` too. An infeasible design is **not** an error; it is `feasible: false`.
- `render` data: `{"view": "plan", "out": "<file>", "width": px, "height": px, "dx": 0.05, "cut_height": 1.2}`. It renders invalid designs too (unplaced openings simply cut nothing), so a broken plan can be looked at. `--view` takes only `plan` for now, and any other value is `INVALID_ARGUMENT` with a hint listing `plan`. `WRITE_FAILED` as in `debug-pattern`.

**CMake:** the five new `.cpp` files go into `morphogen_domains`, the six test files into `morphogen_tests`, plus `add_test(NAME gate_p5 ...)` with `LABELS gate_p5` and three CLI entries (2.6).

### 2.2 How the pieces fit

```
design.json ─► parseDesign ─► Design ─► realize ─► RealizedPlan ─► validate ─► Diagnostics ─┐
                                 │                     │                                    │
cost.json ─► parseCostModel ─────┤                     │                                    │
   (or placeholderCostModel())   ▼                     ▼                                    │
                     computeMetrics(design, plan, cost) ─► Metrics                          │
                        ├─ addGeometryMetrics      rectangles, windows                      │
                        ├─ addCirculationMetrics   buildCirculationGraph → shortestDistances│
                        └─ addCostMetrics          wetWallLength, windowArea                │
constraints.json ─► parseConstraints ─► ConstraintSet ─► evaluate(set, metrics) ─► Evaluation
                                                                                            ▼
                                              CLI evaluate: envelope {valid, metrics, evaluation} + errors

Design + RealizedPlan + SceneOptions
   ├─ buildScene ─► Scene (vector<Primitive>, float) ─► voxelize(3D, nz = 1) ─► sliceZ ─┐
   │                                                                                     ├─ makePlanView ─► writePlanPng
   │                                         room rectangles (2D shading) ───────────────┘       (CLI render)
   └─ buildBoxes ─► vector<SceneBox> ─► boxMaterialAt      (tests now, Phase 8 oracle later)
```
- **Ownership:** all plain values again. The graph, the metrics, the scene and the box list are built fresh from `(design, plan)` and own their vectors. Graph nodes refer to rooms by the same index as `plan.rooms`, so no pointers or ids need looking up.
- **Every new function takes `(design, plan)`,** as the validator does. P6 will extract the `Domain` interface from exactly these call shapes.
- **Nothing crosses to the GPU yet.** `Primitive` and `SceneBox` are float and trivially copyable, so they can later.

### 2.3 Why this design

- **Decision:** metrics in the design's input units, rounded to 6 decimals.
  **Reason:** the constraint example in Appendix B (`total_area le 1200`) is written in square feet for a feet design, and the agent reads the same units it wrote. Rounding matches `realize`, so the two never disagree in the last digit.
  **Rejected alternative:** always SI. Simpler for sweeps and the second domain, but a feet user would have to write `total_area le 111.48`.
  **Cost:** a metric's number depends on the file's `units`. Every metric carries its unit, and comparing two designs in different units needs a conversion. Rounding could matter for an `eq` constraint on a length; counts and 0/1 values are exact.

- **Decision:** compute metrics whenever the design parses; leave out metrics that have no value.
  **Reason:** the agent learns most from a near-miss design, and `reachable_from_entry` only means something if invalid designs get metrics. A missing metric in a constraint is already `UNKNOWN_METRIC` and makes the design infeasible (P3), so leaving one out cannot make a bad design pass.
  **Rejected alternative:** metrics only for valid designs. Cleaner, but then `reachable_from_entry` would always be 1.
  **Cost:** the metric set varies between designs, so a sweep table has gaps.

- **Decision:** circulation from room center through door midpoints to room center, with straight lines inside rooms.
  **Reason:** rooms are convex, so straight lines are exact shortest paths inside one room. It is hand-computable (the worked example above), and it gives a nonzero kitchen-to-dining distance even when they share a door.
  **Rejected alternatives:** door to door only (adjacent rooms would be 0 apart); a grid path planner over the voxelized plan (it would see furniture-free clearances, but it is far slower and has first-order staircase error); Floyd–Warshall over all pairs (fine at this size, but Dijkstra from the few sources we need is the plan's choice and scales to sweeps).
  **Cost:** walking right along a wall's face and door widths are ignored, and the room center stands in for "the room".

- **Decision:** `reachable_from_entry` from the circulation graph, which uses placed doors only.
  **Reason:** the metric then agrees with the distances: 1 exactly when every `entry_to` exists.
  **Rejected alternative:** reuse the validator's rule, where a misplaced door still connects. That would report 1 while a room has no distance.
  **Cost:** it can differ from the validator for a design that already has a door error.

- **Decision:** built-in placeholder cost rates, an optional `--cost` file, and a sample file in `tests/data/architecture/` that a test keeps equal to the built-in values.
  **Reason:** the CLI cannot reliably find a repo file at run time (the executable lives in `build/<preset>`), and the plan wants the coefficients visible and labelled.
  **Rejected alternative:** a required cost file. Every `evaluate` call would need a path.
  **Cost:** the defaults live in two places, held together only by a test.

- **Decision:** walls centered on their lines and extended by half a thickness at the ends; slabs added after the cut-outs.
  **Reason:** one rule for interior and exterior walls, closed corners, and an op order where a cut-out can only ever remove wall.
  **Rejected alternatives:** exterior walls entirely outside the footprint (rooms keep their full clear size, but interior and exterior walls follow different rules); trimming walls exactly at junctions (no overlaps, but every junction type needs its own case).
  **Cost:** wall boxes overlap at junctions, so the box list's volume is not the sum of its boxes. The agreement test therefore compares point by point, not by summing volumes.

- **Decision:** the box list cuts openings with a generic box difference applied to every wall box.
  **Reason:** that is exactly what the SDF subtract does. An opening that ends right at a wall end also eats into the crossing wall's half thickness, in both representations alike. Splitting only the opening's own wall would disagree with the SDF there.
  **Rejected alternative:** split each wall only around its own openings (the plan's wording, which is the special case).
  **Cost:** up to six pieces per cut, so the list is longer than strictly needed. It is test and oracle data, so size does not matter.

- **Decision:** neighbor massing is a `SceneOptions` input, not a schema field, in P5.
  **Reason:** the plan expects one schema revision at the end of Phase 5, and nothing reads neighbors before the sun model (P8, P9). Adding the field now would mean bumping `schema_version` and every golden file twice.
  **Rejected alternatives:** an optional `site.neighbors` field now without a version bump (against the working agreement); bumping to version 2 now.
  **Cost:** `render` cannot show neighbors from a file until the schema revision.

- **Decision:** plan view by voxelizing one 3D layer at the cut height, with core unchanged.
  **Reason:** `voxelize(Scene, GridGeometry3D)` and `sliceZ` already exist and are tested. The 2D `voxelize` samples z = 0 only, which is the top of the floor slab.
  **Rejected alternative:** add a z parameter to the 2D voxelizer (a core API change for one caller).
  **Cost:** none worth noting. One layer costs the same as a 2D grid.

### 2.4 C++ concepts used here

- **Min-heap priority queue (`Circulation.cpp`).** Dijkstra keeps the nodes still to visit in `std::priority_queue<std::pair<double, int>, std::vector<std::pair<double, int>>, std::greater<>>`. A plain `priority_queue` pops the *largest* element; `std::greater<>` flips the comparison so `top()` is the node with the *smallest* tentative distance. `std::pair` compares by its first member (the distance) first. Instead of updating a node's priority in place (which `priority_queue` cannot do), we push it again with the better distance and skip stale entries on pop (`if (d > dist[node]) continue;`). This is called lazy deletion. The rejected alternative is a `std::set` used as a decrease-key queue: correct, but more code for a graph of at most a few hundred nodes.
- **Adjacency list (`CirculationGraph::edges`).** `std::vector<std::vector<GraphEdge>>`: entry `n` lists the edges leaving node `n`. It is a value type, so the graph can be built, copied and inspected in a test without a graph library. An adjacency matrix was rejected: it is mostly empty, and Dijkstra wants "the neighbours of n", which the list gives directly.
- **`std::numeric_limits<double>::infinity()` for "unreachable".** `shortestDistances` starts every node at infinity. Infinity compares larger than any real distance, so the relaxation `if (d + e.length < dist[e.to])` needs no special case. `addCirculationMetrics` then leaves out any metric whose distance is still infinite, because `Metrics::add` rejects non-finite values (P3). `std::optional<double>` was the alternative per node, but infinity makes the inner loop simpler.
- **`std::get_if` on `Opening::where`.** The opening's `std::variant<OnExterior, BetweenRooms>` is inspected with `std::get_if<BetweenRooms>(&opening.where)`, which returns a pointer to the door's room pair, or `nullptr` for an exterior opening. It is the same pattern P4's `place` uses.
- **Default member initializers from `constexpr` constants (`SceneOptions`).** `double wallThickness = kWallThickness;` means a default-constructed `SceneOptions{}` already holds the placeholder values from `Rules.h`, and a test can override one field. The rejected alternative, a constructor with parameters, would make every call site list every value.
- **`static_cast<float>` at one boundary (`BuildScene.cpp`).** Design geometry is `double` meters. `Primitive` and `SceneBox` hold `Vec3` (float), because they are GPU data (P2). Converting in one helper (`toVec3(x, y, z)`) means both representations get identical float coordinates, so the scene and the box list can be compared exactly.
- **A struct that holds a `Grid2D` (`PlanView`).** `Grid2D<float>` has no default constructor (a size below 1 throws), so `PlanView` cannot be default-constructed either. `makePlanView` builds the grid first and returns `PlanView{geometry, std::move(values)}` by aggregate initialization. `std::move` hands over the grid's vector instead of copying it, and returning a local by value is free anyway (return-value optimization).
- **`std::uint8_t` material constants.** The material ids are `constexpr std::uint8_t`, the type `Primitive::material` and the voxel mask already use, so there are no narrowing conversions and no `enum` to cast. An `enum class Material : std::uint8_t` was rejected: every use would need a `static_cast`, and the ids are per-domain plain integers by D3.
- **`toJson` overloads chosen by argument type.** `architecture::toJson(Design)`, `toJson(RealizedPlan, Design)` and core's `toJson(Metrics)`, `toJson(Evaluation)` are overloads chosen by argument type. The CLI calls each with a fully typed argument, so there is no ambiguity.

### 2.5 Decisions for you
| # | Question | Recommended default | Cheap now, costly later? |
|---|----------|--------------------|--------------------------|
| 1 | Units of metrics | The design's input units (`ft`, `ft2` or `m`, `m2`), lengths and areas rounded to 6 decimals; ratios `1`, counts `count` | **Yes**: every constraint file and the API |
| 2 | When metrics exist | Whenever the design parses; metrics with no value are left out; validation errors go alongside | **Yes**: API |
| 3 | `count.<type>` | All 10 types always reported, 0 included | Medium: constraint files |
| 4 | Aspect ratio | Long side / short side (≥ 1) | Medium: constraint files |
| 5 | Glazing | Windows only, declared `width × (head − sill)`, over gross floor area | Medium |
| 6 | Circulation distance | Entry door midpoint (or room center) → door midpoints → room center, straight lines inside rooms | **Yes**: meaning of every circulation metric |
| 7 | `reachable_from_entry` | From the circulation graph (placed doors only) | Cheap |
| 8 | Multiple kitchens, dinings, bathrooms | Minimum over pairs; metric left out if no pair is reachable | Medium |
| 9 | Wet walls and cost formula | Wet rooms are kitchen, bathroom and laundry; wet wall = every segment (interior or exterior) touching one, counted once; formula in SI; rates 2000 per m², 1500 per m, 900 per m², unit `usd`, all placeholders | Cheap: constants and a file |
| 10 | Where the cost coefficients live | Built-in defaults in `Rules.h`, optional `--cost file`, sample `tests/data/architecture/cost_placeholder.json` kept equal by a test | Cheap |
| 11 | Extra metrics | Add `geometry.window_area` and `geometry.wet_wall_length` so the cost can be checked term by term | Cheap now, costly to remove later |
| 12 | Scene conventions | z = 0 top of floor; walls centered, 0.15 m, extended at ends; slabs 0.2 m; door height 2.1 m (doors have no head in the schema); materials wall 1, floor 2, roof 3, neighbor 4 | **Yes**: P8 to P16 render and analyse this scene |
| 13 | Neighbor massing | `SceneOptions` only in P5; the schema field waits for the end-of-phase schema revision | Medium |
| 14 | Box-list oracle | Shares the wall layout step with the SDF; cut-outs by generic box difference; float coordinates | Medium: Phase 8's oracle |
| 15 | Plan cut height | 1.2 m above the floor, so both doors and windows (sill below 1.2 m) show as gaps. The plan says "just above the floor", which at, say, 0.1 m would show doors only | Cheap |
| 16 | CLI shapes | `evaluate <design> [--constraints f] [--cost f]`; `render <design> --view plan --out f`; both answer for invalid designs too | **Yes**: API until P17 freezes it |
| 17 | Task order | As planned, P5.1 → P5.7, each task with its own unit tests; P5.7 adds the goldens and the cross-checks | Cheap |

### 2.6 How it will be tested

All in `TEST_SUITE("gate_p5")`, plus three CLI ctest entries with label `gate_p5`.

**Tolerances.**
- **Meter designs with binary-exact sizes** (`four_rooms_m.json` and new ones like it): areas, counts, coverage and ratios exactly; anything with a square root (circulation) to 1e-12 relative.
- **Feet designs:** metrics go through 0.3048 and the 6-decimal rounding, so they are checked to **5e-7 in the input unit** (half a rounding step) against hand values.
- **Scene vs box list:** **exact** agreement of material, at every sampled point farther than 1e-4 m from every box face. The two use identical float coordinates, so they can only disagree at a face, where the two float formulas round differently.
- **Wall volume:** for a single room with whole-meter sides and no openings, on a grid whose cell faces line up with the wall faces (0.05 m cells, origin chosen to match), the voxel count is exact: `2 t (W + D) H / dx³`, with t = 0.15 m.
- No tolerance is loosened after the fact.

**P5.1 Geometry metrics:**
- `four_rooms_m.json`: `total_area` 80, `lot_coverage` 80/192, `geometry.min_room_dim` 3, aspects 4/3 and 1.75, `count.entry` 1, `count.bathroom` 0, `rooms.living.glazing_ratio` 2.16/28, `rooms.kitchen.glazing_ratio` 0, `geometry.window_area` 3.96.
- `six_rooms_ft.json` and the Appendix A design: the same metrics, in feet, against hand values.
- Every metric name passes `isValidMetricName`, and every unit is one of `ft`, `ft2`, `m`, `m2`, `1`, `count`, `usd`.

**P5.2 Circulation:**
- The worked example above, every `entry_to`, including the through-the-wall trap for `bed1`.
- A design with a kitchen, a dining room, two bedrooms and two bathrooms, for `kitchen_to_dining` and both `bed_to_bath`, against hand paths.
- `appendix_a.json` (bed1 has no door): `reachable_from_entry` 0 and no `circulation.entry_to.bed1`. `appendix_a_connected.json`: 1.
- `shortestDistances` on a hand-built graph, including an unreachable node (infinity) and a shorter path with more edges.

**P5.3 Cost:**
- `four_rooms_m.json`: `geometry.wet_wall_length` 14, `cost.estimate` 184 564.
- The same house written in feet gives the same `cost.estimate` to 1e-6 relative.
- A wall between a kitchen and a bathroom is counted once.
- `cost_placeholder.json` parses to exactly `placeholderCostModel()`. Missing, unknown and negative fields give `MISSING_FIELD`, `UNKNOWN_FIELD` and `INVALID_VALUE` with paths.

**P5.4 Scene:**
- Hand-checked points in `four_rooms_m.json`: inside a wall (material 1), in a room (0), in a door gap below 2.1 m (0), above it (1), in a window gap (0), below its sill (1), the floor slab (2), the roof (3), and the exterior corner filled (1).
- The exact wall-volume count for a single room (above).
- A neighbor box appears outside the lot edge on its side, and only when given.

**P5.5 Plan view:**
- The plan grid of `four_rooms_m.json`: a wall line is 1.0, the d1 and w1 gaps show floor, room interiors are 0.45, the street side is at the bottom.
- `writePlanPng` writes `gate_p5_plan_four_rooms.png` and `gate_p5_plan_appendix_a.png` to `MORPHOGEN_TEST_OUTPUT_DIR` for checking by eye. They are not golden files.

**P5.6 CLI** (ctest entries, regex on stdout):
- `gate_p5_cli_evaluate`: `evaluate four_rooms_m.json` matches `"total_area"` and `"ok":true`.
- `gate_p5_cli_constraints`: `evaluate four_rooms_m.json --constraints four_rooms_constraints.json` matches `"feasible":true`.
- `gate_p5_cli_render`: `render four_rooms_m.json --view plan --out <build>/gate_p5_cli_plan.png` matches `"ok":true`.

**P5.7 Goldens and cross-checks:**
- Every golden design's full metric set against hand values. The hand calculations are written down in `docs/validation.md`, since test files carry no comments.
- Scene vs box list on every golden design: a 0.05 m 3D grid over the whole house plus 100 000 seeded random points, exact material agreement away from faces (above). The number of skipped near-face points is printed, so a bug that pushes every point onto a face would show.

## 3. Your decisions (filled in after review)
All 17 recommended defaults were accepted on 2026-12-08.

| # | Decision | Notes |
|---|----------|-------|
| 1 | Accepted as recommended | |
| 2 | Accepted as recommended | |
| 3 | Accepted as recommended | |
| 4 | Accepted as recommended | |
| 5 | Accepted as recommended | |
| 6 | Accepted as recommended | |
| 7 | Accepted as recommended | |
| 8 | Accepted as recommended | |
| 9 | Accepted as recommended | |
| 10 | Accepted as recommended | |
| 11 | Accepted as recommended | |
| 12 | Accepted as recommended | |
| 13 | Accepted as recommended | |
| 14 | Accepted as recommended | |
| 15 | Accepted as recommended | |
| 16 | Accepted as recommended | |
| 17 | Accepted as recommended | |

## 4. As built (written AFTER the tasks land)
### P5.1 Geometry, program and glazing metrics
- **Deviations from the proposal, and why:**
  - **`PlanMetrics.h` declares only `addGeometryMetrics` for now.** `addCirculationMetrics`, `addCostMetrics` and `computeMetrics` arrive with P5.2 and P5.3, because `computeMetrics` takes a `CostModel`, which does not exist yet.
  - **A room id used twice gets no `rooms.<id>.*` metrics.** The proposal did not cover it. Such a design still parses (the validator reports `DUPLICATE_ID`), and adding the same name twice would make `Metrics::add` throw `std::logic_error`, which the CLI would turn into `INTERNAL_ERROR`. The per-room value is ambiguous, so it is left out, which matches decision 2. `total_area`, the counts and `geometry.*` still include both rooms.
  - **`geometry.min_room_dim` is added only if there is at least one room.** A parsed layout always has one, so this guard never fires in practice.
  - **The unit strings come from `spelling(LengthUnit)`** (`ft`, `m`) with `2` appended for areas, so they cannot disagree with the design file's own `units` word.
- **Files changed:**
  - New: `src/domains/architecture/PlanMetrics.h`, `.cpp`, `tests/domains/architecture/test_plan_metrics.cpp`.
  - `CMakeLists.txt`: `PlanMetrics.cpp` in `morphogen_domains`, the test file in `morphogen_tests`, and the `gate_p5` ctest entry with `LABELS gate_p5`.
  - Docs: `docs/architecture.md` (architecture metrics), `CLAUDE.md` (phase 5, files, gate_p5), `docs/PLAN.md` (tracker), this note.
- **Tests run, with real numbers:**
  - **`windows-msvc-debug`:** build with no warnings. `morphogen_tests --test-suite=gate_p5`: `test cases: 5 | 5 passed`, `assertions: 271 | 271 passed`. Full ctest: `100% tests passed, 0 tests failed out of 13`.
  - **`ci-windows`** (Release, warnings as errors, bounds checks on): no warnings, `100% tests passed, 0 tests failed out of 13`.
  - **What the cases check:** every geometry metric of `four_rooms_m.json` exactly (areas, coverage 80/192, minimum side 3, aspects 4/3 and 1.75, window area 3.96, counts) and its glazing ratios to 1e-12 relative; `six_rooms_ft.json` and `appendix_a.json` in feet to 5e-7 ft or ft² against hand values (for example total 1200 ft², minimum side 8 ft for the bath, living glazing 24/216); all 10 `count.*` present, every name valid, every unit in the allowed set, and exactly 4 + 3 × rooms + 10 metrics; and a duplicated id that leaves out that id's room metrics without throwing.
  - The `ci-linux` (gcc) preset was not run here; CI runs it.
- **Known limitations:**
  - Glazing counts a window's declared size even if the validator rejects its placement. The validator already reports such a window.
  - A window on an unknown room still counts toward `geometry.window_area` but toward no room's glazing ratio.
- **How to change each decision later:**
  - **Units (1):** `addGeometryMetrics` converts through `toOutputLength` and `toOutputArea`. Switching to SI means passing `LengthUnit::Meters` there and changing the unit strings, plus every golden value in feet.
  - **Counts (3), aspect (4), glazing (5):** each is a few lines in `addGeometryMetrics`, plus the matching test values.

### P5.2 Circulation
- **Deviations from the proposal, and why:**
  - **A door node's rooms come from its wall** (`wall.low`, `wall.high`), not from the ids in the file. The placement already resolved them, so the graph needs no id lookups, and an exterior door automatically gets exactly one room.
  - **The entry node is the first opening that is a door, sits on an exterior wall, and has the entry's id, provided it was placed.** If the entry door is misplaced (for example `OutOfRange`), `entryNode` is −1, `reachable_from_entry` is 0 and no `entry_to` metric exists. The validator reports the misplaced door.
  - **A room with a duplicated id gets no `entry_to` and no `bed_to_bath`,** for the same reason as in P5.1. It is still a node, so paths can pass through it, and it still counts as a kitchen, dining room or bathroom target.
  - **`shortestDistances` throws `std::invalid_argument` for a source outside the graph.** The proposal did not say. Only engine code calls it, so a bad source is a bug.
  - **A new golden design, `circulation_m.json`,** covers kitchen-to-dining and two bedrooms whose nearest bathroom is reached by different paths. Its hand calculation is in `docs/validation.md`.
  - **`computeMetrics` still waits for P5.3**, because it takes the cost model.
- **Files changed:**
  - New: `src/domains/architecture/Circulation.h`, `.cpp`, `tests/domains/architecture/test_circulation.cpp`, `tests/data/architecture/circulation_m.json`.
  - Edited: `src/domains/architecture/PlanMetrics.h`, `.cpp` (`addCirculationMetrics`), `CMakeLists.txt` (the two new files).
  - Docs: `docs/architecture.md` (circulation section), `docs/validation.md` (hand-computed distances), `CLAUDE.md`, `docs/PLAN.md` (tracker), this note.
- **Tests run, with real numbers:**
  - **`windows-msvc-debug`:** no warnings. `morphogen_tests --test-suite=gate_p5`: `test cases: 13 | 13 passed`, `assertions: 393 | 393 passed` (8 new cases). Full ctest: `100% tests passed, 0 tests failed out of 13`.
  - **`ci-windows`** (warnings as errors): no warnings, `100% tests passed, 0 tests failed out of 13`.
  - **What the cases check:**
    - Dijkstra on a hand-built graph: a 3-edge path (3) beats a direct edge (10), an isolated node is infinity, and a bad source throws.
    - The `four_rooms_m` graph layout: room centers first, then doors in file order. The entry node is 4 and has 3 edges.
    - Every `entry_to` in `four_rooms_m`, including bed1 at 5 + √16.25, which is longer than the straight line through the wall.
    - The full `circulation_m` table.
    - `appendix_a` (bed1 has no door): 0 and no `entry_to.bed1`; `appendix_a_connected`: 1.
    - An interior door named as the entry gives 0 and no distances.
    - A door pushed out of range disconnects bed1.
    - The six_rooms_ft entry room is 6 ft from its door.
  - `ci-linux` (gcc) was not run here.
- **Known limitations:**
  - Door width is ignored: a path goes through the door's midpoint, so a 0.9 m door and a 3 m opening cost the same.
  - The room center stands in for the room, so a long thin room's distance depends on where its center is.
  - `shortestDistances` runs once from the entry, once per kitchen and once per bedroom. That is at most about 65 runs on a graph of a few hundred nodes, well under a millisecond.
- **How to change each decision later:**
  - **The distance rule (6):** the end points are chosen in `addCirculationMetrics` (room-center node indices), and the node positions in `buildCirculationGraph`. For door-to-door distances, start from a room's door nodes instead of its center.
  - **Reachability from the validator's rule (7):** add unplaced doors as edges of length 0 between the two room centers. Distances would then be wrong for those rooms, which is why this was not chosen.
  - **Multiple-room pairs (8):** `nearestOfType` takes the minimum; an average or a maximum is a one-line change.

### P5.3 Cost
- **Deviations from the proposal, and why:**
  - **Two new public functions in `Cost.h`.**
    - `windowArea(const Opening&)` is an overload next to `windowArea(const Design&)`. `PlanMetrics.cpp` now uses it instead of its own private `windowAreaOf`, so the window formula exists once.
    - `estimateCost(cost, floorAreaM2, wetWallM, windowAreaM2)` is the formula on its own, so a test can switch each rate to 1 and the others to 0 and check each term separately.
  - **`kCostSchemaVersion = 1`** in `Cost.h`, beside the parser, like `kDesignSchemaVersion`.
  - **`kPlaceholderCurrency`** joined the three rates in `Rules.h`, so every placeholder value lives in one place.
  - **Rules the proposal left open:**
    - `currency` must be lowercase letters only, because it becomes the metric unit.
    - A rate of 0 is allowed (it switches that term off), and only negative rates are `INVALID_VALUE`.
    - `kind` must be `"architecture_cost"`, so a constraint file passed by mistake to `--cost` is rejected at `/kind`.
  - **`cost.estimate` is not rounded.** Rounding to 6 decimals is for lengths and areas in input units, and the cost has neither.
- **Files changed:**
  - New: `src/domains/architecture/Cost.h`, `.cpp`, `tests/domains/architecture/test_cost.cpp`, `tests/data/architecture/cost_placeholder.json`.
  - Edited:
    - `src/domains/architecture/Rules.h`: the placeholder constants.
    - `src/domains/architecture/PlanMetrics.h`, `.cpp`: `addCostMetrics`, `computeMetrics`, and the window formula now taken from `Cost.h`.
    - `CMakeLists.txt`.
  - Docs: `docs/architecture.md` (cost section and cost-file table), `CLAUDE.md`, `docs/PLAN.md` (tracker), this note.
- **Tests run, with real numbers:**
  - **`windows-msvc-debug`:** no warnings. `morphogen_tests --test-suite=gate_p5`: `test cases: 21 | 21 passed`, `assertions: 591 | 591 passed` (8 new cases). Full ctest: `100% tests passed, 0 tests failed out of 13`.
  - **`ci-windows`** (warnings as errors): no warnings, `100% tests passed, 0 tests failed out of 13`.
  - **What the cases check:**
    - **The sample file** parses to exactly `placeholderCostModel()`.
    - **Each cost-file error has its code and path:** missing rate, unknown field, negative rate, string rate, wrong `kind`, bad currency, schema version 2, and a non-object. A zero rate with no `note` is accepted.
    - **`four_rooms_m`:** wet wall exactly 14 m and `cost.estimate` 184 564 (to 1e-9 relative, because the window height 2.1 − 0.9 is not exact in binary).
    - **Units:** the same plan labelled feet gives a bit-identical cost and a wet wall of 14 / 0.3048 ft.
    - **A wall shared by two wet rooms is counted once:** entry turned into a bathroom gives 25 m, not 28.
    - **`six_rooms_ft`:** wet wall 100 ft (kitchen 48 + bath 52).
    - **Each term on its own:** 80, 14 and 3.96.
    - **`computeMetrics`** equals the three adders run by hand, name for name and value for value.
  - `ci-linux` (gcc) was not run here.
- **Known limitations:**
  - The cost is a placeholder model: floor area, wet wall and windows only. It ignores walls, doors, roof, foundations and region.
  - Exterior walls of wet rooms count as wet wall (decision 9), even though plumbing usually runs in interior walls.
  - The CLI's `--cost` option arrives in P5.6.
- **How to change each decision later:**
  - **Rates and currency (9):** edit the four constants in `Rules.h` and `cost_placeholder.json` together. A test fails if they drift apart.
  - **Interior-only wet walls (9):** add `!wall.exterior()` to the test in `wetWallLength`, and update the two wet-wall test values.
  - **A new cost term:** add a field to `CostModel` and to the file (a schema change, so bump `kCostSchemaVersion`), a parameter to `estimateCost`, and a test for the term on its own.

### P5.4 Scene
- **Deviations from the proposal, and why:**
  - **`subtractBox(solid, hole, out)` is public** in `BuildScene.h`, so the box difference has its own unit test: a hole apart, touching, inside, through, and covering the whole box. The proposal had it as an internal step of `buildBoxes`.
  - **`kCutoutMargin` (1 cm) is a named constant in `Rules.h`,** beside the other placeholder sizes. It was only a number in the proposal.
  - **The order of the 6 pieces** is fixed: x slabs first, then y, then z, each clipped to what is left. The pieces never overlap each other.
  - **Skipped cut-outs:** a window with `head <= sill` (which the validator rejects) cuts nothing, instead of making `makeBox` throw. Rendering an invalid design must not crash with `INTERNAL_ERROR`. A window reaching below the floor or above the ceiling is cut from just below 0 or to just above the ceiling. The slabs are added after the cut-outs, so they stay whole.
  - **`SceneOptions` is checked:** non-positive or non-finite sizes throw `std::invalid_argument`, because they would make `makeBox` fail later with a less useful message.
  - **The scene-vs-box-list agreement on every golden design stays in P5.7,** as planned. P5.4 checks both representations against the same hand-picked points instead.
- **Files changed:**
  - New: `src/domains/architecture/BuildScene.h`, `.cpp`, `tests/domains/architecture/test_build_scene.cpp`.
  - Edited: `src/domains/architecture/Rules.h` (sizes and material ids), `CMakeLists.txt`.
  - Docs: `docs/architecture.md` (scene section), `CLAUDE.md`, `docs/PLAN.md` (tracker), this note.
- **Tests run, with real numbers:**
  - **`windows-msvc-debug`:** no warnings. `morphogen_tests --test-suite=gate_p5`: `test cases: 29 | 29 passed`, `assertions: 709 | 709 passed` (8 new cases). The `gate_p5` ctest entry takes 0.99 s. Full ctest: `100% tests passed, 0 tests failed out of 13`.
  - **`ci-windows`** (warnings as errors): no warnings, `100% tests passed, 0 tests failed out of 13`. `gate_p5` takes 0.08 s.
  - **What the cases check:**
    - **15 hand-picked points in `four_rooms_m`, each checked in both the SDF scene and the box list:**
      - inside a wall and in room air;
      - in the d2 door gap and above it;
      - in the w1 window gap, below its sill and above its head;
      - the floor slab, the floor under the exterior door, the exterior door gap, the roof and outside;
      - the filled exterior corner at (1.95, 2.95);
      - the floor edge at the outer wall face, 1.925 m.
    - **The roof can be left out,** and the floor stays.
    - **Primitive order:** walls, then exactly one subtract per opening, then floor and roof.
    - **The exact wall volume of `single_room.json` with its openings removed:** 90 720 cells (1 680 per 0.05 m layer × 54 layers, that is 2 × 0.15 × (6 + 8) × 2.7 = 11.34 m³). It is exact because the grid origin (1.025, 2.025, 0) puts every wall face on a cell boundary.
    - **Neighbors:** all four sides, their height and depth limits, none by default.
    - **Bad options throw.**
    - **A window with `head <= sill`** builds without throwing and leaves the wall solid.
    - **`subtractBox`:**
      - **no overlap** leaves 1 box, and a touching hole also leaves 1;
      - **an inner hole** leaves 6 pieces with volume 63 of 64;
      - **a through hole** leaves 4 pieces, 48;
      - **a covering hole** leaves nothing.
  - `ci-linux` (gcc) was not run here.
- **Known limitations:**
  - **Placeholder sizes.** Wall thickness, slab thickness and door height are placeholders and are not in the design file.
  - **No door or window frames, and no glass.** Openings are open holes (D6).
  - **Overlapping wall boxes.** Wall boxes overlap at junctions, so the box list's volume is not the sum of its boxes. P5.7 compares the two representations point by point.
  - **Shared layout step.** The SDF scene and the box list share the wall layout, so the box list cannot catch a wrongly placed wall. The hand-picked points do.
- **How to change each decision later:**
  - **Sizes and materials (12):** the constants in `Rules.h`, which feed `SceneOptions`'s defaults. Tests use the constants, so most follow automatically. The hand-picked points that sit near a wall face (the corner and the slab edge) would need new coordinates.
  - **Walls outside the footprint instead of centered:** change `wallBox` and the slab extent in `layOut`, and the corner and slab-edge points in the test.
  - **Neighbors in the design file (13):** parse them into a `vector<Neighbor>` and pass it as `SceneOptions::neighbors`. `buildScene` does not change.

### P5.5 Plan view
- **Deviations from the proposal, and why:**
  - **The five shades are named constants** (`kPlanGround`, `kPlanLot`, `kPlanRoom`, `kPlanNeighbor`, `kPlanWall`) in `PlanView.h`, so tests compare against names instead of bare numbers.
  - **A size cap, `kMaxPlanCells` = 16 million cells,** is new. A design file with a huge lot would otherwise allocate gigabytes. Above the cap `makePlanView` throws `std::invalid_argument` before allocating. P5.6 must turn that into an envelope error for the `render` command, not `INTERNAL_ERROR`.
  - **The extent also includes the outer wall faces and the neighbors,** not only the lot. A footprint touching the lot edge (setback 0) would otherwise lose half a wall at the image edge.
  - **The view options are checked:** a cut height or `dx` that is not positive and finite, or a negative margin, throws.
  - **A third PNG** (`circulation_m`) is written beside the two planned, because it has the most doors.
- **Files changed:**
  - New: `src/domains/architecture/PlanView.h`, `.cpp`, `tests/domains/architecture/test_plan_view.cpp`.
  - Edited: `CMakeLists.txt`.
  - Docs: `docs/architecture.md` (plan view section), `CLAUDE.md`, `docs/PLAN.md` (tracker), this note.
- **Tests run, with real numbers:**
  - **`windows-msvc-debug`:** no warnings. `morphogen_tests --test-suite=gate_p5`: `test cases: 36 | 36 passed`, `assertions: 771 | 771 passed` (7 new cases). The `gate_p5` ctest entry takes 3.41 s. Full ctest: `100% tests passed, 0 tests failed out of 13`.
  - **`ci-windows`** (warnings as errors): no warnings, `100% tests passed, 0 tests failed out of 13`. `gate_p5` takes 0.26 s.
  - **What the cases check:**
    - **Grid size:** `four_rooms_m` gives 280 × 360 cells from (−1, −1).
    - **12 probe points:** walls, both sides of the d2 and d0 door gaps and of the w1 window gap (room inside, lot outside), rooms, lot and ground.
    - **A cut at 0.5 m** shows w1 as wall and d2 still open.
    - **Neighbors:** a left neighbor widens the view to x0 = −4 (340 cells) and shows as 0.8 only when it is taller than the cut.
    - **Orientation:** in the colorized image the front wall is near the bottom and the bottom row is ground.
    - **Bad options throw,** including a 0.001 m cell that would exceed the cap.
    - **The three PNGs are written.**
  - **Checked by eye** (the gate's second condition), `build/windows-msvc-debug/test_output/`:
    - `gate_p5_plan_four_rooms.png`: the street is at the bottom, and the entry door is in the front wall at bottom left. d1, d2 and d3 are where the design puts them, w1 is in living's left wall and w2 in bed1's rear wall.
    - `gate_p5_plan_circulation.png`: all seven doors match.
    - `gate_p5_plan_appendix_a.png`: bed1 at top right has no door, matching its `UNREACHABLE_ROOM` error.
    - None is mirrored.
  - `ci-linux` (gcc) was not run here.
- **Known limitations:**
  - **Wall lines are 3 or 4 pixels thick.** With the default 1 m margin and 0.05 m cells, a 0.15 m wall's faces fall exactly on cell centers, so rounding decides whether the two edge cells count as wall. This is cosmetic and does not affect any metric.
  - **No labels, legend or door swings.** Room names are not drawn, so identifying rooms needs the design file beside the picture.
  - **The plan PNG does not show the circulation graph.** The gate's failure hint ("check the graph edges against the plan PNG") works through the door gaps, which are visible.
- **How to change each decision later:**
  - **Cut height (15):** `PlanViewOptions::cutHeight`. P5.6 could expose it as a CLI option.
  - **Colors:** the five `kPlan...` constants. A categorical palette would need a new colormap in core.
  - **Wall thickness on screen:** a margin that is not a multiple of half a cell, or a finer `dx`.

### P5.6 CLI
- **Deviations from the proposal, and why:**
  - **Every input file is read first.** If any of them fails (design, cost or constraints), all their errors are reported and nothing is computed, so a broken cost file never gives metrics with a silently missing `cost.estimate`. The data is then `{"valid": null, "metrics": null, "evaluation": null}`. `null` means "not checked", which differs from `false` ("checked and invalid").
  - **Errors from the cost and constraint files have `in '<file>': ` in front of their message.** Their `path` points into that file, and without the prefix it would look like a path into the design. The design's own errors are unchanged, so `validate` and `realize` print exactly what they did before.
  - **`render` uses `path`, not `out`, in its data,** to match `debug-pattern`. It reports `dx_m` and `cut_height_m` (meters, named so) rounded to 6 decimals, because `dx` is a `float` and would print as 0.05000000074505806.
  - **New error code `RENDER_TOO_LARGE`** (path `/site/lot`). P5.5 promised that the size cap would not become `INTERNAL_ERROR`.
    - **`planViewGeometry` and `cellCount`** are new in `PlanView.h`, so the CLI can check the size before rendering anything.
    - **`cellsAlong` clamps to `INT_MAX`,** so an absurd lot cannot overflow `int`.
  - **A shared option parser (`parseCommandArgs`)** takes one design file plus named options, in any order. A repeated option is `INVALID_ARGUMENT`. `validate` and `realize` keep their old parsing, so their behaviour is unchanged.
  - **Seven CLI ctest entries instead of three:** evaluate, constraints, cost, invalid design, unknown metric, render, and a bad `--view`.
- **Files changed:**
  - New: `tests/data/architecture/four_rooms_constraints.json`.
  - Edited:
    - `src/cli/main.cpp` (`evaluate`, `render`, the option parser, `loadDesignFile`).
    - `src/domains/architecture/PlanView.h`, `.cpp` (`planViewGeometry`, `cellCount`, the clamp).
    - `CMakeLists.txt` (seven `gate_p5_cli_*` entries).
  - Docs: `docs/architecture.md` (CLI section), `CLAUDE.md`, `docs/PLAN.md` (tracker), this note (including the schema revision candidates below).
- **Tests run, with real numbers:**
  - **`windows-msvc-debug`:** no warnings. `ctest -L gate_p5`: 8/8 passed (the doctest suite in 3.35 s, the seven CLI entries in 0.01 to 0.29 s). Full ctest: `100% tests passed, 0 tests failed out of 20`.
  - **`ci-windows`** (warnings as errors): no warnings, `100% tests passed, 0 tests failed out of 20`.
  - **The first run failed two regexes** (`Unmatched []`). I had written `\[` where CMake needs `\\[` in the source file, as the gate_p4 lines do. I fixed the two lines; no test or tolerance changed.
  - **Edge cases run by hand,** each giving a clean envelope and exit 0:
    - **A repeated `--cost`** gives `INVALID_ARGUMENT`.
    - **The constraint file passed as `--cost`** gives 7 errors (unknown `hard` and `soft`, missing `kind`, `currency` and the three rates), all prefixed with the file name, and `metrics: null`.
    - **`render` without `--view`** gives `MISSING_ARGUMENT`.
    - **A missing constraint file** gives `READ_FAILED`.
    - **A 1200 × 1600 m lot** gives `RENDER_TOO_LARGE`, "24040 x 32040 cells", at `/site/lot`.
    - **`evaluate` with no arguments** gives `MISSING_ARGUMENT`.
  - **Real output** of `evaluate four_rooms_m.json --constraints four_rooms_constraints.json`: feasible, with all four hard clauses passed (`circulation.entry_to.bed1` 9.031129 ≤ 10). The soft score is −16.9135 (cost −18.4564, glazing +1.5429).
  - `ci-linux` (gcc) was not run here.
- **Known limitations:**
  - `render` has no options for cut height, cell size or neighbors yet. They use the P5.5 defaults.
  - The CLI logic lives in `main.cpp`, so it is tested only through ctest regexes, not doctest.
- **How to change each decision later:**
  - **More views (P14):** add to the `--view` check in `runRender`.
  - **Render options:** add names to the `parseCommandArgs` list and copy them into `PlanViewOptions`.

### P5.7 Goldens and cross-checks
- **Deviations from the proposal, and why:**
  - **The scene-vs-box-list cases have their own ctest entry,** `gate_p5_scene_agreement`, with labels `gate_p5` and `slow`. The main `gate_p5` entry excludes them with `--test-case-exclude`.
    - **Why:** they sample 17 M points and take 48 s in Debug, against 3.6 s for the rest of `gate_p5`. The working agreement says long tests get the label `slow`.
    - **What still runs them:** `ctest -L gate_p5` runs both entries, so the gate itself is unchanged. `ctest -LE slow` skips this one.
  - **Two point sets with different extents.** The 0.05 m grid covers the house only: every box except neighbors, plus 0.1 m. The 100 000 random points cover everything, neighbors included. A grid over the 9 m-tall neighbor case was 28 M points on its own (2 m 17 s in Debug for the first draft).
  - **"Near a face" means:** within 1e-4 m of the surface of any box in the box list (inside the box grown by 1e-4, and not inside it shrunk by 1e-4). Every material boundary of the SDF scene is also a box-list face, so these faces are enough.
  - **Coverage checks the proposal did not list:**
    - fewer than 1 % of points skipped;
    - air, wall, floor and roof each seen at least once;
    - neighbor material seen exactly when neighbors are given.
  - **An extra case,** `four_rooms_m` with a neighbor on each of the four sides, because no golden design file has neighbors (decision 13).
  - **The metric tables check the full set.** Each design's names must match the table exactly, with nothing missing and nothing extra. Each value and unit is checked under one of three rules: exact, 1e-12 relative, or 5e-7 in the input unit (Section 2.6).
- **Files changed:**
  - New: `tests/domains/architecture/test_golden_metrics.cpp`.
  - Edited: `CMakeLists.txt` (the test file, the `gate_p5` exclusion and the `gate_p5_scene_agreement` entry).
  - Docs: `docs/validation.md` (hand values for all seven designs, the agreement table, the mutation check), `CLAUDE.md`, `docs/PLAN.md` (tracker), this note.
  - No source file changed, and no golden design was added.
- **Tests run, with real numbers:**
  - **`windows-msvc-debug`:** no warnings.
    - `gate_p5` (doctest): `test cases: 42 | 42 passed`, `assertions: 1480 | 1480 passed`, 3.59 s.
    - `gate_p5_scene_agreement`: `test cases: 2 | 2 passed`, `assertions: 88 | 88 passed`, 48.4 s.
    - `ctest -L gate_p5`: 9/9 passed. Full ctest: `100% tests passed, 0 tests failed out of 21`.
  - **`ci-windows`** (Release, warnings as errors): no warnings, `100% tests passed, 0 tests failed out of 21`. `gate_p5` took 0.28 s and `gate_p5_scene_agreement` 3.22 s.
  - **The metric tables:**
    - **Size:** single_room 21 metrics, two_rooms 25, four_rooms_m 33, six_rooms_ft 43, circulation_m 48, appendix_a 28, appendix_a_connected 29.
    - **Result:** every value matched the hand calculation on the first run.
    - **New hand values** (the rest were already tested): the six_rooms_ft distances, including `bed_to_bath` for both bedrooms; two_rooms' √7.25 + 3; Appendix A's √84.52 + √121.32 and 22.4 for the connected bed1; wet wall 50 m in circulation_m; and the cost of every design.
  - **Scene vs box list:**
    - **Result:** 0 disagreements in 19.1 M compared points. Between 40 and 2 322 points per design were skipped near a face. The per-design table is in `docs/validation.md`, and it is identical in Debug and Release.
    - **Mutation check** (by hand, not committed): a box list built without the openings gave 5 689 to 21 316 disagreements per design, so a missing cut-out is caught.
  - `ci-linux` (gcc) was not run here.
- **Known limitations:**
  - **Shared layout step.** The agreement test cannot catch a misplaced wall, because both representations get the walls from the same layout step. The P5.4 hand-checked points cover that.
  - **Face margin.** Points within 1e-4 m of a face are not compared, so a disagreement thinner than that would go unseen. Float rounding of a face is about 1e-6 m here.
  - **Slow in Debug.** The agreement test takes 48 s there. It is a fixed point set, so it does not get slower as the code grows, but it will grow with each new golden design.
  - **Hand values are only as good as the hand calculation.** Each one is written out in `docs/validation.md` so it can be re-checked.
- **How to change each decision later:**
  - **A new golden design:** add it to `kGoldenDesigns` (the agreement check), and add a full metric table with its hand calculation in `docs/validation.md`.
  - **A new metric** (P9 sun hours): every full-set table fails with "unexpected metric" until the new names and values are added. That is deliberate.
  - **A faster agreement test:** a coarser grid, or fewer random points. That would be a deliberate loss of coverage, so it needs your OK.

## Schema revision candidates (end of Phase 5)
Appendix A expects one revision of the design schema at the end of Phase 5. These items are recorded for it. Each one needs its own proposal and review before code, a `schema_version` bump and updated golden files (working agreement).

1. **Neighbor massing in the file** (decision 13). Parse `site.neighbors` into `SceneOptions::neighbors`.
2. **Open walls and wide openings** (raised in review on 2026-12-08: a kitchen–living room with no wall between them, or a cut-out larger than a door).
   - **Today:** a door may already be as wide as its shared wall. That reads as open in the plan view, but a lintel stays above 2.1 m, circulation still goes through the midpoint, and the wall still counts as wet wall.
   - **Proposal sketch:**
     - **Schema:** a new kind, `{"kind": "opening", "between": [a, b], "width"?, "head"?}`. `width` defaults to the whole shared wall, and `head` to the ceiling, so the default is "no wall".
     - **Scene:** a full opening drops that wall box, and a partial one is a taller, wider cut-out.
     - **Circulation:** a path may cross an opening anywhere along its span, not only at its midpoint. Two points on opposite sides are joined straight if that line crosses the span, otherwise around the nearer end. This also makes ordinary door width count. Merging the two rooms was rejected: their union can be L-shaped, and a straight line across it can pass through another wall.
     - **Validator:** another opening on an open wall is `OPENINGS_OVERLAP`.
     - **Metrics:** the rooms stay separate (areas, types, counts unchanged), and an open wall is left out of `geometry.wet_wall_length`.

## Follow-up proposal: P5.8 glazing minimums

Status: confirmed (2026-12-12).

### 1. Goal in plain language
**The problem.** Today a design can leave a bedroom or a living room with no window, and nothing says so. The plan PNGs made this visible: appendix_a's bed1 and both bedrooms of circulation_m have no windows. `rooms.<id>.glazing_ratio` exists, but a constraint on it has to name each room by id, so it does not carry over to the next design.

**The fix.** Each room type gets a minimum glazing ratio, and two new metrics summarize the whole design:
- `glazing.rooms_below_min`: how many rooms fall short.
- `glazing.min_habitable_ratio`: the worst ratio among rooms that need light.

One constraint, `glazing.rooms_below_min le 0`, then works for any design, and the agent sees a windowless bedroom as a failing constraint (D7). Windowless halls, entries, storage and bathrooms stay fine.

### 2. Proposal

#### 2.1 What will be built

| File | Change |
|---|---|
| `src/domains/architecture/Rules.h` | `kMinimumGlazing` table, `minimumGlazing(type)`, `isHabitable(type)`, `kGlazingTolerance` |
| `src/domains/architecture/Cost.h`, `.cpp` | `roomWindowAreas(design, plan)`, the per-room window area now computed inside `addGeometryMetrics` |
| `src/domains/architecture/PlanMetrics.h`, `.cpp` | `addGlazingRuleMetrics`, called by `computeMetrics` as a fourth adder |
| `tests/domains/architecture/test_plan_metrics.cpp` | new P5.8 cases |
| `tests/domains/architecture/test_golden_metrics.cpp`, `test_cost.cpp` | the two new metrics in every full-set table, and the fourth adder in the `computeMetrics` check |
| `docs/architecture.md`, `docs/validation.md` | the rule and the hand values |

**`Rules.h` additions** (the comments are for this note only):
```cpp
struct MinimumGlazing
{
    RoomType type;
    double ratio;      // window area / floor area, 0 = no minimum
};

constexpr std::array<MinimumGlazing, kRoomTypeCount> kMinimumGlazing = {{
    {RoomType::Living, 0.08},
    {RoomType::Kitchen, 0.08},
    {RoomType::Dining, 0.08},
    {RoomType::Bedroom, 0.08},
    {RoomType::Bathroom, 0.0},
    {RoomType::Entry, 0.0},
    {RoomType::Hall, 0.0},
    {RoomType::Office, 0.08},
    {RoomType::Laundry, 0.0},
    {RoomType::Storage, 0.0},
}};

constexpr double kGlazingTolerance = 1e-9;

constexpr double minimumGlazing(RoomType type);   // the table entry
constexpr bool isHabitable(RoomType type);        // minimumGlazing(type) > 0
```
- **Placeholder values.** The 0.08 values are labelled placeholders, like the cost rates. They are modelled on the US IRC (habitable rooms need glazing of about 8 % of floor area, and its "habitable" means living, sleeping, eating and cooking). I have not checked that against the code text, so neither the table nor the docs will claim code compliance. Before any value is described as "per code", it gets verified against the source, as the working agreement requires.
- **The table rule.** A `static_assert` checks the table is in enum order and every ratio is in [0, 1). This is the same pattern as `kMinimumSides`.

**`Cost.h` addition:**
```cpp
std::vector<double> roomWindowAreas(const Design& design, const RealizedPlan& plan);   // m², indexed like plan.rooms
```
`addGeometryMetrics` computes this vector inline today. Moving it next to `windowArea` means `glazing_ratio` and the new rule read the same numbers, so the two can never disagree.

**`PlanMetrics.h` addition:**
```cpp
void addGlazingRuleMetrics(Metrics& out, const Design& design, const RealizedPlan& plan);
```

| Name | Unit | Definition |
|---|---|---|
| `glazing.rooms_below_min` | `count` | rooms whose glazing ratio is below their type's minimum by more than `kGlazingTolerance`. Always present (0 when there is nothing to check) |
| `glazing.min_habitable_ratio` | `1` | the smallest glazing ratio over habitable rooms. Left out if the design has no habitable room (decision 2) |

- **Which windows count:** the same windows as `rooms.<id>.glazing_ratio`, that is, the declared window size, even when the validator rejects its placement (decision B).
- **Rooms with a duplicated id still count,** because neither metric needs an id.
- **Which room is short:** the agent finds it from the per-room `rooms.<id>.glazing_ratio` metrics, which already exist.

#### 2.2 How the pieces fit
```
computeMetrics(design, plan, cost)
  ├─ addGeometryMetrics     ─┐
  ├─ addGlazingRuleMetrics  ─┴─ roomWindowAreas(design, plan)   (one source for both)
  ├─ addCirculationMetrics       └─ minimumGlazing(room.type)    (Rules.h)
  └─ addCostMetrics
```
- **A separate adder,** not more lines in `addGeometryMetrics`. The P5.1 count test (exactly 4 + 3 × rooms + 10 metrics) stays unchanged, and the rule can be lifted out or replaced on its own.
- **Core does not change.** The constraint language is untouched.

#### 2.3 Why this design
- **Decision:** a design-wide count and a design-wide minimum, from a per-type table.
  **Reason:** one constraint works for every design and every room id, and the per-type table follows the existing `kMinimumSides` rule.
  **Rejected alternatives:**
  - a validator error such as `ROOM_NEEDS_WINDOW`: it would make appendix_a, circulation_m and every windowless basement office invalid, with no way to opt out per project;
  - "for every room of type X" in the constraint language: a change to core P3 for one rule;
  - one `rooms.<id>.glazing_ok` metric per room: more metrics, and the agent can already compare `glazing_ratio` to the table.

  **Cost:** the minimums are engine constants, not per-project inputs. A project that wants 10 % needs a code change, or per-room constraints on `glazing_ratio`.
- **Decision:** the minimums live in `Rules.h`, not in a file.
  **Reason:** they are placeholders like the minimum room sides, and a file would be a new API surface (an argument, a schema, a parser).
  **Rejected alternative:** a `--rules` file, or new fields in the cost file. The cost file is about money.
  **Cost:** the same as above. If projects need their own minimums, this moves to a file later.
- **Decision:** a small tolerance on the comparison.
  **Reason:** a room glazed at exactly 8 % should pass, but window width × height / floor area can land one ulp below 0.08.
  **Rejected alternative:** an exact `<`. A design that hits the target would then fail at random, depending on rounding.
  **Cost:** a room short by less than 1e-9 passes, which is harmless.

#### 2.4 C++ concepts used here
- **A `constexpr` table checked at compile time.** `kMinimumGlazing` is a `constexpr std::array` of plain structs, so it exists at compile time. A `static_assert` over it stops the build if an entry is out of enum order or out of range. This is the same pattern as `kMinimumSides`.
  - **A shared check (decision D):** `tableInEnumOrder(table)` would be a function template that works for both tables, because each entry has a `.type` member.
    - **How the template works:** the compiler stamps out one copy per table type, and both copies run at compile time.
    - **What it still needs alongside:** each table's own value check (a side > 0, a ratio in [0, 1)) stays beside it.
    - **Rejected alternative:** a copy-pasted second checker, which is simpler but means two loops that could drift apart.
- **Infinity as "no habitable room yet."** The minimum starts at `std::numeric_limits<double>::infinity()`. If it is still infinite at the end, the metric is left out, because `Metrics::add` rejects non-finite values. This is the pattern P5.2 uses for unreachable rooms.
- **A shared helper instead of copied code.** `roomWindowAreas` returns a `std::vector<double>` indexed like `plan.rooms`, so a room's index in the plan is also its index in the vector, with no id lookups. It is returned by value, and the compiler builds it directly in the caller's variable without a copy (return value optimization).

#### 2.5 Decisions for you
| # | Question | Recommended default | Cheap now, costly later? |
|---|----------|--------------------|--------------------------|
| A | Which types need light, and how much | Living, kitchen, dining, bedroom and office at 0.08 (placeholder); bathroom, entry, hall, laundry and storage at 0 | Medium: constraint files built on the count |
| B | Which windows count | Declared size, even if misplaced, the same as `glazing_ratio` | Cheap |
| C | Metric names | `glazing.rooms_below_min` (count) and `glazing.min_habitable_ratio` (1) | **Yes**: constraint files and the API |
| D | Enum-order check | One `constexpr` template for both tables (this touches the existing `kMinimumSides` check, with no change in behavior) | Cheap |
| E | Task id | P5.8, added to the Phase 5 list and the Section 10 tracker in `docs/PLAN.md`. Phase 6 is meant to be a pure refactor, so it should not carry a new rule | Cheap |
| F | `four_rooms_constraints.json` | Unchanged. Adding the new clause would make `four_rooms_m` infeasible, because its living room is at 7.7 %, and `gate_p5_cli_constraints` expects feasible | Cheap |

#### 2.6 How it will be tested
All in `gate_p5`. Hand values go in `docs/validation.md`.

**Golden designs, against hand values:**

| Design | Habitable rooms (ratio) | `rooms_below_min` | `min_habitable_ratio` |
|---|---|---|---|
| single_room | studio 0.05 | 1 | 0.05 |
| two_rooms | living 0.06 (the hall is not habitable) | 1 | 0.06 |
| four_rooms_m | living 0.0771, kitchen 0, bed1 0.0643 | 3 | 0 |
| six_rooms_ft | living 0.111, kitchen 0, bed1 0.0556, bed2 0.0926 | 2 | 0 |
| circulation_m | kitchen, dining, bed1 and bed2, all 0 | 4 | 0 |
| appendix_a (both) | living 0.078125, bed1 0 | 2 | 0 |

Every golden design falls short somewhere, even `four_rooms_m`'s living room. That is expected: the designs were written to test geometry and paths, not daylight.

**Edge cases:**
- **Exactly at the minimum:** `four_rooms_m` with w1 resized to 2.24 m × 1.0 m (2.24/28 = 0.08). The living room passes.
- **Just below:** w1 at 2.2 m × 1.0 m. The living room fails.
- **No habitable room:** a design with only a hall and storage. The count is 0 and `min_habitable_ratio` is absent.
- **Duplicated id:** both rooms are still counted.

**The table:**
- `minimumGlazing` for all 10 types.
- `isHabitable(Bedroom)` is true, and `isHabitable(Hall)` is false.

**Existing tests that change on purpose:**
- **The P5.7 full-set tables:** each gains two names. This is the failure P5.7 designed in, so a new metric cannot slip in unchecked.
- **The P5.3 `computeMetrics` check:** it gains the fourth adder.
- **No value or tolerance** of an existing metric changes.

**Tolerances:** counts are exact. Ratios are 1e-12 relative, as for `glazing_ratio`.

### 3. Your decisions (2026-12-12)
| # | Decision | Notes |
|---|----------|-------|
| A | Changed | **The level of light comes from the user's brief** ("lots of light", "good natural lighting"), and it overrides the default only. The agent turns the words into a number (D7), and the engine receives it as a constraint on `glazing.min_habitable_ratio`, for example `ge 0.15`. That needs no new input. The 8 % table stays as proposed and is the default behind `glazing.rooms_below_min`. Rejected: a `--min-glazing` CLI option (new API surface) and a design-file field (schema change). The words-to-number mapping belongs in the agent's prompts (Part D) |
| B | Accepted as recommended | |
| C | Accepted as recommended | |
| D | Accepted as recommended | |
| E | Accepted as recommended | |
| F | Accepted as recommended | |

### 4. As built (P5.8)
- **Deviations from the proposal, and why:**
  - **The range check is split by table.** `tableInEnumOrder` (a template, decision D) checks only the enum order. Each table keeps its own value check: `minimumSidesPositive` (a side > 0) and `minimumGlazingInRange` (a ratio in [0, 1)). Behaviour is unchanged. The old `minimumSidesInEnumOrder` is gone, and nothing outside `Rules.h` used it.
  - **The boundary test uses a value that is really one ulp under.** The proposal's 2.24 × 1.0 window gives exactly 0.08 in double, so it would pass even without the tolerance. 1.6 × (2.3 − 0.9) gives 0.07999999999999999, so the test fails if the tolerance is removed. I checked that by hand: with the tolerance at 0, the count was 3 instead of 2.
  - **The duplicate-id case renames the kitchen to `entry`,** not to `bed1`, which I tried first. With `bed1`, bed1's window w2 went to the *first* room named bed1 (the old kitchen), because `roomWindowAreas` uses `findRoom` as `glazing_ratio` always has. The count was then 2, not my hand value of 3. My hand value was wrong, not the code. Renaming to a room with no window tests what the case is about: duplicated rooms are still counted. The first-match rule is now written down in `docs/architecture.md`.
  - **No new metric unit and no CLI change.** Decision A works through a constraint on `glazing.min_habitable_ratio`.
- **Files changed:**
  - **Source:**
    - `src/domains/architecture/Rules.h`: the table, the tolerance, `minimumGlazing`, `isHabitable` and the template check.
    - `Cost.h`, `.cpp`: `roomWindowAreas`.
    - `PlanMetrics.h`, `.cpp`: `addGlazingRuleMetrics`, a fourth call in `computeMetrics`, and `addGeometryMetrics` now using `roomWindowAreas`.
  - **Tests:**
    - `test_plan_metrics.cpp`: 5 new cases.
    - `test_cost.cpp`: the fourth adder in the `computeMetrics` check.
    - `test_golden_metrics.cpp`: two names per full-set table.
  - **Docs:** `docs/architecture.md`, `docs/validation.md`, `docs/PLAN.md` (the P5.8 task and its tracker line), `CLAUDE.md`, this note.
- **Tests run, with real numbers:**
  - **`windows-msvc-debug`:** no warnings.
    - `gate_p5`: `test cases: 47 | 47 passed`, `assertions: 1644 | 1644 passed`, 3.38 s.
    - `gate_p5_scene_agreement`: passed, 45.6 s.
    - Full ctest: `100% tests passed, 0 tests failed out of 21`.
  - **`ci-windows`** (warnings as errors): no warnings, `100% tests passed, 0 tests failed out of 21`. `gate_p5` took 0.27 s.
  - **The first run had 1 failure,** the duplicate-id hand value above. No tolerance changed.
  - **What the new cases check:**
    - the table for all 10 types;
    - both metrics on all seven golden designs (table in `docs/validation.md`);
    - the one-ulp boundary passing, and 1.55 m failing;
    - a design with only a hall and storage giving count 0 and no minimum ratio;
    - duplicated ids still being counted.
  - `ci-linux` (gcc) was not run here.
- **Known limitations:**
  - **The 8 % is a placeholder** and is not verified against any building code.
  - **Windows are counted by declared size,** even when misplaced (decision B).
  - **One minimum for all rooms through the constraint.** A constraint on `min_habitable_ratio` raises the bar for every habitable room at once. "More light in the bedrooms only" still needs per-room constraints on `rooms.<id>.glazing_ratio`.
  - **Interior rooms.** A room with no exterior wall cannot have a window at all, and these metrics do not say whether that is the cause.
- **How to change each decision later:**
  - **The minimums (A):** edit `kMinimumGlazing`. The `static_assert`s keep it in enum order and range, and the P5.8 and P5.7 test values follow from the table.
  - **Per-project minimums:** move the table into an input file (the rejected `--rules` option). `addGlazingRuleMetrics` would then take the table as a parameter.
  - **Only placed windows (B):** skip openings whose `PlacedOpening.issue` is not `None` in `roomWindowAreas`. That changes `glazing_ratio` too, deliberately.

## 5. Change log
- 2026-12-08: proposal written.
- 2026-12-12: P5.7 landed; the scene-vs-box-list cases moved to their own `slow` ctest entry.
- 2026-12-12: follow-up proposal P5.8 (glazing minimums) written, reviewed (A changed: light level via constraint), and built.
