#include "hal/linux/WebMk3.h"

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "engine/Params.h"
#include "engine/Sequencer.h"
#include "hal/linux/Http.h"
#include "hal/linux/WebUiHtml.h"
#include "ui/Theme.h"

namespace monad {

namespace {

constexpr int kSendFlags =
#ifdef MSG_NOSIGNAL
    MSG_NOSIGNAL;
#else
    0;
#endif

uint32_t RotL32(uint32_t v, int bits) {
    return (v << bits) | (v >> (32 - bits));
}

void Sha1(const uint8_t* data, size_t len, uint8_t digest[20]) {
    uint32_t h0 = 0x67452301u;
    uint32_t h1 = 0xEFCDAB89u;
    uint32_t h2 = 0x98BADCFEu;
    uint32_t h3 = 0x10325476u;
    uint32_t h4 = 0xC3D2E1F0u;

    std::vector<uint8_t> msg(data, data + len);
    msg.push_back(0x80u);
    while ((msg.size() % 64u) != 56u) {
        msg.push_back(0x00u);
    }
    const uint64_t bitLen = uint64_t(len) * 8u;
    for (int shift = 56; shift >= 0; shift -= 8) {
        msg.push_back(uint8_t((bitLen >> shift) & 0xFFu));
    }

    uint32_t w[80];
    for (size_t offset = 0; offset < msg.size(); offset += 64u) {
        const uint8_t* chunk = msg.data() + offset;
        for (int i = 0; i < 16; ++i) {
            const size_t j = size_t(i) * 4u;
            w[i] = (uint32_t(chunk[j]) << 24) | (uint32_t(chunk[j + 1]) << 16) |
                   (uint32_t(chunk[j + 2]) << 8) | uint32_t(chunk[j + 3]);
        }
        for (int i = 16; i < 80; ++i) {
            w[i] = RotL32(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        }

        uint32_t a = h0;
        uint32_t b = h1;
        uint32_t c = h2;
        uint32_t d = h3;
        uint32_t e = h4;

        for (int i = 0; i < 80; ++i) {
            uint32_t f = 0;
            uint32_t k = 0;
            if (i < 20) {
                f = (b & c) | ((~b) & d);
                k = 0x5A827999u;
            } else if (i < 40) {
                f = b ^ c ^ d;
                k = 0x6ED9EBA1u;
            } else if (i < 60) {
                f = (b & c) | (b & d) | (c & d);
                k = 0x8F1BBCDCu;
            } else {
                f = b ^ c ^ d;
                k = 0xCA62C1D6u;
            }
            const uint32_t temp = RotL32(a, 5) + f + e + k + w[i];
            e = d;
            d = c;
            c = RotL32(b, 30);
            b = a;
            a = temp;
        }

        h0 += a;
        h1 += b;
        h2 += c;
        h3 += d;
        h4 += e;
    }

    const uint32_t hs[5] = {h0, h1, h2, h3, h4};
    for (int i = 0; i < 5; ++i) {
        digest[i * 4 + 0] = uint8_t((hs[i] >> 24) & 0xFFu);
        digest[i * 4 + 1] = uint8_t((hs[i] >> 16) & 0xFFu);
        digest[i * 4 + 2] = uint8_t((hs[i] >> 8) & 0xFFu);
        digest[i * 4 + 3] = uint8_t(hs[i] & 0xFFu);
    }
}

std::string Base64Encode(const uint8_t* data, size_t len) {
    static constexpr char kTable[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve(((len + 2u) / 3u) * 4u);
    for (size_t i = 0; i < len; i += 3u) {
        const uint32_t b0 = data[i];
        const uint32_t b1 = (i + 1u < len) ? data[i + 1u] : 0u;
        const uint32_t b2 = (i + 2u < len) ? data[i + 2u] : 0u;
        const uint32_t triple = (b0 << 16) | (b1 << 8) | b2;
        out.push_back(kTable[(triple >> 18) & 0x3Fu]);
        out.push_back(kTable[(triple >> 12) & 0x3Fu]);
        out.push_back((i + 1u < len) ? kTable[(triple >> 6) & 0x3Fu] : '=');
        out.push_back((i + 2u < len) ? kTable[triple & 0x3Fu] : '=');
    }
    return out;
}

bool SetNonBlocking(int fd) {
    const int flags = ::fcntl(fd, F_GETFL, 0);
    if (flags < 0) return false;
    return ::fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0;
}

std::vector<uint8_t> BuildWsFrame(uint8_t opcode, const uint8_t* payload, size_t len) {
    std::vector<uint8_t> frame;
    frame.reserve(len + 10u);
    frame.push_back(uint8_t(0x80u | (opcode & 0x0Fu)));
    if (len <= 125u) {
        frame.push_back(uint8_t(len));
    } else if (len <= 65535u) {
        frame.push_back(126u);
        frame.push_back(uint8_t((len >> 8) & 0xFFu));
        frame.push_back(uint8_t(len & 0xFFu));
    } else {
        frame.push_back(127u);
        const uint64_t len64 = uint64_t(len);
        for (int shift = 56; shift >= 0; shift -= 8) {
            frame.push_back(uint8_t((len64 >> shift) & 0xFFu));
        }
    }
    if (len > 0u && payload != nullptr) {
        frame.insert(frame.end(), payload, payload + len);
    }
    return frame;
}

std::vector<uint8_t> BuildBlitPayload(int screen, const Rect& area, const uint16_t* pixels, int stride) {
    const size_t pixelCount = size_t(area.w) * size_t(area.h);
    std::vector<uint8_t> payload(10u + pixelCount * 2u);
    payload[0] = 1u;
    payload[1] = uint8_t(screen);
    payload[2] = uint8_t(area.x & 0xFF);
    payload[3] = uint8_t((area.x >> 8) & 0xFF);
    payload[4] = uint8_t(area.y & 0xFF);
    payload[5] = uint8_t((area.y >> 8) & 0xFF);
    payload[6] = uint8_t(area.w & 0xFF);
    payload[7] = uint8_t((area.w >> 8) & 0xFF);
    payload[8] = uint8_t(area.h & 0xFF);
    payload[9] = uint8_t((area.h >> 8) & 0xFF);

    size_t dst = 10u;
    for (int y = 0; y < area.h; ++y) {
        const uint16_t* row = pixels + size_t(y) * size_t(stride);
        for (int x = 0; x < area.w; ++x) {
            const uint16_t px = row[x];
            payload[dst++] = uint8_t(px & 0xFFu);
            payload[dst++] = uint8_t((px >> 8) & 0xFFu);
        }
    }
    return payload;
}

bool EqualsIgnoreCase(const std::string& a, const char* b) {
    const size_t len = std::strlen(b);
    if (a.size() != len) return false;
    for (size_t i = 0; i < len; ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) {
            return false;
        }
    }
    return true;
}

std::string TrimAscii(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && (s[start] == ' ' || s[start] == '\t' || s[start] == '\r' || s[start] == '\n')) {
        ++start;
    }
    size_t end = s.size();
    while (end > start && (s[end - 1] == ' ' || s[end - 1] == '\t' || s[end - 1] == '\r' || s[end - 1] == '\n')) {
        --end;
    }
    return s.substr(start, end - start);
}

bool ParseIntStrict(const std::string& s, int& out) {
    if (s.empty()) return false;
    errno = 0;
    char* end = nullptr;
    const long val = std::strtol(s.c_str(), &end, 10);
    if (errno == ERANGE || end == s.c_str() || *end != '\0') return false;
    if (val < -1000000L || val > 1000000L) return false;
    out = int(val);
    return true;
}

bool ParseFloatStrict(const std::string& s, float& out) {
    if (s.empty()) return false;
    errno = 0;
    char* end = nullptr;
    const float val = std::strtof(s.c_str(), &end);
    if (errno == ERANGE || end == s.c_str() || *end != '\0' || !std::isfinite(val)) return false;
    out = val;
    return true;
}

size_t FindHeaderEnd(const std::vector<uint8_t>& buf) {
    if (buf.size() < 4u) return std::string::npos;
    for (size_t i = 0; i + 3u < buf.size(); ++i) {
        if (buf[i] == '\r' && buf[i + 1] == '\n' && buf[i + 2] == '\r' && buf[i + 3] == '\n') {
            return i + 4u;
        }
    }
    return std::string::npos;
}

// "name:port" without the port, in small letters. False if there is something else behind the name.
bool SplitHost(const std::string& host, std::string& name) {
    const size_t bracket = host.empty() || host[0] != '[' ? std::string::npos : host.find(']');
    const size_t end = bracket != std::string::npos ? bracket + 1u : std::min(host.find(':'), host.size());
    name = host.substr(0, end);
    for (char& c : name) c = char(std::tolower(static_cast<unsigned char>(c)));
    if (end == host.size()) return !name.empty();
    int port = 0;
    return !name.empty() && host[end] == ':' && ParseIntStrict(host.substr(end + 1u), port) && port > 0 && port < 65536;
}

}  // namespace

void AppendJsonEscaped(std::string& out, const char* s) {
    if (s == nullptr) return;
    for (const unsigned char* p = reinterpret_cast<const unsigned char*>(s); *p != '\0'; ++p) {
        const unsigned char ch = *p;
        if (ch == '"') {
            out += "\\\"";
        } else if (ch == '\\') {
            out += "\\\\";
        } else if (ch == '\n') {
            out += "\\n";
        } else if (ch == '\r') {
            out += "\\r";
        } else if (ch == '\t') {
            out += "\\t";
        } else if (ch < 0x20u) {
            char buf[8];
            std::snprintf(buf, sizeof(buf), "\\u%04x", unsigned(ch));
            out += buf;
        } else {
            out.push_back(char(ch));
        }
    }
}

std::string HeaderOf(const std::string& request, const char* name) {
    size_t pos = request.find("\r\n");
    while (pos != std::string::npos && (pos += 2u) < request.size()) {
        const size_t next = request.find("\r\n", pos);
        if (next == std::string::npos || next == pos) break;
        const std::string line = request.substr(pos, next - pos);
        const size_t colon = line.find(':');
        if (colon != std::string::npos && EqualsIgnoreCase(TrimAscii(line.substr(0, colon)), name))
            return TrimAscii(line.substr(colon + 1u));
        pos = next;
    }
    return {};
}

std::string PlainAnswer(const char* status, const std::string& body, const char* type) {
    return std::string("HTTP/1.1 ") + status + "\r\nContent-Type: " + type +
           "\r\nX-Content-Type-Options: nosniff\r\nCache-Control: no-store\r\nConnection: close\r\nContent-Length: " +
           std::to_string(body.size()) + "\r\n\r\n" + body;
}

bool OwnHost(const std::string& host) {
    std::string name;
    if (!SplitHost(host, name)) return false;
    in6_addr address{};
    if (::inet_pton(AF_INET, name.c_str(), &address) == 1) return true;
    if (name.size() > 2u && name[0] == '[')
        return ::inet_pton(AF_INET6, name.substr(1u, name.size() - 2u).c_str(), &address) == 1;
    if (name == "localhost" || name == "picosynth" || name == "picosynth.local") return true;
    char own[256] = {};
    if (::gethostname(own, sizeof own - 1u) != 0 || own[0] == 0) return false;
    return EqualsIgnoreCase(name, own) || EqualsIgnoreCase(name, (std::string(own) + ".local").c_str());
}

bool OwnOrigin(const std::string& origin, const std::string& host) {
    static constexpr char kScheme[] = "http://";
    return origin.compare(0, sizeof kScheme - 1u, kScheme) == 0 &&
           EqualsIgnoreCase(origin.substr(sizeof kScheme - 1u), host.c_str());
}

std::string WebSocketAcceptKey(const std::string& clientKey) {
    static constexpr char kWsGuid[] = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
    const std::string combined = clientKey + kWsGuid;
    uint8_t digest[20];
    Sha1(reinterpret_cast<const uint8_t*>(combined.data()), combined.size(), digest);
    return Base64Encode(digest, sizeof(digest));
}

WebMk3::WebMk3(int port)
    : requestedPort_(port),
      screens_{Framebuffer(kScreenW, kScreenH), Framebuffer(kScreenW, kScreenH)},
      audioDesc_("---"),
      rateWindowStart_(std::chrono::steady_clock::now()),
      lastPanelSend_(std::chrono::steady_clock::now()) {}

WebMk3::~WebMk3() {
    Stop();
}

bool WebMk3::Start(std::string& error) {
    if (running_.load() || threadStarted_) {
        error = "WebMk3 already started";
        return false;
    }

    struct sigaction sa{};
    sa.sa_handler = SIG_IGN;
    sigemptyset(&sa.sa_mask);
    ::sigaction(SIGPIPE, &sa, nullptr);

    if (::pipe(wakePipe_) != 0) {
        error = std::string("pipe failed: ") + std::strerror(errno);
        wakePipe_[0] = wakePipe_[1] = -1;
        return false;
    }
    if (!SetNonBlocking(wakePipe_[0]) || !SetNonBlocking(wakePipe_[1])) {
        error = std::string("fcntl pipe failed: ") + std::strerror(errno);
        ::close(wakePipe_[0]);
        ::close(wakePipe_[1]);
        wakePipe_[0] = wakePipe_[1] = -1;
        return false;
    }

    listenFd_ = ::socket(AF_INET, SOCK_STREAM, 0);
    if (listenFd_ < 0) {
        error = std::string("socket failed: ") + std::strerror(errno);
        ::close(wakePipe_[0]);
        ::close(wakePipe_[1]);
        wakePipe_[0] = wakePipe_[1] = -1;
        return false;
    }

    const int reuse = 1;
    ::setsockopt(listenFd_, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
    if (!SetNonBlocking(listenFd_)) {
        error = std::string("fcntl listen socket failed: ") + std::strerror(errno);
        ::close(listenFd_);
        ::close(wakePipe_[0]);
        ::close(wakePipe_[1]);
        listenFd_ = wakePipe_[0] = wakePipe_[1] = -1;
        return false;
    }

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(uint16_t(requestedPort_));
    if (::bind(listenFd_, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) != 0) {
        error = std::string("bind failed: ") + std::strerror(errno);
        ::close(listenFd_);
        ::close(wakePipe_[0]);
        ::close(wakePipe_[1]);
        listenFd_ = wakePipe_[0] = wakePipe_[1] = -1;
        return false;
    }

    sockaddr_in boundAddr{};
    socklen_t boundLen = sizeof(boundAddr);
    if (::getsockname(listenFd_, reinterpret_cast<sockaddr*>(&boundAddr), &boundLen) == 0) {
        boundPort_.store(int(ntohs(boundAddr.sin_port)));
    } else {
        boundPort_.store(requestedPort_);
    }

    if (::listen(listenFd_, 8) != 0) {
        error = std::string("listen failed: ") + std::strerror(errno);
        ::close(listenFd_);
        ::close(wakePipe_[0]);
        ::close(wakePipe_[1]);
        listenFd_ = wakePipe_[0] = wakePipe_[1] = -1;
        boundPort_.store(0);
        return false;
    }

    pthread_attr_t attr;
    if (pthread_attr_init(&attr) != 0) {
        error = "pthread_attr_init failed";
        ::close(listenFd_);
        ::close(wakePipe_[0]);
        ::close(wakePipe_[1]);
        listenFd_ = wakePipe_[0] = wakePipe_[1] = -1;
        boundPort_.store(0);
        return false;
    }
    constexpr size_t kThreadStackSize = 256u * 1024u;
    pthread_attr_setstacksize(&attr, kThreadStackSize);

    running_.store(true);
    const int rc = pthread_create(&thread_, &attr, &WebMk3::ThreadEntry, this);
    pthread_attr_destroy(&attr);
    if (rc != 0) {
        running_.store(false);
        error = std::string("pthread_create failed: ") + std::strerror(rc);
        ::close(listenFd_);
        ::close(wakePipe_[0]);
        ::close(wakePipe_[1]);
        listenFd_ = wakePipe_[0] = wakePipe_[1] = -1;
        boundPort_.store(0);
        return false;
    }

    threadStarted_ = true;
    return true;
}

void WebMk3::Stop() {
    running_.store(false);
    Wake();
    inputReady_.notify_all();

    if (threadStarted_) {
        pthread_join(thread_, nullptr);
        threadStarted_ = false;
    }

    if (listenFd_ >= 0) {
        ::close(listenFd_);
        listenFd_ = -1;
    }
    if (wakePipe_[0] >= 0) {
        ::close(wakePipe_[0]);
        wakePipe_[0] = -1;
    }
    if (wakePipe_[1] >= 0) {
        ::close(wakePipe_[1]);
        wakePipe_[1] = -1;
    }

    {
        std::lock_guard<std::mutex> lock(clientMutex_);
        for (Client& c : clients_) {
            CloseClientLocked(c);
        }
    }
    boundPort_.store(0);
    files_.Stop();
}

void WebMk3::SetStatus(float audioLoad, const char* audioDesc) {
    std::lock_guard<std::mutex> lock(screenMutex_);
    audioLoad_ = audioLoad;
    audioDesc_ = audioDesc ? audioDesc : "";
}

bool WebMk3::ReadInput(InputEvent& event, int timeoutMs) {
    std::unique_lock<std::mutex> lock(inputMutex_);
    if (!inputReady_.wait_for(lock, std::chrono::milliseconds(timeoutMs),
                              [this] { return !input_.empty() || !running_.load(); })) {
        return false;
    }
    if (input_.empty()) return false;
    event = input_.front();
    input_.pop_front();
    return true;
}

bool WebMk3::Blit(int screen, const Rect& area, const uint16_t* pixels, int stride) {
    if (screen < 0 || screen > 1 || pixels == nullptr || stride <= 0) return false;
    if (area.Empty()) return true;

    const Rect clipped = Intersect(area, {0, 0, kScreenW, kScreenH});
    if (clipped.Empty()) return true;

    const int srcOffX = clipped.x - area.x;
    const int srcOffY = clipped.y - area.y;
    if (stride < srcOffX + clipped.w) return false;

    const uint16_t* srcTopLeft = pixels + size_t(srcOffY) * size_t(stride) + srcOffX;

    {
        std::lock_guard<std::mutex> lock(screenMutex_);
        for (int y = 0; y < clipped.h; ++y) {
            const uint16_t* srcRow = srcTopLeft + size_t(y) * size_t(stride);
            std::copy(srcRow, srcRow + clipped.w, screens_[screen].Row(clipped.y + y) + clipped.x);
        }
        bytesInWindow_ += size_t(clipped.Area()) * 2u;
        const auto now = std::chrono::steady_clock::now();
        const double elapsed = std::chrono::duration<double>(now - rateWindowStart_).count();
        if (elapsed >= 0.25) {
            const float instKbPerSec = float(double(bytesInWindow_) / 1024.0 / elapsed);
            kbPerSec_ = (kbPerSec_ <= 0.0f) ? instKbPerSec : (kbPerSec_ * 0.6f + instKbPerSec * 0.4f);
            bytesInWindow_ = 0;
            rateWindowStart_ = now;
        }
    }

    const std::vector<uint8_t> payload = BuildBlitPayload(screen, clipped, srcTopLeft, stride);
    BroadcastWsFrame(0x02u, payload.data(), payload.size());
    return true;
}

void WebMk3::ShowPanel(const PanelState& state) {
    std::string json;
    {
        std::lock_guard<std::mutex> lock(screenMutex_);
        panel_ = state;
        lights_ = LightsFor(state);
        const auto now = std::chrono::steady_clock::now();
        const bool elapsed250 = (now - lastPanelSend_) >= std::chrono::milliseconds(250);

        bool changed = !hasSentPanel_ || lights_ != lastSentLights_ ||
                       state.view != lastSentPanel_.view ||
                       state.track != lastSentPanel_.track ||
                       state.engine != lastSentPanel_.engine ||
                       state.touchedEncoder != lastSentPanel_.touchedEncoder ||
                       state.mutedTracks != lastSentPanel_.mutedTracks ||
                       state.soloTracks != lastSentPanel_.soloTracks ||
                       state.padMode != lastSentPanel_.padMode ||
                       state.overlay != lastSentPanel_.overlay ||
                       state.fixedVel != lastSentPanel_.fixedVel ||
                       state.octave != lastSentPanel_.octave ||
                       state.rec != lastSentPanel_.rec ||
                       state.follow != lastSentPanel_.follow ||
                       state.eraseHeld != lastSentPanel_.eraseHeld ||
                       state.noteRepeat != lastSentPanel_.noteRepeat ||
                       state.repeatRate != lastSentPanel_.repeatRate ||
                       state.stripMode != lastSentPanel_.stripMode ||
                       state.perform != lastSentPanel_.perform ||
                       state.throwHeld != lastSentPanel_.throwHeld || state.throwPage != lastSentPanel_.throwPage ||
                       std::fabs(state.throwAmount - lastSentPanel_.throwAmount) > 1e-3f ||
                       std::fabs(state.stripPos - lastSentPanel_.stripPos) > 1e-3f ||
                       std::fabs(state.masterVolume - lastSentPanel_.masterVolume) > 1e-3f ||
                       state.transportFocus != lastSentPanel_.transportFocus ||
                       state.lockActive != lastSentPanel_.lockActive ||
                       state.eventsMode != lastSentPanel_.eventsMode ||
                       state.automation != lastSentPanel_.automation ||
                       state.macroAssign != lastSentPanel_.macroAssign ||
                       state.dupHeld != lastSentPanel_.dupHeld ||
                       state.activePat != lastSentPanel_.activePat ||
                       state.activeScene != lastSentPanel_.activeScene ||
                       std::memcmp(state.keys, lastSentPanel_.keys, sizeof state.keys) != 0 ||
                       std::memcmp(state.knobNames, lastSentPanel_.knobNames, sizeof state.knobNames) != 0 ||
                       state.songChain != lastSentPanel_.songChain ||
                       state.brain.root != lastSentPanel_.brain.root ||
                       state.brain.scale != lastSentPanel_.brain.scale ||
                       state.brain.chord != lastSentPanel_.brain.chord ||
                       state.playing != lastSentPanel_.playing ||
                       state.seqActiveMask != lastSentPanel_.seqActiveMask ||
                       state.seqLength != lastSentPanel_.seqLength ||
                       state.seqPage != lastSentPanel_.seqPage ||
                       state.seqPages != lastSentPanel_.seqPages ||
                       state.seqSelectedStep != lastSentPanel_.seqSelectedStep ||
                       state.seqStepNote != lastSentPanel_.seqStepNote ||
                       state.stepNoteCount != lastSentPanel_.stepNoteCount ||
                       !std::equal(state.stepNotes, state.stepNotes + 4, lastSentPanel_.stepNotes) ||
                       state.seqStep != lastSentPanel_.seqStep ||
                       std::fabs(audioLoad_ - lastSentLoad_) > 1e-4f ||
                       std::fabs(kbPerSec_ - lastSentKbPerSec_) >= 0.1f ||
                       audioDesc_ != lastSentDesc_;
        if (!changed) {
            for (int i = 0; i < kNumEncoders; ++i) {
                if (std::fabs(state.encoders[i] - lastSentPanel_.encoders[i]) > 1e-4f) {
                    changed = true;
                    break;
                }
            }
        }
        if (!changed && !elapsed250) return;

        lastSentPanel_ = state;
        lastSentLights_ = lights_;
        lastSentLoad_ = audioLoad_;
        lastSentKbPerSec_ = kbPerSec_;
        lastSentDesc_ = audioDesc_;
        lastPanelSend_ = now;
        hasSentPanel_ = true;
        json = BuildPanelJsonLocked();
    }

    BroadcastWsFrame(0x01u, reinterpret_cast<const uint8_t*>(json.data()), json.size());
}

void* WebMk3::ThreadEntry(void* arg) {
    static_cast<WebMk3*>(arg)->ServerLoop();
    return nullptr;
}

void WebMk3::Wake() {
    if (wakePipe_[1] < 0) return;
    const uint8_t byte = 1u;
    if (::write(wakePipe_[1], &byte, 1) < 0) {
        // Non-blocking pipe may be full; server thread is already awake.
    }
}

void WebMk3::ServerLoop() {
    while (running_.load()) {
        SyncReadyClients();

        pollfd fds[2 + kMaxClients];
        int slotMap[kMaxClients];
        nfds_t nfds = 2;

        fds[0] = {listenFd_, POLLIN, 0};
        fds[1] = {wakePipe_[0], POLLIN, 0};

        {
            std::lock_guard<std::mutex> lock(clientMutex_);
            for (int i = 0; i < kMaxClients; ++i) {
                if (clients_[i].fd >= 0) {
                    const short events = clients_[i].txQueue.empty()
                                             ? short(POLLIN)
                                             : short(POLLIN | POLLOUT);
                    fds[nfds] = {clients_[i].fd, events, 0};
                    slotMap[nfds - 2] = i;
                    ++nfds;
                }
            }
        }

        const int pr = ::poll(fds, nfds, 200);
        if (pr < 0) {
            if (errno == EINTR) continue;
            break;
        }

        if (fds[1].revents & POLLIN) {
            uint8_t drain[64];
            while (::read(wakePipe_[0], drain, sizeof(drain)) > 0) {
            }
            if (!running_.load()) break;
        }

        if (fds[0].revents & POLLIN) {
            AcceptClients();
        }

        for (nfds_t k = 2; k < nfds; ++k) {
            const short rev = fds[k].revents;
            if (rev == 0) continue;

            const int slot = slotMap[k - 2];
            int clientFd = -1;
            {
                std::lock_guard<std::mutex> lock(clientMutex_);
                clientFd = clients_[slot].fd;
            }
            if (clientFd < 0) continue;

            if (rev & (POLLERR | POLLNVAL)) {
                std::lock_guard<std::mutex> lock(clientMutex_);
                CloseClientLocked(clients_[slot]);
                continue;
            }

            if (rev & POLLIN) {
                std::vector<uint8_t> incoming;
                bool eof = false;
                bool readErr = false;
                uint8_t buf[4096];
                for (;;) {
                    const ssize_t n = ::recv(clientFd, buf, sizeof(buf), 0);
                    if (n > 0) {
                        incoming.insert(incoming.end(), buf, buf + n);
                        if (incoming.size() > kMaxHttpHeaderBytes) break;
                    } else if (n == 0) {
                        eof = true;
                        break;
                    } else {
                        if (errno == EINTR) continue;
                        if (errno == EAGAIN || errno == EWOULDBLOCK) break;
                        readErr = true;
                        break;
                    }
                }

                std::vector<InputEvent> parsedEvents;
                if (readErr) {
                    std::lock_guard<std::mutex> lock(clientMutex_);
                    CloseClientLocked(clients_[slot]);
                    continue;
                }

                {
                    std::lock_guard<std::mutex> lock(clientMutex_);
                    Client& c = clients_[slot];
                    if (c.fd >= 0) {
                        if (!incoming.empty()) {
                            c.rxBuf.insert(c.rxBuf.end(), incoming.begin(), incoming.end());
                        }
                        bool ok = true;
                        if (!c.isWs) {
                            ok = ProcessHttpLocked(c);
                        }
                        if (ok && c.isWs) {
                            ok = ProcessWsFramesLocked(c, parsedEvents);
                        }
                        if (!ok || (eof && c.txQueue.empty())) {
                            CloseClientLocked(c);
                        } else if (eof) {
                            c.closeAfterTx = true;
                        }
                    }
                }
                if (!parsedEvents.empty()) {
                    PushInputBatch(parsedEvents);
                }
            }

            if (rev & POLLOUT) {
                std::lock_guard<std::mutex> lock(clientMutex_);
                Client& c = clients_[slot];
                while (c.fd >= 0 && !c.txQueue.empty()) {
                    const std::vector<uint8_t>& front = c.txQueue.front();
                    const uint8_t* ptr = front.data() + c.txOffset;
                    const size_t rem = front.size() - c.txOffset;
                    const ssize_t n = ::send(c.fd, ptr, rem, kSendFlags);
                    if (n > 0) {
                        c.txOffset += size_t(n);
                        c.txBytes -= size_t(n);
                        if (c.txOffset >= front.size()) {
                            c.txQueue.pop_front();
                            c.txOffset = 0;
                        }
                    } else if (n < 0 && errno == EINTR) {
                        continue;
                    } else if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
                        break;
                    } else {
                        CloseClientLocked(c);
                        break;
                    }
                }
                if (c.fd >= 0 && c.closeAfterTx && c.txQueue.empty()) {
                    CloseClientLocked(c);
                }
            }

            if (rev & POLLHUP) {
                std::lock_guard<std::mutex> lock(clientMutex_);
                Client& c = clients_[slot];
                if (c.fd >= 0 && c.txQueue.empty()) {
                    CloseClientLocked(c);
                }
            }
        }
    }
}

void WebMk3::AcceptClients() {
    for (;;) {
        const int cfd = ::accept(listenFd_, nullptr, nullptr);
        if (cfd < 0) {
            if (errno == EINTR) continue;
            break;
        }

        if (!SetNonBlocking(cfd)) {
            ::close(cfd);
            continue;
        }
        const int one = 1;
        ::setsockopt(cfd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));

        bool placed = false;
        {
            std::lock_guard<std::mutex> lock(clientMutex_);
            for (Client& c : clients_) {
                if (c.fd < 0) {
                    c = Client{};
                    c.fd = cfd;
                    placed = true;
                    break;
                }
            }
        }
        if (!placed) {
            ::close(cfd);
        }
    }
}

