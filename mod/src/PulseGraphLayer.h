#pragma once

#include "PulseSession.h"

#include <Geode/ui/Popup.hpp>

namespace gdPulse {

// Graph popup: X = percent (0..100), Y = bpm, one colored polyline per attempt.
class PulseGraphPopup : public geode::Popup {
public:
    static PulseGraphPopup* create(const PulseSessionData& s);

protected:
    bool init(const PulseSessionData& s);

private:
    void plot();

    PulseSessionData m_data;
};

}  // namespace gdPulse
