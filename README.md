# DOOM (2016) offline multiplayer achievements

An experimental gameplay mod project for **A Memorable Performance** and **Threat Assessment** in practice matches with bots.

The first prototype is a Windows terminal tool that modifies one eligibility branch in the running game. It keeps the game's rating calculation and remaining achievement checks. It also has read-only inspection commands for the target statistics. It uses neither Steam Achievement Manager nor direct achievement-awarding API calls.

## Current status

| Achievement | Finding | Prototype |
| --- | --- | --- |
| A Memorable Performance | Match-end award code explicitly skips private/practice sessions, independently of the usual XP/stat override. | Reversible, two-byte runtime patch; **gameplay test pending**. |
| Threat Assessment | Found its native detection message, stat enum, and achievement rule requiring 20 detections. | Counter inspection implemented; **no fix claimed yet**. |

Supported executable builds are identified by full SHA-256 hashes, not filenames alone. Both inspected OpenGL and Vulkan binaries are supported. See [research notes](docs/research.md).

## Build in WSL

Requires CMake and the MinGW-w64 x64 C++ compiler:

```bash
cmake -S . -B build-win -DCMAKE_TOOLCHAIN_FILE=cmake/mingw64.cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build-win -j2
```

The output is `build-win/doom-offline-probe.exe`. MSVC can also build the CMake project from a Windows x64 developer shell.

## First gameplay test

1. Launch DOOM normally with the existing DOOM Legacy Mod. Enable `metrics_allowStatsAndXPInPrivateMatch 1` as usual.
2. Leave the game at a menu. From Windows PowerShell in this repository:

   ```powershell
   .\build-win\doom-offline-probe.exe inspect
   .\build-win\doom-offline-probe.exe gold-enable
   ```

3. Start a practice match with bots. Earn an actual **Gold match rating**, finish the match, and check whether **A Memorable Performance** unlocks. A 25-kill streak is not the requirement. The Gold branch accepts ratings below Slayer; for the initial controlled test, finish at Gold specifically.
4. Report the map, mode, final displayed rating, and result. A successful test must come from gameplay; merely applying the patch should not award anything.

The patch lasts until DOOM exits. To restore the original branch while the game is running, return to a menu and use:

```powershell
.\build-win\doom-offline-probe.exe gold-disable
```

Game files, the installed LegacyMod DLL, saves, and achievement flags are not written by this tool. Normal gameplay can still save progression and unlock an achievement; restoring the branch does not reverse those gameplay results.

## Threat Pulse diagnostics

```powershell
New-Item -ItemType Directory -Force logs | Out-Null
.\build-win\doom-offline-probe.exe watch --seconds 600 | Tee-Object logs\practice.txt
```

Use **Threat Pulse**, rather than Threat Sensor, against enemy bots. Note the time of several successful scans and the match end. The log samples the metric table and pending increments. Fields named `raw08` and `raw14` are uninterpreted internal values; they are not claimed to be lifetime achievement progress. Polling can miss increments that are flushed between samples.

`inspect` and `watch` request read-only process access. `gold-enable` and `gold-disable` request write access, verify the executable hash and surrounding code, briefly suspend the game's threads, change two bytes, restore page protection, and verify the result. An unexpected build or byte sequence is rejected. Use a menu when changing the patch. Keep experiments in local practice matches.

## Validation

```powershell
.\build-win\doom-offline-probe.exe self-test
```

The self-test exercises patch transitions, rejection of unknown bytes, actual writes to a private executable-memory fixture, restoration of surrounding bytes, and page-protection restoration. It does not open the game.

Read-only static build validation needs Python 3.10+ and no third-party packages:

```bash
python3 tools/verify_game_build.py '/mnt/c/Program Files (x86)/Steam/steamapps/common/DOOM/DOOMx64.exe' --expect-gate 0x3bf50c
python3 tools/verify_game_build.py '/mnt/c/Program Files (x86)/Steam/steamapps/common/DOOM/DOOMx64vk.exe' --expect-gate 0x3bfbac
```

These checks establish the patch location and target-stat mappings. They do not establish that an achievement unlocks in gameplay. A packaged DLL mod can follow once the behavior is confirmed.

## References

- [DOOMLegacyMod](https://github.com/brunoanc/DOOMLegacyMod): existing console unlocker. Its README states that its source is unavailable; this project starts separately.
- [Steam discussion of these two achievements](https://steamcommunity.com/app/379720/discussions/0/662737213850888237/).
- [Community practice-match guide](https://steamcommunity.com/sharedfiles/filedetails/?id=3833265358).
- [DOOMExtract](https://github.com/emoose/DOOMExtract): resource format reference used during local inspection. Game resources and third-party binaries are excluded from this repository.
