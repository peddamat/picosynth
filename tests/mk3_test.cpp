#include "check.h"
#include "hal/linux/Mk3Protocol.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {

std::array<uint8_t, 42> MakeControlReport() {
    std::array<uint8_t, 42> r{};
    r[0] = 0x01;
    return r;
}

void SetEncoder(std::array<uint8_t, 42>& r, int idx, uint16_t value) {
    const size_t off = 12 + size_t(idx) * 2;
    r[off] = uint8_t(value & 0xFFu);
    r[off + 1] = uint8_t((value >> 8) & 0xFFu);
}

void SetPadEntry(uint8_t* half, int k, uint8_t pad, uint8_t evType, uint16_t val12) {
    uint8_t* e = half + 1 + k * 3;
    e[0] = pad;
    e[1] = uint8_t(((evType & 0x0Fu) << 4) | ((val12 >> 8) & 0x0Fu));
    e[2] = uint8_t(val12 & 0xFFu);
}

bool Near(float a, float b) {
    return std::fabs(a - b) < 1e-5f;
}

void DecodeScreenPacket(const std::vector<uint8_t>& pkt, int expectedScreen, const monad::Rect& expectedArea,
                        std::vector<uint16_t>& outPixels) {
    CHECK(pkt.size() >= 24);
    CHECK(pkt[0] == 0x84 && pkt[1] == 0x00 && pkt[2] == uint8_t(expectedScreen & 1) && pkt[3] == 0x60);
    CHECK(pkt[4] == 0x00 && pkt[5] == 0x00 && pkt[6] == 0x00 && pkt[7] == 0x00);

    auto readBe16 = [&](size_t off) -> uint16_t {
        return uint16_t((uint16_t(pkt[off]) << 8) | uint16_t(pkt[off + 1]));
    };
    CHECK(readBe16(8) == uint16_t(expectedArea.x));
    CHECK(readBe16(10) == uint16_t(expectedArea.y));
    CHECK(readBe16(12) == uint16_t(expectedArea.w));
    CHECK(readBe16(14) == uint16_t(expectedArea.h));

    const uint8_t expectedTrailer[8] = {0x03, 0x00, 0x00, 0x00, 0x40, 0x00, 0x00, 0x00};
    CHECK(std::memcmp(pkt.data() + pkt.size() - 8, expectedTrailer, 8) == 0);

    outPixels.clear();
    size_t pos = 16;
    const size_t bodyEnd = pkt.size() - 8;
    while (pos < bodyEnd) {
        CHECK(pos + 4 <= bodyEnd);
        const uint8_t cmd = pkt[pos];
        const uint32_t count =
            (uint32_t(pkt[pos + 1]) << 16) | (uint32_t(pkt[pos + 2]) << 8) | uint32_t(pkt[pos + 3]);
        pos += 4;
        if (cmd == 0x00) {
            CHECK(pos + size_t(count) * 4 <= bodyEnd);
            for (uint32_t i = 0; i < count; ++i) {
                outPixels.push_back(readBe16(pos));
                outPixels.push_back(readBe16(pos + 2));
                pos += 4;
            }
        } else if (cmd == 0x01) {
            CHECK(pos + 4 <= bodyEnd);
            const uint16_t p0 = readBe16(pos);
            const uint16_t p1 = readBe16(pos + 2);
            pos += 4;
            for (uint32_t i = 0; i < count; ++i) {
                outPixels.push_back(p0);
                outPixels.push_back(p1);
            }
        } else {
            CHECK(false, "unexpected screen packet command 0x%02x", cmd);
        }
    }
    CHECK(pos == bodyEnd);
    CHECK(outPixels.size() == size_t(expectedArea.w) * size_t(expectedArea.h));
}

