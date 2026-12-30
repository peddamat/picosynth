// The fourth thread: everything that touches files. It lists the folders, reads samples and DX7 banks, and
// loads and saves projects, so slow storage never holds up the controller, the screens or the sound.
//
//   input thread --(LoadRequest ring)--> loader thread
//   loader thread --(LoadResult ring)--> input thread
//   loader thread --(FileList)---------> input thread
#pragma once
#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "app/DemoCopy.h"
#include "app/Project.h"
#include "app/Versions.h"
#include "core/Snapshot.h"
#include "core/SpscRing.h"
#include "engine/AudioCore.h"
#include "engine/Dx7Bank.h"
#include "engine/Sample.h"
#include "engine/SoundFont.h"
#include "engine/WavReader.h"

namespace monad {

constexpr int kMaxFiles = 512;  // with those in subfolders
constexpr int kPreviewSeconds = 4;  // of a WAV file. A SoundFont is useless until all of it is in RAM

struct SampleFile {
    char name[kMaxFileName];  // path below the folder. Longer ones are left out
    uint32_t bytes;
};

struct FileList {
    uint32_t revision = 0;  // 0 = not read yet
    bool folderFound = false;
    int count = 0;
    SampleFile files[kMaxFiles] = {};
};

// What a file on a track turned into: one of the two, or neither.
struct LoadedFile {
    SamplePtr sample;
    SoundFontPtr font;

    explicit operator bool() const { return sample || font; }
    bool operator==(const LoadedFile& o) const { return sample == o.sample && font == o.font; }
    const void* Id() const { return sample ? static_cast<const void*>(sample.get()) : font.get(); }
    size_t Bytes() const { return sample ? sample->bytes : font ? font->bytes : 0; }
};

// By the end of the name: .sf2 is a SoundFont, anything else is read as WAV.
bool IsSoundFontName(const std::string& name);
LoadedFile ReadSampleFile(std::istream& in, SamplePool& pool, const LoadOptions& options, LoadError& error);
// The same for a whole file, with its checksum.
LoadedFile ReadSampleFile(std::istream& in, SamplePool& pool, const LoadOptions& options, LoadError& error,
                          FileCheck& check);

struct LoadResult {
    uint8_t track;  // kPreviewTrack for a preview
    uint32_t serial;
    LoadError error;
    size_t bytesNeeded;  // sample RAM the file takes, 0 if unknown
    LoadedFile* file;    // owned by whoever pops it, null on error
    char name[kMaxFileName];  // where the file was found, which may be another folder than asked for
    FileCheck check;          // not known for the start of a WAV file
    bool changed;             // it is not the file that was asked for, but there is no better one
};

struct BankResult {
    LoadError error;
    Dx7Bank* bank;  // owned by whoever pops it, null on error
};

// A recorded take that was written to the sample folder.
struct TakeResult {
    LoadError error;
    char name[kMaxFileName];  // below the folder
};

struct ProjectResult {
    bool saved;  // else loaded, or made into a bundle
    LoadError error;
    char name[kMaxFileName];
    ProjectData* project;  // after loading. Owned by whoever pops it, null on error
    bool bundled;          // a bundle was made, and name is that of the bundle
    bool atStart = false;  // the answer to RequestLastProject. The name is empty if there was no last one
    // The answer to RequestRename or RequestDelete. from is the old name in the list, name the new one.
    enum class Change : uint8_t { None, Renamed, Deleted };
    Change change = Change::None;
    char from[kMaxFileName] = {};
    const char* why = nullptr;  // what went wrong. The change was made if done is true
    bool done = false;
    bool recovered = false;  // at the start: unsaved work, and name is the project it belongs to, empty if none
};

// Unsaved work, to be kept through a power cut.
struct Recovery {
    ProjectData project;        // fromNewer is kept too
    std::string saved;          // the text of the last save. If the project is still the same, no copy is needed
    char name[kMaxFileName] = {};  // where SAVE would put it, empty for a new project
};

// Why a name cannot be given to a file, null if it can. The rules are those of Windows, so that a card can go to a PC.
const char* NameProblem(const std::string& name);

struct PatternResult {
    bool saved;  // else loaded
    bool ok;
    char name[kMaxFileName];  // of the file, empty if there is none to load
    std::string* text;        // after loading. Owned by whoever pops it
};

// A bundle is a folder with a project and all of its files. In the list of projects its name ends with "/".
bool IsBundleName(const std::string& name);

constexpr const char* kFactoryPrefix = "FACTORY/";

class SampleLoader {
    friend struct AppProbe;  // tests/app_test.cpp

public:
    explicit SampleLoader(SamplePool& pool) : pool_(pool) {}
    ~SampleLoader() { Stop(); }

