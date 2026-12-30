#include "app/Lessons.h"

#include <cmath>

#include "engine/Kit.h"
#include "ui/MixView.h"

namespace monad {

namespace {

using F = LearnFacts;
using Kind = LearnTarget::Kind;

constexpr LearnTarget Press(Button b) { return {Kind::Press, b, 0, 0, 0}; }
constexpr LearnTarget Track(int t) { return Press(Button(int(Button::Track1) + t)); }
constexpr LearnTarget Key(int n) { return Press(Button(int(Button::Action1) + n - 1)); }  // above the right screen
constexpr LearnTarget Hit(uint16_t pads) { return {Kind::Hit, Button::Shift, pads, 0, 0}; }
constexpr LearnTarget HoldPad(uint16_t pads) { return {Kind::HoldPad, Button::Shift, pads, 0, 0}; }
constexpr LearnTarget LetGoPad(uint16_t pads) { return {Kind::LetGoPad, Button::Shift, pads, 0, 0}; }
constexpr LearnTarget Turn(int knob, int way) { return {Kind::Turn, Button::Shift, 0, uint8_t(knob - 1), int8_t(way)}; }
constexpr LearnTarget Nav(int way) { return {Kind::TurnNav, Button::Shift, 0, 0, int8_t(way)}; }
constexpr LearnTarget PushNav() { return {Kind::PushNav, Button::NavPush, 0, 0, 0}; }
constexpr LearnTarget Listen() { return {}; }

// Pads and steps are counted from 1, as printed.
constexpr uint16_t Pads() { return 0; }
template <typename... Rest>
constexpr uint16_t Pads(int first, Rest... rest) {
    return uint16_t(1u << (first - 1) | Pads(rest...));
}

constexpr int kA = 0, kB = 1, kC = 2, kD = 3;
constexpr uint16_t kKick = Pads(1, 9, 11), kSnare = Pads(5, 13), kHat = Pads(3, 7, 15);
// What the chorus has more of, in the lesson about a second pattern.
constexpr uint16_t kMoreKicks = Pads(14, 16), kMoreSnare = Pads(8), kMoreHats = Pads(2, 4, 6, 10, 12);
constexpr int kKickNote = kKitFirstNote, kSnareNote = kKitFirstNote + 2, kHatNote = kKitFirstNote + 6;
constexpr int kLine[] = {1, 1, 3, 5, 4};  // pads of the bass line
constexpr int kLineSteps[] = {1, 4, 7, 11, 15};

// --- What can be true ---

bool Playing(const F& f, const F&) { return f.playing; }
bool Stopped(const F& f, const F&) { return !f.playing; }
bool NoPage(const F& f, const F&) { return f.page == Overlay::None; }
template <int T> bool On(const F& f, const F&) { return f.track == T; }
template <Overlay P> bool PageIs(const F& f, const F&) { return f.page == P; }
template <View V> bool Shows(const F& f, const F&) { return f.view == V && f.page == Overlay::None; }
template <PadMode M> bool PadsAre(const F& f, const F&) { return f.mode == M; }
template <int Note> bool NextIs(const F& f, const F&) { return f.newNote == Note; }
template <int T, uint16_t Mask> bool HasSteps(const F& f, const F&) { return (f.on[T] & Mask) == Mask; }
template <int T, int Slot> bool Plays(const F& f, const F&) { return f.pattern[T] == Slot && f.next[T] == Slot; }
template <int T, int Slot> bool Comes(const F& f, const F&) { return f.next[T] == Slot; }
template <uint8_t Mask> bool Silent(const F& f, const F&) { return (f.muted & 7) == Mask; }
template <int Steps> bool Heard(const F& f, const F&) { return f.heard >= Steps; }

int CountOf(uint16_t mask) {
    int count = 0;
    for (; mask != 0; mask &= uint16_t(mask - 1)) ++count;
    return count;
}

// --- Things that a step may need first ---

const LearnNeed kPlaying{Playing, Press(Button::Play), "Press PLAY"};
const LearnNeed kOnA{On<kA>, Track(kA), "Press A, the drums"};
const LearnNeed kOnB{On<kB>, Track(kB), "Press B, the bass"};
const LearnNeed kOnC{On<kC>, Track(kC), "Press C, the chords"};
const LearnNeed kInSound{Shows<View::Sound>, Press(Button::ViewSound), "Press the key SOUND"};
const LearnNeed kInSeq{Shows<View::Seq>, Press(Button::ViewSeq), "Press the key SEQ"};
const LearnNeed kInMix{Shows<View::Mix>, Press(Button::ViewMix), "Press the key MIX / FX"};
const LearnNeed kInFile{PageIs<Overlay::File>, Press(Button::File), "Press FILE"};
const LearnNeed kInBrowser{PageIs<Overlay::Browser>, Press(Button::Browser), "Press BROWSER"};
const LearnNeed kInScene{PageIs<Overlay::Song>, Press(Button::Scene), "Press SCENE, only briefly"};
// The pads play: not on a page that takes them for something else.
const LearnNeed kPadsFree{[](const F& f, const F&) {
                              return f.page == Overlay::None || f.page == Overlay::Pad || f.page == Overlay::Transport;
                          },
                          Press(Button::ViewSound), "Press the key SOUND"};
const LearnNeed kNotSampling{[](const F& f, const F&) { return f.page != Overlay::Sampling; }, Press(Button::ViewSound),
                             "Press the key SOUND"};  // where REC records something else
const LearnNeed kPadsPlay{PadsAre<PadMode::Pad>, Press(Button::PadMode), "Press PAD MODE"};
const LearnNeed kPadsKeys{PadsAre<PadMode::Keyboard>, Press(Button::Keyboard), "Press KEYBOARD"};
const LearnNeed kPadsSteps{[](const F& f, const F&) {
                               return f.mode == PadMode::Step && f.view == View::Seq && f.page == Overlay::None;
                           },
                           Press(Button::StepMode), "Press STEP, only briefly"};

// New steps get the drum that was hit last, so for another drum it has to be hit first.
template <int Note>
LearnNeed PadsFreeUnless() {
    return {[](const F& f, const F& b) { return f.newNote == Note || kPadsFree.ok(f, b); }, kPadsFree.target, kPadsFree.say};
}
template <int Note>
LearnNeed PadsPlayUnless() {
    return {[](const F& f, const F&) { return f.newNote == Note || f.mode == PadMode::Pad; }, Press(Button::PadMode),
            "Press PAD MODE"};
}
template <int Note>
LearnNeed DrumIs(const char* say) {
    return {NextIs<Note>, Hit(uint16_t(1u << (Note - kKitFirstNote))), say};
}

// Drums and chords out, bass on: the beginning of the song in lesson 9.
constexpr uint8_t kIntro = 1u << kA | 1u << kC;
template <uint8_t Mask>
LearnTarget WrongMutes(const F& f, const F&) {
    return Hit(uint16_t((f.muted ^ Mask) & 7));
}
template <uint8_t Mask>
LearnNeed MutesAre(const char* say) {
    return {Silent<Mask>, Hit(Pads(1)), say, int(Button::Mute), WrongMutes<Mask>};
}

LearnTarget StepsLeft(const F& f, uint16_t wanted) { return Hit(uint16_t(wanted & ~f.on[kA])); }
int WayTo(int from, int to) { return from < to ? 1 : -1; }

// While the pads are steps, knob 5 chooses the drum. There is nothing to choose any more when the steps are written.
template <int Note, uint16_t Steps>
LearnNeed KnobIs(const char* say) {
    return {[](const F& f, const F&) { return f.newNote == Note || (f.on[kA] & Steps) == Steps; }, Turn(5, 1), say, -1,
            [](const F& f, const F&) { return Turn(5, WayTo(f.newNote, Note)); }};
}

// --- The lessons ---

std::vector<LearnStep> PlayASong() {
    const LearnWhen noDemo = [](const F& f, const F&) { return f.demo < 0; };
    return {
        LearnStep{"Press FILE", "All songs on the card are in this list.", Press(Button::File), PageIs<Overlay::File>}.SkipIf(noDemo),
        LearnStep{"Turn the 4D encoder to Tidal Shelf", "It is the big round one on the left. It moves through every list.",
                  Nav(1), [](const F& f, const F&) { return f.demoOpen || f.project == f.demo; }}
            .SkipIf(noDemo).Needs({kInFile})
            .Aim([](const F& f, const F&) { return Nav(WayTo(f.project, f.demo)); }),
        LearnStep{"Push the 4D encoder to open it", "Turning chooses, pushing takes. It is the same everywhere.\nThe page closes when the song is there.", PushNav(),
                  [](const F& f, const F&) { return f.demoOpen; }}
            .SkipIf(noDemo).Got("The song is open")
            .Needs({kInFile, {[](const F& f, const F&) { return f.demoOpen || f.project == f.demo; }, Nav(1),
                              "Turn the 4D encoder to Tidal Shelf", -1,
                              [](const F& f, const F&) { return Nav(WayTo(f.project, f.demo)); }}}),
        LearnStep{"Press PLAY", "Eight tracks play together. A to H are their buttons.", Press(Button::Play), Playing},
        LearnStep{"Keep MUTE down and hit pad 1", "While you hold MUTE, pads 1 to 8 are the tracks.\nPad 1 is track A, the drums.",
                  Hit(Pads(1)), [](const F& f, const F&) { return (f.muted & 1) != 0; }}
            .Holding(Button::Mute).Got("The drums are out").Needs({kPlaying}),
        LearnStep{"Hit pad 1 again, on the beat", "Bring them back when you like. This is how a drop is made.",
                  Hit(Pads(1)), [](const F& f, const F&) { return (f.muted & 1) == 0; }}
            .Holding(Button::Mute).Got("And they are back").Needs({kPlaying}),
        LearnStep{"Keep PERFORM down and hold pad 3", "The pads are effects now. This one repeats a short piece\nfor as long as you hold it.",
                  HoldPad(Pads(3)), [](const F& f, const F&) { return f.throwsDone > 0; }}
            .Holding(Button::StripPerform).Got("Let go, and the song goes on").Needs({kPlaying})
            .Aim([](const F& f, const F&) { return f.throwing ? LetGoPad(Pads(3)) : HoldPad(Pads(3)); }),
        LearnStep{"Press STOP", "RESTART plays from the top at any time.", Press(Button::Stop), Stopped},
    };
}

std::vector<LearnStep> MakeABeat() {
    return {
        LearnStep{"Hit the blinking pads", "Every pad is a drum. 1 is the kick, 3 the snare, 7 the hat.", Hit(Pads(1, 3, 7)),
                  [](const F& f, const F&) { return (f.hits & Pads(1, 3, 7)) == Pads(1, 3, 7); }}
            .Needs({kOnA, kPadsFree, kPadsPlay})
            .Aim([](const F& f, const F&) { return Hit(uint16_t(Pads(1, 3, 7) & ~f.hits)); }),
        LearnStep{"Hit pad 1, the kick", "The drum that you hit last is the one that you write next.", Hit(Pads(1)), NextIs<kKickNote>}
            .Needs({kOnA, kPadsFree, kPadsPlay}),
        LearnStep{"Keep STEP down and hit 1, 9 and 11", "While you hold it, the pads are the 16 steps of a bar.\nEach hit puts a kick there. A second hit takes it away.",
                  Hit(kKick), HasSteps<kA, kKick>}
            .Holding(Button::StepMode).Got("That is your kick")
            .Needs({kOnA, PadsFreeUnless<kKickNote>(), PadsPlayUnless<kKickNote>(), DrumIs<kKickNote>("Hit pad 1, the kick")})
            .Aim([](const F& f, const F&) { return StepsLeft(f, kKick); }),
        LearnStep{"Press PLAY", "The pads are drums again. The kick goes round and round.", Press(Button::Play), Playing},
        LearnStep{"Hit pad 3, the snare", "Now the snare is the drum that you write.", Hit(Pads(3)), NextIs<kSnareNote>}
            .Needs({kOnA, kPadsFree, kPadsPlay}),
        LearnStep{"Keep STEP down and hit 5 and 13", "The snare answers the kick, on beats two and four.", Hit(kSnare), HasSteps<kA, kSnare>}
            .Holding(Button::StepMode).Got("Now it is a beat")
            .Needs({kOnA, PadsFreeUnless<kSnareNote>(), PadsPlayUnless<kSnareNote>(), DrumIs<kSnareNote>("Hit pad 3, the snare")})
            .Aim([](const F& f, const F&) { return StepsLeft(f, kSnare); }),
        LearnStep{"Press STEP, only briefly", "After a tap the pads stay steps, for as long as you like.\nThe bright pad that runs is where the bar is.",
                  Press(Button::StepMode), [](const F& f, const F&) { return kPadsSteps.ok(f, f) && f.held < 0; }}
            .Needs({kOnA}),
        LearnStep{"Turn DRUM to HAT", "Knob 5. It chooses the drum while the pads are steps.\nYou hear each one.", Turn(5, 1), NextIs<kHatNote>}
            .Needs({kOnA, kPadsSteps})
            .Aim([](const F& f, const F&) { return Turn(5, WayTo(f.newNote, kHatNote)); }),
        LearnStep{"Hit pads 3, 7 and 15", "The hat fills the gaps.", Hit(kHat), HasSteps<kA, kHat>}
            .Got("Kick, snare and hat")
            .Needs({kOnA, kPadsSteps, KnobIs<kHatNote, kHat>("Turn DRUM to HAT")})
            .Aim([](const F& f, const F&) { return StepsLeft(f, kHat); }),
        LearnStep{"Keep TEMPO down, turn knob 1 to 120", "The page is there as long as you hold the button.\nEvery knob is right under its name.",
                  Turn(1, 1), [](const F& f, const F&) { return f.bpm >= 116.0f; }}
            .Holding(Button::Tempo).Got("Your first beat").Needs({kPlaying}),
    };
}

std::vector<LearnStep> ChooseASound() {
    const LearnWhen onBass = [](const F& f, const F&) { return f.tab == BrowserState::Bass; };
    const LearnAim toBass = [](const F& f, const F&) { return Turn(1, WayTo(f.tab, BrowserState::Bass)); };
    // KIND passes over the kinds that the chosen engine does not have.
    const LearnNeed allEngines{[](const F& f, const F&) { return f.bassSounds; }, Turn(3, -1), "Turn ENGINE to ALL", -1,
                               [](const F& f, const F&) { return f.filters ? Turn(3, -1) : Turn(1, -1); }};
    const LearnNeed padsSound{[](const F& f, const F&) { return f.mode != PadMode::Step; }, Press(Button::PadMode), "Press PAD MODE"};
    const LearnNeed aSound{[](const F& f, const F&) { return f.trying || f.bassNamed; }, Nav(1), "Turn the 4D encoder to a sound you like"};
    return {
        LearnStep{"Press B, the bass", "This lesson has loaded a beat and a bass.\nThe bass still has a very plain sound.", Track(kB), On<kB>},
        LearnStep{"Press BROWSER", "The sounds of all engines, sorted by kind.", Press(Button::Browser), PageIs<Overlay::Browser>}
            .Needs({kOnB}),
        LearnStep{"Turn KIND to BASS", "Knob 1 chooses the kind of sound.", Turn(1, 1), onBass}
            .Needs({kOnB, kInBrowser, allEngines}).Aim(toBass),
        LearnStep{"Turn the 4D encoder and hit pads", "Turn to the next sound, hit a pad, and hear it.\nIt works like this in an empty song too.", Nav(1),
                  [](const F& f, const F&) { return f.moves >= 3 && f.trying && f.hits != 0; }}
            .Needs({kOnB, kInBrowser, allEngines, {onBass, Turn(1, 1), "Turn KIND to BASS", -1, toBass}, padsSound})
            .Aim([](const F& f, const F&) { return f.moves < 3 || !f.trying ? Nav(1) : Hit(Pads(1)); }),
        LearnStep{"Press PLAY", "Now you hear it in the music. Go on turning,\nperhaps another one fits better.", Press(Button::Play), Playing},
        LearnStep{"Push the 4D encoder to keep this one", "The page closes. Without a push, the old sound comes back.", PushNav(),
                  [](const F& f, const F&) { return f.bassNamed && !f.trying; }}
            .Got("The bass has a new sound")
            .Needs({kOnB, kInBrowser,
                    {[](const F& f, const F&) { return f.trying || f.bassNamed || f.bassSounds; }, Turn(3, -1), "Turn ENGINE to ALL", -1,
                     allEngines.aim},
                    {[](const F& f, const F&) { return f.trying || f.bassNamed || f.tab == BrowserState::Bass; }, Turn(1, 1),
                     "Turn KIND to BASS", -1, toBass},
                    aSound}),
    };
}

std::vector<LearnStep> PlayInKey() {
    return {
        LearnStep{"Press PLAY", "The beat keeps time for you.", Press(Button::Play), Playing},
        LearnStep{"Press B, the bass", "It has a sound, but no notes yet.", Track(kB), On<kB>},
        LearnStep{"Press KEYBOARD", "The pads are notes of a scale now, from low to high.", Press(Button::Keyboard), PadsAre<PadMode::Keyboard>}
            .Needs({kOnB}),
        LearnStep{"Try the blinking pads", "Only notes of the key are here, so none of them is wrong.", Hit(Pads(1, 3, 4, 5)),
                  [](const F& f, const F&) { return (f.hits & Pads(1, 3, 4, 5)) == Pads(1, 3, 4, 5); }}
            .Needs({kPlaying, kOnB, kPadsFree, kPadsKeys})
            .Aim([](const F& f, const F&) { return Hit(uint16_t(Pads(1, 3, 4, 5) & ~f.hits)); }),
        LearnStep{"Press REC", "What you play from now on is written down.", Press(Button::Rec), [](const F& f, const F&) { return f.rec; }}
            .Needs({kPlaying, kOnB, kNotSampling}),
        LearnStep{"Play a line: hit the blinking pads", "The bar goes round and round. Add a note whenever you like,\nit stays where you play it.",
                  Hit(Pads(1)), [](const F& f, const F&) { return CountOf(f.on[kB]) >= 4; }}
            .Got("Your line plays by itself")
            .Needs({kPlaying, kOnB, kPadsFree, kPadsKeys, {[](const F& f, const F&) { return f.rec; }, Press(Button::Rec), "Press REC"}})
            .Aim([](const F& f, const F&) { return Hit(uint16_t(1u << (kLine[CountOf(f.on[kB]) % 5] - 1))); }),
        LearnStep{"Press REC again", "Now you can play along, and nothing is written.", Press(Button::Rec),
                  [](const F& f, const F&) { return !f.rec; }}.Needs({kNotSampling}),
        LearnStep{"Listen", "Your line goes on by itself, bar after bar.", Listen(), Heard<24>}.Needs({kPlaying}),
        LearnStep{"Press > and play", "It is an octave up now, and < goes down again.\nWhat you have recorded stays where it is.",
                  Press(Button::PageNext), [](const F& f, const F& b) { return (f.octave > b.octave || f.octave == 7) && f.hits != 0; }}
            .Needs({kOnB, kPadsFree, kPadsKeys})
            .Aim([](const F& f, const F& b) {
                return f.octave > b.octave || f.octave == 7 ? Hit(Pads(1, 3, 4, 5)) : Press(Button::PageNext);
            }),
        LearnStep{"Keep KEYBOARD down, turn SCALE to MIN PNT", "Knob 2. This scale has five notes instead of seven,\nand all of them fit to each other.",
                  Turn(2, 1), [](const F& f, const F&) { return f.scale == ScaleId::PentatonicMinor; }}
            .Holding(Button::Keyboard)
            .Needs({kOnB})
            .Aim([](const F& f, const F&) { return Turn(2, WayTo(int(f.scale), int(ScaleId::PentatonicMinor))); }),
        LearnStep{"Play up and down the pads", "Any order sounds good. There are more scales to try.", Hit(Pads(1, 2, 3, 4, 5)),
                  [](const F& f, const F&) { return CountOf(f.hits) >= 4; }}
            .Got("Always in key")
            .Needs({kPlaying, kOnB, kPadsFree, kPadsKeys})
            .Aim([](const F& f, const F&) { return Hit(uint16_t(Pads(1, 2, 3, 4, 5) & ~f.hits)); }),
    };
}

std::vector<LearnStep> FixAMistake() {
    return {
        LearnStep{"Press PLAY", "Hear it? Two notes of the bass are wrong.", Press(Button::Play), Playing},
        LearnStep{"Press B, the bass", "Buttons and pads are about the track that you choose here.", Track(kB), On<kB>},
        LearnStep{"Press the key SEQ", "The notes of the track, as a picture.\nARRANGER blinks as well. It does the same.", Press(Button::ViewSeq), Shows<View::Seq>}.Needs({kOnB}),
        LearnStep{"Press the key CLEAR", "The keys above the right screen belong to the page.\nThis one takes all notes. Go on, do it.",
                  Key(2), [](const F& f, const F&) { return f.on[kB] == 0; }}
            .Got("Oh no. All gone").Needs({kOnB, kInSeq}),
        LearnStep{"Press the key UNDO", "It is always the last key. It goes back up to 16 changes.", Key(4),
                  [](const F& f, const F&) { return f.on[kB] != 0; }}
            .Got("Nothing is ever lost").Needs({kOnB, kInSeq}),
        LearnStep{"Keep ERASE down and hit pad 9", "While you hold it, the pads are the steps.\nOn step 9 is a note too many.",
                  Hit(Pads(9)), [](const F& f, const F&) { return (f.on[kB] & Pads(9)) == 0; }}
            .Holding(Button::Erase).Got("One note less").Needs({kOnB, kInSeq}),
        LearnStep{"Press EVENTS", "This page is about one single note.", Press(Button::Events), [](const F& f, const F&) { return f.events; }}
            .Needs({kOnB}),
        LearnStep{"Turn the 4D encoder to step 11", "It goes from step to step.", Nav(1), [](const F& f, const F&) { return f.step == 10; }}
            .Needs({kOnB, {[](const F& f, const F&) { return f.events; }, Press(Button::Events), "Press EVENTS"}})
            .Aim([](const F& f, const F&) { return Nav(WayTo(f.step, 10)); }),
        LearnStep{"Push the 4D encoder", "It takes the wrong note out. A second push brings it back.", PushNav(),
                  [](const F& f, const F&) { return f.step == 10 && (f.on[kB] & Pads(11)) == 0; }}
            .Needs({kOnB, {[](const F& f, const F&) { return f.events; }, Press(Button::Events), "Press EVENTS"},
                    {[](const F& f, const F&) { return f.step == 10; }, Nav(1), "Turn the 4D encoder to step 11", -1,
                     [](const F& f, const F&) { return Nav(WayTo(f.step, 10)); }}}),
        LearnStep{"Hit pad 5",
                  "The step takes the note, and the pad stays bright.\nHit a bright pad again, and its note is gone.", Hit(Pads(5)),
                  [](const F& f, const F& b) { return f.wrote == 10 || f.bassNote11 != b.bassNote11; }}
            .Got("Now it is right")
            .Needs({kOnB, {[](const F& f, const F&) { return f.events; }, Press(Button::Events), "Press EVENTS"},
                    {[](const F& f, const F&) { return f.step == 10; }, Nav(1), "Turn the 4D encoder to step 11", -1,
                     [](const F& f, const F&) { return Nav(WayTo(f.step, 10)); }}}),
        LearnStep{"Press EVENTS again", "Now the pads play as before.", Press(Button::Events), [](const F& f, const F&) { return !f.events; }},
    };
}

std::vector<LearnStep> ShapeTheSound() {
    return {
        LearnStep{"Press PLAY", "Change sounds while they play, so that you hear what you do.", Press(Button::Play), Playing},
        LearnStep{"Press B, the bass", "Its sound is on both screens.", Track(kB), On<kB>},
        LearnStep{"Press the key SOUND", "Eight knobs, each one under its name.\nCHANNEL blinks as well. It does the same.", Press(Button::ViewSound), Shows<View::Sound>}.Needs({kOnB}),
        LearnStep{"Turn CUTOFF down until it is dark", "Knob 5. The filter takes the high part away.\nThe picture shows what is left.",
                  Turn(5, -1), [](const F& f, const F&) { return f.bassCutoff <= 0.42f; }}
            .Needs({kPlaying, kOnB, kInSound}),
        LearnStep{"Turn RESO up", "Knob 6. It lifts the sound right at the edge of the filter.", Turn(6, 1),
                  [](const F& f, const F&) { return f.bassReso >= 0.5f; }}
            .Got("A bass of your own").Needs({kPlaying, kOnB, kInSound}),
        LearnStep{"Press LOCK", "It remembers all knobs of all tracks, as they are now.", Press(Button::Lock),
                  [](const F& f, const F&) { return f.lock; }},
        LearnStep{"Turn CUTOFF and others, wildly", "Go too far. Nothing can happen, because LOCK is on.", Turn(5, 1),
                  [](const F& f, const F& b) { return std::fabs(f.bassCutoff - b.bassCutoff) >= 0.35f; }}
            .Needs({kPlaying, kOnB, kInSound, {[](const F& f, const F&) { return f.lock; }, Press(Button::Lock), "Press LOCK"}})
            .Aim([](const F&, const F& b) { return Turn(5, b.bassCutoff < 0.5f ? 1 : -1); }),
        LearnStep{"Press LOCK again", "It lists everything that has moved.", Press(Button::Lock),
                  [](const F& f, const F&) { return f.page == Overlay::Snapshot || !f.lock; }},
        LearnStep{"Press the key RESTORE", "All knobs go back. KEEP would leave them as they are.", Key(1),
                  [](const F& f, const F&) { return !f.lock; }}
            .Got("All of it is back")
            .Needs({{PageIs<Overlay::Snapshot>, Press(Button::Lock), "Press LOCK"},
                    {[](const F& f, const F&) { return f.moved; }, Key(4), "Nothing has moved. Press the key KEEP"}}),
    };
}

// CUTOFF moves so far within the bar that nobody can miss it. Down is what counts: on this bass, everything from 0.8 up
// sounds the same, and from the middle up the change is small.
bool Sweeps(const LearnFacts& f, const LearnFacts&) { return f.bassMoves >= 8 && f.bassLow <= 0.3f && f.bassHigh >= 0.6f; }
LearnTarget SweepOn(const LearnFacts& f, const LearnFacts&) { return Turn(5, f.bassLow > 0.3f ? -1 : 1); }

std::vector<LearnStep> MakeItMove() {
    const LearnWhen holdsRoll = [](const F& f, const F&) { return f.stepDown == 14; };
    return {
        LearnStep{"Press PLAY", "So far every bar is the same. Now it comes alive.", Press(Button::Play), Playing},
        LearnStep{"Press B, the bass", "Movements belong to one track.", Track(kB), On<kB>},
        LearnStep{"Press AUTO", "It writes down how you turn the knobs.", Press(Button::Auto), [](const F& f, const F&) { return f.automation; }}
            .Needs({kPlaying, kOnB}),
        LearnStep{"Turn CUTOFF far down and up again", "Knob 5, all of it within one bar, and then let go.\nEach bar writes over the one before.",
                  Turn(5, -1), Sweeps}
            .Aim(SweepOn)
            .Got("That movement is in the pattern")
            .Needs({kPlaying, kOnB, kInSound, {[](const F& f, const F&) { return f.automation; }, Press(Button::Auto), "Press AUTO"}}),
        // A hand that rests on the knob has written the same value into every step.
        LearnStep{"Press AUTO again", "From now on the knobs are only knobs.", Press(Button::Auto),
                  [](const F& f, const F& b) { return !f.automation && Sweeps(f, b); }}
            .Needs({{[](const F& f, const F& b) { return f.automation || Sweeps(f, b); }, Press(Button::Auto), "Press AUTO, the filter stands still"},
                    {[](const F& f, const F& b) { return kPlaying.ok(f, b) || Sweeps(f, b); }, kPlaying.target, kPlaying.say},
                    {[](const F& f, const F& b) { return kOnB.ok(f, b) || Sweeps(f, b); }, kOnB.target, kOnB.say},
                    {[](const F& f, const F& b) { return kInSound.ok(f, b) || Sweeps(f, b); }, kInSound.target, kInSound.say},
                    {Sweeps, Turn(5, -1), "Turn CUTOFF down and up, then let go", -1, SweepOn}}),
        LearnStep{"Listen", "The filter moves without you. The dot at CUTOFF says so.", Listen(), Heard<24>}.Needs({kPlaying}),
        LearnStep{"Press A, the drums", "The other kind of movement: one single step.", Track(kA), On<kA>},
        LearnStep{"Press STEP", "The pads are the steps of the beat. On step 15\nthere is a third snare, just before the bar begins again.", Press(Button::StepMode),
                  [](const F& f, const F&) { return f.mode == PadMode::Step && f.view == View::Seq && f.page == Overlay::None; }}
            .Needs({kOnA}),
        LearnStep{"Turn REPEATS up while you hold it", "Knob 6. As long as you hold the pad,\nall knobs are about this step alone.", Turn(6, 1),
                  [](const F& f, const F&) { return f.rollRepeats >= 2; }}
            .Got("A snare roll into the next bar")
            .Needs({kPlaying, kOnA,
                    {[](const F& f, const F&) {
                         return f.stepDown == 14 || (f.mode == PadMode::Step && f.view == View::Seq && f.page == Overlay::None);
                     },
                     Press(Button::StepMode), "Press STEP"},
                    {holdsRoll, HoldPad(Pads(15)), "Hold pad 15 down, the last snare"}}),
        LearnStep{"Let go of the pad", "CHANCE and TRICK are there too, for steps that surprise.", LetGoPad(Pads(15)),
                  [](const F& f, const F&) { return f.stepDown < 0; }},
    };
}

template <uint16_t Steps>
bool InCopy(const F& f, const F&) { return f.pattern[kA] == 1 && (f.on[kA] & Steps) == Steps; }

// For writing into pattern 2, which has to play.
std::vector<LearnNeed> ToCopy(LearnNeed drum) {
    return {kOnA,
            {[](const F& f, const F&) { return f.next[kA] == 1 || f.page == Overlay::Pattern; }, Press(Button::Pattern), "Press PATTERN"},
            {Comes<kA, 1>, Hit(Pads(2)), "Hit pad 2"},
            {Plays<kA, 1>, Listen(), "It changes at the next bar"},
            kPadsSteps,
            drum};
}

const char* WhatPlays(const F& f) {
    const int now = f.pattern[kA], next = f.next[kA];
    if (now != next)
        return now == 0 ? "Pattern 1 plays, the verse.\nThe other one comes with the next bar, always in time."
               : now == 1 ? "Pattern 2 plays, the chorus.\nThe other one comes with the next bar, always in time."
                          : "The next one comes with the bar, always in time.";
    return now == 0 ? "Pattern 1 plays, the verse." : now == 1 ? "Pattern 2 plays, the chorus." : "An empty pattern plays.";
}

std::vector<LearnStep> SecondPattern() {
    // Another button has closed the page of PATTERN while that was down. The pads are something else then.
    const LearnNeed patternPage{[](const F& f, const F&) { return f.held != int(Button::Pattern) || f.page == Overlay::Pattern; },
                                {LearnTarget::Kind::LetGo, Button::Pattern, 0, 0, 0}, "Let go of PATTERN, and hold it again",
                                int(Button::Pattern)};
    const LearnTarget pad1 = Hit(Pads(1)), pad2 = Hit(Pads(2));
    static constexpr auto inEmpty = [](const F& f) { return f.next[kA] != 0 && (f.filled[kA] & 2) == 0; };
    return {
        LearnStep{"Press PLAY", "This is the verse, one bar. You make a chorus now:\na second pattern for the drums.", Press(Button::Play), Playing},
        LearnStep{"Press STEP", "The beat, as 16 steps.", Press(Button::StepMode),
                  [](const F& f, const F&) { return f.mode == PadMode::Step && f.view == View::Seq && f.page == Overlay::None; }}
            .Needs({kOnA}),
        LearnStep{"Keep DUPLICATE down and hit pad 2", "It copies the beat to pattern 2, and goes there.", pad2,
                  [](const F& f, const F&) { return f.next[kA] == 1 && (f.filled[kA] & 2) != 0; }}
            .Holding(Button::Duplicate).Got("You are in the copy")
            .Needs({kOnA,
                    {[](const F& f, const F&) { return !inEmpty(f) || f.page == Overlay::Pattern; }, Press(Button::Pattern), "Press PATTERN"},
                    {[](const F& f, const F&) { return !inEmpty(f); }, pad1, "Hit pad 1, where the beat is"},
                    kInSeq,
                    {[](const F& f, const F&) { return f.copyPattern || f.held != int(Button::Duplicate); }, Key(1),
                     "Press the key PATTERN, not the sound", int(Button::Duplicate)}}),
        LearnStep{"Hit pads 14 and 16", "Two more kicks. The first pattern stays as it was.", Hit(kMoreKicks), InCopy<kMoreKicks>}
            .Needs(ToCopy(KnobIs<kKickNote, kMoreKicks>("Turn DRUM to KICK")))
            .Aim([](const F& f, const F&) { return StepsLeft(f, kMoreKicks); }),
        LearnStep{"Hit pad 8", "Knob 5 chooses the drum. A snare here pushes the beat on.", Hit(kMoreSnare), InCopy<kMoreSnare>}
            .Needs(ToCopy(KnobIs<kSnareNote, kMoreSnare>("Turn DRUM to SNARE")))
            .Aim([](const F& f, const F&) { return StepsLeft(f, kMoreSnare); }),
        LearnStep{"Hit pads 2, 4, 6, 10 and 12", "And the hat, in all the gaps that are left.", Hit(kMoreHats), InCopy<kMoreHats>}
            .Got("That is your chorus")
            .Needs(ToCopy(KnobIs<kHatNote, kMoreHats>("Turn DRUM to HAT")))
            .Aim([](const F& f, const F&) { return StepsLeft(f, kMoreHats); }),
        LearnStep{"Keep PATTERN down and hit pad 1", "", pad1, Plays<kA, 0>}
            .Holding(Button::Pattern).Tells(WhatPlays).Needs({kPlaying, kOnA, patternPage})
            .Aim([](const F& f, const F&) { return f.next[kA] == 0 ? Listen() : Hit(Pads(1)); }),
        LearnStep{"Now hit pad 2", "", pad2, Plays<kA, 1>}
            .Holding(Button::Pattern).Tells(WhatPlays).Needs({kPlaying, kOnA, patternPage})
            .Aim([](const F& f, const F&) { return f.next[kA] == 1 ? Listen() : Hit(Pads(2)); }),
        LearnStep{"And back: hit pad 1", "", pad1, Plays<kA, 0>}
            .Holding(Button::Pattern).Tells(WhatPlays).Got("Verse, chorus, verse").Needs({kPlaying, kOnA, patternPage})
            .Aim([](const F& f, const F&) { return f.next[kA] == 0 ? Listen() : Hit(Pads(1)); }),
        LearnStep{"Let go of PATTERN", "Its page goes with it. For ideas there is VARIATION,\nwhich makes a new version by chance.",
                  {LearnTarget::Kind::LetGo, Button::Pattern, 0, 0, 0}, NoPage}
            .Needs({{[](const F& f, const F&) { return f.page != Overlay::Pattern || f.held == int(Button::Pattern); },
                     Press(Button::Pattern), "Press PATTERN to close the page"},
                    {[](const F& f, const F&) { return f.page == Overlay::Pattern || f.page == Overlay::None; },
                     Press(Button::ViewSound), "Press the key SOUND"}}),
    };
}

std::vector<LearnStep> LoopToSong() {
    return {
        LearnStep{"Press PLAY", "Drums, bass and chords, all at once. A song starts with less.", Press(Button::Play), Playing},
        LearnStep{"Keep MUTE down and hit pads 1 and 3", "Drums and chords go. The bass alone is a good beginning.", Hit(Pads(1, 3)), Silent<kIntro>}
            .Holding(Button::Mute).Got("That is your intro").Needs({kPlaying}).Aim(WrongMutes<kIntro>),
        LearnStep{"Press SCENE", "A scene is what plays: the patterns, and who is silent.", Press(Button::Scene), PageIs<Overlay::Song>},
        LearnStep{"Press the key STORE NOW", "What you hear becomes scene 1.", Key(1), [](const F& f, const F&) { return (f.scenes & 1) != 0; }}
            .Got("Scene 1: the intro")
            .Needs({MutesAre<kIntro>("Keep MUTE down, only the bass plays"), kInScene,
                    {[](const F& f, const F&) { return f.editScene == 0; }, Nav(-1), "Turn the 4D encoder to scene 1"}}),
        LearnStep{"Keep MUTE down and hit 1 and 3 again", "Now everything plays.", Hit(Pads(1, 3)), Silent<0>}
            .Holding(Button::Mute).Got("That is the main part").Needs({kPlaying}).Aim(WrongMutes<0>),
        LearnStep{"Keep DUPLICATE down and hit pad 2", "The quick way to store: what you hear becomes scene 2.", Hit(Pads(2)),
                  [](const F& f, const F&) { return (f.scenes & 2) != 0; }}
            .Holding(Button::Duplicate).Got("Scene 2: the main part")
            .Needs({MutesAre<0>("Keep MUTE down, all tracks play"), kInScene}),
        LearnStep{"Press the key SONG", "One scene now follows the other, each for four bars.", Key(4), [](const F& f, const F&) { return f.chain; }}
            .Needs({kPlaying, kInScene}),
        LearnStep{"Listen until the scene changes", "The bar in the picture shows how far it is.", Listen(),
                  [](const F& f, const F& b) { return f.scene != b.scene; }}
            .Got("You have made a song")
            .Needs({kPlaying, {[](const F& f, const F&) { return f.chain || f.page == Overlay::Song; }, Press(Button::Scene), "Press SCENE"},
                    {[](const F& f, const F&) { return f.chain; }, Key(4), "Press the key SONG"},
                    // The song waits while REC is on, see App::PlanSwitch. On the page of samples REC means something else.
                    {[](const F& f, const F& b) { return !f.rec || kNotSampling.ok(f, b); }, kNotSampling.target, kNotSampling.say},
                    {[](const F& f, const F&) { return !f.rec; }, Press(Button::Rec), "Press REC, the song waits for it"},
                    {[](const F& f, const F&) { return f.sceneBars <= 8 || f.page == Overlay::Song; }, Press(Button::Scene), "Press SCENE"},
                    {[](const F& f, const F&) { return f.sceneBars <= 8 || f.editScene == f.scene; }, Nav(1),
                     "Turn the 4D encoder to the scene that plays", -1,
                     [](const F& f, const F&) { return Nav(WayTo(f.editScene, f.scene)); }},
                    {[](const F& f, const F&) { return f.sceneBars <= 8; }, Turn(2, -1), "This scene is long. Turn BARS down"}}),
    };
}

std::vector<LearnStep> MixAndSave() {
    return {
        LearnStep{"Press PLAY", "The bass is far too loud, and the chords are dry.", Press(Button::Play), Playing},
        LearnStep{"Press the key MIX / FX", "All eight tracks, with how loud they are.\nMIXER blinks as well. It does the same.", Press(Button::ViewMix), Shows<View::Mix>},
        LearnStep{"Press B, the bass", "The knobs on the left are about this track.", Track(kB), On<kB>},
        LearnStep{"Turn LEVEL down", "Knob 1. Until you hear the kick through the bass.", Turn(1, -1), [](const F& f, const F&) { return f.bassLevel <= 0.72f; }}
            .Got("Room for the kick").Needs({kPlaying, kOnB, kInMix}),
        LearnStep{"Press C, the chords", "They need some space around them.", Track(kC), On<kC>},
        LearnStep{"Turn SEND B up", "Knob 4. It sends the track to the DELAY, an echo in time.", Turn(4, 1), [](const F& f, const F&) { return f.chordEcho >= 0.35f; }}
            .Needs({kPlaying, kOnC, kInMix}),
        LearnStep{"Press the key PUMP", "The knobs on the right are about the effects.", Key(4),
                  [](const F& f, const F&) { return f.fxPage == mix::kPumpPage; }}
            .Needs({kInMix}),
        LearnStep{"Turn PUMP up", "Knob 5. The chords step back with every kick.\nThat is the pumping of dance music.", Turn(5, 1),
                  [](const F& f, const F&) { return f.chordPump >= 0.45f; }}
            .Got("Now it breathes")
            .Needs({kPlaying, kOnC, kInMix, {[](const F& f, const F&) { return f.fxPage == mix::kPumpPage; }, Key(4), "Press the key PUMP"}}),
        LearnStep{"Keep SHIFT down and press FILE", "This saves from any page. The song is in your list then.", Press(Button::File),
                  [](const F& f, const F&) { return f.saved; }}
            .Holding(Button::Shift).Got("Saved. That was all of it"),
    };
}

// --- The songs ---

void SetStep(SeqTrackPattern& pattern, int step1, int note, int gate = 0) {
    SeqStep& step = pattern.steps[step1 - 1];
    step.active = true;
    step.note = uint8_t(note);
    if (gate > 0) step.gate = uint16_t(gate);
}

void WriteBeat(SeqTrackPattern& pattern) {
    for (int step = 1; step <= 16; ++step) {
        if ((kKick >> (step - 1) & 1) != 0) SetStep(pattern, step, kKickNote);
        if ((kSnare >> (step - 1) & 1) != 0) SetStep(pattern, step, kSnareNote);
        if ((kHat >> (step - 1) & 1) != 0) SetStep(pattern, step, kHatNote);
    }
}

constexpr int kRoot = 9, kOctave = 2;  // A minor, and the octave of the pads after the start

int NoteOfPad(int pad) { return PadScaleNote(pad - 1, kOctave, kRoot, ScaleId::Minor); }

void WriteLine(SeqTrackPattern& pattern) {
    for (int i = 0; i < 5; ++i) SetStep(pattern, kLineSteps[i], NoteOfPad(kLine[i]), 2 * kGateUnits);
}

void TwoWrongNotes(ProjectData& p) {
    SeqTrackPattern& bass = p.tracks[kB].patterns[0];
    SetStep(bass, 9, NoteOfPad(2) - 1, 2 * kGateUnits);
    SetStep(bass, 11, NoteOfPad(5) + 2, 2 * kGateUnits);
}

void Bright(ProjectData& p) {
    p.tracks[kB].params[kCutoff] = 0.8f;
    p.tracks[kB].params[kReso] = 0.15f;
}

// And a snare on step 15 instead of the hat, because one hears a roll on it.
void HalfOpen(ProjectData& p) {
    SetStep(p.tracks[kA].patterns[0], 15, kSnareNote);
    p.tracks[kB].params[kCutoff] = 0.45f;
    p.tracks[kB].params[kReso] = 0.4f;
}

void BadMix(ProjectData& p) {
    p.tracks[kB].level = 0.95f;
    p.tracks[kC].params[kFxSend] = 0.0f;
}

constexpr LearnTarget kNothing{};

}  // namespace

const LessonInfo kLessonInfo[kNumLessons] = {
    {"PLAY A SONG", 2,
     {"You open a song and play it like an instrument:", "you drop the drums, bring them back, and throw", "an effect over everything."},
     {{"MUTE + PAD", "a track out or in"}, {"PERFORM + PAD", "an effect while held"}, {"4D", "turn to choose, push to take"}},
     {Press(Button::File), PushNav(), Press(Button::Play), Press(Button::Mute), Press(Button::StripPerform), Hit(Pads(1, 3))}},
    {"MAKE A BEAT", 5,
     {"From an empty song to a beat that runs in a loop:", "you hear the drums on the pads, and then write", "kick, snare and hat step by step."},
     {{"PAD MODE", "the pads are drums"}, {"STEP", "steps, held or tapped"}, {"DRUM", "knob 5: which drum"}},
     {Hit(0xFFFF), Press(Button::StepMode), Press(Button::Play), Turn(5, 0), Press(Button::Tempo), Turn(1, 0)}},
    {"CHOOSE A SOUND", 3,
     {"The bass has notes, but a dull sound. You go", "through the sounds, hear them on the pads and in", "the music, and keep one that you like."},
     {{"A - H", "which track"}, {"BROWSER", "all sounds by kind"}, {"4D", "turn to hear, push to keep"}},
     {Track(kB), Press(Button::Browser), Turn(1, 0), Hit(Pads(1)), Press(Button::Play), PushNav()}},
    {"PLAY IN KEY", 4,
     {"You play a bass line on the pads, where every", "note fits, and record it into the loop.", "No keyboard skills needed."},
     {{"KEYBOARD", "the pads are a scale"}, {"REC", "writes what you play"}, {"< >", "an octave down or up"}},
     {Track(kB), Press(Button::Keyboard), Hit(Pads(1, 3, 4, 5)), Press(Button::Rec), Press(Button::Play), Press(Button::PageNext)}},
    {"FIX A MISTAKE", 4,
     {"Two notes of the bass are wrong. You take one", "away, correct the other, and find out that", "no accident is ever final."},
     {{"UNDO", "the last key, always"}, {"ERASE + PAD", "takes a step away"}, {"EVENTS", "one single note"}},
     {Track(kB), Press(Button::ViewSeq), Key(4), Press(Button::Erase), Press(Button::Events), Hit(Pads(9, 5))}},
    {"SHAPE THE SOUND", 4,
     {"You make a sound your own with two knobs. And", "you learn the safety net that lets you turn", "everything as wildly as you like."},
     {{"CUTOFF", "how bright"}, {"RESO", "how sharp"}, {"LOCK", "remembers all knobs"}},
     {Track(kB), Press(Button::ViewSound), Turn(5, 0), Turn(6, 0), Press(Button::Lock), Key(1)}},
    {"MAKE IT MOVE", 4,
     {"A loop comes alive when something in it changes.", "You record a filter movement, and turn a single", "snare into a roll."},
     {{"AUTO", "writes what knobs do"}, {"HOLD A STEP", "knobs for it alone"}, {"ERASE + KNOB", "takes a movement away"}},
     {Press(Button::Auto), Turn(5, 0), Press(Button::StepMode), Hit(Pads(15)), Turn(6, 0), kNothing}},
    {"A SECOND PATTERN", 4,
     {"A song needs a verse and a chorus. You copy the", "beat, make a chorus of the copy, and switch", "between the two while they play."},
     {{"DUPLICATE + PAD", "copies a pattern"}, {"PATTERN", "chooses 1 to 4"}, {"VARIATION", "new ideas by chance"}},
     {Press(Button::Duplicate), Hit(Pads(1, 2)), Press(Button::Pattern), Press(Button::StepMode), Press(Button::Variation), kNothing}},
    {"FROM LOOP TO SONG", 5,
     {"Drums, bass and chords in one loop become a", "song with a beginning and a main part,", "that plays by itself."},
     {{"SCENE", "stores what plays"}, {"DUPLICATE + PAD", "stores it there"}, {"SONG", "scene after scene"}},
     {Press(Button::Mute), Press(Button::Scene), Key(1), Press(Button::Duplicate), Key(4), Hit(Pads(1, 2, 3))}},
    {"MIX IT AND SAVE IT", 4,
     {"You balance the tracks, put an echo on the chords,", "let them move with the kick, and save the song", "to the card."},
     {{"LEVEL", "how loud"}, {"SEND A, SEND B", "how much effect"}, {"SHIFT + FILE", "saves from any page"}},
     {Press(Button::ViewMix), Turn(1, 0), Turn(4, 0), Turn(5, 0), Press(Button::Shift), Press(Button::File)}},
};

const Lesson& LessonAt(int lesson) {
    static const Lesson kLessons[kNumLessons] = {
        {true, true, true, true, 118.0f, nullptr, View::Sound, kA, PadMode::Pad, PlayASong()},
        {false, false, false, true, 96.0f, nullptr, View::Sound, kA, PadMode::Pad, MakeABeat()},
        {true, true, false, false, 112.0f, nullptr, View::Sound, kA, PadMode::Pad, ChooseASound()},
        {true, false, false, true, 100.0f, nullptr, View::Sound, kA, PadMode::Pad, PlayInKey()},
        {true, true, false, true, 112.0f, TwoWrongNotes, View::Sound, kA, PadMode::Keyboard, FixAMistake()},
        {true, true, false, true, 118.0f, Bright, View::Mix, kA, PadMode::Pad, ShapeTheSound()},
        {true, true, false, true, 118.0f, HalfOpen, View::Sound, kA, PadMode::Pad, MakeItMove()},
        {true, true, false, true, 122.0f, nullptr, View::Sound, kA, PadMode::Pad, SecondPattern()},
        {true, true, true, true, 124.0f, nullptr, View::Sound, kA, PadMode::Pad, LoopToSong()},
        {true, true, true, true, 124.0f, BadMix, View::Sound, kA, PadMode::Pad, MixAndSave()},
    };
    return kLessons[lesson >= 0 && lesson < kNumLessons ? lesson : 0];
}

void WriteLessonNotes(const Lesson& lesson, ProjectData& p) {
    p.bpm = lesson.bpm;
    p.brain.root = kRoot;
    p.brain.scale = ScaleId::Minor;
    // Steps without a note have one that waits. Of the drums it is the kick, so that a new step is one that is heard.
    for (SeqTrackPattern& pattern : p.tracks[kA].patterns)
        for (SeqStep& step : pattern.steps) step.note = uint8_t(kKickNote);
    for (int t : {kB, kC, kD})
        for (SeqTrackPattern& pattern : p.tracks[t].patterns)
            for (SeqStep& step : pattern.steps) step.note = uint8_t(NoteOfPad(1));
    if (lesson.beat) WriteBeat(p.tracks[kA].patterns[0]);
    if (lesson.bass) WriteLine(p.tracks[kB].patterns[0]);
    if (lesson.chords) {
        SeqTrackPattern& pattern = p.tracks[kC].patterns[0];
        pattern.length = 32;
        SetStep(pattern, 1, NoteOfPad(1), 14 * kGateUnits);
        SetStep(pattern, 17, NoteOfPad(6), 7 * kGateUnits);
        SetStep(pattern, 25, NoteOfPad(7), 7 * kGateUnits);
    }
    if (lesson.change) lesson.change(p);
}

const char* WhatIsLost(int lesson, int step, const LearnFacts& now) {
    if (lesson == 0) return nullptr;  // that song is not made for the lesson
    if (!now.kit) return "Track A has no drums any more, and the lesson needs them.\nIt starts again with a fresh song.";
    if (!now.oneBar) return "The pattern has another length now, so the steps are elsewhere.\nThe lesson starts again with a fresh song.";
    if (lesson == 4 && step <= 4 && now.on[kB] == 0 && !now.bassUndo)
        return "The notes of the bass are gone, and UNDO cannot bring them back.\nThe lesson starts again with a fresh song.";
    if (lesson == 7 && step <= 2 && (now.filled[kA] & 1) == 0)
        return "The beat is gone, so there is nothing to copy.\nThe lesson starts again with a fresh song.";
    if (lesson == 8 && step >= 6 && (now.scenes & now.inSong & 3) != 3)
        return "One of the two scenes is gone, so there is no song.\nThe lesson starts again with a fresh one.";
    return nullptr;
}

const char* HoldText(int button) {
    switch (Button(button)) {
        case Button::Mute: return "Hold MUTE down";
        case Button::Duplicate: return "Hold DUPLICATE down";
        case Button::Erase: return "Hold ERASE down";
        case Button::StripPerform: return "Hold PERFORM down";
        case Button::Shift: return "Hold SHIFT down";
        case Button::Pattern: return "Hold PATTERN down";
        case Button::Tempo: return "Hold TEMPO down";
        case Button::StepMode: return "Hold STEP down";
        case Button::Keyboard: return "Hold KEYBOARD down";
        default: return "";
    }
}

const char* LetGoText(int button) {
    switch (Button(button)) {
        case Button::Mute: return "Let go of MUTE";
        case Button::Solo: return "Let go of SOLO";
        case Button::Duplicate: return "Let go of DUPLICATE";
        case Button::Erase: return "Let go of ERASE";
        case Button::StripPerform: return "Let go of PERFORM";
        case Button::Shift: return "Let go of SHIFT";
        case Button::PadMode: return "Let go of PAD MODE";
        case Button::Keyboard: return "Let go of KEYBOARD";
        case Button::Chords: return "Let go of CHORDS";
        case Button::StepMode: return "Let go of STEP";
        case Button::Pattern: return "Let go of PATTERN";
        case Button::Scene: return "Let go of SCENE";
        case Button::Tempo: return "Let go of TEMPO";
        case Button::Swing: return "Let go of SWING";
        case Button::Volume: return "Let go of VOLUME";
        default: return "";
    }
}

}  // namespace monad
