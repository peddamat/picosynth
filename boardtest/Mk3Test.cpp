// Checks a Maschine MK3 step by step: screens, every button with its light, knobs, pads, and sound with everything
// running. The person follows the left screen. Everything found goes into the report. See boardtest/README.md.
#include <dirent.h>
#include <signal.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

#include "Report.h"
#include "Screens.h"
#include "hal/linux/Mk3Controls.h"
#include "hal/linux/Mk3Protocol.h"
#include "hal/linux/Mk3Usb.h"
#include "ui/Framebuffer.h"

using namespace monad;

namespace {

constexpr int kNumControls = int(sizeof kMk3Controls / sizeof kMk3Controls[0]);

constexpr bool TableIsComplete() {
    for (int light = 1; light <= 62; ++light) {
        int found = 0;
        for (const Mk3Control& c : kMk3Controls) found += c.light == light;
        if (found != 1) return false;
    }
    for (int i = 0; i < kNumControls; ++i)
        for (int k = 0; k < i; ++k)
            if (kMk3Controls[i].byte == kMk3Controls[k].byte && kMk3Controls[i].bit == kMk3Controls[k].bit) return false;
    return true;
}
static_assert(TableIsComplete(), "every light and every bit exactly once");

constexpr uint8_t kWhite = 17, kBright = 3;
constexpr uint8_t PadColor(int color, int intensity) { return uint8_t(color << 2 | intensity); }
// The colours of the eight tracks, as in Mk3Protocol.cpp.
constexpr uint8_t kTrackPalette[8] = {10, 2, 13, 7, 5, 15, 11, 8};

volatile sig_atomic_t g_stop = 0;
void OnSignal(int) { g_stop = 1; }

double Seconds(clockid_t clock = CLOCK_MONOTONIC) {
    timespec t;
    clock_gettime(clock, &t);
    return double(t.tv_sec) + double(t.tv_nsec) * 1e-9;
}

// What the person is asked to do, so that the simulated MK3 can do it.
enum class Task { None, Button, Touch, Knob, Nav, Strip, Pad, AnyPad, HoldPad, Answer };

struct Device {
    Mk3Backend& screens;
    std::function<int(uint8_t*, size_t, int)> read;
    std::function<bool(const uint8_t*, size_t)> send;
    std::function<void(bool)> useRle;
    std::function<bool()> gone;
    std::function<void(Task, int)> asked;
    std::function<void(const char*)> shown;
    double pace = 1.0;  // of all waiting times. The simulation is faster
};

struct PadEvent {
    int pad, type, value;
};

class Check {
public:
    explicit Check(Device& device) : d_(device) {}

    int Run() {
        ClearLights();
        Speed();
        Buttons();
        Knobs();
        Strip();
        Pads();
        Questions();
        ClearLights();
        if (Done()) Say("\nSTOPPED before the end%s\n", d_.gone() ? ": the MK3 is gone" : "");
        Say("\n== RESULT: %d problems, %d of %d screen transfers failed\n", problems_, failed_, sent_);
        return problems_ || failed_ || Done() ? 1 : 0;
    }

    void Goodbye(const char* text) { Page(text, "", ""); }

private:
    bool Done() const { return g_stop || d_.gone(); }
    void Problem() { ++problems_; }

    // ---- Lights

    void ClearLights() {
        std::memset(pads_, 0, sizeof pads_);
        std::memset(buttons_, 0, sizeof buttons_);
        SendLights();
    }
    void SendLights() {
        pads_[0] = 0x81;
        buttons_[0] = 0x80;
        if ((!d_.send(pads_, sizeof pads_) || !d_.send(buttons_, sizeof buttons_)) && !lightsFailed_ && !d_.gone()) {
            Say("  PROBLEM: light report not accepted\n");
            Problem();
            lightsFailed_ = true;
        }
    }
    void Light(int light) { buttons_[light] = Mk3LightHasColor(light) ? PadColor(kWhite, kBright) : 127; }
    void PadLight(int pad, uint8_t value) { pads_[26 + pad] = value; }

    // ---- Screens

    bool Send(int screen, const Framebuffer& fb, const Rect& r) {
        ++sent_;
        const bool ok = d_.screens.Blit(screen, r, fb.Row(r.y) + r.x, fb.Width());
        failed_ += !ok;
        return ok;
    }
    bool SendAll(int screen, const Framebuffer& fb) { return Send(screen, fb, {0, 0, kScreenW, kScreenH}); }

    void Explain(const char* text) {
        if (rightText_ == text) return;
        rightText_ = text;
        right_.Fill({0, 0, kScreenW, kScreenH}, 0);
        int y = 90;
        for (size_t at = 0; at <= rightText_.size();) {
            const size_t end = std::min(rightText_.find('\n', at), rightText_.size());
            right_.Text(kFontTitle, 24, y, rightText_.substr(at, end - at).c_str(), 0xF8F8F8);
            at = end + 1;
            y += 28;
        }
        SendAll(1, right_);
    }

