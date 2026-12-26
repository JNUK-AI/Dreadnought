"""Presentation scheduler flips calibrated backbuffers strictly at VBlank."""

from z3 import And, Bool, Implies, Not, Solver, sat, unsat

backbuffer_calibrated = Bool("backbuffer_calibrated")
at_vblank_boundary = Bool("at_vblank_boundary")
async_tearing_mode = Bool("async_tearing_mode")
flip_committed = Bool("flip_committed")

domain = flip_committed == And(backbuffer_calibrated, at_vblank_boundary, Not(async_tearing_mode))

claim = Not(And(flip_committed, Not(And(backbuffer_calibrated, at_vblank_boundary, Not(async_tearing_mode)))))

witness = And(backbuffer_calibrated, at_vblank_boundary, Not(async_tearing_mode), flip_committed)

# Faulty rule: permit asynchronous tearing flips outside vertical blanking.
mutant_domain = flip_committed == backbuffer_calibrated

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