void WebMk3::SyncReadyClients() {
    bool anyNeedsSync = false;
    {
        std::lock_guard<std::mutex> lock(clientMutex_);
        for (const Client& c : clients_) {
            if (c.fd >= 0 && c.isWs && c.needsFullSync && c.txQueue.empty()) {
                anyNeedsSync = true;
                break;
            }
        }
    }
    if (!anyNeedsSync) return;

    std::vector<uint16_t> copy0(size_t(kScreenW) * size_t(kScreenH));
    std::vector<uint16_t> copy1(size_t(kScreenW) * size_t(kScreenH));
    std::string panelJson;
    {
        std::lock_guard<std::mutex> lock(screenMutex_);
        for (int y = 0; y < kScreenH; ++y) {
            const uint16_t* r0 = screens_[0].Row(y);
            const uint16_t* r1 = screens_[1].Row(y);
            std::copy(r0, r0 + kScreenW, copy0.data() + size_t(y) * size_t(kScreenW));
            std::copy(r1, r1 + kScreenW, copy1.data() + size_t(y) * size_t(kScreenW));
        }
        panelJson = BuildPanelJsonLocked();
    }

    const Rect full{0, 0, kScreenW, kScreenH};
    const std::vector<uint8_t> p0 = BuildBlitPayload(0, full, copy0.data(), kScreenW);
    const std::vector<uint8_t> p1 = BuildBlitPayload(1, full, copy1.data(), kScreenW);
    const std::vector<uint8_t> f0 = BuildWsFrame(0x02u, p0.data(), p0.size());
    const std::vector<uint8_t> f1 = BuildWsFrame(0x02u, p1.data(), p1.size());
    const std::vector<uint8_t> fPanel =
        BuildWsFrame(0x01u, reinterpret_cast<const uint8_t*>(panelJson.data()), panelJson.size());

    std::lock_guard<std::mutex> lock(clientMutex_);
    for (Client& c : clients_) {
        if (c.fd >= 0 && c.isWs && c.needsFullSync && c.txQueue.empty()) {
            c.txBytes += f0.size() + f1.size() + fPanel.size();
            c.txQueue.push_back(f0);
            c.txQueue.push_back(f1);
            c.txQueue.push_back(fPanel);
            c.needsFullSync = false;
        }
    }
}