    // Big text on the left screen, with a line below, and an explanation on the right one.
    void Page(const char* title, const char* line, const char* right, const char* note = "") {
        left_.Fill({0, 0, kScreenW, kScreenH}, 0);
        left_.TextCentered(kFontDisplay, kScreenW / 2, 130, title, 0xF8F8F8);
        left_.TextCentered(kFontTitle, kScreenW / 2, 170, line, 0xA8A8A8);
        left_.TextCentered(kFontTitle, kScreenW / 2, 215, note, 0xFFB020);
        SendAll(0, left_);
        Explain(right);
        d_.shown(title);
    }

    // ---- Input

    // Reads one report. pressed_ then has the bits that went on, and padEvents_ what the pads did.
    bool Poll(int timeoutMs) {
        pressed_.clear();
        padEvents_.clear();
        uint8_t r[128];
        const int n = d_.read(r, sizeof r, timeoutMs);
        if (n <= 0) return false;
        ++reports_;
        if (r[0] == 0x01 && n >= 42) {
            Controls(r);
        } else if (r[0] == 0x02 && (n == 64 || n == 128)) {
            for (int half = 0; half < n; half += 64) {
                if (r[half] != 0x02) continue;
                for (const uint8_t* e = r + half + 1; e + 3 <= r + half + 64; e += 3) {
                    if (!e[0] && !e[1] && !e[2]) break;
                    padEvents_.push_back({e[0], e[1] >> 4, (e[1] & 15) << 8 | e[2]});
                }
            }
            if (n == 128) ++longReports_;
        } else if (oddReports_++ < 5) {
            std::string hex;
            char b[4];
            for (int i = 0; i < n; ++i) std::snprintf(b, sizeof b, " %02x", r[i]), hex += b;
            Say("  unexpected report, %d bytes:%s\n", n, hex.c_str());
        }
        return true;
    }

    void Controls(const uint8_t* r) {
        for (int byte = 1; byte <= 10; ++byte) {
            const uint8_t rising = uint8_t(r[byte] & ~last_[byte]);
            for (int bit = 1; bit < 256; bit <<= 1)
                if (rising & bit) pressed_.push_back(byte << 8 | bit);
        }
        const auto word = [](const uint8_t* p) { return int(p[0]) | int(p[1]) << 8; };
        if (haveLast_) {
            for (int k = 0; k < 8; ++k) {
                int change = word(r + 12 + 2 * k) - word(last_ + 12 + 2 * k);
                if (change > 500) change -= 1000;
                if (change < -500) change += 1000;
                knob_[k] += change;
                if (word(r + 12 + 2 * k) > 999) knobRange_ = true;
            }
            int nav = (r[11] & 15) - (last_[11] & 15);
            if (nav > 8) nav -= 16;
            if (nav < -8) nav += 16;
            nav_ += nav;
        }
        strip_ = word(r + 30);
        std::memcpy(last_, r, sizeof last_);
        haveLast_ = true;
    }

    // Forgets what was still pressed or turned after the last step.
    void Begin(Task task, int index) {
        for (int i = 0; i < 200 && Poll(0); ++i) {
        }
        d_.asked(task, index);
    }

    static std::string NameOf(int bit) {
        for (const Mk3Control& c : kMk3Controls)
            if ((c.byte << 8 | c.bit) == bit) return c.name;
        if (bit == (1 << 8 | 0x02)) return "PEDAL CONNECTED";
        if (bit == (5 << 8 | 0x01)) return "MIC CONNECTED";
        char text[32];
        std::snprintf(text, sizeof text, "byte %d bit 0x%02x", bit >> 8, bit & 255);
        return text;
    }
    static bool IsTouch(int bit) { return bit >> 8 == 10 || bit == (9 << 8 | 0x80); }

    // ---- Steps

    void Speed() {
        Say("\n== SCREENS, speed\n");
        Framebuffer noise(kScreenW, kScreenH);
        uint32_t random = 1;
        for (int y = 0; y < kScreenH; ++y)
            for (int x = 0; x < kScreenW; ++x) noise.Row(y)[x] = uint16_t((random = random * 1664525u + 1013904223u) >> 16);
        const Framebuffer black(kScreenW, kScreenH);
        Time("full screen, not compressed", 10, [&](int i) { return SendAll(i & 1, noise); });
        Time("full screen, one colour", 10, [&](int i) { return SendAll(i & 1, black); });
        Time("120 x 80, not compressed", 40, [&](int i) { return Send(i & 1, noise, {120 * (i & 3), 80, 120, 80}); });
        Time("4 x 2, the smallest", 100, [&](int i) { return Send(i & 1, noise, {4 * i, 100, 4, 2}); });
        Screens ui;
        Time("groovebox, both screens", 100, [&](int) { return ui.Frame(d_.screens) >= 0; });
        rightText_ = "?";  // draw the right screen again
    }
    template <typename Fn>
    void Time(const char* name, int count, Fn&& send) {
        double worst = 0;
        int bad = 0;
        const double start = Seconds(), cpu = Seconds(CLOCK_THREAD_CPUTIME_ID);
        for (int i = 0; i < count && !Done(); ++i) {
            const double before = Seconds();
            bad += !send(i);
            worst = std::max(worst, Seconds() - before);
        }
        const double all = Seconds() - start, busy = Seconds(CLOCK_THREAD_CPUTIME_ID) - cpu;
        Say("  %-28s %6.1f ms   worst %6.1f ms   CPU %5.1f ms%s\n", name, 1000 * all / count, 1000 * worst, 1000 * busy / count,
            bad ? "   PROBLEM: transfers failed" : "");
        if (bad) Problem();
    }

