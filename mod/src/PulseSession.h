#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace gdPulse {

struct PulseSample {
    int percent = 0;       // 0..100
    int bpm = -1;          // -1 = no signal at that moment
    int64_t ts = 0;        // unix ms (from companion if available, else local)
};

struct PulseAttempt {
    int percent = 0;       // highest percent reached in this attempt
    int bpmMax = -1;
    long long bpmSum = 0;
    int bpmCount = 0;
    int bpmLast = -1;      // last known (or -1)
    bool completed = false;
    bool died = false;
    std::vector<PulseSample> samples;
    int64_t startedAt = 0; // local unix ms
    int64_t endedAt = 0;
};

struct PulseSessionData {
    int levelID = 0;
    std::string levelName;
    int64_t startedAt = 0;
    int64_t endedAt = 0;
    std::vector<PulseAttempt> attempts;

    // aggregates
    int bestPercent = 0;
    int bpmOverallMax = -1;
    long long bpmSumAll = 0;
    int bpmCountAll = 0;
};

// Process-wide session manager (singleton).
class PulseSession {
public:
    static PulseSession& get();

    // Called when entering a level. levelType: 0=Classic, 1=Platformer.
    void onLevelEnter(int levelID, const std::string& levelName, int levelType);
    // Called when leaving a level (to MenuLayer, PauseLayer → quit).
    void onLevelExit();
    // Called when an attempt begins (init play or retry).
    void onAttemptStart();
    // Called when an attempt ends (death or completion).
    // percent = current % reached (for death) or 100 (for completion).
    void onAttemptEnd(int percent, bool completed);
    // Called on every game tick — push the latest bpm at the current %.
    // bpm == -1 means "no signal" and is still recorded (so gaps show up
    // on the graph) but does not contribute to bpmMax/sum/count.
    void onTick(int currentPercent, int bpm);

    bool hasOpenSession() const { return m_hasOpen; }
    const PulseSessionData& current() const { return m_data; }

private:
    PulseSession() = default;

    bool m_hasOpen = false;
    PulseSessionData m_data;
    // lastPercent pushed to avoid duplicate sample spam
    int m_lastSamplePercent = -1;
};

}  // namespace gdPulse
