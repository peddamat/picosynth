// LEARN: what the screens and the lights have to know about the lesson that is on. The lessons are in app/Lessons.cpp,
// and app/Learn.cpp plays them. All texts are constants of the program, so their pointers stay good.
#pragma once
#include <cstdint>

#include "core/Events.h"

namespace monad {

constexpr int kNumLessons = 10;

// The control that a lesson waits for.
struct LearnTarget {
    enum class Kind : uint8_t {
        None,  // nothing to do but listen
        Press, Hold, LetGo,       // button
        Hit, HoldPad, LetGoPad,   // pads: any of them
        Turn,                     // knob
        TurnNav, PushNav          // the 4D encoder
    };
    Kind kind = Kind::None;
    Button button = Button::Shift;
    uint16_t pads = 0;
    uint8_t knob = 0;  // 0 to 7
    int8_t way = 0;    // of the turning ones: 1, -1, or 0 for either

    bool operator==(const LearnTarget& o) const {
        return kind == o.kind && button == o.button && pads == o.pads && knob == o.knob && way == o.way;
    }
    bool operator!=(const LearnTarget& o) const { return !(*this == o); }
};

// What the list and its right page say about a lesson.
struct LessonInfo {
    static constexpr int kLines = 3, kKeys = 3, kControls = 6;
    const char* title;
    int minutes;
    const char* goal[kLines];  // what one can do afterwards
    struct Key {
        const char* key;
        const char* does;
    };
    Key remember[kKeys];
    LearnTarget controls[kControls];  // that it uses, for the picture of the controller
};

struct LearnState {
    enum class Phase : uint8_t {
        Off,
        Choose,  // the page with the list
        Do,      // a step waits for its result
        Done     // the result is there, for a moment
    };
    Phase phase = Phase::Off;
    const LessonInfo* lessons = nullptr;  // kNumLessons
    uint8_t lesson = 0;    // that is on, or that the list stands on
    uint16_t finished = 0;  // bit per lesson
    bool after = false;     // the list has opened because a lesson was finished
    bool songKept = false;  // the song from before the lessons waits
    uint8_t step = 0, steps = 0;
    const char* say = "";  // what to do now
    const char* why = "";  // what it is for, or what to listen to
    LearnTarget target;
    int8_t held = -1;      // the Button that is held with it, as it should be
    bool keys = false;     // SELECT has put the keys of the lesson above the right screen
    bool showing = false;  // SHOW ME: the program does the step
    bool left = false;     // the card is on the left screen, because the step is about knobs under the right one

    bool On() const { return phase == Phase::Do || phase == Phase::Done; }
};

}  // namespace monad
