# Validation log

A running record of measured errors and convergence studies, newest last. Each entry states what was measured, how, the numbers that came out, and the bound the test enforces. Bounds are never widened to make a test pass. If a measurement breaks one, it is recorded here and discussed first.

## 2026-12-05: voxelized sphere and cylinder volume (P2.5)

**What.** The volume of a voxelized shape (the number of cells whose center is inside, times dx³) compared with the exact volume. The test is `gate_p2`, "sphere and cylinder volumes stay within the shell bound and converge" in `tests/core/test_voxel_volume.cpp`.

**Setup.**
- **Domain:** the unit cube with n cells per side (dx = 1/n), n = 16, 32, 64 and 128.
- **Sphere:** r = 0.3.
- **Cylinder:** a z-cylinder with r = 0.3 and caps at z = 0.25 and 0.75 (on cell faces for every n, so only the round side contributes error).
- **Centers:** eight fixed centers near (0.5, 0.5, 0.5), within ±0.03, so no result hinges on one lucky alignment with the lattice.
- **Precision:** float geometry, with volumes summed in double.

**Results** (relative error |V_voxel − V_exact| / V_exact, over the eight centers):

| n | sphere mean | sphere max | cylinder mean | cylinder max |
|---|---|---|---|---|
| 16 | 4.18e-3 | 1.03e-2 | 2.16e-2 | 4.67e-2 |
| 32 | 1.48e-3 | 3.77e-3 | 4.32e-3 | 1.20e-2 |
| 64 | 3.26e-4 | 7.83e-4 | 1.59e-3 | 3.35e-3 |
| 128 | 9.49e-5 | 2.47e-4 | 8.89e-4 | 1.40e-3 |

The results are identical in Debug, `ci-windows` and Release (MSVC 19.44). They agree to 2–3 significant figures with the double-precision Python prototype that the tolerances were set from (design note P2, Section 2.6).

**Convergence.** From n = 16 to n = 128 (three doublings), the mean error fell **44×** for the sphere and **24×** for the cylinder. That is better than first order (8×), and is the usual behaviour of counting lattice points inside a curved body. The error is not monotone at a single center: some centers get worse from one n to the next. That is why the test averages over centers.

**Bounds enforced by the test:**
1. **The shell bound at every n and every center:** |V_voxel − V_exact| ≤ the volume within h = (√3/2)·dx of the surface. Only cells that straddle the surface can be miscounted, and the part of each such cell on the wrong side lies within h of the surface. This is a proven bound, not a tuned one.
2. **Mean error at n = 128 ≤ mean error at n = 16 / 8.** Measured ratios are 1/44 and 1/24.
3. **Worst error at n = 128 ≤ 1e-3 (sphere) and ≤ 5e-3 (cylinder).** Measured: 2.47e-4 and 1.40e-3.

**What these tests do not catch.** Sampling at cell corners instead of centers barely changes the volume of a round shape, because shifting the lattice only reshuffles the boundary noise. The exact aligned-box test in the same file catches that instead. With corner sampling, it fails at every n.

## 2026-12-06: random slicing trees tile the footprint (P4.6)

**What.** Whether `realize` turns any slicing tree into rooms that tile the footprint exactly, with walls that add up. The test is `gate_p4`, "property: 1000 random trees tile the footprint, and their walls add up" in `tests/domains/architecture/test_layout_property.cpp`.

**Setup.**
- **Trees:** 1 000 random trees from `std::mt19937` with seed 4, built as design JSON and parsed with `parseDesign`.
- **Size:** 1 to 20 rooms each, with a random split point in the room count and a random axis.
- **Ratios:** k/1000 for k from 50 to 950, so the range is [0.05, 0.95].
- **Footprints:** 5.00 to 30.00 m per side, in whole centimetres.
- **Portability.** Only raw `mt19937` output is used, reduced with `%`. The standard distributions are implementation-defined, so with them gcc and MSVC would test different trees.
- **In total:** 10 683 rooms and 33 048 wall segments.

**Results** (worst over all trees; the numbers are identical in Debug, `ci-windows` and Release, MSVC 19.44):