    void Buttons() {
        Say("\n== BUTTONS AND LIGHTS\n");
        int ok = 0, silent = 0;
        for (int i = 0; i < kNumControls && !Done(); ++i) {
            const Mk3Control& c = kMk3Controls[i];
            const int want = c.byte << 8 | c.bit;
            ClearLights();
            if (c.light) Light(c.light), SendLights();
            char count[32];
            std::snprintf(count, sizeof count, "%d of %d", i + 1, kNumControls);
            const char* help = c.light ? "Press the button that is LIT.\nThe left screen says which one it should be.\n\n"
                                         "If none is lit, wait 10 seconds."
                                       : "This one has no light.\nDo what the left screen says.\n\nIf nothing happens, wait 10 seconds.";
            Page(c.name, count, help);
            Begin(c.Touch() ? Task::Touch : Task::Button, i);

            std::vector<std::string> instead;
            bool found = false;
            const uint32_t before = reports_;
            for (double until = Seconds() + 10 * d_.pace; !found && Seconds() < until && !Done();) {
                if (!Poll(50) || pressed_.empty()) continue;
                found = std::count(pressed_.begin(), pressed_.end(), want) > 0;
                if (found) break;
                std::string other;
                for (int bit : pressed_)
                    if (!IsTouch(bit) || c.Touch()) other = NameOf(bit);
                if (other.empty()) continue;
                if (std::find(instead.begin(), instead.end(), other) == instead.end()) instead.push_back(other);
                if (c.Touch()) continue;  // a hand easily touches two knobs
                if (++wrong_ % 2 == 0) break;
                Page(c.name, count, help, ("That was " + other + ". Press it again.").c_str());
            }
            wrong_ = 0;
            silent = reports_ == before ? silent + 1 : 0;
            if (found) {
                ++ok;
            } else if (!Done()) {
                std::string got;
                for (const auto& name : instead) got += (got.empty() ? "" : ", ") + name;
                Say("  PROBLEM: %s: %s%s\n", c.name, got.empty() ? "nothing" : "got ", got.c_str());
                Problem();
            }
            if (silent == 6) {
                Say("  no reports at all, going on with the next part\n");
                break;
            }
        }
        ClearLights();
        Say("  %d of %d as in docs/HARDWARE.md\n", ok, kNumControls);
    }

    // Waits until something moves, and then until it has rested. Returns false if it never moved.
    bool WaitForMove(const std::function<bool()>& moved, double rest) {
        double last = 0;
        for (const double start = Seconds(); !Done();) {
            if (Poll(20) && moved()) last = Seconds();
            if (last > 0 && Seconds() - last > rest * d_.pace) return true;
            if (last == 0 && Seconds() - start > 15 * d_.pace) return false;
        }
        return false;
    }

    void Knobs() {
        Say("\n== KNOBS, change after one turn to the right\n");
        for (int k = 0; k < 9 && !Done(); ++k) {  // 8 is the 4D encoder
            char title[32];
            if (k < 8) std::snprintf(title, sizeof title, "KNOB %d", k + 1);
            else std::snprintf(title, sizeof title, "4D ENCODER");
            Page(title, "One full turn to the RIGHT, then let go", "Turn it once around, from mark to mark,\nas exactly as you can.");
            Begin(k < 8 ? Task::Knob : Task::Nav, k);
            std::fill(knob_, knob_ + 8, 0);
            nav_ = 0;
            int seen[9] = {};
            const bool moved = WaitForMove([&] {
                bool any = nav_ != seen[8];
                for (int i = 0; i < 8; ++i) any |= knob_[i] != seen[i], seen[i] = knob_[i];
                seen[8] = nav_;
                return any;
            }, 1.0);
            if (Done()) break;
            int most = 8;
            for (int i = 0; i < 8; ++i)
                if (std::abs(knob_[i]) > (most == 8 ? 0 : std::abs(knob_[most]))) most = i;
            if (nav_ != 0 && k == 8) most = 8;
            const int change = most == 8 ? nav_ : knob_[most];
            const bool good = moved && most == k && change > 0;
            Say("  %-12s %5d%s\n", title, change, good ? "" : !moved ? "   PROBLEM: nothing moved" : most != k ? "   PROBLEM: another knob moved"
                                                                                                   : "   PROBLEM: turned left");
            if (!good) Problem();
        }
        if (knobRange_) Say("  PROBLEM: a knob counted above 999\n"), Problem();
    }

