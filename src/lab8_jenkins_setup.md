---
title: "Lab 8 - HIL-server (Jenkins) setup"
author: "Johan Torstensson"
date: "2026-12-14"
---

# 1. Purpose

Step-by-step installation of the planned HIL-server (Lenovo ThinkCentre M720q,
Ubuntu Server LTS) with Jenkins and the first DUT (node C). Why the server exists and
how it fits the test strategy is in [`lab8_testing.md`](lab8_testing.md) section 6;
this file only holds the commands. Run them when the server is built.

# 2. Setup steps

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

# 3. Security checklist

Follow `lab8_testing.md` section 6.5: private repo, restricted HIL triggers, Jenkins
kept patched, dedicated non-admin user, timeouts and teardown.
