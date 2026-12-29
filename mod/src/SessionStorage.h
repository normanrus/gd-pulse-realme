#pragma once

#include "PulseSession.h"

#include <filesystem>
#include <optional>
#include <vector>

namespace gdPulse {

// Loads/saves per-level session histories. Sessions are capped to a max count.
class SessionStorage {
public:
    static SessionStorage& get();

    // Path: %LOCALAPPDATA%/GeometryDash/geode/mods/gd.pulse.realme/sessions/<levelID>.json
    std::filesystem::path sessionsDir() const;

    // Saves the given session as a new entry in the file for its levelID.
    // Keeps at most `maxKeep` entries (default 20).
    bool save(const PulseSessionData& s, int maxKeep = 20);

    // Loads all stored sessions for the levelID (newest first).
    std::vector<PulseSessionData> loadForLevel(int levelID) const;

    // Returns the N most recent sessions across all levels (newest first).
    std::vector<PulseSessionData> recent(int maxN = 50) const;

private:
    SessionStorage() = default;
};

}  // namespace gdPulse
