# Research log — 2026-11-29

## Evidence and limits

The findings below come from read-only analysis of the user's local game executables and resource index. Addresses are preferred-image virtual addresses (image base `0x140000000`) or explicitly labeled RVAs. Runtime code uses the actual module base for ASLR.

No achievement has been unlocked during development. No game files have been patched on disk. The runtime experiment remains unverified in a live game until a controlled practice match is completed.

## Inspected builds

| Renderer | Executable SHA-256 | Gold gate RVA | Game pointer RVA | Private-stats integer RVA | PvP-achievements integer RVA |
| --- | --- | --- | --- | --- | --- |
| OpenGL | `1bddecaa4e86850412f96e3117978bce1ec7bb701ae1b5a33120c21e4421e51e` | `0x3bf50c` | `0x4414d50` | `0x44974e0` | `0x44971c0` |
| Vulkan | `3d8b4393649f80bdae85c19ae2c985c45ec9ac54f74ab04a18816e30ead63c21` | `0x3bfbac` | `0x5b0f6d0` | `0x5b91e60` | `0x5b91b40` |

These hashes identify the actual inspected files. No Steam build number is inferred from them.

## A Memorable Performance

The local resource declaration associates `GAME_ACHIEVEMENT_53` with one `STAT_MP_PHOENIX_GOLD_RATINGS` in `DUR_PROFILE_MP`. The stat enum value is `0x458`.

The OpenGL match-results code at `0x1403bf279` through `0x1403bf560` classifies Bronze, Silver, Gold, and Slayer ratings, updates rating statistics, and considers achievement `0x35` (53). Gold classification compares the computed score with the native Gold and Slayer thresholds. Slayer has its own counter; the terminal award flag also includes Slayer. The first controlled test should use Gold to remove uncertainty about threshold handling.

Immediately before the achievement call, the code tests session fields `+0x178`, bit 3, and `+0x164 > 1`. The exact same session-field test is used by the code guarded by `metrics_allowStatsAndXPInPrivateMatch`; this is the basis for identifying it as the private-match predicate.

Unlike those generic metric paths, this achievement call does **not** consult that override. It skips the award when the session predicate is true:

```text
test bl, bl         ; earned an eligible rating
je   skip_award
test al, al         ; private-match predicate
jne  skip_award     ; experimental patch site
...                ; additional profile eligibility check
...                ; native achievement-system call with ID 53
```

The prototype changes only `75 35` to `90 90` at the listed RVA. It retains the score checks, statistics, profile eligibility check, and native award call. It supplies no fabricated score, counter, or achievement ID at runtime. It does not force the achievement merely by running.

**Established:** a separate private-session gate exists on the native award path.

**Still to test:** whether passing that gate is sufficient in a practice session, given the remaining checks. A successful controlled match is required before labeling this a working fix.

## Threat Assessment

The local resource declaration associates `GAME_ACHIEVEMENT_39` with 20 `STAT_EQUIPMENT_THREAT_PULSE_DETECTED` in `DUR_PROFILE_MP`. The stat enum value is `0x42a`; `0x429` is the separate Threat Pulse kills stat.

OpenGL trace anchors:

| Location | Observed role |
| --- | --- |
| `0x140b92bf0` | Detection loop constructing `idClientGameMsg_ThreatPulseDetection`. |
| `0x14222e5d8` | Message vtable. |
| `0x140b33250` | Message `Execute`, supported by its embedded function-name string. |
| `0x140b332ec` | Chooses stat `0x42a` for a detection. |
| `0x140ca0dc0` | Routes the event through the metrics manager and player slot. |
| `0x140cab660` | Updates the selected stat and invokes its metric processing. |

This shows a client-to-server gameplay message and the native stat path. It does **not** establish where bot practice stops making progress. The next test should distinguish missing detections/messages from disabled processing or persistence. No arbitrary bypass has been applied to this path.

The read-only probe follows the global game pointer, then `+0x49fe30` to the metrics manager. The manager has twelve metric objects starting at `+0x30`, stride `0xada8`. A metric object's stat table pointer is at `+0x30`; each stat entry is `0x20` bytes. The native integer-update routine increments entry `+0x0c`, which the log labels `pending`. Other exposed entry fields remain labeled raw until their semantics are established. Sampling may miss short-lived pending values.

## Development validation

- Cross-compiled the Windows x64 prototype with MinGW-w64 and CMake.
- Ran its native Windows self-test, including executable-memory writes and restoration.
- Checked the full Gold-gate instruction signature and both stat-enum mappings against each inspected executable using `tools/verify_game_build.py`.
- Verified that the tool reports the absence of a running game without attempting a patch.
- Attached to the running OpenGL build, verified both progression cvars were already `1`, applied the Gold gate patch, and read it back successfully. The game continued running while a practice test was started.
- Read-only logging resolved the active metrics manager and player tables. Target stat entries were initially empty; their raw fields must not be presented as proven lifetime counters.
- Achievement unlocking remains pending the controlled gameplay result.

## Scope

The desired implementation makes real practice-match gameplay eligible for the existing achievements. The current delivery is a temporary runtime patch/controller for investigating that behavior. DLL packaging comes after gameplay confirmation. Direct Steam achievement setters are outside this project's scope.
