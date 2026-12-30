// Dirty rects: after thousands of random changes the controller must show exactly
// what a full redraw would show. With a folder argument it also writes pictures of SOUND.
#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <string>
#include <thread>

#include "app/Lessons.h"
#include "check.h"
#include "ui/LearnView.h"
#include "hal/Mk3Backend.h"
#include "ui/MissingView.h"
#include "ui/SeqView.h"
#include "ui/SongView.h"
#include "ui/SoundView.h"
#include "ui/Ui.h"

using namespace monad;

struct FakePanel final : Mk3Backend {
    Framebuffer screens[2] = {{kScreenW, kScreenH}, {kScreenW, kScreenH}};
    bool fail = false;

    bool ReadInput(InputEvent&, int) override { return false; }
    void ShowPanel(const PanelState&) override {}
    bool Blit(int screen, const Rect& r, const uint16_t* pixels, int stride) override {
        CHECK(!r.Empty() && r.x >= 0 && r.y >= 0 && r.x + r.w <= kScreenW && r.y + r.h <= kScreenH);
        CHECK(r.x % 4 == 0 && r.w % 4 == 0 && r.y % 2 == 0 && r.h % 2 == 0,
              "the MK3 requires 4x2-aligned rectangles");
        if (fail) return false;
        for (int y = 0; y < r.h; ++y) std::memcpy(screens[screen].Row(r.y + y) + r.x, pixels + y * stride, size_t(r.w) * 2);
        return true;
    }
};

static bool Same(const Framebuffer& a, const Framebuffer& b) {
    return std::memcmp(a.Row(0), b.Row(0), size_t(kScreenW) * kScreenH * 2) == 0;
}

static void WritePpm(const std::string& path, const Framebuffer& fb) {
    FILE* f = std::fopen(path.c_str(), "wb");
    CHECK(f);
    std::fprintf(f, "P6 %d %d 255\n", fb.Width(), fb.Height());
    for (int y = 0; y < fb.Height(); ++y)
        for (int x = 0; x < fb.Width(); ++x) {
            const int p = fb.Row(y)[x];
            const unsigned char rgb[3] = {(unsigned char)((p >> 11) * 255 / 31), (unsigned char)((p >> 5 & 63) * 255 / 63),
                                          (unsigned char)((p & 31) * 255 / 31)};
            std::fwrite(rgb, 1, 3, f);
        }
    std::fclose(f);
}

// Each thread of TestRandom has its own.
static thread_local AudioSnapshot g_audio;
static thread_local PatternState g_pattern;
static thread_local SamplerState g_sampler;
static thread_local SamplingState g_sampling;

static UiState Default(int track) {
    UiState s;
    s.track = track;
    for (int p = 0; p < kNumParams; ++p) s.params[p] = DefaultParam(track, p);
    for (float& v : s.level) v = kDefaultLevel;
    for (float& v : s.pan) v = kDefaultPan;
    for (int i = 0; i < kNumFxParams; ++i) s.fx[i] = DefaultFxParam(i);
    InitDefaultPatterns(g_pattern);
    s.pattern = &g_pattern;
    s.audio = &g_audio;
    s.sampler = &g_sampler;
    s.sampling = &g_sampling;
    return s;
}

// One value at a time, because the others would hide that a key lacks it.
// One value at a time, as below.
template <typename Random>
static void ChangeName(Random& random) {
    NameState& n = g_sampler.naming;
    switch (random(11)) {
        case 0: StartName(n, random(2) ? "Night Bus" : "A very long name from a PC, WWWWWWWWWWWWWWWWWWWW", "x"); break;
        case 1: TapName(n, random(16), random(2) == 1); break;
        case 2: TurnLetter(n, random(11) - 5); break;
        case 3: MovePlace(n, random(9) - 4); break;
        case 4: SetLower(n, random(2) == 1); break;
        case 5: AddSpace(n); break;
        case 6: EraseChosen(n); break;
        case 7: std::snprintf(n.of, sizeof n.of, "PROJECT_%d", random(100)); break;
        case 8: std::snprintf(n.message, sizeof n.message, random(2) ? "ERROR %d" : "", random(100)); break;
        case 9: n.busy = !n.busy; break;
        default: StartName(n, "", "this project"); break;
    }
}

template <typename Random>
static void ChangeVersions(Random& random) {
    VersionState& v = g_sampler.versions;
    VersionState::Row& row = v.rows[random(kVersionRows)];
    char* const text = random(4) == 0 ? v.song : v.tracks[random(kNumTracks)];
    switch (random(8)) {
        case 0: std::snprintf(v.name, sizeof v.name, "PROJECT_%d.monad", random(100)); break;
        case 1: v.unsaved = !v.unsaved; break;
        case 2: v.count = random(kVersionRows + 1); break;
        case 3: v.selected = random(kVersionRows); break;
        case 4: row.ago = uint8_t(random(kVersionRows)); break;
        case 5: row.good = !row.good; break;
        case 6: row.bpm = 60.0f + float(random(141)); break;
        default: std::snprintf(text, sizeof v.song, random(3) ? "%d other patterns" : "", random(100)); break;
    }
}

// The page for missing files, and the knob on the FILE page that leads back to it.
template <typename Random>
static void ChangeMissing(Random& random) {
    MissingState& m = g_sampler.missing;
    MissingState::File& file = m.files[random(kMissingFiles)];
    FileRow& row = m.choices[random(kSimilarFiles)];
    switch (random(16)) {
        case 0: m.count = random(kMissingFiles + 1); break;
        case 1: m.selected = random(kMissingFiles); break;
        case 2: std::snprintf(file.name, sizeof file.name, "breaks/amen_%d.wav", random(100)); break;
        case 3: file.bytes = uint32_t(random(30000) * 100); break;
        case 4: file.tracks = uint8_t(random(256)); break;
        case 5: file.changed = !file.changed; break;
        case 6: file.failed = !file.failed; break;
        case 7: m.choiceCount = random(kSimilarFiles + 1); break;
        case 8: m.choice = random(kSimilarFiles + 1); break;
        case 9: std::snprintf(row.name, sizeof row.name, "old/take_%d.wav", random(100)); break;
        case 10: row.bytes = uint32_t(random(30000) * 100); break;
        case 11: m.listRead = !m.listRead; break;
        case 12: m.loading = !m.loading; break;
        case 13: std::snprintf(m.message, sizeof m.message, random(2) ? "ERROR %d" : "", random(100)); break;
        case 14: g_sampler.browser.autoPreview = !g_sampler.browser.autoPreview; break;
        default:
            g_sampler.browser.preview = BrowserState::Preview(random(3));
            std::snprintf(g_sampler.browser.message, sizeof g_sampler.browser.message, "NO %d", random(10));
            g_sampler.project.missing = uint8_t(random(2) ? 0 : random(256));
            break;
    }
}

// The knobs of the Snapshot page, then and now. One at a time, like above.
template <typename Random>
static void ChangeSnapshot(UiState& s, Random& random) {
    KnobState& k = random(3) == 0 ? s.stored : s.knobs;
    const int t = random(3) == 0 ? random(kNumTracks) : s.track;
    const float v = float(random(101)) * 0.01f;
    switch (random(8)) {
        case 0:
        case 1: k.knobs[t][random(kNumLockSlots)] = v; break;
        case 2: k.engine[t] = EngineId(random(kNumEngines)); break;
        case 3: k.pump[t] = v; break;
        case 4: k.fx[random(kNumFxParams)] = v; break;
        case 5: k.macros[random(kNumMacros)] = v; break;
        case 6: s.snapshotRow = random(40); break;
        default:
            if (random(4) == 0) s.knobs = s.stored;
            break;
    }
}

// stay: always this page. Otherwise each page is there too rarely to find everything.
// One thing at a time, so that a key which lacks it is found.
template <typename Random>
static void ChangeRecording(Random& random, UiState& s) {
    DeviceSettings& d = s.device.settings;
    switch (random(9)) {
        case 0: s.click = uint8_t(random(3)); break;
        case 1: d.clickLevel = random(101); break;
        case 2: d.countIn = random(3); break;
        case 3: s.recReplaces = !s.recReplaces; break;
        case 4: d.noteLength = random(kMaxGate + 1); break;
        case 5: s.rec = !s.rec; break;
        case 6: g_pattern.tracks[s.track].tight = uint8_t(random(101)); break;
        case 7: g_pattern.tracks[s.track].overlap = random(2) == 1; break;
        default:
            g_audio.beatsToGo = uint8_t(random(2) ? 0 : random(9));
            ++g_audio.sequence;
            break;
    }
}

template <typename Random>
static void ChangeSampling(Random& random) {
    SamplingState& r = g_sampling;
    switch (random(16)) {
        case 0: r.source = RecordSource(random(int(RecordSource::Count))); break;
        case 1: r.start = RecordStart(random(int(RecordStart::Count))); break;
        case 2: r.gain = int8_t(random(kMaxRecordGain + 1)); break;
        case 3: r.level = int8_t(kQuietestStart + random(kLoudestStart - kQuietestStart + 1)); break;
        case 4: r.length = uint8_t(random(kTakeLengths)); break;
        case 5: r.track = uint8_t(random(kNumTracks)); break;
        case 6: r.slices = uint8_t(1 + random(16)); break;
        case 7: r.mono = !r.mono; break;
        case 8: r.take = SamplingState::Take(random(5)); break;
        case 9: r.inputFailed = !r.inputFailed; break;
        case 10: r.frames = uint32_t(random(30000)) * 48u; break;
        case 11: r.room = random(4) ? uint32_t(random(30000)) * 48u : 0; break;
        case 12: r.peak[random(2)] = uint8_t(random(101)); break;
        case 13: std::snprintf(r.message, sizeof r.message, "%s", random(2) ? "SAVED, TRACK 5" : ""); break;
        case 14: r.poolUsed = uint32_t(random(29)) << 20, r.poolLimit = 28u << 20; break;
        default:
            r.columns = random(kOverviewColumns + 1);
            for (SampleOverview* o : {&r.live, &r.taken}) {
                const int c = random(kOverviewColumns);
                o->low[c] = int8_t(-random(128)), o->high[c] = int8_t(random(128));
            }
            break;
    }
}

