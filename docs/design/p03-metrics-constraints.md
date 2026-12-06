# Design note: P03 Metrics and constraints

Status: confirmed
Tasks covered: P3.1 to P3.4

## 1. Goal in plain language
After this phase the engine can hold a design's measured results as named numbers with units (`total_area = 1100 ft2`, `flow.dp_pa = 12.3 Pa`). It can read a constraint file that says what a good design must satisfy and what it should improve, and grade a set of metrics against it. The verdict is per-rule pass/fail with how far off each failed rule is, whether the design is feasible overall, and one weighted score for comparing feasible designs. Nothing here knows about rooms or airflow. It is pure data and logic, the "judge" half of D7 ("the agent proposes, the code judges"), which every later domain plugs its metrics into.

## 2. Proposal (written BEFORE any code)

### 2.1 What will be built

New files, all in `src/core/` (headless). Every `.cpp` is added explicitly to `morphogen_core` in `CMakeLists.txt`.

| File | Task | Contents |
|---|---|---|
| `src/core/Metrics.h`, `.cpp` | P3.1 | `MetricValue`, `class Metrics` (sorted by name), `isValidMetricName`, `toJson(Metrics)` |
| `src/core/Diagnostic.h` | P3.2 | `Diagnostic {code, path, message, hint}`, the in-memory form of one envelope error (decision 7) |
| `src/core/Envelope.h`, `.cpp` (edit) | P3.2 | one overload `addError(envelope, const Diagnostic&)` |
| `src/core/Constraints.h`, `.cpp` | P3.2 | `ConstraintOp`, `Goal`, `HardClause`, `SoftClause`, `ConstraintSet`, `parseConstraints(json)` |
| `src/core/Evaluation.h`, `.cpp` | P3.3 | `HardResult`, `SoftResult`, `Evaluation`, `evaluate(constraints, metrics)`, `toJson(Evaluation)` |
| `tests/core/test_metrics.cpp` | P3.1 | names, units, ordering, duplicates, JSON |
| `tests/core/test_constraints.cpp` | P3.2 | parsing, every error code with its JSON Pointer path |
| `tests/core/test_evaluation.cpp` | P3.3, P3.4 | hand-calculated verdicts, boundaries, `eq` tolerance, unknown metrics, score |
| `tests/data/constraints/architecture_example.json`, `airflow_example.json` | P3.4 | the two Appendix B examples, copied unchanged |
| `docs/architecture.md` | P3.1 to P3.3 | Conventions: metric names, units, the constraint file, the verdict rules |

No CLI command in this phase. The plan adds `validate`/`realize` in P4.5 and evaluation commands later, and they will call these functions. As before, the comments in the sketches below are for this note only. The real files carry none.

**`src/core/Metrics.h`:**
```cpp
#pragma once
#include <nlohmann/json.hpp>
#include <cstddef>
#include <map>
#include <string>
#include <vector>

namespace morphogen {

struct MetricValue
{
    double value = 0.0;
    std::string unit;          // free text, e.g. "m2", "ft2", "Pa", "K/W", "h", "count", "1" (dimensionless)
};

// "rooms.living.sun_hours.dec21": lowercase letters, digits and '_' in parts joined by single dots.
bool isValidMetricName(const std::string& name);

class Metrics
{
  public:
    // Throws std::invalid_argument for a bad name, a non-finite value or an empty unit,
    // and std::logic_error if the name is already present (a domain computing a metric twice is a bug).
    void add(const std::string& name, double value, const std::string& unit);

    bool has(const std::string& name) const;
    const MetricValue* find(const std::string& name) const;   // nullptr if absent
    std::vector<std::string> names() const;                   // sorted
    std::size_t size() const;
    bool empty() const;

    using const_iterator = std::map<std::string, MetricValue>::const_iterator;
    const_iterator begin() const;
    const_iterator end() const;

  private:
    std::map<std::string, MetricValue> values_;
};

// {"count.bedroom": {"value": 2, "unit": "count"}, ...} in name order.
nlohmann::json toJson(const Metrics& metrics);

}
```

**`src/core/Diagnostic.h`** (header-only):
```cpp
#pragma once
#include <optional>
#include <string>

namespace morphogen {

struct Diagnostic
{
    std::string code;                    // "UNKNOWN_FIELD", "UNKNOWN_METRIC", ...
    std::optional<std::string> path;     // JSON Pointer into the input document; nullopt = no location
    std::string message;
    std::string hint;
};

}
```
`Envelope.h` gains `void addError(nlohmann::json& envelope, const Diagnostic& d);`, which forwards to the existing `addError`.

**`src/core/Constraints.h`:**
```cpp
#pragma once
#include "core/Diagnostic.h"
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <vector>

namespace morphogen {

constexpr int kConstraintSchemaVersion = 1;
constexpr double kDefaultEqTolerance = 1e-9;

enum class ConstraintOp { Le, Ge, Eq };
enum class Goal { Minimize, Maximize };

struct HardClause
{
    std::string metric;
    ConstraintOp op = ConstraintOp::Le;
    double value = 0.0;
    double tolerance = kDefaultEqTolerance;   // used by Eq only
};

struct SoftClause
{
    std::string metric;
    Goal goal = Goal::Minimize;
    double weight = 1.0;
    double scale = 1.0;
};

struct ConstraintSet
{
    std::vector<HardClause> hard;
    std::vector<SoftClause> soft;
};

struct ParsedConstraints
{
    std::optional<ConstraintSet> constraints;   // present only when errors is empty
    std::vector<Diagnostic> errors;             // every problem found, not just the first
};

// Takes an already-parsed JSON document (the CLI turns text into JSON and reports syntax errors itself).
ParsedConstraints parseConstraints(const nlohmann::json& document);

const char* toString(ConstraintOp op);   // "le", "ge", "eq"
const char* toString(Goal goal);         // "minimize", "maximize"

}
```