void TestControlReports() {
    monad::Mk3HidDecoder dec;
    std::vector<monad::InputEvent> ev;

    // 1. First 0x01 establishes encoder baseline without emitting EncoderTurn, while rising buttons/touches emit.
    {
        auto r = MakeControlReport();
        for (int i = 0; i < 8; ++i) SetEncoder(r, i, uint16_t(100 + i * 50));
        r[9] = 0x01;   // ViewSound
        r[10] = 0x80;  // Knob 0 touch
        dec.Feed(r.data(), r.size(), false, ev);
        CHECK(ev.size() == 2);
        CHECK(ev[0].type == monad::InputEvent::Type::Button &&
              ev[0].index == uint8_t(monad::Button::ViewSound) && Near(ev[0].value, 1.0f));
        CHECK(ev[1].type == monad::InputEvent::Type::EncoderTouch && ev[1].index == 0 && Near(ev[1].value, 1.0f));

        // Repeating the same state produces nothing (rising-edge buttons, unchanged touch, zero encoder delta).
        ev.clear();
        dec.Feed(r.data(), r.size(), false, ev);
        CHECK(ev.empty());

        // Releasing knob 0 touch emits 0.0f; releasing button 9 emits nothing.
        r[9] = 0x00;
        r[10] = 0x00;
        ev.clear();
        dec.Feed(r.data(), r.size(), false, ev);
        CHECK(ev.size() == 1);
        CHECK(ev[0].type == monad::InputEvent::Type::EncoderTouch && ev[0].index == 0 && Near(ev[0].value, 0.0f));
    }

    // 2. All mapped buttons (View 1-4, Play via byte 9 & 6, Engine via byte 9 & 7, Mute via byte 9 & 5, Track 1-8).
    {
        dec.Reset();
        auto r = MakeControlReport();
        dec.Feed(r.data(), r.size(), false, ev);
        ev.clear();

        // View 1..4 + Play/Engine/Mute via byte 9.
        const uint8_t b9Bits[7] = {0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40};
        const monad::Button b9Btns[7] = {monad::Button::ViewSound, monad::Button::ViewSeq,
                                         monad::Button::ViewSampler, monad::Button::ViewMix,
                                         monad::Button::Play, monad::Button::Engine, monad::Button::Mute};
        for (int i = 0; i < 7; ++i) {
            r[9] = b9Bits[i];
            ev.clear();
            dec.Feed(r.data(), r.size(), false, ev);
            CHECK(ev.size() == 1);
            CHECK(ev[0].type == monad::InputEvent::Type::Button && ev[0].index == uint8_t(b9Btns[i]));
        }
        r[9] = 0;

        // Play via byte 6 (0x20), Engine via byte 7 (0x20), Mute via byte 5 (0x20).
        struct ByteBtn {
            size_t byteIdx;
            uint8_t mask;
            monad::Button btn;
        };
        const ByteBtn altBtns[3] = {
            {6, 0x20, monad::Button::Play},
            {7, 0x20, monad::Button::Engine},
            {5, 0x20, monad::Button::Mute},
        };
        for (const auto& ab : altBtns) {
            r[ab.byteIdx] = ab.mask;
            ev.clear();
            dec.Feed(r.data(), r.size(), false, ev);
            CHECK(ev.size() == 1);
            CHECK(ev[0].type == monad::InputEvent::Type::Button && ev[0].index == uint8_t(ab.btn));
            r[ab.byteIdx] = 0;
        }

        // Track 1..8 via byte 2 (0x01..0x80).
        for (int t = 0; t < 8; ++t) {
            r[2] = uint8_t(1u << t);
            ev.clear();
            dec.Feed(r.data(), r.size(), false, ev);
            CHECK(ev.size() == 1);
            CHECK(ev[0].type == monad::InputEvent::Type::Button &&
                  ev[0].index == uint8_t(int(monad::Button::Track1) + t));
        }
    }

    // 3. Arrows emit PagePrev/PageNext (Shift -> OctaveDown/OctaveUp), plus 4D nav encoder and new buttons.
    {
        dec.Reset();
        auto r = MakeControlReport();
        dec.Feed(r.data(), r.size(), false, ev);
        ev.clear();

        // Arrow Left/Right without Shift.
        r[8] = 0x08;
        dec.Feed(r.data(), r.size(), false, ev);
        CHECK(ev.size() == 1 && ev[0].type == monad::InputEvent::Type::Button &&
              ev[0].index == uint8_t(monad::Button::PagePrev));
        r[8] = 0x00;
        r[7] = 0x04;
        ev.clear();
        dec.Feed(r.data(), r.size(), false, ev);
        CHECK(ev.size() == 1 && ev[0].type == monad::InputEvent::Type::Button &&
              ev[0].index == uint8_t(monad::Button::PageNext));
        r[7] = 0x00;

        // Arrow Left/Right with Shift (byte 1 0x40). Shift itself emits press/release.
        r[1] = 0x40;
        r[8] = 0x08;
        ev.clear();
        dec.Feed(r.data(), r.size(), false, ev);
        CHECK(ev.size() == 2);
        CHECK(ev[0].type == monad::InputEvent::Type::Button &&
              ev[0].index == uint8_t(monad::Button::Shift) && Near(ev[0].value, 1.0f));
        CHECK(ev[1].type == monad::InputEvent::Type::Button &&
              ev[1].index == uint8_t(monad::Button::OctaveDown));
        r[8] = 0x00;
        r[7] = 0x04;
        ev.clear();
        dec.Feed(r.data(), r.size(), false, ev);
        CHECK(ev.size() == 1 && ev[0].type == monad::InputEvent::Type::Button &&
              ev[0].index == uint8_t(monad::Button::OctaveUp));
        r[1] = 0x00;
        r[7] = 0x00;
        ev.clear();
        dec.Feed(r.data(), r.size(), false, ev);
        CHECK(ev.size() == 1 && ev[0].type == monad::InputEvent::Type::Button &&
              ev[0].index == uint8_t(monad::Button::Shift) && Near(ev[0].value, 0.0f));

        // Solo, PadMode..FixedVel, and 4D push.
        r[5] = 0x10;  // Solo
        ev.clear();
        dec.Feed(r.data(), r.size(), false, ev);
        CHECK(ev.size() == 1 && ev[0].index == uint8_t(monad::Button::Solo));
        r[5] = 0x00;

        const uint8_t b4Bits[5] = {0x01, 0x02, 0x04, 0x08, 0x10};
        const monad::Button b4Btns[5] = {monad::Button::PadMode, monad::Button::Keyboard, monad::Button::Chords,
                                         monad::Button::StepMode, monad::Button::FixedVel};
        for (int i = 0; i < 5; ++i) {
            r[4] = b4Bits[i];
            ev.clear();
            dec.Feed(r.data(), r.size(), false, ev);
            CHECK(ev.size() == 1 && ev[0].index == uint8_t(b4Btns[i]));
        }
        r[4] = 0x00;

        // 4D encoder dial wrapping 15 -> 1 (+2) and 1 -> 14 (-3) plus push.
        r[11] = 15;
        ev.clear();
        dec.Feed(r.data(), r.size(), false, ev);
        CHECK(ev.size() == 1 && ev[0].type == monad::InputEvent::Type::NavTurn && Near(ev[0].value, -1.0f));
        r[11] = 1;
        r[1] = 0x01;
        ev.clear();
        dec.Feed(r.data(), r.size(), false, ev);
        CHECK(ev.size() == 2);
        CHECK(ev[0].type == monad::InputEvent::Type::Button && ev[0].index == uint8_t(monad::Button::NavPush));
        CHECK(ev[1].type == monad::InputEvent::Type::NavTurn && Near(ev[1].value, 2.0f));
    }

    // 4. Byte 10 reversed-bit touch for all 8 knobs (0x80 = knob 0 .. 0x01 = knob 7).
    {
        dec.Reset();
        auto r = MakeControlReport();
        dec.Feed(r.data(), r.size(), false, ev);
        ev.clear();

        for (int i = 0; i < 8; ++i) {
            r[10] = uint8_t(1u << (7 - i));
            ev.clear();
            dec.Feed(r.data(), r.size(), false, ev);
            // Previous knob released (if i > 0) and current knob touched.
            if (i == 0) {
                CHECK(ev.size() == 1);
                CHECK(ev[0].type == monad::InputEvent::Type::EncoderTouch && ev[0].index == 0 &&
                      Near(ev[0].value, 1.0f));
            } else {
                CHECK(ev.size() == 2);
                CHECK(ev[0].type == monad::InputEvent::Type::EncoderTouch && ev[0].index == uint8_t(i - 1) &&
                      Near(ev[0].value, 0.0f));
                CHECK(ev[1].type == monad::InputEvent::Type::EncoderTouch && ev[1].index == uint8_t(i) &&
                      Near(ev[1].value, 1.0f));
            }
        }
    }

    // 5. Encoder 0..999 wrap up (990 -> 15 = +25), wrap down (10 -> 985 = -25), and Shift 0.2x fine multiplier.
    {
        dec.Reset();
        auto r = MakeControlReport();
        SetEncoder(r, 0, 990);
        SetEncoder(r, 1, 10);
        SetEncoder(r, 2, 500);
        ev.clear();
        dec.Feed(r.data(), r.size(), false, ev);
        CHECK(ev.empty());

        SetEncoder(r, 0, 15);
        SetEncoder(r, 1, 985);
        SetEncoder(r, 2, 510);
        ev.clear();
        dec.Feed(r.data(), r.size(), false, ev);
        CHECK(ev.size() == 3);
        CHECK(ev[0].type == monad::InputEvent::Type::EncoderTurn && ev[0].index == 0 &&
              Near(ev[0].value, 25.0f * 0.0025f));
        CHECK(ev[1].type == monad::InputEvent::Type::EncoderTurn && ev[1].index == 1 &&
              Near(ev[1].value, -25.0f * 0.0025f));
        CHECK(ev[2].type == monad::InputEvent::Type::EncoderTurn && ev[2].index == 2 &&
              Near(ev[2].value, 10.0f * 0.0025f));

        // Shift held (byte 1 0x40) scales delta by 0.2x (0.0005f per count) and emits Shift press.
        r[1] = 0x40;
        SetEncoder(r, 2, 520);
        ev.clear();
        dec.Feed(r.data(), r.size(), false, ev);
        CHECK(ev.size() == 2);
        CHECK(ev[0].type == monad::InputEvent::Type::Button && ev[0].index == uint8_t(monad::Button::Shift) &&
              Near(ev[0].value, 1.0f));
        CHECK(ev[1].type == monad::InputEvent::Type::EncoderTurn && ev[1].index == 2 &&
              Near(ev[1].value, 10.0f * 0.0005f));
    }

    // 5b. Milestone 3c transport, repeat, strip mode buttons, ERASE release, and touch strip bytes 30-31.
    {
        dec.Reset();
        auto r = MakeControlReport();
        dec.Feed(r.data(), r.size(), false, ev);

        // Byte 6: PERFORM, RESTART, ERASE, TAP, FOLLOW, REC, STOP.
        r[6] = 0x02 | 0x08 | 0x10 | 0x40 | 0x80 | 0x01;
        ev.clear();
        dec.Feed(r.data(), r.size(), false, ev);
        CHECK(ev.size() == 6);
        r[6] = 0x00;  // of these, only PERFORM has to be known when it is let go
        ev.clear();
        dec.Feed(r.data(), r.size(), false, ev);
        CHECK(ev.size() == 1 && ev[0].index == uint8_t(monad::Button::StripPerform) && Near(ev[0].value, 0.0f));
        r[6] = 0x04;  // ERASE pressed
        ev.clear();
        dec.Feed(r.data(), r.size(), false, ev);
        CHECK(ev.size() == 1 && ev[0].index == uint8_t(monad::Button::Erase) && Near(ev[0].value, 1.0f));
        r[6] = 0x00;  // ERASE released
        ev.clear();
        dec.Feed(r.data(), r.size(), false, ev);
        CHECK(ev.size() == 1 && ev[0].index == uint8_t(monad::Button::Erase) && Near(ev[0].value, 0.0f));

        // Byte 3: NOTES, VOLUME, SWING, TEMPO, NOTE REPEAT.
        r[3] = 0x01 | 0x02 | 0x04 | 0x08 | 0x10;
        ev.clear();
        dec.Feed(r.data(), r.size(), false, ev);
        CHECK(ev.size() == 5);
        r[3] = 0x00;

        // Byte 5: PITCH, MOD.
        r[5] = 0x40 | 0x80;
        ev.clear();
        dec.Feed(r.data(), r.size(), false, ev);
        CHECK(ev.size() == 2);
        r[5] = 0x00;

        // Touch strip bytes 30-31: touch at 513 (~0.5), small move ignored, lift emits -1.0f.
        r[30] = uint8_t(513 & 0xFFu);
        r[31] = uint8_t((513 >> 8) & 0xFFu);
        ev.clear();
        dec.Feed(r.data(), r.size(), false, ev);
        CHECK(ev.size() == 1 && ev[0].type == monad::InputEvent::Type::StripTouch &&
              std::fabs(ev[0].value - 0.5f) < 0.01f);
        r[30] = uint8_t(515 & 0xFFu);  // delta 2 < 4 hysteresis
        ev.clear();
        dec.Feed(r.data(), r.size(), false, ev);
        CHECK(ev.empty());
        r[30] = 0;
        r[31] = 0;
        ev.clear();
        dec.Feed(r.data(), r.size(), false, ev);
        CHECK(ev.size() == 1 && ev[0].type == monad::InputEvent::Type::StripTouch && Near(ev[0].value, -1.0f));
    }

    // 5c. Milestone 3d pattern/scene/lock/events/variation/duplicate/select buttons.
    {
        dec.Reset();
        auto r = MakeControlReport();
        dec.Feed(r.data(), r.size(), false, ev);

        r[3] = 0x20;  // Lock
        ev.clear();
        dec.Feed(r.data(), r.size(), false, ev);
        CHECK(ev.size() == 1 && ev[0].index == uint8_t(monad::Button::Lock));
        r[3] = 0x00;

        r[4] = 0x20 | 0x40 | 0x80;  // Scene, Pattern, Events
        ev.clear();
        dec.Feed(r.data(), r.size(), false, ev);
        CHECK(ev.size() == 3);
        CHECK(ev[0].index == uint8_t(monad::Button::Scene));
        CHECK(ev[1].index == uint8_t(monad::Button::Pattern));
        CHECK(ev[2].index == uint8_t(monad::Button::Events));
        r[4] = 0x00;

        r[5] = 0x02 | 0x04 | 0x08;  // Variation, Duplicate press, Select
        ev.clear();
        dec.Feed(r.data(), r.size(), false, ev);
        CHECK(ev.size() == 3);
        CHECK(ev[0].index == uint8_t(monad::Button::Variation));
        CHECK(ev[1].index == uint8_t(monad::Button::Duplicate) && Near(ev[1].value, 1.0f));
        CHECK(ev[2].index == uint8_t(monad::Button::Select));
        r[5] = 0x00;  // Duplicate release
        ev.clear();
        dec.Feed(r.data(), r.size(), false, ev);
        CHECK(ev.size() == 1 && ev[0].index == uint8_t(monad::Button::Duplicate) && Near(ev[0].value, 0.0f));
    }

    // 5d. BROWSER is bit 0x04 of byte 8, and FILE bit 0x10. MACRO is bit 0x01 of byte 7.
    {
        dec.Reset();
        auto r = MakeControlReport();
        dec.Feed(r.data(), r.size(), false, ev);
        r[7] = 0x01;
        r[8] = 0x04 | 0x10 | 0x20;
        ev.clear();
        dec.Feed(r.data(), r.size(), false, ev);
        CHECK(ev.size() == 4 && ev[0].index == uint8_t(monad::Button::Browser));
        CHECK(ev[1].index == uint8_t(monad::Button::File));
        CHECK(ev[2].index == uint8_t(monad::Button::Auto));
        CHECK(ev[3].index == uint8_t(monad::Button::Macro));
    }

    // 6. Short 0x01 report (< 42 bytes) is ignored.
    {
        std::array<uint8_t, 41> shortReport{};
        shortReport[0] = 0x01;
        shortReport[9] = 0x01;
        ev.clear();
        dec.Feed(shortReport.data(), shortReport.size(), false, ev);
        CHECK(ev.empty());
    }
}

