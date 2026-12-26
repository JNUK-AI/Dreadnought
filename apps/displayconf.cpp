#include "dreadnought/conformance/ConformanceRunner.hpp"
#include "dreadnought_ipc.hpp"

#include <array>
#include <csignal>
#include <cstdint>
#include <cstring>
#include <fcntl.h>
#include <iostream>
#include <span>
#include <string>
#include <string_view>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

namespace {

std::string executableDir()
{
    std::array<char, 4096U> buf { };
    const ssize_t n = readlink("/proc/self/exe", buf.data(), buf.size() - 1U);
    if (n <= 0) {
        return ".";
    }
    std::string path(buf.data(), static_cast<size_t>(n));
    const size_t slash = path.find_last_of('/');
    return (slash == std::string::npos) ? "." : path.substr(0U, slash);
}

bool fileExecutable(const std::string& path) noexcept
{
    return access(path.c_str(), X_OK) == 0;
}

pid_t spawnProcess(const std::string& exe, const std::string& arg1, const std::string& arg2) noexcept
{
    const pid_t pid = fork();
    if (pid == 0) {
        char* const args[] = {
            const_cast<char*>(exe.c_str()),
            const_cast<char*>(arg1.c_str()),
            const_cast<char*>(arg2.c_str()),
            nullptr,
        };
        static_cast<void>(execv(exe.c_str(), args));
        _exit(127);
    }
    return pid;
}

pid_t spawnCtlStatus(const std::string& exe, const std::string& socketPath) noexcept
{
    const pid_t pid = fork();
    if (pid == 0) {
        const int devNull = open("/dev/null", O_WRONLY | O_CLOEXEC);
        if (devNull >= 0) {
            static_cast<void>(dup2(devNull, STDOUT_FILENO));
            static_cast<void>(close(devNull));
        }
        char* const args[] = {
            const_cast<char*>(exe.c_str()),
            const_cast<char*>("--socket"),
            const_cast<char*>(socketPath.c_str()),
            const_cast<char*>("status"),
            nullptr,
        };
        static_cast<void>(execv(exe.c_str(), args));
        _exit(127);
    }
    return pid;
}

bool waitExitZero(pid_t pid) noexcept
{
    int status = 0;
    if (waitpid(pid, &status, 0) != pid) {
        return false;
    }
    return WIFEXITED(status) && (WEXITSTATUS(status) == 0);
}

bool queryStatus(const std::string& sock, dreadnought::ipc::StatusPayload& outStatus) noexcept
{
    outStatus    = dreadnought::ipc::StatusPayload { };
    const int fd = dreadnought::ipc::connectUnixSocket(sock, 10U, 20000U);
    if (fd < 0) {
        return false;
    }
    dreadnought::proto::DisplayMessageHeader req { };
    req.opcode = static_cast<uint64_t>(dreadnought::proto::DisplayOp::QueryOutputs);
    dreadnought::proto::DisplayMessageHeader resp { };
    std::array<uint8_t, dreadnought::proto::kDisplayMaxInlineBytes> rxBuf { };
    size_t rxLen  = 0U;
    const bool ok = dreadnought::ipc::sendFrame(fd, req, std::span<const uint8_t> { })
        && dreadnought::ipc::recvFrame(fd, resp, rxBuf, rxLen) && (rxLen >= sizeof(outStatus));
    static_cast<void>(close(fd));
    if (ok) {
        std::memcpy(&outStatus, rxBuf.data(), sizeof(outStatus));
    }
    return ok;
}

bool waitForWmState(const std::string& sock, uint32_t expectedAttached, dreadnought::ipc::StatusPayload& outStatus)
{
    for (uint32_t i = 0U; i < 40U; ++i) {
        if (queryStatus(sock, outStatus) && (outStatus.wmAttached == expectedAttached)) {
            return true;
        }
        static_cast<void>(usleep(20000U));
    }
    return false;
}

bool sendShutdown(const std::string& sock) noexcept
{
    const int fd = dreadnought::ipc::connectUnixSocket(sock, 5U, 10000U);
    if (fd < 0) {
        return false;
    }
    dreadnought::proto::DisplayMessageHeader req { };
    req.opcode    = static_cast<uint64_t>(dreadnought::proto::DisplayOp::Shutdown);
    const bool ok = dreadnought::ipc::sendFrame(fd, req, std::span<const uint8_t> { });
    static_cast<void>(close(fd));
    return ok;
}

bool runLiveMultiProcessCheck(const std::string& externalSocket)
{
    if (!externalSocket.empty()) {
        dreadnought::ipc::StatusPayload status { };
        return queryStatus(externalSocket, status) && (status.connectedOutputs >= 1U);
    }

    const std::string dir     = executableDir();
    const std::string dispExe = dir + "/dreadnought-display";
    const std::string wmExe   = dir + "/dreadnought-wm";
    const std::string calExe  = dir + "/dreadnought-displaycal";
    const std::string ctlExe  = dir + "/dreadnoughtctl";
    if ((!fileExecutable(dispExe)) || (!fileExecutable(wmExe)) || (!fileExecutable(calExe))
        || (!fileExecutable(ctlExe))) {
        return false;
    }

    const std::string sock    = "/tmp/dreadnought-conf-" + std::to_string(getpid()) + ".sock";
    const std::string shmName = "/dreadnought-conf-" + std::to_string(getpid());
    const int shmFd           = shm_open(shmName.c_str(), O_CREAT | O_RDWR, 0600);
    if (shmFd < 0) {
        return false;
    }
    static_cast<void>(ftruncate(shmFd, 64));
    static_cast<void>(close(shmFd));

    const pid_t dispPid = spawnProcess(dispExe, "--socket", sock);
    if (dispPid <= 0) {
        static_cast<void>(shm_unlink(shmName.c_str()));
        return false;
    }

    bool ok = false;
    dreadnought::ipc::StatusPayload st { };
    if (waitForWmState(sock, 0U, st)) {
        const pid_t calPid = spawnProcess(calExe, "--socket", sock);
        const bool calOk   = (calPid > 0) && waitExitZero(calPid);
        const int clientFd = dreadnought::ipc::connectUnixSocket(sock, 10U, 20000U);
        bool surfOk        = false;
        uint64_t surfId    = 0ULL;
        if (clientFd >= 0) {
            dreadnought::proto::DisplayMessageHeader req { };
            req.opcode = static_cast<uint64_t>(dreadnought::proto::DisplayOp::CreateSurface);
            dreadnought::proto::DisplayMessageHeader resp { };
            std::array<uint8_t, dreadnought::proto::kDisplayMaxInlineBytes> rxBuf { };
            size_t rxLen = 0U;
            if (dreadnought::ipc::sendFrame(clientFd, req, std::span<const uint8_t> { })
                && dreadnought::ipc::recvFrame(clientFd, resp, rxBuf, rxLen) && (resp.objectId > 0ULL)) {
                surfId       = resp.objectId;
                req          = dreadnought::proto::DisplayMessageHeader { };
                req.opcode   = static_cast<uint64_t>(dreadnought::proto::DisplayOp::SubmitFrameBatch);
                req.objectId = surfId;
                const std::span<const uint8_t> nameBytes(
                    reinterpret_cast<const uint8_t*>(shmName.data()), shmName.size());
                surfOk = dreadnought::ipc::sendFrame(clientFd, req, nameBytes)
                    && dreadnought::ipc::recvFrame(clientFd, resp, rxBuf, rxLen) && (resp.objectId == 0ULL);
            }
        }
        const pid_t wm1Pid = spawnProcess(wmExe, "--socket", sock);
        const bool wm1Up   = (wm1Pid > 0) && waitForWmState(sock, 1U, st);
        if (wm1Pid > 0) {
            static_cast<void>(kill(wm1Pid, SIGKILL));
            int ignoreStatus = 0;
            static_cast<void>(waitpid(wm1Pid, &ignoreStatus, 0));
        }
        const bool survivedWmKill
            = waitForWmState(sock, 0U, st) && (st.activeSurfaces == 1U) && (st.calGeneration >= 2U);
        const pid_t wm2Pid = spawnProcess(wmExe, "--socket", sock);
        const bool wm2Up
            = (wm2Pid > 0) && waitForWmState(sock, 1U, st) && (st.snapshotVersion >= 1U) && (st.activeSurfaces == 1U);
        const pid_t ctlPid = spawnCtlStatus(ctlExe, sock);
        const bool ctlOk   = (ctlPid > 0) && waitExitZero(ctlPid);
        if (wm2Pid > 0) {
            static_cast<void>(kill(wm2Pid, SIGTERM));
            int ignoreStatus = 0;
            static_cast<void>(waitpid(wm2Pid, &ignoreStatus, 0));
        }
        if (clientFd >= 0) {
            static_cast<void>(close(clientFd));
        }
        ok = calOk && surfOk && wm1Up && survivedWmKill && wm2Up && ctlOk;
    }

    static_cast<void>(sendShutdown(sock));
    int dispStatus = 0;
    static_cast<void>(waitpid(dispPid, &dispStatus, 0));
    static_cast<void>(unlink(sock.c_str()));
    static_cast<void>(shm_unlink(shmName.c_str()));
    return ok;
}

} // namespace

