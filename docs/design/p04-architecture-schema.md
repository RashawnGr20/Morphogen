# Design note: P04 Architecture I, schema, realization and validation

Status: confirmed
Tasks covered: P4.1 to P4.6

## 1. Goal in plain language
After this phase the engine can read a house design (the slicing-tree JSON from Appendix A), turn it into actual room rectangles and wall segments, and say precisely what is wrong with it: a room too narrow for a bedroom, a window on an interior wall, a door between rooms that do not touch, a bedroom nobody can walk into. Each problem comes with a JSON Pointer into the design and a hint a model can act on. Two CLI commands, `validate` and `realize`, expose this. There are still no metrics, no scene and no sunlight; those are Phase 5. This phase is about getting the representation and its geometry right, because every later architecture feature (metrics, the SDF scene, sun analysis, sweeps, the agent) builds on it.

## 2. Proposal (written BEFORE any code)

### 2.1 What will be built

This is the first domain code, so it opens a new directory and a new library (decision 1):

```
src/domains/architecture/    morphogen_domains (static library, links morphogen_core PUBLIC)
tests/domains/architecture/  gate_p4 tests
tests/data/architecture/     golden design files
```

Everything lives in `namespace morphogen::architecture`. Core never includes a domain header (D2). The CLI does, until P6's registry takes over.

| File | Task | Contents |
|---|---|---|
| `src/domains/architecture/Design.h`, `.cpp` | P4.2 | the enums, `Rect`, `Site`, `Split`, `Room`, `LayoutNode`, `Opening`, `Design`, unit conversion, spellings |
| `src/domains/architecture/Rules.h` | P4.2 | `kGeometryTolerance`, `kMaxRooms`, the minimum room sides (placeholders) |
| `src/core/JsonReader.h`, `.cpp` | P4.1 | the JSON-reading helpers now private to `Constraints.cpp`, made shared (decision 11) |
| `src/core/Constraints.cpp` (edit) | P4.1 | switched to `JsonReader`. Behaviour and P3 tests unchanged |
| `src/domains/architecture/DesignIO.h`, `.cpp` | P4.1 | `parseDesign(json)`, `toJson(Design)` |
| `src/domains/architecture/Realize.h`, `.cpp` | P4.3 | `realize(design)` gives rooms, walls and opening placements; `toJson(plan, design)` |
| `src/domains/architecture/Validate.h`, `.cpp` | P4.4 | `validate(design, plan)` gives every semantic error as a `Diagnostic` |
| `src/cli/main.cpp` (edit) | P4.5 | `validate <design.json>`, `realize <design.json>`, plus `BAD_JSON` and `READ_FAILED` |
| `tests/domains/architecture/test_design.cpp` | P4.2 | units, spellings, `Rect` |
| `tests/domains/architecture/test_design_io.cpp` | P4.1 | parsing, every parser error code with its path, round trip |
| `tests/domains/architecture/test_realize.cpp` | P4.3 | hand-computed rectangles and walls |
| `tests/domains/architecture/test_validate.cpp` | P4.4 | one invalid design per validator code, with path and hint |
| `tests/domains/architecture/test_layout_property.cpp` | P4.6 | random trees tile the footprint, and walls add up |
| `tests/data/architecture/*.json` | P4.1, P4.6 | the Appendix A example verbatim, plus at least five hand-checked designs |
| `docs/architecture.md` | all | Conventions: lot coordinates, units, `pos`, wall segments, error codes |

**Task order (decision 2).** The plan lists P4.1 Schema and IO before P4.2 Types, but the parser fills in the types, so the types must exist first. I propose landing **P4.2 first, then P4.1**, keeping the plan's task IDs for commits and the tracker.

As before, the comments in the sketches below are for this note only. The real files carry none.

**`src/domains/architecture/Design.h` (P4.2):**
```cpp
#pragma once
#include <array>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace morphogen::architecture {

constexpr int kDesignSchemaVersion = 1;
constexpr double kMetersPerFoot = 0.3048;   // exact by definition (1959)

enum class LengthUnit { Feet, Meters };
enum class SplitAxis { X, Y };
enum class Side { Front, Rear, Left, Right };   // front = low y, rear = high y, left = low x, right = high x
enum class OpeningKind { Window, Door };
enum class RoomType { Living, Kitchen, Dining, Bedroom, Bathroom, Entry, Hall, Office, Laundry, Storage };

struct Rect                     // min and max corners, in meters, lot coordinates
{
    double x0 = 0.0, y0 = 0.0, x1 = 0.0, y1 = 0.0;
    double width() const;       // x1 - x0
    double depth() const;       // y1 - y0
    double area() const;
};

struct Lot { double w = 0.0, d = 0.0; };
struct Setbacks { double front = 0.0, rear = 0.0, left = 0.0, right = 0.0; };
struct Site { Lot lot; Setbacks setbacks; double northDeg = 0.0; double latitudeDeg = 0.0; };

struct Split { SplitAxis axis = SplitAxis::X; double ratio = 0.5; int a = -1; int b = -1; };
struct Room { std::string id; RoomType type = RoomType::Living; };
using LayoutNode = std::variant<Split, Room>;   // a node is exactly one of the two

struct OnExterior { std::string room; Side side = Side::Front; };
struct BetweenRooms { std::array<std::string, 2> rooms; };

struct Opening
{
    std::string id;
    OpeningKind kind = OpeningKind::Window;
    std::variant<OnExterior, BetweenRooms> where;   // windows are always OnExterior
    double pos = 0.5;    // fraction along the wall segment, from its low-coordinate end
    double width = 0.0;
    double sill = 0.0;   // windows only
    double head = 0.0;   // windows only
};

struct Design
{
    LengthUnit units = LengthUnit::Meters;   // the input's unit, used for output and hints only
    Site site;
    Rect footprint;
    double ceilingHeight = 0.0;
    std::vector<LayoutNode> layout;          // layout[0] is the root
    std::vector<Opening> openings;
    std::string entry;                       // id of an exterior door
};

double toMeters(double value, LengthUnit unit);
double fromMeters(double meters, LengthUnit unit);

const char* spelling(LengthUnit unit);      // "ft", "m"
const char* spelling(SplitAxis axis);       // "x", "y"
const char* spelling(Side side);            // "front", ...
const char* spelling(OpeningKind kind);     // "window", "door"
const char* spelling(RoomType type);        // "living", ...
std::optional<LengthUnit> lengthUnitFromSpelling(const std::string& text);
std::optional<SplitAxis> splitAxisFromSpelling(const std::string& text);
std::optional<Side> sideFromSpelling(const std::string& text);
std::optional<OpeningKind> openingKindFromSpelling(const std::string& text);
std::optional<RoomType> roomTypeFromSpelling(const std::string& text);

}
```
All lengths inside a `Design` are meters (decision 3). The functions are called `spelling`, not `toString`, for the reason found in P3.2: doctest calls an unqualified `toString` and would pick these up through argument-dependent lookup.

**`src/domains/architecture/Rules.h` (P4.2):**
```cpp
#pragma once
#include "domains/architecture/Design.h"
#include <array>

namespace morphogen::architecture {

constexpr double kGeometryTolerance = 1e-9;   // meters, for every "same line / on the edge / inside" test (decision 10)
constexpr int kMaxRooms = 64;                 // decision 13

struct MinimumSide { RoomType type; double meters; };

constexpr std::array<MinimumSide, 10> kMinimumSides = {{   // placeholders, not building code (decision 9)
    {RoomType::Living, 3.0},   {RoomType::Kitchen, 2.1}, {RoomType::Dining, 2.4},
    {RoomType::Bedroom, 2.4384},                          // 8 ft exactly
    {RoomType::Bathroom, 1.5}, {RoomType::Entry, 1.2},   {RoomType::Hall, 0.9},
    {RoomType::Office, 2.1},   {RoomType::Laundry, 1.5}, {RoomType::Storage, 0.9},
}};

double minimumSide(RoomType type);

}
```

**`src/core/JsonReader.h` (P4.1).** This lifts P3.2's private helpers into one shared, tested place:
```cpp
#pragma once
#include "core/Diagnostic.h"
#include <nlohmann/json.hpp>
#include <initializer_list>
#include <string>
#include <vector>

namespace morphogen {

enum class ReadStatus { Absent, Ok, Bad };
enum class Need { Required, Optional };

std::string pointerToken(const std::string& key);   // "~" -> "~0", "/" -> "~1"

bool expectObject(const nlohmann::json& value, const std::string& path, const std::string& what,
                  std::vector<Diagnostic>& errors);  // INVALID_TYPE unless value is an object

class JsonReader                                    // reads the fields of one JSON object
{
  public:
    JsonReader(const nlohmann::json& object, std::string path, std::vector<Diagnostic>& errors);

    void allowOnly(std::initializer_list<const char*> keys);   // UNKNOWN_FIELD for any other key
    ReadStatus string(const char* key, std::string& out, Need need, const std::string& hint);
    ReadStatus number(const char* key, double& out, Need need, const std::string& hint);   // finite only
    ReadStatus integer(const char* key, long long& out, Need need, const std::string& hint);
    const nlohmann::json* child(const char* key) const;        // nullptr when absent, no error
    void report(const char* code, const char* key, std::string message, std::string hint);
    std::string pathOf(const char* key) const;                 // path + "/" + escaped key
    const std::string& path() const;

  private:
    const nlohmann::json& object_;
    std::string path_;
    std::vector<Diagnostic>& errors_;
};

}
```
`Constraints.cpp` is rewritten on top of it. Its messages, paths, order and codes stay identical, which the unchanged `gate_p3` proves.

**`src/domains/architecture/DesignIO.h` (P4.1):**
```cpp
#pragma once
#include "core/Diagnostic.h"
#include "domains/architecture/Design.h"
#include <nlohmann/json.hpp>
#include <optional>
#include <vector>

namespace morphogen::architecture {

struct ParsedDesign
{
    std::optional<Design> design;     // present only when errors is empty
    std::vector<Diagnostic> errors;   // every schema error, in one pass
};

ParsedDesign parseDesign(const nlohmann::json& document);
nlohmann::json toJson(const Design& design);   // back in the input units, rounded (decision 3)

}
```

