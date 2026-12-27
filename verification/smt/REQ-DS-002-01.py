"""Capability descriptors enforce non-zero generation, caller badge, and attenuated rights."""

from z3 import And, BitVec, BitVecVal, Bool, Implies, Int, Not, Or, Solver, UGT, ULE, sat, unsat

# ObjectKind enumerators matching CapabilityDescriptor.hpp.
Invalid = 0
Surface = 1
Buffer = 2
Output = 3
Shortcut = 4
Calibrator = 5
WindowManager = 6
Control = 7

generation = Int("generation")
owner_badge = Int("owner_badge")
caller_badge = Int("caller_badge")
object_kind = Int("object_kind")
parent_rights = BitVec("parent_rights", 4)
child_rights = BitVec("child_rights", 4)
kind_valid = Bool("kind_valid")
auth_tag_valid = Bool("auth_tag_valid")
accepted = Bool("accepted")

kind_ok = Or(
    object_kind == Surface,
    object_kind == Buffer,
    object_kind == Output,
    object_kind == Shortcut,
    object_kind == Calibrator,
    object_kind == WindowManager,
    object_kind == Control,
)

check = And(
    kind_valid,
    auth_tag_valid,
    generation > 0,
    owner_badge > 0,
    caller_badge == owner_badge,
    UGT(child_rights, BitVecVal(0, 4)),
    (child_rights & ~parent_rights) == BitVecVal(0, 4),
)

domain = And(generation >= 0, owner_badge >= 0, caller_badge >= 0, kind_valid == kind_ok, accepted == check)

claim = Implies(
    accepted,
    And(generation >= 1, caller_badge == owner_badge, ULE(child_rights, parent_rights), auth_tag_valid),
)

witness = And(
    accepted, kind_valid, auth_tag_valid, object_kind == Surface, generation == 1, owner_badge == 7, caller_badge == 7,
    parent_rights == BitVecVal(15, 4), child_rights == BitVecVal(3, 4),
)

# Faulty rule: skip the generation and attenuation bitmask checks.
mutant_domain = And(
    generation >= 0, owner_badge >= 0, caller_badge >= 0, kind_valid == kind_ok,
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
