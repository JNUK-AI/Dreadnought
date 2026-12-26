"""Presentation scheduler flips calibrated backbuffers strictly at VBlank without async tearing."""

from z3 import And, Bool, Implies, Not, Solver, sat, unsat

backbuffer_calibrated = Bool("backbuffer_calibrated")
at_vblank_boundary = Bool("at_vblank_boundary")
async_tearing_mode = Bool("async_tearing_mode")
flip_committed = Bool("flip_committed")

domain = And(
    Implies(
        flip_committed,
        And(backbuffer_calibrated, at_vblank_boundary, Not(async_tearing_mode)),
    ),
)

claim = Implies(
    flip_committed,
    And(backbuffer_calibrated, at_vblank_boundary, Not(async_tearing_mode)),
)

witness = And(
    backbuffer_calibrated,
    at_vblank_boundary,
    Not(async_tearing_mode),
    flip_committed,
)

# Faulty rule: commit an asynchronous tearing flip outside vertical blanking.
mutant = And(flip_committed, async_tearing_mode, Not(at_vblank_boundary))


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
