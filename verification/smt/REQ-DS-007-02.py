"""Switching the active workspace on one monitor leaves other monitors undisturbed."""

from z3 import And, Bool, If, Implies, Int, Not, Solver, sat, unsat

out_a = Int("out_a")
out_b = Int("out_b")
ws_a = Int("ws_a")
ws_b = Int("ws_b")
ws_a_next = Int("ws_a_next")
ws_b_next = Int("ws_b_next")
target_ws = Int("target_ws")
switch_a = Bool("switch_a")

domain = And(
    out_a >= 1, out_b >= 1, out_a != out_b,
    target_ws >= 1, target_ws <= 16,
    ws_a >= 1, ws_b >= 1,
    ws_a_next == If(switch_a, target_ws, ws_a),
    ws_b_next == If(And(switch_a, out_b == out_a), target_ws, ws_b),
)

claim = Implies(switch_a, And(ws_a_next == target_ws, ws_b_next == ws_b))

witness = And(
    out_a == 1, out_b == 2, ws_a == 1, ws_b == 3, target_ws == 2,
    ws_a_next == 2, ws_b_next == 3, switch_a,
)

# Faulty rule: apply the workspace switch globally across all monitors.
mutant_domain = And(
    out_a >= 1, out_b >= 1, out_a != out_b,
    target_ws >= 1, target_ws <= 16, ws_a >= 1, ws_b >= 1,
    ws_a_next == If(switch_a, target_ws, ws_a),
    ws_b_next == If(switch_a, target_ws, ws_b),
    target_ws != ws_b,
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