// Any lesson at any step, with any control blinking.
template <typename Random>
static void ChangeLearn(UiState& s, const Random& random, bool lesson) {
    LearnState& l = s.learn;
    l.lessons = kLessonInfo;
    const auto button = [&] { return Button(random(int(Button::Last) + 1)); };
    switch (random(9)) {
        case 0: l.phase = !lesson ? LearnState::Phase::Choose : random(4) ? LearnState::Phase::Do : LearnState::Phase(random(4)); break;
        case 1: l.lesson = uint8_t(random(kNumLessons)); break;
        case 2: l.finished = uint16_t(random(1 << kNumLessons)), l.after = random(2) == 1, l.songKept = random(2) == 1; break;
        case 3: l.steps = uint8_t(5 + random(9)), l.step = uint8_t(random(l.steps)); break;
        case 4:
        case 5:
            l.target = {LearnTarget::Kind(random(10)), button(), uint16_t(1 << random(16)), uint8_t(random(8)), int8_t(random(3) - 1)};
            // The keys of the screens blink there too.
            if (random(2) == 0) l.target.button = Button(int(Button::Action1) + random(4));
            if (random(4) == 0) l.target.button = Button(random(4));
            break;
        case 6: {
            const std::vector<LearnStep>& steps = LessonAt(l.lesson).steps;
            const LearnStep& step = steps[size_t(random(int(steps.size())))];
            l.say = step.say, l.why = step.why;
            break;
        }
        case 7: l.held = int8_t(random(2) ? int(button()) : -1), l.keys = random(2) == 1, l.showing = random(3) == 0, l.left = random(3) == 0; break;
        case 8: s.learnBlink = !s.learnBlink; break;
    }
}

