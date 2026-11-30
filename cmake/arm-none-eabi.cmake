# CMake toolchain file: cross-compile for a bare-metal ARM Cortex-M0+.
#
# "Cross-compiling" means the compiler runs on your PC (x86) but produces code
# for a different CPU (ARM). "none-eabi" = no operating system underneath.

set(CMAKE_SYSTEM_NAME Generic)        # no OS on the target
set(CMAKE_SYSTEM_PROCESSOR arm)

set(CMAKE_C_COMPILER   arm-none-eabi-gcc)
set(CMAKE_ASM_COMPILER arm-none-eabi-gcc)
set(CMAKE_OBJCOPY      arm-none-eabi-objcopy)
set(CMAKE_SIZE         arm-none-eabi-size)

# CMake normally test-links a tiny program to check the compiler works. That
# would fail here (there is no OS or C library to link against), so only
# test-compile into a static library.
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
