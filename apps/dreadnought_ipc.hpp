#pragma once

#include "dreadnought/proto/Bindings.hpp"

#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <string>
#include <string_view>
#include <sys/socket.h>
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

/// @brief Bind and listen on an `AF_UNIX` stream socket at `path`.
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
    if (bind(fd, reinterpret_cast<const struct sockaddr*>(&addr), sizeof(addr)) != 0) {
        static_cast<void>(close(fd));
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
