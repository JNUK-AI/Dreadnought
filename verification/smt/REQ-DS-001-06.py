"""The calibration table store starts with boot identity and accepts valid live overrides."""

from z3 import And, Bool, If, Int, Not, Solver, sat, unsat

active_gen = Int("active_gen")
next_gen = Int("next_gen")
identity_ready = Bool("identity_ready")
auth_ok = Bool("auth_ok")
lut_valid = Bool("lut_valid")

domain = And(
    identity_ready,
    active_gen >= 1,
    next_gen == If(And(auth_ok, lut_valid), active_gen + 1, active_gen),
)

claim = And(identity_ready, next_gen >= 1, next_gen >= active_gen)

witness = And(identity_ready, active_gen == 1, auth_ok, lut_valid, next_gen == 2)

# Faulty rule: a rejected calibration update clears the active generation to zero.
mutant_domain = And(
    identity_ready,
    active_gen >= 1,
    next_gen == If(And(auth_ok, lut_valid), active_gen + 1, 0),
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
