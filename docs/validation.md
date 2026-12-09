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
