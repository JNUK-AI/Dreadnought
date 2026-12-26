"""At most one badge-authenticated window manager session attaches at any time."""

from z3 import And, Bool, Implies, Int, Not, Solver, sat, unsat

expected_wm_badge = Int("expected_wm_badge")
caller_badge = Int("caller_badge")
cap_valid = Bool("cap_valid")
prior_active_wm = Int("prior_active_wm")
next_active_wm = Int("next_active_wm")
attach_accepted = Bool("attach_accepted")

domain = And(
    prior_active_wm >= 0,
    prior_active_wm <= 1,
    Implies(
        attach_accepted,
        And(
            expected_wm_badge != 0,
            caller_badge == expected_wm_badge,
            cap_valid,
            prior_active_wm == 0,
            next_active_wm == 1,
        ),
    ),
    Implies(Not(attach_accepted), next_active_wm == prior_active_wm),
)

claim = Implies(
    attach_accepted,
    And(
        expected_wm_badge != 0,
        caller_badge == expected_wm_badge,
        cap_valid,
        prior_active_wm == 0,
        next_active_wm == 1,
    ),
)

witness = And(
    expected_wm_badge == 7,
    caller_badge == 7,
    cap_valid,
    prior_active_wm == 0,
    next_active_wm == 1,
    attach_accepted,
)

# Faulty rule: admit a second rival window manager session while one runs.
mutant = And(attach_accepted, prior_active_wm == 1)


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
