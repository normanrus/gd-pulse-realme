#include "SessionStorage.h"

#include <Geode/loader/Log.hpp>
#include <asp/fs/std.hpp>
#include <Geode/loader/Mod.hpp>

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <sstream>

using namespace geode::prelude;

namespace gdPulse {

SessionStorage& SessionStorage::get() {
    static SessionStorage inst;
    return inst;
}

std::filesystem::path SessionStorage::sessionsDir() const {
    auto dir = Mod::get()->getSaveDir().toStdPath().unwrapOrDefault() / "sessions";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    return dir;
}

// Aggregates are derived from samples — never stored separately,
// so we can never go out of sync with the raw data.
static void recompute(PulseSessionData& s) {
    s.bestPercent = 0;
    s.bpmOverallMax = -1;
    s.bpmSumAll = 0;
    s.bpmCountAll = 0;
    for (auto& a : s.attempts) {
        a.bpmMax = -1;
        a.bpmSum = 0;
        a.bpmCount = 0;
        for (auto& sm : a.samples) {
            if (sm.bpm <= 0) continue;
            if (sm.bpm > a.bpmMax) a.bpmMax = sm.bpm;
            a.bpmSum += sm.bpm;
            a.bpmCount += 1;
        }
        if (a.percent > s.bestPercent) s.bestPercent = a.percent;
        if (a.bpmMax > s.bpmOverallMax) s.bpmOverallMax = a.bpmMax;
        s.bpmSumAll += a.bpmSum;
        s.bpmCountAll += a.bpmCount;
    }
}

// Minimal JSON writer/reader for our own schema. No external deps.
static void wEsc(std::ostream& o, const std::string& s) {
    for (char c : s) {
        switch (c) {
            case '"': o << "\\\""; break;
            case '\\': o << "\\\\"; break;
            case '\n': o << "\\n"; break;
            case '\r': o << "\\r"; break;
            case '\t': o << "\\t"; break;
            default:
                if (static_cast<unsigned char>(c) < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", (int)(unsigned char)c);
                    o << buf;
                } else {
                    o << c;
                }
        }
    }
}

static void wSample(std::ostream& o, const PulseSample& s) {
    o << "{\"percent\":" << s.percent
      << ",\"bpm\":" << s.bpm
      << ",\"ts\":" << s.ts << "}";
}

static void wAttempt(std::ostream& o, const PulseAttempt& a) {
    o << "{\"percent\":" << a.percent
      << ",\"completed\":" << (a.completed ? "true" : "false")
      << ",\"died\":" << (a.died ? "true" : "false")
      << ",\"bpmMax\":" << a.bpmMax
      << ",\"bpmLast\":" << a.bpmLast
      << ",\"startedAt\":" << a.startedAt
      << ",\"endedAt\":" << a.endedAt
      << ",\"samples\":[";
    for (size_t i = 0; i < a.samples.size(); ++i) {
        if (i) o << ",";
        wSample(o, a.samples[i]);
    }
    o << "]}";
}

static void wSession(std::ostream& o, const PulseSessionData& s) {
    o << "{\"levelID\":" << s.levelID
      << ",\"levelName\":\"";
    wEsc(o, s.levelName);
    o << "\",\"startedAt\":" << s.startedAt
      << ",\"endedAt\":" << s.endedAt
      << ",\"bestPercent\":" << s.bestPercent
      << ",\"bpmOverallMax\":" << s.bpmOverallMax
      << ",\"attempts\":[";
    for (size_t i = 0; i < s.attempts.size(); ++i) {
        if (i) o << ",";
        wAttempt(o, s.attempts[i]);
    }
    o << "]}";
}

class JR {
public:
    explicit JR(const std::string& s) : m_s(s) {}

    bool parseSessions(std::vector<PulseSessionData>& out) {
        skipWs();
        if (!match('[')) return false;
        skipWs();
        while (!eof() && peek() != ']') {
            PulseSessionData s;
            if (!readSession(s)) return false;
            out.push_back(std::move(s));
            skipWs();
            if (!eof() && peek() == ',') { get(); skipWs(); }
        }
        return match(']');
    }

private:
    const std::string& m_s;
    size_t m_p = 0;