**The schema, field by field.** Everything is required unless marked otherwise (decision 7). Any key not listed is `UNKNOWN_FIELD`.

| Path | Type | Rule | Error code if broken |
|---|---|---|---|
| `schema_version` | integer | must be 1 | `UNSUPPORTED_SCHEMA_VERSION` |
| `domain` | string | must be `"architecture"` | `INVALID_VALUE` |
| `units` | string | `"ft"` or `"m"` | `INVALID_VALUE` |
| `site.lot.w`, `.d` | number | > 0 | `INVALID_VALUE` |
| `site.setbacks.front`, `.rear`, `.left`, `.right` | number | ≥ 0 | `INVALID_VALUE` |
| `site.north_deg` | number | in [0, 360) | `INVALID_VALUE` |
| `site.latitude_deg` | number | in [−90, 90] | `INVALID_VALUE` |
| `footprint.x`, `.y` | number | any finite (where it sits is checked by the validator) | |
| `footprint.w`, `.d` | number | > 0 | `INVALID_VALUE` |
| `ceiling_height` | number | > 0 | `INVALID_VALUE` |
| layout split node | `{split, ratio, a, b}` | `split` is `"x"` or `"y"`; 0 < `ratio` < 1 | `INVALID_VALUE`, `BAD_RATIO` |
| layout room node | `{id, type}` | `id` matches `[a-z0-9_]+`; `type` is one of the 10 types | `INVALID_VALUE` |
| layout as a whole | | at most 64 rooms | `INVALID_VALUE` at `/layout` |
| `openings[i]` window | `{id, kind, room, side, pos, width, sill, head}` | `width` > 0; `sill`, `head` finite | `INVALID_VALUE` |
| `openings[i]` exterior door | `{id, kind, room, side, pos, width}` plus optional `to` | `to`, if present, is `"exterior"` | `INVALID_VALUE` |
| `openings[i]` interior door | `{id, kind, between, pos, width}` | `between` is two different room ids | `INVALID_VALUE` |
| `entry` | string | (checked by the validator) | |

- **Telling node kinds apart.** A node with a `split` key is a split node, and anything else is a room. A node holding both `split` and `id` therefore gets `UNKNOWN_FIELD` on `id`, with the hint `a split node has split, ratio, a, b; a room has id, type`.
- **Telling door kinds apart.** A door with `between` is interior; a door with `room` is exterior. A door with both, or neither, is `INVALID_VALUE` at `/openings/i`.
- **Values the validator judges.** `pos`, the vertical range of a window, the footprint position and the `entry` reference are accepted by the parser as any finite value. The validator judges them against the realized geometry, with the Appendix A codes.

**`src/domains/architecture/Realize.h` (P4.3):**
```cpp
#pragma once
#include "domains/architecture/Design.h"
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <vector>

namespace morphogen::architecture {

struct RealizedRoom
{
    std::string id;
    RoomType type = RoomType::Living;
    Rect rect;              // meters, lot coordinates
    int node = -1;          // index into design.layout
    std::string path;       // JSON Pointer of the node, e.g. "/layout/b/a"
};

enum class Orientation { Horizontal, Vertical };   // horizontal = constant y

struct WallSegment
{
    Orientation orientation = Orientation::Horizontal;
    double at = 0.0;        // the constant coordinate
    double from = 0.0;      // start along the line, from < to
    double to = 0.0;
    int low = -1;           // room index on the low side (below / left), -1 for outside
    int high = -1;          // room index on the high side (above / right), -1 for outside
    std::optional<Side> side;   // which footprint side, exterior walls only
    bool exterior() const;  // low == -1 || high == -1
};

enum class PlacementIssue { None, UnknownRoom, NotOnExterior, NoSharedWall, OutOfRange };

struct PlacedOpening
{
    PlacementIssue issue = PlacementIssue::None;
    int wall = -1;          // index into walls, when placed
    double from = 0.0;      // along the wall line, meters
    double to = 0.0;
};

struct RealizedPlan
{
    std::vector<RealizedRoom> rooms;        // depth-first tree order, a before b
    std::vector<WallSegment> walls;         // horizontal by (at, from), then vertical by (at, from)
    std::vector<PlacedOpening> openings;    // same order as design.openings
};

RealizedPlan realize(const Design& design);
nlohmann::json toJson(const RealizedPlan& plan, const Design& design);   // input units, rounded

}
```
- **`realize` never fails.** Any design that parsed can be realized: every ratio is strictly inside (0, 1) and the footprint is positive, so every rectangle is positive.
- **Opening placement is part of realization.** It is pure geometry: which wall, and where on it. It records a `PlacementIssue` instead of reporting errors itself. The validator turns issues into Diagnostics with paths and hints. Geometry is then decided in one place, and messages are written in one place.

**`src/domains/architecture/Validate.h` (P4.4):**
```cpp
#pragma once
#include "core/Diagnostic.h"
#include "domains/architecture/Design.h"
#include "domains/architecture/Realize.h"
#include <vector>

namespace morphogen::architecture {

std::vector<Diagnostic> validate(const Design& design, const RealizedPlan& plan);

}
```

**Error codes (decision 8).**

