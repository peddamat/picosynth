#include "hal/linux/Mk3Protocol.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace monad {

namespace {

// The nearest to kTrackColors.
constexpr uint8_t kTrackPalette[8] = {
    10,  // turquoise, the nearest to sky blue
    2,   // orange. Red would look like recording
    13,  // violet
    7,   // green
    5,   // yellow
    15,  // magenta
    11,  // blue
    8,   // mint
};

constexpr uint8_t kWhitePalette = 17;

void PushButton(Button button, std::vector<InputEvent>& out, float value = 1.0f) {
    out.push_back({InputEvent::Type::Button, uint8_t(button), value});
}

void PushBe16(std::vector<uint8_t>& out, uint16_t value) {
    out.push_back(uint8_t((value >> 8) & 0xFFu));
    out.push_back(uint8_t(value & 0xFFu));
}

void PushBe24(std::vector<uint8_t>& out, uint32_t value) {
    out.push_back(uint8_t((value >> 16) & 0xFFu));
    out.push_back(uint8_t((value >> 8) & 0xFFu));
    out.push_back(uint8_t(value & 0xFFu));
}

void PushPair(std::vector<uint8_t>& out, uint32_t pair) {
    out.push_back(uint8_t((pair >> 24) & 0xFFu));
    out.push_back(uint8_t((pair >> 16) & 0xFFu));
    out.push_back(uint8_t((pair >> 8) & 0xFFu));
    out.push_back(uint8_t(pair & 0xFFu));
}

void FlushRawPairs(const std::vector<uint32_t>& pairs, size_t start, size_t end, std::vector<uint8_t>& out) {
    constexpr size_t kMaxChunk = 0xFFFFFFu;
    while (start < end) {
        const size_t chunk = std::min(end - start, kMaxChunk);
        out.push_back(0x00);
        PushBe24(out, uint32_t(chunk));
        for (size_t k = 0; k < chunk; ++k) {
            PushPair(out, pairs[start + k]);
        }
        start += chunk;
    }
}

}  // namespace

void Mk3HidDecoder::Reset() {
    hasBaseline_ = false;
    prevButtons_.fill(0);
    prevTouch_ = 0;
    prevNav_ = 0;
    prevStrip_ = 0;
    prevEnc_.fill(0);
    octave_ = 2;
    heldPadNote_.fill(-1);
}

void Mk3HidDecoder::Feed(const uint8_t* data, size_t len, bool seqView, std::vector<InputEvent>& out) {
    if (!data || len == 0) return;

    if (data[0] == 0x01) {
        if (len >= 42) DecodeControls(data, out);
        return;
    }

    if (len == 64 && data[0] == 0x02) {
        DecodePads(data, seqView, out);
    } else if (len == 128) {
        if (data[0] == 0x02) DecodePads(data, seqView, out);
        if (data[64] == 0x02) DecodePads(data + 64, seqView, out);
    }
}

