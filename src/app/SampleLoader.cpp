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
constexpr const char* kBundleSamples = "samples";
constexpr const char* kLastProject = ".last";  // holds the name of a project, hidden so that no list shows it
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
bool IsBundleName(const std::string& name) { return !name.empty() && name.back() == '/'; }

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
    while (PopVersions()) {}
    Request request{};
    while (requests_.Pop(request)) {
        if (request.kind == Kind::SaveProject) SaveProject(request);  // the user wants this one in any case
        if (request.kind == Kind::Bundle) delete request.text;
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
    return RequestText(Kind::SaveProject, name, std::move(text));
}

bool SampleLoader::RequestBundle(const char* name, std::string text) {
    return RequestText(Kind::Bundle, name, std::move(text));
}

std::unique_ptr<ProjectVersions> SampleLoader::PopVersions() {
    ProjectVersions* versions = nullptr;
    versionsRead_.Pop(versions);
    return std::unique_ptr<ProjectVersions>(versions);
}

bool SampleLoader::RequestText(Kind kind, const char* name, std::string text) {
    auto owned = std::make_unique<std::string>(std::move(text));
    Request request = Make(kind, name);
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
            case Kind::Bundle: MakeBundle(request); break;
            case Kind::LastProject: LoadLastProject(); break;
            case Kind::Versions: ReadVersions(request); break;
        }
    }
}