int main(int argc, char** argv)
{
    const std::array<dreadnought::conformance::ConformanceCase, dreadnought::conformance::kConformanceCaseCount> cases
        = dreadnought::conformance::ConformanceRunner::defaultCases();
    std::string_view domainName { };
    std::string externalSocket { };
    bool wantList  = false;
    bool wantSuite = false;
    bool wantHelp  = (argc < 2);

    for (int i = 1; i < argc; ++i) {
        const std::string_view arg(argv[i]);
        if ((arg == "--help") || (arg == "-h")) {
            wantHelp = true;
        } else if (arg == "--list") {
            wantList = true;
        } else if (arg == "--suite") {
            wantSuite  = true;
            domainName = ((i + 1) < argc) ? std::string_view(argv[++i]) : std::string_view("all");
        } else if ((arg == "--socket") && ((i + 1) < argc)) {
            externalSocket = argv[++i];
        } else {
            std::cerr << "[ERROR] displayconf: unknown argument; run displayconf --help for usage\n";
            return 2;
        }
    }

    if (wantHelp) {
        std::cout << "Usage: displayconf <--list|--suite <domain>|--help> [--socket <path>]\n";
        return 0;
    }
    if (wantList) {
        for (size_t i = 0U; i < cases.size(); ++i) {
            std::cout << cases[i].caseId << ": " << cases[i].description << '\n';
        }
        return 0;
    }
    if (wantSuite) {
        dreadnought::conformance::ConformanceDomain domain { dreadnought::conformance::ConformanceDomain::All };
        if (!dreadnought::conformance::ConformanceRunner::parseDomainName(domainName, domain)) {
            std::cerr << "[ERROR] displayconf: unknown suite domain; run displayconf --help for usage\n";
            return 2;
        }
        dreadnought::conformance::ConformanceRunner runner { };
        const dreadnought::conformance::ConformanceReport report = runner.runCases(
            std::span<const dreadnought::conformance::ConformanceCase>(cases.data(), cases.size()), domain);
        if (!report.allPassed) {
            std::cerr << "[ERROR] displayconf: failed case " << report.firstFailedId << '\n';
            return 6;
        }
        if ((domain == dreadnought::conformance::ConformanceDomain::All)
            && (!runLiveMultiProcessCheck(externalSocket))) {
            std::cerr << "[ERROR] displayconf: live multi-process runtime conformance check failed\n";
            return 6;
        }
        std::cout << "[OK] displayconf: " << report.passedCases << '/' << report.totalCases
                  << " conformance cases passed\n";
        return 0;
    }

    std::cerr << "[ERROR] displayconf: unknown argument; run displayconf --help for usage\n";
    return 2;
}
