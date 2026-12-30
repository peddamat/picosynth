#include "app/Export.h"

#include <algorithm>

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

// The notes of one track as the sequencer plays them: a new note cuts the one before it.
std::vector<Note> NotesOf(const ProjectData& p, const std::vector<ExportPart>& parts, int track) {
    std::vector<Note> notes;
    const uint32_t swing = uint32_t(std::max(0.0f, std::min(kSeqMaxSwing, p.swing)) * 0.5f * kTicksPerStep + 0.5f);
    uint32_t step = 0;
    const auto add = [&](uint32_t start, uint32_t length, const SeqStep& s) {
        if (!notes.empty() && notes.back().end > start) notes.back().end = start;
        notes.push_back({start, start + std::max(1u, length), uint8_t(s.note & 127),
                         uint8_t(std::max(1, std::min(127, int(s.velocity))))});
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
            const uint32_t gate = uint32_t(std::max(1, std::min(kMaxGate, int(s.gate)))) * kTicksPerStep / kGateUnits;
            const int ratchet = std::max(1, std::min(kMaxRatchet, int(s.ratchet)));
            if (ratchet == 1) {
                add(at, gate, s);
                continue;
            }
            const uint32_t sub = kTicksPerStep / uint32_t(ratchet);
            const uint32_t each = std::min(gate, uint32_t(kTicksPerStep * 0.65f) / uint32_t(ratchet));
            for (int r = 0; r < ratchet; ++r) add(at + uint32_t(r) * sub, each, s);
        }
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
        uint32_t now = 0;
        for (const Note& note : NotesOf(p, parts, t)) {
            PutDelta(events, note.start - now);
            events += char(0x90 | t);
            events += char(note.note);
            events += char(note.velocity);
            PutDelta(events, note.end - note.start);
            events += char(0x80 | t);
            events += char(note.note);
            events += char(0);
            now = note.end;
        }
        PutChunk(out, std::move(events));
    }
    return out;
}

}  // namespace monad
