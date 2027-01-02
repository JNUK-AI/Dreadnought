#pragma once

#include "dreadnought/proto/Bindings.hpp"

#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <fcntl.h>
#include <span>
#include <string>
#include <string_view>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>

/// @brief POSIX `AF_UNIX` wire framing helpers for Dreadnought host runtime processes.
namespace dreadnought::ipc {

/// @brief Salt distinguishing window manager role badges from client badges.
inline constexpr uint64_t kWmRoleSalt = 0x574D000000000000ULL;

/// @brief Salt distinguishing calibration service role badges from client badges.
inline constexpr uint64_t kCalRoleSalt = 0x43414C0000000000ULL;

/// @brief Compact wire status payload returned by `QueryOutputs`.
struct StatusPayload {
    /// @brief Count of connected display outputs.
    uint32_t connectedOutputs { 0U };
    /// @brief Count of active surviving client surfaces.
    uint32_t activeSurfaces { 0U };
    /// @brief Non-zero when an authenticated window manager is attached.
    uint32_t wmAttached { 0U };
    /// @brief Active calibration table generation on output `1`.
    uint32_t calGeneration { 0U };
    /// @brief Latest committed monotonic window manager layout transaction serial.
    uint64_t lastTxSerial { 0ULL };
    /// @brief Latest adopted replacement window manager snapshot version.
    uint64_t snapshotVersion { 0ULL };
};

static_assert(sizeof(StatusPayload) <= proto::kDisplayMaxInlineBytes);

/// @brief Maximum surfaces carried in one live scene snapshot or layout update payload.
inline constexpr size_t kMaxWireSurfaces = 9U;

/// @brief Magic tag identifying structured `FrameSubmitPayload` messages.
inline constexpr uint32_t kFrameSubmitMagic = 0x46524D31U;

/// @brief Magic tag identifying structured `ConfigureReplyPayload` replies.
inline constexpr uint32_t kConfigureReplyMagic = 0x43464731U;

/// @brief Magic tag identifying structured `LayoutUpdatePayload` commits.
inline constexpr uint32_t kLayoutUpdateMagic = 0x4C415931U;

/// @brief Calibration preset bytes carried in `LoadCalibrationTable` inline payload.
inline constexpr uint8_t kCalPresetIdentity = 0U;
inline constexpr uint8_t kCalPresetWarm     = 12U;
inline constexpr uint8_t kCalPresetCool     = 200U;

/// @brief Host keyboard and pointer shortcut codes forwarded from display server to window manager.
namespace WmShortcutKey {
/// @brief No pending shortcut event.
inline constexpr uint32_t kKeyNone = 0U;
/// @brief Advance keyboard focus to the next surface on the active workspace.
inline constexpr uint32_t kKeyFocusNext = 1U;
/// @brief Move keyboard focus to the previous surface on the active workspace.
inline constexpr uint32_t kKeyFocusPrev = 2U;
/// @brief Toggle focused surface between tiled and floating layers.
inline constexpr uint32_t kKeyToggleFloat = 3U;
/// @brief Switch active workspace to workspace `1`.
inline constexpr uint32_t kKeyWorkspace1 = 4U;
/// @brief Switch active workspace to workspace `2`.
inline constexpr uint32_t kKeyWorkspace2 = 5U;
/// @brief Switch active workspace to workspace `3`.
inline constexpr uint32_t kKeyWorkspace3 = 6U;
/// @brief Toggle high-contrast zero-motion `SSD` theme.
inline constexpr uint32_t kKeyToggleHighContrast = 7U;
/// @brief Cycle active output calibration table preset.
inline constexpr uint32_t kKeyCycleCalibration = 8U;
/// @brief Move focused floating surface left.
inline constexpr uint32_t kKeyMoveLeft = 9U;
/// @brief Move focused floating surface right.
inline constexpr uint32_t kKeyMoveRight = 10U;
/// @brief Move focused floating surface up.
inline constexpr uint32_t kKeyMoveUp = 11U;
/// @brief Move focused floating surface down.
inline constexpr uint32_t kKeyMoveDown = 12U;
/// @brief Grow focused floating surface or expand tiled split ratio.
inline constexpr uint32_t kKeyResizeGrow = 13U;
/// @brief Shrink focused floating surface or narrow tiled split ratio.
inline constexpr uint32_t kKeyResizeShrink = 14U;
/// @brief Request closure of the currently focused surface.
inline constexpr uint32_t kKeyCloseFocused = 15U;
/// @brief Toggle tiled split orientation between vertical and horizontal.
inline constexpr uint32_t kKeyCycleSplitAxis = 16U;
/// @brief Base code for pointer-clicking a surface to focus it (`base + surfaceId`).
inline constexpr uint32_t kKeyFocusSurfaceBase = 100U;
/// @brief Base code for clicking a surface `SSD` close button (`base + surfaceId`).
inline constexpr uint32_t kKeyCloseSurfaceBase = 200U;
} // namespace WmShortcutKey

/// @brief Structured `SubmitFrameBatch` payload describing a client `POSIX` `SHM` buffer.
struct FrameSubmitPayload {
    /// @brief Must equal `kFrameSubmitMagic`.
    uint32_t magic { kFrameSubmitMagic };
    /// @brief Client pixel buffer width in pixels.
    uint32_t widthPx { 0U };
    /// @brief Client pixel buffer height in pixels.
    uint32_t heightPx { 0U };
    /// @brief Client pixel buffer row stride in pixels.
    uint32_t stridePixels { 0U };
    /// @brief Monotonic client frame counter.
    uint64_t frameSeq { 0ULL };
    /// @brief Null-terminated `POSIX` shared-memory object name starting with `'/'`.
    char shmName[64] { };
};

static_assert(sizeof(FrameSubmitPayload) <= proto::kDisplayMaxInlineBytes);

/// @brief Inline reply payload returned to clients on `SubmitFrameBatch`.
struct ConfigureReplyPayload {
    /// @brief Must equal `kConfigureReplyMagic`.
    uint32_t magic { kConfigureReplyMagic };
    /// @brief Window-manager-assigned logical width in pixels.
    uint32_t assignedWidthPx { 0U };
    /// @brief Window-manager-assigned logical height in pixels.
    uint32_t assignedHeightPx { 0U };
    /// @brief Non-zero when this surface holds active keyboard focus.
    uint32_t focused { 0U };
    /// @brief Currently displayed workspace identifier (`1..3`).
    uint32_t activeWorkspace { 1U };
    /// @brief Workspace identifier assigned to this surface.
    uint32_t ownWorkspace { 1U };
    /// @brief Non-zero when an authenticated window manager is currently attached.
    uint32_t wmAttached { 0U };
    /// @brief Active output calibration table generation.
    uint32_t calGeneration { 1U };
};

static_assert(sizeof(ConfigureReplyPayload) <= proto::kDisplayMaxInlineBytes);

/// @brief Compact wire geometry record for one active client surface (`24 B`).
struct SurfaceStateWire {
    /// @brief Non-zero surface identifier.
    uint32_t surfaceId { 0U };
    /// @brief Logical left coordinate in output pixels.
    int32_t x { 0 };
    /// @brief Logical top coordinate in output pixels.
    int32_t y { 0 };
    /// @brief Logical width in output pixels.
    uint32_t width { 0U };
    /// @brief Logical height in output pixels.
    uint32_t height { 0U };
    /// @brief Workspace identifier owning this surface (`1..3`).
    uint16_t workspaceId { 1U };
    /// @brief Non-zero when the surface floats above tiled splits.
    uint8_t floating { 0U };
    /// @brief Non-zero when the surface holds keyboard focus.
    uint8_t focused { 0U };
};

static_assert(sizeof(SurfaceStateWire) == 24U);

/// @brief Live scene snapshot returned by `DisplayOp::QuerySemanticTree` to the window manager.
struct SceneSnapshotPayload {
    /// @brief Primary output width in pixels.
    uint32_t outputWidthPx { 0U };
    /// @brief Primary output height in pixels.
    uint32_t outputHeightPx { 0U };
    /// @brief Currently focused surface identifier, or `0`.
    uint32_t focusedSurfaceId { 0U };
    /// @brief Currently displayed workspace identifier (`1..3`).
    uint32_t activeWorkspace { 1U };
    /// @brief Non-zero when high-contrast zero-motion theme is active.
    uint32_t highContrast { 0U };
    /// @brief Number of valid entries in `surfaces`.
    uint32_t surfaceCount { 0U };
    /// @brief Pending `WmShortcutKey` code forwarded from host input (`0` if none).
    uint32_t pendingKeyCode { 0U };
    /// @brief Monotonic server scene revision counter.
    uint32_t layoutRevision { 0U };
    /// @brief Active surfaces packed up to `kMaxWireSurfaces`.
    SurfaceStateWire surfaces[kMaxWireSurfaces] { };
};

static_assert(sizeof(SceneSnapshotPayload) <= proto::kDisplayMaxInlineBytes);

/// @brief Structured `CommitLayoutTransaction` payload sent by `dreadnought-wm`.
struct LayoutUpdatePayload {
    /// @brief Must equal `kLayoutUpdateMagic`.
    uint32_t magic { kLayoutUpdateMagic };
    /// @brief Requested focused surface identifier, or `0`.
    uint32_t focusedSurfaceId { 0U };
    /// @brief Active workspace identifier (`1..3`).
    uint32_t activeWorkspace { 1U };
    /// @brief Non-zero when high-contrast zero-motion theme should be active.
    uint32_t highContrast { 0U };
    /// @brief Number of valid entries in `surfaces`.
    uint32_t surfaceCount { 0U };
    /// @brief Optional surface identifier to close cleanly, or `0`.
    uint32_t closeSurfaceId { 0U };
    /// @brief Computed surface layout records packed up to `kMaxWireSurfaces`.
    SurfaceStateWire surfaces[kMaxWireSurfaces] { };
};

static_assert(sizeof(LayoutUpdatePayload) <= proto::kDisplayMaxInlineBytes);

/// @brief Kernel-authenticated peer credentials read via `SO_PEERCRED`.
struct PeerCred {
    /// @brief Peer process identifier.
    uint32_t pid { 0U };
    /// @brief Peer effective user identifier.
    uint32_t uid { 0U };
    /// @brief True when credentials were obtained from the kernel.
    bool valid { false };
};

/// @brief Read peer process and user credentials from a connected Unix socket.
/// @param fd Connected `AF_UNIX` socket descriptor.
/// @return Populated `PeerCred` with `valid == true` on success.
[[nodiscard]] inline PeerCred readPeerCred(int fd) noexcept
{
    struct ucred cred { };
    socklen_t len = sizeof(cred);
    if (getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &cred, &len) != 0) {
        return PeerCred { };
    }
    return PeerCred {
        static_cast<uint32_t>(cred.pid),
        static_cast<uint32_t>(cred.uid),
        true,
    };
}

