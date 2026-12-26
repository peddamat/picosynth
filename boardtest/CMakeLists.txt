# Milestone 2a: measures the Luckfox before more engines are ported. Linux only.
set(E ${eurorack_SOURCE_DIR})
add_library(bench_dsp STATIC
    LoadPlaits.cpp LoadClouds.cpp LoadMsfa.cpp LoadTsf.cpp LoadDaisy.cpp LoadSampler.cpp
    LoadSounds.cpp)
target_include_directories(bench_dsp PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_include_directories(bench_dsp SYSTEM PRIVATE ${E})
target_compile_definitions(bench_dsp PRIVATE TEST)  # Mutable's switch for "not on the original chip"
target_compile_options(bench_dsp PRIVATE -O3 -ffast-math -w
    "SHELL:-include cstddef -include cstdio")  # headers that older compilers pulled in by themselves
target_link_libraries(bench_dsp PUBLIC monad_core)

add_executable(boardtest main.cpp System.cpp AudioOut.cpp Mk3Test.cpp RoleTest.cpp
    ${PROJECT_SOURCE_DIR}/src/hal/linux/Mk3Usb.cpp)
target_compile_options(boardtest PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-Wall> $<$<COMPILE_LANGUAGE:C>:-w>)
target_link_libraries(boardtest PRIVATE bench_dsp monad_linux_io tinyalsa_static)