static void TestRandom(unsigned seed, Overlay stay, bool shiftPage, bool lesson) {
    const unsigned first = seed;
    const auto random = [&](int n) { return int((seed = seed * 1103515245u + 12345u) >> 16 & 0x7FFF) % n; };
    auto ui = std::make_unique<Ui>();
    auto panel = std::make_unique<FakePanel>();
    UiState s = Default(0);
    s.overlay = stay;
    int change = -1;
    for (int i = 0; i < 1500; ++i) {
        // The Shift page, over whatever the rest changes. Now and then it goes, to see that nothing of it stays.
        if (shiftPage && random(8) == 0) {
            s.shiftPage = random(4) != 0;
            s.shiftHeld = s.shiftPage;
            if (random(3) == 0) s.overlay = Overlay(random(int(Overlay::Erase) + 1));
            s.octave = random(8);
            s.lockActive = random(2) == 0;
            g_sampler.browser.count = random(2);
        }
        for (int changes = random(4); changes > 0; --changes) {
            if (stay == Overlay::Versions && random(3) == 0) ChangeVersions(random);
            if (stay == Overlay::Snapshot && random(2) == 0) ChangeSnapshot(s, random);
            if (stay == Overlay::Name && random(3) == 0) ChangeName(random);
            if (stay == Overlay::Missing && random(3) == 0) ChangeMissing(random);
            if ((stay == Overlay::Learn || lesson) && random(2) == 0) ChangeLearn(s, random, lesson);
            if (stay == Overlay::Sampling && random(2) == 0) ChangeSampling(random);
            if (stay == Overlay::Recording && random(3) == 0) ChangeRecording(random, s);
            if (stay == Overlay::None && random(20) == 0) ChangeMissing(random);
            if (stay == Overlay::Automation && random(3) == 0) {  // one lock, on a page that may be shown
                SeqStep& st = g_pattern.tracks[s.track].steps[s.seqPage * kPageSteps + random(kPageSteps)];
                const int slot = random(kNumLockSlots);
                if (random(3) == 0)
                    ClearLock(st, slot);
                else
                    SetLock(st, slot, float(random(256)) / 255.0f);
            }
            switch (change = random(64)) {
                case 0: s.track = random(8); g_audio.scopeTrack = uint8_t(s.track); ++g_audio.sequence; break;
                case 1: s.muted = !s.muted; break;
                case 2:
                    if (random(4) == 0) s.view = View(random(4));
                    s.tracksShown = random(3) == 0;
                    break;
                case 3:
                    s.touchedEncoder = random(9) - 1;
                    s.padsHeld = uint16_t(random(3) == 0 ? 1 << random(16) : 0);
                    s.bank.noteUndoCount = uint8_t(random(2)), s.bank.noteRedoCount = uint8_t(random(2));
                    s.device.turning = random(3) == 0 ? 4 + random(2) : -1;
                    break;
                case 4: g_audio.activeVoices = uint8_t(random(256)); ++g_audio.sequence; break;
                case 5: s.engine = EngineId(random(kNumEngines)); break;
                case 6:
                case 7:
                    ++g_audio.sequence;
                    for (int p = 0; p < kScopePoints; ++p)
                        g_audio.scope[p] = std::sin(float(p) * float(random(9)) * 0.02f) * float(random(100)) * 0.01f;
                    break;
                case 8:
                    g_audio.seqPlaying = random(2) == 1;
                    g_audio.seqStep = uint32_t(random(64));
                    g_audio.trackShift[random(kNumTracks)] = int8_t(random(3) ? 0 : random(127) - 63);
                    ++g_audio.sequence;
                    break;
                case 9:
                    s.selectedStep = random(kSeqSteps);
                    s.newNote = random(4) - 1 + random(2) * 36;
                    s.pickedNote = int8_t(random(kStepNotes + 1) - 1);
                    s.seqPage = random(kSeqSteps / kPageSteps);
                    break;
                case 10: {
                    const bool shown = random(2) == 1;  // the one that the Step page is about
                    SeqTrackPattern& trk = g_pattern.tracks[shown ? s.track : random(kNumTracks)];
                    SeqStep& st = trk.steps[shown ? s.selectedStep : random(kSeqSteps)];
                    const SeqStep before = st;
                    st.active = !st.active;
                    st.velocity = uint8_t(1 + random(127));
                    st.prob = uint8_t(random(3) ? 100 : random(101));
                    st.gate = uint16_t(1 + random(random(2) ? kGateUnits : kMaxGate));
                    st.note = uint8_t(36 + random(36));
                    st.offset = int16_t(random(2 * kMaxOffset + 1) - kMaxOffset);
                    st.extra = uint8_t(random(kStepNotes));
                    for (StepNote& more : st.more) {
                        more.note = uint8_t(36 + random(36)), more.velocity = uint8_t(1 + random(127));
                        more.gate = uint16_t(1 + random(kMaxGate));
                        more.offset = int16_t(random(2 * kMaxOffset + 1) - kMaxOffset);
                    }
                    st.condB = uint8_t(1 + random(4));
                    st.condA = uint8_t(1 + random(st.condB));
                    st.ratchet = uint8_t(1 + random(4));
                    st.trick = StepTrick(random(int(StepTrick::Count)));
                    ClearLocks(st);
                    for (int l = random(2) * random(kStepLocks + 1); l > 0; --l)
                        SetLock(st, random(kNumLockSlots), float(random(256)) / 255.0f);
                    if (random(4) == 0) break;
                    // Only one of these, because the others would hide that a key lacks it.
                    const SeqStep all = st;
                    st = before;
                    switch (random(12)) {
                        case 8: st.offset = all.offset; break;
                        case 9: st.extra = all.extra; break;
                        case 10: st.more[random(kStepNotes - 1)] = all.more[random(kStepNotes - 1)]; break;
                        case 7: st.trick = all.trick; break;
                        case 0: st.active = all.active; break;
                        case 1: st.velocity = all.velocity; break;
                        case 2: st.prob = all.prob; break;
                        case 3: st.gate = all.gate; break;
                        case 4: st.note = all.note; break;
                        case 5: st.condA = all.condA, st.condB = all.condB; break;
                        case 6: st.ratchet = all.ratchet; break;
                        default: std::copy(all.locks, all.locks + kStepLocks, st.locks); break;
                    }
                    break;
                }
                case 11: {
                    SeqTrackPattern& trk = g_pattern.tracks[random(kNumTracks)];
                    if (random(3) == 0) {  // alone, so that a key that lacks them is found
                        trk.tight = uint8_t(random(101));
                        break;
                    }
                    if (random(3) == 0) {
                        trk.overlap = !trk.overlap;
                        break;
                    }
                    trk.length = uint8_t(1 + random(kSeqSteps));
                    trk.euclidK = uint8_t(random(trk.length + 1));
                    trk.euclidRotate = uint8_t(random(kSeqSteps));
                    ApplyEuclidean(trk);
                    break;
                }
                case 12:
                    g_pattern.bpm = 60.0f + float(random(141));
                    g_pattern.swing = float(random(76)) * 0.01f;
                    g_pattern.playing = random(2) == 1;
                    break;
                case 13:
                    if (random(3) == 0 && stay == Overlay::None) s.overlay = Overlay(random(kNumOverlays));
                    break;
                case 14:
                    s.padMode = PadMode(random(4));
                    s.octave = random(8);
                    break;
                case 15:
                    s.fixedVel = !s.fixedVel;
                    s.fixedVelocity = 0.1f + float(random(91)) * 0.01f;
                    s.padSensitivity = float(random(101)) * 0.01f;
                    break;
                case 16:
                    s.brain.root = uint8_t(random(12));
                    s.brain.scale = ScaleId(random(int(ScaleId::Count)));
                    s.brain.chord = ChordType(random(int(ChordType::Count)));
                    s.brain.followMask = uint8_t(random(256));
                    s.brain.on = random(2) == 1;
                    if (random(2) == 0) s.brain.leading = !s.brain.leading;
                    break;
                case 60:
                    if (random(2) == 0)
                        s.brain.degree = uint8_t(random(12));
                    else
                        s.brain.cue = int8_t(random(13) - 1);
                    break;
                case 61:
                    s.noteRepeat = random(3) != 0;
                    s.arp.on = random(3) != 0;
                    break;
                case 62:
                    switch (random(5)) {
                        case 0: s.arp.order = ArpOrder(random(int(ArpOrder::Count))); break;
                        case 1: s.arp.octaves = uint8_t(1 + random(kMaxArpOctaves)); break;
                        case 2: s.arp.hold = !s.arp.hold; break;
                        case 3: s.arp.strumMs = uint8_t(random(kMaxStrumMs + 1)); break;
                        default: s.arp.strumDown = !s.arp.strumDown; break;
                    }
                    break;
                case 17:
                    s.rec = !s.rec;
                    s.follow = !s.follow;
                    s.noteRepeat = !s.noteRepeat;
                    break;
                case 18:
                    s.repeatRate = RepeatRate(random(int(RepeatRate::Count)));
                    s.repeatGate = 0.1f + float(random(86)) * 0.01f;
                    s.repeatVel = 0.1f + float(random(91)) * 0.01f;
                    break;
                case 19:
                    s.stripMode = StripMode(random(int(StripMode::Count)));
                    s.stripPos = random(3) == 0 ? -1.0f : float(random(101)) * 0.01f;
                    break;
                case 20:
                    s.masterVolume = float(random(101)) * 0.01f;
                    s.transportFocus = uint8_t(random(4));
                    break;
                case 21:
                    s.lockActive = !s.lockActive;
                    s.eventsMode = !s.eventsMode;
                    s.stepHeld = random(3) == 0;
                    s.stepCopied = random(2) == 1;
                    s.dupHeld = !s.dupHeld;
                    s.shiftHeld = random(3) == 0;
                    s.asked = random(2) ? Action::None : Action(random(int(Action::Count)));
                    s.notice = Notice(random(int(Notice::SongNow) + 1));
                    s.noticeScene = random(kNumScenes);
                    s.automation = random(2) == 1;
                    s.stepFull = random(4) == 0;
                    break;
                case 22: {
                    const int t = random(kNumTracks);
                    s.bank.undoCount = uint8_t(random(2)), s.bank.redoCount = uint8_t(random(2));
                    s.bank.soundUndoCount = uint8_t(random(2)), s.bank.soundRedoCount = uint8_t(random(2));
                    s.bank.activePat[t] = uint8_t(random(kPatternSlots));
                    s.bank.queuedPat[t] = random(3) == 0 ? int8_t(-1) : int8_t(random(kPatternSlots));
                    s.bank.filledMask[t] = uint8_t(random(16));
                    const int slot = random(kPatternSlots);
                    s.bank.pages[t][slot] = uint8_t(1 + random(4));
                    s.bank.stepMask[t][slot] = uint64_t(random(32768)) << random(50) | uint64_t(random(256));
                    break;
                }
                case 23: {
                    const PatternBankSummary before = s.bank;
                    s.bank.sceneStartStep = uint32_t(random(80));
                    s.bank.activeScene = uint8_t(random(kNumScenes));
                    s.bank.queuedScene = random(3) == 0 ? int8_t(-1) : int8_t(random(kNumScenes));
                    s.bank.quantize = QuantizeMode(random(int(QuantizeMode::Count)));
                    s.bank.songChain = !s.bank.songChain;
                    s.bank.dupTarget = uint8_t(random(kPatternSlots));
                    s.bank.weave = WeaveMode(random(int(WeaveMode::Count)));
                    s.bank.mutateAmount = float(random(101)) * 0.01f;
                    s.bank.undoCount = uint8_t(random(2) * random(17));
                    s.bank.redoCount = uint8_t(random(2) * random(17));
                    s.bank.sceneFilledMask = uint8_t(random(256));
                    s.bank.sceneInSong = uint8_t(random(256));
                    s.bank.editScene = uint8_t(random(kNumScenes));
                    for (int i = 0; i < kNumScenes; ++i) {
                        s.bank.sceneMuted[i] = uint8_t(random(256));
                        s.bank.sceneBars[i] = uint8_t(1 + random(255));
                        for (uint8_t& slot : s.bank.scenePattern[i]) slot = uint8_t(random(kPatternSlots));
                    }
                    if (random(3) == 0) break;
                    // Only one of these, because the others would hide that a key lacks it.
                    const PatternBankSummary all = s.bank;
                    s.bank = before;
                    switch (random(9)) {
                        case 0: s.bank.sceneStartStep = all.sceneStartStep; break;
                        case 1: s.bank.activeScene = all.activeScene; break;
                        case 2: s.bank.queuedScene = all.queuedScene; break;
                        case 3: s.bank.songChain = all.songChain; break;
                        case 4: s.bank.sceneFilledMask = all.sceneFilledMask; break;
                        case 5: s.bank.sceneInSong = all.sceneInSong; break;
                        case 6: s.bank.editScene = all.editScene; break;
                        case 7: std::copy(all.sceneMuted, all.sceneMuted + kNumScenes, s.bank.sceneMuted); break;
                        default: std::memcpy(s.bank.scenePattern, all.scenePattern, sizeof all.scenePattern); break;
                    }
                    break;
                }
                case 24:
                    g_sampler.frames = random(4) == 0 ? 0u : uint32_t(1 + random(30000) * (1 + random(300)));
                    g_sampler.channels = uint8_t(1 + random(2));
                    std::snprintf(g_sampler.name, sizeof g_sampler.name, "SAMPLE_%d.wav", random(1000));
                    for (int c = 0; c < kOverviewColumns; ++c) {
                        g_sampler.overview.high[c] = int8_t(random(128));
                        g_sampler.overview.low[c] = int8_t(-random(128));
                    }
                    break;
                case 25:
                    g_sampler.listRead = random(4) != 0;
                    g_sampler.folderFound = random(4) != 0;
                    g_sampler.rowCount = random(kFileRows + 1);
                    g_sampler.selectedRow = random(kFileRows);
                    for (SamplerState::Row& row : g_sampler.rows) {
                        std::snprintf(row.name, sizeof row.name, "FILE_%d.wav", random(1000));
                        row.bytes = uint32_t(random(30000)) * 1000u;
                    }
                    std::snprintf(g_sampler.folder, sizeof g_sampler.folder, "/mnt/sd/%d", random(100));
                    break;
                case 28: {
                    BrowserState& b = g_sampler.browser;
                    b.tab = uint8_t(random(BrowserState::kTabs));
                    b.filter = uint8_t(random(BrowserState::kFilters));
                    b.filled = uint32_t(random(1 << 16));
                    b.count = random(3) * random(100);
                    std::snprintf(b.bank, sizeof b.bank, "BANK_%d.syx", random(100));
                    std::snprintf(g_sampler.patch, sizeof g_sampler.patch, "PATCH %d", random(100));
                    std::snprintf(g_sampler.patternNote, sizeof g_sampler.patternNote, random(2) ? "SAVED %d" : "", random(10));
                    std::snprintf(g_sampler.soundName, sizeof g_sampler.soundName, random(2) ? "SOUND %d" : "", random(10));
                    g_sampler.soundKnown = random(2) == 1;
                    for (float& v : g_sampler.soundParams) v = random(2) ? DefaultFxParam(0) : float(random(101)) * 0.01f;
                    b.selected = random(300);
                    b.rowCount = random(kSoundRows + 1);
                    b.selectedRow = random(kSoundRows);
                    for (BrowserState::Row& row : b.rows) {
                        std::snprintf(row.name, sizeof row.name, "FILE_%d.sf2", random(1000));
                        row.bytes = uint32_t(random(30000)) * 1000u;
                        std::snprintf(row.note, sizeof row.note, random(2) ? "bass %d" : "", random(10));
                        row.mark = random(2) == 1;
                    }
                    b.loadKnobs = random(2) == 1;
                    std::snprintf(b.name, sizeof b.name, random(5) ? "SOUND %d" : "", random(100));
                    std::snprintf(b.about, sizeof b.about, "About sound %d.", random(100));
                    b.engine = uint8_t(random(kNumEngines));
                    for (auto& knob : b.knobs) std::snprintf(knob, sizeof knob, random(3) ? "K%d" : "", random(10));
                    for (auto& value : b.values) std::snprintf(value, sizeof value, "%d%%", random(100));
                    b.pending = random(2) == 1;
                    b.canUndo = random(2) == 1;
                    b.canSave = random(2) == 1;
                    b.locksWarn = random(4) == 0;
                    b.favourite = random(2) == 1;
                    b.canFavourite = random(2) == 1;
                    b.mine = random(2) == 1;
                    break;
                }
                case 30: {
                    ProjectState& p = g_sampler.project;
                    p.status = ProjectState::Status(random(18));
                    std::snprintf(p.message, sizeof p.message, "ERROR %d", random(10));
                    std::snprintf(p.name, sizeof p.name, random(3) ? "PROJECT_%d.monad" : "", random(100));
                    std::snprintf(p.folder, sizeof p.folder, "/mnt/sd/%d", random(100));
                    p.hasVersions = random(2) == 1;
                    p.listRead = random(4) != 0;
                    p.count = random(100), p.selected = random(100);
                    p.rowCount = random(kBrowserRows + 1), p.selectedRow = random(kBrowserRows);
                    for (FileRow& row : p.rows) {
                        std::snprintf(row.name, sizeof row.name, "PROJECT_%d.monad", random(1000));
                        row.bytes = uint32_t(random(30000));
                    }
                    for (ProjectState::Track& track : p.tracks) {
                        track.engine = EngineId(random(kNumEngines));
                        std::snprintf(track.file, sizeof track.file, "FILE_%d.wav", random(100));
                        track.load = ProjectState::Load(random(5));
                    }
                    break;
                }
                case 29: {
                    BrowserState& b = g_sampler.browser;
                    b.autoPreview = random(2) == 1;
                    b.mono = random(2) == 1;
                    b.level = float(random(101)) * 0.01f;
                    b.preview = BrowserState::Preview(random(3));
                    std::snprintf(b.message, sizeof b.message, "ERROR %d", random(10));
                    break;
                }
                case 27: {
                    FontPresets& font = g_sampler.font;
                    font.count = random(2) ? 0 : 1 + random(random(2) ? 5 : kMaxFontPresets);
                    for (int p = 0; p < font.count; ++p) {
                        font.entries[p].bank = uint16_t(p < 200 ? 0 : p / 100);
                        font.entries[p].number = uint16_t(random(128));
                        std::snprintf(font.entries[p].name, sizeof font.entries[p].name, "PRESET %d", random(10000));
                    }
                    break;
                }
                case 26:
                    g_sampler.poolLimit = 28u << 20;
                    g_sampler.poolUsed = uint32_t(random(29)) << 20;
                    g_sampler.status = SamplerState::Status(random(3));
                    g_sampler.loadTrack = uint8_t(random(8));
                    g_sampler.percent = uint8_t(random(101));
                    g_sampler.fileCount = random(300);
                    g_sampler.selectedFile = random(300);
                    std::snprintf(g_sampler.message, sizeof g_sampler.message, "ERROR %d", random(10));
                    break;
                case 36: s.mutedTracks = uint8_t(random(256)); s.soloTracks = random(2) ? 0 : uint8_t(random(256)); break;
                case 37: s.level[random(8)] = float(random(101)) * 0.01f; s.pan[random(8)] = float(random(101)) * 0.01f; break;
                case 39: s.sendB[random(8)] = float(random(101)) * 0.01f; if (random(3) == 0) s.fxPage = random(kNumFxPages); break;
                case 40:
                case 41: s.fx[random(kNumFxParams)] = float(random(101)) * 0.01f; break;
                case 51: {
                    DeviceState& d = s.device;
                    const DeviceState before = d;
                    d.page = DevicePage(random(int(DevicePage::Count)));
                    d.settings.periods = random(2) ? 0 : 2 + random(3);
                    d.settings.backlight = random(3) == 0 ? -1 : random(101);
                    d.settings.sensitivity = random(101);
                    d.settings.fixedVelocity = 13 + random(115);
                    d.settings.midiChannel = 1 + random(kMaxMidiChannel);
                    ChangeRecording(random, s);
                    d.status.midi = random(3) - 1;
                    d.load = random(101);
                    std::snprintf(d.status.sound, sizeof d.status.sound, random(4) ? "CARD%d" : "", random(100));
                    d.status.periods = random(5) - 1;
                    d.status.setsBuffer = random(2) == 1;
                    d.status.dropouts = random(20) - 1;
                    d.status.backlight = random(102) - 1;
                    d.status.freeMb = random(60) - 1;
                    d.status.cardSize = random(4) == 0 ? -1 : int64_t(1 + random(200)) * 1000000000;
                    d.status.cardFree = d.status.cardSize * random(101) / 100;
                    std::snprintf(d.status.version, sizeof d.status.version, "1.%d", random(10));
                    std::snprintf(d.status.commit, sizeof d.status.commit, "%d", random(30000));
                    std::snprintf(d.status.program, sizeof d.status.program, "/usr/bin/a-long-path/monad-pico%d", random(30000));
                    if (random(3) == 0) break;
                    // Only one of these, because the others would hide that a key lacks it.
                    const DeviceState all = d;
                    d = before;
                    switch (random(6)) {
                        case 0: d.page = all.page; break;
                        case 1: d.settings = all.settings; break;
                        case 2: d.load = all.load; break;
                        case 3: d.status.dropouts = all.status.dropouts; break;
                        case 4: d.status.freeMb = all.status.freeMb; break;
                        default: d.status = all.status; break;
                    }
                    break;
                }
                case 52: s.goodbye = Goodbye(random(4)); break;
                case 42: if (random(3) == 0 && stay == Overlay::None) s.perform = !s.perform; break;
                case 43:
                    if (random(4) == 0) s.throwPage = uint8_t(random(kThrowPages));
                    if (random(3) == 0) {
                        ThrowLane& lane = g_pattern.lane;
                        lane.length = kLaneSteps;
                        const int id = random(kNumThrows);
                        if (!lane.Remove(id)) lane.Record(uint32_t(random(kLaneSteps)), id, 1, 0.5f);
                        break;
                    }
                    s.throwHeld ^= 1u << random(kNumThrows);
                    break;
                case 44:
                    s.throwAmount = float(random(101)) * 0.01f;
                    s.stripEffect = random(kNumStripEffects);
                    break;
                case 45: s.pump[random(8)] = float(random(101)) * 0.01f; break;
                case 46: {
                    MacroState& m = s.macros;
                    m.selected = uint8_t(random(kNumMacros));
                    m.assigning = random(3) == 0;
                    m.note = MacroState::Note(random(4));
                    Macro& macro = m.macros[random(kNumMacros)];
                    macro.value = float(random(101)) * 0.01f;
                    if (random(4) == 0) macro = {};
                    const float depth = float(random(201) - 100) * 0.01f, rest = float(random(301) - 100) * 0.01f;
                    AddTarget(macro, {uint8_t(random(8)), uint8_t(random(kNumLockSlots)), depth, rest});
                    break;
                }
                case 49:
                    s.autoSlot = random(kNumLockSlots);
                    s.pickHeld = random(2) != 0;
                    s.pickChoice = EngineId(random(kNumEngines)), s.pickBefore = EngineId(random(kNumEngines));
                    break;
                case 47:
                    s.engines[random(8)] = EngineId(random(kNumEngines));
                    s.macroKnobs[random(kMacroTargets)] = float(random(101)) * 0.01f;
                    break;
                case 50:
                    switch (random(4)) {
                        case 0: s.copy.what = CopyWhat(random(3)); break;
                        case 1: s.copy.changes = uint8_t(random(256)); break;
                        case 2: s.copy.asks = int8_t(random(9) - 1); break;
                        default: s.under = Overlay(random(2) ? 0 : random(int(Overlay::Erase) + 1)); break;
                    }
                    if (random(3) == 0) s.asked = random(2) ? Action::None : Action::CopySound;
                    break;
                case 48: {
                    // One at a time, so that a key that lacks one is found.
                    MixWait& w = s.waiting;
                    switch (random(5)) {
                        case 0: w.muteMask = uint8_t(random(256)); break;
                        case 1: w.muteValue = uint8_t(random(256)); break;
                        case 2: w.soloMask = random(2) ? 0 : uint8_t(random(256)); break;
                        case 3: w.soloValue = uint8_t(random(256)); break;
                        default: s.mixAtBar = !s.mixAtBar; break;
                    }
                    break;
                }
                case 38:  // without a new scope picture
                    g_audio.meter[random(8)] = std::pow(10.0f, float(random(80) - 70) * 0.05f);
                    g_audio.output[random(2)] = random(4) == 0 ? 0.0f : float(random(100)) * 0.01f;
                    g_audio.limiterGain = random(2) ? 1.0f : 0.05f + float(random(95)) * 0.01f;
                    break;
                default: {
                    float& v = s.params[random(kNumParams)];
                    v = random(5) == 0 ? float(random(2)) : std::min(1.0f, std::max(0.0f, v + float(random(21) - 10) * 0.01f));
                }
            }
        }
        panel->fail = random(200) == 0;  // a failed transfer must heal by itself
        if (!ui->Render(s, *panel)) continue;
        auto freshUi = std::make_unique<Ui>();
        FakePanel fresh;
        CHECK(freshUi->Render(s, fresh));
        for (int screen = 0; screen < 2; ++screen)
            CHECK(Same(panel->screens[screen], fresh.screens[screen]),
                  "seed %u step %d screen %d, view %d overlay %d perform %d, after change %d",
                  first, i, screen, int(s.view), int(s.overlay), int(s.perform), change);
    }
}

