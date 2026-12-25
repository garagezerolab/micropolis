"""Fetch 44 verified CC0 1.0 realistic 3D GLB models from mintdotgg/free-3d-models."""
from concurrent.futures import ThreadPoolExecutor, as_completed
import json
import os
import sys
import urllib.request
from io import BytesIO

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT_DIR = os.path.join(ROOT, "assets_src", "models_glb")
MANIFEST_PATH = os.path.join(ROOT, "assets_src", "models_manifest.json")
SHEET_PATH = os.path.join(ROOT, "assets_src", "models_preview_sheet.png")
CATALOG_URL = "https://raw.githubusercontent.com/mintdotgg/free-3d-models/main/catalog.json"

# (enum_name, slug, category_group, norm_mode, target_tris, fallback_keywords)
MODEL_SPECS = [
    # Commercial Skyscrapers & Offices (0..5)
    ("MDL_GLASS_SKYSCRAPER",     "glass-skyscraper-tower",          "commercial", "footprint", 1200, ["skyscraper", "glass tower"]),
    ("MDL_ART_DECO_SKYSCRAPER",  "art-deco-skyscraper",             "commercial", "footprint", 1200, ["skyscraper", "office tower"]),
    ("MDL_MOD_OFFICE_SKY",       "modern-office-skyscraper",        "commercial", "footprint", 1200, ["office skyscraper", "office tower"]),
    ("MDL_GLASS_OFFICE",         "glass-office-building",           "commercial", "footprint", 1200, ["office building", "commercial building"]),
    ("MDL_MIDRISE_OFFICE",       "mid-rise-office-building",        "commercial", "footprint", 1200, ["office building", "mid-rise"]),
    ("MDL_MOD_COMMERCIAL",       "modern-commercial-building",      "commercial", "footprint", 1200, ["commercial building", "retail"]),
    # Residential Towers & Houses (6..11)
    ("MDL_HK_APT_TOWER",         "hong-kong-apartment-tower",       "residential", "footprint", 1200, ["apartment tower", "high-rise"]),
    ("MDL_APT_TOWER_BLOCK",      "apartment-tower-block",           "residential", "footprint", 1200, ["apartment block", "apartment building"]),
    ("MDL_HOUSE_RED",            "red-suburban-house",              "residential", "footprint", 850,  ["suburban house", "red house"]),
    ("MDL_HOUSE_YELLOW",         "yellow-suburban-house",           "residential", "footprint", 850,  ["suburban house", "yellow house"]),
    ("MDL_HOUSE_JP",             "japanese-suburban-house",         "residential", "footprint", 850,  ["japanese house", "suburban house"]),
    ("MDL_HOUSE_MODERN",         "modern-house",                    "residential", "footprint", 850,  ["modern house", "family house"]),
    # Industrial & Power Plants (12..16)
    ("MDL_MOD_FACTORY",          "modern-factory-building",         "industrial", "footprint", 850,  ["factory building", "factory"]),
    ("MDL_IND_FACTORY",          "industrial-factory-building",     "industrial", "footprint", 850,  ["factory building", "industrial"]),
    ("MDL_IND_WAREHOUSE",        "industrial-metal-warehouse",      "industrial", "footprint", 850,  ["warehouse", "industrial"]),
    ("MDL_COAL_POWER",           "coal-power-plant",                "power",      "footprint", 1200, ["power plant", "power station"]),
    ("MDL_NUCLEAR_POWER",        "nuclear-power-station",           "power",      "footprint", 1200, ["nuclear", "power station"]),
    # Civic, Transport & Landmarks (17..23)
    ("MDL_HOSPITAL",             "large-city-hospital",             "civic", "footprint", 1200, ["hospital", "medical center"]),
    ("MDL_POLICE_STATION",       "modern-police-station",           "civic", "footprint", 1200, ["police station", "civic"]),
    ("MDL_CHURCH",               "modern-church-building",          "civic", "footprint", 1200, ["church", "cathedral"]),
    ("MDL_STADIUM",              "football-stadium",                "civic", "footprint", 1200, ["stadium", "arena"]),
    ("MDL_AIRPORT_TERMINAL",     "airport-terminal-building",       "civic", "footprint", 1200, ["airport terminal", "terminal"]),
    ("MDL_AIRPORT_TOWER",        "airport-control-tower",           "civic", "footprint", 1200, ["control tower", "tower"]),
    ("MDL_CITY_HALL",            "city-hall-building",              "civic", "footprint", 1200, ["city hall", "town hall"]),
    # Road Vehicles (24..34)
    ("MDL_VEH_TAXI",             "yellow-taxi-cab",                 "vehicle", "vehicle", 550, ["taxi", "sedan"]),
    ("MDL_VEH_BUS",              "blue-city-bus",                   "vehicle", "vehicle", 550, ["city bus", "bus"]),
    ("MDL_VEH_SUV_SILVER",       "silver-luxury-suv",               "vehicle", "vehicle", 550, ["suv", "luxury"]),
    ("MDL_VEH_SUV_RED",          "red-suv",                         "vehicle", "vehicle", 550, ["suv"]),
    ("MDL_VEH_HATCH",            "hybrid-hatchback-car",            "vehicle", "vehicle", 550, ["hatchback", "sedan"]),
    ("MDL_VEH_COUPE",            "orange-coupe-car",                "vehicle", "vehicle", 550, ["coupe", "sedan"]),
    ("MDL_VEH_POLICE",           "european-police-car",             "vehicle", "vehicle", 550, ["police car", "cruiser"]),
    ("MDL_VEH_AMBULANCE",        "red-paramedic-ambulance",         "vehicle", "vehicle", 550, ["ambulance"]),
    ("MDL_VEH_FIRETRUCK",        "tiller-ladder-fire-truck",        "vehicle", "vehicle", 550, ["fire truck", "fire engine"]),
    ("MDL_VEH_VAN",              "refrigerated-delivery-van",       "vehicle", "vehicle", 550, ["delivery van", "van"]),
    ("MDL_VEH_SEMI",             "semi-truck-tractor",              "vehicle", "vehicle", 550, ["semi truck", "truck"]),
    # Air, Sea & Rail Vehicles (35..38)
    ("MDL_AIRPLANE",             "white-passenger-airplane",        "air",  "vehicle", 550, ["passenger airplane", "airliner"]),
    ("MDL_HELICOPTER",           "police-helicopter",               "air",  "vehicle", 550, ["helicopter"]),
    ("MDL_SHIP",                 "cargo-container-ship",            "sea",  "vehicle", 550, ["cargo ship", "container ship"]),
    ("MDL_TRAIN",                "silver-streamlined-diesel-locomotive", "rail", "vehicle", 550, ["locomotive", "train"]),
    # Realistic Trees & Street Furniture (39..43)
    ("MDL_TREE_OAK",             "oak-tree",                        "tree", "height", 500, ["oak tree", "tree"]),
    ("MDL_TREE_PINE",            "ponderosa-pine-tree",             "tree", "height", 500, ["pine tree", "spruce"]),
    ("MDL_TREE_MAPLE",           "japanese-maple-tree",             "tree", "height", 500, ["maple tree", "tree"]),
    ("MDL_STREET_LIGHT",         "modern-led-street-light",         "prop", "height", 500, ["street light", "street lamp"]),
    ("MDL_TRAFFIC_LIGHT",        "three-lamp-traffic-light",        "prop", "height", 500, ["traffic light", "stoplight"]),
]


