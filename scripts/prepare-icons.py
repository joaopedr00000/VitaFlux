#!/usr/bin/env python3
"""Pack every Phosphor Core SVG variant, and generate C IDs/offsets.
Pinned upstream npm package, no JS runtime or network access on the Vita."""
from pathlib import Path
import re,sys,shutil
root=Path(sys.argv[1])
out=Path("assets/icons");out.mkdir(parents=True,exist_ok=True)
ui=Path("upstream/src/ui")
weights=("regular","thin","light","bold","fill","duotone")
catalog={}
for weight in weights:
    files=sorted((root/"assets"/weight).glob("*.svg"))
    if len(files)<1000: raise SystemExit(f"Incomplete Phosphor {weight}: {len(files)}")
    for path in files:
        key=path.stem.upper().replace("-","_")
        if weight!="regular" and not key.endswith("_"+weight.upper()):
            key+="_"+weight.upper()
        if key in catalog: raise SystemExit("Duplicate icon "+key)
        data=path.read_text().replace("currentColor","#ffffff").encode("utf-8")
        if len(data)>65535: raise SystemExit("Oversized icon "+key)
        catalog[key]=data
required="CHAT_CIRCLE USERS COMPASS NOTEPAD PLUS GEAR MICROPHONE MICROPHONE_SLASH PHONE PHONE_DISCONNECT PUSH_PIN MAGNIFYING_GLASS CARET_LEFT CARET_RIGHT HASH USER SHIELD PAINT_BRUSH MONITOR TRANSLATE CODE SIGN_OUT SMILEY IMAGE AT X LIST TEXT_AA ARROW_DOWN SPEAKER_SLASH SPEAKER_HIGH HEADPHONES HEADPHONES_SLASH STAR STAR_FILL BELL TRAY CAMERA VIDEO FILE PAPERCLIP CHART_BAR CHAT_TEARDROP_TEXT MEGAPHONE FOLDER_OPEN LOCK_KEY USER_SWITCH PENCIL_SIMPLE CHECK CIRCLE_NOTCH ARROW_BEND_UP_LEFT SHARE_FAT TRASH COPY WARNING_CIRCLE WAVEFORM FADERS CLOCK DOWNLOAD UPLOAD GLOBE WRENCH".split()
# Preserve local custom extensions, e.g. headphones-slash, not present in Core.
core_count=len(catalog)
for key in set(required)-catalog.keys():
    local=Path('upstream/third_party/phosphor')/(key.lower().replace('_','-')+'.svg')
    if local.is_file():
        catalog[key]=local.read_text().replace('currentColor','#ffffff').encode('utf-8')
missing=set(required)-catalog.keys()
if missing: raise SystemExit("Missing required icons: "+str(missing))
# Keep the old public names and make all other variants available to C code.
keys=required+sorted(catalog.keys()-set(required))
header="#ifndef VD_PHOSPHOR_H\n#define VD_PHOSPHOR_H\ntypedef enum {\n"+",\n".join("PI_"+k for k in keys)+",\nPI_COUNT} phosphor_icon;\nvoid pi_draw(phosphor_icon icon,int cx,int cy,int size,unsigned color);\n#endif\n"
(ui/"phosphor.h").write_text(header)
offset=0;index=[]
with (out/"phosphor.bin").open("wb") as pack:
    for k in keys:
        data=catalog[k]
        index.append("{%du,%du}"%(offset,len(data)))
        pack.write(data);offset+=len(data)
(ui/"phosphor_data.h").write_text("static const struct {unsigned offset,length;} pi_index[PI_COUNT]={\n"+",\n".join(index)+"\n};\n")
lic=next((p for p in [root/"LICENSE",root/"LICENSE.md",root/"LICENSE.txt"] if p.is_file()),None)
if not lic: raise SystemExit("Missing upstream license")
shutil.copyfile(lic,out/"LICENSE")
print(f"Packed {core_count} official SVG variants plus {len(keys)-core_count} extensions, {offset} bytes.")