    bool eof() const { return m_p >= m_s.size(); }
    char peek() const { return m_s[m_p]; }
    char get() { return m_s[m_p++]; }

    void skipWs() {
        while (!eof()) {
            char c = peek();
            if (c == ' ' || c == '\n' || c == '\r' || c == '\t') ++m_p;
            else break;
        }
    }

    bool match(char c) {
        skipWs();
        if (eof() || peek() != c) return false;
        ++m_p;
        return true;
    }

    bool readStr(std::string& out) {
        if (!match('"')) return false;
        std::string r;
        while (!eof() && peek() != '"') {
            char c = get();
            if (c == '\\' && !eof()) {
                char e = get();
                switch (e) {
                    case '"': r += '"'; break;
                    case '\\': r += '\\'; break;
                    case 'n': r += '\n'; break;
                    case 'r': r += '\r'; break;
                    case 't': r += '\t'; break;
                    case 'u': m_p += 4; r += '?'; break;
                    default: r += e; break;
                }
            } else {
                r += c;
            }
        }
        return match('"') && (out = std::move(r), true);
    }

    bool readNum(double& out) {
        skipWs();
        size_t start = m_p;
        if (!eof() && (peek() == '-' || peek() == '+')) ++m_p;
        while (!eof()) {
            char c = peek();
            if ((c >= '0' && c <= '9') || c == '.' || c == 'e' || c == 'E' || c == '-' || c == '+') ++m_p;
            else break;
        }
        if (start == m_p) return false;
        try { out = std::stod(m_s.substr(start, m_p - start)); }
        catch (...) { return false; }
        return true;
    }

    bool readBool(bool& out) {
        if (m_p + 4 <= m_s.size() && m_s.compare(m_p, 4, "true") == 0) { m_p += 4; out = true; return true; }
        if (m_p + 5 <= m_s.size() && m_s.compare(m_p, 5, "false") == 0) { m_p += 5; out = false; return true; }
        return false;
    }

    bool readKey(std::string& k) { return readStr(k); }

    void skipValue() {
        skipWs();
        if (eof()) return;
        char c = peek();
        if (c == '"') { std::string tmp; readStr(tmp); return; }
        if (c == '{') { int d = 0; while (!eof()) { c = get(); if (c == '{') ++d; else if (c == '}') { --d; if (d == 0) return; } } return; }
        if (c == '[') { int d = 0; while (!eof()) { c = get(); if (c == '[') ++d; else if (c == ']') { --d; if (d == 0) return; } } return; }
        while (!eof() && peek() != ',' && peek() != '}' && peek() != ']') ++m_p;
    }

    bool readSample(PulseSample& s) {
        if (!match('{')) return false;
        skipWs();
        while (!eof() && peek() != '}') {
            std::string k;
            if (!readKey(k) || !match(':')) return false;
            double v = 0;
            if (!readNum(v)) return false;
            if (k == "percent") s.percent = (int)v;
            else if (k == "bpm") s.bpm = (int)v;
            else if (k == "ts") s.ts = (int64_t)v;
            skipWs();
            if (!eof() && peek() == ',') { get(); skipWs(); }
        }
        return match('}');
    }

    bool readAttempt(PulseAttempt& a) {
        if (!match('{')) return false;
        skipWs();
        while (!eof() && peek() != '}') {
            std::string k;
            if (!readKey(k) || !match(':')) return false;
            if (k == "samples") {
                if (!match('[')) return false;
                skipWs();
                while (!eof() && peek() != ']') {
                    PulseSample sm;
                    if (!readSample(sm)) return false;
                    a.samples.push_back(std::move(sm));
                    skipWs();
                    if (!eof() && peek() == ',') { get(); skipWs(); }
                }
                if (!match(']')) return false;
            } else if (k == "completed" || k == "died") {
                bool b = false;
                if (!readBool(b)) return false;
                if (k == "completed") a.completed = b;
                else a.died = b;
            } else {
                double v = 0;
                if (!readNum(v)) return false;
                if (k == "percent") a.percent = (int)v;
                else if (k == "bpmMax") a.bpmMax = (int)v;
                else if (k == "bpmLast") a.bpmLast = (int)v;
                else if (k == "startedAt") a.startedAt = (int64_t)v;
                else if (k == "endedAt") a.endedAt = (int64_t)v;
            }
            skipWs();
            if (!eof() && peek() == ',') { get(); skipWs(); }
        }
        return match('}');
    }

