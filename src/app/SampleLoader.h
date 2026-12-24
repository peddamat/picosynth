// The fourth thread: everything that touches sample files. It lists the sample folder and reads WAV
// and SoundFont files, so slow storage never holds up the controller, the screens or the sound.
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

#include "core/Snapshot.h"
#include "core/SpscRing.h"
#include "engine/AudioCore.h"
#include "engine/Sample.h"
#include "engine/SoundFont.h"
#include "engine/WavReader.h"

namespace monad {

constexpr int kMaxFileName = 128;  // bytes of UTF-8 with the closing zero. Longer names are left out
constexpr int kMaxFiles = 256;
constexpr int kPreviewSeconds = 4;  // of a WAV file. A SoundFont is useless until all of it is in RAM

struct SampleFile {
    char name[kMaxFileName];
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

struct LoadResult {
    uint8_t track;  // kPreviewTrack for a preview
    uint32_t serial;
    LoadError error;
    size_t bytesNeeded;  // sample RAM the file takes, 0 if unknown
    LoadedFile* file;    // owned by whoever pops it, null on error
};

class SampleLoader {
public:
    explicit SampleLoader(SamplePool& pool) : pool_(pool) {}
    ~SampleLoader() { Stop(); }

    void SetFolder(const std::string& utf8) { folder_ = utf8; }  // before Start
    const std::string& Folder() const { return folder_; }
    // Runs first on the new thread, for example to lower its priority. Before Start.
    void SetThreadSetup(void (*setup)()) { setup_ = setup; }

    void Start();
    void Stop();  // gives up on a file that is being read

    // Input thread only. False means the queue is full.
    bool RequestList() { return requests_.Push({true, false, 0, 0, {}}); }
    bool RequestLoad(int track, uint32_t serial, const char* name, bool downmix);
    // One at a time: wait for the result, which also comes after CancelPreview, before the next request.
    bool RequestPreview(const char* name, bool downmix);
    void CancelPreview() { keepPreview_ = false; }
    bool PopResult(LoadResult& result) { return results_.Pop(result); }
    const FileList& Files() { return files_.Read(); }
    int Percent() const { return percent_.load(std::memory_order_relaxed); }  // of the current file

private:
    struct Request {
        bool list;
        bool downmix;
        uint8_t track;
        uint32_t serial;
        char name[kMaxFileName];
    };
    // The same file on several tracks is kept in RAM once.
    struct Known {
        std::weak_ptr<const Sample> sample;
        std::weak_ptr<const SoundFont> font;
        std::string name;
        bool downmix;
        uint64_t size;
        int64_t modified;
    };

    void Loop();
    void ListFolder();
    void Load(const Request& request);

    SamplePool& pool_;
    std::string folder_;
    void (*setup_)() = nullptr;
    SpscRing<Request, 16> requests_;
    SpscRing<LoadResult, 16> results_;
    Snapshot<FileList> files_;
    uint32_t revision_ = 0;
    std::vector<Known> known_;  // loader thread
    std::atomic<int> percent_{0};
    std::atomic<bool> running_{false};
    std::atomic<bool> keepPreview_{false};
    std::thread thread_;
};

}  // namespace monad
