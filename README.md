# yOS

a preemptive real-time os for the raspberry pi pico (rp2040, cortex-m0+), written from scratch in c and a little assembly. no vendor sdk, no rtos library: everything from the second-stage bootloader up lives here.

![latest session](https://img.shields.io/github/v/tag/YosefMimarbasi/yOS?label=latest%20session&color=6b1e22) ![progress](https://img.shields.io/badge/progress-1%2F12-6b1e22)

## the line of reasoning

i'm building it one layer at a time. each session fixes the problem the last one left, and each push adds the next one.

1. ✅ **boot chain**: nothing runs until flash is readable and the cpu knows where to start → own 256-byte boot2 with the crc the boot rom checks, linker script, vector table, reset handler, led blink.
2. ⬜ **clocks and uart**: a blinking led says nothing about timing and you can't see inside → 12 mhz crystal → pll → 125 mhz, pl011 uart console, kprintf, microsecond timer.
3. ⬜ **interrupts**: polling burns the cpu and a crash just hangs silently → systick, nvic, interrupt-driven uart rx, a hardfault handler that prints the faulting pc.
4. ⬜ **tasks**: one loop can't do two things at once → task control blocks, context switch in pendsv on separate stacks, round-robin.
5. ⬜ **real-time scheduling**: round-robin ignores urgency → 8 fixed priorities, o(1) pick via a ready bitmap, sorted sleep list, periodic tasks with jitter measurement.
6. ⬜ **system calls and privilege**: any task can trash the kernel → tasks run unprivileged, the kernel is entered only through svc (30 calls, every pointer checked), a crashing task is killed and the rest keep running.
7. ⬜ **synchronization**: shared resources plus priorities means priority inversion → semaphores with timeouts, mutexes with transitive priority inheritance (high-priority wait 140 ms → 40 ms), blocking console i/o.
8. ⬜ **the shell**: you can't poke at a running kernel → line editor with history, ps/run/kill, 14 demo apps.
9. ⬜ **virtual memory i**: the m0+ has no mmu, but tasks still need isolation and more memory than they own → per-task 64 kb address spaces, 1 kb pages, software page tables, demand paging, segfaults.
10. ⬜ **virtual memory ii**: physical frames run out → swap with dirty write-back, fifo and clock replacement switchable live, a thrashing experiment.
11. ⬜ **memory protection**: software checks can be bypassed by a stray pointer → mpu regions confining tasks to their code, stack and a shared data area, stack red zones.
12. ⬜ **wrap-up**: an os nobody can debug or flash is a toy → docs, fault-to-source-line debugging, notes for a real pico.

## what it does right now (session 1)

real output from the emulator at this commit:

```
[sim       0.0 ms] LED off (GPIO25)
[sim       0.0 ms] LED ON (GPIO25)
[sim      16.0 ms] LED off (GPIO25)
[sim      32.0 ms] LED ON (GPIO25)
[sim      48.0 ms] LED off (GPIO25)
[sim      64.0 ms] LED ON (GPIO25)
[sim      80.0 ms] LED off (GPIO25)
[sim      96.0 ms] LED ON (GPIO25)
```

## run it

tools: `arm-none-eabi-gcc`, cmake 3.21+, ninja, node.js.

```
cmake --preset default
cmake --build --preset default
node scripts/sim/test.mjs                 # every test so far
node scripts/sim/run.mjs build/yos.uf2    # live, ctrl-c quits
```

it runs unmodified in the [rp2040js](https://github.com/wokwi/rp2040js) emulator (no pico needed). `build/yos.uf2` also drags onto a real pico in bootsel mode.

mit license.
