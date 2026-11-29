# Building and preparing a release

The README covers installation. Build details and release preparation live here for maintainers.

## Build and check

Use CMake and Visual Studio's x64 C++ build tools on Windows:

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release --parallel
.\build\Release\doom-offline-probe.exe self-test
.\build\Release\console-input-test.exe
.\build\Release\mod-loader-test.exe (Resolve-Path .\build\Release\dinput8.dll).Path
python tools/package.py --build build/Release
```

For the existing WSL toolchain:

```bash
cmake -S . -B build-win -DCMAKE_TOOLCHAIN_FILE=cmake/mingw64.cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build-win -j2
python3 tools/package.py
python3 tools/verify_mod_profiles.py '/mnt/c/Program Files (x86)/Steam/steamapps/common/DOOM'
```

The [validation record](compatibility.md) distinguishes automated checks from live gameplay tests. The current release uses manual installation. The older installer and its round-trip test remain in source for maintaining earlier managed installations, and require an older package with its installer manifest.

## Prepare a release

1. Choose a version and update it consistently in `CMakeLists.txt`, the DLL's version and startup message, the loader test's expected version, `tools/package.py` and `packaging/README.txt`.
2. Build and run the checks above. Review the supported executable hashes and the validation record.
3. Run the packaging script. It writes an installable ZIP to `outputs/` containing only `dinput8.dll`, `doom-offline.ini`, `README.txt` and the combined `LICENSE.txt`.
4. Inspect the ZIP contents and check the packaged DLL with the loader test. Keep the required notices intact in the combined license file.
5. When publication is approved, push the reviewed changes and tag the chosen commit. Create the GitHub release for that tag and attach the installable ZIP.
6. Update the repository README download link for the chosen version. Keep its console command and installation instructions consistent with the package README.

The Windows build workflow already produces a downloadable build artifact. It does not create tags or publish releases. Game files, save data, runtime logs and the original LegacyMod DLL must stay out of the package.

## Source layout

| Path | Purpose |
| --- | --- |
| `src/mod/dll.cpp` | DLL loading, native registration hooks, compatibility commands and achievement fixes |
| `src/mod/builds.hpp` | Executable hashes and native address profiles |
| `src/mod/console_input.hpp` | Console shortcut and key routing |
| `src/main.cpp` | Separate developer controller and read-only diagnostics |
| `scripts/Install-Mod.ps1` | Legacy installer retained for earlier managed installations, not included in releases |
| `tools/` | Packaging and read-only executable verification |
| `tests/` | Native fixtures and installer checks |
| `third_party/minhook/` | Vendored hook library with its original license |

C++ layout follows `.clang-format`. Address tables carry their own field labels so native offsets can be reviewed without changing the table order.
