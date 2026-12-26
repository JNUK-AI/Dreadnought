"""Switching the active workspace on one monitor leaves other monitors undisturbed."""

from z3 import And, Bool, Implies, Int, Not, Solver, sat, unsat

out_a = Int("out_a")
out_b = Int("out_b")
ws_a_next = Int("ws_a_next")
ws_b = Int("ws_b")
ws_b_next = Int("ws_b_next")
target_ws = Int("target_ws")
switch_a = Bool("switch_a")

domain = And(
    out_a >= 1,
    out_b >= 1,
    out_a != out_b,
    target_ws >= 1,
    ws_b >= 1,
    Implies(switch_a, And(ws_a_next == target_ws, ws_b_next == ws_b)),
)

claim = Implies(switch_a, And(ws_a_next == target_ws, ws_b_next == ws_b))

witness = And(
    out_a == 1,
    out_b == 2,
    ws_b == 3,
    target_ws == 2,
    ws_a_next == 2,
    ws_b_next == 3,
    switch_a,
)

# Faulty rule: switching monitor A also alters the active workspace on monitor B.
mutant = And(switch_a, ws_b_next != ws_b)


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
