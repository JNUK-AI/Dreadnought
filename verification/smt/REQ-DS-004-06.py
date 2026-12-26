"""Frame presentation crosses the abstract ScanoutBackend contract with valid policy."""

from z3 import And, Bool, If, Implies, Int, Not, Solver, sat, unsat

uses_abstract_contract = Bool("uses_abstract_contract")
async_tearing_requested = Bool("async_tearing_requested")
mode_valid = Bool("mode_valid")
flip_committed = Bool("flip_committed")
direct_mmio_bypass = Int("direct_mmio_bypass")

domain = And(
    flip_committed == And(uses_abstract_contract, Not(async_tearing_requested), mode_valid),
    direct_mmio_bypass == If(And(flip_committed, Not(uses_abstract_contract)), 1, 0),
)

claim = Implies(flip_committed, And(direct_mmio_bypass == 0, Not(async_tearing_requested)))

witness = And(flip_committed, uses_abstract_contract, Not(async_tearing_requested), mode_valid, direct_mmio_bypass == 0)

# Faulty rule: allow flips to bypass the abstract ScanoutBackend contract.
mutant_domain = And(
    flip_committed == And(Not(async_tearing_requested), mode_valid),
    direct_mmio_bypass == If(And(flip_committed, Not(uses_abstract_contract)), 1, 0),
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
