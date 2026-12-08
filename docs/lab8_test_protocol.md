---
title: "Lab 8 - Test protocol (KK3)"
author: "Johan Torstensson"
date: "2026-12-08"
---

# 1. Purpose

This protocol records what was tested, what was expected, what was measured and
the result. The test plan is in `lab8_testing.md`.

**Trying or testing?** Trying is running the system to see what happens. Testing
is comparing the outcome with an expected result. The result column keeps them
apart:

| Result | Meaning |
|---|---|
| **PASS** | The outcome met the expected result |
| **FAIL** | The outcome did not meet the expected result |
| **MEASURED** | A value was recorded, but no limit had been set, so it cannot pass or fail |
| **NOT RUN** | Planned, not done yet |

# 2. Test setup

| Item | Value |
|---|---|
| Tester | Johan Torstensson |
| Boards | A (controller), B and C (echo nodes), Freenove ESP32-S3 |
| Router | ZTE MC888 Pro, 2.4 GHz |
| Main firmware | `lab8_bandwidth.cpp`, up to v8.7.2 |
| Radar firmware | `lab8_radar_phase1.cpp`, v8.8.0 |
| Energy timing firmware | `lab8_energy_timing.cpp`, v8.9.1 |

A dash in the date column means that the date was not recorded.

# 3. Logic tests without hardware

| ID | Test | Expected | Outcome | Result |
|---|---|---|---|---|
| L-1 | `pytest tests/unit-tests` (throughput, loss and report parsing in `udp_perf.py`) | 12 of 12 pass | 12 passed | PASS |
| L-2 | `pio check --skip-packages --fail-on-defect=high` | No high-severity defect | 0 high, 0 medium | PASS |
| L-3 | `pio run` with `lab8_bandwidth.cpp` active | Builds without errors | Builds | PASS |

# 4. Hardware tests

| ID | Requirement | Steps | Expected | Measured | Date | Result |
|---|---|---|---|---|---|---|
| H-1 | HW-7 | Turn the motor one turn forward and back | Returns to position 0 | 4076 half steps per turn, back to 0 every time | 2026-11-21 | PASS |
| H-2 | HW-10 | Move the magnet past the TMAG5273 | Field clearly above background | Background 0.04 mT, up to 80 mT with the magnet | 2026-11-21 | PASS |
| H-3 | HW-4, HW-8, HW-9 | Read the three hygrometers side by side | No limit set | Within about 1.5 °C and 2 % RH | 2026-11-21 | MEASURED |
| H-4 | HW-11 | Walk past the PIR, then leave | Output 1 on movement, then 0 | 1 on movement, 0 about 1 s after | – | PASS |
| H-5 | HW-3 | Start board C with the INA226 connected | Found on the I2C bus | Found at 0x44 | 2026-11-30 | PASS |
| H-6 | Energy estimate | Measure board C with Wi-Fi on; compare with the calculated 110 mA | Within ± 20 % (88–132 mA) | 124 mA (+13 %), 648 mW | 2026-11-30 | PASS |
| H-7 | Energy estimate | Run `lab8_energy_timing.cpp`, normal mode, 10 cycles | Awake for the assumed 1 s per cycle | 3.2 s, of which 2.1 s is the Wi-Fi connection | 2026-12-08 | **FAIL** |
| H-8 | Energy optimisation | Same test with the IP address remembered, 10 cycles | Shorter connection than in H-7 | 0.63 s instead of 2.15 s; awake 1.7 s | 2026-12-08 | PASS |

# 5. Function tests

| ID | Requirement | Steps | Expected | Measured | Date | Result |
|---|---|---|---|---|---|---|
| F-1 | FR-SCAN-1…4 | Run `lab8_wifi_scan_smoke_test.py` | Exit code 0 | 22 networks, 2 open | – | PASS |
| F-2 | FR-CONN-1…3 | Run `lab8_wifi_connect_smoke_test.py` | HTTP 204 | HTTP 204 in 82–300 ms | – | PASS |
| F-3 | FR-CONN-4 | Switch the router off, then on | Reconnects by itself | Reconnected on attempt 7 | – | PASS |
| F-4 | FR-CRED-1, FR-CRED-4 | Enter credentials, then reset the board | Connects without new input | Connected from stored credentials | – | PASS |
| F-5 | FR-WEB-1…5, SEC-2, SEC-5, SEC-6 | Run `lab8_wifi_web_status_smoke_test.py` with the password check on | Page and JSON correct, no password, security headers present | All checks passed | 2026-11-18 | PASS |
| F-6 | Board roles | Start C with jumpers on GPIO 41 and 42 | Starts as echo node `lab8-echo2` | `ROLE role=echo host=lab8-echo2` | 2026-11-24 | PASS |
| F-7 | NFR-NET-1 | Read the router's client list | A, B, C at .50, .51, .52 | All three correct | 2026-11-24 | PASS |

# 6. System tests

