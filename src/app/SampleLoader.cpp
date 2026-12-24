#include "app/SampleLoader.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>

namespace monad {

namespace fs = std::filesystem;

namespace {

char Lower(char c) { return c >= 'A' && c <= 'Z' ? char(c + 32) : c; }

bool IsWav(const std::string& name) {
    if (name.size() < 5 || name[0] == '.') return false;  // macOS leaves "._name.wav" files behind
    const char* end = name.c_str() + name.size() - 4;
    return end[0] == '.' && Lower(end[1]) == 'w' && Lower(end[2]) == 'a' && Lower(end[3]) == 'v';
}

bool LessIgnoringCase(const SampleFile& a, const SampleFile& b) {
    for (int i = 0; i < kMaxFileName; ++i) {
        const uint8_t x = uint8_t(Lower(a.name[i])), y = uint8_t(Lower(b.name[i]));
        if (x != y) return x < y;
        if (x == 0) break;
    }
    return std::strcmp(a.name, b.name) < 0;
}

}  // namespace

void SampleLoader::Start() {
    if (running_.exchange(true)) return;
    thread_ = std::thread([this] { Loop(); });
}

void SampleLoader::Stop() {
    running_ = false;
    if (thread_.joinable()) thread_.join();
    LoadResult result{};
    while (results_.Pop(result)) delete result.sample;
}

bool SampleLoader::RequestLoad(int track, uint32_t serial, const char* name, bool downmix) {
    Request request{false, downmix, uint8_t(track), serial, {}};
    std::strncpy(request.name, name, sizeof request.name - 1);
    return requests_.Push(request);
}

void SampleLoader::Loop() {
    if (setup_) setup_();
    Request request{};
    while (running_) {
        if (!requests_.Pop(request)) {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        } else if (request.list) {
            ListFolder();
        } else {
            Load(request);
        }
    }
}

void SampleLoader::ListFolder() {
    std::vector<SampleFile> found;
    std::error_code error;
    fs::directory_iterator it(fs::u8path(folder_), error);
    const bool folderFound = !error;
    for (; !error && it != fs::directory_iterator() && running_; it.increment(error)) {
        std::error_code ignored;
        const std::string name = it->path().filename().u8string();
        if (!IsWav(name) || name.size() >= size_t(kMaxFileName) || !it->is_regular_file(ignored)) continue;
        SampleFile file{};
        std::memcpy(file.name, name.c_str(), name.size());
        const uint64_t bytes = uint64_t(it->file_size(ignored));
        file.bytes = ignored ? 0u : uint32_t(std::min<uint64_t>(bytes, 0xFFFFFFFFu));
        found.push_back(file);
    }
    std::sort(found.begin(), found.end(), LessIgnoringCase);

    FileList& list = files_.Back();
    list.revision = ++revision_;
    list.folderFound = folderFound;
    list.count = int(std::min(found.size(), size_t(kMaxFiles)));
    std::copy(found.begin(), found.begin() + list.count, list.files);
    files_.Publish();
}

void SampleLoader::Load(const Request& request) {
    LoadResult result{request.track, request.serial, WavError::None, 0, nullptr};
    const fs::path path = fs::u8path(folder_) / fs::u8path(request.name);
    std::error_code error;
    const uint64_t size = uint64_t(fs::file_size(path, error));
    const int64_t modified = error ? 0 : int64_t(fs::last_write_time(path, error).time_since_epoch().count());

    known_.erase(std::remove_if(known_.begin(), known_.end(), [](const Known& k) { return k.sample.expired(); }),
                 known_.end());
    SamplePtr sample;
    for (const Known& k : known_)
        if (!error && k.name == request.name && k.downmix == request.downmix && k.size == size &&
            k.modified == modified)
            sample = k.sample.lock();

    if (!sample) {
        percent_.store(0, std::memory_order_relaxed);
        std::ifstream in(path, std::ios::binary);
        if (!in) {
            result.error = WavError::CannotOpen;
        } else {
            WavOptions options;
            options.downmix = request.downmix;
            options.name = request.name;
            options.keepGoing = &running_;
            options.percent = &percent_;
            options.bytesNeeded = &result.bytesNeeded;
            sample = ReadWav(in, pool_, options, result.error);
            if (sample && !error) known_.push_back({sample, request.name, request.downmix, size, modified});
        }
    }
    if (sample) result.sample = new SamplePtr(std::move(sample));
    while (!results_.Push(result)) {
        if (!running_) {
            delete result.sample;
            return;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
}

}  // namespace monad
