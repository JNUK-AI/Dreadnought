"""High-contrast themes enforce 7:1 border contrast and zero-motion transitions."""

from z3 import And, Bool, Implies, Int, Not, Or, Solver, sat, unsat

high_contrast_mode = Bool("high_contrast_mode")
profile_accepted = Bool("profile_accepted")
active_contrast_milli = Int("active_contrast_milli")
inactive_contrast_milli = Int("inactive_contrast_milli")
animation_duration_ms = Int("animation_duration_ms")
reduced_motion = Bool("reduced_motion")
opaque_colours = Bool("opaque_colours")

domain = profile_accepted == And(
    opaque_colours,
    active_contrast_milli >= 3000,
    inactive_contrast_milli >= 3000,
    Implies(
        high_contrast_mode,
        And(active_contrast_milli >= 7000, inactive_contrast_milli >= 7000, animation_duration_ms == 0, reduced_motion),
    ),
)

claim = Implies(
    And(high_contrast_mode, profile_accepted),
    Not(Or(active_contrast_milli < 7000, inactive_contrast_milli < 7000, animation_duration_ms != 0, Not(opaque_colours))),
)

witness = And(
    high_contrast_mode, profile_accepted, opaque_colours, reduced_motion,
    active_contrast_milli == 21000, inactive_contrast_milli == 17500, animation_duration_ms == 0,
)

# Faulty rule: omit the zero-motion check for high-contrast themes.
mutant_domain = profile_accepted == And(
    opaque_colours, active_contrast_milli >= 7000, inactive_contrast_milli >= 7000,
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