static int BytesFor(Ui& ui, FakePanel& panel, const UiState& s, const char* what) {
    FrameStats stats;
    CHECK(ui.Render(s, panel, &stats));
    std::printf("  %-34s %7d bytes in %d rects, %4.1f ms on an MK3\n", what, stats.bytes, stats.rects, stats.bytes / 7700.0);
    return stats.bytes;
}

// What the title says while a finger is on a knob of the SOUND page.
static void TestTouchedTitle() {
    UiState s = Default(0);
    for (SeqStep& step : g_pattern.tracks[0].steps) ClearLocks(step);
    char value[24], expected[64];
    FormatParam(s.engine, kCutoff, s.params[kCutoff], value, sizeof value);
    const auto check = [&](const char* rest) {
        const theme::Title t = sound::TitleOf(s, 1);
        std::snprintf(expected, sizeof expected, "%s%s", value, rest);
        CHECK(std::strcmp(t.text, ParamName(s.engine, kCutoff)) == 0, "%s", t.text);
        CHECK(std::strcmp(t.detail, expected) == 0, "%s, not %s", t.detail, expected);
    };
    s.touchedEncoder = kCutoff;
    check("");
    SetLock(g_pattern.tracks[0].steps[2], kCutoff, 0.5f);
    check(", moved by 1 step");
    SetLock(g_pattern.tracks[0].steps[5], kCutoff, 0.7f);
    AddTarget(s.macros.macros[1], {0, kCutoff, 0.5f, 0.3f});
    check(", moved by 2 steps and macro 2");
    AddTarget(s.macros.macros[3], {0, kCutoff, 0.5f, 0.3f});
    AddTarget(s.macros.macros[3], {1, kReso, 0.5f, 0.3f});  // of another track
    check(", moved by 2 steps and 2 macros");
    CHECK(std::strcmp(sound::TitleOf(s, 0).text, theme::EngineTitle(s.engine)) == 0);  // the other screen keeps its title
    InitDefaultPatterns(g_pattern);
}

// The page of DRUM: one drum lies on two pads, and which one is lit depends on whether it was chosen.
static void TestDrumsPage() {
    InitDefaultPatterns(g_pattern);
    UiState s = Default(0);
    s.view = View::Seq;
    s.padMode = PadMode::Step;
    s.engine = EngineId::DaisyDrum;
    g_pattern.tracks[s.track].steps[s.selectedStep].note = 48;
    Ui ui;
    FakePanel panel;
    int pads = 0;
    for (const int note : {-1, 48, 36, 38, -1}) {
        s.newNote = note;
        const int before = pads;
        pads = seq::NewDrumPad(s);
        CHECK(pads == (note == 48 ? 12 : note == 38 ? 2 : 0) && (note != 48 || before != pads), "note %d: pad %d", note, pads + 1);
        ui.Render(s, panel);
        Ui freshUi;
        FakePanel fresh;
        freshUi.Render(s, fresh);
        CHECK(Same(panel.screens[1], fresh.screens[1]), "note %d leaves old pixels", note);
    }
    InitDefaultPatterns(g_pattern);
}

static void TestCost() {
    Ui ui;
    FakePanel panel;
    UiState s = Default(0);
    g_audio = AudioSnapshot();
    CHECK(BytesFor(ui, panel, s, "first frame") == 2 * kScreenW * kScreenH * 2);
    CHECK(BytesFor(ui, panel, s, "nothing changed") == 0);
    s.touchedEncoder = 1;
    BytesFor(ui, panel, s, "touch an encoder");
    s.params[kDetune] += 0.02f;
    CHECK(BytesFor(ui, panel, s, "turn DETUNE") < 6000);
    s.params[kCutoff] -= 0.02f;
    BytesFor(ui, panel, s, "turn CUTOFF (curve moves)");
    for (int frame = 0; frame < 2; ++frame) {
        ++g_audio.sequence;
        for (int p = 0; p < kScopePoints; ++p) g_audio.scope[p] = std::sin(float(p) * 0.056f + float(frame) * 0.1f) * 0.45f;
        BytesFor(ui, panel, s, frame ? "scope, steady note" : "scope, note starts");
    }
    s.track = 1;
    BytesFor(ui, panel, s, "select another track");
    s.engine = EngineId::Plaits;
    BytesFor(ui, panel, s, "switch engine");
    s.view = View::Seq;
    g_audio.seqPlaying = true;
    g_audio.seqStep = 0;
    BytesFor(ui, panel, s, "switch to SEQ view");
    g_audio.seqStep = 1;
    ++g_audio.sequence;
    BytesFor(ui, panel, s, "SEQ playhead advance");
    s.view = View::Mix;
    BytesFor(ui, panel, s, "switch to MIX view");
    for (float& m : g_audio.meter) m = 0.5f;
    BytesFor(ui, panel, s, "8 meters jump up");
    for (float& m : g_audio.meter) m *= 0.9f;
    CHECK(BytesFor(ui, panel, s, "8 meters fall for one frame") < 20000);
}