void WebMk3::CloseClientLocked(Client& client) {
    if (client.fd >= 0) {
        ::close(client.fd);
        client.fd = -1;
    }
    client.isWs = false;
    client.needsFullSync = false;
    client.closeAfterTx = false;
    client.rxBuf.clear();
    client.txQueue.clear();
    client.txOffset = 0;
    client.txBytes = 0;
}

bool WebMk3::ProcessHttpLocked(Client& client) {
    const size_t hdrEnd = FindHeaderEnd(client.rxBuf);
    if (hdrEnd == std::string::npos) {
        return client.rxBuf.size() <= kMaxHttpHeaderBytes;
    }

    const std::string req(reinterpret_cast<const char*>(client.rxBuf.data()), hdrEnd);
    client.rxBuf.erase(client.rxBuf.begin(), client.rxBuf.begin() + ptrdiff_t(hdrEnd));

    const size_t lineEnd = req.find("\r\n");
    const std::string reqLine = req.substr(0, lineEnd);
    const size_t sp1 = reqLine.find(' ');
    const size_t sp2 = (sp1 != std::string::npos) ? reqLine.find(' ', sp1 + 1u) : std::string::npos;
    if (sp1 == std::string::npos || sp2 == std::string::npos) {
        AnswerLocked(client, PlainAnswer("400 Bad Request", ""));
        return true;
    }
    const std::string host = HeaderOf(req, "Host");
    if (!OwnHost(host)) {
        AnswerLocked(client, PlainAnswer("403 Forbidden", "Use the address of this device, or picosynth.local."));
        return true;
    }

    const std::string method = reqLine.substr(0, sp1);
    std::string path = reqLine.substr(sp1 + 1u, sp2 - sp1 - 1u);
    const size_t qPos = path.find('?');
    if (qPos != std::string::npos) {
        path.resize(qPos);
    }

    if (method == "GET" && (path == "/" || path == "/index.html")) {
        const size_t bodyLen = std::strlen(kWebUiHtml);
        char hdr[256];
        const int hdrLen = std::snprintf(
            hdr, sizeof(hdr),
            "HTTP/1.1 200 OK\r\n"
            "Content-Type: text/html; charset=utf-8\r\n"
            "Cache-Control: no-store\r\n"
            "Connection: close\r\n"
            "Content-Length: %zu\r\n\r\n",
            bodyLen);
        std::vector<uint8_t> resp;
        resp.reserve(size_t(hdrLen) + bodyLen);
        resp.insert(resp.end(), reinterpret_cast<const uint8_t*>(hdr), reinterpret_cast<const uint8_t*>(hdr) + hdrLen);
        resp.insert(resp.end(), reinterpret_cast<const uint8_t*>(kWebUiHtml),
                    reinterpret_cast<const uint8_t*>(kWebUiHtml) + bodyLen);
        client.txBytes += resp.size();
        client.txQueue.push_back(std::move(resp));
        client.closeAfterTx = true;
        return true;
    }

    if (method == "GET" && path.rfind("/ws", 0) == 0) {
        const std::string wsKey = HeaderOf(req, "Sec-WebSocket-Key"), origin = HeaderOf(req, "Origin");
        if (wsKey.empty()) {
            AnswerLocked(client, PlainAnswer("400 Bad Request", ""));
            return true;
        }
        if (!origin.empty() && !OwnOrigin(origin, host)) {
            AnswerLocked(client, PlainAnswer("403 Forbidden", "Not from this page."));
            return true;
        }

        const std::string accept = WebSocketAcceptKey(wsKey);
        const std::string respStr =
            "HTTP/1.1 101 Switching Protocols\r\n"
            "Upgrade: websocket\r\n"
            "Connection: Upgrade\r\n"
            "Sec-WebSocket-Accept: " +
            accept + "\r\n\r\n";
        std::vector<uint8_t> resp(respStr.begin(), respStr.end());
        client.txBytes += resp.size();
        client.txQueue.push_back(std::move(resp));
        client.isWs = true;
        client.needsFullSync = true;
        return true;
    }

    if (path == "/files" || path.rfind("/files/", 0) == 0) {
        // The answer comes from another thread, see WebFiles.h. This slot is free again.
        files_.Take(client.fd, req, std::move(client.rxBuf));
        client.fd = -1;
        CloseClientLocked(client);
        return true;
    }

    AnswerLocked(client, PlainAnswer("404 Not Found", "Not Found"));
    return true;
}