/// @brief Derive a unique non-zero client badge from peer credentials.
/// @param cred Authenticated kernel peer credentials.
/// @return Deterministic non-zero client badge.
[[nodiscard]] inline uint64_t makeClientBadge(const PeerCred& cred) noexcept
{
    const uint64_t badge = (static_cast<uint64_t>(cred.uid) << 32U) | static_cast<uint64_t>(cred.pid) | 1ULL;
    return (badge == 0ULL) ? 1ULL : badge;
}

/// @brief Derive a restart-stable role badge for privileged helper daemons.
/// @param cred Authenticated kernel peer credentials.
/// @param roleSalt Distinct role namespace salt.
/// @return Deterministic non-zero role badge.
[[nodiscard]] inline uint64_t makeRoleBadge(const PeerCred& cred, uint64_t roleSalt) noexcept
{
    const uint64_t badge = roleSalt ^ (static_cast<uint64_t>(cred.uid) + 1ULL);
    return (badge == 0ULL) ? (roleSalt | 1ULL) : badge;
}

/// @brief Write all bytes to `fd`, retrying on `EINTR`.
/// @param fd Writable socket descriptor.
/// @param buf Source byte span.
/// @return True when every byte was sent.
[[nodiscard]] inline bool writeAll(int fd, std::span<const uint8_t> buf) noexcept
{
    size_t sent = 0U;
    while (sent < buf.size()) {
        const ssize_t n = send(fd, buf.data() + sent, buf.size() - sent, MSG_NOSIGNAL);
        if (n > 0) {
            sent += static_cast<size_t>(n);
            continue;
        }
        if ((n < 0) && (errno == EINTR)) {
            continue;
        }
        return false;
    }
    return true;
}

