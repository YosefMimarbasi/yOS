#!/usr/bin/env node
// run.mjs - boot a yOS firmware image in the rp2040js RP2040 emulator.
//
// Interactive:  node scripts/sim/run.mjs build/yos.uf2
//               (your keystrokes go to UART0 RX; Ctrl-C quits)
// Debugging:    node scripts/sim/run.mjs build/yos.uf2 --gdb   (EXPERIMENTAL:
//               rp2040js's GDB server dropped the connection on "continue"
//               with the Windows arm-none-eabi-gdb in testing)
//               then: arm-none-eabi-gdb build/yos.elf -ex "target remote :3333"
// Scripted:     node scripts/sim/run.mjs build/yos.uf2 --script tests/shell.test
//
// Script files are plain text, one directive per line:
//   > text      type "text" followed by Enter into the UART
//   ? text      wait until "text" appears in the UART output (fails after --timeout)
//   ~ text      like "?", but the text may appear anywhere in the output so
//               far (use it when several tasks print in no fixed order)
//   @ text      wait until a simulator event such as "LED ON" happens
//   wait N      let N milliseconds of simulated time pass
//   # ...       comment
import fs from 'node:fs';
import { Simulator } from 'rp2040js';
import { GDBTCPServer } from 'rp2040js/gdb-tcp-server';
import { bootromB1 } from './bootrom.mjs';

const FLASH_BASE = 0x10000000;
const LED_PIN = 25;
const NS_PER_CYCLE = 8; // 125 MHz
const WALL_LIMIT_MS = 60000; // a scripted test must finish within 60 s of real time
const wallStart = performance.now();

// ---------------------------------------------------------------- arguments
const args = process.argv.slice(2);
const opt = { image: null, gdb: false, script: null, timeoutMs: 5000, quiet: false, useBootrom: false };
for (let i = 0; i < args.length; i++) {
  const a = args[i];
  if (a === '--gdb') opt.gdb = true;
  else if (a === '--script') opt.script = args[++i];
  else if (a === '--timeout') opt.timeoutMs = Number(args[++i]);
  else if (a === '--quiet') opt.quiet = true;
  else if (a === '--bootrom') opt.useBootrom = true;
  else if (!opt.image) opt.image = a;
  else { console.error(`unknown argument: ${a}`); process.exit(2); }
}
if (!opt.image) {
  console.error('usage: node run.mjs <image.uf2|image.bin> [--gdb] [--script file] [--timeout ms] [--bootrom]');
  process.exit(2);
}

// ---------------------------------------------------------------- set up the chip
const sim = new Simulator();
const mcu = sim.rp2040;
mcu.logger = { debug() {}, info() {}, warn() {}, error: (tag, msg) => log(`emulator error: ${msg}`) };
mcu.loadBootrom(bootromB1); // resets the core: PC = boot ROM reset vector, flash = 0xFF
loadImage(opt.image);
if (!opt.useBootrom) {
  // The emulator cannot run the boot ROM's flash-probing code (it ends up in
  // the ROM's idle loop), so by default we do the ROM's last step ourselves:
  // start executing boot2 at the beginning of flash. On a real Pico the ROM
  // copies boot2 to SRAM, verifies its CRC, and jumps to it.
  mcu.core.PC = FLASH_BASE;
}

// On a real Cortex-M0+, an undefined instruction (UDF) or a breakpoint (BKPT)
// with no debugger attached raises a HardFault. rp2040js just stops instead,
// so emulate the real behaviour: back up to the faulting instruction and
// enter the HardFault exception (number 3). (--gdb replaces this handler so
// that GDB breakpoints still work.)
mcu.onBreak = () => {
  mcu.core.PC -= mcu.core.breakRewind;
  mcu.core.exceptionEntry(3);
};

