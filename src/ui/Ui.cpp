#include "ui/Ui.h"

#include <cstdio>
#include <cstring>
#include <initializer_list>

#include "hal/Mk3Backend.h"
#include "ui/ArpView.h"
#include "ui/AutomationView.h"
#include "ui/BrowserView.h"
#include "ui/CopyView.h"
#include "ui/EngineView.h"
#include "ui/EraseView.h"
#include "ui/FileView.h"
#include "ui/LearnView.h"
#include "ui/MacroView.h"
#include "ui/MessageView.h"
#include "ui/MissingView.h"
#include "ui/MixView.h"
#include "ui/MuteView.h"
#include "ui/NameView.h"
#include "ui/PadView.h"
#include "ui/PatternView.h"
#include "ui/PerformView.h"
#include "ui/RecordingView.h"
#include "ui/StripView.h"
#include "ui/SamplerView.h"
#include "ui/SamplingView.h"
#include "ui/SeqView.h"
#include "ui/SettingsView.h"
#include "ui/ShiftButtons.h"
#include "ui/ShiftPads.h"
#include "ui/ShiftView.h"
#include "ui/SongView.h"
#include "ui/SoundView.h"
#include "ui/StepView.h"
#include "ui/TransportView.h"
#include "ui/VersionsView.h"
#include "ui/SnapshotView.h"

