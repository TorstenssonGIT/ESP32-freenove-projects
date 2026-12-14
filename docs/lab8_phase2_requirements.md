---
title: "Lab 8 – Wi-Fi on ESP32-S3: Phase 2 requirements"
author: "Johan Torstensson"
date: "2026-12-14"
baseline: "lab8_phase2.md (2026-12-14)"
---

# 1. Purpose

This document is the single list of phase 2 requirements, with their status and evidence. `lab8_phase2.md` (design, BoM and tests) refers to it.

Rules for changes:
* A requirement whose meaning changes is not edited. It gets a new ID (suffix *b*), the new requirement names the one it replaces (column *Trace*), and the old one is listed as superseded in section 3.
* Requirements that keep their meaning are carried over with the same ID and text.

**Priority:** M = must, S = should, C = could.
**Verification:** T = test, M = measurement, I = inspection.
**Status:** Verified = tested on the board; Implemented = code written, not tested; Partial = partly verified; Not met; Planned = not implemented.

**Open question:** is the HS3003 (`0x44`) still part of the phase 2 set-up? It is listed in `FR-HUM-1` until confirmed.

---

# 2. Requirements

## 2.1 Radar

| ID | Area | Requirement | Prio | Verif. | Status | Trace |
|----|------|-------------|------|--------|--------|-------|
| HW-7b | Radar 3D | The reflector and motor mount shall be 3D-printed (OpenSCAD) with a fixed mount for the TMAG5273 and the Ø 5 × 3 mm index magnet. (The camera clause is N/A: board D, the Feather on the rig, has no camera.) | C | M | Verified (rev F printed and in use) | Same as HW-7b |
| FR-RADAR-1b | Radar | Board D (Adafruit ESP32-S3 Reverse TFT Feather on the rotating rig) shall step the reflector through 360° in a settable angle step (a divisor of 360 from 3° to 60°, default 5° = 72 angles) and record a settable number of router beacons per angle (3–40, default 5), with RSSI, channel and UTC time, with the motor coils off. Both settings are made on the web page and kept after a restart. | C | T | Implemented (v8.10.10, not yet run). The old plan, 24 × 15° with a 4 s window, was verified on 2026-12-14 (69-turn run, docs/data). | Replaces FR-RADAR-1 |
| FR-RADAR-2b | Radar | After every turn, the mean RSSI per angle shall be fitted on the board to a Gaussian with a floor, P(θ) = A·exp(−Δθ²/2σ²) + C with Δθ wrapped to ±180°, reporting θ₀, σ, FWHM = 2.355·σ, peak (A) and floor (C), for the last turn and for the average of all turns. A turn without the reflector shall be recorded as reference. Front-to-back shall be reported both as peak-to-null (peak − deepest dip) and as peak vs peak + 180°. | C | M | Partial (fit on the board and in `radar_analyze.py`; reference turn without the reflector missing) | Replaces FR-RADAR-2 |
| FR-RADAR-3 | Radar | The router's channel shall be logged with every value, a baseline computed per channel, and values near a channel change flagged. | C | I | Partial (baseline per channel missing) | Same as FR-RADAR-3 |
| FR-RADAR-4 | Radar 2a | B and C shall listen in the same window and detect motion against an empty-room calibration to give a sector. | C | M | Partial (1-node calibration done) | Same as FR-RADAR-4 |
| FR-RADAR-5 | Radar 2b | A, B and C shall send bursts in NTP-triggered time slots with guard times; the reflector scans the sector one angle per round. | C | M | Planned | Same as FR-RADAR-5 |
| FR-RADAR-6b | Radar | Before measuring, the radar shall find the index (TMAG5273 A1 or A2, detected from DEVICE_ID, + magnet = 180°) and self-calibrate over two turns (the two turns agree within ± 1 full step). Without a working TMAG5273 it shall run open-loop with a half-steps-per-turn value set on the web page and say so in the log and on the display. | C | T | Partial (open-loop with 4121 half steps per turn stable on 2026-12-14; no working TMAG5273 yet) | Replaces FR-RADAR-6 |
| FR-RADAR-7 | Radar web | Board D shall serve a web page (local subnet only, no JavaScript) with a polar plot of the last and average turn, the fit results, and the temperature and humidity, plus the same data as JSON (`/api/radar`). | S | T | Verified (web page screenshot 2026-12-14, 296 turns averaged) | New (phase 2) |
| FR-RADAR-8 | Radar web | Because the rig runs on battery with no serial monitor, all controls shall be on the web page: pause/resume, recalibrate, reset the average, set the label, set the measurement plan and open-loop half steps per turn, SHT31-D heater on/off, and the latest events. Controls change state only by POST. | S | T | Implemented | New (phase 2) |
| FR-RADAR-9 | Radar display | Board D's TFT shall show a polar plot of the last and average turn, θ₀, FWHM, front-to-back, calibration state and IP address. | C | M | Verified (seen on the rig, 2026-12-14) | New (phase 2) |

## 2.2 Humidity (8.6b)

