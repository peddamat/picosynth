#include "check.h"
#include "hal/linux/Card.h"
#include "hal/linux/GadgetPace.h"
#include "hal/linux/MidiPort.h"
#include "hal/linux/WebMk3.h"
#include "hal/linux/WebUiHtml.h"
#include "ui/ShiftPads.h"

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {

int ConnectLoopback(int port) {
    const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    CHECK(fd >= 0);

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(uint16_t(port));
    CHECK(::inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr) == 1);
    CHECK(::connect(fd, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) == 0);
    return fd;
}

void SendAll(int fd, const void* data, size_t len) {
    const uint8_t* ptr = static_cast<const uint8_t*>(data);
    size_t sent = 0;
    while (sent < len) {
        const ssize_t n = ::send(fd, ptr + sent, len - sent, 0);
        CHECK(n > 0);
        sent += size_t(n);
    }
}

void SendText(int fd, const std::string& text) {
    SendAll(fd, text.data(), text.size());
}

bool RecvMore(int fd, std::vector<uint8_t>& buf, int timeoutMs = 2000) {
    pollfd pfd{fd, POLLIN, 0};
    const int pr = ::poll(&pfd, 1, timeoutMs);
    if (pr <= 0 || (pfd.revents & POLLIN) == 0) return false;
    uint8_t tmp[4096];
    const ssize_t n = ::recv(fd, tmp, sizeof(tmp), 0);
    if (n <= 0) return false;
    buf.insert(buf.end(), tmp, tmp + n);
    return true;
}

bool ReadWsFrame(int fd, std::vector<uint8_t>& rxBuf, uint8_t& opcodeOut, std::vector<uint8_t>& payloadOut) {
    for (;;) {
        if (rxBuf.size() >= 2u) {
            const uint8_t b0 = rxBuf[0];
            const uint8_t b1 = rxBuf[1];
            uint64_t len = b1 & 0x7Fu;
            size_t pos = 2u;
            bool haveHeader = true;

            if (len == 126u) {
                if (rxBuf.size() < pos + 2u) {
                    haveHeader = false;
                } else {
                    len = (uint64_t(rxBuf[pos]) << 8) | uint64_t(rxBuf[pos + 1u]);
                    pos += 2u;
                }
            } else if (len == 127u) {
                if (rxBuf.size() < pos + 8u) {
                    haveHeader = false;
                } else {
                    len = 0u;
                    for (int i = 0; i < 8; ++i) {
                        len = (len << 8) | uint64_t(rxBuf[pos + size_t(i)]);
                    }
                    pos += 8u;
                }
            }

            if (haveHeader && rxBuf.size() >= pos + size_t(len)) {
                opcodeOut = b0 & 0x0Fu;
                payloadOut.assign(rxBuf.begin() + ptrdiff_t(pos),
                                  rxBuf.begin() + ptrdiff_t(pos + size_t(len)));
                rxBuf.erase(rxBuf.begin(), rxBuf.begin() + ptrdiff_t(pos + size_t(len)));
                return true;
            }
        }
        if (!RecvMore(fd, rxBuf, 2000)) return false;
    }
}

void SendMaskedTextFrame(int fd, const std::string& text) {
    static constexpr uint8_t kMask[4] = {0x12u, 0x34u, 0x56u, 0x78u};
    std::vector<uint8_t> frame;
    frame.push_back(0x81u);
    CHECK(text.size() <= 125u);
    frame.push_back(uint8_t(0x80u | text.size()));
    frame.insert(frame.end(), kMask, kMask + 4);
    for (size_t i = 0; i < text.size(); ++i) {
        frame.push_back(uint8_t(text[i]) ^ kMask[i & 3u]);
    }
    SendAll(fd, frame.data(), frame.size());
}

uint16_t ReadLe16(const uint8_t* p) {
    return uint16_t(uint16_t(p[0]) | (uint16_t(p[1]) << 8));
}

}  // namespace