// Privilege checking. On real hardware, unprivileged code that touches the
// System Control Space (SysTick, NVIC, SCB, MPU at 0xE000E000) takes a
// HardFault. rp2040js does not check, so we do: the access is suppressed and
// a HardFault is raised once the instruction finishes (see advance()).
let pendingFaultPC = null;
const THREAD_MODE = 0;
const isCps = (op) => op === 0xb672 || op === 0xb662; // CPSID i / CPSIE i
for (const op of ['readUint32', 'writeUint32']) {
  const original = mcu.ppb[op].bind(mcu.ppb);
  mcu.ppb[op] = (offset, value) => {
    const core = mcu.core;
    if (core.nPRIV && core.currentMode === THREAD_MODE) {
      pendingFaultPC = (core.PC - 2) >>> 0; // all M0+ loads/stores are 16-bit
      return 0;
    }
    return original(offset, value);
  };
}

function loadImage(path) {
  const data = fs.readFileSync(path);
  if (path.endsWith('.uf2')) {
    for (let off = 0; off + 512 <= data.length; off += 512) {
      const block = data.subarray(off, off + 512);
      if (block.readUInt32LE(0) !== 0x0a324655 || block.readUInt32LE(508) !== 0x0ab16f30) {
        throw new Error(`bad UF2 block at offset ${off}`);
      }
      const addr = block.readUInt32LE(12);
      const size = block.readUInt32LE(16);
      mcu.flash.set(block.subarray(32, 32 + size), addr - FLASH_BASE);
    }
  } else {
    mcu.flash.set(data, 0); // raw binary, linked at 0x10000000
  }
}

// ---------------------------------------------------------------- outputs
const simMs = () => sim.clock.nanos / 1e6;
function log(msg) {
  if (!opt.quiet) process.stderr.write(`\x1b[36m[sim ${simMs().toFixed(1).padStart(9)} ms] ${msg}\x1b[0m\n`);
}

let output = '';
let events = ''; // simulator events (LED changes), for "@" directives
mcu.uart[0].onByte = (b) => {
  const ch = String.fromCharCode(b);
  output += ch;
  if (!opt.script || !opt.quiet) process.stdout.write(ch);
};
mcu.gpio[LED_PIN].addListener((state) => {
  if (state === 0 || state === 1) {
    const ev = `LED ${state ? 'ON' : 'off'}`;
    events += ev + '\n';
    log(`${ev} (GPIO${LED_PIN})`);
  }
});

// ---------------------------------------------------------------- run modes
if (opt.script) runScript(opt.script);
else runInteractive();

// Replace the emulator's own run loop with one built on advance() (which
// fixes the WFI wake-up bug below) and paced so that simulated time never
// runs ahead of real time; otherwise a 1-second sleep would finish instantly.
sim.execute = function execute() {
  this.stopped = false;
  const realStart = performance.now();
  const simStart = this.clock.nanos;
  const step = () => {
    if (this.stopped) return;
    const behind = simStart + (performance.now() - realStart) * 1e6 - this.clock.nanos;
    if (behind > 0) advance(Math.min(behind, 20e6));
    this.executeTimer = setTimeout(step, 1);
  };
  step();
};

function runInteractive() {
  if (opt.gdb) {
    const gdb = new GDBTCPServer(sim, 3333);
    // The default logger throws on errors, so a GDB disconnect would kill
    // the emulator. Log instead.
    gdb.logger = { debug() {}, info() {}, warn() {}, error: (tag, msg) => log(`gdb: ${msg}`) };
    log(`GDB server listening on port ${gdb.port}; CPU halted until GDB says "continue"`);
  } else {
    sim.execute();
  }
  if (process.stdin.isTTY) process.stdin.setRawMode(true);
  process.stdin.on('data', (buf) => {
    for (const b of buf) {
      if (b === 3) { // Ctrl-C
        process.stdout.write('\n');
        process.exit(0);
      }
      mcu.uart[0].feedByte(b);
    }
  });
}

