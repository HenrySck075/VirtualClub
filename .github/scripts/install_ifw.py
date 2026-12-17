#!/usr/bin/env python3
import os
import shutil
import subprocess
import sys
import urllib.request
from pathlib import Path


USER_AGENT = "VirtualClub build workflow"
PACKAGES = {
    "linux": (
        "https://download.qt.io/online/qtsdkrepository/linux_x64/desktop/"
        "tools_ifw/qt.tools.ifw.47/"
        "4.7.0-0-202402150941ifw-linux-x64.7z",
        "binarycreator",
    ),
    "windows": (
        "https://download.qt.io/online/qtsdkrepository/windows_x86/desktop/"
        "tools_ifw/qt.tools.ifw.47/"
        "4.7.0-0-202402150941ifw-win-x86.7z",
        "binarycreator.exe",
    ),
}

platform = "windows" if sys.platform == "win32" else "linux"
url, executable_name = PACKAGES[platform]
extractor = shutil.which("7z") or shutil.which("7za") or shutil.which("7zz")
if not extractor:
    raise SystemExit("7-Zip is required to extract the Qt Installer Framework tools.")

root = Path(os.environ.get("RUNNER_TEMP", ".")).resolve() / "qt-ifw"
root.mkdir(parents=True, exist_ok=True)
archive = root / Path(url).name
request = urllib.request.Request(url, headers={"User-Agent": USER_AGENT})
with urllib.request.urlopen(request) as response, archive.open("wb") as output:
    shutil.copyfileobj(response, output)

subprocess.run(
    [extractor, "x", str(archive), f"-o{root}", "-y"],
    check=True,
    stdout=subprocess.DEVNULL,
)
archive.unlink()

candidates = list(root.rglob(executable_name))
if len(candidates) != 1:
    raise SystemExit(f"Expected one {executable_name} in extracted IFW tools; found {len(candidates)}.")

env_file = os.environ.get("GITHUB_ENV")
if not env_file:
    raise SystemExit("GITHUB_ENV is not set; run this script from a GitHub Actions job.")
with open(env_file, "a", encoding="utf-8") as file:
    file.write(f"IFW_BINARYCREATOR={candidates[0]}\n")
