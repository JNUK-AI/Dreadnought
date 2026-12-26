"""Client capabilities, buffers, and latched geometry survive WM disconnects."""

from z3 import And, Bool, Implies, Int, Not, Solver, sat, unsat

wm_disconnected = Bool("wm_disconnected")
surface_alive = Bool("surface_alive")
pre_cap_gen = Int("pre_cap_gen")
post_cap_gen = Int("post_cap_gen")
pre_region_id = Int("pre_region_id")
post_region_id = Int("post_region_id")
pre_buffer_id = Int("pre_buffer_id")
post_buffer_id = Int("post_buffer_id")
pre_latched_w = Int("pre_latched_w")
post_latched_w = Int("post_latched_w")
pre_latched_h = Int("pre_latched_h")
post_latched_h = Int("post_latched_h")

domain = And(
    pre_cap_gen >= 1,
    pre_region_id >= 1,
    pre_buffer_id >= 1,
    pre_latched_w >= 1,
    pre_latched_h >= 1,
    Implies(
        And(wm_disconnected, surface_alive),
        And(
            post_cap_gen == pre_cap_gen,
            post_region_id == pre_region_id,
            post_buffer_id == pre_buffer_id,
            post_latched_w == pre_latched_w,
            post_latched_h == pre_latched_h,
        ),
    ),
)

claim = Implies(
    And(wm_disconnected, surface_alive),
    And(
        post_cap_gen == pre_cap_gen,
        post_region_id == pre_region_id,
        post_buffer_id == pre_buffer_id,
        post_latched_w == pre_latched_w,
        post_latched_h == pre_latched_h,
    ),
)

witness = And(
    wm_disconnected,
    surface_alive,
    pre_cap_gen == 3,
    post_cap_gen == 3,
    pre_region_id == 5,
    post_region_id == 5,
    pre_buffer_id == 2,
    post_buffer_id == 2,
    pre_latched_w == 1280,
    post_latched_w == 1280,
    pre_latched_h == 720,
    post_latched_h == 720,
)

# Faulty rule: clear shared buffer binding when the window manager exits.
mutant = And(wm_disconnected, surface_alive, post_buffer_id != pre_buffer_id)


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