| Quantity | Worst relative error | Bound |
|---|---|---|
| Sum of room areas vs footprint area | 5.63e-16 | 1e-12 |
| Largest pairwise room overlap / footprint area | 0 (exactly) | 1e-12 |
| Exterior wall length vs footprint perimeter | 4.56e-16 | 1e-12 |
| A room's bordering wall length vs its perimeter | 6.50e-16 | 1e-12 |

**Exact checks:**
- **Containment:** every room lies inside the footprint, and has positive width and depth.
- **Walls:**
  - every wall has `from < to` and at least one room;
  - each room on a wall has its edge on the wall's line (within `kGeometryTolerance`) and covers the wall's span.
- **Round trip:** writing each design with `toJson`, parsing it again and realizing it gives bit-identical room rectangles and identical JSON.

**Why the overlap is exactly 0.** A split computes its cut once and gives the same double to both children. So neighbouring rooms share their edge bit for bit, and no pair overlaps by even one ulp. The area and perimeter errors are only summation rounding, a few ulps.

**Bounds enforced by the test:** the four 1e-12 bounds in the table, about 1 000× above the measured worst case, plus the exact checks above. The bounds come from the design note (P4 Section 2.6), not from these measurements.

## 2026-12-08: hand-computed circulation distances (P5.2)

Checked by `test_circulation.cpp` (`gate_p5`). Distances follow the rule in `docs/architecture.md`: from the entry door's midpoint (or a room center) through door midpoints to a room center, straight lines inside each room.

**`four_rooms_m.json`.** Centers: entry (4, 4.5), living (4, 9.5), kitchen (8, 4.5), bed1 (8, 9.5). Doors: d0 (4, 3), d1 (4, 6), d2 (6, 4.5), d3 (6, 9.5).

| Metric | Path | Value (m) |
|---|---|---|
| `entry_to.entry` | d0 → center | 1.5 |
| `entry_to.living` | d0 → d1 (3) → center (3.5) | 6.5 |
| `entry_to.kitchen` | d0 → d2 (2.5) → center (2) | 4.5 |
| `entry_to.bed1` | d0 → d1 (3) → d3 (√16.25) → center (2) | 9.031129 |

The straight line from d0 to bed1's center is √58.25 ≈ 7.63 m, and kitchen touches bed1 with no door, so a path that cut through a wall would come out shorter. The test also asserts the result is longer than that straight line.

**`circulation_m.json`** (new in P5.2; footprint x 2–18, y 2–10, split into a front row and a rear row at y = 6). Centers: entry (4, 4), kitchen (9, 4), dining (15, 4), bath1 (4, 8), bed1 (9, 8), bath2 (13.5, 8), bed2 (16.5, 8). Doors: d0 (4, 2), d1 (6, 4), d2 (12, 4), d3 (4, 6), d4 (9, 6), d5 (12, 8), d6 (16.5, 6).

| Metric | Path | Value (m) |
|---|---|---|
| `entry_to.entry` | d0 → center | 2 |
| `entry_to.kitchen` | d0 → d1 (2√2) → center (3) | 5.828427 |
| `entry_to.dining` | d0 → d1 → d2 (6) → center (3) | 2√2 + 9 = 11.828427 |
| `entry_to.bath1` | d0 → d3 (4) → center (2) | 6 |
| `entry_to.bed1` | d0 → d1 → d4 (√13) → center (2) | 2√2 + √13 + 2 = 8.433978 |
| `entry_to.bath2` | … d4 → d5 (√13) → center (1.5) | 2√2 + 2√13 + 1.5 = 11.539529 |
| `entry_to.bed2` | … d2 → d6 (√24.25) → center (2) | 2√2 + 8 + √24.25 = 15.752856 |
| `kitchen_to_dining` | center → d2 (3) → center (3) | 6 |
| `bed_to_bath.bed1` | center → d5 (3) → bath2 center (1.5) | 4.5 |
| `bed_to_bath.bed2` | center → d6 (2) → d2 (√24.25) → d4 (√13) → d5 (√13) → bath2 center (1.5) | 3.5 + √24.25 + 2√13 = 15.635550 |

