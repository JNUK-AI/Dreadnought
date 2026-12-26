"""Keyboard commands control focus, workspaces, move, and resize without pointer input."""

from z3 import And, Bool, Implies, Int, Not, Solver, sat, unsat

pointer_events_used = Int("pointer_events_used")
workspace_id = Int("workspace_id")
width_px = Int("width_px")
height_px = Int("height_px")
command_accepted = Bool("command_accepted")

domain = And(
    pointer_events_used == 0,
    command_accepted == And(workspace_id >= 1, workspace_id <= 16, width_px >= 32, height_px >= 32),
)

claim = Implies(command_accepted, And(pointer_events_used == 0, width_px >= 32, height_px >= 32))

witness = And(command_accepted, pointer_events_used == 0, workspace_id == 3, width_px == 800, height_px == 600)

# Faulty rule: accept keyboard resizes that shrink a surface below 32 px wide.
mutant_domain = And(
    pointer_events_used == 0,
    command_accepted == And(workspace_id >= 1, workspace_id <= 16, width_px >= 1, height_px >= 32),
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
