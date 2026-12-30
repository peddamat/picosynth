cmake_minimum_required(VERSION 3.16)
project(monad-pico VERSION 0.9.0 LANGUAGES C CXX)

option(MONAD_DESKTOP "Build the SDL2 + PortAudio simulator" ON)
option(MONAD_TESTS "Build the tests" ON)
option(MONAD_TSAN "Build with ThreadSanitizer" OFF)
option(MONAD_BOARDTEST "Build the Luckfox board test (Linux only)" OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MONAD_TSAN)
    add_compile_options(-fsanitize=thread -g)
    add_link_options(-fsanitize=thread)
endif()

if(MINGW)
    add_link_options(-static)  # programs run without MinGW's own DLLs
endif()

# Before the dependencies, so that they get both too.
option(MONAD_CCACHE "Use ccache when it is installed" ON)
find_program(CCACHE_PROGRAM ccache)
if(MONAD_CCACHE AND CCACHE_PROGRAM)
    set(CMAKE_C_COMPILER_LAUNCHER ${CCACHE_PROGRAM})
    set(CMAKE_CXX_COMPILER_LAUNCHER ${CCACHE_PROGRAM})
endif()
if(MSVC)
    add_compile_options(/MP)  # --parallel alone compiles one file at a time within a target
endif()

include(cmake/deps.cmake)
find_package(Threads REQUIRED)

include(cmake/embed_text.cmake)
set(FACTORY_SOUNDS_CPP ${CMAKE_CURRENT_BINARY_DIR}/FactorySounds.cpp)
monad_embed_sounds(${CMAKE_CURRENT_SOURCE_DIR}/presets/factory.sounds ${FACTORY_SOUNDS_CPP})

# Everything that also runs on the Luckfox.
set(DSP_SOURCES src/engine/AudioCore.cpp src/engine/CloudsFx.cpp src/engine/Colour.cpp src/engine/DaisyDrumVoice.cpp
                src/engine/DaisyVoice.cpp
                src/engine/Dx7Voice.cpp src/engine/KitVoice.cpp src/engine/Limiter.cpp src/engine/Params.cpp
                src/engine/gpl/KitCircuits.cpp
                src/engine/PlaitsVoice.cpp src/engine/PolyVoice.cpp
                src/engine/Recorder.cpp src/engine/SampleVoice.cpp src/engine/Sequencer.cpp src/engine/SoundFont.cpp
                src/engine/StereoDelay.cpp src/engine/Throws.cpp src/engine/Tone.cpp src/engine/TrackStrip.cpp)
add_library(monad_core STATIC
    ${DSP_SOURCES}
    src/app/App.cpp src/app/AppNames.cpp src/app/AutomationPage.cpp src/app/Checksum.cpp src/app/CopyHold.cpp
    src/app/ClearHold.cpp
    src/app/MixHold.cpp src/app/PageHold.cpp src/app/Project.cpp src/app/ProjectV1.cpp src/app/AppFiles.cpp src/app/Export.cpp
    src/app/StemRender.cpp src/app/Recovery.cpp src/app/SampleLoader.cpp src/app/SettingsPage.cpp src/app/ShiftPage.cpp
    src/app/DemoCopy.cpp src/app/DeviceSettings.cpp src/app/MidiInput.cpp src/app/SoundPage.cpp src/app/EnginePopup.cpp
    src/app/ProjectAudition.cpp src/app/Recording.cpp src/ui/RecordingView.cpp src/app/UseLog.cpp
    src/app/Learn.cpp src/app/Lessons.cpp src/ui/LearnView.cpp src/ui/PanelMap.cpp
    src/app/Versions.cpp src/app/AppMissing.cpp src/app/SimilarNames.cpp
    src/app/Brain.cpp
    src/app/Arpeggio.cpp src/ui/ArpView.cpp src/ui/StripView.cpp
    src/app/Sampling.cpp src/ui/SamplingView.cpp
    ${FACTORY_SOUNDS_CPP}
    src/engine/Dx7Bank.cpp src/engine/EnginePatch.cpp src/engine/Harmony.cpp src/engine/Kit.cpp src/engine/Macros.cpp src/engine/Sample.cpp src/engine/WavReader.cpp
    src/hal/AudioFallback.cpp src/hal/Lights.cpp
    src/ui/BrowserView.cpp src/ui/DirtyRects.cpp src/ui/FileView.cpp src/ui/FontData.cpp src/ui/Framebuffer.cpp
    src/ui/MacroView.cpp src/ui/MixView.cpp src/ui/CopyView.cpp src/ui/EngineView.cpp src/ui/EraseView.cpp src/ui/MuteView.cpp src/ui/PadView.cpp
    src/ui/PatternView.cpp src/ui/PerformView.cpp src/ui/SamplerView.cpp src/ui/SeqView.cpp src/ui/SoundView.cpp
    src/ui/AutomationView.cpp src/ui/ShiftButtons.cpp src/ui/ShiftPads.cpp src/ui/ShiftView.cpp src/ui/SongView.cpp
    src/ui/StepView.cpp
    src/ui/Actions.cpp src/ui/Theme.cpp src/ui/TransportView.cpp src/ui/Ui.cpp src/ui/VersionsView.cpp
    src/ui/NameEdit.cpp src/ui/NameView.cpp src/ui/SnapshotView.cpp src/ui/MessageView.cpp src/ui/MissingView.cpp
    src/ui/SettingsView.cpp)
