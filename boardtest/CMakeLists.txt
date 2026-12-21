# Milestone 2a: measures the Luckfox before more engines are ported. Linux only.
FetchContent_Declare(eurorack
    GIT_REPOSITORY https://github.com/pichenettes/eurorack.git
    GIT_TAG f4cfa7697095a28d292bff758beb51deb49b5a86
    GIT_SUBMODULES stmlib
    SOURCE_SUBDIR do-not-add)
FetchContent_Declare(tinysoundfont
    GIT_REPOSITORY https://github.com/schellingb/TinySoundFont.git
    GIT_TAG a3621a19c6504885cd9583e6e26c35bc954fc8ec
    SOURCE_SUBDIR do-not-add)
FetchContent_Declare(msfa
    GIT_REPOSITORY https://github.com/google/music-synthesizer-for-android.git
    GIT_TAG f67d41d313b7dc85f6fb99e79e515cc9d208cfff
    SOURCE_SUBDIR do-not-add)
FetchContent_Declare(tinyalsa
    GIT_REPOSITORY https://github.com/tinyalsa/tinyalsa.git
    GIT_TAG 1c5fb68ced57d838f2b7ecd0c00bc1fefc9ab60d
    SOURCE_SUBDIR do-not-add)
FetchContent_MakeAvailable(eurorack tinysoundfont msfa tinyalsa)

# Plaits' envelopes are timed in blocks of kBlockSize. We run blocks of 16, not 12.
set(_h ${eurorack_SOURCE_DIR}/plaits/dsp/dsp.h)
file(READ ${_h} _text)
string(REPLACE "const size_t kBlockSize = 12;" "const size_t kBlockSize = 16;" _new "${_text}")
if(NOT _new STREQUAL _text)
    file(WRITE ${_h} "${_new}")
endif()

# MSFA's own min and max clash with the standard ones in newer compilers.
set(_h ${msfa_SOURCE_DIR}/app/src/main/jni/dx7note.cc)
file(READ ${_h} _text)
string(REPLACE "using namespace std;" "" _new "${_text}")
if(NOT _new STREQUAL _text)
    file(WRITE ${_h} "${_new}")
endif()

set(E ${eurorack_SOURCE_DIR})
file(GLOB_RECURSE PLAITS ${E}/plaits/dsp/*.cc)
file(GLOB_RECURSE CLOUDS ${E}/clouds/dsp/*.cc)
set(M ${msfa_SOURCE_DIR}/app/src/main/jni)
set(D ${daisysp_SOURCE_DIR}/Source)
add_library(bench_dsp STATIC
    ${PLAITS} ${E}/plaits/resources.cc ${CLOUDS} ${E}/clouds/resources.cc
    ${E}/stmlib/dsp/units.cc ${E}/stmlib/dsp/atan.cc ${E}/stmlib/utils/random.cc
    ${M}/dx7note.cc ${M}/env.cc ${M}/exp2.cc ${M}/fm_core.cc ${M}/fm_op_kernel.cc ${M}/freqlut.cc ${M}/lfo.cc
    ${M}/patch.cc ${M}/pitchenv.cc ${M}/resofilter.cc ${M}/ringbuffer.cc ${M}/sin.cc ${M}/synth_unit.cc
    ${D}/Drums/analogbassdrum.cpp ${D}/Drums/analogsnaredrum.cpp ${D}/Drums/hihat.cpp
    LoadPlaits.cpp LoadClouds.cpp LoadMsfa.cpp LoadTsf.cpp LoadDaisy.cpp)
target_include_directories(bench_dsp PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_include_directories(bench_dsp SYSTEM PRIVATE ${E} ${M} ${tinysoundfont_SOURCE_DIR})
target_compile_definitions(bench_dsp PRIVATE TEST)  # Mutable's switch for "not on the original chip"
target_compile_options(bench_dsp PRIVATE -O3 -ffast-math -w
    "SHELL:-include cstddef -include cstdio")  # headers that older compilers pulled in by themselves
target_link_libraries(bench_dsp PUBLIC monad_core)

add_executable(boardtest main.cpp System.cpp AudioOut.cpp
    ${tinyalsa_SOURCE_DIR}/src/pcm.c ${tinyalsa_SOURCE_DIR}/src/pcm_hw.c
    NoPlugins.c)
target_include_directories(boardtest SYSTEM PRIVATE ${tinyalsa_SOURCE_DIR}/include ${tinyalsa_SOURCE_DIR}/src)
target_compile_options(boardtest PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-Wall> $<$<COMPILE_LANGUAGE:C>:-w>)
target_link_libraries(boardtest PRIVATE bench_dsp)
