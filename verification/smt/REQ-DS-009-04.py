"""Operator diagnostics honour monochrome environment flags and deterministic exit codes."""

from z3 import And, Bool, If, Implies, Int, Not, Or, Solver, sat, unsat

env_mono_us_flag = Bool("env_mono_us_flag")
no_colour_set = Bool("no_colour_set")
is_tty = Bool("is_tty")
monochrome = Bool("monochrome")
ansi_escape_count = Int("ansi_escape_count")
status_ok = Bool("status_ok")
exit_code = Int("exit_code")

force_plain = Or(env_mono_us_flag, no_colour_set, Not(is_tty))

domain = And(
    exit_code >= 0,
    monochrome == force_plain,
    ansi_escape_count == If(monochrome, 0, 1),
    status_ok == (exit_code == 0),
)

claim = And(
    Implies(force_plain, ansi_escape_count == 0),
    Implies(status_ok, exit_code == 0),
)

witness = And(
    env_mono_us_flag, Not(no_colour_set), is_tty,
    monochrome, ansi_escape_count == 0, status_ok, exit_code == 0,
)

# Faulty rule: emit ANSI escape sequences even when monochrome flags are active.
mutant_domain = And(
    exit_code >= 0, monochrome == force_plain, ansi_escape_count == 1, status_ok == (exit_code == 0),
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
