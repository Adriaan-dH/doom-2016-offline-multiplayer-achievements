"""Build a local installable archive. Does not publish a release or download binaries."""

import argparse
import hashlib
import json
import shutil
import zipfile
from pathlib import Path

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--build", type=Path, default=root / "build-win")
parser.add_argument("--output", type=Path, default=root / "outputs")
args = parser.parse_args()
version = "0.2.0"
# Ship only our mod, installation files and documentation. Game files and the
# original LegacyMod binary never belong in the installable archive.
destination = args.output / f"doom-offline-{version}"
destination.mkdir(parents=True, exist_ok=True)
files = {
    args.build / "dinput8.dll": "dinput8.dll",
    root / "config/doom-offline.ini": "doom-offline.ini",
    root / "scripts/Install-Mod.ps1": "Install-Mod.ps1",
    root / "LICENSE": "LICENSE.txt",
    root / "packaging/README.txt": "README.txt",
    root / "THIRD_PARTY_NOTICES.md": "THIRD_PARTY_NOTICES.md",
    root / "third_party/minhook/LICENSE.txt": "MinHook-LICENSE.txt",
}
for source, name in files.items():
    (destination / name).parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(source, destination / name)
digest = lambda name: hashlib.sha256((destination / name).read_bytes()).hexdigest()
# The installer verifies these payload hashes before changing the game folder.
manifest = {
    "Schema": 1,
    "Version": version,
    "DllHash": digest("dinput8.dll"),
    "IniHash": digest("doom-offline.ini"),
}
(destination / "package-manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
archive = args.output / f"doom-offline-{version}.zip"
with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as output:
    for name in [*files.values(), "package-manifest.json"]:
        output.write(destination / name, f"doom-offline-{version}/{name}")
print(archive)
