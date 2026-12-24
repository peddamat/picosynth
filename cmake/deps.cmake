# Third-party code, pinned. Downloaded on the first configure.
include(FetchContent)
set(FETCHCONTENT_QUIET OFF)
# PortAudio 19.7 asks for a CMake older than CMake 4 supports.
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)

# --- DaisySP. Just the classes in use, so SOURCE_SUBDIR skips its own build. No submodules:
# the only one holds DaisySP's LGPL code, which we do not use.
FetchContent_Declare(daisysp
    GIT_REPOSITORY https://github.com/electro-smith/DaisySP.git
    GIT_TAG 2c72eaf9eac5fc0dca1919d65d606da907832618
    GIT_SUBMODULES ""
    SOURCE_SUBDIR do-not-add)
FetchContent_MakeAvailable(daisysp)

# DaisySP's fmin/fmax use ARMv8 instructions on every ARM CPU. The Cortex-A7 is ARMv7 and would
# stop with an illegal instruction, so restrict them to CPUs that have them.
set(_dsp_h ${daisysp_SOURCE_DIR}/Source/Utility/dsp.h)
file(READ ${_dsp_h} _text)
string(REPLACE "#ifdef __arm__" "#if defined(__arm__) && defined(__ARM_FEATURE_NUMERIC_MAXMIN)" _patched "${_text}")
if(NOT _patched STREQUAL _text)
    file(WRITE ${_dsp_h} "${_patched}")
endif()
if(NOT _patched MATCHES "__ARM_FEATURE_NUMERIC_MAXMIN")
    message(FATAL_ERROR "The DaisySP ARMv7 patch no longer applies")
endif()

add_library(daisysp_used STATIC
    ${daisysp_SOURCE_DIR}/Source/Drums/analogbassdrum.cpp
    ${daisysp_SOURCE_DIR}/Source/Drums/analogsnaredrum.cpp
    ${daisysp_SOURCE_DIR}/Source/Drums/hihat.cpp
    ${daisysp_SOURCE_DIR}/Source/Effects/wavefolder.cpp
    ${daisysp_SOURCE_DIR}/Source/Filters/svf.cpp
    ${daisysp_SOURCE_DIR}/Source/Synthesis/oscillator.cpp
    ${daisysp_SOURCE_DIR}/Source/Synthesis/variableshapeosc.cpp
    ${daisysp_SOURCE_DIR}/Source/Utility/dcblock.cpp)
target_include_directories(daisysp_used SYSTEM PUBLIC
    ${daisysp_SOURCE_DIR}/Source ${daisysp_SOURCE_DIR}/Source/Utility)
target_compile_features(daisysp_used PUBLIC cxx_std_17)

# --- Mutable Instruments Plaits (MIT) + stmlib (MIT).
FetchContent_Declare(eurorack
    GIT_REPOSITORY https://github.com/pichenettes/eurorack.git
    GIT_TAG f4cfa7697095a28d292bff758beb51deb49b5a86
    GIT_SUBMODULES stmlib
    SOURCE_SUBDIR do-not-add)
FetchContent_MakeAvailable(eurorack)

# Plaits' envelopes are timed in blocks of kBlockSize (16 instead of 12) and its pitch table
# compensates for STM32's 47872.34 Hz I2S clock, which plays 4.6 cents flat at a true 48 kHz.
set(_plaits_dsp_h ${eurorack_SOURCE_DIR}/plaits/dsp/dsp.h)
file(READ ${_plaits_dsp_h} _text)
string(REPLACE "const size_t kBlockSize = 12;" "const size_t kBlockSize = 16;" _patched "${_text}")
string(REPLACE "static const float kCorrectedSampleRate = 47872.34f;"
               "static const float kCorrectedSampleRate = 48000.0f;" _patched "${_patched}")
if(NOT _patched STREQUAL _text)
    file(WRITE ${_plaits_dsp_h} "${_patched}")
endif()
if(NOT _patched MATCHES "const size_t kBlockSize = 16;")
    message(FATAL_ERROR "The Plaits kBlockSize = 16 patch no longer applies")
endif()
if(NOT _patched MATCHES "static const float kCorrectedSampleRate = 48000\\.0f;")
    message(FATAL_ERROR "The Plaits kCorrectedSampleRate = 48000 patch no longer applies")
endif()

# MSVC does not recognize GCC's __attribute__(...).
set(_stmlib_h ${eurorack_SOURCE_DIR}/stmlib/stmlib.h)
file(READ ${_stmlib_h} _text)
if(NOT _text MATCHES "define __attribute__\\(x\\)")
    string(REPLACE
"#define STMLIB_STMLIB_H_"
"#define STMLIB_STMLIB_H_
#ifdef _MSC_VER
#ifndef __attribute__
#define __attribute__(x)
#endif
#endif"
        _patched "${_text}")
    if(NOT _patched STREQUAL _text)
        file(WRITE ${_stmlib_h} "${_patched}")
    endif()
