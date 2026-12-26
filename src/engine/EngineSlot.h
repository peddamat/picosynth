// Fixed, aligned double-buffer storage for any VoiceEngine, plus retirement notification.
#pragma once
#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "engine/DaisyDrumVoice.h"
#include "engine/DaisyVoice.h"
#include "engine/Dx7Voice.h"
#include "engine/KitVoice.h"
#include "engine/PlaitsVoice.h"
#include "engine/PolyVoice.h"
#include "engine/SampleVoice.h"
#include "engine/VoiceEngine.h"

namespace monad {

namespace detail {
template <typename... Ts>
struct MaxLayout;

template <typename T>
struct MaxLayout<T> {
    static constexpr size_t kSize = sizeof(T);
    static constexpr size_t kAlign = alignof(T);
};

template <typename T, typename... Rest>
struct MaxLayout<T, Rest...> {
    static constexpr size_t kSize =
        sizeof(T) > MaxLayout<Rest...>::kSize ? sizeof(T) : MaxLayout<Rest...>::kSize;
    static constexpr size_t kAlign =
        alignof(T) > MaxLayout<Rest...>::kAlign ? alignof(T) : MaxLayout<Rest...>::kAlign;
};

constexpr size_t MaxSize(size_t a, size_t b) { return a > b ? a : b; }
}  // namespace detail

// List every shipping VoiceEngine here as new engines land.
using AllEngines =
    detail::MaxLayout<DaisyVoice, PlaitsVoice, DaisyDrumVoice, Dx7Voice, SampleVoice, KitVoice, PolyVoice>;

// At least 16-byte aligned for NEON/SSE and Plaits/MSFA scratch buffers.
constexpr size_t kEngineStorageAlign =
    detail::MaxSize(16, detail::MaxSize(alignof(std::max_align_t), AllEngines::kAlign));
constexpr size_t kEngineStorageSize =
    (detail::MaxSize(512, AllEngines::kSize) + kEngineStorageAlign - 1) / kEngineStorageAlign *
    kEngineStorageAlign;

static_assert(std::is_base_of<VoiceEngine, DaisyVoice>::value, "DaisyVoice must inherit VoiceEngine");
static_assert(sizeof(DaisyVoice) <= kEngineStorageSize, "EngineStorage is too small for DaisyVoice");
static_assert(alignof(DaisyVoice) <= kEngineStorageAlign, "DaisyVoice alignment exceeds EngineStorage");
static_assert(std::is_base_of<VoiceEngine, PlaitsVoice>::value, "PlaitsVoice must inherit VoiceEngine");
static_assert(sizeof(PlaitsVoice) <= kEngineStorageSize, "EngineStorage is too small for PlaitsVoice");
static_assert(alignof(PlaitsVoice) <= kEngineStorageAlign, "PlaitsVoice alignment exceeds EngineStorage");
static_assert(std::is_base_of<VoiceEngine, DaisyDrumVoice>::value, "DaisyDrumVoice must inherit VoiceEngine");
static_assert(sizeof(DaisyDrumVoice) <= kEngineStorageSize, "EngineStorage is too small for DaisyDrumVoice");
static_assert(alignof(DaisyDrumVoice) <= kEngineStorageAlign, "DaisyDrumVoice alignment exceeds EngineStorage");
static_assert(std::is_base_of<VoiceEngine, Dx7Voice>::value, "Dx7Voice must inherit VoiceEngine");
static_assert(sizeof(Dx7Voice) <= kEngineStorageSize, "EngineStorage is too small for Dx7Voice");
static_assert(alignof(Dx7Voice) <= kEngineStorageAlign, "Dx7Voice alignment exceeds EngineStorage");
static_assert(std::is_base_of<VoiceEngine, SampleVoice>::value, "SampleVoice must inherit VoiceEngine");
static_assert(sizeof(SampleVoice) <= kEngineStorageSize, "EngineStorage is too small for SampleVoice");
static_assert(alignof(SampleVoice) <= kEngineStorageAlign, "SampleVoice alignment exceeds EngineStorage");

static_assert(std::is_base_of<VoiceEngine, KitVoice>::value, "KitVoice must inherit VoiceEngine");
static_assert(sizeof(KitVoice) <= kEngineStorageSize, "EngineStorage is too small for KitVoice");
static_assert(alignof(KitVoice) <= kEngineStorageAlign, "KitVoice alignment exceeds EngineStorage");
static_assert(std::is_base_of<VoiceEngine, PolyVoice>::value, "PolyVoice must inherit VoiceEngine");
static_assert(sizeof(PolyVoice) <= kEngineStorageSize, "EngineStorage is too small for PolyVoice");
static_assert(alignof(PolyVoice) <= kEngineStorageAlign, "PolyVoice alignment exceeds EngineStorage");

struct EngineStorage {
    alignas(kEngineStorageAlign) std::byte data[kEngineStorageSize];
};

// Audio thread -> input thread confirmation that an old engine buffer is no longer in use.
struct RetireEvent {
    uint8_t track;
    uint8_t bank;
};

}  // namespace monad