def http_get(url, timeout=45):
    req = urllib.request.Request(url, headers={"User-Agent": "micropolis360/1.0"})
    with urllib.request.urlopen(req, timeout=timeout) as r:
        return r.read()


def find_fallback(by_slug, items, used_slugs, keywords):
    for kw in keywords:
        for m in items:
            if m.get("style") != "realistic":
                continue
            slug = m.get("slug", "")
            if slug in used_slugs or slug not in by_slug:
                continue
            nm = m.get("name", "").lower()
            if kw in nm and not any(b in nm for b in ("ruined", "abandoned", "wreck", "toy", "cutaway", "interior", "room", "floor plan")):
                return m
    return None


def download_one(idx, spec, entry):
    enum_name, _, group, norm_mode, target_tris, _ = spec
    slug = entry["slug"]
    out_path = os.path.join(OUT_DIR, f"{slug}.glb")
    if os.path.exists(out_path) and os.path.getsize(out_path) > 1024:
        with open(out_path, "rb") as f:
            if f.read(4) == b"glTF":
                return idx, slug, out_path, os.path.getsize(out_path), "cached", entry
    data = http_get(entry["glbUrl"], timeout=60)
    if data[:4] != b"glTF":
        raise ValueError(f"Bad magic for {slug}: {data[:8]!r}")
    with open(out_path, "wb") as f:
        f.write(data)
    return idx, slug, out_path, len(data), "downloaded", entry