else()
    set(_patched "${_text}")
endif()
if(NOT _patched MATCHES "define __attribute__\\(x\\)")
    message(FATAL_ERROR "The stmlib MSVC __attribute__ patch no longer applies")
endif()

# MSVC rejects non-extern explicit specialization declarations in algorithms.h (GCC rejects extern).
set(_plaits_algos_h ${eurorack_SOURCE_DIR}/plaits/dsp/fm/algorithms.h)
file(READ ${_plaits_algos_h} _text)
if(NOT _text MATCHES "_MSC_VER")
    string(REPLACE
"/* static */
template<> const uint8_t Algorithms<4>::opcodes_[][4];  // From DX100

/* static */
template<> const Algorithms<4>::RendererSpecs Algorithms<4>::renderers_[];

/* static */
template<> const uint8_t Algorithms<6>::opcodes_[][6];  // From DX7

/* static */
template<> const Algorithms<6>::RendererSpecs Algorithms<6>::renderers_[];"
"#ifndef _MSC_VER
/* static */
template<> const uint8_t Algorithms<4>::opcodes_[][4];  // From DX100

/* static */
template<> const Algorithms<4>::RendererSpecs Algorithms<4>::renderers_[];

/* static */
template<> const uint8_t Algorithms<6>::opcodes_[][6];  // From DX7

/* static */
template<> const Algorithms<6>::RendererSpecs Algorithms<6>::renderers_[];
#endif"
        _patched "${_text}")
    if(NOT _patched STREQUAL _text)
        file(WRITE ${_plaits_algos_h} "${_patched}")
    endif()
else()
    set(_patched "${_text}")
endif()
if(NOT _patched MATCHES "_MSC_VER")
    message(FATAL_ERROR "The Plaits algorithms.h MSVC patch no longer applies")
endif()

# MSVC rejects zero-length array lookup_table_i32_table[] = {}.
set(_plaits_res_cc ${eurorack_SOURCE_DIR}/plaits/resources.cc)
file(READ ${_plaits_res_cc} _text)
string(REPLACE
"const int32_t* const lookup_table_i32_table[] = {
};"
"const int32_t* const lookup_table_i32_table[] = {
  nullptr,
};"
    _patched "${_text}")
if(NOT _patched STREQUAL _text)
    file(WRITE ${_plaits_res_cc} "${_patched}")
endif()
if(_patched MATCHES "lookup_table_i32_table\\[\\] = \\{\\n\\};")
    message(FATAL_ERROR "The Plaits resources.cc MSVC patch no longer applies")
endif()