    void SetFolder(const std::string& utf8) { folder_ = utf8; }  // before Start
    const std::string& Folder() const { return folder_; }
    // The files of the factory sounds, for names that start with kFactoryPrefix. A file of that name in the sample folder,
    // so on the card, comes first. Before Start.
    void SetFactoryFolder(const std::string& utf8) { factoryFolder_ = utf8; }
    void SetProjectFolder(const std::string& utf8) { projectFolder_ = utf8; }  // before Start
    const std::string& ProjectFolder() const { return projectFolder_; }
    void SetBundleFolder(const std::string& utf8) { bundleFolder_ = utf8; }  // before Start
    // Saved sounds and the list of favourites are kept here. Empty keeps them in RAM only. Before Start.
    void SetSoundFolder(const std::string& utf8) { soundFolder_ = utf8; }
    const std::string& SoundFolder() const { return soundFolder_; }
    // Writes a small file of that folder. TakeWriteFailure says later if it did not work.
    bool RequestSoundFile(const char* name, std::string text) { return RequestText(Kind::SoundFile, name, std::move(text)); }
    bool TakeWriteFailure() { return writeFailed_.exchange(false); }
    void SetExportFolder(const std::string& utf8) { exportFolder_ = utf8; }    // before Start
    void SetPatternFolder(const std::string& utf8) { patternFolder_ = utf8; }  // before Start
    // name is "song/file.ext", below the export folder. TakeExport: 0 = nothing new, 1 = written, -1 = it failed.
    bool RequestExport(const char* name, std::string text) { return RequestText(Kind::Export, name, std::move(text)); }
    int TakeExport() { return exportDone_.exchange(0); }
    // Saves to the next free PATTERN_nnn.pattern, or reads the file that follows `after` by name, round and round.
    bool RequestSavePattern(std::string text) { return RequestText(Kind::SavePattern, "", std::move(text)); }
    bool RequestNextPattern(const char* after) { return requests_.Push(Make(Kind::LoadPattern, after)); }
    bool PopPattern(PatternResult& result) { return patternsDone_.Pop(result); }
    // Songs that are copied into the bundle folder while there is nothing else to do, see DemoCopy.h. Before Start.
    void SetDemoFolder(const std::string& utf8) { demoFolder_ = utf8; }
    // Called after a project was written, to get it out of the system's cache. Before Start.
    void SetFlush(void (*flush)()) { flush_ = flush; }
    // Without a card nothing is written, so that nothing lands in the folder the card would cover. Before Start.
    void SetNoCard(bool on) { noCard_ = on; }
    bool NoCard() const { return noCard_; }
    void (*Flush() const)() { return flush_; }
    void SetSettingsFile(const std::string& utf8) { settingsFile_ = utf8; }  // before Start
    // Runs first on the new thread, for example to lower its priority. Before Start.
    void SetThreadSetup(void (*setup)()) { setup_ = setup; }
    void (*ThreadSetup() const)() { return setup_; }
    const std::string& ExportFolder() const { return exportFolder_; }

    void Start();
    void Stop();  // gives up on a file that is being read

