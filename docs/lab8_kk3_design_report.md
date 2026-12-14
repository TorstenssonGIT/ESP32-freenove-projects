---
title: "Lab 8 – Wi-Fi on the ESP32-S3: Design report (KK3)"
author: "Johan Torstensson"
date: "2026-12-14"
---

# 0. About this report

KK3 completes the Lab 8 project. This report gives the results and links to the
documents that hold the details. The concept, requirements and first rig are
described in the KK2 report.
However the project is still alive and several items not completed in time for the KK3 will continue...

| Document | Content |
|-----------------------------------|-----------------------------------------------------------------|
| `lab8_kk2_design_report.md` (+ PDF) | KK2: concept, requirements, first rig, future prototype |
| `lab8_wifi.md` | Plan, feature list, tests, findings, photos |
| `lab8_wifi_requirements.md` (+ PDF) | Requirements with IDs, verification and status |
| `lab8_radar_reflector.md` (+ PDF) | Radar phase 1: physics, build, results |
| `lab8_kk3_energy.md` (+ PDF) | Energy, resource use, sustainability |
| `lab8_wifi_performance.md` (+ PDF) | Wi-Fi throughput investigation |
| `lab8_wifi_rt_design.md` (+ PDF) | Real-time design |
| `lab8_wifi_security_analysis.md` (+ PDF) | Assets, threats, risk register |
| `docs/lab8_testing.md` | Test plan |
| `docs/lab8_test_protocol.md` | Test protocol with results |
| `docs/lab8_static_analysis.md`, `docs/lab8_jtag_debugging.md` | Static analysis; debugging on the target |

# 1. Summary

| Question | Answer | Section |
|------------------------------|--------------------------------------------------------------|---|
| Can a rotating reflector find the router through a wall? | Yes: 150° ± 15° against an estimated bearing of about 145° | 3 |
| Can the Wi-Fi links detect a moving person? | Yes, with an empty-room calibration; no false alarm in about 140 s of quiet room | 4 |
| What limits the throughput? | The ESP32 (about 11 Mbit/s), not the Wi-Fi link (about 48 Mbit/s) | 5 |
| What uses the energy? | The radio, which is always on to keep the response time short | 6 |
| Can a battery node be improved? | Yes: remembering the IP address cut the average current by 47 % | 6 |
| Does the program fit the chip? | Yes: 18.7 % of RAM and 34.4 % of flash | 7 |

# 2. The system

Three ESP32-S3 boards share one 2.4 GHz router, which is both the network and the
radio source that the system listens to.

| Board | Role |
|---|---|
| A, `lab8-esp32` | Controller: movement monitor, web page, LCD, throughput tests; carries the reflector motor and index sensor |
| B, `lab8-echo` | Echo node with PIR |
| C, `lab8-echo2` | Echo node with power measurement |

Firmware: v8.9.1 (KK3 baseline); radar phase 2 continues from v8.10.8
All three run the same firmware, `lab8_bandwidth.cpp`, and jumpers select the
role. The radar sweep (`lab8_radar_phase1.cpp`) and the energy timing
(`lab8_energy_timing.cpp`) have their own firmware.

![The three boards with the LCD and the power measurement on board C](lab8_ina226_photo_of_all_rigs.jpg)

# 3.1 Radar phase 1: direction to the router

A half-cylinder of paper and foil turns around board A's antenna while the board
records the router's signal strength at each angle. A Gaussian fitted to the
curve gives the direction. The router stood in another room, about 3 m away
through a wall.

| Result | Value |
|---|---|
| Direction θ₀ (9 turns) | **150° ± 15°** |
| Protractor bearing (estimate) | ≈ 145° |
| Beam width at half height | About 70° |
| Front-to-back ratio | 7.0 dB |

![Signal strength for each reflector angle. The shaded band is the direction found](lab8_phase1_chart_rssi_vs_angle.png)

The beam is broad, and single turns vary between 119° and 180°, so several turns
must be averaged. The index sensor was not found during the run, so angles count
from the reflector's start position. The router was measured in one position; a
second position would show that the result follows the router.

![The radar rig: the antenna points down into the rotating reflector](lab8_phase1_photo_of_rig_in_service.jpg)

Details: `lab8_radar_reflector.md`, section 9.

# 3.2 Phase 2: rev F reflector (preliminary)

A curved aluminium coated reflector on a 3D-printed turntable turns around board D, an Adafruit ESP32-S3 Reverse TFT Feather (5691) was used (a new "env:radar_phase2" had to be set-up), which logs every router beacon at 24 angles 15° apart. 
The router stood on the kitchen table, approx 10 m from board D

| Result | Value |
|---|---|
| Peak direction (69 turns) | 45°, relative to the start position |
| Peak-to-null | 12.7 dB (phase 1: 7.0 dB) |
Front-to-back | (45° vs 225°) 4.3 dB |
Turn-to-turn correlation | 0.86 |


