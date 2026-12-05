---
title: "Lab 8 - Static analysis (cppcheck): method, findings, lessons"
author: "Johan Torstensson"
date: "2026-12-05"
---

# 1. What and why

Static analysis reads the source without running it and flags likely defects, dead
logic and risky constructs. We run **cppcheck** through PlatformIO (`pio check`) and
wire it into CI so every pull request is checked **before merge**. The merge gate
fails only on real defects (`--fail-on-defect=high`); style notes inform but do not
block.

# 2. Method

Local run:
```
pio check --skip-packages --fail-on-defect=high
```

CI: the same build/check runs on every PR into `main` (GitHub Actions), and the
`cppcheck` status is a *required check* in branch protection - a PR cannot merge until
it is green.

`platformio.ini` (noise filtered, real findings kept):
```ini
check_tool = cppcheck
check_skip_packages = yes
check_flags =
  cppcheck: --enable=style --inline-suppr
            --suppress=unusedFunction
            --suppress=noExplicitConstructor
            --suppress=useStlAlgorithm
            --suppress=*:*/.pio/libdeps/*
```

# 3. Findings and what we did

Starting point: **60 low-severity style findings, 0 high, 0 medium.** We drove the
*own-code* list to **0** by deciding each item on one rule (see §4).

| Finding | Count | Verdict | Action |
|---|---|---|---|
| `unusedFunction` on `setup`/`loop` | ~30 | False positive | Suppress - Arduino's framework calls them; cppcheck can't see that |
| `noExplicitConstructor` (LiquidCrystal_PCF8574, AccelStepper) | ~10 | Not our code | Suppress libdeps |
| `knownConditionTrueFalse` in `credentials.h` | 3 | False positive | Inline-suppress - `length` comes from an Arduino `String`, opaque to cppcheck, so it wrongly infers 0 |
| `cstyleCast` (pointer) in `lab8_bandwidth.cpp` | 11 | Real improvement | **Fixed**: `(uint8_t*)x` -> `reinterpret_cast<uint8_t*>(x)` |
| `knownConditionTrueFalse` at `bandwidth.cpp:1159` | 1 | Real redundancy | **Fixed**: removed a dead divide-by-zero guard |
| `useStlAlgorithm` in test sketches | 3 | Stylistic opinion | Suppress - a plain `for` loop is clearer here than `std::fill` |

**The two real fixes**

1. **C-style pointer casts -> `reinterpret_cast`.** A C cast `(T*)x` silently allows
   any conversion; `reinterpret_cast<T*>(x)` names exactly what is happening (bytes
   reinterpreted as another pointer type), is greppable, and is rejected if the intent
   is wrong. Example: `(const uint8_t*)"WEND"` -> `reinterpret_cast<const uint8_t*>("WEND")`.

2. **Dead div-by-zero guard removed.** The UDP report parser had:
   ```cpp
   unsigned long expected = maxSeq + 1;                 // seq starts at 0
   double lossPct = expected ? 100.0 * lost / expected : 0;
   ```
   `expected = maxSeq + 1` is always >= 1, so the `? ... : 0` branch is unreachable.
   cppcheck was correct, not a false positive. Simplified to:
   ```cpp
   double lossPct = 100.0 * lost / expected;            // expected is maxSeq+1, always >= 1
   ```

# 4. The rule we used: fix, or suppress?

For each finding, one question decided it:

- **Is the tool wrong (false positive), or is its suggestion not an improvement here?**
  -> **suppress** (and say why).
- **Is the tool right and the change makes the code better?**
  -> **fix.**

Suppress is therefore reserved for two narrow cases: the analyzer cannot see enough to
judge (opaque library types like `String`, framework-invoked `setup`/`loop`), or the
note is a style opinion whose "fix" would not actually improve the code
(`useStlAlgorithm` on a clear loop). Everything the tool got right - the C casts and
the dead guard - was fixed, not silenced.

# 5. Lessons

1. **A static-analysis gate is only useful if its signal is clean.** The raw 60-line
   list was mostly false positives (Arduino `setup`/`loop`, library headers) that
   would train us to ignore the output. Suppressing the *provably irrelevant* noise is
   what makes the remaining findings worth reading.
2. **Suppress honestly.** Each suppression is justified (false positive or non-improving
   style), never used to hide a real defect. A suppression that hides a bug is worse
   than no analysis.
3. **The analyzer's blind spots are predictable.** It cannot see into opaque library
   types (`String::length()` -> assumed 0) or framework call-backs, so those classes of
   warning are false by construction, not by luck.
4. **`reinterpret_cast` over C casts** documents intent and is searchable - a small,
   free readability win that the tool surfaced.
5. **"Always true/false" is worth reading.** Most were false positives, but one
   (`bandwidth:1159`) was a genuine dead branch. The same wording, two different causes -
   so each is judged on the code, not dismissed as a class.
6. **Gate on `high`, read the rest.** Blocking merges on style would be noise; blocking
   on real defects while still surfacing style keeps the gate trustworthy and the code
   tidy.

# 6. Result

Own-code findings: **0**. HIGH/MEDIUM: **0**, before and after - no latent serious
defects were present. The value was in the two real fixes, a clean recurring signal,
and a merge gate the team can trust.