void TestPadReports() {
    monad::Mk3HidDecoder dec;
    std::vector<monad::InputEvent> ev;

    // 1. Pad mapping (top-left pad 0 -> mus 12, bottom-left pad 12 -> mus 0), [0,0,0x42] valid pad 0 hit,
    //    [0,0,0] early stop ignoring stale trailing bytes, PadHit press/release, and pressure ignore.
    {
        std::array<uint8_t, 64> p{};
        p[0] = 0x02;
        SetPadEntry(p.data(), 0, 0, 0, 0x0042);   // [0, 0, 0x42]: real pad 0 hit -> mus 12
        SetPadEntry(p.data(), 1, 12, 1, 0x0800);  // pad 12 hit (type 1) -> mus 0
        SetPadEntry(p.data(), 2, 0, 4, 0x0FFF);   // pressure -> ignored
        // Entry 3 is [0, 0, 0] terminator; entry 4 has stale data that must be ignored.
        SetPadEntry(p.data(), 4, 5, 0, 0x07FF);

        dec.Feed(p.data(), p.size(), false, ev);
        CHECK(ev.size() == 2);
        CHECK(ev[0].type == monad::InputEvent::Type::PadHit && ev[0].index == 12 && Near(ev[0].value, 0.05f));
        CHECK(ev[1].type == monad::InputEvent::Type::PadHit && ev[1].index == 0 &&
              Near(ev[1].value, float(0x0800) / 4095.0f));

        // Release pad 0 (evType 2) and pad 12 (evType 3), plus an unheld pad 7 (ignored).
        std::array<uint8_t, 64> rel{};
        rel[0] = 0x02;
        SetPadEntry(rel.data(), 0, 0, 2, 0);
        SetPadEntry(rel.data(), 1, 12, 3, 0);
        SetPadEntry(rel.data(), 2, 7, 2, 0);
        ev.clear();
        dec.Feed(rel.data(), rel.size(), false, ev);
        CHECK(ev.size() == 2);
        CHECK(ev[0].type == monad::InputEvent::Type::PadHit && ev[0].index == 12 && Near(ev[0].value, 0.0f));
        CHECK(ev[1].type == monad::InputEvent::Type::PadHit && ev[1].index == 0 && Near(ev[1].value, 0.0f));
    }

    // 2. 128-byte dual-half packet: hit in first half, release in second half.
    {
        dec.Reset();
        std::array<uint8_t, 128> dual{};
        dual[0] = 0x02;
        SetPadEntry(dual.data(), 0, 15, 0, 0x0FFF);  // pad 15 -> mus 3
        dual[64] = 0x02;
        SetPadEntry(dual.data() + 64, 0, 15, 2, 0);
        ev.clear();
        dec.Feed(dual.data(), dual.size(), false, ev);
        CHECK(ev.size() == 2);
        CHECK(ev[0].type == monad::InputEvent::Type::PadHit && ev[0].index == 3 && Near(ev[0].value, 1.0f));
        CHECK(ev[1].type == monad::InputEvent::Type::PadHit && ev[1].index == 3 && Near(ev[1].value, 0.0f));
    }
}

