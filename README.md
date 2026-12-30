# `yOS`

A real-time operating system for the Raspberry Pi Pico, written from scratch (`y` + `OS` = `yOS`).

## Introduction

yOS runs on the RP2040 (ARM Cortex-M0+) with no vendor SDK and no RTOS library. Everything from the second-stage bootloader up is my own code, in C and a little assembly.

What it does:

- **Boots itself:** its own 256-byte second-stage bootloader, linker script, vector table and reset handler, then brings the clocks up from the 12 MHz crystal to 125 MHz.
- **Preemptive real-time scheduling:** 8 fixed priorities with O(1) task selection from a ready bitmap, context switching in PendSV, round-robin within a priority, sleeping and periodic tasks.
- **A protected kernel:** tasks run unprivileged and enter the kernel only through 30 `svc` system calls that check every pointer. A task that crashes is killed and the rest of the system keeps running.
- **Synchronization:** semaphores with timeouts and mutexes with priority inheritance, which cuts a high-priority task's wait in the inversion test from 140 ms to 40 ms.
- **Virtual memory without an MMU:** each task gets a 64 KB address space with 1 KB pages and software page tables, plus demand paging, swap, and FIFO or clock page replacement.
- **Memory protection:** MPU regions confine each task to its own code, stack and a shared data area, and red zones catch stack overflows.
- **A UART shell:** a line editor with history, plus `ps`, `run`, `kill` and 14 demo programs.

## Getting started

#### Project setup

You need `arm-none-eabi-gcc`, CMake 3.21+, Ninja and Node.js.

```bash
$ git clone https://github.com/YosefMimarbasi/yOS
$ cd yOS
$ cd scripts/sim && npm install && cd ../..
```

#### Build

```bash
$ cmake --preset default
$ cmake --build --preset default
```

The build produces `build/yos.elf`, `build/yos.bin` and `build/yos.uf2`.

#### Run on a Raspberry Pi Pico

1. Hold BOOTSEL while plugging the Pico into USB. It shows up as a drive called `RPI-RP2`.
2. Copy `build/yos.uf2` onto that drive. The Pico reboots into yOS.
3. Connect a USB-to-serial adapter (or the Raspberry Pi Debug Probe) to GPIO0 (TX), GPIO1 (RX) and GND, and open it at 115200 8N1 to reach the shell.

#### Run in the emulator

No Pico needed: the same image runs unmodified in the [rp2040js](https://github.com/wokwi/rp2040js) emulator.

```bash
$ node scripts/sim/run.mjs build/yos.uf2    # interactive shell; Ctrl-C quits
$ node scripts/sim/test.mjs                 # runs the end-to-end tests
```

Where the emulator code comes from (`scripts/sim/`):

- The RP2040 emulator itself is [rp2040js](https://github.com/wokwi/rp2040js) by Wokwi (MIT License), installed from npm.
- `bootrom.mjs` is Raspberry Pi's RP2040 boot ROM ([pico-bootrom](https://github.com/raspberrypi/pico-bootrom), BSD-3-Clause), as converted to a JavaScript module by the rp2040js project.
- `run.mjs` and `test.mjs`, which load yOS into rp2040js, work around the places where the emulator differs from the real chip, and run the tests, were written with generative AI.

## Example

> The shell and its demo programs are in [`src/shell/`](./src/shell/) and [`src/apps/`](./src/apps/).

```
yOS booting
  clk_sys: 125000000 Hz
Starting the scheduler.

yOS shell. Type 'help' for a list of commands.
yOS> inversion
[inversion] inheritance OFF: H waited 140 ms for the mutex
[inversion] inheritance ON : H waited 40 ms for the mutex
yOS> run thrash 24
[thrash] working set 24 pages, 16 frames: 120 faults in 120 accesses (100%)
yOS> run crash
*** HARD FAULT *** in task 4 'crash'
Task killed; the rest of the system keeps running.
```

## References

- [**RP2040 Datasheet**](https://datasheets.raspberrypi.com/rp2040/rp2040-datasheet.pdf)
- [**Raspberry Pi Pico Datasheet**](https://datasheets.raspberrypi.com/pico/pico-datasheet.pdf)
- [**ARM® v6-M Architecture Reference Manual**](https://developer.arm.com/documentation/ddi0419/latest)
- [**rp2040js emulator**](https://github.com/wokwi/rp2040js)

## License

[![License: MIT](https://img.shields.io/badge/license-MIT-blue)](./LICENSE)

yOS is released under the [MIT License](./LICENSE). You can use, copy, modify and share it, including in commercial projects, as long as you keep the copyright notice and license text. It comes with no warranty.

Feel free to build your own version of yOS.
