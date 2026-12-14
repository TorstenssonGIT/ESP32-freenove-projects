# KK3 hand-in set: Lab 8 Wi-Fi on the ESP32-S3 (2026-12-14)

Built from `main` at 6158deb (after the src → docs move). The layout is the repository's `docs/`.

## Contents

| Document | .md | PDF | Note |
|---|---|---|---|
| lab8_kk3_design_report | ✓ | ✓ new | KK3 overview |
| lab8_kk2_design_report | ✓ | ✓ as handed in | KK2, not touched |
| lab8_wifi | ✓ | ✓ new (first PDF) | Plan, features, tests, status and documents |
| lab8_wifi_requirements | ✓ | ✓ new | Requirements, status 2026-12-14 |
| lab8_kk3_energy | ✓ | ✓ new | Energy and resources |
| lab8_wifi_performance | ✓ | ✓ new | Throughput |
| lab8_wifi_rt_design | ✓ | ✓ new | Real-time design |
| lab8_wifi_security_analysis | ✓ | ✓ new | Security |
| lab8_radar_reflector | ✓ | ✓ new | Radar phase 1 |
| lab8_testing, lab8_test_protocol, lab8_static_analysis, lab8_jtag_debugging | ✓ | – | Linked from the KK3 report |

PDFs: pandoc + `src/req_kk2.css` → headless Chrome, as before. The requirements and
lab8_wifi PDFs wrap long file names in table cells so the page does not shrink.

## Changes against `main` (`changes_vs_main.diff`)

- **lab8_wifi_requirements.md, lab8_wifi.md, lab8_testing.md:** the KK3 review fixes from
  2026-12-13 were missing on `main` (the 2026-12-14 edits started from the older file).
  Re-applied on top of today's status changes: FR-CONN-4 status, 8.4b / motor-sensor /
  movement-monitor rows, Board C glossary; A/B/C addresses and INA226 on board C;
  public-repo Jenkins note. The 8.6 row keeps today's wording.
- **lab8_kk3_design_report.md:** §3.2: the two phase 2 images lacked `.png`, and the first
  result-table row was broken (missing `|`, a tab). Text corrected: board is the Adafruit
  ESP32-S3 Reverse TFT Feather (5691), the router was 10 m from board D, details link to
  `lab8_phase2.md`.
- **lab8_wifi.md:** the missing router screenshot is replaced by
  `lab8_screenshot_three_boards_web_page.png` (all three links live, 2026-11-24).

## PR description

**Branch:** `docs/lab8-kk3-handin`

### Summary
KK3 hand-in set: regenerated PDFs for all KK3 documents and the KK3 review fixes re-applied
on top of the 2026-12-14 status changes. KK2 is not touched.

### Changes
- `docs/lab8_wifi_requirements.md` (+ PDF), `docs/lab8_wifi.md` (+ new PDF), `docs/lab8_testing.md`: KK3 review fixes re-applied
- `docs/lab8_kk3_design_report.md` (+ PDF): phase 2 image links and table fixed
- `docs/*.pdf`: energy, performance, real-time design, security analysis, radar reflector regenerated from the current sources

### Testing
- [x] All PDFs built; images and formulas render
- [X] `git status`: no credentials
