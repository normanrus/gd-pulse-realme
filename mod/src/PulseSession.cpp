#include "PulseSession.h"

#include <algorithm>
#include <chrono>

namespace gdPulse {

PulseSession& PulseSession::get() {
    static PulseSession inst;
    return inst;
}

static int64_t nowMs() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
}

void PulseSession::onLevelEnter(int levelID, const std::string& levelName, int /*levelType*/) {
    m_data = {};
    m_data.levelID = levelID;
    m_data.levelName = levelName;
    m_data.startedAt = nowMs();
    m_hasOpen = true;
    m_lastSamplePercent = -1;

    PulseAttempt a;
    a.startedAt = m_data.startedAt;
    m_data.attempts.push_back(a);
}

void PulseSession::onLevelExit() {
    if (!m_hasOpen) return;
    m_data.endedAt = nowMs();

    int bestP = 0;
    int maxB = -1;
    long long sumB = 0;
    int cntB = 0;
    for (auto& a : m_data.attempts) {
        bestP = std::max(bestP, a.percent);
        maxB = std::max(maxB, a.bpmMax);
        sumB += a.bpmSum;
        cntB += a.bpmCount;
    }
    m_data.bestPercent = bestP;
    m_data.bpmOverallMax = maxB;
    m_data.bpmSumAll = sumB;
    m_data.bpmCountAll = cntB;

    m_hasOpen = false;
    // Caller (PlayLayer::onExit / MenuLayer hook) is responsible for
    // handing the data over to SessionStorage::save(...).
}

void PulseSession::onAttemptStart() {
    if (!m_hasOpen) return;
    PulseAttempt a;
    a.startedAt = nowMs();
    m_data.attempts.push_back(a);
    m_lastSamplePercent = -1;
}

void PulseSession::onAttemptEnd(int percent, bool completed) {
    if (!m_hasOpen) return;
    if (m_data.attempts.empty()) return;
    auto& cur = m_data.attempts.back();
    cur.percent = std::clamp(percent, 0, 100);
    cur.completed = completed;
    cur.died = !completed;
    cur.endedAt = nowMs();
    m_lastSamplePercent = -1;
}

void PulseSession::onTick(int currentPercent, int bpm) {
    if (!m_hasOpen) return;
    if (m_data.attempts.empty()) return;

    int p = std::clamp(currentPercent, 0, 100);
    auto& cur = m_data.attempts.back();
    cur.percent = std::max(cur.percent, p);

    // Push at most one sample per integer percent step.
    if (p == m_lastSamplePercent) return;
    m_lastSamplePercent = p;

    PulseSample s;
    s.percent = p;
    s.bpm = bpm;
    s.ts = nowMs();
    cur.samples.push_back(s);

    cur.bpmLast = bpm;
    if (bpm > 0) {
        if (bpm > cur.bpmMax) cur.bpmMax = bpm;
        cur.bpmSum += bpm;
        cur.bpmCount += 1;
    }
}

}  // namespace gdPulse

