"""Conformance suite passes strictly when every selected case passes."""

from z3 import And, Bool, Implies, Int, Not, Solver, sat, unsat

selected_cases = Int("selected_cases")
passed_cases = Int("passed_cases")
failed_cases = Int("failed_cases")
suite_passed = Bool("suite_passed")

domain = And(
    selected_cases >= 0,
    passed_cases >= 0,
    failed_cases >= 0,
    passed_cases + failed_cases == selected_cases,
    suite_passed == And(selected_cases >= 1, passed_cases == selected_cases),
)

claim = Implies(suite_passed, And(selected_cases > 0, failed_cases == 0))

witness = And(selected_cases == 8, passed_cases == 8, failed_cases == 0, suite_passed)

# Faulty rule: treat any non-empty run with at least one pass as successful.
mutant_domain = And(
    selected_cases >= 0, passed_cases >= 0, failed_cases >= 0,
    passed_cases + failed_cases == selected_cases,
    suite_passed == And(selected_cases >= 1, passed_cases >= 1),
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