void TestScreenEncoder() {
    // 1. SwapRgbBgr565 verification.
    CHECK(monad::SwapRgbBgr565(0xF800) == 0x001F);
    CHECK(monad::SwapRgbBgr565(0x07E0) == 0x07E0);
    CHECK(monad::SwapRgbBgr565(0x001F) == 0xF800);
    CHECK(monad::SwapRgbBgr565(0x1234) == 0xA222);

    // 2. Empty / odd-width guard.
    {
        std::vector<uint16_t> px(16, 0x1234);
        std::vector<uint8_t> out{1, 2, 3};
        monad::EncodeMk3ScreenPacket(0, {0, 0, 0, 2}, px.data(), 4, false, false, out);
        CHECK(out.empty());
        out = {1, 2, 3};
        monad::EncodeMk3ScreenPacket(0, {0, 0, 3, 2}, px.data(), 4, false, false, out);
        CHECK(out.empty());
    }

    // 3. Exact byte-for-byte raw 4x2 packet check (with stride > width and bgr565 check).
    {
        // 4x2 pixels inside stride 6.
        const uint16_t buf[12] = {
            0xF800, 0x07E0, 0x001F, 0xFFFF, 0xAAAA, 0xBBBB,
            0x1234, 0x5678, 0x9ABC, 0xDEF0, 0xCCCC, 0xDDDD,
        };
        std::vector<uint8_t> pkt;
        monad::EncodeMk3ScreenPacket(1, {12, 34, 4, 2}, buf, 6, false, false, pkt);

        const uint8_t expected[] = {
            0x84, 0x00, 0x01, 0x60, 0x00, 0x00, 0x00, 0x00,  // header (screen 1)
            0x00, 0x0C, 0x00, 0x22, 0x00, 0x04, 0x00, 0x02,  // x=12, y=34, w=4, h=2
            0x00, 0x00, 0x00, 0x04,                          // raw cmd, 4 pixel pairs
            0xF8, 0x00, 0x07, 0xE0,                          // pair 0: 0xF800, 0x07E0
            0x00, 0x1F, 0xFF, 0xFF,                          // pair 1: 0x001F, 0xFFFF
            0x12, 0x34, 0x56, 0x78,                          // pair 2: 0x1234, 0x5678
            0x9A, 0xBC, 0xDE, 0xF0,                          // pair 3: 0x9ABC, 0xDEF0
            0x03, 0x00, 0x00, 0x00, 0x40, 0x00, 0x00, 0x00,  // trailer
        };
        CHECK(pkt.size() == sizeof(expected));
        CHECK(std::memcmp(pkt.data(), expected, sizeof(expected)) == 0);

        // With bgr565 = true, R and B are swapped in the wire bytes.
        monad::EncodeMk3ScreenPacket(1, {12, 34, 4, 2}, buf, 6, false, true, pkt);
        std::vector<uint16_t> decoded;
        DecodeScreenPacket(pkt, 1, {12, 34, 4, 2}, decoded);
        CHECK(decoded[0] == 0x001F && decoded[1] == 0x07E0 && decoded[2] == 0xF800 && decoded[3] == 0xFFFF);
        CHECK(decoded[4] == monad::SwapRgbBgr565(0x1234) && decoded[5] == monad::SwapRgbBgr565(0x5678));
    }

    // 4. RLE compression shrinks a flat 48x16 area by > 10x and round-trips cleanly.
    {
        const monad::Rect area{16, 8, 48, 16};
        std::vector<uint16_t> flat(size_t(area.w) * size_t(area.h), 0x3A9C);
        std::vector<uint8_t> rawPkt, rlePkt;
        monad::EncodeMk3ScreenPacket(0, area, flat.data(), area.w, false, false, rawPkt);
        monad::EncodeMk3ScreenPacket(0, area, flat.data(), area.w, true, false, rlePkt);
        CHECK(rawPkt.size() > rlePkt.size() * 10);

        std::vector<uint16_t> decRaw, decRle;
        DecodeScreenPacket(rawPkt, 0, area, decRaw);
        DecodeScreenPacket(rlePkt, 0, area, decRle);
        CHECK(decRaw == flat);
        CHECK(decRle == flat);
    }

    // 5. Round-trip verification on striped, mixed-threshold (3 raw + 4 RLE + raw), and pseudo-random 4x2-aligned rects.
    {
        const monad::Rect area{8, 4, 24, 10};
        const size_t total = size_t(area.w) * size_t(area.h);
        std::vector<uint16_t> striped(total), mixed(total), randomPx(total);
        for (size_t i = 0; i < total; ++i) {
            striped[i] = ((i / 2) % 2 == 0) ? 0x1111 : 0x2222;
        }
        // 3 identical pairs (must stay raw), then 4 identical pairs (must RLE), then varying pairs.
        for (size_t i = 0; i < total; i += 2) {
            const size_t pairIdx = i / 2;
            uint16_t v0 = uint16_t(pairIdx * 17u + 1u);
            uint16_t v1 = uint16_t(pairIdx * 31u + 3u);
            if (pairIdx < 3) {
                v0 = 0xAAAA;
                v1 = 0x5555;
            } else if (pairIdx < 7) {
                v0 = 0x0F0F;
                v1 = 0xF0F0;
            }
            mixed[i] = v0;
            mixed[i + 1] = v1;
        }
        uint32_t rng = 0x12345678u;
        for (size_t i = 0; i < total; ++i) {
            rng = rng * 1664525u + 1013904223u;
            randomPx[i] = uint16_t(rng >> 16);
        }

        for (const auto* src : {&striped, &mixed, &randomPx}) {
            for (bool rle : {false, true}) {
                std::vector<uint8_t> pkt;
                std::vector<uint16_t> decoded;
                monad::EncodeMk3ScreenPacket(0, area, src->data(), area.w, rle, false, pkt);
                DecodeScreenPacket(pkt, 0, area, decoded);
                CHECK(decoded == *src);
            }
        }
    }
}