static void WritePictures(const std::string& folder) {
    Ui ui;
    FakePanel panel;
    UiState s = Default(0);
    g_audio = AudioSnapshot();
    g_audio.activeVoices = 1;
    for (int p = 0; p < kScopePoints; ++p) {
        const float phase = std::fmod(float(p) / 112.0f, 1.0f);
        g_audio.scope[p] = (phase * 2 - 1) * 0.42f + std::sin(phase * 37.0f) * 0.05f;
    }
    CHECK(ui.Render(s, panel));
    WritePpm(folder + "/sound_left.ppm", panel.screens[0]);
    WritePpm(folder + "/sound_right.ppm", panel.screens[1]);

    s.view = View::Sampler;
    s.engine = EngineId::Sampler;
    for (int p = 0; p < kNumParams; ++p) s.params[p] = DefaultParam(EngineId::Sampler, 0, p);
    s.params[0] = 0.08f, s.params[1] = 0.88f, s.params[2] = 7.0f / 15.0f;
    g_sampler = SamplerState();
    std::snprintf(g_sampler.name, sizeof g_sampler.name, "Amen_Break_165.wav");
    g_sampler.frames = 480000, g_sampler.sampleRate = 48000, g_sampler.channels = 2;
    for (int c = 0; c < kOverviewColumns; ++c) {
        const float hit = std::exp(-float(c % 56) * 0.06f) * (0.6f + 0.4f * std::sin(float(c * c)));
        g_sampler.overview.high[c] = int8_t(120.0f * hit), g_sampler.overview.low[c] = int8_t(-110.0f * hit);
    }
    std::snprintf(g_sampler.folder, sizeof g_sampler.folder, "/mnt/sd/SAMPLES");
    g_sampler.listRead = g_sampler.folderFound = true;
    g_sampler.rowCount = kFileRows, g_sampler.fileCount = 14, g_sampler.selectedRow = 2, g_sampler.selectedFile = 5;
    for (int i = 0; i < kFileRows; ++i) {
        std::snprintf(g_sampler.rows[i].name, sizeof g_sampler.rows[i].name, "Kick_Long_%d.wav", i + 3);
        g_sampler.rows[i].bytes = uint32_t(i + 1) * 700000u;
    }
    g_sampler.poolUsed = 15u << 20, g_sampler.poolLimit = 28u << 20;
    g_sampler.status = SamplerState::Status::Loading, g_sampler.loadTrack = 2, g_sampler.percent = 43;
    CHECK(ui.Render(s, panel));
    WritePpm(folder + "/sampler_left.ppm", panel.screens[0]);
    WritePpm(folder + "/sampler_right.ppm", panel.screens[1]);

    s.view = View::Mix;
    for (int t = 0; t < 8; ++t) {
        g_audio.meter[t] = std::pow(10.0f, -float(4 + t * 5 % 17) / 20.0f);
        s.level[t] = 0.55f + float(t * 3 % 8) * 0.05f;
        s.pan[t] = 0.5f + float(t % 3 - 1) * 0.2f;
        s.pump[t] = 0.75f;
    }
    g_audio.output[0] = 0.8f, g_audio.output[1] = 0.6f, g_audio.limiterGain = 0.7f;
    s.mutedTracks = 0x20, s.touchedEncoder = 1;
    CHECK(ui.Render(s, panel));
    WritePpm(folder + "/smix_left.ppm", panel.screens[0]);
    for (int page = 0; page < kNumFxPages; ++page) {
        s.fxPage = page;
        CHECK(ui.Render(s, panel));
        WritePpm(folder + "/smix_right" + std::to_string(page) + ".ppm", panel.screens[1]);
    }
    s.perform = true, s.throwHeld = 1u << kLowPassThrow | 1u << kStutter16;
    CHECK(ui.Render(s, panel));
    WritePpm(folder + "/smix_perform.ppm", panel.screens[1]);
    g_pattern.lane.length = 16;
    for (int id : {int(kTapeStop), int(kGateChop)}) g_pattern.lane.Record(0, kDrumThrows + id, 1, 0.5f);
    s.throwPage = 1, s.throwHeld = 1u << (kDrumThrows + kTapeStop) | 1u << (kRestThrows + kGroupRepeat);
    CHECK(ui.Render(s, panel));
    WritePpm(folder + "/smix_perform2.ppm", panel.screens[1]);
    g_pattern.lane = {};
    s.throwPage = 0;
    s.perform = false;
    s.view = View::Sampler, s.touchedEncoder = -1;

    s.overlay = Overlay::Browser;
    BrowserState& b = g_sampler.browser;
    b = {};
    b.tab = BrowserState::Bass, b.filled &= ~(1u << BrowserState::Organ);
    b.count = 28, b.selected = 4, b.rowCount = kSoundRows, b.selectedRow = 3;
    constexpr const char* kNames[] = {"Rubber Line", "Tape Bass", "Tar Fifth", "Night Drive", "Phase Bass", "Slap Chrome"};
    constexpr EngineId kEngines[] = {EngineId::DaisyVa, EngineId::DaisyVa, EngineId::DaisyVa,
                                     EngineId::Poly,    EngineId::Plaits,  EngineId::MsfaDx7};
    static_assert(sizeof kNames / sizeof kNames[0] == kSoundRows && sizeof kEngines / sizeof kEngines[0] == kSoundRows, "");
    for (int i = 0; i < kSoundRows; ++i) {
        std::snprintf(b.rows[i].name, sizeof b.rows[i].name, "%s", kNames[i]);
        std::snprintf(b.rows[i].note, sizeof b.rows[i].note, "%s", theme::EngineTitle(kEngines[i]));
    }
    b.rows[1].mark = true;
    std::snprintf(b.name, sizeof b.name, "%s", kNames[3]);
    std::snprintf(b.about, sizeof b.about, "Two saws an octave apart, filtered dark, for long roads.");
    b.engine = uint8_t(EngineId::Poly);
    for (int i = 0; i < 4; ++i) {
        std::snprintf(b.knobs[i], sizeof b.knobs[i], "%s", ParamName(EngineId::Poly, i));
        FormatParam(EngineId::Poly, i, 0.4f, b.values[i], sizeof b.values[i]);
    }
    b.pending = b.canUndo = b.canSave = b.canFavourite = true;
    CHECK(ui.Render(s, panel));
    WritePpm(folder + "/ssounds_left.ppm", panel.screens[0]);
    WritePpm(folder + "/ssounds_right.ppm", panel.screens[1]);
    b = {};
    b.tab = BrowserState::Files;
    b.count = 14, b.selected = 5, b.rowCount = kSoundRows, b.selectedRow = 3;
    for (int i = 0; i < kSoundRows; ++i) {
        std::snprintf(b.rows[i].name, sizeof b.rows[i].name, "Kick_Long_%d.wav", i + 3);
        b.rows[i].bytes = uint32_t(i + 1) * 700000u;
    }
    b.preview = BrowserState::Preview::Loading;
    g_sampler.status = SamplerState::Status::Idle;
    CHECK(ui.Render(s, panel));
    WritePpm(folder + "/sbrowser_left.ppm", panel.screens[0]);
    WritePpm(folder + "/sbrowser_right.ppm", panel.screens[1]);
    ProjectState& project = g_sampler.project;
    std::snprintf(project.name, sizeof project.name, "PROJECT_002.monad");
    std::snprintf(project.folder, sizeof project.folder, "/mnt/sd/PROJECTS");
    project.count = project.rowCount = 3, project.selected = project.selectedRow = 1;
    for (int i = 0; i < 3; ++i) {
        std::snprintf(project.rows[i].name, sizeof project.rows[i].name, "PROJECT_00%d.monad", i + 1);
        project.rows[i].bytes = uint32_t(5000 + i * 900);
    }
    for (int t = 0; t < 8; ++t) project.tracks[t].engine = EngineId(t % kNumEngines);
    std::snprintf(project.tracks[3].file, 32, "BASS    1");
    std::snprintf(project.tracks[4].file, 32, "Amen_Break_165.wav");
    std::snprintf(project.tracks[5].file, 32, "General_User.sf2");
    std::snprintf(project.rows[2].name, sizeof project.rows[2].name, "BUNDLE " MONAD_BULLET " Night Bus");
    project.tracks[4].load = ProjectState::Load::Waiting, project.tracks[5].load = ProjectState::Load::Missing;
    s.asked = Action::OpenProject;
    s.overlay = Overlay::File;
    CHECK(ui.Render(s, panel));
    WritePpm(folder + "/sfile_left.ppm", panel.screens[0]);
    WritePpm(folder + "/sfile_right.ppm", panel.screens[1]);
    s.overlay = Overlay::Pad;
    CHECK(ui.Render(s, panel));
    WritePpm(folder + "/spad_left.ppm", panel.screens[0]);
    WritePpm(folder + "/spad_right.ppm", panel.screens[1]);
    s.asked = Action::None;
    VersionState& v = g_sampler.versions;
    std::snprintf(v.name, sizeof v.name, "Night Bus.monad");
    v.count = kVersionRows, v.selected = 3, v.unsaved = true;
    for (int i = 0; i < kVersionRows; ++i) v.rows[i] = {uint8_t(i), i != 5, i < 3 ? 124.0f : 122.0f};
    std::snprintf(v.tracks[0], sizeof v.tracks[0], "other pattern, 3 knobs");
    std::snprintf(v.tracks[2], sizeof v.tracks[2], "another sound: E.PIANO 1");
    std::snprintf(v.tracks[4], sizeof v.tracks[4], "3 other patterns, 12 knobs, another sample: Amen_Break_165.wav");
    std::snprintf(v.tracks[7], sizeof v.tracks[7], "no notes");
    std::snprintf(v.song, sizeof v.song, "tempo, scenes, effects");
    s.overlay = Overlay::Versions;
    CHECK(ui.Render(s, panel));
    WritePpm(folder + "/sversions_left.ppm", panel.screens[0]);
    WritePpm(folder + "/sversions_right.ppm", panel.screens[1]);
    v.selected = 0;
    CHECK(ui.Render(s, panel));
    WritePpm(folder + "/sversions_now.ppm", panel.screens[1]);
    v = {};
    s.overlay = Overlay::Name;
    StartName(g_sampler.naming, "NIGHT BUS", "this project");
    CHECK(ui.Render(s, panel));
    WritePpm(folder + "/sname_left.ppm", panel.screens[0]);
    WritePpm(folder + "/sname_right.ppm", panel.screens[1]);
    StartName(g_sampler.naming, "wwwwwwwwwwwwwwwwwwwwwwwwwwwwwwww", "this project");
    std::snprintf(g_sampler.naming.message, sizeof g_sampler.naming.message, "THAT NAME IS TAKEN");
    CHECK(ui.Render(s, panel));
    WritePpm(folder + "/sname_long.ppm", panel.screens[0]);
    g_sampler.naming = {};

    {
        UiState a = s;
        a.view = View::Sound, a.overlay = Overlay::Arpeggio, a.noteRepeat = a.arp.on = true;
        a.arp.octaves = 2, a.arp.order = ArpOrder::UpDown, a.arp.strumMs = 24;
        CHECK(ui.Render(a, panel));
        WritePpm(folder + "/arp_left.ppm", panel.screens[0]);
        WritePpm(folder + "/arp_right.ppm", panel.screens[1]);
        // As in sampling.png: while it records, and with the take.
        SamplingState& r = g_sampling;
        r = {};
        a.track = 4, a.overlay = Overlay::Sampling;
        r.track = 4, r.gain = 6, r.level = -24, r.length = 3, r.slices = 4, r.mono = true, r.columns = 300;
        r.room = 30 * 48000, r.poolUsed = 9856614, r.poolLimit = 28 << 20, r.peak[0] = 74, r.peak[1] = 66;
        r.take = SamplingState::Take::Recording;
        for (int c = 0; c < kOverviewColumns; ++c) {
            const float v = std::exp(-float(c % 112) * 0.05f) * (0.6f + 0.4f * std::sin(float(c * 7)));
            r.live.high[c] = r.taken.high[c] = int8_t(v * 110.0f), r.live.low[c] = r.taken.low[c] = int8_t(-v * 100.0f);
        }
        CHECK(ui.Render(a, panel));
        WritePpm(folder + "/sampling_left.ppm", panel.screens[0]);
        r.take = SamplingState::Take::Taken, r.frames = 368640, r.barFrames = 92160.0f;
        CHECK(ui.Render(a, panel));
        WritePpm(folder + "/sampling_take_left.ppm", panel.screens[0]);
        WritePpm(folder + "/sampling_right.ppm", panel.screens[1]);
        // LEAD, a step with a trick, and a pattern mixed in another way.
        a = s;
        a.view = View::Sound, a.overlay = Overlay::Pad, a.brain.on = a.brain.leading = true, a.brain.followMask = 0x0C;
        CHECK(ui.Render(a, panel));
        WritePpm(folder + "/lead_left.ppm", panel.screens[0]);
        WritePpm(folder + "/lead_right.ppm", panel.screens[1]);
        const SeqStep step = g_pattern.tracks[0].steps[3];
        g_pattern.tracks[0].steps[3].active = true;
        g_pattern.tracks[0].steps[3].trick = StepTrick::TurnBack;
        a.track = 0, a.selectedStep = 3, a.overlay = Overlay::Step;
        CHECK(ui.Render(a, panel));
        WritePpm(folder + "/trick_left.ppm", panel.screens[0]);
        WritePpm(folder + "/trick_right.ppm", panel.screens[1]);
        g_pattern.tracks[0].steps[3] = step;
        a.overlay = Overlay::Pattern, a.bank.weave = WeaveMode::Either;
        CHECK(ui.Render(a, panel));
        WritePpm(folder + "/weave_left.ppm", panel.screens[0]);
        WritePpm(folder + "/weave_right.ppm", panel.screens[1]);
    }

    // As in missing.png, then eight files and no similar name.
    {
        MissingState& m = g_sampler.missing;
        m.count = 2, m.listRead = true;
        std::snprintf(m.files[0].name, sizeof m.files[0].name, "breaks/amen.wav");
        m.files[0].bytes = 1 << 20, m.files[0].tracks = 0x10;
        std::snprintf(m.files[1].name, sizeof m.files[1].name, "keys/rhodes.sf2");
        m.files[1].tracks = 0x20;
        m.choiceCount = 2;
        std::snprintf(m.choices[0].name, sizeof m.choices[0].name, "old/amen_break.wav");
        std::snprintf(m.choices[1].name, sizeof m.choices[1].name, "amen_165.wav");
        m.choices[0].bytes = 1 << 20, m.choices[1].bytes = 838861;
        const int track = s.track;
        s.track = 4, s.view = View::Sampler, s.overlay = Overlay::Missing;
        CHECK(ui.Render(s, panel));
        WritePpm(folder + "/missing_left.ppm", panel.screens[0]);
        WritePpm(folder + "/missing_right.ppm", panel.screens[1]);
        m.count = kMissingFiles, m.selected = 6, m.choiceCount = 0, m.choice = 0;
        for (int i = 0; i < kMissingFiles; ++i) {
            std::snprintf(m.files[i].name, sizeof m.files[i].name, "a folder with a long name/and a long file name %d.wav", i);
            m.files[i].tracks = uint8_t(i == 6 ? 0xFF : 1 << i), m.files[i].changed = i == 6, m.files[i].bytes = 900000;
        }
        CHECK(ui.Render(s, panel));
        WritePpm(folder + "/missing_many_left.ppm", panel.screens[0]);
        WritePpm(folder + "/missing_many_right.ppm", panel.screens[1]);
        g_sampler.project.missing = 0x30;
        s.overlay = Overlay::File;
        CHECK(ui.Render(s, panel));
        WritePpm(folder + "/missing_file_left.ppm", panel.screens[0]);
        g_sampler.project.missing = 0;
        m = {};
        s.track = track, s.view = View::Sound;
    }
    s.overlay = Overlay::Settings;
    std::snprintf(s.device.status.sound, sizeof s.device.status.sound, "Maschine MK3");
    std::snprintf(s.device.status.version, sizeof s.device.status.version, "0.9.0");
    std::snprintf(s.device.status.commit, sizeof s.device.status.commit, "c8da1e9");
    std::snprintf(s.device.status.program, sizeof s.device.status.program, "/usr/bin/monad-pico");
    s.device.status.periods = 2, s.device.status.setsBuffer = true, s.device.status.dropouts = 0;
    s.device.status.midi = 1;
    s.device.status.backlight = 80, s.device.status.freeMb = 11, s.device.load = 34;
    s.device.status.cardSize = 127900000000, s.device.status.cardFree = 3100000000;
    for (int page = 0; page < int(DevicePage::Count); ++page) {
        s.device.page = DevicePage(page);
        CHECK(ui.Render(s, panel));
        WritePpm(folder + "/settings" + std::to_string(page) + "_left.ppm", panel.screens[0]);
        WritePpm(folder + "/settings" + std::to_string(page) + "_right.ppm", panel.screens[1]);
    }
    s.overlay = Overlay::Goodbye, s.goodbye = Goodbye::Kept;
    CHECK(ui.Render(s, panel));
    WritePpm(folder + "/goodbye_left.ppm", panel.screens[0]);
    s.overlay = Overlay::NoCard;
    CHECK(ui.Render(s, panel));
    WritePpm(folder + "/no_card_left.ppm", panel.screens[0]);
    s.overlay = Overlay::File;
    s.shiftHeld = true;
    CHECK(ui.Render(s, panel));
    WritePpm(folder + "/sfile_shift_right.ppm", panel.screens[1]);
    s.shiftHeld = false;
    s.overlay = Overlay::Macro;
    for (int t = 0; t < 8; ++t) s.engines[t] = EngineId(t % kNumEngines);
    s.macros.macros[0].value = 0.6f;
    AddTarget(s.macros.macros[0], {0, kCutoff, 0.5f, 0.3f});
    AddTarget(s.macros.macros[0], {1, 1, -0.4f, 0.7f});
    AddTarget(s.macros.macros[0], {5, kLockSendB, 1.0f, 0.2f});
    AddTarget(s.macros.macros[2], {2, kLockLevel, -0.25f, 0.75f});
    s.macroKnobs[0] = 0.6f, s.macroKnobs[1] = 0.46f, s.macroKnobs[2] = 0.8f;
    CHECK(ui.Render(s, panel));
    WritePpm(folder + "/smacro_left.ppm", panel.screens[0]);
    WritePpm(folder + "/smacro_right.ppm", panel.screens[1]);
    s.overlay = Overlay::None, s.view = View::Sound;
    s.macros.assigning = true;
    CHECK(ui.Render(s, panel));
    WritePpm(folder + "/smacro_assign.ppm", panel.screens[0]);
    s.macros = {};

    s.automation = g_pattern.playing = true;
    s.engine = EngineId::Plaits;
    for (int slot : {int(kCutoff), int(kReso), int(kLockSendB), int(kLockLevel)})
        for (int i = 2; i < 9; ++i) SetLock(g_pattern.tracks[s.track].steps[i], slot, float(i) * 0.1f);
    s.selectedStep = 8;
    for (const View view : {View::Sound, View::Seq, View::Sampler, View::Mix}) {
        s.view = view;
        s.stepFull = view == View::Mix;
        CHECK(ui.Render(s, panel));
        const std::string name = folder + "/sauto" + std::to_string(int(view));
        WritePpm(name + "_left.ppm", panel.screens[0]);
        WritePpm(name + "_right.ppm", panel.screens[1]);
    }
    s.overlay = Overlay::Pattern;
    CHECK(ui.Render(s, panel));
    WritePpm(folder + "/sauto_events.ppm", panel.screens[1]);
    // The Automation page with three recorded knobs, one of them large, and without any.
    s.overlay = Overlay::Automation;
    s.view = View::Sound, s.stepFull = false, s.automation = false;
    s.track = 1, s.engine = EngineId::Plaits, s.selectedStep = 8;
    for (int p = 0; p < kNumParams; ++p) s.params[p] = DefaultParam(EngineId::Plaits, 1, p);
    s.params[kCutoff] = 0.55f, s.bank.undoCount = 1;
    {
        SeqTrackPattern& track = g_pattern.tracks[1];
        for (SeqStep& step : track.steps) ClearLocks(step);
        const float rise[10] = {0.3f, 0.36f, 0.45f, 0.52f, 0.6f, 0.68f, 0.75f, 0.9f, 0.82f, 0.64f};
        for (int i = 0; i < 10; ++i) SetLock(track.steps[2 + i], kCutoff, rise[i]);
        SetLock(track.steps[14], kCutoff, 0.35f);
        for (int i : {2, 6, 10, 14}) SetLock(track.steps[i], 0, 0.3f + float(i) * 0.04f);
        SetLock(track.steps[4], kLockPan, 0.95f), SetLock(track.steps[12], kLockPan, 0.2f);
        s.autoSlot = kCutoff;
        CHECK(ui.Render(s, panel));
        WritePpm(folder + "/automation_left.ppm", panel.screens[0]);
        WritePpm(folder + "/automation_right.ppm", panel.screens[1]);
        for (int i = 0; i < 16; ++i) SetLock(track.steps[i], kCutoff, i % 2 ? 0.95f : 1.0f);
        s.params[kCutoff] = 0.2f, s.selectedStep = 0;
        for (int slot = 1; slot < 7; ++slot) SetLock(track.steps[slot], slot == 4 ? kLockLevel : slot, 0.5f);
        s.autoSlot = kLockPan;
        CHECK(ui.Render(s, panel));
        WritePpm(folder + "/automation_many_right.ppm", panel.screens[1]);
        s.autoSlot = kCutoff;
        CHECK(ui.Render(s, panel));
        WritePpm(folder + "/automation_full_left.ppm", panel.screens[0]);
        for (SeqStep& step : track.steps) ClearLocks(step);
        CHECK(ui.Render(s, panel));
        WritePpm(folder + "/automation_empty_left.ppm", panel.screens[0]);
        WritePpm(folder + "/automation_empty_right.ppm", panel.screens[1]);
    }
    s.track = 0, s.automation = true, s.bank.undoCount = 0;
    s.overlay = Overlay::Song;
    s.bank.songChain = true;
    s.bank.sceneInSong = 0x2F, s.bank.sceneFilledMask = 0x3F;
    s.bank.activeScene = s.bank.editScene = 2;
    s.bank.sceneBars[2] = s.bank.sceneBars[5] = 8;
    for (int t = 0; t < kNumTracks; ++t) s.bank.filledMask[t] = uint8_t(1 + t % 3), s.bank.scenePattern[2][t] = uint8_t(t % 3);
    s.bank.sceneMuted[2] = 0xA0;
    g_audio.seqPlaying = true, g_audio.seqStep = 50;
    CHECK(ui.Render(s, panel));
    WritePpm(folder + "/ssong_left.ppm", panel.screens[0]);
    WritePpm(folder + "/ssong_right.ppm", panel.screens[1]);
    g_audio.seqPlaying = false;
    s.bank = {};

    // As in mute.png, then all eight waiting, then the SOLO page.
    g_audio.seqPlaying = true, g_audio.seqStep = 8;
    s.overlay = Overlay::Mute, s.mixAtBar = true, s.track = 0;
    for (int t = 0; t < kNumTracks; ++t) s.engines[t] = EngineId(t % 4);
    s.mutedTracks = 0xA4;
    s.waiting = {0x46, 0x42, 0, 0};
    CHECK(ui.Render(s, panel));
    WritePpm(folder + "/mute_left.ppm", panel.screens[0]);
    WritePpm(folder + "/mute_right.ppm", panel.screens[1]);
    s.waiting = {0xFF, 0x5B, 0x21, 0x01};
    CHECK(ui.Render(s, panel));
    WritePpm(folder + "/mute_all_left.ppm", panel.screens[0]);
    WritePpm(folder + "/mute_all_right.ppm", panel.screens[1]);
    s.overlay = Overlay::Solo, s.mixAtBar = false, s.soloTracks = 0x05, s.waiting = {};
    CHECK(ui.Render(s, panel));
    WritePpm(folder + "/solo_left.ppm", panel.screens[0]);
    WritePpm(folder + "/solo_right.ppm", panel.screens[1]);

    // As in copy.png, then a sound with a question, then ERASE.
    const UiState kept = s;
    s.overlay = Overlay::Copy, s.track = 0, s.engine = EngineId::DaisyVa;
    s.mutedTracks = s.soloTracks = 0, s.waiting = {};
    for (int t = 0; t < kNumTracks; ++t) s.bank.activePat[t] = 0, s.bank.stepMask[t][0] = 0;
    s.bank.stepMask[0][0] = 0x5149, s.bank.stepMask[0][1] = 0x9999, s.bank.stepMask[2][0] = 0x1111;
    s.copy = {CopyWhat::Pattern, 0xFE, -1};
    CHECK(ui.Render(s, panel));
    WritePpm(folder + "/copy_left.ppm", panel.screens[0]);
    WritePpm(folder + "/copy_right.ppm", panel.screens[1]);
    for (auto& track : g_sampler.project.tracks) std::snprintf(track.file, sizeof track.file, "Amen_Break_165_long.wav");
    s.engine = s.engines[0] = EngineId::Sampler;
    s.copy = {CopyWhat::Both, 0xFE, 4}, s.asked = Action::CopySound;
    CHECK(ui.Render(s, panel));
    WritePpm(folder + "/copy_ask_left.ppm", panel.screens[0]);
    WritePpm(folder + "/copy_ask_right.ppm", panel.screens[1]);
    s.copy = {CopyWhat::Sound, 0x7E, -1}, s.asked = Action::None;
    CHECK(ui.Render(s, panel));
    WritePpm(folder + "/copy_sound_left.ppm", panel.screens[0]);
    WritePpm(folder + "/copy_sound_right.ppm", panel.screens[1]);
    for (auto& track : g_sampler.project.tracks) track.file[0] = 0;
    s.overlay = Overlay::Erase, s.under = Overlay::None, s.view = View::Sound, s.engine = EngineId::DaisyVa;
    const SeqTrackPattern pattern = g_pattern.tracks[0];
    for (int i = 0; i < 9; ++i) SetLock(g_pattern.tracks[0].steps[i], kCutoff, 0.5f);
    SetLock(g_pattern.tracks[0].steps[3], kReso, 0.5f);
    for (int i = 0; i < 12; ++i) SetLock(g_pattern.tracks[0].steps[i], kDecay, 0.5f);
    CHECK(ui.Render(s, panel));
    WritePpm(folder + "/erase_left.ppm", panel.screens[0]);
    WritePpm(folder + "/erase_right.ppm", panel.screens[1]);
    g_pattern.tracks[0] = pattern;
    s = kept;
    g_audio.seqPlaying = false;
    s.mutedTracks = s.soloTracks = 0;
    for (EngineId& e : s.engines) e = EngineId::DaisyVa;
    s.overlay = Overlay::None;
    s.automation = s.stepFull = g_pattern.playing = false;
    // As in shift.png, over SEQ, and over the files, where the keys have other actions with SHIFT.
    s.view = View::Seq, s.shiftHeld = s.shiftPage = true;
    CHECK(ui.Render(s, panel));
    WritePpm(folder + "/shift_left.ppm", panel.screens[0]);
    WritePpm(folder + "/shift_right.ppm", panel.screens[1]);
    s.overlay = Overlay::File;
    CHECK(ui.Render(s, panel));
    WritePpm(folder + "/shift_file_left.ppm", panel.screens[0]);
    WritePpm(folder + "/shift_file_right.ppm", panel.screens[1]);
    s.overlay = Overlay::None, s.shiftHeld = s.shiftPage = false;
    s.view = View::Sampler;

    s.view = View::Sound, s.overlay = Overlay::Snapshot, s.lockActive = true, s.track = 0;
    for (int t = 0; t < kNumTracks; ++t) s.engines[t] = s.knobs.engine[t] = EngineId(t % 4);
    s.knobs.knobs[0][kCutoff] = 0.23f, s.knobs.knobs[0][kReso] = 0.79f, s.knobs.knobs[0][kFxSend] = 0.3f;
    s.stored = s.knobs;
    s.knobs.knobs[0][kCutoff] = 0.61f, s.knobs.knobs[0][kReso] = 0.22f, s.knobs.knobs[0][kFxSend] = 0.65f;
    s.knobs.knobs[2][kDecay] = 0.5f, s.knobs.knobs[5][kCutoff] = 0.5f;
    s.engine = s.engines[0];
    CHECK(ui.Render(s, panel));
    WritePpm(folder + "/ssnapshot_left.ppm", panel.screens[0]);
    WritePpm(folder + "/ssnapshot_right.ppm", panel.screens[1]);
    s.knobs.engine[0] = s.engines[0] = s.engine = EngineId::MsfaDx7;
    s.knobs.knobs[0][kLockLevel] = 0.4f, s.knobs.fx[kFxFeedback] = 0.8f, s.knobs.macros[1] = 0.6f;
    s.snapshotRow = 40;
    CHECK(ui.Render(s, panel));
    WritePpm(folder + "/ssnapshot_more_left.ppm", panel.screens[0]);
    WritePpm(folder + "/ssnapshot_more_right.ppm", panel.screens[1]);
    s.knobs = s.stored, s.snapshotRow = 0;
    CHECK(ui.Render(s, panel));
    WritePpm(folder + "/ssnapshot_none_right.ppm", panel.screens[1]);
    s.overlay = Overlay::None, s.lockActive = false, s.track = 0;
    for (EngineId& engine : s.engines) engine = EngineId::DaisyVa;

    s.engine = EngineId::SoundFont;
    for (int p = 0; p < kNumParams; ++p) s.params[p] = DefaultParam(EngineId::SoundFont, 0, p);
    static const char* const names[] = {"Grand Piano", "Bright Piano", "Electric Piano", "Harpsichord", "Celesta",
                                        "Glockenspiel", "Music Box", "Vibraphone", "Marimba", "Standard Kit"};
    std::snprintf(g_sampler.name, sizeof g_sampler.name, "General_User.sf2");
    g_sampler.frames = 0;
    g_sampler.font.count = 10;
    for (int i = 0; i < 10; ++i) {
        FontPresets::Entry& entry = g_sampler.font.entries[i];
        entry.bank = i == 9 ? 128 : 0, entry.number = uint16_t(i == 9 ? 0 : i);
        std::snprintf(entry.name, sizeof entry.name, "%s", names[i]);
    }
    s.params[1] = 0.6f;
    CHECK(ui.Render(s, panel));
    WritePpm(folder + "/sampler_font_left.ppm", panel.screens[0]);
    s.view = View::Sound;
    CHECK(ui.Render(s, panel));
    WritePpm(folder + "/sound_font_left.ppm", panel.screens[0]);
}

