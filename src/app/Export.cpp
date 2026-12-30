#include "app/Export.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace monad {

namespace {
constexpr int kTicksPerStep = 24;  // a step is a sixteenth, so 96 per quarter
constexpr int kStepsPerBar = 16;

struct Note {
    uint32_t start, end;  // ticks
    uint8_t note, velocity;
};

void Put(std::string& out, uint32_t value, int bytes) {
    while (bytes-- > 0) out += char(value >> (8 * bytes));
}

// A variable length quantity: seven bits per byte, the last without the top bit.
void PutDelta(std::string& out, uint32_t value) {
    for (int shift = 21; shift > 0; shift -= 7)
        if (value >> shift) out += char(((value >> shift) & 0x7F) | 0x80);
    out += char(value & 0x7F);
}

void PutChunk(std::string& out, std::string events) {
    PutDelta(events, 0);
    events.append("\xFF\x2F\x00", 3);  // end of track
    out += "MTrk";
    Put(out, uint32_t(events.size()), 4);
    out += events;
}

void Meta(std::string& events, uint8_t type, const std::string& data) {
    PutDelta(events, 0);
    events += char(0xFF);
    events += char(type);
    PutDelta(events, uint32_t(data.size()));
    events += data;
}

// The notes of one track as the sequencer plays them: a new note cuts the ones before it, or with OVERLAP only the same one.
// A chord is written with all its notes, also for an engine that plays only one.
std::vector<Note> NotesOf(const ProjectData& p, const std::vector<ExportPart>& parts, int track) {
    std::vector<Note> notes;
    const uint32_t swing = uint32_t(std::max(0.0f, std::min(kSeqMaxSwing, p.swing)) * 0.5f * kTicksPerStep + 0.5f);
    uint32_t step = 0;
    struct Start {
        uint32_t at, length, step;
        bool overlap;
        StepNote note;
    };
    std::vector<Start> starts;
    const auto add = [&](uint32_t start, uint32_t most, const SeqStep& s, const SeqTrackPattern& pattern, bool overlap) {
        for (int n = 0; n < NoteCount(s); ++n) {
            const StepNote& note = NoteAt(s, n);
            const float loose = float(100 - std::min(100, int(pattern.tight))) * 0.01f;
            const int moved = int(start) + int(std::lround(float(note.offset) * loose * float(kTicksPerStep) / float(kOffsetUnits)));
            const uint32_t length = uint32_t(std::max(1, std::min(kMaxGate, int(note.gate)))) * kTicksPerStep / kGateUnits;
            starts.push_back({uint32_t(std::max(0, moved)), std::max(1u, std::min(most, length)), step, overlap, note});
        }
    };
    for (const ExportPart& part : parts) {
        const SeqTrackPattern& pattern = p.tracks[track].patterns[part.pattern[track] % kPatternSlots];
        const int length = std::max(1, std::min(kSeqSteps, int(pattern.length)));
        const bool muted = (part.muted & (1u << track)) != 0;
        for (int i = 0; i < part.bars * kStepsPerBar; ++i, ++step) {
            const SeqStep& s = pattern.steps[step % uint32_t(length)];
            if (!s.active || muted) continue;
            const uint32_t condB = std::max(1, std::min(4, int(s.condB)));
            const uint32_t condA = std::max(1, std::min(int(condB), int(s.condA)));
            if ((step / uint32_t(length)) % condB + 1 != condA) continue;
            const uint32_t at = step * kTicksPerStep + (step % 2 ? swing : 0);
            const bool overlap = pattern.overlap && p.tracks[track].engine != EngineId::DaisyVa && p.tracks[track].engine != EngineId::Plaits;
            const int ratchet = std::max(1, std::min(kMaxRatchet, int(s.ratchet)));
            if (ratchet == 1) {
                add(at, UINT32_MAX, s, pattern, overlap);
                continue;
            }
            const uint32_t sub = kTicksPerStep / uint32_t(ratchet);
            const uint32_t each = uint32_t(kTicksPerStep * 0.65f) / uint32_t(ratchet);
            for (int r = 0; r < ratchet; ++r) add(at + uint32_t(r) * sub, each, s, pattern, overlap);
        }
    }
    std::stable_sort(starts.begin(), starts.end(), [](const Start& a, const Start& b) { return a.at < b.at; });
    std::vector<std::pair<size_t, uint32_t>> open;  // the notes that may sound still, and their steps
    for (const Start& start : starts) {
        const uint8_t pitch = uint8_t(start.note.note & 127);
        size_t kept = 0;
        for (const auto& [i, from] : open) {
            Note& old = notes[i];
            if (old.note == pitch || (!start.overlap && from != start.step)) old.end = std::min(old.end, start.at);
            if (old.end > start.at) open[kept++] = {i, from};
        }
        open.resize(kept);
        open.push_back({notes.size(), start.step});
        notes.push_back({start.at, start.at + start.length, pitch, uint8_t(std::max(1, std::min(127, int(start.note.velocity))))});
    }
    return notes;
}
}  // namespace

