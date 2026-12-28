# Oracle validation

Cyberfluids uses **Palabos** as a numerical oracle: for a benchmark, identical physical
setups run in both codes and their macroscopic fields are compared within a documented
tolerance. Authoritative requirements are in the
[oracle-validation spec](../openspec/specs/oracle-validation/spec.md).

## Why an oracle

Palabos's collision models, equilibria, and boundary schemes are validated by the worldwide
LBM community. Rather than re-derive correctness, Cyberfluids proves it **matches** Palabos
on the same inputs.

## How it works

```mermaid
flowchart LR
    SETUP["Benchmark setup<br/>geometry · Re · omega · steps"] --> PAL["Palabos run<br/>(reference, recorded revision)"]
    SETUP --> CF["Cyberfluids run"]
    PAL --> REF["Reference fields<br/>(stored)"]
    CF --> CMP["Compare<br/>L2 · L∞"]
    REF --> CMP
    CMP --> VERDICT{"within tolerance?"}
    VERDICT -->|yes| PASS["pass"]
    VERDICT -->|no| FAIL["fail + report max deviation"]
```

- **Offline comparison.** Palabos produces reference fields once; Cyberfluids compares
  in-process. This keeps the Cyberfluids test build free of Palabos and MPI.
- **Documented tolerance.** Comparison uses explicit absolute/relative tolerances on velocity
  along the cavity centerlines, as fractions of the lid speed (values below).
- **Reproducibility.** Parameters, tolerances, and the Palabos revision are recorded so a
  failure is attributable to a specific change.

## First benchmark (implemented)

The [`bootstrap-cyberfluids-core`](../openspec/changes/archive/2026-07-04-bootstrap-cyberfluids-core) change
validates a **2D lid-driven cavity** (D2Q9, BGK, 64×64, `omega=1/0.6`, `U=0.05`, Re≈96,
40 000 steps) against Palabos `4127697`.

- **Result:** interior centerline agreement of **L∞ ≈ 0.050** and **L2 ≈ 0.008** (fractions
  of the lid speed). The L∞ peak is the interior node directly below the lid, where
  Cyberfluids' moving-wall bounce-back and Palabos' interpolation BC differ most.
- **Tolerances enforced:** L∞ ≤ 0.07, L2 ≤ 0.015.
- The regression test (`tests/test_oracle_cavity.cpp`) reads the stored reference
  (`tests/oracle/cavity2d_palabos.csv`) and compares in-process — no Palabos/MPI in the
  test build. See [`tests/oracle/README.md`](../tests/oracle/README.md) for parameters and
  how to regenerate the reference.

## 3D cavity (implemented)

`tests/test_oracle_cavity3d.cpp` repeats the comparison for the 3D cavity (D3Q19, BGK, 20³,
`omega=1/0.6`, `U=0.05`, 8 000 steps). The grid is coarser, so the difference between the two lid
treatments weighs more: **L∞ ≈ 0.13** and **L2 ≈ 0.018** of the lid speed, against tolerances of
0.16 and 0.03.

## Dam break (implemented)

`tests/test_oracle_dam_break.cpp` compares the [free surface](models/free-surface.md) with Palabos'
own free-surface model, for a column of 80 × 80 cells collapsing in a no-slip channel. Over 5,600
steps the front stays within **2.6%** and the height of the column within **0.5%**. The tolerance is
5%. On coarser grids the two codes differ more, by 6% at 40 cells and 10% at 20, because the front
sticks to a no-slip floor in a way that depends on the grid.

The two cavity comparisons also run in the [studio](studio.md#validate).
