# Research log — 2026-11-29

## Evidence and limits

The findings below come from read-only analysis of the user's local game executables and resource index. Addresses are preferred-image virtual addresses (image base `0x140000000`) or explicitly labeled RVAs. Runtime code uses the actual module base for ASLR.

**Confirmed gameplay results:** the user received **A Memorable Performance** after earning a Gold rating in a practice match against bots, then received **Threat Assessment** after genuine Threat Pulse scans with the local-dispatch patch active. Both tests used the inspected OpenGL build. The tool did not directly award either achievement. No game files have been patched on disk. Live Vulkan behavior remains unverified.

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

**Confirmed in gameplay:** passing that gate was sufficient in the user's OpenGL practice match. The user reported receiving the achievement after earning the rating. The other eligibility checks remained intact. Vulkan is statically matched but still needs its own gameplay test.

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

Before the Threat Pulse patch, live read-only logging captured real bot detections with their native `reported` flag set, while the target stat remained zero. Thus the gameplay detector was running and finding bots; the loss occurred after detection reporting.

The message vtable's `+0x38` policy slot points to `0x140722ed0`, the engine's constant-false method. In the message dispatcher at `0x140b35950`, that policy controls calling the native local execution helper at `0x140b34a10`. The helper reaches the message's existing `Execute` method through vtable slot `+0x10`.

The working patch replaces that one vtable pointer with `0x1407ca090`, the engine's existing constant-true method. The policy pointer's RVA is `0x222e610`. Addresses written at runtime include the actual module base. The tool validates the `Execute` pointer and both constant method bodies before changing anything.

This restores local processing of actual detection messages. It does not construct synthetic detections, change the 20-detection requirement, set a stat to a desired value, or call the achievement API. Subsequent live logging showed the local Threat Pulse stat moving from zero to 9 and then 23; the user reported **Threat Assessment** unlocking. Only the OpenGL implementation was tested and enabled. Online transport behavior and Vulkan require separate investigation.

The read-only probe follows the global game pointer, then `+0x49fe30` to the metrics manager. The manager has twelve metric objects starting at `+0x30`, stride `0xada8`. A metric object's stat table pointer is at `+0x30`; each stat entry is `0x20` bytes. The native integer-update routine increments entry `+0x0c`, which the log labels `pending`. Other exposed entry fields remain labeled raw until their semantics are established. Sampling may miss short-lived pending values.

## Development validation

- Cross-compiled the Windows x64 prototype with MinGW-w64 and CMake.
- Ran its native Windows self-test, including executable-memory writes and restoration.
- Checked the full Gold-gate instruction signature and both stat-enum mappings against each inspected executable using `tools/verify_game_build.py`.
- Verified that the tool reports the absence of a running game without attempting a patch.
- Attached to the running OpenGL build, verified both progression cvars were already `1`, applied the Gold gate patch, and read it back successfully. The game continued running while a practice test was started.
- Read-only logging resolved the active metrics manager and player tables. Target stat entries were initially empty; their raw fields must not be presented as proven lifetime counters.
- The user completed the controlled OpenGL practice test and reported the Gold-rating achievement unlocking.
- With the separate Threat Pulse local-policy patch active, real scans incremented the native stat and the user reported the second achievement unlocking.
- Both runtime modifications were explicitly restored and read back as original before the user closed the game. Development loggers were stopped. The user's existing private-stat and PvP-achievement cvars were already `1` and were left unchanged.
- Final disk verification matched both executable SHA-256 hashes above. The installed LegacyMod DLL matched the inspected upstream DLL (`6cca6cbb8d79a513e19b5cb677d7150b755487b0615b17322286c453a0e67330`). The game directory has no new development files; its existing LegacyMod was preserved. Its normal log grew as the game ran.

## Scope

The implementation makes real practice-match gameplay eligible for the existing achievements. The current delivery is a tested runtime patch/controller. The second phase now implements independent DLL loading and packaging; see [compatibility](compatibility.md) for the integration test record. Direct Steam achievement setters are outside this project's scope.

## Independent DLL phase

The DLL restores native registration before static initialization, through a one-shot QueryPerformanceCounter import hook and licensed MinHook trampolines. It forwards DirectInput to the absolute system DLL, without chaining LegacyMod. Command definitions and compatibility messages are independently implemented native ABI wrappers.

An initial window-procedure console prototype displayed text but did not establish working command submission. Its replacement routes opening zero and closing Escape through native console event handling. Input uses DIK scan codes, with tests covering literal zero, modifiers, autorepeat, key releases and unmodified native editing keys. Live input testing remains pending.

Direct executable startup during testing failed at the game's Steam initialization check; startup through Steam succeeded. That direct-launch failure was not evidence of a proxy failure.

## Additional weapon achievement monitoring

The read-only probe now samples four additional native kill stats. Their IDs were checked against the executable's enum table and their achievement rule names/counts against locally owned game declarations:

| Gameplay target | Native stat | ID | Required kills |
| --- | --- | --- | --- |
| Grenade Launcher | `STAT_WEAPON_GRENADE_LAUNCHER_KILLS` | `0x44c` | 10 |
| Harvester demon | `STAT_MP_DEMON_HARVESTER_KILLS` | `0x1cf` | 10 |
| Kinetic Mine | `STAT_EQUIPMENT_SLICER_MINE_KILLS` | `0x12c` | 5 |
| Reaper | `STAT_WEAPON_SALVO_CANNON_KILLS` | `0x3f3` | 10 |

The game uses internal names that differ from the displayed equipment names. The achievement rules select `DUR_PROFILE_MP`. Probe output still labels unproven storage fields `raw08` and `raw14`, with increments at `pending`; these samples are not presented as authoritative lifetime Steam progress. The enum verifier checks these four mappings on both supported executables.

During live OpenGL testing of the independent DLL, the user confirmed that all four achievements unlocked against practice bots. Read-only monitoring captured Grenade Launcher and Kinetic Mine increments, and the Harvester kill stat reaching 10 in Team Deathmatch. The initial diagnostic mislabeled the EMG pistol stat (`0xc8`) as Reaper; it was corrected to Salvo Cannon (`0x3f3`). The probe retains the pistol under its own label, and earlier Reaper-labeled samples are invalid for Reaper. The Reaper unlock result is the user's report, not a claim that the initial logger captured its increments. The user also reported that the native XP multiplier command took effect at 500. Actual Threat Pulse detections were recorded during the independent DLL session as well. No external runtime enable command was used during these four kill-achievement tests.