void WebMk3::AnswerLocked(Client& client, const std::string& response) {
    client.txBytes += response.size();
    client.txQueue.emplace_back(response.begin(), response.end());
    client.closeAfterTx = true;
}

bool WebMk3::ProcessWsFramesLocked(Client& client, std::vector<InputEvent>& parsedEvents) {
    while (client.rxBuf.size() >= 2u) {
        const uint8_t b0 = client.rxBuf[0];
        const uint8_t b1 = client.rxBuf[1];
        if ((b0 & 0x70u) != 0u) return false;  // reserved bits must be 0

        const uint8_t opcode = b0 & 0x0Fu;
        const bool masked = (b1 & 0x80u) != 0u;
        uint64_t payloadLen = b1 & 0x7Fu;
        size_t pos = 2u;

        if (payloadLen == 126u) {
            if (client.rxBuf.size() < pos + 2u) return true;
            payloadLen = (uint64_t(client.rxBuf[pos]) << 8) | uint64_t(client.rxBuf[pos + 1u]);
            pos += 2u;
        } else if (payloadLen == 127u) {
            if (client.rxBuf.size() < pos + 8u) return true;
            payloadLen = 0u;
            for (int i = 0; i < 8; ++i) {
                payloadLen = (payloadLen << 8) | uint64_t(client.rxBuf[pos + size_t(i)]);
            }
            pos += 8u;
        }

        if (payloadLen > kMaxWsRxPayload) return false;

        uint8_t mask[4] = {0u, 0u, 0u, 0u};
        if (masked) {
            if (client.rxBuf.size() < pos + 4u) return true;
            for (int i = 0; i < 4; ++i) {
                mask[i] = client.rxBuf[pos + size_t(i)];
            }
            pos += 4u;
        }

        const size_t totalNeeded = pos + size_t(payloadLen);
        if (client.rxBuf.size() < totalNeeded) return true;

        std::vector<uint8_t> payload(static_cast<size_t>(payloadLen));
        if (masked) {
            for (size_t i = 0; i < size_t(payloadLen); ++i) {
                payload[i] = client.rxBuf[pos + i] ^ mask[i & 3u];
            }
        } else if (payloadLen > 0u) {
            std::copy(client.rxBuf.begin() + ptrdiff_t(pos),
                      client.rxBuf.begin() + ptrdiff_t(totalNeeded),
                      payload.begin());
        }

        client.rxBuf.erase(client.rxBuf.begin(), client.rxBuf.begin() + ptrdiff_t(totalNeeded));

        if (opcode == 0x01u) {
            const std::string msg(reinterpret_cast<const char*>(payload.data()), payload.size());
            HandleTextCommandLocked(client, msg, parsedEvents);
        } else if (opcode == 0x08u) {
            std::vector<uint8_t> closeFrame = BuildWsFrame(0x08u, payload.data(), std::min<size_t>(payload.size(), 2u));
            client.txBytes += closeFrame.size();
            client.txQueue.push_back(std::move(closeFrame));
            client.closeAfterTx = true;
            return true;
        } else if (opcode == 0x09u) {
            std::vector<uint8_t> pongFrame = BuildWsFrame(0x0Au, payload.data(), payload.size());
            client.txBytes += pongFrame.size();
            client.txQueue.push_back(std::move(pongFrame));
        }
    }
    return true;
}

