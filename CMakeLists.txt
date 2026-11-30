cmake_minimum_required(VERSION 3.21)
project(yos C ASM)

find_package(Python3 REQUIRED COMPONENTS Interpreter)

# Every file is compiled for the Cortex-M0+ using the 16-bit Thumb instruction
# set (the only one the M0+ understands).
set(CPU_FLAGS -mcpu=cortex-m0plus -mthumb)

# ---------------------------------------------------------------------------
# boot2: the 256-byte second-stage bootloader. Built on its own, converted to
# raw bytes, padded and checksummed, then linked into the start of the image.
# ---------------------------------------------------------------------------
add_executable(boot2 src/boot/boot2.S)
set_target_properties(boot2 PROPERTIES SUFFIX ".elf")
target_compile_options(boot2 PRIVATE ${CPU_FLAGS})
target_link_options(boot2 PRIVATE ${CPU_FLAGS} -nostdlib -Wl,-Ttext=0x20041f00 -Wl,-e,_boot2_entry)

set(BOOT2_BIN ${CMAKE_BINARY_DIR}/boot2.bin)
set(BOOT2_PADDED ${CMAKE_BINARY_DIR}/boot2_padded.S)
add_custom_command(
  OUTPUT ${BOOT2_PADDED}
  COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:boot2> ${BOOT2_BIN}
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/pad_checksum.py ${BOOT2_BIN} ${BOOT2_PADDED}
  DEPENDS boot2 ${CMAKE_SOURCE_DIR}/scripts/pad_checksum.py
  COMMENT "Padding and checksumming boot2")

# ---------------------------------------------------------------------------
# The OS image. Every .c / .S file under src/ is part of it (except boot2.S).
# ---------------------------------------------------------------------------
file(GLOB_RECURSE OS_SOURCES CONFIGURE_DEPENDS src/*.c src/*.S)
list(REMOVE_ITEM OS_SOURCES ${CMAKE_SOURCE_DIR}/src/boot/boot2.S)

set(LINKER_SCRIPT ${CMAKE_SOURCE_DIR}/src/boot/memmap.ld)

add_executable(yos ${OS_SOURCES} ${BOOT2_PADDED})
target_include_directories(yos PRIVATE src)
target_compile_options(yos PRIVATE
  ${CPU_FLAGS}
  -std=c11 -Og -g3
  -Wall -Wextra
  -ffreestanding                       # no hosted C library is available
  -fno-tree-loop-distribute-patterns   # never turn our loops into memcpy calls
  -ffunction-sections -fdata-sections  # lets the linker drop unused code
)
target_link_options(yos PRIVATE
  ${CPU_FLAGS}
  -nostdlib                            # we provide every function ourselves
  -T${LINKER_SCRIPT}
  -Wl,--gc-sections
  -Wl,-Map=${CMAKE_BINARY_DIR}/yos.map
  -Wl,--print-memory-usage
)
target_link_libraries(yos PRIVATE gcc)   # libgcc: division helpers etc.
set_target_properties(yos PROPERTIES SUFFIX ".elf" LINK_DEPENDS ${LINKER_SCRIPT})

# Produce a raw binary and a UF2 (for drag-and-drop onto a real Pico).
add_custom_command(TARGET yos POST_BUILD
  COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:yos> ${CMAKE_BINARY_DIR}/yos.bin
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/uf2conv.py
          ${CMAKE_BINARY_DIR}/yos.bin ${CMAKE_BINARY_DIR}/yos.uf2
  COMMENT "Creating yos.bin and yos.uf2")
