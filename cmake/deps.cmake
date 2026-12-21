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
    ${daisysp_SOURCE_DIR}/Source/Effects/wavefolder.cpp
    ${daisysp_SOURCE_DIR}/Source/Filters/svf.cpp
    ${daisysp_SOURCE_DIR}/Source/Synthesis/oscillator.cpp
    ${daisysp_SOURCE_DIR}/Source/Synthesis/variableshapeosc.cpp
    ${daisysp_SOURCE_DIR}/Source/Utility/dcblock.cpp)
target_include_directories(daisysp_used SYSTEM PUBLIC
    ${daisysp_SOURCE_DIR}/Source ${daisysp_SOURCE_DIR}/Source/Utility)
target_compile_features(daisysp_used PUBLIC cxx_std_17)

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
