#!/usr/bin/env python3
"""Pack every Phosphor Core SVG variant, and generate C IDs/offsets.
Pinned upstream npm package, no JS runtime or network access on the Vita."""
from pathlib import Path
import re,sys,shutil,json,hashlib,xml.etree.ElementTree as ET
root=Path(sys.argv[1])
out=Path("assets/icons");out.mkdir(parents=True,exist_ok=True)
ui=Path("upstream/src/ui")
weights=("regular","thin","light","bold","fill","duotone")
catalog={}
weight_names={}
counts={}

for weight in weights:
    files=sorted((root/"assets"/weight).glob("*.svg"))
    if len(files)<1000: raise SystemExit(f"Incomplete Phosphor {weight}: {len(files)}")
    counts[weight]=len(files)
    weight_names[weight]=set()
    for path in files:
        key=path.stem.upper().replace("-","_")
        if weight!="regular" and not key.endswith("_"+weight.upper()):
            key+="_"+weight.upper()
        weight_names[weight].add(key.removesuffix("_"+weight.upper()) if weight!="regular" else key)
        if key in catalog: raise SystemExit("Duplicate icon "+key)
        data=path.read_text().replace("currentColor","#ffffff").encode("utf-8")
        if len(data)>65535: raise SystemExit("Oversized icon "+key)
        catalog[key]=data
# Reject incomplete or mismatched weight families rather than shipping missing assets.
for weight in weights:
    if weight_names[weight]!=weight_names["regular"]:
        raise SystemExit("Phosphor weight coverage mismatch: "+weight)
required="CHAT_CIRCLE USERS COMPASS NOTEPAD PLUS GEAR MICROPHONE MICROPHONE_SLASH PHONE PHONE_DISCONNECT PUSH_PIN MAGNIFYING_GLASS CARET_LEFT CARET_RIGHT HASH USER SHIELD PAINT_BRUSH MONITOR TRANSLATE CODE SIGN_OUT SMILEY IMAGE AT X LIST TEXT_AA ARROW_DOWN SPEAKER_SLASH SPEAKER_HIGH HEADPHONES HEADPHONES_SLASH STAR STAR_FILL BELL TRAY CAMERA VIDEO FILE PAPERCLIP CHART_BAR CHAT_TEARDROP_TEXT MEGAPHONE FOLDER_OPEN LOCK_KEY USER_SWITCH PENCIL_SIMPLE CHECK CIRCLE_NOTCH ARROW_BEND_UP_LEFT SHARE_FAT TRASH COPY WARNING_CIRCLE WAVEFORM FADERS CLOCK DOWNLOAD UPLOAD GLOBE WRENCH".split()
# Preserve local custom extensions, e.g. headphones-slash, not present in Core.
core_count=len(catalog)
for key in set(required)-catalog.keys():
    local=Path('upstream/third_party/phosphor')/(key.lower().replace('_','-')+'.svg')
    if local.is_file():
        catalog[key]=local.read_text().replace('currentColor','#ffffff').encode('utf-8')