    void Strip() {
        if (Done()) return;
        Say("\n== TOUCH STRIP\n");
        Page("TOUCH STRIP", "Slide slowly from the left end to the right end", "The lights should follow your finger.\nThen let go.");
        Begin(Task::Strip, 0);
        int first = -1, last = 0, least = 9999, most = 0, shown = -1;
        const bool moved = WaitForMove([&] {
            const int at = strip_;
            if (at > 0) {
                if (first < 0) first = at;
                last = at, least = std::min(least, at), most = std::max(most, at);
            }
            const int light = at > 0 ? std::min(24, (at - 1) * 25 / 1024) : -1;
            if (light != shown) {
                std::memset(pads_ + 1, 0, 25);
                if (light >= 0) pads_[1 + light] = PadColor(kWhite, kBright);
                SendLights();
                shown = light;
            }
            return at > 0;
        }, 1.0);
        ClearLights();
        if (Done()) return;
        const bool good = moved && last > first && most <= 1024;
        if (moved) Say("  from %d to %d, lowest %d, highest %d%s\n", first, last, least, most, good ? "" : "   PROBLEM: expected 1 to 1024");
        else Say("  PROBLEM: nothing\n");
        if (!good) Problem();
    }

    void Pads() {
        Say("\n== PADS\n");
        int ok = 0;
        for (int pad = 0; pad < 16 && !Done(); ++pad) {
            ClearLights();
            PadLight(pad, PadColor(kWhite, kBright));
            SendLights();
            char title[32];
            std::snprintf(title, sizeof title, "ROW %d, PAD %d", pad / 4 + 1, pad % 4 + 1);
            Page(title, "from the top left", "Hit the pad that is LIT.");
            Begin(Task::Pad, pad);
            int got = -1;
            for (double until = Seconds() + 10 * d_.pace; got < 0 && Seconds() < until && !Done();) {
                Poll(50);
                for (const PadEvent& e : padEvents_)
                    if (e.type <= 1 && got < 0) got = e.pad;
            }
            if (Done()) break;
            if (got == pad) ++ok;
            else Say("  PROBLEM: %s: %s %d\n", title, got < 0 ? "nothing" : "got pad", got), Problem();
        }
        ClearLights();
        if (Done()) return;
        Say("  %d of 16 in the right place\n", ok);
        Hits("SOFTLY");
        Hits("NORMALLY");
        Hits("HARD");
        Hold();
    }

    void Hits(const char* how) {
        if (Done()) return;
        Page(how, "Hit any pads 10 times", "As you would play them.");
        Begin(Task::AnyPad, 10);
        std::vector<int> values;
        for (double until = Seconds() + 30 * d_.pace; values.size() < 10 && Seconds() < until && !Done();) {
            Poll(50);
            for (const PadEvent& e : padEvents_)
                if (e.type <= 1) values.push_back(e.value);
        }
        std::sort(values.begin(), values.end());
        std::string text;
        for (int v : values) text += " " + std::to_string(v);
        Say("  hit %-9s%s\n", how, text.empty() ? " nothing" : text.c_str());
    }

    void Hold() {
        if (Done()) return;
        Page("HOLD 4 PADS", "Press them for 3 seconds, harder and softer, then let go", "This measures how many reports the MK3 sends.");
        Begin(Task::HoldPad, 0);
        int types[16] = {}, highest = 0, count = 0, releases = 0;
        double start = 0;
        for (double until = Seconds() + 15 * d_.pace; Seconds() < until && !Done();) {
            const bool any = Poll(20);
            for (const PadEvent& e : padEvents_) {
                if (start == 0) start = Seconds(), until = start + 3 * d_.pace;
                ++types[e.type & 15];
                highest = std::max(highest, e.value);
                releases += e.type == 2 || e.type == 3;
            }
            count += any && start > 0;
        }
        for (double until = Seconds() + 1 * d_.pace; Seconds() < until && !Done();) {
            Poll(20);
            for (const PadEvent& e : padEvents_) ++types[e.type & 15], releases += e.type == 2 || e.type == 3;
        }
        std::string text;
        for (int t = 0; t < 16; ++t)
            if (types[t]) text += " type " + std::to_string(t) + ": " + std::to_string(types[t]) + ",";
        Say("  held: %d reports per second, highest value %d,%s %d long reports\n", int(count / (3 * d_.pace)), highest, text.c_str(), longReports_);
        const bool good = start > 0 && releases > 0;
        if (!good) Say("  PROBLEM: %s\n", start > 0 ? "no release" : "nothing"), Problem();
    }

    // ---- Questions. The keys above the left screen answer them.

