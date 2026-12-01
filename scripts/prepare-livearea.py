#!/usr/bin/env python3
"""Use supplied images, not generated substitutes. Vita requires indexed PNGs."""
from pathlib import Path
from PIL import Image,ImageOps
from hashlib import sha256
root=Path('assets/livearea')
expected={
 'bubble.webp':'d134c09bf34586c532b2ec77efd1aac0a723aec48721eff735210911c21f6e23',
 'launch.webp':'1672722c3d777a674a31bb6a405c21eef8c4cc17b7cc1afe3012e9ab896882cc',
 'background.webp':'e354b51eca0f303e1e6dd4defbd8f85ac506ada86b8fe2a9d4e788283c8c96bf'
}
for name,digest in expected.items():
    if sha256((root/name).read_bytes()).hexdigest()!=digest: raise SystemExit('Unexpected artwork: '+name)
for source,target,size in [
 ('bubble.webp','sce_sys/icon0.png',(128,128)),
 ('launch.webp','sce_sys/livearea/contents/startup.png',(280,158)),
 ('background.webp','sce_sys/livearea/contents/bg.png',(840,500)),
 ('background.webp','sce_sys/pic0.png',(960,544))
]:
    path=Path(target);path.parent.mkdir(parents=True,exist_ok=True)
    with Image.open(root/source) as src:
        im=ImageOps.fit(src.convert('RGB'),size,Image.Resampling.LANCZOS)
        im.quantize(colors=256).save(path,optimize=True)
    with Image.open(path) as chk:
        assert chk.mode=='P' and chk.size==size
    print(target,size)
