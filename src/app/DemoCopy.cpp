#include "app/DemoCopy.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <functional>

namespace monad {

namespace fs = std::filesystem;

namespace {
constexpr char kList[] = "/.demos";
}

DemoCopy::DemoCopy(const std::string& from, const std::string& to, void (*flush)()) : from_(from), to_(to), flush_(flush) {}

bool DemoCopy::Step() {
    std::error_code error;
    if (!looked_) {
        looked_ = true;
        std::ifstream list(fs::u8path(to_ + kList), std::ios::binary);
        for (std::string line; std::getline(list, line);) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (!line.empty()) known_.insert(line);
        }
        for (fs::directory_iterator it(fs::u8path(from_), error); !error && it != fs::directory_iterator(); it.increment(error)) {
            std::error_code ignored;
            const std::string name = it->path().filename().u8string();
            if (name[0] != '.' && it->is_directory(ignored) && known_.count(name) == 0) songs_.push_back(name);
        }
        std::sort(songs_.begin(), songs_.end(), std::greater<std::string>());
        return !songs_.empty();
    }
    if (songs_.empty()) return false;
    if (unfinished_.empty()) return Begin();
    if (files_.empty()) return Finish();

    const fs::path to = fs::u8path(unfinished_ + "/" + files_.back());
    fs::create_directories(to.parent_path(), error);
    if (error || !fs::copy_file(fs::u8path(from_ + "/" + songs_.back() + "/" + files_.back()), to, error)) return GiveUp();
    files_.pop_back();
    return true;
}

bool DemoCopy::Begin() {
    std::error_code error;
    const std::string& name = songs_.back();
    if (fs::exists(fs::u8path(to_ + "/" + name), error)) {  // somebody put it there, or the power failed after Finish
        if (!Remember(name)) return GiveUp();
        songs_.pop_back();
        return !songs_.empty();
    }
    unfinished_ = to_ + "/." + name + ".demo";
    fs::remove_all(fs::u8path(unfinished_), error);
    const fs::path song = fs::u8path(from_ + "/" + name);
    error.clear();
    for (fs::recursive_directory_iterator it(song, error); !error && it != fs::recursive_directory_iterator(); it.increment(error)) {
        std::error_code ignored;
        if (it->is_regular_file(ignored)) files_.push_back(it->path().lexically_relative(song).generic_u8string());
    }
    return error || files_.empty() ? GiveUp() : true;
}

bool DemoCopy::Finish() {
    std::error_code error;
    const std::string name = songs_.back();
    if (flush_) flush_();  // before it gets its name, so that a song in the list is whole
    fs::rename(fs::u8path(unfinished_), fs::u8path(to_ + "/" + name), error);
    if (error) return GiveUp();
    unfinished_.clear();
    ++added_;
    if (!Remember(name)) return GiveUp();
    songs_.pop_back();
    return !songs_.empty();
}

bool DemoCopy::Remember(const std::string& name) {
    known_.insert(name);
    const std::string path = to_ + kList;
    std::ofstream out(fs::u8path(path + ".tmp"), std::ios::binary | std::ios::trunc);
    for (const std::string& known : known_) out << known << "\n";
    out.close();
    if (out.fail()) return false;
    if (flush_) flush_();
    std::error_code error;
    fs::rename(fs::u8path(path + ".tmp"), fs::u8path(path), error);
    return !error;
}

bool DemoCopy::GiveUp() {
    std::error_code error;
    if (!unfinished_.empty()) fs::remove_all(fs::u8path(unfinished_), error);
    fs::remove(fs::u8path(to_ + kList + ".tmp"), error);
    songs_.clear();
    return false;
}

}  // namespace monad