    // Draws the question and its answers at the top of the left screen, over what is there.
    void Ask(const char* question, std::vector<const char*> answers, bool frame = false) {
        if (Done()) return;
        left_.Fill({0, 0, kScreenW, 60}, 0);
        for (size_t i = 0; i < answers.size(); ++i) {
            left_.Fill({int(i) * 120 + 4, 0, 112, 22}, 0x303030);
            left_.TextCentered(kFontBodyBold, int(i) * 120 + 60, 16, answers[i], 0xF8F8F8);
            Light(13 + int(i));
        }
        left_.TextCentered(kFontTitle, kScreenW / 2, 48, question, 0xFFB020);
        if (frame) left_.Outline({0, 0, kScreenW, kScreenH}, 0xF8F8F8);
        Send(0, left_, {0, 0, kScreenW, 60});
        SendLights();
        d_.shown(question);
        Begin(Task::Answer, 0);
        std::string pads;
        for (double until = Seconds() + 180 * d_.pace; Seconds() < until && !Done();) {
            Poll(50);
            for (const PadEvent& e : padEvents_)
                if (e.type <= 1) pads += " " + std::to_string(e.pad + 1);
            for (int bit : pressed_)
                for (size_t i = 0; i < answers.size(); ++i)
                    if (bit == (9 << 8 | 1 << i)) {
                        Say("  %-58s %s%s%s\n", question, answers[i], pads.empty() ? "" : ", pads", pads.c_str());
                        ClearLights();
                        return;
                    }
        }
        if (!Done()) Say("  %-58s no answer\n", question);
        ClearLights();
    }

    static constexpr const char* kHowToAnswer = "Press the lit key above the answer.";

    static void TestPicture(Framebuffer& fb) {
        fb.Fill({0, 0, kScreenW, kScreenH}, 0);
        for (int x = 0; x < kScreenW; x += 40) fb.Fill({x, 60, 1, 212}, 0x484848);
        for (int y = 60; y < kScreenH; y += 34) fb.Fill({0, y, kScreenW, 1}, 0x484848);
        for (int i = 0; i < 480; ++i) fb.Row(230)[i] = fb.Row(231)[i] = fb.Row(232)[i] = To565(Color(i / 2) * 0x010101u);
        for (int t = 0; t < kNumTracks; ++t) fb.Disc(float(30 + t * 60), 110, 18, kTrackColors[t]);
        const Point line[] = {{0, 270}, {120, 150}, {240, 200}, {360, 140}, {479, 190}};
        fb.Polyline(line, 5, 2.0f, 0xF8F8F8);
        fb.Text(kFontDisplay, 40, 180, "THE QUICK 0123456789", 0xF8F8F8);
        fb.Outline({0, 60, kScreenW, 212}, 0xF8F8F8);
    }

    void Questions() {
        if (Done()) return;
        Say("\n== QUESTIONS, answered with the keys above the left screen\n");

        left_.Fill({0, 0, kScreenW, kScreenH}, 0);
        const Color colors[4] = {0xF80000, 0x00FC00, 0x0000F8, 0xF8F8F8};
        const char* const names[4] = {"RED", "GREEN", "BLUE", "WHITE"};
        for (int i = 0; i < 4; ++i) {
            left_.Fill({i * 120, 80, 120, 140}, colors[i]);
            left_.TextCentered(kFontTitle, i * 120 + 60, 250, names[i], 0xF8F8F8);
        }
        SendAll(0, left_);
        Explain(kHowToAnswer);
        Ask("Do the colours match their names?", {"YES", "NO"});

        for (int screen = 0; screen < 2 && !Done(); ++screen) {
            Framebuffer& fb = screen ? right_ : left_;
            fb.Fill({0, 0, kScreenW, kScreenH}, 0);
            fb.Outline({0, 0, kScreenW, kScreenH}, 0xF8F8F8);
            fb.TextCentered(kFontDisplay, kScreenW / 2, 150, screen ? "RIGHT" : "LEFT", 0xF8F8F8);
            SendAll(screen, fb);
        }
        Ask("LEFT and RIGHT correct, white line on all edges?", {"YES", "NO"}, true);

        TestPicture(left_), TestPicture(right_);
        d_.useRle(false);
        SendAll(0, left_);
        d_.useRle(true);
        SendAll(1, right_);
        Ask("Same picture on both screens, below this line?", {"YES", "NO"});

        // The same again, but the left screen in small areas, some of them the smallest the MK3 takes.
        TestPicture(left_);
        SendAll(0, Framebuffer(kScreenW, kScreenH));
        for (int i = 0; i < 96 && !Done(); ++i) {
            const int at = i * 37 % 96;
            Send(0, left_, {at % 12 * 40, at / 12 * 34, 40, 34});
        }
        const Framebuffer patch(kScreenW, kScreenH);
        Send(0, patch, {200, 90, 40, 40});
        for (int y = 90; y < 130 && !Done(); y += 2)
            for (int x = 200; x < 240; x += 4) Send(0, left_, {x, y, 4, 2});
        SendAll(1, right_);
        Ask("Still the same on both, no gaps or shifted parts?", {"YES", "NO"});

        rightText_ = "?";  // the pictures were over it
        const auto lights = [&](const char* title, const char* line) { Page(title, line, "Look at the lights.\n\nThen press the lit key above the answer."); };
        lights("ALL 16 PADS", "are set to a colour with brightness 0");
        for (int pad = 0; pad < 16; ++pad) PadLight(pad, PadColor(pad + 1, 0));
        Ask("Are the pads off, or do they glow?", {"OFF", "GLOW"});

        lights("PADS, TOP TWO ROWS", "the eight track colours");
        for (int pad = 0; pad < 8; ++pad) PadLight(pad, PadColor(kTrackPalette[pad], kBright));
        Ask("Hit all pads that look alike. Then:", {"DONE", "ALL DIFFER"});

        lights("PADS, ALL COLOURS", "1 to 16 of the palette, from the top left");
        for (int pad = 0; pad < 16; ++pad) PadLight(pad, PadColor(pad + 1, kBright));
        Ask("Hit any that are not evenly bright. Then:", {"DONE", "ALL GOOD"});

        lights("PADS, ONE COLOUR", "brightness 0, 1, 2, 3 from left to right");
        for (int pad = 0; pad < 16; ++pad) PadLight(pad, PadColor(kTrackPalette[pad / 4], pad % 4));
        Ask("Are these four different steps?", {"YES", "NO"});

        lights("RESTART TO STOP", "off, dim, bright, off, dim, bright, off");
        const uint8_t steps[3] = {0, 16, 127};
        for (int i = 0; i < 7; ++i) buttons_[38 + i] = steps[i % 3];
        Ask("Can you tell off, dim and bright apart?", {"YES", "ONLY 2", "NO"});

        left_.Fill({0, 0, kScreenW, kScreenH}, 0);
        const Font* const fonts[5] = {&kFontBody, &kFontLabel, &kFontTitle, &kFontValue, &kFontDisplay};
        const char* const samples[5] = {"Names of files, 2 mm: Kick 808 long.wav", "CUTOFF  RESONANCE  DECAY", "TITLE OF A SCREEN",
                                        "VALUE 12.4 kHz", "NOTE C#3"};
        const int lines[5] = {95, 122, 152, 188, 235};
        for (int i = 0; i < 5; ++i) left_.Text(*fonts[i], 24, lines[i], samples[i], i < 2 ? 0xA8A8A8 : 0xF8F8F8);
        SendAll(0, left_);
        Explain(kHowToAnswer);
        Ask("Can you read every line where you sit to play?", {"YES", "NOT TOP", "NO"});
    }

