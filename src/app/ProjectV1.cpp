// Reads version 1 project files, which no longer change. New things go into version 2, in Project.cpp.
//
// A line is "key values...", and the values have a fixed order. "fx", "pump" and "track" follow the order of
// FxSlot, ParamSlot and the mixer, so a new slot in the middle needs a table here. The projects in
// tests/projects catch that.
#include <cstdlib>
#include <cstring>

#include "app/ProjectParts.h"

namespace monad {

namespace {
// In the order of EngineId.
constexpr const char* kEngineKeys[] = {"daisy", "plaits", "drum", "dx7", "sampler", "soundfont"};
constexpr int kNumEngineKeys = int(sizeof kEngineKeys / sizeof kEngineKeys[0]);
constexpr int kV1Steps = 16;
static_assert(kNumEngineKeys <= kNumEngines && kFxSend == 7 && kNumProjectFx == 16 && kNumTracks == 8,
              "version 1 files hold exactly this many values");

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

void ReadLine(const std::string& key, Fields& f, ProjectData& p, bool& unknown) {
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
        for (int i = 0; i < kNumEngineKeys; ++i)
            if (engine == kEngineKeys[i]) found = i;
        if (found < 0) return f.Fail();
        track.engine = EngineId(found);
        track.activePattern = uint8_t(f.Index(kPatternSlots));
        for (int i = 0; i <= kFxSend; ++i) f.Float(track.params[i], 0.0f, 1.0f);  // the knobs of then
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
        if (ReadPatchHex(f.Word(), EngineId::MsfaDx7, track.patch)) track.hasPatch = true;
        else f.Fail();
    } else if (key == "pattern") {
        ProjectTrack& track = p.tracks[f.Index(kNumTracks)];
        SeqTrackPattern& pattern = track.patterns[f.Index(kPatternSlots)];
        f.Int(pattern.length, 1, kV1Steps);
        f.Int(pattern.euclidK, 0, kV1Steps);
        f.Int(pattern.euclidRotate, 0, kV1Steps - 1);
    } else if (key == "step") {
        ProjectTrack& track = p.tracks[f.Index(kNumTracks)];
        SeqTrackPattern& pattern = track.patterns[f.Index(kPatternSlots)];
        SeqStep& s = pattern.steps[f.Index(kV1Steps)];
        f.Int(s.active, 0, 1);
        f.Int(s.note, 0, 127);
        f.Int(s.velocity, 0, 127);
        f.Int(s.prob, 0, 100);
        f.Int(s.gate, 1, 16);
        f.Int(s.condA, 1, 4);
        f.Int(s.condB, 1, 4);
        f.Int(s.ratchet, 1, 4);
        StepLock lock;
        f.Int(lock.slot, -1, kFxSend);
        f.Int(lock.value, 0, 255);
        ClearLocks(s);
        if (s.active && lock.slot >= 0) s.locks[0] = lock;
    } else if (key == "locks") {
        ProjectTrack& track = p.tracks[f.Index(kNumTracks)];
        SeqTrackPattern& pattern = track.patterns[f.Index(kPatternSlots)];
        SeqStep& s = pattern.steps[f.Index(kV1Steps)];
        ClearLocks(s);
        int count = 0;
        f.Int(count, 1, kStepLocks);
        for (int i = 0; i < count && f.Ok(); ++i) {
            StepLock lock;
            f.Int(lock.slot, 0, kFxSend + 3);
            if (lock.slot > kFxSend) lock.slot = int8_t(lock.slot - kFxSend - 1 + kLockLevel);  // LEVEL, PAN, SEND B
            f.Int(lock.value, 0, 255);
            if (!f.Ok() || FindLock(s, lock.slot)) return f.Fail();
            s.locks[i] = lock;
        }
    } else if (!key.empty()) {
        unknown = true;
    }
}
}  // namespace

bool ReadProjectV1Line(const std::string& line, ProjectData& project, bool& hasEffects) {
    Fields fields(line);
    const std::string key = fields.Word();
    hasEffects |= key == "fx";
    ReadLine(key, fields, project, project.fromNewer);
    return fields.Ok();
}

}  // namespace monad
