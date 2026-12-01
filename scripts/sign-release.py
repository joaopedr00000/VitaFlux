#!/usr/bin/env python3
"""Sign release artifacts offline. Never commit the private key."""
import argparse,hashlib,pathlib,re,subprocess
p=argparse.ArgumentParser()
p.add_argument("version");p.add_argument("vpk",type=pathlib.Path);p.add_argument("key",type=pathlib.Path)
a=p.parse_args()
if not re.fullmatch(r"[0-9]{2}\.[0-9]{2}",a.version) or a.vpk.name!="VitaFlux.vpk":p.error("expected XX.YY and VitaFlux.vpk")
data=a.vpk.read_bytes();digest=hashlib.sha256(data).hexdigest()
manifest=a.vpk.with_name(a.vpk.name+".manifest")
manifest.write_bytes(f"VitaFlux-release-v1\napp=VFLX00001\nversion={a.version}\nasset=VitaFlux.vpk\nsize={len(data)}\nsha256={digest}\n".encode("ascii"))
a.vpk.with_name(a.vpk.name+".sha256").write_text(f"{digest}  VitaFlux.vpk\n",encoding="ascii")
subprocess.run(["openssl","dgst","-sha256","-sign",str(a.key),"-out",str(a.vpk.with_name(a.vpk.name+".sig")),str(manifest)],check=True)
