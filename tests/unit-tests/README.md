# tests/unit-tests/ - hardware-free tests

Pure logic, math and output-parsing tests. **No board, no network, no serial port.**

## Rules
- Must pass on a plain machine with nothing attached - this is what **cloud CI runs**
  on every PR, and the merge gate depends on it.
- No `pyserial` open, no HTTP request to a board, no reliance on a COM port existing.
- Test things like: parsing a `WPERF` / `CRED_STATUS` serial line, loss %/jitter math,
  role truth tables, INA226 raw -> current/power conversion.
- Fast and deterministic: no `sleep`, no timing-dependent assertions.
- If a test here starts needing a board, it belongs in `../smoke-tests/`, not here.

## Run
```
pytest tests/unit-tests
```