/// @brief Read exactly `buf.size()` bytes from `fd`, retrying on `EINTR`.
/// @param fd Readable socket descriptor.
/// @param buf Destination byte span.
/// @return True when every requested byte was received.
[[nodiscard]] inline bool readAll(int fd, std::span<uint8_t> buf) noexcept
{
    size_t got = 0U;
    while (got < buf.size()) {
        const ssize_t n = recv(fd, buf.data() + got, buf.size() - got, 0);
        if (n > 0) {
            got += static_cast<size_t>(n);
            continue;
        }
        if ((n < 0) && (errno == EINTR)) {
            continue;
        }
        return false;
    }
    return true;
}

/// @brief Encode and transmit one bounded `DisplayMessageHeader` plus inline payload.
/// @param fd Connected socket descriptor.
/// @param header Message header with `payloadBytes == payload.size()`.
/// @param payload Inline payload bytes bounded by `kDisplayMaxInlineBytes`.
/// @return True when the entire frame transmitted cleanly.
[[nodiscard]] inline bool sendFrame(
    int fd, proto::DisplayMessageHeader header, std::span<const uint8_t> payload) noexcept
{
    if (payload.size() > proto::kDisplayMaxInlineBytes) {
        return false;
    }
    header.magic        = proto::kDisplayWireMagic;
    header.version      = proto::kDisplayProtocolVersion;
    header.payloadBytes = static_cast<uint32_t>(payload.size());
    proto::EncodedHeader raw { };
    if (!proto::encodeHeader(header, raw)) {
        return false;
    }
    if (!writeAll(fd, std::span<const uint8_t>(raw.data(), raw.size()))) {
        return false;
    }
    if (!payload.empty()) {
        return writeAll(fd, payload);
    }
    return true;
}

