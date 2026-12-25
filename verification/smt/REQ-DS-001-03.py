"""Calibration table loading restricts updates to one badge-authenticated service."""

from z3 import And, Bool, Implies, Int, Not, Solver, sat, unsat

calibrator_badge = Int("calibrator_badge")
caller_badge = Int("caller_badge")
cap_kind_calibrator = Bool("cap_kind_calibrator")
cap_rights_valid = Bool("cap_rights_valid")
load_accepted = Bool("load_accepted")

domain = And(
    Implies(
        load_accepted,
        And(
            calibrator_badge != 0,
            caller_badge == calibrator_badge,
            cap_kind_calibrator,
            cap_rights_valid,
        ),
    ),
)

claim = Implies(
    load_accepted,
    And(
        calibrator_badge != 0,
        caller_badge == calibrator_badge,
        cap_kind_calibrator,
        cap_rights_valid,
    ),
)

witness = And(
    load_accepted,
    calibrator_badge == 42,
    caller_badge == 42,
    cap_kind_calibrator,
    cap_rights_valid,
)

# Faulty rule: an unauthenticated caller loads a calibration table.
mutant = And(load_accepted, caller_badge != calibrator_badge)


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
