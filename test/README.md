# test/ - PlatformIO Unity tests (C++)

This folder is **only** for C/C++ Unity tests run by `pio test`. It is separate from
`tests/` (Python / `pytest`) on purpose - different runner, different language. Do not
put Python here, and do not put C++ Unity tests under `tests/`.

## Layout
One subfolder per suite, `test_<name>/`, each selected by env + filter:

```
test/
  test_native_math/    # pure logic  -> env:native   (runs in cloud CI)
  test_native_roles/
  test_hil_ina/        # needs hardware -> env:esp32-s3-devkitc-1 (local / self-hosted)
  test_hil_nvs/
```

## Rules
- `test_native_*` build and run on `env:native` with no hardware - safe for cloud CI.
- `test_hil_*` need the board; run with `pio test -e esp32-s3-devkitc-1`.
- Keep each env's scope with `test_filter` in `platformio.ini` so `native` never tries
  to build a hardware test (and vice versa):
  ```ini
  [env:native]
  platform = native
  test_filter = test_native_*

  [env:esp32-s3-devkitc-1]
  test_filter = test_hil_*
  ```

## Run
```
pio test -e native                        # hardware-free (CI)
pio test -e esp32-s3-devkitc-1 -f test_hil_*   # on-target, local
```

> If this project has no C++ Unity tests yet, this folder may be empty - the rules
> above apply the moment one is added.
