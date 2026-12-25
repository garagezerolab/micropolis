import json, os, urllib.request, zipfile, io
from PIL import Image, ImageDraw

OUT_DIR = r"C:\Users\iz2rp\.gemini\antigravity\scratch\micropolis-xbox360\assets_src"
os.makedirs(OUT_DIR, exist_ok=True)

ASSETS = [
    "Concrete034",
    "Grass004",
    "Ground054",
    "Ground037",
    "Asphalt033",
    "Bricks097",
    "RoofingTiles013A",
    "CorrugatedSteel009",
    "Facade009",
    "Facade011",
    "Facade013",
    "Facade017",
    "Gravel041",
    "PavingStones152",
]

HEADERS = {"User-Agent": "Micropolis360Remaster/1.0"}

def download_asset(aid):
    dest = os.path.join(OUT_DIR, aid)
    if os.path.isdir(dest) and any(f.endswith(".jpg") for f in os.listdir(dest)):
        print(f"SKIP {aid} (exists)")
        return True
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
        return True
    except Exception as e:
        print(f"FAIL {aid}: {e}")
        return False

def main():
    ok = []
    for aid in ASSETS:
        if download_asset(aid):
            ok.append(aid)

    # Build a visual contact sheet of downloaded Color maps so we can inspect every material!
    cols = 4
    rows = (len(ok) + cols - 1) // cols
    tw, th = 256, 256
    sheet = Image.new("RGB", (cols * tw, rows * th), (24, 24, 28))
    draw = ImageDraw.Draw(sheet)
    for i, aid in enumerate(ok):
        d = os.path.join(OUT_DIR, aid)
        cfile = [f for f in os.listdir(d) if "_color." in f.lower()]
        if not cfile:
            continue
        im = Image.open(os.path.join(d, cfile[0])).convert("RGB").resize((tw, th), Image.Resampling.LANCZOS)
        x = (i % cols) * tw
        y = (i // cols) * th
        sheet.paste(im, (x, y))
        draw.rectangle([x, y, x + 160, y + 20], fill=(0, 0, 0))
        draw.text((x + 6, y + 4), aid, fill=(255, 255, 255))
    sheet_path = os.path.join(OUT_DIR, "contact_sheet.png")
    sheet.save(sheet_path)
    print(f"SAVED {sheet_path} ({len(ok)}/{len(ASSETS)} assets)")

if __name__ == "__main__":
    main()