**The constraint file** (Appendix B, made precise):
```json
{
  "schema_version": 1,
  "hard": [ { "metric": "count.bedroom", "op": "eq", "value": 2, "tol": 0 } ],
  "soft": [ { "metric": "cost.estimate", "goal": "minimize", "weight": 1.0, "scale": 10000 } ]
}
```

| Field | Required | Rule |
|---|---|---|
| `schema_version` | no (default 1) | must be 1 (decision 5) |
| `hard`, `soft` | no (default empty) | arrays of objects |
| `metric` | yes | non-empty string |
| `op` | yes (hard) | `"le"`, `"ge"` or `"eq"` |
| `value` | yes (hard) | finite number |
| `tol` | no | finite number ≥ 0, only allowed when `op` is `"eq"`, default 1e-9 (decision 3) |
| `goal` | yes (soft) | `"minimize"` or `"maximize"` |
| `weight` | no (default 1) | finite number ≥ 0 |
| `scale` | no (default 1) | finite number > 0 |

Any other key, at the top level or inside a clause, is an error. This follows the plan's rule that unknown fields are errors, so a model's typo surfaces at once.

**`src/core/Evaluation.h`:**
```cpp
#pragma once
#include "core/Constraints.h"
#include "core/Diagnostic.h"
#include "core/Metrics.h"
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <vector>

namespace morphogen {

struct HardResult
{
    HardClause clause;
    std::optional<double> actual;   // nullopt when the metric is unknown
    std::string unit;               // the metric's unit, "" when unknown
    bool passed = false;
    double violation = 0.0;         // 0 when passed; otherwise how far outside, in the metric's unit
};

struct SoftResult
{
    SoftClause clause;
    std::optional<double> actual;
    std::string unit;
    double contribution = 0.0;      // +weight*actual/scale for maximize, -weight*actual/scale for minimize
};

struct Evaluation
{
    std::vector<HardResult> hard;   // same order as the constraint file
    std::vector<SoftResult> soft;
    bool feasible = false;          // every hard clause passed and no errors
    double softScore = 0.0;         // sum of contributions; higher is better (decision 4)
    std::vector<Diagnostic> errors; // UNKNOWN_METRIC, one per unknown name per clause
};

Evaluation evaluate(const ConstraintSet& constraints, const Metrics& metrics);
nlohmann::json toJson(const Evaluation& evaluation);

}
```

**The verdict rules**, where `a` is the actual value and `v` the target:

| op | passes when | violation when failed |
|---|---|---|
| `le` | `a <= v` | `a - v` |
| `ge` | `a >= v` | `v - a` |
| `eq` | `abs(a - v) <= tol` | `abs(a - v) - tol` |

Boundaries are inclusive (`a == v` passes `le` and `ge`, and `abs(a - v) == tol` passes `eq`). Results come back in file order, so result `i` answers clause `i`.

**`toJson(Evaluation)`** (snake_case, like the envelope):
```json
{
  "feasible": false,
  "soft_score": -1.2,
  "hard": [ { "metric": "total_area", "op": "le", "value": 1200, "actual": 1250, "unit": "ft2", "passed": false, "violation": 50 } ],
  "soft": [ { "metric": "cost.estimate", "goal": "minimize", "weight": 1, "scale": 10000, "actual": 12000, "unit": "usd", "contribution": -1.2 } ]
}
```
`tol` appears only on `eq` results. `actual` is `null` for an unknown metric. The CLI (P4 onward) puts this object in the envelope's `data` and the `errors` in its `errors`.

**Error codes** (each a `Diagnostic` with a JSON Pointer `path` into the constraint file):

| Code | When | Example path |
|---|---|---|
| `INVALID_TYPE` | the document is not an object; `hard`/`soft` not arrays; a clause not an object; a field of the wrong JSON type | `/hard/0/value` |
| `MISSING_FIELD` | a required field is absent | `/soft/1/goal` |
| `UNKNOWN_FIELD` | any key not in the table above | `/hard/0/target` |
| `INVALID_VALUE` | right type, bad value: unknown `op`/`goal`, empty `metric`, non-finite number, `tol < 0`, `tol` on a non-`eq` clause, `weight < 0`, `scale <= 0` | `/hard/2/op` |
| `UNSUPPORTED_SCHEMA_VERSION` | `schema_version` present and not 1 | `/schema_version` |
| `UNKNOWN_METRIC` | (evaluation) a clause names a metric the design does not have | `/hard/1/metric` |

Every message names what was found, and every hint says what would be accepted, for example `op must be "le", "ge" or "eq"`. For `UNKNOWN_METRIC` the hint gives up to 3 closest available names by edit distance and the total count, for example `did you mean "count.bedroom"? 14 metrics are available`. The full sorted name list goes into the evaluation JSON as `"available_metrics"`, only when an `UNKNOWN_METRIC` occurred (decision 6).

**CMake:**
- `morphogen_core` gains `Metrics.cpp`, `Constraints.cpp` and `Evaluation.cpp`.
- The test target gains the three test files.
- `gate_p3` is registered in P3.1 (`add_test(NAME gate_p3 COMMAND morphogen_tests --test-suite=gate_p3)`, `LABELS gate_p3`).

### 2.2 How the pieces fit

```
domain code (P4 architecture, P27 airflow)        constraint file (from user or agent, JSON text)
        │ metrics.add("total_area", 1250, "ft2")          │ CLI: text → nlohmann::json (syntax errors reported there)
        ▼                                                 ▼
   Metrics  (std::map, sorted by name)          parseConstraints(json) ──► ParsedConstraints
        │                                                 │   ├─ errors: vector<Diagnostic> (all of them)
        │                                                 │   └─ constraints: ConstraintSet (only if no errors)
        └──────────────────────┬──────────────────────────┘
                               ▼
                 evaluate(constraintSet, metrics) ──► Evaluation
                               │   per hard clause: find metric → passed?, violation
                               │   per soft clause: find metric → contribution
                               │   unknown metric → Diagnostic UNKNOWN_METRIC (+ nearest names)
                               │   feasible = all hard passed && errors empty
                               ▼
                 toJson(evaluation) ──► envelope "data";  errors ──► addError(envelope, d) ──► "errors"
```

