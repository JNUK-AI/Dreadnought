"""Frame presentation crosses the abstract ScanoutBackend contract with valid mode and flip policy."""

from z3 import And, Bool, Implies, Int, Not, Solver, sat, unsat

uses_abstract_contract = Bool("uses_abstract_contract")
async_tearing_requested = Bool("async_tearing_requested")
mode_valid = Bool("mode_valid")
flip_committed = Bool("flip_committed")
direct_mmio_bypass = Int("direct_mmio_bypass")

domain = And(
    direct_mmio_bypass >= 0,
    Implies(
        flip_committed,
        And(
            uses_abstract_contract,
            Not(async_tearing_requested),
            mode_valid,
            direct_mmio_bypass == 0,
        ),
    ),
)

claim = Implies(flip_committed, And(uses_abstract_contract, direct_mmio_bypass == 0))

witness = And(
    flip_committed,
    uses_abstract_contract,
    Not(async_tearing_requested),
    mode_valid,
    direct_mmio_bypass == 0,
)

# Faulty rule: allow caller code to bypass ScanoutBackend with direct MMIO writes.
mutant = And(flip_committed, direct_mmio_bypass == 1)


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