For bed2 the other bathroom is farther: via d2 → d1 (6) → d3 (√8) → bath1 center (2), 17.752856 m. So the nearest-bathroom choice is tested, not only a single path.

**Tolerance:** values that are exact in binary are checked to 1e-12 relative. Values with square roots are checked to 5e-7 m, half a step of the 6-decimal output rounding.

## 2026-12-12: full metric sets of the golden designs, and scene vs box list (P5.7)

### Full metric sets

Checked by `test_golden_metrics.cpp` (`gate_p5`). For every golden design, `computeMetrics` with the placeholder cost model must give **exactly** the names below (none missing, none extra) plus all 10 `count.<type>`, with the right unit and value.

**Tolerances** (from the design note, Section 2.6):
- **Exact** for meter lengths and areas whose value has at most 6 decimals (the output rounding then gives the nearest double), for counts and 0/1 values, and for ratios of binary-exact sides.
- **1e-12 relative** for ratios with an inexact factor (window height 2.1 − 0.9, feet) and for `cost.estimate`.
- **5e-7 in the input unit** (half a rounding step) for anything in feet and for any length with a square root.

**Rules used below.**
- Rooms are the realized rectangles (P4 golden tests).
- Aspect is long side / short side. Glazing is the room's window area (width × (head − sill)) over its area.
- Distances use the circulation rule (entry door midpoint, door midpoints, room center).
- Wet wall is every wall segment touching a kitchen, bathroom or laundry, counted once.
- The cost is computed in SI: area m² × 2000 + wet wall m × 1500 + window m² × 900, with 1 ft = 0.3048 m.

**`single_room.json`** (m; lot 10 × 14 = 140; studio x 2–8, y 3–11, a living room). 21 metrics.
- total 48, coverage 48/140, min side 6, window 2 × 1.2 = 2.4, studio aspect 8/6, glazing 2.4/48 = 0.05.
- d0 at (5, 3), center (5, 7): `entry_to.studio` 4. No kitchen, no bedroom.
- Wet wall 0. Cost 96 000 + 2 160 = **98 160**.

**`two_rooms.json`** (m; lot 100; hall x 1–3, living x 3–9, both y 2–7). 25 metrics.
- total 40, coverage 0.4, min side 2. Hall 10 (aspect 2.5) and living 30 (aspect 1.2).
- Window 1.5 × 1.2 = 1.8, living glazing 1.8/30.
- d0 (2, 2), d1 (3, 4.5); centers hall (2, 4.5) and living (6, 4.5).
  - `entry_to.hall` 2.5.
  - `entry_to.living` √7.25 + 3 = 5.692582.
- Wet wall 0. Cost 80 000 + 1 620 = **81 620**.

