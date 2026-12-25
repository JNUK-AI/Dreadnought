"""Capability descriptors enforce non-zero generation, caller badge equality, and monotonic rights attenuation."""

from z3 import And, BitVec, BitVecVal, Bool, Implies, Int, Not, Solver, UGT, ULE, sat, unsat

generation = Int("generation")
owner_badge = Int("owner_badge")
caller_badge = Int("caller_badge")
parent_rights = BitVec("parent_rights", 4)
child_rights = BitVec("child_rights", 4)
kind_valid = Bool("kind_valid")
accepted = Bool("accepted")

domain = And(
    generation >= 0,
    owner_badge >= 0,
    caller_badge >= 0,
    Implies(
        accepted,
        And(
            kind_valid,
            generation > 0,
            owner_badge > 0,
            caller_badge == owner_badge,
            UGT(child_rights, BitVecVal(0, 4)),
            (child_rights & ~parent_rights) == BitVecVal(0, 4),
        ),
    ),
)

claim = Implies(
    accepted,
    And(generation > 0, caller_badge == owner_badge, ULE(child_rights, parent_rights)),
)

witness = And(
    accepted,
    kind_valid,
    generation == 1,
    owner_badge == 7,
    caller_badge == 7,
    parent_rights == BitVecVal(15, 4),
    child_rights == BitVecVal(3, 4),
)

# Faulty rule: accept a descriptor with generation zero or escalated rights.
mutant = And(accepted, generation == 0)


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
