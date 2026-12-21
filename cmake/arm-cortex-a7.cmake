# Luckfox Pico Mini B (RV1103, Cortex-A7). Use with:
#   cmake -B build-arm -DCMAKE_TOOLCHAIN_FILE=cmake/arm-cortex-a7.cmake -DMONAD_DESKTOP=OFF
# For the Luckfox SDK compiler add -DCROSS=arm-rockchip830-linux-uclibcgnueabihf
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR arm)
set(CROSS arm-linux-gnueabihf CACHE STRING "Compiler prefix")
set(CMAKE_TRY_COMPILE_PLATFORM_VARIABLES CROSS)
set(CMAKE_C_COMPILER ${CROSS}-gcc)
set(CMAKE_CXX_COMPILER ${CROSS}-g++)
set(CMAKE_C_FLAGS_INIT "-mcpu=cortex-a7 -mfpu=neon-vfpv4 -mfloat-abi=hard")
set(CMAKE_CXX_FLAGS_INIT "-mcpu=cortex-a7 -mfpu=neon-vfpv4 -mfloat-abi=hard")
set(CMAKE_EXE_LINKER_FLAGS_INIT "-static")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