    Device& d_;
    Framebuffer left_{kScreenW, kScreenH}, right_{kScreenW, kScreenH};
    std::string rightText_ = "?";
    uint8_t pads_[42] = {}, buttons_[63] = {}, last_[42] = {};
    bool haveLast_ = false, knobRange_ = false, lightsFailed_ = false;
    std::vector<int> pressed_;
    std::vector<PadEvent> padEvents_;
    int knob_[8] = {}, nav_ = 0, strip_ = 0;
    int problems_ = 0, sent_ = 0, failed_ = 0, wrong_ = 0, oddReports_ = 0, longReports_ = 0;
    uint32_t reports_ = 0;
};

std::string ReadSmall(const std::string& path) {
    std::string text;
    if (FILE* f = std::fopen(path.c_str(), "rb")) {
        char buffer[4096];
        text.assign(buffer, std::fread(buffer, 1, sizeof buffer, f));
        std::fclose(f);
    }
    while (!text.empty() && text.back() == '\n') text.pop_back();
    return text;
}

// Firmware version, which driver has which interface, and the exact report formats.
void ShowDevice() {
    Say("\n== MK3\n");
    const std::string root = "/sys/bus/usb/devices/";
    if (DIR* dir = opendir(root.c_str())) {
        std::vector<std::string> names;
        while (const dirent* e = readdir(dir)) names.push_back(e->d_name);
        closedir(dir);
        std::sort(names.begin(), names.end());
        for (const auto& name : names) {
            const std::string device = root + name.substr(0, name.find(':')) + "/";
            if (name[0] == '.' || ReadSmall(device + "idVendor") != "17cc" || ReadSmall(device + "idProduct") != "1600") continue;
            if (name.find(':') == std::string::npos) {
                Say("firmware %s, %s Mbit/s\n", ReadSmall(root + name + "/bcdDevice").c_str(), ReadSmall(root + name + "/speed").c_str());
                continue;
            }
            char driver[256] = {};
            const ssize_t n = readlink((root + name + "/driver").c_str(), driver, sizeof driver - 1);
            const char* slash = n > 0 ? std::strrchr(driver, '/') : nullptr;
            Say("  interface %s class %s/%s, %s endpoints, driver %s\n", ReadSmall(root + name + "/bInterfaceNumber").c_str(),
                ReadSmall(root + name + "/bInterfaceClass").c_str(), ReadSmall(root + name + "/bInterfaceSubClass").c_str(),
                ReadSmall(root + name + "/bNumEndpoints").c_str(), slash ? slash + 1 : "none");
        }
    }
    std::string hid;
    if (!Mk3Usb::FindHidraw(hid)) return;
    const std::string bytes = ReadSmall("/sys/class/hidraw/" + hid.substr(hid.rfind('/') + 1) + "/device/report_descriptor");
    std::string hex;
    char b[4];
    for (const char c : bytes) std::snprintf(b, sizeof b, " %02x", unsigned(uint8_t(c))), hex += b;
    Say("%s, report descriptor, %zu bytes:%s\n", hid.c_str(), bytes.size(), hex.c_str());
}

// In host mode there is no network, so leave the report on the card if there is one.
void CopyToCard() {
    struct stat card {}, parent {};
    if (stat("/mnt/sd", &card) != 0 || stat("/mnt", &parent) != 0 || card.st_dev == parent.st_dev) return;
    const char* path = "/mnt/sd/boardtest-mk3.txt";
    FILE* in = std::fopen("/tmp/boardtest.txt", "rb");
    FILE* out = in ? std::fopen(path, "wb") : nullptr;
    bool ok = out != nullptr;
    char buffer[4096];
    for (size_t n; ok && (n = std::fread(buffer, 1, sizeof buffer, in)) > 0;) ok = std::fwrite(buffer, 1, n, out) == n;
    if (in) std::fclose(in);
    if (out) ok = std::fclose(out) == 0 && ok;
    sync();
    std::printf(ok ? "Also saved on the card: %s\n" : "Could not save it on the card: %s\n", path);
}

}  // namespace