void WebMk3::HandleTextCommandLocked(Client& client, const std::string& msg, std::vector<InputEvent>& parsedEvents) {
    if (msg == "sync") {
        client.needsFullSync = true;
        return;
    }

    const size_t c1 = msg.find(':');
    if (c1 == std::string::npos) return;
    const std::string cmd = msg.substr(0, c1);
    const size_t c2 = msg.find(':', c1 + 1u);

    if (cmd == "off") {
        if (c2 != std::string::npos) return;
        int note = -1;
        if (ParseIntStrict(msg.substr(c1 + 1u), note) && note >= 0 && note <= 127) {
            parsedEvents.push_back({InputEvent::Type::NoteOff, uint8_t(note), 0.0f});
        }
        return;
    }

    if (cmd == "st") {
        if (c2 != std::string::npos) return;
        int step = -1;
        if (ParseIntStrict(msg.substr(c1 + 1u), step) && step >= 0 && step < kPageSteps) {
            parsedEvents.push_back({InputEvent::Type::StepToggle, uint8_t(step), 1.0f});
        }
        return;
    }

    if (cmd == "nt") {
        if (c2 != std::string::npos) return;
        float delta = 0.0f;
        if (ParseFloatStrict(msg.substr(c1 + 1u), delta)) {
            parsedEvents.push_back({InputEvent::Type::NavTurn, 0, delta});
        }
        return;
    }

    if (cmd == "sr") {
        if (c2 != std::string::npos) return;
        float pos = -1.0f;
        if (ParseFloatStrict(msg.substr(c1 + 1u), pos)) {
            if (pos >= 0.0f) pos = std::min(1.0f, std::max(0.0f, pos));
            else pos = -1.0f;
            parsedEvents.push_back({InputEvent::Type::StripTouch, 0, pos});
        }
        return;
    }

    if (c2 == std::string::npos) return;
    if (msg.find(':', c2 + 1u) != std::string::npos) return;

    const std::string arg1 = msg.substr(c1 + 1u, c2 - c1 - 1u);
    const std::string arg2 = msg.substr(c2 + 1u);

    int idx = -1;
    if (!ParseIntStrict(arg1, idx)) return;

    if (cmd == "b") {
        float val = 0.0f;
        if (idx >= 0 && idx <= int(Button::Last) && ParseFloatStrict(arg2, val)) {
            parsedEvents.push_back({InputEvent::Type::Button, uint8_t(idx), val});
        }
    } else if (cmd == "ph") {
        float vel = 0.0f;
        if (idx >= 0 && idx < 16 && ParseFloatStrict(arg2, vel)) {
            vel = std::max(0.0f, std::min(1.0f, vel));
            parsedEvents.push_back({InputEvent::Type::PadHit, uint8_t(idx), vel});
        }
    } else if (cmd == "et") {
        float delta = 0.0f;
        if (idx >= 0 && idx < kNumEncoders && ParseFloatStrict(arg2, delta)) {
            parsedEvents.push_back({InputEvent::Type::EncoderTurn, uint8_t(idx), delta});
        }
    } else if (cmd == "ec") {
        int touched = -1;
        if (idx >= 0 && idx < kNumEncoders && ParseIntStrict(arg2, touched) && touched >= 0 && touched <= 2) {
            const float value = touched == 2 ? kHoverTouch : float(touched);
            parsedEvents.push_back({InputEvent::Type::EncoderTouch, uint8_t(idx), value});
        }
    } else if (cmd == "on") {
        float vel = 0.0f;
        if (idx >= 0 && idx <= 127 && ParseFloatStrict(arg2, vel)) {
            vel = std::max(0.0f, std::min(1.0f, vel));
            parsedEvents.push_back({InputEvent::Type::NoteOn, uint8_t(idx), vel});
        }
    }
}