static void TestAlignment() {
    Framebuffer now(kScreenW, kScreenH), sent(kScreenW, kScreenH);
    const Rect full{0, 0, kScreenW, kScreenH};
    const int xs[] = {0, 1, 2, 3, 4, 233, 246, 476, 477, 478, 479};
    const int ys[] = {0, 1, 2, 3, 38, 181, 270, 271};
    for (int y : ys) {
        for (int x : xs) {
            now.Row(y)[x] = 0xFFFF;
            const Rect r = ChangedArea(now, sent, full);
            CHECK(!r.Empty() && r.Contains(x, y));
            CHECK(r.x >= 0 && r.y >= 0 && r.x + r.w <= kScreenW && r.y + r.h <= kScreenH);
            CHECK(r.x % 4 == 0 && r.w % 4 == 0 && r.y % 2 == 0 && r.h % 2 == 0,
                  "bad rect (%d,%d,%d,%d) for (%d,%d)", r.x, r.y, r.w, r.h, x, y);
            now.Row(y)[x] = 0;
        }
    }
}

// A click in the simulator must reach the step that is drawn there.
static void TestStepAt() {
    Framebuffer fb(kScreenW, kScreenH);
    UiState s = Default(0);
    s.view = View::Seq;
    for (int step = 0; step < kSeqSteps; ++step) {
        SeqTrackPattern& track = g_pattern.tracks[0];
        for (int i = 0; i < kSeqSteps; ++i) track.steps[i].active = i == step;
        track.length = kSeqSteps;
        track.steps[step].gate = kGateUnits / 2;
        s.selectedStep = (step + 1) % kSeqSteps, s.seqPage = step / kPageSteps;
        const int column = step % kPageSteps;
        seq::DrawStepGrid(fb, s, 0);
        const Rect r = seq::StepRect(column);
        const int y = r.y + r.h - 8;
        for (int x = 0; x < kScreenW; ++x)
            if (fb.Row(y)[x] == To565(kTrackColors[0])) CHECK(seq::StepAt(x, y) == column, "x %d, step %d", x, step);
        CHECK(fb.Row(y)[r.x + r.w / 2] == To565(kTrackColors[0]), "step %d is not drawn", step);
        for (int x = r.x; x < r.x + r.w; ++x) CHECK(seq::StepAt(x, r.y) == column);
    }
    InitDefaultPatterns(g_pattern);
    CHECK(seq::StepAt(100, 10) == -1 && seq::StepAt(-1, 100) == -1 && seq::StepAt(kScreenW, 100) == -1);
}

