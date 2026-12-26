#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${ROOT_DIR}/build"
SOCK_PATH="${DREADNOUGHT_SOCKET:-/tmp/dreadnought-demo.sock}"

if [[ ! -x "${BUILD_DIR}/dreadnought-display" || ! -x "${BUILD_DIR}/dreadnought-demo" ]]; then
    cmake -S "${ROOT_DIR}" -B "${BUILD_DIR}" -G Ninja
    cmake --build "${BUILD_DIR}"
fi

rm -f "${SOCK_PATH}"

PIDS=()
cleanup() {
    for pid in "${PIDS[@]:-}"; do
        if kill -0 "${pid}" 2>/dev/null; then
            kill -TERM "${pid}" 2>/dev/null || true
        fi
    done
    wait 2>/dev/null || true
    rm -f "${SOCK_PATH}"
}
trap cleanup EXIT INT TERM

"${BUILD_DIR}/dreadnought-display" --window --socket "${SOCK_PATH}" --width 1280 --height 720 &
DISP_PID=$!
PIDS+=("${DISP_PID}")

for _ in $(seq 1 50); do
    [[ -S "${SOCK_PATH}" ]] && break
    sleep 0.05
done
if [[ ! -S "${SOCK_PATH}" ]]; then
    echo "[ERROR] dreadnought-display did not create ${SOCK_PATH}" >&2
    exit 1
fi

"${BUILD_DIR}/dreadnought-wm" --socket "${SOCK_PATH}" &
WM_PID=$!
PIDS+=("${WM_PID}")

"${BUILD_DIR}/dreadnought-displaycal" --socket "${SOCK_PATH}" --preset identity || true

"${BUILD_DIR}/dreadnought-demo" --socket "${SOCK_PATH}" --title "TERMINAL A" --hue 205 --fps 60 &
PIDS+=($!)
"${BUILD_DIR}/dreadnought-demo" --socket "${SOCK_PATH}" --title "EDITOR B" --hue 135 --fps 60 &
PIDS+=($!)
"${BUILD_DIR}/dreadnought-demo" --socket "${SOCK_PATH}" --title "MONITOR C" --hue 25 --fps 60 &
PIDS+=($!)

cat <<EOF
================================================================
 Dreadnought Interactive Ring-3 Demo Session
================================================================
 Socket       : ${SOCK_PATH}
 Display PID  : ${DISP_PID}
 WM PID       : ${WM_PID}

 Controls inside the Dreadnought window:
   Tab / J / K      Cycle focus between surfaces
   Click window     Focus surface (click red box to close)
   1 / 2 / 3        Switch workspace
   F                Toggle tiled vs. floating
   S                Toggle vertical vs. horizontal split
   Arrows / + / -   Move / resize floating surface (or split)
   H                Toggle high-contrast zero-motion SSD theme
   C                Cycle calibration LUT (identity/warm/cool)
   Q                Close focused surface
   Esc              Quit demo session

 Live terminal experiments (run in another shell):
   ${BUILD_DIR}/dreadnoughtctl --socket ${SOCK_PATH} status
   ${BUILD_DIR}/dreadnought-displaycal --socket ${SOCK_PATH} --preset cool
   ${BUILD_DIR}/dreadnought-displaycal --socket ${SOCK_PATH} --preset warm
   ${BUILD_DIR}/dreadnought-displaycal --socket ${SOCK_PATH} --preset identity
   # Test crash-isolated WM hot-swap (windows stay alive!):
   kill -9 ${WM_PID}
   ${BUILD_DIR}/dreadnought-wm --socket ${SOCK_PATH} &
================================================================
EOF

wait "${DISP_PID}"
