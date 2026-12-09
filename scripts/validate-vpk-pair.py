#!/usr/bin/env python3
"""Validate independent package identities and payloads after VitaSDK packaging."""
import struct
from pathlib import Path
from zipfile import ZipFile

def check(condition, message):
    if not condition:
        raise SystemExit(message)

def sfo_strings(blob):
    check(len(blob) >= 20 and blob[:4] == b"\0PSF", "Invalid SFO header")
    keys, data, count = struct.unpack_from("<III", blob, 8)
    check(20 + count * 16 <= keys <= data <= len(blob), "Invalid SFO offsets")
    result = {}
    for i in range(count):
        ko, fmt, length, maximum, off = struct.unpack_from("<HHIII", blob, 20 + i * 16)
        check(keys + ko < data and data + off + length <= len(blob) and length <= maximum, "Invalid SFO entry")
        end = blob.find(b"\0", keys + ko, data)
        check(end >= 0, "Invalid SFO key")
        key = blob[keys + ko:end].decode()
        check(key not in result, f"Duplicate SFO key {key}")
        if fmt == 0x0204:
            result[key] = blob[data + off:data + off + length].rstrip(b"\0").decode()
        elif fmt == 0x0404:
            check(length == 4, f"Invalid integer SFO field {key}")
            result[key] = struct.unpack_from("<I", blob, data + off)[0]
    return result

def validate(path, titleid, version, eboot, lab):
    with ZipFile(path) as z:
        names = z.namelist()
        check(len(names) == len(set(names)), f"{path}: duplicate paths")
        check(z.testzip() is None, f"{path}: CRC failure")
        meta = sfo_strings(z.read("sce_sys/param.sfo"))
        check(meta.get("TITLE_ID") == titleid, f"{path}: wrong TITLE_ID {meta.get('TITLE_ID')}")
        check(meta.get("APP_VER") == version, f"{path}: wrong APP_VER {meta.get('APP_VER')}")
        check(z.read("eboot.bin") == eboot.read_bytes(), f"{path}: wrong executable")
        for license_file in ("libvpx-LICENSE.txt", "libvpx-PATENTS.txt"):
            check(z.read("data/licenses/" + license_file) == Path("assets/licenses", license_file).read_bytes(), f"{path}: missing or wrong license")
        clips = {"data/lab/" + x for x in ("motion360.ivf", "detail360.ivf", "fallback240.ivf", "SHA256SUMS")}
        check((clips <= set(names)) if lab else not (clips & set(names)), f"{path}: wrong lab resources")
        if not lab:
            expected = {"CATEGORY": "gdc", "ATTRIBUTE": 16814080, "ATTRIBUTE_MINOR": 17, "CONTENT_ID": f"HB0000-{titleid}_00-VITAFLUXERVOICE0"}
            for k, v in expected.items():
                check(meta.get(k) == v, f"Main SFO {k}: {meta.get(k)!r} != {v!r}")
            check("has_bg=1" in meta.get("PUBTOOLINFO", ""), "Missing has_bg=1")
            bg = sfo_strings(z.read("sce_sys/param2.sfo"))
            expected = {"TITLE_ID": "VFLX00142", "CONTENT_ID": "HB0000-VFLX00142_00-VITAFLUXERVOICE0", "APP_VER": version, "CATEGORY": "gdd",
                        "ATTRIBUTE": 528384, "INSTALL_DIR_ADDCONT": titleid,
                        "INSTALL_DIR_SAVEDATA": titleid}
            for k, v in expected.items():
                check(bg.get(k) == v, f"Background SFO {k}: {bg.get(k)!r} != {v!r}")
            check(z.read("eboot2.bin") == Path("build/vf_bg_service.bin").read_bytes(), "Wrong background SELF")
            check(z.read("sce_sys/param2.sfo") == Path("build/vf_bg_param2.sfo").read_bytes(), "Wrong background SFO")
            check(z.read("eboot2.bin")[:4] == bytes.fromhex("53434500"), "Invalid background SELF magic")
            check(z.read("eboot2.bin") != z.read("eboot.bin"), "Identical foreground and service executables")
            print("Integrated SFO pair: native categories, attributes, IDs and directory bindings verified")
        if lab:
            check("data/icons/phosphor.bin" not in names and "data/cacert.pem" not in names, f"{path}: unexpected client resources")
        print(f"{path}: {titleid} {version}; {len(names)} unique entries; executable verified")

titleid, version = Path("build/vpk-client-identity.txt").read_text().splitlines()
check(titleid == "VFLX00141", "Expected isolated experimental client identity")
validate(Path("build/VitaFluxer.vpk"), titleid, version, Path("build/eboot.bin"), False)
validate(Path("build/VitaFluxer-VP9-Lab.vpk"), "VFLABVP03", "00.03", Path("build/vp9_lab_eboot.bin"), True)

video=Path("build/VitaFluxer-Video-Lab.vpk")
if video.exists():
    with ZipFile(video) as z:
        names=z.namelist()
        check(len(names)==len(set(names)) and z.testzip() is None,"Invalid Video Lab archive")
        meta=sfo_strings(z.read("sce_sys/param.sfo"))
        check(meta.get("TITLE_ID")=="VFVIDLAB1" and meta.get("APP_VER")=="01.01","Wrong Video Lab identity")
        check(z.read("eboot.bin")==Path("build/video_lab_eboot.bin").read_bytes(),"Wrong Video Lab executable")
        check(len([n for n in names if n.endswith(".vfl")])==11,"Missing Video Lab fixtures")
        check("data/cacert.pem" not in names,"Client resources in Video Lab")
