"""Conformance suite passes strictly when every selected case passes."""

from z3 import And, Bool, Int, Not, Solver, sat, unsat

selected_cases = Int("selected_cases")
passed_cases = Int("passed_cases")
failed_cases = Int("failed_cases")
suite_passed = Bool("suite_passed")

domain = And(
    selected_cases >= 0,
    passed_cases >= 0,
    failed_cases >= 0,
    passed_cases + failed_cases == selected_cases,
    suite_passed == And(selected_cases >= 1, passed_cases == selected_cases, failed_cases == 0),
)

claim = suite_passed == And(selected_cases >= 1, passed_cases == selected_cases, failed_cases == 0)

witness = And(
    selected_cases == 8,
    passed_cases == 8,
    failed_cases == 0,
    suite_passed,
)

# Faulty rule: report conformance pass despite a failing test case.
mutant = And(suite_passed, failed_cases >= 1)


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