# Import exact static channel glyphs from the pinned official client. Do not
# evaluate JSX or silently flatten masks/brand art. Keep complex variants in
# the fetched source for future native porting.
official=Path(sys.argv[2]) if len(sys.argv)>2 else None
official_count=0
if official:
    folder=official/"fluxer_app/src/features/ui/components/icons"
    static_names=("TextChannel","VoiceChannel","ForumChannel","AnnouncementChannel","LockedVoiceChannel")
    attrmap={"fillRule":"fill-rule","clipRule":"clip-rule","strokeLinecap":"stroke-linecap","strokeLinejoin":"stroke-linejoin","strokeWidth":"stroke-width"}
    for name in static_names:
        source=(folder/(name+"Icon.tsx")).read_text()
        view=re.search(r'viewBox="([^"]+)"',source)
        paths=re.findall(r'<path\b(.*?)/>',source,re.S)
        if not view or not paths: raise SystemExit("Official glyph structure changed: "+name)
        svg=ET.Element("svg",{"xmlns":"http://www.w3.org/2000/svg","viewBox":view.group(1),"width":"256","height":"256"})
        for path in paths:
            attrs={}
            for key,value in re.findall(r'(\w+)="([^"]*)"',path):
                if key in ("fill","stroke","d","fillRule","clipRule","strokeLinecap","strokeLinejoin"):
                    attrs[attrmap.get(key,key)]=value.replace("currentColor","#ffffff")
            for key,value in re.findall(r'(\w+)=\{(\d+(?:\.\d+)?)\}',path):
                if key=="strokeWidth": attrs[attrmap[key]]=value
            if "d" not in attrs: raise SystemExit("Missing path: "+name)
            ET.SubElement(svg,"path",attrs)
        key="FLUXER_"+re.sub(r"(?<!^)(?=[A-Z])","_",name).upper()
        catalog[key]=ET.tostring(svg,encoding="utf-8")
        official_count+=1
    shutil.copyfile(official/"LICENSE",out/"Fluxer-LICENSE")
else:
    raise SystemExit("Pinned official icon source is required")

missing=set(required)-catalog.keys()
if missing: raise SystemExit("Missing required icons: "+str(missing))
# Keep the old public names and make all other variants available to C code.
# Audit native icon IDs in UI sources, not unrelated platform constants.
used=set()
for folder in (Path("src"),Path("upstream/src/ui")):
    for path in folder.rglob("*"):
        if path.suffix in (".c",".cpp",".h",".inc") and path.name not in ("phosphor.h","phosphor_data.h"):
            used.update(re.findall(r"\bPI_([A-Z][A-Z0-9_]*)\b",path.read_text(errors="replace")))
used.discard("COUNT")
# Some files contain compile-time constants unrelated to icon IDs; pi_draw
# references and arrays of PI_* are audited via compilation as well.
missing=used-set(catalog)
if missing: raise SystemExit("Unmapped native icon IDs: "+", ".join(sorted(missing)))
keys=required+sorted(catalog.keys()-set(required))
header="#ifndef VD_PHOSPHOR_H\n#define VD_PHOSPHOR_H\ntypedef enum {\n"+",\n".join("PI_"+k for k in keys)+",\nPI_COUNT} phosphor_icon;\nvoid pi_draw(phosphor_icon icon,int cx,int cy,int size,unsigned color);\n#endif\n"
(ui/"phosphor.h").write_text(header)
offset=0;index=[]
with (out/"phosphor.bin").open("wb") as pack:
    for k in keys:
        data=catalog[k]
        try:
            svg=ET.fromstring(data)
            if not svg.tag.endswith("svg") or not list(svg): raise ValueError("empty SVG")
        except Exception as exc: raise SystemExit(f"Invalid icon {k}: {exc}")
        index.append("{%du,%du}"%(offset,len(data)))
        pack.write(data);offset+=len(data)
(ui/"phosphor_data.h").write_text("static const struct {unsigned offset,length;} pi_index[PI_COUNT]={\n"+",\n".join(index)+"\n};\n")
lic=next((p for p in [root/"LICENSE",root/"LICENSE.md",root/"LICENSE.txt"] if p.is_file()),None)
if not lic: raise SystemExit("Missing upstream license")
shutil.copyfile(lic,out/"LICENSE")
print(f"Packed {core_count} official SVG variants plus {len(keys)-core_count} extensions, {offset} bytes.")

manifest={"core_version":"2.1.1","official_react_version":"2.1.10","weights":counts,"core_count":core_count,"extensions":len(keys)-core_count,"official_static_glyphs":official_count,"fluxer_source_revision":"6ec0610baa92b698106f707daf86a151dd2d6239","native_ids":sorted(used),"sha256":hashlib.sha256((out/"phosphor.bin").read_bytes()).hexdigest(),"bytes":offset}
(out/"manifest.json").write_text(json.dumps(manifest,indent=2)+"\n")
print("Native referenced IDs:",len(used))