void TestPerformLeds() {
    monad::PanelState st{};
    st.perform = true;
    st.throwHeld = 1u << monad::kStutter4;  // bottom left
    st.throwAmount = 0.5f;
    uint8_t out[63];
    monad::BuildMk3PadLedReport(st, out);
    for (int pad = 0; pad < 16; ++pad) CHECK((out[26 + pad] & 3) == (pad == 12 ? 3 : 1));
    for (int i = 0; i < 25; ++i) CHECK((out[1 + i] & 3) == (i <= 12 ? 3 : 0));  // without a finger on the strip
    monad::BuildMk3ButtonLedReport(st, out);
    CHECK(out[28] == 127);
}

void TestPadLedReport() {
    auto checkValidPalette = [](const uint8_t report[42]) {
        CHECK(report[0] == 0x81);
        for (int i = 1; i <= 25; ++i) {
            const uint8_t col = uint8_t(report[i] >> 2);
            const uint8_t intensity = uint8_t(report[i] & 3u);
            CHECK(col >= 1 && col <= 17);
            CHECK(intensity <= 3);
        }
        for (int pad = 0; pad < 16; ++pad) {
            const uint8_t b = report[26 + pad];
            const uint8_t col = uint8_t(b >> 2);
            const uint8_t intensity = uint8_t(b & 3u);
            CHECK(col >= 1 && col <= 17);
            CHECK(intensity <= 3);
        }
    };

    // SOUND view: all pads dimly lit (intensity == 1) in track palette colour; pitch strip idle center LED lit.
    {
        monad::PanelState st{};
        st.view = 0;
        st.track = 2;  // purple -> palette 13
        uint8_t report[42];
        monad::BuildMk3PadLedReport(st, report);
        checkValidPalette(report);
        CHECK((report[1 + 12] & 3u) == 1u);
        for (int pad = 0; pad < 16; ++pad) {
            CHECK(report[26 + pad] == uint8_t((13 << 2) | 1));
        }
    }

    // Smart Strip touched in MOD mode lights LEDs 0..pos.
    {
        monad::PanelState st{};
        st.track = 0;
        st.stripMode = monad::StripMode::Mod;
        st.stripPos = 0.5f;
        uint8_t report[42];
        monad::BuildMk3PadLedReport(st, report);
        checkValidPalette(report);
        CHECK((report[1 + 0] & 3u) == 3u && (report[1 + 12] & 3u) == 3u && (report[1 + 24] & 3u) == 0u);
    }

    // SEQ / STEP pad mode: playhead white flash (17, 3), active steps (trackCol, 2), selected step (trackCol, 1), others (trackCol, 0).
    {
        monad::PanelState st{};
        st.view = 1;
        st.padMode = monad::PadMode::Step;
        st.track = 0;  // blue -> palette 10
        st.playing = true;
        st.seqLength = 16;
        st.seqStep = 12;          // musical pad 12 -> hardware pad 0
        st.seqActiveMask = 0x0001u | (1u << 12);  // musical pad 0 (hw 12) and musical pad 12 (hw 0)
        st.seqSelectedStep = 3;   // musical pad 3 -> hardware pad 15
        uint8_t report[42];
        monad::BuildMk3PadLedReport(st, report);
        checkValidPalette(report);

        CHECK(report[26 + 0] == uint8_t((17 << 2) | 3));   // playhead wins over active
        CHECK(report[26 + 12] == uint8_t((10 << 2) | 2));  // active step
        CHECK(report[26 + 15] == uint8_t((10 << 2) | 1));  // selected step
        CHECK(report[26 + 5] == uint8_t((10 << 2) | 0));   // inactive unselected

        // The second page: its mask, but the playhead and the selected step are counted from the first one.
        st.seqLength = 64;
        st.seqPage = 1;
        st.seqPages = 4;
        monad::BuildMk3PadLedReport(st, report);
        CHECK(report[26 + 0] == uint8_t((10 << 2) | 2) && report[26 + 15] == uint8_t((10 << 2) | 0), "both are on page 1");
        st.seqStep = 64 + 16 + 12;
        st.seqSelectedStep = 16 + 3;
        monad::BuildMk3PadLedReport(st, report);
        CHECK(report[26 + 0] == uint8_t((17 << 2) | 3) && report[26 + 15] == uint8_t((10 << 2) | 1));

        uint8_t buttons[63];
        const auto arrows = [&](int page, int pages) {
            st.seqPage = uint8_t(page), st.seqPages = uint8_t(pages);
            monad::BuildMk3ButtonLedReport(st, buttons);
            return (buttons[7] > 16 ? 10 : 0) + (buttons[8] > 16 ? 1 : 0);
        };
        CHECK(arrows(0, 1) == 0 && arrows(0, 4) == 1 && arrows(2, 4) == 11 && arrows(3, 4) == 10);
    }

    // Button LED report 0x80.
    {
        monad::PanelState st{};
        st.view = 1;
        st.track = 0;
        st.playing = true;
        st.soloTracks = 0x01;
        st.padMode = monad::PadMode::Chords;
        st.fixedVel = true;
        st.overlay = monad::Overlay::Pattern;
        st.lockActive = true;
        st.eventsMode = true;
        st.automation = true;
        st.dupHeld = true;
        uint8_t btn[63];
        monad::BuildMk3ButtonLedReport(st, btn);
        CHECK(btn[0] == 0x80);
        // Byte numbers from docs/HARDWARE.md: arranger, display 2, play, solo, chords, fixed vel, scene,
        // pattern, duplicate, lock, events, auto.
        for (int lit : {11, 3, 14, 17, 20, 42, 57, 49, 46, 51, 52, 55, 25, 53})
            CHECK(btn[lit] == 127, "LED %d", lit);
        // Channel, mixer, browser, file, macro, display 1, rec, pad mode, mute.
        for (int dim : {1, 4, 5, 9, 12, 13, 43, 47, 58}) CHECK(btn[dim] == 16, "LED %d", dim);
        // Settings and the 4D encoder's lights have no function.
        for (int off : {10, 59, 60, 61, 62}) CHECK(btn[off] == 0, "LED %d", off);
        CHECK(btn[30] == uint8_t((10 << 2) | 3));  // group A is selected, in blue
        CHECK(btn[6] == 68);                       // sampling: dim white

        st.overlay = monad::Overlay::Browser;
        st.view = 2;
        monad::BuildMk3ButtonLedReport(st, btn);
        CHECK(btn[5] == 127 && btn[52] == 16 && btn[6] == 71);
        st.overlay = monad::Overlay::File;
        monad::BuildMk3ButtonLedReport(st, btn);
        CHECK(btn[9] == 127 && btn[5] == 16);
        st.overlay = monad::Overlay::Macro;
        monad::BuildMk3ButtonLedReport(st, btn);
        CHECK(btn[12] == 127 && btn[9] == 16);
        st.overlay = monad::Overlay::None;
        st.macroAssign = true;
        monad::BuildMk3ButtonLedReport(st, btn);
        CHECK(btn[12] == 127, "a macro waits for a knob");
    }
}

}  // namespace

int main() {
    TestControlReports();
    TestPadReports();
    TestScreenEncoder();
    TestPadLedReport();
    TestPerformLeds();
    std::printf("mk3_test ok\n");
    return 0;
}
