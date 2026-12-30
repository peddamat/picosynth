#include "engine/Sequencer.h"

#include <cstdio>

#include "engine/Kit.h"

namespace monad {

namespace {

int ClampInt(int v, int lo, int hi) {
    return std::max(lo, std::min(hi, v));
}

float Clamp01(float v) {
    return std::max(0.0f, std::min(1.0f, v));
}

}  // namespace

void Sequencer::Reset() {
    wasPlaying_ = false;
    globalStep_ = 0;
    stepDisplay_ = 0;
    lastRestartCounter_ = 0;
    sampleCursor_ = 0.0;
    nextStepSample_ = 0.0;
    nextBeat_ = 0, beat_ = -1, beatOffset_ = 0;
    rngState_ = 0x9E3779B9u;
    for (int t = 0; t < kNumTracks; ++t) {
        soundingCount_[t] = 0;
        waitingCount_[t] = 0;
        early_[t] = {};
        head_[t] = 0;
        headAt_[t] = 0;
        headBack_[t] = false;
        shift_[t] = nextShift_[t] = 0;
    }
    repeatWasActive_ = false;
    repeatCursor_ = 0.0;
    repeatNextSample_ = 0.0;
    repeatGateRemaining_ = 0;
    repeatActiveTrack_ = 0;
    repeatActiveCount_ = 0;
    for (uint8_t& note : repeatActiveNotes_) note = 0;
    repeatStep_ = 0;
}

const StepLock* FindLock(const SeqStep& step, int slot) {
    for (const StepLock& lock : step.locks)
        if (slot >= 0 && lock.slot == slot) return &lock;
    return nullptr;
}

bool SetLock(SeqStep& step, int slot, float value01) {
    if (slot < 0 || slot >= kNumLockSlots) return false;
    for (StepLock& lock : step.locks) {
        if (lock.slot >= 0 && lock.slot != slot) continue;
        lock.slot = int8_t(slot);
        lock.value = uint8_t(Clamp01(value01) * 255.0f + 0.5f);
        return true;
    }
    return false;
}

bool ClearLock(SeqStep& step, int slot) {
    if (!FindLock(step, slot)) return false;
    StepLock kept[kStepLocks];
    int count = 0;
    for (const StepLock& lock : step.locks)
        if (lock.slot != slot) kept[count++] = lock;
    std::copy(kept, kept + kStepLocks, step.locks);
    return true;
}

void ClearLocks(SeqStep& step) {
    for (StepLock& lock : step.locks) lock = {};
}

int LockCount(const SeqStep& step) {
    int count = 0;
    while (count < kStepLocks && step.locks[count].slot >= 0) ++count;
    return count;
}

uint16_t LockedSlots(const SeqTrackPattern& track) {
    uint16_t slots = 0;
    const int len = ClampInt(int(track.length), 1, kSeqSteps);
    for (int s = 0; s < len; ++s)
        for (const StepLock& lock : track.steps[s].locks)
            if (lock.slot >= 0) slots |= uint16_t(1u << lock.slot);
    return slots;
}

void ClearStep(SeqStep& step) {
    step.active = false;
    step.condA = step.condB = 1;
    step.ratchet = 1;
    step.trick = StepTrick::None;
    ClearLocks(step);
}

namespace {
constexpr uint8_t kConditions[kNumConditions][2] = {{1, 1}, {1, 2}, {2, 2}, {1, 4}, {2, 4}, {3, 4}, {4, 4}};
}

int ConditionOf(const SeqStep& step) {
    for (int i = 0; i < kNumConditions; ++i)
        if (step.condA == kConditions[i][0] && step.condB == kConditions[i][1]) return i;
    return 0;
}

void SetCondition(SeqStep& step, int condition) {
    condition = std::max(0, std::min(kNumConditions - 1, condition));
    step.condA = kConditions[condition][0];
    step.condB = kConditions[condition][1];
}

const char* LockName(EngineId engine, int slot) {
    static constexpr const char* const kMixer[] = {"LEVEL", "PAN", "SEND B"};
    if (slot < kNumParams) return ParamName(engine, slot);
    return slot < kNumLockSlots ? kMixer[slot - kNumParams] : "";
}

void InitDefaultPatterns(PatternState& state) {
    state.playing = false;
    state.bpm = 124.0f;
    state.swing = 0.0f;
    state.revision = 0;
    state.restartCounter = 0;
    state.repeat = NoteRepeatState{};

    for (int t = 0; t < kNumTracks; ++t) {
        SeqTrackPattern& trk = state.tracks[t];
        trk.length = 16;
        trk.euclidK = 0;
        trk.euclidRotate = 0;
        trk.overlap = t > 2;  // as in a song from before it, which these patterns are
        for (int s = 0; s < kSeqSteps; ++s) {
            trk.steps[s] = SeqStep{};
        }
    }

    // Track 0: bass / VA line.
    static constexpr int kBassSteps[6] = {0, 3, 6, 8, 12, 14};
    static constexpr uint8_t kBassNotes[6] = {36, 36, 43, 39, 41, 43};
    for (int i = 0; i < 6; ++i) {
        SeqStep& st = state.tracks[0].steps[kBassSteps[i]];
        st.active = true;
        st.note = kBassNotes[i];
        st.velocity = 110;
    }

    // Track 1: synth / Plaits stabs.
    state.tracks[1].steps[4].active = true;
    state.tracks[1].steps[4].note = 55;
    state.tracks[1].steps[4].velocity = 96;
    state.tracks[1].steps[4].gate = 6;

    state.tracks[1].steps[12].active = true;
    state.tracks[1].steps[12].note = 58;
    state.tracks[1].steps[12].velocity = 96;
    state.tracks[1].steps[12].gate = 6;

    // Track 2: 808 kit matching DaisyDrumVoice MIDI pitch classes.
    static constexpr int kKickSteps[2] = {0, 8};
    for (int s : kKickSteps) {
        state.tracks[2].steps[s].active = true;
        state.tracks[2].steps[s].note = 36;
        state.tracks[2].steps[s].velocity = 118;
    }
    static constexpr int kSnareSteps[2] = {4, 12};
    for (int s : kSnareSteps) {
        state.tracks[2].steps[s].active = true;
        state.tracks[2].steps[s].note = 38;
        state.tracks[2].steps[s].velocity = 118;
    }
    static constexpr int kClosedHatSteps[4] = {2, 6, 10, 14};
    for (int s : kClosedHatSteps) {
        state.tracks[2].steps[s].active = true;
        state.tracks[2].steps[s].note = 42;
        state.tracks[2].steps[s].velocity = 100;
    }
    state.tracks[2].steps[15].active = true;
    state.tracks[2].steps[15].note = 46;
    state.tracks[2].steps[15].velocity = 85;

    // Track 3: Euclidean 5/16 lead with subtle melodic movement.
    static constexpr uint8_t kLeadNotes[16] = {
        60, 62, 63, 65, 67, 63, 60, 65, 67, 63, 70, 67, 65, 63, 62, 60,
    };
    for (int s = 0; s < kSeqSteps; ++s) {
        state.tracks[3].steps[s].note = kLeadNotes[s % 16];
    }
    state.tracks[3].euclidK = 5;
    state.tracks[3].euclidRotate = 0;
    ApplyEuclidean(state.tracks[3]);
}

void ApplyEuclidean(SeqTrackPattern& track) {
    const int n = ClampInt(int(track.length), 1, kSeqSteps);
    const int k = ClampInt(int(track.euclidK), 0, n);
    const int rot = int(track.euclidRotate) % n;

    for (int s = 0; s < kSeqSteps; ++s) {
        track.steps[s].active = false;
    }
    for (int i = 0; i < n; ++i) {
        const int idx = (i + rot) % n;
        track.steps[idx].active = (k > 0) && (((i * k) % n) < k);
    }
}

bool DoublePattern(SeqTrackPattern& track) {
    const int len = ClampInt(int(track.length), 1, kSeqSteps);
    if (len * 2 > kSeqSteps) return false;
    std::copy(track.steps, track.steps + len, track.steps + len);
    track.length = uint8_t(len * 2);
    track.euclidK = uint8_t(ClampInt(int(track.euclidK), 0, len) * 2);  // the same steps again
    track.euclidRotate = uint8_t(track.euclidRotate % len);
    return true;
}

bool SameNotes(const SeqStep& a, const SeqStep& b) {
    if (a.extra != b.extra) return false;
    for (int i = 0; i < NoteCount(a); ++i) {
        const StepNote &x = NoteAt(a, i), &y = NoteAt(b, i);
        if (x.note != y.note || x.velocity != y.velocity || x.gate != y.gate || x.offset != y.offset) return false;
    }
    return true;
}

void SetNote(SeqStep& step, int note) {
    step.note = uint8_t(note & 127);
    step.offset = 0;
    step.extra = 0;
}

bool AddNote(SeqStep& step, const StepNote& note) {
    const int count = NoteCount(step);
    for (int i = 0; i < count; ++i)
        if (NoteAt(step, i).note == note.note) return NoteAt(step, i) = note, true;
    if (count == kStepNotes) return false;
    NoteAt(step, count) = note;
    step.extra = uint8_t(count);
    return true;
}

bool RemoveNote(SeqStep& step, int note) {
    const int count = NoteCount(step);
    int at = 0;
    while (at < count && NoteAt(step, at).note != note) ++at;
    if (at == count || count == 1) return false;
    for (; at + 1 < count; ++at) NoteAt(step, at) = NoteAt(step, at + 1);
    --step.extra;
    return true;
}

bool TransposeNotes(SeqStep& step, int semitones) {
    for (int i = 0; i < NoteCount(step); ++i) {
        const int note = int(NoteAt(step, i).note) + semitones;
        if (note < 0 || note > 127) return false;
    }
    for (int i = 0; i < NoteCount(step); ++i) NoteAt(step, i).note = uint8_t(int(NoteAt(step, i).note) + semitones);
    return true;
}

void ChangeVelocity(SeqStep& step, int by) {
    for (int i = 0; i < NoteCount(step); ++i) by = ClampInt(by, 1 - int(NoteAt(step, i).velocity), 127 - int(NoteAt(step, i).velocity));
    for (int i = 0; i < NoteCount(step); ++i) NoteAt(step, i).velocity = uint8_t(int(NoteAt(step, i).velocity) + by);
}

void ChangeOffset(SeqStep& step, int by) {
    for (int i = 0; i < NoteCount(step); ++i) {
        const int offset = NoteAt(step, i).offset;
        by = ClampInt(by, -kMaxOffset - offset, kMaxOffset - offset);
    }
    for (int i = 0; i < NoteCount(step); ++i) NoteAt(step, i).offset = int16_t(NoteAt(step, i).offset + by);
}

ShownNote Shown(const SeqStep& step, int picked) {
    ShownNote shown;
    if (IsPicked(step, picked)) {
        static_cast<StepNote&>(shown) = NoteAt(step, picked);
        return shown;
    }
    static_cast<StepNote&>(shown) = step;
    for (int i = 1; step.active && i < NoteCount(step); ++i) {  // an empty step only remembers what it had
        const StepNote& note = NoteAt(step, i);
        ++shown.count;
        shown.mixedVelocity |= note.velocity != step.velocity;
        shown.mixedGate |= note.gate != step.gate;
        shown.mixedOffset |= note.offset != step.offset;
        shown.note = std::min(shown.note, note.note);
        shown.velocity = std::max(shown.velocity, note.velocity);
        shown.gate = std::max(shown.gate, note.gate);
        shown.offset = std::max(shown.offset, note.offset);
    }
    return shown;
}

void ChangeGate(SeqStep& step, int positions) {
    for (int i = 0; i < NoteCount(step); ++i) {
        const int at = GatePosition(NoteAt(step, i).gate);
        positions = ClampInt(positions, -at, kGatePositions - 1 - at);
    }
    for (int i = 0; i < NoteCount(step); ++i) NoteAt(step, i).gate = uint16_t(GateAt(GatePosition(NoteAt(step, i).gate) + positions));
}

bool SameLocks(const SeqStep& a, const SeqStep& b) {
    for (int l = 0; l < kStepLocks; ++l)
        if (a.locks[l].slot != b.locks[l].slot || a.locks[l].value != b.locks[l].value) return false;
    return true;
}

bool SamePattern(const SeqTrackPattern& a, const SeqTrackPattern& b) {
    if (a.length != b.length || a.euclidK != b.euclidK || a.euclidRotate != b.euclidRotate ||
        a.overlap != b.overlap || a.tight != b.tight)
        return false;
    for (int i = 0; i < kSeqSteps; ++i) {
        const SeqStep &x = a.steps[i], &y = b.steps[i];
        if (!SameNotes(x, y) || x.prob != y.prob || x.condA != y.condA ||
            x.condB != y.condB || x.ratchet != y.ratchet || x.active != y.active || x.trick != y.trick)
            return false;
        if (!SameLocks(x, y)) return false;
    }
    return true;
}

bool NudgePattern(SeqTrackPattern& track, int steps) {
    const int len = ClampInt(int(track.length), 1, kSeqSteps);
    const SeqTrackPattern before = track;
    for (int i = 0; i < len; ++i) track.steps[(i + steps + len) % len] = before.steps[i];
    if (SamePattern(track, before)) return false;
    if (track.euclidK > 0) track.euclidRotate = uint8_t((track.euclidRotate % len + steps + len) % len);
    return true;
}

bool TransposePattern(SeqTrackPattern& track, int semitones) {
    bool any = false;
    for (const SeqStep& step : track.steps) {
        if (!step.active) continue;
        SeqStep moved = step;
        if (!TransposeNotes(moved, semitones)) return false;
        any = true;
    }
    for (SeqStep& step : track.steps)
        if (step.active) TransposeNotes(step, semitones);
    return any;
}

bool ClearNotes(SeqTrackPattern& track) {
    bool any = false;
    for (SeqStep& step : track.steps) {
        any |= step.active;
        step.active = false;
        step.condA = step.condB = 1;
        step.ratchet = 1;
    }
    track.euclidK = 0;
    return any;
}

bool ClearAllLocks(SeqTrackPattern& track) {
    bool any = false;
    for (SeqStep& step : track.steps) {
        any |= LockCount(step) > 0;
        ClearLocks(step);
    }
    return any;
}

const char* SeqParamName(int slot) {
    static const char* const names[kNumEncoders] = {
        "STEP", "VELOCITY", "CHANCE", "LENGTH", "NOTE LENGTH", "SWING", "EUCLID", "ROTATE",
    };
    return (slot >= 0 && slot < kNumEncoders) ? names[slot] : "";
}

int GateAt(int position) {
    const int p = ClampInt(position, 0, kGatePositions - 1);
    if (p < 16) return p + 1;                // 1/16 to 1 step
    if (p < 28) return 16 + (p - 15) * 4;    // to 4 steps
    return 64 + (p - 27) * 16;               // to 64 steps
}

int GatePosition(int gate) {
    const int g = ClampInt(gate, 1, kMaxGate);
    if (g <= 16) return g - 1;
    if (g <= 64) return 15 + (g - 16 + 2) / 4;
    return 27 + (g - 64 + 8) / 16;
}

float BpmEncoderValue(const PatternState& pattern) {
    return Clamp01((pattern.bpm - kSeqMinBpm) / (kSeqMaxBpm - kSeqMinBpm));
}

void FormatSeqParam(int slot, const PatternState& pattern, int track, int selectedStep, char* text, size_t size) {
    if (!text || size == 0) return;

    const int t = ClampInt(track, 0, kNumTracks - 1);
    const int s = ClampInt(selectedStep, 0, kSeqSteps - 1);
    const SeqTrackPattern& trk = pattern.tracks[t];
    const SeqStep& step = trk.steps[s];
    const int len = ClampInt(int(trk.length), 1, kSeqSteps);

    switch (slot) {
        case 0:
            std::snprintf(text, size, "S%d", s + 1);
            break;
        case 1:
            std::snprintf(text, size, "%d", int(Shown(step).velocity));
            break;
        case 2:
            std::snprintf(text, size, "%d%%", int(step.prob));
            break;
        case 3:
            std::snprintf(text, size, "%d STP", len);
            break;
        case 4:
        {
            const int gate = Shown(step).gate;
            if (gate < kGateUnits)
                std::snprintf(text, size, "%d%%", int(gate) * 100 / kGateUnits);
            else if (gate % kGateUnits != 0)
                std::snprintf(text, size, "%.2f", double(gate) / kGateUnits);  // no room for STP
            else
                std::snprintf(text, size, "%d STP", int(gate) / kGateUnits);
            break;
        }
        case 5: {
            const float swing = std::max(0.0f, std::min(kSeqMaxSwing, pattern.swing));
            std::snprintf(text, size, "%d%%", int(swing * 100.0f + 0.5f));
            break;
        }
        case 6:
            std::snprintf(text, size, "%d/%d", int(trk.euclidK), len);
            break;
        case 7:
            std::snprintf(text, size, "+%d", int(trk.euclidRotate));
            break;
        default:
            text[0] = '\0';
            break;
    }
}

void FormatNoteName(uint8_t note, EngineId engine, char* text, size_t size) {
    if (!text || size == 0) return;

    const int n = int(note & 127);
    const int pc = n % 12;
    if (engine == EngineId::Kit) {
        std::snprintf(text, size, "%s", KitPadName(KitPadOf(n)));
        return;
    }
    if (engine == EngineId::DaisyDrum) {
        const char* label = "OH HAT";
        switch (pc) {
            case 0:
                label = "KICK";
                break;
            case 1:
                label = "KICK+";
                break;
            case 2:
                label = "SNARE";
                break;
            case 3:
            case 4:
                label = "SNARE+";
                break;
            case 5:
            case 6:
            case 7:
            case 8:
                label = "CH HAT";
                break;
            default:
                label = "OH HAT";
                break;
        }
        std::snprintf(text, size, "%s", label);
        return;
    }

    static const char* const noteNames[12] = {
        "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B",
    };
    const int octave = n / 12 - 1;
    std::snprintf(text, size, "%s%d", noteNames[pc], octave);
}

float SeqEncoderValue(int slot, const PatternState& pattern, int track, int selectedStep) {
    const int t = ClampInt(track, 0, kNumTracks - 1);
    const int s = ClampInt(selectedStep, 0, kSeqSteps - 1);
    const SeqTrackPattern& trk = pattern.tracks[t];
    const SeqStep& step = trk.steps[s];
    const int len = ClampInt(int(trk.length), 1, kSeqSteps);

    switch (slot) {
        case 0:
            return Clamp01(float(s) / float(std::max(1, SelectableSteps(trk) - 1)));
        case 1:
            return Clamp01(float(Shown(step).velocity) / 127.0f);
        case 2:
            return Clamp01(float(step.prob) / 100.0f);
        case 3:
            return Clamp01(float(len - 1) / float(kSeqSteps - 1));
        case 4:
            return float(GatePosition(Shown(step).gate)) / float(kGatePositions - 1);
        case 5:
            return Clamp01(pattern.swing / kSeqMaxSwing);
        case 6:
            return Clamp01(float(trk.euclidK) / float(len));
        case 7:
            return Clamp01(float(trk.euclidRotate) / float(std::max(1, len - 1)));
        default:
            return 0.0f;
    }
}

const char* RepeatRateName(RepeatRate rate) {
    static constexpr const char* const kNames[int(RepeatRate::Count)] = {
        "1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32",
    };
    const int idx = ClampInt(int(rate), 0, int(RepeatRate::Count) - 1);
    return kNames[idx];
}

double RepeatRateSteps(RepeatRate rate) {
    static constexpr double kSteps[int(RepeatRate::Count)] = {
        4.0, 2.0, 4.0 / 3.0, 1.0, 2.0 / 3.0, 0.5,
    };
    const int idx = ClampInt(int(rate), 0, int(RepeatRate::Count) - 1);
    return kSteps[idx];
}

bool operator==(const ArpSettings& a, const ArpSettings& b) {
    return a.on == b.on && a.order == b.order && a.octaves == b.octaves && a.hold == b.hold && a.strumMs == b.strumMs &&
           a.strumDown == b.strumDown;
}

const char* ArpOrderName(ArpOrder order) {
    static constexpr const char* const kNames[int(ArpOrder::Count)] = {"UP", "DOWN", "UP DOWN", "RANDOM", "PLAYED"};
    return kNames[ClampInt(int(order), 0, int(ArpOrder::Count) - 1)];
}

uint8_t ArpNote(const uint8_t* notes, int count, const ArpSettings& arp, uint32_t step) {
    count = ClampInt(count, 0, kRepeatNotes);
    if (count == 0) return 0;
    uint8_t sorted[kRepeatNotes];
    for (int i = 0; i < count; ++i) {
        int at = i;
        if (arp.order != ArpOrder::Played)
            for (; at > 0 && sorted[at - 1] > notes[i]; --at) sorted[at] = sorted[at - 1];
        sorted[at] = notes[i];
    }
    const uint32_t total = uint32_t(count * ClampInt(int(arp.octaves), 1, kMaxArpOctaves));
    uint32_t i = step % total;
    if (arp.order == ArpOrder::Down) i = total - 1 - i;
    if (arp.order == ArpOrder::UpDown && total > 1) {  // the ends are not played twice
        i = step % (2 * total - 2);
        if (i >= total) i = 2 * total - 2 - i;
    }
    if (arp.order == ArpOrder::Random) {
        const auto pick = [total](uint32_t x) {
            x = (x + 1) * 2654435761u;
            x = (x ^ x >> 15) * 2246822519u;
            return (x ^ x >> 13) % total;
        };
        i = pick(step);
        if (total > 1 && step > 0 && i == pick(step - 1)) i = (i + 1) % total;
    }
    int note = int(sorted[i % uint32_t(count)]) + 12 * int(i / uint32_t(count));
    while (note > 127) note -= 12;
    return uint8_t(note);
}

const char* StripModeName(StripMode mode) {
    static constexpr const char* const kNames[int(StripMode::Count)] = {
        "PITCH", "MOD", "PERFORM", "NOTES",
    };
    const int idx = ClampInt(int(mode), 0, int(StripMode::Count) - 1);
    return kNames[idx];
}

const char* TransportOverlayParamName(int slot) {
    static constexpr const char* const kNames[kNumEncoders] = {
        "TEMPO", "SWING", "MASTER", "FOLLOW", "RATE", "GATE", "VELOCITY", "STRIP",
    };
    return (slot >= 0 && slot < kNumEncoders) ? kNames[slot] : "";
}

float TransportOverlayEncoderValue(int slot, const PatternState& pattern, float masterVolume, bool follow,
                                   StripMode stripMode) {
    switch (slot) {
        case 0:
            return Clamp01((pattern.bpm - kSeqMinBpm) / (kSeqMaxBpm - kSeqMinBpm));
        case 1:
            return Clamp01(pattern.swing / kSeqMaxSwing);
        case 2:
            return Clamp01(masterVolume);
        case 3:
            return follow ? 1.0f : 0.0f;
        case 4:
            return Clamp01(float(int(pattern.repeat.rate)) / float(int(RepeatRate::Count) - 1));
        case 5:
            return Clamp01(pattern.repeat.gate);
        case 6:
            return Clamp01(pattern.repeat.velocity);
        case 7:
            return Clamp01(float(int(stripMode)) / float(int(StripMode::Count) - 1));
        default:
            return 0.0f;
    }
}

void FormatTransportOverlayParam(int slot, const PatternState& pattern, float masterVolume, bool follow,
                                 StripMode stripMode, char* text, size_t size) {
    if (!text || size == 0) return;
    switch (slot) {
        case 0: {
            const float bpm = std::max(kSeqMinBpm, std::min(kSeqMaxBpm, pattern.bpm));
            std::snprintf(text, size, "%.1f", double(bpm));
            break;
        }
        case 1: {
            const float swing = std::max(0.0f, std::min(kSeqMaxSwing, pattern.swing));
            std::snprintf(text, size, "%d%%", int(swing * 100.0f + 0.5f));
            break;
        }
        case 2:
            std::snprintf(text, size, "%d%%", int(Clamp01(masterVolume) * 100.0f + 0.5f));
            break;
        case 3:
            std::snprintf(text, size, "%s", follow ? "ON" : "OFF");
            break;
        case 4:
            std::snprintf(text, size, "%s", RepeatRateName(pattern.repeat.rate));
            break;
        case 5:
            std::snprintf(text, size, "%d%%", int(Clamp01(pattern.repeat.gate) * 100.0f + 0.5f));
            break;
        case 6:
            std::snprintf(text, size, "%d", int(Clamp01(pattern.repeat.velocity) * 127.0f + 0.5f));
            break;
        case 7:
            std::snprintf(text, size, "%s", StripModeName(stripMode));
            break;
        default:
            text[0] = '\0';
            break;
    }
}

namespace {
uint32_t NextMutateRand(uint32_t& s) {
    if (s == 0) s = 0xC0FFEE11u;
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return s;
}
}  // namespace

bool TrackPatternHasSteps(const SeqTrackPattern& track) {
    const int len = ClampInt(int(track.length), 1, kSeqSteps);
    for (int s = 0; s < len; ++s) {
        if (track.steps[s].active || LockCount(track.steps[s]) > 0) return true;
    }
    return false;
}

bool HasTiming(const SeqTrackPattern& track) {
    for (const SeqStep& step : track.steps)
        for (int i = 0; step.active && i < NoteCount(step); ++i)
            if (NoteAt(step, i).offset != 0) return true;
    return false;
}

void MutatePattern(SeqTrackPattern& track, float amount, uint32_t& rngState) {
    const float amt = Clamp01(amount);
    const int len = ClampInt(int(track.length), 1, kSeqSteps);
    for (int s = 0; s < len; ++s) {
        SeqStep& st = track.steps[s];
        if (st.active) {
            const int dv = int(NextMutateRand(rngState) % 49u) - 24;
            const int scaled = int(float(dv) * (0.25f + 0.75f * amt));
            for (int i = 0; i < NoteCount(st); ++i)
                NoteAt(st, i).velocity = uint8_t(ClampInt(int(NoteAt(st, i).velocity) + scaled, 16, 127));
            if (amt > 0.35f && (NextMutateRand(rngState) % 100u) < uint32_t(amt * 35.0f)) {
                st.prob = uint8_t(ClampInt(55 + int(NextMutateRand(rngState) % 46u), 1, 100));
            }
            if (amt > 0.6f && (NextMutateRand(rngState) % 100u) < uint32_t(amt * 25.0f)) {
                st.ratchet = uint8_t(1 + (NextMutateRand(rngState) % 3u));
            }
        }
    }
    const int flips = std::max(1, int(amt * 3.0f + 0.5f));
    for (int i = 0; i < flips; ++i) {
        const int idx = int(NextMutateRand(rngState) % uint32_t(len));
        track.steps[idx].active = !track.steps[idx].active;
        if (track.steps[idx].active && track.steps[idx].velocity < 32) {
            track.steps[idx].velocity = 100;
        }
    }
}

const char* StepTrickName(StepTrick trick) {
    static constexpr const char* const kNames[int(StepTrick::Count)] = {"NONE",      "OCTAVE",   "ANY NOTE", "LOUDNESS",
                                                                        "SKIP NEXT", "TO START", "TURN BACK"};
    return kNames[ClampInt(int(trick), 0, int(StepTrick::Count) - 1)];
}

const char* WeaveModeName(WeaveMode mode) {
    static constexpr const char* const kNames[int(WeaveMode::Count)] = {"NOTES", "STEPS", "BARS", "MERGE", "EITHER"};
    return kNames[ClampInt(int(mode), 0, int(WeaveMode::Count) - 1)];
}

void WeavePatterns(const SeqTrackPattern& a, const SeqTrackPattern& b, SeqTrackPattern& dst, WeaveMode mode) {
    SeqTrackPattern out = a;
    if (mode == WeaveMode::Notes) {
        for (int s = 0; s < kSeqSteps; ++s) {  // its loudness, lengths and timing stay
            SeqStep& to = out.steps[s];
            const StepNote last = NoteAt(to, NoteCount(to) - 1);
            for (int i = 0; i < NoteCount(b.steps[s]); ++i) {
                if (i >= NoteCount(to)) NoteAt(to, i) = last;
                NoteAt(to, i).note = NoteAt(b.steps[s], i).note;
            }
            to.extra = b.steps[s].extra;
        }
        dst = out;
        return;
    }
    const int lengthA = ClampInt(int(a.length), 1, kSeqSteps), lengthB = ClampInt(int(b.length), 1, kSeqSteps);
    const int bars = (std::max(lengthA, lengthB) + kPageSteps - 1) / kPageSteps;
    const int length = mode == WeaveMode::Bars ? std::min(kSeqSteps, 2 * bars * kPageSteps) : std::max(lengthA, lengthB);
    out.length = uint8_t(length);
    out.euclidK = out.euclidRotate = 0;  // these steps come from nowhere else
    for (int s = 0; s < length; ++s) {
        const SeqStep &x = a.steps[s % lengthA], &y = b.steps[s % lengthB];  // the shorter one goes round
        SeqStep& to = out.steps[s];
        switch (mode) {
            case WeaveMode::Steps: to = s & 1 ? y : x; break;
            case WeaveMode::Bars: {
                const int bar = s / kPageSteps, from = bar / 2 * kPageSteps + s % kPageSteps;
                to = bar & 1 ? b.steps[from % lengthB] : a.steps[from % lengthA];
                break;
            }
            case WeaveMode::Merge: to = x.active ? x : y; break;
            default:
                to = x.active ? x : y;
                if (x.active && y.active) ClearStep(to);
                break;
        }
    }
    dst = out;
}

const char* QuantizeModeName(QuantizeMode q) {
    static constexpr const char* const kNames[int(QuantizeMode::Count)] = {
        "OFF", "1 BAR", "1/2", "1/4",
    };
    return kNames[ClampInt(int(q), 0, int(QuantizeMode::Count) - 1)];
}

SceneSlot EmptyScene() {
    SceneSlot scene;
    scene.inChain = false;
    return scene;
}

bool SceneUsed(const SceneSlot& scene) {
    const SceneSlot empty = EmptyScene();
    bool used = scene.inChain || scene.mutedMask != empty.mutedMask || scene.bars != empty.bars;
    for (int t = 0; t < kNumTracks; ++t) used = used || scene.patternIdx[t] != empty.patternIdx[t];
    return used;
}

void MoveScene(SceneSlot (&scenes)[kNumScenes], int from, int to) {
    if (from < to)
        std::rotate(scenes + from, scenes + from + 1, scenes + to + 1);
    else
        std::rotate(scenes + to, scenes + from, scenes + from + 1);
}

int MovedScene(int index, int from, int to) {
    if (index == from) return to;
    if (index > from && index <= to) return index - 1;
    if (index < from && index >= to) return index + 1;
    return index;
}

bool SceneIsWhatPlays(const PatternBankSummary& bank, int scene, uint8_t mutedTracks) {
    if ((bank.sceneFilledMask >> scene & 1) == 0 || bank.sceneMuted[scene] != mutedTracks) return false;
    for (int t = 0; t < kNumTracks; ++t)
        if ((bank.scenePattern[scene][t] & 3) != (bank.activePat[t] & 3)) return false;
    return true;
}

int FreeSceneForCopy(const PatternBankSummary& bank) {
    // An empty scene that plays, or is about to, must not get other contents.
    const auto free = [&bank](int i) {
        return (bank.sceneFilledMask >> i & 1) == 0 && i != bank.activeScene && i != bank.queuedScene;
    };
    for (int i = bank.editScene + 1; i < kNumScenes; ++i)
        if (free(i)) return i;
    for (int i = bank.editScene - 1; i >= 0; --i)
        if (free(i)) return i;
    return -1;
}

const char* SceneParamName(int slot) {
    static constexpr const char* const kNames[kNumEncoders] = {
        "SCENE", "BARS", "IN SONG", "CHANGE AT", "TRACK", "PATTERN", "MUTED", "MOVE TO",
    };
    return (slot >= 0 && slot < kNumEncoders) ? kNames[slot] : "";
}

float SceneEncoderValue(int slot, const PatternBankSummary& bank, int track) {
    const int t = ClampInt(track, 0, kNumTracks - 1);
    const int scene = bank.editScene & (kNumScenes - 1);
    switch (slot) {
        case kSceneSelect:
        case kSceneMove:
            return float(scene) / float(kNumScenes - 1);
        case kSceneBars:
            return float(ClampInt(bank.sceneBars[scene], 1, kMaxSceneBars) - 1) / float(kMaxSceneBars - 1);
        case kSceneInSong:
            return (bank.sceneInSong >> scene & 1) ? 1.0f : 0.0f;
        case kSceneQuantize:
            return Clamp01(float(int(bank.quantize)) / float(int(QuantizeMode::Count) - 1));
        case kSceneTrack:
            return float(t) / float(kNumTracks - 1);
        case kScenePattern:
            return float(bank.scenePattern[scene][t] & 3) / float(kPatternSlots - 1);
        case kSceneMuted:
            return (bank.sceneMuted[scene] >> t & 1) ? 1.0f : 0.0f;
        default:
            return 0.0f;
    }
}

void FormatSceneParam(int slot, const PatternBankSummary& bank, int track, char* text, size_t size) {
    if (!text || size == 0) return;
    const int t = ClampInt(track, 0, kNumTracks - 1);
    const int scene = bank.editScene & (kNumScenes - 1);
    switch (slot) {
        case kSceneSelect:
        case kSceneMove:
            std::snprintf(text, size, "%d", scene + 1);
            break;
        case kSceneBars:
            std::snprintf(text, size, "%d", int(bank.sceneBars[scene]));
            break;
        case kSceneInSong:
            std::snprintf(text, size, "%s", (bank.sceneInSong >> scene & 1) ? "YES" : "NO");
            break;
        case kSceneQuantize:
            std::snprintf(text, size, "%s", QuantizeModeName(bank.quantize));
            break;
        case kSceneTrack:
            std::snprintf(text, size, "%d", t + 1);
            break;
        case kScenePattern:
            std::snprintf(text, size, "%d", int(bank.scenePattern[scene][t] & 3) + 1);
            break;
        case kSceneMuted:
            std::snprintf(text, size, "%s", (bank.sceneMuted[scene] >> t & 1) ? "YES" : "NO");
            break;
        default:
            text[0] = '\0';
            break;
    }
}

const char* PatternOverlayParamName(int slot) {
    static constexpr const char* const kNames[kNumEncoders] = {
        "PATTERN", "LENGTH", "MUTATE", "UNDO", "SCENE", "QUANTIZE", "COPY TO", "MIX BY",
    };
    return (slot >= 0 && slot < kNumEncoders) ? kNames[slot] : "";
}

float PatternOverlayEncoderValue(int slot, const PatternState& pat, const PatternBankSummary& bank, int track) {
    const int t = ClampInt(track, 0, kNumTracks - 1);
    const SeqTrackPattern& trk = pat.tracks[t];
    switch (slot) {
        case 0:
            return Clamp01(float(bank.activePat[t]) / float(kPatternSlots - 1));
        case 1:
            return Clamp01(float(ClampInt(int(trk.length), 1, kSeqSteps) - 1) / float(kSeqSteps - 1));
        case 2:
            return Clamp01(bank.mutateAmount);
        case 3:
            return bank.undoCount == 0 ? 0.0f : float(bank.undoCount) / float(bank.undoCount + bank.redoCount);
        case 4:
            return Clamp01(float(bank.activeScene) / float(kNumScenes - 1));
        case 5:
            return Clamp01(float(int(bank.quantize)) / float(int(QuantizeMode::Count) - 1));
        case 6:
            return Clamp01(float(bank.dupTarget) / float(kPatternSlots - 1));
        case 7:
            return float(int(bank.weave)) / float(int(WeaveMode::Count) - 1);
        default:
            return 0.0f;
    }
}

void FormatPatternOverlayParam(int slot, const PatternState& pat, const PatternBankSummary& bank, int track,
                               char* text, size_t size) {
    if (!text || size == 0) return;
    const int t = ClampInt(track, 0, kNumTracks - 1);
    const SeqTrackPattern& trk = pat.tracks[t];
    switch (slot) {
        case 0:
            std::snprintf(text, size, "P%d", int(bank.activePat[t] & 3u) + 1);
            break;
        case 1:
            std::snprintf(text, size, "%d STP", ClampInt(int(trk.length), 1, kSeqSteps));
            break;
        case 2:
            std::snprintf(text, size, "%d%%", int(Clamp01(bank.mutateAmount) * 100.0f + 0.5f));
            break;
        case 3:
            if (bank.redoCount > 0)
                std::snprintf(text, size, "%d BACK", int(bank.redoCount));
            else
                std::snprintf(text, size, "%s", bank.undoCount > 0 ? "READY" : "NONE");
            break;
        case 4:
            std::snprintf(text, size, "S%d", int(bank.activeScene & 7u) + 1);
            break;
        case 5:
            std::snprintf(text, size, "%s", QuantizeModeName(bank.quantize));
            break;
        case 6:
            std::snprintf(text, size, "P%d", int(bank.dupTarget & 3u) + 1);
            break;
        case 7:
            std::snprintf(text, size, "%s", WeaveModeName(bank.weave));
            break;
        default:
            text[0] = '\0';
            break;
    }
}

}  // namespace monad
