#include "hal/linux/WebFiles.h"

#include <dirent.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "hal/linux/Http.h"
#include "hal/linux/WebFilesHtml.h"
#include "hal/linux/WebMk3.h"

namespace monad {

namespace {

constexpr size_t kMaxWaiting = 6;  // a browser opens no more to one address
constexpr int kIdleMs = 10000;     // a connection without any progress
constexpr int kMaxListed = 4000, kMaxDepth = 6;
constexpr char kUnfinished[] = ".tmp";  // an upload is ".name.wav.tmp" until it is whole
constexpr uint64_t kSpare = 2u << 20;  // left on the card, for projects

const char* const kFolderNames[] = {"SAMPLES", "PROJECTS", "BUNDLES"};

const std::string& FolderOf(const WebFolders& f, int i) { return i == 0 ? f.samples : i == 1 ? f.projects : f.bundles; }

bool Decode(const std::string& encoded, std::string& out) {
    out.clear();
    for (size_t i = 0; i < encoded.size(); ++i) {
        if (encoded[i] != '%') {
            out += encoded[i];
            continue;
        }
        int value = 0;
        for (int n = 0; n < 2; ++n) {
            const char c = ++i < encoded.size() ? encoded[i] : 0;
            const int digit = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
            if (digit < 0) return false;
            value = value * 16 + digit;
        }
        out += char(value);
    }
    return true;
}

bool EndsWith(const std::string& text, const char* end) {
    const size_t n = std::strlen(end);
    return text.size() > n && ::strcasecmp(text.c_str() + text.size() - n, end) == 0;
}

// One step of a path. The same signs are not allowed in the names of projects, because the card may go into a PC.
bool GoodName(const std::string& name) {
    if (name.empty() || name.size() > 200 || name[0] == '.' || name.back() == '.' || name.back() == ' ') return false;
    for (const char c : name)
        if (uint8_t(c) < 32 || c == 127 || std::strchr("<>:\"/\\|?*", c)) return false;
    return true;
}

// Splits "SAMPLES/a/b.wav". False if anything in it is not allowed.
bool Split(const std::string& encoded, int& folder, std::string& below) {
    std::string path;
    if (!Decode(encoded, path)) return false;
    const size_t slash = path.find('/');
    if (slash == std::string::npos) return false;
    folder = -1;
    for (int i = 0; i < 3; ++i)
        if (path.compare(0, slash, kFolderNames[i]) == 0) folder = i;
    below = path.substr(slash + 1);
    if (folder < 0 || std::count(below.begin(), below.end(), '/') > kMaxDepth) return false;
    for (size_t start = 0;;) {
        const size_t end = below.find('/', start);
        if (!GoodName(below.substr(start, end == std::string::npos ? end : end - start))) return false;
        if (end == std::string::npos) return true;
        start = end + 1;
    }
}

bool Allowed(int folder, const std::string& name) {
    if (EndsWith(name, ".monad")) return folder != 0;
    return folder != 1 && (EndsWith(name, ".wav") || EndsWith(name, ".sf2") || EndsWith(name, ".syx"));
}

// Links could lead anywhere, so none is followed.
bool IsPlain(const std::string& path, mode_t type, struct stat* got = nullptr) {
    struct stat s {};
    if (::lstat(path.c_str(), &s) != 0 || (s.st_mode & S_IFMT) != type) return false;
    if (got) *got = s;
    return true;
}

// All folders on the way down to a file have to be real ones. create: makes those that are missing.
bool WayIsClear(const std::string& root, const std::string& path, bool create) {
    for (size_t slash = path.find('/', root.size() + 1); slash != std::string::npos; slash = path.find('/', slash + 1)) {
        const std::string folder = path.substr(0, slash);
        if (IsPlain(folder, S_IFDIR)) continue;
        if (!create || ::mkdir(folder.c_str(), 0755) != 0) return false;
    }
    return true;
}

struct Listed {
    std::string text;
    int count = 0;
    bool all = true;
};

void ListFolder(const std::string& path, const std::string& shown, int folder, int depth, Listed& out) {
    DIR* dir = ::opendir(path.c_str());
    if (!dir) return;
    std::vector<std::string> names;
    std::vector<std::string> cutOff;
    while (const dirent* e = ::readdir(dir)) {
        const std::string name = e->d_name;
        if (name[0] != '.')
            names.push_back(name);
        else if (EndsWith(name, kUnfinished) &&
                 Allowed(folder, name.substr(1, name.size() - sizeof kUnfinished)))
            cutOff.push_back(path + "/" + name);
    }
    ::closedir(dir);
    // The power failed during an upload. One that still runs cannot be among them, because this thread does both.
    for (const std::string& name : cutOff)
        if (IsPlain(name, S_IFREG)) ::unlink(name.c_str());
    std::sort(names.begin(), names.end());
    for (const std::string& name : names) {
        const std::string full = path + "/" + name;
        struct stat s {};
        if (IsPlain(full, S_IFDIR)) {
            if (depth < kMaxDepth) ListFolder(full, shown + name + "/", folder, depth + 1, out);
        } else if (Allowed(folder, name) && GoodName(name) && IsPlain(full, S_IFREG, &s)) {
            if (out.count == kMaxListed) {
                out.all = false;
                return;
            }
            out.text += out.count++ ? ",[\"" : "[\"";
            AppendJsonEscaped(out.text, (shown + name).c_str());
            out.text += "\"," + std::to_string(int64_t(s.st_size)) + "]";
        }
    }
}

uint64_t FreeBytes(const std::string& path) {
    struct statvfs v {};
    return ::statvfs(path.c_str(), &v) == 0 ? uint64_t(v.f_bavail) * v.f_frsize : 0;
}

}  // namespace

std::string WebFilePath(const WebFolders& folders, const std::string& encoded) {
    int folder = 0;
    std::string below;
    if (!Split(encoded, folder, below) || FolderOf(folders, folder).empty()) return {};
    return FolderOf(folders, folder) + "/" + below;
}

bool WebFileAllowed(const std::string& encoded) {
    int folder = 0;
    std::string below;
    return Split(encoded, folder, below) && Allowed(folder, below);
}

bool WebFiles::Start(const WebFolders& folders) {
    Stop();
    folders_ = folders;
    running_.store(true);
    pthread_attr_t attr;
    ::pthread_attr_init(&attr);
    ::pthread_attr_setstacksize(&attr, 256 * 1024);
    started_ = ::pthread_create(&thread_, &attr, &WebFiles::ThreadEntry, this) == 0;
    ::pthread_attr_destroy(&attr);
    if (!started_) running_.store(false);
    return started_;
}

void WebFiles::Stop() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        running_.store(false);
    }
    ready_.notify_all();
    if (started_) ::pthread_join(thread_, nullptr);
    started_ = false;
    for (const Connection& c : waiting_) ::close(c.fd);
    waiting_.clear();
}

