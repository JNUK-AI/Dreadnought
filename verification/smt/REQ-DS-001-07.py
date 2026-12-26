"""Updating one display output calibration table leaves every other output table unchanged."""

from z3 import And, Bool, If, Implies, Int, Not, Solver, sat, unsat

out_a = Int("out_a")
out_b = Int("out_b")
table_a = Int("table_a")
table_b = Int("table_b")
new_table_a = Int("new_table_a")
gen_a = Int("gen_a")
gen_b = Int("gen_b")
table_a_next = Int("table_a_next")
table_b_next = Int("table_b_next")
gen_a_next = Int("gen_a_next")
gen_b_next = Int("gen_b_next")
update_a = Bool("update_a")

domain = And(
    out_a >= 1,
    out_b >= 1,
    out_a != out_b,
    gen_a >= 1,
    gen_b >= 1,
    table_a_next == If(update_a, new_table_a, table_a),
    gen_a_next == If(update_a, gen_a + 1, gen_a),
    table_b_next == If(And(update_a, out_b == out_a), new_table_a, table_b),
    gen_b_next == If(And(update_a, out_b == out_a), gen_b + 1, gen_b),
)

claim = Implies(update_a, And(table_b_next == table_b, gen_b_next == gen_b, gen_a_next > gen_a))

witness = And(
    out_a == 1, out_b == 2, table_a == 10, table_b == 20, new_table_a == 30,
    gen_a == 1, gen_b == 1, update_a, table_a_next == 30, table_b_next == 20,
    gen_a_next == 2, gen_b_next == 1,
)

# Faulty rule: broadcast the update of output A onto output B.
mutant_domain = And(
    out_a >= 1, out_b >= 1, out_a != out_b, gen_a >= 1, gen_b >= 1,
    table_a_next == If(update_a, new_table_a, table_a),
    gen_a_next == If(update_a, gen_a + 1, gen_a),
    table_b_next == If(update_a, new_table_a, table_b),
    gen_b_next == If(update_a, gen_b + 1, gen_b),
    new_table_a != table_b,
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
