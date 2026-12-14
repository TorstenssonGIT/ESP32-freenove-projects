---
title: "Lab 8 - INA226 power demo (Board C)"
author: "Johan Torstensson"
date: "2026-12-08 (first version 2026-11-26)"
---

# 1. What it does

A minimal power-measurement demo: an **INA226** high-side current/power monitor
measures Board C's own **5 V supply** (the ESP32 plus the rest of the board — one
DHT11 and the I2C sensors) and prints **bus voltage, current and power** to the
Serial monitor once a second.

As simple as possible: Serial only, no LCD, no web page. It gives a real measured
number to replace the earlier *estimated* ~0.67 W, and extends the LCD backlight
power test with a direct instrument on the rail.

Firmware: `lab8_ina226_demo.cpp` (standalone sketch).

# 2. Hardware

- **INA226** breakout (I2C), high-side, in the 5 V feed to the board.
- **USB-A → USB-C cable**, USB 3.0 / 5 Gb/s (Linocell, Kjell art. 69519), with an
  inline USB **pass-through** to tap the 5 V.
- One shared **I2C bus** — the INA226 sits on the same SDA/SCL as the board's
  other I2C devices.

> **Current range (0.1 Ω shunt):** the INA226 shunt input is ±81.92 mV full-scale,
> so with 0.1 Ω it measures up to **±0.82 A**. A USB-A 3.0 host port supplies about
> **0.9 A** by spec (charging ports can do more), and the board draws well under
> that — so 0.1 Ω gives good resolution and headroom. If you ever expect more than
> ~0.8 A, fit a smaller shunt (e.g. 0.01 Ω → ±8 A) and set `R_SHUNT` accordingly.
> USB 3.0 SuperSpeed data must stay intact — another reason to use a pass-through,
> not a cut cable.

The board is powered over **USB-C from a USB hub** to the **Freenove ESP32-S3 kit**.
A USB-C cable also carries data (D+/D−/CC), so **nothing is cut**. Instead a USB-C
**pass-through** sits inline: data and GND go straight through, and only the **5 V**
is tapped out with two wires up to the INA226 (mounted on top), through the shunt,
and back. The INA226 is easy to remove, and the role jumpers stay in place.

Only the **current path** (VIN+/VIN−) is in the USB 5 V line; **all logic and ground
come from Board C**:

```
USB hub ──USB-C──[ pass-through ]──USB-C── Freenove ESP32-S3 kit
                      │ 5 V only tapped
                 VIN+ │ │ VIN−
             [ INA226 shunt in the 5 V path, on top ]

INA226 VBUS -> VIN−            (senses the board-side rail)
INA226 VCC  -> Board C 3V3
INA226 GND  -> Board C GND
INA226 SDA  -> Board C GPIO 1
INA226 SCL  -> Board C GPIO 2
```

The 5 V enters VIN+, flows through the shunt, leaves VIN− and continues down the
cable to the board, so all current the board draws is measured; data and GND pass
through untouched. The module's I2C address is set by its A0/A1 pins and is
**auto-detected** in the 0x40–0x4F range — on these boards it comes up at **0x44**.

![INA226 wiring — inline 5 V tap on the USB-C line, one shared I2C bus.](lab8_ina226_wiring.svg)

### Photos

![The inline 5 V tap: the USB-C cable's 5 V is broken out to two red wires into the INA226 IN+/IN−, data and GND left intact.](lab8_ina226_photo_of_usb_bypass.jpg)

![Echo node C (Freenove ESP32-S3) with the INA226 wired on the breadboard, powered through the tap.](lab8_ina226_photo_of_echo_c.jpg)

![The full demo rig — the three nodes, the LCD, and the INA226 power tap feeding node C.](lab8_ina226_photo_of_all_rigs.jpg)

# 3. Build & run

The main project (`lab8_bandwidth.cpp`) already has a `setup()/loop()`, so build
this as its **own** PlatformIO environment / sketch — don't compile both together.

1. Flash `lab8_ina226_demo.cpp` to Board C.
2. Open the Serial monitor at **115200 baud**.
3. Read one line per second.

# 4. Output

CSV, one row per second (easy to paste into a spreadsheet and plot):

```
ms,bus_V,current_mA,power_mW
1000,5.012,131.4,658.6
2000,5.010,129.8,650.3
...
```

| Field | Meaning |
|---|---|
| `ms` | milliseconds since boot |
| `bus_V` | measured 5 V rail voltage |
| `current_mA` | current the board draws |
| `power_mW` | `bus_V × current` |

On start it prints `INA226 ready` (or `INA226 NOT FOUND` if the bus/address is
wrong).

# 5. Confirm for your board

| Constant | Default | Note |
|---|---|---|
| `R_SHUNT` | `0.1` Ω | Most breakouts are 0.1 Ω — **check yours**; it scales the current directly. |
| I2C address | auto (0x40–0x4F) | Set by A0/A1; auto-scanned. These boards use **0x44**. |
| `SDA_PIN` / `SCL_PIN` | `1` / `2` | Match the board's I2C wiring. |
| `SAMPLE_MS` | `1000` | Report period. |

Current is read as `shunt_voltage / R_SHUNT` directly from the registers
(2.5 µV/LSB shunt, 1.25 mV/LSB bus), so no calibration register is programmed —
one fewer thing to get wrong for a demo.

> **LSB** = *Least Significant Bit* — the resolution, i.e. the value of one step in
> the register. "2.5 µV/LSB" means each count of the shunt register is 2.5 µV; "1.25
> mV/LSB" means the bus voltage is read in 1.25 mV steps.

# 6. Notes

- If `current_mA` reads negative, swap VIN+ / VIN- (shunt polarity).
- The `0x4527` config sets 16× averaging and continuous shunt+bus conversion —
  steady once-a-second readings.
- To log to file: capture the Serial output to a `.csv` and plot columns
  `bus_V` / `current_mA` / `power_mW` against `ms`.

# 7. Testing (hardware, 2026-11-30)

Verified on the real boards (node A and node C both carry an INA226).

- [x] **g++ syntax check** — exit 0.
- [x] **INA226 detected** — auto-scan found it at **0x44** (not 0x40; A0/A1 set the
  address). This was the earlier "NOT FOUND" cause — the sketch now scans 0x40–0x4F.
- [x] **Standalone demo on node A** (Wi-Fi off):
  `INA226 ready addr=0x44` → `5.229 V, 102.7 mA, 537 mW` (~0.54 W), steady.
- [x] **Integrated v8.7.1 on node C** (Wi-Fi on, echo): `POWER … v=5.21 i_ma=124
  p_mw=648 pir=0` (~0.65 W), PIR off on C (`pir=0`), `c_p_mw` shows on A's MOVE line.
- [x] **PIR** — only node B samples it (`pir` toggles on B, `pir=0` on C).

**Measured finding — Wi-Fi dominates the budget.** Two boards of the same type, with different
firmware:

| Firmware on node | Wi-Fi | Power |
|---|---|---|
| standalone demo (A) | off | ~537 mW |
| v8.7.1 (C) | on (associated) | ~648 mW |

The difference of about **110 mW** is mainly the always-on radio. The boards also
carry different sensors, so it is an estimate. Wi-Fi is kept awake by
`WiFi.setSleep(false)` for real-time responsiveness (NFR-RT-2), so it is a conscious
RT-vs-energy trade-off — not waste. Modem-sleep would cut idle power but add
latency/jitter. Measured ~0.65 W matches the earlier ~0.67 W estimate.