/// @brief Receive and decode one bounded `DisplayMessageHeader` plus inline payload.
/// @param fd Connected socket descriptor.
/// @param outHeader Destination decoded header.
/// @param outPayload Destination inline payload storage.
/// @param outPayloadLen Number of valid payload bytes written into `outPayload`.
/// @return True when a valid frame was received.
[[nodiscard]] inline bool recvFrame(int fd, proto::DisplayMessageHeader& outHeader,
    std::array<uint8_t, proto::kDisplayMaxInlineBytes>& outPayload, size_t& outPayloadLen) noexcept
{
    outHeader     = proto::DisplayMessageHeader { };
    outPayloadLen = 0U;
    proto::EncodedHeader raw { };
    if (!readAll(fd, std::span<uint8_t>(raw.data(), raw.size()))) {
        return false;
    }
    if (!proto::decodeHeader(raw, outHeader)) {
        return false;
    }
    if (outHeader.payloadBytes > proto::kDisplayMaxInlineBytes) {
        return false;
    }
    if (outHeader.payloadBytes > 0U) {
        if (!readAll(fd, std::span<uint8_t>(outPayload.data(), outHeader.payloadBytes))) {
            return false;
        }
        outPayloadLen = static_cast<size_t>(outHeader.payloadBytes);
    }
    return true;
}

/// @brief Populate a `sockaddr_un` structure from `path`.
/// @param path Filesystem path for the Unix domain socket.
/// @param outAddr Destination address structure.
/// @return True when `path` fits inside `sun_path`.
[[nodiscard]] inline bool fillUnixAddr(std::string_view path, struct sockaddr_un& outAddr) noexcept
{
    outAddr = sockaddr_un { };
    if (path.empty() || (path.size() >= sizeof(outAddr.sun_path))) {
        return false;
    }
    outAddr.sun_family = AF_UNIX;
    std::memcpy(outAddr.sun_path, path.data(), path.size());
    outAddr.sun_path[path.size()] = '\0';
    return true;
}

/// @brief Validate a `POSIX` shared-memory object name against traversal and bad characters.
/// @param shmName Candidate `POSIX` shared-memory object name.
/// @return True when the name starts with `/` and contains safe path-component bytes.
[[nodiscard]] inline bool isValidShmName(std::string_view shmName) noexcept
{
    if ((shmName.size() < 2U) || (shmName.size() > 63U) || (shmName.front() != '/')) {
        return false;
    }
    for (size_t i = 1U; i < shmName.size(); ++i) {
        const char ch = shmName[i];
        const bool ok = ((ch >= 'A') && (ch <= 'Z')) || ((ch >= 'a') && (ch <= 'z')) || ((ch >= '0') && (ch <= '9'))
            || (ch == '-') || (ch == '_') || (ch == '.');
        if (!ok) {
            return false;
        }
    }
    return true;
}

