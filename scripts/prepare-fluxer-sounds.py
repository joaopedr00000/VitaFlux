#!/usr/bin/env python3
"""Verify official Fluxer sources and produce bounded native PCM assets."""
import hashlib
import json
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parent.parent
src = root / "assets/fluxer-sounds"
out = root / "assets/generated/sounds"
manifest = json.loads((src / "manifest.json").read_text())
expected_events = {"mute", "unmute", "message", "join", "leave", "deaf",
                   "undeaf", "disconnect", "camera-on", "camera-off", "ring", "ringback"}
if set(manifest["events"]) != expected_events:
    raise SystemExit("Unexpected native event mapping")
for name, digest in manifest["git_blob_sha1"].items():
    data = (src / name).read_bytes()
    actual = hashlib.sha1(f"blob {len(data)}\0".encode() + data).hexdigest()
    if actual != digest:
        raise SystemExit("Official source hash mismatch: " + name)

out.mkdir(parents=True, exist_ok=True)
with tempfile.TemporaryDirectory(dir=out) as temporary:
    tmp = Path(temporary)
    decoded = {}
    for event, name in manifest["events"].items():
        if name not in manifest["git_blob_sha1"]:
            raise SystemExit("Unapproved source: " + name)
        if name not in decoded:
            target = tmp / (event + ".raw")
            subprocess.run(["ffmpeg", "-nostdin", "-v", "error", "-y",
                            "-i", str(src / name), "-map", "0:a:0", "-ac", "1",
                            "-ar", "48000", "-c:a", "pcm_s16le", "-f", "s16le",
                            str(target)], check=True)
            data = target.read_bytes()
            if not data or len(data) % 2 or len(data) > 48000 * 2 * 30:
                raise SystemExit("Invalid or oversized PCM: " + name)
            if not any(data):
                raise SystemExit("Silent decoded asset: " + name)
            decoded[name] = data + bytes((-len(data)) % 1920)
        data = decoded[name]
        target = tmp / (event + ".pcm")
        target.write_bytes(data)
        target.replace(out / target.name)
        print(event, name, len(data), "bytes", hashlib.sha256(data).hexdigest())