The reflector nearly doubles the front-to-back ratio (in dB) and gives a pattern that repeats from turn to turn.  
The TMAG index board failed, so the rig runs open loop and angles count from the start position.
An overnight run showed a drift of about 4° per turn, which the analysis corrects. 
With a new TMAG, P2-1 (index calibration) and P2-2 (θ₀ follows the router) remain, followed by the steam test with the SHT31-D.

![Phase 2 rig: rev F reflector on the 3D-printed turntable, board D and power bank](lab8_phase2_photo_of_3D_printed_rig.jpg)
![TFT on board D: average (blue), current sweep (orange) and θ0 (red)](lab8_phase2_photo_of_tft_display.jpg)
![raw beacon CSVs in data/wifi_radar/, analysed with tools/radar_analyze.py](lab8_phase2_chart_rssi_vs_angle.png)
![Webserver "Wi-Fi radar, phase 2 (board A, v8.10.8)", 192.168.32.3](lab8_phase2_screenshot_of_radar_web_page.png)


Details: `lab8_phase2.md` and the CSV logs(docs/data/radar_phase2/) note only for this example normal logs are not in git.

# 4. Movement detection

Each board watches the signal strength of its own link to the router. A person
crossing a link changes its level or its spread.

| Test | Result |
|------------------------------|--------------------------------------------------------------|
| Boards on two legs of a V | Only the crossed link reacts, which gives the direction from the router |
| Calibrated monitor | No false alarm in about 140 s of quiet room; walking gave drops of 4–6 dB |
| Two links on nearly the same line | Could not tell 3 m from 9 m |
| Person within about 1 m of a board | Up to about 10 dB, more than any crossing |
| Compared with the PIR | The Wi-Fi spread was seen to rise a second or two before the PIR fired as a person approached |

![Live page on board A with three links; the grey bands are the PIR](lab8_screenshot_move_three_links.png)

Details: `lab8_wifi.md`, "Movement monitor test".

# 5. Wi-Fi performance

The first bandwidth test gave about 3 Mbit/s, which is low for Wi-Fi. Two further
measurements showed why.

| Measurement | Result | Limited by |
|---|---|---|
| Echo test, one packet at a time | 3.1 Mbit/s, 0 lost | Round-trip time, 5–7 ms |
| One-way burst between boards | 11 Mbit/s, 2.3 % lost | The ESP32 |
| iperf3 between two PCs, UDP | 48 Mbit/s | The 2.4 GHz link, two hops |

The echo test is a good test of latency and loss, but it does not measure
capacity. For the movement monitor, which sends one short report per second, all
three figures are far more than enough.

Details: `lab8_wifi_performance.md`.

# 6. Energy

The estimate follows the course method: measured times × datasheet currents, good
to about ± 20 %.

| Strategy for an echo node | Average current | Runtime on a 37 Wh power bank |
|---|---|---|
| Radio always on (today) | 110 mA | About 3 days |
| Modem-sleep between beacons | About 40 mA | About 8 days |
| Deep-sleep, waking every 60 s, normal connection | 5.9 mA | 52 days (calculated) |
| **The same, with the IP address remembered** | **3.1 mA** | **99 days (calculated)** |

| Theory against measurement | Datasheet | Measured |
|---|---|---|
| Awake: radio listening + CPU | 95 + 14.7 = 109.7 mA | 101 mA (−8 %) and 124 mA (+13 %) |
| Sending | 286 mA | Not measured, bursts too short |
| Deep sleep | 7 µA | Not measured |
| Time awake per cycle | 1 s (assumed, not from a datasheet) | 3.2 s, then 1.7 s |

**Measured, then improved.** The first budget assumed that the node is awake for 1 s per
minute. Measurement showed 3.2 s, of which 2.1 s was the Wi-Fi connection. Remembering the
channel did not help. Remembering the IP address as well cut the connection to 0.6 s and
the awake time to 1.7 s.


- **The radio dominates:** 95 mA listening and 286 mA sending, according to the datasheet.
- **Always-on is a choice.** The monitor must react within a second, so it cannot
  sleep and needs mains power for long use.
- **The 99 days are theoretical.** Many power banks switch off when the load is
  below about 50–75 mA.
- **The reflector motor** draws up to 164 mA, but only during a sweep.
- **Computing on the node saves energy.** Boards B and C send one summary per
  second instead of every raw sample.

Details: `lab8_kk3_energy.md`, sections 1–7.

# 7. Resource use and real-time behaviour

| Resource (main firmware) | Used | Available | Share |
|---|---|---|---|
| RAM | 61.4 kB | 320 kB | 18.7 % |
| Flash | 1.15 MB | 3.34 MB | 34.4 % |

