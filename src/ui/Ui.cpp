#include "ui/Ui.h"

#include <cstring>

#include "hal/Mk3Backend.h"
#include "ui/BrowserView.h"
#include "ui/FileView.h"
#include "ui/MacroView.h"
#include "ui/MixView.h"
#include "ui/PadView.h"
#include "ui/PatternView.h"
#include "ui/PerformView.h"
#include "ui/SamplerView.h"
#include "ui/SeqView.h"
#include "ui/SoundView.h"
#include "ui/TransportView.h"

namespace monad {

namespace {

constexpr Color kBackground = 0x090A0F;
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

int Voice(const UiState& s) { return s.audio ? s.audio->activeVoices >> s.track & 1 : 0; }

uint64_t HeaderLeftKey(const UiState& s, int) {
    return Key().Add(s.track).Add(s.engine).Add(s.muted).Add(Voice(s)).Add(sound::AutoBadge(s));
}
uint64_t EngineStripKey(const UiState& s, int) { return Key().Add(s.track).Add(s.engine); }
uint64_t TrackKey(const UiState& s, int) { return Key().Add(s.track); }
uint64_t ScopeKey(const UiState& s, int) {
    return Key().Add(s.track).Add(s.muted).Add(s.audio ? s.audio->sequence : 0u);
}
uint64_t FilterKey(const UiState& s, int) {
    return Key().Add(s.track).Add(s.params[kCutoff]).Add(s.params[kReso]);
}
uint64_t EnvelopeKey(const UiState& s, int) { return Key().Add(s.params[kDecay]); }
uint64_t EncoderKey(const UiState& s, int slot) {
    Key k;
    k.Add(s.track).Add(slot < 4 ? uint8_t(s.engine) : uint8_t(0)).Add(s.params[slot]).Add(s.touchedEncoder == slot)
        .Add(Automated(s, slot));
    if (s.engine == EngineId::SoundFont && slot < 2 && s.sampler) {
        const FontPresets& font = s.sampler->font;
        const FontPresets::Entry& entry = font.entries[FontPresetIndex(font, s.params[0], s.params[1])];
        k.Add(font.count > 0).Add(entry.bank).Add(entry.number);
    }
    return k;
}

Rect EncoderRect(int column) {
    return {column * sound::kEncoderW, sound::kEncoderTop, sound::kEncoderW, sound::kEncoderH};
}

const PatternState& SeqPat(const UiState& s) {
    static PatternState fallback;
    static bool initialized = false;
    if (!initialized) {
        InitDefaultPatterns(fallback);
        initialized = true;
    }
    return s.pattern ? *s.pattern : fallback;
}

uint32_t SeqStepOf(const UiState& s) { return s.audio ? s.audio->seqStep : 0u; }
bool SeqPlayingOf(const UiState& s) { return s.audio ? s.audio->seqPlaying : false; }

uint64_t SeqHeaderLeftKey(const UiState& s, int) {
    const PatternState& p = SeqPat(s);
    const SeqTrackPattern& trk = p.tracks[s.track];
    const int sel = s.selectedStep & (kSeqSteps - 1);
    const int len = trk.length > 0 ? int(trk.length) : 1;
    return Key()
        .Add(s.track)
        .Add(uint8_t(s.engine))
        .Add(trk.length)
        .Add(s.seqPage)
        .Add(sel)
        .Add(trk.steps[sel].note)
        .Add(trk.steps[sel].condA)
        .Add(trk.steps[sel].condB)
        .Add(trk.steps[sel].ratchet)
        .Add(LockCount(trk.steps[sel]) > 0)
        .Add(SeqPlayingOf(s))
        .Add(SeqPlayingOf(s) ? (SeqStepOf(s) % uint32_t(len)) : 0u);
}

uint64_t SeqStepGridKey(const UiState& s, int) {
    const PatternState& p = SeqPat(s);
    const SeqTrackPattern& trk = p.tracks[s.track];
    const int len = trk.length > 0 ? int(trk.length) : 1;
    Key k;
    k.Add(s.track).Add(trk.length).Add(s.selectedStep).Add(s.seqPage).Add(SeqPlayingOf(s));
    k.Add(SeqPlayingOf(s) ? (SeqStepOf(s) % uint32_t(len)) : 0u);
    for (int i = 0; i < kSeqSteps; ++i)
        k.Add(trk.steps[i].active)
            .Add(trk.steps[i].velocity)
            .Add(trk.steps[i].gate)
            .Add(trk.steps[i].prob)
            .Add(trk.steps[i].condB)
            .Add(trk.steps[i].ratchet)
            .Add(LockCount(trk.steps[i]) > 0);
    return k;
}

uint64_t SeqHeaderRightKey(const UiState& s, int) {
    const PatternState& p = SeqPat(s);
    return Key().Add(s.track).Add(int(p.bpm + 0.5f)).Add(int(p.swing * 100.0f + 0.5f)).Add(sound::AutoBadge(s));
}

uint64_t SeqMatrixKey(const UiState& s, int) {
    const PatternState& p = SeqPat(s);
    const bool playing = SeqPlayingOf(s);
    const uint32_t step = SeqStepOf(s);
    Key k;
    k.Add(s.track).Add(s.seqPage).Add(playing);
    for (int t = 0; t < kNumTracks; ++t) {
        const SeqTrackPattern& trk = p.tracks[t];
        const int len = trk.length > 0 ? int(trk.length) : 1;
        k.Add(trk.length).Add(playing ? (step % uint32_t(len)) : 0u);
        for (int i = 0; i < kSeqSteps; ++i) k.Add(trk.steps[i].active);
    }
    return k;
}

uint64_t SeqEuclidKey(const UiState& s, int) {
    const PatternState& p = SeqPat(s);
    const SeqTrackPattern& trk = p.tracks[s.track];
    const int len = trk.length > 0 ? int(trk.length) : 1;
    const bool playing = SeqPlayingOf(s);
    Key k;
    k.Add(s.track).Add(trk.length).Add(trk.euclidK).Add(playing);
    k.Add(playing ? (SeqStepOf(s) % uint32_t(len)) : 0u);
    for (int i = 0; i < kSeqSteps; ++i) k.Add(trk.steps[i].active);
    return k;
}

uint64_t SeqEncoderKey(const UiState& s, int slot) {
    const PatternState& p = SeqPat(s);
    const SeqTrackPattern& trk = p.tracks[s.track];
    const int sel = s.selectedStep & (kSeqSteps - 1);
    Key k;
    k.Add(s.track).Add(s.touchedEncoder == slot).Add(trk.length);  // STEP and both EUCLID knobs scale with it
    if (slot == 0) k.Add(sel);
    else if (slot == 1) k.Add(trk.steps[sel].velocity);
    else if (slot == 2) k.Add(trk.steps[sel].prob);
    else if (slot == 4) k.Add(trk.steps[sel].gate);
    else if (slot == 5) k.Add(p.swing);
    else if (slot == 6) k.Add(trk.euclidK);
    else if (slot == 7) k.Add(trk.euclidRotate);
    return k;
}

uint64_t PadHeaderLeftKey(const UiState& s, int) {
    return Key().Add(s.track).Add(uint8_t(s.padMode));
}
uint64_t PadLeftCardKey(const UiState& s, int) {
    return Key()
        .Add(s.track)
        .Add(uint8_t(s.padMode))
        .Add(s.brain.root)
        .Add(uint8_t(s.brain.scale))
        .Add(uint8_t(s.brain.chord))
        .Add(s.brain.followMask)
        .Add(s.fixedVel)
        .Add(s.fixedVelocity);
}
uint64_t PadHeaderRightKey(const UiState& s, int) {
    return Key().Add(s.track).Add(s.octave).Add(uint8_t(s.engine));
}
uint64_t PadGridKey(const UiState& s, int) {
    return Key()
        .Add(s.track)
        .Add(uint8_t(s.padMode))
        .Add(s.padMode == PadMode::Step ? s.seqPage : 0)
        .Add(s.octave)
        .Add(uint8_t(s.engine))
        .Add(s.brain.root)
        .Add(uint8_t(s.brain.scale))
        .Add(uint8_t(s.brain.chord));
}
uint64_t PadEncoderKey(const UiState& s, int slot) {
    return Key()
        .Add(s.track)
        .Add(s.touchedEncoder == slot)
        .Add(s.brain.root)
        .Add(uint8_t(s.brain.scale))
        .Add(uint8_t(s.brain.chord))
        .Add(s.brain.followMask)
        .Add(s.octave)
        .Add(s.fixedVel)
        .Add(s.fixedVelocity)
        .Add(uint8_t(s.engine));
}

bool TransportPlayingOf(const UiState& s) {
    return SeqPlayingOf(s) || (s.pattern && s.pattern->playing);
}

uint64_t TransportHeaderLeftKey(const UiState& s, int) {
    return Key().Add(s.track).Add(s.transportFocus);
}
uint64_t TransportTempoCardKey(const UiState& s, int) {
    const PatternState& p = SeqPat(s);
    return Key().Add(s.track).Add(p.bpm).Add(TransportPlayingOf(s));
}
uint64_t TransportStatusPillsKey(const UiState& s, int) {
    return Key().Add(s.rec).Add(s.follow).Add(TransportPlayingOf(s));
}
uint64_t TransportMetersCardKey(const UiState& s, int) {
    const PatternState& p = SeqPat(s);
    return Key().Add(s.track).Add(p.swing).Add(s.masterVolume).Add(s.noteRepeat).Add(uint8_t(s.repeatRate));
}
uint64_t TransportHeaderRightKey(const UiState& s, int) {
    return Key().Add(s.track).Add(uint8_t(s.repeatRate)).Add(s.noteRepeat);
}
uint64_t TransportRateStripKey(const UiState& s, int) {
    return Key().Add(s.track).Add(uint8_t(s.repeatRate)).Add(s.repeatGate).Add(s.repeatVel);
}
uint64_t TransportStripCardKey(const UiState& s, int) {
    return Key().Add(s.track).Add(uint8_t(s.stripMode)).Add(s.stripPos);
}
uint64_t TransportEncoderKey(const UiState& s, int slot) {
    const PatternState& p = SeqPat(s);
    Key k;
    k.Add(s.track).Add(s.touchedEncoder == slot);
    if (slot == 0) k.Add(p.bpm);
    else if (slot == 1) k.Add(p.swing);
    else if (slot == 2) k.Add(s.masterVolume);
    else if (slot == 3) k.Add(s.follow);
    else if (slot == 4) k.Add(uint8_t(s.repeatRate));
    else if (slot == 5) k.Add(s.repeatGate);
    else if (slot == 6) k.Add(s.repeatVel);
    else k.Add(uint8_t(s.stripMode));
    return k;
}

uint64_t PatternHeaderLeftKey(const UiState& s, int) {
    return Key().Add(s.track).Add(s.bank.activePat[s.track]).Add(s.lockActive);
}
uint64_t PatternGridKey(const UiState& s, int) {
    const PatternState& p = SeqPat(s);
    Key k;
    k.Add(s.track).Add(s.dupHeld).Add(p.tracks[s.track].length);
    for (int t = 0; t < kNumTracks; ++t) {
        k.Add(s.bank.activePat[t]).Add(s.bank.queuedPat[t]).Add(s.bank.filledMask[t]);
    }
    return k;
}
uint64_t PatternHeaderRightKey(const UiState& s, int) {
    return Key().Add(s.track).Add(uint8_t(s.bank.quantize)).Add(s.bank.songChain);
}
uint64_t PatternSceneGridKey(const UiState& s, int) {
    const PatternBankSummary& b = s.bank;
    Key k;
    k.Add(s.track).Add(b.activeScene).Add(b.queuedScene).Add(b.sceneFilledMask).Add(b.sceneInSong);
    k.Add(s.patternFocus).Add(b.editScene).Add(b.sceneMuted).Add(b.scenePattern).Add(b.sceneBars).Add(b.filledMask);
    return k;
}
uint64_t PatternEventsBarKey(const UiState& s, int) {
    const PatternState& p = SeqPat(s);
    const int sel = s.selectedStep & (kSeqSteps - 1);
    const SeqStep& st = p.tracks[s.track].steps[sel];
    return Key().Add(s.eventsMode).Add(s.track).Add(uint8_t(s.engine)).Add(sel).Add(st.locks);
}
uint64_t PatternEncoderKey(const UiState& s, int slot) {
    const PatternState& p = SeqPat(s);
    const int sel = s.selectedStep & (kSeqSteps - 1);
    const SeqStep& st = p.tracks[s.track].steps[sel];
    Key k;
    k.Add(s.track).Add(s.touchedEncoder == slot).Add(s.patternFocus);
    if (s.patternFocus == 1) {  // the value alone is not enough: the knob stops at 64 bars, the text does not
        if (slot == kSceneBars) k.Add(s.bank.sceneBars[s.bank.editScene & (kNumScenes - 1)]);
        return k.Add(slot).Add(SceneEncoderValue(slot, s.bank, s.track));
    }
    if (slot == 0) k.Add(s.bank.activePat[s.track]);
    else if (slot == 1) k.Add(p.tracks[s.track].length);
    else if (slot == 2) k.Add(s.bank.mutateAmount);
    else if (slot == 3) k.Add(s.bank.hasUndo);
    else if (slot == 4) k.Add(s.bank.activeScene);
    else if (slot == 5) k.Add(uint8_t(s.bank.quantize));
    else if (slot == 6) k.Add(s.bank.dupTarget);
    else k.Add(st.locks);
    return k;
}

const SamplerState& SamplerOf(const UiState& s) {
    static const SamplerState none;
    return s.sampler ? *s.sampler : none;
}
uint64_t SamplerHeaderLeftKey(const UiState& s, int) {
    const SamplerState& p = SamplerOf(s);
    return Key().Add(s.track).Add(s.muted).Add(s.engine).Add(s.params[2]).Add(p.name).Add(p.frames).Add(p.channels)
        .Add(p.font.count);
}
uint64_t SamplerHeaderRightKey(const UiState& s, int) { return Key().Add(s.track).Add(SamplerOf(s).folder).Add(sound::AutoBadge(s)); }
uint64_t SamplerWaveKey(const UiState& s, int) {
    const SamplerState& p = SamplerOf(s);
    Key k;
    k.Add(s.track).Add(s.muted).Add(s.engine).Add(s.params[0]).Add(s.params[1]).Add(s.params[2])
        .Add(p.frames).Add(p.overview).Add(p.font.count);
    if (p.font.count > 0) {
        const sampler::PresetRows rows = sampler::VisiblePresets(s);
        for (int i = rows.first; i < rows.end; ++i)
            k.Add(p.font.entries[i].bank).Add(p.font.entries[i].number).Add(p.font.entries[i].name);
    }
    return k;
}
uint64_t SamplerFilesKey(const UiState& s, int) {
    const SamplerState& p = SamplerOf(s);
    Key k;
    k.Add(s.track).Add(p.listRead).Add(p.folderFound).Add(p.rowCount).Add(p.selectedRow);
    for (int i = 0; i < p.rowCount; ++i) k.Add(p.rows[i].name).Add(p.rows[i].bytes);
    return k;
}
uint64_t SamplerPoolKey(const UiState& s, int browser) {
    const SamplerState& p = SamplerOf(s);
    const BrowserState& b = p.browser;
    return Key().Add(p.poolUsed).Add(p.poolLimit).Add(p.status).Add(p.loadTrack).Add(p.percent).Add(p.message)
        .Add(browser ? b.selected : p.selectedFile).Add(browser ? b.count[b.type] : p.fileCount);
}

uint64_t BrowserHeaderLeftKey(const UiState& s, int) {
    const BrowserState& b = SamplerOf(s).browser;
    return Key().Add(s.track).Add(b.type).Add(b.count);
}
uint64_t BrowserListKey(const UiState& s, int) {
    const SamplerState& p = SamplerOf(s);
    const BrowserState& b = p.browser;
    Key k;
    k.Add(s.track).Add(p.listRead).Add(p.folderFound).Add(b.type).Add(b.count[b.type] > 0)
        .Add(b.rowCount).Add(b.selectedRow);
    if (b.rowCount == 0) k.Add(b.preview).Add(b.message);
    for (int i = 0; i < b.rowCount; ++i) k.Add(b.rows[i].name).Add(b.rows[i].bytes);
    return k;
}
uint64_t BrowserDetailsKey(const UiState& s, int) {
    const SamplerState& p = SamplerOf(s);
    const BrowserState& b = p.browser;
    Key k;
    k.Add(s.track).Add(s.engine).Add(p.name).Add(p.frames).Add(p.font.count).Add(b.preview).Add(b.message);
    k.Add(b.rowCount).Add(b.selectedRow).Add(b.type).Add(b.bank).Add(p.patch);
    if (b.selectedRow < b.rowCount) k.Add(b.rows[b.selectedRow].name);
    return k;
}
uint64_t FileHeaderLeftKey(const UiState& s, int) {
    const ProjectState& p = SamplerOf(s).project;
    return Key().Add(s.track).Add(p.count).Add(p.status).Add(p.message);
}
uint64_t FileHeaderRightKey(const UiState& s, int) {
    const ProjectState& p = SamplerOf(s).project;
    return Key().Add(s.track).Add(p.name).Add(p.folder);
}
uint64_t FileListKey(const UiState& s, int) {
    const ProjectState& p = SamplerOf(s).project;
    Key k;
    k.Add(s.track).Add(p.listRead).Add(p.rowCount).Add(p.selectedRow);
    for (int i = 0; i < p.rowCount; ++i) k.Add(p.rows[i].name).Add(p.rows[i].bytes);
    return k;
}
uint64_t FileTracksKey(const UiState& s, int) {
    Key k;
    for (const ProjectState::Track& track : SamplerOf(s).project.tracks) k.Add(track.engine).Add(track.file).Add(track.load);
    return k;
}
uint64_t FileEncoderKey(const UiState& s, int slot) {
    const ProjectState& p = SamplerOf(s).project;
    return Key().Add(s.track).Add(slot == 0 && s.touchedEncoder == 0).Add(p.selected).Add(p.count);
}
uint64_t MixChannelKey(const UiState& s, int track) {
    const mix::Channel c = mix::ChannelOf(s, track);
    return Key().Add(c.meter).Add(c.level).Add(c.pan).Add(c.selected).Add(c.silent).Add(c.solo);
}
uint64_t MixHeaderLeftKey(const UiState& s, int) { return Key().Add(s.track).Add(sound::AutoBadge(s)); }
uint64_t MixBarKey(const UiState& s, int bar) { return Key().Add(s.track).Add(mix::BarLength(s, bar)); }
uint64_t MixEncoderKey(const UiState& s, int slot) {
    char text[16] = {};
    mix::FormatParam(slot, s, text, sizeof text);
    return Key().Add(s.track).Add(s.touchedEncoder == slot).Add(mix::EncoderValue(slot, s)).Add(text)
        .Add(mix::KnobAutomated(slot, s));
}
uint64_t MixHeaderRightKey(const UiState& s, int) {
    return Key().Add(s.track).Add(s.fxPage).Add(FxModeIndex(s.fx[kFxMode])).Add(mix::RepeatMs(s))
        .Add(PumpSource(s.fx[kPumpSource]));
}
uint64_t MixPictureKey(const UiState& s, int) {
    Key k;
    k.Add(s.track).Add(s.fxPage < 2);
    if (s.fxPage < 2)
        for (int i = kFxPosition; i <= kFxTexture; ++i) k.Add(s.fx[i]);
    else if (s.fxPage == mix::kPumpPage)
        k.Add(s.fxPage).Add(s.pump[s.track]).Add(PumpSource(s.fx[kPumpSource])).Add(s.fx[kPumpRelease]).Add(mix::RepeatMs(s));
    else
        k.Add(mix::RepeatMs(s)).Add(s.fx[kDelayFeedback]).Add(s.fx[kDelayWidth]);
    return k.Add(FreezeOn(s.fx[kFxFreeze]));
}
uint64_t MacroHeaderKey(const UiState& s, int) { return Key().Add(s.track).Add(s.macros.selected); }
uint64_t MacroColumnKey(const UiState& s, int i) {
    const Macro& m = s.macros.macros[i];
    Key k;
    k.Add(s.track).Add(s.macros.selected == i).Add(m.count);
    for (int t = 0; t < m.count; ++t)
        k.Add(m.targets[t].track).Add(m.targets[t].slot).Add(s.engines[m.targets[t].track]).Add(m.targets[t].depth);
    return k;
}
uint64_t MacroRowKey(const UiState& s, int target) {
    const macro::Row row = macro::RowOf(s, target);
    const MacroTarget& t = s.macros.macros[s.macros.selected].targets[target];
    return Key().Add(row.used).Add(row.knob).Add(row.from).Add(row.to).Add(t.track).Add(t.slot).Add(s.engines[t.track]);
}
uint64_t MacroHelpKey(const UiState&, int) { return Key(); }
uint64_t MacroEncoderKey(const UiState& s, int slot) {
    Key k;
    k.Add(s.track).Add(s.touchedEncoder == slot).Add(macro::EncoderValue(slot, s));
    if (slot < 4) return k;
    const Macro& m = s.macros.macros[s.macros.selected];
    const MacroTarget& t = m.targets[slot - 4];
    return k.Add(slot - 4 < m.count).Add(t.track).Add(t.slot).Add(s.engines[t.track]);
}
uint64_t PerformPadKey(const UiState& s, int pad) { return Key().Add(s.throwHeld >> pad & 1); }
uint64_t PerformAmountKey(const UiState& s, int) { return Key().Add(s.track).Add(s.throwAmount); }
uint64_t FileHelpKey(const UiState&, int) { return Key(); }
uint64_t BrowserEncoderKey(const UiState& s, int slot) {
    const BrowserState& b = SamplerOf(s).browser;
    char text[16] = {};
    browser::FormatParam(slot, b, s.track, text, sizeof text);
    return Key().Add(s.track).Add(s.touchedEncoder == slot).Add(browser::EncoderValue(slot, b, s.track)).Add(text);
}

}  // namespace

const Ui::Page& Ui::PageFor(const UiState& state, int screen) {
    const View view = state.view;
    const Overlay overlay = state.overlay;
    static const Page patternPages[2] = {
        {{{pat::kHeader, pat::DrawHeaderLeft, PatternHeaderLeftKey, 0},
          {pat::kPatternGrid, pat::DrawPatternGrid, PatternGridKey, 0},
          {EncoderRect(0), pat::DrawEncoder, PatternEncoderKey, 0},
          {EncoderRect(1), pat::DrawEncoder, PatternEncoderKey, 1},
          {EncoderRect(2), pat::DrawEncoder, PatternEncoderKey, 2},
          {EncoderRect(3), pat::DrawEncoder, PatternEncoderKey, 3}},
         6},
        {{{pat::kHeader, pat::DrawHeaderRight, PatternHeaderRightKey, 0},
          {pat::kSceneGrid, pat::DrawSceneGrid, PatternSceneGridKey, 0},
          {pat::kEventsBar, pat::DrawEventsBar, PatternEventsBarKey, 0},
          {EncoderRect(0), pat::DrawEncoder, PatternEncoderKey, 4},
          {EncoderRect(1), pat::DrawEncoder, PatternEncoderKey, 5},
          {EncoderRect(2), pat::DrawEncoder, PatternEncoderKey, 6},
          {EncoderRect(3), pat::DrawEncoder, PatternEncoderKey, 7}},
         7},
    };
    static const Page transportPages[2] = {
        {{{transport::kHeader, transport::DrawHeaderLeft, TransportHeaderLeftKey, 0},
          {transport::kTempoCard, transport::DrawTempoCard, TransportTempoCardKey, 0},
          {transport::kStatusPills, transport::DrawStatusPills, TransportStatusPillsKey, 0},
          {transport::kMetersCard, transport::DrawMetersCard, TransportMetersCardKey, 0},
          {EncoderRect(0), transport::DrawEncoder, TransportEncoderKey, 0},
          {EncoderRect(1), transport::DrawEncoder, TransportEncoderKey, 1},
          {EncoderRect(2), transport::DrawEncoder, TransportEncoderKey, 2},
          {EncoderRect(3), transport::DrawEncoder, TransportEncoderKey, 3}},
         8},
        {{{transport::kHeader, transport::DrawHeaderRight, TransportHeaderRightKey, 0},
          {transport::kRateStrip, transport::DrawRateStrip, TransportRateStripKey, 0},
          {transport::kStripCard, transport::DrawStripCard, TransportStripCardKey, 0},
          {EncoderRect(0), transport::DrawEncoder, TransportEncoderKey, 4},
          {EncoderRect(1), transport::DrawEncoder, TransportEncoderKey, 5},
          {EncoderRect(2), transport::DrawEncoder, TransportEncoderKey, 6},
          {EncoderRect(3), transport::DrawEncoder, TransportEncoderKey, 7}},
         7},
    };
    static const Page padPages[2] = {
        {{{pad::kHeader, pad::DrawHeaderLeft, PadHeaderLeftKey, 0},
          {pad::kLeftCard, pad::DrawLeftCard, PadLeftCardKey, 0},
          {EncoderRect(0), pad::DrawEncoder, PadEncoderKey, 0},
          {EncoderRect(1), pad::DrawEncoder, PadEncoderKey, 1},
          {EncoderRect(2), pad::DrawEncoder, PadEncoderKey, 2},
          {EncoderRect(3), pad::DrawEncoder, PadEncoderKey, 3}},
         6},
        {{{pad::kHeader, pad::DrawHeaderRight, PadHeaderRightKey, 0},
          {pad::kPadGrid, pad::DrawPadGrid, PadGridKey, 0},
          {EncoderRect(0), pad::DrawEncoder, PadEncoderKey, 4},
          {EncoderRect(1), pad::DrawEncoder, PadEncoderKey, 5},
          {EncoderRect(2), pad::DrawEncoder, PadEncoderKey, 6},
          {EncoderRect(3), pad::DrawEncoder, PadEncoderKey, 7}},
         6},
    };
    static const Page soundPages[2] = {
        {{{sound::kHeader, sound::DrawHeaderLeft, HeaderLeftKey, 0},
          {sound::kEngineStrip, sound::DrawEngineStrip, EngineStripKey, 0},
          {sound::kScope, sound::DrawScope, ScopeKey, 0},
          {EncoderRect(0), sound::DrawEncoder, EncoderKey, 0},
          {EncoderRect(1), sound::DrawEncoder, EncoderKey, 1},
          {EncoderRect(2), sound::DrawEncoder, EncoderKey, 2},
          {EncoderRect(3), sound::DrawEncoder, EncoderKey, 3}},
         7},
        {{{sound::kHeader, sound::DrawHeaderRight, TrackKey, 0},
          {sound::kFilter, sound::DrawFilter, FilterKey, 0},
          {sound::kEnvelope, sound::DrawEnvelope, EnvelopeKey, 0},
          {EncoderRect(0), sound::DrawEncoder, EncoderKey, 4},
          {EncoderRect(1), sound::DrawEncoder, EncoderKey, 5},
          {EncoderRect(2), sound::DrawEncoder, EncoderKey, 6},
          {EncoderRect(3), sound::DrawEncoder, EncoderKey, 7}},
         7},
    };
    static const Page seqPages[2] = {
        {{{seq::kHeader, seq::DrawHeaderLeft, SeqHeaderLeftKey, 0},
          {seq::kStepGrid, seq::DrawStepGrid, SeqStepGridKey, 0},
          {EncoderRect(0), seq::DrawEncoder, SeqEncoderKey, 0},
          {EncoderRect(1), seq::DrawEncoder, SeqEncoderKey, 1},
          {EncoderRect(2), seq::DrawEncoder, SeqEncoderKey, 2},
          {EncoderRect(3), seq::DrawEncoder, SeqEncoderKey, 3}},
         6},
        {{{seq::kHeader, seq::DrawHeaderRight, SeqHeaderRightKey, 0},
          {seq::kMatrix, seq::DrawMatrix, SeqMatrixKey, 0},
          {seq::kEuclidRing, seq::DrawEuclidRing, SeqEuclidKey, 0},
          {EncoderRect(0), seq::DrawEncoder, SeqEncoderKey, 4},
          {EncoderRect(1), seq::DrawEncoder, SeqEncoderKey, 5},
          {EncoderRect(2), seq::DrawEncoder, SeqEncoderKey, 6},
          {EncoderRect(3), seq::DrawEncoder, SeqEncoderKey, 7}},
         7},
    };
    static const Page samplerPages[2] = {
        {{{sampler::kHeader, sampler::DrawHeaderLeft, SamplerHeaderLeftKey, 0},
          {sampler::kWave, sampler::DrawWave, SamplerWaveKey, 0},
          {EncoderRect(0), sound::DrawEncoder, EncoderKey, 0},
          {EncoderRect(1), sound::DrawEncoder, EncoderKey, 1},
          {EncoderRect(2), sound::DrawEncoder, EncoderKey, 2},
          {EncoderRect(3), sound::DrawEncoder, EncoderKey, 3}},
         6},
        {{{sampler::kHeader, sampler::DrawHeaderRight, SamplerHeaderRightKey, 0},
          {sampler::kFiles, sampler::DrawFiles, SamplerFilesKey, 0},
          {sampler::kPool, sampler::DrawPool, SamplerPoolKey, 0},
          {EncoderRect(0), sound::DrawEncoder, EncoderKey, 4},
          {EncoderRect(1), sound::DrawEncoder, EncoderKey, 5},
          {EncoderRect(2), sound::DrawEncoder, EncoderKey, 6},
          {EncoderRect(3), sound::DrawEncoder, EncoderKey, 7}},
         7},
    };
    static const Page browserPages[2] = {
        {{{browser::kHeader, browser::DrawHeaderLeft, BrowserHeaderLeftKey, 0},
          {browser::kList, browser::DrawList, BrowserListKey, 0},
          {EncoderRect(0), browser::DrawEncoder, BrowserEncoderKey, 0},
          {EncoderRect(1), browser::DrawEncoder, BrowserEncoderKey, 1},
          {EncoderRect(2), browser::DrawEncoder, BrowserEncoderKey, 2},
          {EncoderRect(3), browser::DrawEncoder, BrowserEncoderKey, 3}},
         6},
        {{{browser::kHeader, browser::DrawHeaderRight, SamplerHeaderRightKey, 0},
          {browser::kDetails, browser::DrawDetails, BrowserDetailsKey, 0},
          {sampler::kPool, sampler::DrawPool, SamplerPoolKey, 1},
          {EncoderRect(0), browser::DrawEncoder, BrowserEncoderKey, 4},
          {EncoderRect(1), browser::DrawEncoder, BrowserEncoderKey, 5},
          {EncoderRect(2), browser::DrawEncoder, BrowserEncoderKey, 6},
          {EncoderRect(3), browser::DrawEncoder, BrowserEncoderKey, 7}},
         7},
    };
    static const Page filePages[2] = {
        {{{file::kHeader, file::DrawHeaderLeft, FileHeaderLeftKey, 0},
          {file::kList, file::DrawList, FileListKey, 0},
          {EncoderRect(0), file::DrawEncoder, FileEncoderKey, 0},
          {EncoderRect(1), file::DrawEncoder, FileEncoderKey, 1},
          {EncoderRect(2), file::DrawEncoder, FileEncoderKey, 2},
          {EncoderRect(3), file::DrawEncoder, FileEncoderKey, 3}},
         6},
        {{{file::kHeader, file::DrawHeaderRight, FileHeaderRightKey, 0},
          {file::kTracks, file::DrawTracks, FileTracksKey, 0},
          {file::kHelp, file::DrawHelp, FileHelpKey, 0}},
         3},
    };
    static const Page macroPages[2] = {
        {{{macro::kHeader, macro::DrawHeaderLeft, MacroHeaderKey, 0},
          {macro::ColumnRect(0), macro::DrawColumn, MacroColumnKey, 0},
          {macro::ColumnRect(1), macro::DrawColumn, MacroColumnKey, 1},
          {macro::ColumnRect(2), macro::DrawColumn, MacroColumnKey, 2},
          {macro::ColumnRect(3), macro::DrawColumn, MacroColumnKey, 3},
          {EncoderRect(0), macro::DrawEncoder, MacroEncoderKey, 0},
          {EncoderRect(1), macro::DrawEncoder, MacroEncoderKey, 1},
          {EncoderRect(2), macro::DrawEncoder, MacroEncoderKey, 2},
          {EncoderRect(3), macro::DrawEncoder, MacroEncoderKey, 3}},
         9},
        {{{macro::kHeader, macro::DrawHeaderRight, MacroHeaderKey, 0},
          {macro::RowRect(0), macro::DrawRow, MacroRowKey, 0},
          {macro::RowRect(1), macro::DrawRow, MacroRowKey, 1},
          {macro::RowRect(2), macro::DrawRow, MacroRowKey, 2},
          {macro::RowRect(3), macro::DrawRow, MacroRowKey, 3},
          {macro::kHelp, macro::DrawHelp, MacroHelpKey, 0},
          {EncoderRect(0), macro::DrawEncoder, MacroEncoderKey, 4},
          {EncoderRect(1), macro::DrawEncoder, MacroEncoderKey, 5},
          {EncoderRect(2), macro::DrawEncoder, MacroEncoderKey, 6},
          {EncoderRect(3), macro::DrawEncoder, MacroEncoderKey, 7}},
         10},
    };
    static const Page mixPages[2] = {
        {{{mix::kHeader, mix::DrawHeaderLeft, MixHeaderLeftKey, 0},
          {mix::ChannelRect(0), mix::DrawChannel, MixChannelKey, 0},
          {mix::ChannelRect(1), mix::DrawChannel, MixChannelKey, 1},
          {mix::ChannelRect(2), mix::DrawChannel, MixChannelKey, 2},
          {mix::ChannelRect(3), mix::DrawChannel, MixChannelKey, 3},
          {mix::ChannelRect(4), mix::DrawChannel, MixChannelKey, 4},
          {mix::ChannelRect(5), mix::DrawChannel, MixChannelKey, 5},
          {mix::ChannelRect(6), mix::DrawChannel, MixChannelKey, 6},
          {mix::ChannelRect(7), mix::DrawChannel, MixChannelKey, 7},
          {EncoderRect(0), mix::DrawEncoder, MixEncoderKey, 0},
          {EncoderRect(1), mix::DrawEncoder, MixEncoderKey, 1},
          {EncoderRect(2), mix::DrawEncoder, MixEncoderKey, 2},
          {EncoderRect(3), mix::DrawEncoder, MixEncoderKey, 3}},
         13},
        {{{mix::kHeader, mix::DrawHeaderRight, MixHeaderRightKey, 0},
          {mix::BarRect(0), mix::DrawBar, MixBarKey, 0},
          {mix::BarRect(1), mix::DrawBar, MixBarKey, 1},
          {mix::BarRect(2), mix::DrawBar, MixBarKey, 2},
          {EncoderRect(0), mix::DrawEncoder, MixEncoderKey, 4},
          {EncoderRect(1), mix::DrawEncoder, MixEncoderKey, 5},
          {EncoderRect(2), mix::DrawEncoder, MixEncoderKey, 6},
          {EncoderRect(3), mix::DrawEncoder, MixEncoderKey, 7}},
         8},
    };
    static const Page effectPage = {{{mix::kHeader, mix::DrawHeaderRight, MixHeaderRightKey, 0},
                                     {mix::kPicture, mix::DrawPicture, MixPictureKey, 0},
                                     {EncoderRect(0), mix::DrawEncoder, MixEncoderKey, 4},
                                     {EncoderRect(1), mix::DrawEncoder, MixEncoderKey, 5},
                                     {EncoderRect(2), mix::DrawEncoder, MixEncoderKey, 6},
                                     {EncoderRect(3), mix::DrawEncoder, MixEncoderKey, 7}},
                                    6};
    static const Page performPage = {{{perform::kHeader, perform::DrawHeader, TrackKey, 0},
                                      {perform::PadRect(0), perform::DrawPad, PerformPadKey, 0},
                                      {perform::PadRect(1), perform::DrawPad, PerformPadKey, 1},
                                      {perform::PadRect(2), perform::DrawPad, PerformPadKey, 2},
                                      {perform::PadRect(3), perform::DrawPad, PerformPadKey, 3},
                                      {perform::PadRect(4), perform::DrawPad, PerformPadKey, 4},
                                      {perform::PadRect(5), perform::DrawPad, PerformPadKey, 5},
                                      {perform::PadRect(6), perform::DrawPad, PerformPadKey, 6},
                                      {perform::PadRect(7), perform::DrawPad, PerformPadKey, 7},
                                      {perform::PadRect(8), perform::DrawPad, PerformPadKey, 8},
                                      {perform::PadRect(9), perform::DrawPad, PerformPadKey, 9},
                                      {perform::PadRect(10), perform::DrawPad, PerformPadKey, 10},
                                      {perform::PadRect(11), perform::DrawPad, PerformPadKey, 11},
                                      {perform::PadRect(12), perform::DrawPad, PerformPadKey, 12},
                                      {perform::PadRect(13), perform::DrawPad, PerformPadKey, 13},
                                      {perform::PadRect(14), perform::DrawPad, PerformPadKey, 14},
                                      {perform::PadRect(15), perform::DrawPad, PerformPadKey, 15},
                                      {perform::kAmount, perform::DrawAmount, PerformAmountKey, 0}},
                                     18};
    if (state.perform && screen == 1) return performPage;
    if (overlay == Overlay::Pad) return padPages[screen];
    if (overlay == Overlay::Transport) return transportPages[screen];
    if (overlay == Overlay::Pattern) return patternPages[screen];
    if (overlay == Overlay::Browser) return browserPages[screen];
    if (overlay == Overlay::File) return filePages[screen];
    if (overlay == Overlay::Macro) return macroPages[screen];
    if (view == View::Sound) return soundPages[screen];
    if (view == View::Seq) return seqPages[screen];
    if (view == View::Sampler) return samplerPages[screen];
    return screen == 1 && state.fxPage != mix::kReturnsPage ? effectPage : mixPages[screen];
}

Ui::Ui()
    : now_{Framebuffer(kScreenW, kScreenH), Framebuffer(kScreenW, kScreenH)},
      sent_{Framebuffer(kScreenW, kScreenH), Framebuffer(kScreenW, kScreenH)} {}

void Ui::Invalidate() {
    sentValid_ = false;
    shownView_ = -1;
}

bool Ui::Render(const UiState& state, Mk3Backend& panel, FrameStats* stats) {
    const bool newView = int(state.view) != shownView_ || state.overlay != shownOverlay_ ||
                         state.fxPage != shownFxPage_ || state.perform != shownPerform_;
    shownView_ = int(state.view);
    shownOverlay_ = state.overlay;
    shownFxPage_ = state.fxPage;
    shownPerform_ = state.perform;

    for (int screen = 0; screen < 2; ++screen) {
        Framebuffer &now = now_[screen], &sent = sent_[screen];
        const Page& page = PageFor(state, screen);
        DirtyRects dirty;

        if (newView) {
            now.ResetClip();
            now.Fill(kFullScreen, kBackground);
        }
        for (int i = 0; i < page.count; ++i) {
            const Widget& w = page.widgets[i];
            const uint64_t key = w.key(state, w.index);
            if (!newView && key == keys_[screen][i]) continue;
            keys_[screen][i] = key;
            now.SetClip(w.area);
            w.draw(now, state, w.index);
            if (!newView && sentValid_) dirty.Add(ChangedArea(now, sent, w.area));
        }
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
