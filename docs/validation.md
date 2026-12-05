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
