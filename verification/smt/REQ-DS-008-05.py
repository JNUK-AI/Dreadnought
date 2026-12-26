"""Committed per-output calibration tables persist across calibrator restarts."""

from z3 import And, Bool, If, Implies, Int, Not, Or, Solver, sat, unsat

calibrator_disconnected = Bool("calibrator_disconnected")
calibrator_restarted = Bool("calibrator_restarted")
new_authenticated_load = Bool("new_authenticated_load")
pre_table_gen = Int("pre_table_gen")
post_table_gen = Int("post_table_gen")

domain = And(
    pre_table_gen >= 1,
    post_table_gen == If(new_authenticated_load, pre_table_gen + 1, pre_table_gen),
)

claim = Implies(
    And(Or(calibrator_disconnected, calibrator_restarted), Not(new_authenticated_load)),
    And(post_table_gen == pre_table_gen, post_table_gen >= 1),
)

witness = And(
    calibrator_disconnected, Not(calibrator_restarted), Not(new_authenticated_load),
    pre_table_gen == 3, post_table_gen == 3,
)

# Faulty rule: reset committed calibration tables back to zero on calibrator exit.
mutant_domain = And(
    pre_table_gen >= 1,
    post_table_gen == If(calibrator_disconnected, 0, pre_table_gen),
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