    // Input thread only. False means the queue is full.
    bool RequestList() { return requests_.Push(Make(Kind::List)); }
    bool RequestProjectList() { return requests_.Push(Make(Kind::ListProjects)); }
    // With a known check, a file that has moved to another folder, or is only in a bundle, is found by its name
    // and checksum.
    bool RequestLoad(int track, uint32_t serial, const char* name, bool downmix, const FileCheck& check = {});
    // One at a time: wait for the result, which also comes after CancelPreview, before the next request.
    bool RequestPreview(const char* name, bool downmix);
    void CancelPreview() { keepPreview_ = false; }
    bool RequestBank(const char* name) { return requests_.Push(Make(Kind::Bank, name)); }
    bool PopBank(BankResult& result) { return banksRead_.Pop(result); }
    // Also opens bundles.
    bool RequestLoadProject(const char* name) { return requests_.Push(Make(Kind::LoadProject, name)); }
    // The project or bundle that was last loaded or saved.
    bool RequestLastProject() { return requests_.Push(Make(Kind::LastProject)); }
    // The same, but unsaved work comes first if there is any.
    bool RequestRecovered() { return requests_.Push(Make(Kind::Recovered)); }
    // Keeps unsaved work in a file of its own, never over a project. SAVE and opening another project remove it.
    bool RequestStoreRecovery(std::unique_ptr<Recovery> recovery);
    enum class Kept : uint8_t { NotNeeded, Yes, Failed };
    Kept StoreRecovery(const Recovery& recovery);  // at once, only after Stop
    // Reads a project file and its older versions. The caller owns what PopVersions gives, null if there is nothing.
    bool RequestVersions(const char* name) { return requests_.Push(Make(Kind::Versions, name)); }
    std::unique_ptr<ProjectVersions> PopVersions();
    // The settings of the device. They are not on the card, so they are kept without one too.
    bool RequestSaveSettings(std::string text) { return RequestText(Kind::SaveSettings, "", std::move(text)); }
    bool SaveSettings(const std::string& text);  // at once, only after Stop
    // The log of what is done, see UseLog.h: its file, and the folder for marks. Without a card they go beside the log.
    void SetLog(const std::string& file, const std::string& marks) { logFile_ = file, markFolder_ = marks; }  // before Start
    bool LogBusy() const { return logBusy_; }
    bool RequestLog(std::string lines);
    bool RequestMark(int number, std::string text) { return RequestText(Kind::Mark, std::to_string(number).c_str(), std::move(text)); }
    void WriteLog(const std::string& lines);  // these two at once, only after Stop
    void WriteMark(int number, const std::string& text);
    int LastMark() const { return lastMark_; }  // the highest number that is there, -1 while nobody has looked
    // Without a name the project gets the next free number.
    bool RequestSaveProject(const char* name, std::string text);
    // Projects are opened and saved beside the one that the user works on: the next start still opens that one, and the
    // copy of its unsaved work stays. Only while no project is being read or written.
    void SetAside(bool on) { aside_.store(on, std::memory_order_relaxed); }
    // Puts a project and its files into a bundle called like the project file, in place of an older one.
    bool RequestBundle(const char* name, std::string text);
    // name is that in the list: a project file, or a bundle with "/". to is the new name without either.
    bool RequestRename(const char* name, std::string to) { return RequestText(Kind::Rename, name, std::move(to)); }
    bool RequestDelete(const char* name) { return requests_.Push(Make(Kind::Delete, name)); }
    // Writes the first frames of a sample as TAKES/take_NNN.wav, with the next free number.
    bool RequestSaveTake(std::shared_ptr<const Sample> sample, uint32_t frames, bool mono);
    bool PopTake(TakeResult& result) { return takesDone_.Pop(result); }
    bool PopProject(ProjectResult& result) { return projectsDone_.Pop(result); }
    bool PopResult(LoadResult& result) { return results_.Pop(result); }
    const FileList& Files() { return files_.Read(); }     // WAV and SF2
    const FileList& Banks() { return banks_.Read(); }     // SYX, from the same folder
    const FileList& Projects() { return projects_.Read(); }
    int Percent() const { return percent_.load(std::memory_order_relaxed); }  // of the current file

private:
    enum class Kind : uint8_t { List, Load, Bank, ListProjects, LoadProject, SaveProject, Bundle, LastProject, Versions,
                               Rename, Delete, Recovered, StoreRecovery, SaveSettings, SaveTake, SoundFile,
                               Export, SavePattern, LoadPattern, Log, Mark };
    struct Take {
        std::shared_ptr<const Sample> sample;
        uint32_t frames;
        bool mono;
    };
    struct Request {
        Kind kind;
        bool downmix;
        uint8_t track;
        uint32_t serial;
        char name[kMaxFileName];
        std::string* text;  // SaveProject, Bundle, Rename and SaveSettings: owned by the request
        FileCheck check;    // Load: what the file should be
        Recovery* recovery;  // StoreRecovery: owned by the request
        Take* take;         // SaveTake: owned by the request
    };
    static Request Make(Kind kind, const char* name = "");
    // The same file on several tracks is kept in RAM once.
    struct Known {
        std::weak_ptr<const Sample> sample;
        std::weak_ptr<const SoundFont> font;
        std::string path;
        bool downmix;
        uint64_t size;
        int64_t modified;
        FileCheck check;
    };

