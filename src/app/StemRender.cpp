#include "app/StemRender.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <thread>

#include "app/Export.h"
#include "engine/AudioCore.h"
#include "engine/Dx7Voice.h"
#include "engine/SampleVoice.h"
#include "engine/SoundFont.h"

namespace monad {

namespace {
namespace fs = std::filesystem;
constexpr int kTailSeconds = 4;  // for the releases and echoes
constexpr int kStepsPerBar = 16;

bool HasNotes(const ProjectData& p, const std::vector<ExportPart>& parts, int track) {
    for (const ExportPart& part : parts) {
        if (part.muted & (1u << track)) continue;
        const SeqTrackPattern& pattern = p.tracks[track].patterns[part.pattern[track] % kPatternSlots];
        for (int i = 0; i < std::max(1, std::min(kSeqSteps, int(pattern.length))); ++i)
            if (pattern.steps[i].active) return true;
    }
    return false;
}

// What plays in a part when only one track is heard. The source of the pump keeps its notes, without which there
// would be no pumping, and without locks that could turn it up.
void Fill(const ProjectData& p, const ExportPart& part, int heard, int pumpSource, SeqTrackPattern* out) {
    for (int t = 0; t < kNumTracks; ++t) {
        out[t] = SeqTrackPattern();
        if ((part.muted & (1u << t)) || (t != heard && t != pumpSource)) continue;
        out[t] = p.tracks[t].patterns[part.pattern[t] % kPatternSlots];
        if (t != heard)
            for (SeqStep& step : out[t].steps)
                for (StepLock& lock : step.locks) lock = {};
    }
}

void Send(AudioCore& core, const AudioEvent& event) {
    float block[2 * kAudioFrames];
    while (!core.Send(event)) core.Process(block, kAudioFrames);
}

bool Load(AudioCore& core, const StemJob& job, int track) {
    const ProjectTrack& t = job.project.tracks[track];
    const LoadedFile& file = job.files[track];
    if (t.engine == EngineId::Sampler) return core.BeginSwap<SampleVoice>(track, t.params, file.sample);
    if (t.engine == EngineId::SoundFont) return core.BeginSwap<SoundFontVoice>(track, t.params, file.font);
    if (t.engine == EngineId::MsfaDx7 && t.hasPatch) return core.BeginSwap<Dx7Voice>(track, t.params, t.patch);
    return core.SwapEngine(track, t.engine, t.params);
}

void Put(std::string& out, uint32_t value, int bytes) {
    for (int i = 0; i < bytes; ++i) out += char(value >> (8 * i));
}

std::string WavHeader(uint32_t frames) {
    std::string h = "RIFF";
    Put(h, 36 + frames * 4, 4);
    h += "WAVEfmt ";
    Put(h, 16, 4);
    Put(h, 1, 2);  // PCM
    Put(h, 2, 2);
    Put(h, kSampleRate, 4);
    Put(h, kSampleRate * 4, 4);
    Put(h, 4, 2);
    Put(h, 16, 2);
    h += "data";
    Put(h, frames * 4, 4);
    return h;
}

bool RenderTrack(const StemJob& job, const std::vector<ExportPart>& parts, int heard, std::ostream& out,
                 const std::atomic<bool>& cancel) {
    const ProjectData& p = job.project;
    const auto core = std::make_unique<AudioCore>();
    float block[2 * kAudioFrames];
    for (int i = 0; i < kNumFxParams; ++i) Send(*core, {AudioEvent::Type::Fx, 0, uint8_t(i), p.fx[i]});
    for (int t = 0; t < kNumTracks; ++t) {
        const ProjectTrack& track = p.tracks[t];
        if (!Load(*core, job, t)) return false;
        for (int i = 0; i < kNumParams; ++i) Send(*core, {AudioEvent::Type::Param, uint8_t(t), uint8_t(i), track.params[i]});
        Send(*core, {AudioEvent::Type::TrackLevel, uint8_t(t), 0, t == heard ? track.level : 0.0f});
        Send(*core, {AudioEvent::Type::TrackPan, uint8_t(t), 0, track.pan});
        Send(*core, {AudioEvent::Type::TrackSendB, uint8_t(t), 0, track.sendB});
        Send(*core, {AudioEvent::Type::TrackPump, uint8_t(t), 0, track.pump});
        Send(*core, {AudioEvent::Type::TrackTrim, uint8_t(t), 0, track.trim});
    }
    // Let the engines and levels arrive before the first note.
    for (int i = 0; i < 40; ++i) {
        core->Process(block, kAudioFrames);
        core->DrainRetired();
    }

    const int pumpSource = int(PumpSource(p.fx[kPumpSource]));
    const auto state = std::make_unique<PatternState>();
    const auto next = std::make_unique<PatternSwitch>();
    state->bpm = p.bpm;
    state->swing = p.swing;
    Fill(p, parts[0], heard, pumpSource, state->tracks);
    state->playing = true;
    state->restartCounter = 1;
    core->SetPattern(*state);

    // The switch to the part after this one, or to silence, is handed over ahead of time.
    uint32_t end = 0;
    size_t part = 0;
    const auto plan = [&] {
        end += uint32_t(parts[part].bars * kStepsPerBar);
        ++next->id;
        next->atStep = end;
        next->trackMask = 0xFF;
        if (part + 1 < parts.size())
            Fill(p, parts[part + 1], heard, pumpSource, next->tracks);
        else
            for (SeqTrackPattern& pattern : next->tracks) pattern = SeqTrackPattern();
        for (int t = 0; t < kNumTracks; ++t)
            next->source[t] = uint8_t(state->source[t] + (SamePattern(state->tracks[t], next->tracks[t]) ? 0 : 1));
        core->SetPatternSwitch(*next);
    };
    plan();

    uint32_t frames = 0;
    int tail = int(kTailSeconds * kSampleRate);
    std::string bytes;
    out << WavHeader(0);
    while (tail > 0) {
        if (cancel.load(std::memory_order_relaxed)) return false;
        core->Process(block, kAudioFrames);
        core->DrainRetired();
        bytes.clear();
        for (float v : block) Put(bytes, uint32_t(int(std::lround(std::max(-1.0f, std::min(1.0f, v)) * 32767.0f))), 2);
        out.write(bytes.data(), std::streamsize(bytes.size()));
        frames += uint32_t(kAudioFrames);
        if (!state->playing) {
            tail -= int(kAudioFrames);
            continue;
        }
        if (core->SwitchedId() != next->id) continue;
        std::copy(next->tracks, next->tracks + kNumTracks, state->tracks);
        std::copy(next->source, next->source + kNumTracks, state->source);
        state->switchId = next->id;
        if (++part < parts.size()) {
            core->SetPattern(*state);
            plan();
        } else {
            state->playing = false;  // releases what is still held
            core->SetPattern(*state);
        }
    }
    out.seekp(0);
    out << WavHeader(frames);
    return out.good();
}
}  // namespace

bool RenderStems(const StemJob& job, std::atomic<int>& percent, const std::atomic<bool>& cancel) {
    EnableFlushToZero();
    const std::vector<ExportPart> parts = ExportParts(job.project);
    std::error_code error;
    fs::create_directories(fs::u8path(job.folder), error);
    for (int t = 0; t < kNumTracks; ++t) {
        percent = t * 100 / kNumTracks;
        const fs::path path = fs::u8path(job.folder) / ("track" + std::to_string(t + 1) + ".wav");
        if (!HasNotes(job.project, parts, t)) {
            fs::remove(path, error);  // of an export before
            continue;
        }
        fs::path unfinished = path;
        unfinished += ".tmp";
        std::ofstream out(unfinished, std::ios::binary | std::ios::trunc);
        const bool good = out && RenderTrack(job, parts, t, out, cancel);
        out.close();
        if (good && !out.fail()) {
            error.clear();
            fs::rename(unfinished, path, error);
        }
        if (!good || out.fail() || error) {
            fs::remove(unfinished, error);
            return false;
        }
    }
    percent = 100;
    return true;
}

}  // namespace monad
