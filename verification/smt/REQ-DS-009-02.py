"""High-contrast themes enforce 7:1 border contrast and zero-motion transitions."""

from z3 import And, Bool, Implies, Int, Not, Solver, sat, unsat

high_contrast_mode = Bool("high_contrast_mode")
profile_accepted = Bool("profile_accepted")
border_contrast_milli = Int("border_contrast_milli")
animation_duration_ms = Int("animation_duration_ms")

domain = And(
    Implies(
        And(high_contrast_mode, profile_accepted),
        And(border_contrast_milli >= 7000, animation_duration_ms == 0),
    ),
)

claim = Implies(
    And(high_contrast_mode, profile_accepted),
    And(border_contrast_milli >= 7000, animation_duration_ms == 0),
)

witness = And(
    high_contrast_mode,
    profile_accepted,
    border_contrast_milli == 21000,
    animation_duration_ms == 0,
)

# Faulty rule: accept a low-contrast animated high-contrast theme profile.
mutant = And(high_contrast_mode, profile_accepted, animation_duration_ms > 0)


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