- **Who owns what.** Everything is plain values: strings, doubles and vectors. `Metrics` owns its map, and `Evaluation` copies each clause into its result, so it stands alone after `evaluate` returns. No pointers survive a call, and nothing is shared or global.
- **Errors are data, not exceptions.** A typo in a constraint file is the user's or the agent's mistake, and it is reported back as a `Diagnostic` with a path and a hint. Exceptions are kept for engine bugs (a domain adding a metric twice, a NaN metric), which the CLI already turns into `INTERNAL_ERROR` with exit 1. This is the same split P1.3 set up for argument errors.
- **Parsing and evaluation are separate steps.** A constraint file can be checked without any design. The agent can validate its constraints once, then evaluate many designs against them.

### 2.3 Why this design

- **Decision:** `Metrics` is a `std::map<std::string, MetricValue>`, sorted by name (decision 1).
  **Reason:** "ordered map" in the plan. Sorted order is deterministic on every platform, so metric JSON, test output and the `available_metrics` list are byte-stable for golden tests (P17) without extra work. Lookups are by name, and designs have tens to hundreds of metrics, so a tree map is fast enough.
  **Rejected alternative:** insertion order, with a vector plus an index map (order would depend on domain code order, which is less predictable and needs two structures in sync); `std::unordered_map` (iteration order differs between MSVC and gcc, which would break golden output).
  **Cost:** domains cannot choose the order metrics are listed in. Grouping comes from the dotted prefixes instead (`rooms.*` sort together).
- **Decision:** a unit string is stored with each metric and copied into the results, but never converted (decision 2).
  **Reason:** the plan asks for units recorded per metric, and the agent and the final report must show "1250 ft2", not a bare 1250. Conversions belong to the units phase (P23) and the domains (P4.1 normalizes ft and m on input).
  **Rejected alternative:** a unit type system (much more code, and nothing needs arithmetic on units yet); no units at all (the agent would guess).
  **Cost:** a constraint value is assumed to be in the metric's unit. A file that says `1200` against a metric in m² is wrong, and nothing catches it. The result shows the unit, so a person or the agent can see it.
- **Decision:** `eq` has an absolute tolerance `tol`, default 1e-9, allowed only on `eq` (decision 3).
  **Reason:** the plan's own examples use `eq` on counts and flags (`count.bedroom eq 2`, `reachable_from_entry eq 1`), which are whole numbers stored exactly in a double, so a tiny default changes nothing there. It also absorbs last-bit rounding when a domain computes a count through floating-point arithmetic. A real-valued `eq` should state its own `tol`. A default large enough for areas would silently accept wrong counts.
  **Rejected alternative:** an exact default (`tol = 0`, brittle the first time a count goes through a float division); a relative tolerance (surprising near zero, where most flags live); allowing `tol` on `le`/`ge` (the plan reserves it for `eq`, and a slack on inequalities is just a different `value`).
  **Cost:** a user writing `area eq 1100` without `tol` gets an almost-exact comparison. The result's `violation` shows how far off it was, so this is visible, not silent.