void WebFiles::Take(int fd, std::string request, std::vector<uint8_t> body) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (running_.load() && waiting_.size() < kMaxWaiting) {
            waiting_.push_back({fd, std::move(request), std::move(body)});
            fd = -1;
        }
    }
    if (fd >= 0)
        ::close(fd);
    else
        ready_.notify_one();
}

void* WebFiles::ThreadEntry(void* arg) {
    ::setpriority(PRIO_PROCESS, 0, 10);  // on Linux only this thread
    static_cast<WebFiles*>(arg)->Run();
    return nullptr;
}

void WebFiles::Run() {
    while (running_.load()) {
        Connection c;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            ready_.wait(lock, [this] { return !waiting_.empty() || !running_.load(); });
            if (!running_.load()) return;
            c = std::move(waiting_.front());
            waiting_.pop_front();
        }
        Serve(c);
        ::shutdown(c.fd, SHUT_WR);
        // Closing with something unread would throw away the answer before the browser has it.
        char rest[4096];
        const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(2);
        pollfd p{c.fd, POLLIN, 0};
        while (running_.load() && std::chrono::steady_clock::now() < until && ::poll(&p, 1, 100) >= 0) {
            if (!p.revents) continue;
            const ssize_t n = ::recv(c.fd, rest, sizeof rest, 0);
            if (n == 0 || (n < 0 && errno != EAGAIN && errno != EINTR)) break;
        }
        ::close(c.fd);
    }
}

