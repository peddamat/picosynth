#include "app/SampleLoader.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>

#include "ui/NameEdit.h"

namespace monad {

namespace fs = std::filesystem;

namespace {
constexpr const char* kProjectExtension = ".monad";
constexpr const char* kProjectName = "PROJECT_";  // and a number
constexpr const char* kBundleSamples = "samples";
constexpr const char* kLastProject = ".last";  // holds the name of a project, hidden so that no list shows it
constexpr size_t kMaxProjectBytes = 1 << 20;
// Unsaved work. Opening it gives it the next name, and the next copy starts with the first name again. So a project that
// makes the program fail at the start is tried three times and then left out, but not deleted.
constexpr const char* kRecovery[] = {".recovery", ".recovery.1", ".recovery.2", ".recovery.bad"};
constexpr int kRecoveryTries = 3;
constexpr const char* kRecoveryHead = "monad-recovery 1 ";  // then "newer" or "same", a space, and the name

FileCheck CheckOf(const std::string& text) {
    FileCheck check;
    check.known = true;
    check.bytes = text.size();
    check.crc = Crc32(0, text.data(), text.size());
    return check;
}

char Lower(char c) { return c >= 'A' && c <= 'Z' ? char(c + 32) : c; }

bool SameIgnoringCase(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (Lower(a[i]) != Lower(b[i])) return false;
    return true;
}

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
        if (request.kind == Kind::StoreRecovery) delete request.recovery;  // App makes a newer one
        if (request.kind == Kind::SaveSettings) SaveSettings(*std::unique_ptr<std::string>(request.text));
        if (request.kind == Kind::Log) WriteLog(*std::unique_ptr<std::string>(request.text));
        if (request.kind == Kind::Mark) WriteMark(std::atoi(request.name), *std::unique_ptr<std::string>(request.text));
        if (request.kind == Kind::SaveTake) SaveTake(request);  // and this one
        if (request.kind == Kind::Bundle || request.kind == Kind::Rename) delete request.text;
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

bool SampleLoader::RequestSaveTake(std::shared_ptr<const Sample> sample, uint32_t frames, bool mono) {
    auto take = std::make_unique<Take>(Take{std::move(sample), frames, mono});
    Request request = Make(Kind::SaveTake);
    request.take = take.get();
    if (!requests_.Push(request)) return false;
    take.release();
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
    if (!demoFolder_.empty() && !noCard_) demos_ = std::make_unique<DemoCopy>(demoFolder_, bundleFolder_, flush_);
    FindMarks();
    Request request{};
    while (running_) {
        if (!requests_.Pop(request)) {
            if (demos_) CopyDemos();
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
            case Kind::Recovered:
                if (!LoadRecovery()) LoadLastProject();
                break;
            case Kind::StoreRecovery: StoreRecovery(*std::unique_ptr<Recovery>(request.recovery)); break;
            case Kind::Versions: ReadVersions(request); break;
            case Kind::Rename: Rename(request); break;
            case Kind::Delete: Delete(request); break;
            case Kind::Export: {
                const std::unique_ptr<std::string> text(request.text);
                const std::string name = request.name;
                const size_t slash = name.rfind('/');
                const std::string folder = exportFolder_ + "/" + name.substr(0, slash == std::string::npos ? 0 : slash);
                const bool good = WriteWhole(folder, name.substr(slash + 1), *text);
                exportDone_ = good ? 1 : -1;
                break;
            }
            case Kind::SavePattern: SavePattern(request); break;
            case Kind::LoadPattern: LoadPattern(request); break;
            case Kind::SoundFile: {
                const std::unique_ptr<std::string> text(request.text);
                if (!WriteWhole(soundFolder_, request.name, *text)) writeFailed_ = true;
                break;
            }
            case Kind::SaveSettings: SaveSettings(*std::unique_ptr<std::string>(request.text)); break;
            case Kind::SaveTake: SaveTake(request); break;
            case Kind::Log: WriteLog(*std::unique_ptr<std::string>(request.text)); break;
            case Kind::Mark: WriteMark(std::atoi(request.name), *std::unique_ptr<std::string>(request.text)); break;
        }
    }
}

void SampleLoader::CopyDemos() {
    if (demos_->Step()) return;
    if (demos_->Added() > 0) ListProjects();
    demos_.reset();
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
        // Those of the factory sounds are found by their kind.
        if (IsSampleFile(name) && name.compare(0, std::strlen(kFactoryPrefix), kFactoryPrefix) != 0) samples.push_back(file);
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
    // Before it is delivered, because from then on a lesson can begin or end.
    const bool aside = aside_.load(std::memory_order_relaxed);
    if (Deliver(projectsDone_, result) && result.project) project.release();
    if (result.error != LoadError::None) return;
    if (aside) return;
    if (!atStart) RemoveRecovery();  // the user gave those changes up
    RememberProject(result.name);  // last, because the card may be slow
}

namespace {
// Of a project or bundle, from a file that anybody may have edited.
bool IsListName(const std::string& name) {
    const std::string plain = IsBundleName(name) ? name.substr(0, name.size() - 1) : name;
    return name.size() < size_t(kMaxFileName) && IsPlainFileName(plain) && (IsBundleName(name) || IsProjectFile(name));
}
}  // namespace

bool SampleLoader::LoadRecovery() {
    const fs::path folder = fs::u8path(projectFolder_);
    std::error_code error;
    for (int n = 0; n < kRecoveryTries; ++n) {
        std::string text;
        if (!fs::is_regular_file(folder / kRecovery[n], error) || !ReadText(folder / kRecovery[n], text)) continue;
        const size_t head = std::strlen(kRecoveryHead), end = text.find('\n');
        auto project = std::make_unique<ProjectData>();
        const bool good = text.compare(0, head, kRecoveryHead) == 0 && end != std::string::npos && end >= head + 6 &&
                          ReadProject(text.substr(end + 1), *project) == LoadError::None;
        fs::rename(folder / kRecovery[n], folder / kRecovery[good ? n + 1 : kRecoveryTries], error);
        if (flush_) flush_();
        if (!good) continue;
        project->fromNewer = project->fromNewer || text.compare(head, 6, "newer ") == 0;
        const std::string name = text.substr(head + 6, end - head - 6);
        ProjectResult result{false, LoadError::None, {}, project.get(), false, true};
        result.recovered = true;
        if (IsListName(name)) std::memcpy(result.name, name.c_str(), name.size() + 1);
        if (Deliver(projectsDone_, result)) project.release();
        return true;
    }
    return false;
}

bool SampleLoader::RequestStoreRecovery(std::unique_ptr<Recovery> recovery) {
    Request request = Make(Kind::StoreRecovery);
    request.recovery = recovery.get();
    if (!requests_.Push(request)) return false;
    recovery.release();
    return true;
}

SampleLoader::Kept SampleLoader::StoreRecovery(const Recovery& recovery) {
    const std::string text = WriteProject(recovery.project);
    const FileCheck check = CheckOf(text);
    if (text == recovery.saved || (projectKept_.known && check == projectKept_)) {
        RemoveRecovery();
        return Kept::NotNeeded;
    }
    if (recoveryKept_.known && check == recoveryKept_) return Kept::Yes;  // spares the card
    const std::string head =
        std::string(kRecoveryHead) + (recovery.project.fromNewer ? "newer " : "same  ") + recovery.name + "\n";
    if (!WriteWhole(projectFolder_, kRecovery[0], head + text)) return Kept::Failed;
    recoveryKept_ = check;
    std::error_code error;
    for (int n = 1; n < kRecoveryTries; ++n) fs::remove(fs::u8path(projectFolder_) / kRecovery[n], error);
    return Kept::Yes;
}

void SampleLoader::RemoveRecovery() {
    if (noCard_) return;
    recoveryKept_ = {};
    bool removed = false;
    std::error_code error;
    for (int n = 0; n < kRecoveryTries; ++n)
        removed = fs::remove(fs::u8path(projectFolder_) / kRecovery[n], error) || removed;
    if (removed && flush_) flush_();
}

void SampleLoader::LoadLastProject() {
    std::string name;
    ReadText(fs::u8path(projectFolder_) / kLastProject, name);
    while (!name.empty() && (name.back() == '\n' || name.back() == '\r')) name.pop_back();  // edited by hand
    if (!IsListName(name)) {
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
    if (noCard_) return false;
    std::error_code error;
    fs::create_directories(fs::u8path(folder), error);
    return WriteFile(folder + "/" + name, text);
}

bool SampleLoader::SaveSettings(const std::string& text) { return !settingsFile_.empty() && WriteFile(settingsFile_, text); }

namespace {
constexpr std::uintmax_t kLogSize = 256 * 1024;  // then it starts again, and the one before is kept as .old
constexpr int kMarksKept = 50;
}  // namespace

bool SampleLoader::RequestLog(std::string lines) {
    logBusy_ = true;
    if (RequestText(Kind::Log, "", std::move(lines))) return true;
    logBusy_ = false;
    return false;
}

void SampleLoader::WriteLog(const std::string& lines) {
    if (!logFile_.empty()) {
        const fs::path path = fs::u8path(logFile_);
        std::error_code error;
        if (fs::file_size(path, error) > kLogSize && !error) fs::rename(path, fs::u8path(logFile_ + ".old"), error);
        std::ofstream(path, std::ios::binary | std::ios::app).write(lines.data(), std::streamsize(lines.size()));
    }
    logBusy_ = false;
}

std::string SampleLoader::MarkPath(const std::string& folder, int number) const {
    char name[32];
    std::snprintf(name, sizeof name, "mark_%03d.mark", number);
    return (fs::u8path(folder) / name).u8string();
}

void SampleLoader::FindMarks() {
    int last = 0;
    const std::string beside = fs::u8path(logFile_).parent_path().u8string();
    for (const std::string& folder : {noCard_ ? std::string() : markFolder_, beside}) {
        std::error_code error;
        if (folder.empty()) continue;
        for (fs::directory_iterator it(fs::u8path(folder), error), end; !error && it != end; it.increment(error)) {
            int number = 0;
            if (std::sscanf(it->path().filename().u8string().c_str(), "mark_%d.mark", &number) == 1) last = std::max(last, number);
        }
    }
    lastMark_ = last;
}

void SampleLoader::WriteMark(int number, const std::string& text) {
    std::error_code error;
    if (!noCard_ && !markFolder_.empty()) {
        fs::create_directories(fs::u8path(markFolder_), error);
        if (WriteFile(MarkPath(markFolder_, number), text)) {
            fs::remove(fs::u8path(MarkPath(markFolder_, number - kMarksKept)), error);
            return;
        }
    }
    WriteFile(MarkPath(fs::u8path(logFile_).parent_path().u8string(), number), text);
}

bool SampleLoader::WriteFile(const std::string& utf8, const std::string& text) {
    const fs::path path = fs::u8path(utf8), unfinished = fs::u8path(utf8 + ".tmp");
    std::error_code error;
    std::ofstream out(unfinished, std::ios::binary | std::ios::trunc);
    out.write(text.data(), std::streamsize(text.size()));
    out.close();
    bool good = !out.fail();
    if (good) {
        if (flush_) flush_();
        error.clear();
        // Windows refuses while another program, such as a virus scanner, has the old file open for a moment.
#ifdef _WIN32
        constexpr int kRenameTries = 20;
#else
        constexpr int kRenameTries = 1;
#endif
        for (int i = 0; i < kRenameTries; ++i) {
            if (i > 0) std::this_thread::sleep_for(std::chrono::milliseconds(10));
            fs::rename(unfinished, path, error);
            if (!error) break;
            std::printf("DIAG rename %d of %s: %d\n", i, utf8.c_str(), error.value());
        }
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
    const bool read = ReadText(fs::u8path(projectFolder_) / fs::u8path(name), old);
    std::printf("DIAG keep %s: read %d, %d bytes, same %d\n", name.c_str(), int(read), int(old.size()), int(old == next));
    if (!read || old.empty()) return;
    if (old == next || old.size() > kMaxProjectBytes) return;  // saving twice must not push out an older version
    const std::string history = projectFolder_ + "/.history";
    const auto path = [&](int n) { return VersionPath(projectFolder_, name, n); };
    std::error_code error;
    // Up to the first gap, which is there if the power failed in here.
    int last = 1;
    while (last < kProjectVersions && fs::exists(path(last), error)) ++last;
    for (int n = last; n > 1; --n) fs::rename(path(n - 1), path(n), error);
    const bool kept = WriteWhole(history, path(1).filename().u8string(), old);
    std::printf("DIAG kept %d\n", int(kept));
}

namespace {
// The pattern files of a folder, by name.
std::vector<std::string> PatternFiles(const std::string& folder) {
    std::vector<std::string> found;
    std::error_code error;
    fs::directory_iterator it(fs::u8path(folder), fs::directory_options::skip_permission_denied, error);
    for (; !error && it != fs::directory_iterator() && found.size() < size_t(kMaxFiles); it.increment(error)) {
        const std::string name = it->path().filename().u8string();
        if (it->path().extension() == ".pattern" && name[0] != '.' && name.size() < size_t(kMaxFileName))
            found.push_back(name);
    }
    std::sort(found.begin(), found.end());
    return found;
}
}  // namespace

void SampleLoader::SavePattern(const Request& request) {
    const std::unique_ptr<std::string> text(request.text);
    std::error_code error;
    char name[32];
    int n = 1;
    do std::snprintf(name, sizeof name, "PATTERN_%03d.pattern", n++);
    while (n <= 1000 && fs::exists(fs::u8path(patternFolder_) / name, error));
    PatternResult result{true, n <= 1000 && WriteWhole(patternFolder_, name, *text), {}, nullptr};
    std::snprintf(result.name, sizeof result.name, "%s", name);
    Deliver(patternsDone_, result);
}

void SampleLoader::LoadPattern(const Request& request) {
    const std::vector<std::string> files = PatternFiles(patternFolder_);
    PatternResult result{false, false, {}, nullptr};
    if (!files.empty()) {
        auto next = std::upper_bound(files.begin(), files.end(), std::string(request.name));
        if (next == files.end()) next = files.begin();
        std::snprintf(result.name, sizeof result.name, "%s", next->c_str());
        auto text = std::make_unique<std::string>();
        result.ok = ReadText(fs::u8path(patternFolder_) / fs::u8path(*next), *text);
        if (result.ok) result.text = text.release();
    }
    if (!Deliver(patternsDone_, result)) delete result.text;
}

void SampleLoader::SaveProject(const Request& request) {
    const std::unique_ptr<std::string> text(request.text);
    const std::string name = request.name[0] ? std::string(request.name) : NextProjectName();
    if (request.name[0]) KeepVersion(name, *text);
    const bool good = WriteWhole(projectFolder_, name, *text);
    if (good && !aside_.load(std::memory_order_relaxed)) {
        RememberProject(name);
        projectKept_ = CheckOf(*text);
        std::printf("DIAG L1 written\n");
        RemoveRecovery();  // after the save, so that one of the two is always there
    }
    std::printf("DIAG L2 good %d\n", int(good)), std::fflush(stdout);

    ListProjects();
    const LoadError failed = noCard_ ? LoadError::NoCard : LoadError::WriteFailed;
    ProjectResult result{true, good ? LoadError::None : failed, {}, nullptr, false};
    std::snprintf(result.name, sizeof result.name, "%s", name.c_str());
    std::printf("DIAG L3 listed, revision %u\n", projectRevision_), std::fflush(stdout);
    std::printf("DIAG L4 delivered %d\n", int(Deliver(projectsDone_, result))), std::fflush(stdout);
}

void SampleLoader::SaveTake(const Request& request) {
    std::unique_ptr<Take> take(request.take);
    const fs::path folder = fs::u8path(folder_) / "TAKES";
    std::error_code error;
    fs::create_directories(folder, error);
    char file[32];
    int number = 0;
    do {
        std::snprintf(file, sizeof file, "take_%03d.wav", ++number);
    } while (fs::exists(folder / file, error) && number < 100000);
    // As in WriteWhole: a file with a good name is a whole file.
    const fs::path path = folder / file, unfinished = folder / (std::string(file) + ".tmp");
    std::ofstream out(unfinished, std::ios::binary | std::ios::trunc);
    bool good = WriteWav(out, *take->sample, take->frames, take->mono);
    out.close();
    good = good && !out.fail();
    if (good) {
        if (flush_) flush_();
        error.clear();
        fs::rename(unfinished, path, error);
        good = !error;
        if (flush_) flush_();
    }
    if (!good) fs::remove(unfinished, error);
    take.reset();  // the memory first, because the answer makes the file load
    TakeResult result{good ? LoadError::None : LoadError::WriteFailed, {}};
    std::snprintf(result.name, sizeof result.name, "TAKES/%s", file);
    if (good) ListFolder();
    Deliver(takesDone_, result);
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
    if (!factoryFolder_.empty() && name.compare(0, std::strlen(kFactoryPrefix), kFactoryPrefix) == 0) {
        // The card has got another version since then.
        found = {name, factoryFolder_ + "/" + name.substr(std::strlen(kFactoryPrefix))};
        if (Matches(fs::u8path(found.path), check, running_)) return true;
    }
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
    if (noCard_) return LoadError::NoCard;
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

SampleLoader::Place SampleLoader::PlaceOf(const std::string& name) const {
    const std::string own = folder_ + "/" + name;
    std::error_code error;
    if (factoryFolder_.empty() || name.compare(0, std::strlen(kFactoryPrefix), kFactoryPrefix) != 0 || fs::exists(fs::u8path(own), error))
        return {name, own};
    return {name, factoryFolder_ + "/" + name.substr(std::strlen(kFactoryPrefix))};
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

const char* NameProblem(const std::string& name) {
    if (name.empty()) return "A NAME IS NEEDED";
    size_t length = 0;
    for (char c : name) length += (uint8_t(c) & 0xC0) != 0x80;
    if (length > size_t(kNameChars) || name.size() >= size_t(kNameBytes) - 16) return "THE NAME IS TOO LONG";
    if (name[0] == '.') return "NO DOT AT THE START";
    if (name.back() == '.' || name.back() == ' ') return "NO DOT OR SPACE AT THE END";
    for (char c : name)
        if (uint8_t(c) < 32 || std::strchr("<>:\"/\\|?*", c)) return "A SIGN THAT IS NOT ALLOWED";
    // Devices, also with an extension.
    std::string base = name.substr(0, name.find('.'));
    while (!base.empty() && base.back() == ' ') base.pop_back();
    for (const char* reserved : {"con", "prn", "aux", "nul", "conin$", "conout$"})
        if (SameIgnoringCase(base, reserved)) return "WINDOWS KEEPS THAT NAME";
    if (base.size() == 4 && (SameIgnoringCase(base.substr(0, 3), "com") || SameIgnoringCase(base.substr(0, 3), "lpt")) &&
        base[3] >= '1' && base[3] <= '9')
        return "WINDOWS KEEPS THAT NAME";
    return nullptr;
}

namespace {

// The name of a project or bundle without ".monad" or "/". Empty if it is not one of the list, so that nothing
// outside the two folders is ever touched.
std::string StemOf(const std::string& name) {
    const bool bundle = IsBundleName(name);
    if (!bundle && !IsProjectFile(name)) return {};
    const std::string stem = name.substr(0, name.size() - (bundle ? 1 : std::strlen(kProjectExtension)));
    return IsPlainFileName(stem) && stem[0] != '.' ? stem : std::string();
}

// Also when only the case of the letters changes, which some file systems do not take in one step.
bool MoveTo(const fs::path& from, const fs::path& to, bool onlyCase) {
    std::error_code error;
    if (!onlyCase) {
        fs::rename(from, to, error);
        return !error;
    }
    fs::path between = from;
    between += ".renaming";
    if (fs::exists(between, error)) return false;
    fs::rename(from, between, error);
    if (error) return false;
    fs::rename(between, to, error);
    if (!error) return true;
    std::error_code ignored;
    fs::rename(between, from, ignored);
    return false;
}

// True if there is an entry that differs from `name` at most in case, other than `own`.
bool HasEntry(const std::string& folder, const std::string& name, const std::string& own) {
    std::error_code error;
    fs::directory_iterator it(fs::u8path(folder), error);
    for (; !error && it != fs::directory_iterator(); it.increment(error)) {
        const std::string other = it->path().filename().u8string();
        if (other != own && SameIgnoringCase(other, name)) return true;
    }
    return false;
}

}  // namespace

bool SampleLoader::Exists(const std::string& name) const {
    const std::string stem = StemOf(name);
    std::error_code error;
    if (stem.empty()) return false;
    if (IsBundleName(name)) {
        const fs::path folder = fs::u8path(bundleFolder_) / fs::u8path(stem);
        return fs::is_directory(folder, error) && fs::is_regular_file(ProjectIn(folder, stem), error);
    }
    return fs::is_regular_file(fs::u8path(projectFolder_) / fs::u8path(name), error);
}

// By a project or a bundle. A project and the bundle made from it share a name, which a change of case keeps.
bool SampleLoader::Taken(const std::string& name, const std::string& to) const {
    const bool bundle = IsBundleName(name);
    const std::string stem = StemOf(name);
    const bool onlyCase = SameIgnoringCase(stem, to);
    const std::string file = to + kProjectExtension;
    if (bundle) return HasEntry(bundleFolder_, to, stem) || (!onlyCase && HasEntry(projectFolder_, file, ""));
    return HasEntry(projectFolder_, file, name) || (!onlyCase && HasEntry(bundleFolder_, to, ""));
}

// The older saves move with the name. Until the project file has its new name, which is one step, they are only
// copied, so a failure or a power cut leaves the project with all of them.
const char* SampleLoader::RenameProject(const std::string& from, const std::string& to) {
    const std::string file = to + kProjectExtension;
    const bool onlyCase = SameIgnoringCase(StemOf(from), to);
    const fs::path projects = fs::u8path(projectFolder_);
    std::error_code error;
    bool copied[kProjectVersions + 1] = {}, had[kProjectVersions + 1] = {};
    const auto undo = [&] {
        for (int n = 1; n <= kProjectVersions; ++n)
            if (copied[n]) fs::remove(VersionPath(projectFolder_, file, n), error);
    };
    for (int n = 1; n <= kProjectVersions; ++n) {
        had[n] = fs::exists(VersionPath(projectFolder_, from, n), error);
        if (onlyCase || !fs::exists(VersionPath(projectFolder_, file, n), error)) continue;
        // Saves that are left under this name belong to another project, unless an earlier try made them.
        std::string mine, other;
        if (!had[n] || !ReadText(VersionPath(projectFolder_, from, n), mine) ||
            !ReadText(VersionPath(projectFolder_, file, n), other) || mine != other)
            return "THAT NAME HAS OLDER SAVES";
    }
    for (int n = 1; n <= kProjectVersions && !onlyCase; ++n) {
        if (!had[n]) continue;
        const fs::path target = VersionPath(projectFolder_, file, n);
        copied[n] = !fs::exists(target, error);
        error.clear();
        fs::copy_file(VersionPath(projectFolder_, from, n), target, fs::copy_options::overwrite_existing, error);
        if (error) {
            undo();
            return "CANNOT RENAME";
        }
    }
    if (flush_) flush_();
    if (!MoveTo(projects / fs::u8path(from), projects / fs::u8path(file), onlyCase)) {
        undo();
        return "CANNOT RENAME";
    }
    if (flush_) flush_();
    for (int n = 1; n <= kProjectVersions; ++n) {
        if (!had[n]) continue;
        if (onlyCase)
            MoveTo(VersionPath(projectFolder_, from, n), VersionPath(projectFolder_, file, n), true);
        else
            fs::remove(VersionPath(projectFolder_, from, n), error);
    }
    if (flush_) flush_();
    return nullptr;
}

// A bundle needs a project called like its folder. So the project is there under both names while the folder is
// renamed, which is one step.
const char* SampleLoader::RenameBundle(const std::string& from, const std::string& to) {
    const std::string stem = StemOf(from);
    const bool onlyCase = SameIgnoringCase(stem, to);
    const fs::path bundles = fs::u8path(bundleFolder_), folder = bundles / fs::u8path(stem), target = bundles / fs::u8path(to);
    const fs::path inner = ProjectIn(folder, stem), renamed = ProjectIn(folder, to);
    std::error_code error;
    if (onlyCase) {
        if (!MoveTo(inner, renamed, true)) return "CANNOT RENAME";
        if (!MoveTo(folder, target, true)) {
            MoveTo(renamed, inner, true);
            return "CANNOT RENAME";
        }
    } else {
        if (fs::exists(renamed, error)) {
            std::string mine, other;
            if (!ReadText(inner, mine) || !ReadText(renamed, other) || mine != other) return "THAT NAME IS TAKEN";
        }
        fs::copy_file(inner, renamed, fs::copy_options::overwrite_existing, error);
        if (!error) {
            if (flush_) flush_();
            fs::rename(folder, target, error);
        }
        if (error) {
            fs::remove(renamed, error);
            return "CANNOT RENAME";
        }
        if (flush_) flush_();
        fs::remove(ProjectIn(target, stem), error);
    }
    if (flush_) flush_();
    return nullptr;
}

void SampleLoader::Rename(const Request& request) {
    const std::unique_ptr<std::string> to(request.text);
    const std::string from = request.name;
    const bool bundle = IsBundleName(from);
    ProjectResult result{};
    result.change = ProjectResult::Change::Renamed;
    std::memcpy(result.from, request.name, sizeof result.from);
    result.why = NameProblem(*to);
    if (!result.why && !Exists(from)) result.why = "IT IS NOT THERE ANY MORE";
    if (!result.why && Taken(from, *to)) result.why = "THAT NAME IS TAKEN";
    if (!result.why) result.why = bundle ? RenameBundle(from, *to) : RenameProject(from, *to);
    if (!result.why) {
        result.done = true;
        std::snprintf(result.name, sizeof result.name, "%s%s", to->c_str(), bundle ? "/" : kProjectExtension);
        std::string last;
        if (ReadText(fs::u8path(projectFolder_) / kLastProject, last) && last == from) RememberProject(result.name);
    }
    ListProjects();
    Deliver(projectsDone_, result);
}

// Only the chosen one: a project file with its older saves, or the folder of a bundle. A bundle that was made from a
// project is another entry of the list, and stays.
void SampleLoader::Delete(const Request& request) {
    const std::string name = request.name, stem = StemOf(name);
    ProjectResult result{};
    result.change = ProjectResult::Change::Deleted;
    std::memcpy(result.from, request.name, sizeof result.from);
    std::error_code error;
    if (!Exists(name)) {
        result.why = "IT IS NOT THERE ANY MORE";
    } else if (IsBundleName(name)) {
        // Hidden first, which is one step, so that the list never shows half a bundle.
        const fs::path bundles = fs::u8path(bundleFolder_), hidden = bundles / fs::u8path("." + stem + ".deleted");
        fs::remove_all(hidden, error);
        error.clear();
        fs::rename(bundles / fs::u8path(stem), hidden, error);
        if (error) {
            result.why = "CANNOT DELETE";
        } else {
            result.done = true;
            fs::remove_all(hidden, error);  // does not follow links out of the folder
            if (error) result.why = "DELETED, BUT FILES ARE LEFT";
            for (const char* rest : {".old", ".new"}) fs::remove_all(bundles / fs::u8path("." + stem + rest), error);
        }
    } else {
        // The older saves first, so that the project is still there if one of them cannot go.
        for (int n = kProjectVersions; n >= 1 && !result.why; --n) {
            error.clear();
            fs::remove(VersionPath(projectFolder_, name, n), error);
            if (error) result.why = "CANNOT DELETE";
        }
        if (!result.why) {
            error.clear();
            fs::remove(fs::u8path(projectFolder_) / fs::u8path(name), error);
            if (error) result.why = "CANNOT DELETE";
            result.done = !error;
        }
    }
    if (result.done) {
        std::string last;
        if (ReadText(fs::u8path(projectFolder_) / kLastProject, last) && last == name)
            fs::remove(fs::u8path(projectFolder_) / kLastProject, error);
        if (flush_) flush_();
    }
    ListProjects();
    Deliver(projectsDone_, result);
}

}  // namespace monad
