#include "app/Checksum.h"

#include <algorithm>
#include <ios>
#include <limits>

namespace monad {

namespace {
constexpr int64_t kShortJump = 64 * 1024;

struct Table {
    uint32_t entries[256] = {};
    constexpr Table() {
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t v = i;
            for (int bit = 0; bit < 8; ++bit) v = (v & 1u) != 0 ? 0xEDB88320u ^ (v >> 1) : v >> 1;
            entries[i] = v;
        }
    }
};
constexpr Table kTable;
}  // namespace

uint32_t Crc32(uint32_t crc, const void* data, size_t size) {
    const uint8_t* p = static_cast<const uint8_t*>(data);
    crc = ~crc;
    for (size_t i = 0; i < size; ++i) crc = kTable.entries[(crc ^ p[i]) & 255u] ^ (crc >> 8);
    return ~crc;
}

ChecksumBuf::pos_type ChecksumBuf::Moved(pos_type to) {
    if (to != pos_type(off_type(-1))) at_ = int64_t(off_type(to));
    return to;
}

ChecksumBuf::pos_type ChecksumBuf::seekoff(off_type by, std::ios_base::seekdir from, std::ios_base::openmode) {
    return Moved(from_.pubseekoff(by, from, std::ios_base::in));
}

ChecksumBuf::pos_type ChecksumBuf::seekpos(pos_type to, std::ios_base::openmode) {
    return Moved(from_.pubseekpos(to, std::ios_base::in));
}

std::streamsize ChecksumBuf::xsgetn(char* to, std::streamsize size) {
    if (at_ > done_ && at_ - done_ <= kShortJump) {
        ReadUpTo(at_, nullptr);
        from_.pubseekpos(pos_type(off_type(at_)), std::ios_base::in);
    }
    const std::streamsize got = std::max<std::streamsize>(0, from_.sgetn(to, size));
    if (at_ <= done_ && at_ + int64_t(got) > done_) {  // the part that was not read before
        const int64_t known = done_ - at_;
        crc_ = Crc32(crc_, to + known, size_t(int64_t(got) - known));
        done_ = at_ + int64_t(got);
    }
    at_ += int64_t(got);
    return got;
}

bool ChecksumBuf::ReadUpTo(int64_t end, const std::atomic<bool>* keepGoing) {
    char part[4096];  // small: this runs on a thread with a small stack
    from_.pubseekpos(pos_type(off_type(done_)), std::ios_base::in);
    while (done_ < end) {
        if (keepGoing && !*keepGoing) return false;
        const std::streamsize got = from_.sgetn(part, std::streamsize(std::min<int64_t>(sizeof part, end - done_)));
        if (got <= 0) return false;
        crc_ = Crc32(crc_, part, size_t(got));
        done_ += int64_t(got);
    }
    return true;
}

bool ChecksumBuf::Finish(const std::atomic<bool>* keepGoing, FileCheck& check) {
    ReadUpTo(std::numeric_limits<int64_t>::max(), keepGoing);
    if (keepGoing && !*keepGoing) return false;
    check = {uint64_t(done_), crc_, true};
    return true;
}

}  // namespace monad
