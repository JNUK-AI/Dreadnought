"""Server-side decorations render and process close hits independently of frozen clients."""

from z3 import And, Bool, Implies, Not, Solver, sat, unsat

chrome_slice_valid = Bool("chrome_slice_valid")
client_frozen = Bool("client_frozen")
ssd_render_completed = Bool("ssd_render_completed")
close_hit_responsive = Bool("close_hit_responsive")
blocked_on_client = Bool("blocked_on_client")

domain = And(
    Not(blocked_on_client),
    ssd_render_completed == chrome_slice_valid,
    close_hit_responsive == chrome_slice_valid,
)

claim = Implies(
    And(chrome_slice_valid, client_frozen),
    And(ssd_render_completed, close_hit_responsive, Not(blocked_on_client)),
)

witness = And(chrome_slice_valid, client_frozen, ssd_render_completed, close_hit_responsive, Not(blocked_on_client))

# Faulty rule: stall SSD decoration rendering when the client stops responding.
mutant_domain = And(
    blocked_on_client == client_frozen,
    ssd_render_completed == And(chrome_slice_valid, Not(client_frozen)),
    close_hit_responsive == And(chrome_slice_valid, Not(client_frozen)),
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
