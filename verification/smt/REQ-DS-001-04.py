"""Untagged client surfaces resolve deterministically to the default sRGB colour space."""

from z3 import And, Bool, Implies, Int, Not, Or, Solver, sat, unsat

has_explicit_tag = Bool("has_explicit_tag")
requested_space = Int("requested_space")
resolved_space = Int("resolved_space")
accepted = Bool("accepted")

untagged = Or(Not(has_explicit_tag), requested_space == 0)

domain = And(
    Implies(untagged, And(accepted, resolved_space == 1)),
    Implies(
        And(Not(untagged), requested_space >= 1, requested_space <= 4),
        And(accepted, resolved_space == requested_space),
    ),
    Implies(
        And(Not(untagged), Or(requested_space < 0, requested_space > 4)),
        And(Not(accepted), resolved_space == 0),
    ),
)

claim = Implies(untagged, And(accepted, resolved_space == 1))

witness = And(Not(has_explicit_tag), requested_space == 0, accepted, resolved_space == 1)

# Faulty rule: an untagged surface resolves to an invalid or non-sRGB space.
mutant = And(untagged, resolved_space != 1)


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