bool WebFiles::Wait(int fd, short events) {
    for (int ms = 0; ms < kIdleMs && running_.load(); ms += 100) {
        pollfd p{fd, events, 0};
        const int n = ::poll(&p, 1, 100);
        if (n > 0) return (p.revents & (events | POLLHUP)) != 0;
        if (n < 0 && errno != EINTR) return false;
    }
    return false;
}

bool WebFiles::SendAll(int fd, const char* data, size_t size) {
    while (size > 0) {
        const ssize_t n = ::send(fd, data, size, MSG_NOSIGNAL);
        if (n > 0) {
            data += n;
            size -= size_t(n);
        } else if (n < 0 && errno == EAGAIN) {
            if (!Wait(fd, POLLOUT)) return false;
        } else if (n == 0 || errno != EINTR) {
            return false;
        }
    }
    return true;
}

void WebFiles::Answer(int fd, const char* status, const std::string& body, const char* type) {
    const std::string text = PlainAnswer(status, body, type);
    SendAll(fd, text.data(), text.size());
}

void WebFiles::Serve(Connection& c) {
    const std::string& r = c.request;
    const size_t s1 = r.find(' '), s2 = r.find(' ', s1 + 1);
    const std::string method = r.substr(0, s1);
    std::string path = r.substr(s1 + 1, s2 - s1 - 1), query;
    if (const size_t q = path.find('?'); q != std::string::npos) {
        query = path.substr(q + 1);
        path.resize(q);
    }
    const std::string origin = HeaderOf(r, "Origin");
    if (!origin.empty() && !OwnOrigin(origin, HeaderOf(r, "Host"))) return Answer(c.fd, "403 Forbidden", "Not from this page.");

    if (method == "GET" && path == "/files") return Answer(c.fd, "200 OK", kWebFilesHtml, "text/html; charset=utf-8");
    if (folders_.onCard && !folders_.onCard(folders_.projects)) return Answer(c.fd, "503 Service Unavailable", "There is no card.");
    if (method == "GET" && path == "/files/list") return SendList(c.fd);

    static constexpr char kCard[] = "/files/card/";
    const bool named = path.compare(0, sizeof kCard - 1, kCard) == 0;
    const std::string encoded = named ? path.substr(sizeof kCard - 1) : std::string();
    const std::string file = WebFilePath(folders_, encoded);
    if (!named || file.empty()) return Answer(c.fd, "404 Not Found", "There is no such file.");
    if (!WebFileAllowed(encoded))
        return Answer(c.fd, "415 Unsupported Media Type", "SAMPLES takes .wav, .sf2 and .syx, PROJECTS takes .monad, BUNDLES both.");
    int folder = 0;
    std::string below;
    Split(encoded, folder, below);
    const std::string& root = FolderOf(folders_, folder);
    if (method == "PUT") {
        ::mkdir(root.c_str(), 0755);
        if (!WayIsClear(root, file, true)) return Answer(c.fd, "409 Conflict", "The folder cannot be made.");
        return Receive(c, file, query == "replace=1");
    }
    if (method != "GET") return Answer(c.fd, "405 Method Not Allowed", "");
    if (!WayIsClear(root, file, false)) return Answer(c.fd, "404 Not Found", "There is no such file.");
    SendFile(c.fd, file);
}

void WebFiles::SendList(int fd) {
    std::string text = "{";
    bool all = true;
    for (int i = 0; i < 3; ++i) {
        Listed listed;
        ListFolder(FolderOf(folders_, i), "", i, 0, listed);
        text += std::string("\"") + kFolderNames[i] + "\":[" + listed.text + "],";
        all = all && listed.all;
    }
    const uint64_t free = FreeBytes(folders_.projects.empty() ? "/" : folders_.projects.substr(0, folders_.projects.rfind('/')));
    text += "\"free\":" + std::to_string(free) + ",\"all\":" + (all ? "true" : "false") + "}";
    Answer(fd, "200 OK", text, "application/json");
}