std::vector<ExportPart> ExportParts(const ProjectData& p) {
    std::vector<ExportPart> parts;
    if (p.songChain)
        for (const SceneSlot& scene : p.scenes) {
            if (!scene.inChain) continue;
            ExportPart part;
            part.bars = std::max(1, int(scene.bars));
            part.muted = scene.mutedMask;
            std::copy(scene.patternIdx, scene.patternIdx + kNumTracks, part.pattern);
            parts.push_back(part);
        }
    if (!parts.empty()) return parts;
    ExportPart part;
    part.muted = p.muted;
    int longest = 1;
    for (int t = 0; t < kNumTracks; ++t) {
        part.pattern[t] = p.tracks[t].activePattern;
        longest = std::max(longest, int(p.tracks[t].patterns[part.pattern[t] % kPatternSlots].length));
    }
    part.bars = 4 * ((std::min(longest, kSeqSteps) + kStepsPerBar - 1) / kStepsPerBar);
    return {part};
}

std::string WriteMidi(const ProjectData& p) {
    const std::vector<ExportPart> parts = ExportParts(p);
    std::string out = "MThd";
    Put(out, 6, 4);
    Put(out, 1, 2);
    Put(out, 1 + kNumTracks, 2);
    Put(out, 4 * kTicksPerStep, 2);

    std::string tempo;
    std::string micros;
    Put(micros, uint32_t(60000000.0 / std::max(kSeqMinBpm, std::min(kSeqMaxBpm, p.bpm)) + 0.5), 3);
    Meta(tempo, 0x51, micros);
    Meta(tempo, 0x58, std::string("\x04\x02\x18\x08", 4));  // 4/4
    PutChunk(out, std::move(tempo));

    for (int t = 0; t < kNumTracks; ++t) {
        std::string events;
        Meta(events, 0x03, std::string("Track ") + char('A' + t));
        struct Event {
            uint32_t at;
            uint8_t note, velocity;  // 0 ends the note
        };
        std::vector<Event> sorted;
        for (const Note& note : NotesOf(p, parts, t)) {
            sorted.push_back({note.start, note.note, note.velocity});
            sorted.push_back({note.end, note.note, 0});
        }
        std::stable_sort(sorted.begin(), sorted.end(), [](const Event& a, const Event& b) {
            return a.at != b.at ? a.at < b.at : a.velocity == 0 && b.velocity != 0;  // a note ends before the next begins
        });
        uint32_t now = 0;
        for (const Event& e : sorted) {
            PutDelta(events, e.at - now);
            events += char((e.velocity ? 0x90 : 0x80) | t);
            events += char(e.note);
            events += char(e.velocity);
            now = e.at;
        }
        PutChunk(out, std::move(events));
    }
    return out;
}

}  // namespace monad