| ID | Requirement | Steps | Expected | Measured | Date | Result |
|---|---|---|---|---|---|---|
| S-1 | FR-BW-1…3 | Send 100 packets per size, 32–1460 B, from A to B | All returned unchanged | 705 of 705 echoed, 0 lost, 0 changed | 2026-11-22 | PASS |
| S-2 | FR-BW-1…3 | Same test from A to B and C | 0 lost | 0 lost, median RTT 5–7 ms | 2026-11-24 | PASS |
| S-3 | Throughput | Send 10 000 × 1460 B one way (`w`) | No limit set | 11 Mbit/s, 2.3 % lost, jitter below 2 ms | 2026-11-26 | MEASURED |
| S-4 | FR-RADAR-4 | Boards on two legs of a V; cross A's leg | Only A's link reacts | A fell 3–6 dB, B unchanged | 2026-11-22 | PASS |
| S-5 | FR-RADAR-4 | B nearly in line with A; cross 9 m from the router, past A | Only B's link reacts | A fell about 10 dB, B hardly moved | 2026-11-22 | **FAIL** |
| S-6 | FR-RADAR-4 | Calibrate an empty room, then leave it quiet | No false alarm | None in about 140 s | 2026-11-22 | PASS |
| S-7 | FR-RADAR-4 | After S-6, walk through the room | Movement detected | Detected, drops of 4–6 dB on A's link | 2026-11-22 | PASS |
| S-8 | Radar phase 1 | Nine turns with the reflector; router about 3 m away behind a wall | No limit set; estimated bearing about 145° | 150° ± 15°, front-to-back 7.0 dB | 2026-12-07 | MEASURED |
| S-9 | FR-RADAR-6 | Start the radar firmware | Index found, `RADAR_HOME ok=1` | `TMAG5273 NOT FOUND`; angles count from the start position | 2026-12-07 | **FAIL** |

**What S-9 means.** The sensor worked in H-2, so the wiring between the sensor and
the board is the first thing to check.

**What S-5 showed.** A person within about 1 m of a board changes its signal more
than a person crossing its link. The boards must therefore stand where nobody
sits, and the links need separate paths, as in S-4.

# 7. Self-test on the board

The firmware reports its own state on Serial at start, so most wiring and
configuration faults show before a test begins.

| Check | Serial line | Fault it reveals |
|---|---|---|
| Firmware version | `FW_VERSION v8.7.2` | Old firmware on a board |
| Role and host name | `ROLE role=echo host=lab8-echo2` | Missing or wrong jumper |
| Power monitor, identified by the manufacturer's ID | `INA226 ok=1` | Wiring, pull-ups or wrong chip |
| Wi-Fi | `WIFI_STATUS connected=1` | Credentials or router |
| Clock (board A) | `TIME_SYNC ok=1` | No internet access |
| Echo service (B and C) | `ECHO_READY port=5001` | Node not ready for a test |
| Index sensor (radar) | `RADAR_HOME ok=1` | TMAG5273 or magnet missing |
| All I2C devices (motor and sensor test) | `I2C_SCAN bus=… found=…` | Missing sensor or address conflict |

During a bandwidth test, board A also checks that the echo node has not restarted
(`echo_restarted=0`). If it has, the series is marked as unreliable.

# 8. Fault-finding on the target: board B's missing INA226

| Step | Observation | Conclusion |
|---|---|---|
| 1. Start board B | INA226 not found on the I2C bus | Module, wiring or bus fault |
| 2. Swap the INA226 modules | The modules work | Not the module |
| 3. Compare with board A | B has no LCD, so nothing pulls the bus up | Add 10 kΩ pull-ups to SDA and SCL |
| 4. Measure SCL while the program runs | Stays at 3.3 V, no clock signal | Break between GPIO 2 and the bus |
| 5. Replace the jumper wire on SCL | INA226 found | Two faults: no pull-ups and a broken wire |

Breakpoints and single-stepping over USB are described in
`lab8_jtag_debugging.md`.

# 9. Tests still to run

Set the expected result before running the test.

| ID | Requirement | Steps | Expected | Measured | Date | Result |
|---|---|---|---|---|---|---|
| R-1 | Radar phase 1 | Repeat S-8, move the router, and repeat again without restarting the board | θ₀ moves by the same angle as the router, within ± 20° | | | NOT RUN |
| R-2 | FR-CRED-2 | Choose "erase" in the setup menu, then reset | `CRED_STATUS router=0 printer=0` | | | NOT RUN |
| R-3 | FR-CONN-4 | Enter a wrong Wi-Fi password | LCD shows the failure; the password is not printed | | | NOT RUN |
| R-4 | SEC-7 | Send a UDP packet to B from another subnet | Not answered; `rejected` increases | | | NOT RUN |

# 10. Summary

| Level | PASS | FAIL | MEASURED | NOT RUN | Total |
|---|---|---|---|---|---|
| Logic (L) | 3 | 0 | 0 | 0 | 3 |
| Hardware (H) | 6 | 1 | 1 | 0 | 8 |
| Function (F) | 7 | 0 | 0 | 0 | 7 |
| System (S) | 5 | 2 | 2 | 0 | 9 |
| Still to run (R) | 0 | 0 | 0 | 4 | 4 |
| **Total** | **21** | **3** | **3** | **4** | **31** |