void WebMk3::PushInputBatch(const std::vector<InputEvent>& events) {
    {
        std::lock_guard<std::mutex> lock(inputMutex_);
        for (const InputEvent& ev : events) {
            input_.push_back(ev);
        }
    }
    inputReady_.notify_one();
}

void WebMk3::BroadcastWsFrame(uint8_t opcode, const uint8_t* payload, size_t len) {
    std::vector<uint8_t> frame = BuildWsFrame(opcode, payload, len);
    bool anyQueued = false;

    {
        std::lock_guard<std::mutex> lock(clientMutex_);
        for (Client& c : clients_) {
            if (c.fd < 0 || !c.isWs) continue;
            if (c.txBytes + frame.size() > kMaxTxBytes) {
                // Keep any partially sent front frame intact so the WS byte stream stays framed.
                if (c.txOffset > 0u && !c.txQueue.empty()) {
                    while (c.txQueue.size() > 1u) {
                        c.txBytes -= c.txQueue.back().size();
                        c.txQueue.pop_back();
                    }
                    c.txBytes = c.txQueue.front().size() - c.txOffset;
                } else {
                    c.txQueue.clear();
                    c.txOffset = 0u;
                    c.txBytes = 0u;
                }
                c.needsFullSync = true;
                anyQueued = true;
                continue;
            }
            c.txBytes += frame.size();
            c.txQueue.push_back(frame);
            anyQueued = true;
        }
    }

    if (anyQueued) {
        Wake();
    }
}

