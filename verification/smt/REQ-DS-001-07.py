"""Updating one display output calibration table leaves every other output table unchanged."""

from z3 import And, Bool, Implies, Int, Not, Solver, sat, unsat

out_a = Int("out_a")
out_b = Int("out_b")
table_a = Int("table_a")
table_a_next = Int("table_a_next")
gen_a = Int("gen_a")
gen_a_next = Int("gen_a_next")
table_b = Int("table_b")
table_b_next = Int("table_b_next")
gen_b = Int("gen_b")
gen_b_next = Int("gen_b_next")
update_a = Bool("update_a")
new_table_a = Int("new_table_a")

domain = And(
    out_a >= 1,
    out_a <= 8,
    out_b >= 1,
    out_b <= 8,
    out_a != out_b,
    gen_a >= 1,
    gen_b >= 1,
    Implies(update_a, And(table_a_next == new_table_a, gen_a_next == gen_a + 1)),
    Implies(update_a, And(table_b_next == table_b, gen_b_next == gen_b)),
)

claim = Implies(
    update_a,
    And(table_b_next == table_b, gen_b_next == gen_b, gen_a_next == gen_a + 1),
)

witness = And(
    out_a == 1,
    out_b == 2,
    table_a == 10,
    table_b == 20,
    new_table_a == 30,
    gen_a == 1,
    gen_b == 1,
    update_a,
    table_a_next == 30,
    gen_a_next == 2,
    table_b_next == 20,
    gen_b_next == 1,
)

# Faulty rule: updating output A also mutates the calibration table on output B.
mutant = And(update_a, table_b_next != table_b)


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
