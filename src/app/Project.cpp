// The project file format, version 2. See docs/PROJECT_FORMAT.md. ProjectV1.cpp reads the older files.
#include "app/Project.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <memory>
#include <vector>

#include "app/ProjectParts.h"
#include "app/Sounds.h"

namespace monad {

namespace {
constexpr int kVersion = 2;
constexpr int kSoundsVersion = 1;

// ---- Names in the file ---------------------------------------------------------------------------
// They are separate from the names on the screen, so those can change. A name that was ever saved must keep
// its meaning. Everything here is in the order of its enum, which may change.

template <size_t N>
constexpr int CountOf(const char* const (&)[N]) {
    return int(N);
}

constexpr const char* kEngines[] = {"daisy", "plaits", "drum", "dx7", "sampler", "soundfont", "kit", "poly"};
constexpr const char* kEngineParams[][4] = {
    {"shape", "detune", "fold", "sub"},        {"model", "harmonics", "timbre", "morph"},
    {"tune", "length", "punch", "noise"},      {"algo", "ratio", "index", "feedback"},
    {"start", "end", "slices", "pitch"},       {"bank", "preset", "detune", "stereo"},
    {"tune", "length", "tone", "punch"},       {"blend", "spread", "attack", "release"}};
constexpr const char* kTrackParams[] = {"cutoff", "reso", "decay", "fxsend"};
constexpr const char* kSecondParams[] = {"envamt", "envdecay", "glide", "vel"};
constexpr const char* kKitLevels[] = {"kick", "snare", "hats", "perc"};
constexpr const char* kMixerLocks[] = {"level", "pan", "sendb"};
constexpr const char* kFx[] = {
    "clouds.position", "clouds.size", "clouds.density", "clouds.texture", "clouds.mode", "clouds.pitch",
    "clouds.feedback", "clouds.reverb", "delay.time", "delay.feedback", "delay.tone", "delay.width",
    "clouds.level", "delay.level", "delay.toclouds", "clouds.freeze", "pump.source", "pump.release"};
constexpr const char* kModels[] = {
    "va-vcf", "phase-dist", "6op-a", "6op-b", "6op-c", "terrain", "strings", "chiptune",
    "va", "waveshaper", "2op-fm", "formant", "harmonic", "wavetable", "chord", "speech",
    "swarm", "noise", "particle", "string", "modal", "bassdrum", "snare", "hihat"};
constexpr const char* kCloudsModes[] = {"granular", "stretch", "loop"};
constexpr const char* kDelayTimes[] = {"1/32", "1/16t", "1/16", "1/8t", "1/16d", "1/8",
                                       "1/4t", "1/8d", "1/4", "1/2t", "1/4d", "1/2"};
constexpr const char* kOffOn[] = {"off", "on"};
constexpr const char* kRates[] = {"1/4", "1/8", "1/8t", "1/16", "1/16t", "1/32"};
constexpr const char* kTricks[] = {"none", "octave", "inkey", "loudness", "skipnext", "tostart", "turnback"};
constexpr const char* kThrows[] = {
    "repeat4", "repeat8", "repeat16", "repeat32", "lowpass", "highpass", "octavedown", "octaveup",
    "drumbreak", "bitcrush", "freeze", "delay", "repeat8t", "repeat16t", "solo", "clouds",
    "drums.tapestop", "drums.reverse", "drums.gate", "drums.repeat16", "drums.lowpass", "drums.highpass",
    "drums.bitcrush", "drums.cut",
    "rest.tapestop", "rest.reverse", "rest.gate", "rest.repeat16", "rest.lowpass", "rest.highpass",
    "rest.bitcrush", "rest.cut"};
constexpr const char* kArpOrders[] = {"up", "down", "updown", "random", "played"};
constexpr const char* kStrumOrders[] = {"up", "down"};
constexpr const char* kQuantize[] = {"off", "bar", "1/2", "1/4"};
constexpr const char* kRoots[] = {"c", "c#", "d", "d#", "e", "f", "f#", "g", "g#", "a", "a#", "b"};
constexpr const char* kScales[] = {"chromatic", "major", "minor", "dorian", "minor-pentatonic", "major-pentatonic",
                                   "harmonic-minor"};
constexpr const char* kChords[] = {"triad", "7th", "sus2", "sus4", "power"};
static_assert(CountOf(kEngines) == kNumEngines && sizeof kEngineParams / sizeof kEngineParams[0] == size_t(kNumEngines) &&
                  4 + CountOf(kTrackParams) + CountOf(kSecondParams) == kNumParams && kNumParams + CountOf(kMixerLocks) == kNumLockSlots &&
                  CountOf(kFx) == kNumFxParams && CountOf(kModels) == kNumPlaitsModels &&
                  CountOf(kCloudsModes) == kNumFxModes && CountOf(kDelayTimes) == kNumDelayTimes &&
                  CountOf(kRates) == int(RepeatRate::Count) && CountOf(kArpOrders) == int(ArpOrder::Count) &&
                  CountOf(kThrows) == kNumThrows &&
                  CountOf(kTricks) == int(StepTrick::Count) &&
                  CountOf(kQuantize) == int(QuantizeMode::Count) &&
                  CountOf(kScales) == int(ScaleId::Count) && CountOf(kChords) == int(ChordType::Count),
              "name the new one here");

// A patch is saved under the name of its engine. Count if that is not the name of an engine that has patches.
EngineId PatchEngine(const std::string& name) {
    for (int i = 0; i < kNumEngines; ++i)
        if (TakesPatch(EngineId(i)) && name == kEngines[i]) return EngineId(i);
    return EngineId::Count;
}

std::string PatchHex(const EnginePatch& patch) {
    std::string hex;
    for (uint8_t b : patch.bytes) {
        hex += "0123456789abcdef"[b >> 4];
        hex += "0123456789abcdef"[b & 15];
    }
    return hex;
}

const char* SlotName(EngineId engine, int slot) {
    if (slot >= kNumParams) return kMixerLocks[slot - kNumParams];
    if (slot >= kEnvAmt) return (engine == EngineId::Kit ? kKitLevels : kSecondParams)[slot - kEnvAmt];
    return slot >= 4 ? kTrackParams[slot - 4] : kEngineParams[int(engine)][slot];
}

// A knob that picks one of a few things. The file holds what it picks and not the knob position, because the
// position moves when there is one more to pick from.
struct Choice {
    int (*index)(float value01) = nullptr;  // the same function that the engine uses
    int count = 0;
    const char* const* names = nullptr;  // null: a number that starts at first
    int first = 0;