std::string WebMk3::BuildPanelJsonLocked() const {
    const char* engName = theme::EngineTitle(panel_.engine);
    std::string out;
    out.reserve(512u);

    char head[192];
    std::snprintf(head, sizeof(head), "{\"type\":\"panel\",\"view\":%d,\"track\":%d,\"engine\":%d,\"engineName\":\"",
                  panel_.view, panel_.track, int(panel_.engine));
    out += head;
    AppendJsonEscaped(out, engName);

    char seqNote[16];
    FormatNoteName(panel_.seqStepNote, panel_.engine, seqNote, sizeof(seqNote));

    char mid[832];
    std::snprintf(mid, sizeof(mid),
                  "\",\"touched\":%d,\"muted\":%u,\"solo\":%u,\"padMode\":%d,\"padOverlay\":%s,\"overlay\":%d,"
                  "\"fixedVel\":%s,\"octave\":%u,\"root\":\"%s\",\"scale\":\"%s\",\"chord\":\"%s\","
                  "\"playing\":%s,\"rec\":%s,\"follow\":%s,\"eraseHeld\":%s,\"noteRepeat\":%s,"
                  "\"repeatRate\":%d,\"stripMode\":%d,\"stripPos\":%.3f,\"masterVolume\":%.3f,"
                  "\"transportFocus\":%u,\"lockActive\":%s,\"eventsMode\":%s,\"dupHeld\":%s,"
                  "\"activePat\":%u,\"activeScene\":%u,\"songChain\":%s,\"seqMask\":%u,\"seqLen\":%u,"
                  "\"seqPage\":%u,\"seqPages\":%u,"
                  "\"automation\":%s,\"macroAssign\":%s,\"perform\":%s,\"throwHeld\":%u,\"throwAmount\":%.3f,"
                  "\"seqSel\":%u,\"seqStep\":%u,\"seqNote\":\"",
                  panel_.touchedEncoder, unsigned(panel_.mutedTracks), unsigned(panel_.soloTracks),
                  int(panel_.padMode), panel_.overlay == Overlay::Pad ? "true" : "false", int(panel_.overlay),
                  panel_.fixedVel ? "true" : "false",
                  unsigned(panel_.octave), RootName(panel_.brain.root), ScaleName(panel_.brain.scale),
                  ChordTypeName(panel_.brain.chord), panel_.playing ? "true" : "false",
                  panel_.rec ? "true" : "false", panel_.follow ? "true" : "false",
                  panel_.eraseHeld ? "true" : "false", panel_.noteRepeat ? "true" : "false",
                  int(panel_.repeatRate), int(panel_.stripMode), double(panel_.stripPos),
                  double(panel_.masterVolume), unsigned(panel_.transportFocus),
                  panel_.lockActive ? "true" : "false", panel_.eventsMode ? "true" : "false",
                  panel_.dupHeld ? "true" : "false", unsigned(panel_.activePat), unsigned(panel_.activeScene),
                  panel_.songChain ? "true" : "false",
                  unsigned(panel_.seqActiveMask), unsigned(panel_.seqLength),
                  unsigned(panel_.seqPage), unsigned(panel_.seqPages), panel_.automation ? "true" : "false",
                  panel_.macroAssign ? "true" : "false",
                  panel_.perform ? "true" : "false",
                  unsigned(panel_.throwHeld), double(panel_.throwAmount), unsigned(panel_.seqSelectedStep),
                  unsigned(panel_.seqStep));
    out += mid;
    AppendJsonEscaped(out, seqNote);
    out += "\",\"padLabels\":[";
    for (int i = 0; i < 16; ++i) {
        if (i > 0) out.push_back(',');
        char lbl[16];
        if (panel_.perform)
            std::snprintf(lbl, sizeof(lbl), "%s", ThrowName(panel_.throwPage * kThrowPads + i));
        else
            FormatPadLabel(panel_.padMode, i, int(panel_.octave), panel_.engine, panel_.brain, lbl, sizeof(lbl),
                           panel_.seqPage);
        out.push_back('"');
        AppendJsonEscaped(out, lbl);
        out.push_back('"');
    }
    // Two digits for each light: colour and level.
    const auto lights = [&out](const char* name, const Light* first, int count) {
        out += name;
        for (int i = 0; i < count; ++i) {
            out.push_back(char('0' + first[i].color));
            out.push_back(char('0' + first[i].level));
        }
    };
    lights("],\"lights\":{\"buttons\":\"", lights_.buttons, int(Button::Last) + 1);
    lights("\",\"pads\":\"", lights_.pads, 16);
    lights("\",\"strip\":\"", lights_.strip, kStripLights);
    out += "\"},\"keys\":[";
    for (int i = 0; i < kActionKeys; ++i) {
        out += i > 0 ? ",\"" : "\"";
        AppendJsonEscaped(out, panel_.keys[i].name);
        out.push_back('"');
    }
    out += "],\"encoders\":[";

    for (int i = 0; i < kNumEncoders; ++i) {
        const float v = std::isfinite(panel_.encoders[i]) ? panel_.encoders[i] : 0.0f;
        char num[32];
        std::snprintf(num, sizeof(num), i == 0 ? "%.4f" : ",%.4f", double(v));
        out += num;
    }

    out += "],\"paramNames\":[";
    for (int i = 0; i < kNumEncoders; ++i) {
        if (i > 0) out.push_back(',');
        out.push_back('"');
        AppendJsonEscaped(out, panel_.knobNames[i]);
        out.push_back('"');
    }

    const float load = std::isfinite(audioLoad_) ? audioLoad_ : 0.0f;
    const float kbps = std::isfinite(kbPerSec_) ? kbPerSec_ : 0.0f;
    char tail[128];
    std::snprintf(tail, sizeof(tail), "],\"audioLoad\":%.3f,\"kbPerSec\":%.1f,\"audioDesc\":\"",
                  double(load), double(kbps));
    out += tail;
    AppendJsonEscaped(out, audioDesc_.c_str());
    out += "\"}";
    return out;
}

}  // namespace monad