| ID | Area | Requirement | Prio | Verif. | Status | Trace |
|----|------|-------------|------|--------|--------|-------|
| HW-8b | Humidity | After each steam run, the SHT31-D shall recover to within ± 2 % RH of its own reading before the run (no DHT11 in the phase 2 set-up). | S | M | Planned | Same as HW-8b |
| HW-9b | Humidity | The SHT31-D's built-in heater shall be used for drying between steam runs. | S | M | Planned | Same as HW-9b |
| FR-HUM-1 | Humidity (8.6b) | In direct mode, the control board shall log temperature and humidity (SHT31-D, HS3003), RSSI, response time, losses and throughput as CSV on the serial port. | S | T | Planned | Same as FR-HUM-1 |
| FR-HUM-2 | Humidity (8.6b) | The experiment shall cover free path, cold water, 40, 60, 80 and 100 °C, and free path again (3 repeats per level). | S | M | Planned | Same as FR-HUM-2 |
| FR-HUM-3 | Humidity (8.6b) | The radio path shall be at least the first Fresnel radius + 5 cm above the thermos opening (≈ 86 cm at 1 m distance). | S | M | Planned | Same as FR-HUM-3 |

## 2.3 Data and memory

| ID | Area | Requirement | Prio | Verif. | Status | Trace |
|----|------|-------------|------|--------|--------|-------|
| FR-DATA-1 | Data | All measurements shall use the format: sequence number, UTC time in ms, node, type and value. | M | I | Planned | Same as FR-DATA-1 |
| FR-DATA-2 | Data | Each board shall send one batch per round to the collector, with batch number and CRC-32. | M | T | Planned | Same as FR-DATA-2 |
| FR-DATA-3 | Data | The collector shall answer ACK per stored batch and NACK (`reason=crc` or `reason=missing`) for resending. | M | T | Planned | Same as FR-DATA-3 |
| FR-DATA-4 | Data | Each batch shall be stored exactly once (duplicates ignored) and written to disk before the ACK. | M | T | Planned | Same as FR-DATA-4 |
| FR-DATA-5 | Data | The web page shall show interactive time graphs (local library from flash) and offer CSV export. | S | T | Planned | Same as FR-DATA-5 |
| FR-DATA-6 | Data | History shall survive a restart (flash) and network outages (store and resend until ACK). | S | T | Planned | Same as FR-DATA-6 |
| NFR-MEM-1 | Memory | Stored scan results are limited to 40 networks, and graph history to a fixed ring buffer. | M | I | Partial | Same as NFR-MEM-1 |
| FR-DATA-7 | Data | Board D shall write every beacon and one summary per angle to 10-minute CSV files in flash (UTC ms timestamp, sequence number that continues across restarts, data family, carrier, turn, angle, RSSI, channel, field, temperature, humidity, heater, label). The files shall be listed and downloadable from the web page (`/files`, `tools/fetch_raw.py`). | S | T | Verified (`wifi_radar_2026-12-14_1430.csv` downloaded and analysed) | New (phase 2) |
| FR-DATA-8 | Data | `tools/radar_analyze.py` shall accept several files, globs and folders, count each cycle once, and report span, gaps, dropped lines, the plan, turn-to-turn correlation, the Gaussian fit and both front-to-back definitions. | S | T | Implemented | New (phase 2) |

## 2.4 Real time

| ID | Area | Requirement | Prio | Verif. | Status | Trace |
|----|------|-------------|------|--------|--------|-------|
| NFR-RT-4b | Real time | Each angle cycle shall start at absolute UTC time, UTC mod T = 0, where T is the cycle length that follows from the angle step and beacons per angle (default 1.8 s); never relative to the previous run. T and the cycle number shall be logged with every value. | M | I | Partial (verified for T = 6 s, night log 2026-12-14; T = 1.8 s not yet run) | Replaces NFR-RT-4 |
| NFR-RT-5 | Real time | Only one board may transmit at a time; time slots shall be separated by guard times > clock offset + drift. | M | T | Planned | Same as NFR-RT-5 |
| NFR-RT-6 | Real time | The clock offset between nodes shall be < half the guard time (fail-silent outside the limit). | M | T | Planned | Same as NFR-RT-6 |
| NFR-RT-7 | Real time | The variation (jitter) of the slot start shall be < 1 ms for 99 % of the slots. | S | T | Verified on board D (single node): 99 % ≤ 13 µs, max 15 µs, 1531 cycles, `at_rest=1` in all, night log 2026-12-14 | Same as NFR-RT-7 |
| NFR-RT-8 | Real time | Sensors shall be sampled at whole UTC seconds on all boards. | S | I | Planned | Same as NFR-RT-8 |
| NFR-RT-9 | Real time | Web, upload, internet check and motor movement may only run in the idle window. | M | I | Planned | Same as NFR-RT-9 |

## 2.5 Security