// A computer that stops recording and goes on later. The song has to take as long as the clock says.
static void TestGadgetPace() {
    constexpr int64_t kPeriod = 2666666;
    constexpr int kPeriods = 2;
    int64_t time = 1000000000;
    int queued = 0;
    int64_t taken = time;  // when the computer last took a block
    bool recording = true;
    const auto advance = [&](int64_t to) {
        time = to;
        if (!recording || queued == 0) taken = time;
        while (recording && queued > 0 && taken + kPeriod <= time) taken += kPeriod, --queued;
    };
    const auto wait = [&](int ms) {
        const int64_t until = time + int64_t(ms) * 1000000;
        while (queued == kPeriods && time < until) advance(std::min(until, time + kPeriod / 8));
        return queued < kPeriods;
    };
    monad::GadgetPace pace(kPeriod, kPeriods);
    const auto play = [&](int blocks) {
        int written = 0;
        for (int i = 0; i < blocks; ++i) {
            if (!pace.RoomForBlock(wait, [&] { return time; }, [&](int64_t ns) { advance(ns); })) continue;
            ++queued;
            ++written;
        }
        return written;
    };
    const auto passed = [&](int64_t since) { return double(time - since) / double(kPeriod); };

    int64_t start = time;
    CHECK(play(100) == 100 && pace.Listening());
    CHECK(passed(start) > 96 && passed(start) < 101, "%f", passed(start));

    recording = false;
    start = time;
    CHECK(play(1000) <= kPeriods && !pace.Listening());
    CHECK(passed(start) > 995 && passed(start) < 1008, "%f", passed(start));

    recording = true;
    start = time;
    CHECK(play(1000) > 990 && pace.Listening());
    CHECK(passed(start) > 990 && passed(start) < 1005, "%f", passed(start));
}

// A FIFO in place of the port. A controller's own MIDI socket comes first and must not be taken.
static void TestMidiPort() {
    char folder[] = "/tmp/monad_midi_XXXXXX";
    CHECK(::mkdtemp(folder));
    const std::string root = folder;
    const auto card = [&](int n, const char* id) {
        const std::string dir = root + "/card" + std::to_string(n);
        CHECK(::mkdir(dir.c_str(), 0700) == 0);
        FILE* f = std::fopen((dir + "/id").c_str(), "w");
        CHECK(f && std::fputs(id, f) >= 0 && std::fclose(f) == 0);
        const std::string port = root + "/midiC" + std::to_string(n) + "D0";
        CHECK(::mkfifo(port.c_str(), 0600) == 0);
        const int fd = ::open(port.c_str(), O_RDWR);
        CHECK(fd >= 0);
        return fd;
    };
    const int other = card(0, "MK3\n"), ours = card(2, "picosynth\n");
    static std::atomic<int> sum, closed;
    monad::MidiPort port([](void*, const unsigned char* bytes, size_t n) { for (size_t i = 0; i < n; ++i) sum += bytes[i]; },
                         [](void*) { ++closed; }, nullptr, root, root);
    CHECK(port.Start());
    const auto waitFor = [](auto done) {
        for (int i = 0; i < 2000 && !done(); ++i) ::usleep(5000);
        return done();
    };
    CHECK(waitFor([&] { return port.Open(); }));
    CHECK(::write(other, "\x01", 1) == 1 && ::write(ours, "\x10\x20", 2) == 2);
    CHECK(waitFor([&] { return sum == 0x30; }), "%d", int(sum));
    // The writer goes, as when the gadget is taken away. Then it comes back.
    ::close(ours);
    CHECK(waitFor([&] { return closed > 0; }));
    const int again = ::open((root + "/midiC2D0").c_str(), O_RDWR);
    CHECK(::write(again, "\x02", 1) == 1);
    CHECK(waitFor([&] { return sum == 0x32; }), "%d", int(sum));
    port.Stop();
    CHECK(!port.Open());
    ::close(again);
    ::close(other);
    for (const char* n : {"0", "2"}) {
        ::unlink((root + "/card" + n + "/id").c_str());
        ::rmdir((root + "/card" + n).c_str());
        ::unlink((root + "/midiC" + n + "D0").c_str());
    }
    CHECK(::rmdir(folder) == 0);
}