namespace monad {

namespace {

constexpr Rect kFullScreen{0, 0, kScreenW, kScreenH};

// FNV-1a over the bytes of each value.
class Key {
public:
    template <typename T>
    Key& Add(const T& value) {
        unsigned char bytes[sizeof(T)];
        std::memcpy(bytes, &value, sizeof(T));
        for (unsigned char b : bytes) hash_ = (hash_ ^ b) * 1099511628211ull;
        return *this;
    }
    operator uint64_t() const { return hash_; }

private:
    uint64_t hash_ = 14695981039346656037ull;
};

struct Widget {
    Rect area;
    void (*draw)(Framebuffer&, const UiState&, int index);
    uint64_t (*key)(const UiState&, int index);
    int index;
};

// Titles and knobs: a view only says what they show.
using TitleFn = theme::Title (*)(const UiState&, int screen);
using KnobFn = theme::Knob (*)(const UiState&, int slot);

theme::Title WithNotice(const UiState& s, int screen, theme::Title t) {
    if (screen != 0 || !theme::ShowsNotice(s)) return t;
    t.color = s.notice == Notice::Saved || s.notice == Notice::Marked ? theme::kPlay : theme::kNotice;
    if (s.asked == Action::AskClear) {
        std::snprintf(t.detail, sizeof t.detail, "Empty all four patterns of?");
    } else if (s.notice == Notice::AfterEnd) {
        std::snprintf(t.detail, sizeof t.detail, "after the end, LENGTH is %d", int(theme::PatternOf(s).tracks[s.track].length));
    } else if (s.notice == Notice::NoNote) {
        std::snprintf(t.detail, sizeof t.detail, "no note on this step");
    } else if (s.notice == Notice::Octave) {
        t.color = theme::kText;
        std::snprintf(t.detail, sizeof t.detail, "Octave %d", s.octave);
    } else if (s.notice == Notice::Steps) {
        const SeqTrackPattern& track = theme::PatternOf(s).tracks[s.track];
        const int first = seq::FirstStep(s, track);
        t.color = theme::kText;
        std::snprintf(t.detail, sizeof t.detail, "Steps %d-%d", first + 1, std::min(first + kPageSteps, SelectableSteps(track)));
    } else if (s.notice == Notice::SongOff) {
        std::snprintf(t.detail, sizeof t.detail, "all is empty, and SONG is off");
    } else if (s.notice == Notice::SongNext) {
        std::snprintf(t.detail, sizeof t.detail, "SONG: scene %d next", s.noticeScene + 1);
    } else if (s.notice == Notice::SongNow) {
        t.color = theme::kPlay;
        std::snprintf(t.detail, sizeof t.detail, "SONG: scene %d", s.noticeScene + 1);
    } else if (s.notice == Notice::Saving) {
        std::snprintf(t.detail, sizeof t.detail, "Saving");
    } else if (s.notice == Notice::Marked) {
        std::snprintf(t.detail, sizeof t.detail, "This is mark %d", s.noticeMark);
    } else if (s.notice == Notice::Pads) {
        static const char* const kPads[] = {"PAD MODE", "KEYBOARD", "CHORDS", "STEP"};
        std::snprintf(t.detail, sizeof t.detail, "The pads: %s", kPads[int(s.padMode) & 3]);
    } else if (s.notice == Notice::Click) {
        static const char* const kWhen[] = {"off", "while recording", "always"};
        std::snprintf(t.detail, sizeof t.detail, "Click: %s", kWhen[std::min(2, int(s.click))]);
    } else if (s.notice == Notice::RecMode) {
        std::snprintf(t.detail, sizeof t.detail, "REC %s", s.recReplaces ? "replaces the notes" : "adds to the pattern");
    } else if (s.notice == Notice::Saved) {
        const char* const name = sampler::StateOf(s).project.name;
        const char* const end = std::strrchr(name, '.');
        std::snprintf(t.detail, sizeof t.detail, "Saved: %.*s", end ? int(end - name) : int(std::strlen(name)), name);
    } else {
        std::snprintf(t.detail, sizeof t.detail, "shares its patterns with scene %d", s.noticeScene + 1);
    }
    return t;
}

template <TitleFn Of>
void DrawTitle(Framebuffer& fb, const UiState& s, int screen) {
    theme::DrawTitle(fb, s, screen, WithNotice(s, screen, Of(s, screen)));
}
template <TitleFn Of>
uint64_t TitleKey(const UiState& s, int screen) {
    const theme::Title t = WithNotice(s, screen, Of(s, screen));
    return Key().Add(t.text).Add(t.detail).Add(t.color).Add(theme::TitleState(s, screen));
}
template <KnobFn Of>
void DrawKnob(Framebuffer& fb, const UiState& s, int slot) {
    theme::DrawKnob(fb, s, slot, Of(s, slot));
}
template <KnobFn Of>
uint64_t KnobKey(const UiState& s, int slot) {
    const theme::Knob k = Of(s, slot);
    return Key().Add(k.name).Add(k.text).Add(k.value).Add(k.steps).Add(k.bipolar).Add(k.locked)
        .Add(s.track).Add(s.touchedEncoder == slot).Add(theme::Wanted(s, slot));
}
uint64_t KeysKey(const UiState& s, int screen) { return theme::KeysState(s, screen); }
uint64_t FixedKey(const UiState&, int) { return Key(); }
theme::Knob NoKnob(const UiState&, int) { return {}; }

struct Page {
    Widget widgets[Ui::kMaxWidgets] = {};
    int count = 0;
};

// Every page has the names of the buttons, a title, the picture between them, and four knobs.
template <TitleFn TitleOf, KnobFn KnobOf>
Page MakePage(int screen, std::initializer_list<Widget> picture) {
    Page page;
    const auto add = [&](const Widget& w) { page.widgets[page.count++] = w; };
    add({theme::kKeys, theme::DrawKeys, KeysKey, screen});
    add({theme::kTitle, DrawTitle<TitleOf>, TitleKey<TitleOf>, screen});
    for (const Widget& w : picture) add(w);
    constexpr KnobFn none = NoKnob;
    if (KnobOf != none)
        for (int i = 0; i < 4; ++i) add({theme::KnobRect(i), DrawKnob<KnobOf>, KnobKey<KnobOf>, screen * 4 + i});
    return page;
}

uint64_t LearnListKey(const UiState& s, int) {
    return Key().Add(s.learn.lessons != nullptr).Add(s.learn.lesson).Add(s.learn.finished).Add(s.learn.songKept);
}
uint64_t EnginesKey(const UiState& s, int) {
    return Key().Add(s.track).Add(s.engine).Add(sound::AvailableEngines(s));
}
uint64_t WaveKey(const UiState& s, int);
uint64_t ScopeKey(const UiState& s, int) {
    if (s.engine == EngineId::Sampler) return WaveKey(s, sampler::kInSound);
    return Key().Add(s.engine).Add(s.track).Add(s.muted).Add(s.audio ? s.audio->sequence : 0u);
}
uint64_t FilterKey(const UiState& s, int) {
    return Key().Add(s.track).Add(s.muted).Add(s.engine).Add(s.params[kCutoff]).Add(s.params[kReso])
        .Add(s.params[kEnvAmt]).Add(s.params[kVel]);
}
uint64_t EnvelopeKey(const UiState& s, int) {
    return Key().Add(s.track).Add(s.muted).Add(s.engine).Add(s.params[kDecay]).Add(s.params[kEnvAmt])
        .Add(s.params[kVel]).Add(s.params[kEnvDecay]);
}
uint64_t SendKey(const UiState& s, int) { return Key().Add(s.track).Add(s.muted).Add(s.params[kFxSend]); }

void AddNotes(Key& k, const SeqStep& step) {
    k.Add(NoteCount(step));
    for (int i = 0; i < NoteCount(step); ++i) {
        const StepNote& note = NoteAt(step, i);
        k.Add(note.note).Add(note.velocity).Add(note.gate).Add(note.offset);
    }
}
uint64_t StepGridKey(const UiState& s, int) {
    const SeqTrackPattern& track = theme::PatternOf(s).tracks[s.track];
    Key k;
    k.Add(s.track).Add(s.muted).Add(s.engine).Add(track.length).Add(s.selectedStep).Add(s.seqPage)
        .Add(theme::StepOf(s, s.track)).Add(track.tight).Add(track.overlap);
    for (const SeqStep& step : track.steps) {
        k.Add(step.active).Add(step.prob).Add(step.condA).Add(step.condB).Add(step.ratchet).Add(LockCount(step) > 0);
        AddNotes(k, step);
    }
    return k;
}
uint64_t MatrixKey(const UiState& s, int) {
    Key k;
    k.Add(s.track).Add(s.mutedTracks).Add(s.seqPage);
    for (int t = 0; t < kNumTracks; ++t) {
        const SeqTrackPattern& track = theme::PatternOf(s).tracks[t];
        k.Add(track.length).Add(theme::StepOf(s, t));
        for (const SeqStep& step : track.steps) k.Add(step.active);
    }
    return k;
}
uint64_t RingKey(const UiState& s, int) {
    const SeqTrackPattern& track = theme::PatternOf(s).tracks[s.track];
    Key k;
    k.Add(s.track).Add(s.muted).Add(track.length).Add(theme::StepOf(s, s.track));
    k.Add(s.engine).Add(seq::NewDrum(s));  // the note in the middle
    for (const SeqStep& step : track.steps) k.Add(step.active);
    return k;
}

uint64_t StepStripKey(const UiState& s, int) {
    const SeqTrackPattern& track = theme::PatternOf(s).tracks[s.track];
    const int selected = s.selectedStep & (kSeqSteps - 1), first = selected / kPageSteps * kPageSteps;
    Key k;
    k.Add(s.track).Add(s.muted).Add(selected).Add(track.length).Add(theme::StepOf(s, s.track));
    for (int i = 0; i < kPageSteps; ++i) k.Add(track.steps[first + i].active);
    return k;
}
uint64_t StepNoteKey(const UiState& s, int) {
    const SeqStep& step = theme::PatternOf(s).tracks[s.track].steps[s.selectedStep & (kSeqSteps - 1)];
    Key k;
    k.Add(s.engine).Add(seq::NoteOf(s, step)).Add(step.active).Add(PadsChoose(s)).Add(s.track).Add(s.pickedNote);
    AddNotes(k, step);
    return k;
}
uint64_t StepLengthKey(const UiState& s, int) {
    Key k;
    const SeqTrackPattern& track = theme::PatternOf(s).tracks[s.track];
    k.Add(s.track).Add(s.muted).Add(s.engine).Add(track.tight).Add(track.overlap).Add(s.pickedNote);
    for (int i = 0; i < step::kShownSteps; ++i) {
        const int at = step::StepAfter(s, i);
        const SeqStep& step = theme::PatternOf(s).tracks[s.track].steps[at];
        k.Add(at).Add(step.active).Add(step.prob).Add(step.condB).Add(step.ratchet);
        AddNotes(k, step);
    }
    return k;
}
uint64_t RecCountKey(const UiState& s, int) {
    const recording::Count c = recording::CountOf(s);
    return Key().Add(c.number).Add(c.beat).Add(c.says).Add(s.rec);
}
uint64_t RecNotesKey(const UiState& s, int) {
    const SeqTrackPattern& track = theme::PatternOf(s).tracks[s.track];
    const int first = seq::FirstStep(s, track);
    Key k;
    k.Add(s.track).Add(s.muted).Add(first).Add(track.length).Add(track.tight).Add(theme::PatternOf(s).swing);
    for (int i = 0; i < kPageSteps; ++i) {
        const SeqStep& step = track.steps[first + i];
        k.Add(step.active).Add(NoteCount(step));
        for (int n = 0; n < NoteCount(step); ++n) k.Add(NoteAt(step, n).offset);
    }
    return k;
}
uint64_t StepLockKey(const UiState& s, int row) {
    const step::LockText t = step::LockOf(s, row);
    const SeqStep& step = theme::PatternOf(s).tracks[s.track].steps[s.selectedStep & (kSeqSteps - 1)];
    return Key().Add(s.track).Add(t.name).Add(t.here).Add(t.rest).Add(LockCount(step) == row);
}

uint64_t PadModesKey(const UiState& s, int) { return Key().Add(s.track).Add(s.padMode); }
uint64_t PadKeyKey(const UiState& s, int) {
    return Key().Add(s.track).Add(s.padMode).Add(s.brain.root).Add(s.brain.scale);
}
uint64_t PadChordKey(const UiState& s, int) {
    return Key().Add(s.track).Add(s.padMode).Add(s.octave).Add(s.brain.root).Add(s.brain.scale).Add(s.brain.chord);
}
uint64_t PadVelocityKey(const UiState& s, int) { return Key().Add(s.track).Add(s.fixedVel).Add(s.fixedVelocity).Add(s.padSensitivity); }
uint64_t PadsKey(const UiState& s, int) {
    Key k;
    k.Add(s.track).Add(s.padMode).Add(s.octave).Add(s.engine).Add(s.brain.root).Add(s.brain.scale).Add(s.brain.chord);
    k.Add(s.brain.leading).Add(s.brain.degree).Add(s.brain.cue);
    if (s.padMode == PadMode::Step) k.Add(s.seqPage).Add(theme::PatternOf(s).tracks[s.track].length);
    if (s.padMode == PadMode::Step)
        for (const SeqStep& step : theme::PatternOf(s).tracks[s.track].steps) k.Add(step.active);
    return k;
}

uint64_t DrumsKey(const UiState& s, int) {
    return Key().Add(s.track).Add(s.engine).Add(s.octave).Add(seq::NewDrum(s)).Add(seq::NewDrumPad(s));
}

uint64_t TempoKey(const UiState& s, int) {
    return Key().Add(s.track).Add(theme::PatternOf(s).bpm).Add(theme::PatternOf(s).swing);
}
uint64_t MasterKey(const UiState& s, int) { return Key().Add(s.track).Add(s.masterVolume); }
uint64_t FollowKey(const UiState& s, int) { return Key().Add(s.rec).Add(s.follow); }
uint64_t RatesKey(const UiState& s, int) { return Key().Add(s.track).Add(s.repeatRate); }
uint64_t LiveKey(const UiState& s, int) {
    const SamplingState& r = sampling::StateOf(s);
    Key k;
    k.Add(r.take).Add(r.start).Add(r.level).Add(r.columns).Add(r.number).Add(r.total);
    for (int c = 0; c < r.columns; ++c) k.Add(r.live.low[c]).Add(r.live.high[c]);
    return k;
}
uint64_t TakeMetersKey(const UiState& s, int) {
    const SamplingState& r = sampling::StateOf(s);
    return Key().Add(r.peak[0]).Add(r.peak[1]);
}
uint64_t TakeKey(const UiState& s, int) {
    const SamplingState& r = sampling::StateOf(s);
    Key k;
    k.Add(s.track).Add(r.take).Add(r.slices).Add(r.number).Add(r.frames);
    if (r.take == SamplingState::Take::Taken || r.take == SamplingState::Take::Saving)
        for (int c = 0; c < kOverviewColumns; ++c) k.Add(r.taken.low[c]).Add(r.taken.high[c]);
    return k;
}
uint64_t MemoryKey(const UiState& s, int) {
    const SamplingState& r = sampling::StateOf(s);
    return Key().Add(r.poolUsed).Add(r.poolLimit).Add(r.room);
}
uint64_t ArpOrdersKey(const UiState& s, int) { return Key().Add(s.track).Add(s.arp.order); }
uint64_t ArpShapeKey(const UiState& s, int) {
    return Key().Add(s.track).Add(s.arp.on && s.noteRepeat).Add(s.arp.order).Add(s.arp.octaves).Add(s.repeatGate);
}
uint64_t StrumKey(const UiState& s, int) { return Key().Add(s.track).Add(s.arp.strumMs).Add(s.arp.strumDown); }
uint64_t PulsesKey(const UiState& s, int) {
    return Key().Add(s.track).Add(s.noteRepeat).Add(s.repeatRate).Add(s.repeatGate).Add(s.repeatVel);
}
uint64_t StripModesKey(const UiState& s, int) { return Key().Add(s.track).Add(s.stripMode); }
uint64_t StripKey(const UiState& s, int) { return Key().Add(s.track).Add(s.stripMode).Add(s.stripEffect).Add(s.stripPos); }
uint64_t StripEffectKey(const UiState& s, int) { return Key().Add(s.track).Add(s.stripEffect); }

uint64_t PatternsKey(const UiState& s, int) {
    const PatternBankSummary& b = s.bank;
    return Key().Add(s.track).Add(b.activePat).Add(b.queuedPat).Add(b.filledMask).Add(b.stepMask).Add(b.pages);
}
uint64_t ScenesKey(const UiState& s, int) {
    const PatternBankSummary& b = s.bank;
    return Key().Add(b.activeScene).Add(b.queuedScene).Add(b.sceneFilledMask).Add(b.sceneMuted).Add(b.scenePattern)
        .Add(b.sceneInSong).Add(b.sceneBars);
}
uint64_t SongKey(const UiState& s, int) {
    const PatternBankSummary& b = s.bank;
    return Key().Add(b.activeScene).Add(b.queuedScene).Add(b.sceneFilledMask).Add(b.sceneMuted).Add(b.scenePattern)
        .Add(b.sceneInSong).Add(b.sceneBars).Add(b.editScene).Add(b.filledMask).Add(theme::Playing(s)).Add(song::PlayheadX(s));
}
uint64_t SceneTracksKey(const UiState& s, int) {
    const PatternBankSummary& b = s.bank;
    const int scene = b.editScene & (kNumScenes - 1);
    return Key().Add(s.track).Add(b.sceneMuted[scene]).Add(b.scenePattern[scene]).Add(b.filledMask).Add(s.engines);
}
uint64_t LocksKey(const UiState& s, int) {
    const int step = s.selectedStep & (kSeqSteps - 1);
    return Key().Add(s.eventsMode).Add(s.engine).Add(step).Add(theme::PatternOf(s).tracks[s.track].steps[step].locks);
}

uint64_t WaveKey(const UiState& s, int) {
    const SamplerState& p = sampler::StateOf(s);
    Key k;
    k.Add(s.track).Add(s.muted).Add(s.engine).Add(s.params[0]).Add(s.params[1]).Add(s.params[2])
        .Add(s.engine == EngineId::Sampler ? sampler::HeldSlices(s) : uint16_t(0)).Add(p.frames).Add(p.overview).Add(p.font.count);
    if (p.font.count > 0) {
        const sampler::PresetRows rows = sampler::VisiblePresets(s);
        for (int i = rows.first; i < rows.end; ++i)
            k.Add(p.font.entries[i].bank).Add(p.font.entries[i].number).Add(p.font.entries[i].name);
    }
    return k;
}
uint64_t FilesKey(const UiState& s, int) {
    const SamplerState& p = sampler::StateOf(s);
    Key k;
    k.Add(s.track).Add(p.listRead).Add(p.folderFound).Add(p.folder).Add(p.rowCount).Add(p.selectedRow);
    for (int i = 0; i < p.rowCount; ++i) k.Add(p.rows[i].name).Add(p.rows[i].bytes);
    return k;
}
uint64_t PoolKey(const UiState& s, int browser) {
    const SamplerState& p = sampler::StateOf(s);
    const BrowserState& b = p.browser;
    return Key().Add(p.poolUsed).Add(p.poolLimit).Add(p.status).Add(p.loadTrack).Add(p.percent).Add(p.message)
        .Add(browser ? b.selected : p.selectedFile).Add(browser ? b.count : p.fileCount);
}

uint64_t BrowserListKey(const UiState& s, int) {
    const SamplerState& p = sampler::StateOf(s);
    const BrowserState& b = p.browser;
    Key k;
    k.Add(s.track).Add(p.listRead).Add(p.folderFound).Add(p.folder).Add(b.tab).Add(b.rowCount).Add(b.selectedRow)
        .Add(b.filled);
    if (b.rowCount == 0) k.Add(b.preview).Add(b.message).Add(b.filter).Add(b.count == 0);
    for (int i = 0; i < b.rowCount; ++i)
        k.Add(b.rows[i].name).Add(b.rows[i].bytes).Add(b.rows[i].note).Add(b.rows[i].mark);
    return k;
}
uint64_t BrowserDetailsKey(const UiState& s, int) {
    const SamplerState& p = sampler::StateOf(s);
    const BrowserState& b = p.browser;
    Key k;
    k.Add(s.track).Add(b.tab).Add(s.engine).Add(p.name).Add(p.frames).Add(p.font.count).Add(p.patch);
    k.Add(b.preview).Add(b.message).Add(b.rowCount).Add(b.selectedRow).Add(b.count > 0);
    k.Add(b.name).Add(b.about).Add(b.engine).Add(b.knobs).Add(b.values).Add(b.pending).Add(b.locksWarn);
    if (b.selectedRow >= 0 && b.selectedRow < b.rowCount) k.Add(b.rows[b.selectedRow].name).Add(b.rows[b.selectedRow].bytes);
    if (b.tab == BrowserState::Files) k.Add(PoolKey(s, 1)).Add(b.selected).Add(b.count);
    return k;
}
uint64_t ProjectsKey(const UiState& s, int) {
    const ProjectState& p = sampler::StateOf(s).project;
    Key k;
    k.Add(s.track).Add(p.listRead).Add(p.rowCount).Add(p.selectedRow);
    for (int i = 0; i < p.rowCount; ++i) k.Add(p.rows[i].name).Add(p.rows[i].bytes);
    return k;
}
uint64_t ProjectTracksKey(const UiState& s, int) {
    Key k;
    for (const ProjectState::Track& track : sampler::StateOf(s).project.tracks)
        k.Add(track.engine).Add(track.file).Add(track.load);
    return k;
}

// The rows of the Snapshot page come from the knobs then and now.
uint64_t SnapshotCardsKey(const UiState& s, int) {
    Key k;
    k.Add(s.track).Add(s.engines);
    for (int t = 0; t < kNumTracks; ++t) k.Add(snapshot::MovedOnTrack(s, t));
    return k;
}
uint64_t SnapshotSharedKey(const UiState& s, int) { return Key().Add(snapshot::MovedShared(s)); }
uint64_t SnapshotListKey(const UiState& s, int) {
    snapshot::Row rows[snapshot::kMaxRows];
    int total = snapshot::MovedOnTrack(s, s.track, rows);
    total += snapshot::MovedShared(s, rows + total);
    Key k;
    k.Add(s.track).Add(total).Add(snapshot::FirstRow(s));
    for (int i = 0; i < total; ++i)
        k.Add(rows[i].name).Add(rows[i].then).Add(rows[i].now).Add(rows[i].from).Add(rows[i].to).Add(rows[i].color);
    return k;
}

uint64_t VersionListKey(const UiState& s, int) {
    const VersionState& v = sampler::StateOf(s).versions;
    Key k;
    k.Add(s.track).Add(v.count).Add(v.selected).Add(v.unsaved);
    for (int i = 0; i < v.count; ++i) k.Add(v.rows[i].ago).Add(v.rows[i].good).Add(v.rows[i].bpm);
    return k;
}
// Both parts of the comparison. Whether there is one depends on the chosen row.
Key VersionKey(const UiState& s) {
    const VersionState& v = sampler::StateOf(s).versions;
    Key k;
    k.Add(v.selected < v.count);
    if (v.selected < v.count) k.Add(v.rows[v.selected].ago).Add(v.rows[v.selected].good);
    return k;
}
uint64_t VersionTracksKey(const UiState& s, int) { return VersionKey(s).Add(sampler::StateOf(s).versions.tracks); }
uint64_t VersionSongKey(const UiState& s, int) { return VersionKey(s).Add(sampler::StateOf(s).versions.song); }

uint64_t MissingListKey(const UiState& s, int) {
    const MissingState& m = sampler::StateOf(s).missing;
    Key k;
    k.Add(s.track).Add(m.count).Add(m.selected);
    for (int i = 0; i < m.count; ++i)
        k.Add(m.files[i].name).Add(m.files[i].tracks).Add(m.files[i].changed).Add(m.files[i].failed);
    return k;
}
uint64_t MissingChoicesKey(const UiState& s, int) {
    const SamplerState& p = sampler::StateOf(s);
    const MissingState& m = p.missing;
    Key k;
    k.Add(s.track).Add(m.count).Add(m.listRead).Add(m.loading).Add(m.message).Add(m.choiceCount).Add(m.choice)
        .Add(p.browser.preview).Add(p.browser.message);
    for (int i = 0; i < m.choiceCount; ++i) k.Add(m.choices[i].name).Add(m.choices[i].bytes);
    return k;
}

uint64_t NameFieldKey(const UiState& s, int) {
    const NameState& n = sampler::StateOf(s).naming;
    return Key().Add(s.track).Add(n.text).Add(n.place);
}
uint64_t NameStripKey(const UiState& s, int) {
    const NameState& n = sampler::StateOf(s).naming;
    return Key().Add(s.track).Add(NameChosen(n)).Add(n.lower);
}
uint64_t NamePadsKey(const UiState& s, int) {
    const NameState& n = sampler::StateOf(s).naming;
    return Key().Add(s.track).Add(NamePadOf(n)).Add(n.lower);
}

uint64_t AutomationKey(const UiState& s, int screen) {
    const SeqTrackPattern& track = theme::PatternOf(s).tracks[s.track];
    const int slot = automation::ShownSlot(track, s.autoSlot);
    Key k;
    k.Add(s.track).Add(s.muted).Add(s.engine).Add(s.seqPage).Add(slot).Add(track.length);
    for (const SeqStep& step : track.steps) k.Add(step.locks);
    if (screen == 0) {
        k.Add(s.selectedStep);
        if (slot >= 0) k.Add(automation::Rest(s, slot));
    }
    return k;
}

uint64_t ChannelKey(const UiState& s, int track) {
    const mix::Channel c = mix::ChannelOf(s, track);
    return Key().Add(c.meter).Add(c.level).Add(c.pan).Add(c.selected).Add(c.silent).Add(c.muted).Add(c.solo);
}
uint64_t FxPagesKey(const UiState& s, int) { return Key().Add(s.track).Add(s.fxPage); }
uint64_t BarKey(const UiState& s, int bar) { return Key().Add(s.track).Add(mix::BarLength(s, bar)); }
uint64_t EffectKey(const UiState& s, int) {
    Key k;
    k.Add(s.track).Add(s.fxPage < 2);
    if (s.fxPage < 2)
        for (int i = kFxPosition; i <= kFxTexture; ++i) k.Add(s.fx[i]);
    else if (s.fxPage == mix::kPumpPage)
        k.Add(s.fxPage).Add(s.pump[s.track]).Add(PumpSource(s.fx[kPumpSource])).Add(s.fx[kPumpRelease])
            .Add(theme::PatternOf(s).bpm);
    else
        k.Add(mix::RepeatMs(s)).Add(s.fx[kDelayFeedback]).Add(s.fx[kDelayWidth]);
    return k;
}

uint64_t MacroColumnKey(const UiState& s, int i) {
    const Macro& m = s.macros.macros[i];
    Key k;
    k.Add(s.track).Add(s.macros.selected == i).Add(m.count);
    for (int t = 0; t < m.count; ++t)
        k.Add(m.targets[t].track).Add(m.targets[t].slot).Add(s.engines[m.targets[t].track]).Add(m.targets[t].depth);
    return k;
}
uint64_t MacroTargetKey(const UiState& s, int target) {
    const macro::Range range = macro::RangeOf(s, target);
    const MacroTarget& t = s.macros.macros[s.macros.selected].targets[target];
    return Key().Add(range.used).Add(range.knob).Add(range.from).Add(range.to).Add(t.track).Add(t.slot).Add(s.engines[t.track]);
}

uint64_t MuteTileKey(const UiState& s, int track) {
    return Key().Add(s.overlay).Add(s.mutedTracks).Add(s.soloTracks).Add(s.waiting).Add(s.engines[track]).Add(s.level[track]);
}
uint64_t MuteWaitingKey(const UiState& s, int) {
    const int beat = theme::Playing(s) ? int(s.audio->seqStep / 4 % 4) : -1;
    return Key().Add(s.waiting).Add(s.mixAtBar).Add(beat);
}
uint64_t MuteHintsKey(const UiState& s, int) { return Key().Add(s.overlay); }

uint64_t EngineTileKey(const UiState& s, int place) {
    const EngineId engine = kEngineOrder[place];
    return Key().Add(s.track).Add(place < engines::Offered(s.pickBefore)).Add(s.pickChoice == engine).Add(s.pickBefore == engine)
        .Add(engines::MissesFile(s, engine));
}
uint64_t EngineHintsKey(const UiState& s, int) { return Key().Add(s.pickHeld); }

uint64_t CopyKey(const UiState& s, int) {
    Key k;
    k.Add(s.track).Add(s.engine).Add(s.copy.what).Add(s.copy.changes).Add(s.copy.asks).Add(s.asked == Action::CopySound);
    for (int t = 0; t < kNumTracks; ++t) {
        const ProjectState::Track& track = sampler::StateOf(s).project.tracks[t];
        k.Add(s.engines[t]).Add(track.file).Add(s.bank.activePat[t]);
        for (int slot = 0; slot < kPatternSlots; ++slot) k.Add(s.bank.stepMask[t][slot]);
    }
    const SeqTrackPattern& pattern = theme::PatternOf(s).tracks[s.track];
    return k.Add(copy::NotesIn(pattern)).Add(copy::LocksIn(pattern)).Add(pattern.length);
}
uint64_t EraseKey(const UiState& s, int) {
    const SeqTrackPattern& pattern = theme::PatternOf(s).tracks[s.track];
    Key k;
    k.Add(s.view).Add(s.under).Add(s.engine);
    for (int i = 0; i < 8; ++i) k.Add(erase::KnobOf(s, i).name[0] != 0);  // also locks beyond the end of the pattern
    k.Add(s.track).Add(s.bank.activePat[s.track]).Add(s.seqPage).Add(pattern.length).Add(copy::NotesIn(pattern))
        .Add(copy::LocksIn(pattern));
    for (int i = 0; i < kPageSteps; ++i) {
        const SeqStep& step = pattern.steps[s.seqPage * kPageSteps + i];
        k.Add(step.active).Add(step.note).Add(LockCount(step));
    }
    return k;
}

uint64_t GoodbyeKey(const UiState& s, int) { return Key().Add(s.goodbye); }

uint64_t SettingsListKey(const UiState& s, int) {
    Key k;
    k.Add(s.track).Add(s.device.page);
    for (int i = 0; i < int(DevicePage::Count); ++i) {
        char text[48] = {};
        settings::Summary(s, DevicePage(i), text, sizeof text);
        for (const char* c = text; *c; ++c) k.Add(*c);
        k.Add(i);
    }
    return k;
}
uint64_t SettingsCardKey(const UiState& s, int card) {
    const settings::Card c = settings::CardOf(s, card);
    return Key().Add(s.track).Add(s.device.page).Add(c.heading).Add(c.text).Add(c.detail).Add(c.bar).Add(c.small);
}

uint64_t PerformPadKey(const UiState& s, int pad) {
    const int id = s.throwPage * kThrowPads + pad;
    return Key().Add(s.throwPage).Add(s.throwHeld >> id & 1).Add(theme::PatternOf(s).lane.Any() >> id & 1);
}
uint64_t PerformAmountKey(const UiState& s, int) { return Key().Add(s.track).Add(s.throwAmount); }

uint64_t ShiftButtonsKey(const UiState& s, int) { return Key().Add(s.track).Add(WorkingShiftButtons(s)); }
uint64_t ShiftPadsKey(const UiState& s, int) { return Key().Add(s.track).Add(OfferedShiftPads(s)).Add(WorkingShiftPads(s)); }

KnobFn KnobsOf(const UiState& state);
// The Shift page covers the pictures only. The knobs stay those of the page below.
theme::Knob BelowKnob(const UiState& s, int slot) { return KnobsOf(s)(s, slot); }

const Page& PageFor(const UiState& state, int screen) {
    static const Page soundPages[2] = {
        MakePage<sound::TitleOf, sound::KnobOf>(0, {{sound::kEngines, sound::DrawEngines, EnginesKey, 0},
                                                    {sound::kScope, sound::DrawScope, ScopeKey, 0}}),
        MakePage<sound::TitleOf, sound::KnobOf>(1, {{sound::kFilter, sound::DrawFilter, FilterKey, 0},
                                                    {sound::kEnvelope, sound::DrawEnvelope, EnvelopeKey, 0},
                                                    {sound::kSend, sound::DrawSend, SendKey, 0}}),
    };
    // The picture of SEQ. The knobs below it are still those of the sound.
    static const Page tracksPage = MakePage<seq::TitleOf, sound::KnobOf>(1, {{seq::kMatrix, seq::DrawMatrix, MatrixKey, 0},
                                                                             {seq::kRing, seq::DrawRing, RingKey, 0}});
    static const Page seqPages[2] = {
        MakePage<seq::TitleOf, seq::KnobOf>(0, {{seq::kStepGrid, seq::DrawStepGrid, StepGridKey, 0}}),
        MakePage<seq::TitleOf, seq::KnobOf>(1, {{seq::kMatrix, seq::DrawMatrix, MatrixKey, 0},
                                                {seq::kRing, seq::DrawRing, RingKey, 0}}),
    };
    static const Page drumsPage = MakePage<seq::TitleOf, seq::KnobOf>(1, {{pad::kPads, seq::DrawDrums, DrumsKey, 0}});
    static const Page samplerPages[2] = {
        MakePage<sampler::TitleOf, sound::KnobOf>(0, {{sampler::kWave, sampler::DrawWave, WaveKey, 0}}),
        MakePage<sampler::TitleOf, sound::KnobOf>(1, {{sampler::kFiles, sampler::DrawFiles, FilesKey, 0},
                                                      {sampler::kPool, sampler::DrawPool, PoolKey, 0}}),
    };
    static const Page mixPages[3] = {
        MakePage<mix::TitleOf, mix::KnobOf>(0, {{mix::ChannelRect(0), mix::DrawChannel, ChannelKey, 0},
                                                {mix::ChannelRect(1), mix::DrawChannel, ChannelKey, 1},
                                                {mix::ChannelRect(2), mix::DrawChannel, ChannelKey, 2},
                                                {mix::ChannelRect(3), mix::DrawChannel, ChannelKey, 3},
                                                {mix::ChannelRect(4), mix::DrawChannel, ChannelKey, 4},
                                                {mix::ChannelRect(5), mix::DrawChannel, ChannelKey, 5},
                                                {mix::ChannelRect(6), mix::DrawChannel, ChannelKey, 6},
                                                {mix::ChannelRect(7), mix::DrawChannel, ChannelKey, 7}}),
        MakePage<mix::TitleOf, mix::KnobOf>(1, {{mix::kPages, mix::DrawPages, FxPagesKey, 0},
                                                {mix::kEffect, mix::DrawEffect, EffectKey, 0}}),
        MakePage<mix::TitleOf, mix::KnobOf>(1, {{mix::kPages, mix::DrawPages, FxPagesKey, 0},
                                                {mix::BarRect(0), mix::DrawBar, BarKey, 0},
                                                {mix::BarRect(1), mix::DrawBar, BarKey, 1},
                                                {mix::BarRect(2), mix::DrawBar, BarKey, 2}}),
    };
    static const Page padPages[2] = {
        MakePage<pad::TitleOf, pad::KnobOf>(0, {{pad::kModes, pad::DrawModes, PadModesKey, 0},
                                                {pad::kKey, pad::DrawKey, PadKeyKey, 0},
                                                {pad::kChord, pad::DrawChord, PadChordKey, 0},
                                                {pad::kVelocity, pad::DrawVelocity, PadVelocityKey, 0}}),
        MakePage<pad::TitleOf, pad::KnobOf>(1, {{pad::kPads, pad::DrawPads, PadsKey, 0}}),
    };
    static const Page transportPages[2] = {
        MakePage<transport::TitleOf, transport::KnobOf>(0, {{transport::kTempo, transport::DrawTempo, TempoKey, 0},
                                                            {transport::kMaster, transport::DrawMaster, MasterKey, 0},
                                                            {transport::kFollow, transport::DrawFollow, FollowKey, 0}}),
        MakePage<transport::TitleOf, transport::KnobOf>(1, {{transport::kRates, transport::DrawRates, RatesKey, 0},
                                                            {transport::kPulses, transport::DrawPulses, PulsesKey, 0},
                                                            {transport::kStripModes, transport::DrawStripModes, StripModesKey, 0},
                                                            {transport::kStrip, transport::DrawStrip, StripKey, 0}}),
    };
    static const Page recordingPages[2] = {
        MakePage<recording::TitleOf, recording::KnobOf>(0, {{recording::kCount, recording::DrawCount, RecCountKey, 0}}),
        MakePage<recording::TitleOf, recording::KnobOf>(1, {{recording::kNotes, recording::DrawNotes, RecNotesKey, 0}}),
    };
    static const Page stripPages[2] = {
        MakePage<strip::TitleOf, strip::KnobOf>(0, {{strip::kWhat, strip::DrawWhat, StripEffectKey, 0},
                                                    {transport::kStripModes, transport::DrawStripModes, StripModesKey, 0},
                                                    {transport::kStrip, transport::DrawStrip, StripKey, 0}}),
        MakePage<strip::TitleOf, strip::KnobOf>(1, {{strip::kList, strip::DrawList, StripEffectKey, 0}}),
    };
    static const Page arpPages[2] = {
        MakePage<arp::TitleOf, arp::KnobOf>(0, {{arp::kOrders, arp::DrawOrders, ArpOrdersKey, 0},
                                                {arp::kShape, arp::DrawShape, ArpShapeKey, 0}}),
        MakePage<arp::TitleOf, arp::KnobOf>(1, {{transport::kRates, transport::DrawRates, RatesKey, 0},
                                                {arp::kStrum, arp::DrawStrum, StrumKey, 0}}),
    };
    static const Page samplingPages[2] = {
        MakePage<sampling::TitleOf, sampling::KnobOf>(0, {{sampling::kLive, sampling::DrawLive, LiveKey, 0},
                                                          {sampling::kMeters, sampling::DrawMeters, TakeMetersKey, 0}}),
        MakePage<sampling::TitleOf, sampling::KnobOf>(1, {{sampling::kTake, sampling::DrawTake, TakeKey, 0},
                                                          {sampling::kMemory, sampling::DrawMemory, MemoryKey, 0}}),
    };
    static const Page patternPages[2] = {
        MakePage<pat::TitleOf, pat::KnobOf>(0, {{pat::kPatterns, pat::DrawPatterns, PatternsKey, 0}}),
        MakePage<pat::TitleOf, pat::KnobOf>(1, {{pat::kScenes, pat::DrawScenes, ScenesKey, 0},
                                                {pat::kLocks, pat::DrawLocks, LocksKey, 0}}),
    };
    static const Page browserPages[2] = {
        MakePage<browser::TitleOf, browser::KnobOf>(0, {{browser::kList, browser::DrawList, BrowserListKey, 0}}),
        MakePage<browser::TitleOf, browser::KnobOf>(1, {{browser::kDetails, browser::DrawDetails, BrowserDetailsKey, 0}}),
    };
    static const Page filePages[2] = {
        MakePage<file::TitleOf, file::KnobOf>(0, {{file::kList, file::DrawList, ProjectsKey, 0}}),
        MakePage<file::TitleOf, NoKnob>(1, {{file::kTracks, file::DrawTracks, ProjectTracksKey, 0},
                                            {file::kHelp, file::DrawHelp, FixedKey, 0}}),
    };
    static const Page versionPages[2] = {
        MakePage<versions::TitleOf, versions::KnobOf>(0, {{versions::kList, versions::DrawList, VersionListKey, 0}}),
        MakePage<versions::TitleOf, NoKnob>(1, {{versions::kTracks, versions::DrawTracks, VersionTracksKey, 0},
                                                {versions::kSong, versions::DrawSong, VersionSongKey, 0}}),
    };
    static const Page missingPages[2] = {
        MakePage<missing::TitleOf, missing::KnobOf>(0, {{missing::kList, missing::DrawList, MissingListKey, 0}}),
        MakePage<missing::TitleOf, missing::KnobOf>(1, {{missing::kChoices, missing::DrawChoices, MissingChoicesKey, 0}}),
    };
    static const Page namePages[2] = {
        MakePage<naming::TitleOf, naming::KnobOf>(0, {{naming::kField, naming::DrawField, NameFieldKey, 0},
                                                      {naming::kStrip, naming::DrawStrip, NameStripKey, 0}}),
        MakePage<naming::TitleOf, NoKnob>(1, {{naming::kPads, naming::DrawPads, NamePadsKey, 0}}),
    };
    // The left screen has one knob only, the card of the effects stands where the others would be.
    static const Page snapshotPages[2] = {
        [] {
            Page page = MakePage<snapshot::TitleOf, NoKnob>(0, {{snapshot::kCards, snapshot::DrawCards, SnapshotCardsKey, 0},
                                                                {snapshot::kShared, snapshot::DrawShared, SnapshotSharedKey, 0}});
            page.widgets[page.count++] = {theme::KnobRect(0), DrawKnob<snapshot::KnobOf>, KnobKey<snapshot::KnobOf>, 0};
            return page;
        }(),
        MakePage<snapshot::TitleOf, snapshot::KnobOf>(1, {{snapshot::kList, snapshot::DrawList, SnapshotListKey, 0}}),
    };
    static const Page macroPages[2] = {
        MakePage<macro::TitleOf, macro::KnobOf>(0, {{macro::ColumnRect(0), macro::DrawColumn, MacroColumnKey, 0},
                                                    {macro::ColumnRect(1), macro::DrawColumn, MacroColumnKey, 1},
                                                    {macro::ColumnRect(2), macro::DrawColumn, MacroColumnKey, 2},
                                                    {macro::ColumnRect(3), macro::DrawColumn, MacroColumnKey, 3}}),
        MakePage<macro::TitleOf, macro::KnobOf>(1, {{macro::TargetRect(0), macro::DrawTarget, MacroTargetKey, 0},
                                                    {macro::TargetRect(1), macro::DrawTarget, MacroTargetKey, 1},
                                                    {macro::TargetRect(2), macro::DrawTarget, MacroTargetKey, 2},
                                                    {macro::TargetRect(3), macro::DrawTarget, MacroTargetKey, 3},
                                                    {macro::kHelp, macro::DrawHelp, FixedKey, 0}}),
    };
    static const Page stepPages[2] = {
        MakePage<step::TitleOf, step::KnobOf>(0, {{step::kStrip, step::DrawStrip, StepStripKey, 0},
                                                  {step::kNote, step::DrawNote, StepNoteKey, 0},
                                                  {step::kLength, step::DrawLength, StepLengthKey, 0}}),
        MakePage<step::TitleOf, step::KnobOf>(1, {{step::kHead, step::DrawHead, FixedKey, 0},
                                                  {step::LockRect(0), step::DrawLock, StepLockKey, 0},
                                                  {step::LockRect(1), step::DrawLock, StepLockKey, 1},
                                                  {step::LockRect(2), step::DrawLock, StepLockKey, 2},
                                                  {step::LockRect(3), step::DrawLock, StepLockKey, 3}}),
    };
    static const Page songPages[2] = {
        MakePage<song::TitleOf, song::KnobOf>(0, {{song::kScenes, song::DrawScenes, SongKey, 0}}),
        MakePage<song::TitleOf, song::KnobOf>(1, {{song::kTracks, song::DrawTracks, SceneTracksKey, 0}}),
    };
    static const Page mutePages[2] = {
        MakePage<mute::TitleOf, NoKnob>(0, {{mute::TileRect(0), mute::DrawTile, MuteTileKey, 0},
                                            {mute::TileRect(1), mute::DrawTile, MuteTileKey, 1},
                                            {mute::TileRect(2), mute::DrawTile, MuteTileKey, 2},
                                            {mute::TileRect(3), mute::DrawTile, MuteTileKey, 3},
                                            {mute::TileRect(4), mute::DrawTile, MuteTileKey, 4},
                                            {mute::TileRect(5), mute::DrawTile, MuteTileKey, 5},
                                            {mute::TileRect(6), mute::DrawTile, MuteTileKey, 6},
                                            {mute::TileRect(7), mute::DrawTile, MuteTileKey, 7}}),
        MakePage<mute::TitleOf, NoKnob>(1, {{mute::kWaiting, mute::DrawWaiting, MuteWaitingKey, 0},
                                            {mute::kHints, mute::DrawHints, MuteHintsKey, 0}}),
    };
    static const Page copyPages[2] = {
        MakePage<copy::TitleOf, NoKnob>(0, {{copy::kFrom, copy::DrawFrom, CopyKey, 0}}),
        MakePage<copy::TitleOf, NoKnob>(1, {{copy::kPads, copy::DrawPads, CopyKey, 0},
                                            {copy::kGroups, copy::DrawGroups, CopyKey, 0},
                                            {copy::kHints, copy::DrawHints, CopyKey, 0}}),
    };
    static const Page enginePages[2] = {
        [] {
            Page page = MakePage<engines::TitleOf, NoKnob>(0, {{engines::kHints, engines::DrawHints, EngineHintsKey, 0}});
            for (int i = 0; i < kNumEngines; ++i)
                page.widgets[page.count++] = {engines::TileRect(i), engines::DrawTile, EngineTileKey, i};
            return page;
        }(),
        MakePage<engines::TitleOf, engines::KnobOf>(1, {{pad::kPads, pad::DrawPads, PadsKey, 0}}),
    };
    static const Page learnPages[2] = {
        MakePage<learn::TitleOf, NoKnob>(0, {{learn::kList, learn::DrawList, LearnListKey, 0}}),
        MakePage<learn::TitleOf, NoKnob>(1, {{learn::kAbout, learn::DrawAbout, LearnListKey, 0}}),
    };
    static const Page erasePages[2] = {
        MakePage<erase::TitleOf, erase::KnobOf>(0, {{erase::kPicture, erase::DrawSteps, EraseKey, 0}}),
        MakePage<erase::TitleOf, erase::KnobOf>(1, {{erase::kPicture, erase::DrawPads, EraseKey, 0}}),
    };
    static const Page automationPages[2] = {
        MakePage<automation::TitleOf, automation::KnobOf>(0, {{automation::kGraph, automation::DrawGraph, AutomationKey, 0}}),
        MakePage<automation::TitleOf, NoKnob>(1, {{automation::kList, automation::DrawList, AutomationKey, 1}}),
    };
    static const Page shiftPages[2] = {
        MakePage<shift::TitleOf, BelowKnob>(0, {{shift::kList, shift::DrawButtons, ShiftButtonsKey, 0}}),
        MakePage<shift::TitleOf, BelowKnob>(1, {{shift::kList, shift::DrawPads, ShiftPadsKey, 0}}),
    };
    static const Page settingsPages[2] = {
        MakePage<settings::TitleOf, settings::KnobOf>(0, {{settings::kList, settings::DrawList, SettingsListKey, 0}}),
        MakePage<settings::TitleOf, settings::KnobOf>(1, {{settings::CardRect(0), settings::DrawCard, SettingsCardKey, 0},
                                                          {settings::CardRect(1), settings::DrawCard, SettingsCardKey, 1},
                                                          {settings::CardRect(2), settings::DrawCard, SettingsCardKey, 2},
                                                          {settings::CardRect(3), settings::DrawCard, SettingsCardKey, 3}}),
    };
    static const Page messagePages[2] = {
        {{{kFullScreen, message::Draw, FixedKey, 0}}, 1},
        {{{kFullScreen, message::Draw, FixedKey, 1}}, 1},
    };
    static const Page goodbyePages[2] = {
        {{{kFullScreen, message::DrawGoodbye, GoodbyeKey, 0}}, 1},
        {{{kFullScreen, message::DrawGoodbye, FixedKey, 1}}, 1},
    };
    static const Page performPage = [] {
        Page page = MakePage<perform::TitleOf, NoKnob>(1, {{perform::kAmount, perform::DrawAmount, PerformAmountKey, 0}});
        for (int i = 0; i < kThrowPads; ++i)
            page.widgets[page.count++] = {perform::PadRect(i), perform::DrawPad, PerformPadKey, i};
        return page;
    }();

    if (state.overlay == Overlay::NoCard) return messagePages[screen];
    if (state.overlay == Overlay::Goodbye) return goodbyePages[screen];
    // While a button is held, its page is over everything.
    if (state.overlay == Overlay::Copy) return copyPages[screen];
    if (state.overlay == Overlay::Erase) return erasePages[screen];
    if (state.overlay == Overlay::Mute || state.overlay == Overlay::Solo) return mutePages[screen];
    if (state.perform && screen == 1) return performPage;
    if (state.shiftPage) return shiftPages[screen];
    switch (state.overlay) {
        case Overlay::None: break;
        case Overlay::Pad: return padPages[screen];
        case Overlay::Transport: return transportPages[screen];
        case Overlay::Pattern: return patternPages[screen];
        case Overlay::Browser: return browserPages[screen];
        case Overlay::Export:
        case Overlay::File: return filePages[screen];
        case Overlay::Macro: return macroPages[screen];
        case Overlay::Step: return stepPages[screen];
        case Overlay::Song: return songPages[screen];
        case Overlay::Versions: return versionPages[screen];
        case Overlay::Name: return namePages[screen];
        case Overlay::Mute:
        case Overlay::Solo:
        case Overlay::Copy:
        case Overlay::Erase: break;  // above
        case Overlay::Snapshot: return snapshotPages[screen];
        case Overlay::Automation: return automationPages[screen];
        case Overlay::Missing: return missingPages[screen];
        case Overlay::Settings: return settingsPages[screen];
        case Overlay::NoCard:
        case Overlay::Goodbye: break;  // above
        case Overlay::Arpeggio: return arpPages[screen];
        case Overlay::Recording: return recordingPages[screen];
        case Overlay::Sampling: return samplingPages[screen];
        case Overlay::Engines: return enginePages[screen];
        case Overlay::Learn: return learnPages[screen];
        case Overlay::StripEffects: return stripPages[screen];
    }
    if (state.view == View::Sound) return state.tracksShown && screen == 1 ? tracksPage : soundPages[screen];
    if (state.view == View::Seq) return screen == 1 && seq::ChoosesDrum(state) ? drumsPage : seqPages[screen];
    if (state.view == View::Sampler) return samplerPages[screen];
    return mixPages[screen == 1 && state.fxPage == mix::kReturnsPage ? 2 : screen];
}

KnobFn KnobsOf(const UiState& state) {
    switch (state.overlay) {
        case Overlay::None: break;
        case Overlay::Pad: return pad::KnobOf;
        case Overlay::Transport: return transport::KnobOf;
        case Overlay::Pattern: return pat::KnobOf;
        case Overlay::Browser: return browser::KnobOf;
        case Overlay::Export:
        case Overlay::File: return file::KnobOf;
        case Overlay::Macro: return macro::KnobOf;
        case Overlay::Step: return step::KnobOf;
        case Overlay::Song: return song::KnobOf;
        case Overlay::Versions: return versions::KnobOf;
        case Overlay::Name: return naming::KnobOf;
        case Overlay::Mute:
        case Overlay::Solo:
        case Overlay::Copy: return NoKnob;
        case Overlay::Erase: return erase::KnobOf;
        case Overlay::Snapshot: return snapshot::KnobOf;
        case Overlay::Automation: return automation::KnobOf;
        case Overlay::Missing: return missing::KnobOf;
        case Overlay::Settings: return settings::KnobOf;
        case Overlay::NoCard:
        case Overlay::Goodbye: return NoKnob;
        case Overlay::Arpeggio: return arp::KnobOf;
        case Overlay::Recording: return recording::KnobOf;
        case Overlay::Sampling: return sampling::KnobOf;
        case Overlay::Engines: return engines::KnobOf;
        case Overlay::Learn: return NoKnob;
        case Overlay::StripEffects: return strip::KnobOf;
    }
    return state.view == View::Seq ? seq::KnobOf : state.view == View::Mix ? mix::KnobOf : sound::KnobOf;
}

}  // namespace

theme::Knob Ui::KnobOf(const UiState& state, int slot) { return KnobsOf(state)(state, slot); }

Ui::Ui()
    : now_{Framebuffer(kScreenW, kScreenH), Framebuffer(kScreenW, kScreenH)},
      sent_{Framebuffer(kScreenW, kScreenH), Framebuffer(kScreenW, kScreenH)} {}

void Ui::Invalidate() {
    sentValid_ = false;
    shownView_ = -1;
}

bool Ui::Render(const UiState& state, Mk3Backend& panel, FrameStats* stats) {
    const int card = learn::CardScreen(state);
    const bool newView = int(state.view) != shownView_ || state.overlay != shownOverlay_ ||
                         state.fxPage != shownFxPage_ || state.perform != shownPerform_ ||
                         state.shiftPage != shownShift_ || state.tracksShown != shownTracks_ || card != shownCard_;  // what was under it comes back
    shownView_ = int(state.view);
    shownOverlay_ = state.overlay;
    shownFxPage_ = state.fxPage;
    shownPerform_ = state.perform;
    shownShift_ = state.shiftPage;
    shownTracks_ = state.tracksShown;
    shownCard_ = card;

    for (int screen = 0; screen < 2; ++screen) {
        Framebuffer &now = now_[screen], &sent = sent_[screen];
        const Page& page = PageFor(state, screen);
        DirtyRects dirty;
        Rect drawn[kMaxWidgets + 1];
        int drawnCount = 0;
        bool covered = newView;  // something under the card was drawn

        if (newView) {
            now.ResetClip();
            now.Fill(kFullScreen, theme::kBlack);
        }
        for (int i = 0; i < page.count; ++i) {
            const Widget& w = page.widgets[i];
            const uint64_t key = w.key(state, w.index);
            if (!newView && key == keys_[screen][i]) continue;
            keys_[screen][i] = key;
            now.SetClip(w.area);
            w.draw(now, state, w.index);
            drawn[drawnCount++] = w.area;
            covered = covered || !Intersect(w.area, learn::kCard).Empty();
        }
        // The card of a lesson lies on top. What it covers is only compared after it is there again.
        if (screen == card) {
            const uint64_t key = learn::CardKey(state);
            if (covered || key != cardKey_) {
                cardKey_ = key;
                now.SetClip(learn::kCard);
                learn::DrawCard(now, state);
                drawn[drawnCount++] = learn::kCard;
            }
        }
        if (!newView && sentValid_)
            for (int i = 0; i < drawnCount; ++i) dirty.Add(ChangedArea(now, sent, drawn[i]));
        if (!sentValid_)
            dirty.Add(kFullScreen);
        else if (newView)
            dirty.Add(ChangedArea(now, sent, kFullScreen));

        for (int i = 0; i < dirty.Count(); ++i) {
            const Rect r = dirty[i];
            if (!panel.Blit(screen, r, now.Row(r.y) + r.x, kScreenW)) {
                sentValid_ = false;
                shownView_ = -1;
                return false;
            }
            for (int y = r.y; y < r.y + r.h; ++y)
                std::memcpy(sent.Row(y) + r.x, now.Row(y) + r.x, size_t(r.w) * 2);
            if (stats) {
                ++stats->rects;
                stats->bytes += r.Area() * 2;
            }
        }
    }
    sentValid_ = true;
    return true;
}

}  // namespace monad
