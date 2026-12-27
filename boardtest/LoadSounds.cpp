// Factory sounds, played by their engine with as many notes as the engine holds.
#include <cstring>
#include <string>

#include "Load.h"
#include "app/Sounds.h"
#include "core/Config.h"
#include "engine/AudioCore.h"
#include "engine/DaisyVoice.h"
#include "engine/Dx7Voice.h"
#include "engine/KitVoice.h"
#include "engine/PlaitsVoice.h"
#include "engine/PolyVoice.h"

namespace {
using namespace monad;

constexpr struct {
    EngineId engine;
    const char* sound;
    int notes;
} kSounds[kNumSoundLoads] = {
    {EngineId::Kit, "808 Classic", 6},     {EngineId::Kit, "909 Warehouse", 6},  {EngineId::Kit, "FM Laboratory", 6},
    {EngineId::Poly, "Long 808", 1},       {EngineId::Poly, "Seven Saws", 1},    {EngineId::Poly, "Seven Saws", 8},
    {EngineId::Poly, "Velvet Rope", 4},    {EngineId::Poly, "Velvet Rope", 8},   {EngineId::Poly, "Midnight Bells", 8},
    {EngineId::DaisyVa, "Rubber Line", 1}, {EngineId::Plaits, "Swarm Pad", 1},   {EngineId::MsfaDx7, "Six Sines", 4},
    {EngineId::MsfaDx7, "Six Sines", 8}};

class SoundLoad final : public Load {
public:
    explicit SoundLoad(int which) : notes_(kSounds[which].notes), kit_(IsKit(kSounds[which].engine)) {
        SoundList list;
        ReadSounds(FactorySoundsText(), list);
        for (const Sound& s : list.sounds) {
            if (s.engine != kSounds[which].engine || s.name != kSounds[which].sound) continue;
            switch (s.engine) {
                case EngineId::Kit: engine_ = std::make_unique<KitVoice>(s.patch); break;
                case EngineId::Poly: engine_ = std::make_unique<PolyVoice>(s.patch); break;
                case EngineId::DaisyVa: engine_ = std::make_unique<DaisyVoice>(s.patch); break;
                case EngineId::Plaits: engine_ = std::make_unique<PlaitsVoice>(s.patch); break;
                default: engine_ = std::make_unique<Dx7Voice>(s.patch); break;
            }
            engine_->Init(48000.0f);
            for (int p = 0; p < kNumParams; ++p) engine_->SetParam(p, s.params[p]);
        }
    }
    void Run() override {
        if (!engine_) return;  // Peak says so
        // Notes are held, and drums hit again before they have died away
        if (period_ % (kit_ ? 40 : 360) == 0)
            for (int i = 0; i < notes_; ++i) {
                const int note = kit_ ? kDrums[i % 6] : 40 + i * 5;
                if (!kit_ && period_ > 0) engine_->NoteOff(uint8_t(note));
                engine_->NoteOn(uint8_t(note), 0.9f);
            }
        ++period_;
        for (size_t i = 0; i < kAudioFrames / kControlFrames; ++i) engine_->ProcessStereo(left_, right_, kControlFrames);
    }
    float Peak() const override { return PeakOf(left_, int(kControlFrames)); }

private:
    static constexpr int kDrums[6] = {36, 38, 39, 46, 49, 51};
    std::unique_ptr<VoiceEngine> engine_;
    int notes_;
    bool kit_;
    int period_ = 0;
    float left_[kControlFrames] = {}, right_[kControlFrames] = {};
};

class SongLoad final : public Load {
public:
    SongLoad() : core_(std::make_unique<AudioCore>()) {
        SoundList list;
        ReadSounds(FactorySoundsText(), list);
        for (int t = 0; t < kNumTracks; ++t)
            for (const Sound& s : list.sounds) {
                if (s.engine != kTracks[t].engine || s.name != kTracks[t].sound) continue;
                core_->SwapEngine(t, s.engine, s.params, &s.patch);
                for (int p = 0; p < kNumParams; ++p) Send(AudioEvent::Type::Param, t, p, s.params[p]);
                Send(AudioEvent::Type::Param, t, kFxSend, 0.3f);
                Send(AudioEvent::Type::TrackSendB, t, 0, 0.3f);
            }
    }
    void Run() override {
        constexpr int kEvery = 450, kRoots[4] = {48, 53, 50, 55}, kDrums[6] = {36, 38, 39, 46, 49, 51};
        const int now = period_ / kEvery;
        for (int t = 0; t < kNumTracks; ++t) {
            const bool kit = IsKit(kTracks[t].engine);
            if (period_ % (kit ? 40 : kEvery) != 0) continue;
            for (int i = 0; i < kTracks[t].notes; ++i) {
                const auto note = [&](int bar) { return kit ? kDrums[i] : kRoots[bar & 3] - 12 * (kTracks[t].notes == 1) + 4 * i; };
                if (!kit && now > 0) Send(AudioEvent::Type::NoteOff, t, note(now - 1), 0.0f);
                Send(AudioEvent::Type::NoteOn, t, note(now), 0.9f);
            }
        }
        ++period_;
        core_->Process(out_, kAudioFrames);
        core_->DrainRetired();
    }
    float Peak() const override { return PeakOf(out_, int(2 * kAudioFrames)); }

private:
    static constexpr struct {
        EngineId engine;
        const char* sound;
        int notes;
    } kTracks[kNumTracks] = {{EngineId::Kit, "Trap Machine", 6},       {EngineId::Kit, "909 Warehouse", 6},
                             {EngineId::Poly, "Long 808", 1},          {EngineId::Poly, "Black Car Strings", 4},
                             {EngineId::Poly, "Boss Horns", 2},        {EngineId::Poly, "Midnight Bells", 4},
                             {EngineId::Poly, "Choir Aah", 4},         {EngineId::Poly, "Velvet Rope", 4}};

    void Send(AudioEvent::Type type, int track, int index, float value) {
        core_->Send({type, uint8_t(track), uint8_t(index), value});
    }
    std::unique_ptr<AudioCore> core_;
    int period_ = 0;
    float out_[2 * kAudioFrames] = {};
};
}  // namespace

LoadPtr MakeSong() { return LoadPtr(new SongLoad); }
const char* SoundLoadName(int which) {
    static std::string name;
    const auto& s = kSounds[which];
    name = std::string(EngineName(s.engine)) + " " + s.sound + ", " + std::to_string(s.notes) +
           (IsKit(s.engine) ? " DRUMS" : s.notes == 1 ? " NOTE" : " NOTES");
    return name.c_str();
}
LoadPtr MakeSoundLoad(int which) { return LoadPtr(new SoundLoad(which)); }
