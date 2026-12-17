#!/usr/bin/env python3
"""Packages a built Reel Tease as reel-tease-<version>-<platform>-standalone.zip (the name the Sweetspot Center
expects) plus a checksum.

Usage: package.py <linux|windows|macos> <build-dir> [output-dir]
The zip holds one folder with the application (the binary, the .exe or the .app), the licence, the third-party notices
and the docs. The build must be a Release build: cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build
"""
import hashlib
import os
import re
import shutil
import stat
import sys
import tempfile
import zipfile

PLATFORMS = ("linux", "windows", "macos")
DOCS = ("calibration-validation.md", "prepare-for-tape-validation.md", "tape-counter-validation.md")


def find_application(build, platform):
    """The built application: a file for Linux and Windows, a bundle folder for macOS."""
    wanted = {"linux": "Reel Tease", "windows": "Reel Tease.exe", "macos": "Reel Tease.app"}[platform]
    for folder, dirs, files in os.walk(build):
        if platform == "macos":
            if wanted in dirs:
                return os.path.join(folder, wanted)
            dirs[:] = [d for d in dirs if not d.endswith(".app")]
        elif wanted in files:
            path = os.path.join(folder, wanted)
            if platform == "windows" or os.stat(path).st_mode & stat.S_IXUSR:
                return path
    return None


def project_version(root):
    with open(os.path.join(root, "CMakeLists.txt"), encoding="utf-8") as f:
        found = re.search(r"^project\(ReelTease VERSION ([0-9.]+)", f.read(), re.M)
    if not found:
        sys.exit("package: no project(ReelTease VERSION ...) in CMakeLists.txt")
    return found.group(1)


def add(archive, path, arcname):
    """Adds a file or a folder tree, keeping the permission bits and symbolic links."""
    if os.path.islink(path):
        info = zipfile.ZipInfo(arcname)
        info.create_system = 3
        info.external_attr = (stat.S_IFLNK | 0o777) << 16
        archive.writestr(info, os.readlink(path))
    elif os.path.isdir(path):
        for name in sorted(os.listdir(path)):
            add(archive, os.path.join(path, name), f"{arcname}/{name}")
    else:
        info = zipfile.ZipInfo.from_file(path, arcname)
        info.compress_type = zipfile.ZIP_DEFLATED
        with open(path, "rb") as f:
            archive.writestr(info, f.read())


def package(platform, build, out):
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    application = find_application(build, platform)
    if application is None:
        sys.exit(f"package: no Reel Tease application for {platform} under {build}: build it first")
    version = project_version(root)
    os.makedirs(out, exist_ok=True)
    asset = os.path.join(out, f"reel-tease-{version}-{platform}-standalone.zip")
    with tempfile.TemporaryDirectory() as stage:
        folder = os.path.join(stage, f"reel-tease-{version}-{platform}")
        os.makedirs(os.path.join(folder, "docs"))
        if os.path.isdir(application):
            shutil.copytree(application, os.path.join(folder, os.path.basename(application)), symlinks=True)
        else:
            shutil.copy2(application, folder)
        for name in ("LICENSE", "THIRD_PARTY.md", "README.md"):
            shutil.copy2(os.path.join(root, name), folder)
        shutil.copytree(os.path.join(root, "LICENSES"), os.path.join(folder, "LICENSES"))
        for name in DOCS:
            shutil.copy2(os.path.join(root, "docs", name), os.path.join(folder, "docs"))
        with zipfile.ZipFile(asset, "w") as archive:
            add(archive, folder, os.path.basename(folder))
    with open(asset, "rb") as f:
        digest = hashlib.sha256(f.read()).hexdigest()
    with open(asset + ".sha256", "w", encoding="utf-8") as f:
        f.write(f"{digest}  {os.path.basename(asset)}\n")
    print(asset)


if __name__ == "__main__":
    if len(sys.argv) not in (3, 4) or sys.argv[1] not in PLATFORMS:
        sys.exit(__doc__)
    package(sys.argv[1], sys.argv[2], sys.argv[3] if len(sys.argv) == 4 else ".")
