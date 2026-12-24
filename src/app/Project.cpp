#include "app/Project.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>

namespace monad {

namespace {
constexpr int kVersion = 1;

// In the order of EngineId. Files use names, so the numbers may change.
constexpr const char* kEngineKeys[] = {"daisy", "plaits", "drum", "dx7", "sampler", "soundfont"};
static_assert(sizeof kEngineKeys / sizeof kEngineKeys[0] == size_t(kNumEngines), "name the new engine here");

template <typename... Args>
void Line(std::string& out, const char* format, Args... args) {
    char line[320];
    std::snprintf(line, sizeof line, format, args...);
    out += line;
    out += '\n';
}

template <size_t N>
std::string Numbers(const float (&values)[N]) {
    std::string out;
    for (float v : values) {
        char number[32];
        std::snprintf(number, sizeof number, " %.9g", double(v));
        out += number;
    }
    return out;
}

// Takes one line apart. After the first bad value every call fails.
class Fields {
public:
    explicit Fields(const std::string& line) : at_(line.c_str()) {}

    std::string Word() {
        while (*at_ == ' ') ++at_;
        const char* start = at_;
        while (*at_ && *at_ != ' ') ++at_;
        return std::string(start, at_);
    }
    std::string Rest() {
        if (*at_ == ' ') ++at_;
        return at_;
    }
    template <typename T>
    void Int(T& value, int lowest, int highest) {
        char* end = nullptr;
        const long v = std::strtol(at_, &end, 10);
        if (end == at_ || v < lowest || v > highest) {
            ok_ = false;
            return;
        }
        at_ = end;
        value = T(v);
    }
    int Index(int count) {  // files count from 1
        int v = 1;
        Int(v, 1, count);
        return v - 1;
    }
    void Float(float& value, float lowest, float highest) {
        char* end = nullptr;
        const float v = std::strtof(at_, &end);
        if (end == at_ || !(v >= lowest && v <= highest)) {
            ok_ = false;
            return;
        }
        at_ = end;
        value = v;
    }
    void Fail() { ok_ = false; }
    bool Ok() const { return ok_; }

private:
    const char* at_;
    bool ok_ = true;
};

bool IsDefault(const SeqStep& s) {
    const SeqStep d;
    return s.note == d.note && s.velocity == d.velocity && s.prob == d.prob && s.gate == d.gate &&
           s.condA == d.condA && s.condB == d.condB && s.ratchet == d.ratchet &&
           (!s.active || LockCount(s) == 0) && s.active == d.active;
}

// The step line has room for one lock, from before there were four. Then only notes could have one.
StepLock LockInStepLine(const SeqStep& s) {
    if (s.active)
        for (const StepLock& lock : s.locks)
            if (lock.slot >= 0 && lock.slot < kNumParams) return lock;
    return {};
}

int HexDigit(char c) {
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}

void ReadPatch(const std::string& hex, ProjectTrack& track, Fields& f) {
    if (hex.size() != size_t(kDx7PatchBytes) * 2) return f.Fail();
    for (size_t i = 0; i < size_t(kDx7PatchBytes); ++i) {
        const int high = HexDigit(hex[2 * i]), low = HexDigit(hex[2 * i + 1]);
        if (high < 0 || low < 0) return f.Fail();
        track.patch.bytes[i] = uint8_t(high << 4 | low);
    }
    LimitDx7Patch(track.patch);
    track.hasPatch = true;
}

void ReadLine(const std::string& key, Fields& f, ProjectData& p) {
    if (key == "bpm") {
        f.Float(p.bpm, kSeqMinBpm, kSeqMaxBpm);
    } else if (key == "swing") {
        f.Float(p.swing, 0.0f, kSeqMaxSwing);
    } else if (key == "repeat") {
        f.Int(p.repeatRate, 0, int(RepeatRate::Count) - 1);
        f.Float(p.repeatGate, 0.0f, 1.0f);
        f.Float(p.repeatVelocity, 0.0f, 1.0f);
    } else if (key == "key") {
        f.Int(p.brain.root, 0, 11);
        f.Int(p.brain.scale, 0, int(ScaleId::Count) - 1);
        f.Int(p.brain.chord, 0, int(ChordType::Count) - 1);
        f.Int(p.brain.followMask, 0, 255);
    } else if (key == "muted") {
        f.Int(p.muted, 0, 255);
    } else if (key == "song") {
        p.activeScene = uint8_t(f.Index(kNumScenes));
        f.Int(p.quantize, 0, int(QuantizeMode::Count) - 1);
        f.Int(p.songChain, 0, 1);
    } else if (key == "scene") {
        SceneSlot& scene = p.scenes[f.Index(kNumScenes)];
        f.Int(scene.mutedMask, 0, 255);
        f.Int(scene.bars, 1, 255);
        f.Int(scene.inChain, 0, 1);
        for (uint8_t& pattern : scene.patternIdx) pattern = uint8_t(f.Index(kPatternSlots));
    } else if (key == "track") {
        ProjectTrack& track = p.tracks[f.Index(kNumTracks)];
        const std::string engine = f.Word();
        int found = -1;
        for (int i = 0; i < kNumEngines; ++i)
            if (engine == kEngineKeys[i]) found = i;
        if (found < 0) return f.Fail();
        track.engine = EngineId(found);
        track.activePattern = uint8_t(f.Index(kPatternSlots));
        for (float& v : track.params) f.Float(v, 0.0f, 1.0f);
    } else if (key == "mix") {
        ProjectTrack& track = p.tracks[f.Index(kNumTracks)];
        f.Float(track.level, 0.0f, 1.0f);
        f.Float(track.pan, 0.0f, 1.0f);
    } else if (key == "sendb") {
        ProjectTrack& track = p.tracks[f.Index(kNumTracks)];
        f.Float(track.sendB, 0.0f, 1.0f);
    } else if (key == "fx") {
        for (int i = 0; i < kNumProjectFx; ++i) f.Float(p.fx[i], 0.0f, 1.0f);
    } else if (key == "pump") {
        f.Float(p.fx[kPumpSource], 0.0f, 1.0f);
        f.Float(p.fx[kPumpRelease], 0.0f, 1.0f);
        for (ProjectTrack& track : p.tracks) f.Float(track.pump, 0.0f, 1.0f);
    } else if (key == "file") {
        ProjectTrack& track = p.tracks[f.Index(kNumTracks)];
        f.Int(track.downmix, 0, 1);
        const std::string name = f.Rest();
        if (!IsPlainFileName(name)) return f.Fail();
        std::memset(track.file, 0, sizeof track.file);
        std::memcpy(track.file, name.data(), name.size());
    } else if (key == "patch") {
        ProjectTrack& track = p.tracks[f.Index(kNumTracks)];
        ReadPatch(f.Word(), track, f);
    } else if (key == "pattern") {
        ProjectTrack& track = p.tracks[f.Index(kNumTracks)];
        SeqTrackPattern& pattern = track.patterns[f.Index(kPatternSlots)];
        f.Int(pattern.length, 1, kSeqSteps);
        f.Int(pattern.euclidK, 0, kSeqSteps);
        f.Int(pattern.euclidRotate, 0, kSeqSteps - 1);
    } else if (key == "step") {
        ProjectTrack& track = p.tracks[f.Index(kNumTracks)];
        SeqTrackPattern& pattern = track.patterns[f.Index(kPatternSlots)];
        SeqStep& s = pattern.steps[f.Index(kSeqSteps)];
        f.Int(s.active, 0, 1);
        f.Int(s.note, 0, 127);
        f.Int(s.velocity, 0, 127);
        f.Int(s.prob, 0, 100);
        f.Int(s.gate, 1, 16);
        f.Int(s.condA, 1, 4);
        f.Int(s.condB, 1, 4);
        f.Int(s.ratchet, 1, 4);
        StepLock lock;
        f.Int(lock.slot, -1, kNumParams - 1);
        f.Int(lock.value, 0, 255);
        ClearLocks(s);
        if (s.active && lock.slot >= 0) s.locks[0] = lock;
    } else if (key == "locks") {
        ProjectTrack& track = p.tracks[f.Index(kNumTracks)];
        SeqTrackPattern& pattern = track.patterns[f.Index(kPatternSlots)];
        SeqStep& s = pattern.steps[f.Index(kSeqSteps)];
        ClearLocks(s);
        int count = 0;
        f.Int(count, 1, kStepLocks);
        for (int i = 0; i < count && f.Ok(); ++i) {
            StepLock lock;
            f.Int(lock.slot, 0, kNumLockSlots - 1);
            f.Int(lock.value, 0, 255);
            if (!f.Ok() || FindLock(s, lock.slot)) return f.Fail();
            s.locks[i] = lock;
        }
    }
}
}  // namespace

bool IsPlainFileName(const std::string& name) {
    if (name.empty() || name.size() >= size_t(kMaxFileName) || name == "." || name == "..") return false;
    for (char c : name)
        if (uint8_t(c) < 32 || c == '/' || c == '\\' || c == ':') return false;
    return true;
}

std::string WriteProject(const ProjectData& p) {
    std::string out;
    out.reserve(8192);
    // Nine digits bring back exactly the same float.
    Line(out, "monad-project %d", kVersion);
    Line(out, "bpm %.9g", double(p.bpm));
    Line(out, "swing %.9g", double(p.swing));
    Line(out, "repeat %d %.9g %.9g", int(p.repeatRate), double(p.repeatGate), double(p.repeatVelocity));
    Line(out, "key %d %d %d %d", int(p.brain.root), int(p.brain.scale), int(p.brain.chord), int(p.brain.followMask));
    Line(out, "muted %d", int(p.muted));
    Line(out, "song %d %d %d", p.activeScene + 1, int(p.quantize), int(p.songChain));
    for (int i = 0; i < kNumScenes; ++i) {
        const SceneSlot& s = p.scenes[i];
        std::string slots;
        for (uint8_t slot : s.patternIdx) slots += " " + std::to_string(slot + 1);
        Line(out, "scene %d %d %d %d%s", i + 1, int(s.mutedMask), int(s.bars), int(s.inChain), slots.c_str());
    }
    float fx[kNumProjectFx], pump[2 + kNumTracks] = {p.fx[kPumpSource], p.fx[kPumpRelease]};
    std::copy(p.fx, p.fx + kNumProjectFx, fx);
    for (int t = 0; t < kNumTracks; ++t) pump[2 + t] = p.tracks[t].pump;
    Line(out, "fx%s", Numbers(fx).c_str());
    Line(out, "pump%s", Numbers(pump).c_str());
    for (int t = 0; t < kNumTracks; ++t) {
        const ProjectTrack& track = p.tracks[t];
        const std::string params = Numbers(track.params);
        Line(out, "track %d %s %d%s", t + 1, kEngineKeys[int(track.engine)], track.activePattern + 1, params.c_str());
        Line(out, "mix %d %.9g %.9g", t + 1, double(track.level), double(track.pan));
        Line(out, "sendb %d %.9g", t + 1, double(track.sendB));
        if (track.file[0]) Line(out, "file %d %d %s", t + 1, int(track.downmix), track.file);
        if (track.hasPatch) {
            std::string hex;
            for (uint8_t b : track.patch.bytes) {
                hex += "0123456789abcdef"[b >> 4];
                hex += "0123456789abcdef"[b & 15];
            }
            Line(out, "patch %d %s", t + 1, hex.c_str());
        }
        for (int slot = 0; slot < kPatternSlots; ++slot) {
            const SeqTrackPattern& pattern = track.patterns[slot];
            Line(out, "pattern %d %d %d %d %d", t + 1, slot + 1, int(pattern.length), int(pattern.euclidK),
                 int(pattern.euclidRotate));
            for (int i = 0; i < kSeqSteps; ++i) {
                const SeqStep& s = pattern.steps[i];
                const StepLock first = LockInStepLine(s);
                if (!IsDefault(s))
                    Line(out, "step %d %d %d %d %d %d %d %d %d %d %d %d %d", t + 1, slot + 1, i + 1, int(s.active),
                         int(s.note), int(s.velocity), int(s.prob), int(s.gate), int(s.condA), int(s.condB),
                         int(s.ratchet), int(first.slot), int(first.value));
                const int count = LockCount(s);
                if (count == (first.slot >= 0 ? 1 : 0)) continue;
                std::string locks;
                for (int l = 0; l < count; ++l)
                    locks += " " + std::to_string(s.locks[l].slot) + " " + std::to_string(s.locks[l].value);
                Line(out, "locks %d %d %d %d%s", t + 1, slot + 1, i + 1, count, locks.c_str());
            }
        }
    }
    out += "end\n";  // shows that the file is complete
    return out;
}

LoadError ReadProject(const std::string& text, ProjectData& project) {
    auto parsed = std::make_unique<ProjectData>();
    bool first = true, complete = false, effects = false;
    for (size_t at = 0; at < text.size() && !complete;) {
        const size_t newline = text.find('\n', at);
        if (newline == std::string::npos) break;  // cut off
        std::string line = text.substr(at, newline - at);
        at = newline + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        Fields fields(line);
        const std::string key = fields.Word();
        if (first) {
            int version = 0;
            fields.Int(version, 1, 1000000);
            if (key != "monad-project" || !fields.Ok()) return LoadError::BadProject;
            if (version > kVersion) return LoadError::Unsupported;
            first = false;
        } else if (key == "end") {
            complete = true;
        } else {
            effects |= key == "fx";
            ReadLine(key, fields, *parsed);
            if (!fields.Ok()) return LoadError::BadProject;
        }
    }
    if (!complete) return LoadError::BadProject;
    // FX SEND did nothing before the effects existed, but it was stored as 25 %.
    if (!effects)
        for (ProjectTrack& track : parsed->tracks) track.params[kFxSend] = 0.0f;
    project = *parsed;
    return LoadError::None;
}

}  // namespace monad