target_include_directories(monad_core PUBLIC src)
target_include_directories(monad_core SYSTEM PRIVATE ${tinysoundfont_SOURCE_DIR})
target_link_libraries(monad_core PUBLIC daisysp_used clouds_used plaits_used msfa_used Threads::Threads)
if(MSVC)
    target_compile_options(monad_core PRIVATE /W4)
    target_compile_definitions(monad_core PUBLIC _CRT_SECURE_NO_WARNINGS NOMINMAX)
else()
    target_compile_options(monad_core PRIVATE -Wall -Wextra -Wshadow)
    # Relaxed math lets GCC use NEON for floats. DSP files only. NaN checks elsewhere stay valid.
    set(RELAXED -O3 -ffast-math)
    set_source_files_properties(${DSP_SOURCES} PROPERTIES COMPILE_OPTIONS "${RELAXED}")
    target_compile_options(daisysp_used PRIVATE ${RELAXED})
endif()

# For the About page. The log of HEAD changes with each commit and checkout, and then CMake runs again.
set(MONAD_COMMIT "" CACHE STRING "Commit shown on the About page (default: asks git)")
set(COMMIT "${MONAD_COMMIT}")
if(NOT COMMIT)
    execute_process(COMMAND git -C ${CMAKE_CURRENT_SOURCE_DIR} rev-parse --short=9 HEAD
                    OUTPUT_VARIABLE COMMIT OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    execute_process(COMMAND git -C ${CMAKE_CURRENT_SOURCE_DIR} rev-parse --absolute-git-dir
                    OUTPUT_VARIABLE GIT_FOLDER OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    if(EXISTS "${GIT_FOLDER}/logs/HEAD")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${GIT_FOLDER}/logs/HEAD")
    endif()
endif()
set_source_files_properties(src/hal/desktop/main.cpp src/hal/linux/main.cpp PROPERTIES COMPILE_DEFINITIONS
                            "MONAD_VERSION=\"${PROJECT_VERSION}\";MONAD_COMMIT=\"${COMMIT}\"")

if(MONAD_DESKTOP)
    add_executable(monad-pico
        src/hal/desktop/main.cpp src/hal/desktop/PortAudioBackend.cpp src/hal/desktop/PortAudioInput.cpp src/hal/desktop/SdlMk3.cpp)
    target_link_libraries(monad-pico PRIVATE monad_core SDL2::SDL2-static portaudio_static)
    target_include_directories(monad-pico PRIVATE ${portaudio_SOURCE_DIR}/include)
    if(NOT MSVC)
        target_compile_options(monad-pico PRIVATE -Wall -Wextra)
    endif()
endif()

if(MONAD_BOARDTEST)
    add_subdirectory(boardtest)
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    # Shared by the program and the tests, so each file compiles once.
    add_library(monad_linux_io OBJECT src/hal/linux/Mk3Protocol.cpp src/hal/linux/WebMk3.cpp src/hal/linux/WebFiles.cpp
                src/hal/linux/MidiPort.cpp src/hal/linux/PipeAudio.cpp)
    target_link_libraries(monad_linux_io PUBLIC monad_core)
    target_compile_options(monad_linux_io PRIVATE -Wall -Wextra)

    option(MONAD_LINUX_WEB "Build the Linux ALSA + Web UI binary" ON)
    if(MONAD_LINUX_WEB)
        if(MONAD_DESKTOP)
            set(MONAD_LINUX_TARGET monad-pico-web)
        else()
            set(MONAD_LINUX_TARGET monad-pico)
        endif()
        add_executable(${MONAD_LINUX_TARGET}
            src/hal/linux/main.cpp src/hal/linux/AlsaBackend.cpp src/hal/linux/AlsaInput.cpp src/hal/linux/Mk3Usb.cpp)
        target_link_libraries(${MONAD_LINUX_TARGET} PRIVATE monad_linux_io monad_core tinyalsa_static)
        target_compile_options(${MONAD_LINUX_TARGET} PRIVATE -Wall -Wextra)
    endif()
endif()

if(MONAD_TESTS)
    enable_testing()
    set(MONAD_TEST_LIMIT 300)
    if(MONAD_TSAN)
        set(MONAD_TEST_LIMIT 900)  # ui_test takes 3 to 5 minutes on GitHub, depending on the machine
    endif()
    foreach(name ring_test audio_test sample_test ui_test app_test demo_test)
        add_executable(${name} tests/${name}.cpp)
        target_link_libraries(${name} PRIVATE monad_core)
        add_test(NAME ${name} COMMAND ${name})
        set_tests_properties(${name} PROPERTIES TIMEOUT ${MONAD_TEST_LIMIT})
    endforeach()
    target_compile_definitions(sample_test PRIVATE MONAD_TEST_PROJECTS="${CMAKE_CURRENT_SOURCE_DIR}/tests/projects")
    foreach(name audio_test app_test demo_test)
        target_compile_definitions(${name} PRIVATE MONAD_FACTORY_SAMPLES="${CMAKE_CURRENT_SOURCE_DIR}/presets/samples")
    endforeach()
    foreach(name app_test demo_test)
        target_compile_definitions(${name} PRIVATE MONAD_DEMOS="${CMAKE_CURRENT_SOURCE_DIR}/demos")
    endforeach()
    # Replacing malloc works with a shared glibc only.
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT CMAKE_CROSSCOMPILING AND NOT MONAD_TSAN)
        include(CheckSymbolExists)
        check_symbol_exists(__GLIBC__ "features.h" MONAD_HAVE_GLIBC)
        if(MONAD_HAVE_GLIBC)
            target_compile_definitions(audio_test PRIVATE MONAD_HOOK_MALLOC)
        endif()
    endif()
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        add_executable(web_test tests/web_test.cpp)
        target_link_libraries(web_test PRIVATE monad_linux_io)
        target_compile_options(web_test PRIVATE -Wall -Wextra)
        add_test(NAME web_test COMMAND web_test)
        set_tests_properties(web_test PROPERTIES TIMEOUT 60)

        add_executable(mk3_test tests/mk3_test.cpp)
        target_link_libraries(mk3_test PRIVATE monad_linux_io)
        target_compile_options(mk3_test PRIVATE -Wall -Wextra)
        add_test(NAME mk3_test COMMAND mk3_test)
        set_tests_properties(mk3_test PROPERTIES TIMEOUT 60)

        if(NOT CMAKE_CROSSCOMPILING AND NOT MONAD_TSAN)
            find_program(BUSYBOX busybox)  # the board's shell
            set(OVERLAY ${CMAKE_CURRENT_SOURCE_DIR}/image/overlay)
            foreach(test IN ITEMS start_script_test:etc/init.d/S99picosynth
                    usb_script_test:etc/init.d/S50usbdevice usb_port_test:usr/local/bin/usb-port)
                string(REPLACE ":" ";" test ${test})
                list(GET test 0 name)
                list(GET test 1 script)
                add_test(NAME ${name}
                         COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/tests/${name}.sh ${OVERLAY}/${script})
                set_tests_properties(${name} PROPERTIES TIMEOUT 120)
                if(BUSYBOX)
                    add_test(NAME ${name}_busybox
                             COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/tests/${name}.sh ${OVERLAY}/${script} "busybox sh")
                    set_tests_properties(${name}_busybox PROPERTIES TIMEOUT 120)
                endif()
            endforeach()
        endif()
    endif()
endif()
