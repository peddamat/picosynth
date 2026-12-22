#include "hal/linux/Mk3Protocol.h"

#include <algorithm>
#include <cstring>

namespace monad {

namespace {

constexpr uint8_t kTrackPalette[8] = {
    10,  // blue
    1,   // red
    13,  // purple
    7,   // green
    5,   // yellow
    15,  // magenta
    11,  // light blue
    8,   // mint
};

constexpr uint8_t kWhitePalette = 17;

void PushButton(Button button, std::vector<InputEvent>& out) {
    out.push_back({InputEvent::Type::Button, uint8_t(button), 1.0f});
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

    const uint8_t r2 = rising(2);
    const uint8_t r5 = rising(5);
    const uint8_t r6 = rising(6);
    const uint8_t r7 = rising(7);
    const uint8_t r8 = rising(8);
    const uint8_t r9 = rising(9);

    if ((r9 & 0x01u) != 0) PushButton(Button::ViewSound, out);
    if ((r9 & 0x02u) != 0) PushButton(Button::ViewSeq, out);
    if ((r9 & 0x04u) != 0) PushButton(Button::ViewSampler, out);
    if ((r9 & 0x08u) != 0) PushButton(Button::ViewMix, out);
    if ((r9 & 0x10u) != 0) PushButton(Button::Play, out);
    if ((r9 & 0x20u) != 0) PushButton(Button::Engine, out);
    if ((r9 & 0x40u) != 0) PushButton(Button::Mute, out);

    if ((r6 & 0x20u) != 0) PushButton(Button::Play, out);
    if ((r7 & 0x20u) != 0) PushButton(Button::Engine, out);
    if ((r5 & 0x20u) != 0) PushButton(Button::Mute, out);

    for (int i = 0; i < 8; ++i) {
        if ((r2 & uint8_t(1u << i)) != 0) {
            out.push_back({InputEvent::Type::Button, uint8_t(int(Button::Track1) + i), 1.0f});
        }
    }

    if ((r8 & 0x08u) != 0) octave_ = std::max(0, octave_ - 1);
    if ((r7 & 0x04u) != 0) octave_ = std::min(7, octave_ + 1);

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

    if (!hasBaseline_) {
        for (int i = 0; i < 8; ++i) {
            const size_t off = 12 + size_t(i) * 2;
            prevEnc_[size_t(i)] = uint16_t(data[off]) | uint16_t(uint16_t(data[off + 1]) << 8);
        }
        hasBaseline_ = true;
        return;
    }

    const bool shift = (data[1] & 0x40u) != 0;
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

void Mk3HidDecoder::DecodePads(const uint8_t* half, bool seqView, std::vector<InputEvent>& out) {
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
            if (seqView) {
                out.push_back({InputEvent::Type::StepToggle, uint8_t(padMus), 1.0f});
            } else {
                const int note = std::min(127, std::max(0, octave_ * 12 + 12 + padMus));
                const float vel = std::min(1.0f, std::max(0.05f, float(val12) / 4095.0f));
                heldPadNote_[size_t(pad)] = note;
                out.push_back({InputEvent::Type::NoteOn, uint8_t(note), vel});
            }
        } else if (evType == 2 || evType == 3) {
            if (heldPadNote_[size_t(pad)] >= 0) {
                out.push_back({InputEvent::Type::NoteOff, uint8_t(heldPadNote_[size_t(pad)]), 0.0f});
                heldPadNote_[size_t(pad)] = -1;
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
    const int len = state.seqLength > 0 ? int(state.seqLength) : 16;
    const int ph = (state.view == 1 && state.playing) ? int(state.seqStep % uint32_t(len)) : -1;

    for (int pad = 0; pad < 16; ++pad) {
        const int padMus = (3 - (pad / 4)) * 4 + (pad % 4);
        uint8_t col = trackCol;
        uint8_t intensity = 0;

        if (state.view == 1) {
            if (padMus == ph) {
                col = kWhitePalette;
                intensity = 3;
            } else if (((state.seqActiveMask >> padMus) & 1u) != 0) {
                intensity = 2;
            } else if (padMus == int(state.seqSelectedStep)) {
                intensity = 1;
            }
        } else {
            intensity = 1;
        }

        out[26 + pad] = uint8_t((col << 2) | (intensity & 3u));
    }
}

}  // namespace monad