void Mk3HidDecoder::DecodeControls(const uint8_t* data, std::vector<InputEvent>& out) {
    auto rising = [&](int byteIdx) -> uint8_t {
        return uint8_t(data[byteIdx] & uint8_t(~prevButtons_[size_t(byteIdx - 1)]));
    };
    auto falling = [&](int byteIdx) -> uint8_t {
        return uint8_t(prevButtons_[size_t(byteIdx - 1)] & uint8_t(~data[byteIdx]));
    };

    const uint8_t r1 = rising(1);
    const uint8_t f1 = falling(1);
    const uint8_t r2 = rising(2);
    const uint8_t r3 = rising(3);
    const uint8_t r4 = rising(4);
    const uint8_t r5 = rising(5);
    const uint8_t f5 = falling(5);
    const uint8_t r6 = rising(6);
    const uint8_t f6 = falling(6);
    const uint8_t r7 = rising(7);
    const uint8_t r8 = rising(8);
    const uint8_t r9 = rising(9);
    const bool shift = (data[1] & 0x40u) != 0;

    if ((r1 & 0x40u) != 0) PushButton(Button::Shift, out, 1.0f);
    if ((f1 & 0x40u) != 0) PushButton(Button::Shift, out, 0.0f);

    if ((r9 & 0x01u) != 0) PushButton(Button::ViewSound, out);
    if ((r9 & 0x02u) != 0) PushButton(Button::ViewSeq, out);
    if ((r9 & 0x04u) != 0) PushButton(Button::ViewSampler, out);
    if ((r9 & 0x08u) != 0) PushButton(Button::ViewMix, out);
    if ((r9 & 0x10u) != 0) PushButton(Button::Play, out);
    if ((r9 & 0x20u) != 0) PushButton(Button::Engine, out);
    if ((r9 & 0x40u) != 0) PushButton(Button::Mute, out);

    // Transport / Mix / Mode column shortcuts.
    if ((r6 & 0x01u) != 0) PushButton(Button::StripPerform, out, 1.0f);
    if ((f6 & 0x01u) != 0) PushButton(Button::StripPerform, out, 0.0f);
    if ((r6 & 0x02u) != 0) PushButton(Button::Restart, out);
    if ((r6 & 0x04u) != 0) PushButton(Button::Erase, out, 1.0f);
    if ((f6 & 0x04u) != 0) PushButton(Button::Erase, out, 0.0f);
    if ((r6 & 0x08u) != 0) PushButton(Button::Tap, out);
    if ((r6 & 0x10u) != 0) PushButton(Button::Follow, out);
    if ((r6 & 0x20u) != 0) PushButton(Button::Play, out);
    if ((r6 & 0x40u) != 0) PushButton(Button::Rec, out);
    if ((r6 & 0x80u) != 0) PushButton(Button::Stop, out);

    if ((r3 & 0x01u) != 0) PushButton(Button::StripNotes, out);
    if ((r3 & 0x02u) != 0) PushButton(Button::Volume, out);
    if ((r3 & 0x04u) != 0) PushButton(Button::Swing, out);
    if ((r3 & 0x08u) != 0) PushButton(Button::Tempo, out);
    if ((r3 & 0x10u) != 0) PushButton(Button::NoteRepeat, out);
    if ((r3 & 0x20u) != 0) PushButton(Button::Lock, out);

    if ((r5 & 0x02u) != 0) PushButton(Button::Variation, out);
    if ((r5 & 0x04u) != 0) PushButton(Button::Duplicate, out, 1.0f);
    if ((f5 & 0x04u) != 0) PushButton(Button::Duplicate, out, 0.0f);
    if ((r5 & 0x08u) != 0) PushButton(Button::Select, out);
    if ((r5 & 0x40u) != 0) PushButton(Button::StripPitch, out);
    if ((r5 & 0x80u) != 0) PushButton(Button::StripMod, out);

    if ((r7 & 0x20u) != 0) PushButton(Button::Engine, out);
    if ((r5 & 0x20u) != 0) PushButton(Button::Mute, out);
    if ((r5 & 0x10u) != 0) PushButton(Button::Solo, out);
    if ((r8 & 0x01u) != 0) PushButton(Button::ViewSound, out);    // CHANNEL
    if ((r7 & 0x10u) != 0) PushButton(Button::ViewMix, out);      // MIXER
    if ((r7 & 0x08u) != 0) PushButton(Button::ViewSampler, out);  // SAMPLING
    if ((r8 & 0x02u) != 0) PushButton(Button::ViewSeq, out);      // ARRANGER
    if ((r8 & 0x04u) != 0) PushButton(Button::Browser, out);
    if ((r8 & 0x10u) != 0) PushButton(Button::File, out);
    if ((r8 & 0x20u) != 0) PushButton(Button::Auto, out);
    if ((r7 & 0x01u) != 0) PushButton(Button::Macro, out);

    // Pad mode row + Fixed Velocity + Scene/Pattern/Events.
    if ((r4 & 0x01u) != 0) PushButton(Button::PadMode, out);
    if ((r4 & 0x02u) != 0) PushButton(Button::Keyboard, out);
    if ((r4 & 0x04u) != 0) PushButton(Button::Chords, out);
    if ((r4 & 0x08u) != 0) PushButton(Button::StepMode, out);
    if ((r4 & 0x10u) != 0) PushButton(Button::FixedVel, out);
    if ((r4 & 0x20u) != 0) PushButton(Button::Scene, out);
    if ((r4 & 0x40u) != 0) PushButton(Button::Pattern, out);
    if ((r4 & 0x80u) != 0) PushButton(Button::Events, out);

    for (int i = 0; i < 8; ++i) {
        if ((r2 & uint8_t(1u << i)) != 0) {
            out.push_back({InputEvent::Type::Button, uint8_t(int(Button::Track1) + i), 1.0f});
        }
    }

    // Arrows: the page of steps (Shift switches to Octave). Tracks are on the 4D encoder and the group buttons.
    if ((r8 & 0x08u) != 0) PushButton(shift ? Button::OctaveDown : Button::PagePrev, out);
    if ((r7 & 0x04u) != 0) PushButton(shift ? Button::OctaveUp : Button::PageNext, out);

    // 4D directional push encoder.
    if ((r1 & 0x01u) != 0) PushButton(Button::NavPush, out);
    if ((r1 & 0x20u) != 0) PushButton(Button::PrevTrack, out);
    if ((r1 & 0x08u) != 0) PushButton(Button::NextTrack, out);
    if ((r1 & 0x04u) != 0) PushButton(Button::OctaveUp, out);
    if ((r1 & 0x10u) != 0) PushButton(Button::OctaveDown, out);

    for (int b = 1; b <= 10; ++b) {
        prevButtons_[size_t(b - 1)] = data[b];
    }

    const uint8_t touch = data[10];
    const uint8_t touchDiff = uint8_t(touch ^ prevTouch_);
    if (touchDiff != 0) {
        for (int i = 0; i < 8; ++i) {
            const uint8_t mask = uint8_t(1u << (7 - i));
            if ((touchDiff & mask) != 0) {
                const bool touched = (touch & mask) != 0;
                out.push_back({InputEvent::Type::EncoderTouch, uint8_t(i), touched ? 1.0f : 0.0f});
            }
        }
        prevTouch_ = touch;
    }

    const uint8_t nav = uint8_t(data[11] & 0x0Fu);
    const uint16_t strip = uint16_t(data[30]) | uint16_t(uint16_t(data[31]) << 8);
    if (!hasBaseline_) {
        prevNav_ = nav;
        prevStrip_ = strip > 1024u ? 1024u : strip;
        for (int i = 0; i < 8; ++i) {
            const size_t off = 12 + size_t(i) * 2;
            prevEnc_[size_t(i)] = uint16_t(data[off]) | uint16_t(uint16_t(data[off + 1]) << 8);
        }
        hasBaseline_ = true;
        return;
    }

    const uint16_t clampedStrip = strip > 1024u ? 1024u : strip;
    if (clampedStrip == 0 && prevStrip_ != 0) {
        prevStrip_ = 0;
        out.push_back({InputEvent::Type::StripTouch, 0, -1.0f});
    } else if (clampedStrip > 0 && (prevStrip_ == 0 || std::abs(int(clampedStrip) - int(prevStrip_)) >= 4)) {
        prevStrip_ = clampedStrip;
        const float pos = std::min(1.0f, std::max(0.0f, float(clampedStrip - 1) / 1023.0f));
        out.push_back({InputEvent::Type::StripTouch, 0, pos});
    }

    int navDelta = int(nav) - int(prevNav_);
    if (navDelta > 8) navDelta -= 16;
    else if (navDelta < -8) navDelta += 16;
    prevNav_ = nav;
    if (navDelta != 0) {
        out.push_back({InputEvent::Type::NavTurn, 0, float(navDelta)});
    }

    const float scale = shift ? 0.0005f : 0.0025f;
    for (int i = 0; i < 8; ++i) {
        const size_t off = 12 + size_t(i) * 2;
        const uint16_t val = uint16_t(data[off]) | uint16_t(uint16_t(data[off + 1]) << 8);
        int d = int(val) - int(prevEnc_[size_t(i)]);
        if (d > 500) {
            d -= 1000;
        } else if (d < -500) {
            d += 1000;
        }
        prevEnc_[size_t(i)] = val;
        if (d != 0) {
            out.push_back({InputEvent::Type::EncoderTurn, uint8_t(i), float(d) * scale});
        }
    }
}

