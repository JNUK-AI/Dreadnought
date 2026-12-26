"""Deterministic generator for Dreadnought IDL schema and C++23 wire bindings."""

from __future__ import annotations

import argparse
from dataclasses import dataclass
import hashlib
import pathlib
import re
import sys

_OP_LINE_RE = re.compile(r"^([A-Za-z_][A-Za-z0-9_]*)\s*=\s*(0x[0-9A-Fa-f]+|\d+)$")

_OP_DOCS: dict[str, str] = {
    "CreateSurface": "Create a new client surface object.",
    "DestroySurface": "Destroy an owned client surface object.",
    "AssignColourSpace": "Assign one colour space identifier to a surface.",
    "SubmitFrameBatch": "Commit one batched surface frame update.",
    "AcquireSwapchainBuffer": "Acquire a writable swapchain buffer lease.",
    "ReleaseSwapchainBuffer": "Release a swapchain buffer after scanout retirement.",
    "RegisterShortcut": "Register a consented global shortcut binding.",
    "LoadCalibrationTable": "Replace active output calibration tables.",
    "AttachWindowManager": "Attach the authenticated window manager session.",
    "CommitLayoutTransaction": "Commit an asynchronous layout transaction serial.",
    "ConfigureSurface": "Send a surface resize proposal serial.",
    "AckConfigure": "Acknowledge a pending surface resize serial.",
    "QueryOutputs": "Query connected display output descriptors.",
    "QuerySemanticTree": "Query authorised accessibility surface metadata.",
    "AdoptWmSnapshot": "Transmit an atomic topology and surface snapshot to a replacement window manager.",
    "Shutdown": "Stop the display server loop cleanly.",
}


@dataclass(frozen=True)
class IdlSpec:
    """Parsed representation of the single authoritative display IDL file."""

    version: int
    magic: int
    header_bytes: int
    max_inline_bytes: int
    output_mode_bytes: int
    opcodes: list[tuple[str, int]]
    digest: bytes


def parse_idl(idl_path: pathlib.Path) -> IdlSpec:
    """Parse key metadata and DisplayOp entries from idl/display.idl."""
    raw = idl_path.read_bytes()
    digest = hashlib.sha256(raw).digest()
    values: dict[str, int] = {}
    opcodes: list[tuple[str, int]] = []
    in_enum = False
    for raw_line in raw.decode("utf-8").splitlines():
        line = raw_line.strip()
        if not line or line.startswith("#"):
            continue
        if line.startswith("enum DisplayOp"):
            in_enum = True
            continue
        if in_enum:
            if line == "}":
                in_enum = False
                continue
            match = _OP_LINE_RE.match(line)
            if match is None:
                raise ValueError(f"Invalid DisplayOp line: {line}")
            opcodes.append((match.group(1), int(match.group(2), 0)))
            continue
        parts = line.split()
        if len(parts) == 2 and parts[0] in {"version", "magic", "header_bytes", "max_inline_bytes", "output_mode_bytes"}:
            values[parts[0]] = int(parts[1], 0)
    return IdlSpec(
        version=values["version"],
        magic=values["magic"],
        header_bytes=values["header_bytes"],
        max_inline_bytes=values["max_inline_bytes"],
        output_mode_bytes=values["output_mode_bytes"],
        opcodes=opcodes,
        digest=digest,
    )


def _format_digest_array(digest: bytes) -> str:
    """Format a 32-byte digest into aligned C++23 hexadecimal initialiser rows."""
    lines: list[str] = []
    for offset in range(0, len(digest), 8):
        chunk = ", ".join(f"0x{byte:02X}U" for byte in digest[offset : offset + 8])
        lines.append(f"    {chunk},")
    return "\n".join(lines)


def _format_with_clang_format(text: str, filename: str) -> str:
    """Format generated C++23 text with the repository .clang-format rules."""
    import subprocess

    proc = subprocess.run(
        ["clang-format", f"--assume-filename={filename}"],
        input=text,
        capture_output=True,
        text=True,
        check=True,
    )
    return proc.stdout


