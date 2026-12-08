#!/usr/bin/env python3
"""Create a separate VitaFluxer package for one explicitly trusted HTTPS instance.
Run after preparing upstream UI and vault. Only modifies the disposable checkout.
No official account state is reused. The official updater is disabled in this build.
"""
import hashlib
import os
from pathlib import Path
import re
import sys

def validated_origin(raw):
    if not re.fullmatch(r"https://[a-z0-9][a-z0-9.-]{2,79}", raw):
        raise ValueError("Expected a lower-case HTTPS DNS origin, no path, port or credentials")
    host = raw[8:]
    labels = host.split(".")
    if len(labels) < 2 or not re.fullmatch(r"[a-z]{2,63}", labels[-1]):
        raise ValueError("Public DNS domain required")
    if any(not re.fullmatch(r"[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?", label) for label in labels):
        raise ValueError("Invalid hostname")
    if any(host == suffix or host.endswith("." + suffix) for suffix in ("fluxer.com","fluxer.app","fluxerusercontent.com","fluxer.media")):
        raise ValueError("Use official build for official services")
    return raw, host

def prepare(raw):
    origin, host = validated_origin(raw)
    digest = hashlib.sha256(origin.encode("ascii")).hexdigest()
    # Distinct app ID and 96-bit per-origin storage namespace.
    title = "I" + digest[:8].upper()
    folder = "VFI-" + digest[:24]
    header = Path("src/instance_build.h")
    if "VF_SELFHOST_ORIGIN" in header.read_text():
        raise ValueError("Use a clean checkout for each instance")
    roots = [Path("src"), Path("upstream/src")]
    for root in roots:
        if not root.is_dir():
            raise ValueError("Prepare upstream sources first")
        for p in root.rglob("*"):
            if not p.is_file() or p.suffix not in (".c",".h",".cpp",".inc"):
                continue
            s = p.read_text(encoding="utf-8")
            old = s
            for prefix in ("data/VitaFlux", "data/discord", "data/Discord"):
                s = s.replace(prefix, "data/" + folder)
            s = s.replace("Downloads/VitaFlux","Downloads/" + folder)
            s = s.replace("VitaFlux/v1/","VitaFlux/v1/" + digest[:24] + "/")
            # Canonical media path: discovered document must confirm this exact base.
            s = s.replace("https://fluxerusercontent.com/",origin + "/media/")
            s = s.replace("https://fluxer.com/api/v1/channels/",origin + "/api/v1/channels/")
            s = s.replace("https://api.fluxer.app/v1/channels/",origin + "/v1/channels/")
            s = s.replace("https://web.fluxer.app/channels/",origin + "/channels/")
            if s != old:
                p.write_text(s,encoding="utf-8")
    header.write_text('#pragma once\n#define VF_SELFHOST_ORIGIN "' + origin + '"\n#define VF_SELFHOST_HOST "' + host + '"\n')
    Path("cmake/instance-build.cmake").write_text('set(VF_TITLEID "' + title + '")\nset(VF_PACKAGE_NAME "VitaFluxer Instance")\n')
    print("Isolated instance package:",title,"storage:",folder)

if __name__ == "__main__":
    try:
        prepare(os.environ.get("VF_INSTANCE_ORIGIN",""))
    except ValueError as e:
        sys.exit(str(e))