| ID | Area | Requirement | Prio | Verif. | Status | Trace |
|----|------|-------------|------|--------|--------|-------|
| SEC-7 | Security | The echo server shall answer only the local subnet and accept at most 1460 bytes per packet. | M | T | Partial (other subnet not tested) | Same as SEC-7 |
| SEC-8 | Security | HTTPS (own CA, certificate with `subjectAltName`, EC P-256 key outside git) shall be introduced before web input (`FR-LCD-1`). | M | I | Planned | Same as SEC-8 |
| SEC-9 | Security | Remote access (the garden shed) shall only be through VPN with device-restricted controls. | M | I | Planned | Same as SEC-9 |
| SEC-10 | Security | Router check: admin password changed, WAN admin off, system log on, WPS off. | S | M | Partial | Same as SEC-10 |

## 2.6 Other functions

| ID | Area | Requirement | Prio | Verif. | Status | Trace |
|----|------|-------------|------|--------|--------|-------|
| FR-CRED-2b | Menu | Erasing the stored credentials from the menu shall be verified (`CRED_STATUS router=0 printer=0`). | M | M | Implemented (not tested) | Same as FR-CRED-2b |
| FR-CRED-3 | Menu | Input shall be validated (SSID 1–32 characters, password 8–63, valid IPv4, port 1–65535). | M | I | Implemented | Same as FR-CRED-3 |
| FR-WEB-6 | Web | The status page shall draw graphs (inline SVG, no JavaScript) of RSSI and internet response time for the last hour. | S | T | Planned | Same as FR-WEB-6 |
| FR-WEB-7 | Web | `GET /api/history` shall return the graph data as JSON. | S | T | Planned | Same as FR-WEB-7 |
| FR-BW-5 | Bandwidth | The bandwidth test shall be able to run in direct mode (the echo server as its own access point), chosen in the menu. | M | M | Planned | Same as FR-BW-5 |
| FR-REFL-1b | Reflector | With the reflector behind board D's antenna on the rotating rig and the router as the source, the reflector pattern shall be measured over 360° in the radar's angle steps (normal Wi-Fi mode, not direct mode). | C | M | Verified (15° steps, 69-turn run 2026-12-14, docs/data) | Replaces FR-REFL-1 |
| FR-REFL-2b | Reflector | The results of `FR-REFL-1b` shall be shown as a polar plot of RSSI per angle (web page, TFT and `lab8_phase2_polar_chart.png`). Gain against no reflector is covered by the reference turn in `FR-RADAR-2b`. | C | T | Verified (polar chart and web page, 2026-12-14) | Replaces FR-REFL-2 |
| FR-PRINT-1 | Printing | The control board shall connect to the printer's Wi-Fi Direct network and send a text report to port 9100 with a form feed. | S | M | Planned | Same as FR-PRINT-1 |
| FR-PRINT-2 | Printing | The printout shall list each network with SSID (text + hex), RSSI, channel and security mode. | S | M | Planned | Same as FR-PRINT-2 |
| FR-PRINT-3 | Printing | The printout shall have the date and time from NTP (at most 10 s wait) before switching to the printer's network. | S | M | Planned | Same as FR-PRINT-3 |
| FR-LCD-1 | Web/LCD | The web page shall have a form whose text is shown on the LCD (requires `SEC-8` first). | C | M | Planned | Same as FR-LCD-1 |

---

# 3. Traceability

| Old ID (KK3 / earlier phase 2 list) | New ID | Why it changed |
|---------------------------|--------|----------------|
| FR-RADAR-1 | FR-RADAR-1b | Board D instead of board A; angle step and beacons per angle are settable (default 5° and 5 beacons) instead of fixed 24 × 15° with a 4 s window. |
| FR-RADAR-2 | FR-RADAR-2b | Fit on the board (last and average turn) and both front-to-back definitions; median replaced by the beacon mean (sub-dB). |
| FR-REFL-1 | FR-REFL-1b | Done as part of the radar: 360° on the rotating rig with the router as source, in normal mode, instead of 0–180° in direct mode. |
| FR-REFL-2 | FR-REFL-2b | Polar plot of RSSI per angle; the gain part moves to the reference turn in FR-RADAR-2b. |
| FR-RADAR-6 | FR-RADAR-6b | TMAG5273 A1 or A2 detected; open-loop fallback with a settable half-steps-per-turn value. |
| NFR-RT-4 | NFR-RT-4b | The cycle length T follows from the plan (default 1.8 s) instead of a fixed 6 s / 12 s. |
| HW-6 | – | Dropped: hard to measure with the current INA226 boards, and the motor current now flows through the same supply. |
| – | FR-RADAR-7, -8, -9, FR-DATA-7, -8 | New: web view, web controls (battery, no serial), TFT, raw CSV in flash, analysis tool. |

Changed in place on 2026-12-14, before this document existed: `HW-8b` and `FR-HUM-1` (no DHT11 in the set-up) and `HW-7b` (camera clause N/A, board D has no camera).

---

# 4. Requirement coverage

| Priority | Verified | Implemented / Partial | Not met | Planned | Total |
|----------|----------|-----------------------|---------|---------|-------|
| Must (M) | 0 | 5 | 0 | 10 | 15 |
| Should (S) | 3 | 3 | 0 | 13 | 19 |
| Could (C) | 4 | 5 | 0 | 2 | 11 |
| Total | 7 | 13 | 0 | 25 | 45 |

45 requirements: 34 carried over, 6 replacing superseded ones, 5 new.
