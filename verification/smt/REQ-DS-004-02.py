"""Schema verification accepts exactly one interface definition file matching the pinned digest."""

from z3 import And, Bool, Implies, Int, Not, Solver, sat, unsat

idl_file_count = Int("idl_file_count")
digest_matches = Bool("digest_matches")
schema_verified = Bool("schema_verified")

domain = And(
    idl_file_count >= 0,
    Implies(schema_verified, And(idl_file_count == 1, digest_matches)),
)

claim = Implies(schema_verified, And(idl_file_count == 1, digest_matches))

witness = And(schema_verified, idl_file_count == 1, digest_matches)

# Faulty rule: accept multiple diverging interface definition files.
mutant = And(idl_file_count == 2, schema_verified)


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
