"""Untagged client surfaces resolve deterministically to the default sRGB colour space."""

from z3 import And, Bool, If, Implies, Int, Not, Or, Solver, sat, unsat

has_explicit_tag = Bool("has_explicit_tag")
requested_space = Int("requested_space")
resolved_space = Int("resolved_space")
accepted = Bool("accepted")

is_untagged = Or(Not(has_explicit_tag), requested_space == 0)
in_range = And(requested_space >= 1, requested_space <= 4)

domain = And(
    accepted == Or(is_untagged, in_range),
    resolved_space == If(is_untagged, 1, If(in_range, requested_space, 0)),
)

claim = Implies(
    Or(Not(has_explicit_tag), requested_space == 0),
    And(accepted, resolved_space == 1),
)

witness = And(Not(has_explicit_tag), requested_space == 0, accepted, resolved_space == 1)

# Faulty rule: resolve untagged surfaces to space 2 instead of default sRGB.
mutant_domain = And(
    accepted == Or(is_untagged, in_range),
    resolved_space == If(is_untagged, 2, If(in_range, requested_space, 0)),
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
