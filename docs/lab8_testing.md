---
title: "Lab 8 - Test strategy and plan (KK3 Testplanering)"
author: "Johan Torstensson"
date: "2026-12-05"
---

# 1. Purpose

How the project is tested, what runs where, and what is automated versus manual.
This is the overview; the detailed rules live next to the code (per-directory
`README.md`) and in the companion documents referenced below.

# 2. The test pyramid

From cheapest/fastest (run often, gate merges) to most expensive (run deliberately):

```
            ┌─────────────────────────────┐
            │  Manual hardware / rig tests │   deliberate, by hand
            ├─────────────────────────────┤
            │  Smoke / HIL (on a board)    │   local now; HIL-server later
            ├─────────────────────────────┤
            │  Unit tests (no hardware)    │   cloud CI, every PR  ← merge gate
            ├─────────────────────────────┤
            │  Static analysis (cppcheck)  │   cloud CI, every PR  ← merge gate
            └─────────────────────────────┘
```

The lower two run automatically on every pull request and **gate the merge**. The
upper two need hardware and are run against a real board.

# 3. What runs where

| Layer | Tool | Location | Automated? | Gates merge? |
|---|---|---|---|---|
| Static analysis | `pio check` (cppcheck) | cloud CI (GitHub Actions) | yes, every PR | yes (`--fail-on-defect=high`) |
| Build | `pio run` | cloud CI | yes, every PR | yes |
| Unit tests | `pytest tests/unit-tests` | cloud CI | yes, every PR | yes |
| Smoke / HIL | `pytest tests/smoke-tests` | local PC, or the HIL-server | local now; HIL-server later | no (needs hardware) |
| Manual hardware | by hand + logbook | bench | no | no |

**Rule:** classify a test by its *dependency*, not its topic. Anything that opens a
serial port or hits the board's IP is a smoke/HIL test and cannot run on a cloud
runner; pure logic is a unit test and backs the gate.

# 4. The CI gate

GitHub Actions (`.github/workflows/ci_build.yml`) runs build + static analysis + unit
tests on every PR into `main`. A branch-protection ruleset makes the `build` check
**required**, so no PR merges past a red check.

- Static analysis config and suppression policy: see `lab8_static_analysis.md`.
- Per-directory rules (unit vs smoke, secrets policy): see the `README.md` in
  `tests/`, `tests/unit-tests/`, `tests/smoke-tests/`, and `test/`.
- Source-level debugging (JTAG): see `lab8_jtag_debugging.md`.

# 5. Unit vs smoke (Python), and C++ Unity

Two Python layers, one C++ layer, kept in separate folders because the **runners**
differ:

- `tests/unit-tests/` - `pytest`, no hardware, cloud CI.
- `tests/smoke-tests/` - `pytest`, needs a live board (serial/HTTP). Skips itself
  when `ESP_PORT` is unset, so `pytest` is safe to run anywhere: unit always runs,
  smoke runs only when a board is present.
- `test/` - C++ Unity via `pio test` (`test_native_*` on `env:native` for CI,
  `test_hil_*` on the board env). Reserved; populated as on-target C++ tests are added.

# 6. The HIL-server - planned, with allocated hardware

Running the smoke/HIL tests against real hardware needs a machine with the boards
attached (cloud runners have none). The plan is a dedicated, headless **HIL-server**:
one always-on box that **hosts a Jenkins server** to manage the hardware jobs and has
the devices under test (DUTs) wired to it.

> **Status: planned, to be built after KK3.** The HIL path is captured here but is not
> part of the current cloud CI. Until the HIL-server exists, smoke tests are run
> manually on a development PC with `ESP_PORT` set.

## 6.1 Why a Jenkins server (not just a runner)

A GitHub Actions self-hosted *runner* would be enough to run HIL jobs on PRs. A
**Jenkins server** is the deliberate choice because the rig is meant to grow:

- **Scheduled regression** - weekly (or nightly) HIL runs against real hardware, on a
  cron, independent of PRs. Catches drift, flaky hardware, and library/toolchain
  changes over time.
- **History and trend** - a dashboard of results over weeks (power, loss %, jitter),
  which GitHub Actions does not show well.
- **Many platforms, one hub** - the server manages jobs across several DUTs/platforms,
  not just one board (see 6.3).
- **Industry-standard** - running a Jenkins controller + agents against a real rig is
  how HIL labs are actually built; a worthwhile skill in its own right.

Cloud CI stays on **GitHub Actions** (build, cppcheck, unit tests - fast, free). The
**Jenkins server owns the HIL layer** on the bench. The two coexist; they do not
overlap. Note: Jenkins is free and open source (MIT).

## 6.2 Allocated hardware