void Mk3HidDecoder::DecodePads(const uint8_t* half, bool, std::vector<InputEvent>& out) {
    for (int k = 0; k < 21; ++k) {
        const uint8_t* entry = half + 1 + k * 3;
        const uint8_t b0 = entry[0];
        const uint8_t b1 = entry[1];
        const uint8_t b2 = entry[2];
        // The first all-zero entry marks the end of valid events in this report; trailing bytes are stale.
        if (b0 == 0 && b1 == 0 && b2 == 0) break;

        const int pad = b0 & 15;
        const int padMus = (3 - (pad / 4)) * 4 + (pad % 4);
        const int evType = (b1 >> 4) & 0x0F;
        const int val12 = ((int(b1) & 0x0F) << 8) | int(b2);

        if (evType == 0 || evType == 1) {
            const float vel = std::min(1.0f, std::max(0.05f, float(val12) / 4095.0f));
            heldPadNote_[size_t(pad)] = padMus;
            out.push_back({InputEvent::Type::PadHit, uint8_t(padMus), vel});
        } else if (evType == 2 || evType == 3) {
            if (heldPadNote_[size_t(pad)] >= 0) {
                heldPadNote_[size_t(pad)] = -1;
                out.push_back({InputEvent::Type::PadHit, uint8_t(padMus), 0.0f});
            }
        }
    }
}

