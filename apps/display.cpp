#include "dreadnought/a11y/AccessibleTheme.hpp"
#include "dreadnought/calibrator/CalibrationAuthority.hpp"
#include "dreadnought/calibrator/CalibrationTableStore.hpp"
#include "dreadnought/calibrator/OutputCalibrationMap.hpp"
#include "dreadnought/compositor/SwapchainLease.hpp"
#include "dreadnought/driver/OutputRegistry.hpp"
#include "dreadnought/isolation/CapabilityDescriptor.hpp"
#include "dreadnought/isolation/SurfaceRegistry.hpp"
#include "dreadnought/proto/Bindings.hpp"
#include "dreadnought/proto/OutputGeometryWire.hpp"
#include "dreadnought/supervision/CalibrationRetentionGuard.hpp"
#include "dreadnought/supervision/OrphanTransactionCleaner.hpp"
#include "dreadnought/supervision/SessionSurvivalTable.hpp"
#include "dreadnought/supervision/WmSnapshotHandshake.hpp"
#include "dreadnought/wm/ConfigureNegotiator.hpp"
#include "dreadnought/wm/LayoutTransaction.hpp"
#include "dreadnought/wm/OutputLayoutGraph.hpp"
#include "dreadnought/wm/WmSessionAuthority.hpp"
#include "dreadnought_ipc.hpp"

#include <array>
#include <csignal>
#include <cstdint>
#include <cstring>
#include <fcntl.h>
#include <iostream>
#include <poll.h>
#include <span>
#include <string>
#include <string_view>
#include <sys/mman.h>
#include <unistd.h>
#include <vector>

namespace {

volatile sig_atomic_t g_stopRequested = 0;

void handleStopSignal(int) noexcept
{
    g_stopRequested = 1;
}

struct PeerState {
    int fd { -1 };
    dreadnought::ipc::PeerCred cred { };
    bool isWm { false };
    bool isCalibrator { false };
};

class DisplayServer final {
public:
    DisplayServer(uint64_t wmBadgeOverride, uint64_t calBadgeOverride) noexcept
        : m_wmBadgeOverride(wmBadgeOverride)
        , m_calBadgeOverride(calBadgeOverride)
        , m_wmAuth(wmBadgeOverride)
        , m_calAuth(calBadgeOverride)
    {
        const dreadnought::proto::OutputModeWire primary { 1U, 1920U, 1080U, 1920U * 4U, 60U, 1000U };
        static_cast<void>(m_outputs.connectOutput(primary));
        const std::array<dreadnought::wm::OutputPlacement, 1U> initialLayout { {
            dreadnought::wm::OutputPlacement { 1U, dreadnought::proto::PixelRect32 { 0, 0, 1920U, 1080U }, 1000U },
        } };
        static_cast<void>(m_layout.applyLayout(initialLayout));
        static_cast<void>(m_calMap.registerOutput(1U));
        static_cast<void>(m_calGuard.pinCommittedOutput(m_calMap, 1U));
    }

    [[nodiscard]] bool handleMessage(PeerState& peer, const dreadnought::proto::DisplayMessageHeader& req,
        const std::array<uint8_t, dreadnought::proto::kDisplayMaxInlineBytes>& payload, size_t payloadLen,
        bool& outShutdown) noexcept
    {
        outShutdown   = false;
        const auto op = static_cast<dreadnought::proto::DisplayOp>(req.opcode);
        switch (op) {
        case dreadnought::proto::DisplayOp::QueryOutputs:
            return replyStatus(peer.fd, req.opcode, 0ULL);
        case dreadnought::proto::DisplayOp::CreateSurface:
            return handleCreateSurface(peer, req.opcode);
        case dreadnought::proto::DisplayOp::DestroySurface:
            return handleDestroySurface(peer, req);
        case dreadnought::proto::DisplayOp::SubmitFrameBatch:
            return handleSubmitFrame(peer, req, payload, payloadLen);
        case dreadnought::proto::DisplayOp::AttachWindowManager:
            return handleAttachWm(peer, req.opcode);
        case dreadnought::proto::DisplayOp::AdoptWmSnapshot:
            return handleAdoptSnapshot(peer, req.opcode);
        case dreadnought::proto::DisplayOp::CommitLayoutTransaction:
            return handleCommitLayout(peer, req);
        case dreadnought::proto::DisplayOp::LoadCalibrationTable:
            return handleLoadCalibration(peer, req, payload, payloadLen);
        case dreadnought::proto::DisplayOp::Shutdown:
            outShutdown = true;
            return replyCode(peer.fd, req.opcode, 0ULL);
        default:
            return replyCode(peer.fd, req.opcode, 1ULL);
        }
    }

