#include "app/App.h"

#include <algorithm>
#include <chrono>

namespace monad {

using Clock = std::chrono::steady_clock;
constexpr auto kFrameTime = std::chrono::milliseconds(33);  // 30 fps

App::App(Mk3Backend& mk3) : mk3_(mk3) {
    InitDefaultPatterns(pattern_);
    brain_ = {};
    for (int t = 0; t < kNumTracks; ++t) {
        model_.engine[t] = uint8_t(EngineId::DaisyVa);
        model_.selectedStep[t] = 0;
        pendingEngine_[t] = -1;
        for (int p = 0; p < kNumParams; ++p) model_.params[t][p] = DefaultParam(EngineId::DaisyVa, t, p);
        for (int i = 0; i < 4; ++i) seqEnc_[t][i] = SeqEncoderValue(i, pattern_, t, 0);
    }
    for (int i = 0; i < 4; ++i) seqGlobalEnc_[i] = SeqEncoderValue(4 + i, pattern_, 0, 0);
    PublishPattern();
    PublishBrain();
}

void App::SyncTrackMutes() {
    const auto relaxed = std::memory_order_relaxed;
    const uint8_t muted = model_.muted.load(relaxed);
    const uint8_t solo = model_.solo.load(relaxed);
    for (int t = 0; t < kNumTracks; ++t) {
        const bool effMute = solo != 0 ? (((solo >> t) & 1u) == 0) : (((muted >> t) & 1u) != 0);
        SendToAudio({AudioEvent::Type::Mute, uint8_t(t), 0, effMute ? 1.0f : 0.0f});
    }
}

void App::PublishBrain() {
    uiBrain_.Back() = brain_;
    uiBrain_.Publish();
}

void App::HandlePadHit(int pad, float velocity) {
    const auto relaxed = std::memory_order_relaxed;
    pad &= 15;
    const int track = model_.track.load(relaxed);
    const PadMode mode = PadMode(model_.padMode.load(relaxed));

    if (velocity <= 0.0f) {
        const uint8_t count = padHeldCount_[pad];
        for (uint8_t i = 0; i < count; ++i) {
            SendToAudio({AudioEvent::Type::NoteOff, padHeldTrack_[pad], padHeldNotes_[pad][i], 0.0f});
        }
        padHeldCount_[pad] = 0;
        if (pattern_.repeat.enabled && pattern_.repeat.noteCount > 0) {
            pattern_.repeat.noteCount = 0;
            PublishPattern();
        }
        return;
    }

    if (eraseHeld_) {
        SeqStep& st = pattern_.tracks[track].steps[pad];
        st.active = false;
        st.condA = 1;
        st.condB = 1;
        st.ratchet = 1;
        PublishPattern();
        return;
    }

    if (mode == PadMode::Step) {
        Handle({InputEvent::Type::StepToggle, uint8_t(pad), 1.0f});
        return;
    }

    // Release any stale notes on this pad before starting new ones.
    for (uint8_t i = 0; i < padHeldCount_[pad]; ++i) {
        SendToAudio({AudioEvent::Type::NoteOff, padHeldTrack_[pad], padHeldNotes_[pad][i], 0.0f});
    }
    padHeldCount_[pad] = 0;

    const int octave = model_.octave.load(relaxed);
    const float vel = model_.fixedVel.load(relaxed) ? model_.fixedVelocity.load(relaxed)
                                                     : std::min(1.0f, std::max(0.05f, velocity));
    uint8_t notes[4] = {};
    int count = 1;
    if (mode == PadMode::Pad) {
        notes[0] = uint8_t(std::min(127, std::max(0, (octave + 1) * 12 + pad)));
    } else if (mode == PadMode::Keyboard) {
        notes[0] = PadScaleNote(pad, octave, brain_.root, brain_.scale);
    } else {
        count = PadChordNotes(pad, octave, brain_.root, brain_.scale, brain_.chord, notes);
    }

    if (model_.rec.load(relaxed)) {
        SeqTrackPattern& trk = pattern_.tracks[track];
        const int len = std::max(1, std::min(kSeqSteps, int(trk.length)));
        const int sel = model_.selectedStep[track].load(relaxed);
        const int stepIdx = pattern_.playing ? int(core_.SeqStep() % uint32_t(len)) : sel;
        SeqStep& st = trk.steps[stepIdx];
        st.active = true;
        st.note = notes[0];
        st.velocity = uint8_t(std::min(127, std::max(1, int(vel * 127.0f + 0.5f))));
        PublishPattern();
    } else if (model_.view.load(relaxed) == int(View::Seq)) {
        const int sel = model_.selectedStep[track].load(relaxed);
        pattern_.tracks[track].steps[sel].note = notes[0];
        PublishPattern();
    }

    padHeldTrack_[pad] = uint8_t(track);
    padHeldCount_[pad] = uint8_t(count);
    for (int i = 0; i < count; ++i) {
        padHeldNotes_[pad][i] = notes[i];
    }

    if (pattern_.repeat.enabled) {
        pattern_.repeat.track = uint8_t(track);
        pattern_.repeat.noteCount = uint8_t(count);
        pattern_.repeat.velocity = vel;
        for (int i = 0; i < count; ++i) pattern_.repeat.notes[i] = notes[i];
        PublishPattern();
    } else {
        for (int i = 0; i < count; ++i) {
            SendToAudio({AudioEvent::Type::NoteOn, uint8_t(track), notes[i], vel});
        }
    }
}

void App::ReleaseStripState() {
    const auto relaxed = std::memory_order_relaxed;
    const int track = model_.track.load(relaxed);
    SendToAudio({AudioEvent::Type::PitchBend, uint8_t(track), 0, 0.0f});
    for (int t = 0; t < kNumTracks; ++t) {
        SendToAudio({AudioEvent::Type::ModOffset, uint8_t(t), 0, 0.0f});
    }
    if (stripStrumNote_ >= 0) {
        SendToAudio({AudioEvent::Type::NoteOff, stripStrumTrack_, uint8_t(stripStrumNote_), 0.0f});
        stripStrumNote_ = -1;
    }
    model_.stripPos.store(-1.0f, relaxed);
}

void App::HandleStripTouch(float pos) {
    const auto relaxed = std::memory_order_relaxed;
    const int track = model_.track.load(relaxed);
    const StripMode mode = StripMode(model_.stripMode.load(relaxed));

    if (pos < 0.0f) {
        model_.stripPos.store(-1.0f, relaxed);
        if (mode == StripMode::Pitch) {
            SendToAudio({AudioEvent::Type::PitchBend, uint8_t(track), 0, 0.0f});
        } else if (mode == StripMode::Mod) {
            SendToAudio({AudioEvent::Type::ModOffset, uint8_t(track), 0, 0.0f});
        } else if (mode == StripMode::Perform) {
            for (int t = 0; t < kNumTracks; ++t) {
                SendToAudio({AudioEvent::Type::ModOffset, uint8_t(t), 0, 0.0f});
            }
        } else if (stripStrumNote_ >= 0) {
            SendToAudio({AudioEvent::Type::NoteOff, stripStrumTrack_, uint8_t(stripStrumNote_), 0.0f});
            stripStrumNote_ = -1;
        }
        return;
    }

    const float p = std::min(1.0f, std::max(0.0f, pos));
    model_.stripPos.store(p, relaxed);

    if (mode == StripMode::Pitch) {
        SendToAudio({AudioEvent::Type::PitchBend, uint8_t(track), 0, (p * 2.0f - 1.0f) * 2.0f});
    } else if (mode == StripMode::Mod) {
        SendToAudio({AudioEvent::Type::ModOffset, uint8_t(track), 0, p - 0.5f});
    } else if (mode == StripMode::Perform) {
        const float off = (p - 0.5f) * 0.6f;
        for (int t = 0; t < kNumTracks; ++t) {
            SendToAudio({AudioEvent::Type::ModOffset, uint8_t(t), 0, off});
        }
    } else {
        uint8_t notes[4] = {};
        const int oct = model_.octave.load(relaxed);
        const int count = PadChordNotes(0, oct, brain_.root, brain_.scale, brain_.chord, notes);
        const int zone = std::min(count - 1, std::max(0, int(p * 3.99f)));
        const int note = notes[zone];
        if (note != stripStrumNote_) {
            if (stripStrumNote_ >= 0) {
                SendToAudio({AudioEvent::Type::NoteOff, stripStrumTrack_, uint8_t(stripStrumNote_), 0.0f});
            }
            stripStrumNote_ = note;
            stripStrumTrack_ = uint8_t(track);
            const float vel = model_.fixedVel.load(relaxed) ? model_.fixedVelocity.load(relaxed) : 0.85f;
            SendToAudio({AudioEvent::Type::NoteOn, uint8_t(track), uint8_t(note), vel});
        }
    }
}

void App::HandleTapTempo() {
    const auto now = Clock::now();
    if (tapCount_ > 0) {
        const float gapMs = std::chrono::duration<float, std::milli>(now - tapTimes_[tapCount_ - 1]).count();
        if (gapMs > 2000.0f) tapCount_ = 0;
    }
    if (tapCount_ < 4) {
        tapTimes_[tapCount_++] = now;
    } else {
        for (int i = 0; i < 3; ++i) tapTimes_[i] = tapTimes_[i + 1];
        tapTimes_[3] = now;
    }
    if (tapCount_ >= 2) {
        const float totalMs = std::chrono::duration<float, std::milli>(tapTimes_[tapCount_ - 1] - tapTimes_[0]).count();
        const float avgMs = totalMs / float(tapCount_ - 1);
        if (avgMs > 1.0f) {
            pattern_.bpm = std::max(kSeqMinBpm, std::min(kSeqMaxBpm, 60000.0f / avgMs));
            seqGlobalEnc_[0] = SeqEncoderValue(4, pattern_, 0, 0);
            PublishPattern();
        }
    }
}

void App::PublishPattern() {
    ++pattern_.revision;
    core_.SetPattern(pattern_);
    uiPattern_.Back() = pattern_;
    uiPattern_.Publish();
}

void App::Start() {
    if (running_.exchange(true)) return;
    inputThread_ = std::thread([this] { InputLoop(); });
    uiThread_ = std::thread([this] { UiLoop(); });
}

void App::Stop() {
    running_ = false;
    if (inputThread_.joinable()) inputThread_.join();
    if (uiThread_.joinable()) uiThread_.join();
}

void App::AudioCallback(void* user, float* stereo, size_t frames) {
    App& app = *static_cast<App*>(user);
    if (!app.audioThreadReady_) {
        EnableFlushToZero();
        app.audioThreadReady_ = true;
    }
    const auto start = Clock::now();
    app.core_.Process(stereo, frames);
    const float seconds = std::chrono::duration<float>(Clock::now() - start).count();
    const float load = seconds * float(kSampleRate) / float(frames);
    const float before = app.load_.load(std::memory_order_relaxed);
    app.load_.store(before + (load - before) * 0.02f, std::memory_order_relaxed);
}

void App::SendToAudio(const AudioEvent& event) {
    // A full queue means audio has stalled. Waiting is fine here, losing a note-off is not.
    while (!core_.Send(event) && running_) std::this_thread::sleep_for(std::chrono::milliseconds(1));
}

void App::ServiceEngineSwaps() {
    core_.DrainRetired();
    const auto relaxed = std::memory_order_relaxed;
    for (int t = 0; t < kNumTracks; ++t) {
        if (pendingEngine_[t] < 0 || core_.SwapInFlight(t)) continue;
        float params[kNumParams];
        for (int p = 0; p < kNumParams; ++p) params[p] = model_.params[t][p].load(relaxed);
        if (core_.SwapEngine(t, EngineId(pendingEngine_[t]), params)) pendingEngine_[t] = -1;
    }
}

void App::RequestEngineSwap(int track, EngineId engine) {
    core_.DrainRetired();
    if (core_.SwapInFlight(track)) {
        pendingEngine_[track] = int(engine);
        return;
    }
    const auto relaxed = std::memory_order_relaxed;
    float params[kNumParams];
    for (int p = 0; p < kNumParams; ++p) params[p] = model_.params[track][p].load(relaxed);
    if (!core_.SwapEngine(track, engine, params)) pendingEngine_[track] = int(engine);
}

void App::InputLoop() {
    InputEvent event;
    while (running_) {
        if (mk3_.ReadInput(event, 20)) Handle(event);
        ServiceEngineSwaps();
    }
}

void App::Handle(const InputEvent& e) {
    const auto relaxed = std::memory_order_relaxed;
    const int track = model_.track.load(relaxed);
    switch (e.type) {
        case InputEvent::Type::EncoderTurn: {
            const int view = model_.view.load(relaxed);
            const Overlay overlay = Overlay(model_.overlay.load(relaxed));
            const int slot = e.index & 7;
            if (overlay == Overlay::Pad) {
                const int dir = e.value > 0.0f ? 1 : (e.value < 0.0f ? -1 : 0);
                if (dir == 0) break;
                if (slot == 0) {
                    brain_.root = uint8_t((int(brain_.root) + dir + 12) % 12);
                    PublishBrain();
                } else if (slot == 1) {
                    const int n = int(ScaleId::Count);
                    brain_.scale = ScaleId((int(brain_.scale) + dir + n) % n);
                    PublishBrain();
                } else if (slot == 2) {
                    const int n = int(ChordType::Count);
                    brain_.chord = ChordType((int(brain_.chord) + dir + n) % n);
                    PublishBrain();
                } else if (slot == 3) {
                    const float fv = std::min(1.0f, std::max(0.1f, model_.fixedVelocity.load(relaxed) + e.value));
                    model_.fixedVelocity.store(fv, relaxed);
                } else if (slot == 4) {
                    const int oct = std::min(7, std::max(0, model_.octave.load(relaxed) + dir));
                    model_.octave.store(oct, relaxed);
                } else if (slot == 5) {
                    brain_.followMask = (dir > 0) ? 0xFF : 0x00;
                    PublishBrain();
                } else if (slot == 6) {
                    const uint8_t bit = uint8_t(1u << track);
                    brain_.followMask = dir > 0 ? uint8_t(brain_.followMask | bit) : uint8_t(brain_.followMask & ~bit);
                    PublishBrain();
                } else if (slot == 7) {
                    Handle({InputEvent::Type::Button, uint8_t(Button::Engine), 1.0f});
                }
                break;
            }
            if (overlay == Overlay::Transport) {
                const int dir = e.value > 0.0f ? 1 : (e.value < 0.0f ? -1 : 0);
                if (slot == 0) {
                    seqGlobalEnc_[0] = std::min(1.0f, std::max(0.0f, seqGlobalEnc_[0] + e.value));
                    pattern_.bpm = kSeqMinBpm + seqGlobalEnc_[0] * (kSeqMaxBpm - kSeqMinBpm);
                    PublishPattern();
                } else if (slot == 1) {
                    seqGlobalEnc_[1] = std::min(1.0f, std::max(0.0f, seqGlobalEnc_[1] + e.value));
                    pattern_.swing = seqGlobalEnc_[1] * kSeqMaxSwing;
                    PublishPattern();
                } else if (slot == 2) {
                    const float vol = std::min(1.0f, std::max(0.0f, model_.masterVolume.load(relaxed) + e.value));
                    model_.masterVolume.store(vol, relaxed);
                    SendToAudio({AudioEvent::Type::MasterVolume, 0, 0, vol});
                } else if (slot == 3 && dir != 0) {
                    model_.follow.store(dir > 0, relaxed);
                } else if (slot == 4 && dir != 0) {
                    const int n = int(RepeatRate::Count);
                    const int next = std::min(n - 1, std::max(0, int(pattern_.repeat.rate) + dir));
                    pattern_.repeat.rate = RepeatRate(next);
                    model_.repeatRate.store(uint8_t(next), relaxed);
                    PublishPattern();
                } else if (slot == 5) {
                    const float gate = std::min(0.95f, std::max(0.1f, pattern_.repeat.gate + e.value));
                    pattern_.repeat.gate = gate;
                    model_.repeatGate.store(gate, relaxed);
                    PublishPattern();
                } else if (slot == 6) {
                    const float vel = std::min(1.0f, std::max(0.1f, pattern_.repeat.velocity + e.value));
                    pattern_.repeat.velocity = vel;
                    model_.repeatVel.store(vel, relaxed);
                    PublishPattern();
                } else if (slot == 7 && dir != 0) {
                    const int n = int(StripMode::Count);
                    const int next = (int(model_.stripMode.load(relaxed)) + dir + n) % n;
                    ReleaseStripState();
                    model_.stripMode.store(uint8_t(next), relaxed);
                }
                break;
            }
            if (view == int(View::Sound)) {
                std::atomic<float>& param = model_.params[track][slot];
                const float value = std::min(1.0f, std::max(0.0f, param.load(relaxed) + e.value));
                param.store(value, relaxed);
                SendToAudio({AudioEvent::Type::Param, uint8_t(track), uint8_t(slot), value});
            } else if (view == int(View::Seq)) {
                SeqTrackPattern& trk = pattern_.tracks[track];
                int sel = model_.selectedStep[track].load(relaxed);
                if (slot < 4) {
                    seqEnc_[track][slot] = std::min(1.0f, std::max(0.0f, seqEnc_[track][slot] + e.value));
                    const float v = seqEnc_[track][slot];
                    if (slot == 0) {
                        sel = std::min(kSeqSteps - 1, std::max(0, int(v * float(kSeqSteps - 1) + 0.5f)));
                        model_.selectedStep[track].store(sel, relaxed);
                        seqEnc_[track][1] = SeqEncoderValue(1, pattern_, track, sel);
                        seqEnc_[track][2] = SeqEncoderValue(2, pattern_, track, sel);
                    } else if (slot == 1) {
                        trk.steps[sel].velocity = uint8_t(std::min(127, std::max(1, int(v * 127.0f + 0.5f))));
                    } else if (slot == 2) {
                        if (shiftHeld_) {
                            const int dir = e.value > 0.0f ? 1 : (e.value < 0.0f ? -1 : 0);
                            if (dir != 0) {
                                static constexpr uint8_t kCondA[7] = {1, 1, 2, 1, 2, 3, 4};
                                static constexpr uint8_t kCondB[7] = {1, 2, 2, 4, 4, 4, 4};
                                int ci = 0;
                                for (int k = 0; k < 7; ++k) {
                                    if (trk.steps[sel].condA == kCondA[k] && trk.steps[sel].condB == kCondB[k]) {
                                        ci = k;
                                        break;
                                    }
                                }
                                ci = std::min(6, std::max(0, ci + dir));
                                trk.steps[sel].condA = kCondA[ci];
                                trk.steps[sel].condB = kCondB[ci];
                            }
                        } else {
                            trk.steps[sel].prob = uint8_t(std::min(100, std::max(0, int(v * 100.0f + 0.5f))));
                        }
                    } else {
                        if (shiftHeld_) {
                            const int dir = e.value > 0.0f ? 1 : (e.value < 0.0f ? -1 : 0);
                            if (dir != 0) {
                                const int next = std::min(4, std::max(1, int(trk.steps[sel].ratchet) + dir));
                                trk.steps[sel].ratchet = uint8_t(next);
                            }
                        } else {
                            trk.length = uint8_t(std::min(kSeqSteps, std::max(1, int(v * float(kSeqSteps - 1) + 1.5f))));
                            if (trk.euclidK > trk.length) trk.euclidK = trk.length;
                        }
                    }
                } else {
                    const int g = slot - 4;
                    if (g == 0) {
                        seqGlobalEnc_[0] = std::min(1.0f, std::max(0.0f, seqGlobalEnc_[0] + e.value));
                        pattern_.bpm = kSeqMinBpm + seqGlobalEnc_[0] * (kSeqMaxBpm - kSeqMinBpm);
                    } else if (g == 1) {
                        seqGlobalEnc_[1] = std::min(1.0f, std::max(0.0f, seqGlobalEnc_[1] + e.value));
                        pattern_.swing = seqGlobalEnc_[1] * kSeqMaxSwing;
                    } else if (g == 2) {
                        const float cur = SeqEncoderValue(6, pattern_, track, sel);
                        const float next = std::min(1.0f, std::max(0.0f, cur + e.value * 1.5f));
                        const int k = int(next * float(kSeqSteps) + 0.5f);
                        trk.euclidK = uint8_t(std::min<int>(trk.length, std::max(0, k)));
                        ApplyEuclidean(trk);
                    } else {
                        const float cur = SeqEncoderValue(7, pattern_, track, sel);
                        const float next = std::min(1.0f, std::max(0.0f, cur + e.value * 1.5f));
                        trk.euclidRotate = uint8_t(std::min(kSeqSteps - 1, std::max(0, int(next * 15.0f + 0.5f))));
                        if (trk.euclidK > 0) ApplyEuclidean(trk);
                    }
                }
                PublishPattern();
            }
            break;
        }
        case InputEvent::Type::EncoderTouch: model_.touched.store(e.value > 0.5f ? e.index : -1, relaxed); break;
        case InputEvent::Type::NoteOn:
            if (model_.view.load(relaxed) == int(View::Seq)) {
                const int sel = model_.selectedStep[track].load(relaxed);
                pattern_.tracks[track].steps[sel].note = uint8_t(e.index & 127);
                PublishPattern();
            }
            noteTrack_[e.index & 127] = uint8_t(track);
            SendToAudio({AudioEvent::Type::NoteOn, uint8_t(track), uint8_t(e.index & 127), e.value});
            break;
        case InputEvent::Type::NoteOff:
            SendToAudio({AudioEvent::Type::NoteOff, noteTrack_[e.index & 127], uint8_t(e.index & 127), 0.0f});
            break;
        case InputEvent::Type::StepToggle: {
            const int step = e.index & (kSeqSteps - 1);
            SeqStep& st = pattern_.tracks[track].steps[step];
            st.active = !st.active;
            model_.selectedStep[track].store(step, relaxed);
            seqEnc_[track][0] = float(step) / float(kSeqSteps - 1);
            seqEnc_[track][1] = SeqEncoderValue(1, pattern_, track, step);
            seqEnc_[track][2] = SeqEncoderValue(2, pattern_, track, step);
            PublishPattern();
            break;
        }
        case InputEvent::Type::PadHit:
            HandlePadHit(e.index, e.value);
            break;
        case InputEvent::Type::StripTouch:
            HandleStripTouch(e.value);
            break;
        case InputEvent::Type::NavTurn: {
            const int dir = e.value > 0.0f ? 1 : (e.value < 0.0f ? -1 : 0);
            if (dir == 0) break;
            const Overlay overlay = Overlay(model_.overlay.load(relaxed));
            if (overlay == Overlay::Pad) {
                const int n = int(ScaleId::Count);
                brain_.scale = ScaleId((int(brain_.scale) + dir + n) % n);
                PublishBrain();
            } else if (overlay == Overlay::Transport) {
                const int focus = model_.transportFocus.load(relaxed) & 3;
                if (focus == 0) {
                    pattern_.bpm = std::max(kSeqMinBpm, std::min(kSeqMaxBpm, pattern_.bpm + float(dir)));
                    seqGlobalEnc_[0] = SeqEncoderValue(4, pattern_, 0, 0);
                    PublishPattern();
                } else if (focus == 1) {
                    pattern_.swing = std::max(0.0f, std::min(kSeqMaxSwing, pattern_.swing + float(dir) * 0.02f));
                    seqGlobalEnc_[1] = SeqEncoderValue(5, pattern_, 0, 0);
                    PublishPattern();
                } else if (focus == 2) {
                    const float vol = std::min(1.0f, std::max(0.0f, model_.masterVolume.load(relaxed) + float(dir) * 0.03f));
                    model_.masterVolume.store(vol, relaxed);
                    SendToAudio({AudioEvent::Type::MasterVolume, 0, 0, vol});
                } else {
                    const int n = int(RepeatRate::Count);
                    const int next = std::min(n - 1, std::max(0, int(pattern_.repeat.rate) + dir));
                    pattern_.repeat.rate = RepeatRate(next);
                    model_.repeatRate.store(uint8_t(next), relaxed);
                    PublishPattern();
                }
            } else if (model_.view.load(relaxed) == int(View::Sound)) {
                Handle({InputEvent::Type::EncoderTurn, 0, float(dir) * 0.045f});
            } else if (model_.view.load(relaxed) == int(View::Seq)) {
                const int next = (model_.selectedStep[track].load(relaxed) + dir + kSeqSteps) % kSeqSteps;
                model_.selectedStep[track].store(next, relaxed);
                seqEnc_[track][0] = float(next) / float(kSeqSteps - 1);
            }
            break;
        }
        case InputEvent::Type::Button:
            if (e.index == uint8_t(Button::Shift)) {
                shiftHeld_ = e.value >= 0.5f;
                break;
            }
            if (e.index == uint8_t(Button::Erase)) {
                const bool down = e.value >= 0.5f;
                eraseHeld_ = down;
                model_.eraseHeld.store(down, relaxed);
                if (down && shiftHeld_) {
                    SeqTrackPattern& trk = pattern_.tracks[track];
                    for (int s = 0; s < kSeqSteps; ++s) {
                        trk.steps[s].active = false;
                        trk.steps[s].condA = 1;
                        trk.steps[s].condB = 1;
                        trk.steps[s].ratchet = 1;
                    }
                    trk.euclidK = 0;
                    PublishPattern();
                }
                break;
            }
            if (e.value < 0.5f) break;
            if (e.index <= uint8_t(Button::ViewMix)) {
                model_.view.store(e.index, relaxed);
                model_.overlay.store(uint8_t(Overlay::None), relaxed);
            } else if (e.index == uint8_t(Button::Play)) {
                pattern_.playing = !pattern_.playing;
                PublishPattern();
            } else if (e.index == uint8_t(Button::Restart)) {
                ++pattern_.restartCounter;
                pattern_.playing = true;
                PublishPattern();
            } else if (e.index == uint8_t(Button::Stop)) {
                const auto now = Clock::now();
                const bool doubleTap =
                    hasLastStop_ &&
                    std::chrono::duration<float, std::milli>(now - lastStopTime_).count() <= 400.0f;
                lastStopTime_ = now;
                hasLastStop_ = true;
                pattern_.playing = false;
                model_.rec.store(false, relaxed);
                if (doubleTap) {
                    for (int p = 0; p < 16; ++p) padHeldCount_[p] = 0;
                    pattern_.repeat.noteCount = 0;
                    ReleaseStripState();
                    SendToAudio({AudioEvent::Type::Panic, 0, 0, 0.0f});
                }
                PublishPattern();
            } else if (e.index == uint8_t(Button::Rec)) {
                model_.rec.store(!model_.rec.load(relaxed), relaxed);
            } else if (e.index == uint8_t(Button::Follow)) {
                model_.follow.store(!model_.follow.load(relaxed), relaxed);
            } else if (e.index == uint8_t(Button::Tap)) {
                HandleTapTempo();
            } else if (e.index == uint8_t(Button::Tempo) || e.index == uint8_t(Button::Swing) ||
                       e.index == uint8_t(Button::Volume)) {
                const uint8_t focus = e.index == uint8_t(Button::Tempo)
                                          ? 0
                                          : (e.index == uint8_t(Button::Swing) ? 1 : 2);
                if (Overlay(model_.overlay.load(relaxed)) == Overlay::Transport &&
                    model_.transportFocus.load(relaxed) == focus) {
                    model_.overlay.store(uint8_t(Overlay::None), relaxed);
                } else {
                    model_.transportFocus.store(focus, relaxed);
                    model_.overlay.store(uint8_t(Overlay::Transport), relaxed);
                }
            } else if (e.index == uint8_t(Button::NoteRepeat)) {
                const bool next = !pattern_.repeat.enabled;
                pattern_.repeat.enabled = next;
                if (!next) pattern_.repeat.noteCount = 0;
                model_.noteRepeat.store(next, relaxed);
                if (next) {
                    model_.transportFocus.store(3, relaxed);
                    model_.overlay.store(uint8_t(Overlay::Transport), relaxed);
                }
                PublishPattern();
            } else if (e.index == uint8_t(Button::StripPitch) || e.index == uint8_t(Button::StripMod) ||
                       e.index == uint8_t(Button::StripPerform) || e.index == uint8_t(Button::StripNotes)) {
                const uint8_t next = uint8_t(e.index - uint8_t(Button::StripPitch));
                ReleaseStripState();
                model_.stripMode.store(next, relaxed);
            } else if (e.index == uint8_t(Button::Mute)) {
                const uint8_t muted = model_.muted.load(relaxed) ^ uint8_t(1u << track);
                model_.muted.store(muted, relaxed);
                SyncTrackMutes();
            } else if (e.index == uint8_t(Button::Solo)) {
                const uint8_t solo = model_.solo.load(relaxed) ^ uint8_t(1u << track);
                model_.solo.store(solo, relaxed);
                SyncTrackMutes();
            } else if (e.index == uint8_t(Button::PadMode) || e.index == uint8_t(Button::Keyboard) ||
                       e.index == uint8_t(Button::Chords)) {
                const PadMode target = e.index == uint8_t(Button::PadMode)
                                           ? PadMode::Pad
                                           : (e.index == uint8_t(Button::Keyboard) ? PadMode::Keyboard
                                                                                   : PadMode::Chords);
                if (PadMode(model_.padMode.load(relaxed)) == target) {
                    const bool open = Overlay(model_.overlay.load(relaxed)) == Overlay::Pad;
                    model_.overlay.store(uint8_t(open ? Overlay::None : Overlay::Pad), relaxed);
                } else {
                    model_.padMode.store(uint8_t(target), relaxed);
                    model_.overlay.store(uint8_t(Overlay::Pad), relaxed);
                }
            } else if (e.index == uint8_t(Button::StepMode)) {
                model_.padMode.store(uint8_t(PadMode::Step), relaxed);
                model_.view.store(int(View::Seq), relaxed);
                model_.overlay.store(uint8_t(Overlay::None), relaxed);
            } else if (e.index == uint8_t(Button::FixedVel)) {
                model_.fixedVel.store(!model_.fixedVel.load(relaxed), relaxed);
            } else if (e.index == uint8_t(Button::PrevTrack)) {
                const int next = (track + kNumTracks - 1) % kNumTracks;
                model_.track.store(next, relaxed);
                SendToAudio({AudioEvent::Type::ScopeTrack, uint8_t(next), 0, 0.0f});
            } else if (e.index == uint8_t(Button::NextTrack)) {
                const int next = (track + 1) % kNumTracks;
                model_.track.store(next, relaxed);
                SendToAudio({AudioEvent::Type::ScopeTrack, uint8_t(next), 0, 0.0f});
            } else if (e.index == uint8_t(Button::OctaveDown)) {
                model_.octave.store(std::max(0, model_.octave.load(relaxed) - 1), relaxed);
            } else if (e.index == uint8_t(Button::OctaveUp)) {
                model_.octave.store(std::min(7, model_.octave.load(relaxed) + 1), relaxed);
            } else if (e.index == uint8_t(Button::NavPush)) {
                const Overlay overlay = Overlay(model_.overlay.load(relaxed));
                if (overlay == Overlay::Pad) {
                    model_.fixedVel.store(!model_.fixedVel.load(relaxed), relaxed);
                } else if (overlay == Overlay::Transport) {
                    Handle({InputEvent::Type::Button, uint8_t(Button::Tap), 1.0f});
                } else if (model_.view.load(relaxed) == int(View::Seq)) {
                    const int sel = model_.selectedStep[track].load(relaxed);
                    Handle({InputEvent::Type::StepToggle, uint8_t(sel), 1.0f});
                } else {
                    Handle({InputEvent::Type::Button, uint8_t(Button::Engine), 1.0f});
                }
            } else if (e.index == uint8_t(Button::Engine)) {
                const EngineId current = EngineId(model_.engine[track].load(relaxed));
                const EngineId next = NextAvailableEngine(current);
                if (next != current) {
                    model_.engine[track].store(uint8_t(next), relaxed);
                    for (int p = 0; p < 4; ++p) model_.params[track][p].store(DefaultParam(next, track, p), relaxed);
                    RequestEngineSwap(track, next);
                }
            } else if (e.index >= uint8_t(Button::Track1) && e.index < uint8_t(Button::Track1) + kNumTracks) {
                const int selected = e.index - int(Button::Track1);
                model_.track.store(selected, relaxed);
                SendToAudio({AudioEvent::Type::ScopeTrack, uint8_t(selected), 0, 0.0f});
            }
            break;
    }
}

void App::UiLoop() {
    const auto relaxed = std::memory_order_relaxed;
    auto next = Clock::now();
    while (running_) {
        UiState s;
        s.view = View(model_.view.load(relaxed));
        s.track = model_.track.load(relaxed);
        s.engine = EngineId(model_.engine[s.track].load(relaxed));
        s.touchedEncoder = model_.touched.load(relaxed);
        const uint8_t muted = model_.muted.load(relaxed);
        const uint8_t solo = model_.solo.load(relaxed);
        s.muted = muted >> s.track & 1;
        s.soloTracks = solo;
        s.padMode = PadMode(model_.padMode.load(relaxed));
        s.overlay = Overlay(model_.overlay.load(relaxed));
        s.fixedVel = model_.fixedVel.load(relaxed);
        s.fixedVelocity = model_.fixedVelocity.load(relaxed);
        s.octave = model_.octave.load(relaxed);
        s.rec = model_.rec.load(relaxed);
        s.follow = model_.follow.load(relaxed);
        s.eraseHeld = model_.eraseHeld.load(relaxed);
        s.noteRepeat = model_.noteRepeat.load(relaxed);
        s.repeatRate = RepeatRate(model_.repeatRate.load(relaxed));
        s.repeatGate = model_.repeatGate.load(relaxed);
        s.repeatVel = model_.repeatVel.load(relaxed);
        s.stripMode = StripMode(model_.stripMode.load(relaxed));
        s.stripPos = model_.stripPos.load(relaxed);
        s.masterVolume = model_.masterVolume.load(relaxed);
        s.transportFocus = model_.transportFocus.load(relaxed);
        s.brain = uiBrain_.Read();
        for (int p = 0; p < kNumParams; ++p) s.params[p] = model_.params[s.track][p].load(relaxed);
        const PatternState& pat = uiPattern_.Read();
        s.pattern = &pat;
        s.selectedStep = model_.selectedStep[s.track].load(relaxed);
        s.audio = &core_.ReadSnapshot();
        ui_.Render(s, mk3_);

        PanelState panel;
        panel.view = int(s.view);
        panel.track = s.track;
        panel.engine = s.engine;
        panel.touchedEncoder = s.touchedEncoder;
        panel.mutedTracks = muted;
        panel.soloTracks = solo;
        panel.padMode = s.padMode;
        panel.overlay = s.overlay;
        panel.fixedVel = s.fixedVel;
        panel.octave = uint8_t(s.octave);
        panel.rec = s.rec;
        panel.follow = s.follow;
        panel.eraseHeld = s.eraseHeld;
        panel.noteRepeat = s.noteRepeat;
        panel.repeatRate = s.repeatRate;
        panel.repeatGate = s.repeatGate;
        panel.repeatVel = s.repeatVel;
        panel.stripMode = s.stripMode;
        panel.stripPos = s.stripPos;
        panel.masterVolume = s.masterVolume;
        panel.transportFocus = s.transportFocus;
        panel.brain = s.brain;
        panel.playing = pat.playing;
        panel.seqStep = s.audio->seqStep;
        panel.seqLength = pat.tracks[s.track].length;
        panel.seqSelectedStep = uint8_t(s.selectedStep);
        panel.seqStepNote = pat.tracks[s.track].steps[s.selectedStep & (kSeqSteps - 1)].note;
        panel.seqActiveMask = 0;
        for (int i = 0; i < kSeqSteps; ++i)
            if (pat.tracks[s.track].steps[i].active) panel.seqActiveMask |= uint16_t(1u << i);
        if (s.overlay == Overlay::Pad) {
            for (int i = 0; i < kNumEncoders; ++i)
                panel.encoders[i] = PadOverlayEncoderValue(i, s.brain, s.track, s.octave, s.fixedVel,
                                                           s.fixedVelocity, s.engine);
        } else if (s.overlay == Overlay::Transport) {
            PatternState eff = pat;
            eff.repeat.enabled = s.noteRepeat;
            eff.repeat.rate = s.repeatRate;
            eff.repeat.gate = s.repeatGate;
            eff.repeat.velocity = s.repeatVel;
            for (int i = 0; i < kNumEncoders; ++i)
                panel.encoders[i] = TransportOverlayEncoderValue(i, eff, s.masterVolume, s.follow, s.stripMode);
        } else if (s.view == View::Seq) {
            for (int i = 0; i < kNumEncoders; ++i)
                panel.encoders[i] = SeqEncoderValue(i, pat, s.track, s.selectedStep);
        } else {
            std::copy(s.params, s.params + kNumEncoders, panel.encoders);
        }
        mk3_.ShowPanel(panel);

        next = std::max(next + kFrameTime, Clock::now());
        std::this_thread::sleep_until(next);
    }
}

}  // namespace monad
