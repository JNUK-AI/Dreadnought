"""Surface confidentiality denies cross-client access whenever caller badge differs from owner."""

from z3 import And, Bool, If, Implies, Int, Not, Solver, sat, unsat

# AccessResult enumerators matching SurfaceRegistry.hpp.
Ok = 0
InvalidDescriptor = 1
UnknownSurface = 2
DeniedCrossClient = 3
InsufficientRights = 4
CapacityExhausted = 5

owner_badge = Int("owner_badge")
caller_badge = Int("caller_badge")
slot_active = Bool("slot_active")
gen_match = Bool("gen_match")
rights_ok = Bool("rights_ok")
auth_tag_ok = Bool("auth_tag_ok")
table_full = Bool("table_full")
access_result = Int("access_result")
granted = Bool("granted")

computed_result = If(
    Not(And(gen_match, auth_tag_ok)),
    InvalidDescriptor,
    If(
        table_full,
        CapacityExhausted,
        If(
            Not(slot_active),
            UnknownSurface,
            If(
                caller_badge != owner_badge,
                DeniedCrossClient,
                If(Not(rights_ok), InsufficientRights, Ok),
            ),
        ),
    ),
)

domain = And(
    owner_badge > 0,
    caller_badge > 0,
    access_result == computed_result,
    granted == (access_result == Ok),
)

claim = And(
    Implies(caller_badge != owner_badge, Not(granted)),
    Implies(
        And(gen_match, auth_tag_ok, Not(table_full), slot_active, caller_badge != owner_badge),
        access_result == DeniedCrossClient,
    ),
)

witness = And(
    slot_active,
    gen_match,
    rights_ok,
    auth_tag_ok,
    Not(table_full),
    owner_badge == 2,
    caller_badge == 2,
    access_result == Ok,
    granted,
)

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
