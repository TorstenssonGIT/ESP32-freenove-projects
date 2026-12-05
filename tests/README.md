# tests/ - test suites and rules

This folder holds the project's **Python** tests, run with `pytest`.
(C++ Unity tests, if any, live in `test/` - a different runner, `pio test`.
Do not mix the two in one folder.)

## Layout

| Folder | Needs hardware? | Runs where | Runner |
|---|---|---|---|
| `tests/unit-tests/`  | No - pure logic / parsing | Cloud CI (GitHub Actions) + locally | `pytest tests/unit-tests` |
| `tests/smoke-tests/` | Yes - a live board over serial/HTTP | Locally, or a self-hosted runner with an ESP attached | `pytests tests/smoke-tests` |

## Rules

1. **Classify by dependency, not by topic.** A test that opens a COM port or hits the
   board's IP goes in `smoke-tests/`. A test that only checks logic, math or output parsing
   goes in `unit-tests/`.
2. **`unit-tests/` must run with no hardware and no network.** If it needs a board, it is not
   a unit test - move it to `smoke-tests/`.
3. **Naming:** `test_*.py` or `*_test.py`, one concern per file. Name the thing under
   test (`test_lab8_wifi_scan.py`), not the mechanism.
4. **CI gates on `unit-tests/` only.** `smoke-tests/` is never a required check on a cloud runner -
   it would always fail without a board. Run it locally or on a labelled self-hosted
   runner.
5. **No secrets in tests.** No SSIDs, passwords, MACs or IPs committed. Read them from
   env vars or a gitignored config, and skip the test if they are absent.
6. **Smoke tests clean up after themselves** - leave the board in the state they found
   it (NVS, Wi-Fi) so the next run is not affected.

## Run

```
pytest tests/unit-test                 # fast, hardware-free (what CI runs)
pytest tests/smoke-test                # needs a board plugged in
pytest tests/smoke-test -k web_status  # one suite
```
