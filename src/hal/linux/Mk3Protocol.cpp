#include "hal/linux/Mk3Protocol.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace monad {

namespace {

// The nearest to the colours of Light: the tracks, white, red.
constexpr uint8_t kPalette[] = {
    10,  // turquoise, the nearest to sky blue
    2,   // orange
    13,  // violet
    7,   // green
    5,   // yellow
    15,  // magenta
    11,  // blue
    8,   // mint
    17,  // white
    1,   // red
};

constexpr Button kNoButton = Button(255);

// What the buttons do, in the order of report 0x80 (docs/HARDWARE.md). Byte 0 is its ID.
constexpr Button kButtonLights[63] = {
    kNoButton,
    // CHANNEL, PLUG-IN, ARRANGER, MIXER, BROWSER, SAMPLING, < >, FILE, SETTINGS, AUTO, MACRO
    Button::ViewSound, Button::Engine, Button::ViewSeq, Button::ViewMix, Button::Browser, Button::Sampling,
    Button::PagePrev, Button::PageNext, Button::File, Button::Settings, Button::Auto, Button::Macro,
    // above the screens
    Button::ViewSound, Button::ViewSeq, Button::ViewSampler, Button::ViewMix, Button::Action1,
    Button(int(Button::Action1) + 1), Button(int(Button::Action1) + 2), Button::Action4,
    Button::Volume, Button::Swing, Button::NoteRepeat, Button::Tempo, Button::Lock,
    Button::StripPitch, Button::StripMod, Button::StripPerform, Button::StripNotes,
    Button::Track1, Button(int(Button::Track1) + 1), Button(int(Button::Track1) + 2), Button(int(Button::Track1) + 3),
    Button(int(Button::Track1) + 4), Button(int(Button::Track1) + 5), Button(int(Button::Track1) + 6),
    Button(int(Button::Track1) + 7),
    Button::Restart, Button::Erase, Button::Tap, Button::Follow, Button::Play, Button::Rec, Button::Stop, Button::Shift,
    Button::FixedVel, Button::PadMode, Button::Keyboard, Button::Chords, Button::StepMode, Button::Scene,
    Button::Pattern, Button::Events,
    Button::Variation, Button::Duplicate, Button::Select, Button::Solo, Button::Mute,
    Button::OctaveUp, Button::PrevTrack, Button::NextTrack, Button::OctaveDown,  // around the 4D encoder
};

// SAMPLING, the groups and the 4D encoder have colours. The other lights only know off, dim and bright.
constexpr bool HasColor(int byte) { return byte == 6 || (byte >= 30 && byte <= 37) || byte >= 59; }

// Off is a plain 0. A colour with intensity 0 may still glow.
uint8_t ColorLight(const Light& light) {
    if (light.level == Light::Off) return 0;
    return uint8_t(kPalette[light.color] << 2 | (light.level == Light::Bright ? 3 : 1));
}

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

int Mk3Backlight(const uint8_t* report, size_t size) {
    constexpr uint8_t kHead[5] = {0xF8, 0xE0, 0x01, 0x10, 0x01};
    if (size <= kBacklightByte || std::memcmp(report, kHead, sizeof kHead) != 0) return -1;
    return report[kBacklightByte] <= 100 ? report[kBacklightByte] : -1;
}

bool SetMk3Backlight(uint8_t* report, size_t size, int percent) {
    if (Mk3Backlight(report, size) < 0 || percent < 0 || percent > 100) return false;
    report[0] = 0xF9;
    report[kBacklightByte] = uint8_t(percent);
    return true;
}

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

void Mk3HidDecoder::ReleaseAll(std::vector<InputEvent>& out) {
    if (hasBaseline_) {
        // A report with nothing pressed and all knobs where they were.
        uint8_t report[42] = {0x01};
        report[11] = prevNav_;
        for (size_t i = 0; i < prevEnc_.size(); ++i) {
            report[12 + i * 2] = uint8_t(prevEnc_[i]);
            report[13 + i * 2] = uint8_t(prevEnc_[i] >> 8);
        }
        DecodeControls(report, out);
    }
    for (int note : heldPadNote_)
        if (note >= 0) out.push_back({InputEvent::Type::PadHit, uint8_t(note), 0.0f});
    Reset();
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
    const uint8_t f3 = falling(3);
    const uint8_t r4 = rising(4);
    const uint8_t f4 = falling(4);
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
    for (int i = 0; i < 3; ++i)
        if ((r9 & uint8_t(0x10u << i)) != 0) PushButton(Button(int(Button::Action1) + i), out);
    if ((r1 & 0x80u) != 0) PushButton(Button::Action4, out);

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
    if ((r3 & 0x02u) != 0) PushButton(Button::Volume, out, 1.0f);
    if ((f3 & 0x02u) != 0) PushButton(Button::Volume, out, 0.0f);
    if ((r3 & 0x04u) != 0) PushButton(Button::Swing, out, 1.0f);
    if ((f3 & 0x04u) != 0) PushButton(Button::Swing, out, 0.0f);
    if ((r3 & 0x08u) != 0) PushButton(Button::Tempo, out, 1.0f);
    if ((f3 & 0x08u) != 0) PushButton(Button::Tempo, out, 0.0f);
    if ((r3 & 0x10u) != 0) PushButton(Button::NoteRepeat, out);
    if ((r3 & 0x20u) != 0) PushButton(Button::Lock, out);

    if ((r5 & 0x02u) != 0) PushButton(Button::Variation, out);
    if ((r5 & 0x04u) != 0) PushButton(Button::Duplicate, out, 1.0f);
    if ((f5 & 0x04u) != 0) PushButton(Button::Duplicate, out, 0.0f);
    if ((r5 & 0x08u) != 0) PushButton(Button::Select, out);
    if ((r5 & 0x40u) != 0) PushButton(Button::StripPitch, out);
    if ((r5 & 0x80u) != 0) PushButton(Button::StripMod, out);

    if ((r7 & 0x20u) != 0) PushButton(Button::Engine, out);
    if ((r5 & 0x20u) != 0) PushButton(Button::Mute, out, 1.0f);
    if ((f5 & 0x20u) != 0) PushButton(Button::Mute, out, 0.0f);
    if ((r5 & 0x10u) != 0) PushButton(Button::Solo, out, 1.0f);
    if ((f5 & 0x10u) != 0) PushButton(Button::Solo, out, 0.0f);
    if ((r8 & 0x01u) != 0) PushButton(Button::ViewSound, out);    // CHANNEL
    if ((r7 & 0x10u) != 0) PushButton(Button::ViewMix, out);      // MIXER
    if ((r7 & 0x08u) != 0) PushButton(Button::Sampling, out);
    if ((r8 & 0x02u) != 0) PushButton(Button::ViewSeq, out);      // ARRANGER
    if ((r8 & 0x04u) != 0) PushButton(Button::Browser, out);
    if ((r8 & 0x10u) != 0) PushButton(Button::File, out);
    if ((r7 & 0x02u) != 0) PushButton(Button::Settings, out);
    if ((r8 & 0x20u) != 0) PushButton(Button::Auto, out);
    if ((r7 & 0x01u) != 0) PushButton(Button::Macro, out);

    // Pad mode row + Fixed Velocity + Scene/Pattern/Events.
    if ((r4 & 0x01u) != 0) PushButton(Button::PadMode, out, 1.0f);
    if ((f4 & 0x01u) != 0) PushButton(Button::PadMode, out, 0.0f);
    if ((r4 & 0x02u) != 0) PushButton(Button::Keyboard, out, 1.0f);
    if ((f4 & 0x02u) != 0) PushButton(Button::Keyboard, out, 0.0f);
    if ((r4 & 0x04u) != 0) PushButton(Button::Chords, out, 1.0f);
    if ((f4 & 0x04u) != 0) PushButton(Button::Chords, out, 0.0f);
    if ((r4 & 0x08u) != 0) PushButton(Button::StepMode, out, 1.0f);
    if ((f4 & 0x08u) != 0) PushButton(Button::StepMode, out, 0.0f);
    if ((r4 & 0x10u) != 0) PushButton(Button::FixedVel, out);
    if ((r4 & 0x20u) != 0) PushButton(Button::Scene, out, 1.0f);
    if ((f4 & 0x20u) != 0) PushButton(Button::Scene, out, 0.0f);
    if ((r4 & 0x40u) != 0) PushButton(Button::Pattern, out, 1.0f);
    if ((f4 & 0x40u) != 0) PushButton(Button::Pattern, out, 0.0f);
    if ((r4 & 0x80u) != 0) PushButton(Button::Events, out);

    for (int i = 0; i < 8; ++i) {
        if ((r2 & uint8_t(1u << i)) != 0) {
            out.push_back({InputEvent::Type::Button, uint8_t(int(Button::Track1) + i), 1.0f});
        }
    }

    // Arrows: the page of steps, or with SHIFT the octave.
    if ((r8 & 0x08u) != 0) PushButton(Button::PagePrev, out);
    if ((r7 & 0x04u) != 0) PushButton(Button::PageNext, out);

    // 4D directional push encoder.
    if ((r1 & 0x01u) != 0) PushButton(Button::NavPush, out, 1.0f);
    if ((f1 & 0x01u) != 0) PushButton(Button::NavPush, out, 0.0f);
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
            const float strength = float(std::max(1, val12)) / 4095.0f;  // 0 would be a release
            heldPadNote_[size_t(pad)] = padMus;
            out.push_back({InputEvent::Type::PadHit, uint8_t(padMus), strength});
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

void BuildMk3PadLedReport(const PanelLights& lights, uint8_t out[42]) {
    out[0] = 0x81;
    for (int i = 0; i < kStripLights; ++i) out[1 + i] = ColorLight(lights.strip[i]);
    for (int pad = 0; pad < 16; ++pad) out[26 + pad] = ColorLight(lights.pads[(3 - pad / 4) * 4 + pad % 4]);
}

void BuildMk3ButtonLedReport(const PanelLights& lights, uint8_t out[63]) {
    std::memset(out, 0, 63);
    out[0] = 0x80;
    for (int i = 1; i < 63; ++i) {
        if (kButtonLights[i] == kNoButton) continue;
        const Light& light = lights[kButtonLights[i]];
        out[i] = HasColor(i) ? ColorLight(light) : light.level == Light::Bright ? 127 : light.level == Light::Dim ? 16 : 0;
    }
}

}  // namespace monad
