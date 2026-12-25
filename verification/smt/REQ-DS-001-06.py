"""The calibration table store starts with boot identity and accepts valid live overrides."""

from z3 import And, Bool, Implies, Int, Not, Solver, sat, unsat

boot_gen = Int("boot_gen")
identity_ready = Bool("identity_ready")
active_gen = Int("active_gen")
next_gen = Int("next_gen")
auth_ok = Bool("auth_ok")
lut_valid = Bool("lut_valid")

domain = And(
    boot_gen == 1,
    identity_ready,
    active_gen >= boot_gen,
    Implies(And(auth_ok, lut_valid), next_gen == active_gen + 1),
    Implies(Not(And(auth_ok, lut_valid)), next_gen == active_gen),
)

claim = And(identity_ready, next_gen >= 1, next_gen >= active_gen)

witness = And(
    boot_gen == 1,
    identity_ready,
    active_gen == 1,
    auth_ok,
    lut_valid,
    next_gen == 2,
)

# Faulty rule: a rejected update clears or decrements the active table generation.
mutant = And(Not(lut_valid), next_gen == 0)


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
