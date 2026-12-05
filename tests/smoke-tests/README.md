# tests/smoke-tests/ - on-target (hardware-in-the-loop tests)

Tests that talk to a **real, running board** over serial or HTTP. These are the
project's HIL tests.

## Rules
- Require an ESP32-S3 flashed and connected. **Never a required check on a cloud
  runner** (no board there) - run locally, or on a self-hosted runner labelled with the
  board (e.g. `[self-hosted, esp32]`).
- Get the port/IP from env vars or a gitignored config, never hard-coded, and
  **skip** (not fail) when they are absent:
  ```python
  port = os.environ.get("ESP_PORT")
  if not port:
      pytest.skip("ESP_PORT not set - no board")
  ```
- **No secrets committed** - SSIDs, passwords, MACs, IPs come from the environment.
- **Leave the board as you found it** - restore NVS/Wi-Fi state in teardown so runs
  don't interfere.
- Expect flakiness (USB re-enumeration, native-USB port change, watchdog resets):
  use timeouts and one retry, and reset the board on hang rather than blocking forever.
- One board = no parallelism; keep these suites independent and serialized.

## Run
```
set ESP_PORT=COM5          # PowerShell: $env:ESP_PORT="COM5"
pytest tests/smoke-tests
```
