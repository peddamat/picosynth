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

bool EndsWith(const std::string& name, const char* extension) {  // 4 lower-case characters
    if (name.size() < 5) return false;
    for (size_t i = 0; i < 4; ++i)
        if (Lower(name[name.size() - 4 + i]) != extension[i]) return false;
    return true;
}

bool IsSampleFile(const std::string& name) {
    if (!name.empty() && name[0] == '.') return false;  // macOS leaves "._name.wav" files behind
    return EndsWith(name, ".wav") || IsSoundFontName(name);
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

bool IsSoundFontName(const std::string& name) { return EndsWith(name, ".sf2"); }

LoadedFile ReadSampleFile(std::istream& in, SamplePool& pool, const LoadOptions& options, LoadError& error) {
    if (IsSoundFontName(options.name)) return {nullptr, ReadSoundFont(in, pool, options, error)};
    return {ReadWav(in, pool, options, error), nullptr};
}

void SampleLoader::Start() {
    if (running_.exchange(true)) return;
    thread_ = std::thread([this] { Loop(); });
}

void SampleLoader::Stop() {
    running_ = false;
    keepPreview_ = false;
    if (thread_.joinable()) thread_.join();
    LoadResult result{};
    while (results_.Pop(result)) delete result.file;
}

bool SampleLoader::RequestLoad(int track, uint32_t serial, const char* name, bool downmix) {
    Request request{false, downmix, uint8_t(track), serial, {}};
    std::strncpy(request.name, name, sizeof request.name - 1);
    return requests_.Push(request);
}

bool SampleLoader::RequestPreview(const char* name, bool downmix) {
    keepPreview_ = true;
    return RequestLoad(kPreviewTrack, 0, name, downmix);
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
        if (!IsSampleFile(name) || name.size() >= size_t(kMaxFileName) || !it->is_regular_file(ignored)) continue;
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
    LoadResult result{request.track, request.serial, LoadError::None, 0, nullptr};
    const fs::path path = fs::u8path(folder_) / fs::u8path(request.name);
    std::error_code error;
    const uint64_t size = uint64_t(fs::file_size(path, error));
    const int64_t modified = error ? 0 : int64_t(fs::last_write_time(path, error).time_since_epoch().count());

    const auto gone = [](const Known& k) { return k.sample.expired() && k.font.expired(); };
    known_.erase(std::remove_if(known_.begin(), known_.end(), gone), known_.end());
    const bool font = IsSoundFontName(request.name);
    const bool downmix = request.downmix && !font;
    const bool preview = request.track == kPreviewTrack;
    LoadedFile file;
    for (const Known& k : known_)
        if (!error && k.name == request.name && k.downmix == downmix && k.size == size &&
            k.modified == modified)
            file = {k.sample.lock(), k.font.lock()};

    if (!file) {
        if (!preview) percent_.store(0, std::memory_order_relaxed);
        std::ifstream in(path, std::ios::binary);
        if (!in) {
            result.error = LoadError::CannotOpen;
        } else {
            LoadOptions options;
            options.downmix = downmix;
            options.name = request.name;
            options.maxSeconds = preview ? kPreviewSeconds : 0;
            options.keepGoing = preview ? &keepPreview_ : &running_;
            options.percent = preview ? nullptr : &percent_;
            options.bytesNeeded = &result.bytesNeeded;
            file = ReadSampleFile(in, pool_, options, result.error);
            const bool whole = font || !preview;
            if (file && !error && whole) known_.push_back({file.sample, file.font, request.name, downmix, size, modified});
        }
    }
    if (file) result.file = new LoadedFile(std::move(file));
    while (!results_.Push(result)) {
        if (!running_) {
            delete result.file;
            return;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
}

}  // namespace monad