namespace {
// Those in `last` come after the others.
void PublishList(std::vector<SampleFile>& found, bool folderFound, uint32_t revision, Snapshot<FileList>& to,
                 std::vector<SampleFile> last = {}) {
    std::sort(found.begin(), found.end(), LessIgnoringCase);
    std::sort(last.begin(), last.end(), LessIgnoringCase);
    found.insert(found.end(), last.begin(), last.end());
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

// Calls use(name, folder) for every bundle, also for one without its project, until that returns false.
template <typename Use>
void ForEachBundle(const std::string& folder, const std::atomic<bool>& keepGoing, Use use) {
    std::error_code error;
    fs::directory_iterator it(fs::u8path(folder), fs::directory_options::skip_permission_denied, error);
    for (; !error && it != fs::directory_iterator() && keepGoing; it.increment(error)) {
        std::error_code ignored;
        const std::string name = it->path().filename().u8string();
        // Hidden ones are not finished, or about to be deleted.
        if (name[0] == '.' || !it->is_directory(ignored)) continue;
        if (!use(name, it->path())) return;
    }
}

fs::path ProjectIn(const fs::path& bundle, const std::string& name) {
    return bundle / fs::u8path(name + kProjectExtension);
}

bool ReadText(const fs::path& path, std::string& text) {
    std::ifstream in(path, std::ios::binary);
    char part[1024];
    while (in && text.size() <= kMaxProjectBytes && (in.read(part, sizeof part), in.gcount() > 0))
        text.append(part, size_t(in.gcount()));
    return !text.empty() || in.eof();
}

// n = 1 is the newest of the older versions.
fs::path VersionPath(const std::string& projects, const std::string& name, int n) {
    const std::string stem = name.substr(0, name.size() - std::strlen(kProjectExtension));
    return fs::u8path(projects) / ".history" / fs::u8path(stem + "." + std::to_string(n) + kProjectExtension);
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
    std::vector<SampleFile> bundles;
    ForEachBundle(bundleFolder_, running_, [&](const std::string& name, const fs::path& folder) {
        std::error_code error;
        if (name.size() + 1 >= size_t(kMaxFileName) || !fs::is_regular_file(ProjectIn(folder, name), error)) return true;
        SampleFile file{};
        std::memcpy(file.name, (name + "/").c_str(), name.size() + 1);
        uint64_t bytes = 0;
        ForEachFile(folder.u8string(), true, &running_, [&](const std::string&, const SampleFile& f) { bytes += f.bytes; });
        file.bytes = uint32_t(std::min<uint64_t>(bytes, 0xFFFFFFFFu));
        bundles.push_back(file);
        return true;
    });
    PublishList(projects, found, ++projectRevision_, projects_, std::move(bundles));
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

void SampleLoader::LoadProject(const Request& request, bool atStart) {
    ProjectResult result{false, LoadError::None, {}, nullptr, false, atStart};
    std::memcpy(result.name, request.name, sizeof result.name);
    fs::path path = fs::u8path(projectFolder_) / fs::u8path(request.name);
    if (IsBundleName(request.name)) {
        const std::string name(request.name, std::strlen(request.name) - 1);
        path = ProjectIn(fs::u8path(bundleFolder_) / fs::u8path(name), name);
    }
    std::string text;
    auto project = std::make_unique<ProjectData>();
    if (!ReadText(path, text))
        result.error = LoadError::CannotOpen;
    else
        result.error = ReadProject(text, *project);
    if (result.error == LoadError::None) result.project = project.get();
    if (Deliver(projectsDone_, result) && result.project) project.release();
    if (result.error == LoadError::None) RememberProject(result.name);  // last, because the card may be slow
}

void SampleLoader::LoadLastProject() {
    std::string name;
    ReadText(fs::u8path(projectFolder_) / kLastProject, name);
    while (!name.empty() && (name.back() == '\n' || name.back() == '\r')) name.pop_back();  // edited by hand
    const std::string plain = IsBundleName(name) ? name.substr(0, name.size() - 1) : name;
    if (name.size() >= size_t(kMaxFileName) || !IsPlainFileName(plain) || (!IsBundleName(name) && !IsProjectFile(name))) {
        Deliver(projectsDone_, ProjectResult{false, LoadError::None, {}, nullptr, false, true});
        return;
    }
    LoadProject(Make(Kind::LoadProject, name.c_str()), true);
}

// If this fails, the next start opens an older one or none. That is no reason to report an error now.
void SampleLoader::RememberProject(const std::string& name) {
    std::string last;
    if (ReadText(fs::u8path(projectFolder_) / kLastProject, last) && last == name) return;  // spares the card
    WriteWhole(projectFolder_, kLastProject, name);
}

void SampleLoader::ReadVersions(const Request& request) {
    auto versions = std::make_unique<ProjectVersions>();
    std::memcpy(versions->name, request.name, sizeof versions->name);
    const std::string name = request.name;
    for (int n = 0; n <= kProjectVersions; ++n) {
        ProjectVersions::Save& save = versions->saves[n];
        const fs::path path = n == 0 ? fs::u8path(projectFolder_) / fs::u8path(name) : VersionPath(projectFolder_, name, n);
        std::string text;
        std::error_code error;
        if (!IsProjectFile(name) || !fs::is_regular_file(path, error) || !ReadText(path, text)) continue;
        auto project = std::make_unique<ProjectData>();
        save.error = ReadProject(text, *project);
        if (save.error == LoadError::None) save.project = std::move(project);
    }
    if (Deliver(versionsRead_, versions.get())) versions.release();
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
    const auto path = [&](int n) { return VersionPath(projectFolder_, name, n); };
    std::error_code error;
    // Up to the first gap, which is there if the power failed in here.
    int last = 1;
    while (last < kProjectVersions && fs::exists(path(last), error)) ++last;
    for (int n = last; n > 1; --n) fs::rename(path(n - 1), path(n), error);
    WriteWhole(history, path(1).filename().u8string(), old);
}

void SampleLoader::SaveProject(const Request& request) {
    const std::unique_ptr<std::string> text(request.text);
    const std::string name = request.name[0] ? std::string(request.name) : NextProjectName();
    if (request.name[0]) KeepVersion(name, *text);
    const bool good = WriteWhole(projectFolder_, name, *text);
    if (good) RememberProject(name);

    ListProjects();
    ProjectResult result{true, good ? LoadError::None : LoadError::WriteFailed, {}, nullptr, false};
    std::snprintf(result.name, sizeof result.name, "%s", name.c_str());
    Deliver(projectsDone_, result);
}

namespace {
bool Matches(const fs::path& path, const FileCheck& check, const std::atomic<bool>& keepGoing) {
    std::error_code error;
    if (uint64_t(fs::file_size(path, error)) != check.bytes || error) return false;
    std::ifstream in(path, std::ios::binary);
    FileCheck found;
    return in && ChecksumBuf(*in.rdbuf()).Finish(&keepGoing, found) && found == check;
}
}  // namespace

// Looks for the file with this name and checksum everywhere below the sample folder, and then in the bundles,
// where it has the same path as in the project. That way a bundle plays without being copied, and a project
// saved from one keeps its names.
bool SampleLoader::FindMoved(const std::string& name, const FileCheck& check, Place& found) {
    bool done = false;
    const auto same = [](const char* a, const char* b) {
        while (*a && Lower(*a) == Lower(*b)) ++a, ++b;
        return *a == *b;
    };
    ForEachFile(folder_, true, &running_, [&](const std::string& other, const SampleFile& file) {
        if (done || file.bytes != check.bytes || other == name || !same(FileNameOf(other.c_str()), FileNameOf(name.c_str())))
            return;
        found = PlaceOf(other);
        done = Matches(fs::u8path(found.path), check, running_);
    });
    if (done) return true;
    ForEachBundle(bundleFolder_, running_, [&](const std::string&, const fs::path& folder) {
        const fs::path path = folder / kBundleSamples / fs::u8path(name);
        done = Matches(path, check, running_);
        if (done) found = {name, path.u8string()};
        return !done;
    });
    return done;
}

// Copies a file of a project into a bundle, and makes sure that it is the right one.
LoadError SampleLoader::CopyFile(const std::string& name, const FileCheck& check, const std::string& to) {
    if (!check.known) return LoadError::FileMissing;  // it was never loaded
    Place from = PlaceOf(name);
    if (!Matches(fs::u8path(from.path), check, running_) && !FindMoved(name, check, from))
        return running_ ? LoadError::FileMissing : LoadError::Cancelled;
    const fs::path path = fs::u8path(to);
    std::error_code error;
    fs::create_directories(path.parent_path(), error);
    std::ifstream in(fs::u8path(from.path), std::ios::binary);
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    std::vector<char> part(65536);
    uint64_t bytes = 0;
    uint32_t crc = 0;
    while (in && out && (in.read(part.data(), std::streamsize(part.size())), in.gcount() > 0)) {
        if (!running_) return LoadError::Cancelled;
        out.write(part.data(), in.gcount());
        crc = Crc32(crc, part.data(), size_t(in.gcount()));
        bytes += uint64_t(in.gcount());
    }
    out.close();
    if (out.fail()) return LoadError::WriteFailed;
    return bytes == check.bytes && crc == check.crc ? LoadError::None : LoadError::ReadFailed;
}

// Everything goes into a hidden folder first, which then gets its name. So a bundle in the list is complete.
LoadError SampleLoader::WriteBundle(const std::string& name, const std::string& text) {
    const auto project = std::make_unique<ProjectData>();
    const LoadError bad = ReadProject(text, *project);
    if (bad != LoadError::None) return bad;
    const std::string making = bundleFolder_ + "/." + name + ".new";
    const fs::path target = fs::u8path(bundleFolder_) / fs::u8path(name), unfinished = fs::u8path(making),
                   old = fs::u8path(bundleFolder_ + "/." + name + ".old");
    std::error_code error;
    if (!fs::exists(target, error)) fs::rename(old, target, error);  // the power failed between the two renames below
    fs::remove_all(unfinished, error);

    LoadError result = LoadError::None;
    for (int t = 0; t < kNumTracks && result == LoadError::None; ++t) {
        const ProjectTrack& track = project->tracks[t];
        if (track.file[0] == 0) continue;
        bool copied = false;
        for (int before = 0; before < t; ++before) {
            if (std::strcmp(project->tracks[before].file, track.file) != 0) continue;
            copied = true;
            // Two files of one name, because it was replaced in between. Only one of them can be in the bundle.
            if (project->tracks[before].check != track.check) result = LoadError::FileMissing;
        }
        if (!copied) result = CopyFile(track.file, track.check, making + "/" + kBundleSamples + "/" + track.file);
    }
    if (result == LoadError::None && !WriteWhole(making, name + kProjectExtension, text)) result = LoadError::WriteFailed;
    if (result == LoadError::None) {
        fs::remove_all(old, error);
        if (fs::exists(target, error)) fs::rename(target, old, error);
        error.clear();
        fs::rename(unfinished, target, error);
        if (error) {
            result = LoadError::WriteFailed;
            fs::rename(old, target, error);
        }
        if (flush_) flush_();
        if (result == LoadError::None) fs::remove_all(old, error);
    }
    if (result != LoadError::None) fs::remove_all(unfinished, error);
    return result;
}

void SampleLoader::MakeBundle(const Request& request) {
    const std::unique_ptr<std::string> text(request.text);
    const std::string file = request.name;
    const std::string name = IsProjectFile(file) ? file.substr(0, file.size() - std::strlen(kProjectExtension)) : file;
    ProjectResult result{false, WriteBundle(name, *text), {}, nullptr, true};
    ListProjects();
    std::snprintf(result.name, sizeof result.name, "%s/", name.c_str());
    Deliver(projectsDone_, result);
}

LoadedFile SampleLoader::Read(const Place& place, const Request& request, LoadResult& result) {
    const std::string& name = place.name;
    result.error = LoadError::None;
    result.bytesNeeded = 0;
    result.check = {};
    std::snprintf(result.name, sizeof result.name, "%s", name.c_str());
    const fs::path path = fs::u8path(place.path);
    std::error_code error;
    const uint64_t size = uint64_t(fs::file_size(path, error));
    const int64_t modified = error ? 0 : int64_t(fs::last_write_time(path, error).time_since_epoch().count());

    const auto gone = [](const Known& k) { return k.sample.expired() && k.font.expired(); };
    known_.erase(std::remove_if(known_.begin(), known_.end(), gone), known_.end());
    const bool font = IsSoundFontName(name);
    const bool downmix = request.downmix && !font;
    const bool preview = request.track == kPreviewTrack;
    for (const Known& k : known_) {
        if (error || k.path != place.path || k.downmix != downmix || k.size != size || k.modified != modified) continue;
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
    if (file && !error) known_.push_back({file.sample, file.font, place.path, downmix, size, modified, result.check});
    return file;
}

void SampleLoader::Load(const Request& request) {
    LoadResult result{};
    result.track = request.track;
    result.serial = request.serial;
    const FileCheck& wanted = request.check;
    LoadedFile file;
    Place place = PlaceOf(request.name);
    std::error_code error;
    const uint64_t size = uint64_t(fs::file_size(fs::u8path(place.path), error));
    const bool wrong = wanted.known && (error || size != wanted.bytes);  // no need to read it to know that
    if (wrong && !FindMoved(request.name, wanted, place)) place = PlaceOf(request.name);
    file = Read(place, request, result);
    const bool fits = result.error != LoadError::PoolFull && result.error != LoadError::Cancelled;
    if (wanted.known && !wrong && fits && result.check != wanted) {
        // Another file of the same size has taken its place.
        if (FindMoved(request.name, wanted, place)) {
            file = {};  // both together may not fit
            file = Read(place, request, result);
        }
    }
    result.changed = file && wanted.known && result.check != wanted;
    if (file) result.file = new LoadedFile(std::move(file));
    if (!Deliver(results_, result)) delete result.file;
}

}  // namespace monad