**`four_rooms_m.json`**. 33 metrics.
- Geometry as in the P5.1 test: total 80, coverage 80/192, min side 3, window 3.96, glazing 2.16/28 and 1.8/28.
- Distances as in the P5.2 entry above. No dining room and no bathroom, so no `kitchen_to_dining` and no `bed_to_bath`.
- Wet wall 14 (the kitchen's four sides). Cost 160 000 + 21 000 + 3 564 = **184 564**.

**`six_rooms_ft.json`** (ft; lot 50 × 70 = 3 500; cut y = 32). Front row: entry x 5–15, living 15–33, kitchen 33–45. Rear row: bed1 5–25, bath 25–33, bed2 33–45. 43 metrics.
- **Geometry:**
  - total 1 200, coverage 1200/3500, min side 8 (bath).
  - Areas: entry 120, living 216, kitchen 144, bed1 360, bath 144, bed2 216.
  - Aspects: 1.2, 1.5, 1, 20/18, 2.25, 1.5.
  - Windows 24 + 20 + 20 = 64. Glazing: living 24/216, bed1 20/360, bed2 20/216.
- **Doors:** d0 (10, 20), d1 (15, 26), d2 (33, 26), d3 (10, 32), d4 (29, 32), d5 (39, 32).
- **Centers:** entry (10, 26), living (24, 26), kitchen (39, 26), bed1 (15, 41), bath (29, 41), bed2 (39, 41).

| Metric | Path | Value (ft) |
|---|---|---|
| `entry_to.entry` | d0 → center | 6 |
| `entry_to.living` | d0 → d1 (√61) → center (9) | 16.810250 |
| `entry_to.kitchen` | d0 → d1 → d2 (18) → center (6) | 31.810250 |
| `entry_to.bed1` | d0 → d3 (12) → center (√106) | 22.295630 |
| `entry_to.bath` | d0 → d1 → d4 (√232) → center (9) | 32.041796 |
| `entry_to.bed2` | d0 → d1 → d2 (18) → d5 (√72) → center (9) | 43.295531 |
| `bed_to_bath.bed1` | center → d3 (√106) → d1 (√61) → d4 (√232) → bath center (9) | 42.337426 |
| `bed_to_bath.bed2` | center → d5 (9) → d2 (√72) → d4 (√52) → bath center (9) | 33.696384 |

- **Wet wall:** 100 ft (kitchen 48 + bath 52; they share no wall).
- **Cost:** 222 967.296 + 45 720 + 5 351.215104 = **274 038.511104**.

**`circulation_m.json`** (m; lot 20 × 16 = 320). 48 metrics.
- **Geometry:**
  - total 128, coverage 0.4, min side 3 (bath2 and bed2), no windows (window area 0, every glazing ratio 0).
  - Areas: entry 16, kitchen 24, dining 24, bath1 16, bed1 24, bath2 12, bed2 12.
  - Aspects: 1, 1.5, 1.5, 1, 1.5, 4/3, 4/3.
- **Distances:** as in the P5.2 entry above.
- **Wet wall:** kitchen 6 + 4 + 4 + 6 = 20, bath1 4 × 4 = 16, bath2 3 + 4 + 4 + 3 = 14, giving 50 m (no wall is shared by two wet rooms).
- **Cost:** 256 000 + 75 000 = **331 000**.

**`appendix_a.json` and `appendix_a_connected.json`** (ft; lot 30 × 60 = 1 800). Rooms: living x 3–13.8, y 15–47; entry x 13.8–27, y 15–27.8; bed1 x 13.8–27, y 27.8–47.
- **Geometry:**
  - total 768, coverage 768/1800, min side 10.8.
  - Areas: living 345.6, entry 168.96, bed1 253.44.
  - Aspects: 32/10.8, 13.2/12.8, 19.2/13.2.
  - Window 6 × 4.5 = 27, living glazing 27/345.6.
- **Doors and centers:** d0 (20.4, 15), d1 (13.8, 21.4); centers living (8.4, 31), entry (20.4, 21.4), bed1 (20.4, 37.4).
- **Distances:**
  - `entry_to.entry` 6.4.
  - `entry_to.living` √84.52 + √121.32 = 20.208012.
- **Verbatim** (28 metrics): `reachable_from_entry` 0, and no `entry_to.bed1`.
- **Connected** (29 metrics): d2 at (20.4, 27.8), so `entry_to.bed1` = 12.8 + 9.6 = 22.4, and `reachable_from_entry` 1.
- **Neither:** there is no bathroom, so no `bed_to_bath.bed1`.
- **Wet wall:** 0.
- **Cost:** 142 699.06944 + 2 257.543872 = **144 956.613312**.

**Result:** every value matched on the first run, in `windows-msvc-debug` and `ci-windows`.

### SDF scene vs box list

**What.** Whether `buildScene` (an SDF scene, read with `Scene::material`) and `buildBoxes` (plain boxes, read with `boxMaterialAt`) describe the same house. Checked by "P5.7 the SDF scene and the box list agree …" in `test_golden_metrics.cpp`. They run as their own ctest entry, `gate_p5_scene_agreement`, with labels `gate_p5` and `slow`.

**Setup.**
- **Grid:** cell centers of a 0.05 m 3D grid over the bounding box of every non-neighbor box, grown by 0.1 m, so the air around the house is sampled too.
- **Random points:** 100 000 per design, in the bounding box of all boxes (neighbors included), grown the same way. They come from `std::mt19937`, seed 5, using raw output only (as in P4.6), so gcc and MSVC test the same points.
- **Designs:** default `SceneOptions` for all seven golden designs, plus `four_rooms_m.json` with a neighbor on each side (left 6 m tall and 3 m deep, right 2 × 1.5, front 4 × 2, rear 9 × 4).
- **Skipped points:** a point is skipped if it lies within 1e-4 m of a face of any box in the box list. Everywhere else the two materials must be equal, with no tolerance.
- **Coverage checks:** the skipped points must be under 1 % of the compared ones. Each design must show air, wall, floor and roof, and neighbor material exactly when neighbors are given.

**Results** (identical in Debug and `ci-windows`):

| Design | Compared | Skipped near a face | Disagreed |
|---|---|---|---|
| single_room | 1 520 306 | 697 | 0 |
| two_rooms | 1 296 197 | 1 026 | 0 |
| four_rooms_m | 2 414 131 | 1 992 | 0 |
| six_rooms_ft | 3 295 190 | 40 | 0 |
| circulation_m | 3 767 670 | 2 322 | 0 |
| appendix_a | 2 194 505 | 49 | 0 |
| appendix_a_connected | 2 194 505 | 49 | 0 |
| four_rooms_m with neighbors | 2 414 173 | 1 950 | 0 |

**Why some designs skip more.** The meter designs skip more points because their opening cut-out faces (door center ± 0.45 m, ± 1 cm) land exactly on grid cell centers. In the mutation run below, with the openings removed, every design skipped only 41 to 55 points.

**Mutation check** (run once by hand, not committed). I built the box list from a copy of each design with its openings removed, while the SDF scene kept them. Every design then failed, with 5 689 to 21 316 disagreeing points. The first one reported was air in the scene and wall in the boxes, in a door gap at z = 0.025 m. So the comparison does catch a missing cut-out.

**What this does not catch.** Wall placement itself, because both representations take it from the same layout step (P5.4 design note). The hand-checked points in `test_build_scene.cpp` cover that.

**Run time.** 48 s in Debug and 3.2 s in `ci-windows` (Release) for 17 M points. Most of it is the point-in-box loops of the face test and `boxMaterialAt`.

## 2026-12-12: glazing minimums on the golden designs (P5.8)

Checked by `test_plan_metrics.cpp` and the P5.7 full-set tables (`gate_p5`).

**The rule.** The habitable rooms (living, kitchen, dining, bedroom, office) need a glazing ratio of 0.08 (placeholder), less a tolerance of 1e-9. The other room types need nothing. Glazing ratios are as in the P5.7 entry above.

| Design | Habitable rooms (glazing ratio) | `rooms_below_min` | `min_habitable_ratio` |
|---|---|---|---|
| single_room | studio 2.4/48 = 0.05 | 1 | 0.05 |
| two_rooms | living 1.8/30 = 0.06 (the hall is not habitable) | 1 | 0.06 |
| four_rooms_m | living 2.16/28 = 0.0771, kitchen 0, bed1 1.8/28 = 0.0643 | 3 | 0 |
| six_rooms_ft | living 24/216 = 0.111, kitchen 0, bed1 20/360 = 0.0556, bed2 20/216 = 0.0926 | 2 (kitchen, bed1) | 0 |
| circulation_m | kitchen, dining, bed1 and bed2, all 0 | 4 | 0 |
| appendix_a and appendix_a_connected | living 27/345.6 = 0.078125, bed1 0 | 2 | 0 |

**Boundary.**
- **A window of 1.6 × (2.3 − 0.9) m in four_rooms_m's living room (28 m²)** gives 0.07999999999999999 in double, one ulp under 0.08. The room passes, so the count is 2.
  - With the tolerance set to 0 (a mutation run by hand, not committed), the test fails with a count of 3. So the tolerance is what lets a room glazed at exactly the minimum pass.
- **A 1.55 m window** gives 0.0775 and fails (count 3).

**Tolerances:** counts are exact; nonzero ratios are checked to 1e-12 relative.