int TestMk3() {
    // A killed program could cut a screen transfer short, which locks the MK3's screens. So only stop between them.
    signal(SIGINT, OnSignal);
    signal(SIGTERM, OnSignal);
    signal(SIGHUP, OnSignal);

    ShowDevice();
    Mk3Usb mk3;
    std::string error;
    if (!mk3.Open(error)) {
        Say("PROBLEM: %s\n", error.c_str());
        CopyToCard();
        return 1;
    }
    Device device{mk3,
                  [&](uint8_t* data, size_t size, int ms) { return mk3.ReadReport(data, size, ms); },
                  [&](const uint8_t* data, size_t size) { return mk3.SendReport(data, size); },
                  [&](bool on) { mk3.UseRle(on); },
                  [&] { return mk3.Gone(); },
                  [](Task, int) {},
                  [](const char*) {}};
    Check check(device);
    int result = check.Run();

    if (!g_stop && !mk3.Gone()) {
        check.Goodbye("SOUND: VOLUME DOWN FIRST");
        for (int i = 0; i < 50 && !g_stop; ++i) usleep(100000);
        // With the screens running, because both share the USB port.
        std::atomic<bool> running{true};
        int frames = 0;
        auto draw = [&] {
            Screens ui;
            while (running) {
                const double next = Seconds() + 0.033;
                ui.Frame(mk3);
                ++frames;
                const double left = next - Seconds();
                if (left > 0) usleep(useconds_t(left * 1e6));
            }
        };
        const double start = Seconds();
        const pthread_t thread = StartSmallThread(draw);
        if (PlaySound(10) != 0) result = 1;
        running = false;
        pthread_join(thread, nullptr);
        Say("screens during the sound: %.1f frames per second\n", frames / (Seconds() - start));
        check.Goodbye("DONE");
    }
    mk3.Close();
    CopyToCard();
    return result;
}

// ---- A simulated MK3 ------------------------------------------------------------------------------

namespace {

class FakeMk3 final : public Mk3Backend {
public:
    explicit FakeMk3(const char* folder) : folder_(folder) { knobs_[0] = 990; }

    bool ReadInput(InputEvent&, int) override { return false; }
    void ShowPanel(const PanelState&) override {}
    bool Blit(int screen, const Rect& r, const uint16_t* pixels, int stride) override {
        // Rows of a transfer must lie on the grid that both sources of the protocol agree on.
        if ((r.x | r.w) % 4 != 0 || (r.y | r.h) % 2 != 0 || r.x + r.w > kScreenW || r.y + r.h > kScreenH) return false;
        for (int y = 0; y < r.h; ++y)
            std::memcpy(screens_[screen].Row(r.y + y) + r.x, pixels + y * stride, size_t(r.w) * 2);
        return true;
    }

    bool Send(const uint8_t* data, size_t size) {
        if (data[0] == 0x80 && size == 63) std::memcpy(buttons_, data, 63);
        else if (data[0] == 0x81 && size == 42) std::memcpy(pads_, data, 42);
        else return false;
        return true;
    }

