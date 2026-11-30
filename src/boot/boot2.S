// boot2.S - second-stage bootloader (must fit in 252 bytes).
//
// The boot ROM copies these bytes from the start of flash to SRAM address
// 0x20041f00, checks their CRC, and jumps here. Our job:
//   1. Configure the SSI (the RP2040's flash interface) so that the external
//      flash chip shows up as ordinary readable memory at 0x10000000 ("XIP",
//      execute-in-place).
//   2. Point the CPU at our real vector table (flash + 0x100) and jump to the
//      reset handler listed there.
//
// We use the plainest flash command there is, 0x03 "READ DATA", which every
// SPI flash chip supports. It is slower than quad-SPI but needs no
// chip-specific setup, so it works on any RP2040 board.
//
// This code must be position independent: the boot ROM runs it from SRAM,
// while the --no-bootrom simulator mode runs it straight from flash. Only
// PC-relative loads ("ldr rX, =value") and absolute register addresses are used.

    .syntax unified
    .cpu cortex-m0plus
    .thumb

// --- SSI (Synopsys DW_apb_ssi) registers, RP2040 datasheet section 4.10 ---
    .equ XIP_SSI_BASE,   0x18000000
    .equ SSI_CTRLR0,     0x00   // frame format, data size, transfer mode
    .equ SSI_CTRLR1,     0x04   // number of data frames per transfer
    .equ SSI_SSIENR,     0x08   // enable (must be 0 while configuring)
    .equ SSI_BAUDR,      0x14   // SPI clock = clk_sys / BAUDR
    .equ SSI_SPI_CTRLR0, 0xf4   // XIP command, address length, etc.

// CTRLR0: standard 1-bit SPI, 32-bit data frames, "EEPROM read" mode
// (send command + address, then receive data).
    .equ CTRLR0_VAL, (0 << 21) | (31 << 16) | (3 << 8)
// SPI_CTRLR0: XIP command 0x03, 8-bit instruction, 24-bit address,
// instruction and address both sent on 1 wire.
    .equ SPI_CTRLR0_VAL, (0x03 << 24) | (2 << 8) | (6 << 2) | 0

    .equ XIP_BASE,  0x10000000
    .equ VTOR_ADDR, 0xe000ed08  // Vector Table Offset Register (SCB)

    .section .text
    .global _boot2_entry
    .type _boot2_entry, %function
    .thumb_func
_boot2_entry:
    ldr  r3, =XIP_SSI_BASE
    movs r1, #0
    str  r1, [r3, #SSI_SSIENR]   // 1. disable SSI so we may reconfigure it
    movs r1, #4
    str  r1, [r3, #SSI_BAUDR]    // 2. SPI clock = clk_sys / 4
    ldr  r1, =CTRLR0_VAL
    str  r1, [r3, #SSI_CTRLR0]   // 3. frame format
    ldr  r0, =(XIP_SSI_BASE + SSI_SPI_CTRLR0)
    ldr  r1, =SPI_CTRLR0_VAL
    str  r1, [r0]                // 4. which command XIP reads use
    movs r1, #0
    str  r1, [r3, #SSI_CTRLR1]   // 5. one 32-bit data frame per read
    movs r1, #1
    str  r1, [r3, #SSI_SSIENR]   // 6. enable SSI: flash is now memory-mapped

// Hand over to the main image, exactly as the CPU does after a reset:
// word 0 of the vector table is the initial stack pointer, word 1 is the
// address of the reset handler.
    ldr  r0, =(XIP_BASE + 0x100) // our vector table lives right after boot2
    ldr  r1, =VTOR_ADDR
    str  r0, [r1]                // VTOR = 0x10000100
    ldmia r0!, {r1, r2}          // r1 = initial SP, r2 = reset handler
    msr  msp, r1
    bx   r2

    .ltorg                       // literal pool for the "ldr rX, =" constants
