#!/usr/bin/env python3
"""Generate deterministic, original, low-delay test AUs; no downloaded video."""
from pathlib import Path
import subprocess, struct, re, hashlib
OUT=Path("assets/generated/video-lab")
OUT.mkdir(parents=True,exist_ok=True)
# codec, width, height, source fps, pattern, bitrate
SPECS=[
 ("avc1080motion15",1,1920,1080,15,"testsrc2","1800k"),
 ("avc1080motion30",1,1920,1080,30,"testsrc2","2500k"),
 ("avc1080detail30",1,1920,1080,30,"testsrc","2500k"),
 ("avc720motion30",1,1280,720,30,"testsrc2","1500k"),
 ("avc540motion30",1,960,540,30,"testsrc2","1000k"),
 ("avc480motion30",1,854,480,30,"testsrc2","800k"),
 ("avc360motion30",1,640,360,30,"testsrc2","600k"),
 ("vp9360motion30",2,640,360,30,"testsrc2","650k"),
 ("vp9480motion30",2,854,480,30,"testsrc2","1000k"),
 ("vp9540detail30",2,960,540,30,"testsrc","1200k"),
 ("vp8360motion30",3,640,360,30,"testsrc2","650k"),
]
N=120
def make(spec):
 name,codec,w,h,fps,pattern,rate=spec
 cmd=["ffmpeg","-nostdin","-hide_banner","-loglevel","error","-f","lavfi","-i",f"{pattern}=size={w}x{h}:rate={fps}","-frames:v",str(N),"-an","-vf","scale=out_color_matrix=bt709:out_range=tv","-pix_fmt","yuv420p","-color_range","tv","-colorspace","bt709","-color_primaries","bt709","-color_trc","bt709","-threads","2"]
 if codec==1:
  cmd+=["-c:v","libx264","-preset","veryfast","-tune","zerolatency","-profile:v","baseline","-refs","2","-bf","0","-g",str(fps*2),"-b:v",rate,"-x264-params","aud=1:repeat-headers=1:scenecut=0:range=tv:colorprim=bt709:transfer=bt709:colormatrix=bt709","-f","h264","pipe:1"]
  raw=subprocess.check_output(cmd)
  starts=[m.start() for m in re.finditer(rb"\x00\x00\x00\x01|\x00\x00\x01",raw) if (raw[m.end()]&31)==9]
  assert len(starts)==N and starts[0]==0,(name,len(starts))
  units=[raw[a:b] for a,b in zip(starts,starts[1:]+[len(raw)])]
 else:
  cmd+=["-c:v","libvpx-vp9" if codec==2 else "libvpx","-b:v",rate,"-g",str(fps*2),"-lag-in-frames","0","-auto-alt-ref","0","-deadline","good","-cpu-used","4","-f","ivf","pipe:1"]
  raw=subprocess.check_output(cmd)
  assert raw[:4]==b"DKIF"
  units=[];p=32
  while p<len(raw):
   n=struct.unpack_from("<I",raw,p)[0];p+=12;units.append(raw[p:p+n]);p+=n
  assert p==len(raw) and len(units)==N,(name,len(units))
 assert all(0<len(u)<=2*1024*1024 for u in units)
 data=struct.pack("<4s5I",b"VFL1",codec,w,h,fps,N)+b"".join(struct.pack("<I",len(u))+u for u in units)
 (OUT/(name+".vfl")).write_bytes(data)
 print(name,len(data),flush=True)
for spec in SPECS:make(spec)
(OUT/"SHA256SUMS").write_text("".join(f"{hashlib.sha256(p.read_bytes()).hexdigest()}  {p.name}\n" for p in sorted(OUT.glob("*.vfl"))))
