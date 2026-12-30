// The lessons of LEARN: what they say, which control they wait for, and how each step finds out that it is done.
//
// A step has a result, not a script. It looks at what is true now (LearnFacts), so it does not matter how the user got
// there, and whatever else was pressed in between. If something is missing for the step, such as the right track, its
// `needs` say so first. app/Learn.cpp plays the lessons.
#pragma once
#include <vector>

#include "app/Project.h"
#include "ui/UiState.h"

namespace monad {

// What a lesson can ask about. Filled in by App::LearnNow.
struct LearnFacts {
    View view = View::Sound;
    Overlay page = Overlay::None;  // without the pages of held buttons
    int track = 0;
    int held = -1;  // the Button that is held: MUTE, SOLO, DUPLICATE, ERASE, PERFORM, SHIFT, or one of HasTapAndHold
    PadMode mode = PadMode::Pad;
    bool playing = false, rec = false, automation = false, lock = false, events = false, chain = false;
    float bpm = 0.0f;
    uint8_t muted = 0;
    int newNote = -1;  // of the track: what the next step gets
    int octave = 2;    // of the pads
    ScaleId scale = ScaleId::Minor;
    bool kit = true;   // A still has drums
    bool oneBar = true;  // the patterns of A and B have 16 steps
    // What gives knobs and pads another meaning: the second page of SOUND, choosing knobs for a macro, and LEAD.
    bool moreKnobs = false, assigning = false, leading = false;
    bool single = false;  // EVENTS is on, also behind another page: the knobs are about one step
    bool atBar = false;  // MUTE + pad waits for the next bar, and a second hit takes it back
    bool copyPattern = true;  // and not the sound, while DUPLICATE is held
    bool moved = false;  // LOCK lists something
    int step = 0;      // the selected one
    int stepDown = -1;  // the step whose pad is held
    uint16_t on[kNumTracks] = {};      // steps 1 to 16 with a note
    uint8_t pattern[kNumTracks] = {}, next[kNumTracks] = {};  // that plays, and that comes with the next bar
    uint8_t filled[kNumTracks] = {};   // patterns with notes, a bit for each
    uint8_t scene = 0, editScene = 0, scenes = 0, inSong = 0;
    int sceneBars = 4;  // of the one that plays
    // Of the tracks that the lessons use: A plays the beat, B the bass, C the chords.
    int bassMoves = 0;      // steps of the bass that move CUTOFF
    float bassLow = 1.0f, bassHigh = 0.0f;  // the lowest and the highest CUTOFF of these
    int bassNote11 = 0, rollRepeats = 0;  // the note of its step 11, and REPEATS of step 15 of the beat
    int wrote = -1;     // the step of the bass that got its note from a pad, with EVENTS on
    bool bassUndo = false;  // there is something to undo in the pattern of the bass
    float bassCutoff = 0.0f, bassReso = 0.0f, bassLevel = 0.0f;
    bool bassNamed = false;  // it has a sound with a name
    float chordEcho = 0.0f, chordPump = 0.0f;
    int fxPage = 0;
    int tab = 0;              // of the sound page
    bool bassSounds = true, filters = true;  // its ENGINE leaves some for the bass, and has a function on this tab
    bool trying = false;      // a sound that is not kept yet
    int demo = -1, project = 0;  // where the demo song is in the list, -1 if it is not, and what is highlighted
    bool demoOpen = false, saved = false;
    // Since the step began.
    uint16_t hits = 0;   // pads
    int moves = 0;       // clicks of the 4D encoder
    int throwsDone = 0;  // effects of PERFORM that were let go again
    bool throwing = false;
    int heard = 0;  // steps that have played
};

// now, and how it was when the step began
using LearnWhen = bool (*)(const LearnFacts& now, const LearnFacts& start);
using LearnAim = LearnTarget (*)(const LearnFacts& now, const LearnFacts& start);

// Three keys above the left screen have a button at the left that does the same, so both blink. nullptr: another control.
inline const char* TwinText(const LearnTarget& t) {
    if (t.kind != LearnTarget::Kind::Press) return nullptr;
    return t.button == Button::ViewSound ? "CHANNEL blinks as well. It does the same."
           : t.button == Button::ViewSeq ? "ARRANGER blinks as well. It does the same."
           : t.button == Button::ViewMix ? "MIXER blinks as well. It does the same."
                                         : nullptr;
}

struct LearnNeed {
    LearnWhen ok;
    LearnTarget target;
    const char* say;
    int held;      // the Button that has to be held for it, or -1
    LearnAim aim;  // where the target depends on what is there

    LearnNeed(LearnWhen when, LearnTarget control, const char* words, int button = -1, LearnAim where = nullptr)
        : ok(when), target(control), say(words), held(button), aim(where) {}
};

struct LearnStep {
    const char* say;
    const char* why;  // up to two lines
    const char* (*tells)(const LearnFacts& now) = nullptr;  // instead of `why`, where it changes while one plays
    LearnTarget target;
    LearnWhen done;
    int held = -1;
    LearnAim aim = nullptr;
    const char* got = nullptr;  // shown when it is done, for a little longer
    LearnWhen skip = nullptr;
    std::vector<LearnNeed> needs;

    LearnStep(const char* words, const char* reason, LearnTarget control, LearnWhen when)
        : say(words), why(reason), target(control), done(when) {}
    LearnStep& Holding(Button b) { return held = int(b), *this; }
    LearnStep& Aim(LearnAim a) { return aim = a, *this; }
    LearnStep& Tells(const char* (*what)(const LearnFacts&)) { return tells = what, *this; }
    LearnStep& Got(const char* text) { return got = text, *this; }
    LearnStep& SkipIf(LearnWhen when) { return skip = when, *this; }
    LearnStep& Needs(std::vector<LearnNeed> list) { return needs = std::move(list), *this; }
};

struct Lesson {
    // The song it starts with. A has the kit, B the bass sound, C the chords and D the keys in all of them.
    bool beat, bass, chords;
    bool bassSound;  // B has its sound. Otherwise the plain one of a new track
    float bpm;
    void (*change)(ProjectData& project);  // may be null
    View view;
    int track;
    PadMode pads;
    std::vector<LearnStep> steps;
};

extern const LessonInfo kLessonInfo[kNumLessons];
const Lesson& LessonAt(int lesson);

// The notes of the lesson's song. The sounds are filled in by the caller.
void WriteLessonNotes(const Lesson& lesson, ProjectData& project);

constexpr const char* kLessonDemo = "Tidal Shelf/";  // the bundle that the first lesson opens

// Why the song of a lesson cannot be used any more, so that only START OVER helps. nullptr while all is well.
const char* WhatIsLost(int lesson, int step, const LearnFacts& now);

// "Hold MUTE down" and "Let go of MUTE", for the buttons of LearnFacts::held.
const char* HoldText(int button);
const char* LetGoText(int button);

}  // namespace monad
