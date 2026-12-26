"""Server-side decorations render and process close hits independently of frozen clients."""

from z3 import And, Bool, Implies, Not, Solver, sat, unsat

chrome_slice_valid = Bool("chrome_slice_valid")
client_frozen = Bool("client_frozen")
ssd_render_completed = Bool("ssd_render_completed")
close_hit_responsive = Bool("close_hit_responsive")
blocked_on_client = Bool("blocked_on_client")

domain = And(
    Implies(
        chrome_slice_valid,
        And(ssd_render_completed, close_hit_responsive, Not(blocked_on_client)),
    ),
)

claim = Implies(
    And(chrome_slice_valid, client_frozen),
    And(ssd_render_completed, close_hit_responsive, Not(blocked_on_client)),
)

witness = And(
    chrome_slice_valid,
    client_frozen,
    ssd_render_completed,
    close_hit_responsive,
    Not(blocked_on_client),
)

# Faulty rule: decoration rendering stalls waiting for a frozen client loop.
mutant = And(chrome_slice_valid, client_frozen, blocked_on_client)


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
