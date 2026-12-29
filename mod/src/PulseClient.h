#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>

namespace gdPulse {

struct PulseReading {
    int bpm = -1;          // -1 = no signal
    int64_t ts = 0;        // unix ms from companion
};

class PulseClient {
public:
    static PulseClient& get();

    // Starts the background connect/recv thread. Idempotent.
    void start();
    // Signals the background thread to stop and joins it.
    void stop();

    // Returns the latest known reading. Safe to call from any thread.
    PulseReading latest() const;

    // True iff the underlying TCP socket is currently connected.
    bool connected() const;

    // Set the TCP port (default 38217). Takes effect on next reconnect.
    void setPort(uint16_t p) { m_port.store(p, std::memory_order_relaxed); }

private:
    PulseClient() = default;
    ~PulseClient() { stop(); }
    PulseClient(const PulseClient&) = delete;
    PulseClient& operator=(const PulseClient&) = delete;

    void threadMain();
    bool connectOnce();
    void closeSocket();
    void applyReading(const PulseReading& r);

    std::thread m_thread;
    std::atomic<bool> m_running{false};
    std::atomic<bool> m_connected{false};
    std::atomic<uint16_t> m_port{38217};

    // -1 on Windows (winsock2 SOCKET is unsigned, but we use intptr_t for cross-platform).
    intptr_t m_socket = -1;

    mutable std::mutex m_stateMu;
    PulseReading m_latest{-1, 0};
};

}  // namespace gdPulse