// Advance simulated time by `ns`, executing instructions (or skipping idle time
// while the CPU sleeps in WFI). Stops early if `until()` becomes true.
function advance(ns, until = () => false) {
  const end = sim.clock.nanos + ns;
  let n = 0;
  const core = mcu.core;
  while (sim.clock.nanos < end) {
    if (core.waiting) {
      let d = Math.max(sim.clock.nanosToNextAlarm, 1000); // at least 1 us per step
      if (!(d > 0) || d > end - sim.clock.nanos) d = end - sim.clock.nanos;
      sim.clock.tick(d);
      // rp2040js bug: SysTick and PendSV mark themselves pending but never
      // wake a core sleeping in WFI (only peripheral IRQs do). Real hardware
      // always wakes, so check for a pending exception ourselves.
      if (core.interruptsUpdated && core.checkForInterrupts()) core.waiting = false;
    } else if (core.nPRIV && core.currentMode === THREAD_MODE && isCps(mcu.readUint16(core.PC & ~1))) {
      // rp2040js gap: on real hardware CPSID/CPSIE are ignored (no-ops) in
      // unprivileged code, so a user task cannot mask interrupts. Skip it.
      core.PC += 2;
      sim.clock.tick(NS_PER_CYCLE);
    } else {
      sim.clock.tick(core.executeInstruction() * NS_PER_CYCLE);
      if (pendingFaultPC !== null) {
        core.PC = pendingFaultPC; // stacked PC = the offending instruction
        pendingFaultPC = null;
        core.exceptionEntry(3);
      }
    }
    if ((++n & 0x3ff) === 0) {
      if (until()) return true;
      if (opt.script && performance.now() - wallStart > WALL_LIMIT_MS) {
        console.error(`\nFAIL: test still running after ${WALL_LIMIT_MS / 1000} s of real time`);
        process.exit(1);
      }
    }
  }
  return until();
}

function runScript(path) {
  const lines = fs.readFileSync(path, 'utf8').split(/\r?\n/);
  let consumed = 0;   // output before this index has already been matched
  let evConsumed = 0; // same, for events
  for (const [i, raw] of lines.entries()) {
    const line = raw.trimEnd();
    if (!line || line.startsWith('#')) continue;
    if (line.startsWith('> ')) {
      for (const ch of line.slice(2) + '\r') mcu.uart[0].feedByte(ch.charCodeAt(0));
      // Give the firmware time to read the bytes before more arrive.
      advance(5e6);
    } else if (line.startsWith('? ')) {
      const want = line.slice(2);
      const found = advance(opt.timeoutMs * 1e6, () => output.indexOf(want, consumed) >= 0);
      if (!found) {
        console.error(`\nFAIL ${path}:${i + 1}: did not see "${want}" within ${opt.timeoutMs} ms`);
        process.exit(1);
      }
      consumed = output.indexOf(want, consumed) + want.length;
    } else if (line.startsWith('~ ')) {
      const want = line.slice(2);
      if (!advance(opt.timeoutMs * 1e6, () => output.includes(want))) {
        console.error(`\nFAIL ${path}:${i + 1}: did not see "${want}" within ${opt.timeoutMs} ms`);
        process.exit(1);
      }
    } else if (line.startsWith('@ ')) {
      const want = line.slice(2);
      const found = advance(opt.timeoutMs * 1e6, () => events.indexOf(want, evConsumed) >= 0);
      if (!found) {
        console.error(`\nFAIL ${path}:${i + 1}: event "${want}" did not happen within ${opt.timeoutMs} ms`);
        process.exit(1);
      }
      evConsumed = events.indexOf(want, evConsumed) + want.length;
    } else if (line.startsWith('wait ')) {
      advance(Number(line.slice(5)) * 1e6);
    } else {
      console.error(`${path}:${i + 1}: unknown directive: ${line}`);
      process.exit(2);
    }
  }
  console.error(`\nPASS ${path}`);
  process.exit(0);
}
