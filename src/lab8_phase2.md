---
title: "Lab 8 – Wi-Fi on ESP32-S3: Phase 2 (Design, requirements and test)"
author: "Johan Torstensson"
date: "2026-12-09"
baseline: "KK3 (v8.9.1)"
---

# 1. Purpose and scope

This document collects all work after KK3 (`v8.9.1`). All KK3 documents are frozen as a completed milestone and are not updated further.

Phase 2 covers:
1. **Mechanical upgrade of the radar rig:** the unstable paper rig is replaced by a 3D-printed design (OpenSCAD) with a working index sensor (TMAG5273), and measurements are made with the router in two positions.
2. **Remaining experiments and functions:** attenuation through water vapour (`8.6b`), HTTPS (`SEC-8`) before web input (`FR-LCD-1`), direct mode (`FR-BW-5`), and time-triggered measurement windows and data collection.
3. **Remaining verification:** JTAG debugging (`J-1`–`J-3`) and the remaining security and menu tests (`R-2`–`R-4`; `R-1` is dropped because of the new 3D rig).

**Priority:** M = must, S = should, C = could.  
**Status:** Verified = tested on the board; Implemented = code written, not tested; Partial = partly verified; Planned = not implemented.

---

# 2. Requirements

All phase 2 requirements, their status and the evidence are in **[`lab8_phase2_requirements.md`](lab8_phase2_requirements.md)**, the single source. It also lists which KK3 requirements were replaced by new versions (for example FR-RADAR-1 → FR-RADAR-1b) and that HW-6 was dropped.

---

# 3. Design and hardware (phase 2)

## 3.1 3D-printed radar rig (OpenSCAD)
* **Background:** The paper rig from KK3 (`v8.8.0`) proved the principle (150° ± 15°), but it was mechanically unstable and had angle play.
* **Design:** Parametric 3D model in OpenSCAD, rev F. All parts are printed and the rig is in use (radar runs with board D since 13 Dec).
  * The `28BYJ-48` sits in the centre of the plate; its shaft is locked in a fixed spindle on the base, so the whole plate turns (board D, ULN2003, power bank, Ø 250 mm parabolic reflector).
  * The `TMAG5273` is fixed under the plate at radius 50 mm; the index magnet (`Ø 5 × 3 mm`) is sunk in a base spoke, with a constant 6 mm air gap.
  * No camera on the rig: board D (Adafruit ESP32-S3 Reverse TFT Feather) has none (`HW-7`).
* *(Insert a photo of the assembled 3D rig here)*

## 3.2 Humidity setup (8.6b)
* SHT31-D (`0x45`, with heater) placed at the radio path above the steam source.
* HS3003 (`0x44`) in the box. No DHT11 in the phase 2 set-up.
* Height of the radio path at least the first Fresnel radius + 5 cm (≈ 86 cm at 1 m distance).

## 3.3 Security and encryption (`SEC-3` upgrade and `SEC-8`)
* **NVS protection:** KK3 uses XOR obfuscation with a MAC-derived key stream. The next step is **AES-GCM** through the ESP32-S3's built-in `mbedTLS` (or an eFuse key). Passwords are always entered by hand over the serial port and are never stored in files or environment variables on the PC.
* **HTTPS (`SEC-8`):** Own local CA, certificate with `subjectAltName`, and an EC P-256 key stored outside git.

## 3.4 Bill of materials (BoM), phase 2

Same layout as the KK2 BoM (`lab8_kk2_design_report.md` §5.4). Prices in kr incl. VAT. **≈ = estimated price, not checked against a receipt** (replace with the receipt amount).

**Bought for phase 2 (radar rig rev F, board D):**

| Qty | Item | Description | Use | Price (kr) | Source |
|------|------|-------------|-----|-----------|--------|
| 1 | ESP32-S3 Reverse TFT Feather | Adafruit 5691, ESP32-S3, 4 MB flash, 2 MB PSRAM, 240×135 TFT, STEMMA QT, PCB antenna | Board D (the radar) | 557.50 | amazon.se |
| 1 | TMAG5273 A2 | Adafruit 6490, 3D Hall-effect sensor ±133/266 mT (I2C, STEMMA QT) | Radar index (replaces the A1) | ≈ 95 | Electrokit |
| 1 | Qwiic cable | JST-SH 4-pin cable, 100 mm | TMAG → SHT31-D → board D | ≈ 24 | Electrokit |
| 1 | Power bank | Linocell 5000 mAh, 94×62×15 mm, 120 g | Battery power on the plate | ≈ 199 | Kjell & Company |
| 1 | Capacitor | Electrolytic 470 µF, ≥ 10 V | At the ULN2003 (5 V) | ≈ 10 | |
| ≈ 300 g | PLA filament | 3D print of rig rev F (base, plate, reflector, spindle) | Mechanics | ≈ 75 | |
| 1 set | Screws and counterweight | M3 screws (5, buttresses), 2 × M6 with body washers (≈ 115 g counterweight) | Assembly, balance | ≈ 40 | |
| 1 | Aluminium foil | Kitchen foil on the inside of the reflector | Reflector surface | 0 (from home) | |
| | **Total phase 2 (new)** | 557.50 + 95 + 24 + 199 + 10 + 75 + 40 | | **≈ 1 000.50** | |

**Reused from KK2 (not counted again):**

| Qty | Item | Description | Use | Price in KK2 (kr) |
|------|------|-------------|-----|-------------------|
| 1 | SHT31-D | Temperature/humidity with heater (I2C, Qwiic), `0x45` | Humidity/temperature in the steam test (8.6b) | 219 |
| 1 | TMAG5273 A1 | Adafruit 6489, ±40/80 mT | Spare (firmware v8.10.11 detects A1/A2) | 92 |
| 1 | Magnet | Neodymium Ø5×3 mm (Electrokit 41035779), sunk in a spoke | Radar index | 24 |
| 2 | Qwiic cables | JST-SH 4-pin, 300 / 400 mm | Sensor chain | 38 + 39 |
| 1 | 28BYJ-48 + ULN2003 | 5 V stepper motor with driver board (Freenove kit) | Turns the whole plate | (kit) |