    void handlePeerDisconnect(const PeerState& peer) noexcept
    {
        if (peer.isWm) {
            static_cast<void>(dreadnought::supervision::preserveOnWmDisconnect(m_survival, m_wmAuth));
            static_cast<void>(
                dreadnought::supervision::reconcileAfterWmExit(m_cleaner, m_negotiator, m_focusRouter, m_survival));
            m_handshake.resetOnWmDisconnect();
            m_wmAttachedGen = 0ULL;
        }
        if (peer.isCalibrator) {
            static_cast<void>(dreadnought::supervision::retainOnCalibratorExit(m_calGuard, m_calMap));
        }
    }

private:
    [[nodiscard]] bool replyCode(int fd, uint64_t opcode, uint64_t objectId) noexcept
    {
        dreadnought::proto::DisplayMessageHeader reply { };
        reply.opcode   = opcode;
        reply.objectId = objectId;
        return dreadnought::ipc::sendFrame(fd, reply, std::span<const uint8_t> { });
    }

    [[nodiscard]] bool replyStatus(int fd, uint64_t opcode, uint64_t objectId) noexcept
    {
        dreadnought::calibrator::CalibrationSnapshot calSnap { };
        static_cast<void>(dreadnought::calibrator::lookupOutputTable(m_calMap, 1U, calSnap));
        const dreadnought::ipc::StatusPayload status {
            static_cast<uint32_t>(m_outputs.connectedCount()),
            static_cast<uint32_t>(m_survival.activeCount()),
            (m_wmAuth.sessionState() == dreadnought::wm::WmSessionState::Attached) ? 1U : 0U,
            static_cast<uint32_t>(calSnap.generation),
            m_txQueue.lastCommittedSerial(),
            m_handshake.adoptedVersion(),
        };
        std::array<uint8_t, sizeof(status)> bytes { };
        std::memcpy(bytes.data(), &status, sizeof(status));
        dreadnought::proto::DisplayMessageHeader reply { };
        reply.opcode   = opcode;
        reply.objectId = objectId;
        return dreadnought::ipc::sendFrame(fd, reply, std::span<const uint8_t>(bytes.data(), bytes.size()));
    }

    [[nodiscard]] uint64_t resolveWmBadge(const dreadnought::ipc::PeerCred& cred) noexcept
    {
        if (m_wmBadgeOverride != 0ULL) {
            return m_wmBadgeOverride;
        }
        const uint64_t derived = dreadnought::ipc::makeRoleBadge(cred, dreadnought::ipc::kWmRoleSalt);
        if (m_wmAuth.expectedBadge() == 0ULL) {
            m_wmAuth = dreadnought::wm::WmSessionAuthority { derived };
        }
        return derived;
    }

    [[nodiscard]] uint64_t resolveCalBadge(const dreadnought::ipc::PeerCred& cred) noexcept
    {
        if (m_calBadgeOverride != 0ULL) {
            return m_calBadgeOverride;
        }
        const uint64_t derived = dreadnought::ipc::makeRoleBadge(cred, dreadnought::ipc::kCalRoleSalt);
        if (m_calAuth.calibratorBadge() == 0ULL) {
            m_calAuth = dreadnought::calibrator::CalibrationAuthority { derived };
        }
        return derived;
    }

    [[nodiscard]] bool handleCreateSurface(const PeerState& peer, uint64_t opcode) noexcept
    {
        const uint64_t badge = dreadnought::ipc::makeClientBadge(peer.cred);
        dreadnought::isolation::CapabilityDescriptor desc { };
        if (m_surfaces.createSurface(badge, dreadnought::isolation::kAllRightsMask, desc)
            != dreadnought::isolation::AccessResult::Ok) {
            return replyCode(peer.fd, opcode, 0ULL);
        }
        const uint32_t surfId = desc.slotIndex + 1U;
        const bool leaseOk    = (m_leases.registerBuffer(surfId) == dreadnought::compositor::LeaseResult::Ok);
        const bool negOk      = m_negotiator.registerSurface(surfId, 640U, 480U);
        const dreadnought::supervision::SurvivingSurfaceRecord rec {
            surfId,
            desc,
            surfId,
            surfId,
            dreadnought::proto::PixelRect32 { 0, 0, 640U, 480U },
            1ULL,
            1U,
            1U,
            false,
            true,
        };
        if ((!leaseOk) || (!negOk) || (!m_survival.recordClientSurface(rec))) {
            return replyCode(peer.fd, opcode, 0ULL);
        }
        return replyCode(peer.fd, opcode, static_cast<uint64_t>(surfId));
    }

