#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Check package metadata before building a release or updating stable Nix."""

import argparse
import re
from pathlib import Path


def version(path, pattern):
    match = re.search(pattern, Path(path).read_text(encoding="utf-8"), re.MULTILINE)
    if not match:
        raise SystemExit(f"{path}: cannot read version")
    return match[1]


parser = argparse.ArgumentParser()
parser.add_argument("--tag")
parser.add_argument("--nix", action="store_true", help="also verify the post-release Nix update")
args = parser.parse_args()

expected = version("CMakeLists.txt", r"^project\(fcitx5-lotus\s+VERSION\s+([\d.]+)\)")
versions = {}
if args.tag:
    versions["release tag"] = args.tag.removeprefix("v")
for distro in ("fedora", "opensuse"):
    spec = f"packaging/rpm/{distro}/fcitx5-lotus.spec"
    versions[spec] = version(spec, r"^Version:\s*(\S+)")
debian = "packaging/debian/changelog"
versions[debian] = version(debian, r"\Afcitx5-lotus \((?:\d+:)?([^)]+)\)").rsplit("-", 1)[0]
if args.nix:
    nix = "nix/packages/fcitx5-lotus/default.nix"
    versions[nix] = version(nix, r'^\s*version\s*=\s*"([^"]+)"')

errors = [f"{path}: found {actual}, expected {expected} from CMakeLists.txt"
          for path, actual in versions.items() if actual != expected]
if errors:
    raise SystemExit("\n".join(errors))
print(f"Package versions match {expected}")
