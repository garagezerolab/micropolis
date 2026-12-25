import os, urllib.request, zipfile, io
from PIL import Image, ImageDraw

OUT_DIR = r"C:\Users\iz2rp\.gemini\antigravity\scratch\micropolis-xbox360\assets_src"
EXTRA = ["Facade001", "Facade004", "Facade006", "Facade018", "Facade021A", "RoofingTiles002", "Asphalt025A", "Plaster001"]
HEADERS = {"User-Agent": "Micropolis360Remaster/1.0"}

ok = []
for aid in EXTRA:
    dest = os.path.join(OUT_DIR, aid)
    if os.path.isdir(dest) and any(f.endswith(".jpg") for f in os.listdir(dest)):
        ok.append(aid); continue
    url = f"https://ambientcg.com/get?file={aid}_1K-JPG.zip"
    try:
        req = urllib.request.Request(url, headers=HEADERS)
        with urllib.request.urlopen(req, timeout=30) as resp:
            data = resp.read()
        os.makedirs(dest, exist_ok=True)
        with zipfile.ZipFile(io.BytesIO(data)) as zf:
            for name in zf.namelist():
                low = name.lower()
                if any(k in low for k in ("_color.", "_normalgl.", "_roughness.", "_ambientocclusion.")):
                    zf.extract(name, dest)
        print(f"OK   {aid} ({len(data)//1024} KB)")
        ok.append(aid)
    except Exception as e:
        print(f"FAIL {aid}: {e}")

cols = 4
rows = (len(ok) + cols - 1) // cols
sheet = Image.new("RGB", (cols * 256, rows * 256), (24, 24, 28))
draw = ImageDraw.Draw(sheet)
for i, aid in enumerate(ok):
    d = os.path.join(OUT_DIR, aid)
    cf = [f for f in os.listdir(d) if "_color." in f.lower()]
    if not cf: continue
    im = Image.open(os.path.join(d, cf[0])).convert("RGB").resize((256, 256), Image.Resampling.LANCZOS)
    x, y = (i % cols) * 256, (i // cols) * 256
    sheet.paste(im, (x, y))
    draw.rectangle([x, y, x + 160, y + 20], fill=(0, 0, 0))
    draw.text((x + 6, y + 4), aid, fill=(255, 255, 255))
sheet.save(os.path.join(OUT_DIR, "contact_extra.png"))
print("DONE")