    float Position(int i) const { return float(i) / float(count - 1); }
};

bool ChoiceOf(EngineId engine, int slot, Choice& c) {
    if (engine == EngineId::Plaits && slot == 0) {
        c = {PlaitsModelIndex, kNumPlaitsModels, kModels, 0};
    } else if (engine == EngineId::MsfaDx7 && slot == 0) {
        c = {Dx7AlgoIndex, 32, nullptr, 1};
    } else if (engine == EngineId::MsfaDx7 && slot == 3) {
        c = {Dx7FeedbackIndex, 8, nullptr, 0};
    } else if (engine == EngineId::Sampler && slot == 2) {
        c = {[](float v) { return SampleSlices(v) - 1; }, 16, nullptr, 1};
    } else if (engine == EngineId::Sampler && slot == 3) {
        c = {[](float v) { return int(SamplePitchSemitones(v)) + 12; }, 25, nullptr, -12};
    } else {
        // Not SHAPE, which has names on the screen but no steps. BANK and PRESET depend on the font, which is
        // not known here.
        return false;
    }
    return true;
}

bool FxChoiceOf(int slot, Choice& c) {
    switch (slot) {
        case kFxMode: c = {FxModeIndex, kNumFxModes, kCloudsModes, 0}; return true;
        case kFxPitch: c = {[](float v) { return int(CloudsPitchSemitones(v)) + 24; }, 49, nullptr, -24}; return true;
        case kDelayTime: c = {DelayTimeIndex, kNumDelayTimes, kDelayTimes, 0}; return true;
        case kFxFreeze: c = {[](float v) { return int(FreezeOn(v)); }, 2, kOffOn, 0}; return true;
        case kPumpSource: c = {PumpSource, kNumTracks, nullptr, 1}; return true;
        default: return false;
    }
}

// What a pattern has whose record does not say it. Songs from before OVERLAP have to sound as they did.
bool PlainOverlap(const SeqTrackPattern& pattern) {
    return std::none_of(pattern.steps, pattern.steps + kSeqSteps, [](const SeqStep& step) { return step.active; });
}

// ---- Writing -------------------------------------------------------------------------------------

// One line: a key, numbers that say which one it is, and fields.
class LineWriter {
public:
    LineWriter(std::string& out, const char* key) : out_(out) { out_ += key; }
    LineWriter(std::string& out, const char* key, std::initializer_list<int> which) : LineWriter(out, key) {
        for (int i : which) out_ += " " + std::to_string(i);
    }
    ~LineWriter() { out_ += '\n'; }
    LineWriter(const LineWriter&) = delete;
    LineWriter& operator=(const LineWriter&) = delete;

    void Add(const std::string& name, const std::string& value) { out_ += " " + name + "=" + value; }
    void Int(const char* name, int v) { Add(name, std::to_string(v)); }
    void Float(const std::string& name, float v) {
        char number[32];
        std::snprintf(number, sizeof number, "%.9g", double(v));  // nine digits bring back exactly the same float
        Add(name, number);
    }
    void Lock(const std::string& name, uint8_t v) {
        char number[32];
        std::snprintf(number, sizeof number, "%.4g", double(v) / 255.0);
        Add(name, number);
    }
    void Pick(const std::string& name, const Choice& c, float v) {
        const int i = c.index(v);
        Add(name, c.names ? c.names[i] : std::to_string(c.first + i));
    }
    void Text(const char* name, const char* text) {
        std::string quoted = "\"";
        for (; *text; ++text) {
            if (*text == '"' || *text == '\\') quoted += '\\';
            quoted += *text;
        }
        Add(name, quoted + "\"");
    }
    void Tracks(const char* name, uint8_t mask) {
        std::string list;
        for (int t = 0; t < kNumTracks; ++t)
            if (mask >> t & 1) list += (list.empty() ? "" : ",") + std::to_string(t + 1);
        Add(name, list.empty() ? "none" : list);
    }

private:
    std::string& out_;
};

void WriteStep(std::string& out, const SeqStep& s, EngineId engine, int track, int slot, int step) {
    const SeqStep d;
    const int locks = LockCount(s);
    // What a step without a note would play is kept, because switching it on brings that back.
    if (!s.active && locks == 0 && SameNotes(s, d) && s.prob == d.prob && s.condA == d.condA && s.condB == d.condB && s.ratchet == d.ratchet &&
        s.trick == d.trick)
        return;
    LineWriter line(out, "step", {track, slot, step});
    if (!s.active) line.Add("active", "off");
    // One value for each note. Those that all are as in a new step are left out.
    const auto notes = [&](const char* name, bool always, float unit, int (*of)(const StepNote&)) {
        std::string list;
        bool plain = true;
        for (int i = 0; i < NoteCount(s); ++i) {
            char number[32];
            std::snprintf(number, sizeof number, "%s%.9g", i ? "," : "", double(float(of(NoteAt(s, i))) / unit));
            list += number;
            plain = plain && of(NoteAt(s, i)) == of(d);
        }
        if (always || !plain) line.Add(name, list);
    };
    notes("note", true, 1.0f, [](const StepNote& n) { return int(n.note); });
    notes("vel", true, 1.0f, [](const StepNote& n) { return int(n.velocity); });
    if (s.prob != d.prob) line.Int("prob", s.prob);
    notes("gate", false, float(kGateUnits), [](const StepNote& n) { return int(n.gate); });
    notes("time", false, float(kOffsetUnits), [](const StepNote& n) { return int(n.offset); });
    if (s.condA != d.condA || s.condB != d.condB) line.Add("cond", std::to_string(s.condA) + ":" + std::to_string(s.condB));
    if (s.ratchet != d.ratchet) line.Int("ratchet", s.ratchet);
    if (s.trick != d.trick) line.Add("trick", kTricks[int(s.trick)]);
    for (int l = 0; l < locks; ++l) {
        const StepLock& lock = s.locks[l];
        const std::string name = std::string("lock.") + SlotName(engine, lock.slot);
        Choice choice;
        if (ChoiceOf(engine, lock.slot, choice))
            line.Pick(name, choice, lock.Value01());
        else
            line.Lock(name, lock.value);
    }
}

// ---- Reading -------------------------------------------------------------------------------------

struct Field {
    std::string name, value;
};
struct Record {
    std::vector<int> which;
    std::vector<Field> fields;
};

bool ToInt(const std::string& text, int& value) {
    char* end = nullptr;
    const long v = std::strtol(text.c_str(), &end, 10);
    if (text.empty() || *end != 0 || v < -1000000 || v > 1000000) return false;
    value = int(v);
    return true;
}

// False if the line is damaged.
bool Split(const std::string& line, size_t at, Record& record) {
    while (at < line.size()) {
        if (line[at] == ' ') {
            ++at;
            continue;
        }
        const size_t stop = std::min(line.find_first_of(" =", at), line.size());
        const std::string word = line.substr(at, stop - at);
        at = stop;
        if (at == line.size() || line[at] == ' ') {
            int which = 0;
            if (!record.fields.empty() || !ToInt(word, which) || which < 1) return false;
            record.which.push_back(which);
            continue;
        }
        ++at;
        Field field{word, {}};
        if (at < line.size() && line[at] == '"') {
            for (++at; at < line.size() && line[at] != '"'; ++at) {
                if (line[at] == '\\' && ++at == line.size()) return false;
                field.value += line[at];
            }
            if (at++ >= line.size() || (at < line.size() && line[at] != ' ')) return false;
        } else {
            const size_t end = std::min(line.find(' ', at), line.size());
            field.value = line.substr(at, end - at);
            at = end;
        }
        if (field.name.empty() || (field.value.empty() && line[at - 1] != '"')) return false;
        record.fields.push_back(std::move(field));
    }
    return true;
}

// Whether every part of a path is a name, so that it cannot lead out of its folder.
bool StaysBelow(const std::string& path) {
    for (size_t at = 0; at <= path.size();) {
        const size_t slash = std::min(path.find('/', at), path.size());
        const std::string part = path.substr(at, slash - at);
        if (part.empty() || part == "." || part == "..") return false;
        for (char c : part)
            if (uint8_t(c) < 32 || c == '\\' || c == ':') return false;
        at = slash + 1;
    }
    return true;
}

bool ParseFloat(const std::string& text, float& value, float lowest, float highest) {
    char* end = nullptr;
    const float v = std::strtof(text.c_str(), &end);
    if (text.empty() || *end != 0 || !(v >= lowest && v <= highest)) return false;
    value = v;
    return true;
}

// Each function sets the value only if the text is good. Two things can be wrong with it: it can be damaged,
// which refuses the file, or it can be more than this version can do, which only sets project.fromNewer.
class Reader {
public:
    explicit Reader(ProjectData& project) : p_(project) {}

