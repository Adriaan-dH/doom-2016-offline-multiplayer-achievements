"""Build a local installable archive. Does not publish a release or download binaries."""

import argparse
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
    root / "packaging/README.txt": "README.txt",
}
for source, name in files.items():
    (destination / name).parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(source, destination / name)
# Keep the required notices in one file instead of several separate documents.
licenses = [root / "LICENSE", root / "THIRD_PARTY_NOTICES.md", root / "third_party/minhook/LICENSE.txt"]
(destination / "LICENSE.txt").write_text("\n\n".join(path.read_text() for path in licenses))

# Remove only retired files from earlier packages when reusing a staging folder.
for name in ("Install-Mod.ps1", "package-manifest.json", "THIRD_PARTY_NOTICES.md", "MinHook-LICENSE.txt"):
    retired = destination / name
    if retired.is_file():
        retired.unlink()
archive = args.output / f"doom-offline-{version}.zip"
with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as output:
    for name in [*files.values(), "LICENSE.txt"]:
        output.write(destination / name, f"doom-offline-{version}/{name}")
print(archive)