uint16_t SwapRgbBgr565(uint16_t p) {
    return uint16_t(((p & 0x001Fu) << 11) | (p & 0x07E0u) | ((p & 0xF800u) >> 11));
}

void EncodeMk3ScreenPacket(int screen, const Rect& area, const uint16_t* pixels, int stride, bool useRle, bool bgr565,
                           std::vector<uint8_t>& out) {
    out.clear();
    if (!pixels || area.Empty() || area.w <= 0 || area.h <= 0 || (area.w & 1) != 0) return;

    const uint8_t header[8] = {0x84, 0x00, uint8_t(screen & 1), 0x60, 0x00, 0x00, 0x00, 0x00};
    out.insert(out.end(), header, header + 8);
    PushBe16(out, uint16_t(area.x));
    PushBe16(out, uint16_t(area.y));
    PushBe16(out, uint16_t(area.w));
    PushBe16(out, uint16_t(area.h));

    const size_t pairCount = size_t(area.w / 2) * size_t(area.h);
    std::vector<uint32_t> pairs;
    pairs.reserve(pairCount);
    for (int row = 0; row < area.h; ++row) {
        const uint16_t* line = pixels + size_t(row) * size_t(stride);
        for (int col = 0; col < area.w; col += 2) {
            uint16_t p0 = line[col];
            uint16_t p1 = line[col + 1];
            if (bgr565) {
                p0 = SwapRgbBgr565(p0);
                p1 = SwapRgbBgr565(p1);
            }
            pairs.push_back((uint32_t(p0) << 16) | uint32_t(p1));
        }
    }

    if (!useRle) {
        FlushRawPairs(pairs, 0, pairs.size(), out);
    } else {
        constexpr size_t kMaxChunk = 0xFFFFFFu;
        size_t rawStart = 0;
        size_t i = 0;
        while (i < pairs.size()) {
            size_t runEnd = i + 1;
            while (runEnd < pairs.size() && pairs[runEnd] == pairs[i]) {
                ++runEnd;
            }
            const size_t runLen = runEnd - i;
            if (runLen >= 4) {
                FlushRawPairs(pairs, rawStart, i, out);
                size_t rem = runLen;
                while (rem > 0) {
                    const size_t chunk = std::min(rem, kMaxChunk);
                    out.push_back(0x01);
                    PushBe24(out, uint32_t(chunk));
                    PushPair(out, pairs[i]);
                    rem -= chunk;
                }
                rawStart = runEnd;
            }
            i = runEnd;
        }
        FlushRawPairs(pairs, rawStart, pairs.size(), out);
    }

    const uint8_t trailer[8] = {0x03, 0x00, 0x00, 0x00, 0x40, 0x00, 0x00, 0x00};
    out.insert(out.end(), trailer, trailer + 8);
}

void BuildMk3PadLedReport(const PanelState& state, uint8_t out[42]) {
    std::memset(out, 0, 42);
    out[0] = 0x81;

    const uint8_t trackCol = kTrackPalette[state.track & 7];
    const bool stripTouched = state.perform || state.stripPos >= 0.0f;  // PERFORM keeps showing its amount
    const float stripValue = state.perform ? state.throwAmount : state.stripPos;
    const float stripNorm = stripTouched ? std::min(1.0f, std::max(0.0f, stripValue)) : 0.5f;
    const int stripLed = int(stripNorm * 24.0f + 0.5f);
    for (int i = 0; i < 25; ++i) {
        uint8_t intensity = 0;
        if (stripTouched) {
            bool lit = false;
            if (state.perform)
                lit = i <= stripLed;
            else if (state.stripMode == StripMode::Pitch)
                lit = i >= std::min(12, stripLed) && i <= std::max(12, stripLed);
            else if (state.stripMode == StripMode::Mod || state.stripMode == StripMode::Perform)
                lit = i <= stripLed;
            else
                lit = std::abs(i - stripLed) <= 1;
            intensity = lit ? 3u : 0u;
        } else if (state.stripMode == StripMode::Pitch && i == 12) {
            intensity = 1u;
        }
        out[1 + i] = uint8_t((trackCol << 2) | intensity);
    }

    const int len = state.seqLength > 0 ? int(state.seqLength) : 16;
    const int firstStep = int(state.seqPage) * 16;
    const int ph = (state.view == 1 && state.playing) ? int(state.seqStep % uint32_t(len)) - firstStep : -1;

    for (int pad = 0; pad < 16; ++pad) {
        const int padMus = (3 - (pad / 4)) * 4 + (pad % 4);
        uint8_t col = trackCol;
        uint8_t intensity = 0;

        if (state.perform) {
            const bool held = ((state.throwHeld >> padMus) & 1u) != 0;
            if (held) col = kWhitePalette;
            intensity = held ? 3 : 1;
        } else if (state.padMode == PadMode::Step) {
            if (padMus == ph) {
                col = kWhitePalette;
                intensity = 3;
            } else if (((state.seqActiveMask >> padMus) & 1u) != 0) {
                intensity = 2;
            } else if (padMus == int(state.seqSelectedStep) - firstStep) {
                intensity = 1;
            }
        } else {
            intensity = 1;
        }

        out[26 + pad] = uint8_t((col << 2) | (intensity & 3u));
    }
}

