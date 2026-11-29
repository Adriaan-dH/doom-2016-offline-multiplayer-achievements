# DOOM Offline Multiplayer

A free and open source mod for DOOM (2016) that restores console access and lets you earn all multiplayer achievements in offline matches with bots. It loads alongside the game and enables the game's own progression and achievement checks. It also fixes **A Memorable Performance** and **Threat Assessment**, which do not work offline with older versions of LegacyMod.

**Download:** [DOOM Offline Multiplayer v0.2.0](https://github.com/Adriaan-dH/doom-2016-offline-multiplayer-achievements/releases/download/v0.2.0/doom-offline-0.2.0.zip)

## Install

Close DOOM and extract the ZIP. Put `dinput8.dll` and `doom-offline.ini` in your DOOM installation folder, beside `DOOMx64.exe` and `DOOMx64vk.exe`. Back up any existing `dinput8.dll` before replacing it. LegacyMod is not required.

For automatic backup and restoration, open PowerShell in the extracted folder and run the installer. Change the path if needed:

```powershell
.\Install-Mod.ps1 -GamePath "C:\Program Files (x86)\Steam\steamapps\common\DOOM"
```

Use the installer when updating an installation it previously managed.

## Use

Press top-row **0** to open the console. Enter this command for a **5000× XP multiplier**, then press **Escape** to close it:

```text
metrics_xpMultiplier 5000
```

Play **Multiplayer Practice Mode** with bots and complete the achievements through gameplay. For demon kills, choose **Team Deathmatch**, select your demon and collect a **Demon Rune**. Enter `metrics_xpMultiplier 1` to return to normal XP.

## Settings

`doom-offline.ini` sits beside the DLL. All four options are enabled by default. Set an option to `0` to disable it, then restart DOOM.

| Setting | What it enables |
| --- | --- |
| `Console` | The console shortcut |
| `CustomCommands` | The restored compatibility commands and mod status command |
| `OfflineProgression` | Stats, XP and achievement eligibility in private matches |
| `AchievementFixes` | The Gold rating and Threat Pulse fixes |

With the defaults enabled, you do not need the Steam launch option `+metrics_allowStatsAndXPInPrivateMatch 1`. The XP multiplier is set separately in the console.
