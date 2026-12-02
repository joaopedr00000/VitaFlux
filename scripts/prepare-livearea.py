#!/usr/bin/env python3
"""Use supplied images, not generated substitutes. Vita requires indexed PNGs."""
from pathlib import Path
from shutil import copyfile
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
# The three original assets are required and byte-verified.
# Preserve the bubble from the previous build.
new_art={
    'startup.webp':'21195d894402b0111b4cbefde03acca0808b0aed94658ee580e138ad09b648f6',
    'pic0.webp':'21195d894402b0111b4cbefde03acca0808b0aed94658ee580e138ad09b648f6',
    'bg.png':'8dd8c7cba42f1a36d59cb24793401becdacb22ffed149c80a67163b26cb4c6ec',
    'loading-header.png':'06304c3da6bb0c8d9414e7df4115c0ce3afb4c2bfa1715245cbd9976250cca8f'
}
for name,digest in new_art.items():
    if sha256((root/name).read_bytes()).hexdigest()!=digest:
        raise SystemExit('Unexpected new artwork: '+name)

for srcpath,target,size in [
 (root/'bubble.webp','sce_sys/icon0.png',(128,128)),
 (root/'startup.webp','sce_sys/livearea/contents/startup.png',(280,158)),
 (root/'bg.png','sce_sys/livearea/contents/bg.png',(840,500)),
 (root/'pic0.webp','sce_sys/pic0.png',(960,544))
]:
    path=Path(target);path.parent.mkdir(parents=True,exist_ok=True)
    with Image.open(srcpath) as src:
        # Fit without cropping the supplied lettering or copyright.
        im=ImageOps.pad(src.convert('RGB'),size,Image.Resampling.LANCZOS,color=src.convert('RGB').getpixel((0,0)))
        im.quantize(colors=256).save(path,optimize=True)
    with Image.open(path) as chk:
        assert chk.mode=='P' and chk.size==size
    print(target,size)

copyfile('sce_sys/livearea/contents/bg.png','sce_sys/livearea/contents/bg137.png')
copyfile('sce_sys/livearea/contents/startup.png','sce_sys/livearea/contents/startup137.png')

# Reproduce the static panel and native-resolution wordmark from the user's
# 960x544 loading concept. Profile identity, spinner and localized credits
# are drawn in C; do not embed the mock account or animate 30 full textures.
from PIL import ImageDraw
loading=Path('assets/generated/loading.png')
loading.parent.mkdir(parents=True,exist_ok=True)
im=Image.new('RGB',(960,544),(14,16,25))
d=ImageDraw.Draw(im);d.rectangle((20,72,940,485),fill=(29,28,32))
with Image.open(root/'loading-header.png') as header:
    assert header.size==(136,37)
    im.paste(header.convert('RGB'),(18,28))
im.save(loading,optimize=True)
with Image.open(loading) as chk:
    assert chk.size==(960,544) and chk.mode=='RGB'

# Bake circular alpha once for all six official avatars.
from PIL import ImageDraw,ImageChops
out=Path('assets/avatars/rounded');out.mkdir(parents=True,exist_ok=True)
for i in range(6):
    with Image.open(Path('assets/avatars')/f'{i}.png') as src:
        im=ImageOps.fit(src.convert('RGBA'),(128,128),Image.Resampling.LANCZOS)
    mask=Image.new('L',(512,512),0)
    ImageDraw.Draw(mask).ellipse((0,0,511,511),fill=255)
    mask=mask.resize((128,128),Image.Resampling.LANCZOS)
    im.putalpha(ImageChops.multiply(im.getchannel('A'),mask))
    path=out/f'{i}.png';im.save(path,optimize=True)
    with Image.open(path) as chk:
        assert chk.mode=='RGBA' and chk.size==(128,128)
        assert all(chk.getpixel(p)[3]==0 for p in [(0,0),(0,127),(127,0),(127,127)])
        assert chk.getpixel((64,64))[3]>0