| Code | Stage | When | Path | Example hint |
|---|---|---|---|---|
| `BAD_JSON` | CLI | the file is not valid JSON, or a number overflows | `null` | `fix the JSON syntax near line 4, column 12` (from nlohmann's message) |
| `READ_FAILED` (**new**) | CLI | the file cannot be opened | `null` | `check the path` |
| `INVALID_TYPE`, `MISSING_FIELD`, `UNKNOWN_FIELD`, `INVALID_VALUE`, `UNSUPPORTED_SCHEMA_VERSION` | parse | as in P3, see the table above | the field | |
| `BAD_RATIO` | parse | `ratio` not strictly between 0 and 1 | `/layout/b/ratio` | `ratio is the fraction given to a, e.g. 0.4` |
| `DUPLICATE_ID` | validate | an id is used twice, across rooms and openings | the second occurrence's `id` | `"bed1" is already used at /layout/b/b` |
| `UNKNOWN_ROOM` (**new**) | validate | an opening names a room that does not exist | `/openings/2/room` or `/openings/2/between/1` | `rooms are: entry, living, bed1` |
| `FOOTPRINT_OUTSIDE_SETBACKS` | validate | the footprint leaves the buildable area | `/footprint` | `with these setbacks the footprint must fit in x 3.0 to 27.0 ft and y 15.0 to 50.0 ft` |
| `ROOM_TOO_SMALL` | validate | a side is below the minimum for the room type | the room's node | `minimum bedroom side is 8.0 ft; change the ratio at /layout/b` |
| `OPENING_NOT_ON_EXTERIOR` | validate | a window or exterior door is on an interior side | `/openings/0/side` | `living's exterior sides are front, left, rear` |
| `OPENING_OUT_OF_RANGE` | validate | the opening runs past its wall, or a window has `sill < 0`, `head <= sill` or `head > ceiling_height` | `/openings/0/pos`, `/sill` or `/head` | `the wall is 10.8 ft long; with width 6.0 ft, pos must be between 0.28 and 0.72` |
| `OPENINGS_OVERLAP` (**new**) | validate | two openings on one wall overlap | the later one's `pos` | `"w2" overlaps "w1" on the same wall` |
| `DOOR_NO_SHARED_WALL` | validate | the two rooms of a door do not touch | `/openings/1/between` | `entry touches: living, bed1` |
| `NO_ENTRY` | validate | `entry` is not the id of an exterior door | `/entry` | `exterior doors: d0` (or `add an exterior door ...`) |
| `UNREACHABLE_ROOM` | validate | no door path from the entry room | the room's node | `add a door between "bed1" and "entry" or "living"` |

Hints use the input units and their numbers are rounded for reading: 1 decimal in ft, 2 decimals in m (decision 14). The minimum-side hint names the **parent split path**, because changing that split's ratio is the fix.

**Validator order and follow-on suppression.**
- **Diagnostics come in a fixed order:** `DUPLICATE_ID`, `UNKNOWN_ROOM`, `NO_ENTRY`, `FOOTPRINT_OUTSIDE_SETBACKS`, `ROOM_TOO_SMALL` (in tree order), then the opening checks (in file order), `OPENINGS_OVERLAP`, and finally `UNREACHABLE_ROOM` (in tree order).
- **Follow-on errors are suppressed**, so one mistake gives one error:
  - An opening with an unknown room is not checked further.
  - If `NO_ENTRY` fired, reachability is skipped. Otherwise every room would be reported unreachable.
  - A door that names two existing rooms counts as a connection for reachability **even if its placement is wrong**, because the door itself is already reported.

**The CLI (P4.5):**
```
morphogen-cli validate <design.json>   →  data: {"valid": true|false}
morphogen-cli realize  <design.json>   →  data: the realized plan (below)
```
- **Exit code** is 0 whenever the command ran, even if the design is invalid (as the plan requires). `ok` is false whenever `errors` is non-empty.
- **`realize` returns the geometry as soon as the design parses, even if validation finds problems** (decision 12). The validation errors go in `errors` and `ok` is false, but the agent still sees the rectangles it needs to fix, say, `ROOM_TOO_SMALL`.

`realize` data, all in input units:
```json
{
  "units": "ft",
  "footprint": { "x": 3, "y": 15, "w": 24, "d": 32 },
  "rooms": [
    { "id": "living", "type": "living", "path": "/layout/a", "x": 3, "y": 15, "w": 10.8, "d": 32, "area": 345.6 }
  ],
  "walls": [
    { "x0": 3, "y0": 15, "x1": 13.8, "y1": 15, "exterior": true, "side": "front", "rooms": ["living"] },
    { "x0": 13.8, "y0": 27.8, "x1": 27, "y1": 27.8, "exterior": false, "side": null, "rooms": ["entry", "bed1"] }
  ],
  "openings": [
    { "id": "w1", "kind": "window", "placed": true, "wall": 0, "x0": 5.4, "y0": 15, "x1": 11.4, "y1": 15 }
  ]
}
```
- A wall's `rooms` lists the low-side room first, and an exterior wall has one room.
- An opening that could not be placed has `"placed": false`, and its `wall` and coordinates are `null`.
- Areas are in the unit squared (`ft2` or `m2`), and the unit itself is stated once, in `units`.

**CMake:**
- A new `add_library(morphogen_domains STATIC ...)` with the four domain `.cpp` files, `target_link_libraries(morphogen_domains PUBLIC morphogen_core PRIVATE morphogen_warnings)`.
- `morphogen-cli` and `morphogen_tests` link it.
- `JsonReader.cpp` is added to core.
- `gate_p4` is a doctest suite, and `gate_p4_cli` is the regex ctest entries (2.6).

### 2.2 How the pieces fit

```
design.json (text)
   │  CLI: read file (READ_FAILED) → nlohmann::json::parse (BAD_JSON)
   ▼
parseDesign(json) ──► ParsedDesign ── errors? ──► envelope errors, stop (no Design exists)
   │                    uses JsonReader (core) for every object
   ▼ Design (meters, value type, copyable)
realize(design) ──► RealizedPlan        (never fails)
   │   1. walk layout[0] depth-first: split rects, emit RealizedRoom with its JSON Pointer
   │   2. collect the 4 edges of every room, group by line, cut into pieces, merge runs → WallSegment
   │   3. per opening: find its wall (exterior side, or the wall shared by the two rooms), place it → PlacedOpening
   ▼
validate(design, plan) ──► vector<Diagnostic>   (ids, footprint, room sizes, openings, door graph BFS)
   ▼
CLI: validate → {"valid": ...};  realize → toJson(plan, design);  each Diagnostic → addError(envelope, d)
```

- **Who owns what.** Everything is plain values. `Design` owns its nodes and openings in vectors, and `RealizedPlan` owns its rooms, walls and placements. Cross-references are **integer indices** (a split's children, a wall's rooms, an opening's wall), never pointers, so copying a `Design` or a plan is always safe and cheap to reason about. Sweeps (P6) copy a design, change a ratio and re-realize. Nothing is global, and nothing crosses to the GPU yet.
- **Stages are separate,** so each can be tested and reused alone. The parser knows JSON but not geometry. `realize` knows geometry but not messages. The validator knows messages and rules. P5's metrics take `(design, plan)`, exactly like the validator.
- **How the realizer splits a node.** It computes the split coordinate once and assigns the *same double* to child `a`'s high edge and child `b`'s low edge:
  ```cpp
  const double cut = r.x0 + split.ratio * (r.x1 - r.x0);   // a = [x0, cut], b = [cut, x1]
  ```
  So rooms that meet inside one split meet exactly, bit for bit. Only rooms in different branches that happen to line up (both halves split at 0.5) are matched with the tolerance.
- **Walls are built by line sweeping.**
  1. Each room contributes 4 edges: bottom, top, left, right.
  2. Edges are grouped by orientation and line coordinate. Coordinates within `kGeometryTolerance` count as the same line, and the group takes the first value seen.
  3. On each line, all edge endpoints split the line into elementary pieces. Each piece is covered by one room (an exterior piece on the footprint boundary) or by two, one on each side (an interior piece). A slicing tree tiles the footprint, so these are the only cases. The property test checks it.
  4. Consecutive pieces with the same `(low, high)` room pair merge into one `WallSegment`.

  As a result, every interior wall appears once with both its rooms, and the boundary between any two rooms is exactly one segment. That also makes door placement a lookup.
- **Placing an opening.**
  - **Exterior openings:** the wall is the room's edge on `side`. In a slicing tree that edge is either entirely on the footprint boundary (exterior) or entirely interior, never partly. If it is interior, the issue is `NotOnExterior`.
  - **Interior doors:** the wall is the unique segment whose `(low, high)` pair is the two rooms, in either order. If there is none, the issue is `NoSharedWall`.
  - **Position on the wall:** the opening spans `center ± width/2`, with `center = from + pos * (to - from)`, and must lie inside `[from, to]` within the tolerance. If it does not, the issue is `OutOfRange`.

### 2.3 Why this design

- **Decision:** a new static library `morphogen_domains`, with `src/domains/architecture/` and `namespace morphogen::architecture` (decision 1).
  **Reason:** D2 puts domains in their own library on top of core, and P6 extracts the `Domain` interface from this code. Keeping it out of core now means the interface boundary already exists when P6 arrives.
  **Rejected alternative:** putting it in `morphogen_core` (it would break D2, and core would know about bedrooms); a per-domain library `morphogen_architecture` (more targets now, and D2 names one domains library; it is easy to split later if `pc_airflow` gets heavy).
  **Cost:** one more CMake target, and the CLI and tests link it explicitly.

- **Decision:** inside a `Design`, every length is a `double` in meters. Input feet are converted with `0.3048`, and output goes back to the input unit, **rounded to 6 decimals in JSON only** (decision 3).
  **Reason:** the plan asks for meters internally, and the sun model (P8) and the scene work in meters. `double` because ft → m → ft round trips are not exact even in double (`10.8 ft` comes back as `10.800000000000001`), and `float` would make it visibly worse. Rounding only at the JSON edge keeps the internal geometry exact and gives the agent `10.8`. nlohmann prints the shortest text that reads back as the same double, so a rounded value prints cleanly.
  **Rejected alternative:** storing input units and converting late (every consumer would need to know the unit, which invites mixing); `float` (rounding visible at about 1e-6 ft, and it breaks the exact shared-edge property for larger lots); integer millimetres (exact, but ratios produce fractions of a millimetre and would need rounding inside the geometry).
  **Cost:** reported numbers are rounded to 1e-6 of the input unit, about 0.3 µm. Tests compare ft results with a 1e-9 tolerance.

- **Decision:** the layout tree is a **flat `std::vector<LayoutNode>`** with the root at index 0. A split stores its children as indices, and `LayoutNode` is `std::variant<Split, Room>` (decision 4).
  **Reason:**
  - A `Design` stays a plain copyable value. Sweeps copy designs and tweak one ratio, and the default copy just works.
  - There is no ownership code and no recursion through pointers.
  - The variant makes it impossible to build a node that is half split and half room.
  - Walking the tree is a loop over indices.
  **Rejected alternative:** `std::unique_ptr<LayoutNode>` children (the natural tree, but the struct is no longer copyable without a hand-written deep copy, and every sweep variant needs one); a `shared_ptr` tree (copies would share nodes, so editing one variant's ratio would silently edit the other); one struct with an `isLeaf` flag and unused fields (an invalid mix is representable).
  **Cost:** hand-built trees in tests must get the indices right. `realize` checks for child indices out of range, and a tree that revisits a node, and throws `std::logic_error`, since such a tree can only come from a bug, never from parsed input.

- **Decision:** ids are `[a-z0-9_]+`, and rooms and openings share **one namespace** (decision 5).
  **Reason:** P5 builds metric names from room ids (`rooms.<id>.area`), and P3's grammar allows only lowercase letters, digits, `_` and dots. Banning dots in ids keeps `rooms.bed1.area` unambiguous. One namespace means `entry: "d0"` and `between: ["entry", "living"]` can never be ambiguous.
  **Rejected alternative:** free-form ids normalized by the engine (`Living Room` → `living_room`; the agent would see names it never wrote, and two ids could collide after normalizing); separate namespaces for rooms and openings (legal, but a model will reuse `"entry"` for both and get confusing errors).
  **Cost:** a design cannot say `"Living Room"`. The error hint shows the allowed form.

- **Decision:** room types are a **closed list of 10**: `living, kitchen, dining, bedroom, bathroom, entry, hall, office, laundry, storage` (decision 6).
  **Reason:**
  - P5 counts rooms by type (`count.bedroom`) and computes kitchen-to-dining and bedroom-to-nearest-bathroom paths. Those need known types.
  - Each type has a minimum side.
  - A closed list turns a model's typo (`"bed_room"`) into an error instead of a silently uncounted room.
  **Rejected alternative:** free-text types (no typo detection, no minimum sizes); a longer list now (every type needs a minimum and cost rules in P5).
  **Cost:** adding a type (`garage`) is a schema change, which means bumping `schema_version` (PLAN Section 0).

- **Decision:** the schema rules in 2.1:
  - `schema_version`, `units` and every block are required;
  - `to` is optional on exterior doors (`"exterior"` only);
  - doors take no `sill` or `head`;
  - `pos` is measured from the **low-coordinate end** of the wall: left to right for front and rear walls, front to rear for left and right walls (decision 7).

  **Reason:**
  - **Required fields:** P3 made `schema_version` optional because the Appendix B constraint examples omit it. The Appendix A design includes it, so it can be required. A missing `units` is exactly the "model unit mistake" risk in Section 8.
  - **`pos` direction:** measuring from the low end follows the lot axes, so it does not depend on which way someone imagines facing.
  - **Doors:** door height is a constant until P5's scene needs one.

  **Rejected alternative:** `pos` measured from the left as seen from outside (natural for a person standing outside, but then the rear wall runs right to left and a model has to imagine standing there); `to` required (the Appendix A example has it, but it adds nothing, since a door with `room` and `side` is always exterior).
  **Cost:** these are frozen by the API in P17. Changing them later is a versioned schema change.

- **Decision:** error codes reuse P3's five generic schema codes for structure, use Appendix A's codes for meaning, and add `UNKNOWN_ROOM`, `OPENINGS_OVERLAP` and `READ_FAILED` (decision 8).
  **Reason:**
  - One vocabulary across constraint files and designs, so the agent learns it once.
  - Appendix A has no code for a door naming a missing room, or for two windows overlapping. Overlapping windows would double-count glazing in P5's `glazing_ratio`.
  - `READ_FAILED` mirrors the existing `WRITE_FAILED`.
  **Rejected alternative:** reporting a missing room as `INVALID_VALUE` (less actionable, and the hint lists the real rooms either way); ignoring overlaps (wrong P5 metrics, silently).
  **Cost:** three more codes in `docs/architecture.md` and later in the agent prompt.

- **Decision:** `ROOM_TOO_SMALL` checks the shortest side against a per-type minimum, held in a `constexpr` table of placeholders (decision 9).
  **Reason:** the plan's own hint is "minimum bedroom side is 8 ft". A table in code is simple, reviewable and testable. P5.3 introduces a config file for cost coefficients, and the minimums can move there if they need to be tuned per project.
  **Rejected alternative:** a minimum area instead (a 2 × 6 m bedroom has a fine area and is unusable); a config file now (an IO path and a format before anything needs tuning).
  **Cost:** the values are opinions, labelled as placeholders in `docs/architecture.md`.

- **Decision:** one absolute geometric tolerance, `kGeometryTolerance = 1e-9 m`, for every on-line, on-edge and inside test (decision 10).
  **Reason:**
  - Coordinates are around 1 to 100 m, and rounding in `x0 + ratio * w` is about 1e-14 m, so 1e-9 is about 100 000 times larger than any rounding error and a million times smaller than anything a design could mean.
  - It also absorbs the 1-ulp disagreements between `3 ft + 24 ft` and `30 ft − 3 ft` after conversion. The Appendix A footprint touches its setback limits exactly, so without a tolerance it could fail `FOOTPRINT_OUTSIDE_SETBACKS` on rounding alone.
  **Rejected alternative:** exact comparison (fails on that example); a relative tolerance (meaningless near the lot origin, where coordinates are 0); a coarse one such as 1 mm (would treat a real 0.5 mm gap as touching).
  **Cost:** one global constant. Every comparison helper must use it, and the property test would catch one that does not.

- **Decision:** extract `JsonReader` into core and rewrite `Constraints.cpp` on top of it (decision 11).
  **Reason:** the design parser needs exactly P3.2's helpers (unknown keys, typed reads, finiteness, JSON Pointers), and about 9 times more of them. A copy would drift, and two parsers would phrase the same mistake differently. A small class that holds the object, its path and the error list removes three repeated arguments from every call.
  **Rejected alternative:** copying the helpers into `DesignIO.cpp` (drift); free functions with the same arguments as now (works, but the parser would be about 40% argument noise).
  **Cost:** P4.1 touches P3 code. The safety net is that `gate_p3` must pass with no test changed. Its tests pin codes, paths and order, not the exact hint text, so a hint change in the rewrite would not be caught. The rewrite therefore keeps the hint strings byte-identical, and the As-built section will say how that was checked.

- **Decision:** CLI commands take the design as a positional argument. `realize` returns geometry whenever the design parses, even with validation errors (decision 12).
  **Reason:**
  - `validate <file>` reads like the plan's text, and P5.6 adds `evaluate <file> [--constraints file]` in the same shape.
  - Returning geometry for an invalid design is what lets the agent see why `bed1` is too small.
  **Rejected alternative:** `--design <file>` (more typing, and only one positional input exists); `realize` refusing invalid designs (the agent would need a second, made-up command to see the rectangles); reading the design from stdin (useful only for piping; the serve mode in P17 receives JSON in-process).
  **Cost:** `realize` can answer `ok: false` with data. The envelope allows it, and `docs/architecture.md` will say so.

- **Decision:** at most 64 rooms (decision 13).
  **Reason:** recursion depth and work stay bounded on hostile or broken input, such as a model emitting a 10 000-deep tree. 64 is far above any house.
  **Rejected alternative:** no limit (a deep tree could overflow the stack in the recursive parser).
  **Cost:** one number, `INVALID_VALUE` at `/layout`.

- **Decision:** hint numbers are in the input unit, with 1 decimal for ft and 2 for m (decision 14).
  **Reason:** the hint is read by a model or a person. `8.0 ft` is clearer than `7.999999999999 ft` or `2.4384 m` when the design was written in feet.
  **Rejected alternative:** raw doubles; meters always (the plan's "results reported back in the input units").
  **Cost:** formatting goes through `std::ostringstream` with fixed precision. Tests pin a few exact hint strings.

- **Decision:** the Appendix A example is copied **verbatim** as a golden file, and it is **invalid**: `bed1` has no door, so it gives exactly one `UNREACHABLE_ROOM`. A corrected copy with a door `d2` between `entry` and `bed1` is the valid golden (decision 15).
  **Reason:** the verbatim copy becomes a free regression test for reachability and confirms the parser accepts the plan's own schema. Editing PLAN.md is your call, not mine. Appendix A already says the schema expects one revision at the end of Phase 5.
  **Rejected alternative:** silently fixing the example (hides a real finding).
  **Cost:** none.

### 2.4 C++ concepts used here

- **`std::variant<Split, Room>` (`LayoutNode`) and `std::variant<OnExterior, BetweenRooms>` (`Opening::where`).** A variant holds exactly one of its listed types at a time and knows which. A layout node is a split or a room, never both and never neither, and the compiler enforces it. Code asks which kind it has with `std::get_if<Room>(&node)`, which returns a pointer to the `Room` or `nullptr`, or handles every alternative with `std::visit`. `std::get<Room>(node)` throws `std::bad_variant_access` when the node is a split, so the code uses `get_if` wherever a node may be either. Rejected: an inheritance hierarchy (`struct Node { virtual ~Node(); }`, needing heap allocation and pointers, so the copying problems of decision 4), or a struct with a kind flag (invalid mixes possible).
- **Indices instead of pointers** (`Split::a`, `WallSegment::low`, `PlacedOpening::wall`). An `int` index into a vector stays valid when the vector is copied, while a pointer would still point into the original. `-1` means none. This is the same reasoning as P2's flat `Primitive` array, and it also keeps these structures GPU-friendly later.
- **`std::optional`:**
  - `ParsedDesign::design` exists only if parsing succeeded, as in P3.
  - `WallSegment::side` is present only for exterior walls.
  - `roomTypeFromSpelling` returns `std::nullopt` for an unknown word, so the parser reports `INVALID_VALUE` instead of guessing.
- **`enum class` plus `spelling`/`...FromSpelling` pairs.** Strings exist only at the JSON edge, and inside the engine a side is `Side::Front`. The pairs are tested as exact inverses over every value. Switches over these enums get gcc's `-Wswitch` check (P2.1), so adding `RoomType::Garage` flags every switch that forgot it.
- **`constexpr std::array<MinimumSide, 10>`.** The minimum-side table is built at compile time, can't be modified, and costs nothing at startup. `minimumSide(type)` loops over it. With 10 entries a loop beats a map, and a `static_assert` checks the table has one row per `RoomType`. Rejected: `std::map<RoomType, double>` (built at run time, and a missing type shows up only when looked up).
- **`std::array<std::string, 2>` for `BetweenRooms::rooms`.** A door connects exactly two rooms, so the type says "exactly two" where a `std::vector` would allow 1 or 3.
- **`JsonReader`, a class that holds references** (`const json&`, `std::vector<Diagnostic>&`). It is a short-lived helper created on the stack for one JSON object, used, and dropped. Holding references means it copies nothing and appends straight into the caller's error list. The rule that makes this safe: a `JsonReader` must not outlive the JSON object or the error vector, which holds because it is only ever a local variable inside the parse function. Reference members also make the class non-assignable, which is fine for a helper that is never stored. Rejected: storing copies (copies the JSON), or raw pointers (could be null, and say less about intent).
- **`Need::Required` / `Need::Optional`** as an `enum class` argument instead of a `bool`. A call reads `reader.number("tol", tol, Need::Optional, hint)`, where a bare `true`/`false` would mean nothing at the call site.
- **Recursion over the tree** in the parser and in `realize`. Each call handles one node and calls itself for `a` and `b`, passing down the rectangle and the JSON Pointer path (`"/layout" + "/a"`). The 64-room cap bounds the depth. The parser assigns indices as it reads (`layout.push_back` returns the new node's position via `size() - 1`), so children end up after their parent.
- **Sorting with `std::tie`** for the wall order. `std::sort(walls, [](a, b) { return std::tie(a.orientation, a.at, a.from) < std::tie(b.orientation, b.at, b.from); })`. `std::tie` builds a tuple of references, and tuples compare field by field, so this sorts by orientation, then line, then start, deterministically on every compiler. Line coordinates were already snapped to one representative value per group, so the sort never sees two "equal" lines that differ by a rounding error.
- **Breadth-first search for reachability.** A `std::vector<std::vector<int>>` adjacency list (room index → rooms connected by a door), a `std::queue<int>` of rooms to visit, and a `std::vector<char>` "seen" array. `char` rather than `bool` is consistent with the `std::uint8_t` rule from `Grid` (P1.1): `std::vector<bool>` is a packed special case whose elements are not real `bool`s. BFS is enough because reachability ignores distance. P5.2's Dijkstra over door midpoints is a separate function.
- **`std::ostringstream` with `std::fixed` and `std::setprecision`** for hint numbers. It formats `8.0` instead of `std::to_string`'s `8.000000`. It uses the "C" locale unless someone changes the global locale, which this program never does, so the decimal point is always `.`.
- **Seeded `std::mt19937` with a hand-written mapping to [0, 1)** in the property test. The engine `std::mt19937` is fully specified by the standard, so the same seed gives the same numbers on MSVC and gcc. `std::uniform_real_distribution` is **not**: each standard library may turn the engine's output into doubles differently, so Windows and Linux CI would test different trees. The test therefore converts the 32-bit output itself (`u = rng() * 0x1p-32`), so a failure seen on Linux can be reproduced on Windows.
- **A new static library target and `PUBLIC` linking.** `target_link_libraries(morphogen_domains PUBLIC morphogen_core)` means anything linking `morphogen_domains` also gets core and its include root `src/`. So the tests and the CLI write `#include "domains/architecture/Design.h"` with no extra include paths, following the single include root rule.

### 2.5 Decisions for you
| # | Question | Recommended default | Cheap now, costly later? |
|---|----------|--------------------|--------------------------|
| 1 | Where the domain code lives | New static library `morphogen_domains`, `src/domains/architecture/`, `namespace morphogen::architecture` | Medium: P6 builds on it |
| 2 | Task order | Land P4.2 (types) before P4.1 (parsing), keeping the plan's IDs | Cheap |
| 3 | Internal units and output | `double` meters inside; output in the input unit, rounded to 6 decimals in JSON only | **Yes**: every metric and the API |
| 4 | Layout tree representation | Flat `vector<variant<Split, Room>>`, root at 0, children by index | **Yes**: P5, P6 and sweeps walk it |
| 5 | Ids | `[a-z0-9_]+`, one namespace for rooms and openings | **Yes**: metric names and the schema |
| 6 | Room types | Closed list of 10 (living, kitchen, dining, bedroom, bathroom, entry, hall, office, laundry, storage) | **Yes**: schema, `count.<type>` metrics |
| 7 | Schema details | All blocks required, including `schema_version` and `units`; `to` optional (`"exterior"`); doors without sill/head; `pos` from the low-coordinate end | **Yes**: schema |
| 8 | Error codes | P3's 5 generic codes + Appendix A codes + new `UNKNOWN_ROOM`, `OPENINGS_OVERLAP`, `READ_FAILED` | **Yes**: the agent keys on codes |
| 9 | Room minimums | Shortest side per type, placeholder table (bedroom 8 ft, living 3.0 m, and so on) | Cheap: constants |
| 10 | Geometric tolerance | Absolute 1e-9 m | Medium |
| 11 | Shared JSON reading | Extract `JsonReader` into core; rewrite `Constraints.cpp` on it with P3 tests unchanged | Cheap now, costly later (two parsers drift) |
| 12 | CLI shape | `validate <file>`, `realize <file>`; `realize` returns geometry even with validation errors | **Yes**: API |
| 13 | Size cap | At most 64 rooms | Cheap |
| 14 | Hint numbers | Input unit; 1 decimal for ft, 2 for m | Cheap |
| 15 | Appendix A example | Keep verbatim as an `UNREACHABLE_ROOM` golden, plus a corrected valid copy; PLAN.md left as is | Cheap |

### 2.6 How it will be tested

All in `TEST_SUITE("gate_p4")`, plus the `gate_p4_cli` ctest entries.

**Tolerances.**
- **Meter designs** whose ratios and sizes are exact in binary (0.5, 0.25, 0.75, 0.375, whole meters) are checked **exactly**.
- **Feet designs** go through `0.3048`, which is not exact, so they are checked to **1e-9** in the input unit, the same as `kGeometryTolerance`.
- **The property test** compares summed areas to the footprint area with a **relative 1e-12**. Summing up to 64 rectangle areas gives rounding near 1e-14.
- **The rule:** no tolerance is loosened after the fact.

**P4.2 Types:**
- `toMeters(1, Feet) == 0.3048` exactly, and `fromMeters(toMeters(x))` returns within 1e-12 relative for sample values.
- Every enum value round-trips through `spelling` and `...FromSpelling`, and unknown words give `nullopt`.
- `Rect` width, depth and area.
- `minimumSide` covers every `RoomType`, and the bedroom minimum is 8 ft to 1e-12.

**P4.1 Schema and IO:**
- **The Appendix A file, verbatim**, parses with no errors, and every field is checked in meters (for example, the footprint `x0 = 3 × 0.3048`).
- **Round trip:** `toJson(parse(toJson(d))) == toJson(d)` for every golden design, and `toJson` of the Appendix A design gives back its numbers exactly as written (`10.8` style rounding, decision 3).
- **One test per parser error, with exact code and path:**
  - `INVALID_TYPE` at the top level, in a site field, in a layout node and in an opening;
  - `MISSING_FIELD` for `units`, `site/lot/w`, a split's `b`, a room's `type`, a window's `head`;
  - `UNKNOWN_FIELD` at the top level, on a split node holding `id`, and `sill` on a door;
  - `INVALID_VALUE` for `units: "yd"`, `domain: "pc"`, a room type `"bed_room"`, an id `"Bed1"`, `between` naming the same room twice, a door with both `room` and `between`, `lot.w = 0`, `latitude_deg: 91`, `north_deg: 360`, and 65 rooms;
  - `UNSUPPORTED_SCHEMA_VERSION` for 2;
  - `BAD_RATIO` for 0, 1 and 1.2.
- **All at once:** a design with several schema mistakes reports all of them in the documented order.
- **The refactor:** `gate_p3` passes with **no test file changed**, after `Constraints.cpp` moves onto `JsonReader`. Before and after the rewrite, a script dumps the full diagnostics (code, path, message, hint) for every P3 error test case, and the two dumps must be identical.

**P4.3 Realization**, all against hand-computed expectations written in the test:
- **A single room:** one room equal to the footprint, 4 exterior walls, and `side` correct on each.
- **Two rooms, `split x 0.25`, in meters:** exact rectangles, 6 walls, and the interior wall listed once with `rooms` in low-high order.
- **The Appendix A design:**
  - **Rooms:** living `x 3–13.8, y 15–47`; entry `13.8–27, 15–27.8`; bed1 `13.8–27, 27.8–47` (ft).
  - **Walls:** exactly the 10 segments below, 7 of them exterior:

    | Line | Pieces |
    |---|---|
    | y 15 | 2 |
    | y 27.8 | 1 |
    | y 47 | 2 |
    | x 3 | 1 |
    | x 13.8 | 2 |
    | x 27 | 2 |

  - **Totals:** exterior wall length 112 ft, the footprint perimeter.
  - **Openings:** `w1` spans x `5.4–11.4` on the front wall, and `d1` is centred at y `21.4` on `x = 13.8`.
- **A cross-branch alignment:** both halves split `y 0.5`, so the line `y = mid` holds two separate segments (different room pairs), grouped onto one line.
- **A three-level nested tree in meters**, with every rectangle exact.
- **Each `PlacementIssue`** from a minimal design.

**P4.4 Validator:**
- **One invalid design per validator code,** each made from a valid base with one change. Each checks the code, the exact path, and the key part of the hint (for example `minimum bedroom side is 8.0 ft; change the ratio at /layout/b`).
- **The Appendix A file, verbatim,** gives exactly one `UNREACHABLE_ROOM` at `/layout/b/b`, hint `add a door between "bed1" and "entry" or "living"`.
- **The corrected copy** gives no errors.
- **Boundary:** the Appendix A footprint, which touches its setbacks exactly, is not flagged.
- **Follow-on suppression:** an invalid `entry` gives `NO_ENTRY` and no `UNREACHABLE_ROOM`; a door to an unknown room gives `UNKNOWN_ROOM` only; a misplaced door still connects its rooms.
- **Order:** a design with four different mistakes reports them in the documented order.

**P4.5 CLI** (`gate_p4_cli` ctest entries, each checking stdout with `PASS_REGULAR_EXPRESSION` like `gate_p1_cli`):
- `validate` on the corrected golden gives `"ok":true`.
- `validate` on the verbatim Appendix A gives `"code":"UNREACHABLE_ROOM"`.
- `realize` on the corrected golden gives `"walls":[`.
- A file with broken JSON gives `"code":"BAD_JSON"`, and a missing file gives `"code":"READ_FAILED"`.
- `PASS_REGULAR_EXPRESSION` ignores the exit code, so one more entry, with no regex, runs `validate` on the invalid Appendix A file and passes only on exit code 0. That proves "an invalid design is not an engine failure".

**P4.6 Tests:**
- **Golden designs:** at least five hand-checked designs in `tests/data/architecture/`, each with its hand-computed rectangles in the test: 1 room, 2 rooms, Appendix A corrected, a 6-room ft house, and a 4-room m house with cross-branch alignment.
- **The property test:** 1 000 random trees from `std::mt19937` with fixed seed 4, each with 1 to 20 rooms, random axes and ratios in [0.05, 0.95], on random footprints from 5 to 30 m. For each:
  - **Tiling:**
    - the room areas sum to the footprint area (relative 1e-12);
    - no two rooms overlap by more than 1e-12 of the footprint area;
    - every room is inside the footprint.
  - **Walls:**
    - exterior wall length equals the footprint perimeter;
    - each room's perimeter equals the length of the walls it borders;
    - every interior wall has rooms on both sides that really touch it.
  - **Round trip:** `parseDesign(toJson(d))` reproduces the design.
- **Timing:** the test is not `slow`; 1 000 small trees take milliseconds.

**Gate:** `gate_p4` and `gate_p4_cli` pass on Windows and on both CI platforms, and `gate_p0` to `gate_p3` still pass unchanged.

## 3. Your decisions (filled in after review)
| # | Decision | Notes |
|---|----------|-------|
| 1 | Accepted: New static library `morphogen_domains`, `src/domains/architecture/`, `namespace morphogen::architecture` | 2026-12-06, by you, in chat ("accept all"). Further questions will be raised as they come up in the phase |
| 2 | Accepted: Land P4.2 (types) before P4.1 (parsing), keeping the plan's IDs | 2026-12-06, by you, in chat ("accept all"). Further questions will be raised as they come up in the phase |
| 3 | Accepted: `double` meters inside; output in the input unit, rounded to 6 decimals in JSON only | 2026-12-06, by you, in chat ("accept all"). Further questions will be raised as they come up in the phase |
| 4 | Accepted: Flat `vector<variant<Split, Room>>`, root at 0, children by index | 2026-12-06, by you, in chat ("accept all"). Further questions will be raised as they come up in the phase |
| 5 | Accepted: `[a-z0-9_]+`, one namespace for rooms and openings | 2026-12-06, by you, in chat ("accept all"). Further questions will be raised as they come up in the phase |
| 6 | Accepted: Closed list of 10 room types | 2026-12-06, by you, in chat ("accept all"). Further questions will be raised as they come up in the phase |
| 7 | Accepted: All blocks required; `to` optional (`"exterior"`); doors without sill/head; `pos` from the low-coordinate end | 2026-12-06, by you, in chat ("accept all"). Further questions will be raised as they come up in the phase |
| 8 | Accepted: P3's 5 generic codes + Appendix A codes + `UNKNOWN_ROOM`, `OPENINGS_OVERLAP`, `READ_FAILED` | 2026-12-06, by you, in chat ("accept all"). Further questions will be raised as they come up in the phase |
| 9 | Accepted: Shortest side per type, placeholder table | 2026-12-06, by you, in chat ("accept all"). Further questions will be raised as they come up in the phase |
| 10 | Accepted: Absolute 1e-9 m | 2026-12-06, by you, in chat ("accept all"). Further questions will be raised as they come up in the phase |
| 11 | Accepted: Extract `JsonReader` into core; rewrite `Constraints.cpp` on it with P3 tests unchanged | 2026-12-06, by you, in chat ("accept all"). Further questions will be raised as they come up in the phase |
| 12 | Accepted: `validate <file>`, `realize <file>`; `realize` returns geometry even with validation errors | 2026-12-06, by you, in chat ("accept all"). Further questions will be raised as they come up in the phase |
| 13 | Accepted: At most 64 rooms | 2026-12-06, by you, in chat ("accept all"). Further questions will be raised as they come up in the phase |
| 14 | Accepted: Input unit; 1 decimal for ft, 2 for m | 2026-12-06, by you, in chat ("accept all"). Further questions will be raised as they come up in the phase |
| 15 | Accepted: Appendix A kept verbatim as an `UNREACHABLE_ROOM` golden, plus a corrected valid copy; PLAN.md unchanged | 2026-12-06, by you, in chat ("accept all"). Further questions will be raised as they come up in the phase |

## 4. As built (written AFTER the tasks land)
### P4.2 Types (landed before P4.1, decision 2)
- **Deviations from the proposal, and why:**
  - **`minimumSide(type)` is `constexpr` in `Rules.h` and indexes the table directly.** The proposal had it declared in a `.cpp` and looping over the table. A `constexpr` check, `minimumSidesInEnumOrder()`, run by `static_assert`, now proves that row `n` is `RoomType(n)` and that every minimum is positive, so a direct index is safe. A table with rows out of order no longer compiles. I swapped two rows to check: `Rules.h(42): error C2607: static assertion failed`. The proposal's `static_assert` only promised one row per type.
  - **The bedroom minimum is written `8.0 * kMetersPerFoot`, not `2.4384`.** Multiplying by 8 (a power of two) is exact, so `fromMeters(minimumSide(Bedroom), Feet)` is exactly `8.0`, and the test compares exactly instead of with a 1e-12 tolerance.
  - **`kRoomTypeCount = 10`** sits in `Design.h`, with a `static_assert` that `Storage` is the last enum value, so the count and the enum cannot drift apart. `roomTypeFromSpelling` uses it to loop over every type.
  - **A single `fromSpelling` template** in `Design.cpp` does every `...FromSpelling`, so the text for each enum lives in exactly one place, its `spelling` switch, and the reverse lookup cannot disagree with it.
- **Files changed:**
  - New: `src/domains/architecture/Design.h`, `src/domains/architecture/Design.cpp`, `src/domains/architecture/Rules.h`, `tests/domains/architecture/test_design.cpp`.
  - `CMakeLists.txt`: the new `morphogen_domains` static library (`Design.cpp`; links core PUBLIC and the warnings PRIVATE). The tests link it. The `gate_p4` ctest entry with `LABELS gate_p4`.
  - Docs: `docs/architecture.md` (a new Architecture domain section), `CLAUDE.md` (also `Current phase: 4`), `docs/PLAN.md` (tracker), this note (Section 3 filled in, status confirmed).
- **Tests run, with real numbers** (`cmake --preset <p>`, `cmake --build --preset <p>`, `ctest --preset <p> --output-on-failure`, then `morphogen_tests --test-suite=gate_p4`):
  - **`windows-msvc-debug`:** build exit 0, no warnings. ctest 6/6 passed (`gate_p0` to `gate_p4`, plus `gate_p1_cli`). gate_p4: `test cases: 5 | 5 passed`, `assertions: 90 | 90 passed`.
  - **`ci-windows`** (`/WX`): 6/6 passed, with 5 cases and 90 assertions.
  - **`windows-msvc-release`:** 6/6 passed, with 5 cases and 90 assertions.
  - **Coverage:**
    - `toMeters(1 ft) == 0.3048` exactly, and 9 sample values round-trip within 1e-12 relative;
    - every value of all 5 enums round-trips through its spelling, and 7 unknown or wrong-case words give `nullopt`;
    - `Rect` width, depth and area;
    - every minimum is positive, and the bedroom minimum is exactly 8 ft;
    - a hand-built design reads back through `std::get_if` on both variants;
    - a copied `Design` changed in its ratio and id leaves the original untouched (decision 4's reason, tested).
- **Known limitations:**
  - **Nothing checks a hand-built `Design` for consistency yet**, such as child indices or tree shape. That is `realize`'s job (P4.3), as proposed.
  - **Linux untested** until the next CI push.
- **How to change each decision later:**
  - **A new room type:** add it to the enum before `Storage` moves, then update `kRoomTypeCount`, the `spelling` switch and the `kMinimumSides` row. The two `static_assert`s and `-Wswitch` point at whatever was missed. It also needs a schema version bump.
  - **Different minimums:** edit `kMinimumSides`.

### P4.1 Schema and IO
- **Deviations from the proposal, and why:**
  - **`JsonReader` has `object()`, `array()`, `has()` and `reportHere()` instead of `child()`.** Every child in the design schema is either required or has a fixed type. Returning a pointer only when the child exists *and* has the right type, while reporting `MISSING_FIELD` or `INVALID_TYPE` itself, removes a type check from every call site. `allowOnly` takes an optional hint, so a node or opening names the fields its own kind accepts.
  - **`expectObject(value, path, mustBe, hint, errors)` takes the start of the message.** P3's messages differ ("a hard clause must be an object" against "a constraint file must be a JSON object"), and keeping them byte-identical meant passing the wording in. `addDiagnostic` replaces P3's private `report` helper.
  - **For `integer()`, the hint passed in is used for a wrong type as well as a missing field.** That reproduces P3's `schema_version` hint exactly.
  - **How the refactor was checked.** A throwaway program (in the session scratchpad, not in the repo) linked `morphogen_core`, ran `parseConstraints` on 42 inputs, and printed every diagnostic as `code | path | message | hint`. The 42 inputs are every P3 test case plus extra branches: `tol` with an invalid op, a non-number `tol`, `tol: 0`, a null soft clause, a soft clause with four mistakes, and infinite or NaN numbers built in code. The 87 lines it printed **before** the rewrite and **after** it are identical (`diff` empty). `gate_p3` passed with no test file changed: 27 cases, 487 assertions.
  - **The layout depth is capped at 63 levels**, alongside the 64-room cap. The room count is only known at the leaves, so a deep chain of splits would otherwise recurse arbitrarily far before the count could stop it. No tree with 64 rooms is deeper than 63, so the cap rejects nothing legal. Nodes below the cap get `INVALID_VALUE` and are not read.
  - **Exterior doors are always written with `"to": "exterior"`.** The proposal left `to` out of the stored design, which would have made the Appendix A file fail an exact round trip. Writing it back makes `toJson(parseDesign(appendix_a)) == appendix_a` hold as a JSON value. The test confirms nlohmann compares `30` and `30.0` as equal.
  - **The corrected golden is named `appendix_a_connected.json`.** It is the verbatim file plus door `d2` between `entry` and `bed1`. Both files landed in this task because the parser tests need them. A script extracted `appendix_a.json` from `docs/PLAN.md` and confirmed it is byte-identical.
- **Files changed:**
  - New: `src/core/JsonReader.h`, `src/core/JsonReader.cpp`, `src/domains/architecture/DesignIO.h`, `src/domains/architecture/DesignIO.cpp`, `tests/domains/architecture/test_design_io.cpp`, `tests/data/architecture/appendix_a.json`, `tests/data/architecture/appendix_a_connected.json`.
  - `src/core/Constraints.cpp`: rewritten on `JsonReader` with the same behaviour.
  - `CMakeLists.txt`: `JsonReader.cpp` added to core, `DesignIO.cpp` added to domains, the new test file added.
  - Docs: `docs/architecture.md` (Design files), `CLAUDE.md`, `docs/PLAN.md` (tracker), this note.
- **Tests run, with real numbers** (`cmake --preset <p>`, `cmake --build --preset <p>`, `ctest --preset <p> --output-on-failure`, then each gate's doctest suite):
  - **`windows-msvc-debug`:** build exit 0, no warnings. ctest 6/6 passed. gate_p3: `27 | 27 passed`, `487 | 487 passed` (unchanged). gate_p4: `test cases: 15 | 15 passed`, `assertions: 504 | 504 passed`.
  - **`ci-windows`** (`/WX`): 6/6 passed, the same counts.
  - **`windows-msvc-release`:** 6/6 passed, the same counts.
  - **Coverage:**
    - the Appendix A file parsed with every field checked in meters;
    - exact JSON round trips for both golden files and for a meters design built in code;
    - `INVALID_TYPE` at 7 paths, `MISSING_FIELD` at 7, `UNKNOWN_FIELD` at 4 (two with their kind-specific hints checked), and `INVALID_VALUE` at 21 (several messages and hints checked exactly), plus 4 boundary values that must be accepted;
    - `UNSUPPORTED_SCHEMA_VERSION`, and `BAD_RATIO` for 0, 1, 1.2 and −0.5;
    - 64 rooms accepted and 65 rejected; a 63-split chain accepted, and a 64-split chain giving exactly two depth errors at the two deepest leaves;
    - four mistakes reported together in document order.
  - **Mutation check** (in Release, restored from a backup copy): without the 6-decimal output rounding, the round-trip test fails with `"d":32.00000000000001` and `"head":6.999999999999999`. That is exactly decision 3's reason, now visible in a test.
- **Known limitations:**
  - **References are not checked here:** room names in openings, `entry`, and ids used twice. That is the validator (P4.4), as designed.
  - **A hand-built `Design` with a bad child index makes `toJson` throw** (`std::out_of_range` from `.at()`). A cyclic one would recurse forever. Only engine code builds designs by hand. `realize` (P4.3) will check tree shape and throw `std::logic_error`.
  - **Linux untested** until the next CI push.
- **How to change each decision later:**
  - **A new field:** add it to the matching `allowOnly` list and kind hint, read it in `DesignParser`, write it in `toJson`, and bump the schema version.
  - **Different output rounding:** `kOutputScale` in `DesignIO.cpp`.

### P4.3 Realization
- **Deviations from the proposal, and why:**
  - **Two helpers were added to the public header:**
    - `findRoom(plan, id)`, which returns the first room with that id or −1. Placement needs it, and the validator and P5 metrics will too.
    - `WallSegment::length()`.
  - **`toOutputLength` and `toOutputArea` moved from `DesignIO.cpp`'s private helpers to `DesignIO.h`.** The realized plan's JSON must round exactly like the design's JSON. Area converts with two `fromMeters` calls, so ft² is m² / 0.3048².
  - **Walls are not sorted after they are built.** Edges are sorted once by `(orientation, at, from)` with `std::tie`, and lines and pieces are then produced in that order, so the output is already ordered. A test checks the order on every multi-room plan.
  - **The proposal miscounted the two-room test.** It said 6 walls, but a 0.25 x-split has **7**: the front and rear lines each hold two exterior pieces, one per room, because pieces only merge when their room pair is the same. The test expects 7.
  - **One test expectation was wrong in the first run, not the code.** The door between `a2` and `b2` in the rounding test sits on a wall only 0.3 m long (y 1.2 to 1.5), and the test door is 0.9 m wide, so `OutOfRange` is correct. The test now checks that the shared wall is found (wall 10) and the issue is `OutOfRange`.
  - **Overlapping rooms on one side of a line throw `std::logic_error`.** A real tiling never has them. Silently picking one would hide a bug.
- **Files changed:**
  - New: `src/domains/architecture/Realize.h`, `src/domains/architecture/Realize.cpp`, `tests/domains/architecture/test_realize.cpp`.
  - `src/domains/architecture/DesignIO.{h,cpp}`: the output rounding helpers are now public.
  - `CMakeLists.txt`: `Realize.cpp` added to domains, the test file added.
  - Docs: `docs/architecture.md` (Realization), `CLAUDE.md`, `docs/PLAN.md` (tracker), this note.
- **Tests run, with real numbers** (`cmake --preset <p>`, `cmake --build --preset <p>`, `ctest --preset <p> --output-on-failure`, then each gate's doctest suite):
  - **First run (`windows-msvc-debug`):** 23 cases, 1 failed (`test_realize.cpp(356)`, `CHECK( 4 == 0 )`). That was the wrong expectation above.
  - **After the fix:**
    - **`windows-msvc-debug`:** build exit 0, no warnings. ctest 6/6 passed. gate_p3: `27 | 27`, `487 | 487`. gate_p4: `test cases: 23 | 23 passed`, `assertions: 975 | 975 passed`.
    - **`ci-windows`** (`/WX`): 6/6 passed, the same counts.
    - **`windows-msvc-release`:** 6/6 passed, the same counts.
  - **Coverage:**
    - **A single room:** 4 exterior walls with their sides.
    - **Two rooms:** exact rectangles, a cut shared bit for bit, and 7 exact walls.
    - **Appendix A** (ft, to 1e-9):
      - the 3 rooms with paths;
      - all 10 walls with sides and room pairs, 7 of them exterior, totalling 112 ft;
      - `w1` at x 5.4–11.4, `d1` centred at y 21.4 on wall 6, and `d0` at x 18.9–21.9.
    - **The rounding case:** one branch cuts at `1.2` and the other at `1.2000000000000002`. They form one line, with no `a2|b1` sliver, and all 15 walls are exact to 1e-12.
    - **A three-level tree:** 4 exact rectangles and 13 walls.
    - **For every multi-room plan:** wall order, exterior length equal to the footprint perimeter, and each room's walls adding up to its perimeter.
    - **Placement:** every `PlacementIssue`, including a point contact (`NoSharedWall`) and a too-short shared wall (`OutOfRange`).
    - **Broken trees:** 4 kinds throw `std::logic_error`.
    - **JSON:** exact objects for a room, three walls and three openings, including an unplaced one.
  - **Mutation check** (in Release, restored from a backup copy): with the tolerance off in both line grouping and endpoint merging, 2 cases fail (the rounding test and a placement test).
- **Known limitations:**
  - **Placement is linear search over walls and rooms.** With at most 64 rooms and a few hundred walls this costs microseconds. P6 sweeps can index it if profiling ever says so.
  - **Openings ignore wall thickness and corners.** A window may sit flush against a room corner. The scene (P5.4) decides how that looks.
  - **Linux untested** until the next CI push.
- **How to change each decision later:**
  - **A different tolerance:** `kGeometryTolerance`.
  - **Keep collinear pieces with different room pairs as one wall:** drop the pair check in `cutLine`'s merge. Doors would then need a sub-range lookup.

### P4.4 Validator
- **Deviations from the proposal, and why:**
  - **Name lists in hints are sorted alphabetically.**
    - **The conflict.** My first version listed names in tree order, which disagreed with the note:
      - the test plan fixes the Appendix A hint as `add a door between "bed1" and "entry" or "living"`;
      - the exterior-sides example is `front, left, rear`.
    - **The rule.** Both are alphabetical, so every hint list now is: rooms, sides, doors and neighbours. A hint then does not change when an agent reorders the tree.
    - **Where the examples now differ.** Two of the note's examples are therefore not reproduced word for word: `rooms are: entry, living, bed1` becomes `rooms are: bed1, entry, living`. They were illustrations. The pinned test-plan string is matched exactly.
  - **Reachability is skipped whenever any door names an unknown room**, not just that door's edge.
    - **Why.** Dropping only the edge reports the room behind that door as unreachable as well. That breaks "a door to an unknown room gives `UNKNOWN_ROOM` only".
    - **The cost.** A genuinely unreachable room is not reported until the unknown name is fixed, but it will be reported then.
  - **`FOOTPRINT_OUTSIDE_SETBACKS` has a second form at `/site/setbacks`**, for setbacks that leave no buildable area at all. A range hint like "x 3.0 to −2.0" would make no sense, so the hint gives the lot size instead.
  - **`OPENING_OUT_OF_RANGE` for position has two hints:**
    - an opening wider than its wall says so;
    - otherwise the hint gives the valid `pos` range, `[w/2L, 1 − w/2L]`, to 2 decimals.
  - **`NO_ENTRY` has two messages:** "is not an opening" and "is not an exterior door". Both share the code, path and hint.
  - **One window can produce two errors.** A window can be out of range both along its wall and in height. Each is a separate problem at a separate path, so both are reported.
- **Files changed:**
  - New: `src/domains/architecture/Validate.h`, `src/domains/architecture/Validate.cpp`, `tests/domains/architecture/test_validate.cpp`.
  - `CMakeLists.txt`: `Validate.cpp` added to domains, the test file added.
  - Docs: `docs/architecture.md` (Validation), `CLAUDE.md`, `docs/PLAN.md` (tracker), this note.
- **Tests run, with real numbers** (`cmake --build --preset <p>`, `ctest --preset <p> --output-on-failure`, then each gate's doctest suite):
  - **Build mistakes along the way.** The first build passed all 37 cases, but the helper printed every diagnostic with `MESSAGE` on every run. My first replacement put a raw line break inside a string literal: `error C2001: newline in constant`, a build failure, not a test failure. The fix was `'\n'`.
  - **After the alphabetical-hint and unknown-room changes:**
    - **`windows-msvc-debug`:** build exit 0, no warnings. ctest 6/6 passed. gate_p3: `27 | 27`, `487 | 487`. gate_p4: `test cases: 37 | 37 passed`, `assertions: 1243 | 1243 passed`.
    - **`ci-windows`** (`/WX`): build exit 0, 6/6 passed, the same counts.
    - **`windows-msvc-release`:** build exit 0, 6/6 passed, the same counts.
  - **Coverage (14 new cases):**
    - **Every validator code** is covered, each from a valid base with one change, checking the code, the exact path, and the message or hint.
    - **Appendix A verbatim** gives exactly one `UNREACHABLE_ROOM` at `/layout/b/b` with the pinned hint.
    - **Clean designs:**
      - the corrected copy and a four-room design give no errors;
      - so does the footprint exactly on its setbacks, a head exactly at the ceiling, an opening exactly at the end of its wall, and two windows that only touch.
    - **Metres hints** use 2 decimals (`bed1 is 13.20 x 1.60 m`, `minimum bedroom side is 2.44 m`).
    - **Every suppression rule** is tested.
    - **Order:** a four-mistake design reports `DUPLICATE_ID`, `FOOTPRINT_OUTSIDE_SETBACKS`, `OPENING_OUT_OF_RANGE`, `UNREACHABLE_ROOM`, in that order.
  - **Mutation checks** (in Release, restored from a backup copy, `cmp` identical):
    1. With reachability running from room 0 after `NO_ENTRY`, the `NO_ENTRY` case fails.
    2. With misplaced doors not counted as connections, "a door on a wall too short for it … still connects" fails.
- **Known limitations:**
  - **Hint wording is not frozen by a schema.** The agent (P9) should key on `code` and `path`, and treat `hint` as advice.
  - **`kMinimumSides` is still the placeholder table** from P4.2.
  - **Linux untested** until the next CI push.
- **How to change each decision later:**
  - **Tree-order hints:** remove the `sorted` call in `joinComma` and `joinOr`.
  - **Finer reachability suppression:** in `checkReachability`, skip only the edges of doors with unknown rooms, and also skip the rooms those doors name.

### P4.5 CLI
- **Deviations from the proposal, and why:**
  - **Six ctest entries, `gate_p4_cli_*`, all labelled `gate_p4`,** rather than one `gate_p4_cli` name. ctest allows only one command per entry, and the note lists six checks. The label keeps `ctest -L gate_p4` running all of them.
  - **The regexes check more than the minimum:**
    - **`validate_valid`** matches `"data":{"valid":true},"errors":[],"ok":true`.
    - **`validate_invalid`** needs `"valid":false`, then `UNREACHABLE_ROOM` with path `/layout/b/b`. It relies on nlohmann's sorted key order, which `dump()` always uses.
    - **`realize`** needs a non-empty `walls` array and `"ok":true`.
  - **A directory given as the design file is `READ_FAILED`.** On Linux an `ifstream` can open a directory and then read nothing, which would surface as a confusing `BAD_JSON`.
  - **`validate`'s `valid` is simply "errors is empty".** It is therefore false for argument and read errors too. That is one rule, and an agent cannot mistake a failed read for a pass. `realize` leaves `data` as `{}` when the design did not parse.
  - **Argument errors for the design commands** reuse the existing codes:
    - no file is `MISSING_ARGUMENT`;
    - a second argument is `UNKNOWN_ARGUMENT`.
  - **New test file:** `tests/data/architecture/broken.json`, a truncated design used for `BAD_JSON`.
- **Files changed:**
  - `src/cli/main.cpp`: `readJsonFile`, `loadDesign`, `runValidate`, `runRealize`, and a longer usage hint.
  - `CMakeLists.txt`: `morphogen-cli` links `morphogen_domains`; six ctest entries.
  - New: `tests/data/architecture/broken.json`.
  - Docs: `docs/architecture.md` (CLI envelope), `CLAUDE.md`, `docs/PLAN.md` (tracker), this note.
- **Tests run, with real numbers:**
  - **All three presets** (`windows-msvc-debug`, `ci-windows` with `/WX`, `windows-msvc-release`): build exit 0 and no warnings. ctest passed 12/12: `gate_p0`, `gate_p1`, `gate_p1_cli`, `gate_p2`, `gate_p3`, `gate_p4`, and the six `gate_p4_cli_*` entries.
  - **By hand (Debug), every case exiting 0:**
    - **The corrected golden** gives `{"data":{"valid":true},"errors":[],"ok":true,...}`.
    - **The verbatim golden** gives one `UNREACHABLE_ROOM` at `/layout/b/b`.
    - **`broken.json`** gives `BAD_JSON` with hint `fix the JSON syntax near line 5, column 1`.
    - **A missing file** gives `READ_FAILED`. So does a directory.
    - **No file** gives `MISSING_ARGUMENT`, and two files give `UNKNOWN_ARGUMENT`.
    - **A `1e400` number** gives `BAD_JSON` (`number overflow parsing '1e400'`).
    - **`realize` on the corrected golden** gives 3 rooms and 10 walls, with `w1` at x 5.4–11.4, y 15.
  - **Mutation check** (in Release, restored from a backup copy, `cmp` identical):
    - With the CLI exiting 1 whenever `ok` is false, exactly `gate_p4_cli_validate_invalid_exit` fails ("86% tests passed, 1 tests failed out of 7"). This proves the regex entries ignore the exit code, and that the extra entry is what guards it.
    - **A false start:** my first attempt's patch script did not match the formatted source and applied nothing. That run "passed" on unmodified code, and I discarded it before redoing the mutation with `sed`.
- **Known limitations:**
  - **The file path appears in `BAD_JSON` and `READ_FAILED` messages exactly as given** (relative or absolute). It is not normalised.
  - **Linux untested** until the next CI push.
- **How to change each decision later:**
  - **Omit `valid` on read errors:** set `data` only after `readJsonFile` succeeds.
  - **A `--pretty` flag:** add it to `loadDesign`'s argument loop, and pass an indent to `dump`.

### P4.6 Tests
- **Deviations from the proposal, and why:**
  - **The golden designs have their own file, `test_golden_designs.cpp`.** Section 1's file table lists only `test_layout_property.cpp` for P4.6. Keeping the hand-computed houses apart from the random property test makes each file read as one idea.
  - **The random numbers come from raw `std::mt19937` output reduced with `%`,** not `uniform_int_distribution` or `uniform_real_distribution`. `mt19937`'s sequence is fixed by the standard, but the distributions are implementation-defined. With them, seed 4 would test different trees on gcc and MSVC, and a Linux failure could not be reproduced on Windows. The modulo bias, under 1e-6, does not matter here.
  - **Ratios are k/1000 and footprint sizes are whole centimetres.**
    - **The range** is still [0.05, 0.95] and 5–30 m, as proposed.
    - **Why.** Those values survive `toJson`'s 6-decimal rounding exactly, so the round trip can demand bit-identical rectangles rather than a tolerance.
    - **The lot size** is computed from integer centimetres (`(wCm + 200) / 100.0`), not as `w + 2.0`, so that it too is the correctly rounded decimal.
  - **What "the round trip reproduces the design" means.** There is no `operator==` on `Design`, so it is checked two ways:
    - `toJson(parseDesign(toJson(d)))` equals `toJson(d)`;
    - the realized rectangles of the reread design are bit-identical, with the same ids.
  - **The property test also checks each wall,** not only interior ones: `from < to`, and every room on a wall has its edge on the wall's line and covers its span.
  - **Six-room cross-branch alignment, and what it does not prove.** In the six-room house, x = 33 ft is cut in both branches with different arithmetic (`15 + 0.6·30` and `25 + 0.4·20`, in metres after conversion). The test checks that both wall segments on that line have an identical `at`. This one may be exactly equal before snapping, so the rounding case proper stays covered by P4.3's `1.2` / `1.2000000000000002` test.
  - **One summary `MESSAGE` per run:** the tree, room and wall counts and the worst relative errors. These are the numbers in `docs/validation.md`.
  - **Timing.** The note said "milliseconds". Release takes 0.17 s for all of `gate_p4`. Debug takes 2.75 s, nearly all of it the property test with MSVC's checked iterators. It is not marked slow.
- **Golden designs added** (all valid, every opening placed), with rectangles worked out by hand and checked to 1e-9 in the input unit:
  - **`single_room.json`** (m): one living room [2,8]×[3,11]. 4 walls, all exterior.
  - **`two_rooms.json`** (m): hall [1,3]×[2,7] and living [3,9]×[2,7]. 7 walls, 6 exterior.
  - **`appendix_a_connected.json`** (ft, from P4.1): 10 walls, 7 exterior.
  - **`six_rooms_ft.json`** (ft):
    - rooms: entry [5,15]×[20,32], living [15,33]×[20,32], kitchen [33,45]×[20,32], bed1 [5,25]×[32,50], bath [25,33]×[32,50], bed2 [33,45]×[32,50];
    - 18 walls (H 3 + 4 + 3, V 2 + 1 + 1 + 2 + 2), 10 exterior;
    - six doors, and three windows.
  - **`four_rooms_m.json`** (m):
    - rooms: entry [2,6]×[3,6], living [2,6]×[6,13], kitchen [6,10]×[3,6], bed1 [6,10]×[6,13];
    - 12 walls, 8 exterior;
    - the footprint touches all four setbacks exactly, and y = 6 is cut in both branches.
- **Files changed:**
  - New tests: `tests/domains/architecture/test_golden_designs.cpp`, `tests/domains/architecture/test_layout_property.cpp`.
  - New data: `tests/data/architecture/{single_room,two_rooms,six_rooms_ft,four_rooms_m}.json`.
  - `CMakeLists.txt`: the two test files.
  - Docs: `docs/validation.md` (new entry), `CLAUDE.md`, `docs/PLAN.md` (tracker), this note.
- **Tests run, with real numbers:**
  - **All three presets** (`windows-msvc-debug`, `ci-windows` with `/WX`, `windows-msvc-release`):
    - build exit 0, no warnings, and ctest 12/12 passed;
    - gate_p4: `test cases: 43 | 43 passed`, `assertions: 15436 | 15436 passed`;
    - gate_p0–p3 unchanged (10, 31 (30 in Release), 35 and 27 cases, all passed).
  - **Property test summary:** `realized 1000 trees: 10683 rooms, 33048 walls; worst relative errors: area 5.6268e-16, overlap 0, exterior 4.55622e-16, room perimeter 6.50482e-16`, identical on all three presets.
  - **Mutation check** (in Release, restored from a backup copy, `cmp` identical): an x split computed from the depth instead of the width, which is PLAN's "ratio applied to the wrong axis". 14 of 43 cases fail, including the property test and all four multi-room goldens.
- **Known limitations:**
  - **The trees cover up to 20 rooms,** not the 64-room maximum, as the note proposed.
  - **Random room types are not validated** (no doors). The property test is about geometry, and validation is covered by `test_validate.cpp`.
  - **Linux untested** until the next CI push. gcc will produce the same trees, because only raw `mt19937` output is used.
- **How to change each decision later:**
  - **More or larger trees:** change `kTrees`, or the `below(rng, 20)` room count.
  - **Continuous ratios:** generate any double in range, and compare the round trip with a 1e-6 tolerance instead of bit equality.

## 5. Change log
- 2026-12-06: proposal written.
- 2026-12-06: decisions 1 to 15 accepted.
- 2026-12-06: P4.2 landed (design types, units, spellings, Rules.h, the morphogen_domains library, gate_p4 registered).
- 2026-12-06: P4.1 landed (JsonReader shared by both parsers, parseDesign, toJson(Design), the Appendix A goldens).
- 2026-12-06: P4.3 landed (realize: rooms, deduplicated walls, opening placement; toJson(plan)).
- 2026-12-06: P4.4 landed (validate: every Appendix A code plus UNKNOWN_ROOM and OPENINGS_OVERLAP, fixed order, follow-on suppression, alphabetical hint lists).
- 2026-12-06: P4.5 landed (CLI validate and realize, READ_FAILED and BAD_JSON, six gate_p4_cli ctest entries).
- 2026-12-06: P4.6 landed (five golden designs, 1000-tree tiling property test, validation log entry).
