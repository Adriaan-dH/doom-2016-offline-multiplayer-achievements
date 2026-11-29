# Feature compatibility and validation

The independent implementation reproduces the registration behavior observed in the inspected LegacyMod DLL. It supplies its own console shortcut, installer and achievement fixes, and does not ship the original DLL.

| Feature | Implementation |
| --- | --- |
| Hidden cvars | Hook the native cvar constructor before static registration; add flag `0x10`. |
| Native commands | Hook native manager registration and add flags `0x06`; retain engine callbacks, descriptions and completion. |
| Five compatibility commands | Register the original names and send the corresponding native game messages. |
| Renderer profiles | Separate OpenGL/Vulkan RVAs, executable hashes and native signature checks; account for ASLR. |
| Console on zero | Remap the opening zero scan code to the native console key inside engine event handling; preserve literal zero while open. Escape routes through native close handling. |
| Practice progression | Default private stats/XP and PvP achievement eligibility to `1`. |
| Gold | Remove the private/practice exclusion at the native match-end award site. |
| Threat Pulse | Enable local execution of actual detection messages through the engine's existing true-policy method. |
| Installation | Manual installation with DLL, config, short README and combined license file. |

## Commands

The engine registry supplies the full catalog. Use `listCmds`, `listCvars` and Tab completion. Exposing a command does not remove every mode-specific check inside its native handler or guarantee it has an effect in every menu/game mode.

The five compatibility commands accept optional integer message fields:

```text
noClip [action=0] [player=-1]
infiniteHealth [action=0] [player=-1]
noPlayerDeath [action=0] [player=-1]
noPlayerKill [action=0] [player=-1]
noTarget [action=0] [player=-1]
```

Values pass to native handlers unchanged. Defaults reproduce the inspected mod. These are engine message fields: do not assume every handler interprets `0` as off or `1` as on. Prefer no arguments for the compatibility behavior. Invalid integer text is rejected. The mod does not synthesize a player or session when none exists.

`doomOfflineStatus` additionally prints version, renderer, observed registration counts and both achievement patch states. Counts can change as game systems register commands.

## Supported executable hashes

| Renderer | SHA-256 |
| --- | --- |
| OpenGL | `1bddecaa4e86850412f96e3117978bce1ec7bb701ae1b5a33120c21e4421e51e` |
| Vulkan | `3d8b4393649f80bdae85c19ae2c985c45ec9ac54f74ab04a18816e30ead63c21` |

Unknown builds retain system DirectInput forwarding and log why game hooks were not enabled. The installer rejects unknown executable hashes.

## Validation record

- Both achievement mechanisms: user confirmed real bot gameplay unlocked both achievements on OpenGL using the earlier runtime controller.
- Independent DLL: compiled with MinGW-w64; native loader test creates a real system DirectInput8 interface through its proxy.
- Console input fixture: key routing tests pass for opening/closing, literal zero, modifiers, autorepeat, key release, Enter, completion and history. These tests do not simulate the game's event producer.
- Both renderer profiles: ABI anchors and achievement pointers verified against locally installed executables.
- OpenGL DLL startup: successful through Steam; native registration hooks ran and both achievement modifications were read back correctly.
- OpenGL native console: user reported setting `metrics_xpMultiplier 500` took effect. The user then ran `doomOfflineStatus`; both the reported screen output and the mod log confirmed `OpenGL`, `292 commands`, `6562 cvars`, `Gold=on` and `Pulse=on`. The user confirmed Escape closes the console. This validates opening, native command submission, literal zeros, closing, and the additional status callback. History/completion still need explicit live confirmation.
- Grenade Launcher achievement: user reported unlocking it in a practice match with the independent DLL installed. Read-only monitoring captured increments of its native kill stat.
- Kinetic Mine achievement: user reported unlocking it against practice bots; read-only monitoring captured increments of `STAT_EQUIPMENT_SLICER_MINE_KILLS`.
- Reaper achievement: user reported unlocking it against practice bots with the independent DLL installed.
- Harvester achievement: user reported unlocking it in Team Deathmatch against practice bots after collecting a Demon Rune and transforming. Read-only monitoring recorded its native kill stat reaching 10.
- These four additional achievement tests used the independently built DLL by itself; the external probe only inspected/logged state. No separate runtime enable command or direct Steam achievement setter was used during the tests.
- Threat Pulse: read-only monitoring also recorded actual detections with the independent DLL's local-dispatch fix active, during this Team Deathmatch session. The achievement had already been earned in the earlier controller test.
- Earlier installer package: local install/reinstall/uninstall round trip restored the exact previous DLL. Unknown DLLs and modified installed DLLs were rejected; edited configuration and preexisting logs were preserved. The installer and its fixture remain in source for earlier managed installations. They are not part of the current manual-install release ZIP.
- Individual compatibility-command effects, remaining console editing checks and live Vulkan gameplay: pending manual testing.

Compilation and static profile checks do not establish complete gameplay parity. No proprietary binaries, resources, saves or personal logs are distributed.
