#!/usr/bin/env python3
import argparse
import shutil
import subprocess
import tempfile
from datetime import date
from pathlib import Path


parser = argparse.ArgumentParser()
parser.add_argument("--version", required=True)
parser.add_argument("--platform", required=True, choices=("linux", "windows"))
parser.add_argument("--dist-dir", type=Path, required=True)
parser.add_argument("--binarycreator", type=Path, required=True)
parser.add_argument("--output", type=Path, required=True)
args = parser.parse_args()

if not args.dist_dir.is_dir():
    raise SystemExit(f"Application payload not found: {args.dist_dir}")
if not args.binarycreator.is_file():
    raise SystemExit(f"Qt Installer Framework binarycreator not found: {args.binarycreator}")

template_dir = Path(__file__).resolve().parents[2] / "installer"
with tempfile.TemporaryDirectory(prefix="virtualclub-ifw-") as temp_name:
    temp_dir = Path(temp_name)
    config_dir = temp_dir / "config"
    package_dir = temp_dir / "packages" / "com.henrysck.virtualclub"
    metadata_dir = package_dir / "meta"
    config_dir.mkdir(parents=True)
    metadata_dir.mkdir(parents=True)

    replacements = {
        "@VERSION@": args.version,
        "@RELEASE_DATE@": date.today().isoformat(),
        "@APPLICATION@": "VirtualClub.exe" if args.platform == "windows" else "VirtualClub",
    }
    for template_name, destination in (
        ("config.xml.in", config_dir / "config.xml"),
        ("package.xml.in", metadata_dir / "package.xml"),
    ):
        content = (template_dir / template_name).read_text(encoding="utf-8")
        for marker, value in replacements.items():
            content = content.replace(marker, value)
        destination.write_text(content, encoding="utf-8")

    shutil.copy2(template_dir / "installscript.qs", metadata_dir / "installscript.qs")
    shutil.copytree(args.dist_dir, package_dir / "data")
    args.output.parent.mkdir(parents=True, exist_ok=True)
    subprocess.run(
        [
            str(args.binarycreator),
            "--offline-only",
            "--config",
            str(config_dir / "config.xml"),
            "--packages",
            str(temp_dir / "packages"),
            str(args.output.resolve()),
        ],
        check=True,
    )