The application runs in one task on core 1, and the Wi-Fi stack runs on core 0.
A bandwidth test therefore pauses the monitor and the web page for about 5–7 s,
shown as a shaded band on the charts. This is acceptable because the test is
started by hand. Moving the web server to its own task would remove the pause.

Details: `lab8_kk3_energy.md`, section 8; `lab8_wifi_rt_design.md`, section 8.

# 8. Testing and quality

| Layer | Where | Blocks a merge? |
|---|---|---|
| Build (`pio run`) | GitHub Actions, every pull request | Yes |
| Static analysis (cppcheck) | GitHub Actions, every pull request | Yes, on high-severity defects |
| Unit tests (12, for `udp_perf.py`) | GitHub Actions, every pull request | Yes |
| Smoke and browser tests | Local PC with a live board | No |
| Hardware tests | By hand on the rig | No |

The test protocol compares each outcome with an expected result:

| PASS | FAIL | Measured, no limit set | Not run | Total |
|---|---|---|---|---|
| 21 | 3 | 3 | 4 | **31** |

The three failed tests each taught something. A person close to a board affects its
signal more than a person crossing the link, so boards must stand where nobody sits. The
radar did not find its index sensor at start. And the battery node was awake three times
longer than assumed, which led to the improvement in section 6.

At start, each board reports its version, role, power monitor and Wi-Fi status on
Serial, so wiring faults show before a test begins. For deeper faults, a guide
for debugging the ESP32-S3 with breakpoints over its built-in USB-JTAG is prepared
(`docs/lab8_jtag_debugging.md`); it has not yet been run on the rig. Static analysis ended with no
findings in the project's own code.

Details: `docs/lab8_testing.md`, `docs/lab8_test_protocol.md`,
`docs/lab8_static_analysis.md`, `docs/lab8_jtag_debugging.md`.

# 9. Security and privacy

- **Credentials** are typed in once over Serial and stored on the board. They are
  not in the source code or the firmware file, and they are never printed.
- **The stored credentials are obfuscated, not encrypted.** Someone with the board
  and the source code could decode them. The next level, AES with a hidden eFuse
  key, is documented but not built.
- **The web page** is read-only and answers only the local network.
- **No personal data:** the system measures signal strength. It can tell that
  something moved, but not who.

Details: `lab8_wifi_security_analysis.md`.

# 10. Sustainability

| Side | In this project |
|---|---|
| Environmental | Reusable development boards; a reflector of paper and foil; a clear path to lower energy use |
| Social and ethical | Movement sensing without cameras, identities or cloud storage |
| Economic | Cheap standard parts and low running cost |
| Lifetime and updates | Parts can be replaced one at a time; updated over USB, with room in flash for over-the-air updates |
| E-waste | Boards reused in the next project; electronics and batteries recycled |
| EU rules, if it were sold | The largest gap is secure updates, which the Cyber Resilience Act requires |

The project touches the Agenda 2030 goals 7 (energy), 9 (innovation) and 12
(responsible consumption).

Details: `lab8_kk3_energy.md`, section 9.

# 11. Conclusions

1. **A paper-and-foil reflector can find the direction to a router through a
   wall**, with an uncertainty of ± 15° when nine turns are averaged.
2. **The fixed links detect movement, and their layout gives the direction.**
   Calibration in an empty room is essential.
3. **Wi-Fi can react before a PIR** when a person approaches.
4. **The ESP32, not the Wi-Fi link, limits the throughput**, and the system needs
   only a small part of it.
5. **Response time and battery life pull in opposite directions.** The always-on
   radio gives a one-second response and about three days on a power bank.
6. **Measure before optimising.** The first improvement of the battery node saved
   nothing; the second, based on the measured times, nearly doubled the runtime.
7. **3D printer radar reflector improvs performance and accuracy.** 
   Test was performed with v8.10.8.   

# 12. Future work

- Get the index sensor working in the radar, and measure the router in a second
  position.
- Move the web server to its own task.
- complete the remaining tests
- implement a full library of small blocks/modules with exemples and corresponding tests
- Run the hardware tests automatically on a dedicated test server.
- Run the monitor through the r-test with rate-aware
  statistics as a high-rate active-sensing probe (`lab8_wifi_rt_design.md` §8.2)
- move the web   server and sampler off `loopTask` onto their own task so the page stays responsive
  during the blocking `r`/`w` test (removes the shaded freeze).

**AI Assistance:** This project was developed with assistance from Claude
(Anthropic), which supported coding, documentation and diagram creation.
The ideas, concepts, analysis and design decisions are the author's own. The
author has reviewed and tested the code, made selected modifications and
refinements, and clarified comments where appropriate.
Git and GitHub repositories, including version control and project
management, have been managed and controlled by the author.

**Intellectual Property Rights:** All intellectual property rights (IPR) in
the project, including its concepts, design, architecture, source code,
documentation and associated materials, are owned by the author. The use of
AI assistance does not transfer ownership of these rights to Anthropic or any
other third party.
