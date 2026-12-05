---
title: "Lab 8 - JTAG debugging on ESP32-S3 (built-in USB-JTAG)"
author: "Johan Torstensson"
date: "2026-12-05"
---

# 1. What this is

Step-by-step source debugging of the Freenove ESP32-S3: set breakpoints, single-step,
read variables and registers live. The ESP32-S3 has a **built-in USB-Serial-JTAG**
peripheral, so **no external JTAG probe is needed** - the same native-USB port carries
both the serial console (CDC) and the JTAG debug channel at once.

> **Nothing gets damaged.** JTAG only reads and controls the CPU over its debug port.
> The *only* permanent/irreversible operation in this area is burning eFuses
> (`espefuse ... burn`). Debugging never burns fuses - stay away from that command and
> there is nothing you cannot undo.

# 2. Hardware / prerequisites

- Connect via the **native-USB port** (the ESP32-S3's own USB, GPIO19 = D-, GPIO20 = D+),
  **not** the UART bridge you normally flash through.
- **GPIO19 / GPIO20 must be free** - they are the USB data lines. Lab 8 is fine
  (I2C on GPIO1/2, role jumpers on GPIO41/42, PIR, INA226). Verify nothing in a given
  sketch reassigns 19/20.
- Windows only: the first time, bind a WinUSB driver to the **"USB JTAG/serial debug
  unit"** with **Zadig** (https://zadig.akeo.ie) - otherwise OpenOCD cannot open the
  device. One-time step. Linux/macOS need nothing (add a udev rule on Linux if denied).

# 3. PlatformIO configuration

Add to the env in `platformio.ini`:

```ini
[env:esp32-s3-devkitc-1]
; ... existing board/framework lines ...
build_type       = debug          ; compile -Og -g: variables stay visible
debug_tool       = esp-builtin    ; the S3's internal USB-JTAG
debug_init_break = tbreak setup   ; halt at setup() on launch
; debug_speed    = 40000          ; uncomment if the link is flaky (kHz)
```

- **`build_type = debug`** matters: a normal `release` build optimises variables away,
  so stepping shows `<optimized out>`. Debug keeps them readable.
- `debug_tool = esp-builtin` selects the on-chip JTAG - no `upload_protocol` change
  needed for debugging.

# 4. Running a session

**VS Code (PlatformIO IDE):**
1. Open the project, pick the env.
2. Run and Debug -> **Start Debugging** (F5).
3. PlatformIO builds, flashes, and halts at `setup()`.
4. Set breakpoints by clicking the gutter; use Step Over (F10) / Step Into (F11),
   and watch variables in the Variables / Watch panes.

**Command line (same toolchain, for reference):**
```
pio debug --interface=gdb -x .pioinit
```

# 5. What you can inspect

- Local and global variables, struct fields (e.g. the INA226 `bus_V` / `current` / `power`).
- CPU registers and the call stack.
- Memory and peripheral registers.
- Breakpoints: the S3 has **2 hardware breakpoints** (flash). Plenty for stepping;
  if you exceed 2 at once, GDB reports it rather than failing silently.

# 6. Caveats (expected behaviour, not faults)

1. **Wi-Fi drops while the CPU is halted.** A breakpoint stops the core, so the radio
   association and any TCP/echo session disconnect, and the task watchdog may fire or
   reset the board on continue. This is normal. For calm stepping, debug the
   **INA226 demo** (Serial-only, no radio) - nothing to disconnect.
2. **Timing changes.** Single-stepping is not real time; interrupt/timer-driven code
   behaves differently when halted. Use it to inspect state, not to measure timing.
3. **Native USB is busy.** Debug over the native-USB port; keep the UART bridge for a
   second serial view if you want both.

# 7. Recommended first target

Start on the **INA226 demo** (`lab8_ina226_demo.cpp`):
- No Wi-Fi, so no watchdog/disconnect noise.
- Good variables to watch: `inaAddr` (confirm 0x44 after `findIna()`), `sraw`/`braw`
  raw registers, and the computed `current` / `busV` / `power` in `loop()`.
- Breakpoint on the `Serial.printf(...)` line in `loop()` and step back up to see how
  the raw two's-complement `sraw` becomes signed current.

Then move to the full firmware when you need to inspect role selection
(`isEchoServer` / `isBoardC` / `pirActive`) or the echo path - accepting the Wi-Fi
caveat above.
