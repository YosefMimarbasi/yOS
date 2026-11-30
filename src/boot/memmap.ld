/* memmap.ld - linker script: where every piece of the OS lives in memory.
 *
 * The compiler turns each .c file into machine code with "holes" for
 * addresses. The linker fills those holes, and this script tells it the
 * rules: what memory exists, and which section goes where.
 */

ENTRY(reset_handler)

MEMORY
{
    FLASH (rx)  : ORIGIN = 0x10000000, LENGTH = 2048K   /* W25Q16 on the Pico */
    RAM   (rwx) : ORIGIN = 0x20000000, LENGTH = 264K    /* all six SRAM banks */
}

/* The main stack (MSP) starts at the very top of RAM and grows down. It is
 * used during boot, and later by interrupt handlers and the kernel. */
__stack_top  = ORIGIN(RAM) + LENGTH(RAM);
__stack_size = 2K;

SECTIONS
{
    /* 0x10000000: the 256-byte second-stage bootloader. */
    .boot2 : {
        KEEP(*(.boot2))
    } > FLASH

    /* 0x10000100: the vector table (boot2 sets VTOR to this address). */
    .vectors : {
        KEEP(*(.vectors))
    } > FLASH

    /* Code and read-only data (string literals, const tables). */
    .text : {
        *(.text*)
        *(.rodata*)
        . = ALIGN(4);
    } > FLASH

    /* Initialised globals ("int x = 5;"). They live in RAM at run time
     * (">RAM") but their initial values are stored in flash ("AT>FLASH");
     * the reset handler copies them over before main() runs. */
    .data : {
        __data_start = .;
        *(.data*)
        . = ALIGN(4);
        __data_end = .;
    } > RAM AT > FLASH
    __data_load = LOADADDR(.data);
    __flash_end = __data_load + SIZEOF(.data);   /* end of everything in flash */

    /* Zero-initialised globals ("int y;"). Nothing to store in flash: the
     * reset handler simply zeroes this range. */
    .bss (NOLOAD) : {
        __bss_start = .;

        /* The one block of RAM that unprivileged tasks may share (session
         * 11). An MPU region must be a power of two in size and aligned to
         * its size, so it is exactly 1 KB, 1 KB-aligned. Being inside .bss,
         * it is zeroed at boot: user globals must start out as zero. */
        . = ALIGN(1024);
        __user_data_start = .;
        *(.user_data*)
        . = __user_data_start + 1024;
        __user_data_end = .;

        *(.bss*)
        *(COMMON)
        . = ALIGN(4);
        __bss_end = .;
    } > RAM

    /* Debug info and ARM attributes are kept in the ELF but not loaded. */
    .ARM.attributes 0 : { *(.ARM.attributes) }
}

ASSERT(SIZEOF(.boot2) == 256, "boot2 must be exactly 256 bytes")
ASSERT(ADDR(.vectors) == 0x10000100, "vector table must follow boot2")
ASSERT(__bss_end <= __stack_top - __stack_size, "RAM overflow: globals collide with the main stack")

