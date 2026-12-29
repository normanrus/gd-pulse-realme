#ifdef _WIN32
#    ifndef WIN32_LEAN_AND_MEAN
#        define WIN32_LEAN_AND_MEAN
#    endif
// Must precede any header that pulls in <windows.h>: winsock2.h defines
// _WINSOCKAPI_ so a later windows.h won't drag in the conflicting winsock 1.
#    include <winsock2.h>
#    include <ws2tcpip.h>
#endif

#include "PulseClient.h"

#include <Geode/loader/Log.hpp>
#include <cstring>
#include <sstream>

#ifdef GEODE_IS_WINDOWS
#    pragma comment(lib, "ws2_32.lib")
using SocketType = SOCKET;
static constexpr SocketType kInvalidSocket = INVALID_SOCKET;
static constexpr int kSocketError = SOCKET_ERROR;
using SockLenType = int;
#    define CLOSESOCK closesocket
#    define SOCKERR() (WSAGetLastError())
#else
#    include <arpa/inet.h>
#    include <fcntl.h>
#    include <netinet/in.h>
#    include <sys/socket.h>
#    include <unistd.h>
using SocketType = int;
static constexpr SocketType kInvalidSocket = -1;
static constexpr int kSocketError = -1;
using SockLenType = socklen_t;
#    define CLOSESOCK ::close
#    define SOCKERR() (errno)
#endif

namespace gdPulse {

PulseClient& PulseClient::get() {
    static PulseClient inst;
    return inst;
}

void PulseClient::start() {
    if (m_running.load()) return;
    m_running.store(true);
    m_thread = std::thread([this] { threadMain(); });
}

void PulseClient::stop() {
    if (!m_running.exchange(false)) return;
    closeSocket();
    if (m_thread.joinable()) m_thread.join();
}

void PulseClient::closeSocket() {
    if (m_socket != static_cast<intptr_t>(kInvalidSocket)) {
        CLOSESOCK((SocketType)m_socket);
        m_socket = static_cast<intptr_t>(kInvalidSocket);
    }
    m_connected.store(false, std::memory_order_relaxed);
}

bool PulseClient::connected() const {
    return m_connected.load(std::memory_order_acquire);
}

PulseReading PulseClient::latest() const {
    std::lock_guard<std::mutex> g(m_stateMu);
    return m_latest;
}

void PulseClient::applyReading(const PulseReading& r) {
    std::lock_guard<std::mutex> g(m_stateMu);
    m_latest = r;
    m_connected.store(true, std::memory_order_release);
}

bool PulseClient::connectOnce() {
#ifdef GEODE_IS_WINDOWS
    static bool wsaInited = false;
    if (!wsaInited) {
        WSADATA w;
        if (WSAStartup(MAKEWORD(2, 2), &w) != 0) return false;
        wsaInited = true;
    }
#endif

    SocketType s = ::socket(AF_INET, SOCK_STREAM, 0);
    if (s == kInvalidSocket) return false;

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(m_port.load(std::memory_order_relaxed));
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);  // 127.0.0.1 only

    // Short connect timeout so we retry quickly when companion is offline.
#ifdef GEODE_IS_WINDOWS
    u_long mode = 1;  // non-blocking
    ioctlsocket(s, FIONBIO, &mode);
#else
    int flags = fcntl(s, F_GETFL, 0);
    fcntl(s, F_SETFL, flags | O_NONBLOCK);
#endif

    int rc = ::connect(s, (sockaddr*)&addr, sizeof(addr));
#ifdef GEODE_IS_WINDOWS
    if (rc == kSocketError && SOCKERR() != WSAEWOULDBLOCK) {
        CLOSESOCK(s);
        return false;
    }
#else
    if (rc == -1 && errno != EINPROGRESS) {
        CLOSESOCK(s);
        return false;
    }
#endif

    // select() for write-readiness with 500ms cap
    fd_set wf;
    FD_ZERO(&wf);
    FD_SET(s, &wf);
    timeval tv{0, 500 * 1000};
    rc = select(static_cast<int>(s) + 1, nullptr, &wf, nullptr, &tv);
    if (rc <= 0) {
        CLOSESOCK(s);
        return false;
    }

    // Confirm the connection actually completed (no error pending)
    int so_err = 0;
    SockLenType len = sizeof(so_err);
    getsockopt(s, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&so_err), &len);
    if (so_err != 0) {
        CLOSESOCK(s);
        return false;
    }

    // Switch back to blocking for recv.
#ifdef GEODE_IS_WINDOWS
    mode = 0;
    ioctlsocket(s, FIONBIO, &mode);
#else
    fcntl(s, F_SETFL, flags);
#endif

    m_socket = (intptr_t)s;
    m_connected.store(true, std::memory_order_release);
    return true;
}

void PulseClient::threadMain() {
    using namespace std::chrono_literals;

    std::string lineBuf;
    lineBuf.reserve(128);

    auto backoff = 500ms;

    while (m_running.load(std::memory_order_acquire)) {
        if (m_socket == static_cast<intptr_t>(kInvalidSocket)) {
            if (!connectOnce()) {
                // mark as disconnected and clear stale reading
                m_connected.store(false, std::memory_order_release);
                {
                    std::lock_guard<std::mutex> g(m_stateMu);
                    m_latest = {-1, 0};
                }
                std::this_thread::sleep_for(backoff);
                if (backoff < 5s) backoff *= 2;
                continue;
            }
            backoff = 500ms;
            lineBuf.clear();
        }

        // recv up to 512 bytes per call (lines are tiny).
        char tmp[512];
        int n = static_cast<int>(::recv((SocketType)m_socket, tmp, sizeof(tmp), 0));
        if (n <= 0) {
            // disconnected
            closeSocket();
            continue;
        }

        for (int i = 0; i < n; ++i) {
            char c = tmp[i];
            if (c == '\n') {
                if (!lineBuf.empty()) {
                    // Parse: "bpm=78;ts=1700000000000"
                    PulseReading r{-1, 0};
                    auto semi = lineBuf.find(';');
                    std::string kv = lineBuf;
                    if (semi != std::string::npos) kv = lineBuf.substr(0, semi);
                    // bpm=
                    auto eq = kv.find('=');
                    if (eq != std::string::npos && kv.substr(0, eq) == "bpm") {
                        try {
                            r.bpm = std::stoi(kv.substr(eq + 1));
                        } catch (...) {
                            r.bpm = -1;
                        }
                    }
                    // ts=
                    if (semi != std::string::npos) {
                        std::string tsStr = lineBuf.substr(semi + 1);
                        auto eq2 = tsStr.find('=');
                        if (eq2 != std::string::npos && tsStr.substr(0, eq2) == "ts") {
                            try {
                                r.ts = std::stoll(tsStr.substr(eq2 + 1));
                            } catch (...) {
                                r.ts = 0;
                            }
                        }
                    }
                    if (r.bpm >= 20 && r.bpm <= 260) {
                        applyReading(r);
                    }
                }
                lineBuf.clear();
            } else if (c != '\r') {
                lineBuf.push_back(c);
                if (lineBuf.size() > 256) lineBuf.clear();  // garbage guard
            }
        }
    }

    closeSocket();
}

}  // namespace gdPulse