    [[nodiscard]] bool handleDestroySurface(
        const PeerState& peer, const dreadnought::proto::DisplayMessageHeader& req) noexcept
    {
        const uint32_t surfId = static_cast<uint32_t>(req.objectId);
        const uint64_t badge  = dreadnought::ipc::makeClientBadge(peer.cred);
        dreadnought::supervision::SurvivingSurfaceRecord rec { };
        if ((!m_survival.findSurface(surfId, rec)) || (rec.capability.ownerBadge != badge)) {
            return replyCode(peer.fd, req.opcode, 1ULL);
        }
        static_cast<void>(m_surfaces.destroySurface(rec.capability, badge));
        static_cast<void>(m_survival.removeClientSurface(surfId));
        static_cast<void>(m_negotiator.unregisterSurface(surfId));
        static_cast<void>(m_leases.unregisterBuffer(surfId));
        return replyCode(peer.fd, req.opcode, 0ULL);
    }

    [[nodiscard]] bool handleSubmitFrame(const PeerState& peer, const dreadnought::proto::DisplayMessageHeader& req,
        const std::array<uint8_t, dreadnought::proto::kDisplayMaxInlineBytes>& payload, size_t payloadLen) noexcept
    {
        const uint32_t surfId = static_cast<uint32_t>(req.objectId);
        const uint64_t badge  = dreadnought::ipc::makeClientBadge(peer.cred);
        dreadnought::supervision::SurvivingSurfaceRecord rec { };
        if ((!m_survival.findSurface(surfId, rec)) || (rec.capability.ownerBadge != badge)) {
            return replyCode(peer.fd, req.opcode, 1ULL);
        }
        if (payloadLen > 0U) {
            std::string shmName(reinterpret_cast<const char*>(payload.data()), payloadLen);
            if (!shmName.empty() && (shmName.front() == '/')) {
                const int shmFd = shm_open(shmName.c_str(), O_RDONLY, 0);
                if (shmFd < 0) {
                    return replyCode(peer.fd, req.opcode, 1ULL);
                }
                void* mapped = mmap(nullptr, 64U, PROT_READ, MAP_SHARED, shmFd, 0);
                static_cast<void>(close(shmFd));
                if (mapped == MAP_FAILED) {
                    return replyCode(peer.fd, req.opcode, 1ULL);
                }
                static_cast<void>(munmap(mapped, 64U));
            }
        }
        return replyCode(peer.fd, req.opcode, 0ULL);
    }

    [[nodiscard]] bool handleAttachWm(PeerState& peer, uint64_t opcode) noexcept
    {
        const uint64_t wmBadge = resolveWmBadge(peer.cred);
        const uint64_t nextGen = ++m_wmGenCounter;
        const auto wmCap       = dreadnought::isolation::mintDescriptor(1U, nextGen, wmBadge,
            dreadnought::isolation::kRightRead | dreadnought::isolation::kRightWrite
                | dreadnought::isolation::kRightManage,
            dreadnought::isolation::ObjectKind::WindowManager);
        if (dreadnought::wm::attachWmSession(m_wmAuth, wmBadge, wmCap) != dreadnought::wm::WmAttachResult::Ok) {
            return replyCode(peer.fd, opcode, 1ULL);
        }
        peer.isWm       = true;
        m_wmAttachedGen = nextGen;
        return replyCode(peer.fd, opcode, nextGen);
    }

    [[nodiscard]] bool handleAdoptSnapshot(const PeerState& peer, uint64_t opcode) noexcept
    {
        if (!peer.isWm) {
            return replyCode(peer.fd, opcode, 1ULL);
        }
        const uint64_t wmBadge = m_wmAuth.expectedBadge();
        dreadnought::supervision::SessionSnapshot snap { };
        const dreadnought::supervision::SnapshotAuthContext auth { wmBadge, m_wmAttachedGen,
            m_focusRouter.focusedSurface() };
        const dreadnought::supervision::SnapshotWorldView world { &m_layout, &m_survival };
        if (!dreadnought::supervision::beginSnapshot(m_handshake, m_wmAuth, auth, world, snap)) {
            return replyCode(peer.fd, opcode, 1ULL);
        }
        if (!dreadnought::supervision::commitAdoption(
                m_handshake, m_wmAuth, wmBadge, m_wmAttachedGen, snap.snapshotVersion)) {
            return replyCode(peer.fd, opcode, 1ULL);
        }
        return replyStatus(peer.fd, opcode, snap.snapshotVersion);
    }

