#!/usr/bin/env python3
"""Capture genuine PNG screenshots from Dreadnought's live Ring-3 stack."""

from __future__ import annotations

import os
import signal
import socket
import struct
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from PIL import Image

WIRE_MAGIC = 0x44524E54
WIRE_VERSION = 1
OP_REGISTER_SHORTCUT = 0x607
OP_SHUTDOWN = 0x6FF

KEY_TOGGLE_FLOAT = 3
KEY_TOGGLE_HIGH_CONTRAST = 7
KEY_CYCLE_SPLIT_AXIS = 16


def send_op(sock_path: str, opcode: int, object_id: int = 0) -> None:
    """Send one header-only Dreadnought wire command and read its reply."""
    header = struct.pack("<IIIIQQ", WIRE_MAGIC, WIRE_VERSION, 0, 0, opcode, object_id)
    with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as s:
        s.connect(sock_path)
        s.sendall(header)
        reply = s.recv(32)
        if len(reply) != 32:
            raise RuntimeError(f"Short reply for opcode 0x{opcode:x}")


def wait_for_socket(sock_path: str, timeout_s: float = 5.0) -> None:
    """Block until the display server creates its AF_UNIX socket."""
    deadline = time.monotonic() + timeout_s
    while time.monotonic() < deadline:
        if os.path.exists(sock_path):
            return
        time.sleep(0.02)
    raise RuntimeError(f"Timed out waiting for socket {sock_path}")


def capture_png(disp_proc: subprocess.Popen[bytes], ppm_path: Path, png_path: Path) -> None:
    """Signal dreadnought-display with SIGUSR1 and save the dumped PPM as PNG."""
    if ppm_path.exists():
        ppm_path.unlink()
    disp_proc.send_signal(signal.SIGUSR1)
    deadline = time.monotonic() + 5.0
    while time.monotonic() < deadline:
        if ppm_path.exists() and ppm_path.stat().st_size > 100:
            break
        time.sleep(0.02)
    if not ppm_path.exists():
        raise RuntimeError(f"Timed out waiting for capture file {ppm_path}")
    with Image.open(ppm_path) as img:
        img.save(png_path, format="PNG", optimize=True)
    ppm_path.unlink()
    print(f"[OK] Saved {png_path} ({png_path.stat().st_size} B)")


def main() -> int:
    root = Path(__file__).resolve().parent.parent
    build_dir = root / "build"
    assets_dir = root / "docs" / "assets"
    assets_dir.mkdir(parents=True, exist_ok=True)

    disp_exe = build_dir / "dreadnought-display"
    wm_exe = build_dir / "dreadnought-wm"
    cal_exe = build_dir / "dreadnought-displaycal"
    demo_exe = build_dir / "dreadnought-demo"
    for exe in (disp_exe, wm_exe, cal_exe, demo_exe):
        if not exe.is_file():
            print(f"[ERROR] Missing executable: {exe}", file=sys.stderr)
            return 1

    with tempfile.TemporaryDirectory(prefix="dn-cap-") as tmp:
        sock_path = os.path.join(tmp, "display.sock")
        ppm_path = Path(tmp) / "frame.ppm"
        procs: list[subprocess.Popen[bytes]] = []
        try:
            disp = subprocess.Popen(
                [str(disp_exe), "--socket", sock_path, "--width", "1280", "--height", "720", "--capture-file", str(ppm_path)]
            )
            procs.append(disp)
            wait_for_socket(sock_path)

            wm = subprocess.Popen([str(wm_exe), "--socket", sock_path])
            procs.append(wm)

            subprocess.run([str(cal_exe), "--socket", sock_path, "--preset", "identity"], check=True)

            clients = [
                ("TERMINAL A", "205"),
                ("EDITOR B", "135"),
                ("MONITOR C", "25"),
            ]
            for title, hue in clients:
                c = subprocess.Popen(
                    [str(demo_exe), "--socket", sock_path, "--title", title, "--hue", hue, "--fps", "60"]
                )
                procs.append(c)

            time.sleep(0.45)
            capture_png(disp, ppm_path, assets_dir / "demo-tiled-layouts.png")

            send_op(sock_path, OP_REGISTER_SHORTCUT, KEY_CYCLE_SPLIT_AXIS)
            subprocess.run([str(cal_exe), "--socket", sock_path, "--preset", "cool"], check=True)
            time.sleep(0.35)
            capture_png(disp, ppm_path, assets_dir / "demo-calibration-cool.png")

            send_op(sock_path, OP_REGISTER_SHORTCUT, KEY_TOGGLE_FLOAT)
            time.sleep(0.1)
            send_op(sock_path, OP_REGISTER_SHORTCUT, KEY_TOGGLE_HIGH_CONTRAST)
            time.sleep(0.35)
            capture_png(disp, ppm_path, assets_dir / "demo-floating-high-contrast.png")

            send_op(sock_path, OP_REGISTER_SHORTCUT, KEY_TOGGLE_HIGH_CONTRAST)
            time.sleep(0.1)
            send_op(sock_path, OP_REGISTER_SHORTCUT, KEY_TOGGLE_FLOAT)
            time.sleep(0.25)
            wm.kill()
            wm.wait(timeout=3.0)
            time.sleep(0.35)
            capture_png(disp, ppm_path, assets_dir / "demo-wm-survival.png")
        finally:
            try:
                send_op(sock_path, OP_SHUTDOWN, 0)
            except OSError:
                pass
            for p in reversed(procs):
                if p.poll() is None:
                    p.terminate()
            for p in reversed(procs):
                if p.poll() is None:
                    try:
                        p.wait(timeout=3.0)
                    except subprocess.TimeoutExpired:
                        p.kill()
                        p.wait(timeout=2.0)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
