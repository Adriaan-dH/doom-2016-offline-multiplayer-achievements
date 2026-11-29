# DOOM (2016) offline multiplayer achievements

An experimental gameplay mod project for **A Memorable Performance** and **Threat Assessment** in practice matches with bots.

The working prototype is a Windows terminal tool that changes a rating eligibility branch and a Threat Pulse message policy in the running game. It keeps the game's rating calculation, real detection events, achievement thresholds, and native award handlers. It also has read-only diagnostic commands. It uses neither Steam Achievement Manager nor direct achievement-awarding API calls.

## Current status

| Achievement | Finding | Prototype |
| --- | --- | --- |
| A Memorable Performance | Match-end award code explicitly skips private/practice sessions, independently of the usual XP/stat override. | **Confirmed working:** user earned a Gold rating against bots and received the achievement with the two-byte runtime patch on the inspected OpenGL build. |
| Threat Assessment | The detection message has local execution disabled, leaving real bot detections uncounted in practice. | **Confirmed working:** enabling the message's native local dispatch let real scans increment the stat; the user received the achievement. OpenGL only. |

Supported executable builds are identified by full SHA-256 hashes, not filenames alone. OpenGL supports both fixes; Vulkan currently has only the statically checked Gold patch. See [research notes](docs/research.md).

## Build in WSL

Requires CMake and the MinGW-w64 x64 C++ compiler:

```bash
cmake -S . -B build-win -DCMAKE_TOOLCHAIN_FILE=cmake/mingw64.cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build-win -j2
```

The output is `build-win/doom-offline-probe.exe`. MSVC can also build the CMake project from a Windows x64 developer shell. Both achievements were gameplay-tested on the inspected OpenGL build. The Vulkan Gold patch has matching static checks but has not yet been gameplay-tested; the Threat Pulse command rejects Vulkan.

## Use the gameplay fixes

1. Launch DOOM with the **OpenGL renderer** and the existing DOOM Legacy Mod. Enable `metrics_allowStatsAndXPInPrivateMatch 1` as usual.
2. Leave the game at a menu. From Windows PowerShell in this repository:

   ```powershell
   .\build-win\doom-offline-probe.exe inspect
   .\build-win\doom-offline-probe.exe gold-enable
   .\build-win\doom-offline-probe.exe pulse-local-enable
   ```

3. Start a practice match with bots. Earn an actual **Gold match rating** and finish the match for **A Memorable Performance**. A 25-kill streak is not the requirement. Gold was confirmed in the test; Slayer is handled by a separate rating counter and has not been separately tested.
4. Equip **Threat Pulse**, rather than Threat Sensor. Detect 20 enemy bots using fresh scans for **Threat Assessment**. Repeated scans of opponents can contribute; the game's original counter and threshold remain responsible for the unlock. Scans from before enabling local dispatch may not have counted.

The patches last until DOOM exits. To restore the original behavior while the game is running, return to a menu and use:

```powershell
.\build-win\doom-offline-probe.exe gold-disable
.\build-win\doom-offline-probe.exe pulse-local-disable
```

Game files, the installed LegacyMod DLL, saves, and achievement flags are not written by this tool. Normal gameplay can still save progression and unlock an achievement; restoring the patches does not reverse those gameplay results. Keep the patches in local practice sessions; online multiplayer behavior has not been tested.

## Threat Pulse diagnostics

```powershell
New-Item -ItemType Directory -Force logs | Out-Null
.\build-win\doom-offline-probe.exe watch --seconds 600 | Tee-Object logs\practice.txt
```

Use **Threat Pulse**, rather than Threat Sensor, against enemy bots. Note the time of several successful scans and the match end. The log samples the metric table and pending increments. Fields named `raw08` and `raw14` are uninterpreted internal values; they are not claimed to be lifetime achievement progress. Polling can miss increments that are flushed between samples.

For the OpenGL player detection list, use `players` for one snapshot or `watch-players --seconds 600` for changed-state logging. The detector polls every 50 ms and records native list entries and their reported flags. Internal `pulse_raw_*` fields remain labeled raw.

Inspection commands request read-only process access. Explicit enable/disable commands request write access, verify the full executable hash and relevant memory layout, briefly suspend the game's threads, write the patch, restore page protection, and verify the result. The Gold patch changes two code bytes. The Threat Pulse patch changes one eight-byte message-policy pointer from the engine's constant-false method to its existing constant-true method. An unexpected build, byte sequence, or pointer is rejected.

## Validation

```powershell
.\build-win\doom-offline-probe.exe self-test
```

The self-test exercises patch transitions, rejection of unknown bytes, actual writes to a private executable-memory fixture, restoration of surrounding bytes, eight-byte policy writes, and page-protection restoration. It does not open the game.

Read-only static build validation needs Python 3.10+ and no third-party packages:

```bash
python3 tools/verify_game_build.py '/mnt/c/Program Files (x86)/Steam/steamapps/common/DOOM/DOOMx64.exe' --expect-gate 0x3bf50c
python3 tools/verify_game_build.py '/mnt/c/Program Files (x86)/Steam/steamapps/common/DOOM/DOOMx64vk.exe' --expect-gate 0x3bfbac
```

Static checks establish the Gold patch location and target-stat mappings. The separate live OpenGL tests confirmed both achievements unlocking from gameplay. This repository currently delivers a runtime controller; automatic DLL loading/packaging is future work.

## References

- [DOOMLegacyMod](https://github.com/brunoanc/DOOMLegacyMod): existing console unlocker. Its README states that its source is unavailable; this project starts separately.
- [Steam discussion of these two achievements](https://steamcommunity.com/app/379720/discussions/0/662737213850888237/).
- [Community practice-match guide](https://steamcommunity.com/sharedfiles/filedetails/?id=3833265358).
- [DOOMExtract](https://github.com/emoose/DOOMExtract): resource format reference used during local inspection. Game resources and third-party binaries are excluded from this repository.