| Role | Device | Note |
|---|---|---|
| HIL-server | **Lenovo ThinkCentre M720q Tiny** - Core i5-8400T (6c, 1.7 GHz), 8 GB RAM, 256 GB SSD, x86-64, headless, Ubuntu Server LTS | always-on; hosts the Jenkins controller **and** acts as the agent wired to the DUTs. Ample for Jenkins (Java) + build + flash + pytest |
| DUT #1 | **echo-server node C** ("echo-server3") | freed for HIL once the radar measurements are done; carries an INA226, so HIL can assert on real power as well as serial/HTTP |
| DUT #2+ | **Raspberry Pi** and other platforms (future) | the server is built as a multi-platform hub, not single-board |

Node C is the first DUT: an echo node (exercises the Wi-Fi/echo path) with an INA226
for power assertions. The switch-over happens **after the radar reflector measurements
are complete** - the same board is reused. Further platforms (Raspberry Pi, etc.) are
added as additional DUTs/agents under the same Jenkins server over time.

**Network.** The whole rig already runs on the **5G router**, so the HIL-server joins
the same network and subnet as the nodes - connect it by **Ethernet** (it needs no
Wi-Fi of its own). Requirements:

- **Same subnet as the DUTs** so the HTTP smoke tests reach each board's IP. (USB
  serial/flash works regardless of network; only the HTTP tests need this.)
- **Client isolation off** on the 5G router, or the server cannot reach the nodes' IPs.
  The nodes already talk to each other on this network, so it is likely already off -
  verify when the server is added.
- **DHCP reservation + hostname** - bind the server's MAC to a fixed lease with hostname
  `hil-server`, and reserve each DUT's address too (node C first), so jobs can target a
  stable IP instead of discovering it.

**Coverage: system-level vs per-node.** The HIL layer tests at two scopes, and they
complement each other:

- **Web E2E (HTTP) = system-level.** Controller A serves one web page
  (`lab8-esp32.local`) that aggregates all three nodes - Link A/B/C, PIR at B, signal,
  spread, bandwidth. A Playwright/API test against that page exercises the **whole rig
  as an integrated system**, not a single board. Implemented:
  `tests/smoke-tests/test_web_status_e2e.py` and `test_web_https_e2e.py` (Playwright),
  and `test_web_status_selenium.py` (Selenium - base for real mobile-browser testing on
  an Android tablet via adb). All pass against a live board; HTTPS checks are gated on
  `ESP_HTTPS=1` until the TLS endpoint ships.
- **Serial / USB = per-node.** With one board on the USB cable at a time, serial tests
  flash and assert on that **single node** (e.g. `CRED_STATUS`, `WPERF`, INA226 at
  0x44). This is where the on-target C++ Unity suites (`test_hil_*`) also run.

So the web E2E proves the three nodes integrate and the page reflects them; the serial
tests prove each node in isolation. Both run from the HIL-server - the web test over
the shared subnet, the serial test over USB to the node under test.

## 6.3 Architecture

GitHub does not log in anywhere. Jenkins on the HIL-server receives a webhook (or runs
on its own schedule), builds the job, flashes the DUT over USB, runs the tests, and
reports back.

```
PR / weekly cron ─► Jenkins server (HIL-server, ThinkCentre)
                         │  (controller + local agent)
                         ├─ USB ─► DUT #1  node C / echo-server3   (/dev/esp-nodeC)
                         ├─ USB ─► DUT #2  Raspberry Pi            (future)
                         └─ USB ─► ...                             (future)
         results ◄───────┘  (dashboard + commit status back to GitHub)
```

For GitHub PRs, Jenkins reports the result as a commit status; for weekly runs it just
records to its own history. HTTP tests reach each DUT over the shared 5G-router subnet.

## 6.4 Setup steps (for when it is built)

**OS and access**
- Ubuntu Server LTS (no desktop); enable OpenSSH; DHCP reservation, hostname `hil-server`.
- A dedicated, non-admin user for the Jenkins/agent processes (least privilege).

**Jenkins**
- Install Jenkins (LTS) + Java; reach the UI on `http://hil-server:8080`.
- Create the HIL pipeline job(s): a PR-triggered job (GitHub webhook) and a scheduled
  job (cron, e.g. weekly `H H * * 1`).

**Serial access (stability matters)** - node C appears as `/dev/ttyACM0` (native USB)
or `/dev/ttyUSB0` (UART bridge). Grant access without root and pin a stable name:
```bash
sudo usermod -aG dialout <jenkins-user>     # re-login after
# find ids: udevadm info -a /dev/ttyACM0 | grep -E 'serial|idVendor'
echo 'SUBSYSTEM=="tty", ATTRS{idVendor}=="303a", ATTRS{serial}=="XX:XX:XX", SYMLINK+="esp-nodeC"' \
  | sudo tee /etc/udev/rules.d/99-esp.rules
sudo udevadm control --reload && sudo udevadm trigger
```
Node C is then always `/dev/esp-nodeC`, regardless of plug order. Each further DUT gets
its own stable symlink (`esp-nodeX`, `rpi-...`).

