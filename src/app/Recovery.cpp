// Unsaved work survives a power cut: a copy of the project is written a few seconds after a change, next to the
// projects and never over one (SampleLoader::StoreRecovery). The next start opens it as unsaved changes of its project.
//
// This thread only copies and compares the state. Turning it into text and writing it is up to the loader thread, which
// also finds out that nothing is unsaved and then removes the copy.
#include <new>
#include <type_traits>

#include "app/App.h"

namespace monad {

std::unique_ptr<Recovery> App::MakeRecovery() const {
    auto recovery = std::make_unique<Recovery>();
    if (learn_.kept) {  // a lesson is only borrowed. This is the song that waits
        recovery->project = learn_.kept->project;
        recovery->saved = learn_.kept->saved;
        std::memcpy(recovery->name, learn_.kept->name, sizeof recovery->name);
        return recovery;
    }
    recovery->project = CollectProject();
    recovery->project.fromNewer = projectFromNewer_;  // so that SAVE still does not go over its file
    recovery->saved = savedProject_;
    std::memcpy(recovery->name, projectName_, sizeof recovery->name);
    return recovery;
}

void App::ServiceRecovery() {
    using Clock = std::chrono::steady_clock;
    static_assert(std::is_trivially_destructible<ProjectData>::value, "it is made in place and never destroyed");
    RecoveryState& r = recovery_;
    const auto now = Clock::now();
    if (!keepUnsaved_ || opening_ || now < r.next) return;
    r.next = now + r.look;
    if (learn_.kept) {  // nothing changes in the song that waits
        if (r.pending && !projectBusy_ && loader_.RequestStoreRecovery(MakeRecovery())) r.pending = false;
        return;
    }

    // Made in zeroed memory, so that the gaps between the members compare equal too. If a compiler copies something
    // into them after all, unchanged work is looked at every `most`, and the loader sees that it is the same.
    if (!r.now) r.now.reset(new unsigned char[sizeof(ProjectData)]);
    std::memset(r.now.get(), 0, sizeof(ProjectData));
    new (r.now.get()) ProjectData(CollectProject());
    if (!r.seen || std::memcmp(r.seen.get(), r.now.get(), sizeof(ProjectData)) != 0) {
        if (!r.pending) r.first = now;
        r.pending = true;
        r.last = now;
        std::swap(r.seen, r.now);
    }
    if (!r.pending || projectBusy_ || (now - r.last < r.quiet && now - r.first < r.most)) return;
    if (loader_.RequestStoreRecovery(MakeRecovery())) r.pending = false;
}

}  // namespace monad
