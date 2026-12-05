#!/usr/bin/env python3
"""Package the runnable files from a Qt/MinGW build and generate its manifest."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import zipfile

EXCLUDED_NAMES = {".cmake", ".qt", "CMakeFiles", "Testing", "__pycache__"}
EXCLUDED_FILES = {"CMakeCache.txt", "build.ninja", "cmake_install.cmake", "compile_commands.json", "update-config.json"}
EXCLUDED_SUFFIXES = {".obj", ".o", ".a", ".pdb", ".log"}


def main():
    project_root = Path(__file__).resolve().parents[1]
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--version", help="Must match the version in CMakeLists.txt; defaults to that version")
    parser.add_argument("--app-dir", type=Path, default=project_root / "out" / "build" / "qt-mingw-release-win11")
    parser.add_argument("--release-dir", type=Path, default=Path(__file__).resolve().parent / "releases")
    args = parser.parse_args()

    cmake_text = (project_root / "CMakeLists.txt").read_text(encoding="utf-8")
    version_match = re.search(r"project\s*\(\s*GoatLauncher\s+VERSION\s+([0-9]+(?:\.[0-9]+){1,2})", cmake_text, re.IGNORECASE)
    if not version_match:
        raise SystemExit("Could not read the GoatLauncher version from CMakeLists.txt")
    project_version = version_match.group(1)
    if args.version and args.version != project_version:
        raise SystemExit(f"--version {args.version} does not match CMakeLists.txt ({project_version})")
    version = project_version

    app_dir = args.app_dir.resolve()
    release_dir = args.release_dir.resolve()
    if not (app_dir / "Goat Launcher.exe").is_file():
        raise SystemExit(f"{app_dir} does not contain Goat Launcher.exe; build the Release preset first")
    release_dir.mkdir(parents=True, exist_ok=True)
    manifest_path = release_dir / "update.json"
    if manifest_path.is_file():
        previous_manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
        previous_version = previous_manifest.get("version", "")
        try:
            if tuple(map(int, version.split("."))) <= tuple(map(int, previous_version.split("."))):
                raise SystemExit(f"Version {version} must be newer than the published version {previous_version}")
        except ValueError:
            raise SystemExit(f"The published version in {manifest_path} is invalid")

    package_name = f"GoatLauncher-{version}.zip"
    package_path = release_dir / package_name

    with zipfile.ZipFile(package_path, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=6) as archive:
        count = 0
        includes_executable = False
        for path in app_dir.rglob("*"):
            if not path.is_file() or any(part in EXCLUDED_NAMES for part in path.relative_to(app_dir).parts):
                continue
            if path.name in EXCLUDED_FILES or path.suffix.lower() in EXCLUDED_SUFFIXES:
                continue
            archive.write(path, path.relative_to(app_dir).as_posix())
            includes_executable = includes_executable or path.name.casefold() == "goat launcher.exe"
            count += 1
    if count == 0:
        raise SystemExit(f"No runnable files found in {app_dir}")
    if not includes_executable:
        package_path.unlink(missing_ok=True)
        raise SystemExit(f"The package from {app_dir} does not contain Goat Launcher.exe")

    package_hash = hashlib.sha256()
    with package_path.open("rb") as package_file:
        for chunk in iter(lambda: package_file.read(1024 * 1024), b""):
            package_hash.update(chunk)
    manifest = {"version": version, "package": package_name, "sha256": package_hash.hexdigest()}
    manifest_path.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(f"Generated {package_path} ({package_path.stat().st_size:,} bytes, {count} files)")
    print(f"Manifest: {release_dir / 'update.json'}")


if __name__ == "__main__":
    main()
