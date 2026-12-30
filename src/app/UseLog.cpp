#include "app/UseLog.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "engine/Params.h"
#include "hal/Mk3Backend.h"
#include "ui/Actions.h"
#include "ui/SamplerView.h"
#include "ui/Theme.h"
#include "ui/Ui.h"

namespace monad {

namespace {

constexpr char kMarkStart[] = "picosynth mark ";
constexpr auto kRest = std::chrono::milliseconds(700);  // a knob that rests so long has been turned
constexpr auto kHeld = std::chrono::milliseconds(350);  // a button that was down so long was held

struct NoPanel final : Mk3Backend {
    bool ReadInput(InputEvent&, int) override { return false; }
    bool Blit(int, const Rect&, const uint16_t*, int) override { return true; }
    void ShowPanel(const PanelState&) override {}
};

const char* NameOfView(View v) {
    static constexpr const char* kNames[] = {"SOUND", "SEQ", "SAMPLER", "MIX"};
    return kNames[int(v) & 3];
}

// Everything that says which page it is and what it is about. It changes with a push, not with every frame.
std::string PageOf(const UiState& s) {
    char text[320];
    const SamplerState& p = sampler::StateOf(s);
    std::snprintf(text, sizeof text, "%s", NameOfView(s.view));
    std::string page = text;
    if (s.overlay != Overlay::None) page += std::string("/") + NameOf(s.overlay);
    if (s.shiftPage) page += "/shift";
    std::snprintf(text, sizeof text, ", track %c %s", TrackLetter(s.track), EngineName(s.engine));
    page += text;
    if (p.soundName[0]) page += std::string(" '") + p.soundName + "'";
    std::snprintf(text, sizeof text, ", pattern %d, step %d, octave %d", 1 + (s.bank.activePat[s.track] & 3), s.selectedStep + 1,
                  s.octave);
    page += text;
    static constexpr const char* kPads[] = {"pads", "keyboard", "chords", "steps"};
    page += std::string(", ") + kPads[int(s.padMode) & 3];
    if (s.view == View::Mix) page += ", fx page " + std::to_string(s.fxPage + 1);
    if (s.overlay == Overlay::Learn || s.learn.On()) page += ", lesson " + std::to_string(int(s.learn.lesson) + 1);
    if (s.learn.On()) page += " step " + std::to_string(int(s.learn.step) + 1);
    if (s.overlay == Overlay::Settings) page += ", settings page " + std::to_string(int(s.device.page) + 1);
    if (s.overlay == Overlay::Browser) {
        const int row = p.browser.selectedRow;
        page += ", tab " + std::to_string(int(p.browser.tab)) + ", highlighted '" +
                (row >= 0 && row < p.browser.rowCount ? p.browser.rows[row].name : "") + "'";
    }
    if (s.overlay == Overlay::File) {
        const int row = p.project.selectedRow;
        page += std::string(", highlighted '") + (row >= 0 && row < p.project.rowCount ? p.project.rows[row].name : "") + "'";
    }
    page += std::string(", song '") + p.project.name + "'";
    if (theme::PatternOf(s).playing) page += ", playing";
    if (s.rec) page += ", REC";
    if (s.eventsMode || s.lockActive) page += ", locking";
    if (s.bank.songChain) page += ", SONG scene " + std::to_string((s.bank.activeScene & 7) + 1);
    if (s.mutedTracks) page += ", muted";
    for (int t = 0; t < kNumTracks; ++t)
        if (s.mutedTracks >> t & 1) page += std::string(" ") + TrackLetter(t);
    if (s.asked != Action::None) page += ", asks";
    return page;
}

}  // namespace

const char* NameOf(Button b) {
    switch (b) {
        case Button::ViewSound: return "SOUND";
        case Button::ViewSeq: return "SEQ";
        case Button::ViewSampler: return "SAMPLER";
        case Button::ViewMix: return "MIX";
        case Button::Mute: return "MUTE";
        case Button::Engine: return "ENGINE";
        case Button::Play: return "PLAY";
        case Button::Solo: return "SOLO";
        case Button::PadMode: return "PAD MODE";
        case Button::Keyboard: return "KEYBOARD";
        case Button::Chords: return "CHORDS";
        case Button::StepMode: return "STEP";
        case Button::FixedVel: return "FIXED VEL";
        case Button::PrevTrack: return "4D left";
        case Button::NextTrack: return "4D right";
        case Button::OctaveDown: return "4D down";
        case Button::OctaveUp: return "4D up";
        case Button::NavPush: return "4D push";
        case Button::Shift: return "SHIFT";
        case Button::Restart: return "RESTART";
        case Button::Stop: return "STOP";
        case Button::Rec: return "REC";
        case Button::Erase: return "ERASE";
        case Button::Tap: return "TAP";
        case Button::Follow: return "FOLLOW";
        case Button::Tempo: return "TEMPO";
        case Button::Swing: return "SWING";
        case Button::Volume: return "VOLUME";
        case Button::NoteRepeat: return "NOTE REPEAT";
        case Button::StripPitch: return "PITCH";
        case Button::StripMod: return "MOD";
        case Button::StripPerform: return "PERFORM";
        case Button::StripNotes: return "NOTES";
        case Button::Scene: return "SCENE";
        case Button::Pattern: return "PATTERN";
        case Button::Events: return "EVENTS";
        case Button::Variation: return "VARIATION";
        case Button::Duplicate: return "DUPLICATE";
        case Button::Select: return "SELECT";
        case Button::Lock: return "LOCK";
        case Button::Browser: return "BROWSER";
        case Button::File: return "FILE";
        case Button::Auto: return "AUTO";
        case Button::Macro: return "MACRO";
        case Button::PagePrev: return "<";
        case Button::PageNext: return ">";
        case Button::Settings: return "SETTINGS";
        case Button::Sampling: return "SAMPLING";
        default: return "?";  // the groups and the keys above the screen have numbers
    }
}

const char* NameOf(Overlay page) {
    static constexpr const char* kNames[kNumOverlays] = {
        "",         "pad",    "transport", "pattern", "sounds", "file",  "macro",   "step",     "song",    "versions", "name",     "mute",
        "solo",     "snapshots", "automation", "duplicate", "erase", "missing", "no card", "export", "settings", "goodbye",  "arpeggio", "sampling",
        "engines",  "learn",    "strip",    "recording"};
    static_assert(sizeof kNames / sizeof kNames[0] == kNumOverlays && int(Overlay::Recording) + 1 == kNumOverlays);
    return kNames[int(page) % kNumOverlays];
}

int UseLog::NumberOf(const std::string& mark) { return std::atoi(mark.c_str() + sizeof kMarkStart - 1); }

void UseLog::Enable(const std::string& firstLine) {
    on_ = true;
    Line(Clock::now(), firstLine);
}

void UseLog::Line(Clock::time_point time, const std::string& text) {
    char stamp[24];
    std::snprintf(stamp, sizeof stamp, "%.1f ", std::chrono::duration<double>(time.time_since_epoch()).count());
    tail_.push_back(stamp + text + "\n");
    if (tail_.size() > kTail) tail_.pop_front();
    waiting_ += tail_.back();
}

void UseLog::EndTurn() {
    if (knob_ < 0) return;
    char text[96];
    if (knob_ == 8)
        std::snprintf(text, sizeof text, "4D turned %+d", int(std::lround(turned_)));
    else
        std::snprintf(text, sizeof text, "knob %d %s%+.2f", knob_ + 1, knobText_.c_str(), double(turned_));
    knob_ = -1;
    Line(last_, text);
}

void UseLog::EndPads() {
    if (pads_ == 0) return;
    Line(last_, padText_ + (pads_ > 12 ? " and " + std::to_string(pads_ - 12) + " more" : ""));
    pads_ = 0;
}

void UseLog::See(const UiState& s, const Event& e) {
    const InputEvent& i = e.event;
    const bool turn = i.type == InputEvent::Type::EncoderTurn || i.type == InputEvent::Type::NavTurn;
    if (turn) {
        const int knob = i.type == InputEvent::Type::NavTurn ? 8 : i.index & 7;
        EndPads();
        if (knob != knob_) {
            EndTurn();
            turned_ = 0.0f;
            knobText_.clear();
        }
        knob_ = knob;
        turned_ += i.value;
        last_ = e.time;
        return;
    }
    if (i.type == InputEvent::Type::PadHit) {
        if (i.value <= 0.0f) return;
        EndTurn();
        if (pads_ == 0) padText_ = "pads";
        if (++pads_ <= 12) padText_ += " " + std::to_string(i.index + 1);
        last_ = e.time;
        return;
    }
    if (i.type == InputEvent::Type::StepToggle) {
        Line(e.time, "step " + std::to_string(i.index + 1) + " on the screen");
        return;
    }
    if (i.type != InputEvent::Type::Button || i.index > uint8_t(Button::Last)) return;
    EndTurn();
    EndPads();
    const Button b = Button(i.index);
    char name[48];
    if (b >= Button::Track1 && b < Button::Play) {
        std::snprintf(name, sizeof name, "group %c", 'A' + (i.index - int(Button::Track1)));
    } else if (b >= Button::Action1 && b <= Button::Action4) {
        const int key = i.index - int(Button::Action1);
        std::snprintf(name, sizeof name, "key %d %s", key + 1, ActionKeyOf(s, key).name);
    } else {
        std::snprintf(name, sizeof name, "%s", NameOf(b));
    }
    if (i.value >= 0.5f) {
        down_[i.index] = e.time;
        Line(e.time, name);
    } else if (e.time - down_[i.index] >= kHeld && down_[i.index] != Clock::time_point{}) {
        char text[80];
        std::snprintf(text, sizeof text, "%s let go after %.1f s", name, std::chrono::duration<double>(e.time - down_[i.index]).count());
        Line(e.time, text);
    }
}

void UseLog::Frame(const UiState& s) {
    if (!on_) return;
    Event e;
    while (events_.Pop(e)) See(s, e);
    if (knob_ >= 0 && knob_ < 8) {
        const theme::Knob k = Ui::KnobOf(s, knob_);
        knobText_ = k.name[0] ? std::string(k.name) + " " + k.text + ", " : "without a function, ";
    }
    const auto now = Clock::now();
    if (now - last_ >= kRest) {
        EndTurn();
        EndPads();
    }
    std::string page = PageOf(s);
    if (page != page_) {
        EndTurn();
        EndPads();
        page_ = std::move(page);
        Line(now, "= " + page_);
    }

    const int wanted = wanted_.load(std::memory_order_acquire);
    if (wanted != marked_) {
        marked_ = wanted;
        EndTurn();
        EndPads();
        Line(now, "MARK " + std::to_string(wanted));
        auto mark = std::make_unique<std::string>(kMarkStart + std::to_string(wanted) + "\n");
        for (const std::string& line : tail_) *mark += line;
        *mark += PictureOf(s);
        delete mark_.exchange(mark.release(), std::memory_order_release);
    }
    if (!waiting_.empty() && lines_.load(std::memory_order_relaxed) == nullptr) {
        lines_.store(new std::string(std::move(waiting_)), std::memory_order_release);
        waiting_.clear();
    }
}

std::string PictureOf(UiState s) {
    s.shiftHeld = s.shiftPage = false;
    s.notice = Notice::None;
    const auto ui = std::make_unique<Ui>();
    NoPanel none;
    ui->Render(s, none);
    std::string out = "picture " + std::to_string(kScreenW) + " " + std::to_string(kScreenH) + "\n";
    for (int screen = 0; screen < 2; ++screen) {
        const uint16_t* const pixels = ui->Screen(screen).Row(0);
        for (int i = 0, run; i < kScreenW * kScreenH; i += run) {
            for (run = 1; run < 256 && i + run < kScreenW * kScreenH && pixels[i + run] == pixels[i];) ++run;
            out += char(run - 1);
            out += char(pixels[i] & 255);
            out += char(pixels[i] >> 8);
        }
    }
    return out;
}

}  // namespace monad