def make_contact_sheet(manifest):
    try:
        from PIL import Image, ImageDraw
    except ImportError:
        return
    cols, rows = 8, 6
    tw, th = 160, 160
    sheet = Image.new("RGB", (cols * tw, rows * th), (24, 28, 34))
    draw = ImageDraw.Draw(sheet)

    def fetch_thumb(m):
        url = f"https://mint.gg/free-3d-models/{m['slug']}.webp"
        try:
            raw = http_get(url, timeout=15)
            im = Image.open(BytesIO(raw)).convert("RGB").resize((tw - 4, th - 20), Image.Resampling.LANCZOS)
            return m["index"], im, m["slug"]
        except Exception:
            return m["index"], None, m["slug"]

    with ThreadPoolExecutor(max_workers=8) as ex:
        for idx, im, slug in ex.map(fetch_thumb, manifest):
            cx, cy = (idx % cols) * tw, (idx // cols) * th
            if im is not None:
                sheet.paste(im, (cx + 2, cy + 2))
            draw.text((cx + 4, cy + th - 16), f"{idx:02d} {slug[:18]}", fill=(220, 230, 240))
    sheet.save(SHEET_PATH)
    print(f"Saved preview sheet: {SHEET_PATH}")


def main():
    os.makedirs(OUT_DIR, exist_ok=True)
    print("Fetching Mint CC0 catalog.json ...")
    raw = http_get(CATALOG_URL, timeout=30)
    items = json.loads(raw)
    by_slug = {m["slug"]: m for m in items if m.get("slug") and m.get("glbUrl")}
    used = set()
    chosen = []
    for idx, spec in enumerate(MODEL_SPECS):
        enum_name, slug, group, norm_mode, target_tris, fb = spec
        entry = by_slug.get(slug)
        if not entry or entry.get("style") != "realistic":
            entry = find_fallback(by_slug, items, used, fb)
            if not entry:
                raise RuntimeError(f"Could not resolve CC0 model for {enum_name} ({slug})")
            print(f"  [fallback] {slug} -> {entry['slug']}")
        used.add(entry["slug"])
        chosen.append((idx, spec, entry))

    results = [None] * len(MODEL_SPECS)
    total_bytes = 0
    with ThreadPoolExecutor(max_workers=6) as ex:
        futs = {ex.submit(download_one, idx, spec, entry): (idx, spec, entry) for idx, spec, entry in chosen}
        for fut in as_completed(futs):
            idx, spec, entry = futs[fut]
            try:
                i, slug, out_path, sz, status, ent = fut.result()
                total_bytes += sz
                print(f"  [{i:02d}] {status:10s} {slug:40s} ({sz/1024:.0f} KB, {ent['triangles']} tris)")
                results[i] = {
                    "index": i,
                    "enum": spec[0],
                    "slug": slug,
                    "name": ent["name"],
                    "group": spec[2],
                    "norm_mode": spec[3],
                    "target_tris": spec[4],
                    "source_tris": ent["triangles"],
                    "glb_path": os.path.relpath(out_path, ROOT).replace("\\", "/"),
                    "glb_bytes": sz,
                    "glb_url": ent["glbUrl"],
                    "license": "CC0-1.0",
                    "source": "mint.gg (mintdotgg/free-3d-models)",
                }
            except Exception as e:
                print(f"  [{idx:02d}] FAILED {entry['slug']}: {e}", file=sys.stderr)
                fb_ent = find_fallback(by_slug, items, used, spec[5])
                if not fb_ent:
                    raise
                used.add(fb_ent["slug"])
                i, slug, out_path, sz, status, ent = download_one(idx, spec, fb_ent)
                total_bytes += sz
                print(f"  [{i:02d}] fallback   {slug:40s} ({sz/1024:.0f} KB)")
                results[i] = {
                    "index": i,
                    "enum": spec[0],
                    "slug": slug,
                    "name": ent["name"],
                    "group": spec[2],
                    "norm_mode": spec[3],
                    "target_tris": spec[4],
                    "source_tris": ent["triangles"],
                    "glb_path": os.path.relpath(out_path, ROOT).replace("\\", "/"),
                    "glb_bytes": sz,
                    "glb_url": ent["glbUrl"],
                    "license": "CC0-1.0",
                    "source": "mint.gg (mintdotgg/free-3d-models)",
                }

    with open(MANIFEST_PATH, "w", encoding="utf-8") as f:
        json.dump(results, f, indent=2)
    print(f"Downloaded {len(results)} CC0 GLB models ({total_bytes / (1024*1024):.1f} MB) -> {MANIFEST_PATH}")
    make_contact_sheet(results)


if __name__ == "__main__":
    main()