int main() {
    using namespace monad;

    TestMidiPort();

    TestGadgetPace();

    // 1. RFC 6455 test vector.
    CHECK(WebSocketAcceptKey("dGhlIHNhbXBsZSBub25jZQ==") == "s3pPLMBiTxaQ9kYGzzhZRbK+xOo=");

    // A folder on another file system than / is on a card. One that is not there counts as its parent.
    CHECK(OnMountedCard("/proc") && OnMountedCard("/proc/no such folder/PROJECTS"));
    CHECK(!OnMountedCard("/") && !OnMountedCard("/no such folder/PROJECTS") && !OnMountedCard("no such folder"));

    // 2. Start on ephemeral port.
    WebMk3 mk3(0);
    std::string error;
    CHECK(mk3.Start(error), "%s", error.c_str());
    const int port = mk3.BoundPort();
    CHECK(port > 0);

    // 3. HTTP GET / returns WebUI HTML.
    {
        const int httpFd = ConnectLoopback(port);
        SendText(httpFd, "GET / HTTP/1.1\r\nHost: localhost\r\n\r\n");

        std::string httpResp;
        std::vector<uint8_t> buf;
        while (RecvMore(httpFd, buf, 2000)) {
            httpResp.append(reinterpret_cast<const char*>(buf.data()), buf.size());
            buf.clear();
        }
        ::close(httpFd);

        CHECK(httpResp.find("200 OK") != std::string::npos);
        CHECK(httpResp.find("MONAD-PICO") != std::string::npos);
        CHECK(httpResp.find("canvas-left") != std::string::npos);
    }

    // 4. WebSocket upgrade handshake.
    const int wsFd = ConnectLoopback(port);
    SendText(wsFd,
             "GET /ws HTTP/1.1\r\n"
             "Host: localhost\r\n"
             "Upgrade: websocket\r\n"
             "Connection: Upgrade\r\n"
             "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n"
             "Sec-WebSocket-Version: 13\r\n\r\n");

    std::vector<uint8_t> wsRxBuf;
    size_t hdrEnd = std::string::npos;
    for (;;) {
        const std::string asText(reinterpret_cast<const char*>(wsRxBuf.data()), wsRxBuf.size());
        const size_t pos = asText.find("\r\n\r\n");
        if (pos != std::string::npos) {
            hdrEnd = pos + 4u;
            break;
        }
        CHECK(RecvMore(wsFd, wsRxBuf, 2000));
    }
    const std::string wsHdr(reinterpret_cast<const char*>(wsRxBuf.data()), hdrEnd);
    wsRxBuf.erase(wsRxBuf.begin(), wsRxBuf.begin() + ptrdiff_t(hdrEnd));
    CHECK(wsHdr.find("101") != std::string::npos);
    CHECK(wsHdr.find("s3pPLMBiTxaQ9kYGzzhZRbK+xOo=") != std::string::npos);

    // The page prints the same words on the pads as the table with their functions.
    std::string words = "const PAD_WORDS = [";
    for (int pad = 0; pad < 16; ++pad)
        words += (pad == 0 ? "'" : pad == 8 ? ",\n  '" : ", '") + std::string(ShiftPadOf(pad).printed) + "'";
    CHECK(std::string(kWebUiHtml).find(words + "];") != std::string::npos, "%s", words.c_str());

    // Only our own page may talk to it, under an address or a name of our own.
    for (const char* host : {"192.168.1.5", "192.168.1.5:8080", "172.32.0.93", "[fe80::1]:80", "LocalHost:8080", "picosynth", "picosynth.local"})
        CHECK(OwnHost(host), "%s", host);
    for (const char* host : {"", ":80", "evil.example", "evil.example:80", "192.168.1.5.evil.example", "picosynth.local.evil.example",
                             "localhost:", "localhost:80:80", "localhost:x", "[fe80::1", "[evil]", "192.168.1.5@evil.example"})
        CHECK(!OwnHost(host), "%s", host);
    const auto answer = [&](const std::string& path, const std::string& headers) {
        const int fd = ConnectLoopback(port);
        SendText(fd, "GET " + path + " HTTP/1.1\r\n" + headers + "\r\n");
        std::vector<uint8_t> got;
        while (std::string(got.begin(), got.end()).find("\r\n\r\n") == std::string::npos) CHECK(RecvMore(fd, got, 2000));
        ::close(fd);
        return std::string(got.begin(), got.end()).substr(9, 3);
    };
    const std::string key = "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n", at = "127.0.0.1:" + std::to_string(port);
    CHECK(answer("/", "Host: " + at + "\r\n") == "200");
    CHECK(answer("/", "Host: evil.example\r\n") == "403" && answer("/", "") == "403");
    CHECK(answer("/ws", "Host: " + at + "\r\n" + key) == "101", "a program");
    CHECK(answer("/ws", "host: " + at + "\r\norigin: http://" + at + "\r\n" + key) == "101", "our page");
    for (const std::string& origin : {std::string("http://evil.example"), std::string("null"), std::string("http://127.0.0.1"),
                                      "https://" + at, "http://" + at + ".evil.example"})
        CHECK(answer("/ws", "Host: " + at + "\r\nOrigin: " + origin + "\r\n" + key) == "403", "%s", origin.c_str());
    // A foreign name that was pointed at our address.
    CHECK(answer("/ws", "Host: evil.example\r\nOrigin: http://evil.example\r\n" + key) == "403");

    // 5. Blit 8x4 test rect on screen 1 + ShowPanel, verify both WS frames arrive.
    uint16_t pixels[8 * 4];
    for (int i = 0; i < 8 * 4; ++i) {
        pixels[i] = uint16_t(0x1000u + i * 0x0111u);
    }
    const Rect testRect{12, 24, 8, 4};
    CHECK(mk3.Blit(1, testRect, pixels, 8));

    mk3.SetStatus(12.5f, "48kHz / 128");
    PanelState panel{};
    panel.view = 1;
    panel.track = 2;
    panel.engine = EngineId::Plaits;
    panel.touchedEncoder = 3;
    panel.mutedTracks = 0x05u;
    panel.padMode = PadMode::Step;
    panel.seqPage = 1;
    panel.seqPages = 4;
    panel.encoders[0] = 0.75f;
    std::strcpy(panel.knobNames[5], "SWING");
    std::strcpy(panel.keys[0].name, "SAVE \"A\"");
    mk3.ShowPanel(panel);

    bool gotRect = false;
    bool gotPanel = false;
    for (int iter = 0; iter < 32 && !(gotRect && gotPanel); ++iter) {
        uint8_t opcode = 0;
        std::vector<uint8_t> payload;
        CHECK(ReadWsFrame(wsFd, wsRxBuf, opcode, payload));

        if (opcode == 0x02u && payload.size() == 10u + 8u * 4u * 2u) {
            if (payload[0] == 1u && payload[1] == 1u &&
                ReadLe16(&payload[2]) == 12u && ReadLe16(&payload[4]) == 24u &&
                ReadLe16(&payload[6]) == 8u && ReadLe16(&payload[8]) == 4u) {
                for (int i = 0; i < 8 * 4; ++i) {
                    CHECK(ReadLe16(&payload[10u + size_t(i) * 2u]) == pixels[i]);
                }
                gotRect = true;
            }
        } else if (opcode == 0x01u) {
            const std::string json(reinterpret_cast<const char*>(payload.data()), payload.size());
            if (json.find("\"type\":\"panel\"") != std::string::npos &&
                json.find("\"engineName\"") != std::string::npos &&
                json.find("\"PLAITS\"") != std::string::npos && json.find("\"seqPage\":1,\"seqPages\":4") != std::string::npos &&
                json.find("\"padLabels\":[\"S17\",\"S18\"") != std::string::npos &&
                // View 1 is open, so of the first four buttons the second is bright white.
                json.find("\"lights\":{\"buttons\":\"81828181") != std::string::npos &&
                json.find("\",\"pads\":\"20202020") != std::string::npos &&
                json.find("\"keys\":[\"SAVE \\\"A\\\"\",\"\",\"\",\"\"]") != std::string::npos &&
                json.find("\"paramNames\":[\"\",\"\",\"\",\"\",\"\",\"SWING\",\"\",\"\"]") != std::string::npos) {
                gotPanel = true;
            }
        }
    }
    CHECK(gotRect);
    CHECK(gotPanel);

    // 6. Send masked client->server text frames and verify InputEvents.
    SendMaskedTextFrame(wsFd, "b:5:1");
    SendMaskedTextFrame(wsFd, "on:36:0.9");
    SendMaskedTextFrame(wsFd, "et:0:0.05");
    SendMaskedTextFrame(wsFd, "st:3");
    SendMaskedTextFrame(wsFd, "ph:4:0.8");
    SendMaskedTextFrame(wsFd, "nt:1");
    SendMaskedTextFrame(wsFd, "b:30:1");
    SendMaskedTextFrame(wsFd, "b:30:0");
    SendMaskedTextFrame(wsFd, "sr:0.5");
    SendMaskedTextFrame(wsFd, "sr:-1");
    SendMaskedTextFrame(wsFd, "b:45:1");
    SendMaskedTextFrame(wsFd, "b:45:0");
    SendMaskedTextFrame(wsFd, "b:47:1");
    SendMaskedTextFrame(wsFd, "b:59:1");  // no such button
    SendMaskedTextFrame(wsFd, "b:48:1");
    SendMaskedTextFrame(wsFd, "b:49:1");
    SendMaskedTextFrame(wsFd, "b:50:1");
    SendMaskedTextFrame(wsFd, "b:51:1");
    SendMaskedTextFrame(wsFd, "b:53:1");
    SendMaskedTextFrame(wsFd, "st:16");  // a page has 16 steps
    SendMaskedTextFrame(wsFd, "st:15");

    InputEvent ev{};
    CHECK(mk3.ReadInput(ev, 2000));
    CHECK(ev.type == InputEvent::Type::Button);
    CHECK(ev.index == 5);
    CHECK(std::fabs(ev.value - 1.0f) < 1e-5f);

    CHECK(mk3.ReadInput(ev, 2000));
    CHECK(ev.type == InputEvent::Type::NoteOn);
    CHECK(ev.index == 36);
    CHECK(std::fabs(ev.value - 0.9f) < 1e-5f);

    CHECK(mk3.ReadInput(ev, 2000));
    CHECK(ev.type == InputEvent::Type::EncoderTurn);
    CHECK(ev.index == 0);
    CHECK(std::fabs(ev.value - 0.05f) < 1e-5f);

    CHECK(mk3.ReadInput(ev, 2000));
    CHECK(ev.type == InputEvent::Type::StepToggle);
    CHECK(ev.index == 3);

    CHECK(mk3.ReadInput(ev, 2000));
    CHECK(ev.type == InputEvent::Type::PadHit);
    CHECK(ev.index == 4);
    CHECK(std::fabs(ev.value - 0.8f) < 1e-5f);

    CHECK(mk3.ReadInput(ev, 2000));
    CHECK(ev.type == InputEvent::Type::NavTurn);
    CHECK(std::fabs(ev.value - 1.0f) < 1e-5f);

    CHECK(mk3.ReadInput(ev, 2000));
    CHECK(ev.type == InputEvent::Type::Button && ev.index == 30 && std::fabs(ev.value - 1.0f) < 1e-5f);
    CHECK(mk3.ReadInput(ev, 2000));
    CHECK(ev.type == InputEvent::Type::Button && ev.index == 30 && std::fabs(ev.value - 0.0f) < 1e-5f);
    CHECK(mk3.ReadInput(ev, 2000));
    CHECK(ev.type == InputEvent::Type::StripTouch && std::fabs(ev.value - 0.5f) < 1e-5f);
    CHECK(mk3.ReadInput(ev, 2000));
    CHECK(ev.type == InputEvent::Type::StripTouch && std::fabs(ev.value + 1.0f) < 1e-5f);
    CHECK(mk3.ReadInput(ev, 2000));
    CHECK(ev.type == InputEvent::Type::Button && ev.index == 45 && std::fabs(ev.value - 1.0f) < 1e-5f);
    CHECK(mk3.ReadInput(ev, 2000));
    CHECK(ev.type == InputEvent::Type::Button && ev.index == 45 && std::fabs(ev.value - 0.0f) < 1e-5f);
    CHECK(mk3.ReadInput(ev, 2000));
    CHECK(ev.type == InputEvent::Type::Button && ev.index == 47 && std::fabs(ev.value - 1.0f) < 1e-5f);

    CHECK(mk3.ReadInput(ev, 2000));
    CHECK(ev.type == InputEvent::Type::Button && ev.index == uint8_t(Button::Browser));
    CHECK(mk3.ReadInput(ev, 2000));
    CHECK(ev.type == InputEvent::Type::Button && ev.index == uint8_t(Button::File));
    CHECK(mk3.ReadInput(ev, 2000));
    CHECK(ev.type == InputEvent::Type::Button && ev.index == uint8_t(Button::Auto));
    CHECK(mk3.ReadInput(ev, 2000));
    CHECK(ev.type == InputEvent::Type::Button && ev.index == uint8_t(Button::Macro));
    CHECK(mk3.ReadInput(ev, 2000));
    CHECK(ev.type == InputEvent::Type::Button && ev.index == uint8_t(Button::PageNext));
    CHECK(mk3.ReadInput(ev, 2000));
    CHECK(ev.type == InputEvent::Type::StepToggle && ev.index == 15);

    // 7. Stop and finish.
    ::close(wsFd);
    mk3.Stop();
    std::printf("web_test ok\n");
    return 0;
}