**Toolchain (on the agent)**
```bash
sudo apt update && sudo apt install -y python3 python3-venv python3-pip git
python3 -m venv ~/pio-venv && source ~/pio-venv/bin/activate
pip install platformio pytest pyserial pytest-timeout
```

**Pipeline step (per DUT)**
```bash
source ~/pio-venv/bin/activate
pio run -e esp32-s3-devkitc-1 -t upload --upload-port /dev/esp-nodeC
ESP_PORT=/dev/esp-nodeC pytest tests/smoke-tests
```

## 6.5 Must-haves to do it right

- **Security:** Jenkins executes pipeline code on your machine. On a public repo, fork
  PRs could run arbitrary code - keep the repo private, restrict who can trigger HIL
  jobs, and keep Jenkins patched.
- **Isolation:** dedicated non-admin user; nothing else of value on the box.
- **Recovery:** a hung test must time out and reset the board (DTR/RTS, or a
  USB-switched power cycle), not block the agent. Use `pytest-timeout`.
- **Serialize per board:** one DUT = one executor; don't let two jobs fight over a port.
- **Teardown:** smoke tests restore NVS/Wi-Fi state so one run does not affect the next.

## 6.6 First milestone

Get the *chain* green before writing many tests: Ubuntu + Jenkins + dialout + udev
symlink + one trivial smoke test on node C ("INA226 answers at 0x44"). Once a job shows
that HIL check pass on real hardware, add scheduled runs and further DUTs.

# 7. Test frameworks and tools (planned expansion)

The board serves a web page (status / performance) and HTTP endpoints, so the HIL layer
is a natural home for modern **API** and **browser end-to-end (E2E)** testing, run on
the HIL-server against the live device. These are smoke/HIL tests (they need a running
board) and live in `tests/smoke-tests/`, driven by Jenkins - not part of the cloud gate.

| Tool | What it tests here | Layer / where |
|---|---|---|
| **pytest + httpx / requests** | API tests against the board's HTTP endpoints (status/control, web-status JSON, echo/WPERF) | smoke/HIL (pure parsing of a captured response can be a unit test) |
| **Playwright** (recommended) | Browser E2E: load the ESP's web page in headless Chromium, assert it renders and the live values update (throughput, power); drive controls | HIL-server, headless browser |
| **Selenium** | Same idea, the classic/older standard - use if a Selenium Grid or existing skill is wanted | HIL-server |
| **Schemathesis / OpenAPI** | Contract tests, if the endpoints are described by a spec | smoke/HIL |
| **Robot Framework** | Keyword-driven, readable test cases - popular in embedded/HIL QA, good for a shared rig | HIL-server |
| **k6 / Locust** | HTTP load against the web server (small target - sanity, not stress) | HIL-server, occasional |
| **pytest-html / Allure** | Test reports and history, surfaced in the Jenkins dashboard | reporting |

**Implemented so far** (all green against a live board): Playwright
(`test_web_status_e2e.py`, `test_web_https_e2e.py`) and Selenium
(`test_web_status_selenium.py`). Both frameworks are kept on purpose - Playwright for
fast host E2E, Selenium as the base for real-device (Android via adb) testing.

Notes:
- **Playwright over Selenium** for new work: faster, built-in auto-wait, first-class
  headless, one install, Python or JS. Selenium stays an option for an existing
  Grid/skill - or, as here, for driving a real mobile browser on a physical device.
- **Classify the same way:** anything that drives a browser or hits the board's IP is a
  smoke/HIL test (HIL-server). Only pure response-parsing/logic belongs in unit tests
  and the cloud gate.
- These frameworks install on the HIL-server (headless Chromium for Playwright/Selenium)
  and run as Jenkins pipeline steps, on PR and on the weekly schedule.

# 8. Why this split

- **Trust the gate:** blocking merges only on real defects (HIGH) and hardware-free
  tests keeps the signal clean and the gate fast; nobody learns to ignore it.
- **Hardware is the slow, flaky layer:** keeping it out of the cloud gate avoids false
  reds from USB re-enumeration, port changes and watchdog resets.
- **Separation by runner:** Python (`pytest`) and C++ (`pio test`) live apart so each
  runner sees only what it can execute.
- **HIL on its own server:** real-hardware regression runs on the Jenkins HIL-server,
  on a schedule and with history, separate from the fast cloud gate.
