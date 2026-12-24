#include "app/SampleLoader.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>

namespace monad {

namespace fs = std::filesystem;

namespace {
constexpr const char* kProjectExtension = ".monad";
constexpr const char* kProjectName = "PROJECT_";  // and a number
constexpr size_t kMaxProjectBytes = 1 << 20;

char Lower(char c) { return c >= 'A' && c <= 'Z' ? char(c + 32) : c; }

bool EndsWith(const std::string& name, const std::string& extension) {  // extension in lower case
    if (name.size() <= extension.size()) return false;
    for (size_t i = 0; i < extension.size(); ++i)
        if (Lower(name[name.size() - extension.size() + i]) != extension[i]) return false;
    return true;
}

bool IsSampleFile(const std::string& name) { return EndsWith(name, ".wav") || IsSoundFontName(name); }
bool IsBankFile(const std::string& name) { return EndsWith(name, ".syx"); }
bool IsProjectFile(const std::string& name) { return EndsWith(name, kProjectExtension); }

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
    BankResult bank{};
    while (banksRead_.Pop(bank)) delete bank.bank;
    ProjectResult project{};
    while (projectsDone_.Pop(project)) delete project.project;
    Request request{};
    while (requests_.Pop(request)) {
        if (request.kind == Kind::SaveProject) SaveProject(request);  // the user wants this one in any case
    }
}

bool SampleLoader::RequestLoad(int track, uint32_t serial, const char* name, bool downmix) {
    Request request = Make(Kind::Load, name);
    request.downmix = downmix;
    request.track = uint8_t(track);
    request.serial = serial;
    return requests_.Push(request);
}

SampleLoader::Request SampleLoader::Make(Kind kind, const char* name) {
    Request request{};
    request.kind = kind;
    std::strncpy(request.name, name, sizeof request.name - 1);
    return request;
}

bool SampleLoader::RequestSaveProject(const char* name, std::string text) {
    auto owned = std::make_unique<std::string>(std::move(text));
    Request request = Make(Kind::SaveProject, name);
    request.text = owned.get();
    if (!requests_.Push(request)) return false;
    owned.release();
    return true;
}

template <typename Ring, typename Result>
bool SampleLoader::Deliver(Ring& ring, const Result& result) {
    while (!ring.Push(result)) {
        if (!running_) return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return true;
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
            continue;
        }
        switch (request.kind) {
            case Kind::List: ListFolder(); break;
            case Kind::Load: Load(request); break;
            case Kind::Bank: ReadBank(request); break;
            case Kind::ListProjects: ListProjects(); break;
            case Kind::LoadProject: LoadProject(request); break;
            case Kind::SaveProject: SaveProject(request); break;
        }
    }
}

namespace {
void PublishList(std::vector<SampleFile>& found, bool folderFound, uint32_t revision, Snapshot<FileList>& to) {
    std::sort(found.begin(), found.end(), LessIgnoringCase);
    FileList& list = to.Back();
    list.revision = revision;
    list.folderFound = folderFound;
    list.count = int(std::min(found.size(), size_t(kMaxFiles)));
    std::copy(found.begin(), found.begin() + list.count, list.files);
    to.Publish();
}

// Calls add(name, file) for every plain file. Returns false if there is no such folder.
template <typename Add>
bool ForEachFile(const std::string& folder, const std::atomic<bool>* keepGoing, Add add) {
    std::error_code error;
    fs::directory_iterator it(fs::u8path(folder), error);
    const bool folderFound = !error;
    for (; !error && it != fs::directory_iterator() && (!keepGoing || *keepGoing); it.increment(error)) {
        std::error_code ignored;
        const std::string name = it->path().filename().u8string();
        // macOS leaves "._name.wav" files behind
        if (name[0] == '.' || !IsPlainFileName(name) || !it->is_regular_file(ignored)) continue;
        SampleFile file{};
        std::memcpy(file.name, name.c_str(), name.size());
        const uint64_t bytes = uint64_t(it->file_size(ignored));
        file.bytes = ignored ? 0u : uint32_t(std::min<uint64_t>(bytes, 0xFFFFFFFFu));
        add(name, file);
    }
    return folderFound;
}
}  // namespace

