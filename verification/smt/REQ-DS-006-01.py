"""At most one badge-authenticated window manager session attaches at any time."""

from z3 import And, Bool, If, Implies, Int, Not, Solver, sat, unsat

expected_wm_badge = Int("expected_wm_badge")
caller_badge = Int("caller_badge")
cap_valid = Bool("cap_valid")
cap_kind_wm = Bool("cap_kind_wm")
prior_active_wm = Int("prior_active_wm")
next_active_wm = Int("next_active_wm")
attach_accepted = Bool("attach_accepted")

domain = And(
    prior_active_wm >= 0,
    prior_active_wm <= 1,
    attach_accepted == And(
        expected_wm_badge > 0,
        caller_badge == expected_wm_badge,
        cap_valid,
        cap_kind_wm,
        prior_active_wm == 0,
    ),
    next_active_wm == If(attach_accepted, prior_active_wm + 1, prior_active_wm),
)

claim = And(next_active_wm <= 1, Implies(attach_accepted, And(caller_badge == expected_wm_badge, cap_kind_wm)))

witness = And(
    expected_wm_badge == 7, caller_badge == 7, cap_valid, cap_kind_wm,
    prior_active_wm == 0, next_active_wm == 1, attach_accepted,
)

# Faulty rule: admit a second window manager session while one is already attached.
mutant_domain = And(
    prior_active_wm >= 0, prior_active_wm <= 1,
    attach_accepted == And(expected_wm_badge > 0, caller_badge == expected_wm_badge, cap_valid, cap_kind_wm),
    next_active_wm == If(attach_accepted, prior_active_wm + 1, prior_active_wm),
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
