"""Capability descriptors enforce non-zero generation, caller badge, and attenuated rights."""

from z3 import And, BitVec, BitVecVal, Bool, Implies, Int, Not, Solver, UGT, ULE, sat, unsat

generation = Int("generation")
owner_badge = Int("owner_badge")
caller_badge = Int("caller_badge")
parent_rights = BitVec("parent_rights", 4)
child_rights = BitVec("child_rights", 4)
kind_valid = Bool("kind_valid")
auth_tag_valid = Bool("auth_tag_valid")
accepted = Bool("accepted")

check = And(
    kind_valid,
    auth_tag_valid,
    generation > 0,
    owner_badge > 0,
    caller_badge == owner_badge,
    UGT(child_rights, BitVecVal(0, 4)),
    (child_rights & ~parent_rights) == BitVecVal(0, 4),
)

domain = And(generation >= 0, owner_badge >= 0, caller_badge >= 0, accepted == check)

claim = Implies(
    accepted,
    And(generation >= 1, caller_badge == owner_badge, ULE(child_rights, parent_rights), auth_tag_valid),
)

witness = And(
    accepted, kind_valid, auth_tag_valid, generation == 1, owner_badge == 7, caller_badge == 7,
    parent_rights == BitVecVal(15, 4), child_rights == BitVecVal(3, 4),
)

# Faulty rule: skip the generation and attenuation bitmask checks.
mutant_domain = And(
    generation >= 0, owner_badge >= 0, caller_badge >= 0,
    accepted == And(kind_valid, auth_tag_valid, owner_badge > 0, caller_badge == owner_badge),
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
