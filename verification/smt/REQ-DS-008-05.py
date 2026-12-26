"""Committed per-output calibration tables persist across calibrator restarts."""

from z3 import And, Bool, Implies, Int, Not, Or, Solver, sat, unsat

calibrator_disconnected = Bool("calibrator_disconnected")
calibrator_restarted = Bool("calibrator_restarted")
new_authenticated_load = Bool("new_authenticated_load")
pre_table_gen = Int("pre_table_gen")
post_table_gen = Int("post_table_gen")

domain = And(
    pre_table_gen >= 1,
    Implies(
        And(Or(calibrator_disconnected, calibrator_restarted), Not(new_authenticated_load)),
        And(post_table_gen == pre_table_gen, post_table_gen >= 1),
    ),
)

claim = Implies(
    And(Or(calibrator_disconnected, calibrator_restarted), Not(new_authenticated_load)),
    And(post_table_gen == pre_table_gen, post_table_gen >= 1),
)

witness = And(
    calibrator_disconnected,
    Not(calibrator_restarted),
    Not(new_authenticated_load),
    pre_table_gen == 3,
    post_table_gen == 3,
)

# Faulty rule: reset committed calibration generation on calibrator disconnect.
mutant = And(calibrator_disconnected, Not(new_authenticated_load), post_table_gen == 0)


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
