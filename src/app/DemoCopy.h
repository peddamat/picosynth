// Copies the demo songs of the image to the card, each one once.
//
// A song is copied into a hidden folder that gets its name when it is whole. The file .demos on the card lists those
// that were there once, so a deleted demo stays deleted, and a newer image only adds new ones. A folder that exists is
// never touched.
#pragma once
#include <set>
#include <string>
#include <vector>

namespace monad {

class DemoCopy {
public:
    // Folders of bundles. flush: called to get what was written out of the system's cache, may be null.
    DemoCopy(const std::string& from, const std::string& to, void (*flush)());

    // Copies one file at most, so that the caller can do other things in between. False when there is nothing left, or
    // if it had to give up, for example on a full card. The next start tries again then.
    bool Step();
    int Added() const { return added_; }

private:
    bool Begin();   // the next song
    bool Finish();  // the one whose files are copied
    bool Remember(const std::string& name);
    bool GiveUp();

    std::string from_, to_;
    void (*flush_)();
    bool looked_ = false;
    std::set<std::string> known_;     // in .demos
    std::vector<std::string> songs_;  // to copy, the last one first
    std::vector<std::string> files_;  // of the last one, as paths below it
    std::string unfinished_;
    int added_ = 0;
};

}  // namespace monad