void BuildMk3ButtonLedReport(const PanelState& state, uint8_t out[63]) {
    std::memset(out, 0, 63);
    out[0] = 0x80;

    // Byte numbers from docs/HARDWARE.md. These lights only know off, dim and bright. Buttons without a
    // function (SETTINGS) and the four around the 4D encoder stay off.
    const auto light = [](bool on) { return uint8_t(on ? 127 : 16); };
    const bool muted = ((state.mutedTracks >> state.track) & 1u) != 0;
    const bool soloed = ((state.soloTracks >> state.track) & 1u) != 0;
    const bool transport = state.overlay == Overlay::Transport;
    out[1] = light(state.view == 0);  // CHANNEL
    out[2] = light(false);            // PLUG-IN: next engine
    out[3] = light(state.view == 1);  // ARRANGER
    out[4] = light(state.view == 3);  // MIXER
    out[5] = light(state.overlay == Overlay::Browser);
    out[6] = uint8_t((kWhitePalette << 2) | (state.view == 2 ? 3 : 0));  // SAMPLING has a colour light
    out[7] = light(state.seqPage > 0);  // < > light up if there is a page on that side
    out[8] = light(state.seqPage + 1 < state.seqPages);
    out[9] = light(state.overlay == Overlay::File);
    out[11] = light(state.automation);
    out[12] = light(state.overlay == Overlay::Macro || state.macroAssign);

    for (int v = 0; v < 4; ++v) out[13 + v] = light(state.view == v);  // the buttons above the screens
    out[17] = light(state.playing);
    out[18] = light(false);  // ENGINE
    out[19] = light(muted);
    out[20] = light(soloed);

    out[21] = light(transport && state.transportFocus == 2);  // VOLUME
    out[22] = light(transport && state.transportFocus == 1);  // SWING
    out[23] = light(state.noteRepeat);
    out[24] = light(transport && state.transportFocus == 0);  // TEMPO
    out[25] = light(state.lockActive);
    out[26] = light(state.stripMode == StripMode::Pitch);
    out[27] = light(state.stripMode == StripMode::Mod);
    out[28] = light(state.perform || state.stripMode == StripMode::Perform);
    out[29] = light(state.stripMode == StripMode::Notes);
    for (int t = 0; t < 8; ++t) {
        const uint8_t brightness = (t == state.track) ? 3u : (((state.mutedTracks >> t) & 1u) ? 0u : 1u);
        out[30 + t] = uint8_t((kTrackPalette[t] << 2) | brightness);
    }

    out[38] = light(false);  // RESTART
    out[39] = light(state.eraseHeld);
    out[40] = light(false);  // TAP
    out[41] = light(state.follow);
    out[42] = light(state.playing);
    out[43] = light(state.rec);
    out[44] = light(false);  // STOP
    out[45] = light(false);  // SHIFT
    out[46] = light(state.fixedVel);
    out[47] = light(state.padMode == PadMode::Pad);
    out[48] = light(state.padMode == PadMode::Keyboard);
    out[49] = light(state.padMode == PadMode::Chords);
    out[50] = light(state.padMode == PadMode::Step);
    out[51] = out[52] = light(state.overlay == Overlay::Pattern);  // SCENE, PATTERN
    out[53] = light(state.eventsMode);
    out[54] = light(false);  // VARIATION
    out[55] = light(state.dupHeld);
    out[56] = light(state.songChain);  // SELECT
    out[57] = light(soloed);
    out[58] = light(muted);
}

}  // namespace monad