def render_idl_schema(spec: IdlSpec) -> str:
    """Render include/dreadnought/proto/IdlSchema.hpp from parsed IDL metadata."""
    rows = _format_digest_array(spec.digest)
    return f"""#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

/// @brief Protocol schema anchors and generated wire bindings.
namespace dreadnought::proto {{

/// @brief Required count of authoritative interface definition files.
/// @satisfies REQ-DS-004-02
inline constexpr uint32_t kDisplayIdlFileCount = 1U;

/// @brief Schema version of `idl/display.idl`.
/// @satisfies REQ-DS-004-02
inline constexpr uint32_t kDisplayIdlSchemaVersion = {spec.version}U;

/// @brief Fixed `SHA-256` digest byte container for `idl/display.idl`.
/// @satisfies REQ-DS-004-02
using IdlDigestBytes = std::array<uint8_t, 32U>;

/// @brief Expected `SHA-256` digest pinned from `idl/display.idl`.
/// @satisfies REQ-DS-004-02
inline constexpr IdlDigestBytes kExpectedDisplayIdlSha256 = {{
{rows}
}};

/// @brief Verify that exactly one interface definition file matches the pinned digest.
/// @satisfies REQ-DS-004-02
/// @param candidate Observed `SHA-256` digest bytes.
/// @param observedIdlCount Count of interface definition files found in the build.
/// @return True when one file exists and matches the pinned digest byte for byte.
[[nodiscard]] constexpr bool verifyIdlDigest(
    const IdlDigestBytes& candidate,
    uint32_t observedIdlCount) noexcept
{{
    if (observedIdlCount != kDisplayIdlFileCount) {{
        return false;
    }}
    for (size_t i = 0U; i < candidate.size(); ++i) {{
        if (candidate[i] != kExpectedDisplayIdlSha256[i]) {{
            return false;
        }}
    }}
    return true;
}}

}} // namespace dreadnought::proto
"""


def _render_enum_entries(opcodes: list[tuple[str, int]]) -> str:
    """Render Doxygen-commented DisplayOp enumerator declarations."""
    lines: list[str] = []
    for name, value in opcodes:
        doc = _OP_DOCS.get(name, f"Protocol opcode for {name}.")
        lines.append(f"    /// @brief {doc}")
        lines.append(f"    {name} = 0x{value:X}ULL,")
    return "\n".join(lines)


def _render_opcode_table(opcodes: list[tuple[str, int]]) -> str:
    """Render constexpr opcode array entries for bounded lookup validation."""
    lines: list[str] = []
    for name, _value in opcodes:
        lines.append(f"    static_cast<uint64_t>(DisplayOp::{name}),")
    return "\n".join(lines)


def _bindings_header_top(spec: IdlSpec, enum_body: str) -> str:
    """Render constants, DisplayOp enum, and DisplayMessageHeader struct."""
    return f"""#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

/// @brief Protocol schema anchors and generated wire bindings.
namespace dreadnought::proto {{

/// @brief Magic tag identifying Dreadnought wire messages (`DRNT`).
inline constexpr uint32_t kDisplayWireMagic = 0x{spec.magic:X}U;

/// @brief Wire protocol version encoded inside every message header.
inline constexpr uint32_t kDisplayProtocolVersion = {spec.version}U;

/// @brief Fixed wire header size in bytes.
inline constexpr size_t kDisplayMessageHeaderBytes = {spec.header_bytes}U;

/// @brief Maximum inline payload bytes permitted behind one header.
inline constexpr size_t kDisplayMaxInlineBytes = {spec.max_inline_bytes}U;

/// @brief Control opcodes matching `models/sysml/abi/display_protocol.sysml`.
/// @satisfies REQ-DS-004-03
enum class DisplayOp : uint64_t {{
{enum_body}
}};

/// @brief Fixed-layout header carried on every Dreadnought control message.
/// @satisfies REQ-DS-004-03
struct DisplayMessageHeader {{
    /// @brief Protocol magic tag matching `kDisplayWireMagic`.
    uint32_t magic {{ kDisplayWireMagic }};
    /// @brief Protocol version matching `kDisplayProtocolVersion`.
    uint32_t version {{ kDisplayProtocolVersion }};
    /// @brief Reserved message flags word.
    uint32_t flags {{ 0U }};
    /// @brief Inline payload byte count bounded by `kDisplayMaxInlineBytes`.
    uint32_t payloadBytes {{ 0U }};
    /// @brief Operation code identifying the control request.
    uint64_t opcode {{ static_cast<uint64_t>(DisplayOp::CreateSurface) }};
    /// @brief Target capability object identifier.
    uint64_t objectId {{ 0ULL }};
}};

static_assert(sizeof(DisplayMessageHeader) == 32U, "DisplayMessageHeader must be 32 B");
"""


