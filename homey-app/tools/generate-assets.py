"""Prepare store artwork from original photographs; never retouch product details."""
from pathlib import Path
from PIL import Image, ImageOps, ImageDraw, ImageFont
import hashlib, json
ROOT = Path(__file__).resolve().parents[1]
MEDIA = ROOT.parent / "docs/media"
SOURCES = [MEDIA / "brink-renovent-source.jpg", MEDIA / "ebus-adapter-source.jpg", MEDIA / "brink-home-source.png"]
before = {p.name: hashlib.sha256(p.read_bytes()).hexdigest() for p in SOURCES}
unit, adapter, home = [ImageOps.exif_transpose(Image.open(p)).convert("RGB") for p in SOURCES]
def place(canvas, photo, box):
    x,y,w,h=box
    fitted=ImageOps.contain(photo, (w,h), Image.Resampling.LANCZOS)
    canvas.paste(fitted,(x+(w-fitted.width)//2,y+(h-fitted.height)//2))
def app_image(w,h):
    return ImageOps.fit(home,(w,h),method=Image.Resampling.LANCZOS)
def device_image(size):
    canvas=Image.new("RGB",(size,size),"white")
    m=round(size*.04);place(canvas,unit,(m,m,size-2*m,size-2*m))
    return canvas
for name,w,h in [("small",250,175),("large",500,350),("xlarge",1000,700)]:
    out=ROOT/f"assets/images/home-v3-{name}.png";out.parent.mkdir(parents=True,exist_ok=True)
    app_image(w,h).save(out,optimize=True)
for name,size in [("small",75),("large",500),("xlarge",1000)]:
    out=ROOT/f"drivers/brink400/assets/images/unit-v2-{name}.png";out.parent.mkdir(parents=True,exist_ok=True)
    device_image(size).save(out,optimize=True)
    # Keep canonical driver URLs available for Homey pairing clients.
    device_image(size).save(ROOT/f"drivers/brink400/assets/images/{name}.png",optimize=True)
assert before == {p.name: hashlib.sha256(p.read_bytes()).hexdigest() for p in SOURCES}
(MEDIA/"store-source-checksums.json").write_text(json.dumps(before,indent=2)+"\n")
# Review sheet at actual large and small store sizes.
board=Image.new("RGB",(1120,790),"#eef0f2");draw=ImageDraw.Draw(board)
font=ImageFont.truetype("C:/Windows/Fonts/segoeui.ttf",22)
small=ImageFont.truetype("C:/Windows/Fonts/segoeui.ttf",17)
draw.text((30,20),"Winkelafbeelding",font=font,fill="#202428")
board.paste(app_image(500,350),(30,62))
draw.text((580,20),"Apparaatfoto",font=font,fill="#202428")
board.paste(device_image(500),(580,62))
draw.text((30,440),"250 x 175 px",font=small,fill="#51565c")
board.paste(app_image(250,175),(30,474))
draw.text((580,592),"75 x 75 px",font=small,fill="#51565c")
board.paste(device_image(75),(580,626))
draw.text((30,735),"Originele foto's behouden | nieuwe winkelafbeelding",font=small,fill="#51565c")
board.save(MEDIA/"store-preview.png")
print("Six PNG assets and preview generated; source hashes unchanged.")

# Approximation of Homey's observed centre-crop, not a live Homey screenshot.
comparison=Image.new("RGB",(1060,880),"#eef0f2");d=ImageDraw.Draw(comparison)
old=Image.open(ROOT/"assets/images/xlarge.png").convert("RGB")
d.text((30,20),"Brede telefoonbanner — bestaande compositie",font=font,fill="#202428")
comparison.paste(ImageOps.fit(old,(984,360),method=Image.Resampling.LANCZOS),(30,60))
d.text((30,446),"Nieuwe compositie — woning met eBUS-adapter",font=font,fill="#202428")
comparison.paste(ImageOps.fit(app_image(1000,700),(984,360),method=Image.Resampling.LANCZOS),(30,486))
comparison.save(MEDIA/"mobile-banner-comparison.png")
