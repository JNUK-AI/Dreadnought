"""Server-side decorations render and process close hits independently of frozen clients."""

from z3 import And, Bool, Implies, Int, Not, Solver, sat, unsat

chrome_slice_valid = Bool("chrome_slice_valid")
client_frozen = Bool("client_frozen")
ssd_render_completed = Bool("ssd_render_completed")
close_hit_responsive = Bool("close_hit_responsive")
blocked_on_client = Bool("blocked_on_client")
title_width = Int("title_width")
button_size = Int("button_size")
local_x = Int("local_x")
narrow_close_hit = Bool("narrow_close_hit")

narrow_close_region = And(
    button_size > 0,
    title_width >= button_size,
    title_width < button_size * 3,
    local_x >= title_width - button_size,
    local_x < title_width,
)

domain = And(
    Not(blocked_on_client),
    ssd_render_completed == chrome_slice_valid,
    close_hit_responsive == chrome_slice_valid,
    narrow_close_hit == And(chrome_slice_valid, narrow_close_region),
)

claim = And(
    Implies(
        And(chrome_slice_valid, client_frozen),
        And(ssd_render_completed, close_hit_responsive, Not(blocked_on_client)),
    ),
    Implies(And(chrome_slice_valid, narrow_close_region), narrow_close_hit),
)

witness = And(
    chrome_slice_valid,
    client_frozen,
    ssd_render_completed,
    close_hit_responsive,
    Not(blocked_on_client),
    button_size == 22,
    title_width == 40,
    local_x == 30,
    narrow_close_hit,
)

# Faulty rule: stall SSD rendering on frozen clients and omit narrow-window close hit-testing.
mutant_domain = And(
    blocked_on_client == client_frozen,
    ssd_render_completed == And(chrome_slice_valid, Not(client_frozen)),
    close_hit_responsive == And(chrome_slice_valid, Not(client_frozen)),
    Not(narrow_close_hit),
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
