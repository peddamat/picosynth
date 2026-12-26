// The sound page (BROWSER) and the sound that each track has. See docs/PRESETS.md.
//
// Turning to a sound puts it on the track, so it is heard through the pattern, the filter and the effects. It is
// only kept after USE IT: leaving the page in any other way brings the old one back.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>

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

namespace {
std::string FavouriteKey(const Sound& s) { return std::to_string(int(s.engine)) + "\t" + s.name; }

std::string ReadWhole(const std::string& path) {
    std::ifstream in(std::filesystem::u8path(path), std::ios::binary);
    std::string text(size_t(1) << 20, '\0');
    in.read(&text[0], std::streamsize(text.size()));
    text.resize(size_t(in.gcount()));
    return text;
}
}  // namespace

void App::SetSoundFolder(const std::string& utf8) {
    loader_.SetSoundFolder(utf8);
    mine_ = {};
    favourites_.clear();
    ReadSounds(ReadWhole(utf8 + "/mine.sounds"), mine_);  // stays empty if there is none
    std::istringstream lines(ReadWhole(utf8 + "/favourites.txt"));
    for (std::string line; std::getline(lines, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (!line.empty()) favourites_.push_back(line);
    }
}

void App::WriteSoundFiles(bool favourites) {
    if (loader_.SoundFolder().empty()) return;
    std::string text;
    if (favourites)
        for (const std::string& line : favourites_) text += line + "\n";
    else
        text = WriteSounds(mine_);
    // A file with something this program does not know is from a later one, and would lose it.
    const bool refused = !favourites && mine_.fromNewer;
    if (refused || !loader_.RequestSoundFile(favourites ? "favourites.txt" : "mine.sounds", std::move(text)))
        Copy(sampler_.browser.message, "NOT SAVED TO THE CARD");
}

bool App::IsFavourite(const Sound& s) const {
    return std::find(favourites_.begin(), favourites_.end(), FavouriteKey(s)) != favourites_.end();
}

void App::FavouriteSound() {
    Sound sound;
    const int tab = sampler_.browser.tab;
    if (tab == BrowserState::Files || !SoundAt(tab, SelectedEntry(), sound) || !sampler_.browser.canFavourite) return;
    const std::string key = FavouriteKey(sound);
    const auto at = std::find(favourites_.begin(), favourites_.end(), key);
    if (at == favourites_.end()) favourites_.push_back(key);
    else favourites_.erase(at);
    sampler_.browser.message[0] = 0;
    WriteSoundFiles(true);
    PublishSampler();
}

// SAVE MINE: keeps what is on the track, then asks for a name.
void App::SaveSound() {
    const int track = model_.track.load(std::memory_order_relaxed);
    if (model_.engine[track].load(std::memory_order_relaxed) >= kFirstSynthTabs) return;
    if (audition_.wanted) AuditionNow();
    if (audition_.pending) UseSound();
    const TrackSound now = CaptureSound(track);
    saveDraft_ = {};
    saveDraft_.engine = now.engine;
    for (int p = 0; p < kNumParams; ++p)
        if (p != kFxSend) saveDraft_.params[p] = now.params[p];
    saveDraft_.trim = now.trim;
    saveDraft_.hasPatch = now.engine == EngineId::MsfaDx7 && now.hasPatch;
    if (saveDraft_.hasPatch) saveDraft_.patch = now.patch;
    const Sound* from = FindSound(now.engine, now.name);
    saveDraft_.category = from && from->category != "bank" ? from->category : "mine";
    saveDraft_.about = "Saved here.";
    const std::string suggestion = now.name[0] ? std::string(now.name) : std::string("MY SOUND");
    char of[64];
    std::snprintf(of, sizeof of, "the sound of track %d", track + 1);
    StartName(sampler_.naming, suggestion.c_str(), of);
    sampler_.naming.saving = true;
    replaceAsked_[0] = 0;
    namePad_ = -1;
    nameTurn_[0] = nameTurn_[1] = 0.0f;
    model_.overlay.store(uint8_t(Overlay::Name), std::memory_order_relaxed);
    PublishSampler();
}

// The keys of the Name page, when it names a sound.
void App::SaveNamed(Action action) {
    NameState& naming = sampler_.naming;
    namePad_ = -1;
    naming.message[0] = 0;
    const auto back = [this] {
        model_.overlay.store(uint8_t(Overlay::None), std::memory_order_relaxed);
        ToggleSoundPage();
    };
    if (action == Action::NameSpace) {
        AddSpace(naming);
    } else if (action == Action::NameDelete) {
        EraseChosen(naming);
    } else if (action == Action::NameCancel) {
        back();
        return;
    } else if (naming.text[0] != 0) {
        const std::string name = naming.text;
        const auto taken = [&](const Sound& s) { return s.name == name && s.engine == saveDraft_.engine; };
        const auto mine = std::find_if(mine_.sounds.begin(), mine_.sounds.end(), taken);
        if (name.size() >= size_t(kMaxSoundName)) {
            Copy(naming.message, "TOO LONG FOR A SOUND");
        } else if (std::any_of(factory_.sounds.begin(), factory_.sounds.end(), taken)) {
            Copy(naming.message, "A FACTORY SOUND HAS IT");
        } else if (mine != mine_.sounds.end() && name != replaceAsked_) {
            Copy(replaceAsked_, name.c_str());
            Copy(naming.message, "OK AGAIN REPLACES IT");
        } else {
            saveDraft_.name = name;
            size_t at = size_t(mine - mine_.sounds.begin());
            if (mine != mine_.sounds.end()) *mine = saveDraft_;
            else mine_.sounds.push_back(saveDraft_);
            const int track = model_.track.load(std::memory_order_relaxed);
            Copy(soundName_[track], name.c_str());
            soundAt_[BrowserState::Mine] = int(at);
            back();
            SetSoundTab(BrowserState::Mine);
            WriteSoundFiles(false);
        }
    }
    PublishSampler();
}

// DELETE on MINE, after a second press for the same sound.
void App::DeleteSound() {
    const int at = SelectedEntry();
    if (sampler_.browser.tab != BrowserState::Mine || at < 0 || at >= int(mine_.sounds.size())) return;
    const std::string name = mine_.sounds[size_t(at)].name;
    if (name != deleteSound_) model_.asked.store(uint8_t(Action::None), std::memory_order_relaxed);
    Copy(deleteSound_, name.c_str());
    if (!Confirmed(Action::DeleteSound)) return;
    mine_.sounds.erase(mine_.sounds.begin() + at);
    deleteSound_[0] = 0;
    audition_.wanted = false;
    WriteSoundFiles(false);
    PublishSampler();
}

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
    if (loader_.TakeWriteFailure()) {
        Copy(sampler_.browser.message, "NOT SAVED TO THE CARD");
        PublishSampler();
    }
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
    if (SoundCount(sampler_.browser.tab) == 0) return;  // as the lights say
    if (sampler_.browser.tab == BrowserState::Files) {
        if (BrowserFile()) RequestPreview(std::chrono::milliseconds(0));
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
    b.canSave = int(engine) < kFirstSynthTabs;
    b.locksWarn = false;
    b.favourite = false;
    b.canFavourite = false;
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
    b.canFavourite = !b.mine && highlighted.category != "bank";
}

bool App::SameSounds(const TrackSound& a, const TrackSound& b) {
    if (a.engine != b.engine || a.trim != b.trim || a.hasPatch != b.hasPatch ||
        (a.hasPatch && std::memcmp(a.patch.bytes, b.patch.bytes, sizeof a.patch.bytes) != 0))
        return false;
    for (int p = 0; p < kNumParams; ++p)
        if (p != kFxSend && std::fabs(a.params[p] - b.params[p]) > kRounding) return false;
    return true;
}

App::SoundStep App::SoundStepOf(int track) const {
    SoundStep s;
    s.sound = CaptureSound(track);
    Copy(s.file, sources_[track].file);
    s.check = sources_[track].check;
    s.downmix = sources_[track].downmix;
    return s;
}

// FX SEND counts here, because its knob is on the page.
bool App::SameStep(const SoundStep& a, const SoundStep& b) {
    return SameSounds(a.sound, b.sound) && std::fabs(a.sound.params[kFxSend] - b.sound.params[kFxSend]) <= kRounding &&
           std::strcmp(a.file, b.file) == 0 && a.downmix == b.downmix;
}

void App::ForgetSounds(int track) {
    soundHistory_[track].Clear();
    seenSound_[track] = SoundStepOf(track);
}

// Like KeepHistory: finds what has changed in the sounds, whatever did it. event: the cause, null for a file.
void App::KeepSounds(const InputEvent* event) {
    const auto relaxed = std::memory_order_relaxed;
    const bool turned = event && event->type == InputEvent::Type::EncoderTurn;
    uint32_t gesture = PatternHistory::kNoGesture;
    if (turned)
        gesture = 1u << 31 | uint32_t(model_.view.load(relaxed)) << 8 | uint32_t(model_.soundPage.load(relaxed)) << 4 | event->index;
    else if (event && event->type == InputEvent::Type::NavTurn)
        gesture = 1u << 31 | 1u << 16;
    // A macro moves knobs of many tracks, and turning it back is easier.
    const bool macro = turned && Overlay(model_.overlay.load(relaxed)) == Overlay::Macro;
    bool added = false;
    for (int t = 0; t < kNumTracks; ++t) {
        // Not while a sound or an engine is only tried, and not between choosing a file and its arrival.
        if (audition_.open && audition_.track == t && audition_.pending) continue;
        if (pick_.open && pick_.track == t) continue;
        if ((loads_[t].wanted || loadingTrack_ == t) && !loads_[t].keepEngine) continue;
        const SoundStep now = SoundStepOf(t);
        if (SameStep(seenSound_[t], now)) {
            Copy(seenSound_[t].sound.name, now.sound.name);
            continue;
        }
        if (!macro) soundHistory_[t].Add(seenSound_[t], gesture, Clock::now());
        added |= !macro;
        seenSound_[t] = now;
    }
    if (added) PublishBank();
}

void App::UndoTrackSound(bool redo) {
    const int track = model_.track.load(std::memory_order_relaxed);
    SoundStep step = SoundStepOf(track);
    History<SoundStep>& history = soundHistory_[track];
    if (!(redo ? history.Redo(step) : history.Undo(step))) return;
    RestoreSound(track, step);
    seenSound_[track] = SoundStepOf(track);
    PublishBank();
    PublishSampler();
}

void App::RestoreSound(int track, const SoundStep& step) {
    const auto relaxed = std::memory_order_relaxed;
    if (recordingTrack_ == track) StopAutomation();
    TrackSource& source = sources_[track];
    TrackLoad& load = loads_[track];
    const bool same = std::strcmp(source.file, step.file) == 0 && source.downmix == step.downmix &&
                      !(source.check != step.check);
    const bool coming = load.wanted || loadingTrack_ == track;
    const bool reload = !same || (step.file[0] && !trackFile_[track] && !(coming && load.keepEngine));
    if (reload || (coming && !load.keepEngine)) {  // what is still on its way is not wanted
        ++load.serial;
        load.wanted = false;
        if (takeTrack_ == track) takeTrack_ = -1;
        if (sampler_.status != SamplerState::Status::Idle && sampler_.loadTrack == track)
            sampler_.status = SamplerState::Status::Idle;
    }
    if (reload) {  // as for a project
        Copy(source.file, step.file);
        source.check = step.check;
        source.changed = false;
        source.downmix = step.downmix;
        trackFile_[track] = {};
        load.wanted = load.unloadFirst = load.keepEngine = step.file[0] != 0;
        load.downmix = step.downmix;
        load.chosen = false;
        load.check = step.check;
        Copy(load.name, step.file);
        loadFailed_ &= uint8_t(~(1u << track));
        skipped_ &= uint8_t(~(1u << track));
    }
    const EngineId before = EngineId(model_.engine[track].load(relaxed));
    if (before != step.sound.engine) {  // ENGINE brings it back, as it was
        for (int i = 0; i < kNumEngineKnobs; ++i)
            engineKnobs_[track][int(before)][i] = model_.params[track][EngineKnob(i)].load(relaxed);
        engineKept_[track][int(before)] = true;
    }
    ApplySound(track, step.sound);
    SetKnob(track, kFxSend, step.sound.params[kFxSend]);
    // The engine lets go of the old file, and is silent until the other one is here.
    if (reload && (step.sound.engine == EngineId::Sampler || step.sound.engine == EngineId::SoundFont))
        RequestEngineSwap(track, step.sound.engine);
}

}  // namespace monad
