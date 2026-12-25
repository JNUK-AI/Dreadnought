# Trusted Computing Base (`TCB`) Assumptions

This document records the minimal trusted computing base assumptions for **Dreadnought** Phase `001`.

## Summary

`Dreadnought` adds `0 B` to the `VictoriOS` `Ring-0` kernel `TCB`. All protocol codecs, output registry logic, and framebuffer drivers execute in `Ring-3` userspace.

## Audited `TCB` Files

- TCB_FILE: `include/dreadnought/driver/FramebufferDriver.hpp` — Accepts a caller-provided linear framebuffer pixel span and enforces `CPL` `3` (`Ring-3`) execution before writing scanout pixels.

## Platform Assumptions

- `VictoriOS` enforces `kMaxSharedRegionPages = 1024` (`4194304 B` per region) and `kMaxSharedRegions = 64` system-wide.
- Userspace callers cannot forge `VictoriOS` kernel-stamped `IPC` metadata (`badge`, `senderTid`, `senderTgid`).
- `C++23` host compiler toolchains (`clang++`, `g++`), `Z3`, `TLC`, and `ESBMC` form the offline verification toolchain pinned in `verification/toolchain.lock`.
