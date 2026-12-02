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
# New source names match the user's filenames; preserve the old bubble.
# Older checkouts remain buildable until the original artwork is uploaded.
new_art={
    'startup.webp':'21195d894402b0111b4cbefde03acca0808b0aed94658ee580e138ad09b648f6',
    'pic0.webp':'21195d894402b0111b4cbefde03acca0808b0aed94658ee580e138ad09b648f6',
    'bg.png':'8dd8c7cba42f1a36d59cb24793401becdacb22ffed149c80a67163b26cb4c6ec',
    'loading-concept.gif':'4106eb67fc42f81f811247b55c2230c7bba2c5909da9bcd72a3b63024cf6cb88'
}
for name,digest in new_art.items():
    if (root/name).exists() and sha256((root/name).read_bytes()).hexdigest()!=digest:
        raise SystemExit('Unexpected new artwork: '+name)
def source(name,fallback):
    if (root/name).exists(): return root/name
    print('Original artwork pending: '+name+'; using previous supplied art')
    return root/fallback

for srcpath,target,size in [
 (root/'bubble.webp','sce_sys/icon0.png',(128,128)),
 (source('startup.webp','launch.webp'),'sce_sys/livearea/contents/startup.png',(280,158)),
 (source('bg.png','background.webp'),'sce_sys/livearea/contents/bg.png',(840,500)),
 (source('pic0.webp','launch.webp'),'sce_sys/pic0.png',(960,544))
]:
    path=Path(target);path.parent.mkdir(parents=True,exist_ok=True)
    with Image.open(srcpath) as src:
        # Fit without cropping the supplied lettering or copyright.
        im=ImageOps.pad(src.convert('RGB'),size,Image.Resampling.LANCZOS,color=src.convert('RGB').getpixel((0,0)))
        im.quantize(colors=256).save(path,optimize=True)
    with Image.open(path) as chk:
        assert chk.mode=='P' and chk.size==size
    print(target,size)

# Static UI is extracted from the original concept; no fictitious account or
# fixed spinner survives. Actual identity and animation are drawn at runtime.
from PIL import ImageDraw
loading=Path('assets/generated/loading.png')
loading.parent.mkdir(parents=True,exist_ok=True)
if (root/'loading-concept.gif').exists():
    with Image.open(root/'loading-concept.gif') as gif:
        im=gif.convert('RGB')
        if im.size!=(960,544): raise SystemExit('Loading concept must be 960x544')
    d=ImageDraw.Draw(im)
    d.rectangle((260,110,700,450),fill=im.getpixel((300,150)))
    d.rectangle((875,15,940,70),fill=im.getpixel((890,20)))
else:
    # Temporary layout with the old supplied wordmark, not a generated substitute.
    im=Image.new('RGB',(960,544),(14,16,25))
    d=ImageDraw.Draw(im);d.rectangle((20,72,940,485),fill=(29,28,32))
    with Image.open(root/'launch.webp') as logo:
        logo=logo.convert('RGB').crop((47,53,234,106))
        logo.thumbnail((135,38),Image.Resampling.LANCZOS)
        mask=logo.convert('L').point(lambda p: max(0,min(255,(p-165)*3)))
        im.paste((245,245,250),(18,29,18+logo.width,29+logo.height),mask)
# Draw localized credits in native UI rather than baking language-specific text.
d=ImageDraw.Draw(im);d.rectangle((0,486,959,543),fill=im.getpixel((0,0)))
im.save(loading,optimize=True)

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
