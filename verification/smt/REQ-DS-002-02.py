"""Surface confidentiality denies cross-client access whenever caller badge differs from owner."""

from z3 import And, Bool, Implies, Int, Not, Solver, sat, unsat

owner_badge = Int("owner_badge")
caller_badge = Int("caller_badge")
slot_active = Bool("slot_active")
gen_match = Bool("gen_match")
rights_ok = Bool("rights_ok")
auth_tag_ok = Bool("auth_tag_ok")
granted = Bool("granted")

domain = And(
    owner_badge > 0,
    caller_badge > 0,
    granted == And(slot_active, gen_match, rights_ok, auth_tag_ok, caller_badge == owner_badge),
)

claim = Implies(caller_badge != owner_badge, Not(granted))

witness = And(slot_active, gen_match, rights_ok, auth_tag_ok, owner_badge == 2, caller_badge == 2, granted)

# Faulty rule: omit the owner badge check when granting surface access.
mutant_domain = And(
    owner_badge > 0,
    caller_badge > 0,
    granted == And(slot_active, gen_match, rights_ok, auth_tag_ok),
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