/// @brief Apply bounded socket receive and send timeouts on a connected peer descriptor.
/// @param fd Connected `AF_UNIX` peer descriptor.
/// @param timeoutMs Timeout limit in milliseconds.
inline void configurePeerTimeouts(int fd, uint32_t timeoutMs) noexcept
{
    struct timeval tv { };
    tv.tv_sec  = static_cast<time_t>(timeoutMs / 1000U);
    tv.tv_usec = static_cast<suseconds_t>((timeoutMs % 1000U) * 1000U);
    static_cast<void>(setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv)));
    static_cast<void>(setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv)));
}

/// @brief Open a peer-owned regular `POSIX` shared-memory object verified to cover `minBytes`.
/// @param shmName Candidate shared-memory name validated with `isValidShmName`.
/// @param expectedUid Effective user identifier expected to own the object.
/// @param minBytes Minimum byte length required for safe mapping.
/// @return Read-only descriptor on success, or `-1` on validation failure.
[[nodiscard]] inline int openVerifiedReadOnlyShm(
    std::string_view shmName, uint32_t expectedUid, size_t minBytes) noexcept
{
    if (!isValidShmName(shmName)) {
        return -1;
    }
    const std::string nameStr(shmName);
    const int shmFd = shm_open(nameStr.c_str(), O_RDONLY | O_CLOEXEC, 0);
    if (shmFd < 0) {
        return -1;
    }
    struct stat st { };
    const bool validStat = (fstat(shmFd, &st) == 0) && S_ISREG(st.st_mode)
        && (static_cast<uint32_t>(st.st_uid) == expectedUid) && (st.st_size >= 0)
        && (static_cast<size_t>(st.st_size) >= minBytes);
    if (!validStat) {
        static_cast<void>(close(shmFd));
        return -1;
    }
    return shmFd;
}

/// @brief Bind and listen on an `AF_UNIX` stream socket at `path` with mode `0600`.
/// @param path Socket filesystem path (unlinked first if present).
/// @return Listening socket descriptor, or `-1` on error.
[[nodiscard]] inline int listenUnixSocket(std::string_view path) noexcept
{
    struct sockaddr_un addr { };
    if (!fillUnixAddr(path, addr)) {
        return -1;
    }
    const std::string pathStr(path);
    static_cast<void>(unlink(pathStr.c_str()));
    const int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) {
        return -1;
    }
    static_cast<void>(fchmod(fd, 0600));
    if (bind(fd, reinterpret_cast<const struct sockaddr*>(&addr), sizeof(addr)) != 0) {
        static_cast<void>(close(fd));
        return -1;
    }
    if (chmod(pathStr.c_str(), 0600) != 0) {
        static_cast<void>(close(fd));
        static_cast<void>(unlink(pathStr.c_str()));
        return -1;
    }
    if (listen(fd, 16) != 0) {
        static_cast<void>(close(fd));
        static_cast<void>(unlink(pathStr.c_str()));
        return -1;
    }
    return fd;
}

/// @brief Connect to an `AF_UNIX` stream socket with bounded retries.
/// @param path Target socket path.
/// @param maxAttempts Number of connection attempts before failing.
/// @param retrySleepUs Microseconds slept between failed attempts.
/// @return Connected socket descriptor, or `-1` on failure.
[[nodiscard]] inline int connectUnixSocket(
    std::string_view path, uint32_t maxAttempts = 1U, useconds_t retrySleepUs = 20000U) noexcept
{
    struct sockaddr_un addr { };
    if (!fillUnixAddr(path, addr)) {
        return -1;
    }
    for (uint32_t attempt = 0U; attempt < maxAttempts; ++attempt) {
        const int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
        if (fd < 0) {
            return -1;
        }
        if (connect(fd, reinterpret_cast<const struct sockaddr*>(&addr), sizeof(addr)) == 0) {
            return fd;
        }
        static_cast<void>(close(fd));
        if ((attempt + 1U) < maxAttempts) {
            static_cast<void>(usleep(retrySleepUs));
        }
    }
    return -1;
}

} // namespace dreadnought::ipc
