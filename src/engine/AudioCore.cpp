#include "engine/AudioCore.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "engine/Params.h"

#if defined(__SSE__) || defined(_M_X64)
#include <xmmintrin.h>
#endif

namespace monad {

void EnableFlushToZero() {
#if defined(__SSE__) || defined(_M_X64)
    _mm_setcsr(_mm_getcsr() | 0x8040);  // flush to zero, denormals are zero
#elif defined(__arm__)
    unsigned fpscr;
    __asm__ volatile("vmrs %0, fpscr" : "=r"(fpscr));
    __asm__ volatile("vmsr fpscr, %0" : : "r"(fpscr | (1u << 24)));
#elif defined(__aarch64__)
    unsigned long fpcr;
    __asm__ volatile("mrs %0, fpcr" : "=r"(fpcr));
    __asm__ volatile("msr fpcr, %0" : : "r"(fpcr | (1ul << 24)));
#endif
}

namespace {
constexpr float kMixGain = 0.7f;
// What the notes of all tracks may cost, as a part of the audio time. The strips, the mixer and both effects take about
// 0.34 on top of it, and the screens want 0.2 of what audio leaves over.
constexpr float kMostNotesLoad = 0.45f;
constexpr float kMeterFall = 0.99900f;  // per control block, 26 dB per second
constexpr float kMeterFloor = 1e-3f;    // -60 dB
constexpr int kMeterBlocks = kSampleRate / int(kControlFrames) / 30;  // between two publishes

void Fall(float& meter, float peak) {
    meter *= kMeterFall;
    if (meter < kMeterFloor) meter = 0.0f;
    if (peak > meter) meter = peak;
}
constexpr float kPreviewVelocity = 0.8f;

constexpr float kVibratoHz = 5.5f, kVibratoSemitones = 0.5f;

float SamplesPerStep(float bpm) {
    return float(kSampleRate) * 15.0f / std::max(kSeqMinBpm, std::min(kSeqMaxBpm, bpm));
}
}  // namespace

AudioCore::AudioCore() {
    masterGain_.Reset(1.0f);
    preview_.gain.Reset(0.7f);
    for (int i = 0; i < kNumFxParams; ++i) SetFx(i, DefaultFxParam(i));
    for (int t = 0; t < kNumTracks; ++t) {
        tracks_[t].activeBank = 0;
        tracks_[t].breakGain.Reset(1.0f);
        for (Smoother& gain : tracks_[t].mixGain) gain.Reset(1.0f);
        spareBank_[t] = 1;
        swapInFlight_[t] = false;
        VoiceEngine* voice = new (tracks_[t].storage[0].data) DaisyVoice();
        tracks_[t].slotPtr[0] = voice;
        voice->Init(float(kSampleRate));
        tracks_[t].strip.Init(float(kSampleRate));
        tracks_[t].strip.SetBypassEnvelope(voice->HasOwnEnvelope());
        tracks_[t].strip.SetBypassFilter(voice->HasOwnFilter());
        tracks_[t].strip.SetFilterEnvelope(voice->WantsFilterEnvelope());
        for (int p = 0; p < kNumParams; ++p) {
            const float def = DefaultParam(EngineId::DaisyVa, t, p);
            baseParams_[t][p] = def;
            Apply({AudioEvent::Type::Param, uint8_t(t), uint8_t(p), def});
        }
        SetBase(t, kLockLevel, kDefaultLevel);
        SetBase(t, kLockPan, kDefaultPan);
        SetBase(t, kLockSendB, 0.0f);
    }
}

AudioCore::~AudioCore() {
    if (preview_.engine) preview_.engine->~VoiceEngine();
    for (int t = 0; t < kNumTracks; ++t) {
        for (int b = 0; b < 2; ++b) {
            if (tracks_[t].slotPtr[b]) {
                tracks_[t].slotPtr[b]->~VoiceEngine();
                tracks_[t].slotPtr[b] = nullptr;
            }
        }
    }
}

void AudioCore::SetPattern(const PatternState& pattern) {
    pattern_.Back() = pattern;
    pattern_.Publish();
}

void AudioCore::SetPatternSwitch(const PatternSwitch& next) {
    switch_.Back() = next;
    switch_.Publish();
}

void AudioCore::SetSlot(int track, int slot, float value) {
    Track& t = tracks_[track];
    if (slot < kNumParams) {
        t.slotPtr[t.pendingBank >= 0 ? uint8_t(t.pendingBank) : t.activeBank]->SetParam(slot, value);
        t.strip.SetParam(slot, value);
    } else if (slot == kLockSendB) {
        t.sendB = value;
        if (!TrackActive(t)) SnapSends(t);
    } else {
        (slot == kLockLevel ? t.level : t.pan) = value;
        SetMixGains(t);
    }
}

// A knob of the user. It also ends a lock on it.
void AudioCore::SetBase(int track, int slot, float value) {
    baseParams_[track][slot] = value;
    lockMask_[track] &= uint16_t(~(1u << slot));
    SetSlot(track, slot, value);
}

void AudioCore::ApplyLocks(int track, const StepLock* locks) {
    for (int i = 0; i < kStepLocks; ++i) {
        const int slot = locks[i].slot;
        if (slot < 0 || slot >= kNumLockSlots) continue;
        SetSlot(track, slot, locks[i].Value01());
        lockMask_[track] |= uint16_t(1u << slot);
    }
}

void AudioCore::RestoreSlots(int track, uint16_t slots) {
    slots &= lockMask_[track];
    for (int slot = 0; slots >> slot != 0; ++slot)
        if (slots >> slot & 1) SetBase(track, slot, baseParams_[track][slot]);
}

void AudioCore::SetMixGains(Track& tr) {
    const float level = LevelGain(tr.level) * tr.trimGain;
    float side[2];
    PanGains(tr.pan, side[0], side[1]);
    for (int c = 0; c < 2; ++c) {
        tr.mixGain[c].Set(level * side[c]);
        if (!TrackActive(tr)) {  // nothing to smooth, and the next note must start at the new level
            tr.mixGain[c].Snap();
            tr.mixGainCur[c] = level * side[c];
        }
    }
}

void AudioCore::SnapSends(Track& tr) {
    tr.send[0].Set(tr.strip.FxSend());
    tr.send[1].Set(tr.sendB);
    for (int b = 0; b < 2; ++b) {
        tr.send[b].Snap();
        tr.sendCur[b] = tr.send[b].Step();
    }
}

void AudioCore::SetFx(int slot, float v) {
    switch (slot) {
        case kFxPosition: clouds_.SetKnob(CloudsFx::kPosition, v); break;
        case kFxSize: clouds_.SetKnob(CloudsFx::kSize, v); break;
        case kFxDensity: clouds_.SetKnob(CloudsFx::kDensity, v); break;
        case kFxTexture: clouds_.SetKnob(CloudsFx::kTexture, v); break;
        case kFxMode: clouds_.SetMode(CloudsMode(FxModeIndex(v))); break;
        case kFxPitch: clouds_.SetPitch(CloudsPitchSemitones(v)); break;
        case kFxFeedback: clouds_.SetKnob(CloudsFx::kFeedback, v); break;
        case kFxReverb: clouds_.SetKnob(CloudsFx::kReverb, v); break;
        case kFxFreeze:
            freezeKnob_ = FreezeOn(v);
            clouds_.SetFreeze(freezeKnob_ || (throwHeld_ >> kFreezeThrow & 1));
            break;
        case kDelayTime: delaySteps_ = DelaySteps(v); break;
        case kDelayFeedback: delay_.SetFeedback(v); break;
        case kDelayTone: delay_.SetTone(v); break;
        case kDelayWidth: delay_.SetWidth(v); break;
        case kCloudsReturn: cloudsReturn_.Set(LevelGain(v)); break;
        case kDelayReturn: delayReturn_.Set(LevelGain(v)); break;
        case kDelayToClouds: delayToClouds_.Set(v); break;
        case kPumpSource: pumpSource_ = PumpSource(v); break;
        case kPumpRelease: pumpStep_ = float(kControlFrames) / (PumpReleaseSeconds(v) * float(kSampleRate)); break;
    }
}

void AudioCore::SetThrows(uint32_t held) {
    const uint32_t changed = held ^ throwHeld_;
    throwHeld_ = held;
    throws_.SetHeld(held & 0xFFFFu);
    for (int g = 0; g < 2; ++g) groupThrows_[g].SetHeld(GroupHeld(held, g));
    if (changed >> kFreezeThrow & 1) clouds_.SetFreeze(freezeKnob_ || (held >> kFreezeThrow & 1));
    if (changed & (1u << kOctaveDown | 1u << kOctaveUp))
        for (Track& tr : tracks_) ApplyBend(tr);
}

void AudioCore::SetThrowAmount(float amount) {
    throws_.SetAmount(amount);
    for (MasterThrows& group : groupThrows_) group.SetAmount(amount);
    throwStrength_ = ThrowStrength(amount);
}

// On every control block, so that a change of the lane is heard at once. The pads and the strip come first: what they
// do decides the amount and the tracks.
void AudioCore::PlayLane(const ThrowLane& lane) {
    const uint32_t step = seq_.StepCount();
    const uint32_t held = seq_.Playing() ? lane.At(step) : 0u;
    const uint8_t amount = held != 0 ? lane.amount[step % lane.length] : uint8_t(0);
    if (held == laneHeld_ && amount == laneAmount_) return;
    const uint32_t starts = held & ~laneHeld_ & ~throwPads_;
    for (int id = 0; id < kThrowPads; ++id)
        if (ThrowNeedsTracks(id) && (starts >> id & 1)) throwTracks_[id] = lane.tracks[id];
    if (starts >> kDrumThrows != 0 && throwPads_ >> kDrumThrows == 0) drumTracks_ = lane.drums;
    laneHeld_ = held;
    laneAmount_ = amount;
    if (throwPads_ == 0) SetThrowAmount(held != 0 ? float(amount) / 255.0f : throwAmount_);
    SetThrows(throwPads_ | laneHeld_);
}

void AudioCore::ApplyBend(Track& tr) {
    const int octave = int(throwHeld_ >> kOctaveUp & 1) - int(throwHeld_ >> kOctaveDown & 1);
    tr.slotPtr[tr.activeBank]->SetPitchBend(tr.bend + tr.vibrato * vibratoNow_ + 12.0f * float(octave));
}

void AudioCore::StepVibrato() {
    vibratoPhase_ += kVibratoHz * float(kControlFrames) / float(kSampleRate);
    if (vibratoPhase_ >= 1.0f) vibratoPhase_ -= 1.0f;
    vibratoNow_ = kVibratoSemitones * std::sin(6.2831853f * vibratoPhase_);
    for (Track& tr : tracks_)
        if (tr.vibrato > 0.0f) ApplyBend(tr);
}

// Runs after the notes of this control block, so the pump is down before the note that starts it is loud.
void AudioCore::StepDucking() {
    const float down = PumpCurve(pumpPhase_);
    pumpPhase_ = std::min(1.0f, pumpPhase_ + pumpStep_);
    for (int t = 0; t < kNumTracks; ++t) {
        Track& tr = tracks_[t];
        float open = 1.0f;
        for (const int id : {int(kDrumBreak), int(kSoloThrow)})
            if ((throwHeld_ >> id & 1) && !(throwTracks_[id] >> t & 1)) open = 1.0f - throwStrength_;
        tr.breakGain.Set(open);
        tr.duckFrom = tr.duckTo;
        tr.duckTo = tr.breakGain.Step() * (t == pumpSource_ ? 1.0f : 1.0f - tr.pump * down);
    }
}

void AudioCore::RenderEffects(float samplesPerStep) {
    float wet[2][kControlFrames];
    const float delayGain = delayReturn_.Step(), across = delayToClouds_.Step(), cloudsGain = cloudsReturn_.Step();
    if (delay_.Process(bus_[1], wet, int(delaySteps_ * samplesPerStep + 0.5f)))
        for (int c = 0; c < 2; ++c)
            for (size_t n = 0; n < kControlFrames; ++n) {
                mix_[c][n] += wet[c][n] * delayGain;
                bus_[0][c][n] += wet[c][n] * across;
            }
    if (clouds_.Process(bus_[0], wet))
        for (int c = 0; c < 2; ++c)
            for (size_t n = 0; n < kControlFrames; ++n) mix_[c][n] += wet[c][n] * cloudsGain;
    std::memset(bus_, 0, sizeof bus_);
}

void AudioCore::MixTrack(Track& tr, const float* left, const float* right) {
    const float* const in[2] = {left, right};
    float sendFrom[2], sendStep[2];
    bool sending[2];
    const int bit = int(&tr - tracks_);
    const auto thrown = [&](int id) { return throwHeld_ >> id & throwTracks_[id] >> bit & 1 ? throwStrength_ : 0.0f; };
    tr.send[0].Set(std::max(tr.strip.FxSend(), thrown(kCloudsThrow)));
    tr.send[1].Set(std::max(tr.sendB, thrown(kDelayThrow)));
    for (int b = 0; b < 2; ++b) {
        sendFrom[b] = tr.sendCur[b];
        tr.sendCur[b] = tr.send[b].Step();
        if (tr.sendCur[b] < 1e-4f) tr.sendCur[b] = 0.0f;  // closed means closed, so the effects can rest
        sendStep[b] = (tr.sendCur[b] - sendFrom[b]) / float(kControlFrames);
        sending[b] = sendFrom[b] > 0.0f || tr.sendCur[b] > 0.0f;
    }
    float peak = 0.0f;
    float (&group)[2][kControlFrames] = group_[drumTracks_ >> bit & 1 ? 0 : 1];
    for (int c = 0; c < 2; ++c) {
        const float next = tr.mixGain[c].Step();
        const float from = tr.mixGainCur[c] * tr.duckFrom, to = next * tr.duckTo;
        const float step = (to - from) / float(kControlFrames);
        for (size_t n = 0; n < kControlFrames; ++n) {
            const float x = in[c][n] * (from + step * float(n + 1));
            group[c][n] += x;
            for (int b = 0; b < 2; ++b)
                if (sending[b]) bus_[b][c][n] += x * (sendFrom[b] + sendStep[b] * float(n + 1));
            peak = std::max(peak, std::fabs(x));
        }
        tr.mixGainCur[c] = next;
    }
    if (peak * kMixGain > tr.meter) tr.meter = peak * kMixGain;
}

// Chords with a long release pile up: the old one still sounds while the new one plays, on every such track. Too much of
// it and the sound card runs dry, which is far worse than a tail that ends early. Notes that are held are never ended.
void AudioCore::LimitNotes() {
    notesLoad_ = 0.0f;
    for (const Track& tr : tracks_)
        if (TrackActive(tr)) notesLoad_ += tr.slotPtr[tr.activeBank]->Load();
    while (notesLoad_ > kMostNotesLoad) {
        VoiceEngine* quietest = nullptr;
        float level = 0.0f;
        for (const Track& tr : tracks_) {
            VoiceEngine* const engine = tr.slotPtr[tr.activeBank];
            const float tail = TrackActive(tr) ? engine->QuietestTail() : -1.0f;
            if (tail < 0.0f) continue;
            const float heard = tr.strip.Muted() ? 0.0f : tail * (tr.mixGain[0].Target() + tr.mixGain[1].Target());
            if (!quietest || heard < level) quietest = engine, level = heard;
        }
        if (!quietest) return;
        const float before = quietest->Load();
        quietest->EndQuietestTail();
        notesLoad_ -= before - quietest->Load();
    }
}

bool AudioCore::TrackActive(const Track& tr) {
    const VoiceEngine* engine = tr.slotPtr[tr.activeBank];
    return engine->HasOwnEnvelope() ? engine->IsActive() : tr.strip.Active();
}

bool AudioCore::SwapEngine(int track, EngineId engine, const float params[kNumParams], const EnginePatch* patch) {
    if (patch && patch->engine == engine) {
        if (engine == EngineId::MsfaDx7) return BeginSwap<Dx7Voice>(track, params, *patch);
        if (engine == EngineId::Kit) return BeginSwap<KitVoice>(track, params, *patch);
        if (engine == EngineId::Poly) return BeginSwap<PolyVoice>(track, params, *patch);
        if (engine == EngineId::DaisyVa) return BeginSwap<DaisyVoice>(track, params, *patch);
        if (engine == EngineId::Plaits) return BeginSwap<PlaitsVoice>(track, params, *patch);
    }
    switch (engine) {
        case EngineId::DaisyVa: return BeginSwap<DaisyVoice>(track, params);
        case EngineId::Plaits: return BeginSwap<PlaitsVoice>(track, params);
        case EngineId::DaisyDrum: return BeginSwap<DaisyDrumVoice>(track, params);
        case EngineId::MsfaDx7: return BeginSwap<Dx7Voice>(track, params);
        case EngineId::Kit: return BeginSwap<KitVoice>(track, params);
        case EngineId::Poly: return BeginSwap<PolyVoice>(track, params);
        default: return false;  // Sampler and SoundFont need their file, so App calls BeginSwap
    }
}

int AudioCore::DrainRetired() {
    int count = 0;
    RetireEvent e{};
    while (retired_.Pop(e)) {
        if (e.track == kPreviewTrack) {
            preview_.engine->~VoiceEngine();
            preview_.engine = nullptr;
            previewUse_ = PreviewUse::Free;
            ++count;
            continue;
        }
        const int t = e.track & 7;
        const int b = e.bank & 1;
        if (tracks_[t].slotPtr[b]) {
            tracks_[t].slotPtr[b]->~VoiceEngine();
            tracks_[t].slotPtr[b] = nullptr;
        }
        spareBank_[t] = uint8_t(b);
        swapInFlight_[t] = false;
        ++count;
    }
    return count;
}

void AudioCore::StopPreview() {
    // With a full queue nothing happens. The caller asks again, because PreviewBusy stays true.
    if (previewUse_ == PreviewUse::Playing && events_.Push({AudioEvent::Type::PreviewStop, 0, 0, 0.0f}))
        previewUse_ = PreviewUse::Stopping;
}

void AudioCore::RenderPreview() {
    Preview& p = preview_;
    if (p.retire && retired_.Push({uint8_t(kPreviewTrack), 0})) p.retire = false;
    if (!p.playing) return;

    if (p.untilNoteOff > 0) {
        p.untilNoteOff -= int(kControlFrames);
        if (p.untilNoteOff <= 0) p.engine->NoteOff(p.note);
    }
    const float level = p.gain.Step();
    const bool active = p.engine->IsActive();
    if (active) {
        float left[kControlFrames], right[kControlFrames];
        p.engine->ProcessStereo(left, right, kControlFrames);
        for (size_t n = 0; n < kControlFrames; ++n) {
            float gain = level;
            if (p.fade >= 0) gain *= float(std::max(0, p.fade - 1 - int(n))) / float(kSwapFadeFrames);
            mix_[0][n] += left[n] * gain;
            mix_[1][n] += right[n] * gain;
        }
    }
    if (p.fade >= 0) {
        p.fade -= int(kControlFrames);
        if (p.fade <= 0 || !active) {
            p.playing = false;
            p.retire = true;
        }
    }
}

void AudioCore::CompleteSwap(int trackIndex) {
    Track& t = tracks_[trackIndex];
    const uint8_t oldBank = t.activeBank;
    t.activeBank = uint8_t(t.pendingBank);
    t.pendingBank = -1;
    t.swapFadeRemaining = 0;
    t.swapFadeTotal = 0;
    t.heldCount = 0;
    t.strip.SetBypassEnvelope(t.slotPtr[t.activeBank]->HasOwnEnvelope());
    t.strip.SetBypassFilter(t.slotPtr[t.activeBank]->HasOwnFilter());
    t.strip.SetFilterEnvelope(t.slotPtr[t.activeBank]->WantsFilterEnvelope());
    t.strip.Reset();
    ApplyBend(t);
    if (!retired_.Push({uint8_t(trackIndex), oldBank})) t.retirePending = int8_t(oldBank);

    if (t.hasDeferredNote) {
        const uint8_t note = t.deferredNote;
        const float vel = t.deferredVel;
        t.hasDeferredNote = false;
        t.held[t.heldCount++] = note;
        t.note = note;
        t.slotPtr[t.activeBank]->NoteOn(note, vel);
        t.strip.NoteOn(vel);
    }
}

void AudioCore::Apply(const AudioEvent& e) {
    const int ti = e.track & 7;
    Track& t = tracks_[ti];
    switch (e.type) {
        case AudioEvent::Type::HearStep:
            if (seq_.Playing()) break;
            RestoreSlots(ti, 0xFFFF);
            t.hearsStep = true;
            break;
        case AudioEvent::Type::HearLock:
            if (!t.hearsStep || e.index >= kNumLockSlots) break;
            SetSlot(ti, e.index, e.value);
            lockMask_[ti] |= uint16_t(1u << e.index);
            break;
        case AudioEvent::Type::NoteOn:
            if (!seq_.Began() && !t.hearsStep) RestoreSlots(ti, 0xFFFF);  // played by hand after the sequencer stopped
            t.hearsStep = false;
            if (ti == pumpSource_) pumpPhase_ = 0.0f;  // also when it is muted
            if (t.pendingBank >= 0) {
                t.hasDeferredNote = true;
                t.deferredNote = e.index;
                t.deferredVel = e.value;
                break;
            }
            if (t.heldCount == Sequencer::kSounding) {
                std::memmove(t.held, t.held + 1, Sequencer::kSounding - 1);
                --t.heldCount;
            }
            t.held[t.heldCount++] = e.index;
            t.note = e.index;
            t.slotPtr[t.activeBank]->NoteOn(e.index, e.value);
            t.strip.NoteOn(e.value);
            break;
        case AudioEvent::Type::NoteOff: {
            if (t.pendingBank >= 0) {
                if (t.hasDeferredNote && t.deferredNote == e.index) t.hasDeferredNote = false;
                break;
            }
            int kept = 0;
            for (int i = 0; i < t.heldCount; ++i)
                if (t.held[i] != e.index) t.held[kept++] = t.held[i];
            t.heldCount = kept;
            t.slotPtr[t.activeBank]->NoteOff(e.index);
            if (kept == 0) {
                t.strip.NoteOff();
            } else if (t.note == e.index) {  // fall back to the note still held on mono engines
                t.note = t.held[kept - 1];
                if (!t.slotPtr[t.activeBank]->PlaysChords())
                    t.slotPtr[t.activeBank]->NoteOn(t.note, 1.0f);
            }
            break;
        }
        case AudioEvent::Type::Param: {
            if (e.index < kNumParams) SetBase(ti, e.index, e.value);
            if (!TrackActive(t)) {
                t.strip.SnapTargets();
                SnapSends(t);
            }
            break;
        }
        case AudioEvent::Type::Mute:
            t.strip.SetMuted(e.value > 0.5f);
            if (!TrackActive(t)) t.strip.SnapTargets();
            break;
        case AudioEvent::Type::TrackLevel:
            SetBase(ti, kLockLevel, e.value);
            break;
        case AudioEvent::Type::TrackPan:
            SetBase(ti, kLockPan, e.value);
            break;
        case AudioEvent::Type::TrackSendB:
            SetBase(ti, kLockSendB, e.value);
            break;
        case AudioEvent::Type::TrackPump:
            t.pump = e.value;
            break;
        case AudioEvent::Type::TrackTrim:
            t.trimGain = TrimGain(e.value);
            SetMixGains(t);
            break;
        case AudioEvent::Type::Throw: {
            const int id = e.index & (kNumThrows - 1);
            const uint32_t bit = 1u << id;
            if (e.value >= 0.0f) (id >= kDrumThrows ? drumTracks_ : throwTracks_[id]) = uint8_t(e.value);
            throwPads_ = e.value < 0.0f ? throwPads_ & ~bit : throwPads_ | bit;
            SetThrowAmount(throwPads_ == 0 && laneHeld_ != 0 ? float(laneAmount_) / 255.0f : throwAmount_);
            SetThrows(throwPads_ | laneHeld_);
            break;
        }
        case AudioEvent::Type::ThrowAmount:
            throwAmount_ = e.value;
            if (throwPads_ != 0 || laneHeld_ == 0) SetThrowAmount(e.value);
            break;
        case AudioEvent::Type::Fx:
            SetFx(e.index, e.value);
            break;
        case AudioEvent::Type::ScopeTrack:
            scopeTrack_ = ti;
            scopeFill_ = -1;
            scopeWait_ = 0;
            scopeWasSilent_ = false;
            break;
        case AudioEvent::Type::SwapEngine:
            t.pendingBank = int8_t(e.index & 1);
            t.hasDeferredNote = false;
            if (!TrackActive(t)) {
                CompleteSwap(ti);
            } else {
                t.swapFadeRemaining = kSwapFadeFrames;
                t.swapFadeTotal = kSwapFadeFrames;
            }
            break;
        case AudioEvent::Type::Panic:
            throwPads_ = laneHeld_ = 0;  // what the lane holds starts again with the next block, if it still plays
            laneAmount_ = 0;
            SetThrowAmount(throwAmount_);
            SetThrows(0);
            throws_.Clear();
            for (MasterThrows& group : groupThrows_) group.Clear();
            pumpPhase_ = 1.0f;
            for (int k = 0; k < kNumTracks; ++k) {
                Track& tr = tracks_[k];
                for (int h = 0; h < tr.heldCount; ++h) {
                    tr.slotPtr[tr.activeBank]->NoteOff(tr.held[h]);
                }
                tr.heldCount = 0;
                tr.hasDeferredNote = false;
                tr.bend = tr.vibrato = 0.0f;
                ApplyBend(tr);
                tr.slotPtr[tr.activeBank]->Panic();
                RestoreSlots(k, 0xFFFF);
                tr.strip.Reset();
            }
            if (preview_.playing) preview_.engine->Panic();
            clouds_.Clear();
            delay_.Clear();
            seq_.Reset();
            seqStep_.store(0, std::memory_order_relaxed);
            break;
        case AudioEvent::Type::MasterVolume:
            masterGain_.Set(e.value < 0.0f ? 0.0f : (e.value > 1.0f ? 1.0f : e.value));
            break;
        case AudioEvent::Type::PitchBend:
            t.bend = e.value;
            ApplyBend(t);
            break;
        case AudioEvent::Type::ModOffset:
            t.strip.SetModOffset(e.value);
            t.slotPtr[t.activeBank]->SetModOffset(std::max(-1.0f, std::min(1.0f, e.value)));
            break;
        case AudioEvent::Type::ModVibrato:
            t.vibrato = std::max(0.0f, std::min(1.0f, e.value));
            ApplyBend(t);
            break;
        case AudioEvent::Type::PreviewStart:
            preview_.playing = true;
            preview_.fade = -1;
            preview_.note = e.index;
            preview_.untilNoteOff = int(e.value * float(kSampleRate));
            preview_.gain.Snap();
            preview_.engine->NoteOn(e.index, kPreviewVelocity);
            break;
        case AudioEvent::Type::PreviewStop:
            if (preview_.playing) preview_.fade = kSwapFadeFrames;
            break;
        case AudioEvent::Type::PreviewLevel:
            preview_.gain.Set(e.value < 0.0f ? 0.0f : (e.value > 1.0f ? 1.0f : e.value));
            break;
        case AudioEvent::Type::Click:
            clickOn_ = e.index != 0;
            clickLevel_ = e.value < 0.0f ? 0.0f : (e.value > 1.0f ? 1.0f : e.value);
            break;
        case AudioEvent::Type::TestTone:
            toneFrames_ = int(e.value * float(kSampleRate));
            toneAt_ = 0;
            break;
    }
}

void AudioCore::Process(float* stereo, size_t frames, SeqTime::Clock::time_point now) {
    for (size_t i = 0; i < frames; ++i) {
        if (mixRead_ == kControlFrames) {
            AudioEvent event;
            while (events_.Pop(event)) Apply(event);
            while (midi_.Pop(event)) Apply(event);

            // The switch first: a pattern that arrives in between has it already, never the other way round.
            const PatternSwitch& next = switch_.Read();
            const PatternState& pat = pattern_.Read();
            // What a switch mutes, before the notes of its step: a track that is silent until then must not start
            // them, and one that comes in plays them from their start.
            const auto applyMutes = [&] {
                if (seq_.SwitchedId() != switchedId_.load(std::memory_order_relaxed)) {
                    for (int t = 0; next.setMutes && t < kNumTracks; ++t)
                        Apply({AudioEvent::Type::Mute, uint8_t(t), 0, next.muted >> t & 1 ? 1.0f : 0.0f});
                    switchedId_.store(seq_.SwitchedId(), std::memory_order_release);
                }
                if (seq_.SwitchedMuteId() != switchedMuteId_.load(std::memory_order_relaxed)) {  // after the scene's
                    for (int t = 0; t < kNumTracks; ++t)
                        Apply({AudioEvent::Type::Mute, uint8_t(t), 0, next.silent >> t & 1 ? 1.0f : 0.0f});
                    switchedMuteId_.store(seq_.SwitchedMuteId(), std::memory_order_release);
                }
            };
            uint8_t oneVoice = 0;
            for (int t = 0; t < kNumTracks; ++t)
                if (!tracks_[t].slotPtr[tracks_[t].activeBank]->PlaysChords()) oneVoice |= uint8_t(1u << t);
            seq_.SetOneVoice(oneVoice);
            seq_.AdvanceBlock(pat, next, kControlFrames, [&](const Sequencer::Trigger& tr) {
                applyMutes();
                const int ti = tr.track & 7;
                if (tr.noteOn && !tr.again) {  // a note ends the locks before it, but REPEATS are one note
                    uint16_t locked = 0;
                    for (int l = 0; tr.locks && l < kStepLocks; ++l)
                        if (tr.locks[l].slot >= 0) locked |= uint16_t(1u << tr.locks[l].slot);
                    RestoreSlots(ti, uint16_t(~locked));
                }
                if (tr.locks) ApplyLocks(ti, tr.locks);
                if (!tr.hasNote) return;
                Apply({tr.noteOn ? AudioEvent::Type::NoteOn : AudioEvent::Type::NoteOff, tr.track, tr.note,
                       tr.velocity});
            });
            applyMutes();
            seqPosition_.store(uint32_t(std::max(0.0, seq_.Position()) * double(kGateUnits)), std::memory_order_relaxed);
            if (seq_.BeatsToGo() != lastBeatsToGo_) {
                lastBeatsToGo_ = seq_.BeatsToGo();
                Publish();
            }
            if (seq_.StepCount() != lastSeqStep_ || seq_.Playing() != lastSeqPlaying_) {
                lastSeqStep_ = seq_.StepCount();
                lastSeqPlaying_ = seq_.Playing();
                if (lastSeqPlaying_ && lastSeqStep_ % 16 == 0) tape_.Bar();
                seqStep_.store(lastSeqStep_, std::memory_order_release);
                // Locks that were erased, or that another pattern had, must not stay on a track without notes.
                for (int t = 0; t < kNumTracks; ++t)
                    if (lockMask_[t] != 0 && lastSeqPlaying_)
                        RestoreSlots(t, uint16_t(~LockedSlots(seq_.TrackOf(pat, next, t))));
                Publish();
            }

            PlayLane(pat.lane);
            StepDucking();
            StepVibrato();
            LimitNotes();
            std::memset(mix_, 0, sizeof mix_);
            std::memset(group_, 0, sizeof group_);
            for (int t = 0; t < kNumTracks; ++t) {
                Track& tr = tracks_[t];
                if (tr.retirePending >= 0 && retired_.Push({uint8_t(t), uint8_t(tr.retirePending)}))
                    tr.retirePending = -1;

                float block[kControlFrames] = {}, right[kControlFrames];
                bool stereoTrack = false;
                Fall(tr.meter, 0.0f);
                const bool sounding = TrackActive(tr);
                if (sounding) {
                    VoiceEngine* engine = tr.slotPtr[tr.activeBank];
                    stereoTrack = engine->IsStereo();
                    if (stereoTrack)
                        engine->ProcessStereo(block, right, kControlFrames);
                    else
                        engine->Process(block, kControlFrames);
                    tr.strip.Process(block, stereoTrack ? right : nullptr, kControlFrames);
                    if (tr.pendingBank >= 0) {
                        const float invTotal = 1.0f / float(tr.swapFadeTotal);
                        for (size_t n = 0; n < kControlFrames; ++n) {
                            const int rem = tr.swapFadeRemaining - 1 - int(n);
                            const float gain = rem > 0 ? float(rem) * invTotal : 0.0f;
                            block[n] *= gain;
                            if (stereoTrack) right[n] *= gain;
                        }
                        tr.swapFadeRemaining -= int(kControlFrames);
                        if (tr.swapFadeRemaining <= 0) CompleteSwap(t);
                    }
                } else if (tr.pendingBank >= 0) {
                    CompleteSwap(t);
                }
                if (sounding) MixTrack(tr, block, stereoTrack ? right : block);
                if (t == tape_.Track())
                    tape_.Write(RecordSource::Track, block, stereoTrack ? right : block, 1, kControlFrames);
                if (stereoTrack && t == scopeTrack_)  // the scope shows both channels as one
                    for (size_t n = 0; n < kControlFrames; ++n) block[n] = 0.5f * (block[n] + right[n]);
                if (t == scopeTrack_) CaptureScope(block, kControlFrames);
            }
            const float samplesPerStep = SamplesPerStep(pat.bpm);
            for (int g = 0; g < 2; ++g) {
                groupThrows_[g].Process(group_[g], double(samplesPerStep), seq_.BlockStart());
                for (int c = 0; c < 2; ++c)
                    for (size_t n = 0; n < kControlFrames; ++n) mix_[c][n] += group_[g][c][n];
            }
            RenderEffects(samplesPerStep);
            throws_.Process(mix_, double(samplesPerStep), seq_.BlockStart());
            RenderPreview();
            const float master = kMixGain * masterGain_.Step();
            for (auto& channel : mix_)
                for (float& x : channel) x *= master;
            if (toneFrames_ > 0) AddTestTone();
            limiter_.Process(mix_[0], mix_[1]);
            tape_.Write(RecordSource::Output, mix_[0], mix_[1], 1, kControlFrames);
            for (int c = 0; c < 2; ++c) {
                float peak = 0.0f;
                for (float x : mix_[c]) peak = std::max(peak, std::fabs(x));
                Fall(outputMeter_[c], peak);
            }
            AddClick(master / kMixGain);  // after the recorder, so no take has it
            if (++meterClock_ >= kMeterBlocks) {
                meterClock_ = 0;
                bool any = limiter_.Gain() < 1.0f || outputMeter_[0] > 0.0f || outputMeter_[1] > 0.0f;
                for (const Track& tr : tracks_) any |= tr.meter > 0.0f;
                if (any || metersShown_) Publish();
                metersShown_ = any;
            }
            mixRead_ = 0;
        }
        stereo[2 * i] = mix_[0][mixRead_];
        stereo[2 * i + 1] = mix_[1][mixRead_];
        ++mixRead_;
    }

    SeqTime& time = time_.Back();
    time.at = now;
    time.playing = seq_.Running();
    time.restart = seq_.Restart();  // not of pattern_, which may have a newer one by now
    time.samplesPerStep = seq_.SamplesPerStep();
    // The last control block may not be used up yet.
    time.position = seq_.Position() - double(kControlFrames - mixRead_) / time.samplesPerStep;
    time_.Publish();
}

// 440 Hz, after the master volume, so that it is heard whatever the song does. First left, then right.
// A short tone on every beat, higher on the first one of a bar. It is as loud as the mix is set to, and what would be
// too much together is cut, because the limiter is over.
void AudioCore::AddClick(float gain) {
    constexpr int kLength = kSampleRate / 25;
    if (!seq_.Running()) clickAt_ = kLength;
    if (seq_.Beat() >= 0 && (clickOn_ || seq_.BeatCounts())) {
        clickAt_ = -seq_.BeatOffset() - Limiter::kLatency;  // which is how late the mix is
        clickHz_ = seq_.Beat() == 0 ? 1800.0f : 1200.0f;
    }
    if (clickAt_ >= kLength) return;
    for (size_t n = 0; n < kControlFrames; ++n, ++clickAt_) {
        if (clickAt_ < 0 || clickAt_ >= kLength) continue;
        const float t = float(clickAt_) / float(kSampleRate), left = 1.0f - float(clickAt_) / float(kLength);
        const float x = 0.7f * gain * clickLevel_ * left * left * std::exp(-t * 60.0f) * std::sin(6.2831853f * clickHz_ * t);
        for (auto& channel : mix_) channel[n] = std::max(-1.0f, std::min(1.0f, channel[n] + x));
    }
}

void AudioCore::AddTestTone() {
    constexpr float kLevel = 0.125f, kFade = float(kSampleRate) / 100.0f;
    const int half = std::max(1, toneFrames_ / 2);
    for (size_t n = 0; n < kControlFrames; ++n, ++toneAt_) {
        const int side = toneAt_ / half, in = toneAt_ % half;
        if (side > 1) {
            toneFrames_ = 0;
            return;
        }
        const float edge = std::min(1.0f, float(std::min(in, half - 1 - in)) / kFade);
        const float cycles = std::fmod(float(toneAt_) * (440.0f / float(kSampleRate)), 1.0f);
        mix_[side][n] += kLevel * edge * std::sin(6.2831853f * cycles);
    }
}

// Records about four cycles of the selected track, starting where the wave crosses zero,
// so the picture stands still at any pitch.
void AudioCore::CaptureScope(const float* block, size_t frames) {
    const Track& track = tracks_[scopeTrack_];
    if (!TrackActive(track)) {
        if (!scopeWasSilent_) {
            std::memset(scopeBuffer_, 0, sizeof scopeBuffer_);
            PublishScope();
            scopeWasSilent_ = true;
        }
        scopeFill_ = -1;
        return;
    }
    scopeWasSilent_ = false;

    const float hz = 440.0f * std::exp2((float(track.note) - 69.0f) / 12.0f);
    const float step = 4.0f * float(kSampleRate) / (hz * float(kScopePoints));  // samples per point
    const float smooth = std::fmin(1.0f, 6.2832f * hz / float(kSampleRate));

    for (size_t i = 0; i < frames; ++i) {
        const float x = block[i];
        const float before = scopeFilter_;
        scopeFilter_ += (x - scopeFilter_) * smooth;  // the trigger ignores harmonics
        if (scopeFill_ < 0) {
            const bool crossing = before < 0.0f && scopeFilter_ >= 0.0f;
            if (crossing || ++scopeWait_ > 4096) {
                scopeFill_ = 0;
                scopeClock_ = 0.0f;
                scopeWait_ = 0;
            }
        }
        if (scopeFill_ >= 0) {
            while (scopeClock_ < 1.0f && scopeFill_ < kScopePoints) {
                scopeBuffer_[scopeFill_++] = scopePrevious_ + (x - scopePrevious_) * scopeClock_;
                scopeClock_ += step;
            }
            scopeClock_ -= 1.0f;
            if (scopeFill_ == kScopePoints) {
                PublishScope();
                scopeFill_ = -1;
            }
        }
        scopePrevious_ = x;
    }
}

void AudioCore::PublishScope() {
    ++sequence_;
    std::memcpy(scopeShown_, scopeBuffer_, sizeof scopeShown_);
    Publish();
}

void AudioCore::Publish() {
    AudioSnapshot& s = snapshot_.Back();
    s.sequence = sequence_;
    s.seqStep = seq_.StepCount();
    for (int t = 0; t < kNumTracks; ++t) s.trackShift[t] = int8_t(seq_.Shift(t));
    s.seqPlaying = seq_.Playing();
    s.beatsToGo = uint8_t(seq_.BeatsToGo());
    s.scopeTrack = uint8_t(scopeTrack_);
    s.activeVoices = s.oneVoice = 0;
    for (int t = 0; t < kNumTracks; ++t) {
        if (TrackActive(tracks_[t])) s.activeVoices |= uint8_t(1u << t);
        if (!tracks_[t].slotPtr[tracks_[t].activeBank]->IsPolyphonic()) s.oneVoice |= uint8_t(1u << t);
    }
    std::memcpy(s.scope, scopeShown_, sizeof scopeShown_);
    for (int t = 0; t < kNumTracks; ++t) s.meter[t] = tracks_[t].meter;
    s.output[0] = outputMeter_[0];
    s.output[1] = outputMeter_[1];
    s.limiterGain = limiter_.Gain();
    snapshot_.Publish();
}

}  // namespace monad