    [[nodiscard]] bool handleCommitLayout(
        const PeerState& peer, const dreadnought::proto::DisplayMessageHeader& req) noexcept
    {
        if (!peer.isWm) {
            return replyCode(peer.fd, req.opcode, 1ULL);
        }
        dreadnought::wm::LayoutTransaction tx { };
        if (!m_txQueue.beginTransaction(req.objectId, tx)) {
            return replyCode(peer.fd, req.opcode, 1ULL);
        }
        const uint32_t targetSurface = (m_survival.activeCount() > 0U) ? 1U : 1U;
        if (!dreadnought::wm::LayoutTransactionQueue::appendOp(tx,
                dreadnought::wm::LayoutOp { dreadnought::wm::LayoutOpKind::SetFocus, targetSurface, 1U,
                    dreadnought::proto::PixelRect32 { } })) {
            return replyCode(peer.fd, req.opcode, 1ULL);
        }
        const bool ok = m_txQueue.commitTransaction(m_wmAuth, m_wmAuth.expectedBadge(), m_wmAttachedGen, tx);
        return replyCode(peer.fd, req.opcode, ok ? 0ULL : 1ULL);
    }

    [[nodiscard]] bool handleLoadCalibration(PeerState& peer, const dreadnought::proto::DisplayMessageHeader& req,
        const std::array<uint8_t, dreadnought::proto::kDisplayMaxInlineBytes>& payload, size_t payloadLen) noexcept
    {
        const uint64_t calBadge = resolveCalBadge(peer.cred);
        const uint32_t outId    = (req.objectId == 0ULL) ? 1U : static_cast<uint32_t>(req.objectId);
        const auto calCap       = dreadnought::isolation::mintDescriptor(2U, 1ULL, calBadge,
            dreadnought::isolation::kRightRead | dreadnought::isolation::kRightWrite
                | dreadnought::isolation::kRightManage,
            dreadnought::isolation::ObjectKind::Calibrator);
        const dreadnought::calibrator::CalibratorCredentials creds { calBadge, calCap };
        dreadnought::colour::CalibrationLut lut = dreadnought::calibrator::makeIdentityTable();
        const uint8_t boost                     = (payloadLen >= 1U) ? payload[0] : 8U;
        for (size_t i = 0U; i < lut.vcgtRed.size(); ++i) {
            const uint32_t v = static_cast<uint32_t>(i) + static_cast<uint32_t>(boost);
            lut.vcgtRed[i]   = (v > 255U) ? 255U : static_cast<uint8_t>(v);
        }
        if (!dreadnought::calibrator::bindOutputTable(m_calMap, outId, m_calAuth, creds, lut)) {
            return replyCode(peer.fd, req.opcode, 0ULL);
        }
        peer.isCalibrator = true;
        static_cast<void>(m_calGuard.pinCommittedOutput(m_calMap, outId));
        dreadnought::calibrator::CalibrationSnapshot snap { };
        static_cast<void>(dreadnought::calibrator::lookupOutputTable(m_calMap, outId, snap));
        return replyCode(peer.fd, req.opcode, snap.generation);
    }