| | Cost (kr) |
|---|---|
| KK2 (whole project) | 2 229 |
| Phase 2, new | ≈ 1 000.50 |
| **Total KK2 + phase 2** | **≈ 3 229.50** |

Tools (soldering iron, multimeter, 3D printer) are not part of the BoM.

---

# 4. Test plan and test protocol (phase 2)

> **Note:** Test `R-1` (retest of the paper rig) is dropped and replaced by `P2-1` and `P2-2` on the 3D-printed rig.

## 4.1 JTAG debugging on the target (board C)
Run with `lab8_ina226_demo.cpp` through the built-in USB-JTAG (`GPIO 19/20`, `build_type = debug`).

| ID | Req. | Step | Expected | Measured | Date | Result |
|----|------|------|----------|----------|------|--------|
| J-1 | Tools | Start debugging with `debug_init_break = tbreak setup` | The program stops in `setup()` at start | | | NOT RUN |
| J-2 | HW-3 | Step past `findIna()` and inspect the variable `inaAddr` | `inaAddr = 0x44` | | | NOT RUN |
| J-3 | HW-3 | Set a breakpoint on `Serial.printf(...)` in `loop()` and read the values | `busV` about 5.2 V, `current` about 100 mA | | | NOT RUN |

## 4.2 Remaining tests from KK3 (`R-2`–`R-4`)
> **Practical order:** Run `R-2` and `R-3` one after the other on board C before the real NVS credentials are entered by hand, once. `R-4` does not affect NVS.

| ID | Req. | Step | Expected | Measured | Date | Result |
|----|------|------|----------|----------|------|--------|
| R-2 | FR-CRED-2 | Choose "erase" in the settings menu and restart | `CRED_STATUS router=0 printer=0` | | | NOT RUN |
| R-3 | FR-CONN-4, SEC-2 | Enter a made-up SSID and a wrong password by hand | The LCD shows the error; the password is never printed | | | NOT RUN |
| R-4 | SEC-7 | Send a UDP packet to port 5001 from another subnet | No answer; `rejected` increases | | | NOT RUN |

## 4.3 New phase 2 tests (3D radar, humidity and HTTPS)

| ID | Req. | Step | Expected | Measured | Date | Result |
|----|------|------|----------|----------|------|--------|
| P2-1 | FR-RADAR-6b, HW-7b | Start the 3D rig and run two calibration turns with the TMAG5273 | `RADAR_CAL ok=1` and `RADAR_HOME ok=1`, the two turns within ± 1 full step | | | NOT RUN (no working TMAG5273 yet) |
| P2-2 | FR-RADAR-1b, FR-RADAR-2b | Measure the router in position 1, move the router and measure in position 2 | θ₀ follows the router's move within ± 15° | | | NOT RUN |
| P2-3 | FR-HUM-1..3 | Run the steam test (free path, cold, 40–100 °C, free path × 3) with the SHT31-D heater | Complete CSV log; the SHT31-D recovers within ± 2 % RH | | | NOT RUN |
| P2-4 | SEC-8 | Run `test_web_https_e2e.py` and `openssl s_client` against board A | TLS handshake OK with EC P-256; weak ciphers refused | | | NOT RUN |
| P2-5 | FR-BW-5 | Run the bandwidth test in direct mode (echo server as AP) | 0 lost packets, result shown on the web page / Serial | | | NOT RUN |
| P2-6 | FR-RADAR-1b, NFR-RT-4b, NFR-RT-7 | Run board D (v8.10.10) for 1 h with the default plan (5°, 5 beacons), then change the plan on `/control` and restart | 72 angles per turn, `n=5`, `cycle_ms=1800`, no `DEADLINE_MISS`; jitter < 1 ms for 99 %; new plan kept after the restart | | | NOT RUN |
| P2-7 | FR-RADAR-7, FR-RADAR-9 | Open the web page and look at the TFT during a run | Polar plot, fit table and status on both | Web page with 296 turns averaged; TFT polar plot and θ₀ | 2026-12-14 | PASS |
| P2-8 | FR-RADAR-8 | On battery, use every `/control` button: pause, resume, recalibrate, reset, label, plan, heater | Each action shows in the event log and takes effect at the end of the cycle | | | NOT RUN |
| P2-9 | FR-DATA-7, FR-DATA-8 | Download the CSV files with `fetch_raw.py` and analyse them with `radar_analyze.py` | Files every 10 min, `seq` without gaps, analysis runs on several files | `wifi_radar_2026-12-14_1430.csv` downloaded and analysed (single file) | 2026-12-14 | PASS (single file; multi-file not yet run) |

---

# 5. Problems, troubleshooting and lessons (phase 2)

* **Paper rig → OpenSCAD 3D rig:** The paper cylinder in KK3 flexed mechanically and made indexing against the TMAG5273 unreliable. The 3D-printed rig locks the geometry and the magnet distance.
* **TMAG5273 dropout during radar runs (S-9 in KK3):** The sensor worked in an early bench test (H-2, 0.04 mT → 80 mT) but did not answer during the radar run on 7 Dec. To be investigated (wiring, Qwiic connector, I2C pull-up) when the 3D rig is assembled.
* (Add new observations during phase 2)

---

# 6. Requirement coverage (phase 2)

See [`lab8_phase2_requirements.md`](lab8_phase2_requirements.md), section 4.