    bool Ok() const { return ok_; }
    void ReadEngine(const std::string& line);
    void ReadLine(const std::string& line);
    void Finish();
    void Knob(const std::string& text, float& value, const Choice* c);

private:
    void Damaged() { ok_ = false; }
    void Newer() { p_.fromNewer = true; }

    // Room says that a later version may well allow more than highest.
    enum Limit { Fixed, Room };
    template <typename T>
    void Int(const std::string& text, T& value, int lowest, int highest, Limit limit) {
        int v = 0;
        const size_t list = text.find(',');  // such as the notes of a chord
        if (list != std::string::npos) Newer();
        if (!ToInt(text.substr(0, list), v) || v < lowest || (v > highest && limit == Fixed)) return Damaged();
        if (v > highest) return Newer();
        value = T(v);
    }
    void Float(const std::string& text, float& value, float lowest, float highest) {
        if (!ParseFloat(text, value, lowest, highest)) Damaged();
    }
    template <typename T, size_t N>
    void Name(const std::string& text, T& value, const char* const (&names)[N]) {
        for (size_t i = 0; i < N; ++i)
            if (text == names[i]) {
                value = T(i);
                return;
            }
        Newer();
    }
    template <size_t N>
    void Text(const std::string& text, char (&value)[N]) {
        for (char c : text)
            if (uint8_t(c) < 32) return Damaged();
        if (text.size() >= N) return Newer();
        std::memset(value, 0, N);
        std::memcpy(value, text.data(), text.size());
    }
    void Tracks(const std::string& text, uint8_t& mask);
    void Throws(const std::string& text, uint32_t& held);
    void Patterns(const std::string& text, uint8_t (&slots)[kNumTracks]);

    // Calls read(text, note) for each value of a list, one per note of the step. Returns how many there were.
    template <typename Read>
    int ForNotes(const std::string& text, SeqStep& s, Read&& read) {
        int count = 0;
        for (size_t at = 0; at <= text.size();) {
            const size_t comma = std::min(text.find(',', at), text.size());
            if (count == kStepNotes) return Newer(), count;
            read(text.substr(at, comma - at), NoteAt(s, count++));
            at = comma + 1;
        }
        return count;
    }

    // Whether the record is one that exists here, such as track 3.
    bool Which(const Record& r, std::initializer_list<int> counts) {
        if (r.which.size() != counts.size()) return Damaged(), false;
        size_t i = 0;
        for (int count : counts)
            if (r.which[i++] > count) return Newer(), false;
        return true;
    }

    void Track(const Field& f, ProjectTrack& track);
    void File(const Field& f, ProjectTrack& track);
    void Step(const Field& f, SeqStep& s, EngineId engine);
    void Target(const Field& f, Macro& macro);