void WebFiles::SendFile(int fd, const std::string& path) {
    const int in = ::open(path.c_str(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
    struct stat s {};
    if (in < 0 || ::fstat(in, &s) != 0 || !S_ISREG(s.st_mode)) {
        if (in >= 0) ::close(in);
        return Answer(fd, "404 Not Found", "There is no such file.");
    }
    // Never as something the browser would show, because a file could then act in the name of our page.
    const std::string head =
        "HTTP/1.1 200 OK\r\nContent-Type: application/octet-stream\r\nX-Content-Type-Options: nosniff\r\n"
        "Content-Disposition: attachment\r\nCache-Control: no-store\r\nConnection: close\r\nContent-Length: " +
        std::to_string(int64_t(s.st_size)) + "\r\n\r\n";
    std::vector<char> block(64 * 1024);
    int64_t left = s.st_size;
    bool good = SendAll(fd, head.data(), head.size());
    while (good && left > 0) {
        const ssize_t n = ::read(in, block.data(), size_t(std::min<int64_t>(left, int64_t(block.size()))));
        if (n <= 0) break;  // the browser sees that something is missing
        good = SendAll(fd, block.data(), size_t(n));
        left -= n;
    }
    ::close(in);
}

void WebFiles::Receive(Connection& c, const std::string& path, bool replace) {
    const std::string length = HeaderOf(c.request, "Content-Length");
    char* end = nullptr;
    errno = 0;
    const unsigned long long size = std::strtoull(length.c_str(), &end, 10);
    if (length.empty() || length[0] < '0' || length[0] > '9' || *end || errno) return Answer(c.fd, "411 Length Required", "");
    struct stat old {};
    const bool exists = ::lstat(path.c_str(), &old) == 0;
    if (exists && (!replace || !S_ISREG(old.st_mode))) return Answer(c.fd, "409 Conflict", "There is a file of this name.");
    const size_t slash = path.rfind('/');
    const std::string folder = path.substr(0, slash), unfinished = folder + "/." + path.substr(slash + 1) + kUnfinished;
    if (size > UINT32_MAX || size + kSpare > FreeBytes(folder)) return Answer(c.fd, "507 Insufficient Storage", "It does not fit on the card.");
    if (::strcasecmp(HeaderOf(c.request, "Expect").c_str(), "100-continue") == 0) {
        static constexpr char kGoOn[] = "HTTP/1.1 100 Continue\r\n\r\n";
        SendAll(c.fd, kGoOn, sizeof kGoOn - 1);
    }

    const int out = ::open(unfinished.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC, 0644);
    if (out < 0) return Answer(c.fd, "507 Insufficient Storage", "The card cannot be written.");
    std::vector<uint8_t> block(64 * 1024);
    unsigned long long got = 0;
    bool written = true, whole = true;
    const auto write = [&](const uint8_t* data, size_t n) {
        n = size_t(std::min<unsigned long long>(n, size - got));
        got += n;
        while (n > 0) {
            const ssize_t w = ::write(out, data, n);
            if (w < 0 && errno == EINTR) continue;
            if (w <= 0) return false;
            data += w;
            n -= size_t(w);
        }
        return true;
    };
    written = write(c.body.data(), c.body.size());
    while (written && whole && got < size) {
        const ssize_t n = ::recv(c.fd, block.data(), block.size(), 0);
        if (n > 0)
            written = write(block.data(), size_t(n));
        else if (n == 0 || (errno != EAGAIN && errno != EINTR))
            whole = false;
        else if (errno == EAGAIN)
            whole = Wait(c.fd, POLLIN);
    }
    written = ::fsync(out) == 0 && written;
    written = ::close(out) == 0 && written;
    if (written && whole && ::rename(unfinished.c_str(), path.c_str()) == 0) {
        const int dir = ::open(folder.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
        if (dir >= 0) {
            ::fsync(dir);
            ::close(dir);
        }
        return Answer(c.fd, exists ? "200 OK" : "201 Created", "");
    }
    ::unlink(unfinished.c_str());
    Answer(c.fd, "507 Insufficient Storage", whole ? "The card cannot be written." : "It was cut off.");
}

}  // namespace monad
