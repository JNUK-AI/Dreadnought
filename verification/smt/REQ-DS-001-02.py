"""Dirty tile calibration executes strictly after compositing and before scanout."""

from z3 import And, Bool, Implies, Int, Not, Solver, sat, unsat

tile_scanned = Bool("tile_scanned")
table_ready = Bool("table_ready")
composite_step = Int("composite_step")
calibrate_step = Int("calibrate_step")
scanout_step = Int("scanout_step")

stage_order = And(
    composite_step == 1,
    calibrate_step == 2,
    scanout_step == 3,
    table_ready,
)

domain = Implies(tile_scanned, stage_order)

claim = Implies(
    tile_scanned,
    And(table_ready, composite_step < scanout_step, composite_step < calibrate_step, calibrate_step < scanout_step),
)

witness = And(tile_scanned, table_ready, composite_step == 1, calibrate_step == 2, scanout_step == 3)

# Faulty rule: scanout executes before calibration completes.
mutant_domain = Implies(
    tile_scanned,
    And(composite_step == 1, scanout_step == 2, calibrate_step == 3, table_ready),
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
