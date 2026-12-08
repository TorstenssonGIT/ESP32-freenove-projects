# KK3 coverage checklist (working index — not a deliverable yet)

Purpose: make sure every KK3 topic lands in a **building block** document. KK3 itself
(the completion/overview report) is assembled from these at delivery; this table is its
skeleton. Status: ✅ done · 🟡 partial · ⬜ to do.

Last updated: 2026-12-08.

## KK3 lesson topics → where they live

| KK3 topic | Building block | Status |
|---|---|---|
| Ström, effekt, energi; batteritid som beräkning | `lab8_kk3_energy.md` §1 | ✅ |
| Var strömmen tar vägen (component breakdown) | `lab8_kk3_energy.md` §2 | ✅ |
| Energilägen & uppvakningskällor | `lab8_kk3_energy.md` §3 | ✅ |
| Duty cycling | `lab8_kk3_energy.md` §4 | ✅ |
| Kursens energimetod + gränser | `lab8_kk3_energy.md` §5 | ✅ |
| Från energibudget till optimering, steg för steg | `lab8_kk3_energy.md` §6 | ✅ |
| Radiooptimering + beräkning på noden (edge vs cloud) | `lab8_kk3_energy.md` §7 | ✅ |
| Minnes- & CPU-optimering (real RAM/flash, threads) | `lab8_kk3_energy.md` §8 | ✅ |
| Hållbar utveckling (miljö, socialt/etiskt, ekonomiskt; Agenda 2030; no PII) | `lab8_kk3_energy.md` §9 | ✅ |

| Uppmätta tider för energibudgeten, och en uppmätt optimering | `lab8_kk3_energy.md` §4.1; firmware `lab8_energy_timing.cpp` | ✅ |
| Livslängd, OTA, e-avfall, EU-regler | `lab8_kk3_energy.md` §9 | ✅ |
| Testprotokoll, självtest, felsökning på mål | `docs/lab8_test_protocol.md` | ✅ |

## Project-completion items (KK3 = "all documents complete + energy/resource usage")

| Item | Building block | Status |
|---|---|---|
| Development complete (v8.6.x, all features working) | `lab8_wifi.md` feature list | ✅ |
| 8.6.2 bandwidth web visualisation (per-size charts, NTP timestamps, r-gap) | `lab8_wifi.md`; firmware `src/lab8_bandwidth.cpp` | ✅ |
| Versioning scheme (v8.SECTION.N) | firmware header + web page | ✅ |
| RT implications: blocking r-test, off-core web server, same-link sensing | `lab8_wifi_rt_design.md` §8.1, §8.2 | ✅ |
| Resource usage (RAM 18.7 %, flash 34.4 %, threads) | `lab8_kk3_energy.md` §8 | ✅ |
| Finding: Wi-Fi spread leads the PIR on approach | `lab8_wifi.md` (movement test) | ✅ |
| Supply check: A+motor on KVM 100 W USB-C; B on 5 V/3 A power bank | `lab8_kk3_energy.md` §2, §4 | ✅ |
| Regulator is a linear LDO (verified, DevKitC-1) | `lab8_kk3_energy.md` §2, §5 | ✅ |
| Wi-Fi performance investigation (why ~3 Mbit/s): w-test + iperf3 (v8.7.0) | `lab8_wifi_performance.md`; `lab8_wifi.md` §8.7 | ✅ |
| w windowed UDP throughput test, hardware-verified (ESP ~11, link ~48 Mbit/s) | firmware v8.7.0; `udp_perf.py` | ✅ |
| Radar reflector (block 7, phase 1): build rig + sweep RSSI vs angle | `lab8_radar_reflector.md` §9.1; firmware `lab8_radar_phase1.cpp` | ✅ 150° ± 15° through a wall |

> Note: the **INA226 power demo** (`lab8_ina226_demo.*`, firmware v8.7.1) is a standalone
> demo under **building block 8** (sensor/power test), not a KK3 deliverable. The INA226
> *energy numbers* it feeds do land in KK3 via `lab8_kk3_energy.md` §2.

## Documents in the KK3 set (all final, English)

| Document | Role | State |
|---|---|---|
| `lab8_wifi.md` | Plan, feature list/status, tests, findings, photos | updated |
| `lab8_wifi_requirements.md` (+PDF) | Requirements with IDs, verification | final |
| `lab8_wifi_rt_design.md` (+PDF) | Real-time design; §8.1/8.2 added | updated |
| `lab8_radar_reflector.md` (+PDF) | Reflector physics, mechanics, calibration, phase 1 results | updated |
| `lab8_wifi_security_analysis.md` (+PDF) | Assets, threats, credential protection | final |
| `lab8_kk2_design_report.md` (+PDF) | KK2 overview (links the above) | final |
| `lab8_kk3_energy.md` (+PDF) | **New:** energy + resource usage | done |
| `lab8_wifi_performance.md` (+PDF) | **New:** Wi-Fi performance (w-test + iperf3) | done |
| `lab8_kk3_design_report.md` (+PDF) | **New:** KK3 overview (links the above) | draft for review |

## Remaining work (to finish KK3)

1. ✅ **8.7.1 demo** — flash and hardware-test v8.7.1: PIR off on C, `c_p_mw` on A's
   MOVE line, INA226 power on C (idle + under load). Then verified merge.
2. ✅ **Build the reflector rig and test** — block 7, phase 1: build the papperslöjd
   reflector (λ/4 foil/card on the motor axis), phase-1 firmware (one turn, log RSSI
   vs angle via the TMAG5273 index), hardware test.
3. 🟡 **Finish KK3** — overview report assembled; review and Swedish Word versions remain.

## Open / deferred

- ⬜ **Multi-threaded web server / sampler (FreeRTOS task + mutex)** — move the web
  server and sampler off `loopTask` onto their own task so the page stays responsive
  during the blocking `r`/`w` test (removes the shaded freeze). Analysis in
  `lab8_wifi_rt_design.md` §8.2 / `lab8_kk3_energy.md` §8.1. **Sequencing: keep the
  current single-threaded design until the reflector system is up and running, then
  do this** — it is not a necessity, so no risk to the working build before then.
- 🟡 **KK3 design report** (`lab8_kk3_design_report`) — assembled 2026-12-08; to be reviewed.
- ⬜ **Swedish Word versions** — all docs; deferred until delivery (no translation before then).
- ✅ "Wi-Fi leads the PIR on approach" is in the KK3 design report (section 4 and
  conclusion 3). The KK2 report stays as handed in.
- ⬜ Future work (not required): run the monitor through the r-test with rate-aware
  statistics as a high-rate active-sensing probe (`lab8_wifi_rt_design.md` §8.2).