    ProjectData& p_;
    bool ok_ = true;
    uint8_t hasPattern_ = 0;  // bit per track whose record says which pattern it is on
    uint32_t hasOverlap_ = 0;  // bit per pattern whose record says it
};

void Reader::Knob(const std::string& text, float& value, const Choice* c) {
    if (!c) return Float(text, value, 0.0f, 1.0f);
    int i = -1;
    if (c->names) {
        for (int n = 0; n < c->count; ++n)
            if (text == c->names[n]) i = n;
        if (i < 0) return Newer();
    } else {
        int number = c->first - 1;
        Int(text, number, c->first, c->first + c->count - 1, Room);
        i = number - c->first;
    }
    if (i >= 0) value = c->Position(i);
}

void Reader::Tracks(const std::string& text, uint8_t& mask) {
    uint8_t read = 0;
    for (size_t at = 0; text != "none" && at <= text.size();) {
        const size_t comma = std::min(text.find(',', at), text.size());
        int track = 0;
        Int(text.substr(at, comma - at), track, 1, kNumTracks, Room);
        if (!ok_) return;
        if (track > 0) read = uint8_t(read | 1u << (track - 1));
        at = comma + 1;
    }
    mask = read;
}

void Reader::Patterns(const std::string& text, uint8_t (&slots)[kNumTracks]) {
    int t = 0;
    for (size_t at = 0; at <= text.size(); ++t) {
        const size_t comma = std::min(text.find(',', at), text.size());
        int slot = 1;
        Int(text.substr(at, comma - at), slot, 1, kPatternSlots, Room);
        if (!ok_) return;
        if (t < kNumTracks)
            slots[t] = uint8_t(slot - 1);
        else
            Newer();
        at = comma + 1;
    }
}

void Reader::Track(const Field& f, ProjectTrack& track) {
    if (f.name == "engine") return;  // see ReadEngine
    int pattern = track.activePattern + 1;
    if (f.name == "pattern") Int(f.value, pattern, 1, kPatternSlots, Room), track.activePattern = uint8_t(pattern - 1);
    else if (f.name == "level") Float(f.value, track.level, 0.0f, 1.0f);
    else if (f.name == "pan") Float(f.value, track.pan, 0.0f, 1.0f);
    else if (f.name == "sendb") Float(f.value, track.sendB, 0.0f, 1.0f);
    else if (f.name == "pump") Float(f.value, track.pump, 0.0f, 1.0f);
    else if (f.name == "trim") Float(f.value, track.trim, -kMaxTrimDb, kMaxTrimDb);
    else if (f.name == "sound") Text(f.value, track.sound);
    else Newer();
}

void Reader::File(const Field& f, ProjectTrack& track) {
    if (f.name == "path") {
        if (!StaysBelow(f.value)) return Damaged();
        Text(f.value, track.file);
    } else if (f.name == "mono") {
        Name(f.value, track.downmix, kOffOn);
    } else if (f.name == "bytes") {
        if (f.value.empty() || f.value.size() > 18 || f.value.find_first_not_of("0123456789") != std::string::npos)
            return Damaged();
        track.check.bytes = std::strtoull(f.value.c_str(), nullptr, 10);
    } else if (f.name == "crc32") {
        if (f.value.size() != 8 || f.value.find_first_not_of("0123456789abcdef") != std::string::npos) return Damaged();
        track.check.crc = uint32_t(std::strtoul(f.value.c_str(), nullptr, 16));
    } else {
        Newer();
    }
}

void Reader::Step(const Field& f, SeqStep& s, EngineId engine) {
    if (f.name == "active") {
        Name(f.value, s.active, kOffOn);
    } else if (f.name == "note") {
        s.extra = uint8_t(std::max(1, ForNotes(f.value, s, [&](const std::string& v, StepNote& n) { Int(v, n.note, 0, 127, Fixed); })) - 1);
    } else if (f.name == "vel") {
        ForNotes(f.value, s, [&](const std::string& v, StepNote& n) { Int(v, n.velocity, 0, 127, Fixed); });
    } else if (f.name == "time") {  // in steps
        ForNotes(f.value, s, [&](const std::string& v, StepNote& n) {
            float time = 0.0f;
            Float(v, time, -100000.0f, 100000.0f);
            const float most = float(kMaxOffset) / float(kOffsetUnits);
            if (time < -most || time > most) Newer();
            n.offset = int16_t(std::lround(std::max(-most, std::min(most, time)) * float(kOffsetUnits)));
        });
    } else if (f.name == "prob") {
        Int(f.value, s.prob, 0, 100, Fixed);
    } else if (f.name == "ratchet") {
        Int(f.value, s.ratchet, 1, 4, Room);
    } else if (f.name == "trick") {
        Name(f.value, s.trick, kTricks);
    } else if (f.name == "gate") {  // in steps
        ForNotes(f.value, s, [&](const std::string& v, StepNote& n) {
            float gate = 0.0f;
            Float(v, gate, 0.0f, 100000.0f);
            if (!ok_) return;
            if (gate > float(kMaxNoteSteps)) Newer();
            n.gate = uint16_t(std::max(1.0f, std::min(float(kMaxGate), gate * float(kGateUnits) + 0.5f)));
        });
    } else if (f.name == "cond") {
        const size_t colon = f.value.find(':');
        if (colon == std::string::npos) return Newer();
        uint8_t a = 0, b = 0;
        Int(f.value.substr(0, colon), a, 1, 4, Room);
        Int(f.value.substr(colon + 1), b, 1, 4, Room);
        if (a > 0 && b > 0) s.condA = a, s.condB = b;
    } else if (f.name.compare(0, 5, "lock.") == 0) {
        for (int slot = 0; slot < kNumLockSlots; ++slot) {
            if (f.name.compare(5, std::string::npos, SlotName(engine, slot)) != 0) continue;
            Choice choice;
            float value = -1.0f;
            Knob(f.value, value, ChoiceOf(engine, slot, choice) ? &choice : nullptr);
            if (value >= 0.0f && !SetLock(s, slot, value)) Newer();  // more than kStepLocks
            return;
        }
        Newer();
    } else {
        Newer();
    }
}

constexpr float kNoRest = 1000.0f;  // the file did not say

// NAME=TRACK:DEPTH:REST. The name depends on the engine of that track. See MacroTarget.
void Reader::Target(const Field& f, Macro& macro) {
    const size_t first = f.value.find(':');
    if (first == std::string::npos) return Newer();
    size_t second = f.value.find(':', first + 1);
    int number = 0;
    Int(f.value.substr(0, first), number, 1, kNumTracks, Room);
    MacroTarget target;
    target.rest = kNoRest;
    Float(f.value.substr(first + 1, second == std::string::npos ? second : second - first - 1), target.depth, -1.0f, 1.0f);
    if (second != std::string::npos) {
        const size_t third = f.value.find(':', ++second);
        if (third != std::string::npos) Newer();
        Float(f.value.substr(second, third == std::string::npos ? third : third - second), target.rest, kMinMacroRest,
              kMaxMacroRest);
    }
    if (!ok_ || number == 0) return;
    target.track = uint8_t(number - 1);
    int slot = 0;
    while (slot < kNumLockSlots && f.name != SlotName(p_.tracks[target.track].engine, slot)) ++slot;
    target.slot = uint8_t(slot);
    if (slot == kNumLockSlots || !AddTarget(macro, target)) Newer();
}

// Without a rest position, the macros have put the knob where the file says it is.
void Reader::Finish() {
    ThrowLane& lane = p_.lane;  // nothing beyond its end, and nothing at all if nothing is held
    for (int i = 0; i < kLaneSteps; ++i)
        if (i >= lane.length || lane.held[i] == 0) lane.held[i] = 0, lane.amount[i] = 0;
    if (lane.Any() == 0) lane = ThrowLane();
    // A track that does not say is on the pattern of the current scene.
    for (int t = 0; t < kNumTracks; ++t)
        if (!(hasPattern_ >> t & 1)) p_.tracks[t].activePattern = p_.scenes[p_.activeScene].patternIdx[t];
    for (int t = 0; t < kNumTracks; ++t)
        for (int slot = 0; slot < kPatternSlots; ++slot)
            if (!(hasOverlap_ >> (t * kPatternSlots + slot) & 1))
                p_.tracks[t].patterns[slot].overlap = PlainOverlap(p_.tracks[t].patterns[slot]);
    for (Macro& macro : p_.macros)
        for (int i = 0; i < macro.count; ++i) {
            MacroTarget& t = macro.targets[i];
            if (t.rest != kNoRest) continue;
            const ProjectTrack& track = p_.tracks[t.track];
            const float knob = t.slot < kNumParams    ? track.params[t.slot]
                               : t.slot == kLockLevel ? track.level
                               : t.slot == kLockPan   ? track.pan
                                                      : track.sendB;
            t.rest = knob - MacroOffset(p_.macros, t.track, t.slot);
        }
}

size_t KeyEnd(const std::string& line) { return std::min(line.find(' '), line.size()); }

// The engine decides which names the knobs of a track have, so these are read before everything else.
void Reader::ReadEngine(const std::string& line) {
    const size_t end = KeyEnd(line);
    Record r;
    if (line.compare(0, end, "track") != 0) return;
    if (!Split(line, end, r)) return Damaged();
    if (!Which(r, {kNumTracks})) return;
    const int t = r.which[0] - 1;
    ProjectTrack& track = p_.tracks[t];
    for (const Field& f : r.fields)
        if (f.name == "engine") Name(f.value, track.engine, kEngines);
    for (int i = 0; i < kNumParams; ++i) track.params[i] = DefaultParam(track.engine, t, i);
}

void Reader::Throws(const std::string& text, uint32_t& held) {
    for (size_t at = 0; at <= text.size();) {
        const size_t comma = std::min(text.size(), text.find(',', at));
        const std::string name = text.substr(at, comma - at);
        int id = 0;
        while (id < kNumThrows && name != kThrows[id]) ++id;
        if (id == kNumThrows) Newer();
        else held |= 1u << id;
        at = comma + 1;
    }
}

void Reader::ReadLine(const std::string& line) {
    const size_t end = KeyEnd(line);
    const std::string key = line.substr(0, end);
    static constexpr const char* kKeys[] = {"meta", "tempo", "repeat", "key", "song", "scene", "fx",
                                            "track", "param", "file", "patch", "pattern", "step", "macro", "lane", "throw"};
    bool known = false;
    for (const char* k : kKeys) known |= key == k;
    if (key.empty()) return;
    if (!known) return Newer();
    Record r;
    if (!Split(line, end, r)) return Damaged();

    if (key == "meta") {
        if (!Which(r, {})) return;
        for (const Field& f : r.fields) {
            if (f.name == "title") Text(f.value, p_.title);
            else if (f.name == "author") Text(f.value, p_.author);
            else Newer();
        }
    } else if (key == "tempo") {
        if (!Which(r, {})) return;
        for (const Field& f : r.fields) {
            if (f.name == "bpm") Float(f.value, p_.bpm, kSeqMinBpm, kSeqMaxBpm);
            else if (f.name == "swing") Float(f.value, p_.swing, 0.0f, kSeqMaxSwing);
            else Newer();
        }
    } else if (key == "repeat") {
        if (!Which(r, {})) return;
        for (const Field& f : r.fields) {
            if (f.name == "rate") Name(f.value, p_.repeatRate, kRates);
            else if (f.name == "gate") Float(f.value, p_.repeatGate, 0.0f, 1.0f);
            else if (f.name == "velocity") Float(f.value, p_.repeatVelocity, 0.0f, 1.0f);
            else if (f.name == "order") Name(f.value, p_.arp.order, kArpOrders);
            else if (f.name == "octaves") Int(f.value, p_.arp.octaves, 1, kMaxArpOctaves, Room);
            else if (f.name == "hold") Name(f.value, p_.arp.hold, kOffOn);
            else if (f.name == "strum") Int(f.value, p_.arp.strumMs, 0, kMaxStrumMs, Room);
            else if (f.name == "strumorder") Name(f.value, p_.arp.strumDown, kStrumOrders);
            else Newer();
        }
    } else if (key == "key") {
        if (!Which(r, {})) return;
        for (const Field& f : r.fields) {
            if (f.name == "root") Name(f.value, p_.brain.root, kRoots);
            else if (f.name == "scale") Name(f.value, p_.brain.scale, kScales);
            else if (f.name == "chord") Name(f.value, p_.brain.chord, kChords);
            else if (f.name == "follow") Tracks(f.value, p_.brain.followMask);
            else if (f.name == "brain") Name(f.value, p_.brain.on, kOffOn);
            else Newer();
        }
    } else if (key == "song") {
        if (!Which(r, {})) return;
        int scene = p_.activeScene + 1;
        for (const Field& f : r.fields) {
            if (f.name == "scene") Int(f.value, scene, 1, kNumScenes, Room);
            else if (f.name == "quantize") Name(f.value, p_.quantize, kQuantize);
            else if (f.name == "chain") Name(f.value, p_.songChain, kOffOn);
            else if (f.name == "muted") Tracks(f.value, p_.muted);
            else Newer();
        }
        p_.activeScene = uint8_t(scene - 1);
    } else if (key == "scene") {
        if (!Which(r, {kNumScenes})) return;
        SceneSlot& scene = p_.scenes[r.which[0] - 1];
        for (const Field& f : r.fields) {
            if (f.name == "muted") Tracks(f.value, scene.mutedMask);
            else if (f.name == "bars") Int(f.value, scene.bars, 1, 255, Room);
            else if (f.name == "chain") Name(f.value, scene.inChain, kOffOn);
            else if (f.name == "patterns") Patterns(f.value, scene.patternIdx);
            else Newer();
        }
    } else if (key == "lane") {
        if (!Which(r, {})) return;
        for (const Field& f : r.fields) {
            int id = 0;
            while (id < kThrowPads && !(ThrowNeedsTracks(id) && f.name == kThrows[id])) ++id;
            if (f.name == "length") Int(f.value, p_.lane.length, 1, kLaneSteps, Room);
            else if (f.name == "drums") Tracks(f.value, p_.lane.drums);
            else if (id < kThrowPads) Tracks(f.value, p_.lane.tracks[id]);
            else Newer();
        }
    } else if (key == "throw") {
        if (!Which(r, {kLaneSteps})) return;
        const int step = r.which[0] - 1;
        for (const Field& f : r.fields) {
            float amount = 0.0f;
            if (f.name == "amount") {
                Float(f.value, amount, 0.0f, 1.0f);
                p_.lane.amount[step] = uint8_t(amount * 255.0f + 0.5f);
            } else if (f.name == "on") {
                Throws(f.value, p_.lane.held[step]);
            } else {
                Newer();
            }
        }
    } else if (key == "fx") {
        if (!Which(r, {})) return;
        for (const Field& f : r.fields) {
            int slot = 0;
            while (slot < kNumFxParams && f.name != kFx[slot]) ++slot;
            Choice choice;
            if (slot == kNumFxParams) Newer();
            else Knob(f.value, p_.fx[slot], FxChoiceOf(slot, choice) ? &choice : nullptr);
        }
    } else if (key == "macro") {
        if (!Which(r, {kNumMacros})) return;
        Macro& macro = p_.macros[r.which[0] - 1];
        for (const Field& f : r.fields) {
            if (f.name == "value") Float(f.value, macro.value, 0.0f, 1.0f);
            else Target(f, macro);
        }
    } else if (key == "pattern" || key == "step") {
        const bool step = key == "step";
        if (step ? !Which(r, {kNumTracks, kPatternSlots, kSeqSteps}) : !Which(r, {kNumTracks, kPatternSlots})) return;
        ProjectTrack& track = p_.tracks[r.which[0] - 1];
        SeqTrackPattern& pattern = track.patterns[r.which[1] - 1];
        if (step) {
            SeqStep s;
            s.active = true;
            for (const Field& f : r.fields) Step(f, s, track.engine);
            pattern.steps[r.which[2] - 1] = s;
            return;
        }
        for (const Field& f : r.fields) {
            if (f.name == "length") Int(f.value, pattern.length, 1, kSeqSteps, Room);
            else if (f.name == "euclid") Int(f.value, pattern.euclidK, 0, kSeqSteps, Room);
            else if (f.name == "rotate") Int(f.value, pattern.euclidRotate, 0, kSeqSteps - 1, Room);
            else if (f.name == "tight") Int(f.value, pattern.tight, 0, 100, Fixed);
            else if (f.name == "overlap") {
                Name(f.value, pattern.overlap, kOffOn);
                hasOverlap_ |= 1u << ((r.which[0] - 1) * kPatternSlots + r.which[1] - 1);
            } else Newer();
        }
    } else {
        if (!Which(r, {kNumTracks})) return;
        ProjectTrack& track = p_.tracks[r.which[0] - 1];
        if (key == "file") {
            const auto has = [&](const char* name) {
                return std::any_of(r.fields.begin(), r.fields.end(), [&](const Field& f) { return f.name == name; });
            };
            track.check.known = has("bytes") && has("crc32");
        }
        for (const Field& f : r.fields) {
            if (key == "track") {
                if (f.name == "pattern") hasPattern_ |= uint8_t(1u << (r.which[0] - 1));
                Track(f, track);
            } else if (key == "file") {
                File(f, track);
            } else if (key == "patch") {
                const EngineId engine = PatchEngine(f.name);
                if (engine == EngineId::Count) Newer();
                else if (!ReadPatchHex(f.value, engine, track.patch)) Damaged();
                else track.hasPatch = true;
            } else {
                int slot = 0;
                while (slot < kNumParams && f.name != SlotName(track.engine, slot)) ++slot;
                Choice choice;
                if (slot == kNumParams) Newer();
                else Knob(f.value, track.params[slot], ChoiceOf(track.engine, slot, choice) ? &choice : nullptr);
            }
        }
    }
}

// One "sound" line. False if it is damaged. A sound of an unknown engine is left out.
bool ReadSound(const std::string& line, SoundList& list) {
    const size_t end = KeyEnd(line);
    if (end == 0) return true;
    if (line.compare(0, end, "sound") != 0) return list.fromNewer = true;
    Record r;
    if (!Split(line, end, r) || !r.which.empty()) return false;

    Sound sound;
    const char* const* engine = nullptr;
    const Field* patch = nullptr;
    for (const Field& f : r.fields) {
        if (f.name == "engine") {
            engine = std::find_if(std::begin(kEngines), std::end(kEngines), [&](const char* e) { return f.value == e; });
            if (engine == std::end(kEngines)) return list.fromNewer = true;
            sound.engine = EngineId(engine - std::begin(kEngines));
        } else if (PatchEngine(f.name) != EngineId::Count) {
            patch = &f;
        }
    }
    if (!engine) return false;
    if (patch) {
        if (PatchEngine(patch->name) != sound.engine || !ReadPatchHex(patch->value, sound.engine, sound.patch)) return false;
        sound.hasPatch = true;
    }
    for (int i = 0; i < kNumParams; ++i)
        sound.params[i] = patch && i < 4 ? PatchParam(sound.patch, i) : DefaultParam(sound.engine, 0, i);

    bool good = true;
    for (const Field& f : r.fields) {
        if (f.name == "engine" || &f == patch) continue;
        if (f.name == "name" || f.name == "category" || f.name == "about") {
            for (char c : f.value) good &= uint8_t(c) >= 32;
            if (f.name == "name") sound.name = f.value;
            else if (f.name == "category") sound.category = f.value;
            else sound.about = f.value;
        } else if (f.name == "trim") {
            good &= ParseFloat(f.value, sound.trim, -kMaxTrimDb, kMaxTrimDb);
        } else if (f.name == "file") {
            for (char c : f.value) good &= uint8_t(c) >= 32;
            good &= !f.value.empty() && f.value.size() < size_t(kMaxFileName) && StaysBelow(f.value);
            sound.file = f.value;
        } else if (f.name == "mono") {
            good &= f.value == kOffOn[0] || f.value == kOffOn[1];
            sound.mono = f.value == kOffOn[1];
        } else {
            int slot = 0;
            while (slot < kNumParams && (slot == kFxSend || f.name != SlotName(sound.engine, slot))) ++slot;
            Choice choice;
            if (slot == kNumParams) list.fromNewer = true;
            else if (!ChoiceOf(sound.engine, slot, choice)) good &= ParseFloat(f.value, sound.params[slot], 0.0f, 1.0f);
            else {
                // The reader of projects knows how choices are stored.
                ProjectData scratch;
                Reader reader(scratch);
                reader.Knob(f.value, sound.params[slot], &choice);
                good &= reader.Ok();
                list.fromNewer |= scratch.fromNewer;
            }
        }
    }
    if (!good || sound.name.empty() || sound.name.size() >= size_t(kMaxSoundName)) return false;
    if (NeedsFile(sound.engine) == sound.file.empty()) return false;
    list.sounds.push_back(std::move(sound));
    return true;
}

int HexDigit(char c) {
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}

// Calls use(line) for every line between the first and "end". False if use says so or if "end" is missing,
// which means that the file was cut off.
template <typename Use>
bool ForEachLine(const std::string& text, Use&& use) {
    bool first = true;
    for (size_t at = 0; at < text.size();) {
        const size_t newline = text.find('\n', at);
        if (newline == std::string::npos) return false;
        std::string line = text.substr(at, newline - at);
        at = newline + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();  // edited on Windows
        if (!first && line == "end") return true;
        if (!first && !use(line)) return false;
        first = false;
    }
    return false;
}
}  // namespace

bool ReadPatchHex(const std::string& hex, EngineId engine, EnginePatch& patch) {
    if (hex.size() != size_t(kPatchBytes) * 2) return false;
    for (size_t i = 0; i < size_t(kPatchBytes); ++i) {
        const int high = HexDigit(hex[2 * i]), low = HexDigit(hex[2 * i + 1]);
        if (high < 0 || low < 0) return false;
        patch.bytes[i] = uint8_t(high << 4 | low);
    }
    patch.engine = engine;
    LimitPatch(patch);
    return true;
}

bool IsPlainFileName(const std::string& name) {
    return IsPathBelow(name) && name.find('/') == std::string::npos;
}

bool IsPathBelow(const std::string& path) { return path.size() < size_t(kMaxFileName) && StaysBelow(path); }

const char* FileNameOf(const char* path) {
    const char* slash = std::strrchr(path, '/');
    return slash ? slash + 1 : path;
}

// Knobs are always written, even where they have their default. Steps and patterns leave defaults out, because
// there are many of them, and so do unused macros.
std::string WriteProject(const ProjectData& p) {
    std::string out;
    out.reserve(16384);
    out += "monad-project " + std::to_string(kVersion) + "\n";
    if (p.title[0] || p.author[0]) {
        LineWriter line(out, "meta");
        if (p.title[0]) line.Text("title", p.title);
        if (p.author[0]) line.Text("author", p.author);
    }
    {
        LineWriter line(out, "tempo");
        line.Float("bpm", p.bpm);
        line.Float("swing", p.swing);
    }
    {
        LineWriter line(out, "repeat");
        line.Add("rate", kRates[int(p.repeatRate)]);
        line.Float("gate", p.repeatGate);
        line.Float("velocity", p.repeatVelocity);
        const ArpSettings usual;
        if (p.arp.order != usual.order) line.Add("order", kArpOrders[int(p.arp.order)]);
        if (p.arp.octaves != usual.octaves) line.Int("octaves", p.arp.octaves);
        if (p.arp.hold) line.Add("hold", "on");
        if (p.arp.strumMs != 0) line.Int("strum", p.arp.strumMs);
        if (p.arp.strumDown) line.Add("strumorder", "down");
    }
    {
        LineWriter line(out, "key");
        line.Add("root", kRoots[p.brain.root % 12]);
        line.Add("scale", kScales[int(p.brain.scale)]);
        line.Add("chord", kChords[int(p.brain.chord)]);
        line.Tracks("follow", p.brain.followMask);
        if (p.brain.on) line.Add("brain", kOffOn[1]);  // left out, an older program can still save the project
    }
    {
        LineWriter line(out, "song");
        line.Int("scene", p.activeScene + 1);
        line.Add("quantize", kQuantize[int(p.quantize)]);
        line.Add("chain", kOffOn[p.songChain]);
        line.Tracks("muted", p.muted);
    }
    for (int i = 0; i < kNumScenes; ++i) {
        const SceneSlot& s = p.scenes[i];
        std::string slots;
        for (uint8_t slot : s.patternIdx) slots += (slots.empty() ? "" : ",") + std::to_string(slot + 1);
        LineWriter line(out, "scene", {i + 1});
        line.Tracks("muted", s.mutedMask);
        line.Int("bars", s.bars);
        line.Add("chain", kOffOn[s.inChain]);
        line.Add("patterns", slots);
    }
    if (p.lane.Any() != 0) {
        const uint32_t any = p.lane.Any();
        {
            LineWriter line(out, "lane");
            line.Int("length", p.lane.length);
            if (any >> kDrumThrows != 0) line.Tracks("drums", p.lane.drums);
            for (int id = 0; id < kThrowPads; ++id)
                if (ThrowNeedsTracks(id) && (any >> id & 1)) line.Tracks(kThrows[id], p.lane.tracks[id]);
        }
        for (int i = 0; i < p.lane.length; ++i) {
            if (p.lane.held[i] == 0) continue;
            std::string on;
            for (int id = 0; id < kNumThrows; ++id)
                if (p.lane.held[i] >> id & 1) on += (on.empty() ? "" : ",") + std::string(kThrows[id]);
            LineWriter line(out, "throw", {i + 1});
            line.Lock("amount", p.lane.amount[i]);
            line.Add("on", on);
        }
    }
    for (const char* group : {"clouds.", "delay.", "pump."}) {
        LineWriter line(out, "fx");
        for (int i = 0; i < kNumFxParams; ++i) {
            Choice choice;
            if (std::strncmp(kFx[i], group, std::strlen(group)) != 0) continue;
            if (FxChoiceOf(i, choice)) line.Pick(kFx[i], choice, p.fx[i]);
            else line.Float(kFx[i], p.fx[i]);
        }
    }
    for (int i = 0; i < kNumMacros; ++i) {
        const Macro& macro = p.macros[i];
        if (macro.count == 0 && macro.value == 0.0f) continue;  // so older programs still know everything in the file
        LineWriter line(out, "macro", {i + 1});
        line.Float("value", macro.value);
        for (int k = 0; k < macro.count; ++k) {
            const MacroTarget& target = macro.targets[k];
            char text[64];
            std::snprintf(text, sizeof text, "%d:%.9g:%.9g", target.track + 1, double(target.depth), double(target.rest));
            line.Add(SlotName(p.tracks[target.track].engine, target.slot), text);
        }
    }
    for (int t = 0; t < kNumTracks; ++t) {
        const ProjectTrack& track = p.tracks[t];
        {
            LineWriter line(out, "track", {t + 1});
            line.Add("engine", kEngines[int(track.engine)]);
            line.Int("pattern", track.activePattern + 1);
            line.Float("level", track.level);
            line.Float("pan", track.pan);
            line.Float("sendb", track.sendB);
            line.Float("pump", track.pump);
            if (track.trim != 0.0f) line.Float("trim", track.trim);  // so older programs still know everything
            if (track.sound[0]) line.Text("sound", track.sound);
        }
        {
            LineWriter line(out, "param", {t + 1});
            for (int i = 0; i < kNumParams; ++i) {
                Choice choice;
                // So that older programs still know everything in a file that does not use them.
                if (i >= kEnvAmt && track.params[i] == DefaultParam(track.engine, t, i)) continue;
                if (ChoiceOf(track.engine, i, choice)) line.Pick(SlotName(track.engine, i), choice, track.params[i]);
                else line.Float(SlotName(track.engine, i), track.params[i]);
            }
        }
        if (track.file[0]) {
            LineWriter line(out, "file", {t + 1});
            line.Text("path", track.file);
            line.Add("mono", kOffOn[track.downmix]);
            if (track.check.known) {
                char crc[16];
                std::snprintf(crc, sizeof crc, "%08x", unsigned(track.check.crc));
                line.Add("bytes", std::to_string(track.check.bytes));
                line.Add("crc32", crc);
            }
        }
        if (track.hasPatch) {
            LineWriter(out, "patch", {t + 1}).Add(kEngines[int(track.patch.engine)], PatchHex(track.patch));
        }
        for (int slot = 0; slot < kPatternSlots; ++slot) {
            const SeqTrackPattern& pattern = track.patterns[slot];
            const SeqTrackPattern d;
            const bool overlap = pattern.overlap != PlainOverlap(pattern);
            if (pattern.length != d.length || pattern.euclidK != d.euclidK || pattern.euclidRotate != d.euclidRotate ||
                pattern.tight != d.tight || overlap) {
                LineWriter line(out, "pattern", {t + 1, slot + 1});
                line.Int("length", pattern.length);
                line.Int("euclid", pattern.euclidK);
                line.Int("rotate", pattern.euclidRotate);
                if (pattern.tight != d.tight) line.Int("tight", pattern.tight);
                if (overlap) line.Add("overlap", kOffOn[pattern.overlap]);
            }
            for (int i = 0; i < kSeqSteps; ++i)
                WriteStep(out, pattern.steps[i], track.engine, t + 1, slot + 1, i + 1);
        }
    }
    out += "end\n";  // shows that the file is complete
    return out;
}

LoadError ReadSounds(const std::string& text, SoundList& list) {
    const std::string mark = "monad-sounds ";
    const std::string first = text.substr(0, std::min<size_t>(text.find_first_of("\r\n"), 64));
    int version = 0;
    if (first.compare(0, mark.size(), mark) != 0 || !ToInt(first.substr(mark.size()), version) || version < 1)
        return LoadError::BadProject;
    if (version > kSoundsVersion) return LoadError::Unsupported;
    SoundList parsed;
    if (!ForEachLine(text, [&](const std::string& line) { return ReadSound(line, parsed); }))
        return LoadError::BadProject;
    list = std::move(parsed);
    return LoadError::None;
}

std::string WriteSounds(const SoundList& list) {
    std::string out = "monad-sounds " + std::to_string(kSoundsVersion) + "\n";
    for (const Sound& sound : list.sounds) {
        LineWriter line(out, "sound");
        line.Add("engine", kEngines[int(sound.engine)]);
        if (!sound.category.empty()) line.Text("category", sound.category.c_str());
        line.Text("name", sound.name.c_str());
        if (!sound.file.empty()) line.Text("file", sound.file.c_str());
        if (sound.mono) line.Add("mono", kOffOn[1]);
        for (int i = 0; i < kNumParams; ++i) {
            Choice choice;
            if (i == kFxSend) continue;
            if (i >= kEnvAmt && sound.params[i] == DefaultParam(sound.engine, 0, i)) continue;
            if (ChoiceOf(sound.engine, i, choice)) line.Pick(SlotName(sound.engine, i), choice, sound.params[i]);
            else line.Float(SlotName(sound.engine, i), sound.params[i]);
        }
        if (sound.trim != 0.0f) line.Float("trim", sound.trim);
        if (sound.hasPatch) {
            line.Add(kEngines[int(sound.engine)], PatchHex(sound.patch));
        }
        if (!sound.about.empty()) line.Text("about", sound.about.c_str());
    }
    return out + "end\n";
}

LoadError ReadProject(const std::string& text, ProjectData& project) {
    const std::string mark = "monad-project ";
    const std::string first = text.substr(0, std::min<size_t>(text.find_first_of("\r\n"), 64));
    int version = 0;
    if (first.compare(0, mark.size(), mark) != 0 || !ToInt(first.substr(mark.size()), version) || version < 1)
        return LoadError::BadProject;
    if (version > kVersion) return LoadError::Unsupported;
    auto parsed = std::make_unique<ProjectData>();
    if (version == 1) {
        bool effects = false;
        if (!ForEachLine(text, [&](const std::string& line) { return ReadProjectV1Line(line, *parsed, effects); }))
            return LoadError::BadProject;
        // FX SEND did nothing before the effects existed, but it was stored as 25 %.
        if (!effects)
            for (ProjectTrack& track : parsed->tracks) track.params[kFxSend] = 0.0f;
        for (ProjectTrack& track : parsed->tracks)
            for (SeqTrackPattern& pattern : track.patterns) pattern.overlap = PlainOverlap(pattern);
    } else {
        for (int t = 0; t < kNumTracks; ++t)
            for (int i = 0; i < kNumParams; ++i) parsed->tracks[t].params[i] = DefaultParam(EngineId::DaisyVa, t, i);
        Reader reader(*parsed);
        if (!ForEachLine(text, [&](const std::string& line) { return reader.ReadEngine(line), reader.Ok(); }) ||
            !ForEachLine(text, [&](const std::string& line) { return reader.ReadLine(line), reader.Ok(); }))
            return LoadError::BadProject;
        reader.Finish();
    }
    project = *parsed;
    return LoadError::None;
}

}  // namespace monad