    bool readSession(PulseSessionData& s) {
        if (!match('{')) return false;
        skipWs();
        while (!eof() && peek() != '}') {
            std::string k;
            if (!readKey(k) || !match(':')) return false;
            if (k == "levelName") {
                if (!readStr(s.levelName)) return false;
            } else if (k == "attempts") {
                if (!match('[')) return false;
                skipWs();
                while (!eof() && peek() != ']') {
                    PulseAttempt a;
                    if (!readAttempt(a)) return false;
                    s.attempts.push_back(std::move(a));
                    skipWs();
                    if (!eof() && peek() == ',') { get(); skipWs(); }
                }
                if (!match(']')) return false;
            } else if (k == "levelID" || k == "startedAt" || k == "endedAt" ||
                       k == "bestPercent" || k == "bpmOverallMax") {
                double v = 0;
                if (!readNum(v)) return false;
                if (k == "levelID") s.levelID = (int)v;
                else if (k == "startedAt") s.startedAt = (int64_t)v;
                else if (k == "endedAt") s.endedAt = (int64_t)v;
                else if (k == "bestPercent") s.bestPercent = (int)v;
                else if (k == "bpmOverallMax") s.bpmOverallMax = (int)v;
            } else {
                skipValue();
            }
            skipWs();
            if (!eof() && peek() == ',') { get(); skipWs(); }
        }
        return match('}');
    }
};

bool SessionStorage::save(const PulseSessionData& s, int maxKeep) {
    PulseSessionData copy = s;
    recompute(copy);

    auto file = sessionsDir() / (std::to_string(copy.levelID) + ".json");

    std::vector<PulseSessionData> existing;
    {
        std::ifstream in(file);
        if (in.good()) {
            auto text = std::string(std::istreambuf_iterator<char>(in), {});
            if (!text.empty()) {
                JR r(text);
                if (!r.parseSessions(existing)) {
                    log::warn("[pulse] failed to parse session file, rewriting");
                    existing.clear();
                }
            }
        }
    }

    existing.push_back(std::move(copy));
    if (static_cast<int>(existing.size()) > maxKeep) {
        existing.erase(existing.begin(), existing.begin() + (existing.size() - maxKeep));
    }

    std::ofstream of(file, std::ios::trunc);
    if (!of.good()) return false;
    of << "[";
    for (size_t i = 0; i < existing.size(); ++i) {
        if (i) of << ",";
        wSession(of, existing[i]);
    }
    of << "]";
    return of.good();
}

std::vector<PulseSessionData> SessionStorage::loadForLevel(int levelID) const {
    std::vector<PulseSessionData> out;
    auto file = sessionsDir() / (std::to_string(levelID) + ".json");
    std::ifstream in(file);
    if (!in.good()) return out;
    auto text = std::string(std::istreambuf_iterator<char>(in), {});
    if (text.empty()) return out;
    JR r(text);
    std::vector<PulseSessionData> list;
    if (!r.parseSessions(list)) {
        log::warn("[pulse] failed to load sessions for level {}", levelID);
        return out;
    }
    std::reverse(list.begin(), list.end());
    for (auto& s : list) recompute(s);
    out = std::move(list);
    return out;
}

std::vector<PulseSessionData> SessionStorage::recent(int maxN) const {
    std::vector<PulseSessionData> all;
    auto dir = sessionsDir();
    std::error_code ec;
    for (auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        if (!entry.is_regular_file()) continue;
        if (entry.path().extension() != ".json") continue;
        std::ifstream in(entry.path());
        if (!in.good()) continue;
        auto text = std::string(std::istreambuf_iterator<char>(in), {});
        JR r(text);
        std::vector<PulseSessionData> list;
        if (r.parseSessions(list)) {
            for (auto& s : list) {
                recompute(s);
                all.push_back(std::move(s));
            }
        }
    }
    std::sort(all.begin(), all.end(), [](const PulseSessionData& a, const PulseSessionData& b) {
        return a.endedAt > b.endedAt;
    });
    if (static_cast<int>(all.size()) > maxN) all.resize(maxN);
    return all;
}

}  // namespace gdPulse