    void Asked(Task task, int index) {
        if (task == Task::Button) {
            // Presses what is lit, not what is asked for, as the person does.
            int bit = 0;
            for (const Mk3Control& c : kMk3Controls)
                if (c.light && buttons_[c.light]) bit = c.byte << 8 | c.bit;
            const Mk3Control& c = kMk3Controls[index];
            Press(bit ? bit : c.byte << 8 | c.bit);
        } else if (task == Task::Touch) {
            Press(kMk3Controls[index].byte << 8 | kMk3Controls[index].bit);
        } else if (task == Task::Knob) {
            for (int i = 0; i < 25; ++i) knobs_[index] = (knobs_[index] + 40) % 1000, Push();
        } else if (task == Task::Nav) {
            for (int i = 0; i < 24; ++i) nav_ = (nav_ + 1) & 15, Push();
        } else if (task == Task::Strip) {
            for (int at = 1; at <= 1024; at += 93) strip_ = at, Push();
            strip_ = 0, Push();
        } else if (task == Task::Pad) {
            for (int pad = 0; pad < 16; ++pad)
                if (pads_[26 + pad] & 3) Hit(pad, 1, 1500), Hit(pad, 2, 0);
        } else if (task == Task::AnyPad) {
            for (int i = 0; i < index; ++i) Hit(0, 0, 200 + 300 * i), Hit(0, 2, 0);
        } else if (task == Task::HoldPad) {
            Hit(3, 1, 900);
            for (int i = 0; i < 20; ++i) Hit(3, 4, 1000 + i);
            Hit(3, 3, 0);
        } else if (task == Task::Answer) {
            Press(9 << 8 | 0x01);
        }
    }

    int Read(uint8_t* data, int timeoutMs) {
        if (queue_.empty()) {
            usleep(useconds_t(timeoutMs) * 1000);
            return 0;
        }
        const std::vector<uint8_t> report = queue_.front();
        queue_.erase(queue_.begin());
        std::memcpy(data, report.data(), report.size());
        return int(report.size());
    }

    void Shown(const char* title) {
        if (folder_.empty()) return;
        char path[512];
        std::snprintf(path, sizeof path, "%s/%03d.ppm", folder_.c_str(), pictures_++);
        FILE* f = std::fopen(path, "wb");
        if (!f) return;
        std::fprintf(f, "P6\n# %s\n%d %d\n255\n", title, kScreenW * 2, kScreenH);
        for (int y = 0; y < kScreenH; ++y)
            for (const auto& screen : screens_)
                for (int x = 0; x < kScreenW; ++x) {
                    const uint16_t p = screen.Row(y)[x];
                    const uint8_t rgb[3] = {uint8_t(p >> 11 << 3), uint8_t((p >> 5 & 63) << 2), uint8_t((p & 31) << 3)};
                    std::fwrite(rgb, 1, 3, f);
                }
        std::fclose(f);
    }

private:
    void Push(int bit = 0) {
        std::vector<uint8_t> r(42);
        r[0] = 0x01;
        if (bit) r[size_t(bit >> 8)] = uint8_t(bit);
        r[11] = uint8_t(nav_);
        for (size_t k = 0; k < 8; ++k) r[12 + 2 * k] = uint8_t(knobs_[k]), r[13 + 2 * k] = uint8_t(knobs_[k] >> 8);
        r[30] = uint8_t(strip_), r[31] = uint8_t(strip_ >> 8);
        queue_.push_back(r);
    }
    void Press(int bit) { Push(bit), Push(); }
    void Hit(int pad, int type, int value) {
        std::vector<uint8_t> r(64);
        r[0] = 0x02;
        r[1] = uint8_t(pad), r[2] = uint8_t(type << 4 | value >> 8), r[3] = uint8_t(value);
        queue_.push_back(r);
    }

    std::string folder_;
    int pictures_ = 0;
    Framebuffer screens_[2] = {{kScreenW, kScreenH}, {kScreenW, kScreenH}};
    uint8_t buttons_[63] = {}, pads_[42] = {};
    int knobs_[8] = {}, nav_ = 0, strip_ = 0;
    std::vector<std::vector<uint8_t>> queue_;
};

// The program's own decoder has to agree with the table that the test uses.
bool DecoderKnowsAll() {
    bool all = true;
    for (const Mk3Control& c : kMk3Controls) {
        Mk3HidDecoder decoder;
        uint8_t r[42] = {0x01};
        r[c.byte] = c.bit;
        std::vector<InputEvent> events;
        decoder.Feed(r, sizeof r, events);
        const std::string name = c.name;
        const bool unused = name == "SETTINGS" || name == "SCREEN KEY 8" || name == "4D TOUCH";
        if (events.empty() == unused) continue;
        Say("PROBLEM: the program %s %s\n", unused ? "now uses" : "ignores", c.name);
        all = false;
    }
    return all;
}

}  // namespace

int TestMk3Fake(const char* folder) {
    FakeMk3 mk3(folder);
    Device device{mk3,
                  [&](uint8_t* data, size_t, int ms) { return mk3.Read(data, ms); },
                  [&](const uint8_t* data, size_t size) { return mk3.Send(data, size); },
                  [](bool) {},
                  [] { return false; },
                  [&](Task task, int index) { mk3.Asked(task, index); },
                  [&](const char* title) { mk3.Shown(title); },
                  0.05};
    const bool known = DecoderKnowsAll();
    return Check(device).Run() == 0 && known ? 0 : 1;
}