def _bindings_helpers(op_count: int, table_body: str) -> str:
    """Render EncodedHeader alias, opcode table, and validation lookup."""
    return f"""
/// @brief Fixed byte buffer holding one encoded message header.
/// @satisfies REQ-DS-004-03
using EncodedHeader = std::array<uint8_t, kDisplayMessageHeaderBytes>;

/// @brief Table of valid `DisplayOp` values generated from `idl/display.idl`.
inline constexpr std::array<uint64_t, {op_count}U> kKnownDisplayOps = {{
{table_body}
}};

/// @brief Return true when rawOpcode matches one defined `DisplayOp` enumerator.
/// @satisfies REQ-DS-004-03
/// @param rawOpcode Candidate 64-bit opcode value.
/// @return True when rawOpcode is valid.
[[nodiscard]] constexpr bool isKnownDisplayOp(uint64_t rawOpcode) noexcept
{{
    for (const uint64_t validOp : kKnownDisplayOps) {{
        if (rawOpcode == validOp) {{
            return true;
        }}
    }}
    return false;
}}
"""


def _bindings_endian_helpers() -> str:
    """Render little-endian 32-bit read and write helper functions."""
    return """
/// @brief Write one 32-bit value in little-endian byte order within bounds.
/// @satisfies REQ-DS-004-03
/// @param target Destination byte buffer.
/// @param offset Starting byte index.
/// @param value Source 32-bit unsigned value.
constexpr void writeLe32(EncodedHeader& target, size_t offset, uint32_t value) noexcept
{
    if ((offset + 4U) > kDisplayMessageHeaderBytes) {
        return;
    }
    target[offset + 0U] = static_cast<uint8_t>(value & 0xFFU);
    target[offset + 1U] = static_cast<uint8_t>((value >> 8U) & 0xFFU);
    target[offset + 2U] = static_cast<uint8_t>((value >> 16U) & 0xFFU);
    target[offset + 3U] = static_cast<uint8_t>((value >> 24U) & 0xFFU);
}

/// @brief Read one 32-bit value from little-endian byte order within bounds.
/// @satisfies REQ-DS-004-03
/// @param source Source byte buffer.
/// @param offset Starting byte index.
/// @return Decoded 32-bit unsigned value, or zero when out of bounds.
[[nodiscard]] constexpr uint32_t readLe32(const EncodedHeader& source, size_t offset) noexcept
{
    if ((offset + 4U) > kDisplayMessageHeaderBytes) {
        return 0U;
    }
    const uint32_t b0 = static_cast<uint32_t>(source[offset + 0U]);
    const uint32_t b1 = static_cast<uint32_t>(source[offset + 1U]) << 8U;
    const uint32_t b2 = static_cast<uint32_t>(source[offset + 2U]) << 16U;
    const uint32_t b3 = static_cast<uint32_t>(source[offset + 3U]) << 24U;
    return b0 | b1 | b2 | b3;
}
"""


def _bindings_encode() -> str:
    """Render encodeHeader function."""
    return """
/// @brief Serialise a validated message header into a 32 B wire buffer.
/// @satisfies REQ-DS-004-03
/// @param header Header record to encode.
/// @param outBuffer Destination byte array.
/// @return True when header fields pass validation and encoding succeeds.
[[nodiscard]] constexpr bool encodeHeader(const DisplayMessageHeader& header, EncodedHeader& outBuffer) noexcept
{
    if ((header.magic != kDisplayWireMagic) || (header.version != kDisplayProtocolVersion)) {
        return false;
    }
    if ((header.payloadBytes > kDisplayMaxInlineBytes) || (!isKnownDisplayOp(header.opcode))) {
        return false;
    }
    writeLe32(outBuffer, 0U, header.magic);
    writeLe32(outBuffer, 4U, header.version);
    writeLe32(outBuffer, 8U, header.flags);
    writeLe32(outBuffer, 12U, header.payloadBytes);
    writeLe32(outBuffer, 16U, static_cast<uint32_t>(header.opcode & 0xFFFFFFFFULL));
    writeLe32(outBuffer, 20U, static_cast<uint32_t>((header.opcode >> 32U) & 0xFFFFFFFFULL));
    writeLe32(outBuffer, 24U, static_cast<uint32_t>(header.objectId & 0xFFFFFFFFULL));
    writeLe32(outBuffer, 28U, static_cast<uint32_t>((header.objectId >> 32U) & 0xFFFFFFFFULL));
    return true;
}
"""


