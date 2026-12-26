"""Two active monitors form a valid desktop graph with zero overlap and shared edge."""

from z3 import And, Bool, Implies, Int, Not, Or, Solver, sat, unsat

x1, y1, w1, h1 = Int("x1"), Int("y1"), Int("w1"), Int("h1")
x2, y2, w2, h2 = Int("x2"), Int("y2"), Int("w2"), Int("h2")
graph_valid = Bool("graph_valid")

no_overlap = Or(x1 + w1 <= x2, x2 + w2 <= x1, y1 + h1 <= y2, y2 + h2 <= y1)
pos_y_overlap = And(y1 < y2 + h2, y2 < y1 + h1)
pos_x_overlap = And(x1 < x2 + w2, x2 < x1 + w1)
shared_edge = Or(
    And(Or(x1 + w1 == x2, x2 + w2 == x1), pos_y_overlap),
    And(Or(y1 + h1 == y2, y2 + h2 == y1), pos_x_overlap),
)

domain = graph_valid == And(w1 >= 64, h1 >= 64, w2 >= 64, h2 >= 64, no_overlap, shared_edge)

claim = Implies(graph_valid, Not(Or(Not(no_overlap), Not(shared_edge))))

witness = And(x1 == 0, y1 == 0, w1 == 1920, h1 == 1080, x2 == 1920, y2 == 0, w2 == 1920, h2 == 1080, graph_valid)

# Faulty rule: accept disconnected monitors touching at most at a corner.
mutant_domain = graph_valid == And(w1 >= 64, h1 >= 64, w2 >= 64, h2 >= 64, no_overlap)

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
