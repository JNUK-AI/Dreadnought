"""Operator diagnostics honour monochrome environment flags and deterministic exit codes."""

from z3 import And, Bool, Implies, Int, Not, Or, Solver, sat, unsat

env_mono_us_flag = Bool("env_mono_us_flag")
no_colour_set = Bool("no_colour_set")
is_tty = Bool("is_tty")
monochrome = Bool("monochrome")
ansi_escape_count = Int("ansi_escape_count")
status_ok = Bool("status_ok")
exit_code = Int("exit_code")

domain = And(
    ansi_escape_count >= 0,
    exit_code >= 0,
    Implies(
        Or(env_mono_us_flag, no_colour_set, Not(is_tty)),
        And(monochrome, ansi_escape_count == 0),
    ),
    status_ok == (exit_code == 0),
)

claim = And(
    Implies(
        Or(env_mono_us_flag, no_colour_set, Not(is_tty)),
        And(monochrome, ansi_escape_count == 0),
    ),
    status_ok == (exit_code == 0),
)

witness = And(
    env_mono_us_flag,
    Not(no_colour_set),
    is_tty,
    monochrome,
    ansi_escape_count == 0,
    status_ok,
    exit_code == 0,
)

# Faulty rule: emit ANSI escape sequences when monochrome env flags are active.
mutant = And(env_mono_us_flag, ansi_escape_count > 0)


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
