#include "app/SimilarNames.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace monad {

namespace {

constexpr size_t kPrefix = 4;  // "amen" is the start of "amenbreak", but "am" says nothing
constexpr int kSameName = 1000;

struct Name {
    std::vector<std::string> words, numbers;
    std::string all;  // letters and digits, in their order
};

// Words and numbers, split at signs, between letters and digits, and at a capital after a small letter. Bytes of
// UTF-8 beyond ASCII count as letters.
Name Split(const char* path) {
    std::string name = path;
    name = name.substr(name.find_last_of('/') + 1);  // the whole name if there is no folder
    name = name.substr(0, name.find_last_of('.'));
    Name result;
    std::string part;
    bool digits = false, small = false;
    const auto end = [&] {
        if (part.empty()) return;
        (digits ? result.numbers : result.words).push_back(part);
        result.all += part;
        part.clear();
    };
    for (const char c : name) {
        const bool digit = c >= '0' && c <= '9', capital = c >= 'A' && c <= 'Z';
        const bool letter = capital || (c >= 'a' && c <= 'z') || uint8_t(c) >= 128;
        if (!digit && !letter) {
            end();
            small = false;
            continue;
        }
        if (!part.empty() && (digit != digits || (capital && small))) end();
        digits = digit;
        small = letter && !capital;
        part += capital ? char(c + 32) : c;
    }
    end();
    return result;
}

bool SameWord(const std::string& a, const std::string& b) {
    const std::string &shorter = a.size() < b.size() ? a : b, &longer = a.size() < b.size() ? b : a;
    return shorter == longer || (shorter.size() >= kPrefix && longer.compare(0, shorter.size(), shorter) == 0);
}

size_t Length(const std::vector<std::string>& words) {
    size_t length = 0;
    for (const std::string& w : words) length += w.size();
    return length;
}

// The letters of the words of a that b has too.
size_t Found(const std::vector<std::string>& a, const std::vector<std::string>& b) {
    size_t length = 0;
    for (const std::string& w : a)
        if (std::any_of(b.begin(), b.end(), [&](const std::string& other) { return SameWord(w, other); }))
            length += w.size();
    return length;
}

}  // namespace

int NameSimilarity(const char* wanted, const char* candidate) {
    const Name a = Split(wanted), b = Split(candidate);
    if (a.all.empty()) return 0;
    if (a.all == b.all) return kSameName;
    int numbers = 0;
    for (const std::string& n : a.numbers) numbers += std::count(b.numbers.begin(), b.numbers.end(), n) != 0;
    const int others = int(a.numbers.size() + b.numbers.size()) - 2 * numbers;
    if (a.words.empty())  // "808": every number has to be there
        return numbers == int(a.numbers.size()) ? std::max(1, 500 - 30 * others) : 0;
    const size_t mine = Found(a.words, b.words), theirs = Found(b.words, a.words);
    // More than half of what was asked for, or nothing but what was asked for. "drum loop" is not a "bass loop".
    const bool related = mine > 0 && (2 * mine > Length(a.words) || theirs == Length(b.words));
    if (!related) return 0;
    const int words = int(800 * (mine + theirs) / (Length(a.words) + Length(b.words)));
    return std::max(1, std::min(kSameName - 1, words + 100 * numbers - 30 * others));
}

}  // namespace monad
