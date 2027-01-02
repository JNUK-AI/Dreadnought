# Trusted Computing Base (`TCB`) Assumptions

This document records the final trusted computing base audit for **Dreadnought** (`Phase 008` zero-waiver release).

## Summary

`Dreadnought` adds `0 B` to the `VictoriOS` `Ring-0` kernel `TCB`. All eleven modules (`53` headers) and six `Ring-3` executables (`dreadnought-display`, `dreadnought-wm`, `dreadnought-displaycal`, `dreadnoughtctl`, `displayconf`, and `dreadnought-demo`) run in userspace.

## Audited `TCB` Files

- TCB_FILE: `include/dreadnought/driver/FramebufferDriver.hpp` — Accepts a caller-provided linear framebuffer pixel span and enforces `CPL` `3` (`Ring-3`) execution before writing scanout pixels.

## Platform Assumptions

- `VictoriOS` keeps `kMaxSharedRegionPages = 1024` (`4194304 B` per region) and `kMaxSharedRegions = 64` system-wide without kernel edits.
- The display server enforces a `48`-region display pool cap and preserves `16` system regions for `VFS`, `POSIX`, and network services.
- Surface frames compose up to `16` shared-memory segments (`67108864 B` ceiling) rather than raising the kernel region cap.
- `kFlagSharedMaxWrite` seals shared-page write rights after submission, modelled in `SharedBuffer` read-only sealing.
- Userspace callers cannot forge `VictoriOS` kernel-stamped `IPC` metadata (`badge`, `senderTid`, `senderTgid`).
- Linux host simulation authenticates `AF_UNIX` peers with `SO_PEERCRED` same-user checks and mode `0600` sockets.
- Host peers transfer frame buffers in `POSIX` `SHM` objects verified as regular files owned by the peer user identifier.
- Host peer connections apply `50 ms` socket timeouts, a `64`-peer cap, and strict per-role opcode authorisation in `Ring-3`.
- `C++23` host compiler toolchains (`clang++`, `g++`), `Z3`, `TLC`, and `ESBMC` form the offline verification toolchain pinned in `verification/toolchain.lock`.
