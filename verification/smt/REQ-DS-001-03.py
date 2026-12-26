"""Calibration table loading restricts updates to one badge-authenticated service."""

from z3 import And, Bool, Implies, Int, Not, Solver, sat, unsat

calibrator_badge = Int("calibrator_badge")
caller_badge = Int("caller_badge")
cap_kind_calibrator = Bool("cap_kind_calibrator")
cap_rights_valid = Bool("cap_rights_valid")
load_accepted = Bool("load_accepted")

auth_pass = And(
    calibrator_badge > 0,
    caller_badge == calibrator_badge,
    cap_kind_calibrator,
    cap_rights_valid,
)

domain = load_accepted == auth_pass

claim = Implies(
    load_accepted,
    And(caller_badge > 0, caller_badge == calibrator_badge, cap_kind_calibrator, cap_rights_valid),
)

witness = And(load_accepted, calibrator_badge == 42, caller_badge == 42, cap_kind_calibrator, cap_rights_valid)

# Faulty rule: accept table updates without comparing the caller badge.
mutant_domain = load_accepted == And(calibrator_badge > 0, cap_kind_calibrator, cap_rights_valid)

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