    uint64_t m_wmBadgeOverride { 0ULL };
    uint64_t m_calBadgeOverride { 0ULL };
    uint64_t m_wmGenCounter { 0ULL };
    uint64_t m_wmAttachedGen { 0ULL };
    dreadnought::driver::OutputRegistry m_outputs { };
    dreadnought::isolation::SurfaceRegistry m_surfaces { };
    dreadnought::isolation::InputFocusRouter m_focusRouter { };
    dreadnought::compositor::SwapchainLeaseTable m_leases { };
    dreadnought::wm::OutputLayoutGraph m_layout { };
    dreadnought::wm::ConfigureNegotiator m_negotiator { };
    dreadnought::wm::WmSessionAuthority m_wmAuth { };
    dreadnought::wm::LayoutTransactionQueue m_txQueue { };
    dreadnought::calibrator::CalibrationAuthority m_calAuth { };
    dreadnought::calibrator::OutputCalibrationMap m_calMap { };
    dreadnought::supervision::CalibrationRetentionGuard m_calGuard { };
    dreadnought::supervision::SessionSurvivalTable m_survival { };
    dreadnought::supervision::OrphanTransactionCleaner m_cleaner { };
    dreadnought::supervision::WmSnapshotHandshake m_handshake { };
    dreadnought::a11y::AccessibleTheme m_theme { };
};

bool parseU64(std::string_view text, uint64_t& outVal) noexcept
{
    if (text.empty()) {
        return false;
    }
    uint64_t acc = 0ULL;
    for (size_t i = 0U; i < text.size(); ++i) {
        const char ch = text[i];
        if ((ch < '0') || (ch > '9')) {
            return false;
        }
        acc = (acc * 10ULL) + static_cast<uint64_t>(ch - '0');
    }
    outVal = acc;
    return true;
}

} // namespace

int main(int argc, char** argv)
{
    std::string socketPath { };
    uint64_t wmBadge  = 0ULL;
    uint64_t calBadge = 0ULL;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg(argv[i]);
        if ((arg == "--help") || (arg == "-h")) {
            std::cout << "Usage: dreadnought-display --socket <path> [--wm-badge <id>] [--cal-badge <id>]\n";
            return 0;
        }
        if ((arg == "--socket") && ((i + 1) < argc)) {
            socketPath = argv[++i];
        } else if ((arg == "--wm-badge") && ((i + 1) < argc) && parseU64(argv[i + 1], wmBadge)) {
            ++i;
        } else if ((arg == "--cal-badge") && ((i + 1) < argc) && parseU64(argv[i + 1], calBadge)) {
            ++i;
        } else {
            std::cerr << "[ERROR] dreadnought-display: invalid argument\n";
            return 2;
        }
    }
    if (socketPath.empty()) {
        std::cerr << "[ERROR] dreadnought-display: --socket is required\n";
        return 2;
    }

    static_cast<void>(std::signal(SIGINT, handleStopSignal));
    static_cast<void>(std::signal(SIGTERM, handleStopSignal));

    const int listenFd = dreadnought::ipc::listenUnixSocket(socketPath);
    if (listenFd < 0) {
        std::cerr << "[ERROR] dreadnought-display: failed to listen on " << socketPath << '\n';
        return 5;
    }

    DisplayServer server(wmBadge, calBadge);
    std::vector<PeerState> peers { };
    bool shutdownRequested = false;

    while ((g_stopRequested == 0) && (!shutdownRequested)) {
        std::vector<pollfd> fds { };
        fds.push_back(pollfd { listenFd, POLLIN, 0 });
        for (const auto& peer : peers) {
            fds.push_back(pollfd { peer.fd, POLLIN, 0 });
        }
        const int ready = poll(fds.data(), static_cast<nfds_t>(fds.size()), 100);
        if (ready <= 0) {
            continue;
        }
        if ((fds[0].revents & POLLIN) != 0) {
            const int clientFd = accept(listenFd, nullptr, nullptr);
            if (clientFd >= 0) {
                peers.push_back(PeerState { clientFd, dreadnought::ipc::readPeerCred(clientFd), false, false });
            }
        }
        for (size_t i = peers.size(); i > 0U; --i) {
            const size_t idx = i - 1U;
            if ((fds[idx + 1U].revents & (POLLIN | POLLHUP | POLLERR)) == 0) {
                continue;
            }
            dreadnought::proto::DisplayMessageHeader req { };
            std::array<uint8_t, dreadnought::proto::kDisplayMaxInlineBytes> payload { };
            size_t payloadLen = 0U;
            const bool got    = dreadnought::ipc::recvFrame(peers[idx].fd, req, payload, payloadLen);
            if ((!got) || (!server.handleMessage(peers[idx], req, payload, payloadLen, shutdownRequested))) {
                server.handlePeerDisconnect(peers[idx]);
                static_cast<void>(close(peers[idx].fd));
                peers.erase(peers.begin() + static_cast<std::ptrdiff_t>(idx));
            }
        }
    }

    for (const auto& peer : peers) {
        static_cast<void>(close(peer.fd));
    }
    static_cast<void>(close(listenFd));
    static_cast<void>(unlink(socketPath.c_str()));
    return 0;
}