- **Decision:** the soft score is a sum where **higher is better**: maximize adds `weight·actual/scale`, minimize subtracts it (decision 4).
  **Reason:** one number to rank designs, with each term in "scale units" so different units are comparable (the plan's reason for `scale`). "Higher is better" reads naturally as a score, and the agent and the sweep (P6) can sort descending.
  **Rejected alternative:** a cost where lower is better (equally valid, the opposite sign); normalizing each term to [0, 1] across a batch of designs (the score of one design would depend on the others, so it could not be computed alone).
  **Cost:** the score's absolute value means nothing. Only differences between designs evaluated against the same file do. It is linear, so there are no diminishing returns or targets. The soft score is computed for infeasible designs too, and ranking must check `feasible` first.
- **Decision:** `schema_version` is optional in the constraint file and defaults to 1. Any other value is an error (decision 5).
  **Reason:** the Appendix B examples omit it, and they are the files people and the agent will copy. Accepting them as version 1 keeps them valid, and a version 2 file is still rejected loudly.
  **Rejected alternative:** required (it breaks the plan's own examples).
  **Cost:** when version 2 arrives, files without a version are silently treated as version 1. That is the intended reading, but it must stay true.
- **Decision:** `UNKNOWN_METRIC` hints name up to 3 nearest metrics, and the full list goes into the evaluation JSON (decision 6).
  **Reason:** the plan says the error lists the available names. A real design has 50 to 200 metrics, which would make a hint unreadable and flood a model's context. "Did you mean" fixes the common case (a typo), and `available_metrics` in `data` gives the rest when needed.
  **Rejected alternative:** all names in the hint (too long); no suggestions (the agent would have to request the list separately).
  **Cost:** a small edit-distance helper (Levenshtein, about 20 lines).
- **Decision:** a shared `Diagnostic` struct, with `parseConstraints` returning all errors instead of throwing at the first (decision 7).
  **Reason:** P4's validator will produce the same kind of record (code, JSON Pointer, message, hint). One type means one `addError` path into the envelope. Reporting every problem at once lets the agent fix a whole file in one round trip instead of one error per call.
  **Rejected alternative:** throwing a custom exception (stops at the first error, and mixes user mistakes with engine bugs); returning only the first error.
  **Cost:** the parser must keep going after an error and avoid follow-on errors. A clause with a bad `op` is still checked for its other fields, but is not added to the set.
- **Decision:** metric names follow `[a-z0-9_]+(\.[a-z0-9_]+)*`, checked in `Metrics::add` (decision 8).
  **Reason:** the plan says "dotted names". Every Appendix B example already fits this grammar (`rooms.living.sun_hours.dec21`, `flow.dp_pa`), so names are safe in JSON keys, file names and shells. Checking at `add` catches a domain bug at its source.
  **Rejected alternative:** any string (spaces and capitals would creep in, and the agent would have to guess the spelling); checking names in constraint files too (unnecessary, because a name that cannot exist is simply reported as `UNKNOWN_METRIC`).
  **Cost:** room names in metric paths must be normalized by the domain (`rooms.living_room.area`, not `rooms.Living Room.area`).
- **Decision:** adding a metric twice throws `std::logic_error`.
  **Reason:** a domain computing the same metric twice is a bug, and silently keeping either value would hide it.
  **Rejected alternative:** overwrite (the last write wins, invisibly).
  **Cost:** a domain that wants to update a value must build a new `Metrics`. None needs to.

### 2.4 C++ concepts used here

- **`std::map<std::string, MetricValue>`**: a balanced tree that keeps its keys sorted. Iterating it, which `toJson` and `names()` do, always visits names in alphabetical order, on every compiler. That is the whole reason it was chosen over `std::unordered_map`, whose order is unspecified. `find` costs about log₂(n) string comparisons, around 8 for 200 metrics.
- **Returning `const MetricValue*` from `find`**: "a pointer to the stored value, or `nullptr` if there is none". It avoids copying the unit string on every lookup. `std::optional<MetricValue&>` does not exist in C++17, and `std::optional<MetricValue>` would copy. The pointer is valid until the `Metrics` object is changed or destroyed, and `evaluate` only uses it within the call.
- **`std::optional<double>` for `actual`**: a result for an unknown metric has no actual value, and `nullopt` says so honestly. A sentinel such as NaN or 0 could be mistaken for a real measurement. In JSON it becomes `null`.
- **`std::optional<ConstraintSet>` inside `ParsedConstraints`**: the set exists only when parsing succeeded. A caller cannot accidentally evaluate a half-parsed file, because they must check `constraints.has_value()` (or `errors.empty()`) first.
- **`enum class ConstraintOp { Le, Ge, Eq }` plus `toString`**: inside the engine an operator is one of three values, and a `switch` over them is checked by gcc's `-Wswitch` (P2.1). Spelled-out strings exist only at the edges, in parsing and JSON output, so a typo like `"lte"` can only enter through the parser, which rejects it.
- **`std::vector<Diagnostic>` accumulated by the parser**: each check pushes a record and carries on, so one pass reports everything.
- **nlohmann::json inspection** (`is_object()`, `is_array()`, `is_number()`, `is_string()`, `items()`, `get<double>()`): the parser checks a value's JSON type before reading it, so a string where a number belongs becomes an `INVALID_TYPE` diagnostic instead of an exception from `get<double>()`. `items()` walks an object's key/value pairs, which is how unknown keys are found.
- **JSON Pointer paths built as strings** (`"/hard/" + std::to_string(i) + "/op"`): the RFC 6901 format the envelope already uses. A key containing `~` or `/` is escaped as `~0` and `~1` when it appears in an `UNKNOWN_FIELD` path, so a pointer to a weird key is still a valid pointer.
- **`std::isfinite`** on every number read: JSON itself cannot express NaN or infinity, but a number like `1e400` overflows to infinity when read as a double, and it must be rejected rather than compared.
- **Aggregates with default member initializers** (`double weight = 1.0;`): a default `SoftClause` already holds the file format's defaults, so the parser only overwrites fields that are present.
- **`constexpr` constants** (`kConstraintSchemaVersion`, `kDefaultEqTolerance`): one named place for each default, shared by the parser, the tests and the docs.
- **Free functions `toJson(const Metrics&)` and `toJson(const Evaluation&)`**, overloaded by argument type: the JSON shape is defined next to the type, but outside it, so `Metrics` and `Evaluation` stay plain data that does not depend on how it is printed.

### 2.5 Decisions for you
| # | Question | Recommended default | Cheap now, costly later? |
|---|----------|--------------------|--------------------------|
| 1 | Metric order | `std::map`, sorted by name | Medium: golden outputs depend on it |
| 2 | Units | A free-text unit per metric, shown in results, never converted. `"1"` for dimensionless, `"count"` for counts | Medium: every domain writes units |
| 3 | `eq` tolerance | Absolute `tol`, default 1e-9, only allowed on `eq`; boundaries inclusive | **Yes**: constraint files and agent prompts depend on it |
| 4 | Soft score | Sum of `±weight·actual/scale`, **higher is better**, computed even when infeasible | **Yes**: the agent and sweeps rank by it |
| 5 | Constraint `schema_version` | Optional, default 1, other values rejected | **Yes**: it is the file format |
| 6 | `UNKNOWN_METRIC` | The hint gives up to 3 nearest names and the count; `available_metrics` in the evaluation JSON | Cheap |
| 7 | Error model | A shared `Diagnostic` struct; the parser returns all errors; exceptions only for engine bugs | **Yes**: P4's validator and the API reuse it |
| 8 | Metric names | `[a-z0-9_]+(\.[a-z0-9_]+)*`, checked when added; a duplicate throws | Medium: every metric name |
| 9 | JSON field names | `hard`/`soft`, `metric`, `op`, `value`, `tol`, `goal`, `weight`, `scale`; result keys as in 2.1, snake_case | **Yes**: frozen API (P17) |
| 10 | Error codes | `INVALID_TYPE`, `MISSING_FIELD`, `UNKNOWN_FIELD`, `INVALID_VALUE`, `UNSUPPORTED_SCHEMA_VERSION`, `UNKNOWN_METRIC` | **Yes**: the agent keys on codes |

### 2.6 How it will be tested

All in `TEST_SUITE("gate_p3")`. Every expected verdict is computed by hand in the test. There are no floating-point tolerances in these tests except the `eq` tolerance under test itself, because every input is a value that is exact in binary.

**Metrics (P3.1):**
- **Names.** Valid names (`a`, `count.bedroom`, `rooms.living.sun_hours.dec21`, `x_1.y2`) are accepted. Invalid ones (`""`, `.a`, `a.`, `a..b`, `A`, `a b`, `a-b`, `ä`) are rejected by `isValidMetricName` and make `add` throw.
- **Values.** `add` throws for NaN and ±infinity, an empty unit and a duplicate name.
- **Order.** Names added out of order come back sorted from `names()`, from iteration and in `toJson`, and the JSON text is pinned exactly.
- **Lookup.** `find` returns `nullptr` for a missing name and the right value and unit for a present one.

**Constraint parsing (P3.2):**
- **The two Appendix B examples** from `tests/data/constraints/` parse with no errors, giving 3 hard and 2 soft clauses (architecture) and 2 and 1 (airflow), with every field checked.
- **Defaults.** An empty object `{}` is valid: no clauses, version 1. A missing `tol`, `weight` or `scale` takes its default.
- **One test per error code, checking code and exact path:**
  - `INVALID_TYPE` for `[]` as the document, `"hard": {}`, a clause that is a number, and `"value": "12"`;
  - `MISSING_FIELD` for `metric`, `op`, `value` and `goal`;
  - `UNKNOWN_FIELD` at the top level and inside a clause, including a key containing `/` to check the `~1` escape;
  - `INVALID_VALUE` for `op: "lte"`, `goal: "max"`, `metric: ""`, `tol: -1`, `tol` on a `le` clause, `weight: -1`, `scale: 0` and `value: 1e400`;
  - `UNSUPPORTED_SCHEMA_VERSION` for 2.
- **All errors at once.** A file with three different mistakes reports all three, and `constraints` is empty.

**Evaluation (P3.3, P3.4):**
- **Hand-built metrics against hand-built clauses**, with each `passed` and `violation` checked exactly. For example, `total_area = 1250` against `le 1200` fails with violation 50, and `ge 1300` fails with violation 50.
- **Boundaries.** `a == v` passes `le` and `ge`. With `eq`, `tol = 0.5` and `v = 2`, `a = 2.5` and `1.5` pass, while `a = 2.75` fails with violation `0.25`. All of these are exact in binary.
- **The default `tol`.** `2.0 eq 2` passes, and `2.0 + 1e-6 eq 2` fails.
- **Unknown metric.** `actual` is `nullopt`, `passed` is false, `feasible` is false, there is one `UNKNOWN_METRIC` with path `/hard/i/metric`, the hint contains the nearest name (`count.bedrom` suggests `count.bedroom`), and `available_metrics` is present and sorted. It is absent when every metric is known.
- **Soft score.** By hand: maximize `sun 3.0` with weight 2 and scale 1 gives +6, and minimize `cost 12000` with weight 1 and scale 10000 gives −1.2, so the score is 4.8. That is compared with `doctest::Approx(4.8).epsilon(1e-12)`, because 12000/10000 is not exact in binary. A weight of 0 contributes 0.
- **Feasibility.** Feasible only when every hard clause passes and there are no errors. An empty constraint set is feasible with score 0.
- **The Appendix B architecture example**, evaluated against a hand-built metric map that satisfies all but one hard clause, gives the exact expected verdict, violation and score.
- **The JSON shape.** `toJson(evaluation)` for a two-clause case is compared with an expected `nlohmann::json` literal: key names, `null` for an unknown actual, and `tol` only on `eq`.

**Gate:** `gate_p3` passes on Windows locally and on both CI platforms, and `gate_p0` to `gate_p2` still pass.

## 3. Your decisions (filled in after review)
| # | Decision | Notes |
|---|----------|-------|
| 1 | Accepted: `std::map`, sorted by name | 2026-12-05, by you, in chat ("accept all") |
| 2 | Accepted: free-text unit per metric, shown in results, never converted; `"1"` dimensionless, `"count"` for counts | 2026-12-05, by you, in chat ("accept all") |
| 3 | Accepted: absolute `tol`, default 1e-9, only on `eq`; inclusive boundaries | 2026-12-05, by you, in chat ("accept all") |
| 4 | Accepted: sum of `±weight·actual/scale`, higher is better, computed even when infeasible | 2026-12-05, by you, in chat ("accept all") |
| 5 | Accepted: optional, default 1, other values rejected | 2026-12-05, by you, in chat ("accept all") |
| 6 | Accepted: hint with up to 3 nearest names and the count; `available_metrics` in the evaluation JSON | 2026-12-05, by you, in chat ("accept all") |
| 7 | Accepted: shared `Diagnostic`; the parser returns all errors; exceptions only for engine bugs | 2026-12-05, by you, in chat ("accept all") |
| 8 | Accepted: `[a-z0-9_]+(\.[a-z0-9_]+)*`, checked on add; a duplicate throws | 2026-12-05, by you, in chat ("accept all") |
| 9 | Accepted: the field and result key names in 2.1 | 2026-12-05, by you, in chat ("accept all") |
| 10 | Accepted: the six error codes in 2.1 | 2026-12-05, by you, in chat ("accept all") |

## 4. As built (written AFTER the tasks land)
### P3.1 Metrics
- **Deviations from the proposal, and why:**
  - **The keys inside each metric's JSON object are `unit` then `value`.** The 2.1 example wrote `{"value": 2, "unit": "count"}`. nlohmann_json's default object type keeps keys sorted, so `unit` comes first. That is still deterministic, it is what the test pins, and it is now written in `docs/architecture.md`.
  - **`isValidMetricName` is a hand-written character loop, not `std::regex`.** It accepts exactly the grammar in decision 8 and costs nothing per `add`. `std::regex` is slow, and its matching differs subtly between standard libraries.
  - **Values are printed as JSON doubles** (`2.0`, not `2`), because they are stored as `double`. JSON readers treat both the same.
- **Files changed:**
  - New: `src/core/Metrics.h`, `src/core/Metrics.cpp`, `tests/core/test_metrics.cpp`.
  - `CMakeLists.txt`: `Metrics.cpp` added to core, `test_metrics.cpp` added to the tests, and the `gate_p3` ctest with `LABELS gate_p3`.
  - Docs: `docs/architecture.md` (Metrics), `CLAUDE.md`, `docs/PLAN.md` (tracker), this note (Section 3 filled in, status confirmed).
- **Tests run, with real numbers** (`cmake --preset <p>`, `cmake --build --preset <p>`, `ctest --preset <p> --output-on-failure`, then `morphogen_tests --test-suite=gate_p3`):
  - **`windows-msvc-debug`:** build exit 0, no warnings. ctest 5/5 passed (`gate_p0` to `gate_p3`, plus `gate_p1_cli`). gate_p3: `test cases: 4 | 4 passed`, `assertions: 41 | 41 passed`.
  - **`ci-windows`** (`/WX`): 5/5 passed, with 4 cases and 41 assertions.
  - **`windows-msvc-release`:** 5/5 passed, with 4 cases and 41 assertions.
  - **Coverage:**
    - 6 valid and 11 invalid names, including empty, a lone dot, leading, trailing and double dots, capitals, a space, `-`, `/` and a non-ASCII `ä`;
    - `add` rejecting a bad name, NaN, ±infinity and an empty unit, and throwing `std::logic_error` on a duplicate while keeping the first value;
    - `find` returning `nullptr` or the stored value and unit;
    - `names()`, iteration and `toJson` all sorted after out-of-order inserts, with the JSON text pinned exactly, plus `{}` for an empty set.
- **Known limitations:**
  - **Units are not checked against anything.** `"m^2"` and `"m2"` are different strings, so domains must use one spelling. The convention lives in `docs/architecture.md`.
  - **Linux untested** until the next CI push.
- **How to change each decision later:**
  - **A different order:** replace the `std::map` member. `names()`, iteration and `toJson` follow it. The pinned JSON test will flag the change.
  - **Allowing more characters in names:** `isNameChar` in `Metrics.cpp`.

### P3.2 Constraint file
- **Deviations from the proposal, and why:**
  - **`toString(op)` and `toString(goal)` are called `spelling(...)`.** doctest prints a checked value by calling an unqualified `toString(value)`, so argument-dependent lookup found `morphogen::toString(ConstraintOp)`. That returns a `const char*`, not doctest's string type, and every `CHECK(op == ConstraintOp::Le)` failed to compile (`'+': cannot add two pointers`). Any engine function named `toString` that takes an engine type would collide the same way, so the name is avoided on purpose.
  - **The quoting helper is `inQuotes`, not `quoted`.** Called with a `std::string`, the unqualified name `quoted` also found `std::quoted` from `<iomanip>` (pulled in by nlohmann_json), which returns a stream manipulator, not a string. These are two cases of the same lesson: helper names that match standard or library names get pulled into overload resolution by argument-dependent lookup.
  - **The two Appendix B example files landed now**, not in P3.4, because the P3.2 tests in Section 2.6 parse them. A script checked that they are byte-identical to the blocks in `docs/PLAN.md`.
  - **`value: 1e400` cannot be written in a file.** nlohmann_json's parser rejects it with `json::out_of_range` (error 406, number overflow) before `parseConstraints` sees it. A test pins that. The infinity and NaN checks in the parser are still needed, and tested, for documents built in code (the serve API and the agent harness will do that), using `std::numeric_limits<double>::infinity()` and `std::nan("")`.
  - **`schema_version` must be a JSON integer.** `"1"` and `1.5` give `INVALID_TYPE`. `2` and `0` give `UNSUPPORTED_SCHEMA_VERSION`.
  - **Diagnostic order is fixed** (written in `docs/architecture.md`). Keys inside one object are visited in nlohmann's sorted order. A test pins the full list for a file with four mistakes.
  - **The `addError(envelope, Diagnostic)` overload is tested in `gate_p3`**, with a path and with no path.
- **Files changed:**
  - New: `src/core/Diagnostic.h`, `src/core/Constraints.h`, `src/core/Constraints.cpp`, `tests/core/test_constraints.cpp`, `tests/data/constraints/architecture_example.json`, `tests/data/constraints/airflow_example.json`.
  - `src/core/Envelope.h`, `src/core/Envelope.cpp`: the `Diagnostic` overload of `addError`.
  - `CMakeLists.txt`: `Constraints.cpp` added to core, `test_constraints.cpp` added to the tests.
  - Docs: `docs/architecture.md` (Constraint files), `CLAUDE.md`, `docs/PLAN.md` (tracker), this note.
- **Tests run, with real numbers** (`cmake --preset <p>`, `cmake --build --preset <p>`, `ctest --preset <p> --output-on-failure`, then `morphogen_tests --test-suite=gate_p3`):
  - **The first build failed to compile,** with the two name clashes above. That was fixed by renaming, and no test was changed.
  - **`windows-msvc-debug`:** build exit 0, no warnings. ctest 5/5 passed. gate_p3: `test cases: 16 | 16 passed`, `assertions: 329 | 329 passed`.
  - **`ci-windows`** (`/WX`): 5/5 passed, with 16 cases and 329 assertions.
  - **`windows-msvc-release`:** 5/5 passed, with 16 cases and 329 assertions.
  - **Coverage:**
    - both Appendix B files, every field checked;
    - `{}` valid, and the defaults for `tol`, `weight` and `scale`, plus `tol: 0` and `weight: 0` allowed;
    - `INVALID_TYPE` at 10 paths, `MISSING_FIELD` for all 5 required fields, and `UNKNOWN_FIELD` at the top level, in hard and soft clauses, and with the `~1`/`~0` escape;
    - `INVALID_VALUE` for a bad `op` or `goal`, an empty `metric`, a negative `tol`, `tol` on a `le` clause, a negative `weight`, a zero or negative `scale`, an infinite `value` and a NaN `weight`;
    - `UNSUPPORTED_SCHEMA_VERSION` for 2 and 0;
    - four mistakes reported together in a fixed order, with no follow-on `tol` error for an invalid `op`;
    - `spelling` for all values, and the envelope overload.
- **Known limitations:**
  - **Metric names in the file are not checked against the name grammar.** An impossible name is reported as `UNKNOWN_METRIC` at evaluation (P3.3), as decided.
  - **A JSON object with duplicate keys keeps the last value silently.** That is nlohmann_json's parser behaviour, and the duplicate never reaches `parseConstraints`.
  - **Linux CI failed after this task landed** (`-Werror=unused-result`, `test_constraints.cpp:209`). The 1e400 test discarded the result of `json::parse` with `static_cast<void>(...)`. That silences MSVC's C4834, but gcc deliberately ignores a void cast on a `warn_unused_result` function. Fixed on 2026-12-06 by assigning the result (`parsed = json::parse(...)`) and checking `parsed.is_null()` afterwards, which also proves the throw happened before any assignment. On MSVC, all three presets passed 5/5 with 27 cases and 487 assertions. There is no local gcc (WSL is not installed), so the next CI push is the Linux check.
- **How to change each decision later:**
  - **A new field or operator:** add it to the allowed-key list in `parseHard` or `parseSoft` and to the enum, then update `docs/architecture.md`. This is a schema change, so `schema_version` goes up (PLAN Section 0).
  - **Allowing `tol` on `le` and `ge`:** drop the `opKnown && op != Eq` check, and P3.3 must then apply it.

### P3.3 Evaluation
- **Deviations from the proposal, and why:**
  - **`Evaluation` gained `availableMetrics`** (`std::vector<std::string>`), which was not in the 2.1 sketch. `toJson(Evaluation)` must write `available_metrics` (decision 6), and it gets no `Metrics` argument, so the names travel in the result. The field is filled with all names, sorted, when the first `UNKNOWN_METRIC` occurs, and is empty otherwise.
  - **`available_metrics` is written whenever any `UNKNOWN_METRIC` error is present, not whenever the list is non-empty.** An unknown metric against a design with no metrics then still gives `"available_metrics": []`, which tells the reader the list is complete and empty. Its hint is `the design has no metrics`.
  - **`unit` is `null` in the JSON when the metric is unknown.** The 2.1 sketch says the in-memory `unit` is `""`, and it is, but the JSON matches `actual: null` so a reader never sees an empty unit next to a missing value.
  - **An unknown metric on a hard clause gives `passed: false` and `violation: 0`.** There is no actual value to measure a distance from. The `UNKNOWN_METRIC` error, not the violation, carries the failure.
  - **Hint wording.** `did you mean "a.b", "a.c" or "a.d"? 5 metrics are available`, or `"x"? 1 metric is available`. Candidates are ranked by `(edit distance, name)`, so ties are broken alphabetically and the hint is deterministic. Every available name is a candidate; there is no distance cutoff, as decided.
  - **The tests are split from P3.4.** P3.3 has one test per evaluator behaviour: each operator, feasibility, the soft score, unknown metrics in both lists, the hint ranking and the JSON shape. The 2.6 items for inclusive boundaries, the default `tol`, a weight of 0, an empty set and the Appendix B end-to-end verdict are left for P3.4.
- **Files changed:**
  - New: `src/core/Evaluation.h`, `src/core/Evaluation.cpp`, `tests/core/test_evaluation.cpp`.
  - `CMakeLists.txt`: `Evaluation.cpp` added to core, `test_evaluation.cpp` added to the tests.
  - Docs: `docs/architecture.md` (Evaluation), `CLAUDE.md`, `docs/PLAN.md` (tracker), this note.
- **Tests run, with real numbers** (`cmake --preset <p>`, `cmake --build --preset <p>`, `ctest --preset <p> --output-on-failure`, then `morphogen_tests --test-suite=gate_p3`):
  - **`windows-msvc-debug`:** build exit 0, no warnings. ctest 5/5 passed. gate_p3: `test cases: 22 | 22 passed`, `assertions: 414 | 414 passed`.
  - **`ci-windows`** (`/WX`): 5/5 passed, with 22 cases and 414 assertions.
  - **`windows-msvc-release`:** 5/5 passed, with 22 cases and 414 assertions.
  - **Coverage:**
    - `total_area = 1250` against `le 1200` (fails by 50), `le 1300` (passes), `ge 1300` (fails by 50) and `ge 1200` (passes); `count.bedroom = 2` against `eq 2` (passes) and `eq 2.75 tol 0.5` (fails by 0.25); clause, actual and unit copied;
    - feasibility with all hard clauses passing, with one failing, and with only an unknown soft metric;
    - a soft score of 6 − 1.2 = 4.8 on an infeasible design (`Approx`, epsilon 1e-12, because 12000/10000 is not exact in binary; every other comparison is exact);
    - `UNKNOWN_METRIC` in the hard and soft lists, with exact paths, message, a hint that starts with `did you mean "count.bedroom"`, a sorted `availableMetrics`, and `actual` absent;
    - the hint ranking, pinned exactly for 5, 2, 1 and 0 metrics, including a tie broken by name;
    - the exact `toJson` object for a three-clause case, `tol` only on `eq`, `null` for an unknown actual and unit, no `available_metrics` when every metric is known, and `[]` for an empty design.
  - **Mutation checks** (in Release, restored afterwards):
    - computing the `ge` violation as `a - v` failed 2 cases;
    - dropping the minus sign for `minimize` failed 3 cases.
- **Known limitations:**
  - **Inclusive boundaries and the default `tol` are not yet pinned.** Changing `excess <= 0.0` to `< 0.0` would not fail any P3.3 test. P3.4's boundary tests are what lock it.
  - **The edit distance counts bytes.** Metric names are ASCII by the name grammar, so this only matters for a non-ASCII name in a constraint file, which can never match anyway.
  - **Linux untested** until the next CI push.
- **How to change each decision later:**
  - **Exclusive boundaries:** `excess <= 0.0` in `judge`.
  - **A different score:** the `term` lines in `evaluate`.
  - **More or fewer suggestions:** `kMaxSuggestions`.
  - **A distance cutoff for suggestions:** filter `ranked` in `unknownMetricHint`.

### P3.4 Tests
- **Deviations from the proposal, and why:**
  - **No code changed.** P3.4 adds five test cases to `tests/core/test_evaluation.cpp`, covering the 2.6 items that P3.3 left open.
  - **The Appendix B example files were already in place** (they landed in P3.2). `test_evaluation.cpp` has its own small `loadExample` that parses through `parseConstraints`, rather than sharing a test header with `test_constraints.cpp`. It is 10 lines, and a shared test-helper header is not worth adding for one function.
  - **One wrong hand-computed expectation, fixed.** I first expected `3 eq 2` with the default `tol` to have violation `1` (with `Approx`, epsilon 1e-12). The rule is `|a - v| - tol`, so the right value is `1 - 1e-9`, which is a relative difference of 1e-9 and fails that check. The test now compares exactly with `1.0 - kDefaultEqTolerance`, the same single subtraction the code does. That is stricter than before, not looser.
  - **The airflow example was graded too**, not only architecture. Its `scale` of `0.01` and `value` of `0.4` are not exact in binary, so those two results are compared with `Approx` at epsilon 1e-12. Every other comparison is exact.
- **Files changed:** `tests/core/test_evaluation.cpp`, `docs/PLAN.md` (tracker), this note.
- **Tests run, with real numbers** (`cmake --build --preset <p>`, `ctest --preset <p> --output-on-failure`, then `morphogen_tests --test-suite=gate_p3`):
  - **First run:** 5/5 ctest in all three presets except `gate_p3`, which had 1 failed assertion (`test_evaluation.cpp(300)`, `CHECK( 1 == Approx( 1 ) )`). That was the wrong expectation above.
  - **After the fix:**
    - **`windows-msvc-debug`:** build exit 0, no warnings. ctest 5/5 passed. gate_p3: `test cases: 27 | 27 passed`, `assertions: 486 | 486 passed`.
    - **`ci-windows`** (`/WX`): 5/5 passed, with 27 cases and 486 assertions.
    - **`windows-msvc-release`:** 5/5 passed, with 27 cases and 486 assertions.
  - **Coverage added:**
    - **Inclusive boundaries:** `1200 le 1200` and `1200 ge 1200` pass. With `eq 2, tol 0.5`: `2.5` and `1.5` pass, `2.75` and `1.25` fail by `0.25`, and `2.5 eq 2.5, tol 0` passes.
    - **The default `tol`:** `2 eq 2` passes and `2 + 1e-10` passes (rounding absorbed); `2 + 1e-6` fails, and `3` fails by `1 - 1e-9`.
    - **Empty and zero cases:** an empty set is feasible with score 0, with or without metrics; weight 0 contributes 0 for both goals.
    - **Appendix B architecture:** one hard clause over gives infeasible, violation 50 ft2 and score 4.8; an extra metric not named in the file is ignored; after fixing the area to 1200 it is feasible with the same score.
    - **Appendix B airflow:** all met gives feasible with score −50; a heavy fin (`0.5 le 0.4`) gives infeasible with violation 0.1.
  - **Mutation checks** (in Release, then restored):
    - `excess <= 0.0` changed to `< 0.0` (exclusive boundaries) failed 3 cases. This closes the P3.3 known limitation.
    - `kDefaultEqTolerance` set to 0 failed 1 case.
    - The restore used `git checkout -- <file>` on the two tracked source files, which breaks the PLAN working agreement. Both files were otherwise clean, so nothing was lost, and later checks go back to restoring from a backup copy.
- **Known limitations:**
  - **Linux untested** until the next CI push.
  - **gate_p3 is complete for Phase 3,** but nothing calls `evaluate` from the CLI yet (P4.5 onward).
- **How to change each decision later:** as in P3.3. The boundary and default-`tol` tests now pin decision 3, so changing it means changing those expectations on purpose.

## 5. Change log
- 2026-12-05: proposal written (Sections 1 and 2).
- 2026-12-05: decisions 1 to 10 accepted.
- 2026-12-05: P3.1 landed (Metrics, name grammar, sorted JSON, gate_p3 registered).
- 2026-12-05: P3.2 landed (Diagnostic, parseConstraints, Appendix B example files). `toString` renamed to `spelling` because of a clash with doctest.
- 2026-12-05: P3.3 landed (evaluate, toJson(Evaluation), UNKNOWN_METRIC with nearest names). `availableMetrics` added to `Evaluation`.
- 2026-12-06: P3.4 landed (boundary, default-tol, empty-set, weight-0 and Appendix B end-to-end tests). Phase 3 tasks are complete.
- 2026-12-06: P3.2 fix for Linux CI: the `1e400` test assigns the `json::parse` result instead of a `void` cast (gcc `-Werror=unused-result`).