void SampleLoader::ListFolder() {
    std::vector<SampleFile> samples, banks;
    const bool found = ForEachFile(folder_, &running_, [&](const std::string& name, const SampleFile& file) {
        if (IsSampleFile(name)) samples.push_back(file);
        if (IsBankFile(name)) banks.push_back(file);
    });
    ++revision_;
    PublishList(banks, found, revision_, banks_);
    PublishList(samples, found, revision_, files_);
}

void SampleLoader::ListProjects() {
    std::vector<SampleFile> projects;
    const bool found = ForEachFile(projectFolder_, &running_, [&](const std::string& name, const SampleFile& file) {
        if (IsProjectFile(name)) projects.push_back(file);
    });
    PublishList(projects, found, ++projectRevision_, projects_);
}

void SampleLoader::ReadBank(const Request& request) {
    BankResult result{LoadError::None, nullptr};
    std::ifstream in(fs::u8path(folder_) / fs::u8path(request.name), std::ios::binary);
    auto bank = std::make_unique<Dx7Bank>();
    if (!in)
        result.error = LoadError::CannotOpen;
    else if (!ReadDx7Bank(in, *bank))
        result.error = LoadError::NotDx7Bank;
    else
        result.bank = bank.get();
    if (Deliver(banksRead_, result) && result.bank) bank.release();
}

void SampleLoader::LoadProject(const Request& request) {
    ProjectResult result{false, LoadError::None, {}, nullptr};
    std::memcpy(result.name, request.name, sizeof result.name);
    std::ifstream in(fs::u8path(projectFolder_) / fs::u8path(request.name), std::ios::binary);
    std::string text;
    char part[1024];
    while (in && text.size() <= kMaxProjectBytes && (in.read(part, sizeof part), in.gcount() > 0))
        text.append(part, size_t(in.gcount()));
    auto project = std::make_unique<ProjectData>();
    if (text.empty() && !in.eof())
        result.error = LoadError::CannotOpen;
    else
        result.error = ReadProject(text, *project);
    if (result.error == LoadError::None) result.project = project.get();
    if (Deliver(projectsDone_, result) && result.project) project.release();
}

std::string SampleLoader::NextProjectName() const {
    long highest = 0;
    const std::string prefix = kProjectName;
    // To the end even while the program stops, or this would take the name of an old project.
    ForEachFile(projectFolder_, nullptr, [&](const std::string& name, const SampleFile&) {
        if (!IsProjectFile(name) || name.size() <= prefix.size()) return;
        for (size_t i = 0; i < prefix.size(); ++i)
            if (Lower(name[i]) != Lower(prefix[i])) return;
        const long number = std::strtol(name.c_str() + prefix.size(), nullptr, 10);
        if (number < 1000000) highest = std::max(highest, number);
    });
    for (;;) {
        char name[64];
        std::snprintf(name, sizeof name, "%s%03ld%s", kProjectName, ++highest, kProjectExtension);
        std::error_code error;
        if (!fs::exists(fs::u8path(projectFolder_) / name, error)) return name;
    }
}

// Writes a new file next to the old one and then renames it. If the power fails or the card is pulled
// out in between, the old project is still whole.
void SampleLoader::SaveProject(const Request& request) {
    const std::unique_ptr<std::string> text(request.text);
    std::error_code error;
    const fs::path folder = fs::u8path(projectFolder_);
    fs::create_directories(folder, error);
    const std::string name = request.name[0] ? std::string(request.name) : NextProjectName();
    const fs::path path = folder / fs::u8path(name), unfinished = folder / fs::u8path(name + ".tmp");
    std::ofstream out(unfinished, std::ios::binary | std::ios::trunc);
    out.write(text->data(), std::streamsize(text->size()));
    out.close();
    bool good = !out.fail();
    if (good) {
        if (flush_) flush_();
        error.clear();
        fs::rename(unfinished, path, error);
        good = !error;
        if (flush_) flush_();
    }
    if (!good) fs::remove(unfinished, error);

    ListProjects();
    ProjectResult result{true, good ? LoadError::None : LoadError::WriteFailed, {}, nullptr};
    std::snprintf(result.name, sizeof result.name, "%s", name.c_str());
    Deliver(projectsDone_, result);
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
    if (!Deliver(results_, result)) delete result.file;
}

}  // namespace monad
