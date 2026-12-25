"""Dirty tile calibration executes strictly after compositing and before scanout."""

from z3 import And, Bool, Implies, Int, Not, Solver, sat, unsat

tile_scanned = Bool("tile_scanned")
table_ready = Bool("table_ready")
composite_step = Int("composite_step")
calibrate_step = Int("calibrate_step")
scanout_step = Int("scanout_step")

domain = And(
    composite_step >= 0,
    calibrate_step >= 0,
    scanout_step >= 0,
    Implies(
        tile_scanned,
        And(table_ready, composite_step < calibrate_step, calibrate_step < scanout_step),
    ),
)

claim = Implies(
    tile_scanned,
    And(table_ready, composite_step < calibrate_step, calibrate_step < scanout_step),
)

witness = And(
    tile_scanned,
    table_ready,
    composite_step == 1,
    calibrate_step == 2,
    scanout_step == 3,
)

# Faulty rule: scanout executes before calibration completes.
mutant = And(tile_scanned, scanout_step <= calibrate_step)


def main() -> None:
    """Execute soundness, witness, and mutant checks under Z3."""
    for name, expr, expected in (
        ("counterexample", Not(claim), unsat),
        ("witness", And(claim, witness), sat),
        ("mutant", And(claim, Not(mutant)), sat),
    ):
        solver = Solver()
        solver.add(domain, expr)
        actual = solver.check()
        if actual != expected:
            raise RuntimeError(f"{name}: expected {expected}, got {actual}")


if __name__ == "__main__":
    main()
