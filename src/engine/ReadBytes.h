// Little-endian helpers for the file readers.
#pragma once
#include <cstddef>
#include <cstdint>
#include <istream>

namespace monad {

inline uint32_t U16(const uint8_t* p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8; }
inline uint32_t U32(const uint8_t* p) { return U16(p) | U16(p + 2) << 16; }

inline bool ReadExactly(std::istream& in, uint8_t* to, size_t size) {
    in.read(reinterpret_cast<char*>(to), std::streamsize(size));
    return size_t(in.gcount()) == size;
}

}  // namespace monad
