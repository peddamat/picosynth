# Milestone 2a: measures the Luckfox before more engines are ported. Linux only.
FetchContent_Declare(tinysoundfont
    GIT_REPOSITORY https://github.com/schellingb/TinySoundFont.git
    GIT_TAG a3621a19c6504885cd9583e6e26c35bc954fc8ec
    SOURCE_SUBDIR do-not-add)
FetchContent_MakeAvailable(tinysoundfont)

set(E ${eurorack_SOURCE_DIR})
file(GLOB_RECURSE CLOUDS ${E}/clouds/dsp/*.cc)
add_library(bench_dsp STATIC
    ${CLOUDS} ${E}/clouds/resources.cc
    LoadPlaits.cpp LoadClouds.cpp LoadMsfa.cpp LoadTsf.cpp LoadDaisy.cpp LoadSampler.cpp)
target_include_directories(bench_dsp PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_include_directories(bench_dsp SYSTEM PRIVATE ${E} ${tinysoundfont_SOURCE_DIR})
target_compile_definitions(bench_dsp PRIVATE TEST)  # Mutable's switch for "not on the original chip"
target_compile_options(bench_dsp PRIVATE -O3 -ffast-math -w
    "SHELL:-include cstddef -include cstdio")  # headers that older compilers pulled in by themselves
target_link_libraries(bench_dsp PUBLIC monad_core)

add_executable(boardtest main.cpp System.cpp AudioOut.cpp)
target_compile_options(boardtest PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-Wall> $<$<COMPILE_LANGUAGE:C>:-w>)
target_link_libraries(boardtest PRIVATE bench_dsp tinyalsa_static)
