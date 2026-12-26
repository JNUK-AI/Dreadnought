"""Schema verification accepts exactly one interface definition matching the pinned digest."""

from z3 import And, Bool, Implies, Int, Not, Or, Solver, sat, unsat

idl_file_count = Int("idl_file_count")
digest_matches = Bool("digest_matches")
schema_verified = Bool("schema_verified")

domain = And(
    idl_file_count >= 0,
    schema_verified == And(idl_file_count == 1, digest_matches),
)

claim = Implies(schema_verified, Not(Or(idl_file_count != 1, Not(digest_matches))))

witness = And(schema_verified, idl_file_count == 1, digest_matches)

# Faulty rule: verify digest while allowing duplicate diverging IDL files.
mutant_domain = And(idl_file_count >= 0, schema_verified == And(idl_file_count >= 1, digest_matches))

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
