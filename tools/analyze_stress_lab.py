#!/usr/bin/env python3
"""Compare only complete, matching synthetic stress phases; no fabricated metrics."""
import argparse
import re
import statistics
from pathlib import Path

NAMES = {15:"full", 11:"no_message_model", 7:"no_notice_model",
         14:"no_camera", 13:"no_voice", 3:"no_message_or_notice", 0:"video_only"}
def fields(line):
    return dict(re.findall(r"(\w+)=([^\s]+)", line))
def read(path):
    phases = []
    phase = None
    for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
        f = fields(line)
        if line.startswith("stress_begin "):
            phase = {"begin": f, "results": [], "workers": {}}
        elif phase is not None:
            if line.startswith("result="):
                phase["results"].append(f)
            elif line.startswith("stress_end "):
                phase["end"] = f
            elif line.startswith("stress_worker "):
                phase["workers"][f["name"]] = f
                if len(phase["workers"]) == 4:
                    phases.append(phase)
                    phase = None
    return phases
def summarize(p):
    b, e, r = p["begin"], p["end"], p["results"]
    mask = int(b["mask"])
    if (e["mask"] != b["mask"] or e["valid"] != "1" or
        len(r) != int(b["repeats"]) or
        any(x["result"] not in ("PASS", "SLOW") for x in r)):
        return None
    elapsed = sum(int(x["elapsed_us"]) for x in r)
    if not elapsed:
        return None
    cpu = [float(e[f"cpu{i}_pct"]) for i in range(3)]
    user = int(e["free_user_min"])
    cdram = int(e["free_cdram_min"])
    return dict(round=int(b["round"]), codec=b["codec"], mask=mask,
                fps=1e6*sum(int(x["presented"]) for x in r)/elapsed,
                cpu=statistics.mean(cpu) if min(cpu)>=0 else None,
                ram=user/1048576 if user>=0 else None,
                vram=cdram/1048576 if cdram>=0 else None,
                misses=sum(int(x["over_budget"]) for x in r),
                workers=p["workers"])
def fmt(v):
    return "n/a" if v is None else f"{v:.2f}"
def delta(a,b):
    return None if a is None or b is None else a-b
def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("report",type=Path)
    args=ap.parse_args()
    phases=read(args.report)
    good=[s for p in phases if (s:=summarize(p)) is not None]
    print("Completed phases:",len(phases),"valid:",len(good))
    print("CPU = mean busy percent across three visible user cores (system-wide).")
    print("RAM/VRAM = minimum system free MiB; not app heap allocations.")
    print("round,codec,profile,presented_fps,cpu_busy_pct,min_free_ram_mib,min_free_cdram_mib,video_budget_misses")
    for s in good:
        print(",".join(map(str,[s["round"],s["codec"],NAMES.get(s["mask"],s["mask"]),
            fmt(s["fps"]),fmt(s["cpu"]),fmt(s["ram"]),fmt(s["vram"]),s["misses"]])))
    print("\nPaired changes relative to all-on (positive means improvement):")
    print("round,codec,profile,fps_gain,cpu_saved_percentage_points,extra_free_ram_mib,extra_free_cdram_mib")
    for s in good:
        if s["mask"]==15:
            continue
        matches=[x for x in good if x["round"]==s["round"] and x["codec"]==s["codec"] and x["mask"]==15]
        if len(matches)!=1:
            continue
        base=matches[0]
        print(",".join(map(str,[s["round"],s["codec"],NAMES.get(s["mask"],s["mask"]),
            fmt(delta(s["fps"],base["fps"])),fmt(delta(base["cpu"],s["cpu"])),
            fmt(delta(s["ram"],base["ram"])),fmt(delta(s["vram"],base["vram"]))])))
    if not good:
        raise SystemExit(1)
if __name__=="__main__":
    main()
