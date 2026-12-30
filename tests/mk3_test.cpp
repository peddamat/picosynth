#include "check.h"
#include "hal/linux/Mk3Protocol.h"
#include "hal/linux/Mk3Watch.h"
#include "ui/ShiftButtons.h"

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

    // 2. All mapped buttons (the keys above the screens, Play, Engine, Mute, Track 1-8).
    {
        dec.Reset();
        auto r = MakeControlReport();
        dec.Feed(r.data(), r.size(), false, ev);
        ev.clear();

        // The keys above the screens: seven in byte 9, the last in byte 1.
        const uint8_t b9Bits[7] = {0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40};
        const monad::Button b9Btns[7] = {monad::Button::ViewSound, monad::Button::ViewSeq,
                                         monad::Button::ViewSampler, monad::Button::ViewMix,
                                         monad::Button::Action1, monad::Button(int(monad::Button::Action1) + 1),
                                         monad::Button(int(monad::Button::Action1) + 2)};
        for (int i = 0; i < 7; ++i) {
            r[9] = b9Bits[i];
            ev.clear();
            dec.Feed(r.data(), r.size(), false, ev);
            CHECK(ev.size() == 1);
            CHECK(ev[0].type == monad::InputEvent::Type::Button && ev[0].index == uint8_t(b9Btns[i]));
        }
        r[9] = 0;
        r[1] = 0x80;
        ev.clear();
        dec.Feed(r.data(), r.size(), false, ev);
        CHECK(ev.size() == 1 && ev[0].index == uint8_t(monad::Button::Action4));
        r[1] = 0;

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
        // MUTE also says when it is let go.
        ev.clear();
        dec.Feed(r.data(), r.size(), false, ev);
        CHECK(ev.size() == 1 && ev[0].index == uint8_t(monad::Button::Mute) && ev[0].value == 0.0f);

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

    // 3. Arrows emit PagePrev/PageNext (with SHIFT too, the app makes octaves of them), plus 4D nav encoder and new buttons.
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
              ev[1].index == uint8_t(monad::Button::PagePrev));
        r[8] = 0x00;
        r[7] = 0x04;
        ev.clear();
        dec.Feed(r.data(), r.size(), false, ev);
        CHECK(ev.size() == 1 && ev[0].type == monad::InputEvent::Type::Button &&
              ev[0].index == uint8_t(monad::Button::PageNext));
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
        ev.clear();
        dec.Feed(r.data(), r.size(), false, ev);
        CHECK(ev.size() == 1 && ev[0].index == uint8_t(monad::Button::Solo) && ev[0].value == 0.0f);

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
        r[1] = 0x00;
        ev.clear();
        dec.Feed(r.data(), r.size(), false, ev);
        CHECK(ev.size() == 1 && ev[0].index == uint8_t(monad::Button::NavPush) && ev[0].value == 0.0f, "it is let go");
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

    // 5d. BROWSER is bit 0x04 of byte 8, and FILE bit 0x10. MACRO is bit 0x01 of byte 7, and SETTINGS 0x02.
    {
        dec.Reset();
        auto r = MakeControlReport();
        dec.Feed(r.data(), r.size(), false, ev);
        r[7] = 0x01 | 0x02;
        r[8] = 0x04 | 0x10 | 0x20;
        ev.clear();
        dec.Feed(r.data(), r.size(), false, ev);
        CHECK(ev.size() == 5 && ev[0].index == uint8_t(monad::Button::Browser));
        CHECK(ev[1].index == uint8_t(monad::Button::File));
        CHECK(ev[2].index == uint8_t(monad::Button::Settings));
        CHECK(ev[3].index == uint8_t(monad::Button::Auto));
        CHECK(ev[4].index == uint8_t(monad::Button::Macro));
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
        CHECK(ev[0].type == monad::InputEvent::Type::PadHit && ev[0].index == 12 &&
              Near(ev[0].value, float(0x0042) / 4095.0f));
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

// The MK3 is unplugged with a pad, SHIFT, a knob and the strip held.
void TestReleaseAll() {
    using T = monad::InputEvent::Type;
    monad::Mk3HidDecoder dec;
    std::vector<monad::InputEvent> ev;
    dec.ReleaseAll(ev);
    CHECK(ev.empty());

    auto r = MakeControlReport();
    r[11] = 5;
    for (int i = 0; i < 8; ++i) SetEncoder(r, i, uint16_t(100 * i + 77));
    dec.Feed(r.data(), r.size(), ev);
    r[1] = 0x40;   // SHIFT
    r[10] = 0x80;  // knob 1 touched
    r[30] = 200;   // strip
    dec.Feed(r.data(), r.size(), ev);
    std::array<uint8_t, 64> pad{};
    pad[0] = 0x02;
    SetPadEntry(pad.data(), 0, 0, 1, 0x0800);  // mus 12
    dec.Feed(pad.data(), pad.size(), ev);

    ev.clear();
    dec.ReleaseAll(ev);
    int shift = 0, touch = 0, strip = 0, pads = 0;
    for (const monad::InputEvent& e : ev) {
        shift += e.type == T::Button && e.index == uint8_t(monad::Button::Shift) && e.value == 0.0f;
        touch += e.type == T::EncoderTouch && e.index == 0 && e.value == 0.0f;
        strip += e.type == T::StripTouch && e.value < 0.0f;
        pads += e.type == T::PadHit && e.index == 12 && e.value == 0.0f;
    }
    CHECK(ev.size() == 4 && shift == 1 && touch == 1 && strip == 1 && pads == 1);

    // The first report after it was plugged in again has other knob positions, which nobody turned.
    ev.clear();
    dec.ReleaseAll(ev);
    dec.Feed(MakeControlReport().data(), 42, ev);
    CHECK(ev.empty());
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

constexpr int kWhite = 17, kRed = 1;
constexpr int kTracks[8] = {10, 2, 13, 7, 5, 15, 11, 8};
constexpr uint8_t Bright(int palette) { return uint8_t(palette << 2 | 3); }
constexpr uint8_t Dim(int palette) { return uint8_t(palette << 2 | 1); }
// Pad 0 is bottom left. The MK3 counts from the top left.
constexpr int PadByte(int pad) { return 26 + (3 - pad / 4) * 4 + pad % 4; }

struct Reports {
    uint8_t pads[42], buttons[63];
    explicit Reports(const monad::PanelState& s) {
        const monad::PanelLights lights = monad::LightsFor(s);
        monad::BuildMk3PadLedReport(lights, pads);
        monad::BuildMk3ButtonLedReport(lights, buttons);
        CHECK(pads[0] == 0x81 && buttons[0] == 0x80);
        for (int i = 1; i < 42; ++i) CHECK(pads[i] == 0 || (pads[i] >= 4 && pads[i] <= Bright(17)), "off is a plain 0");
        for (int i = 1; i < 63; ++i) {
            if (i == 6 || (i >= 30 && i <= 37) || i >= 59)
                CHECK(buttons[i] == 0 || (buttons[i] >= 4 && buttons[i] <= Bright(17)));
            else
                CHECK(buttons[i] == 0 || buttons[i] == 16 || buttons[i] == 127);
        }
    }
    int Pad(int pad) const { return pads[PadByte(pad)]; }
    int Strip(int i) const { return pads[1 + i]; }
};

void TestPadLights() {
    using namespace monad;
    {
        PanelState s;
        s.track = 2;
        for (int pad = 0; pad < 16; ++pad) CHECK(Reports(s).Pad(pad) == Dim(kTracks[2]));
        s.padsHeld = 1u << 5;
        CHECK(Reports(s).Pad(5) == Bright(kWhite) && Reports(s).Pad(4) == Dim(kTracks[2]));
        s.rec = true;
        CHECK(Reports(s).Pad(5) == Bright(kRed), "it is recorded");
    }
    {  // steps
        PanelState s;
        s.padMode = PadMode::Step;
        s.playing = true;
        s.seqStep = 16 + 12;
        s.seqActiveMask = 1u << 0 | 1u << 12;
        s.seqSelectedStep = 3;
        const Reports r(s);
        CHECK(s.view == 0 && r.Pad(12) == Bright(kWhite), "the playing step shows in every view");
        CHECK(r.Pad(0) == Bright(kTracks[0]) && r.Pad(3) == Dim(kTracks[0]));
        CHECK(r.Pad(5) == 0, "an empty step is really off");

        s.seqLength = 40;  // the third page has 8 steps
        s.seqPage = 2, s.seqPages = 3;
        s.seqActiveMask = 0xFFFF;
        s.seqSelectedStep = 32 + 3;
        s.seqStep = 40 + 32 + 7;
        const Reports third(s);
        CHECK(third.Pad(7) == Bright(kWhite) && third.Pad(3) == Bright(kTracks[0]) && third.Pad(8) == 0);
        s.seqStep = 7;
        CHECK(Reports(s).Pad(7) == Bright(kTracks[0]), "it plays on another page");
    }
    {  // patterns and scenes
        PanelState s;
        s.track = 1;
        s.overlay = Overlay::Pattern;
        s.filledPats = 0x3;
        s.queuedPat = 3;
        Reports r(s);
        CHECK(r.Pad(0) == Bright(kWhite) && r.Pad(1) == Bright(kTracks[1]) && r.Pad(2) == Dim(kTracks[1]));
        CHECK(r.Pad(3) == Bright(kTracks[1]) && r.Pad(4) == Dim(kTracks[1]), "the others play notes");
        s.beat = false;
        s.padMode = PadMode::Step;
        r = Reports(s);
        CHECK(r.Pad(3) == 0 && r.Pad(0) == Bright(kWhite) && r.Pad(4) == 0, "it waits for the next bar");
        s.overlay = Overlay::Song;
        s.activeScene = 2;
        s.queuedScene = 7;
        s.filledScenes = 0x7;
        r = Reports(s);
        CHECK(r.Pad(2) == Bright(kWhite) && r.Pad(1) == Bright(kTracks[1]) && r.Pad(3) == Dim(kTracks[1]));
        CHECK(r.Pad(7) == 0 && r.Pad(8) == 0);
    }
    {  // while a button is held
        PanelState s;
        s.seqActiveMask = 1u << 4;
        s.seqLockMask = 1u << 6;
        s.eraseHeld = true;
        Reports r(s);
        for (int pad = 0; pad < 16; ++pad) CHECK(r.Pad(pad) == (pad == 4 || pad == 6 ? Bright(kRed) : 0));
        s.eraseHeld = false;
        s.dupHeld = true;
        s.filledPats = 0x5;
        r = Reports(s);
        CHECK(r.Pad(0) == Bright(kWhite) && r.Pad(1) == Dim(kTracks[0]) && r.Pad(2) == Bright(kTracks[0]) && r.Pad(4) == 0);
    }
}

// A lesson names the key above the screen. The button at the left that does the same keeps its own light.
void TestLessonLights() {
    using namespace monad;
    constexpr int kKeyByte[4] = {13, 14, 15, 16}, kLeftByte[4] = {1, 3, 0, 4};
    for (int view = 0; view < 4; ++view)
        for (int asked = 0; asked < 4; ++asked) {
            PanelState s;
            s.view = view;
            const Reports before(s);
            for (int v = 0; v < 4; ++v)
                if (kLeftByte[v]) CHECK(before.buttons[kLeftByte[v]] == before.buttons[kKeyByte[v]] && before.buttons[kKeyByte[v]] == (v == view ? 127 : 16));
            s.learning = true;
            s.learnTarget.kind = LearnTarget::Kind::Press;
            s.learnTarget.button = Button(int(Button::ViewSound) + asked);
            for (const bool blink : {true, false}) {
                s.learnBlink = blink;
                const Reports r(s);
                for (int v = 0; v < 4; ++v) {
                    CHECK(r.buttons[kKeyByte[v]] == (v == asked ? (blink ? 127 : 0) : before.buttons[kKeyByte[v]]));
                    if (kLeftByte[v]) CHECK(r.buttons[kLeftByte[v]] == before.buttons[kLeftByte[v]], "view %d, asked %d", v, asked);
                }
            }
        }
}

void TestStripLights() {
    using namespace monad;
    PanelState s;
    const auto lit = [&s](int intensity) {
        const Reports r(s);
        uint32_t mask = 0;
        for (int i = 0; i < 25; ++i) mask |= uint32_t((r.Strip(i) & 3) == intensity) << i;
        return mask;
    };
    CHECK(lit(1) == 1u << 12 && lit(3) == 0);
    s.stripPos = 0.75f;
    for (StripMode mode : {StripMode::Pitch, StripMode::Mod, StripMode::Perform}) {
        s.stripMode = mode;
        CHECK(lit(3) == 0x7Fu << 12 && lit(1) == 0, "from the middle, where it does nothing");
    }
    // One field for each note it plays, with a gap between them.
    s.stripMode = StripMode::Notes;
    s.brain.chord = ChordType(0);
    uint8_t notes[4];
    const int count = PadChordNotes(0, s.octave, s.brain.root, s.brain.scale, s.brain.chord, notes);
    s.stripPos = -1.0f;
    uint32_t mask = lit(1);
    int fields = 0;
    for (int i = 0; i < 25; ++i) fields += (mask >> i & 1) != 0 && (i == 0 || (mask >> (i - 1) & 1) == 0);
    CHECK(fields == count, "%d fields for %d notes", fields, count);
    s.stripPos = 0.0f;
    CHECK(lit(3) == 0x3Fu);

    s = PanelState();
    s.perform = true;
    s.throwHeld = 1u << kStutter4;
    s.throwAmount = 0.5f;
    const Reports r(s);
    for (int pad = 0; pad < 16; ++pad) CHECK(r.Pad(pad) == (pad == kStutter4 ? Bright(kWhite) : Dim(kTracks[0])));
    CHECK(lit(3) == 0x1FFFu, "without a finger on the strip");
    CHECK(r.buttons[28] == 127);

    s.throwPage = 1;
    s.throwHeld = 1u << kStutter4 | 1u << (kRestThrows + kCut);
    const Reports second(s);
    for (int pad = 0; pad < 16; ++pad)
        CHECK(second.Pad(pad) == (pad == 8 + kCut ? Bright(kWhite) : Dim(kTracks[0])), "the second page, pad %d", pad);
}

void TestButtonLights() {
    using namespace monad;
    // Byte numbers from docs/HARDWARE.md.
    const auto check = [](const PanelState& s, std::initializer_list<int> bright, std::initializer_list<int> dim,
                          std::initializer_list<int> off) {
        const Reports r(s);
        const auto level = [&r](int i) {
            const bool color = i == 6 || (i >= 30 && i <= 37) || i >= 59;
            return color ? r.buttons[i] & 3 : r.buttons[i] == 127 ? 3 : r.buttons[i] == 16 ? 1 : 0;
        };
        for (int i : bright) CHECK(level(i) == 3, "light %d is %d", i, r.buttons[i]);
        for (int i : dim) CHECK(level(i) == 1, "light %d is %d", i, r.buttons[i]);
        for (int i : off) CHECK(r.buttons[i] == 0, "light %d is %d", i, r.buttons[i]);
    };
    PanelState s;
    s.view = 1;
    s.playing = true;
    s.soloTracks = 0x01;
    s.padMode = PadMode::Chords;
    s.fixedVel = s.lockActive = s.eventsMode = s.automation = true;
    s.keys[0].state = ActionKey::On;
    // Arranger, display keys 2 and 5, play, solo, chords, fixed velocity, lock, events, auto, pitch, follow.
    // Dim: channel, display key 1, rec, pad mode, mute, tap, shift, erase, around the 4D encoder, and < and >, which are the octave.
    check(s, {3, 14, 17, 42, 57, 49, 46, 25, 53, 11, 26, 41}, {1, 13, 43, 47, 58, 40, 45, 39, 59, 60, 61, 62, 7, 8}, {});
    s.tapped = true;
    check(s, {40}, {}, {});
    s.octave = 7;
    check(s, {}, {60, 61, 62, 7}, {59, 8});
    s.octave = 0;
    check(s, {}, {59, 8}, {62, 7});
    s.seqPages = 2;  // on SEQ they turn the pages of a longer pattern
    check(s, {}, {8}, {7});
    s.seqPage = 1;
    check(s, {}, {7}, {8});
    s.seqPages = 1;
    s.seqPage = 0;
    // In a list, around the 4D encoder is what there is to go to.
    s.overlay = Overlay::Browser;
    s.listOpen = s.listSideways = s.listDown = s.listRight = true;
    check(s, {}, {61, 62}, {59, 60});
    s.overlay = Overlay::None;
    s.listOpen = s.listSideways = s.listDown = s.listRight = false;

    // The keys above the right screen, also with SHIFT.
    s.keys[1].state = ActionKey::Ready;
    s.keys[3].state = ActionKey::Asks;
    check(s, {17, 20}, {18}, {19});
    s.beat = false;
    check(s, {17}, {18}, {19, 20});
    s.beat = true;
    s.shiftHeld = true;
    check(s, {}, {}, {17, 18, 19, 20});
    s.shiftKeys = true;
    check(s, {17, 18, 20}, {}, {19});
    s.shiftHeld = s.shiftKeys = false;

    // One light for the page that is open.
    s.overlay = Overlay::Pattern;
    check(s, {52}, {51, 3, 14}, {});
    s.overlay = Overlay::Song;
    check(s, {51}, {52, 3, 14}, {});
    s.overlay = Overlay::Browser;
    check(s, {5}, {51, 52, 9, 12}, {});
    s.overlay = Overlay::File;
    check(s, {9}, {5, 12}, {});
    s.overlay = Overlay::Versions;  // a part of it
    check(s, {9}, {5, 12}, {});
    s.overlay = Overlay::Macro;
    check(s, {12}, {9}, {});
    s.overlay = Overlay::None;
    s.macroAssign = true;
    check(s, {12}, {}, {});
    s.beat = false;
    check(s, {}, {}, {12});  // waits for a knob

    s = PanelState();
    s.view = 1;
    s.seqPages = 4;
    check(s, {}, {8}, {7});
    s.seqPage = 2;
    check(s, {}, {7, 8}, {});
    s.seqPage = 3;
    check(s, {}, {7}, {8});

    // Groups in their colours. What cannot be heard is off.
    s = PanelState();
    s.track = 1;
    s.mutedTracks = 0x06;
    Reports r(s);
    CHECK(r.buttons[31] == Bright(kTracks[1]) && r.buttons[30] == Dim(kTracks[0]) && r.buttons[32] == 0);
    s.soloTracks = 0x08;
    r = Reports(s);
    CHECK(r.buttons[31] == Bright(kTracks[1]) && r.buttons[30] == 0 && r.buttons[33] == Dim(kTracks[3]));

    // While a button is held.
    s = PanelState();
    s.playing = true;
    s.eraseHeld = true;
    s.view = 1;
    s.seqPages = 2;
    check(s, {39, 8, 30}, {31}, {7, 42, 17, 47, 45, 1});
    s.eraseHeld = false;
    s.shiftHeld = true;
    // What SHIFT + a button does now, as App::PanelFor finds it.
    PatternState pattern{};
    pattern.tracks[0].length = 32;
    UiState ui;
    ui.view = View::Seq;
    ui.pattern = &pattern;
    s.shiftButtons = WorkingShiftButtons(ui);
    check(s, {45, 55, 9, 12, 28, 7, 8}, {}, {42, 47, 1, 5, 54, 39, 30, 31, 59});
    pattern.tracks[0].length = 33;
    s.shiftButtons = WorkingShiftButtons(ui);
    check(s, {}, {}, {55});  // too long to be doubled
    s.shiftHeld = false;
    s.dupHeld = true;
    check(s, {55, 54, 30}, {31}, {7, 8, 42, 39});
}

// Waiting for an MK3 that is missing, slow, or on USB without answering.
void TestWatch() {
    using monad::Mk3Watch;
    struct Seen {
        int resets = 0, said = 0;
    };
    Mk3Watch watch;
    Mk3Watch::Time now{};
    const auto run = [&](bool onUsb, bool hidraw, double seconds) {
        Seen seen;
        for (int i = 0; i < int(seconds * 10); ++i) {
            const Mk3Watch::Advice a = watch.Look(onUsb, hidraw, now);
            seen.resets += a.reset;
            seen.said += a.say != nullptr;
            now += std::chrono::milliseconds(100);
        }
        return seen;
    };

    Seen s = run(false, false, 60);
    CHECK(s.resets == 0 && s.said == 1, "%d resets, %d lines", s.resets, s.said);
    s = run(true, false, 1.5);  // a normal start
    CHECK(s.resets == 0 && s.said == 0, "%d resets, %d lines", s.resets, s.said);
    s = run(true, true, 60);  // another reason, so no reset
    CHECK(s.resets == 0 && s.said == 0, "%d resets, %d lines", s.resets, s.said);
    watch.Opened();

    s = run(true, false, 9.5);  // the kernel may still be trying
    CHECK(s.resets == 0 && s.said == 1, "%d resets, %d lines", s.resets, s.said);
    s = run(true, false, 1);
    CHECK(s.resets == 1 && s.said == 1, "%d resets, %d lines", s.resets, s.said);
    // A reset takes it off the bus for a moment. That must not start the count again.
    run(false, false, 0.5);
    s = run(true, false, 600);
    CHECK(s.resets == Mk3Watch::kResets - 1, "%d resets", s.resets);
    s = run(true, false, 600);  // given up, and quiet
    CHECK(s.resets == 0 && s.said == 0, "%d resets, %d lines", s.resets, s.said);

    run(false, false, 5);  // pulled and plugged in again
    s = run(true, false, 600);
    CHECK(s.resets == Mk3Watch::kResets, "%d resets", s.resets);
}

void TestBacklight() {
    using monad::Mk3Backlight;
    using monad::SetMk3Backlight;
    uint8_t report[12] = {0xF8, 0xE0, 0x01, 0x10, 0x01, 5, 6, 7, 80, 9, 10, 11};
    CHECK(Mk3Backlight(report, sizeof report) == 80 && Mk3Backlight(report, 8) == -1);
    CHECK(!SetMk3Backlight(report, sizeof report, 101) && !SetMk3Backlight(report, sizeof report, -1) && report[0] == 0xF8);
    CHECK(SetMk3Backlight(report, sizeof report, 30));
    const uint8_t wanted[12] = {0xF9, 0xE0, 0x01, 0x10, 0x01, 5, 6, 7, 30, 9, 10, 11};
    CHECK(std::memcmp(report, wanted, sizeof report) == 0, "only the number and byte 8 may change");
    // Anything else must not be written back.
    for (int byte = 0; byte < 5; ++byte) {
        uint8_t other[12] = {0xF8, 0xE0, 0x01, 0x10, 0x01, 0, 0, 0, 80};
        other[byte] ^= 1;
        uint8_t before[12];
        std::memcpy(before, other, sizeof other);
        CHECK(!SetMk3Backlight(other, sizeof other, 50) && std::memcmp(before, other, sizeof other) == 0);
    }
}

}  // namespace

int main() {
    TestBacklight();
    TestControlReports();
    TestPadReports();
    TestReleaseAll();
    TestScreenEncoder();
    TestPadLights();
    TestLessonLights();
    TestStripLights();
    TestButtonLights();
    TestWatch();
    std::printf("mk3_test ok\n");
    return 0;
}