// "Not found" is only said about files that are not there.
static void TestMissingTitle() {
    MissingState& m = g_sampler.missing;
    UiState s;
    s.sampler = &g_sampler;
    const auto title = [&] { return std::string(missing::TitleOf(s, 0).text); };
    m.count = 1;
    CHECK(title() == "1 FILE NOT FOUND", "%s", title().c_str());
    m.files[0].failed = true;
    CHECK(title() == "1 FILE TO CHECK", "%s", title().c_str());
    m.count = 2, m.files[0].failed = false, m.files[0].changed = m.files[1].changed = true;
    CHECK(title() == "2 FILES NOT THE SAME", "%s", title().c_str());
    m = {};
}

// LEARN: the page of every lesson, and the card with every step.
static void WriteLessons(const std::string& folder) {
    Ui ui;
    FakePanel panel;
    UiState s = Default(1);
    g_audio = AudioSnapshot();
    LearnState& l = s.learn;
    l.lessons = kLessonInfo;
    l.finished = 3;
    s.learnBlink = true;
    for (int i = 0; i < kNumLessons; ++i) {
        const std::string name = folder + "/learn" + std::to_string(i + 1);
        const std::vector<LearnStep>& steps = LessonAt(i).steps;
        s.overlay = Overlay::Learn;
        l.phase = LearnState::Phase::Choose;
        l.lesson = uint8_t(i);
        CHECK(ui.Render(s, panel));
        if (i == 2) WritePpm(folder + "/learn_list.ppm", panel.screens[0]);
        WritePpm(name + "_page.ppm", panel.screens[1]);
        s.overlay = Overlay::None;
        s.view = LessonAt(i).view;
        l.steps = uint8_t(steps.size());
        for (int n = 0; n < int(steps.size()); ++n) {
            l.phase = LearnState::Phase::Do;
            l.step = uint8_t(n);
            l.say = steps[size_t(n)].say, l.why = steps[size_t(n)].why;
            l.target = steps[size_t(n)].target;
            l.held = int8_t(steps[size_t(n)].held);
            l.left = l.target.kind == LearnTarget::Kind::Turn && l.target.knob >= kNumEncoders / 2;
            CHECK(ui.Render(s, panel));
            if (l.left) WritePpm(name + "_left" + (n < 9 ? "0" : "") + std::to_string(n + 1) + ".ppm", panel.screens[0]);
            WritePpm(name + "_step" + (n < 9 ? "0" : "") + std::to_string(n + 1) + ".ppm", panel.screens[1]);
        }
        if (i != 0) continue;
        l.keys = true;
        CHECK(ui.Render(s, panel));
        WritePpm(folder + "/learn_keys.ppm", panel.screens[1]);
        l.keys = false;
        l.phase = LearnState::Phase::Done;
        l.say = "The drums are out";
        CHECK(ui.Render(s, panel));
        WritePpm(folder + "/learn_done.ppm", panel.screens[1]);
    }
}

