#include "app/Versions.h"

#include <cstdio>
#include <cstring>

#include "ui/Theme.h"

namespace monad {

namespace {

template <size_t Size>
void Add(char (&list)[Size], const char* text) {
    const size_t used = std::strlen(list);
    std::snprintf(list + used, Size - used, "%s%s", used ? ", " : "", text);
}

template <size_t Size>
void AddCount(char (&list)[Size], int count, const char* one, const char* many) {
    char text[32];
    if (count == 0) return;
    if (count == 1)
        std::snprintf(text, sizeof text, "%s", one);
    else
        std::snprintf(text, sizeof text, "%d %s", count, many);
    Add(list, text);
}

bool HasNotes(const ProjectTrack& track) {
    for (const SeqTrackPattern& pattern : track.patterns)
        if (TrackPatternHasSteps(pattern)) return true;
    return false;
}

bool PlaysFile(EngineId engine) { return engine == EngineId::Sampler || engine == EngineId::SoundFont; }

// A file that has moved is still the same one, and only its checksum can tell.
bool SameFile(const ProjectTrack& a, const ProjectTrack& b) {
    if (a.check.known && b.check.known) return a.check == b.check && a.downmix == b.downmix;
    return std::strcmp(a.file, b.file) == 0 && a.downmix == b.downmix;
}

bool SamePatch(const ProjectTrack& a, const ProjectTrack& b) {
    return a.hasPatch == b.hasPatch && (!a.hasPatch || std::memcmp(a.patch.bytes, b.patch.bytes, sizeof a.patch.bytes) == 0);
}

void DescribeTrack(const ProjectTrack& then, const ProjectTrack& now, char (&text)[80]) {
    text[0] = 0;
    int patterns = 0;
    for (int i = 0; i < kPatternSlots; ++i) patterns += !SamePattern(then.patterns[i], now.patterns[i]);
    if (HasNotes(now) && !HasNotes(then))
        Add(text, "no notes");
    else
        AddCount(text, patterns, "other pattern", "other patterns");
    if (patterns == 0 && then.activePattern != now.activePattern) Add(text, "plays another pattern");

    // The first four knobs mean something else on another engine.
    const bool sameEngine = then.engine == now.engine;
    int knobs = (then.level != now.level) + (then.pan != now.pan) + (then.sendB != now.sendB) + (then.pump != now.pump);
    for (int i = sameEngine ? 0 : 4; i < kNumParams; ++i) knobs += then.params[i] != now.params[i];
    AddCount(text, knobs, "1 knob", "knobs");

    // Last, because the end of a long name is what can be spared.
    char sound[64];
    if (PlaysFile(then.engine) && then.file[0] && (!sameEngine || !SameFile(then, now))) {
        std::snprintf(sound, sizeof sound, "another sample: %.40s", FileNameOf(then.file));
        Add(text, sound);
    } else if (then.engine == EngineId::MsfaDx7 && then.hasPatch && (!sameEngine || !SamePatch(then, now))) {
        char voice[11];
        Dx7PatchName(then.patch, voice);
        std::snprintf(sound, sizeof sound, "another sound: %s", voice);
        Add(text, sound);
    } else if (!sameEngine || (then.engine == EngineId::MsfaDx7 && !SamePatch(then, now)) ||
               (PlaysFile(then.engine) && !SameFile(then, now))) {
        std::snprintf(sound, sizeof sound, "another sound: %s", theme::EngineTitle(then.engine));
        Add(text, sound);
    } else if (then.trim != now.trim) {
        Add(text, "trim");
    }
}

bool SameScene(const SceneSlot& a, const SceneSlot& b) {
    return a.mutedMask == b.mutedMask && a.bars == b.bars && a.inChain == b.inChain &&
           std::memcmp(a.patternIdx, b.patternIdx, sizeof a.patternIdx) == 0;
}

// Not where the targets rest: that follows from the knobs.
bool SameMacro(const Macro& a, const Macro& b) {
    if (a.value != b.value || a.count != b.count) return false;
    for (int i = 0; i < a.count; ++i)
        if (a.targets[i].track != b.targets[i].track || a.targets[i].slot != b.targets[i].slot ||
            a.targets[i].depth != b.targets[i].depth)
            return false;
    return true;
}

}  // namespace

void DescribeChanges(const ProjectData& then, const ProjectData& now, VersionState& to) {
    for (int t = 0; t < kNumTracks; ++t) DescribeTrack(then.tracks[t], now.tracks[t], to.tracks[t]);

    to.song[0] = 0;
    if (then.bpm != now.bpm) Add(to.song, "tempo");
    if (then.swing != now.swing) Add(to.song, "swing");
    const BrainState &a = then.brain, &b = now.brain;
    if (a.root != b.root || a.scale != b.scale || a.chord != b.chord || a.followMask != b.followMask) Add(to.song, "key");
    bool scenes = then.songChain != now.songChain || then.quantize != now.quantize;
    for (int i = 0; i < kNumScenes; ++i) scenes = scenes || !SameScene(then.scenes[i], now.scenes[i]);
    if (scenes) Add(to.song, "scenes");
    if (then.muted != now.muted) Add(to.song, "mutes");
    bool effects = false, macros = false;
    for (int i = 0; i < kNumFxParams; ++i) effects = effects || then.fx[i] != now.fx[i];
    for (int i = 0; i < kNumMacros; ++i) macros = macros || !SameMacro(then.macros[i], now.macros[i]);
    if (effects) Add(to.song, "effects");
    if (macros) Add(to.song, "macros");
    if (!(then.lane == now.lane)) Add(to.song, "effect lane");
    if (then.repeatRate != now.repeatRate || then.repeatGate != now.repeatGate || then.repeatVelocity != now.repeatVelocity ||
        then.arp != now.arp)
        Add(to.song, "note repeat");
}

}  // namespace monad
