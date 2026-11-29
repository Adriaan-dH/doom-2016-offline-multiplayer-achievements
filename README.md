# DOOM Offline Multiplayer

An independent, MIT-licensed Windows mod for DOOM (2016). It restores the hidden console commands and cvars exposed by DOOM Legacy Mod and includes this project's offline achievement fixes.

It builds its own `dinput8.dll`; it does not require, load or redistribute LegacyMod. Executables stay unchanged on disk. Native gameplay calculates ratings, detects enemies, updates progression and awards achievements. There are no direct Steam achievement setters.

## Features

- Restore hidden native cvar and command registration, preserving engine callbacks and completion.
- Open the native console with top-row **0**, close with **Escape**, and type zero normally inside commands.
- Restore `noClip`, `infiniteHealth`, `noPlayerDeath`, `noPlayerKill` and `noTarget`.
- Default practice-match stats/XP and PvP achievement eligibility to enabled.
- Automatically apply the **A Memorable Performance** Gold-rating fix and **Threat Assessment** local detection-message fix.
- Check executable hashes and native signatures before activating game hooks.
- Install, update, inspect and uninstall using a checksum-verified package with backup of the previous DLL.

**Development status:** OpenGL gameplay with the independent DLL confirmed the Grenade Launcher, Kinetic Mine, Reaper and Harvester achievement unlocks, along with the native XP multiplier command. Both automatic achievement patches were read back correctly; their underlying fixes previously unlocked their achievements through real bot gameplay. Further console editing checks, individual compatibility commands and live Vulkan validation remain incomplete. See [compatibility and validation](docs/compatibility.md).

## Download and install

No release has been published. Open [Windows build runs](https://github.com/Adriaan-dH/doom-2016-offline-multiplayer-achievements/actions/workflows/windows-build.yml), select a successful run, and download its **doom-offline-windows** artifact while signed into GitHub. Extract that ZIP and the installable ZIP inside it. Keep the DLL, installer, INI and manifest together.

Close DOOM, open PowerShell in the extracted package and run:

```powershell
.\Install-Mod.ps1 -GamePath "C:\Program Files (x86)\Steam\steamapps\common\DOOM"
```

Substitute your installation directory if different. Omitting `-GamePath` searches Steam's registered libraries. Program Files may require elevated PowerShell if your account cannot write there.

The installer recognizes the inspected LegacyMod DLL and backs it up to `.doom-offline-backup/original-dinput8.dll`. It refuses unknown existing DLLs unless you pass `-ReplaceExisting`. Updating retains the first backup and your configuration. DLL chaining is not implemented.

Launch **through Steam**. Press **0**, enter `doomOfflineStatus`, and check the renderer and patch status. Close the console with **Escape**. Opening, command submission, status output, literal zeros and Escape were confirmed in live OpenGL testing. Initialization diagnostics go to `doom-offline.log` beside the installed DLL.

```powershell
.\Install-Mod.ps1 -Action Status -GamePath "C:\Program Files (x86)\Steam\steamapps\common\DOOM"
.\Install-Mod.ps1 -Action Uninstall -GamePath "C:\Program Files (x86)\Steam\steamapps\common\DOOM"
```

Uninstall verifies installed and backup hashes before restoring the previous DLL. It preserves edited configuration. Normal gameplay progression and saves are not rolled back.

## Practice matches

Defaults enable `metrics_allowStatsAndXPInPrivateMatch 1` and `playerMetrics_allowAchievementsDuringPvp 1`. Existing game configuration can override defaults; query those names in the console and set them to `1` if needed.

The restored native console also accepts `metrics_xpMultiplier 500` for a 500x XP scalar, confirmed during OpenGL practice testing. Enter `metrics_xpMultiplier` without a value to query it, or `metrics_xpMultiplier 1` to restore the ordinary scalar. The mod does not enable an XP multiplier by default, and scaling XP does not replace the achievements' required kills.

Earn an actual **Gold match rating** against bots and finish the match for **A Memorable Performance**. For **Threat Assessment**, equip **Threat Pulse** (not Threat Sensor) and detect at least 20 enemy bots in total with fresh scans. Repeated scans can contribute. Native requirements remain unchanged.

For Harvester kills, use **Team Deathmatch with bots**, select Harvester as your demon, then collect a **Demon Rune** during the match. The pickup transforms you into the selected demon; get kills with its attacks. Regular Deathmatch does not spawn Demon Runes. Harvester kills can accumulate over multiple transformations.

Use progression features in local practice; online transport behavior has not been validated. Vulkan has a separate verified address profile, but live Vulkan gameplay remains untested.

## Configuration

Edit `doom-offline.ini` beside the installed DLL, then restart DOOM:

```ini
[Features]
Console=1
CustomCommands=1
OfflineProgression=1
AchievementFixes=1
```

These switches control the shortcut, five compatibility commands plus `doomOfflineStatus`, progression defaults, and two achievement patches respectively. Native registration restoration is independent of these switches.

## Build

Windows requires CMake and Visual Studio x64 C++ build tools:

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release --parallel
.\build\Release\doom-offline-probe.exe self-test
.\build\Release\console-input-test.exe
.\build\Release\mod-loader-test.exe (Resolve-Path .\build\Release\dinput8.dll).Path
python tools/package.py --build build/Release
```

WSL requires CMake and MinGW-w64:

```bash
cmake -S . -B build-win -DCMAKE_TOOLCHAIN_FILE=cmake/mingw64.cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build-win -j2
python3 tools/package.py
python3 tools/verify_mod_profiles.py '/mnt/c/Program Files (x86)/Steam/steamapps/common/DOOM'
```

Packages go to ignored `outputs/`. GitHub Actions builds with MSVC, runs native fixture and DirectInput-forwarding checks, and uploads an installable ZIP without creating releases. MinHook source and license are vendored.

`doom-offline-probe.exe` remains a developer tool for read-only inspection/logging and explicit runtime patch controls. It is unnecessary with the DLL installed. Its standalone Threat Pulse control remains OpenGL-only. See [research notes](docs/research.md).

## Credits

[DOOMLegacyMod](https://github.com/brunoanc/DOOMLegacyMod) credits emoose's original console restoration and brunoanc's compatibility update; its source is unavailable. Our implementation is independent. [MinHook](https://github.com/TsudaKageyu/minhook) supplies the licensed hook library; see [third-party notices](THIRD_PARTY_NOTICES.md).

Community references: [achievement discussion](https://steamcommunity.com/app/379720/discussions/0/662737213850888237/) and [practice-match guide](https://steamcommunity.com/sharedfiles/filedetails/?id=3833265358).
