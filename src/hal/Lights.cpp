#include "hal/Lights.h"

#include <algorithm>

#include "engine/Harmony.h"
#include "ui/ShiftButtons.h"
#include "ui/UiState.h"

namespace monad {

namespace {

// Of the buttons that can be held, the one that decides what the pads do.
enum class Held { Nothing, Shift, Erase, Duplicate, Perform, Mix };

Held HeldButton(const PanelState& s) {
    return s.holding == Overlay::Mute || s.holding == Overlay::Solo ? Held::Mix
           : s.eraseHeld   ? Held::Erase
           : s.dupHeld     ? Held::Duplicate
           : s.performHeld ? Held::Perform
           : s.shiftHeld   ? Held::Shift
                           : Held::Nothing;
}

bool ArrowsTurnPages(const PanelState& s) { return ArrowsTurnPages(View(s.view), s.overlay, s.padMode, s.seqPages); }

bool OnSceneScreen(const PanelState& s) { return s.overlay == Overlay::Song; }

Light KeyLight(const PanelState& s, int key, Light::Level ready) {
    switch (s.keys[key].state) {
        case ActionKey::Ready: return {Light::kWhite, ready};
        case ActionKey::On: return {Light::kWhite, Light::Bright};
        case ActionKey::Asks: return {Light::kWhite, s.beat ? Light::Bright : Light::Off};
        default: return {};
    }
}

// Only what works together with the held button is lit, and bright, because off and dim look alike in daylight.
void LightHeld(const PanelState& s, Held held, PanelLights& l) {
    const auto light = [&l](Button b, bool works = true) {
        if (works) l[b] = {Light::kWhite, Light::Bright};
    };
    switch (held) {
        case Held::Mix:
            light(Button::Mute);
            light(Button::Solo);
            for (int k = 0; k < kActionKeys; ++k) l[Button(int(Button::Action1) + k)] = KeyLight(s, k, Light::Bright);
            break;
        case Held::Erase:
            l[Button::Erase] = {Light::kRed, Light::Bright};
            light(Button::PagePrev, s.seqPage > 0 && !s.stepHeld);
            light(Button::PageNext, s.seqPage + 1 < s.seqPages && !s.stepHeld);
            break;
        case Held::Duplicate:
            light(Button::Duplicate);
            light(Button::Variation);  // mixes two patterns
            for (int k = 0; k < kActionKeys && s.holding == Overlay::Copy; ++k)
                l[Button(int(Button::Action1) + k)] = KeyLight(s, k, Light::Bright);
            break;
        case Held::Perform:
            light(Button::StripPerform);
            light(Button::PagePrev, s.throwPage > 0);
            light(Button::PageNext, s.throwPage + 1 < kThrowPages);
            break;
        case Held::Shift:
            light(Button::Shift);
            // The Shift page lists the same table. The 4D push has no light.
            for (int i = 0; i < kNumShiftButtons; ++i)
                if (ShiftButtonAt(i).button != Button::NavPush)
                    light(ShiftButtonAt(i).button, (s.shiftButtons >> i & 1) != 0);
            for (int k = 0; k < kActionKeys && s.shiftKeys; ++k)
                l[Button(int(Button::Action1) + k)] = KeyLight(s, k, Light::Bright);
            break;
        case Held::Nothing: break;
    }
}

void LightButtons(const PanelState& s, PanelLights& l) {
    const auto light = [&l](Button b, bool on = false, uint8_t color = Light::kWhite) {
        l[b] = {on ? color : Light::kWhite, on ? Light::Bright : Light::Dim};
    };
    const uint8_t track = uint8_t(1u << (s.track & 7));

    // One light says which page is open. A view under another page is not it.
    // The page of a held step belongs to SEQ, and closes with the pad.
    const bool heldPage = s.overlay == Overlay::Step && s.stepHeld && !s.eventsMode && s.view == int(View::Seq);
    for (int v = 0; v < 4; ++v)
        light(Button(int(Button::ViewSound) + v), (s.overlay == Overlay::None || heldPage) && s.view == v);
    light(Button::Browser, s.overlay == Overlay::Browser);
    light(Button::File, s.overlay == Overlay::File || s.overlay == Overlay::Export || s.overlay == Overlay::Versions ||
                            s.overlay == Overlay::Name || s.overlay == Overlay::Missing);
    light(Button::Settings, s.overlay == Overlay::Settings);
    light(Button::Macro, s.overlay == Overlay::Macro || (s.macroAssign && s.beat));
    if (s.macroAssign && !s.beat) l[Button::Macro] = {};  // waits for a knob
    light(Button::Pattern, s.overlay == Overlay::Pattern);
    light(Button::Scene, OnSceneScreen(s));
    light(Button::Tempo, s.overlay == Overlay::Transport && s.transportFocus == 0);
    light(Button::Swing, s.overlay == Overlay::Transport && s.transportFocus == 1);
    light(Button::Volume, s.overlay == Overlay::Transport && s.transportFocus == 2);

    light(Button::Play, s.playing);
    light(Button::Restart);
    light(Button::Stop);
    light(Button::Rec, s.rec, Light::kRed);
    if (s.rec && !s.playing && !s.beat) l[Button::Rec] = {};  // waits for the first pad
    // SAMPLING records while other pages are open too. On its own page REC is about the take.
    const bool taping = s.take == SamplingState::Take::Recording, waits = s.take == SamplingState::Take::Waiting;
    light(Button::Sampling, s.overlay == Overlay::Sampling || taping || waits, taping || waits ? Light::kRed : Light::kWhite);
    if (waits && !s.beat) l[Button::Sampling] = {};
    if (s.overlay == Overlay::Sampling) {
        light(Button::Rec, taping || waits, Light::kRed);
        if (!s.canRecord || (waits && !s.beat)) l[Button::Rec] = {};
    }
    light(Button::Auto, s.automation, Light::kRed);
    light(Button::Erase);
    light(Button::Tap, s.tapped);
    light(Button::Follow, s.follow);
    light(Button::NoteRepeat, s.noteRepeat);
    light(Button::Lock, s.lockActive);
    light(Button::Events, s.eventsMode);
    light(Button::Variation);
    light(Button::Duplicate);
    light(Button::Select, s.learning ? s.learnKeys : s.overlay == Overlay::Song || s.overlay == Overlay::Learn);
    light(Button::Shift);
    light(Button::Engine, s.overlay == Overlay::Engines);
    light(Button::Mute, (s.mutedTracks & track) != 0);
    light(Button::Solo, (s.soloTracks & track) != 0);
    // A change that waits for the bar, after the button was let go.
    if (s.waitingMute && !s.beat) l[Button::Mute] = {};
    if (s.waitingSolo && !s.beat) l[Button::Solo] = {};
    if (s.waitingMute && s.beat) l[Button::Mute] = {Light::kWhite, Light::Bright};
    if (s.waitingSolo && s.beat) l[Button::Solo] = {Light::kWhite, Light::Bright};

    light(Button::FixedVel, s.fixedVel);
    light(Button::PadMode, s.padMode == PadMode::Pad);
    light(Button::Keyboard, s.padMode == PadMode::Keyboard);
    light(Button::Chords, s.padMode == PadMode::Chords);
    light(Button::StepMode, s.padMode == PadMode::Step);
    light(Button::StripPitch, !s.perform && s.stripMode == StripMode::Pitch);
    light(Button::StripMod, !s.perform && s.stripMode == StripMode::Mod);
    light(Button::StripPerform, s.perform || s.stripMode == StripMode::Perform);
    light(Button::StripNotes, !s.perform && s.stripMode == StripMode::Notes);

    for (int k = 0; k < kActionKeys; ++k) l[Button(int(Button::Action1) + k)] = KeyLight(s, k, Light::Dim);

    if (!s.listSideways || s.listLeft) light(Button::PrevTrack);
    if (!s.listSideways || s.listRight) light(Button::NextTrack);
    const bool rows = UpAndDownAreTracks(View(s.view), s.overlay);
    if (s.listOpen ? s.listUp : rows || s.octave < 7) light(Button::OctaveUp);
    if (s.listOpen ? s.listDown : rows || s.octave > 0) light(Button::OctaveDown);
    const bool pages = ArrowsTurnPages(s);
    if (s.perform ? s.throwPage > 0 : pages ? s.seqPage > 0 && !s.stepHeld : s.octave > 0) light(Button::PagePrev);
    if (s.perform ? s.throwPage + 1 < kThrowPages : pages ? s.seqPage + 1 < s.seqPages && !s.stepHeld : s.octave < 7)
        light(Button::PageNext);
}

// A track that cannot be heard is off, although its button still selects it. One whose file is missing blinks until
// that is settled.
void LightGroups(const PanelState& s, PanelLights& l) {
    const uint8_t heard = s.soloTracks != 0 ? s.soloTracks : uint8_t(~s.mutedTracks);
    for (int t = 0; t < kNumTracks; ++t)
        l[Button(int(Button::Track1) + t)] = {uint8_t(t), t == s.track            ? Light::Bright
                                                          : (heard >> t & 1) != 0 ? Light::Dim
                                                                                  : Light::Off};
    for (int t = 0; t < kNumTracks; ++t)
        if ((s.missingTracks >> t & 1) != 0)
            l[Button(int(Button::Track1) + t)] = {uint8_t(t), s.beat ? Light::Bright : Light::Off};
}

// While DUPLICATE is held: a group that would get something is lit, also if its track cannot be heard. The one that
// waits for its second press blinks, and the one that is copied from stays.
void LightCopyTargets(const PanelState& s, PanelLights& l) {
    for (int t = 0; t < kNumTracks; ++t) {
        const bool on = t == s.track || (t == s.copyAsks ? s.beat : (s.copyTargets >> t & 1) != 0);
        l[Button(int(Button::Track1) + t)] = {uint8_t(t), on ? Light::Bright : Light::Off};
    }
}

// A pattern of the track, or a scene on its screen: white plays, coloured is stored, dim is empty.
Light SlotPad(const PanelState& s, int pad) {
    const bool scenes = OnSceneScreen(s);
    const uint8_t track = uint8_t(s.track);
    if (pad >= (scenes ? kNumScenes : kPatternSlots)) return {};
    if (pad == (scenes ? s.queuedScene : s.queuedPat)) return {track, s.beat ? Light::Bright : Light::Off};
    if (pad == (scenes ? s.activeScene : s.activePat)) return {Light::kWhite, Light::Bright};
    return {track, ((scenes ? s.filledScenes : s.filledPats) >> pad & 1) != 0 ? Light::Bright : Light::Dim};
}

int PlayedStep(const PanelState& s, int length) {
    return (int(s.seqStep % uint32_t(length)) + s.seqShift + 2 * kSeqSteps * length) % length;
}

// An empty step is off, although a hit sets it. Otherwise the pattern would not stand out.
Light StepPad(const PanelState& s, int pad) {
    const uint8_t track = uint8_t(s.track);
    const int step = s.seqPage * kPageSteps + pad, length = std::max(1, int(s.seqLength));
    if ((s.padsHeld >> pad & 1) != 0) return {Light::kWhite, Light::Bright};
    if (s.playing && step == PlayedStep(s, length)) return {Light::kWhite, Light::Bright};
    if (step < length && (s.seqActiveMask >> pad & 1) != 0) return {track, Light::Bright};
    return {track, step == s.seqSelectedStep ? Light::Dim : Light::Off};
}

// The Automation page: the pads are the steps, and bright are those where the shown knob is recorded.
Light AutomationPad(const PanelState& s, int pad) {
    const uint8_t track = uint8_t(s.track);
    const int step = s.seqPage * kPageSteps + pad, length = std::max(1, int(s.seqLength));
    if ((s.padsHeld >> pad & 1) != 0) return {Light::kWhite, Light::Bright};
    if (s.playing && step == PlayedStep(s, length)) return {Light::kWhite, Light::Bright};
    if ((s.autoMask >> pad & 1) != 0) return {track, Light::Bright};
    return {track, step == s.seqSelectedStep ? Light::Dim : Light::Off};
}

// In the order of App::HandlePadHit.
Light Pad(const PanelState& s, Held held, int pad) {
    const uint8_t track = uint8_t(s.track);
    if (held == Held::Mix) {  // the tracks. Bright: not muted, or soloed
        if (pad >= kNumTracks) return {};
        const bool on = s.holding == Overlay::Solo ? (s.soloTracks >> pad & 1) != 0 : (s.mutedTracks >> pad & 1) == 0;
        if ((s.waitingTracks >> pad & 1) != 0) return {uint8_t(pad), s.beat ? Light::Bright : Light::Off};
        return {uint8_t(pad), on ? Light::Bright : Light::Dim};
    }
    if (s.perform && held == Held::Erase)
        return (s.throwLane >> (s.throwPage * kThrowPads + pad) & 1) != 0 ? Light{Light::kRed, Light::Bright} : Light{};
    if (s.perform)
        return (s.throwHeld >> (s.throwPage * kThrowPads + pad) & 1) != 0 ? Light{Light::kWhite, Light::Bright}
                                                                          : Light{track, Light::Dim};
    if (s.overlay == Overlay::Name) {  // the pads are letters here, and nothing else
        if (held == Held::Shift || held == Held::Erase || held == Held::Duplicate) return {};
        return {track, pad == s.namePad ? Light::Bright : Light::Dim};
    }
    if (held == Held::Erase) {
        const int filled = OnSceneScreen(s)                    ? s.filledScenes
                           : s.overlay == Overlay::Automation ? s.autoMask
                                                              : s.seqActiveMask | s.seqLockMask;
        return {Light::kRed, (filled >> pad & 1) != 0 ? Light::Bright : Light::Off};
    }
    if (held == Held::Duplicate) return SlotPad(s, pad);

    const bool slots = s.overlay == Overlay::Pattern || OnSceneScreen(s), step = s.padMode == PadMode::Step;
    const bool chooses = slots && pad < (OnSceneScreen(s) ? kNumScenes : kPatternSlots);
    if (held == Held::Shift)
        return {Light::kWhite, (s.shiftPads >> pad & 1) != 0 ? Light::Bright : (s.shiftOffered >> pad & 1) != 0 ? Light::Dim : Light::Off};
    if (chooses) return SlotPad(s, pad);
    if (s.overlay == Overlay::Pad && s.brain.leading) {  // the chords of the scale
        if (pad >= ScaleSize(s.brain.scale)) return {};
        if (pad == s.brain.cue) return {track, s.beat ? Light::Bright : Light::Off};
        return pad == s.brain.degree ? Light{Light::kWhite, Light::Bright} : Light{track, Light::Dim};
    }
    if (s.overlay == Overlay::Automation) return AutomationPad(s, pad);
    if (step) return slots ? Light{} : StepPad(s, pad);
    if ((s.padsHeld >> pad & 1) != 0) return {s.rec ? Light::kRed : Light::kWhite, Light::Bright};
    if (s.padsChoose) {
        uint8_t notes[4] = {};
        const int count = PadNotes(s.padMode, pad, s.octave, s.brain, notes, s.engine);
        const uint8_t* const end = s.stepNotes + s.stepNoteCount;
        const bool all = std::all_of(notes, notes + count, [&](uint8_t n) { return std::find(s.stepNotes, end, n) != end; });
        if (count > 0 && all) return {track, Light::Bright};
    }
    return {track, Light::Dim};
}

constexpr int kLast = kStripLights - 1, kMiddle = kLast / 2;

void LightStrip(const PanelState& s, Held held, PanelLights& l) {
    const uint8_t track = uint8_t(s.track);
    const auto at = [](float pos) { return int(std::min(1.0f, std::max(0.0f, pos)) * float(kLast) + 0.5f); };
    const bool touched = s.stripPos >= 0.0f;

    if (s.perform) {  // how much of the effects, from the left. It stays without a finger
        for (int i = 0; i <= at(s.throwAmount); ++i) l.strip[i] = {track, Light::Bright};
    } else if (s.autoStrip >= 0.0f) {  // the value of the held step
        for (int i = 0; i <= at(s.autoStrip); ++i) l.strip[i] = {track, Light::Bright};
    } else if (s.stripMode == StripMode::Notes) {
        uint8_t notes[4] = {};
        const int count = PadChordNotes(0, s.octave, s.brain.root, s.brain.scale, s.brain.chord, notes);
        const auto zone = [count](int i) { return StripZone(float(i) / float(kLast), count); };
        const int played = touched ? StripZone(s.stripPos, count) : -1;
        for (int i = 0; i <= kLast; ++i) {
            if (i < kLast && zone(i) != zone(i + 1)) continue;  // a gap between two notes
            if (zone(i) == played)
                l.strip[i] = {track, Light::Bright};
            else if (held == Held::Nothing)
                l.strip[i] = {track, Light::Dim};
        }
    } else if (s.stripMode == StripMode::Perform && s.stripFromLeft) {
        for (int i = 0; touched && i <= at(s.stripPos); ++i) l.strip[i] = {track, Light::Bright};
        if (!touched && held == Held::Nothing) l.strip[0] = {track, Light::Dim};
    } else if (touched) {  // the others do nothing in the middle
        const int finger = at(s.stripPos);
        for (int i = std::min(kMiddle, finger); i <= std::max(kMiddle, finger); ++i) l.strip[i] = {track, Light::Bright};
    } else if (held == Held::Nothing) {
        l.strip[kMiddle] = {track, Light::Dim};
    }
}

}  // namespace

namespace {

// What a lesson asks for blinks in white over whatever its light says otherwise. A knob has no light, so the screen
// shows it. The 4D encoder has its four arrows.
void LightLearn(const PanelState& s, PanelLights& l) {
    const LearnTarget& t = s.learnTarget;
    const Light light{Light::kWhite, s.learnBlink ? Light::Bright : Light::Off};
    using Kind = LearnTarget::Kind;
    switch (t.kind) {
        case Kind::None:
        case Kind::Turn: break;
        case Kind::Press:
        case Kind::Hold:
        case Kind::LetGo: l[t.button] = light; break;
        case Kind::Hit:
        case Kind::HoldPad:
        case Kind::LetGoPad:
            for (int pad = 0; pad < 16; ++pad)
                if ((t.pads >> pad & 1) != 0) l.pads[pad] = light;
            break;
        case Kind::TurnNav:
        case Kind::PushNav:
            for (Button b : {Button::PrevTrack, Button::NextTrack, Button::OctaveUp, Button::OctaveDown}) l[b] = light;
            break;
    }
}

}  // namespace

PanelLights LightsFor(const PanelState& s) {
    PanelLights l;
    if (s.overlay == Overlay::NoCard) {  // nothing else works
        l[Button::Play] = {Light::kWhite, Light::Bright};
        return l;
    }
    if (s.overlay == Overlay::Goodbye) return l;
    const Held held = HeldButton(s);
    if (held == Held::Nothing)
        LightButtons(s, l);
    else
        LightHeld(s, held, l);
    if (held != Held::Shift) LightGroups(s, l);
    if (s.holding == Overlay::Copy) LightCopyTargets(s, l);
    for (int pad = 0; pad < 16; ++pad) l.pads[pad] = Pad(s, held, pad);
    LightStrip(s, held, l);
    if (s.learning) {
        // The way to the keys of the lesson, also while something is held.
        l[Button::Select] = {Light::kWhite, s.learnKeys ? Light::Bright : Light::Dim};
        if (s.learnKeys)
            for (int k = 0; k < kActionKeys; ++k) l[Button(int(Button::Action1) + k)] = KeyLight(s, k, Light::Dim);
        LightLearn(s, l);
    }
    return l;
}

uint32_t LightRgb(uint8_t color) {
    return color < kNumTracks ? kTrackColors[color] : color == Light::kRed ? 0xFF3838 : 0xF8F8F8;
}

}  // namespace monad