// Every word of the lessons fits where it is drawn.
static void TestLessonTexts() {
    int wide = 0;
    const auto fits = [&wide](const Font& font, const char* text, int width, int lesson) {
        const int w = TextWidth(font, text);
        if (w <= width) return;
        std::printf("lesson %d: \"%s\" is %d px wide, there are %d\n", lesson + 1, text, w, width);
        ++wide;
    };
    for (int i = 0; i < kNumLessons; ++i) {
        const LessonInfo& info = kLessonInfo[i];
        for (const char* line : info.goal) fits(kFontBody, line, theme::kWidth, i);
        for (const LessonInfo::Key& k : info.remember) fits(kFontBody, k.does, learn::kRememberWidth - TextWidth(kFontLabel, k.key) - 20, i);
        for (const LearnStep& step : LessonAt(i).steps) {
            fits(kFontTitle, step.say, learn::kWordsWidth, i);
            for (const LearnNeed& need : step.needs) fits(kFontTitle, need.say, learn::kWordsWidth, i);
            if (step.got) fits(kFontValue, step.got, learn::kWordsWidth, i);
            std::vector<std::string> reasons{step.why};
            for (int now = 0; step.tells && now < 4; ++now)
                for (int next = 0; next < 4; ++next) {
                    LearnFacts f;
                    f.pattern[0] = uint8_t(now), f.next[0] = uint8_t(next);
                    reasons.push_back(step.tells(f));
                }
            for (const std::string& why : reasons) {
                if (const char* const twin = TwinText(step.target))
                    CHECK(why.find(twin) != std::string::npos, "two buttons blink, and it does not say so: %s", step.say);
                const size_t cut = why.find('\n');
                CHECK(cut == why.rfind('\n'), "lesson %d has three lines: %s", i + 1, why.c_str());
                fits(kFontBody, why.substr(0, cut).c_str(), learn::kWordsWidth, i);
                if (cut != std::string::npos) fits(kFontBody, why.substr(cut + 1).c_str(), learn::kWordsWidth, i);
            }
        }
    }
    CHECK(wide == 0, "%d texts of the lessons are too wide", wide);
    for (const char* text : {"FROM THE SOUND", "KEEP MINE"})
        CHECK(TextWidth(kFontBodyBold, text) <= theme::kColumnW - theme::kInset, "%s: %d", text, TextWidth(kFontBodyBold, text));
}

// The title says one bar before that the song goes on, and says it again when it has.
static void TestSongNotice() {
    static AudioSnapshot audio;
    static PatternState pattern;
    pattern.playing = audio.seqPlaying = true;
    UiState s;
    s.audio = &audio;
    s.pattern = &pattern;
    PatternBankSummary& b = s.bank;
    b.songChain = true;
    b.sceneInSong = 0b0100101;  // 1, 3 and 6
    b.activeScene = 2;
    b.sceneBars[2] = 2;
    b.sceneStartStep = 100;
    uint8_t scene = 99;
    const auto at = [&](int step) { return audio.seqStep = 100 + step, song::NoticeOf(s, scene); };
    CHECK(at(0) == Notice::SongNow && scene == 2);
    CHECK(at(7) == Notice::SongNow && at(8) == Notice::None && at(15) == Notice::None);
    CHECK(at(16) == Notice::SongNext && scene == 5);
    CHECK(at(31) == Notice::SongNext && at(32) == Notice::None, "it is over, and the next one is not known yet");
    b.activeScene = 5;
    CHECK(at(20) == Notice::None && at(63) == Notice::SongNext && scene == 0, "four bars, and back to the first");
    b.sceneBars[5] = 1;
    CHECK(at(7) == Notice::SongNow && at(8) == Notice::SongNext);
    b.queuedScene = 3;
    CHECK(at(8) == Notice::None, "one was chosen, which its page shows");
    b.queuedScene = -1;
    b.sceneInSong = 1 << 5;
    CHECK(at(8) == Notice::None && at(0) == Notice::None, "a song of one scene goes round");
    b.sceneInSong = 0xFF;
    b.songChain = false;
    CHECK(at(8) == Notice::None);
    b.songChain = true;
    pattern.playing = audio.seqPlaying = false;
    CHECK(at(8) == Notice::None);
}

int main(int argc, char** argv) {
    TestLessonTexts();
    TestAlignment();
    TestStepAt();
    TestTouchedTitle();
    TestDrumsPage();
    TestCost();
    TestMissingTitle();
    TestSongNotice();
    constexpr unsigned kThreads = 23;
    std::thread random[kThreads];  // on one core this takes minutes with ThreadSanitizer
    static constexpr Overlay kStay[kThreads] = {Overlay::None, Overlay::None,     Overlay::None,       Overlay::None,
                                          Overlay::Step, Overlay::Song,     Overlay::Versions,   Overlay::Name,
                                          Overlay::Mute, Overlay::Snapshot, Overlay::Automation, Overlay::Copy,
                                          Overlay::Erase, Overlay::Missing, Overlay::Arpeggio,   Overlay::Sampling,
                                          Overlay::None, Overlay::Engines,  Overlay::Learn,      Overlay::Recording,
                                          Overlay::StripEffects, Overlay::None,
                                          Overlay::Song};
    // One has the Shift page, and the last two the card of a lesson.
    for (unsigned i = 0; i < kThreads; ++i)
        random[i] = std::thread(TestRandom, 7u + 1000u * i, kStay[i], i == 16, i >= 21);
    for (std::thread& t : random) t.join();
    if (argc > 1) {
        WritePictures(argv[1]);
        WriteLessons(argv[1]);
    }
    std::puts("ui_test ok");
}