def _bindings_decode() -> str:
    """Render decodeHeader function."""
    return """
/// @brief Decode and validate a 32 B wire header buffer.
/// @satisfies REQ-DS-004-03
/// @param rawBuffer Source wire byte array.
/// @param outHeader Decoded header record written on success.
/// @return True when magic, version, opcode, and payload bounds pass validation.
[[nodiscard]] constexpr bool decodeHeader(const EncodedHeader& rawBuffer, DisplayMessageHeader& outHeader) noexcept
{
    const uint32_t magic        = readLe32(rawBuffer, 0U);
    const uint32_t version      = readLe32(rawBuffer, 4U);
    const uint32_t flags        = readLe32(rawBuffer, 8U);
    const uint32_t payloadBytes = readLe32(rawBuffer, 12U);
    const uint64_t opLo         = static_cast<uint64_t>(readLe32(rawBuffer, 16U));
    const uint64_t opHi         = static_cast<uint64_t>(readLe32(rawBuffer, 20U)) << 32U;
    const uint64_t objLo        = static_cast<uint64_t>(readLe32(rawBuffer, 24U));
    const uint64_t objHi        = static_cast<uint64_t>(readLe32(rawBuffer, 28U)) << 32U;
    const uint64_t opcode       = opLo | opHi;
    if ((magic != kDisplayWireMagic) || (version != kDisplayProtocolVersion)) {
        return false;
    }
    if ((payloadBytes > kDisplayMaxInlineBytes) || (!isKnownDisplayOp(opcode))) {
        return false;
    }
    outHeader.magic        = magic;
    outHeader.version      = version;
    outHeader.flags        = flags;
    outHeader.payloadBytes = payloadBytes;
    outHeader.opcode       = opcode;
    outHeader.objectId     = objLo | objHi;
    return true;
}

} // namespace dreadnought::proto
"""


def render_bindings(spec: IdlSpec) -> str:
    """Render include/dreadnought/proto/Bindings.hpp from parsed IDL metadata."""
    enum_body = _render_enum_entries(spec.opcodes)
    table_body = _render_opcode_table(spec.opcodes)
    return (
        _bindings_header_top(spec, enum_body)
        + _bindings_helpers(len(spec.opcodes), table_body)
        + _bindings_endian_helpers()
        + _bindings_encode()
        + _bindings_decode()
    )


def main() -> int:
    """Parse CLI mode and write or check generated C++23 protocol headers."""
    parser = argparse.ArgumentParser(description="Generate Dreadnought protocol headers from idl/display.idl.")
    parser.add_argument("--write", action="store_true", help="Write generated header files.")
    parser.add_argument("--check", action="store_true", help="Verify generated files match idl/display.idl.")
    args = parser.parse_args()
    root = pathlib.Path(__file__).resolve().parent.parent
    spec = parse_idl(root / "idl" / "display.idl")
    targets = {
        root / "include" / "dreadnought" / "proto" / "IdlSchema.hpp": _format_with_clang_format(
            render_idl_schema(spec), "include/dreadnought/proto/IdlSchema.hpp"
        ),
        root / "include" / "dreadnought" / "proto" / "Bindings.hpp": _format_with_clang_format(
            render_bindings(spec), "include/dreadnought/proto/Bindings.hpp"
        ),
    }
    if args.check:
        for path, expected in targets.items():
            if not path.is_file() or path.read_text(encoding="utf-8") != expected:
                print(f"[FAIL] Out-of-date generated file: {path}", file=sys.stderr)
                return 1
        print("[PASS] Generated protocol headers match idl/display.idl")
        return 0
    for path, content in targets.items():
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(content, encoding="utf-8")
        print(f"[WRITE] {path.relative_to(root)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
