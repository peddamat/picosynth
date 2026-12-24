// Size and CRC-32 of a file, which tell a project whether a sample is still the one it was made with.
#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <streambuf>

namespace monad {

struct FileCheck {
    uint64_t bytes = 0;
    uint32_t crc = 0;
    bool known = false;

    bool operator==(const FileCheck& o) const { return known == o.known && bytes == o.bytes && crc == o.crc; }
    bool operator!=(const FileCheck& o) const { return !(*this == o); }
};

// The CRC-32 of ZIP and PNG, so any archive tool can confirm it. Start with 0, and go on with the last result.
uint32_t Crc32(uint32_t crc, const void* data, size_t size);

// Sits between a reader and its file and checksums what passes through, so that a file is read from the card
// once and not twice. The readers jump over parts of a file. Short jumps are read here right away, and Finish
// reads what is still missing at the end. Only for istream::read and seekg, not for reading single characters.
class ChecksumBuf : public std::streambuf {
public:
    explicit ChecksumBuf(std::streambuf& from) : from_(from) {}

    // False if keepGoing turned false before the end of the file.
    bool Finish(const std::atomic<bool>* keepGoing, FileCheck& check);

protected:
    std::streamsize xsgetn(char* to, std::streamsize size) override;
    pos_type seekoff(off_type by, std::ios_base::seekdir from, std::ios_base::openmode which) override;
    pos_type seekpos(pos_type to, std::ios_base::openmode which) override;

private:
    pos_type Moved(pos_type to);
    // Reads on from done_ up to `end`. False at the end of the file, or if keepGoing turned false.
    bool ReadUpTo(int64_t end, const std::atomic<bool>* keepGoing);

    std::streambuf& from_;
    int64_t at_ = 0;    // where the reader is
    int64_t done_ = 0;  // everything before this is in crc_
    uint32_t crc_ = 0;
};

}  // namespace monad