    void Loop();
    void CopyDemos();
    void ListFolder();
    void ListProjects();
    void ReadBank(const Request& request);
    void LoadProject(const Request& request, bool atStart = false);
    void LoadLastProject();
    bool LoadRecovery();
    void RemoveRecovery();
    void RememberProject(const std::string& name);
    void ReadVersions(const Request& request);
    void SaveProject(const Request& request);
    void MakeBundle(const Request& request);
    void SaveTake(const Request& request);
    LoadError WriteBundle(const std::string& name, const std::string& text);
    LoadError CopyFile(const std::string& name, const FileCheck& check, const std::string& to);
    bool RequestText(Kind kind, const char* name, std::string text);
    void KeepVersion(const std::string& name, const std::string& next);
    void Rename(const Request& request);
    void Delete(const Request& request);
    const char* RenameProject(const std::string& from, const std::string& to);
    const char* RenameBundle(const std::string& from, const std::string& to);
    bool Exists(const std::string& name) const;  // a project or bundle of the list
    bool Taken(const std::string& name, const std::string& to) const;
    bool WriteWhole(const std::string& folder, const std::string& name, const std::string& text);
    bool WriteFile(const std::string& utf8, const std::string& text);  // all of it or nothing
    std::string NextProjectName() const;
    // Waits for room. False when the program ends, and then the caller still owns what is in the result.
    template <typename Ring, typename Result>
    bool Deliver(Ring& ring, const Result& result);
    void Load(const Request& request);
    // Where a file is: name is what a project calls it, path is the whole path.
    struct Place {
        std::string name, path;
    };
    Place PlaceOf(const std::string& name) const;
    LoadedFile Read(const Place& place, const Request& request, LoadResult& result);
    bool FindMoved(const std::string& name, const FileCheck& check, Place& found);

    SamplePool& pool_;
    std::string folder_, factoryFolder_, projectFolder_ = "projects", bundleFolder_ = "bundles";
    std::string soundFolder_;
    std::atomic<bool> writeFailed_{false}, aside_{false};
    std::string exportFolder_ = "exports", patternFolder_ = "patterns";
    std::atomic<int> exportDone_{0};
    SpscRing<PatternResult, 4> patternsDone_;
    void SavePattern(const Request& request);
    void LoadPattern(const Request& request);
    void (*setup_)() = nullptr;
    void (*flush_)() = nullptr;
    SpscRing<Request, 16> requests_;
    SpscRing<LoadResult, 16> results_;
    SpscRing<BankResult, 4> banksRead_;
    SpscRing<ProjectResult, 4> projectsDone_;
    SpscRing<TakeResult, 4> takesDone_;
    SpscRing<ProjectVersions*, 4> versionsRead_;
    Snapshot<FileList> files_, banks_, projects_;
    uint32_t revision_ = 0, projectRevision_ = 0;
    std::vector<Known> known_;  // loader thread
    std::string settingsFile_, demoFolder_;
    std::string logFile_, markFolder_;
    std::atomic<bool> logBusy_{false};
    std::atomic<int> lastMark_{-1};
    std::string MarkPath(const std::string& folder, int number) const;
    void FindMarks();
    std::unique_ptr<DemoCopy> demos_;  // loader thread, while it is not done
    bool noCard_ = false;
    FileCheck recoveryKept_;  // of the copy on the card, not known if there is none or it is an old one
    FileCheck projectKept_;   // of the project text that was last saved
    std::atomic<int> percent_{0};
    std::atomic<bool> running_{false};
    std::atomic<bool> keepPreview_{false};
    std::thread thread_;
};

}  // namespace monad
