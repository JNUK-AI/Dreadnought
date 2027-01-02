"""Dirty tile calibration executes strictly after compositing and before scanout."""

from z3 import And, Bool, Implies, Int, Not, Or, Solver, sat, unsat

tile_scanned = Bool("tile_scanned")
table_ready = Bool("table_ready")
composite_step = Int("composite_step")
calibrate_step = Int("calibrate_step")
scanout_step = Int("scanout_step")
tx_a = Int("tx_a")
ty_a = Int("ty_a")
tx_b = Int("tx_b")
ty_b = Int("ty_b")

stage_order = And(
    composite_step == 1,
    calibrate_step == 2,
    scanout_step == 3,
    table_ready,
)

tile_coords_valid = And(
    tx_a >= 0,
    tx_a < 256,
    ty_a >= 0,
    ty_a < 256,
    tx_b >= 0,
    tx_b < 256,
    ty_b >= 0,
    ty_b < 256,
)

tile_injective = Implies(
    And(tile_coords_valid, (ty_a * 256 + tx_a) == (ty_b * 256 + tx_b)),
    And(tx_a == tx_b, ty_a == ty_b),
)

domain = And(Implies(tile_scanned, stage_order), tile_injective)

claim = And(
    Implies(
        tile_scanned,
        And(table_ready, composite_step < scanout_step, composite_step < calibrate_step, calibrate_step < scanout_step),
    ),
    Implies(
        And(tile_coords_valid, Or(tx_a != tx_b, ty_a != ty_b)),
        (ty_a * 256 + tx_a) != (ty_b * 256 + tx_b),
    ),
)

witness = And(
    tile_scanned,
    table_ready,
    composite_step == 1,
    calibrate_step == 2,
    scanout_step == 3,
    tx_a == 60,
    ty_a == 0,
    tx_b == 0,
    ty_b == 1,
)

# Faulty rule: scanout precedes calibration and stride-60 indexing aliases column 60 onto row 1.
mutant_domain = And(
    Implies(tile_scanned, And(composite_step == 1, scanout_step == 2, calibrate_step == 3, table_ready)),
    (ty_a * 60 + tx_a) == (ty_b * 60 + tx_b),
)


def main() -> None:
    """Execute soundness, witness, and relaxed mutant checks under Z3."""
    for name, expr_list, expected in (
        ("counterexample", [domain, Not(claim)], unsat),
        ("witness", [domain, claim, witness], sat),
        ("mutant", [mutant_domain, Not(claim)], sat),
    ):
        solver = Solver()
        for expr in expr_list:
            solver.add(expr)
        actual = solver.check()
        if actual != expected:
            raise RuntimeError(f"{name}: expected {expected}, got {actual}")


if __name__ == "__main__":
    main()
