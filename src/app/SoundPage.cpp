// The sound page (BROWSER and PLUG-IN) and the sound that each track has. See docs/PRESETS.md.
//
// Turning to a sound puts it on the track, so it is heard through the pattern, the filter and the effects. It is
// only kept after USE IT: leaving the page in any other way brings the old one back.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "app/App.h"
#include "ui/BrowserView.h"

namespace monad {

namespace {
using Clock = std::chrono::steady_clock;
constexpr auto kAuditionDelay = std::chrono::milliseconds(80);  // of rest, so that turning fast stays quiet
constexpr auto kHearTime = std::chrono::milliseconds(450);
constexpr int kFirstSynthTabs = 4;  // ANALOG to DX7, in the order of EngineId
constexpr float kPageStep = 0.025f;  // knob movement per entry or option
constexpr float kRounding = 0.002f;  // a project file rounds its numbers

template <size_t Size>
void Copy(char (&to)[Size], const char* from) {
    std::snprintf(to, Size, "%s", from);
}

bool HasSounds(int tab) { return tab != BrowserState::Files; }

// The end of a long path says more than its start.
template <size_t Size>
void ShowPath(char (&to)[Size], const std::string& path) {
    std::snprintf(to, Size, "%s", path.c_str() + (path.size() >= Size ? path.size() - (Size - 1) : 0));
}
}  // namespace

void App::LoadFactorySounds() {
    ReadSounds(FactorySoundsText(), factory_);  // audio_test checks that it is in order
}

App::TrackSound App::CaptureSound(int track) const {
    const auto relaxed = std::memory_order_relaxed;
    TrackSound s;
    s.engine = EngineId(model_.engine[track].load(relaxed));
    for (int p = 0; p < kNumParams; ++p) s.params[p] = model_.params[track][p].load(relaxed);
    s.trim = model_.trim[track].load(relaxed);
    s.hasPatch = sources_[track].hasPatch;
    s.patch = sources_[track].patch;
    Copy(s.name, soundName_[track]);
    return s;
}

// FX SEND stays: it belongs to the mix.
void App::ApplySound(int track, const TrackSound& s) {
    const auto relaxed = std::memory_order_relaxed;
    TrackSource& source = sources_[track];
    const bool swap = s.engine != EngineId(model_.engine[track].load(relaxed)) ||
                      (s.engine == EngineId::MsfaDx7 &&
                       (s.hasPatch != source.hasPatch ||
                        (s.hasPatch && std::memcmp(s.patch.bytes, source.patch.bytes, sizeof s.patch.bytes) != 0)));
    source.hasPatch = s.hasPatch;
    source.patch = s.patch;
    model_.engine[track].store(uint8_t(s.engine), relaxed);
    for (int p = 0; p < kNumParams; ++p)
        if (p != kFxSend) model_.params[track][p].store(s.params[p], relaxed);
    if (swap) RequestEngineSwap(track, s.engine);
    for (int p = 0; p < kNumParams; ++p)  // what a step lock goes back to when it ends
        if (p != kFxSend) SendToAudio({AudioEvent::Type::Param, uint8_t(track), uint8_t(p), s.params[p]});
    SetTrim(track, s.trim);
    Copy(soundName_[track], s.name);
    PublishMacros();
}

// What the track would be with this sound. Without LOAD KNOBS, the knobs that still mean the same stay.
App::TrackSound App::WithSound(const TrackSound& base, const Sound& sound) const {
    TrackSound t = base;
    t.engine = sound.engine;
    for (int p = 0; p < kNumParams; ++p)
        if (p != kFxSend) t.params[p] = sound.params[p];
    if (!sampler_.browser.loadKnobs) {
        if (sound.engine == base.engine) {
            for (int p = 0; p < kNumParams; ++p) {
                // The model of PLAITS, and ALGO and FEEDBACK of a DX7 voice, are what the sound is.
                const bool its = (sound.engine == EngineId::Plaits && p == 0) ||
                                 (sound.engine == EngineId::MsfaDx7 && (p == 0 || p == 3));
                if (!its) t.params[p] = base.params[p];
            }
        } else {
            for (int p : {int(kCutoff), int(kReso), int(kDecay)}) t.params[p] = base.params[p];
        }
    }
    t.trim = sound.trim;
    if (sound.engine == EngineId::MsfaDx7) {
        t.hasPatch = sound.hasPatch;
        t.patch = sound.hasPatch ? sound.patch : Dx7Patch{};
    }
    Copy(t.name, sound.name.c_str());
    return t;
}

// The saved and factory sounds of a tab, in the order of the list. Not the voices of DX7 banks.
std::vector<const Sound*> App::SoundsOfTab(int tab) const {
    std::vector<const Sound*> found;
    if (tab == BrowserState::Mine) {
        for (const Sound& s : mine_.sounds) found.push_back(&s);
        for (const Sound& s : factory_.sounds)
            if (IsFavourite(s)) found.push_back(&s);
    } else if (tab >= 0 && tab < kFirstSynthTabs) {
        for (const Sound& s : factory_.sounds)
            if (int(s.engine) == tab) found.push_back(&s);
    }
    return found;
}

int App::SoundCount(int tab) const {
    if (tab == BrowserState::Files) return browserLists_[kFileList].count;
    const int sounds = int(SoundsOfTab(tab).size());
    return tab == BrowserState::Dx7 ? sounds + browserLists_[kBankList].count * kDx7BankVoices : sounds;
}

int App::SelectedEntry() const {
    const int tab = sampler_.browser.tab;
    if (tab == BrowserState::Files) return browserLists_[kFileList].selected;
    return std::max(0, std::min(soundAt_[tab], SoundCount(tab) - 1));
}

// False while the bank of a voice is still being read.
bool App::SoundAt(int tab, int index, Sound& out) const {
    const std::vector<const Sound*> sounds = SoundsOfTab(tab);
    if (index < 0 || index >= SoundCount(tab)) return false;
    if (index < int(sounds.size())) {
        out = *sounds[size_t(index)];
        return true;
    }
    if (!BankReady()) return false;
    const int voice = (index - int(sounds.size())) % kDx7BankVoices;
    out = {};
    out.engine = EngineId::MsfaDx7;
    out.category = "bank";
    out.patch = dx7Bank_->voices[voice];
    out.hasPatch = true;
    char name[11];
    Dx7PatchName(out.patch, name);
    out.name = name;
    out.about = "A voice of the bank " + std::string(FileNameOf(browserLists_[kBankList].name)) + ".";
    for (int p = 0; p < kNumParams; ++p)
        if (p != kFxSend) out.params[p] = p < 4 ? Dx7PatchParam(out.patch, p) : DefaultParam(EngineId::MsfaDx7, 0, p);
    return true;
}

// Which bank has to be in RAM for the selected entry of the DX7 tab.
void App::ChooseBank() {
    if (sampler_.browser.tab != BrowserState::Dx7) return;
    BrowserList& banks = browserLists_[kBankList];
    const int past = SelectedEntry() - int(SoundsOfTab(BrowserState::Dx7).size());
    if (banks.count == 0) return;
    const FileList& all = loader_.Banks();
    if (all.revision != seenList_) return;  // a new list came in just now
    banks.selected = std::min(banks.count - 1, std::max(0, past) / kDx7BankVoices);
    std::memcpy(banks.name, all.files[banks.files[banks.selected]].name, sizeof banks.name);
    voice_ = past < 0 ? 0 : past % kDx7BankVoices;
}

bool App::IsFavourite(const Sound&) const { return false; }

void App::ToggleSoundPage() {
    const auto relaxed = std::memory_order_relaxed;
    if (Overlay(model_.overlay.load(relaxed)) == Overlay::Browser) {
        model_.overlay.store(uint8_t(Overlay::None), relaxed);
        return;
    }
    const int track = model_.track.load(relaxed);
    const EngineId engine = EngineId(model_.engine[track].load(relaxed));
    const int tab = int(engine) < kFirstSynthTabs ? int(engine) : int(BrowserState::Files);
    loader_.RequestList();  // files may have changed
    bankName_[0] = 0;
    preview_.wanted = false;
    DropPreview();
    sampler_.browser.tab = uint8_t(tab);
    sampler_.browser.message[0] = 0;
    if (HasSounds(tab)) {  // the list opens on what the track has
        const std::vector<const Sound*> sounds = SoundsOfTab(tab);
        for (size_t i = 0; i < sounds.size(); ++i)
            if (sounds[i]->name == soundName_[track]) soundAt_[tab] = int(i);
    }
    model_.overlay.store(uint8_t(Overlay::Browser), relaxed);
    SyncSoundPage();
    PublishSampler();
}

// Leaving the page, or choosing another track, brings back what was only tried out.
void App::SyncSoundPage() {
    const auto relaxed = std::memory_order_relaxed;
    const bool shown = Overlay(model_.overlay.load(relaxed)) == Overlay::Browser;
    const int track = model_.track.load(relaxed);
    if (audition_.open && (!shown || track != audition_.track)) EndAudition();
    if (shown && !audition_.open) {
        audition_ = {};
        audition_.open = true;
        audition_.track = track;
        PublishSampler();
    }
}

void App::EndAudition() {
    StopHearing();
    if (audition_.haveBase && audition_.pending) ApplySound(audition_.track, audition_.kept);
    audition_ = {};
    PublishSampler();
}

void App::StopHearing() {
    audition_.hear = false;
    if (!audition_.noteOn) return;
    audition_.noteOn = false;
    SendToAudio({AudioEvent::Type::NoteOff, uint8_t(audition_.track), audition_.note, 0.0f});
}

void App::SetSoundTab(int tab) {
    BrowserState& b = sampler_.browser;
    if (tab < 0 || tab >= BrowserState::kTabs || tab == b.tab) return;
    b.tab = uint8_t(tab);
    b.message[0] = 0;
    audition_.wanted = false;
    preview_.wanted = false;
    DropPreview();
    ChooseBank();
    PublishSampler();
}

void App::SelectSound(int direction) {
    RefreshFileList();
    BrowserState& b = sampler_.browser;
    if (b.tab == BrowserState::Files) {
        SelectBrowserFile(direction);
        return;
    }
    const int count = SoundCount(b.tab);
    if (count == 0) return;
    const int now = SelectedEntry(), next = std::min(count - 1, std::max(0, now + direction));
    if (next == now) return;
    soundAt_[b.tab] = next;
    b.message[0] = 0;
    ChooseBank();
    StopHearing();
    audition_.wanted = true;
    audition_.due = Clock::now() + kAuditionDelay;
    PublishSampler();
}

// Puts the highlighted sound on the track, once it has rested there.
void App::AuditionNow() {
    Sound sound;
    if (!SoundAt(sampler_.browser.tab, SelectedEntry(), sound)) return;  // the bank is on its way
    audition_.wanted = false;
    const int track = audition_.track;
    if (!audition_.haveBase) {
        audition_.opened = audition_.kept = CaptureSound(track);
        audition_.haveBase = true;
    }
    StopHearing();
    if (recordingTrack_ == track) StopAutomation();
    ApplySound(track, WithSound(audition_.kept, sound));
    audition_.pending = true;
    audition_.hear = sampler_.browser.autoPreview && !pattern_.playing;
    PublishSampler();
}

// Input thread, every 20 ms or sooner.
void App::ServiceSounds() {
    SyncSoundPage();
    if (!audition_.open) return;
    const auto now = Clock::now();
    if (audition_.wanted && now >= audition_.due) AuditionNow();
    const int track = audition_.track;
    if (audition_.hear && pendingEngine_[track] < 0 && !core_.SwapInFlight(track)) {
        const EngineId engine = EngineId(model_.engine[track].load(std::memory_order_relaxed));
        // A kit is heard with its kick. A bass is heard low.
        const Sound* def = FindSound(engine, soundName_[track]);
        audition_.note = engine == EngineId::DaisyDrum || (def && def->category == "bass") ? 36 : 60;
        audition_.hear = false;
        audition_.noteOn = true;
        audition_.noteOff = now + kHearTime;
        SendToAudio({AudioEvent::Type::NoteOn, uint8_t(track), audition_.note, 0.8f});
    } else if (audition_.noteOn && now >= audition_.noteOff) {
        StopHearing();
    }
}

void App::HearAgain() {
    if (sampler_.browser.tab == BrowserState::Files) {
        RequestPreview(std::chrono::milliseconds(0));
        return;
    }
    StopHearing();
    audition_.hear = true;
}

void App::UseSound() {
    BrowserState& b = sampler_.browser;
    if (b.tab == BrowserState::Files) {
        const char* name = BrowserFile();
        if (!name) return;
        // The file replaces the sound for good, so there is nothing to go back to.
        if (audition_.haveBase && audition_.pending) ApplySound(audition_.track, audition_.kept);
        audition_.haveBase = audition_.pending = false;
        LoadSelectedFile(name, shiftHeld_ || b.mono);
        return;
    }
    if (audition_.wanted) AuditionNow();  // pressed before it was on the track
    if (!audition_.pending) return;
    const int track = audition_.track;
    const TrackSound& old = audition_.opened;
    audition_.kept = CaptureSound(track);
    audition_.pending = false;
    if (old.engine != audition_.kept.engine) {  // ENGINE brings the old one back, as it was
        for (int i = 0; i < kNumEngineKnobs; ++i) engineKnobs_[track][int(old.engine)][i] = old.params[EngineKnob(i)];
        engineKept_[track][int(old.engine)] = true;
    }
    PublishSampler();
}

void App::UndoSound() {
    if (!audition_.haveBase) return;
    StopHearing();
    audition_.wanted = false;
    ApplySound(audition_.track, audition_.opened);
    audition_.kept = audition_.opened;
    audition_.pending = false;
    PublishSampler();
}

void App::SoundPageKnob(int slot, float change) {
    BrowserState& b = sampler_.browser;
    if (slot == browser::kLevel) {
        if (b.tab != BrowserState::Files) return;
        b.level = std::min(1.0f, std::max(0.0f, b.level + change));
        SendToAudio({AudioEvent::Type::PreviewLevel, 0, 0, b.level});
        PublishSampler();
        return;
    }
    if (slot != browserTurnSlot_) browserTurn_ = 0.0f;
    browserTurnSlot_ = slot;
    browserTurn_ += change;
    const int steps = int(browserTurn_ / kPageStep);
    if (steps == 0) return;
    browserTurn_ -= float(steps) * kPageStep;
    const bool up = steps > 0;
    switch (slot) {
        case browser::kTab: SetSoundTab(b.tab + (up ? 1 : -1)); return;
        case browser::kEntry: SelectSound(steps); return;
        case browser::kHear:
            b.autoPreview = up;
            if (!up) {
                preview_.wanted = false;
                DropPreview();
                StopHearing();
            }
            break;
        case browser::kLoad:
            if (b.tab == BrowserState::Files) {
                b.mono = up;
            } else if (b.loadKnobs != up) {
                b.loadKnobs = up;
                if (audition_.pending) audition_.wanted = true, audition_.due = Clock::now();
            }
            break;
        default: return;
    }
    PublishSampler();
}

const Sound* App::FindSound(EngineId engine, const char* name) const {
    if (!name[0]) return nullptr;
    for (const std::vector<Sound>* list : {&mine_.sounds, &factory_.sounds})
        for (const Sound& s : *list)
            if (s.engine == engine && s.name == name) return &s;
    return nullptr;
}

// What the screens show about sounds: the page, and the name of the sound of the selected track.
void App::FillSoundState(SamplerState& s) {
    const int track = model_.track.load(std::memory_order_relaxed);
    const EngineId engine = EngineId(model_.engine[track].load(std::memory_order_relaxed));
    Copy(s.soundName, soundName_[track]);
    const Sound* def = FindSound(engine, soundName_[track]);
    s.soundKnown = def != nullptr;
    for (int p = 0; p < kNumParams; ++p) s.soundParams[p] = def ? def->params[p] : 0.0f;

    BrowserState& b = s.browser;
    const int tab = b.tab;
    b.count = SoundCount(tab);
    b.selected = SelectedEntry();
    b.bank[0] = 0;
    b.name[0] = 0;
    b.about[0] = 0;
    for (auto& k : b.knobs) k[0] = 0;
    for (auto& v : b.values) v[0] = 0;
    b.rowCount = 0;
    b.selectedRow = 0;
    b.pending = audition_.pending;
    b.canUndo = audition_.haveBase &&
                (audition_.pending || !SameSounds(audition_.kept, audition_.opened));
    b.canSave = false;
    b.locksWarn = false;
    b.favourite = false;
    b.mine = false;
    if (tab == BrowserState::Files) {
        const BrowserList& list = browserLists_[kFileList];
        const FileList& all = loader_.Files();
        const int top = std::max(0, std::min(list.selected - kSoundRows / 2, list.count - kSoundRows));
        b.rowCount = std::min(kSoundRows, list.count - top);
        b.selectedRow = list.selected - top;
        for (int i = 0; i < b.rowCount; ++i) {
            const SampleFile& listed = all.files[list.files[top + i]];
            b.rows[i] = {};
            ShowPath(b.rows[i].name, listed.name);
            b.rows[i].bytes = listed.bytes;
        }
        return;
    }
    b.canSave = int(engine) < kFirstSynthTabs;

    // The rows. Of the DX7 banks only the selected one is in RAM, so a page of the list does not leave it.
    const std::vector<const Sound*> sounds = SoundsOfTab(tab);
    const int builtIn = int(sounds.size());
    int first = 0, end = builtIn;
    if (tab == BrowserState::Dx7 && b.selected >= builtIn) {
        first = builtIn + (b.selected - builtIn) / kDx7BankVoices * kDx7BankVoices;
        end = first + kDx7BankVoices;
        std::snprintf(b.bank, sizeof b.bank, "%.39s", FileNameOf(browserLists_[kBankList].name));
        if (!BankReady()) return;
    }
    const int top = std::max(first, std::min(b.selected - kSoundRows / 2, end - kSoundRows));
    b.rowCount = std::max(0, std::min(kSoundRows, std::min(end, b.count) - top));
    b.selectedRow = b.selected - top;
    const TrackSound now = audition_.haveBase ? audition_.kept : CaptureSound(track);
    for (int i = 0; i < b.rowCount; ++i) {
        BrowserState::Row& row = b.rows[i];
        row = {};
        Sound made;
        const Sound* sound = top + i < builtIn ? sounds[size_t(top + i)] : nullptr;
        if (!sound && SoundAt(tab, top + i, made)) sound = &made;
        if (!sound) continue;
        if (sound == &made)
            std::snprintf(row.name, sizeof row.name, "%02d  %s", (top + i - builtIn) % kDx7BankVoices + 1,
                          sound->name.c_str());
        else
            Copy(row.name, sound->name.c_str());
        Copy(row.note, sound->category.c_str());
        row.mark = sound->engine == now.engine && sound->name == now.name;
    }

    Sound highlighted;
    if (!SoundAt(tab, b.selected, highlighted)) return;
    const TrackSound shown = WithSound(now, highlighted);
    Copy(b.name, highlighted.name.c_str());
    Copy(b.about, highlighted.about.c_str());
    b.engine = uint8_t(highlighted.engine);
    for (int i = 0; i < 4; ++i) {
        // PLAITS: the model is in the list, so the fourth card says how long a note lasts.
        const int slot = highlighted.engine != EngineId::Plaits ? i : i < 3 ? i + 1 : int(kDecay);
        Copy(b.knobs[i], ParamName(highlighted.engine, slot));
        FormatParam(highlighted.engine, slot, shown.params[slot], b.values[i], sizeof b.values[i]);
        char patch[11];
        if (highlighted.engine == EngineId::Plaits && slot == 1 &&
            SixOpPatchName(PlaitsModelIndex(shown.params[0]), shown.params[1], patch))
            Copy(b.values[i], patch);
    }
    uint32_t engineSlots = 0;
    for (int slot = 0; slot < kNumLockSlots; ++slot)
        if (IsEngineKnob(slot)) engineSlots |= 1u << slot;
    b.locksWarn = highlighted.engine != now.engine && (LockedSlots(pattern_.tracks[track]) & engineSlots) != 0;
    b.favourite = IsFavourite(highlighted);
    b.mine = tab == BrowserState::Mine && b.selected < int(mine_.sounds.size());
}

bool App::SameSounds(const TrackSound& a, const TrackSound& b) {
    if (a.engine != b.engine || a.trim != b.trim || a.hasPatch != b.hasPatch ||
        (a.hasPatch && std::memcmp(a.patch.bytes, b.patch.bytes, sizeof a.patch.bytes) != 0))
        return false;
    for (int p = 0; p < kNumParams; ++p)
        if (p != kFxSend && std::fabs(a.params[p] - b.params[p]) > kRounding) return false;
    return true;
}

}  // namespace monad
