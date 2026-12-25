"""Surface confidentiality denies cross-client access whenever caller badge differs from owner badge."""

from z3 import And, Bool, Implies, Int, Not, Solver, sat, unsat

owner_badge = Int("owner_badge")
caller_badge = Int("caller_badge")
slot_active = Bool("slot_active")
gen_match = Bool("gen_match")
rights_ok = Bool("rights_ok")
granted = Bool("granted")

domain = And(
    owner_badge > 0,
    caller_badge > 0,
    Implies(
        granted,
        And(slot_active, gen_match, rights_ok, caller_badge == owner_badge),
    ),
)

claim = Implies(caller_badge != owner_badge, Not(granted))

witness = And(slot_active, gen_match, rights_ok, owner_badge == 2, caller_badge == 2, granted)

# Faulty rule: allow a second client to access another client surface.
mutant = And(owner_badge == 2, caller_badge == 3, granted)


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
