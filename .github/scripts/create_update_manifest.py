#!/usr/bin/env python3
import argparse
import hashlib
import json
from pathlib import Path


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as file:
        for chunk in iter(lambda: file.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


parser = argparse.ArgumentParser()
parser.add_argument("--channel", required=True, choices=("stable", "nightly"))
parser.add_argument("--version", required=True)
parser.add_argument("--release-version", required=True)
parser.add_argument("--build-id", required=True)
parser.add_argument("--platform", required=True, choices=("linux", "windows"))
parser.add_argument("--release-url", required=True)
parser.add_argument("--installer", required=True)
args = parser.parse_args()

installer = Path(args.installer)
if not installer.is_file():
    raise SystemExit(f"Installer not found: {installer}")

tag = "nightly" if args.channel == "nightly" else f"v{args.release_version}"
releases_url = args.release_url.rstrip("/")
repository_url = releases_url.removesuffix("/releases")
manifest = {
    "update_protocol": 2,
    "channel": args.channel,
    "version": args.version,
    "build_id": args.build_id,
    "platform": args.platform,
    "installer_type": "qtifw-offline",
    "installer": installer.name,
    "installer_url": f"{releases_url}/download/{tag}/{installer.name}",
    "installer_size": installer.stat().st_size,
    "installer_sha256": sha256(installer),
    "release_url": f"{repository_url}/releases/tag/{tag}",
    "signatures": [],
}

Path(f"update-manifest-{args.platform}.json").write_text(
    json.dumps(manifest, indent=2) + "\n",
    encoding="utf-8",
)
Path(f"{installer.name}.sha256").write_text(
    f"{manifest['installer_sha256']}  {installer.name}\n",
    encoding="utf-8",
)