file(GLOB_RECURSE _plaits_dsp_sources ${eurorack_SOURCE_DIR}/plaits/dsp/*.cc)
add_library(plaits_used STATIC
    ${_plaits_dsp_sources}
    ${eurorack_SOURCE_DIR}/plaits/resources.cc
    ${eurorack_SOURCE_DIR}/stmlib/dsp/units.cc
    ${eurorack_SOURCE_DIR}/stmlib/dsp/atan.cc
    ${eurorack_SOURCE_DIR}/stmlib/utils/random.cc)
target_include_directories(plaits_used SYSTEM PUBLIC ${eurorack_SOURCE_DIR})
target_compile_definitions(plaits_used PUBLIC TEST)  # Mutable's switch for "not on the original chip"
target_compile_features(plaits_used PUBLIC cxx_std_17)
if(MSVC)
    target_compile_definitions(plaits_used PUBLIC _USE_MATH_DEFINES NOMINMAX)
    target_compile_options(plaits_used PRIVATE /w /FIcstddef /FIcstdio)
else()
    # Headers that older compilers pulled in implicitly.
    target_compile_options(plaits_used PRIVATE -O3 -ffast-math -w "SHELL:-include cstddef -include cstdio")
endif()

# --- Mutable Instruments Clouds (MIT), from the same repository.
# Its window.h lost "done_ = false" in a clean-up of double assignments. Without it no window ever plays
# and STRETCH stays silent.
set(_clouds_window_h ${eurorack_SOURCE_DIR}/clouds/dsp/window.h)
file(READ ${_clouds_window_h} _text)
string(REPLACE "    phase_ = 0;\n    regenerated_ = false;" "    phase_ = 0;\n    done_ = false;\n    regenerated_ = false;"
    _patched "${_text}")
if(NOT _patched STREQUAL _text)
    file(WRITE ${_clouds_window_h} "${_patched}")
endif()
if(NOT _patched MATCHES "phase_ = 0;\n    done_ = false;")
    message(FATAL_ERROR "The Clouds window.h patch no longer applies")
endif()
# Its correlator shifts a 32-bit word by 32 when the bit offset is 0. That is undefined: ARM gives the 0 it
# needs, but x86 does not shift at all, so the simulator could pick other STRETCH matches than the board.
set(_clouds_correlator ${eurorack_SOURCE_DIR}/clouds/dsp/correlator.cc)
file(READ ${_clouds_correlator} _text)
string(REPLACE ">> (32 - offset_bits)" ">> 1 >> (31 - offset_bits)" _patched "${_text}")
if(NOT _patched STREQUAL _text)
    file(WRITE ${_clouds_correlator} "${_patched}")
endif()
if(NOT _patched MATCHES ">> 1 >> \\(31 - offset_bits\\)")
    message(FATAL_ERROR "The Clouds correlator.cc patch no longer applies")
endif()
file(GLOB_RECURSE _clouds_sources ${eurorack_SOURCE_DIR}/clouds/dsp/*.cc)
add_library(clouds_used STATIC ${_clouds_sources} ${eurorack_SOURCE_DIR}/clouds/resources.cc)
target_link_libraries(clouds_used PUBLIC plaits_used)  # stmlib, include folder and definitions
if(MSVC)
    target_compile_options(clouds_used PRIVATE /w /FIcstddef /FIcstdio)
else()
    target_compile_options(clouds_used PRIVATE -O3 -ffast-math -w "SHELL:-include cstddef -include cstdio")
endif()

# --- Google MSFA DX7 engine (Apache 2.0).
FetchContent_Declare(msfa
    GIT_REPOSITORY https://github.com/google/music-synthesizer-for-android.git
    GIT_TAG f67d41d313b7dc85f6fb99e79e515cc9d208cfff
    SOURCE_SUBDIR do-not-add)
FetchContent_MakeAvailable(msfa)

# MSFA's own min and max clash with the standard ones in newer compilers.
set(_msfa_dx7note ${msfa_SOURCE_DIR}/app/src/main/jni/dx7note.cc)
file(READ ${_msfa_dx7note} _text)
string(REPLACE "using namespace std;" "" _patched "${_text}")
if(NOT _patched STREQUAL _text)
    file(WRITE ${_msfa_dx7note} "${_patched}")
endif()
if(_patched MATCHES "using namespace std;")
    message(FATAL_ERROR "The MSFA dx7note.cc patch no longer applies")
endif()

# MSVC rejects #warning and lacks GCC's __sync_synchronize().
set(_msfa_synth_h ${msfa_SOURCE_DIR}/app/src/main/jni/synth.h)
file(READ ${_msfa_synth_h} _text)
string(REPLACE
"#ifndef SynthMemoryBarrier
#warning Memory barrier is not enabled
#define SynthMemoryBarrier()
#endif"
"#if !defined(SynthMemoryBarrier) && defined(_MSC_VER)
#include <intrin.h>
#define SynthMemoryBarrier() _ReadWriteBarrier()
#endif
#ifndef SynthMemoryBarrier
#define SynthMemoryBarrier()
#endif"
    _patched "${_text}")
if(NOT _patched STREQUAL _text)
    file(WRITE ${_msfa_synth_h} "${_patched}")
endif()
if(NOT _patched MATCHES "_ReadWriteBarrier")
    message(FATAL_ERROR "The MSFA synth.h memory-barrier patch no longer applies")
endif()

# MSVC lacks POSIX nanosleep() in ringbuffer.cc.
set(_msfa_ringbuffer ${msfa_SOURCE_DIR}/app/src/main/jni/ringbuffer.cc)
file(READ ${_msfa_ringbuffer} _text)
set(_patched "${_text}")
if(NOT _patched MATCHES "<chrono>")
    string(REPLACE
"#include <string.h>"
"#include <string.h>
#include <chrono>
#include <thread>"
        _patched "${_patched}")
endif()
string(REPLACE
"      struct timespec sleepTime;
      sleepTime.tv_sec = 0;
      sleepTime.tv_nsec = 1000000;
      nanosleep(&sleepTime, NULL);"
"      std::this_thread::sleep_for(std::chrono::milliseconds(1));"
    _patched "${_patched}")
if(NOT _patched STREQUAL _text)
    file(WRITE ${_msfa_ringbuffer} "${_patched}")
endif()
if(_patched MATCHES "nanosleep")
    message(FATAL_ERROR "The MSFA ringbuffer.cc nanosleep patch no longer applies")
endif()

set(_m ${msfa_SOURCE_DIR}/app/src/main/jni)
add_library(msfa_used STATIC
    ${_m}/dx7note.cc ${_m}/env.cc ${_m}/exp2.cc ${_m}/fm_core.cc ${_m}/fm_op_kernel.cc
    ${_m}/freqlut.cc ${_m}/lfo.cc ${_m}/patch.cc ${_m}/pitchenv.cc ${_m}/resofilter.cc
    ${_m}/ringbuffer.cc ${_m}/sin.cc ${_m}/synth_unit.cc)
target_include_directories(msfa_used SYSTEM PUBLIC ${_m})
target_compile_features(msfa_used PUBLIC cxx_std_17)
if(MSVC)
    target_compile_definitions(msfa_used PUBLIC _USE_MATH_DEFINES NOMINMAX)
    target_compile_options(msfa_used PRIVATE /w /FIcstddef /FIcstdint /FIcstdio)
else()
    target_compile_options(msfa_used PRIVATE -O3 -ffast-math -w "SHELL:-include cstddef -include cstdint -include cstdio")
endif()

# --- TinySoundFont (MIT).
FetchContent_Declare(tinysoundfont
    GIT_REPOSITORY https://github.com/schellingb/TinySoundFont.git
    GIT_TAG a3621a19c6504885cd9583e6e26c35bc954fc8ec
    SOURCE_SUBDIR do-not-add)
FetchContent_MakeAvailable(tinysoundfont)

# It turns 16-bit samples into floats when it loads a file. Keep them 16-bit, in half the RAM, and scale
# them while playing. One silent sample goes after the last, because interpolation reads one too far.
set(_tsf_h ${tinysoundfont_SOURCE_DIR}/tsf.h)
file(READ ${_tsf_h} _patched)
function(patch_tsf from to)
    string(FIND "${_patched}" "${from}" _at)
    if(_at EQUAL -1)
        message(FATAL_ERROR "The TinySoundFont 16-bit patch no longer applies: ${from}")
    endif()
    string(REPLACE "${from}" "${to}" _patched "${_patched}")
    set(_patched "${_patched}" PARENT_SCOPE)
endfunction()
if(NOT _patched MATCHES "monad: 16-bit samples")
    patch_tsf("float* fontSamples;" "short* fontSamples; /* monad: 16-bit samples */")
    patch_tsf("float* input = f->fontSamples;" "const short* input = f->fontSamples;")
    patch_tsf("val = (input[pos] * (1.0f - alpha) + input[nextPos] * alpha);"
              "val = (input[pos] * (1.0f - alpha) + input[nextPos] * alpha) * (1.0f / 32767.0f);")
    patch_tsf("(float*)TSF_MALLOC(*pSmplCount * sizeof(float));"
              "(float*)TSF_MALLOC(((size_t)*pSmplCount + 1) * sizeof(short));")
    patch_tsf("for (res = *pFloatBuffer, out = res + *pSmplCount, in = (short*)res + *pSmplCount; out != res;)"
              "((short*)*pFloatBuffer)[*pSmplCount] = 0; (void)res; (void)out; (void)in;")
    patch_tsf("*(--out) = (float)(*(--in) / 32767.0);" "")
    patch_tsf("res->fontSamples = floatBuffer;" "res->fontSamples = (short*)floatBuffer;")
    file(WRITE ${_tsf_h} "${_patched}")
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    FetchContent_Declare(tinyalsa
        GIT_REPOSITORY https://github.com/tinyalsa/tinyalsa.git
        GIT_TAG 0310596b6a50ac413fb8bfaa66385c4f01e8debb
        SOURCE_SUBDIR do-not-add)
    FetchContent_MakeAvailable(tinyalsa)

    add_library(tinyalsa_static STATIC
        ${tinyalsa_SOURCE_DIR}/src/pcm.c
        ${tinyalsa_SOURCE_DIR}/src/pcm_hw.c
        ${CMAKE_SOURCE_DIR}/src/hal/linux/TinyAlsaNoPlugins.c)
    target_include_directories(tinyalsa_static SYSTEM PUBLIC
        ${tinyalsa_SOURCE_DIR}/include ${tinyalsa_SOURCE_DIR}/src)
    target_compile_options(tinyalsa_static PRIVATE -w)
endif()

if(MONAD_DESKTOP)
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
    set(SDL_TEST OFF CACHE BOOL "" FORCE)
    set(SDL2_DISABLE_INSTALL ON CACHE BOOL "" FORCE)
    set(SDL2_DISABLE_UNINSTALL ON CACHE BOOL "" FORCE)
    FetchContent_Declare(sdl2
        GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
        GIT_TAG release-2.32.10
        GIT_SHALLOW ON)

    set(PA_BUILD_SHARED OFF CACHE BOOL "" FORCE)
    set(PA_BUILD_STATIC ON CACHE BOOL "" FORCE)
    set(PA_DLL_LINK_WITH_STATIC_RUNTIME OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(portaudio
        GIT_REPOSITORY https://github.com/PortAudio/portaudio.git
        GIT_TAG v19.7.0
        GIT_SHALLOW ON)
    FetchContent_MakeAvailable(sdl2 portaudio)
endif()
