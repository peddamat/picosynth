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

LoadedFile ReadSampleFile(std::istream& in, SamplePool& pool, const LoadOptions& options, LoadError& error,
                          FileCheck& check) {
    ChecksumBuf buffer(*in.rdbuf());
    std::istream checked(&buffer);
    LoadedFile file = ReadSampleFile(checked, pool, options, error);
    if (!file || buffer.Finish(options.keepGoing, check)) return file;
    error = LoadError::Cancelled;
    return {};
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

bool SampleLoader::RequestLoad(int track, uint32_t serial, const char* name, bool downmix, const FileCheck& check) {
    Request request = Make(Kind::Load, name);
    request.check = check;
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

// Calls add(name, file) for every plain file, also in subfolders if deep is set. Returns false if there is no
// such folder.
template <typename Add>
bool ForEachFile(const std::string& folder, bool deep, const std::atomic<bool>* keepGoing, Add add) {
    std::error_code error;
    const fs::path top = fs::u8path(folder);
    fs::recursive_directory_iterator it(top, fs::directory_options::skip_permission_denied, error);
    const bool folderFound = !error;
    for (; !error && it != fs::recursive_directory_iterator() && (!keepGoing || *keepGoing); it.increment(error)) {
        std::error_code ignored;
        // macOS leaves "._name.wav" files behind
        const bool hidden = it->path().filename().u8string()[0] == '.';
        if (!deep || hidden) it.disable_recursion_pending();
        if (hidden || !it->is_regular_file(ignored)) continue;
        const std::string name = it->path().lexically_relative(top).generic_u8string();
        if (!IsPathBelow(name)) continue;
        SampleFile file{};
        std::memcpy(file.name, name.c_str(), name.size());
        const uint64_t bytes = uint64_t(it->file_size(ignored));
        file.bytes = ignored ? 0u : uint32_t(std::min<uint64_t>(bytes, 0xFFFFFFFFu));
        add(name, file);
    }
    return folderFound;
}

bool ReadText(const fs::path& path, std::string& text) {
    std::ifstream in(path, std::ios::binary);
    char part[1024];
    while (in && text.size() <= kMaxProjectBytes && (in.read(part, sizeof part), in.gcount() > 0))
        text.append(part, size_t(in.gcount()));
    return !text.empty() || in.eof();
}
}  // namespace

void SampleLoader::ListFolder() {
    std::vector<SampleFile> samples, banks;
    const bool found = ForEachFile(folder_, true, &running_, [&](const std::string& name, const SampleFile& file) {
        if (IsSampleFile(name)) samples.push_back(file);
        if (IsBankFile(name)) banks.push_back(file);
    });
    ++revision_;
    PublishList(banks, found, revision_, banks_);
    PublishList(samples, found, revision_, files_);
}

void SampleLoader::ListProjects() {
    std::vector<SampleFile> projects;
    const bool found = ForEachFile(projectFolder_, false, &running_, [&](const std::string& name, const SampleFile& file) {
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
    std::string text;
    auto project = std::make_unique<ProjectData>();
    if (!ReadText(fs::u8path(projectFolder_) / fs::u8path(request.name), text))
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
    ForEachFile(projectFolder_, false, nullptr, [&](const std::string& name, const SampleFile&) {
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
// out in between, the old file is still whole.
bool SampleLoader::WriteWhole(const std::string& folder, const std::string& name, const std::string& text) {
    const fs::path path = fs::u8path(folder) / fs::u8path(name), unfinished = fs::u8path(folder) / fs::u8path(name + ".tmp");
    std::error_code error;
    fs::create_directories(fs::u8path(folder), error);
    std::ofstream out(unfinished, std::ios::binary | std::ios::trunc);
    out.write(text.data(), std::streamsize(text.size()));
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
    return good;
}

// Copies the project that is about to be replaced into .history, as number 1 of 5. It is a copy, so that there
// is a project under its own name at any time. A failure here must not stop the save itself.
void SampleLoader::KeepVersion(const std::string& name, const std::string& next) {
    std::string old;
    if (!ReadText(fs::u8path(projectFolder_) / fs::u8path(name), old) || old.empty()) return;
    if (old == next || old.size() > kMaxProjectBytes) return;  // saving twice must not push out an older version
    const std::string history = projectFolder_ + "/.history";
    const std::string stem = name.substr(0, name.size() - std::strlen(kProjectExtension));
    const auto file = [&](int n) { return stem + "." + std::to_string(n) + kProjectExtension; };
    const auto path = [&](int n) { return fs::u8path(history) / fs::u8path(file(n)); };
    std::error_code error;
    // Up to the first gap, which is there if the power failed in here.
    int last = 1;
    while (last < kProjectVersions && fs::exists(path(last), error)) ++last;
    for (int n = last; n > 1; --n) fs::rename(path(n - 1), path(n), error);
    WriteWhole(history, file(1), old);
}

void SampleLoader::SaveProject(const Request& request) {
    const std::unique_ptr<std::string> text(request.text);
    const std::string name = request.name[0] ? std::string(request.name) : NextProjectName();
    if (request.name[0]) KeepVersion(name, *text);
    const bool good = WriteWhole(projectFolder_, name, *text);

    ListProjects();
    ProjectResult result{true, good ? LoadError::None : LoadError::WriteFailed, {}, nullptr};
    std::snprintf(result.name, sizeof result.name, "%s", name.c_str());
    Deliver(projectsDone_, result);
}

// The file with the name and checksum that the request asks for, wherever it is now. Empty if there is none.
std::string SampleLoader::FindMoved(const Request& request) {
    std::string found;
    const auto same = [](const char* a, const char* b) {
        while (*a && Lower(*a) == Lower(*b)) ++a, ++b;
        return *a == *b;
    };
    ForEachFile(folder_, true, &running_, [&](const std::string& name, const SampleFile& file) {
        if (!found.empty() || file.bytes != request.check.bytes || name == request.name ||
            !same(FileNameOf(name.c_str()), FileNameOf(request.name)))
            return;
        std::ifstream in(fs::u8path(folder_) / fs::u8path(name), std::ios::binary);
        FileCheck check;
        if (in && ChecksumBuf(*in.rdbuf()).Finish(&running_, check) && check == request.check) found = name;
    });
    return found;
}

LoadedFile SampleLoader::Read(const std::string& name, const Request& request, LoadResult& result) {
    result.error = LoadError::None;
    result.bytesNeeded = 0;
    result.check = {};
    std::snprintf(result.name, sizeof result.name, "%s", name.c_str());
    const fs::path path = fs::u8path(folder_) / fs::u8path(name);
    std::error_code error;
    const uint64_t size = uint64_t(fs::file_size(path, error));
    const int64_t modified = error ? 0 : int64_t(fs::last_write_time(path, error).time_since_epoch().count());

    const auto gone = [](const Known& k) { return k.sample.expired() && k.font.expired(); };
    known_.erase(std::remove_if(known_.begin(), known_.end(), gone), known_.end());
    const bool font = IsSoundFontName(name);
    const bool downmix = request.downmix && !font;
    const bool preview = request.track == kPreviewTrack;
    for (const Known& k : known_) {
        if (error || k.name != name || k.downmix != downmix || k.size != size || k.modified != modified) continue;
        LoadedFile file{k.sample.lock(), k.font.lock()};
        if (!file) continue;
        result.check = k.check;
        return file;
    }

    if (!preview) percent_.store(0, std::memory_order_relaxed);
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        result.error = LoadError::CannotOpen;
        return {};
    }
    LoadOptions options;
    options.downmix = downmix;
    options.name = FileNameOf(name.c_str());
    options.maxSeconds = preview ? kPreviewSeconds : 0;
    options.keepGoing = preview ? &keepPreview_ : &running_;
    options.percent = preview ? nullptr : &percent_;
    options.bytesNeeded = &result.bytesNeeded;
    if (preview && !font) return ReadSampleFile(in, pool_, options, result.error);
    LoadedFile file = ReadSampleFile(in, pool_, options, result.error, result.check);
    if (file && !error) known_.push_back({file.sample, file.font, name, downmix, size, modified, result.check});
    return file;
}

void SampleLoader::Load(const Request& request) {
    LoadResult result{};
    result.track = request.track;
    result.serial = request.serial;
    const FileCheck& wanted = request.check;
    LoadedFile file;
    std::string moved;
    std::error_code error;
    const uint64_t size = uint64_t(fs::file_size(fs::u8path(folder_) / fs::u8path(request.name), error));
    const bool wrong = wanted.known && (error || size != wanted.bytes);  // no need to read it to know that
    if (wrong) moved = FindMoved(request);
    file = Read(moved.empty() ? request.name : moved, request, result);
    const bool fits = result.error != LoadError::PoolFull && result.error != LoadError::Cancelled;
    if (wanted.known && !wrong && fits && result.check != wanted) {
        // Another file of the same size has taken its place.
        moved = FindMoved(request);
        if (!moved.empty()) {
            file = {};  // both together may not fit
            file = Read(moved, request, result);
        }
    }
    result.changed = file && wanted.known && result.check != wanted;
    if (file) result.file = new LoadedFile(std::move(file));
    if (!Deliver(results_, result)) delete result.file;
}

}  // namespace monad
